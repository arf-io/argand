#!/usr/bin/env python3
"""Keep the SDK's name the same everywhere: Argand, argand_, ARGAND_ and <argand/...>.

usage: name.py [--check]

A branch from before the names in code changed has others: nocturne, nt_, Nt and NT_, and nk_ or ak_ (nw_ or aw_ on the
web) in the kit the programs are built with. This rewrites them in the files git knows, renames the files that carry them, and puts the comments and the
wrapped lines of C back in their columns. --check changes nothing, lists what it would change and fails when there is
anything. Argand reads none of the earlier names: a program or a file that has them is put right with this.

What is left alone: the Unicode tables, files made from the headers, the record of the names that changed, and names
that the forge keeps (HELD and KEPT).
"""
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
# Files that stay as they are: what earlier versions wrote, and this one.
# raw_api.inc is made from the headers, as strings that are cut in the middle of a name.
HELD = re.compile(r'^(unicode/|tools/name\.py$|tools/(test_)?from_2x\.py$|docs/FROM-2X\.md$|docs/ABI-3-CHANGES\.md$|bindings/(go|typescript/native)/raw_api\.inc$|\.forgejo/publish-private\.txt$)')
# In these, what matches stays.
KEPT = [(re.compile(r'^\.(forgejo|github)/'), r'\bnocturne\|shadyterm\b')]

# A picture or a sound written as letters. No name is so long, and one that seems to be in there is a part of the file.
LETTERS = re.compile(r'[A-Za-z0-9+/]{200,}={0,2}')

A = r'(?<![A-Za-z0-9])'         # not inside of another name; an underscore may stand before
# The name in full, then the prefixes.
FULL = [(re.compile(p), n) for p, n in (
    (r'github\.com/arf-io/nocturne-sdk/bindings/go/v2\b', 'github.com/arf-io/argand/bindings/go'),
    (r'\bnocturne-sdk\b', 'argand'),
    (r'find_(package|dependency)\((Nocturne|NocturneKit) 2\.\d\b', r'find_\1(\2 3.0'),
    (r'\bVisual Argand Stage\b', 'Visual Studio'),     # Microsoft's, which the Studio's new name once took with it
    (r'NOCTURNE', 'ARGAND'), (r'Nocturne', 'Argand'), (r'nocturne', 'argand'))]
PREFIXES = [(re.compile(p), n) for p, n in (
    (r'(?<=-D)NT_', 'ARGAND_'), (A + r'NT_', 'ARGAND_'), (A + r'Nt(?=[A-Z])', 'Argand'), (A + r'nt_', 'argand_'),
    # The kit was nk_ and then ak_, its web part nw_ and then aw_: its files are kit_, its names the SDK's own.
    (A + r'[an]k(_[a-z0-9_]+)?\.(h|c|inc)\b', r'kit\1.\2'), (A + r'[an]k-probe\b', 'kit-probe'),
    (r'(?<=-D)[AN]K_', 'ARGAND_KIT_'), (A + r'[AN]K_', 'ARGAND_KIT_'), (r'(?<![A-Za-z0-9+/=])[AN]k(?=[A-Z][A-Za-z0-9]*(?![A-Za-z0-9+/=]))', 'ArgandKit'), (A + r'[an]k_', 'argand_kit_'),
    (r'(?<=-D)[AN]W_', 'ARGAND_KIT_WEB_'), (A + r'[AN]W_', 'ARGAND_KIT_WEB_'), (A + r'[an]w_', 'argand_kit_web_'))]
ARTICLE = re.compile(r"""(?<!define )\b([Aa])((?:[ \t]+|[ \t]*\n[ \t]*(?://[/!]?|\*|\#|;+)?[ \t]*)["'`*<]{0,2})(?=[Aa]rgand)""")


def named(text, rules=FULL + PREFIXES):
    for pattern, new in rules:
        text = pattern.sub(new, text)
    return text


def opened(line):
    """Where the brackets stand that a line leaves open."""
    stack, quote, at = [], '', 0
    while at < len(line):
        c = line[at]
        if quote:
            if c == '\\':
                at += 1
            elif c == quote:
                quote = ''
        elif c in '"\'':
            quote = c
        elif line.startswith(('//', '/*'), at):
            break
        elif c in '({[':
            stack.append(at)
        elif c in ')}]' and stack:
            stack.pop()
        at += 1
    return stack


def aligned(before, after):
    """C whose lines got longer: what was wrapped under a bracket is put under it again, and comments that stood under
    one another stand so again."""
    old, new = before.split('\n'), after.split('\n')
    if len(old) != len(new):
        return after
    under = {}                      # column after an open bracket, as it was -> as it is
    for i, (a, b) in enumerate(zip(old, new)):
        indent = len(a) - len(a.lstrip(' '))
        if a.strip() and indent in under and not a.lstrip().startswith(('*', '/*')):
            new[i] = b = ' ' * under[indent] + b.lstrip(' ')
        elif a.strip() and (not indent or indent not in under):
            under = {}
        was, now = opened(a), opened(b)
        if len(was) == len(now):
            under.update({x + 1: y + 1 for x, y in zip(was, now) if a[x + 1:].strip()})
    trailing = re.compile(r'^(.*\S)( {2,})(/\*.*|//.*)$')
    i = 0
    while i < len(old):
        m = trailing.match(old[i])
        if not m:
            i += 1
            continue
        column, group = m.start(3), []
        while i < len(old):
            m = trailing.match(old[i])
            if m and m.start(3) == column:
                group.append((i, 'line'))
            elif group and old[i].strip() and len(old[i]) - len(old[i].lstrip(' ')) >= column:
                group.append((i, 'more'))
            else:
                break
            i += 1
        parts = {k: trailing.match(new[k]) for k, kind in group if kind == 'line'}
        if all(parts.values()):
            to = max([column] + [len(p.group(1)) + 2 for p in parts.values()])
            for k, kind in group:
                if kind == 'line':
                    new[k] = parts[k].group(1).ljust(to) + parts[k].group(3)
                else:
                    new[k] = ' ' * (to - column) + new[k]
    return '\n'.join(new)


def rewritten(name, text):
    kept = []

    def keep(match):
        kept.append(match.group(0))
        return f'\0{len(kept) - 1}\0'
    text = LETTERS.sub(keep, text)
    for files, pattern in KEPT:
        if files.match(name):
            text = re.sub(pattern, keep, text)
    after = ARTICLE.sub(lambda m: m.group(1) + 'n' + m.group(2), named(text))
    if after != text and name.endswith(('.c', '.h', '.inc')):
        after = aligned(text, after)
    return re.sub('\0(\\d+)\0', lambda m: kept[int(m.group(1))], after)


def main():
    if sys.argv[1:] not in ([], ['--check']):
        sys.exit(__doc__)
    check = bool(sys.argv[1:])
    files = subprocess.run(['git', 'ls-files', '-z'], cwd=REPO, capture_output=True, text=True, check=True).stdout.split('\0')
    texts = {}
    for name in files:
        path = REPO / name
        if not name or HELD.match(name) or path.is_symlink() or not path.is_file():
            continue
        data = path.read_bytes()
        if b'\0' in data:
            continue
        try:
            texts[name] = data.decode('utf-8')
        except UnicodeDecodeError:
            continue
    found = []
    for name, before in texts.items():
        after = rewritten(name, before)
        if after != before:
            found.append(name)
            if check:
                for number, (a, b) in enumerate(zip(before.split('\n'), after.split('\n')), 1):
                    if a != b:
                        print(f'{name}:{number}: {a.strip()[:140]}')
            else:
                (REPO / name).write_bytes(after.encode('utf-8'))
    for name in files:
        new = named(name)
        if name and new != name and not HELD.match(name):
            found.append(name)
            print(f'{name} -> {new}')
            if not check:
                (REPO / new).parent.mkdir(parents=True, exist_ok=True)
                subprocess.run(['git', 'mv', name, new], cwd=REPO, check=True)
    if check and found:
        sys.exit(f'run tools/name.py: {len(found)} files have an earlier name')
    print(f'{len(found)} files changed' if found else 'the names are right everywhere')


if __name__ == '__main__':
    main()
