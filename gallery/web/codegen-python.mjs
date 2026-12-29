// The scene document is supplied by the Workshop beside the generated program.
export function generatePython({name}) {
    const main = String.raw`"""Play the Argand Workshop scene in scene.json."""
${''}import argparse
${''}import json
${''}import sys
from pathlib import Path


MAX_TIME_US = (1 << 53) - 1
REQUIRED_COMPONENTS = ("graph", "spatial", "simulation")


def checked_time(value):
    if type(value) is not int or not 0 <= value <= MAX_TIME_US:
        raise ValueError(f"expected a microsecond count from 0 to {MAX_TIME_US}")
    return value


def milliseconds(text):
    if not text.isascii() or not text.isdecimal():
        raise argparse.ArgumentTypeError("expected a non-negative whole number of milliseconds")
    try:
        return checked_time(int(text) * 1000)
    except ValueError:
        raise argparse.ArgumentTypeError("time is out of range") from None


def load_scene(path):
    document = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(document, dict):
        raise ValueError("scene.json must contain an object")
    size = document.get("size")
    if (not isinstance(size, list) or len(size) != 2
            or any(type(value) is not int for value in size)
            or not (4 <= size[0] <= 512 and 2 <= size[1] <= 256)):
        raise ValueError("scene.json size must be [columns, rows] within 4–512 columns and 2–256 rows")
    steps = document.get("steps")
    if not isinstance(steps, list):
        raise ValueError("scene.json steps must be an array")
    try:
        time = checked_time(document.get("timeUs"))
    except ValueError as error:
        raise ValueError(f"scene.json timeUs: {error}") from None
    return size, time, steps


def play(scene, steps, time):
    from argand import NativeError

    for index, step in enumerate(steps):
        try:
            if isinstance(step, dict) and "advance" in step and "op" not in step:
                at = checked_time(step["advance"])
                if at > time:
                    break
                scene.advance(at)
            elif isinstance(step, (dict, list)):
                scene.command(json.dumps(step, ensure_ascii=False, allow_nan=False, separators=(",", ":")))
            else:
                raise ValueError("expected a scene command, transaction or advance")
        except (NativeError, ValueError) as error:
            raise ValueError(f"step {index}: {error}") from None
    try:
        scene.advance(time)
    except NativeError as error:
        raise ValueError(f"advance to {time} us: {error}") from None


def packed_rgb(color):
    red, green, blue, _ = color
    return (red << 16) | (green << 8) | blue


def dump(frame, path):
    columns, rows = frame.size
    with path.open("w", encoding="utf-8", newline="\n") as stream:
        for y in range(rows):
            for x in range(columns):
                cell = frame.cell((x, y))
                glyph = cell.glyph
                scalar = 32 if not glyph else ord(glyph) if len(glyph) == 1 else 0xFFFD
                foreground, background = packed_rgb(cell.foreground), packed_rgb(cell.background)
                letters = f"\t{int(cell.lead == (x, y))}\t{int(cell.letters)}" if cell.letters else ""
                stream.write(f"{x}\t{y}\t{scalar}\t{foreground}\t{background}{letters}\n")


def present(scene):
    from argand import NativeError
    from argand.raw import ffi, lib

    stream = sys.stdout.buffer
    terminal = sys.stdout.isatty()
    write_errors = []

    @ffi.callback("ArgandOutputWrite")
    def write(_context, data):
        try:
            if stream.write(ffi.buffer(data.data, data.count)) != data.count:
                raise OSError("incomplete terminal write")
        except (OSError, ValueError) as error:
            write_errors.append(error)
            return lib.ARGAND_RESULT_TRANSPORT_FAILED
        return lib.ARGAND_RESULT_OK

    presenter = ffi.new("ArgandAnsiPresenter *", {
        "capabilities": {
            "color": lib.ARGAND_COLOR_TRUECOLOR,
            "interactive": terminal,
            "utf8": True,
            "glyphs": lib.ARGAND_GLYPH_SET_HALF_BLOCKS | lib.ARGAND_GLYPH_SET_BRAILLE,
            "width": {"ambiguous": lib.ARGAND_WIDTH_ONE, "emoji": lib.ARGAND_WIDTH_TWO},
        },
        "write": write,
    })
    try:
        scene.tree.call_native(None, lambda tree, _: lib.argand_ansi_present(presenter, lib.argand_tree_frame(tree), ffi.NULL, 0))
    except NativeError:
        if write_errors:
            raise write_errors[0] from None
        raise
    if terminal:
        stream.write(b"\n")
    stream.flush()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--time", metavar="MS", type=milliseconds, help="render at a whole millisecond")
    parser.add_argument("--dump", metavar="PATH", type=Path, help="write the frame as cell TSV instead of ANSI")
    args = parser.parse_args()
    try:
        from argand import NativeError, abi_version, available_components
        from argand.scene import Scene
    except ImportError as error:
        parser.exit(1, f"{parser.prog}: install the Argand 0.6.0 Python wheel: {error}\n")
    try:
        missing = sorted(set(REQUIRED_COMPONENTS).difference(available_components()))
        if abi_version() != 3 or missing:
            details = f" (missing: {', '.join(missing)})" if missing else ""
            raise ValueError(f"install the complete Argand 0.6.0 Python wheel{details}")
        size, time, steps = load_scene(Path(__file__).with_name("scene.json"))
        with Scene(spatial=True, graph=True, simulation=True) as scene:
            play(scene, steps, time if args.time is None else args.time)
            frame = scene.render(*size)
            if args.dump is None:
                present(scene)
            else:
                dump(frame, args.dump)
    except (OSError, NativeError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
`;
    const readme = `# ${name} (Python)

Install the complete Argand 0.6.0 Python wheel for your platform. The wheel
must include the graph, spatial and simulation components.

    python -m pip install /path/to/argand-0.6.0-<platform>.whl
    python main.py
    python main.py --time 500 --dump cells.tsv

Keep \`scene.json\` beside \`main.py\`. Without \`--time\`, the program renders at
the project's saved time. Without \`--dump\`, it writes an ANSI frame to a
terminal or plain text to a redirected stream.
The dump lists x, y, Unicode scalar, foreground sRGB and background sRGB.

\`project.json\` reopens in the Workshop (Import).
`;
    return {'main.py': main, 'README.md': readme};
}
