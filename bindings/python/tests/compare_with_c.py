"""Compare the Python examples with the C examples of the same SDK, cell for cell.

The C examples are built against the same install as the wheel (see the README):

    python tests/compare_with_c.py --widget-sheet build-widget-sheet/widget_sheet \
        --model-view build-model-view/model_view --signal build-signal-c/argand_signal

For every widget kind and state the Python `widget_looks.py` and the C `widget_sheet` write `x y scalar
foreground background` for all 1920 cells of the screen with `--dump`; the model view is compared the same way
for several draw modes and averaging rules. The Signal example's four frames are compared byte for byte. Exits
nonzero on the first difference.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
EXAMPLES = HERE.parent / "examples"
KINDS = ("text", "box", "rule", "progress", "digits", "donut")
# The example's "progress" is the one-bar plot, which the sheet calls "meter"; its "progress" is the stock control.
SHEET_KIND = {"progress": "meter"}
MODEL_CASES = ([], ["--draw", "wire"], ["--draw", "both", "--time", "700", "--average", "oklch"],
               ["--draw", "points", "--size", "40x16", "--background", "202428"],
               ["--average", "srgb-floor", "--unlit"])


def run(command, **options):
    return subprocess.run([str(part) for part in command], check=True, capture_output=True, **options)


def compare_files(label, expected, actual, failures):
    same = expected.read_bytes() == actual.read_bytes()
    print(f"{label}: {'identical' if same else 'DIFFERENT'} ({len(expected.read_text().splitlines())} cells)")
    if not same:
        failures.append(label)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--widget-sheet", type=Path, required=True)
    parser.add_argument("--model-view", type=Path, required=True)
    parser.add_argument("--signal", type=Path, required=True)
    args = parser.parse_args()
    failures = []
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        for kind in KINDS:
            for state in ("default", "active"):
                c_out, py_out = scratch / "c.tsv", scratch / "py.tsv"
                for path in (c_out, py_out):
                    path.unlink(missing_ok=True)
                run([args.widget_sheet, SHEET_KIND.get(kind, kind), state, "--dump", c_out])
                run([sys.executable, EXAMPLES / "widget_looks.py", kind, state, "--dump", py_out])
                compare_files(f"widget {kind} {state}", c_out, py_out, failures)
        sys.path.insert(0, str(EXAMPLES))
        import widget_looks
        obj = scratch / "cube.obj"
        obj.write_text(widget_looks.CUBE)
        for case in MODEL_CASES:
            c_out, py_out = scratch / "c.tsv", scratch / "py.tsv"
            for path in (c_out, py_out):
                path.unlink(missing_ok=True)
            run([args.model_view, obj, *case, "--dump", c_out])
            run([sys.executable, EXAMPLES / "widget_looks.py", "model", "--obj", obj, *case, "--dump", py_out])
            compare_files(f"model {' '.join(case) or 'defaults'}", c_out, py_out, failures)
        script = b"+\n+\n-\nq\n"
        expected = run([args.signal], input=script).stdout
        actual = run([sys.executable, EXAMPLES / "signal_meter.py"], input=script).stdout
        same = expected == actual
        print(f"signal frames: {'identical' if same else 'DIFFERENT'} ({len(expected.splitlines())} lines)")
        if not same:
            failures.append("signal")
    if failures:
        print("FAILED:", ", ".join(failures))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
