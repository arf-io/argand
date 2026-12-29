#!/usr/bin/env python3
"""The C part of the Swift package, from the lists in CMakeLists.txt.

    python3 tools/swift_sources.py            write bindings/swift/Sources/CArgand
    python3 tools/swift_sources.py --check    say what is not as it would be written

A Swift package compiles the files that lie in a target's folder, and a package
that is used by address may not set compiler flags. So each source of the library
gets a file of two lines there: one that keeps the compiler from joining a
multiplication and an addition, as CMake's -ffp-contract=off does, and one that
includes the source. Nothing is copied.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = pathlib.Path("bindings/swift/Sources/CArgand")
TARGETS = ("argand", "argand_graph", "argand_spatial", "argand_simulation")
# Windows and pages of their own have hosts of their own; a Swift program has the view.
HOSTS = {"gpu.h", "gtk_host.h", "posix_host.h", "web_host.h", "windows_host.h"}


def sources(cmake):
    """The C files of the library and its optional parts, in the order CMake has them."""
    found = []
    for name in TARGETS:
        start = rf"(?:add_library\({name} STATIC|target_sources\({name} PRIVATE)"
        blocks = re.findall(start + r"([^)]*)\)", cmake)
        if not blocks:
            raise SystemExit(f"CMakeLists.txt has no library {name}")
        for block in blocks:
            for variable in re.findall(r"\$\{(\w+)\}", block):
                kept = re.search(rf"set\({variable}\s([^)]*)\)", cmake)
                if not kept:
                    raise SystemExit(f"CMakeLists.txt does not say what {variable} is")
                block += kept.group(1)
            found += re.findall(r"\bsrc/[\w/]+\.c\b", block)
    if len(found) != len(set(found)):
        raise SystemExit("CMakeLists.txt names a source twice")
    return found


def files(root):
    """What the folder holds: a path in it, and the text."""
    out = {}
    up = "../" * len(OUT.parts)
    for source in sources((root / "CMakeLists.txt").read_text()):
        if not (root / source).is_file():
            raise SystemExit(f"{source} is not there")
        name = source.removeprefix("src/").replace("/", "_")
        out[name] = f'#pragma STDC FP_CONTRACT OFF\n#include "{up}{source}"\n'
    headers = sorted(path.name for path in (root / "include/argand").glob("*.h") if path.name not in HOSTS)
    lines = "".join(f"#include <argand/{name}>\n" for name in headers)
    out["include/CArgand.h"] = f"/* Made by tools/swift_sources.py: every header but those of the other hosts. */\n{lines}"
    out["include/module.modulemap"] = 'module CArgand {\n    umbrella header "CArgand.h"\n    export *\n}\n'
    return out


def main(words):
    if words not in ([], ["--check"]):
        raise SystemExit(__doc__)
    folder = ROOT / OUT
    link, there = folder / "include/argand", pathlib.Path("../" * (len(OUT.parts) + 1) + "include/argand")
    want = files(ROOT)
    have = {str(path.relative_to(folder)): path for path in folder.rglob("*")
            if path.is_file() and "argand" not in path.relative_to(folder).parts}
    wrong = sorted([name for name, text in want.items() if name not in have or have[name].read_text() != text]
                   + [name for name in have if name not in want]
                   + ([] if link.is_symlink() and link.readlink() == there else ["include/argand"]))
    if words:
        for name in wrong:
            print(f"{OUT / name}: not as tools/swift_sources.py writes it")
        print(f"{len(want)} files, {len(wrong)} to write")
        return 1 if wrong else 0
    for name, path in have.items():
        if name not in want:
            path.unlink()
    for name, text in want.items():
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        if name in wrong:
            (folder / name).write_text(text)
    if "include/argand" in wrong:
        link.unlink(missing_ok=True)
        link.symlink_to(there)
    print(f"{len(want)} files, {len(wrong)} written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
