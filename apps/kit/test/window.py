#!/usr/bin/env python3
"""The window harness, checked without anyone looking at a screen.

    window.py PROBE GALLERY

Starts its own X server (Xvfb, on a display number it picks) and runs
kit-probe and the Gallery with --gui on it, GTK on X11 with its cairo
renderer. ARGAND_KIT_GTK_CAPTURE writes what the window shows to a PNG, which is
compared with the frame's cells: the size, the background of every cell,
block elements and braille by where their pixels are, and that text cells
are not blank. Keyboard and pointer input go through the X server with
the XTest extension, so they reach the window the way a user's would, and
the probe's log says what the tree received. --tui --gui runs on a
pseudoterminal, and the terminal's output, parsed into cells, is compared
with the window. Exits 77 (skipped) when Xvfb or the X libraries are not
there.
"""
import ctypes
import ctypes.util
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
import zlib

PROBE, GALLERY = (os.path.abspath(p) for p in sys.argv[1:3])
SKIP = 77
CELL_W, CELL_H = 9, 19
failures = []


def check(name, condition, detail=""):
    print(("PASS " if condition else "FAIL ") + name + ("" if condition else "  " + str(detail)[:2000]))
    if not condition:
        failures.append(name)
    return condition


# ---- PNG ---------------------------------------------------------------


def read_png(path):
    """(width, height, rows of RGB tuples) of an 8-bit RGB or RGBA PNG."""
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    at, idat, width = 8, b"", 0
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + length]
        if kind == b"IHDR":
            width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert depth == 8 and colour in (2, 6) and not interlace, (depth, colour, interlace)
            channels = 3 if colour == 2 else 4
        elif kind == b"IDAT":
            idat += body
        at += 12 + length
    raw, stride = zlib.decompress(idat), width * channels
    rows, previous = [], bytearray(stride)
    for y in range(height):
        kind, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b, c = previous[i], previous[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + a) & 255
            elif kind == 2:
                line[i] = (line[i] + b) & 255
            elif kind == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x * channels:x * channels + 3]) for x in range(width)])
        previous = line
    return width, height, rows


def rgb(value):
    return (value >> 16 & 255, value >> 8 & 255, value & 255)


def read_cells(path):
    """{(x, y): (scalar, fg, bg, lead)} from a kit frame dump."""
    cells = {}
    for line in open(path):
        x, y, scalar, fg, bg, lead = (int(v) for v in line.split()[:6])
        cells[x, y] = (scalar, rgb(fg), rgb(bg), lead)
    return cells


class Picture:
    """A captured window, with the paint function's cell geometry."""

    def __init__(self, path, columns, rows):
        self.width, self.height, self.pixels = read_png(path)
        self.scale = min(self.width / (columns * CELL_W), self.height / (rows * CELL_H))
        self.ox = (self.width - self.scale * columns * CELL_W) / 2
        self.oy = (self.height - self.scale * rows * CELL_H) / 2

    def box(self, x, y, columns=1):
        """Device pixel edges of a cell, as kit_gtk.c rounds them."""
        cw, ch = self.scale * CELL_W, self.scale * CELL_H
        return (round(self.ox + cw * x), round(self.oy + ch * y), round(self.ox + cw * (x + columns)), round(self.oy + ch * (y + 1)))

    def at(self, x, y, fx, fy):
        """The pixel at a fraction (fx, fy) of cell (x, y)."""
        left, top, right, bottom = self.box(x, y)
        return self.pixels[min(bottom - 1, int(top + (bottom - top) * fy))][min(right - 1, int(left + (right - left) * fx))]

    def corner(self, x, y):
        left, top, _, _ = self.box(x, y)
        return self.pixels[top][left]

    def ground(self, x, y, fg, bg):
        """Whether a cell is painted with bg where a glyph's ink may reach any pixel of it: every pixel is bg, fg
        or a mix of the two, and at least a quarter of the cell is bg itself. Over any other background the mixes
        leave that range."""
        left, top, right, bottom = self.box(x, y)
        pixels = [self.pixels[yy][xx] for yy in range(top, bottom) for xx in range(left, right)]
        low, high = [min(a, b) for a, b in zip(fg, bg)], [max(a, b) for a, b in zip(fg, bg)]
        return all(low[i] <= p[i] <= high[i] for p in pixels for i in range(3)) and \
            4 * sum(1 for p in pixels if p == bg) >= len(pixels)

    def painted(self, x, y, fg, bg):
        """Whether a cell's background is bg: by its corner, or, where ink reaches the corner, by the whole cell.
        Where no installed font has a glyph, the toolkit draws a box with the scalar's number across the glyph's
        cells, and the box's outline runs along their edges."""
        return self.corner(x, y) == bg or (fg is not None and self.ground(x, y, fg, bg))

    def ink(self, x, y, columns, bg):
        """Pixels of the cell that are not its background."""
        left, top, right, bottom = self.box(x, y, columns)
        return sum(1 for yy in range(top, bottom) for xx in range(left, right) if self.pixels[yy][xx] != bg)


# ---- the X server and XTest --------------------------------------------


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
        self.x.XCloseDisplay.argtypes = [p]
        self.t.XTestFakeMotionEvent.argtypes = [p, i, i, i, w]
        self.t.XTestFakeButtonEvent.argtypes = [p, u, i, w]
        self.t.XTestFakeKeyEvent.argtypes = [p, u, i, w]
        self.root = self.x.XDefaultRootWindow(self.d)

    def close(self):
        self.x.XCloseDisplay(self.d)

    def find(self, title, seconds=10):
        """The top-level window called title, once it is mapped and sized."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            root, parent, children, n = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
            self.x.XQueryTree(self.d, self.root, ctypes.byref(root), ctypes.byref(parent), ctypes.byref(children), ctypes.byref(n))
            found = None
            for k in range(n.value):
                name = ctypes.c_char_p()
                if self.x.XFetchName(self.d, children[k], ctypes.byref(name)) and name.value:
                    if name.value.decode() == title:
                        found = children[k]
                    self.x.XFree(ctypes.cast(name, ctypes.c_void_p))
            if n.value:
                self.x.XFree(ctypes.cast(children, ctypes.c_void_p))
            if found:
                return found
            time.sleep(0.05)
        return None

    def geometry(self, window):
        root, x, y = ctypes.c_ulong(), ctypes.c_int(), ctypes.c_int()
        w, h, border, depth = ctypes.c_uint(), ctypes.c_uint(), ctypes.c_uint(), ctypes.c_uint()
        self.x.XGetGeometry(self.d, window, ctypes.byref(root), ctypes.byref(x), ctypes.byref(y), ctypes.byref(w),
                            ctypes.byref(h), ctypes.byref(border), ctypes.byref(depth))
        rx, ry, child = ctypes.c_int(), ctypes.c_int(), ctypes.c_ulong()
        self.x.XTranslateCoordinates(self.d, window, self.root, 0, 0, ctypes.byref(rx), ctypes.byref(ry), ctypes.byref(child))
        return rx.value, ry.value, w.value, h.value

    def sync(self, pause=0.12):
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

    def key(self, name, shift=False):
        code = self.x.XKeysymToKeycode(self.d, self.x.XStringToKeysym(name.encode()))
        shift_code = self.x.XKeysymToKeycode(self.d, self.x.XStringToKeysym(b"Shift_L"))
        if shift:
            self.t.XTestFakeKeyEvent(self.d, shift_code, 1, 0)
        self.t.XTestFakeKeyEvent(self.d, code, 1, 0)
        self.t.XTestFakeKeyEvent(self.d, code, 0, 0)
        if shift:
            self.t.XTestFakeKeyEvent(self.d, shift_code, 0, 0)
        self.sync()

    def close_window(self, window):
        """What a window manager sends when the user closes a window."""
        event = XEvent(type=33, send_event=1, display=self.d, window=window,
                       message_type=self.x.XInternAtom(self.d, b"WM_PROTOCOLS", 0), format=32)
        event.data[0] = self.x.XInternAtom(self.d, b"WM_DELETE_WINDOW", 0)
        self.x.XSendEvent(self.d, window, 0, 0, ctypes.byref(event))
        self.sync()


def patient(seconds):
    """A time limit chosen for a free machine, stretched by how overcommitted this one is (load over processors, 1 to 10)."""
    try:
        return seconds * min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except OSError:
        return seconds


def start_x(work):
    """An X server on a display number it picks. One that does not come up is started once more; after that, what it said."""
    log = os.path.join(work, "xvfb.log")
    for attempt in range(2):
        read, write = os.pipe()
        with open(log, "a") as said:
            server = subprocess.Popen(["Xvfb", "-displayfd", str(write), "-screen", "0", "1280x1024x24", "-nolisten", "tcp"],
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


# ---- running the probe ---------------------------------------------------


def environment(display):
    # Under a leak-checking sanitizer the toolkit's own caches would fail every run of the probe: the sanitizer is
    # given their names (window_lsan.supp). The options the caller set are kept, and a caller that names its own
    # suppressions keeps them.
    suppressions = os.path.join(os.path.dirname(os.path.abspath(__file__)), "window_lsan.supp")
    given = [part for part in os.environ.get("LSAN_OPTIONS", "").split(":") if part]
    if not any(part.startswith("suppressions=") for part in given):
        given.append("suppressions=" + suppressions)
    if not any(part.startswith("print_suppressions=") for part in given):
        given.append("print_suppressions=0")
    env = dict(os.environ, DISPLAY=display, LSAN_OPTIONS=":".join(given),
               GDK_BACKEND="x11", GSK_RENDERER="cairo", GTK_A11Y="none", NO_AT_BRIDGE="1",
               TERM="xterm-256color", COLORTERM="truecolor", LC_ALL="C.UTF-8", LANG="C.UTF-8")
    env.pop("WAYLAND_DISPLAY", None)
    return env


def summary(text):
    for line in text.splitlines():
        if line.startswith("steps="):
            return dict(item.split("=") for item in line.split())
    return {}


class Pty:
    """A program on a pseudoterminal of 100 by 30, its output collected."""

    def __init__(self, argv, env, cwd):
        self.master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
        self.proc = subprocess.Popen(argv, stdin=slave, stdout=slave, stderr=slave, env=env, cwd=cwd, start_new_session=True)
        os.close(slave)
        self.out = bytearray()

    def pump(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if select.select([self.master], [], [], 0.02)[0]:
                try:
                    chunk = os.read(self.master, 65536)
                except OSError:
                    chunk = b""
                self.out += chunk
            if self.proc.poll() is not None and not select.select([self.master], [], [], 0)[0]:
                return

    def write(self, data):
        os.write(self.master, data)

    def finish(self, seconds=30):
        end = time.monotonic() + seconds
        while self.proc.poll() is None and time.monotonic() < end:
            self.pump(0.1)
        if self.proc.poll() is None:
            self.proc.kill()
        self.pump(0.2)
        os.close(self.master)
        return self.proc.wait()


# ---- the terminal's screen ---------------------------------------------


def width_of(ch):
    if unicodedata.combining(ch) or unicodedata.category(ch) in ("Mn", "Me"):
        return 0
    if unicodedata.category(ch) == "Cn":    # newer than this Python, as the octants are: Python 3.11 calls them full width
        return 1
    return 2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1


def palette256(n):
    if n < 16:
        base = [(0, 0, 0), (205, 0, 0), (0, 205, 0), (205, 205, 0), (0, 0, 238), (205, 0, 205), (0, 205, 205), (229, 229, 229),
                (127, 127, 127), (255, 0, 0), (0, 255, 0), (255, 255, 0), (92, 92, 255), (255, 0, 255), (0, 255, 255), (255, 255, 255)]
        return base[n]
    if n < 232:
        n -= 16
        level = lambda v: 0 if v == 0 else 55 + 40 * v
        return (level(n // 36), level(n // 6 % 6), level(n % 6))
    return (8 + 10 * (n - 232),) * 3


def screen(data, columns=100, rows=30):
    """The alternate screen as it was when the program left it: {(x, y): (text, fg, bg)}."""
    text = data.decode("utf-8", "replace")
    blank = lambda: {(x, y): (" ", None, None) for y in range(rows) for x in range(columns)}
    grid, last = blank(), None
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
                    if final == "l":
                        last = dict(grid)
                    grid = blank()
                elif private:
                    pass
                elif final == "H" or final == "f":
                    y = (numbers[0] if numbers and numbers[0] else 1) - 1
                    x = (numbers[1] if len(numbers) > 1 and numbers[1] else 1) - 1
                elif final == "C":
                    x += numbers[0] if numbers and numbers[0] else 1
                elif final == "J":
                    if numbers and numbers[0] == 2:
                        grid = blank()
                elif final == "m":
                    k = 0
                    if not numbers:
                        numbers = [0]
                    while k < len(numbers):
                        n = numbers[k]
                        if n == 0:
                            fg = bg = None
                        elif n in (38, 48) and k + 4 < len(numbers) + 0 and numbers[k + 1] == 2:
                            colour = tuple(numbers[k + 2:k + 5])
                            fg, bg = (colour, bg) if n == 38 else (fg, colour)
                            k += 4
                        elif n in (38, 48) and k + 2 < len(numbers) + 0 and numbers[k + 1] == 5:
                            colour = palette256(numbers[k + 2])
                            fg, bg = (colour, bg) if n == 38 else (fg, colour)
                            k += 2
                        elif n == 39:
                            fg = None
                        elif n == 49:
                            bg = None
                        k += 1
                i += len(m.group(0))
                continue
            if nxt == "]":
                end = min([p for p in (text.find("\x07", i), text.find("\x1b\\", i)) if p >= 0] or [len(text)])
                i = end + (1 if text.startswith("\x07", end) else 2)
                continue
            i += 2
            continue
        if ch == "\r":
            x = 0
        elif ch == "\n":
            y += 1
        elif ch == "\b":
            x = max(0, x - 1)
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
    return last or grid


# ---- the cases -----------------------------------------------------------


GEOMETRY = {0x2580, 0x2584, 0x2588, 0x258C, 0x1FB00, 0x1CD00, 0x1FB4A, 0x1FB68}   # cells whose corner is not their background

# The centres of the parts of 2 x 4, less those that a slope runs through; and what covers each.
SHAPE_PLACES = [(0.2, 0.125), (0.85, 0.125), (0.2, 0.4), (0.2, 0.6), (0.85, 0.6), (0.85, 0.85), (0.75, 0.9)]
SHAPES = [(10, "sextant U+1FB00", lambda fx, fy: fx < 0.5 and fy < 1 / 3), (11, "octant U+1CD00", lambda fx, fy: fx < 0.5 and 0.25 < fy < 0.5),
          (12, "wedge U+1FB4A", lambda fx, fy: fy > 1 - fx * 2 / 3), (13, "wedge U+1FB68", lambda fx, fy: fx > min(fy, 1 - fy))]


def compare_fixture(picture, cells, name, matte, translucent_row=None):
    """The window against a frame's cells: backgrounds exactly, geometry by position, text not blank."""
    wrong_bg, blank_text, checked = [], [], 0
    for (x, y), (scalar, fg, bg, lead) in sorted(cells.items(), key=lambda item: (item[0][1], item[0][0])):
        if y == translucent_row:
            continue
        if scalar not in GEOMETRY:
            checked += 1
            if not picture.painted(x, y, fg, bg):
                wrong_bg.append(((x, y), picture.corner(x, y), bg))
        if lead and scalar not in (0x20,) and not (0x2580 <= scalar <= 0x259F) and not (0x2800 <= scalar <= 0x28FF) and \
                not (0x2500 <= scalar <= 0x257F):
            columns = max(width_of(chr(scalar)), 1)
            if picture.ink(x, y, columns, bg) == 0:
                blank_text.append(((x, y), chr(scalar)))
    check(name + ": the background of %d cells is the frame's, exactly" % checked, not wrong_bg, wrong_bg[:8])
    check(name + ": text cells are not blank", not blank_text, blank_text[:8])


def geometry_checks(picture, cells, name, red, blue, green, ink):
    at = picture.at
    check(name + ": upper half block, top fg and bottom bg", at(0, 3, 0.5, 0.2) == red and at(0, 3, 0.5, 0.8) == blue,
          (at(0, 3, 0.5, 0.2), at(0, 3, 0.5, 0.8)))
    check(name + ": lower half block, top bg and bottom fg", at(4, 3, 0.5, 0.2) == blue and at(4, 3, 0.5, 0.8) == red,
          (at(4, 3, 0.5, 0.2), at(4, 3, 0.5, 0.8)))
    check(name + ": full block and left half block", at(8, 3, 0.5, 0.5) == red and at(9, 3, 0.2, 0.5) == red and
          at(9, 3, 0.85, 0.5) == blue, (at(8, 3, 0.5, 0.5), at(9, 3, 0.2, 0.5), at(9, 3, 0.85, 0.5)))
    for x, shape, inside in SHAPES:
        shown = {place: at(x, 3, *place) for place in SHAPE_PLACES}
        check(name + ": " + shape + " covers its part of the cell", all(p == (red if inside(*place) else blue) for place, p in shown.items()), shown)
    dots = [(0.25, 0.125), (0.25, 0.375), (0.25, 0.625), (0.75, 0.125), (0.75, 0.375), (0.75, 0.625), (0.25, 0.875), (0.75, 0.875)]
    full = [at(0, 4, fx, fy) for fx, fy in dots]
    check(name + ": braille U+28FF lights all eight dots", all(p == green for p in full), full)
    one = [at(5, 4, fx, fy) for fx, fy in dots]
    check(name + ": braille U+2801 lights dot 1 only", one[0] == green and all(p == ink for p in one[1:]), one)
    right = [at(7, 4, fx, fy) for fx, fy in dots]
    check(name + ": braille U+28B8 lights the right column", all(p == green for p in right[3:6] + right[7:]) and
          all(p == ink for p in right[:3] + right[6:7]), right)
    # Each wide glyph's two cells against the lead's colours in the frame.
    wide = all(picture.painted(lead + more, 2, cells[lead, 2][1], cells[lead, 2][2]) for lead in (0, 2) for more in (0, 1))
    check(name + ": the wide glyph's second cell has its lead's background", wide, (picture.corner(0, 2), picture.corner(1, 2)))


def window_alone(work, env, x):
    """--gui alone: the capture against the frame, one driver, and the step rate."""
    log, capture, final = (os.path.join(work, n) for n in ("alone.log", "alone.png", "alone.cells"))
    run = subprocess.run([PROBE, "--log", log, "--fixture", "--final", final, "--steps", "300", "--gui", "--size", "80x24"],
                         env=dict(env, ARGAND_KIT_GTK_CAPTURE=capture), cwd=work, capture_output=True, timeout=120, stdin=subprocess.DEVNULL)
    text = open(log).read() if os.path.exists(log) else ""
    s = summary(text)
    check("window alone: exits 0", run.returncode == 0, run.stderr.decode()[-500:])
    check("window alone: one tick and one publish per step (300)",
          s.get("steps") == s.get("ticks") == s.get("publishes") == "300", repr(s))
    check("window alone: the window's size is published (80x24 from 720x456 pixels)", "size 80x24" in text, text[:300])
    span = int(s.get("span_us", "0"))
    rate = (int(s.get("steps", "1")) - 1) / (span / 1e6) if span else 0
    print("     the window's frame clock paced %s steps over %.2f s: %.1f steps per second" % (s.get("steps"), span / 1e6, rate))
    # The frame clock's 60 Hz is the ceiling; a loaded machine (a sanitizer, a
    # parallel test run) shows fewer frames, never more.
    check("window alone: steps follow the frame clock (10 to 75 per second)", 10 <= rate <= 75, rate)
    changed = [line for line in text.splitlines() if line.startswith("signal ")]
    check("window alone: only SIGPIPE changed, to ignored, by GTK", changed == ["signal 13 changed: handler (nil) -> 0x1"] or
          changed == ["signal 13 changed: handler 0x0 -> 0x1"], changed)
    if not check("window alone: ARGAND_KIT_GTK_CAPTURE wrote the window", os.path.exists(capture)):
        return
    picture = Picture(capture, 80, 24)
    check("window alone: the capture is 80x24 cells of 9x19 pixels", (picture.width, picture.height) == (720, 456),
          (picture.width, picture.height))
    cells = read_cells(final)
    compare_fixture(picture, cells, "window alone", (10, 12, 20), translucent_row=5)
    geometry_checks(picture, cells, "window alone", (220, 40, 30), (30, 60, 200), (80, 230, 120), (12, 14, 22))


def window_input(work, env, x):
    """Keys, pointer and wheel through the X server reach the tree with the window as their origin."""
    log = os.path.join(work, "input.log")
    proc = subprocess.Popen([PROBE, "--log", log, "--fixture", "--steps", "100000", "--gui", "--size", "80x24"], env=env, cwd=work,
                            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=open(os.path.join(work, "input.err"), "w"))
    window = x.find("kit-probe")
    if not check("input: the window is on the display", window is not None):
        proc.kill()
        return
    check("input: the window takes input", ready(x, window, log))
    left, top, width, height = x.geometry(window)
    check("input: the window is 720x456 pixels", (width, height) == (720, 456), (width, height))
    x.focus(window)
    x.key("a")
    x.key("z", shift=True)
    x.key("Left")
    x.key("x")
    # Cell (10, 3): its centre, from the paint function's geometry at scale 1.
    px, py = left + 10 * CELL_W + 4, top + 3 * CELL_H + 9
    x.move(px, py)
    x.button(1, True)
    x.button(1, False)
    x.move(left + 20 * CELL_W + 4, top + 6 * CELL_H + 9)
    x.button(5, True)
    x.button(5, False)
    x.key("q")
    try:
        status = proc.wait(timeout=20)
    except subprocess.TimeoutExpired:
        proc.kill()
        status = None
    text = open(log).read()
    check("input: q (reserved) quits, exit 0", status == 0, status)
    check("input: a typed key reaches the focused component with its text",
          "event key=97 modifiers=0" in text and "event text=a" in text, text[-1500:])
    check("input: shift+z arrives as Z with shift", "event key=90 modifiers=1" in text and "event text=Z" in text, text[-1500:])
    check("input: a named key arrives (Left)", "event key=%d" % (0x110000 + 12) in text, text[-1500:])
    check("input: reserved keys reach the hook with origin gui", "key 120 from=gui" in text and "key 113 from=gui" in text, text[-1500:])
    check("input: every delivered input names the window as its origin", "after from=gui" in text and "after from=tui" not in text)
    check("input: a click lands on cell (10, 3) with pointer id 1",
          "event pointer=down id=1 x=10 y=3 button=1 pressed=1" in text and "event pointer=up id=1 x=10 y=3 button=1 pressed=0" in text,
          [line for line in text.splitlines() if "pointer" in line][:6])
    check("input: one wheel notch down is dy 1 at the pointer's cell", "event wheel x=20 y=6 dx=0 dy=1" in text,
          [line for line in text.splitlines() if "wheel" in line])


def window_own_loop(work, env, x):
    """--gui stepped by a loop of the application's own: the window paints and takes input."""
    log, capture, final = (os.path.join(work, n) for n in ("own.log", "own.png", "own.cells"))
    proc = subprocess.Popen([PROBE, "--log", log, "--fixture", "--final", final, "--steps", "100000", "--own-loop", "--gui",
                             "--size", "80x24"], env=dict(env, ARGAND_KIT_GTK_CAPTURE=capture), cwd=work, stdin=subprocess.DEVNULL,
                            stdout=subprocess.DEVNULL, stderr=open(os.path.join(work, "own.err"), "w"))
    window = x.find("kit-probe")
    if not check("own loop: the window is on the display", window is not None):
        proc.kill()
        return
    # No GLib loop runs, so this is the run's own step taking the window's events.
    check("own loop: the window takes input", ready(x, window, log))
    left, top, _, _ = x.geometry(window)
    x.focus(window)
    x.key("a")
    x.move(left + 10 * CELL_W + 4, top + 3 * CELL_H + 9)
    x.button(1, True)
    x.button(1, False)
    # The capture is written a second after the window first paints, and again as it closes.
    time.sleep(1.5)
    x.key("q")
    try:
        status = proc.wait(timeout=20)
    except subprocess.TimeoutExpired:
        proc.kill()
        status = None
    text = open(log).read() if os.path.exists(log) else ""
    s = summary(text)
    check("own loop: q (reserved) quits, exit 0", status == 0, status)
    check("own loop: a typed key reaches the focused component with its text",
          "event key=97 modifiers=0" in text and "event text=a" in text, text[-1500:])
    check("own loop: a click lands on cell (10, 3)", "event pointer=down id=1 x=10 y=3 button=1 pressed=1" in text,
          [line for line in text.splitlines() if "pointer" in line][:6])
    span = int(s.get("span_us", "0"))
    rate = (int(s.get("steps", "1")) - 1) / (span / 1e6) if span else 0
    print("     the application's loop ran %s steps over %.2f s: %.1f steps per second" % (s.get("steps"), span / 1e6, rate))
    check("own loop: steps follow the frame clock, not a busy loop (75 per second at most)", 0 < rate <= 75, rate)
    if not check("own loop: ARGAND_KIT_GTK_CAPTURE wrote the window", os.path.exists(capture)):
        return
    picture = Picture(capture, 80, 24)
    compare_fixture(picture, read_cells(final), "own loop", (10, 12, 20), translucent_row=5)


def window_close(work, env, x):
    """The user closes the window: the run ends cleanly."""
    log = os.path.join(work, "close.log")
    proc = subprocess.Popen([PROBE, "--log", log, "--steps", "100000", "--gui"], env=env, cwd=work, stdin=subprocess.DEVNULL,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    window = x.find("kit-probe")
    time.sleep(0.3)
    if window:
        x.close_window(window)
    try:
        status = proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()
        status = None
    text = open(log).read()
    check("close: closing the window ends the run with exit 0", window is not None and status == 0 and "detach gui" in text, (status, text[-300:]))


def both(work, env, x):
    """--tui --gui on a pseudoterminal: the terminal's screen and the window show the same cells."""
    log, capture, final = (os.path.join(work, n) for n in ("both.log", "both.png", "both.cells"))
    term = Pty([PROBE, "--log", log, "--fixture", "--final", final, "--steps", "240", "--tui", "--gui"],
               dict(env, ARGAND_KIT_GTK_CAPTURE=capture), work)
    status = term.finish(60)
    text = open(log).read() if os.path.exists(log) else ""
    s = summary(text)
    check("both: exits 0", status == 0, (status, bytes(term.out[-300:])))
    check("both: one tick and one publish per step with two harnesses (240)",
          s.get("steps") == s.get("ticks") == s.get("publishes") == "240", repr(s))
    check("both: terminal and window attached once each", text.count("attach tui") == 1 and text.count("attach gui") == 1, text[:300])
    if not os.path.exists(capture) or not os.path.exists(final):
        check("both: capture and final frame written", False)
        return
    grid = screen(bytes(term.out))
    cells = read_cells(final)
    check("both: the terminal's size is published (100x30)", max(cells) == (99, 29) and len(cells) == 3000, max(cells))
    picture = Picture(capture, 100, 30)
    print("     window %dx%d pixels for 100x30 cells: scale %.3f, offset %.1f, %.1f" %
          (picture.width, picture.height, picture.scale, picture.ox, picture.oy))
    glyph_mismatch, bg_mismatch, dump_differs, compared = [], [], [], 0
    for (cx, cy), (scalar, fg, bg, lead) in cells.items():
        shown, tfg, tbg = grid[cx, cy]
        if lead and scalar != 0x20 and shown[:1] != chr(scalar):
            glyph_mismatch.append(((cx, cy), shown, chr(scalar)))
        if tbg is None:
            continue
        if scalar not in GEOMETRY:
            compared += 1
            if not picture.painted(cx, cy, tfg, tbg):
                bg_mismatch.append(((cx, cy), picture.corner(cx, cy), tbg))
        if tbg != bg:
            dump_differs.append(((cx, cy), tbg, bg))
    check("both: the terminal shows the frame's glyphs in every cell (3000)", not glyph_mismatch, glyph_mismatch[:8])
    check("both: the window's background equals the terminal's in all %d cells, translucent ones included" % compared,
          not bg_mismatch, bg_mismatch[:8])
    painted = sum(1 for (cx, cy), (t, f, b) in grid.items() if b is not None)
    check("both: the terminal painted every cell in 24-bit colour", painted == 3000, painted)
    print("     cells where the frame dump (argand_kit_dump_frame) differs from the terminal: %d %s" %
          (len(dump_differs), dump_differs[:3]))
    blank = [(cx, cy) for (cx, cy), (scalar, fg, bg, lead) in cells.items()
             if lead and scalar > 0x20 and not 0x2500 <= scalar <= 0x28FF and picture.ink(cx, cy, 1, picture.corner(cx, cy)) == 0]
    check("both: the window's text cells are not blank", not blank, blank[:8])


def focus_report(work, env, x):
    """A terminal that loses focus to the window must not cancel the window's press."""
    log = os.path.join(work, "focus.log")
    term = Pty([PROBE, "--log", log, "--fixture", "--steps", "100000", "--tui", "--gui"], env, work)
    term.pump(1.0)
    window = x.find("kit-probe")
    if not check("focus: the window is on the display", window is not None):
        term.write(b"q")
        term.finish(10)
        return
    check("focus: the window takes input", ready(x, window, log, term))
    left, top, _, _ = x.geometry(window)
    x.move(left + 100, top + 100)
    x.button(1, True)
    wait_for(log, "pointer=down id=1", 15, term)     # the press is the tree's before the terminal speaks
    term.write(b"\x1b[O")   # what a terminal reports when it loses focus
    term.pump(0.3)
    x.button(1, False)
    wait_for(log, "pointer=up id=1", 15, term)       # and its release, before the run is told to end
    term.write(b"q")
    status = term.finish(15)
    text = open(log).read()
    lines = [line for line in text.splitlines() if "pointer" in line or line.startswith("cancel")]
    down = next((i for i, line in enumerate(lines) if "pointer=down id=1" in line), None)
    up = next((i for i, line in enumerate(lines) if "pointer=up id=1" in line), None)
    cancelled = down is not None and any(line.startswith("cancel") for line in lines[down:up])
    check("focus: exits 0 on q from the terminal, the run did not fail", status == 0 and "status=0" in text, (status, text[-400:]))
    check("focus: the press in the window went down and up", down is not None and up is not None and down < up, lines)
    check("focus: the terminal's focus-out does not cancel the window's press", not cancelled, lines)
    check("focus: the terminal is not asked for focus reports beside a window", b"\x1b[?1004h" not in term.out)


def wait_for(path, text, seconds, term=None):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if os.path.exists(path) and text in open(path).read():
            return True
        if term:
            term.pump(0.05)
        else:
            time.sleep(0.05)
    return False


def ready(x, window, log, term=None, seconds=30):
    """The window takes input: the pointer moves between two cells over it until the tree hears a move.

    A window that has just appeared is not yet where input goes, and a press or a key sent to it then is lost.
    How long that lasts depends on the machine, so it is waited for and not slept through."""
    end = time.monotonic() + seconds
    attempt = 0
    while time.monotonic() < end:
        left, top, _, _ = x.geometry(window)
        x.move(left + 96 + 8 * (attempt % 2), top + 100)
        attempt += 1
        if wait_for(log, "pointer=move", 0.3, term):
            return True
    return False


def lend_while_pressed(work, env, x):
    """The terminal is lent while a window button is held: the tree cancels the press and the run goes on."""
    log = os.path.join(work, "lend.log")
    # The probe lends the terminal in the step in which the press reaches it, so the press is held when the terminal
    # goes, whatever the machine's speed. A lend at a counted step came before the press on a slow machine.
    term = Pty([PROBE, "--log", log, "--fixture", "--steps", "100000", "--lend", "sleep 1", "--lend-on-press", "--tui", "--gui"],
               env, work)
    term.pump(0.5)
    window = x.find("kit-probe")
    if not check("lend: the window is on the display", window is not None):
        term.write(b"q")
        term.finish(10)
        return
    heard = ready(x, window, log, term)
    left, top, _, _ = x.geometry(window)
    x.move(left + 100, top + 100)
    x.button(1, True)
    pressed = wait_for(log, "pointer=down id=1", 15, term)
    lent = wait_for(log, "lend from=tui result=0", 15, term)
    x.button(1, False)                       # the release of a press the tree has cancelled
    done = wait_for(log, "lend-done", 15, term)
    term.pump(0.5)
    x.move(left + 200, top + 120)
    x.button(1, True)                        # a new press, after the terminal is back
    x.button(1, False)
    term.pump(0.5)
    term.write(b"q")
    status = term.finish(15)
    text = open(log).read()
    lines = [line for line in text.splitlines() if "id=1" in line or line.startswith(("cancel", "lend", "attach", "detach"))]
    check("lend: the press reached the tree, and the terminal was lent while it was held", heard and pressed and lent and
          "pointer=down id=1" in text and "lend from=tui" in text and text.index("pointer=down id=1") < text.index("lend from=tui"), lines)
    check("lend: the terminal was lent and given back", lent and done and text.count("attach tui") == 2 and
          re.search(r"^detach tui step=\d+$", text, re.M) is not None, lines)
    check("lend: the run did not fail on the cancelled press's release, exit 0", status == 0 and "status=0" in text, (status, lines))
    downs = [line for line in lines if "pointer=down id=1" in line]
    ups = [line for line in lines if "pointer=up id=1" in line]
    check("lend: two presses went down, only the second came up", len(downs) == 2 and len(ups) == 1 and
          lines.index(ups[0]) > lines.index(downs[1]), lines)


def attach_later(work, env, x):
    """A window opened at run time beside a terminal that reports focus: the terminal stops reporting it."""
    log = os.path.join(work, "later.log")
    term = Pty([PROBE, "--log", log, "--fixture", "--steps", "100000", "--glib", "--attach-gui-at", "60", "--tui"], env, work)
    attached = wait_for(log, "attach-gui result=0", 15, term)
    window = x.find("kit-probe") if attached else None
    if not check("attach later: the window opened at step 60", window is not None, open(log).read()[-300:] if os.path.exists(log) else ""):
        term.write(b"q")
        term.finish(10)
        return
    check("attach later: the window takes input", ready(x, window, log, term))
    left, top, _, _ = x.geometry(window)
    x.move(left + 100, top + 100)
    x.button(1, True)
    wait_for(log, "pointer=down id=1", 15, term)
    term.write(b"\x1b[O")
    term.pump(0.3)
    x.button(1, False)
    wait_for(log, "pointer=up id=1", 15, term)
    term.write(b"q")
    status = term.finish(15)
    text = open(log).read()
    lines = [line for line in text.splitlines() if "id=1" in line or line.startswith(("cancel", "attach", "detach"))]
    out = bytes(term.out)
    check("attach later: the run did not fail, exit 0", status == 0 and "status=0" in text, (status, lines))
    check("attach later: the press in the window went down and up",
          any("pointer=down id=1" in line for line in lines) and any("pointer=up id=1" in line for line in lines), lines)
    check("attach later: the terminal reported focus before the window, and was reopened without",
          out.count(b"\x1b[?1004h") == 1 and out.count(b"\x1b[?1049h") == 2 and text.count("attach tui") == 2,
          (out.count(b"\x1b[?1004h"), out.count(b"\x1b[?1049h"), lines))


def detach_in_step(work, env, x):
    """A hook closes the window while the window's own input is being delivered."""
    log = os.path.join(work, "detach.log")
    proc = subprocess.Popen([PROBE, "--log", log, "--steps", "100000", "--detach-on-x", "--gui"], env=env, cwd=work,
                            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=open(os.path.join(work, "detach.err"), "w"))
    window = x.find("kit-probe")
    if window:
        check("detach in a step: the window takes input", ready(x, window, log))
        x.focus(window)
        x.key("x")
        x.key("a")
    try:
        status = proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()
        status = None
    text = open(log).read()
    check("detach in step: the window closes and the run ends, exit 0",
          window is not None and status == 0 and "detach-gui result=0" in text and "detach gui" in text and "status=0" in text,
          (status, text[-400:], open(os.path.join(work, "detach.err")).read()[-600:]))


def motion_changes(shots):
    """Count substantial changes between successive live samples."""
    previous = None
    changes = 0
    for k, path in enumerate(shots):
        _, _, picture = read_png(path)
        lit = len({p for row in picture[::4] for p in row[::4]})
        check("motion: capture %d is not blank" % k, lit > 50, lit)
        if previous is not None:
            differing = sum(a != b for row_a, row_b in zip(previous[::2], picture[::2])
                            for a, b in zip(row_a[::2], row_b[::2]))
            print("     captures %d -> %d: %d sampled pixels changed" % (k - 1, k, differing))
            changes += differing > 1000
        previous = picture
    return changes


def motion(work, env, x):
    """A starfield with exposure trails keeps moving in the window."""
    pattern = os.path.join(work, "oblique-%d.png")
    proc = subprocess.Popen([GALLERY, "--exhibit", "oblique", "--inside", "--gui", "--size", "100x30"],
                            env=dict(env, ARGAND_KIT_GTK_CAPTURE=pattern), cwd=work, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                            stderr=open(os.path.join(work, "oblique.err"), "w"))
    # The capture timer can sample the same painted frame twice when the
    # renderer is slow. Leave room for repeats while looking for two moves.
    end = time.monotonic() + 40
    def captures():
        return sorted(f for f in os.listdir(work) if f.startswith("oblique-") and f.endswith(".png"))

    while time.monotonic() < end and proc.poll() is None and len(captures()) < 6:
        time.sleep(0.2)
    # Take the list before signalling. The harness also writes a PNG on close.
    shots = captures()[:6]
    running = proc.poll() is None
    if running:
        proc.send_signal(signal.SIGTERM)
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    check("motion: the Gallery stayed open for the live samples", running)
    if check("motion: three or more live captures", len(shots) >= 3, shots):
        changes = motion_changes([os.path.join(work, f) for f in shots])
        check("motion: the sky moved at least twice", changes >= 2, changes)


def main():
    if not shutil.which("Xvfb"):
        print("SKIP: Xvfb is not installed")
        return SKIP
    libs = x_libraries()
    if not libs:
        print("SKIP: libX11 or libXtst is not installed")
        return SKIP
    with tempfile.TemporaryDirectory() as work:
        server, display = start_x(work)
        try:
            x = X(libs, display)
            env = environment(display)
            for case in (window_alone, window_input, window_own_loop, window_close, both, focus_report, lend_while_pressed, attach_later,
                         detach_in_step, motion):
                print("-- " + case.__doc__.strip().splitlines()[0])
                case(work, env, x)
            x.close()
        finally:
            server.terminate()
            server.wait()
    print("%d failed" % len(failures) if failures else "all passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
