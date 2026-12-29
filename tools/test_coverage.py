#!/usr/bin/env python3
"""Tests of tools/coverage.py's rules: a source file that holds no code of its own, a total that fell, a profile cut short."""
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("coverage_tool", os.path.join(HERE, "coverage.py"))
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)
failures = 0


def expect(condition, what):
    global failures
    if not condition:
        failures += 1
        print("FAILED:", what)


with open(os.path.join(tool.ROOT, "src", "spatial_exact.c")) as f:
    count = len(f.read().splitlines())
expect(tool.only_directives("src/spatial_exact.c", set(range(1, count + 1))), "a file of includes holds no code")
with open(os.path.join(tool.ROOT, "src", "spatial.c")) as f:
    lines = f.read().splitlines()
code = {i + 1 for i, line in enumerate(lines) if line.strip().endswith(";")}
expect(code and not tool.only_directives("src/spatial.c", code), "lines with statements hold code")
expect(not tool.only_directives("src/no_such_file.c", {1}), "a file that is not there is not taken as empty")
expect(tool.below(95.8, 95.8) is None and tool.below(96.4, 95.8) is None, "the same total or a higher one passes")
expect(tool.below(95.76, 95.8) is None, "what differs from run to run is not a fall")
expect("95.70%" in (tool.below(95.70, 95.8) or ""), "a lower total is refused, and told")


def cut_short():
    """A program that is killed while it writes its profile leaves the beginning of one. The others still count, the
    torn one is named, and with nothing but torn ones there is no result."""
    if not shutil.which("clang") or not (shutil.which("xcrun") or any(shutil.which("llvm-profdata" + end) for end in ["", *(f"-{n}" for n in range(14, 26))])):
        print("(no clang with llvm-profdata: the merging of profiles is not tested)")
        return
    profdata = tool.tool("llvm-profdata")
    with tempfile.TemporaryDirectory() as folder:
        source, program = os.path.join(folder, "one.c"), os.path.join(folder, "one")
        with open(source, "w") as f:
            f.write("int main(void) { return 0; }\n")
        subprocess.run(["clang", "-fprofile-instr-generate", "-fcoverage-mapping", source, "-o", program], check=True)
        profiles = [os.path.join(folder, name) for name in ("whole.profraw", "torn.profraw", "empty.profraw")]
        for path in profiles:
            subprocess.run([program], env=dict(os.environ, LLVM_PROFILE_FILE=path), check=True)
        os.truncate(profiles[1], os.path.getsize(profiles[1]) // 2)
        os.truncate(profiles[2], 0)

        def merge(chosen):
            merged = os.path.join(folder, "merged.profdata")
            if os.path.exists(merged):
                os.remove(merged)
            try:
                torn = tool.merge(profdata, chosen, os.path.join(folder, "list.txt"), merged)
            except SystemExit as stop:
                return str(stop), None
            shown = subprocess.run(profdata + ["show", "--all-functions", merged], capture_output=True, text=True, check=True).stdout
            return torn, "main" in shown
        expect(merge(profiles[:1]) == ([], True), "a whole profile is merged, and nothing is said")
        expect(merge(profiles) == (profiles[1:], True), "the torn ones are named, and the whole one counts")
        expect(merge(profiles[1:]) == ("coverage: none of the 2 profiles can be read", None), "nothing but torn ones is no result")


cut_short()
print("coverage tool:", "ok" if not failures else f"{failures} failed")
sys.exit(1 if failures else 0)
