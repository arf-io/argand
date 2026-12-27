#!/usr/bin/env python3
"""Find sprintf and vsprintf in the C sources: prints that are told no size.

    python3 tools/unbounded_prints.py check [DIR ...]    fail when a C source calls one, and name the place

Without a DIR it looks at the folders of this repository that hold C: src, include, apps, examples, tests,
tools, bindings and gallery. Folders that a build makes are left out.

Why it matters beyond tidiness: Apple's headers mark sprintf as deprecated, and with the address sanitizer
that mark is no longer hidden, so one call stops a build with -DARGAND_SANITIZE=ON on a Mac, where warnings
are errors. snprintf with the room that was allocated says the same and builds everywhere.

A name in a comment or in a string does not count, and neither does a longer name (snprintf, my_sprintf).
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FOLDERS = ("src", "include", "apps", "examples", "tests", "tools", "bindings", "gallery")
ENDINGS = (".c", ".h", ".inc", ".m", ".cc", ".cpp")
LEFT_OUT = ("node_modules", "target", "dist", ".venv", "__pycache__")
CALL = re.compile(r"(?<![A-Za-z0-9_])(v?sprintf)\s*\(")


def code_only(text):
    """The text with comments and the insides of strings and characters blanked; line breaks stay."""
    out = []
    i, n = 0, len(text)
    while i < n:
        two = text[i:i + 2]
        if two == "//":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif two == "/*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join("\n" if c == "\n" else " " for c in text[i:j]))
            i = j
        elif text[i] in "\"'":
            quote, j = text[i], i + 1
            while j < n and text[j] != quote and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(quote + " " * max(j - i - 2, 0) + (quote if j - i >= 2 else ""))
            i = j
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def calls(text):
    """(line, name) for every call in the text."""
    code = code_only(text)
    return [(code.count("\n", 0, m.start()) + 1, m.group(1)) for m in CALL.finditer(code)]


def sources(folders):
    for folder in folders:
        if os.path.isfile(folder):
            yield folder
            continue
        for at, names, files in os.walk(folder):
            names[:] = sorted(d for d in names if d not in LEFT_OUT and not d.startswith(("build", "install", ".")))
            for name in sorted(files):
                if name.endswith(ENDINGS):
                    yield os.path.join(at, name)


def main(argv):
    if len(argv) < 2 or argv[1] != "check":
        print(__doc__)
        return 2
    folders = argv[2:] or [os.path.join(ROOT, f) for f in FOLDERS]
    missing = [f for f in folders if not os.path.exists(f)]
    if missing:
        print("unbounded_prints: no such folder: " + ", ".join(missing))
        return 2
    found = read = 0
    for path in sources(folders):
        read += 1
        with open(path, encoding="utf-8", errors="replace") as f:
            for line, name in calls(f.read()):
                found += 1
                print("%s:%d: %s is told no size; use snprintf with the room it has" % (os.path.relpath(path), line, name))
    if not read:
        print("unbounded_prints: no C source in " + ", ".join(folders))
        return 2
    print("unbounded_prints: %d in %d sources" % (found, read))
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
