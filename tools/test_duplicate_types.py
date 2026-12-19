#!/usr/bin/env python3
"""Tests of tools/duplicate_types.py: it finds records and lists that say the same thing, and only those."""
import os
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "duplicate_types.py")
failures = 0


def run(headers):
    with tempfile.TemporaryDirectory() as folder:
        for name, text in headers.items():
            with open(os.path.join(folder, name), "w") as f:
                f.write(text)
        done = subprocess.run([sys.executable, TOOL, "check", folder], capture_output=True, text=True)
        return done.returncode, done.stdout


def expect(condition, what):
    global failures
    if not condition:
        failures += 1
        print("FAILED:", what)


# The same record in two headers, comments and spacing aside.
code, out = run({"a.h": "typedef struct ArgandAFd { int fd; bool want_read, want_write; } ArgandAFd;\n",
                 "b.h": "typedef struct ArgandBFd {\n    int fd; /* the descriptor */\n    bool want_read,  want_write;\n} ArgandBFd;\n"})
expect(code == 1 and "ArgandAFd" in out and "ArgandBFd" in out, f"two equal records are refused: {code} {out}")
# The same list under two prefixes.
code, out = run({"a.h": "typedef enum ArgandAMode { ARGAND_A_DRIVE, ARGAND_A_MIRROR } ArgandAMode;\n",
                 "b.h": "typedef enum ArgandBMode { ARGAND_B_HOST_DRIVE, ARGAND_B_HOST_MIRROR } ArgandBMode;\n"})
expect(code == 1 and "ArgandAMode" in out and "ArgandBMode" in out, f"two equal lists are refused: {code} {out}")
# Lists with the same words in another order, or other values, are different things.
code, out = run({"a.h": "typedef enum ArgandAMode { ARGAND_A_DRIVE, ARGAND_A_MIRROR } ArgandAMode;\n",
                 "b.h": "typedef enum ArgandBMode { ARGAND_B_MIRROR, ARGAND_B_DRIVE } ArgandBMode;\n"
                        "typedef enum ArgandCMode { ARGAND_C_DRIVE = 1, ARGAND_C_MIRROR = 2 } ArgandCMode;\n"})
expect(code == 0, f"different lists pass: {code} {out}")
# Records that differ in a field's type or name pass.
code, out = run({"a.h": "typedef struct ArgandA { int x, y; } ArgandA;\n",
                 "b.h": "typedef struct ArgandB { double x, y; } ArgandB;\ntypedef struct ArgandC { int x, z; } ArgandC;\n"})
expect(code == 0, f"different records pass: {code} {out}")
# A folder that is not there is refused.
done = subprocess.run([sys.executable, TOOL, "check", "/nonexistent/folder"], capture_output=True, text=True)
expect(done.returncode == 2, f"a missing folder is refused: {done.returncode}")
print("duplicate types tool:", "ok" if not failures else f"{failures} failed")
sys.exit(1 if failures else 0)
