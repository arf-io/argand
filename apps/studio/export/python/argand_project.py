"""argand_app.py: run a project of several screens as a terminal application, in Python.

On the Argand Python binding, with no other code behind it. Argand Stage's
export of such a project puts it beside main.py (in the SDK's sources it is
apps/studio/export/python/argand_project.py; a project of one screen gets the
smaller argand_app.py beside it there):

    from argand_app import ProjectApp

    def on_event(app, event):
        if event.name == "/out/silence":
            app.set("alarm-is-off", True)

    app = ProjectApp("Harbour desk", DOCUMENT, on_event)
    sys.exit(app.main(sys.argv[1:]))

DOCUMENT is an argand.screens.v1 document (docs/PROJECTS.md): the screens,
what they share and how one goes to another, as JSON text or a dict. on_event,
if given, gets every argand.scene.SceneProjectEvent once, in order: /out/...
is what the document says to its program, /project/moved and /project/refused
are the player's own. on_frame(app, now), if given, is called before every
frame with the project's time in microseconds: the place for data of your own
that changes. Both may call app.set, app.raise_event, app.go and app.quit; it
takes effect in the next frame. app.project is the player itself.

The screens are drawn at their designed size, centred in the terminal. Keys,
text, paste, the pointer and the wheel go to the screen in view. Ctrl+C copies
what is selected in it; with nothing selected it leaves, and so does Ctrl+Q.
In a terminal of a kind that knows more than the least, a copy goes to its
clipboard and the document's links can be opened; one that answers that it has
pixels gets the document's pictures with them. Headless:

    python3 main.py [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]

runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while that
is within S. FILE says what happens at which time, a line each, such as
"at 1200 key b" and "at 1400 dump in-the-move.cells" (docs/PROJECTS.md, "The
same cells, twice"); without --seconds the run then ends with its last line.
The clocks show midnight, 1 January 1970, plus the project's time, and the last
frame is written to PATH, one line per cell: x y scalar fg bg lead, colours
flattened over black, and how its letters look where they are not plain. Argand
Stage and its exports in every language write the same cells for the same
project and the same FILE.

--mock makes up what the program's connections would bring: the same values
for the same --seed, in every language. --case NAME shows them empty, missing,
late, much too large and so on (docs/PROJECTS.md, "Mock data"). Either of
the two turns it on. The window's title and a line after the end then say
that it was mock data.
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
from argand.scene import SceneError, SceneProject

FRAME_US = 16666
EVENTS_BYTES = 16 << 20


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
    """The one component of the terminal's tree: it projects the frame of the screen in view, centred, and
    hands input to that screen with the pointer moved into the frame's coordinates."""

    def __init__(self, app):
        self.app = app
        self.origin = (0, 0)

    def measure(self, context, constraints):
        columns, rows = constraints.columns[1], constraints.rows[1]
        size = self.app.project.size
        return (size[0] if columns is None else columns, size[1] if rows is None else rows)

    def paint(self, context, assigned):
        if self.app.frame is None:
            return
        source = self.app.frame._frame()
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
                    self.app.quit()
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


class ProjectApp:
    """A document of several screens with its program, at its designed size."""

    def __init__(self, title, document, on_event=None, on_frame=None):
        self.title, self.document, self.on_event, self.on_frame = title, document, on_event, on_frame
        self.project = None
        self.frame = None
        self.generation = None
        self._leave = False

    # What on_event and on_frame may call; each takes effect in the next frame.

    def set(self, field, value):
        """Give a shared field that the program sets a value of its kind; None: it has none now."""
        self.project.set(field, value)

    def raise_event(self, event, value=0.0, payload=None):
        """An event for the rules of the screen in view and of any screen."""
        self.project.raise_event(event, value, payload)

    def go(self, move_or_screen):
        """A move by its id, a screen by its id, or "back"."""
        self.project.go(move_or_screen)

    def quit(self):
        """End the program after this frame."""
        self._leave = True

    def open(self, headless, events=None):
        """The project with the clock of a run without a terminal or of this machine, the file of events, and the first
        screen at time zero, drawn once: as Argand Stage opens it."""
        if not headless:
            wall = int(time.time())
            self.project.set_clock(wall, time.localtime(wall).tm_gmtoff)
        if events is not None:
            with open(events, "rb") as file:
                text = file.read(EVENTS_BYTES + 1)
            try:
                self.project.script(text)
            except SceneError as problem:
                raise SceneError(problem.code, f"{events}: {problem.explanation}") from None
        self.step(0, strict=headless)

    def step(self, now, strict=False):
        """One frame at now. A rule that is refused ends a headless run, and in a terminal stops nothing else."""
        if self.on_frame:
            self.on_frame(self, now)
        try:
            self.project.advance(now, lib.ARGAND_MOTION_FULL)
        except SceneError as problem:
            if strict:
                raise SceneError(problem.code, f"at {now / 1e6:.3f} s: {problem.explanation}") from None
        generation = self.project.generation()
        if generation != self.generation:  # only another picture is taken, and painted, again
            old = self.frame
            self.frame, self.generation = self.project.render()
            if old is not None:
                old.close()
        while (path := self.project.script_dump()) is not None:  # the frames that the file of events asks for
            dump_frame(self.frame._frame(), path)
        while (event := self.project.next_event()) is not None:
            if self.on_event:
                self.on_event(self, event)

    def dispatch(self, native, event):
        """Route a native event into the screen in view; True when it was used. What the screen copies is copied for the
        host too, through the event around it."""
        policy = ffi.new("ArgandDispatchPolicy *", {"traverse_focus": True, "clipboard": True})
        result = ffi.new("ArgandDispatchResult *")
        with self.project._lock:
            status = lib.argand_scene_project_dispatch(self.project._handle(), native, ffi.new("ArgandByteView *")[0], policy, result)
        if status != lib.ARGAND_RESULT_OK:
            return False
        if result.copied:
            event.copy(self.project.copied)
        # A press on a hint, as "n next", presses its key around the screen: this program hears it as from the keyboard.
        hint = self.project.take_pressed_key()
        if hint is not None:
            event.press_key(hint)
        return bool(result.consumed)

    def headless(self, seconds, fps, dump):
        """The program without a terminal on an exact clock, up to seconds or, when that is None, to the last line of the
        file of events."""
        end = None if seconds is None else int(seconds * 1e6 + 0.5)
        k = 0
        while not self._leave:
            now = int(k * 1e6 / fps + 0.5)
            if end is not None and now > end:
                break
            self.step(now, strict=True)
            if end is None and not self.project.script_left:
                break
            k += 1
        if dump:
            dump_frame(self.frame._frame(), dump)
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
        titled = report.extensions and self.project.mocking is not None
        if titled:
            self.titled(True)
        if lib.argand_posix_host_open(tree._handle(), 0, ffi.NULL, options, host) != lib.ARGAND_RESULT_OK:
            if titled:
                self.titled(False)
            print(f"{self.title}: could not open the terminal", file=sys.stderr)
            tree.close()
            return 1
        # Placed and focused before any input is read: what is typed before the first picture reaches the screen.
        if lib.argand_tree_publish(tree._handle(), dict(zip(("columns", "rows"), self.project.size))) == lib.ARGAND_RESULT_OK:
            tree.set_focus(stage)
        status = 0
        epoch = time.monotonic_ns() // 1000
        try:
            # At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone.
            lib.argand_posix_host_tune(host[0], ffi.new("ArgandPosixHostTuning *",
                                                        {"hover": True, "color_tolerance": 1, "unsynchronized": "TMUX" in os.environ}))
            policy = ffi.new("ArgandDispatchPolicy *", {"clipboard": True})
            step = ffi.new("ArgandPosixStep *")
            shown = None
            deadline = time.perf_counter()
            while not self._leave:
                now = time.monotonic_ns() // 1000 - epoch
                try:
                    # Pictures on the screens keep their shape by the cells of this terminal.
                    self.project.set_cell_pixels(*tree.cell_pixels)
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
                if self.generation != shown:  # only another picture is painted again
                    tree.invalidate(stage, lib.ARGAND_INVALIDATE_PAINT)
                    shown = self.generation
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
            if titled:
                self.titled(False)
        return status

    def titled(self, on):
        """The window's title says that the values are made up; its own comes back at the end."""
        plain = "".join(letter for letter in self.title if letter.isprintable())
        sys.stdout.write(f"\x1b[22;2t\x1b]2;{plain}, mock data\x1b\\" if on else "\x1b[23;2t")
        sys.stdout.flush()

    def main(self, argv):
        # argparse formats the description with %: the title's own % is doubled, so it is shown as it is.
        parser = argparse.ArgumentParser(description=f"{self.title.replace('%', '%%')}, an Argand project.")
        parser.add_argument("--events", metavar="FILE", help="headless: what happens at which time, a line each")
        parser.add_argument("--seconds", type=float, help="run headless this long (default 4, or as long as --events takes)")
        parser.add_argument("--fps", type=float, default=60.0, help="headless frames per second (default 60)")
        parser.add_argument("--dump", metavar="PATH", help="headless: write the last frame as cells")
        parser.add_argument("--mock", action="store_true", help="make up what the connections would bring")
        parser.add_argument("--seed", type=int, metavar="N", help="with other made-up values, the same for the same number")
        parser.add_argument("--case", metavar="NAME", help="make up an awkward case, such as empty, missing or late")
        args = parser.parse_args(argv)
        headless = args.dump is not None or args.seconds is not None or args.events is not None
        # As long as was asked for, or as the file of events takes, or four seconds.
        seconds = 4.0 if args.seconds is None and args.events is None else args.seconds
        if headless and (seconds is not None and not 0 <= seconds <= 3600 or not 1 <= args.fps <= 1000):
            print(f"{self.title}: --seconds is 0 to 3600 and --fps 1 to 1000", file=sys.stderr)
            return 2
        if args.seed is not None and not 1 <= args.seed <= 0xFFFFFFFF:
            print(f"{self.title}: --seed is 1 to 4294967295", file=sys.stderr)
            return 2
        try:
            self.project = SceneProject(self.document)
            if args.mock or args.seed is not None or args.case is not None:
                try:
                    self.project.mock(args.case or "", args.seed or 0)
                except SceneError as problem:
                    print(f"{self.title}: {problem.explanation}", file=sys.stderr)
                    return 2
            self.open(headless, args.events)
            return self.headless(seconds, args.fps, args.dump) if headless else self.terminal()
        except SceneError as problem:
            print(f"{self.title}: {problem.explanation}", file=sys.stderr)
            return 1
        except (NativeError, OSError) as problem:
            print(f"{self.title}: {problem}", file=sys.stderr)
            return 1
        finally:
            if self.frame is not None:
                if self.project.mocking is not None:
                    print(f"{self.title}: that was mock data, made up by the program", file=sys.stderr)
                self.frame.close()
            if self.project is not None:
                self.project.close()
