#!/usr/bin/env python3
"""What each entry of a component pack is made of, worked out from its commands.

    contents.py --vocabulary V.json [PACK.json ...]        text, to stdout
    contents.py --vocabulary V.json --json [PACK.json ...] the same as JSON
    contents.py --vocabulary V.json --markdown OUT.md      docs/PACK-CONTENTS.md (all shipped packs)
    contents.py --vocabulary V.json --markdown OUT.md --check   fail if OUT.md differs

V.json is the scene vocabulary of the library (argand_scene_help, which `scene_json
--help-doc` writes); the op titles come from it. Nothing here is written by hand:
change a pack and run it again. How the lists are worked out is in docs/PACKS.md,
"Contents and tree".
"""

import argparse
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from resolve import resolve  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PACKS = os.path.join(ROOT, "packs")
DOC = os.path.join(ROOT, "docs", "PACK-CONTENTS.md")

TREE_LINES = 14   # parts shown for one entry in the document; the tool prints them all

# Fields whose value is a named stock thing, and what to call it.
NAMED = {"look": "material", "transition": "transition", "sky": "sky", "stage": "stage", "weather": "weather",
         "surfaceField": "surface field", "windowBackground": "window background", "stars": None}
# Fields that name a resource of the component.
REFERENCES = ("fill", "material", "fillPaint", "inkPaint", "mesh", "texture", "paint", "frame", "image", "font", "art")


CUTS = (" (", " of ", " to ", " with ", " around ", " filled", " from ", " drawn", " over ", " pushed", " projected", " mixed",
        " on ", " through ", " in ", " under ", " by ", " laid")


def title_of(help_text):
    """The op's plain title: the first sentence of its help, cut where it starts to explain, without its article."""
    text = re.split(r"(?<=[.:;])\s|\n", help_text.strip())[0].rstrip(".:;")
    for cut in CUTS:
        at = text.find(cut)
        if at > 0:
            text = text[:at]
    text = re.sub(r"^(An?|The) ", "", text)
    return text[:1].upper() + text[1:]


def titles(vocabulary):
    """op -> (kind, title)."""
    return {op["op"]: (op["kind"], title_of(op["help"])) for op in vocabulary["operations"]}


def walk(value, key=None):
    """Every (key, value) pair of a JSON value, depth first."""
    if isinstance(value, dict):
        for k, v in value.items():
            yield k, v
            yield from walk(v, k)
    elif isinstance(value, list):
        for v in value:
            yield from walk(v, key)


def plain(value):
    return isinstance(value, str) and not value.startswith("$")


def contents(component, vocab):
    commands = component["commands"]
    hidden = set(component.get("hidden", []))
    elements = [c for c in commands if vocab.get(c["op"], ("element",))[0] == "element"]
    resources = [c for c in commands if vocab.get(c["op"], ("element",))[0] == "resource"]
    other = [c for c in commands if c not in elements and c not in resources]
    by_id = {c["id"]: c for c in elements}
    # The tree: an element is a child of its `parent`; the entry's root has none.
    children = {}
    roots = []
    for c in elements:
        parent = c.get("parent")
        if parent in by_id:
            children.setdefault(parent, []).append(c["id"])
        else:
            roots.append(c["id"])
    tree = []

    def add(ident, depth, inside_hidden):
        c = by_id[ident]
        shown_hidden = inside_hidden or ident in hidden
        tree.append({"id": ident, "op": c["op"], "title": vocab[c["op"]][1], "depth": depth, "hidden": ident in hidden,
                     "inHidden": shown_hidden and ident not in hidden})
        for child in children.get(ident, []):
            add(child, depth + 1, shown_hidden)

    for r in roots:
        add(r, 0, False)
    counts = {}
    for c in elements:
        counts[c["op"]] = counts.get(c["op"], 0) + 1
    used = {}
    resource_ids = {r["id"] for r in resources}
    for c in commands:
        for key, value in walk(c):
            if isinstance(value, str) and value in resource_ids and value != c["id"]:
                used.setdefault(value, []).append(c["id"])
    res = []
    for r in resources:
        res.append({"id": r["id"], "op": r["op"], "title": vocab[r["op"]][1], "usedBy": sorted(set(used.get(r["id"], [])))})
    materials, transitions, effects, scenery = set(), set(), set(), set()
    for c in commands:
        if c["op"] == "material":
            materials.add(str(c["stock"]) if c.get("stock") else "material from paints")
        elif c["op"] == "paint":
            field = c.get("field") if isinstance(c.get("field"), dict) else {}
            materials.add("paint " + str(c.get("kind", "")) + (f" ({field['pattern']})" if "pattern" in field else ""))
        for key, value in walk(c):
            if key == "look" and plain(value):
                materials.add(value)
            elif key == "transition" and plain(value):
                transitions.add(value)
            elif key in ("sky", "stage", "weather", "surfaceField", "windowBackground") and plain(value):
                scenery.add(f"{NAMED[key]} {value}")
            elif key == "reveal" and isinstance(value, dict):
                effects.add("reveal " + str(value.get("style", "fade")))
            elif key == "effect" and isinstance(value, dict):
                glyphs = value.get("glyphs")
                effects.add("glyph " + (glyphs.get("kind", "effect") if isinstance(glyphs, dict) else "effect"))
            elif key in ("fillEffects", "inkEffects") and isinstance(value, list):
                for e in value:
                    if isinstance(e, dict) and "kind" in e:
                        effects.add(f"{key[:-7]} {e['kind']}")
            elif key == "emitter" and isinstance(value, dict):
                effects.add("particle emitter")
            elif key == "flight" and isinstance(value, dict):
                effects.add("camera flight " + str(value.get("kind", "")))
            elif key == "expression" and isinstance(value, dict):
                effects.add("expression " + "/".join(sorted(value)))
            elif key == "paintHook" and plain(value):
                effects.add("paint hook " + value)
    for c in elements:
        if c["op"] == "text-effect":
            effects.add("text effect")
    return {
        "name": component["name"], "title": component["title"], "size": component["size"],
        "description": component["description"],
        "components": [{"op": op, "title": vocab[op][1], "count": n} for op, n in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))],
        "resources": res,
        "materials": sorted(materials), "transitions": sorted(transitions), "effects": sorted(effects), "scenery": sorted(scenery),
        "rules": [rule_text(r) for r in component.get("rules", [])],
        "params": [{"name": k, "default": v.get("default"), "help": v.get("help", "")} for k, v in sorted(component.get("params", {}).items())],
        "targets": sorted(component.get("targets", {})),
        "hidden": sorted(hidden), "tree": tree, "otherCommands": len(other),
    }


def rule_text(rule):
    source = f" from {rule['source']}" if "source" in rule else ""
    what = rule.get("do", "")
    target = f" {rule['target']}" if "target" in rule else ""
    field = f".{rule['field']}" if "field" in rule else ""
    return f"when {rule.get('when', '?')}{source}: {what}{target}{field}"


def load(paths, vocab):
    documents, files = {}, {}
    for path in paths:
        with open(path, encoding="utf-8") as f:
            pack = json.load(f)
        if pack.get("format") not in ("argand.pack.v1", "argand.pack.v2"):
            continue
        documents[pack["name"]] = pack
        files[pack["name"]] = os.path.basename(path)
    resolved = resolve(documents)      # what a component made from another holds, worked out
    return [{"pack": name, "title": pack["title"], "file": files[name], "entries": [contents(c, vocab) for c in resolved[name]["components"]]}
            for name, pack in documents.items()]


def plural(n, word):
    return f"{n} {word}"


def entry_lines(e, limit=None):
    out = []
    parts = ", ".join(f"{c['count']} × {c['title']}" + (f" ({c['op']})" if c['title'].lower() != c['op'] else "") for c in e["components"])
    out.append(f"Parts: {parts}.")
    if e["resources"]:
        out.append("Resources: " + "; ".join(f"{r['id']} ({r['title']}; used by {len(r['usedBy'])})" for r in e["resources"]) + ".")
    for label, key in (("Materials", "materials"), ("Transitions", "transitions"), ("Effects", "effects"), ("Scenery", "scenery")):
        if e[key]:
            out.append(f"{label}: " + ", ".join(e[key]) + ".")
    if e["params"]:
        out.append("Params: " + ", ".join(f"{p['name']} = {json.dumps(p['default'])}" for p in e["params"]) + ".")
    if e["rules"]:
        out.append("Rules: " + "; ".join(e["rules"]) + ".")
    if e["targets"]:
        out.append("Can be dropped on: " + ", ".join(e["targets"]) + ".")
    if e["hidden"]:
        out.append("Not made until a rule shows them: " + ", ".join(e["hidden"]) + ".")
    tree = e["tree"]
    shown = tree if limit is None else tree[:limit]
    out.append("Tree:")
    for t in shown:
        mark = " [hidden]" if t["hidden"] else (" [inside a hidden part]" if t["inHidden"] else "")
        out.append("  " * (t["depth"] + 1) + f"{t['id']}  {t['op']}{mark}")
    if len(shown) < len(tree):
        out.append(f"  ... {len(tree) - len(shown)} more parts")
    return out


def text(packs):
    out = []
    for p in packs:
        out.append(f"{p['pack']}: {p['title']} ({len(p['entries'])} entries)")
        for e in p["entries"]:
            out.append(f"\n{e['name']}  {e['title']}  {e['size'][0]}x{e['size'][1]}")
            out.extend("  " + line for line in entry_lines(e))
        out.append("")
    return "\n".join(out)


def markdown(packs):
    out = ["# Pack contents", "",
           "What each entry of each shipped pack is made of: its parts by kind, its resources, the materials,",
           "transitions and effects it names, its rules and parameters, and its tree. Generated by",
           "[`tools/packs/contents.py`](../tools/packs/contents.py) from the commands of the packs;",
           "the test `pack_contents_current` fails when it differs. How the lists are worked out:",
           "[PACKS.md](PACKS.md#contents-and-tree). A tree shows the first "
           f"{TREE_LINES} parts; `contents.py PACK.json` prints all of them.", ""]
    for p in packs:
        out += [f"## {p['title']}", "", f"`packs/{p['file']}`, {len(p['entries'])} entries.", ""]
        for e in p["entries"]:
            out += [f"### {p['pack']}/{e['name']}", "", f"{e['title']}, {e['size'][0]}x{e['size'][1]} cells.", ""]
            for line in entry_lines(e, TREE_LINES):
                if line == "Tree:":
                    out += ["", "```"]
                    out.append(line)
                else:
                    out.append(line if line.startswith(" ") else line + "  ")
            out += ["```", ""] if any(l == "Tree:" for l in entry_lines(e, TREE_LINES)) else [""]
    return "\n".join(out).rstrip() + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("packs", nargs="*", help="pack files; all shipped packs when none is given")
    ap.add_argument("--vocabulary", required=True, help="the scene vocabulary (scene_json --help-doc)")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--markdown", metavar="OUT", help="write the document (or with --check, compare it)")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    with open(args.vocabulary, encoding="utf-8") as f:
        vocab = titles(json.load(f))
    paths = args.packs or sorted(glob.glob(os.path.join(PACKS, "*.json")))
    if args.markdown:
        paths = sorted(glob.glob(os.path.join(PACKS, "*.json")))
    packs = load(paths, vocab)
    if args.markdown:
        doc = markdown(packs)
        if args.check:
            with open(args.markdown, encoding="utf-8") as f:
                if f.read() != doc:
                    print(f"{args.markdown} is out of date: run contents.py --vocabulary V --markdown {args.markdown}", file=sys.stderr)
                    return 1
            print(f"{args.markdown} is current")
            return 0
        with open(args.markdown, "w", encoding="utf-8") as f:
            f.write(doc)
        return 0
    print(json.dumps(packs, indent=1, ensure_ascii=False) if args.json else text(packs))
    return 0


if __name__ == "__main__":
    sys.exit(main())
