#!/usr/bin/env python3
"""Every description of the product in one file, to read and change by hand, and back into the sources.

    python3 tools/descriptions.py export [FILE]     write them all to FILE (docs/DESCRIPTIONS.md)
    python3 tools/descriptions.py apply [FILE]      put what FILE says back where each one came from
    python3 tools/descriptions.py check [FILE]      fail when FILE and the sources differ

FILE is Markdown. Each description is a comment that names it, then its text:

    <!-- front/fashionably-late/text -->
    This trefoil knot has 1320 vertices. ...

Change the text, keep the comment, and run apply. A heading may hold a line break: write it as two lines. Text is
taken as it is written, without Markdown; a blank line ends it. apply refuses a name it does not know, and changes
nothing when one of them cannot be written.

Where they come from: the front page (apps/front/story.h: each stop's heading and text, and the line of each way
on), the documentation's index (site/pages.mjs), the exhibits (apps/exhibits/*/feed.c, and feed.ts where it has
them too) and the packs (tools/packs/make_packs.py; run it after apply to write packs/ again).
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT = os.path.join(ROOT, 'docs', 'DESCRIPTIONS.md')

# A double-quoted literal of C, JavaScript or Python, and a single-quoted one of JavaScript or Python.
DOUBLE = r'"(?:[^"\\\n]|\\.)*"'
SINGLE = r"'(?:[^'\\\n]|\\.)*'"


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8') as f:
        return f.read()


def decode(literal, language):
    """The text a literal holds."""
    body = literal[1:-1]
    if language == 'c' or literal[0] == '"':
        # C and JSON escapes are the same for what these strings hold; \xNN is C's own.
        body = re.sub(r'\\x([0-9a-fA-F]{2})((?:\\x[0-9a-fA-F]{2})*)',
                      lambda m: bytes.fromhex((m.group(0)).replace('\\x', '')).decode('utf-8', 'replace'), body)
        return json.loads('"' + body.replace("\\'", "'") + '"')
    return json.loads('"' + body.replace('"', '\\"').replace("\\'", "'") + '"')


def encode(text, quote):
    """The text as a literal with that quote, the same in C, JavaScript and Python for what these strings hold."""
    inner = json.dumps(text, ensure_ascii=False)[1:-1]
    if quote == "'":
        inner = inner.replace('\\"', '"').replace("'", "\\'")
    return quote + inner + quote


class Found:
    """One description: its name, where it is, and the span of its literal there."""
    def __init__(self, name, path, start, end, language):
        self.name, self.path, self.start, self.end, self.language = name, path, start, end, language

    def literal(self, text):
        return text[self.start:self.end]


def slug(text):
    return re.sub(r'[^a-z0-9]+', '-', text.lower()).strip('-')


def front():
    path = 'apps/front/story.h'
    text = read(path)
    found = []
    stops = text[text.index('static const Stop stops[] = {'):text.index('};', text.index('static const Stop stops[] = {'))]
    base = text.index('static const Stop stops[] = {')
    for m in re.finditer(r'\{(NULL|' + DOUBLE + r'),\s*(' + DOUBLE + r'),\s*(' + DOUBLE + r'),\s*\n?\s*(STOP_[A-Z]+),\s*(NULL|' + DOUBLE + ')', stops):
        heading, piece = decode(m.group(2), 'c'), m.group(5)
        name = slug(decode(piece, 'c') if piece != 'NULL' else heading.replace('\n', ' '))
        found.append(Found('front/%s/heading' % name, path, base + m.start(2), base + m.end(2), 'c'))
        found.append(Found('front/%s/text' % name, path, base + m.start(3), base + m.end(3), 'c'))
    samples = text.index('static const Sample samples[] = {')
    for m in re.finditer(r'\{(' + DOUBLE + r'), (?:NULL|' + DOUBLE + r'),\s*\{(?:NULL|' + DOUBLE + r'(?:,\s*' + DOUBLE + r')*)\},\s*(' + DOUBLE + r'),\s*(' + DOUBLE + r')\}',
                         text[samples:text.index('\n};', samples)]):
        name = slug(decode(m.group(1), 'c').replace('\n', ' '))
        found.append(Found('front/under/%s/title' % name, path, samples + m.start(2), samples + m.end(2), 'c'))
        found.append(Found('front/under/%s/text' % name, path, samples + m.start(3), samples + m.end(3), 'c'))
    ways = text.index('static const Way ways[] = {')
    for m in re.finditer(r'\{(FROM_[A-Z]+),\s*(' + DOUBLE + r'),\s*(' + DOUBLE + r'),\s*(' + DOUBLE + r')\}', text[ways:]):
        found.append(Found('front/way/%s' % slug(decode(m.group(2), 'c')), path, ways + m.start(4), ways + m.end(4), 'c'))
    return found


def docs_index():
    path = 'site/pages.mjs'
    text = read(path)
    found = []
    for m in re.finditer(r"\{slug: '([a-z0-9-]+)', source: " + SINGLE + r", title: (" + SINGLE + r"), line: (" + SINGLE + r")\}", text):
        found.append(Found('docs/%s/title' % m.group(1), path, m.start(2), m.end(2), 'js'))
        found.append(Found('docs/%s/line' % m.group(1), path, m.start(3), m.end(3), 'js'))
    return found


def exhibits():
    found = []
    for ident in sorted(os.listdir(os.path.join(ROOT, 'apps', 'exhibits'))):
        c = os.path.join('apps', 'exhibits', ident, 'feed.c')
        if not os.path.exists(os.path.join(ROOT, c)):
            continue
        text = read(c)
        for member in ('title', 'line'):
            m = re.search(r'\.' + member + r' = (' + DOUBLE + ')', text)
            if m:
                found.append(Found('exhibits/%s/%s' % (ident, member), c, m.start(1), m.end(1), 'c'))
        ts = os.path.join('apps', 'exhibits', ident, 'feed.ts')
        if os.path.exists(os.path.join(ROOT, ts)):
            text = read(ts)
            for member in ('title', 'line'):
                m = re.search(r'export const ' + member + r' = (' + DOUBLE + ')', text)
                if m:
                    found.append(Found('exhibits/%s/%s' % (ident, member), ts, m.start(1), m.end(1), 'js'))
    return found


def packs():
    path = 'tools/packs/make_packs.py'
    text = read(path)
    found = []
    # Each pack, in the list PACKS: ("name", "Title", "Description", maker).
    start = text.index('\nPACKS = [')
    listing = text[start:text.index('\n]\n', start)]
    for m in re.finditer(r'\(\s*"([a-z0-9-]+)",\s*(' + DOUBLE + r'),\s*(' + DOUBLE + r'),', listing):
        found.append(Found('packs/%s/title' % m.group(1), path, start + m.start(2), start + m.end(2), 'py'))
        found.append(Found('packs/%s/description' % m.group(1), path, start + m.start(3), start + m.end(3), 'py'))
    # Each component written out: component("name", "Title", "Description", ...), and those made from a base.
    for m in re.finditer(r'component\(\s*"([a-z0-9-]+)",\s*(' + DOUBLE + r'),\s*(' + DOUBLE + r'),', text):
        found.append(Found('pack-components/%s/title' % m.group(1), path, m.start(2), m.end(2), 'py'))
        found.append(Found('pack-components/%s/description' % m.group(1), path, m.start(3), m.end(3), 'py'))
    for m in re.finditer(r'\{"name": "([a-z0-9-]+)", "title": (' + DOUBLE + r'),\s*"description": (' + DOUBLE + ')', text):
        found.append(Found('pack-components/%s/title' % m.group(1), path, m.start(2), m.end(2), 'py'))
        found.append(Found('pack-components/%s/description' % m.group(1), path, m.start(3), m.end(3), 'py'))
    return found


def everything():
    return front() + docs_index() + exhibits() + packs()


def texts():
    """name -> its text, and name -> every place it is written (an exhibit's title is in two files)."""
    values, places = {}, {}
    for f in everything():
        text = decode(f.literal(read(f.path)), f.language)
        if f.name in values and values[f.name] != text:
            sys.exit('descriptions: %s says two things in %s and elsewhere; make them the same first' % (f.name, f.path))
        values[f.name] = text
        places.setdefault(f.name, []).append(f)
    return values, places


HEAD = '''# Descriptions

Every description of the product, in one place. Change the text under a comment and keep the comment; a
blank line ends a text, and a line break inside a heading is a new line. Then run

    python3 tools/descriptions.py apply
    python3 tools/packs/make_packs.py

to put them back where they come from. `tools/descriptions.py export` writes this file again from the
sources.
'''

SECTIONS = [('front/', 'The front page'), ('docs/', 'The documentation index'), ('exhibits/', 'The exhibits'),
            ('packs/', 'The packs'), ('pack-components/', 'The components of the packs')]


def document():
    values, _ = texts()
    out = [HEAD]
    for prefix, title in SECTIONS:
        out.append('\n## %s\n' % title)
        for name, value in values.items():
            if name.startswith(prefix):
                out.append('\n<!-- %s -->\n%s\n' % (name, value))
    return ''.join(out)


def parse(text):
    found = {}
    for m in re.finditer(r'<!-- ([a-z0-9/_-]+) -->\n(.*?)(?=\n\n|\n<!--|\n## |\Z)', text, re.S):
        found[m.group(1)] = m.group(2).rstrip('\n')
    return found


def apply(path):
    wanted = parse(open(path, encoding='utf-8').read())
    values, places = texts()
    unknown = sorted(set(wanted) - set(values))
    if unknown:
        sys.exit('descriptions: %s names what is not in the sources: %s' % (path, ', '.join(unknown)))
    edits = {}
    for name, text in wanted.items():
        if text == values[name]:
            continue
        for f in places[name]:
            quote = f.literal(read(f.path))[0]
            edits.setdefault(f.path, []).append((f.start, f.end, encode(text, quote)))
    for file, changes in edits.items():
        text = read(file)
        for start, end, literal in sorted(changes, reverse=True):
            text = text[:start] + literal + text[end:]
        with open(os.path.join(ROOT, file), 'w', encoding='utf-8') as f:
            f.write(text)
    changed = sum(1 for name in wanted if wanted[name] != values[name])
    print('descriptions: %d changed, in %d files' % (changed, len(edits)))
    if any(path.endswith('make_packs.py') for path in edits):
        print('descriptions: run python3 tools/packs/make_packs.py to write packs/ again')


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ('export', 'apply', 'check'):
        sys.exit(__doc__)
    path = sys.argv[2] if len(sys.argv) > 2 else DEFAULT
    if sys.argv[1] == 'export':
        with open(path, 'w', encoding='utf-8') as f:
            f.write(document())
        print('descriptions: %d written to %s' % (len(texts()[0]), os.path.relpath(path, ROOT)))
    elif sys.argv[1] == 'apply':
        apply(path)
    else:
        if open(path, encoding='utf-8').read() != document():
            sys.exit('descriptions: %s differs from the sources: run tools/descriptions.py export, or apply' % os.path.relpath(path, ROOT))
        print('descriptions: %s is the sources' % os.path.relpath(path, ROOT))


if __name__ == '__main__':
    main()
