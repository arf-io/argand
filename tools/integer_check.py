#!/usr/bin/env python3
"""The integer core (src/integer) as the kernel and a UEFI program would take it.

Compiles it with the kernel's flags by each compiler present and as x86_64 PE
objects for UEFI, and fails on a warning, a floating point or vector
instruction, an undefined symbol beyond those named here, or a call chain that
needs more stack than STACK. With --kbuild DIR it also builds it by the Kbuild
of the kernel headers in DIR (objects only; nothing is loaded)."""

import argparse
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

FILES = ("color", "sky", "text")
FRAME = 1024                          # -Wframe-larger-than, a function
STACK = 2048                          # the deepest chain from any entry, gcc
KERNEL = ["-std=gnu11", "-ffreestanding", "-mno-sse", "-mno-sse2", "-mno-mmx", "-mno-80387", "-mno-red-zone",
          "-mcmodel=kernel", "-fno-pic", "-fno-strict-aliasing", "-fstack-protector-strong",
          f"-Wframe-larger-than={FRAME}", "-Werror", "-Wall", "-Wextra"]
# clang 14 lays jump tables for this target among the code, where objdump reads their numbers as instructions.
UEFI = ["--target=x86_64-unknown-windows", "-std=c11", "-ffreestanding", "-nostdlibinc", "-mno-sse", "-mno-mmx",
        "-mno-80387", "-mno-red-zone", "-fno-jump-tables", f"-Wframe-larger-than={FRAME}", "-Werror", "-Wall", "-Wextra"]
ALLOWED = {"__stack_chk_fail"}        # the kernel has it; UEFI objects may name none
# A vector or x87 register, or a mnemonic of those units.
FLOATING = re.compile(r"%[xyz]mm|%mm[0-7]|%st\b|^\s*[0-9a-f]+:\s+(f[a-z0-9]+|emms|femms|ldmxcsr|stmxcsr)\b")


def run(command):
    done = subprocess.run(command, capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"integer_check: {' '.join(map(str, command))}\n{done.stdout}{done.stderr}")
    return done.stdout


def floating(objdump, path):
    text = run([objdump, "-d", "--no-show-raw-insn", path])
    return [line for line in text.splitlines() if FLOATING.search(line)]


def undefined(nm, paths):
    """What the objects together ask of others."""
    wanted, given = set(), set()
    for path in paths:
        for line in run([nm, path]).splitlines():
            parts = line.split()
            if len(parts) >= 2:
                (wanted if parts[-2] in "Uw" else given).add(parts[-1])
    return wanted - given


def licences(source, tables):
    """Every file of the core, and the generated tables, say the licence that lets the kernel have them."""
    line = "SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0"
    files = sorted(p for p in [*pathlib.Path(source).glob("*.[ch]"), *pathlib.Path(tables).glob("*.h")])
    return [str(p) for p in files if line not in p.read_text().split("\n", 1)[0]], len(files)


def compile_all(command, source, tables, out, suffix):
    out.mkdir(parents=True)
    objects = []
    for name in FILES:
        objects.append(out / (name + suffix))
        run(command + ["-I", source, "-I", tables, "-c", source / (name + ".c"), "-o", objects[-1]])
    return objects


def deepest(graphs):
    """The bytes of the deepest chain in gcc's -fcallgraph-info=su files."""
    frames, calls = {}, {}
    for graph in graphs:
        for line in graph.read_text().splitlines():
            node = re.match(r'node: \{ title: "([^"]+)" label: "[^"]*?(\d+) bytes \(([a-z,]+)\)', line)
            edge = re.match(r'edge: \{ sourcename: "([^"]+)" targetname: "([^"]+)"', line)
            if node:
                if node[3] != "static":
                    sys.exit(f"integer_check: {node[1]} has a {node[3]} frame")
                frames[node[1]] = int(node[2])
            elif edge:
                calls.setdefault(edge[1], set()).add(edge[2])
    total = {}

    def depth(name, above):
        if name in above:
            sys.exit(f"integer_check: {name} recurses")
        if name not in total:
            below = [depth(c, above | {name}) for c in calls.get(name, ())]
            # 8 for the return address. The one indirect call is the caller's
            # console font, whose stack is the caller's.
            total[name] = frames.get(name, 0) + 8 + max(below, default=0)
        return total[name]

    return max(depth(name, frozenset()) for name in frames)


def canary(cc, objdump, nm, work):
    """The two detectors must find what they are for."""
    source = work / "canary.c"
    source.write_text("double outside(double);\ndouble canary(double a) { return outside(a * 1.5); }\n")
    run([cc, "-O2", "-c", source, "-o", work / "canary.o"])
    if not floating(objdump, work / "canary.o") or undefined(nm, [work / "canary.o"]) != {"outside"}:
        sys.exit("integer_check: the checks miss floating point or an undefined symbol")


def kbuild(headers, source, tables, work):
    out = work / "kbuild"
    out.mkdir()
    for path in [*source.glob("*.c"), *source.glob("*.h"), tables / "argand_integer_tables.h"]:
        if path.name != "gentab.c":
            shutil.copy(path, out)
    (out / "Kbuild").write_text("obj-m += argand_integer.o\n"
                                f"argand_integer-y := {' '.join(f + '.o' for f in FILES)}\n"
                                f"ccflags-y += -Wframe-larger-than={FRAME} -Werror\n")
    # Up to the linked object: a module would need a licence line, not decided here.
    run(["make", "-C", headers, f"M={out}", "argand_integer.o"])
    print(f"kbuild ({headers}): clean; asks for {' '.join(sorted(undefined('nm', [out / 'argand_integer.o'])))}")


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--source", type=pathlib.Path, required=True, help="src/integer")
    args.add_argument("--tables", type=pathlib.Path, required=True, help="the folder of argand_integer_tables.h")
    args.add_argument("--kbuild", type=pathlib.Path, help="a kernel headers folder")
    options = args.parse_args()
    source, tables = options.source.resolve(), options.tables.resolve()
    without, files = licences(source, tables)
    if without or not files:
        sys.exit(f"integer_check: no licence line in {without or 'any file: none found'}")
    print(f"{files} files state the core's licence")
    compilers = [c for c in ("gcc", "clang") if shutil.which(c)]
    objdump, nm = shutil.which("objdump"), shutil.which("nm")
    if not compilers or not objdump or not nm:
        print("integer_check: needs gcc or clang, objdump and nm")
        return 77
    with tempfile.TemporaryDirectory() as temporary:
        work = pathlib.Path(temporary)
        canary(compilers[0], objdump, nm, work)
        for cc in compilers:
            own = []
            if cc == "gcc":
                own = ["-nostdinc", "-isystem", run([cc, "-print-file-name=include"]).strip(), "-fcallgraph-info=su"]
            else:
                own = ["-nostdlibinc"]
            for level in ("-O0", "-O2", "-Os"):
                out = work / (cc + level)
                # gcc writes the graph beside the object.
                objects = compile_all([cc, level, *KERNEL, *own], source, tables, out, ".o")
                extra = undefined(nm, objects) - ALLOWED
                found = [line for o in objects for line in floating(objdump, o)]
                if extra or found:
                    sys.exit(f"integer_check: {cc} {level}: undefined {sorted(extra)}, floating {found[:5]}")
                line = f"{cc} {level}, kernel flags: no floating point, undefined only {sorted(undefined(nm, objects))}"
                if cc == "gcc":
                    bytes_ = deepest(sorted(out.glob("*.ci")))
                    if bytes_ > STACK:
                        sys.exit(f"integer_check: {cc} {level}: {bytes_} bytes of stack, over {STACK}")
                    line += f", deepest chain {bytes_} bytes of stack"
                print(line)
        if "clang" in compilers:
            for level in ("-O0", "-O2"):
                objects = compile_all(["clang", level, *UEFI], source, tables, work / ("uefi" + level), ".obj")
                extra = undefined(nm, objects)
                found = [line for o in objects for line in floating(objdump, o)]
                if extra or found:
                    sys.exit(f"integer_check: UEFI {level}: undefined {sorted(extra)}, floating {found[:5]}")
                print(f"clang {level}, x86_64 PE objects: no floating point, nothing undefined")
        else:
            print("integer_check: no clang; the UEFI objects were not built")
        if options.kbuild:
            kbuild(options.kbuild.resolve(), source, tables, work)
    return 0


if __name__ == "__main__":
    sys.exit(main())
