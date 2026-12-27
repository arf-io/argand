#!/usr/bin/env python3
"""One idea, one type: find public records and lists that say the same thing twice.

    python3 tools/duplicate_types.py check [DIR]    fail when two public types are the same
    python3 tools/duplicate_types.py list [DIR]     print every group, the kept ones too

DIR is the folder of headers, include/argand by default.

Two records are the same when their fields are the same, in the same order, with the same types and
names. Two enums are the same when their members are the same words after the prefix each shares
(ARGAND_EDITOR_LINE_START and ARGAND_MODAL_LINE_START are both LINE_START), in the same order. Comments
and spacing do not count.

Some pairs are kept apart on purpose. They are listed in KEPT below with the reason; a new pair is not
added there without one.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADERS = os.path.join(ROOT, "include", "argand")

# Pairs kept apart, each with its reason.
KEPT = {
    frozenset(("ArgandBackdropSample", "ArgandPictureCrop")): "a point of a field with its extent, in cells; and shares of a picture, where a size of zero is the rest of it",
}


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def records_and_lists(text):
    """(kind, name, normalized body) for every named struct and enum typedef of the text."""
    text = strip_comments(text)
    found = []
    for m in re.finditer(r"typedef\s+(struct|enum)\s+(\w+)?\s*\{(.*?)\}\s*(\w+)\s*;", text, flags=re.S):
        kind, body, name = m.group(1), m.group(3), m.group(4)
        if kind == "struct":
            fields = " ".join(body.split())
            found.append(("record", name, fields))
        else:
            members = [part.split("=")[0].strip() for part in body.split(",") if part.strip()]
            values = [part.split("=")[1].strip() if "=" in part else "" for part in body.split(",") if part.strip()]
            if not members:
                continue
            prefix = members[0]
            for member in members[1:]:
                while not member.startswith(prefix):
                    prefix = prefix[:-1]
            prefix = prefix[: prefix.rfind("_") + 1] if "_" in prefix else ""
            if len(members) == 1:
                prefix = members[0][: members[0].rfind("_") + 1]
            words = [member[len(prefix):] for member in members]
            found.append(("list", name, " ".join(w + ("=" + v if v else "") for w, v in zip(words, values))))
    return found


def groups(folder):
    seen = {}
    for file in sorted(os.listdir(folder)):
        if not file.endswith(".h"):
            continue
        with open(os.path.join(folder, file), encoding="utf-8") as f:
            for kind, name, body in records_and_lists(f.read()):
                seen.setdefault((kind, body), []).append((name, file))
    return [(kind, body, names) for (kind, body), names in seen.items() if len({n for n, _ in names}) > 1]


def main(argv):
    if len(argv) not in (2, 3) or argv[1] not in ("check", "list"):
        print(__doc__.strip())
        return 2
    folder = argv[2] if len(argv) == 3 else HEADERS
    if not os.path.isdir(folder):
        print(f"duplicate types: no folder {folder}")
        return 2
    found = groups(folder)
    failing = 0
    for kind, body, names in found:
        pair = frozenset(n for n, _ in names)
        reason = KEPT.get(pair)
        if argv[1] == "list" or not reason:
            where = ", ".join(f"{n} ({f})" for n, f in names)
            print(f"{'kept' if reason else 'the same'} {kind}: {where}" + (f": {reason}" if reason else f"\n    {body[:160]}"))
        failing += not reason
    if argv[1] == "check":
        if failing:
            print(f"duplicate types: {failing} group(s) say the same thing twice; merge them, or keep them apart in KEPT with the reason")
            return 1
        print(f"duplicate types: none in the public headers ({len(found)} kept on purpose)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
