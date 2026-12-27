#!/usr/bin/env python3
"""The GTK host, checked without anyone looking at a screen.

    gtk_host.py PROBE GROUP [--speed SECONDS] [--session] [-- PROBE OPTIONS]

GROUP is one of: unit, render, input, close, resize, mirror, lifetime, speed, queue, idle, extra,
text, paint, example (the last takes the gtk-mirror example as PROBE, not the probe).

`speed --session` runs the speed group on the display of the session it is run from (Wayland or X,
GTK's default renderer) instead of a private Xvfb: it opens one window, measures it for --speed seconds,
and closes it. Nothing else is touched, and it is never run by the test suite.
Each group starts its own X server (Xvfb, on a display number it picks) and
its own probe (tests/consumer/gtk_host.c), which opens a window with the
SDK's GTK host, GTK on X11 with its cairo renderer. What the window shows is
read back from the X server (XGetImage) and compared with the frame's
cells; keyboard, pointer and wheel go in through the XTest extension, so
they reach the window the way a user's would, and the probe reports what the
tree received. The mirror group runs the probe on a pseudoterminal and
compares the window with the terminal's own output. Exits 77 (skipped) when
Xvfb or the X libraries are not there.

Nothing here asserts a rate or a wall-clock time: waits end when a
condition holds, with a generous limit.
"""
import ctypes
import ctypes.util
import faulthandler
import fcntl
import os
import pty
import re
import select
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time
import unicodedata

SKIP = 77
CELL_W, CELL_H = 9, 19
TITLE = "argand gtk probe"
POINTER = 1 << 62
failures = []


def check(name, condition, detail=""):
    print(("PASS " if condition else "FAIL ") + name + ("" if condition else "  " + str(detail)[:1500]), flush=True)
    if not condition:
        failures.append(name)
    return bool(condition)


def cround(value):
    return int(value + 0.5) if value >= 0 else -int(-value + 0.5)


# ---- the X server and XTest ---------------------------------------------


def x_libraries():
    names = {}
    for short, soname in (("X11", "libX11.so.6"), ("Xtst", "libXtst.so.6")):
        try:
            names[short] = ctypes.CDLL(soname)
        except OSError:
            found = ctypes.util.find_library(short)
            if not found:
                return None
            names[short] = ctypes.CDLL(found)
    return names


class XEvent(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                ("display", ctypes.c_void_p), ("window", ctypes.c_ulong), ("message_type", ctypes.c_ulong),
                ("format", ctypes.c_int), ("data", ctypes.c_long * 5), ("pad", ctypes.c_long * 16)]


class XImage(ctypes.Structure):
    _fields_ = [("width", ctypes.c_int), ("height", ctypes.c_int), ("xoffset", ctypes.c_int), ("format", ctypes.c_int),
                ("data", ctypes.c_void_p), ("byte_order", ctypes.c_int), ("bitmap_unit", ctypes.c_int),
                ("bitmap_bit_order", ctypes.c_int), ("bitmap_pad", ctypes.c_int), ("depth", ctypes.c_int),
                ("bytes_per_line", ctypes.c_int), ("bits_per_pixel", ctypes.c_int)]


class Picture:
    """A captured window: pixels as (r, g, b)."""

    def __init__(self, width, height, data, stride, bits):
        self.width, self.height, self.data, self.stride, self.bytes = width, height, data, stride, bits // 8

    def pixel(self, x, y):
        if not (0 <= x < self.width and 0 <= y < self.height):
            raise IndexError((x, y, self.width, self.height))
        at = y * self.stride + x * self.bytes
        return (self.data[at + 2], self.data[at + 1], self.data[at])


class X:
    def __init__(self, libs, display):
        self.x, self.t = libs["X11"], libs["Xtst"]
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.x.XOpenDisplay.argtypes = [ctypes.c_char_p]
        self.d = self.x.XOpenDisplay(display.encode())
        if not self.d:
            raise RuntimeError("cannot open " + display)
        p, w, u, i = ctypes.c_void_p, ctypes.c_ulong, ctypes.c_uint, ctypes.c_int
        self.x.XDefaultRootWindow.restype = w
        self.x.XDefaultRootWindow.argtypes = [p]
        self.x.XQueryTree.argtypes = [p, w, ctypes.POINTER(w), ctypes.POINTER(w), ctypes.POINTER(ctypes.POINTER(w)), ctypes.POINTER(u)]
        self.x.XFetchName.argtypes = [p, w, ctypes.POINTER(ctypes.c_char_p)]
        self.x.XFree.argtypes = [p]
        self.x.XGetGeometry.argtypes = [p, w, ctypes.POINTER(w), ctypes.POINTER(i), ctypes.POINTER(i), ctypes.POINTER(u),
                                        ctypes.POINTER(u), ctypes.POINTER(u), ctypes.POINTER(u)]
        self.x.XTranslateCoordinates.argtypes = [p, w, w, i, i, ctypes.POINTER(i), ctypes.POINTER(i), ctypes.POINTER(w)]
        self.x.XStringToKeysym.restype = w
        self.x.XStringToKeysym.argtypes = [ctypes.c_char_p]
        self.x.XKeysymToKeycode.restype = ctypes.c_ubyte
        self.x.XKeysymToKeycode.argtypes = [p, w]
        self.x.XSetInputFocus.argtypes = [p, w, i, w]
        self.x.XSync.argtypes = [p, i]
        self.x.XInternAtom.restype = w
        self.x.XInternAtom.argtypes = [p, ctypes.c_char_p, i]
        self.x.XSendEvent.argtypes = [p, w, i, ctypes.c_long, ctypes.POINTER(XEvent)]
        self.x.XResizeWindow.argtypes = [p, w, u, u]
        self.x.XMoveWindow.argtypes = [p, w, i, i]
        self.x.XChangeKeyboardMapping.argtypes = [p, i, i, ctypes.POINTER(ctypes.c_ulong), i]
        self.x.XGetImage.restype = ctypes.POINTER(XImage)
        self.x.XGetImage.argtypes = [p, w, i, i, u, u, w, i]
        self.x.XCloseDisplay.argtypes = [p]
        self.t.XTestFakeMotionEvent.argtypes = [p, i, i, i, w]
        self.t.XTestFakeButtonEvent.argtypes = [p, u, i, w]
        self.t.XTestFakeKeyEvent.argtypes = [p, u, i, w]
        self.root = self.x.XDefaultRootWindow(self.d)

    def close(self):
        self.x.XCloseDisplay(self.d)

    def windows(self):
        root, parent, children, n = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
        self.x.XQueryTree(self.d, self.root, ctypes.byref(root), ctypes.byref(parent), ctypes.byref(children), ctypes.byref(n))
        found = []
        for k in range(n.value):
            name = ctypes.c_char_p()
            if self.x.XFetchName(self.d, children[k], ctypes.byref(name)) and name.value:
                found.append((children[k], name.value.decode()))
                self.x.XFree(ctypes.cast(name, ctypes.c_void_p))
        if n.value:
            self.x.XFree(ctypes.cast(children, ctypes.c_void_p))
        return found

    def find(self, title=TITLE, seconds=30):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            for window, name in self.windows():
                if name == title:
                    return window
            time.sleep(0.05)
        return None

    def gone(self, title=TITLE, seconds=30):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if not any(name == title for _, name in self.windows()):
                return True
            time.sleep(0.05)
        return False

    def geometry(self, window):
        root, x, y = ctypes.c_ulong(), ctypes.c_int(), ctypes.c_int()
        w, h, border, depth = ctypes.c_uint(), ctypes.c_uint(), ctypes.c_uint(), ctypes.c_uint()
        self.x.XGetGeometry(self.d, window, ctypes.byref(root), ctypes.byref(x), ctypes.byref(y), ctypes.byref(w),
                            ctypes.byref(h), ctypes.byref(border), ctypes.byref(depth))
        rx, ry, child = ctypes.c_int(), ctypes.c_int(), ctypes.c_ulong()
        self.x.XTranslateCoordinates(self.d, window, self.root, 0, 0, ctypes.byref(rx), ctypes.byref(ry), ctypes.byref(child))
        return rx.value, ry.value, w.value, h.value

    def capture(self, window):
        left, top, w, h = self.geometry(window)
        # The root window shows what the screen shows; the window's own drawable can be a back buffer.
        image = self.x.XGetImage(self.d, self.root, left, top, w, h, 0xFFFFFFFFFFFFFFFF, 2)   # AllPlanes, ZPixmap
        if not image:
            return None
        im = image.contents
        data = ctypes.string_at(im.data, im.bytes_per_line * im.height)
        return Picture(im.width, im.height, data, im.bytes_per_line, im.bits_per_pixel)

    def sync(self, pause=0.15):
        self.x.XSync(self.d, 0)
        time.sleep(pause)

    def focus(self, window):
        self.x.XSetInputFocus(self.d, window, 2, 0)   # RevertToParent, CurrentTime
        self.sync()

    def move(self, x, y):
        self.t.XTestFakeMotionEvent(self.d, -1, int(x), int(y), 0)
        self.sync()

    def button(self, number, press):
        self.t.XTestFakeButtonEvent(self.d, number, 1 if press else 0, 0)
        self.sync()

    def code(self, name):
        return self.x.XKeysymToKeycode(self.d, self.x.XStringToKeysym(name.encode()))

    def key(self, name, modifiers=(), sync=True):
        code = name if isinstance(name, int) else self.code(name)
        for m in modifiers:
            self.t.XTestFakeKeyEvent(self.d, self.code(m), 1, 0)
        self.t.XTestFakeKeyEvent(self.d, code, 1, 0)
        self.t.XTestFakeKeyEvent(self.d, code, 0, 0)
        for m in reversed(modifiers):
            self.t.XTestFakeKeyEvent(self.d, self.code(m), 0, 0)
        if sync:
            self.sync()

    def key_edge(self, name, press, sync=True):
        """One edge of a key: a key held down, or let go."""
        code = name if isinstance(name, int) else self.code(name)
        self.t.XTestFakeKeyEvent(self.d, code, 1 if press else 0, 0)
        if sync:
            self.sync()

    def button_raw(self, number, press):
        self.t.XTestFakeButtonEvent(self.d, number, 1 if press else 0, 0)

    def move_window(self, window, x, y):
        self.x.XMoveWindow(self.d, window, int(x), int(y))
        self.sync(0.4)

    def resize_window(self, window, width, height):
        self.x.XResizeWindow(self.d, window, int(width), int(height))
        self.sync(0.4)

    def unfocus(self):
        self.x.XSetInputFocus(self.d, 0, 0, 0)   # None: no window has the focus, and the pointer's window does not inherit it
        self.sync()

    def bind(self, code, *keysyms):
        """Give a spare keycode these keysyms (a dead key, a compose key, a Cyrillic letter)."""
        array = (ctypes.c_ulong * len(keysyms))(*[self.x.XStringToKeysym(k.encode()) for k in keysyms])
        self.x.XChangeKeyboardMapping(self.d, code, len(keysyms), array, 1)
        self.sync(0.3)

    def request_close(self, window):
        """What a window manager sends when the user closes a window."""
        event = XEvent(type=33, send_event=1, display=self.d, window=window,
                       message_type=self.x.XInternAtom(self.d, b"WM_PROTOCOLS", 0), format=32)
        event.data[0] = self.x.XInternAtom(self.d, b"WM_DELETE_WINDOW", 0)
        self.x.XSendEvent(self.d, window, 0, 0, ctypes.byref(event))
        self.sync()

    def resize(self, window, width, height):
        self.x.XResizeWindow(self.d, window, width, height)
        self.sync(0.4)


def patient(seconds):
    """A time limit chosen for a free machine, stretched by how overcommitted this one is (load over processors, 1 to 10)."""
    try:
        return seconds * min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except OSError:
        return seconds


def start_x(work, screen="1600x1000x24"):
    """An X server on a display number it picks. One that does not come up is started once more; after that, what it said."""
    log = os.path.join(work, "xvfb.log")
    for attempt in range(2):
        read, write = os.pipe()
        with open(log, "a") as said:
            server = subprocess.Popen(["Xvfb", "-displayfd", str(write), "-screen", "0", screen, "-nolisten", "tcp"],
                                      pass_fds=(write,), stdout=subprocess.DEVNULL, stderr=said)
        os.close(write)
        number = b""
        end = time.monotonic() + patient(30)
        while not number.endswith(b"\n") and time.monotonic() < end:
            if select.select([read], [], [], 0.2)[0]:
                chunk = os.read(read, 16)
                if not chunk:
                    break
                number += chunk
        os.close(read)
        if number.strip():
            return server, ":" + number.decode().strip()
        ended = server.poll()
        server.kill()
        server.wait()
        with open(log, "a") as said:
            said.write(f"[attempt {attempt + 1}: " + ("no display number in time" if ended is None else f"ended with {ended}") + "]\n")
    with open(log) as said:
        raise RuntimeError("Xvfb did not start:\n" + said.read()[-2000:])


def environment(display):
    suppressions = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gtk_host_lsan.supp")
    # The options the caller set are kept, and the suppressions are added to them (unless it named its own).
    given = [part for part in os.environ.get("LSAN_OPTIONS", "").split(":") if part]
    if not any(part.startswith("suppressions=") for part in given):
        given.append("suppressions=" + suppressions)
    if not any(part.startswith("print_suppressions=") for part in given):
        given.append("print_suppressions=0")
    # The suppressions match frames of a leak's stack, and the sanitizer's default (fast) unwinder follows frame
    # pointers: it stops at the first library built without them, such as the graphics driver's. The suppressions
    # therefore name the driver's own libraries as well as the GTK function that asked for them
    # (gtk_host_lsan.supp), and the groups pass with the default unwinder and with LSAN_OPTIONS=fast_unwind_on_malloc=0,
    # which is kept if the caller sets it. It is not set here: the full unwinder makes every GTK allocation many
    # times slower, and the groups that count what happens in a few seconds (paint, idle, example) then measure the
    # unwinder.
    env = dict(os.environ, DISPLAY=display, LSAN_OPTIONS=":".join(given),
               GDK_BACKEND="x11", GSK_RENDERER=os.environ.get("GTK_HOST_RENDERER", "cairo"), GTK_A11Y="none", NO_AT_BRIDGE="1",
               GSETTINGS_BACKEND="memory", GDK_DEBUG="no-portals", TERM="xterm-256color", COLORTERM="truecolor",
               LC_ALL="C.UTF-8", LANG="C.UTF-8")
    env.pop("WAYLAND_DISPLAY", None)
    return env


# ---- the probe -------------------------------------------------------------


class Probe:
    """The probe on a command pipe and a report pipe, on a pseudoterminal when asked."""

    def __init__(self, path, env, work, args=(), tty=False, name="probe"):
        cmd_r, self.cmd = os.pipe()
        self.rep, rep_w = os.pipe()
        self.master = None
        stdio = {}
        if tty:
            self.master, slave = pty.openpty()
            fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
            stdio = {"stdin": slave, "stdout": slave, "stderr": slave}
        else:
            self.err = os.path.join(work, name + ".err")
            stdio = {"stdin": subprocess.DEVNULL, "stdout": subprocess.DEVNULL, "stderr": open(self.err, "w")}
        self.proc = subprocess.Popen([path, str(cmd_r), str(rep_w), *args], env=env, cwd=work, pass_fds=(cmd_r, rep_w),
                                     start_new_session=True, **stdio)
        os.close(cmd_r)
        os.close(rep_w)
        if tty:
            os.close(slave)
        self.lines, self.partial, self.terminal = [], b"", bytearray()
        self.mark = 0

    def pump(self, seconds=0.05):
        fds = [self.rep] + ([self.master] if self.master is not None else [])
        ready = select.select(fds, [], [], seconds)[0]
        if self.rep in ready:
            chunk = os.read(self.rep, 65536)
            if chunk:
                self.partial += chunk
                while b"\n" in self.partial:
                    line, self.partial = self.partial.split(b"\n", 1)
                    self.lines.append(line.decode("utf-8", "replace"))
        if self.master is not None and self.master in ready:
            try:
                self.terminal += os.read(self.master, 65536)
            except OSError:
                self.master_closed = True

    def wait(self, test, seconds=60, since=0):
        """The first line from index since that satisfies test (a prefix or a function)."""
        end = time.monotonic() + seconds
        match = (lambda s: s.startswith(test)) if isinstance(test, str) else test
        seen = since
        while True:
            while seen < len(self.lines):
                if match(self.lines[seen]):
                    return self.lines[seen]
                seen += 1
            if time.monotonic() > end or self.proc.poll() is not None and not select.select([self.rep], [], [], 0)[0]:
                for line in self.lines[seen:]:
                    if match(line):
                        return line
                return None
            self.pump(0.05)

    def send(self, text):
        try:
            os.write(self.cmd, (text + "\n").encode())
        except BrokenPipeError:
            # The probe is gone: say how, rather than only that the pipe broke.
            self.proc.poll()
            detail = open(self.err).read()[-1500:] if getattr(self, "err", None) and os.path.exists(self.err) else ""
            print("the probe died (status %s) %s" % (self.proc.returncode, detail))
            raise

    def ask(self, text, reply, seconds=60):
        start = len(self.lines)
        self.send(text)
        return self.wait(reply, seconds, start)

    def stats(self):
        line = self.ask("stats", "STATS")
        if not line:
            return {}
        parts = line.split()[1:]
        return {parts[i]: int(parts[i + 1]) for i in range(0, len(parts), 2)}

    def settle(self, marker_key=None):
        """Everything sent to the window so far has reached the tree: ask and wait for the answer."""
        return self.ask("ping", "PONG")

    def events(self, since=0):
        return [l for l in self.lines[since:] if l.startswith("E ")]

    def finish(self, seconds=60):
        try:
            self.send("quit")
        except OSError:
            pass
        end = time.monotonic() + seconds
        while self.proc.poll() is None and time.monotonic() < end:
            self.pump(0.1)
        if self.proc.poll() is None:
            self.proc.kill()
        self.pump(0.2)
        try:
            code = self.proc.wait(30)
        except subprocess.TimeoutExpired:
            print("     (observation) the probe outlived SIGKILL by 30 s; its state: %s" % process_state(self.proc.pid), flush=True)
            code = None
        for fd in (self.cmd, self.rep, self.master):
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass
        return code


# ---- colour helpers -------------------------------------------------------


def to_linear(c):
    c /= 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def to_srgb(v):
    v = 12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055
    return min(255, max(0, round(v * 255)))


def over(below, above, alpha):
    """Source-over in linear light of an RGB colour with alpha 0..255 over an opaque one."""
    a = alpha / 255.0
    return tuple(to_srgb(to_linear(b) * (1 - a) + to_linear(s) * a) for b, s in zip(below, above))


def near(a, b, tolerance=2):
    return all(abs(p - q) <= tolerance for p, q in zip(a, b))


def base(x, y):
    return (30 + x * 7 % 64, 30 + y * 13 % 64, 90 + (x + y) % 32)


class Geometry:
    """Where a frame of columns by rows is in a window: the host's rule."""

    def __init__(self, width, height, columns, rows, fit):
        scale = min(width / (columns * CELL_W), height / (rows * CELL_H)) if fit else 1.0
        self.cw, self.ch = scale * CELL_W, scale * CELL_H
        self.ox = (width - self.cw * columns) / 2 if fit else 0
        self.oy = (height - self.ch * rows) / 2 if fit else 0

    def box(self, x, y, columns=1):
        return (cround(self.ox + self.cw * x), cround(self.oy + self.ch * y),
                cround(self.ox + self.cw * (x + columns)), cround(self.oy + self.ch * (y + 1)))

    def at(self, picture, x, y, fx, fy, columns=1):
        left, top, right, bottom = self.box(x, y, columns)
        return picture.pixel(min(right - 1, int(left + (right - left) * fx)), min(bottom - 1, int(top + (bottom - top) * fy)))

    def corner(self, picture, x, y):
        left, top, _, _ = self.box(x, y)
        return picture.pixel(left, top)

    def ground(self, picture, x, y, fg, bg):
        """Whether a cell that holds part of a glyph is painted with bg. The corner cannot say: where no font has
        the glyph, the toolkit draws a box with the scalar's number across the glyph's cells, and its outline
        runs along their edges. Every pixel of the cell is then bg, fg or a mix of the two, and a good part of
        the cell is bg itself. Over any other background the mixes would leave that range."""
        left, top, right, bottom = self.box(x, y)
        pixels = [picture.pixel(xx, yy) for yy in range(top, bottom) for xx in range(left, right)]
        low, high = [min(a, b) for a, b in zip(fg, bg)], [max(a, b) for a, b in zip(fg, bg)]
        between = all(low[i] <= p[i] <= high[i] for p in pixels for i in range(3))
        return between and 4 * sum(1 for p in pixels if p == bg) >= len(pixels)

    def ink(self, picture, x, y, columns, bg):
        left, top, right, bottom = self.box(x, y, columns)
        return sum(1 for yy in range(top, bottom) for xx in range(left, right) if picture.pixel(xx, yy) != bg)

    def center(self, x, y):
        left, top, right, bottom = self.box(x, y)
        return (left + right) // 2, (top + bottom) // 2


SPECIAL = {(x, y) for x in range(8) for y in (0, 1)} | {(0, 2), (1, 2)} | {(x, 3) for x in range(8)} | {(x, 4) for x in range(6)} | \
    {(0, 5), (1, 5)} | {(x, 6) for x in range(7)} | {(x, 7) for x in range(7)}


# The centres of the parts of 2 x 4, less those that a slope runs through; and what covers each.
SHAPE_PLACES = [(0.2, 0.125), (0.85, 0.125), (0.2, 0.4), (0.2, 0.6), (0.85, 0.6), (0.85, 0.85), (0.75, 0.9)]
SHAPES = [(3, "sextant U+1FB00", lambda fx, fy: fx < 0.5 and fy < 1 / 3), (4, "octant U+1CD00", lambda fx, fy: fx < 0.5 and 0.25 < fy < 0.5),
          (5, "wedge U+1FB4A", lambda fx, fy: fy > 1 - fx * 2 / 3), (6, "wedge U+1FB68", lambda fx, fy: fx > min(fy, 1 - fy))]

# The middles of the cell's edges, a little inside: no corner triangle's slope runs through one.
EDGES = [(0.5, 0.15), (0.85, 0.5), (0.5, 0.85), (0.15, 0.5)]
CORNERS = [(4, "lower right", lambda fx, fy: fx + fy > 1), (5, "lower left", lambda fx, fy: fy > fx),
           (6, "upper left", lambda fx, fy: fx + fy < 1), (7, "upper right", lambda fx, fy: fx > fy)]


def geometry_checks(picture, geo, name):
    at = lambda x, y, fx, fy: geo.at(picture, x, y, fx, fy)
    red, blue, green, yellow, navy = (255, 0, 0), (0, 0, 255), (0, 255, 0), (255, 255, 0), (0, 0, 80)
    check(name + ": upper half block, top is the foreground and bottom the background",
          at(0, 3, 0.5, 0.2) == red and at(0, 3, 0.5, 0.8) == blue, (at(0, 3, 0.5, 0.2), at(0, 3, 0.5, 0.8)))
    check(name + ": lower half block, top is the background and bottom the foreground",
          at(1, 3, 0.5, 0.2) == blue and at(1, 3, 0.5, 0.8) == red, (at(1, 3, 0.5, 0.2), at(1, 3, 0.5, 0.8)))
    check(name + ": full block and left half block", at(2, 3, 0.5, 0.5) == green and at(3, 3, 0.2, 0.5) == yellow and
          at(3, 3, 0.85, 0.5) == navy, (at(2, 3, 0.5, 0.5), at(3, 3, 0.2, 0.5), at(3, 3, 0.85, 0.5)))
    dots = [(0.25, 0.125), (0.25, 0.375), (0.25, 0.625), (0.75, 0.125), (0.75, 0.375), (0.75, 0.625), (0.25, 0.875), (0.75, 0.875)]
    white, black = (255, 255, 255), (0, 0, 0)
    full = [at(0, 4, fx, fy) for fx, fy in dots]
    check(name + ": braille U+28FF lights all eight dots", all(p == white for p in full), full)
    one = [at(1, 4, fx, fy) for fx, fy in dots]
    check(name + ": braille U+2801 lights dot 1 only", one[0] == white and all(p == black for p in one[1:]), one)
    left = [at(2, 4, fx, fy) for fx, fy in dots]
    check(name + ": braille U+2847 lights the left column", all(p == white for p in left[:3] + left[6:7]) and
          all(p == black for p in left[3:6] + left[7:]), left)
    for x, corner, inside in CORNERS:
        shown = {place: at(x, 3, *place) for place in EDGES}
        check(name + ": the triangle in the " + corner + " corner covers half of the cell", all(p == (white if inside(*place) else black) for place, p in shown.items()), shown)
    for x, shape, inside in SHAPES:
        shown = {place: at(x, 7, *place) for place in SHAPE_PLACES}
        check(name + ": " + shape + " covers its part of the cell", all(p == (white if inside(*place) else black) for place, p in shown.items()), shown)
    check(name + ": the wide glyph's second cell has its lead's background",
          geo.ground(picture, 0, 2, white, (10, 60, 10)) and geo.ground(picture, 1, 2, white, (10, 60, 10)),
          (geo.corner(picture, 0, 2), geo.corner(picture, 1, 2)))
    check(name + ": the wide glyph is drawn across its two cells", geo.ink(picture, 0, 2, 2, (10, 60, 10)) > 10)
    check(name + ": box drawing: the horizontal line crosses its cell and leaves the top empty",
          at(1, 6, 0.5, 0.5) == white and at(1, 6, 0.1, 0.5) == white and at(1, 6, 0.5, 0.05) == black,
          (at(1, 6, 0.5, 0.5), at(1, 6, 0.5, 0.05)))
    check(name + ": box drawing: a corner has an arm right and an arm down",
          at(0, 6, 0.9, 0.5) == white and at(0, 6, 0.5, 0.9) == white and at(0, 6, 0.1, 0.1) == black)
    # Curves and slanted lines are drawn smooth, so a place is lit when a pixel there or beside it is mostly ink.
    def lit(x, y, fx, fy):
        left, top, right, bottom = geo.box(x, y)
        cx, cy = min(right - 1, int(left + (right - left) * fx)), min(bottom - 1, int(top + (bottom - top) * fy))
        return any(min(picture.pixel(xx, yy)) > 100 for yy in range(max(top, cy - 1), min(bottom, cy + 2))
                   for xx in range(max(left, cx - 1), min(right, cx + 2)))
    ends = {"left": (0.05, 0.5), "right": (0.95, 0.5), "up": (0.5, 0.05), "down": (0.5, 0.95)}
    for x, arms in enumerate((("right", "down"), ("left", "down"), ("right", "up"), ("left", "up")), 3):
        shown = sorted(end for end, place in ends.items() if lit(x, 6, *place))
        check(name + ": a rounded corner goes %s and %s" % arms, shown == sorted(arms), shown)
    corners = {"upper left": (0.1, 0.1), "upper right": (0.9, 0.1), "lower left": (0.1, 0.9), "lower right": (0.9, 0.9)}
    for x, through in ((3, ["lower left", "upper right"]), (4, ["lower right", "upper left"]), (5, sorted(corners))):
        shown = sorted(corner for corner, place in corners.items() if lit(x, 4, *place))
        check(name + ": a diagonal runs through %s" % " and ".join(through), shown == through and lit(x, 4, 0.5, 0.5), shown)
    # The scene fills every cell with an opaque colour, so the translucent
    # background lands on that; the frame's own background is then opaque
    # and the matte shows only where nothing was painted.
    translucent = over(base(0, 5), (200, 40, 40), 128)
    cell = geo.corner(picture, 0, 5)
    check(name + ": a translucent background is composited over what lies beneath it in linear light (%s)" % (translucent,),
          near(cell, translucent), cell)
    matte = (8, 8, 8)
    on_matte = over(matte, (200, 40, 40), 128)
    cell = geo.corner(picture, 0, 7)
    check(name + ": a translucent background with nothing beneath it is flattened over the matte (%s)" % (on_matte,), near(cell, on_matte), cell)
    check(name + ": an empty cell is the matte", geo.corner(picture, 1, 7) == matte, geo.corner(picture, 1, 7))
    cell = geo.corner(picture, 2, 7)
    check(name + ": the same for a cell with a translucent glyph", near(cell, over(matte, (40, 40, 200), 128)), cell)
    ground = (20, 20, 200)
    mixed = over(ground, (40, 200, 40), 64)
    block = at(1, 5, 0.5, 0.5)
    check(name + ": a translucent foreground is flattened over its background in linear light (%s)" % (mixed,),
          near(block, mixed), block)
    check(name + ": text cells are not blank", all(geo.ink(picture, x, 0, 1, base(x, 0)) > 0 for x in range(8) if "GTK host"[x] != " "))
    # Letters: how much of a cell is ink, and the rows that are ink from edge to edge.
    def weight(x):
        left, top, right, bottom = geo.box(x, 1)
        return sum(abs(p - q) for yy in range(top, bottom) for xx in range(left, right) for p, q in zip(picture.pixel(xx, yy), base(x, 1)))

    def lines(x, columns=1):
        left, top, right, bottom = geo.box(x, 1, columns)
        return [round((yy - top) / (bottom - top), 2) for yy in range(top, bottom) if all(picture.pixel(xx, yy) == (250, 250, 230) for xx in range(left, right))]

    def shape(x):
        left, top, right, bottom = geo.box(x, 1)
        return [[max(abs(p - q) for p, q in zip(picture.pixel(xx, yy), base(x, 1))) > 60 for xx in range(left, right)] for yy in range(top, bottom)]
    check(name + ": a bold letter has more ink", weight(1) > weight(0) * 1.1 > 0, (weight(0), weight(1)))
    check(name + ": a slanted letter has another shape", shape(3) != shape(2) and weight(3) > 0)
    under, struck, both = lines(4), lines(5), lines(6, 2)
    check(name + ": an underlined space is a line below, a struck one a line in the middle",
          under and struck and min(under) > 0.75 and all(0.4 < y < 0.7 for y in struck) and not lines(0) and not lines(1), (under, struck))
    check(name + ": the lines of a wide glyph go through both of its cells", both == struck + under, both)
    # The glyphs are in the foreground colour the frame gave them (250, 250, 230), not just different from the background.
    def near_fg(cx):
        left, top, right, bottom = geo.box(cx, 0)
        return sum(1 for yy in range(top, bottom) for xx in range(left, right)
                   if all(abs(a - b) <= 24 for a, b in zip(picture.pixel(xx, yy), (250, 250, 230))))
    check(name + ": the glyphs are drawn in the foreground colour", all(near_fg(cx) >= 1 for cx in (0, 1, 2, 4, 5, 6, 7)) and near_fg(3) == 0, [near_fg(cx) for cx in range(8)])


def plain_cells(picture, geo, columns, rows, name):
    wrong = []
    for y in range(rows):
        for x in range(columns):
            if (x, y) in SPECIAL:
                continue
            got = geo.corner(picture, x, y)
            if got != base(x, y):
                wrong.append(((x, y), got, base(x, y)))
    check(name + ": the background of %d cells is the frame's, exactly" % (columns * rows - len([1 for c in SPECIAL if c[0] < columns and c[1] < rows])),
          not wrong, wrong[:6])


# ---- the groups --------------------------------------------------------------


def wait_paint(probe, count=1, seconds=90):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if probe.stats().get("paints", 0) >= count:
            return True
        time.sleep(0.1)
    return False


def wait_shape(x, window, width, shown, seconds=90):
    """Capture until the window is so wide and shows what it draws at that width: a resize takes as long as it takes."""
    end = time.monotonic() + seconds
    while True:
        picture = x.capture(window)
        if (picture and picture.width == width and shown(picture)) or time.monotonic() >= end:
            return picture
        time.sleep(0.1)


def wait_content(x, window, geo, cell, colour, seconds=90):
    """Capture until the cell shows the colour: the frame has been drawn."""
    end = time.monotonic() + seconds
    picture = None
    while time.monotonic() < end:
        picture = x.capture(window)
        try:
            if picture and geo.corner(picture, *cell) == colour:
                return picture
        except IndexError:
            pass
        time.sleep(0.1)
    return picture


def open_window(x, probe, title=TITLE):
    if not check("the probe opened a window", probe.wait("READY", 120) is not None,
                 (probe.lines[-3:], probe.proc.poll(), open(probe.err).read()[-600:] if getattr(probe, "err", None) else "")):
        return None
    window = x.find(title)
    if not check("the window is on the display", window is not None):
        return None
    check("the window painted", wait_paint(probe), probe.lines[-3:])
    return window


def group_render(env, work, x, binary):
    probe = Probe(binary, env, work, ["--size", "40x12", *(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])])
    window = open_window(x, probe)
    if window:
        picture = wait_content(x, window, Geometry(360, 228, 40, 12, fit=False), (39, 11), base(39, 11))
        check("the window is 40x12 cells of 9x19 pixels", (picture.width, picture.height) == (360, 228), (picture.width, picture.height))
        geo = Geometry(picture.width, picture.height, 40, 12, fit=False)
        plain_cells(picture, geo, 40, 12, "render")
        geometry_checks(picture, geo, "render")
        # The frame's cells, read from the tree, against what the window shows.
        dump = os.path.join(work, "frame.cells")
        check("the frame was dumped", probe.ask("dump " + dump, "DUMPED") == "DUMPED 40 12")
        bad = []
        for line in open(dump):
            cx, cy, br, bg_, bb, ba, fr, fg_, fb, fa, columns, first = (int(v) for v in line.split())
            if ba == 255 and (cx, cy) not in SPECIAL and geo.corner(picture, cx, cy) != (br, bg_, bb):
                bad.append((cx, cy))
        check("every opaque cell the frame holds is the colour the window shows", not bad, bad[:6])
        stats = probe.stats()
        check("the stats count the paints and the changed cells", stats["paints"] >= 1 and stats["presents"] >= 1 and
              stats["cells"] >= 40 * 12 and stats["first"] > 0 and stats["last"] >= stats["first"], stats)
        # A zero-size capture of an unchanged window changes nothing: a second capture is identical.
        time.sleep(0.5)
        again = x.capture(window)
        check("an idle window shows the same picture", again.data == picture.data)
    check("the probe exits 0", probe.finish() == 0)


def group_input(env, work, x, binary):
    probe = Probe(binary, env, work, ["--size", "40x12"])
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    left, top, width, height = x.geometry(window)
    x.focus(window)
    cell = lambda cx, cy: (left + cx * CELL_W + CELL_W // 2, top + cy * CELL_H + CELL_H // 2)

    def sent(action):
        start = len(probe.lines)
        action()
        probe.settle()
        probe.settle()
        return probe.events(start)

    events = sent(lambda: x.key("a"))
    check("keyboard: a is the key a with its text", "E key 97 mods 0 state 0" in events and "E text a" in events, events)
    events = sent(lambda: x.key("a", ["Shift_L"]))
    check("keyboard: shift a is the key a with Shift and the text A", "E key 97 mods 1 state 0" in events and "E text A" in events, events)
    events = sent(lambda: x.key("exclam", ["Shift_L"]))
    check("keyboard: ! carries no Shift, as the terminal decoder reports it", "E key 33 mods 0 state 0" in events and "E text !" in events, events)
    events = sent(lambda: x.key("Return"))
    check("keyboard: Return is the named key Enter", any(e.startswith("E key %d " % 0x110001) for e in events), events)
    events = sent(lambda: x.key("Up"))
    check("keyboard: Up is the named key Up", any(e.startswith("E key %d " % (0x110000 + 10)) for e in events), events)
    events = sent(lambda: x.key("F5"))
    check("keyboard: F5 is the named key F5", any(e.startswith("E key %d " % (0x110000 + 14 + 4)) for e in events), events)
    events = sent(lambda: x.key("q", ["Control_L"]))
    check("keyboard: the reserved chord Ctrl+q goes to the reserved-key callback, not the tree",
          "E reserved 113 mods 4" in events and not any(e.startswith("E key 113") for e in events), events)
    events = sent(lambda: x.key("x", ["Control_L"]))
    check("keyboard: Ctrl+x carries no text", "E key 120 mods 4 state 0" in events and not any(e.startswith("E text") for e in events), events)
    # Pointer.
    events = sent(lambda: x.move(*cell(5, 4)))
    check("pointer: motion with no button is delivered at the cell under the pointer", any(e.startswith("E move id %d x 5 y 4 pressed 0" % POINTER) for e in events), events)
    events = sent(lambda: x.button(1, True))
    check("pointer: the primary button goes down at the cell", "E down id %d x 5 y 4 button 1 pressed 1" % POINTER in events, events)
    events = sent(lambda: x.move(*cell(9, 7)))
    check("pointer: a drag reports the held button", any(e.startswith("E move id %d x 9 y 7 pressed 1" % POINTER) for e in events), events)
    events = sent(lambda: x.button(1, False))
    check("pointer: the release comes up with nothing held", any(e.startswith("E up id %d x 9 y 7 button 1 pressed 0" % POINTER) for e in events), events)
    events = sent(lambda: (x.button(3, True), x.button(3, False)))
    check("pointer: the secondary button is its own button", any("button 4 pressed 4" in e for e in events), events)
    # Wheel: X11 gives GTK no position for a scroll, so it lands where the pointer was last seen.
    x.move(*cell(10, 8))
    events = sent(lambda: (x.button(5, True), x.button(5, False)))
    check("wheel: one notch down is one step down at the last pointer cell", "E wheel x 10 y 8 dx 0 dy 1" in events, events)
    events = sent(lambda: (x.move(*cell(3, 2)), x.button(4, True), x.button(4, False)))
    check("wheel: one notch up at the new pointer cell", "E wheel x 3 y 2 dx 0 dy -1" in events, events)
    events = sent(lambda: (x.button(7, True), x.button(7, False)))
    check("wheel: a horizontal notch is dx", any(e.startswith("E wheel x 3 y 2 dx") and "dy 0" in e for e in events), events)
    check("the probe exits 0", probe.finish() == 0)

    # A wheel step scaled, key releases delivered.
    probe = Probe(binary, env, work, ["--size", "40x12", "--wheel-scale", "3", "--key-release"], name="scaled")
    window = open_window(x, probe)
    if window:
        left, top, _, _ = x.geometry(window)
        x.focus(window)
        x.move(left + 4 * CELL_W + 4, top + 4 * CELL_H + 4)
        start = len(probe.lines)
        x.button(5, True), x.button(5, False)
        x.key("a")
        probe.settle(), probe.settle()
        events = probe.events(start)
        check("option: wheel_scale 3 makes a notch three steps", any("dy 3" in e for e in events), events)
        check("option: key_release delivers the release of a key", "E key 97 mods 0 state 2" in events, events)
    check("the scaled probe exits 0", probe.finish() == 0)

    # View only: the window's input is discarded.
    probe = Probe(binary, env, work, ["--size", "40x12", "--view-only"], name="viewonly")
    window = open_window(x, probe)
    if window:
        left, top, _, _ = x.geometry(window)
        x.focus(window)
        start = len(probe.lines)
        x.key("a")
        x.move(left + 40, top + 40)
        x.button(1, True), x.button(1, False)
        probe.settle(), probe.settle()
        events = [e for e in probe.events(start) if not e.startswith("E resize")]
        check("option: view_only discards keys and the pointer", not events, events)
    check("the view-only probe exits 0", probe.finish() == 0)


def group_close(env, work, x, binary):
    probe = Probe(binary, env, work, ["--size", "40x12"])
    window = open_window(x, probe)
    if window:
        start = len(probe.lines)
        x.request_close(window)
        line = probe.wait(lambda s: s.startswith("S ") and "close_requested 1" in s, 60, start)
        check("close: the close request is reported in the step", line is not None, probe.lines[start:])
        check("close: with the REPORT policy the window stays", x.find(TITLE, 2) is not None)
        probe.ask("close", "CLOSED 0")
        check("close: closing the host takes the window away", x.gone())
        check("close: in DRIVE the host cancelled the tree: its focus is gone", any(l.startswith("E focusloss") for l in probe.lines), probe.lines[-6:])
    check("the probe exits 0", probe.finish() == 0)
    probe = Probe(binary, env, work, ["--size", "40x12", "--close-window"], name="closewindow")
    window = open_window(x, probe)
    if window:
        start = len(probe.lines)
        x.request_close(window)
        line = probe.wait(lambda s: s.startswith("S ") and "closed 1" in s, 60, start)
        check("close: with the WINDOW policy the step closes the window", line is not None, probe.lines[start:])
        check("close: the window is gone", x.gone())
    check("the close-window probe exits 0", probe.finish() == 0)


def group_resize(env, work, x, binary):
    probe = Probe(binary, env, work, ["--size", "40x12"])
    window = open_window(x, probe)
    if window:
        check("resize: the first size published is the window's in whole cells", "E resize 40 12" in probe.lines, probe.lines[:6])
        start = len(probe.lines)
        x.resize(window, 450, 285)
        line = probe.wait("E resize 50 15", 60, start)
        check("resize: a bigger window publishes its size in cells (450x285 is 50x15)", line is not None, probe.lines[start:])
        wait_paint(probe, probe.stats()["paints"] + 1)
        time.sleep(0.5)
        picture = x.capture(window)
        geo = Geometry(picture.width, picture.height, 50, 15, fit=False)
        check("resize: the capture is the new size", (picture.width, picture.height) == (450, 285), (picture.width, picture.height))
        plain_cells(picture, geo, 50, 15, "resize")
        start = len(probe.lines)
        x.resize(window, 100, 60)       # 11 columns by 3 rows
        line = probe.wait(lambda s: s.startswith("E resize 11 3"), 60, start)
        check("resize: a smaller window publishes fewer cells", line is not None, probe.lines[start:])
        start = len(probe.lines)
        x.resize(window, 4, 4)
        line = probe.wait(lambda s: s.startswith("E resize 1 1") or s.startswith("E resize 0"), 30, start)
        small = x.geometry(window)
        print("     (observation) the window after asking for 4x4 pixels: %s, published %s" % (small, line))
        check("resize: a window smaller than a cell is published as one cell, never zero",
              small[2] < CELL_W and small[3] < CELL_H and line is not None and line.startswith("E resize 1 1"), (small, line))
    check("the probe exits 0", probe.finish() == 0)

    # The scale and the cell size are the application's.
    probe = Probe(binary, env, work, ["--size", "20x6", "--scale", "2", "--cell", "10x20"], name="scale")
    window = open_window(x, probe)
    if window:
        _, _, w, h = x.geometry(window)
        check("option: scale 2 with a 10x20 cell makes a window of 20x6 cells of 20x40 pixels", (w, h) == (400, 240), (w, h))
        check("option: the cells published are those of the scaled cell size", "E resize 20 6" in probe.lines, probe.lines[:6])
    check("the scaled probe exits 0", probe.finish() == 0)


# ---- the terminal's screen ------------------------------------------------


def width_of(ch):
    if unicodedata.combining(ch) or unicodedata.category(ch) in ("Mn", "Me"):
        return 0
    if unicodedata.category(ch) == "Cn":    # newer than this Python, as the octants are: Python 3.11 calls them full width
        return 1
    return 2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1


def screen(data, columns=100, rows=30):
    """The terminal screen from its output: {(x, y): (text, fg, bg)}."""
    text = data.decode("utf-8", "replace")
    blank = lambda: {(x, y): (" ", None, None) for y in range(rows) for x in range(columns)}
    grid = blank()
    x = y = 0
    fg = bg = None
    i = 0
    while i < len(text):
        ch = text[i]
        if ch == "\x1b" and i + 1 < len(text):
            nxt = text[i + 1]
            if nxt == "[":
                m = re.match(r"\x1b\[([?>=]?)([0-9;:]*)([ -/]*)([@-~])", text[i:])
                if not m:
                    i += 1
                    continue
                private, params, final = m.group(1), m.group(2), m.group(4)
                numbers = [int(p) if p else 0 for p in re.split("[;:]", params)] if params else []
                if private == "?" and final in "hl" and 1049 in numbers:
                    grid = blank()
                elif private:
                    pass
                elif final in "Hf":
                    y = (numbers[0] if numbers and numbers[0] else 1) - 1
                    x = (numbers[1] if len(numbers) > 1 and numbers[1] else 1) - 1
                elif final == "C":
                    x += numbers[0] if numbers and numbers[0] else 1
                elif final == "J" and numbers and numbers[0] == 2:
                    grid = blank()
                elif final == "m":
                    k = 0
                    numbers = numbers or [0]
                    while k < len(numbers):
                        n = numbers[k]
                        if n == 0:
                            fg = bg = None
                        elif n in (38, 48) and k + 4 < len(numbers) + 0 and numbers[k + 1] == 2:
                            colour = tuple(numbers[k + 2:k + 5])
                            fg, bg = (colour, bg) if n == 38 else (fg, colour)
                            k += 4
                        elif n == 39:
                            fg = None
                        elif n == 49:
                            bg = None
                        k += 1
                i += len(m.group(0))
                continue
            if nxt == "]":
                ends = [p for p in (text.find("\x07", i), text.find("\x1b\\", i)) if p >= 0]
                end = min(ends or [len(text)])
                i = end + (1 if text.startswith("\x07", end) else 2)
                continue
            i += 2
            continue
        if ch == "\r":
            x = 0
        elif ch == "\n":
            y += 1
        elif ch >= " ":
            w = width_of(ch)
            if w == 0 and x > 0:
                prev = grid.get((x - 1, y))
                if prev:
                    grid[x - 1, y] = (prev[0] + ch, prev[1], prev[2])
            elif 0 <= y < rows and 0 <= x < columns:
                grid[x, y] = (ch, fg, bg)
                if w == 2 and x + 1 < columns:
                    grid[x + 1, y] = ("", fg, bg)
                x += w
        i += 1
    return grid


def group_mirror(env, work, x, binary):
    probe = Probe(binary, env, work, ["--mirror", "--size", "100x30"], tty=True)
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    # Wait for the terminal to show the same frame.
    end = time.monotonic() + 60
    grid = {}
    while time.monotonic() < end:
        probe.pump(0.1)
        grid = screen(bytes(probe.terminal))
        if grid.get((0, 0), (" ",))[0] == "G" and grid.get((7, 0), (" ",))[0] == "t":
            break
    check("mirror: the terminal shows the scene", grid.get((0, 0), ("",))[0] == "G", probe.terminal[-200:])
    wait_paint(probe, 1)
    time.sleep(0.5)
    picture = x.capture(window)
    check("mirror: the window is 100x30 cells at scale 1", (picture.width, picture.height) == (900, 570), (picture.width, picture.height))
    geo = Geometry(picture.width, picture.height, 100, 30, fit=True)
    differ, cells = [], 0
    for y in range(30):
        for cx in range(100):
            if (cx, y) in SPECIAL:
                continue
            _, _, bg = grid[cx, y]
            cells += 1
            if bg is None or geo.corner(picture, cx, y) != bg:
                differ.append(((cx, y), geo.corner(picture, cx, y), bg))
    check("mirror: the background of %d cells is what the terminal shows, exactly" % cells, not differ, differ[:6])
    for (cx, cy) in [(0, 5), (0, 2), (1, 2), (0, 7), (1, 7), (2, 7)]:
        _, fg, bg = grid[cx, cy]
        # The wide glyph's two cells are judged over the whole cell: its ink, or the box drawn where no font has
        # it, may reach a corner.
        shown = bg is not None and (geo.ground(picture, cx, cy, fg, bg) if cy == 2 and fg is not None else geo.corner(picture, cx, cy) == bg)
        check("mirror: the special cell (%d, %d) has the terminal's background" % (cx, cy), shown,
              (geo.corner(picture, cx, cy), bg))
    _, fg, _ = grid[1, 5]
    check("mirror: a full block with a translucent foreground is the terminal's flattened foreground",
          fg is not None and geo.at(picture, 1, 5, 0.5, 0.5) == fg, (geo.at(picture, 1, 5, 0.5, 0.5), fg))
    geometry_checks(picture, geo, "mirror")
    check("mirror: the terminal's glyphs are the frame's", [grid[i, 0][0] for i in range(8)] == list("GTK host"), [grid[i, 0][0] for i in range(8)])

    # A window of another shape shows the whole frame letterboxed in the matte.
    left, top, width, height = x.geometry(window)
    x.resize(window, 1200, 570)
    picture = wait_shape(x, window, 1200, lambda p: p.pixel(10, 100) == (8, 8, 8) and p.pixel(150, 5) == grid[0, 0][2])
    geo = Geometry(picture.width, picture.height, 100, 30, fit=True)
    check("mirror: a wider window is letterboxed: the bars are the matte", picture.pixel(10, 100) == (8, 8, 8) and picture.pixel(picture.width - 10, 100) == (8, 8, 8),
          (picture.pixel(10, 100), picture.width))
    check("mirror: and the frame is centred: its first cell starts at the bar's edge (x=%d)" % geo.box(0, 0)[0], geo.box(0, 0)[0] == 150 and geo.corner(picture, 0, 0) == grid[0, 0][2] and picture.pixel(149, 5) == (8, 8, 8), (geo.box(0, 0), geo.corner(picture, 0, 0)))
    check("mirror: the frame is still the terminal's: cell (40, 20)", geo.corner(picture, 40, 20) == grid[40, 20][2], (geo.corner(picture, 40, 20), grid[40, 20]))
    x.resize(window, 900, 570)
    # The click below is for a cell of the frame as it is drawn at this width, where it begins at the window's edge.
    wide = Geometry(900, 570, 100, 30, fit=True)
    wait_shape(x, window, 900, lambda p: all(wide.corner(p, cx, 20) == grid[cx, 20][2] for cx in range(0, 100, 7)))
    left, top, width, height = x.geometry(window)
    x.focus(window)

    # Both at once: a click in the window and a key in the terminal reach the one tree.
    start = len(probe.lines)
    x.move(left + 5 * CELL_W + 4, top + 4 * CELL_H + 4)
    x.button(1, True)
    probe.settle()
    probe.settle()
    x.button(1, False)
    os.write(probe.master, b"z")
    line = probe.wait("E key 122", 60, start)
    probe.settle()
    events = probe.events(start)
    check("mirror: a click in the window reaches the tree with the window's pointer", "E down id %d x 5 y 4 button 1 pressed 1" % POINTER in events, events)
    check("mirror: a key typed in the terminal reaches the same tree", line is not None, events)
    check("mirror: the window's release comes up", any(e.startswith("E up id %d" % POINTER) for e in events), events)
    check("the probe exits 0", probe.finish() == 0)


def group_lifetime(env, work, x, binary):
    # 1. A slow application: the window must still paint.
    for args, label in ((["--slow", "50000"], "poll loop"), (["--glib", "--slow", "50000"], "GLib loop at G_PRIORITY_DEFAULT_IDLE")):
        probe = Probe(binary, env, work, ["--size", "40x12"] + args, name="slow")
        window = open_window(x, probe)
        if window:
            before = probe.stats()
            end = time.monotonic() + 90
            stats = before
            while time.monotonic() < end:
                stats = probe.stats()
                if stats["paints"] >= before["paints"] + 5 and stats["presents"] >= 5:
                    break
                time.sleep(0.2)
            check("slow application (%s, 50 ms an update): the window keeps painting" % label,
                  stats["paints"] >= before["paints"] + 5, (before, stats))
        check("the slow probe exits 0", probe.finish() == 0)
    # What the priority is for: a source at G_PRIORITY_DEFAULT that is always ready starves
    # GTK's painting. Reported, not asserted: it shows what the header's advice prevents.
    probe = Probe(binary, env, work, ["--size", "40x12", "--glib-default", "--slow", "20000"], name="slowdefault")
    if probe.wait("READY", 60):
        time.sleep(3)
        print("     (observation) a GLib loop stepping at G_PRIORITY_DEFAULT with a 20 ms update, after 3 s: %s" % probe.stats())
    probe.finish()

    # 2. The press the terminal cancelled: the later release is not delivered, and the run goes on.
    for focus, label in ((True, "the terminal asked for focus reports"), (False, "no focus reports")):
        probe = Probe(binary, env, work, ["--mirror", "--size", "100x30"] + (["--report-focus"] if focus else []), tty=True, name="focus")
        window = open_window(x, probe)
        if not window:
            probe.finish()
            continue
        left, top, _, _ = x.geometry(window)
        x.focus(window)
        point = (left + 5 * CELL_W + 4, top + 4 * CELL_H + 4)
        x.move(*point)
        start = len(probe.lines)
        x.button(1, True)
        probe.wait(lambda s: s.startswith("E down"), 60, start)
        os.write(probe.master, b"\x1b[O")              # the terminal lost focus
        time.sleep(1.0)
        probe.settle()
        mark = len(probe.lines)
        x.button(1, False)
        x.key("k")                                    # a marker: events arrive in order
        probe.wait("E key 107", 60, mark)
        probe.settle()
        after = probe.lines[mark:]
        ups = [l for l in after if l.startswith("E up")]
        cancelled = any(l.startswith("E cancel id %d" % POINTER) for l in probe.lines[start:mark]) or \
            any(l.startswith("E hostcancel") for l in probe.lines[start:mark])
        if focus:
            check("a press, then the terminal loses focus (%s): the tree cancels the press" % label, cancelled, probe.lines[start:mark])
            check("the release of the cancelled press is not delivered (%s)" % label, not ups, after)
            # The tree refuses a release it holds no press for; a host that sent it anyway would count a dropped
            # event and cancel the pointer again, so neither may show after the release.
            dropped = [int(l.split("dropped")[1].split()[0]) for l in after if l.startswith("S ") and "dropped" in l]
            check("nor is it sent to the tree and refused (%s)" % label,
                  not any(d for d in dropped) and not any(l.startswith(("E cancel", "E hostcancel")) for l in after), after)
        else:
            check("with %s the terminal's focus-out is ignored and the press stands" % label, not cancelled, probe.lines[start:mark])
            check("and its release is delivered (%s)" % label, len(ups) == 1, after)
        check("the run goes on after the release (%s)" % label, probe.proc.poll() is None and not any(l.startswith("S result") and not l.startswith("S result 0") for l in probe.lines),
              probe.lines[-5:])
        mark = len(probe.lines)
        x.button(1, True), x.button(1, False)
        probe.settle(), probe.settle()
        check("a new press and release still work (%s)" % label,
              any(l.startswith("E down") for l in probe.lines[mark:]) and any(l.startswith("E up") for l in probe.lines[mark:]), probe.lines[mark:])
        check("the probe exits 0 (%s)" % label, probe.finish() == 0)

    # 3. Closing, then destroying, the host from a handler for the window's own input.
    for command, label in (("hold-close CLOSE", "close"), ("hold-close DESTROY", "destroy")):
        probe = Probe(binary, env, work, ["--size", "40x12"], name="handler")
        window = open_window(x, probe)
        if not window:
            probe.finish()
            continue
        x.focus(window)
        probe.ask(command, "HOLD")
        start = len(probe.lines)
        x.key("a")
        marker = "A close-from-handler 0" if label == "close" else "A destroy-from-handler"
        line = probe.wait(marker, 60, start)
        check("a handler for the window's key calls %s: it returns, the step finishes" % label, line is not None, probe.lines[start:])
        if label == "close":
            check("the window closes at the end of that step", probe.wait(lambda s: s.startswith("S ") and "closed 1" in s, 60, start) is not None and x.gone(), probe.lines[start:])
        else:
            check("the host is freed after that step returned", probe.wait("S destroyed-in-step", 60, start) is not None and x.gone(), probe.lines[start:])
        check("the probe exits 0 (%s from a handler)" % label, probe.finish() == 0)


def group_speed(env, work, x, binary, seconds, server_pid, extra=()):
    probe = Probe(binary, env, work, ["--size", "200x56", "--scene", "sky", *extra])
    window = open_window(x, probe)
    if window:
        first = probe.stats()
        def server_cpu():
            fields = open("/proc/%d/stat" % server_pid).read().rsplit(")", 1)[1].split()
            return (int(fields[11]) + int(fields[12])) * 1000.0 / os.sysconf("SC_CLK_TCK")
        server0 = server_cpu()
        cpu0 = int(probe.ask("cpu", "CPU").split()[1])
        profiler = None
        if os.environ.get("GTK_HOST_PERF"):      # a developer's profile of the speed run: perf report -i FILE
            profiler = subprocess.Popen(["perf", "record", "-F", "499", "-g", "-p", str(probe.proc.pid), "-o", os.environ["GTK_HOST_PERF"]],
                                        stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
        time.sleep(seconds)
        if profiler:
            profiler.send_signal(signal.SIGINT)
            profiler.wait()
        last = probe.stats()
        cpu1 = int(probe.ask("cpu", "CPU").split()[1])
        server1 = server_cpu()
        bench = probe.ask("bench 30", "BENCH")
        done = max(1, last["paints"] - first["paints"])
        print("     the X server's CPU time: %.1f ms per painted frame" % ((server1 - server0) / done))
        print("     the probe's CPU time: %.1f ms per painted frame (tree and host together)" % ((cpu1 - cpu0) / done / 1000.0))
        print("     the tree alone (tick and publish, no window): %s ms of wall time, %s ms of CPU time a frame" %
              tuple(("%.1f" % (int(v) / 1000.0) for v in bench.split()[2:4])) if bench else "?")
        elapsed = (last["last"] - first["last"]) / 1e6 if last["last"] > first["last"] else 0
        paints = last["paints"] - first["paints"]
        rate = paints / elapsed if elapsed else 0
        loadavg = open("/proc/loadavg").read().split()[:3] if os.path.exists("/proc/loadavg") else []
        _, _, w, h = x.geometry(window)
        print("     copying a frame for the window: %.1f ms a present" % ((last["present_us"] - first["present_us"]) / max(1, last["presents"] - first["presents"]) / 1000.0))
        print("SPEED window %dx%d pixels, %s cells: %d paints in %.2f s = %.1f frames per second; "
              "mean paint %.1f ms; presents %d; frame ticks %d; load average %s" %
              (w, h, (extra[extra.index("--size") + 1] if "--size" in extra else "200x56"), paints, elapsed, rate, (last["paint_us"] - first["paint_us"]) / max(1, paints) / 1000.0,
               last["presents"] - first["presents"], last["ticks"] - first["ticks"], " ".join(loadavg)))
        check("speed: the animated window paints repeatedly", paints >= 1 and last["presents"] > first["presents"], (first, last))
        cost = ((last["present_cpu"] - first["present_cpu"]) + (last["paint_cpu"] - first["paint_cpu"])) / done
        print("     the host's own cost: %.2f ms of processor time per painted frame (copying %.2f, painting %.2f)" %
              (cost / 1000.0, (last["present_cpu"] - first["present_cpu"]) / done / 1000.0, (last["paint_cpu"] - first["paint_cpu"]) / done / 1000.0))
        # What the assertion below bounds: the host's own cost of a painted frame, that is the processor time of the
        # stepping thread spent copying the frame for the window (present_cpu) and inside the window's draw
        # (paint_cpu), per painted frame, at 200x56 cells. 16667 us is one frame at 60 frames a second. It is not a
        # frame rate: it leaves out the tree's tick and publish, the X server, the compositor and the display, and
        # it says nothing about how often frames are shown. The counters are the thread's processor time, not the
        # wall clock, so a busy machine does not move them much.
        # A budget is a statement about a build that is optimised and not sanitised: any other build reports the cost
        # only, except where ARGAND_GTK_REQUIRE_OPTIMIZED is set (the CI step that exists to hold the budget), where
        # an unoptimised or sanitised build is a failure and the assertion cannot be skipped by a configuration slip.
        build = probe.ask("build", "BUILD")
        if build == "BUILD optimized":
            check("speed: the host's own cost per frame (paint and present, processor time) is under the 16.7 ms frame budget", 0 < cost < 16667, cost)
        elif os.environ.get("ARGAND_GTK_REQUIRE_OPTIMIZED"):
            check("speed: the build is optimised and not sanitised, as ARGAND_GTK_REQUIRE_OPTIMIZED requires", False, build)
        else:
            print("     (the build is not optimised: the cost is reported, and not held to the 16.7 ms frame budget)")
    check("the probe exits 0", probe.finish() == 0)


def group_speed_session(binary, seconds, extra=()):
    """The speed group on the display the session has: one window, measured, closed. Run by hand."""
    env = dict(os.environ, TERM="xterm-256color", COLORTERM="truecolor")
    for name in ("GDK_BACKEND", "GSK_RENDERER", "GDK_DEBUG", "GTK_A11Y", "NO_AT_BRIDGE", "GSETTINGS_BACKEND"):
        env.pop(name, None)       # GTK's own choices: the session's backend and the default renderer
    if not (env.get("WAYLAND_DISPLAY") or env.get("DISPLAY")):
        print("SKIP: no display in this session")
        return SKIP
    work = tempfile.mkdtemp(prefix="gtk-host-session-", dir=os.environ.get("TMPDIR") or tempfile.gettempdir())
    try:
        size = extra[extra.index("--size") + 1] if "--size" in extra else "200x56"
        probe = Probe(binary, env, work, ["--size", size, "--scene", "sky", *extra], name="session")
        if not check("the probe opened a window", probe.wait("READY", 120) is not None, probe.lines[-3:]):
            probe.finish()
            return 1
        # The first paint: the window is on the screen and drawn.
        end = time.monotonic() + 60
        while time.monotonic() < end and probe.stats().get("paints", 0) < 2:
            time.sleep(0.1)
        first = probe.stats()
        time.sleep(seconds)
        last = probe.stats()
        paints = last["paints"] - first["paints"]
        elapsed = (last["last"] - first["last"]) / 1e6 if last["last"] > first["last"] else 0
        columns, rows = (int(v) for v in size.split("x"))
        done = max(1, paints)
        cost = ((last["present_cpu"] - first["present_cpu"]) + (last["paint_cpu"] - first["paint_cpu"])) / done
        print("     the host's own cost: %.2f ms of processor time per painted frame" % (cost / 1000.0))
        print("SPEED window %dx%d pixels (logical), %s cells: %d paints in %.2f s = %.1f frames per second; "
              "mean paint %.1f ms; presents %d; frame ticks %d; session display %s, default renderer" %
              (columns * CELL_W, rows * CELL_H, size, paints, elapsed, paints / elapsed if elapsed else 0,
               (last["paint_us"] - first["paint_us"]) / done / 1000.0, last["presents"] - first["presents"],
               last["ticks"] - first["ticks"], env.get("WAYLAND_DISPLAY") or env.get("DISPLAY")))
        check("speed: the animated window paints repeatedly", paints >= 1)
        if probe.ask("build", "BUILD") == "BUILD optimized":     # the same bound as group_speed's: the host's own paint plus present time
            check("speed: the host's own cost per frame is under the 16.7 ms frame budget", 0 < cost < 16667, cost)
        else:
            print("     (the build is not optimised: the cost is reported, and not held to the 16.7 ms frame budget)")
        check("the probe exits 0", probe.finish() == 0)
        return 1 if failures else 0
    finally:
        shutil.rmtree(work, ignore_errors=True)


def held_quiet(probe, since, seconds=30):
    """The probe has stepped through what piled up while it was paused."""
    return probe.wait(lambda s: s.startswith("S result") and " input " in s, seconds, since)


def group_queue(env, work, x, binary):
    """Finding: with the queue full, an event that ends something must not be dropped."""
    probe = Probe(binary, env, work, ["--size", "40x12", "--queue", "4", "--key-release"])
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    left, top, _, _ = x.geometry(window)
    x.focus(window)
    cell = lambda cx, cy: (left + cx * CELL_W + CELL_W // 2, top + cy * CELL_H + CELL_H // 2)
    x.move(*cell(5, 4))
    probe.settle()
    # 1. A button held while a burst of keys fills the queue, then released.
    start = len(probe.lines)
    probe.send("pause 2500")
    probe.wait("PAUSED", 30, start)
    x.button(1, True)
    x.key_edge("k", True)
    for _ in range(10):
        x.key("a", sync=False)
    x.button(1, False)
    x.key_edge("k", False)
    held_quiet(probe, start)
    probe.settle()
    events = probe.events(start)
    check("queue: the release of a button held while the queue filled is delivered", any(e.startswith("E up id %d" % POINTER) and "button 1" in e for e in events), events)
    check("queue: the release of a key held while the queue filled is delivered", "E key 107 mods 0 state 2" in events, events)
    start = len(probe.lines)
    x.button(1, True)
    x.button(1, False)
    probe.settle()
    probe.settle()
    events = probe.events(start)
    check("queue: the next press of that button is delivered, and no move reports a drag", any(e.startswith("E down") and "pressed 1" in e for e in events) and
          any(e.startswith("E up") for e in events), events)
    probe.send("pause 1")
    # 2. Focus lost with the queue full still cancels the held pointer.
    x.move(*cell(6, 4))
    probe.settle()
    start = len(probe.lines)
    probe.send("pause 2500")
    probe.wait("PAUSED", 30, start)
    x.button(1, True)
    for _ in range(10):
        x.key("a", sync=False)
    x.unfocus()
    held_quiet(probe, start)
    probe.settle()
    events = probe.events(start)
    check("queue: a focus loss with the queue full still cancels the pointer", any(e.startswith("E cancel id %d" % POINTER) for e in events), events)
    x.button(1, False)
    check("the probe exits 0", probe.finish() == 0)
    # 3. An ending event the ring could not grow to keep. The ring holds 64 events and doubles at the 65th: a press, a
    # held key and sixty-two more events fill it, and then the release of each is refused for want of memory. The tree
    # must be let go of what it holds, and after the queue is delivered: letting go first finds nothing held (the press
    # is still in the queue) and the press that follows is held for good.
    probe = Probe(binary, env, work, ["--size", "40x12", "--queue", "100", "--pump-limit", "1000", "--key-release"], name="growth")
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    left, top, _, _ = x.geometry(window)
    x.focus(window)
    x.move(*cell(5, 4))
    probe.settle()
    armed = probe.ask("fail-queue-growth 2", "F ")
    if armed != "F armed 2":
        print("     (skipped: the probe was not built beside the host's sources: %s)" % armed)
        probe.finish()
        return
    start = len(probe.lines)
    probe.send("pause 2500")
    probe.wait("PAUSED", 30, start)
    x.button(1, True)
    x.key_edge("k", True)
    for _ in range(31):
        x.key("a", sync=False)                 # a press and a release: 62 events in all, 64 with the two above
    x.button(1, False)
    x.key_edge("k", False)
    held_quiet(probe, start)
    probe.settle()
    lines = probe.lines[start:]
    events = [l for l in lines if l.startswith("E ")]
    refused = [l for l in lines if l.startswith("F allocation")]
    check("queue: the ring could not grow for the release of the button and of the key (the failure this needs)", len(refused) == 2, refused)
    downs = [i for i, e in enumerate(events) if e.startswith("E down")]
    cancels = [i for i, e in enumerate(events) if e.startswith("E cancel id %d" % POINTER)]
    check("queue: the press that was delivered is cancelled after it, not before it", downs and cancels and cancels[-1] > downs[0], events[:4] + events[-4:])
    check("queue: the key that was pressed and never released is released", "E key 107 mods 0 state 2" in events, events[-6:])
    start = len(probe.lines)
    x.button(1, True)
    x.button(1, False)
    probe.settle()
    probe.settle()
    events = probe.events(start)
    check("queue: nothing stays held: the next press is a press of one button, and its release comes", any(e.startswith("E down") and "pressed 1" in e for e in events) and
          any(e.startswith("E up") and "pressed 0" in e for e in events), events)
    check("the probe exits 0", probe.finish() == 0)
    # 3b. Focus lost while the ring cannot grow, with two keys held. The ring is full (two held keys and sixty-two more
    # events), so the focus loss and the release of each held key need it to grow, and it cannot. A key whose release
    # found no room must stay on the host's list of held keys, so the step lets go of it: forgotten there, it is held
    # by the tree for good.
    probe = Probe(binary, env, work, ["--size", "40x12", "--queue", "100", "--pump-limit", "1000", "--key-release"], name="growth-focus")
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    x.focus(window)
    probe.settle()
    armed = probe.ask("fail-queue-growth 3", "F ")
    if armed != "F armed 3":
        print("     (skipped: the probe was not built beside the host's sources: %s)" % armed)
        probe.finish()
        return
    start = len(probe.lines)
    probe.send("pause 2500")
    probe.wait("PAUSED", 30, start)
    x.key_edge("k", True)
    x.key_edge("j", True)
    for _ in range(31):
        x.key("a", sync=False)                 # a press and a release: 62 events in all, 64 with the two above
    x.unfocus()
    held_quiet(probe, start)
    probe.settle()
    lines = probe.lines[start:]
    events = [l for l in lines if l.startswith("E ")]
    refused = [l for l in lines if l.startswith("F allocation")]
    check("queue: the ring could not grow when the focus was lost (the failure this needs)", len(refused) >= 2, refused)
    check("queue: both keys held when the focus was lost are released, though the queue had no room for their releases",
          "E key 107 mods 0 state 2" in events and "E key 106 mods 0 state 2" in events, events[-6:])
    x.key_edge("k", False)
    x.key_edge("j", False)
    check("the probe exits 0", probe.finish() == 0)
    # 4. A press the queue refuses is not held: its release, which the queue keeps, would arrive for a key the tree never saw pressed.
    probe = Probe(binary, env, work, ["--size", "40x12", "--queue", "4", "--key-release"], name="refused")
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    x.focus(window)
    probe.settle()
    start = len(probe.lines)
    probe.send("pause 2500")
    probe.wait("PAUSED", 30, start)
    x.key("a", sync=False)
    x.key("a", sync=False)                     # four events: the queue is at its limit
    x.key("j", sync=False)                     # the press is refused; the release is an ending event and is kept
    x.sync()
    held_quiet(probe, start)
    probe.settle()
    events = probe.events(start)
    check("queue: a press the full queue refused is not delivered, and its release is not delivered alone", not any(e.startswith("E key 106 ") for e in events), events)
    check("queue: what the queue kept is delivered", events.count("E key 97 mods 0 state 0") == 2 and events.count("E key 97 mods 0 state 2") == 2, events)
    check("the probe exits 0", probe.finish() == 0)


def group_idle(env, work, x, binary):
    """Finding: a window with nothing to show must not wake at the display's rate."""
    probe = Probe(binary, env, work, ["--size", "40x12", "--scene", "idle"])
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    probe.settle()
    first = probe.stats()
    time.sleep(5.0)
    last = probe.stats()
    steps, ticks = last["steps"] - first["steps"], last["ticks"] - first["ticks"]
    print("     (observation) a far-off deadline for 5 s: %d steps, %d frame clock ticks" % (steps, ticks))
    # The upper bounds alone are met by a host that never wakes at all: the scene's own update, due every 2 s, must have run.
    check("idle: the scene's update, due every 2 s, runs in 5 s (the host wakes for it)", last["updates"] - first["updates"] >= 1, (first, last))
    check("idle: a caret that blinks every 2 s does not keep the frame clock running", ticks <= 6, (first, last))
    check("idle: the loop does not step at the display's rate", steps <= 40, (first, last))
    # A step after which the tree shows the generation the window has already is not read (the tree's damage).
    unread = last["unread"] - first["unread"]
    print("     (observation) %d of those steps found the frame the window shows already, and %d rows were kept in all" % (unread, last["rows_kept"]))
    check("idle: a step with no new frame does not read the frame", unread >= 1 and unread <= steps, (first, last))
    check("the probe exits 0", probe.finish() == 0)


def group_paint(env, work, x, binary):
    """What the window draws again, and the options that pace it."""
    probe = Probe(binary, env, work, ["--size", "40x12"])
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    probe.settle()
    wait_content(x, window, Geometry(360, 228, 40, 12, fit=False), (39, 11), base(39, 11))
    probe.settle()
    first = probe.stats()
    # Twelve rows once the tree has a size, and the single band the window drew before it had one (13 on every run
    # here, in both builds). A host that draws any row twice, or draws what it has already drawn, exceeds that.
    check("paint: the first paint drew every row of cells and nothing twice (12 rows, and the one band drawn before the tree had a size)", 12 <= first["bands"] <= 12 + 1, first)
    check("the probe exits 0", probe.finish() == 0)
    # A scene that changes one row only (its last): each paint draws one row and reuses the others.
    probe = Probe(binary, env, work, ["--size", "40x12", "--slow", "100"], name="onerow")
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    probe.settle()
    first = probe.stats()
    time.sleep(1.5)
    mid = probe.stats()
    probe.ask("freeze", "FROZEN")
    # Until the window has drawn the last of it: the paints stop.
    end, seen = time.monotonic() + 30, -1
    while time.monotonic() < end:
        mid = probe.stats()
        if mid["paints"] == seen and mid["steps"] > 0:
            break
        seen = mid["paints"]
        time.sleep(0.4)
    paints, bands = mid["paints"] - first["paints"], mid["bands"] - first["bands"]
    check("paint: a scene that changes one row draws about one row a paint, not twelve", paints >= 3 and bands <= 2 * paints, (paints, bands))
    partial = x.capture(window)
    # The same window drawn again from nothing: made smaller by a row and put back, every row is new.
    left, top, width, height = x.geometry(window)
    x.resize_window(window, width, height + 19)
    probe.settle()
    x.resize_window(window, width, height)
    probe.settle()
    wait_content(x, window, Geometry(360, 228, 40, 12, fit=False), (39, 10), base(39, 10))
    probe.settle()
    last = probe.stats()
    check("paint: a resize draws every row again", last["bands"] - mid["bands"] >= 12, (mid["bands"], last["bands"]))
    full = x.capture(window)
    differ = [(i // 4 % full.width, i // 4 // full.width) for i in range(0, min(len(full.data), len(partial.data)), 4)
              if full.data[i:i + 4] != partial.data[i:i + 4]] if (full.width, full.height) == (partial.width, partial.height) else "size"
    check("paint: the rows drawn again look as the rows that were reused", differ == [], differ[:8] if differ else differ)
    check("the probe exits 0", probe.finish() == 0)

    # A device scale of 2 (GDK_SCALE): the window has twice the pixels, the same cells, and glyphs of the same colour.
    doubled = dict(env, GDK_SCALE="2")
    probe = Probe(binary, env=doubled, work=work, args=["--size", "40x12"], name="doubled")
    window = open_window(x, probe)
    if window:
        picture, end = None, time.monotonic() + 60
        while time.monotonic() < end:
            picture = x.capture(window)
            if picture and picture.width >= 720 and picture.pixel(18 * 39 + 2, 38 * 11 + 2) == base(39, 11):
                break
            time.sleep(0.1)
        check("scale: with GDK_SCALE=2 the window has twice the device pixels (720x456)", (picture.width, picture.height) == (720, 456), (picture.width, picture.height))
        glyph = sum(1 for yy in range(0, 38) for xx in range(0, 18) if all(abs(a - b) <= 24 for a, b in zip(picture.pixel(xx, yy), (250, 250, 230))))
        check("scale: the glyph is drawn at the device scale, in the foreground colour", glyph >= 4, glyph)
        check("scale: a cell is 18x38 device pixels of one colour", picture.pixel(18 * 39 + 2, 38 * 11 + 2) == base(39, 11) and
              picture.pixel(18 * 39 + 15, 38 * 11 + 35) == base(39, 11), (picture.pixel(18 * 39 + 2, 38 * 11 + 2), base(39, 11)))
    check("the doubled probe exits 0", probe.finish() == 0)

    # The options that pace the loop.
    probe = Probe(binary, env, work, ["--size", "40x12", "--scene", "flow", "--frame-interval", "250000"], name="paced")
    window = open_window(x, probe)
    if window:
        probe.settle()
        a = probe.stats()
        time.sleep(2.0)
        b = probe.stats()
        presents = b["presents"] - a["presents"]
        check("option: a frame interval of 250 ms limits a flowing scene to a few frames a second", 1 <= presents <= 12, presents)
    check("the paced probe exits 0", probe.finish() == 0)
    probe = Probe(binary, env, work, ["--size", "40x12", "--scene", "flow", "--pump-limit", "1"], name="pumped")
    window = open_window(x, probe)
    if window:
        x.focus(window)
        start = len(probe.lines)
        for _ in range(60):
            x.key("a", sync=False)
        x.sync()
        end = time.monotonic() + 30
        while time.monotonic() < end and sum(1 for l in probe.lines[start:] if l == "E text a") < 60:
            probe.pump(0.1)
        n = sum(1 for l in probe.lines[start:] if l == "E text a")
        check("option: a pump limit of one still delivers every key, a step at a time", n == 60, n)
        # What the limit bounds is the iterations of GLib's loop in one step: with a source that is always ready, a
        # host that ignores it runs the source many times a step. (One source run to a step, and no more.)
        # The probe reports the source's runs and its own steps in one answer. Two questions a moment apart
        # would count different moments, and this loop never waits: it takes thousands of steps a second.
        def busy():
            parts = probe.ask("busy", "BUSY").split()
            return int(parts[1]), int(parts[3])
        busy()
        probe.settle()
        runs_a, steps_a = busy()
        time.sleep(1.0)
        runs_b, steps_b = busy()
        steps, runs = steps_b - steps_a, runs_b - runs_a
        check("option: a pump limit of one lets an always-ready source run once in a step, not for ever in one", steps >= 20 and 1 <= runs <= steps + 2, (steps, runs))
    check("the pumped probe exits 0", probe.finish() == 0)
    probe = Probe(binary, env, work, ["--size", "40x12", "--scene", "idle", "--idle-interval", "100000"], name="idled")
    window = open_window(x, probe)
    if window:
        probe.settle()
        a = probe.stats()
        time.sleep(5.0)
        b = probe.stats()
        check("option: an idle interval of 100 ms still wakes the loop for an update 2 s away, not for each frame",
              b["updates"] - a["updates"] >= 1 and b["ticks"] - a["ticks"] <= 12 and b["steps"] - a["steps"] <= 60, (a, b))
    check("the idle probe exits 0", probe.finish() == 0)


def group_extra(env, work, x, binary):
    """Smaller findings, each with the input that shows it."""
    probe = Probe(binary, env, work, ["--size", "40x12", "--key-release"])
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    left, top, _, _ = x.geometry(window)
    x.focus(window)
    cell = lambda cx, cy: (left + cx * CELL_W + CELL_W // 2, top + cy * CELL_H + CELL_H // 2)

    def sent(action):
        start = len(probe.lines)
        action()
        probe.settle()
        probe.settle()
        return probe.events(start)

    # A second button pressed while one is held.
    x.move(*cell(5, 4))
    probe.settle()
    events = sent(lambda: (x.button(1, True), x.button(3, True), x.button(3, False), x.button(1, False)))
    check("pointer: a second button pressed while one is held is its own press",
          "E down id %d x 5 y 4 button 1 pressed 1" % POINTER in events and "E down id %d x 5 y 4 button 4 pressed 5" % POINTER in events and
          "E up id %d x 5 y 4 button 4 pressed 1" % POINTER in events and "E up id %d x 5 y 4 button 1 pressed 0" % POINTER in events, events)
    # The wheel is where the pointer is, not where the last motion event was.
    x.move(*cell(20, 4))
    probe.settle()
    x.move_window(window, left + 90, top)
    events = sent(lambda: (x.button(5, True), x.button(5, False)))
    check("wheel: the cell is the one under the pointer after the window moved under it (no motion since)",
          any(e.startswith("E wheel x 10 y 4 dx 0 dy 1") for e in events), events)
    x.move_window(window, left, top)
    # A key held when the window loses the focus gets its release.
    x.focus(window)
    events = sent(lambda: x.key_edge("b", True))
    events = sent(lambda: x.unfocus())
    check("keyboard: a key held when the focus is lost gets its release", "E key 98 mods 0 state 2" in events, events)
    # The key is let go of at the server now, while no window has the focus, so the window never sees it go. Left
    # down, the server repeats it, and once the window has the focus again each repeat is a press the host is
    # right to record: on a busy machine the focus comes back after the repeats have begun (0.66 seconds after
    # the press), and the check below then finds that key released a second time.
    x.key_edge("b", False)
    # Two keys at once, and where they are.
    x.focus(window)
    start = len(probe.lines)
    sent(lambda: (x.key_edge("w", True), x.key_edge("d", True), x.key_edge("w", False), x.key_edge("d", False)))
    held = [line for line in probe.lines[start:] if line.startswith("H")]
    # (A repeat of the second key may stand between them.)
    check("keyboard: the keys that are down are known together, with their places",
          "H 119 at 119 100 at 100" in held and held[-2:] == ["H 100 at 100", "H"], held)
    # A key is released as the key that was pressed: Shift+1 is "!", Shift is let go of first, and the 1 is released.
    x.focus(window)
    events = sent(lambda: (x.key_edge("Shift_L", True), x.key_edge("1", True), x.key_edge("Shift_L", False), x.key_edge("1", False)))
    check("keyboard: Shift+1, with Shift released first, is pressed and released as the same key", "E key 33 mods 0 state 0" in events and "E key 33 mods 0 state 2" in events, events)
    check("keyboard: the key it types after Shift is not released without a press", not any(e.startswith("E key 49 ") for e in events), events)
    events = sent(lambda: x.unfocus())
    check("keyboard: nothing is left held for the focus loss to release", not any(e.startswith("E key") for e in events), events)
    x.focus(window)
    # The toplevel taken down by someone else.
    start = len(probe.lines)
    probe.send("kill-window")
    probe.wait("KILLED", 30, start)
    probe.settle()
    closed = probe.wait(lambda s: s.startswith("S result") and "closed 1" in s, 30, start)
    check("lifetime: a toplevel destroyed by someone else is reported as closed, and the process lives", closed is not None and probe.proc.poll() is None, probe.lines[start:])
    check("the probe exits 0", probe.finish() == 0)


def group_text(env, work, x, binary):
    """Input methods and paste: what the terminal and web hosts take, the window takes."""
    probe = Probe(binary, env, work, ["--size", "40x12", "--paste-limit", "100"])
    window = open_window(x, probe)
    if not window:
        probe.finish()
        return
    x.focus(window)
    dead, compose, cyr = 200, 201, 202
    x.bind(dead, "dead_acute")
    x.bind(compose, "Multi_key")
    x.bind(cyr, "Cyrillic_es", "Cyrillic_ES", "c", "C")   # the layout in use types Cyrillic; its second group is Latin

    def sent(action):
        start = len(probe.lines)
        action()
        probe.settle()
        probe.settle()
        return probe.events(start)

    events = sent(lambda: (x.key(dead), x.key("e")))
    check("text: a dead key then a letter arrives as the composed text", "E text \u00e9" in events, events)
    check("text: the dead key itself is not a key", not any(e.startswith("E key") and e != "E key 101 mods 0 state 0" for e in events), events)
    events = sent(lambda: (x.key(compose), x.key("o"), x.key("c")))
    check("text: a compose sequence arrives as the composed text", "E text \u00a9" in events, events)
    events = sent(lambda: x.key("a"))
    check("text: a plain key is one key and its own text, once", events.count("E text a") == 1 and "E key 97 mods 0 state 0" in events, events)
    events = sent(lambda: x.key(cyr, ["Control_L"]))
    check("keyboard: Ctrl and a key of another script is the Latin key of the same keycode", "E key 99 mods 4 state 0" in events, events)
    # Paste: the clipboard, the primary selection, the chords, the limit. The text arrives after several turns of
    # GLib's loop (the read is asynchronous), so each check waits for what it expects, or for the step that counts a refusal.
    def until(action, wanted, seconds=60):
        start = len(probe.lines)
        action()
        probe.wait(wanted, seconds, start)
        probe.settle()
        return probe.events(start), [l for l in probe.lines[start:] if l.startswith("S result")]

    def paste_line(prefix):
        return lambda l: l.startswith("E paste " + prefix)

    def counted(l):
        return l.startswith("S result") and " dropped 1 " in l

    probe.ask("clip hello paste", "CLIP")
    events, _ = until(lambda: probe.send("paste c"), paste_line("11 hello paste"))
    check("paste: the clipboard arrives as one paste event", events.count("E paste 11 hello paste") == 1, (events, probe.lines[-8:]))
    probe.ask("primary selected", "CLIP")
    events, _ = until(lambda: probe.send("paste p"), paste_line("8 selected"))
    check("paste: the primary selection arrives as one paste event", events.count("E paste 8 selected") == 1, events)
    events, _ = until(lambda: x.key("v", ["Control_L", "Shift_L"]), paste_line("11 hello paste"))
    check("paste: Ctrl+Shift+V pastes the clipboard and is not a key", "E paste 11 hello paste" in events and not any(e.startswith("E key") for e in events), events)
    events, _ = until(lambda: x.key("Insert", ["Shift_L"]), paste_line("11 hello paste"))
    check("paste: Shift+Insert pastes the clipboard", "E paste 11 hello paste" in events, events)
    probe.ask("clipbig 101", "CLIP")
    events, steps = until(lambda: probe.send("paste c"), counted)
    check("paste: one larger than the limit is discarded, as the decoder discards it", not any(e.startswith("E paste") for e in events), events)
    check("paste: the discarded paste is counted", any(" dropped 1 " in l for l in steps), steps[-3:])
    probe.ask("clipbig 100", "CLIP")
    events, _ = until(lambda: probe.send("paste c"), paste_line("100 "))
    check("paste: one of exactly the limit is delivered", any(e.startswith("E paste 100 ") for e in events), events)
    # The bytes as they are: a NUL is part of the text (the decoder keeps it), not the end of it.
    probe.ask("clipbytes c 6162006364", "CLIP")
    events, _ = until(lambda: probe.send("paste c"), paste_line("5 "))
    check("paste: text with a NUL in it arrives whole (5 bytes, not 2)", any(e.startswith("E paste 5 ab") for e in events), events)
    # Text that is not UTF-8 is discarded as the decoder discards it, and counted (the tree refuses it).
    probe.ask("clipbytes c ff4142", "CLIP")
    events, steps = until(lambda: probe.send("paste c"), counted)
    check("paste: text that is not UTF-8 is not delivered, and is counted", not any(e.startswith("E paste") for e in events) and any(" dropped 1 " in l for l in steps), (events, steps))
    # A limit is a limit on what is read: a clipboard that has no end is not read to it.
    probe.ask("clipendless c", "CLIP")
    events, steps = until(lambda: probe.send("paste c"), counted)
    check("paste: a clipboard with no end is discarded at the limit and counted, not read for ever", any(" dropped 1 " in l for l in steps) and not any(e.startswith("E paste") for e in events), (events, steps))
    # Text offered only as plain text that names no encoding is read the same way: a NUL kept, and no further than the limit.
    probe.ask("clipplain c 6162006364", "CLIP")
    events, _ = until(lambda: probe.send("paste c"), paste_line("5 "))
    check("paste: plain text with a NUL in it arrives whole (5 bytes, not 2)", any(e.startswith("E paste 5 ab") for e in events), events)
    probe.ask("clipendless c plain", "CLIP")
    events, steps = until(lambda: probe.send("paste c"), counted)
    check("paste: plain text with no end is discarded at the limit and counted, not read for ever",
          any(" dropped 1 " in l for l in steps) and not any(e.startswith("E paste") for e in events), (events, steps[-3:]))
    # A selection whose owner takes the request and never writes is given up after the stall time (5 s) and counted.
    probe.ask("clipstall", "CLIP")
    began = time.monotonic()
    events, steps = until(lambda: probe.send("paste c"), counted)
    waited = time.monotonic() - began
    check("paste: a clipboard that never answers is given up and counted",
          any(" dropped 1 " in l for l in steps) and not any(e.startswith("E paste") for e in events), (events, steps[-3:]))
    check("paste: it is given up after the stall time and not at once (waited %.1f s)" % waited, waited >= 4.0, waited)
    reply = probe.ask("clipunstall", "WAITING")
    check("paste: the request had reached the clipboard's owner", reply is not None and reply.strip().endswith("1"), reply)
    probe.ask("clip hello paste", "CLIP")
    events, _ = until(lambda: probe.send("paste c"), paste_line("11 hello paste"))
    check("paste: the next paste after one that was given up arrives", events.count("E paste 11 hello paste") == 1, events)
    # Shift and the middle button paste the primary selection, and the application does not see the button.
    left, top, _, _ = x.geometry(window)
    x.move(left + 5 * CELL_W + 4, top + 4 * CELL_H + 4)
    probe.settle()
    probe.ask("primary selected", "CLIP")
    events, _ = until(lambda: (x.key_edge("Shift_L", True), x.button(2, True), x.button(2, False), x.key_edge("Shift_L", False)), paste_line("8 selected"))
    check("paste: Shift and the middle button paste the primary selection and are not a click", "E paste 8 selected" in events and not any(e.startswith("E down") or e.startswith("E up") for e in events), events)
    # Copy: what is copied in the tree is on the desktop's clipboard, and nothing else is.
    probe.ask("clip from before", "CLIP")
    events = sent(lambda: x.key("c", ["Control_L", "Shift_L"]))
    check("copy: without the policy the copy key is a key", any(e.startswith("E key") for e in events) and probe.ask("clipped", "CLIPPED") == "CLIPPED from before", events)
    probe.ask("copies ", "COPIES")
    events = sent(lambda: x.key("c", ["Control_L", "Shift_L"]))
    check("copy: with nothing selected the clipboard stays", probe.ask("clipped", "CLIPPED") == "CLIPPED from before", events)
    probe.ask("copies some \u00e9 text", "COPIES")
    events = sent(lambda: x.key("c", ["Control_L", "Shift_L"]))
    reply = probe.ask("clipped", "CLIPPED")
    check("copy: a copy key puts what is selected on the clipboard", reply == "CLIPPED some \u00e9 text", (reply, events))
    reply = probe.ask("copy by the program", "COPY")
    probe.settle()
    check("copy: what the program copies goes there too", reply == "COPY 0" and probe.ask("clipped", "CLIPPED") == "CLIPPED by the program", (reply, probe.lines[-5:]))
    check("the probe exits 0", probe.finish() == 0)

    # With the chords left to the application, nothing pastes by itself, and the application sees the keys and the button.
    probe = Probe(binary, env, work, ["--size", "40x12", "--no-paste-chords"], name="nochords")
    window = open_window(x, probe)
    if window:
        x.focus(window)
        left, top, _, _ = x.geometry(window)
        x.move(left + 5 * CELL_W + 4, top + 4 * CELL_H + 4)
        probe.settle()
        probe.ask("clip hello paste", "CLIP")
        probe.ask("primary selected", "CLIP")
        events = sent(lambda: x.key("v", ["Control_L", "Shift_L"]))
        check("paste: with no_paste_chords Ctrl+Shift+V is a key and pastes nothing", any(e.startswith("E key 118") for e in events) and not any(e.startswith("E paste") for e in events), events)
        events = sent(lambda: x.key("Insert", ["Shift_L"]))
        check("paste: with no_paste_chords Shift+Insert is a key and pastes nothing", any(e.startswith("E key 1") or e.startswith("E reserved") for e in events) and not any(e.startswith("E paste") for e in events), events)
        events = sent(lambda: (x.key_edge("Shift_L", True), x.button(2, True), x.button(2, False), x.key_edge("Shift_L", False)))
        check("paste: with no_paste_chords Shift and the middle button is a click and pastes nothing",
              any(e.startswith("E down") and "button 2" in e for e in events) and not any(e.startswith("E paste") for e in events), events)
        start = len(probe.lines)
        reply = probe.ask("paste c", "PASTE")
        line = probe.wait(lambda l: l.startswith("E paste 11 hello paste"), 60, start)
        check("paste: the application can still paste on request", reply == "PASTE 0" and line is not None, probe.lines[start:])
    check("the probe exits 0", probe.finish() == 0)

    # A window that only shows (view_only) takes nothing from the clipboard.
    probe = Probe(binary, env, work, ["--size", "40x12", "--view-only"], name="viewonly")
    window = open_window(x, probe)
    if window:
        x.focus(window)
        probe.ask("clip hello paste", "CLIP")
        events = sent(lambda: (x.key("v", ["Control_L", "Shift_L"]), probe.send("paste c")))
        check("paste: a view-only window pastes nothing, by chord or on request", not any(e.startswith("E paste") for e in events), events)
    check("the probe exits 0", probe.finish() == 0)

    # A read the window has not finished when it closes: it is cancelled, delivers nothing, and what it held is given back.
    for ending in ("close", "destroy"):
        probe = Probe(binary, env, work, ["--size", "40x12"], name="inflight")
        window = open_window(x, probe)
        if window:
            x.focus(window)
            probe.ask("clipbig 60000", "CLIP")
            start = len(probe.lines)
            probe.send("paste c")
            probe.send(ending)                 # the same read of the command pipe: the paste has not been stepped
            probe.wait("CLOSED" if ending == "close" else "DESTROYED", 30, start)
            live = None
            for _ in range(100):               # the loop runs the context after the host is gone: the read ends there
                live = probe.ask("live", "LIVE")
                if live == "LIVE 0" if ending == "destroy" else live is not None:
                    break
                time.sleep(0.1)
            events = probe.events(start)
            check("paste: a read in flight when the host is %s delivers nothing" % ("closed" if ending == "close" else "destroyed"), not any(e.startswith("E paste") for e in events), events)
            if ending == "destroy":
                check("paste: after destroy the read and the window's pictures have given back everything the host held", live == "LIVE 0", live)
        check("the probe exits 0 (%s with a paste in flight)" % ending, probe.finish() == 0)

    # What was queued and never delivered owns memory, and a close gives it back. The text is queued and the host
    # destroyed in the same turn of the probe, so no step delivers it first.
    probe = Probe(binary, env, work, ["--size", "40x12"], name="queued")
    window = open_window(x, probe)
    if window:
        reply = probe.ask("queue-text destroy", "QUEUED")
        check("queue: committed text is queued as an allocation of the host's allocator", reply is not None and reply != "QUEUED unavailable" and int(reply.split()[1]) >= 1, reply)
        probe.wait("DESTROYED", 30)            # destroyed in the same turn: closes the host, drops what is queued, frees the host
        live = None
        for _ in range(100):
            live = probe.ask("live", "LIVE")
            if live == "LIVE 0":
                break
            time.sleep(0.1)
        check("queue: destroying the host with text still queued gives its memory back (nothing the host allocated is live)", live == "LIVE 0", live)
    check("the probe exits 0 (destroy with text queued)", probe.finish() == 0)


def group_example(env, work, x, binary):
    """The gtk-mirror example, in its default mode (a terminal mirrored in a window), is a loop an application
    wrote. Its tree asks for an update every 50 ms; in MIRROR the host's deadline does not cover the tree, so
    the loop has to wake for it itself. One that does not wakes once a second (its backstop) and the terminal
    sees about one write a second. The bound is far from both: counted over a pty, with no clock assertion on
    any single frame."""
    # A count of frames is a statement about speed: this group runs with the sanitizer's own default (fast) unwinder
    # and without leak detection (the probe's groups are the ones that check what the host frees).
    env = dict(env)
    for name in ("LSAN_OPTIONS", "ASAN_OPTIONS"):
        env[name] = ":".join([part for part in env.get(name, "").split(":") if part and not part.startswith(("fast_unwind_on_malloc=", "detect_leaks="))] +
                             (["detect_leaks=0"] if name == "ASAN_OPTIONS" else []))
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
    proc = subprocess.Popen([binary], env=env, cwd=work, stdin=slave, stdout=slave, stderr=slave, start_new_session=True)
    os.close(slave)
    stamps = []
    try:
        # The first output is the terminal being set up, and after it the program opens its window, which takes a busy
        # computer several seconds. Its loop is running at the third write apart from the others: counting starts there.
        # (A loop that wakes by its backstop gets there too, and is then found out by the count.)
        end = time.monotonic() + 120
        first, last, apart = None, None, 0
        while first is None and time.monotonic() < end and proc.poll() is None:
            if select.select([master], [], [], 0.2)[0]:
                try:
                    if os.read(master, 65536):
                        at = time.monotonic()
                        apart += last is None or at - last > 0.03
                        last = at
                        if apart >= 3:
                            first = at
                except OSError:
                    break
        check("example: the program draws to its terminal", first is not None, proc.poll())
        if first is not None:
            end = first + 6.0
            while time.monotonic() < end and proc.poll() is None:
                if select.select([master], [], [], 0.05)[0]:
                    try:
                        if os.read(master, 65536):
                            stamps.append(time.monotonic())
                    except OSError:
                        break
            # Writes that come within 30 ms of each other are one frame.
            frames = (1 if stamps else 0) + sum(1 for a, b in zip(stamps, stamps[1:]) if b - a > 0.03)
            print("     (observation) the terminal was written to %d times in 6 s" % frames)
            check("example: the loop wakes for the tree's own updates (30 or more frames in 6 s; waiting out a backstop gives 6)", frames >= 30, frames)
        if proc.poll() is None:
            os.write(master, b"q")
            end = time.monotonic() + 30
            while proc.poll() is None and time.monotonic() < end:
                if select.select([master], [], [], 0.1)[0]:
                    try:
                        os.read(master, 65536)
                    except OSError:
                        break
        try:
            proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            pass
        check("example: q quits, and the program exits 0", proc.poll() == 0, proc.poll())
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        os.close(master)


def group_unit(env, work, x, binary):
    run = subprocess.run([binary, "unit"], env=env, cwd=work, capture_output=True, timeout=300)
    sys.stdout.write(run.stdout.decode())
    check("unit: every check passed", run.returncode == 0, run.stderr.decode()[-800:])
    bare = dict(env)
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        bare.pop(name, None)
    run = subprocess.run([binary, "no-display"], env=bare, cwd=work, capture_output=True, timeout=120)
    sys.stdout.write(run.stdout.decode())
    check("unit: with no display open reports UNSUPPORTED_CAPABILITY and leaves nothing", run.returncode == 0, run.stderr.decode()[-800:])
    run = subprocess.run([binary, "fingers"], env=bare, cwd=work, capture_output=True, timeout=120)
    sys.stdout.write(run.stdout.decode())
    check("unit: fingers become pointers of their own", run.returncode == 0 and b"PASS fingers" in run.stdout, run.stderr.decode()[-800:])


GROUPS = {"unit": group_unit, "render": group_render, "input": group_input, "close": group_close,
          "resize": group_resize, "mirror": group_mirror, "lifetime": group_lifetime, "queue": group_queue,
          "idle": group_idle, "extra": group_extra, "text": group_text, "paint": group_paint, "example": group_example}


def process_state(pid):
    """The state letter and the kernel function a process waits in, where /proc has them."""
    try:
        state = open("/proc/%d/stat" % pid).read().rsplit(")", 1)[1].split()[0]
        wchan = open("/proc/%d/wchan" % pid).read().strip()
        return "%s in %s" % (state, wchan or "?")
    except OSError:
        return "unknown"


def main():
    binary, group = os.path.abspath(sys.argv[1]), sys.argv[2]
    # ctest stops a group at 600 s without a word; at 570 every thread's stack is printed first, to say where it waited.
    faulthandler.dump_traceback_later(570, exit=True)
    seconds = float(sys.argv[sys.argv.index("--speed") + 1]) if "--speed" in sys.argv else 3.0
    if group == "speed" and "--session" in sys.argv:
        return group_speed_session(binary, seconds, sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ())
    libs = x_libraries()
    if not shutil.which("Xvfb") or libs is None:
        print("SKIP: Xvfb or the X libraries are not installed")
        return SKIP
    base_dir = os.environ.get("TMPDIR") or tempfile.gettempdir()
    work = tempfile.mkdtemp(prefix="gtk-host-", dir=base_dir)
    server = None
    xc = None
    try:
        server, display = start_x(work, "2048x1280x24" if group == "speed" else "1600x1000x24")
        env = environment(display)
        xc = X(libs, display)
        if group == "speed":
            group_speed(env, work, xc, binary, seconds, server.pid, sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ())
        else:
            GROUPS[group](env, work, xc, binary)
    finally:
        if xc:
            xc.close()
        if server:
            server.send_signal(signal.SIGTERM)
            try:
                server.wait(30)
            except subprocess.TimeoutExpired:
                print("     (observation) Xvfb outlived SIGTERM by 30 s; its state: %s" % process_state(server.pid), flush=True)
                server.kill()
                server.wait(30)
        shutil.rmtree(work, ignore_errors=True)
    if failures:
        print("%d FAILED: %s" % (len(failures), ", ".join(failures[:12])))
        return 1
    print("all passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
