"""argand_app.py: run a scene document as a terminal application, in Python.

The Python twin of the C export's argand_app.h, on the Argand Python
binding. An Argand Stage export puts it beside main.py:

    from argand_app import App
    sys.exit(App("Title", steps, live, 96, 28, feed).main(sys.argv[1:]))

steps is the document's array of commands (JSON text); live is its live data
(a JSON array, see <argand/scene_feed.h>) or None; feed, if given, is called
before every frame with the scene and its time in microseconds.

The document is drawn at its designed size, centred in the terminal. Keys,
text, paste, the pointer and the wheel go to the scene. Ctrl+C copies what is
selected in it; with nothing selected it leaves, and so does Ctrl+Q. In a
terminal of a kind that knows more than the least, a copy goes to its
clipboard and the document's links can be opened; one that answers that it has
pixels gets the document's pictures with them. Headless:

    python3 main.py --seconds S [--fps N] [--dump PATH]

runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while that
is within S, the live data's clock showing midnight, 1 January 1970, plus the
scene's time, and writes the last frame to PATH, one line per cell:
x y scalar fg bg lead, colours flattened over black, and how its letters look
where they are not plain. Every Argand Stage export, in
every language, writes the same cells for the same screen.
"""

import argparse
import os
import select
import sys
import time

from argand import Component, NativeError, Tree
from argand.blend import composite_rgba
from argand.clipboard import clipboard_key
from argand.raw import ffi, lib
from argand.scene import Scene, SceneError, SceneFeeds

FRAME_US = 16666


def _over(below, above):
    """`above` composited over `below` in linear light, as the terminal presenter flattens a cell."""
    return tuple(composite_rgba(below, above))


def _rgba(native):
    return native.red, native.green, native.blue, native.alpha


def dump_frame(frame, path):
    """Write one line per cell, `x y scalar fg bg lead`, colours over black."""
    if frame == ffi.NULL:
        raise RuntimeError("no frame to dump")
    size = lib.argand_frame_size(frame)
    matte = (0, 0, 0, 255)
    point = ffi.new("ArgandCellPoint *")
    cell = ffi.new("ArgandCellView *")
    background = ffi.new("ArgandCellBackground *")
    offset = ffi.new("size_t *")
    scalar = ffi.new("uint32_t *")
    lines = []
    for y in range(size.rows):
        for x in range(size.columns):
            point.x, point.y = x, y
            if lib.argand_frame_cell(frame, point[0], cell) != lib.ARGAND_RESULT_OK:
                continue
            background.color.red = background.color.green = background.color.blue = background.color.alpha = 0
            lib.argand_frame_background(frame, point[0], background)
            bg = _over(matte, _rgba(background.color))
            foreground = _rgba(cell.style.foreground)
            lead = cell.lead.x == x and cell.lead.y == y
            glyph = 0x20
            if cell.glyph.count and foreground[3] and lead:
                offset[0], scalar[0] = 0, 0x20
                lib.argand_utf8_decode(cell.glyph, offset, scalar)
                glyph = scalar[0]
            flat = _over(bg, foreground)
            # How its letters look, only where they are not plain.
            letters = " %d" % cell.letters if cell.letters else ""
            lines.append("%d %d %d %d %d %d%s\n" % (x, y, glyph, flat[0] << 16 | flat[1] << 8 | flat[2],
                                                    bg[0] << 16 | bg[1] << 8 | bg[2], 1 if lead else 0, letters))
    with open(path, "w") as out:
        out.writelines(lines)


class _Stage(Component):
    """The one component of the terminal's tree: it projects the scene's frame, centred, and hands input to the
    scene with the pointer moved into the frame's coordinates."""

    def __init__(self, app):
        self.app = app
        self.origin = (0, 0)

    def measure(self, context, constraints):
        columns, rows = constraints.columns[1], constraints.rows[1]
        return (self.app.columns if columns is None else columns, self.app.rows if rows is None else rows)

    def paint(self, context, assigned):
        source = self.app.frame
        if source == ffi.NULL:
            return
        size = lib.argand_frame_size(source)
        columns, rows = min(size.columns, assigned[0]), min(size.rows, assigned[1])
        self.origin = ((assigned[0] - columns) // 2, (assigned[1] - rows) // 2)
        layer = ffi.new("ArgandPanelLayer *", {
            "source": source,
            "region": {"origin": {"x": 0, "y": 0}, "size": {"columns": columns, "rows": rows}},
            "viewport": {"origin": {"x": self.origin[0], "y": self.origin[1]}, "size": {"columns": columns, "rows": rows}},
            "pose": {"scale": {"x": 1.0, "y": 1.0}, "opacity": 1.0}})
        lib.argand_paint_project_panels(context._handle(), layer, 1)

    def event(self, event):
        if event.phase != lib.ARGAND_EVENT_TARGET:
            return
        kind = event.kind
        pastes = False
        if kind == lib.ARGAND_EVENT_KEY:
            key, modifiers, state = event.key
            if modifiers & lib.ARGAND_MOD_CONTROL and key in (ord("q"), ord("c")) and state != lib.ARGAND_KEY_RELEASE:
                selected = ffi.new("ArgandEvent *", {"kind": lib.ARGAND_EVENT_COPY, "at": event._event.at})
                if key == ord("q") or not self.app.dispatch(selected, event):
                    self.app.quit = True
                else:
                    event.consume()
                return
            pastes = clipboard_key(key, modifiers=modifiers, state=state) == lib.ARGAND_EVENT_PASTE
        native = ffi.new("ArgandEvent *", event._event[0])
        if kind in (lib.ARGAND_EVENT_POINTER_DOWN, lib.ARGAND_EVENT_POINTER_MOVE, lib.ARGAND_EVENT_POINTER_UP):
            native.data.pointer.position.x -= self.origin[0]
            native.data.pointer.position.y -= self.origin[1]
        elif kind == lib.ARGAND_EVENT_WHEEL:
            native.data.wheel.position.x -= self.origin[0]
            native.data.wheel.position.y -= self.origin[1]
        used = self.app.dispatch(native, event)
        if kind == lib.ARGAND_EVENT_POINTER_DOWN:
            event.take_capture()
        elif kind == lib.ARGAND_EVENT_POINTER_UP:
            event._reply.capture = lib.ARGAND_CAPTURE_RELEASE
        # A key that types a character is left unconsumed so its text follows, unless the screen used the key itself, and
        # a paste key that nothing used so that the host pastes.
        types = (kind == lib.ARGAND_EVENT_KEY and 0x20 <= event.key[0] < 0x110000 and event.key[0] != 0x7F and
                 not event.key[1] & (lib.ARGAND_MOD_ALT | lib.ARGAND_MOD_CONTROL | lib.ARGAND_MOD_SUPER))
        if used or not (types or pastes):
            event.consume()
        event.invalidate()


class App:
    """A scene document with its live data, at its designed size."""

    def __init__(self, title, steps, live, columns, rows, feed=None):
        self.title, self.steps, self.live_text = title, steps, live
        self.columns, self.rows, self.feed = columns, rows, feed
        self.scene = None
        self.live = None
        self.frame = ffi.NULL
        self.quit = False

    def open(self, headless):
        """The scene with every linked vocabulary, the live data, then the document and the scene at time zero,
        drawn once: as Argand Stage opens it."""
        self.scene = Scene()
        if self.live_text:
            if headless:
                self.live = SceneFeeds(self.live_text)
            else:
                wall = int(time.time())
                self.live = SceneFeeds(self.live_text, wall_seconds=wall, utc_offset_seconds=time.localtime(wall).tm_gmtoff)
        self.scene.command(self.steps)
        self.scene.advance(0, lib.ARGAND_MOTION_FULL)
        self._render()

    def _render(self):
        self.scene.render(self.columns, self.rows)
        self.frame = lib.argand_tree_frame(self.scene.tree._native)

    def step(self, now, strict=False):
        """One frame at now: the live data, the feed, the clock and the frame."""
        if self.live is not None:
            try:
                self.live.run(self.scene, now)
            except SceneError:
                if strict:
                    raise
        if self.feed:
            self.feed(self.scene, now)
        self.scene.advance(now, lib.ARGAND_MOTION_FULL)
        self._render()

    def dispatch(self, native, event):
        """Route a native event into the screen; True when the screen consumed it. What the screen copies is copied for
        the host too, through the event around it."""
        policy = ffi.new("ArgandDispatchPolicy *", {"traverse_focus": True, "clipboard": True})
        result = ffi.new("ArgandDispatchResult *")
        scene = self.scene
        with scene._lock:
            status = lib.argand_scene_dispatch(scene._handle(), native, ffi.new("ArgandByteView *")[0], policy, result)
            scene._after()
        if status == lib.ARGAND_RESULT_OK and result.copied:
            event.copy(scene.tree.copied)
        # A press on a hint, as "n next", presses its key around the screen: this program hears it as from the keyboard.
        hint = scene.tree.take_pressed_key()
        if hint is not None:
            event.press_key(hint)
        # A press focuses what it lands on, when that takes focus.
        if native.kind == lib.ARGAND_EVENT_POINTER_DOWN:
            hit = ffi.new("ArgandNodeId *")
            tree = lib.argand_scene_tree(scene._handle())
            if lib.argand_tree_hit(tree, native.data.pointer.position, hit) == lib.ARGAND_RESULT_OK and hit.tree:
                lib.argand_tree_set_focus(tree, hit[0])
        return status == lib.ARGAND_RESULT_OK and bool(result.consumed)

    def headless(self, seconds, fps, dump):
        end = int(seconds * 1e6 + 0.5)
        k = 0
        while True:
            now = int(k * 1e6 / fps + 0.5)
            if now > end:
                break
            self.step(now, strict=True)
            k += 1
        if dump:
            dump_frame(self.frame, dump)
        return 0

    def terminal(self):
        report = ffi.new("ArgandPosixTerminalReport *")
        if lib.argand_posix_terminal_probe(0, 1, ffi.NULL, report) != lib.ARGAND_RESULT_OK or not report.host_available:
            print(f"{self.title} needs a terminal on stdin and stdout (or --dump PATH)", file=sys.stderr)
            return 1
        tree = Tree()
        stage = tree.mount(_Stage(self), focusable=True, hit_testable=True)
        indexed = ffi.new("ArgandRgba[]", lib.ARGAND_XTERM256_COLORS)  # lent to the host until it is destroyed
        lib.argand_xterm256_palette(indexed, lib.ARGAND_XTERM256_COLORS)
        options = ffi.new("ArgandPosixHostOptions *", {
            "input_fd": 0, "output_fd": 1, "matte": {"red": 0, "green": 0, "blue": 0, "alpha": 255},
            "palette": {"colors": indexed, "count": lib.ARGAND_XTERM256_COLORS}, "motion": lib.ARGAND_MOTION_FULL,
            "output_timeout_ms": 5000, "alternate_screen": True, "hide_cursor": True, "report_focus": True,
            "catch_signals": True})
        options.capabilities = report.capabilities
        options.color_reason, options.ask_color = report.color_reason, report.ask_color
        options.capabilities.clipboard = options.capabilities.links = report.extensions
        # Pictures: with its own pixels where the terminal says it can, else with characters.
        options.capabilities.pictures.way = lib.ARGAND_PICTURES_ASK if report.extensions else lib.ARGAND_PICTURES_CHARACTERS
        host = ffi.new("ArgandPosixHost **")
        if lib.argand_posix_host_open(tree._handle(), 0, ffi.NULL, options, host) != lib.ARGAND_RESULT_OK:
            print(f"{self.title}: could not open the terminal", file=sys.stderr)
            tree.close()
            return 1
        # Placed and focused before any input is read: what is typed before the first picture reaches the screen.
        if lib.argand_tree_publish(tree._handle(), {"columns": self.columns, "rows": self.rows}) == lib.ARGAND_RESULT_OK:
            tree.set_focus(stage)
        status = 0
        epoch = time.monotonic_ns() // 1000
        try:
            # At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone.
            lib.argand_posix_host_tune(host[0], ffi.new("ArgandPosixHostTuning *",
                                                        {"hover": True, "color_tolerance": 1, "unsynchronized": "TMUX" in os.environ}))
            policy = ffi.new("ArgandDispatchPolicy *", {"clipboard": True})
            step = ffi.new("ArgandPosixStep *")
            deadline = time.perf_counter()
            while not self.quit:
                now = time.monotonic_ns() // 1000 - epoch
                try:
                    # Pictures in the scene keep their shape by the cells of this terminal.
                    self.scene.tree.set_cell_pixels(tree.cell_pixels)
                    self.step(now)
                except SceneError as problem:
                    print(f"{self.title}: {problem.explanation}", file=sys.stderr)
                    status = 1
                    break
                if tree.focus is None:
                    try:
                        tree.set_focus(stage)
                    except NativeError:  # not placed until the first publish
                        pass
                tree.invalidate(stage, lib.ARGAND_INVALIDATE_PAINT)
                if lib.argand_posix_host_step(host[0], now, policy, step) != lib.ARGAND_RESULT_OK:
                    status = 1
                    break
                if step.signal_number:
                    status = 128 + step.signal_number
                    break
                done = time.perf_counter()
                deadline += FRAME_US / 1e6
                if deadline < done:
                    deadline = done
                elif select.select([0], [], [], deadline - done)[0]:
                    deadline = time.perf_counter()
        finally:
            lib.argand_posix_host_close(host[0])
            lib.argand_posix_host_destroy(host[0])
            tree.close()
        return status

    def main(self, argv):
        # argparse formats the description with %: the title's own % is doubled, so it is shown as it is.
        parser = argparse.ArgumentParser(description=f"{self.title.replace('%', '%%')}, an Argand screen.")
        parser.add_argument("--seconds", type=float, help="run headless this long (default 4 with --dump)")
        parser.add_argument("--fps", type=float, default=60.0, help="headless frames per second (default 60)")
        parser.add_argument("--dump", metavar="PATH", help="headless: write the last frame as cells")
        args = parser.parse_args(argv)
        headless = args.dump is not None or args.seconds is not None
        seconds = 4.0 if args.seconds is None else args.seconds
        if headless and (not 0 <= seconds <= 3600 or not 1 <= args.fps <= 1000):
            print(f"{self.title}: --seconds is 0 to 3600 and --fps 1 to 1000", file=sys.stderr)
            return 2
        try:
            self.open(headless)
            return self.headless(seconds, args.fps, args.dump) if headless else self.terminal()
        except SceneError as problem:
            print(f"{self.title}: {problem.explanation}", file=sys.stderr)
            return 1
        except NativeError as problem:
            print(f"{self.title}: {problem}", file=sys.stderr)
            return 1
        finally:
            if self.live is not None:
                self.live.close()
            if self.scene is not None:
                self.scene.close()
