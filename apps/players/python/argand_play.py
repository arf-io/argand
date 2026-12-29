#!/usr/bin/env python3
"""argand-play: one exhibit, the whole window, in Python.

This is the Python player. It loads the same scene documents as the reference player
(apps/players/c), runs the Python feed of the exhibit (apps/exhibits/<id>/feed.py) and
must produce the same cells: `--dump` writes a frame to compare.

    argand_play.py ID                          in a terminal
    argand_play.py ID --size 120x36 --fps 60 --seconds 2 --dump out.cells
    argand_play.py --list

Headless time is exact: frame k is fed, advanced and rendered at k * 1000000 / fps
microseconds, k = 0, 1, ... and the last frame is dumped.

The scene is rendered into its own tree, and a stage component in the player's tree
projects that frame (the C player's `argand_kit_blit`), so the terminal host, the dump and the
input routing see the same structure as the reference.
"""

import argparse
import importlib.util
import os
import re
import select
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))  # feeds import `kit` from here

from argand import Component, NativeError, Tree  # noqa: E402
from argand.blend import composite_rgba  # noqa: E402
from argand.clipboard import clipboard_key  # noqa: E402
from argand.raw import ffi, lib  # noqa: E402
from argand.scene import Scene, SceneError  # noqa: E402

FRAME_US = 16666
BAD = (0xE0, 0x7A, 0x86, 255)  # the colour of a failure message (argand_kit_now()->bad)
ID_PATTERN = re.compile(r"[a-z0-9_]+")


# ---- the document and the feed ----------------------------------------------------------

def document_steps(text: str) -> str | None:
    """The array the document keeps under its top-level "steps", as the text it is written in."""
    depth = 0
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            if depth == 1 and text[i + 1:j] == "steps":
                k = j + 1
                while k < n and text[k] in " \t\r\n":
                    k += 1
                if k < n and text[k] == ":":
                    k += 1
                    while k < n and text[k] in " \t\r\n":
                        k += 1
                    return _balanced(text, k)
            i = j + 1
            continue
        if c in "[{":
            depth += 1
        elif c in "]}":
            depth -= 1
        i += 1
    return None


def _balanced(text: str, start: int) -> str | None:
    if start >= len(text) or text[start] != "[":
        return None
    depth, i, n = 0, start, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            i += 1
            while i < n and text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        elif c in "[{":
            depth += 1
        elif c in "]}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
        i += 1
    return None


def load_feed(directory: Path) -> object | None:
    """The feed module of an exhibit directory, or None when it has no feed.py."""
    path = directory / "feed.py"
    if not path.is_file():
        return None
    spec = importlib.util.spec_from_file_location(f"argand_feed_{directory.name}", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Exhibit:
    """A scene document and its feed. The same contract as apps/gallery/exhibit.c."""

    def __init__(self, directory: Path, reduced: bool = False) -> None:
        self.directory = directory
        self.id = directory.name
        self.reduced = reduced
        self.scene: Scene | None = None
        self.feed_module = None
        self.state = None
        self.frame = ffi.NULL
        self.born = 0
        self.started = False
        self.failed = False
        self.error = ""
        self.spent = [0.0, 0.0, 0.0]
        self.calls = 0

    def fail(self, what: str, cause: object = None) -> None:
        self.failed = True
        why = cause if cause is not None else (self.scene.error if self.scene else "no scene")
        self.error = f"{what}: {why}"
        if os.environ.get("ARGAND_KIT_TRACE"):
            print(f"exhibit {self.id}: {self.error}", file=sys.stderr)

    def open(self) -> bool:
        try:
            document = (self.directory / "scene.json").read_text(encoding="utf-8")
        except OSError as problem:
            self.fail("document", problem)
            return False
        try:
            self.feed_module = load_feed(self.directory)
        except Exception as problem:
            self.fail("feed", f"{type(problem).__name__}: {problem}")
            return False
        if self.feed_module is None:
            print(f"{self.id}: no Python feed ({self.directory / 'feed.py'}); playing the document only",
                  file=sys.stderr)
        try:
            self.scene = Scene()
            opener = getattr(self.feed_module, "open", None)
            if opener:
                self.state = opener(self.scene)
            steps = document_steps(document)
            if not steps:
                self.fail("document", "no steps array")
                return False
            self.scene.command(steps)
        except SceneError as problem:
            self.fail("document", problem.explanation)
            return False
        except Exception as problem:
            self.fail("open", f"{type(problem).__name__}: {problem}")
            return False
        return True

    def close(self) -> None:
        closer = getattr(self.feed_module, "close", None)
        if closer:
            try:
                closer(self.state)
            except Exception as problem:
                print(f"{self.id}: feed close: {problem}", file=sys.stderr)
        if self.scene is not None:
            self.scene.close()
            self.scene = None

    def advance(self, now: int, size: tuple[int, int]) -> None:
        """Run the feed, advance the scene's clock and render it at size."""
        if self.scene is None or self.failed:
            return
        if not self.started:
            self.born, self.started = now, True
        local = now - self.born
        t0 = time.perf_counter()
        feeder = getattr(self.feed_module, "feed", None)
        if feeder:
            try:
                feeder(self.scene, local, self.state)
            except SceneError as refused:  # a refused feed command is not fatal
                if os.environ.get("ARGAND_KIT_TRACE"):
                    print(f"exhibit {self.id}: {refused.explanation}", file=sys.stderr)
            except Exception as problem:
                self.fail("feed", f"{type(problem).__name__}: {problem}")
                return
        t1 = time.perf_counter()
        try:
            self.scene.advance(local, lib.ARGAND_MOTION_REDUCED if self.reduced else lib.ARGAND_MOTION_FULL)
        except SceneError as problem:
            self.fail("advance", problem.explanation)
            return
        t2 = time.perf_counter()
        columns, rows = max(size[0], 8), max(size[1], 4)
        try:
            self.scene.render(columns, rows)
        except SceneError as problem:
            self.fail("render", problem.explanation)
            return
        self.frame = lib.argand_tree_frame(self.scene.tree._native)
        t3 = time.perf_counter()
        self.spent[0] += t1 - t0
        self.spent[1] += t2 - t1
        self.spent[2] += t3 - t2
        self.calls += 1

    def dispatch(self, event: object, context: object) -> bool:
        """Route a native event (a cdata ArgandEvent) into the scene; True when it consumed it. What the scene copies is
        copied for the host too, through the context of the event around it."""
        if self.scene is None or self.failed:
            return False
        scene = self.scene
        policy = ffi.new("ArgandDispatchPolicy *", {"traverse_focus": True, "clipboard": True})
        result = ffi.new("ArgandDispatchResult *")
        with scene._lock:
            status = lib.argand_scene_dispatch(scene._handle(), event, ffi.new("ArgandByteView *")[0], policy, result)
            scene._after()
        if status == lib.ARGAND_RESULT_OK and result.copied:
            context.copy(scene.tree.copied)
        hint = scene.tree.take_pressed_key()  # a press on "n next" is the key n, for the player as for the exhibit
        if hint is not None:
            context.press_key(hint)
        return status == lib.ARGAND_RESULT_OK and bool(result.consumed)


# ---- the stage ---------------------------------------------------------------------------

def types(key: int, modifiers: int, state: int) -> bool:
    """True for a key that types a character."""
    chord = lib.ARGAND_MOD_ALT | lib.ARGAND_MOD_CONTROL | lib.ARGAND_MOD_SUPER | lib.ARGAND_MOD_HYPER | lib.ARGAND_MOD_META
    return state != lib.ARGAND_KEY_RELEASE and not modifiers & chord and 0x20 <= key < 0x110000 and key != 0x7F


class Stage(Component):
    """The one component of the player's tree: it projects the scene's frame (argand_kit_blit) and
    hands input to the scene. Ctrl+C copies what is selected there; with nothing selected it quits, and so does Ctrl+Q."""

    def __init__(self, player: "Player") -> None:
        self.player = player

    def measure(self, context: object, constraints: object) -> tuple[int, int]:
        columns, rows = constraints.columns[1], constraints.rows[1]
        return (120 if columns is None else columns, 36 if rows is None else rows)

    def paint(self, context: object, assigned: tuple[int, int]) -> None:
        exhibit = self.player.exhibit
        if exhibit.failed:
            for i, character in enumerate(exhibit.error[:max(assigned[0] - 2, 0)]):
                if assigned[1] > 1:
                    context.glyph((2 + i, 1), character, 1, BAD)
            return
        source = exhibit.frame
        if source == ffi.NULL:
            return
        size = lib.argand_frame_size(source)
        clip_x, clip_y, clip_columns, clip_rows = context.clip
        x0, y0 = max(clip_x, 0), max(clip_y, 0)
        x1 = min(assigned[0], size.columns, clip_x + clip_columns)
        y1 = min(assigned[1], size.rows, clip_y + clip_rows)
        if x1 <= x0 or y1 <= y0:
            return
        layer = ffi.new("ArgandPanelLayer *", {
            "source": source,
            "region": {"origin": {"x": x0, "y": y0}, "size": {"columns": x1 - x0, "rows": y1 - y0}},
            "viewport": {"origin": {"x": x0, "y": y0}, "size": {"columns": x1 - x0, "rows": y1 - y0}},
            "pose": {"scale": {"x": 1.0, "y": 1.0}, "opacity": 1.0}})
        lib.argand_paint_project_panels(context._handle(), layer, 1)

    def event(self, event: object) -> None:
        if event.phase != lib.ARGAND_EVENT_TARGET:
            return
        kind = event.kind
        pastes = False
        if kind == lib.ARGAND_EVENT_KEY:
            key, modifiers, state = event.key
            if modifiers & lib.ARGAND_MOD_CONTROL and key in (ord("q"), ord("c")) and state != lib.ARGAND_KEY_RELEASE:
                selected = ffi.new("ArgandEvent *", {"kind": lib.ARGAND_EVENT_COPY, "at": event._event.at})
                if key == ord("q") or not self.player.exhibit.dispatch(selected, event):
                    self.player.quit = True
                else:
                    event.consume()
                return
            pastes = clipboard_key(key, modifiers=modifiers, state=state) == lib.ARGAND_EVENT_PASTE
        used = self.player.exhibit.dispatch(event._event, event)
        if kind == lib.ARGAND_EVENT_POINTER_DOWN:
            event.take_capture()
        elif kind == lib.ARGAND_EVENT_POINTER_UP:
            event._reply.capture = lib.ARGAND_CAPTURE_RELEASE
        # The tree sends a key's text only when the key was not consumed: a key that types a character is left for its
        # text to follow, unless the exhibit used the key itself. A paste key that nothing used is the host's, which pastes.
        if used or not (kind == lib.ARGAND_EVENT_KEY and (pastes or types(*event.key))):
            event.consume()
        event.invalidate()


class Player:
    """The exhibit, the stage tree it is shown in, and the per-frame step."""

    def __init__(self, exhibit: Exhibit) -> None:
        self.exhibit = exhibit
        self.tree = Tree()
        self.stage = self.tree.mount(Stage(self), focusable=True, hit_testable=True)
        self.quit = False
        self.motion = lib.ARGAND_MOTION_REDUCED if exhibit.reduced else lib.ARGAND_MOTION_FULL

    def close(self) -> None:
        self.tree.close()
        self.exhibit.close()

    def frame(self, now: int, size: tuple[int, int]) -> None:
        """The application's frame callback: advance the exhibit, keep the stage focused and repainting."""
        self.exhibit.advance(now, size)
        if self.tree.focus is None:
            try:
                self.tree.set_focus(self.stage)
            except NativeError:  # not placed until the first publish
                pass
        self.tree.invalidate(self.stage, lib.ARGAND_INVALIDATE_PAINT)


# ---- frame dumps -------------------------------------------------------------------------

def _over(below: tuple, above: tuple) -> tuple:
    """`above` composited over `below` in linear light, as the terminal presenter flattens a cell."""
    return tuple(composite_rgba(below, above))


def _rgba(native) -> tuple:
    return native.red, native.green, native.blue, native.alpha


def dump_frame(frame, matte: tuple, path: str) -> None:
    """Write one line per cell, `x y scalar fg bg lead`, and the marks of its letters where it has any, as
    argand_kit_dump_frame does."""
    if frame == ffi.NULL:
        raise RuntimeError("no frame to dump")
    size = lib.argand_frame_size(frame)
    matte = (*matte[:3], 255)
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
            lines.append("%d %d %d %d %d %d%s\n" % (x, y, glyph, flat[0] << 16 | flat[1] << 8 | flat[2],
                                                    bg[0] << 16 | bg[1] << 8 | bg[2], 1 if lead else 0,
                                                    " %d" % cell.letters if cell.letters else ""))
    with open(path, "w") as out:
        out.writelines(lines)


# ---- headless ----------------------------------------------------------------------------

def run_headless(player: Player, size: tuple[int, int], fps: float, seconds: float, dump: str | None) -> bool:
    """Frame k is at k * 1000000 / fps exactly, whatever was run before it."""
    totals = [0.0, 0.0, 0.0]
    frames = 0

    def step(now: int) -> bool:
        nonlocal frames
        t0 = time.perf_counter()
        player.frame(now, size)
        t1 = time.perf_counter()
        player.tree.tick(now, player.motion)
        t2 = time.perf_counter()
        player.tree.publish(*size)
        t3 = time.perf_counter()
        totals[0] += t1 - t0
        totals[1] += t2 - t1
        totals[2] += t3 - t2
        frames += 1
        return True

    step(0)
    end = int(seconds * 1e6 + 0.5)
    index = 1
    while not player.quit:
        now = int(index * 1e6 / fps + 0.5)
        if now > end:
            break
        step(now)
        index += 1
    if dump:
        dump_frame(lib.argand_tree_frame(player.tree._handle()), (0, 0, 0, 255), dump)
    if os.environ.get("ARGAND_KIT_PROFILE") and frames:
        ex = player.exhibit
        print("%d frames: update %.2f ms (feed %.2f, advance %.2f, render %.2f), tick %.2f ms, publish %.2f ms per frame"
              % (frames, totals[0] / frames * 1e3, ex.spent[0] / frames * 1e3, ex.spent[1] / frames * 1e3,
                 ex.spent[2] / frames * 1e3, totals[1] / frames * 1e3, totals[2] / frames * 1e3), file=sys.stderr)
    return not player.exhibit.failed


# ---- the terminal ------------------------------------------------------------------------

def run_terminal(player: Player, size: tuple[int, int]) -> int:
    """Raw mode, alternate screen, mouse, paste and focus reporting, resize, synchronized
    differential presentation and signal-safe restore are the SDK's POSIX host's; this
    loop is argand_kit_app_run's."""
    report = ffi.new("ArgandPosixTerminalReport *")
    if lib.argand_posix_terminal_probe(0, 1, ffi.NULL, report) != lib.ARGAND_RESULT_OK or not report.host_available:
        print("argand-play needs a terminal on stdin and stdout (or --dump PATH)", file=sys.stderr)
        return 1
    try:
        columns, rows = os.get_terminal_size(1)
        if columns and rows:
            size = (columns, rows)
    except OSError:
        pass
    indexed = ffi.new("ArgandRgba[]", lib.ARGAND_XTERM256_COLORS)  # lent to the host until it is destroyed
    lib.argand_xterm256_palette(indexed, lib.ARGAND_XTERM256_COLORS)
    options = ffi.new("ArgandPosixHostOptions *", {
        "input_fd": 0, "output_fd": 1, "matte": {"red": 0, "green": 0, "blue": 0, "alpha": 255},
        "palette": {"colors": indexed, "count": lib.ARGAND_XTERM256_COLORS}, "motion": player.motion,
        "output_timeout_ms": 5000, "alternate_screen": True, "hide_cursor": True, "report_focus": True,
        "catch_signals": True})
    options.capabilities = report.capabilities
    options.color_reason, options.ask_color = report.color_reason, report.ask_color
    options.capabilities.clipboard = options.capabilities.links = report.extensions
    # Pictures: with its own pixels where the terminal says it can, else with characters.
    options.capabilities.pictures.way = lib.ARGAND_PICTURES_ASK if report.extensions else lib.ARGAND_PICTURES_CHARACTERS
    epoch = time.monotonic_ns() // 1000
    host = ffi.new("ArgandPosixHost **")
    if lib.argand_posix_host_open(player.tree._handle(), 0, ffi.NULL, options, host) != lib.ARGAND_RESULT_OK:
        print("argand-play could not open the terminal", file=sys.stderr)
        return 1
    status = 0
    frames, busy, slept, started = 0, 0.0, 0.0, time.perf_counter()
    try:
        # Pointer motion with no button held (DEC 1003), and no colour that is one level from what is shown while the
        # picture moves. At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone.
        lib.argand_posix_host_tune(host[0], ffi.new("ArgandPosixHostTuning *",
                                                    {"hover": True, "color_tolerance": 1, "unsynchronized": "TMUX" in os.environ}))
        policy = ffi.new("ArgandDispatchPolicy *", {"clipboard": True})
        step = ffi.new("ArgandPosixStep *")
        current = size
        deadline = time.perf_counter()
        while not player.quit:
            began = time.perf_counter()
            now = time.monotonic_ns() // 1000 - epoch
            if player.exhibit.scene is not None:  # its pictures keep their shape by the cells of this terminal
                player.exhibit.scene.tree.set_cell_pixels(player.tree.cell_pixels)
            player.frame(now, current)
            result = lib.argand_posix_host_step(host[0], now, policy, step)
            if result != lib.ARGAND_RESULT_OK:
                print(f"argand-play: terminal step failed: {NativeError(result)}", file=sys.stderr)
                status = 1
                break
            if step.signal_number:
                status = 128 + step.signal_number
                break
            if step.size.columns:
                current = (step.size.columns, step.size.rows)
            done = time.perf_counter()
            frames += 1
            busy += done - began
            # Pace to a fixed schedule so a late wake-up is made up in the next wait; input
            # ends the wait early and restarts the schedule; a frame that overran does not
            # try to catch up.
            deadline += FRAME_US / 1e6
            if deadline < done:
                deadline = done
            elif select.select([0], [], [], deadline - done)[0]:
                deadline = time.perf_counter()
            slept += time.perf_counter() - done
    finally:
        lib.argand_posix_host_close(host[0])
        lib.argand_posix_host_destroy(host[0])
    elapsed = time.perf_counter() - started
    if status == 1:
        for failure in player.tree._failures:
            print(f"argand-play: {failure}", file=sys.stderr)
    if os.environ.get("ARGAND_KIT_PROFILE") and frames:
        print("%d frames in %.2f s: %.1f fps, %.2f ms busy and %.2f ms waiting per frame"
              % (frames, elapsed, frames / elapsed, busy / frames * 1e3, slept / frames * 1e3), file=sys.stderr)
    return status


# ---- the command line --------------------------------------------------------------------

def exhibit_ids(root: Path) -> list[str]:
    ordered = []
    order = root / "ORDER"
    if order.is_file():
        ordered = [line.strip() for line in order.read_text(encoding="utf-8").splitlines() if line.strip()]
    found = sorted(path.name for path in root.iterdir() if (path / "scene.json").is_file()) if root.is_dir() else []
    return [i for i in ordered if i in found] + [i for i in found if i not in ordered]


def list_exhibits(root: Path) -> int:
    for exhibit_id in exhibit_ids(root):
        line = ""
        source = root / exhibit_id / "feed.c"
        if source.is_file():
            found = re.search(r'\.line\s*=\s*"((?:[^"\\]|\\.)*)"', source.read_text(encoding="utf-8"))
            line = found.group(1) if found else ""
        note = "" if (root / exhibit_id / "feed.py").is_file() else "  (no Python feed: document only)"
        print("%-12s %s%s" % (exhibit_id, line, note))
    return 0


def parse_size(text: str) -> tuple[int, int]:
    found = re.fullmatch(r"(\d+)x(\d+)", text)
    if not found or not int(found.group(1)) or not int(found.group(2)):
        raise argparse.ArgumentTypeError("expected CxR, such as 120x36")
    return int(found.group(1)), int(found.group(2))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="argand_play.py", description="Play one exhibit with the Argand Python binding.")
    parser.add_argument("id", nargs="?", help="the exhibit: a directory of --exhibits")
    parser.add_argument("--list", action="store_true", help="list the exhibits")
    parser.add_argument("--exhibits", default="apps/exhibits", help="the exhibits directory (default apps/exhibits)")
    parser.add_argument("--size", type=parse_size, default=None, help="CxR (headless: default 120x36)")
    parser.add_argument("--fps", type=float, default=60.0, help="headless frames per second (default 60)")
    parser.add_argument("--seconds", type=float, default=None, help="headless: run this long (default 4)")
    parser.add_argument("--dump", metavar="PATH", help="headless: write the last frame as cells")
    parser.add_argument("--reduced", action="store_true", help="reduced motion")
    args = parser.parse_args(argv)
    root = Path(args.exhibits)
    if args.list:
        return list_exhibits(root)
    if not args.id or not ID_PATTERN.fullmatch(args.id):
        parser.print_usage(sys.stderr)
        return 2
    directory = root / args.id
    if not (directory / "scene.json").is_file():
        print(f"{args.id}: no {directory / 'scene.json'}", file=sys.stderr)
        return 2

    exhibit = Exhibit(directory, args.reduced)
    if not exhibit.open():
        print(f"{args.id}: {exhibit.error}", file=sys.stderr)
        exhibit.close()
        return 1
    player = Player(exhibit)
    headless = args.dump is not None or args.seconds is not None
    try:
        if headless:
            fps = args.fps if args.fps > 0 else 60.0
            ok = run_headless(player, args.size or (120, 36), fps, 4.0 if args.seconds is None else args.seconds,
                              args.dump)
            status = 0 if ok else 1
        else:
            status = run_terminal(player, args.size or (120, 36))
    finally:
        player.close()
    if exhibit.failed:
        print(f"{args.id}: {exhibit.error}", file=sys.stderr)
        return 1
    return status


if __name__ == "__main__":
    sys.exit(main())
