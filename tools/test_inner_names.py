#!/usr/bin/env python3
"""Tests of tools/inner_names.py: it names what a program could take from the library, and only that."""
import os
import stat
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "inner_names.py")
failures = 0


def run(listing, code=0):
    """The tool, with a stand-in for nm that prints a listing."""
    with tempfile.TemporaryDirectory() as folder:
        text = os.path.join(folder, "listing")
        with open(text, "w") as f:
            f.write(listing)
        nm = os.path.join(folder, "nm")
        with open(nm, "w") as f:
            f.write(f"#!/bin/sh\ncat '{text}'\nexit {code}\n")
        os.chmod(nm, stat.S_IRWXU)
        done = subprocess.run([sys.executable, TOOL, nm, "libsome.a"], capture_output=True, text=True)
        return done.returncode, done.stdout


def check(what, got, code, *words):
    global failures
    if got[0] == code and all(w in got[1] for w in words):
        return
    failures += 1
    print(f"FAILED {what}: {got}")


GOOD = "scene.c.o:\n0000000000000010 T argand_scene_create\n0000000000000020 T argand_inner_scene_words\n                 U malloc\n"
check("names that begin with argand_", run(GOOD), 0, "0 names")
check("a function that does not", run(GOOD + "0000000000000030 T scene_words\n"), 1, "scene_words", "src/inner_names.h", "1 names")
check("data that does not", run(GOOD + "0000000000000030 R style_fields\n0000000000000030 D held\n"), 1, "style_fields", "held", "2 names")
check("a weak one that is defined", run(GOOD + "0000000000000030 W place\n"), 1, "place")
check("what is wanted from elsewhere", run(GOOD + "                 w pthread_create\n                 U place\n"), 0)
check("a leading underscore", run(GOOD.replace(" argand_", " _argand_").replace("malloc", "_malloc") + "0000000000000030 T _place\n"), 1, " place can")
check("what a sanitizer adds", run(GOOD + "0000000000000030 T asan.module_ctor\n0000000000000030 D __odr_asan_gen_x\n"), 0)
check("a library with nothing of Argand in it", run("0000000000000010 T other\n"), 2, "nothing was checked")
check("a listing that fails", run(GOOD, 1), 2)

print("inner_names: ok" if not failures else f"inner_names: {failures} failed")
sys.exit(1 if failures else 0)
