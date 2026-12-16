#!/usr/bin/env python3
"""Tests of tools/coverage.py's rule for a source file that holds no code of its own."""
import importlib.util
import os
import sys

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
print("coverage tool:", "ok" if not failures else f"{failures} failed")
sys.exit(1 if failures else 0)
