#!/usr/bin/env python3
"""The README's table "One program in five languages": its lines, run as they stand.

    python3 tools/readme_lines.py check                each language has its row, the program is there, the line names it
    python3 tools/readme_lines.py run [LANGUAGE...]    run the lines and compare what the programs print
    python3 tools/readme_lines.py run --all            the same, and a language that is not installed is a failure

`run` starts where the README does: in the root of the repository after ./build-argand-now, with the SDK in the folder
`install`. Each program gets the same keys on its input, and all of them have to print the same frames, byte for byte.
A language that is not installed is named and left out; nothing is passed over in silence. Rust and Python fetch what
they build with, so this is for a machine with a network, not for the SDK's own set of tests.
"""
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TITLE = 'One program in five languages'
# What each line needs beside a C compiler and CMake.
NEEDS = {'C': (), 'Rust': ('cargo',), 'Go': ('go',), 'Python': ('python3',), 'TypeScript': ('node',)}
KEYS = '+\n+\n-\n+\nq\n'


def rows(readme):
    """The table as {language: (program, line)}."""
    if f'## {TITLE}\n' not in readme:
        raise ValueError(f'the README has no part "{TITLE}"')
    part = readme.split(f'## {TITLE}\n', 1)[1].split('\n## ', 1)[0]
    found = {}
    for line in part.splitlines():
        cells = [cell.strip() for cell in line.strip().strip('|').split(' | ')] if line.startswith('|') else []
        if len(cells) != 3 or cells[0] in ('Language', '---') or set(cells[0]) == {'-'}:
            continue
        program, command = re.fullmatch(r'\[[^\]]+\]\(([^)]+)\)', cells[1]), re.fullmatch(r'`([^`]+)`', cells[2])
        if not program or not command:
            raise ValueError(f'{cells[0]}: the row needs a link to the program and one line of code, and nothing beside it: {cells[2]}')
        if cells[0] in found:
            raise ValueError(f'{cells[0]} has two rows')
        found[cells[0]] = (program.group(1), command.group(1))
    return found


def check(root):
    """What is wrong with the table, as a list of sentences."""
    with open(os.path.join(root, 'README.md'), encoding='utf-8') as file:
        try:
            table = rows(file.read())
        except ValueError as error:
            return [str(error)]
    wrong = [f'{name} has no row' for name in NEEDS if name not in table] + [f'{name} is not one of the five' for name in table if name not in NEEDS]
    for name, (program, line) in table.items():
        if not os.path.exists(os.path.join(root, program)):
            wrong.append(f'{name}: {program} is not there')
        ends = os.path.splitext(os.path.basename(program))[0]
        if ends not in line and os.path.basename(os.path.dirname(program)) not in line:
            wrong.append(f'{name}: the line does not run {program}: {line}')
        if re.search(r'/path/to|\.\.\.|<[^>]+>', line):
            wrong.append(f'{name}: the line has a place to fill in: {line}')
    return wrong


def run(root, wanted, everything):
    """Run the lines. The number of what went wrong."""
    with open(os.path.join(root, 'README.md'), encoding='utf-8') as file:
        table = rows(file.read())
    frames, failed = {}, 0
    for name in wanted or table:
        if name not in table:
            print(f'{name}: the README has no such row')
            failed += 1
            continue
        missing = [tool for tool in NEEDS.get(name, ()) if not shutil.which(tool)]
        if missing:
            print(f'{name}: LEFT OUT, {missing[0]} is not installed')
            failed += everything
            continue
        line = table[name][1]
        print(f'{name}: {line}', flush=True)
        ran = subprocess.run(['sh', '-c', line], cwd=root, input=KEYS, capture_output=True, text=True)
        if ran.returncode:
            print(f'  FAILED with {ran.returncode}\n' + '\n'.join('  ' + words for words in (ran.stdout + ran.stderr).splitlines()[-20:]))
            failed += 1
            continue
        # A build may say what it does before the program says anything: the frames are what comes last.
        start = ran.stdout.find('Signal level')
        frames[name] = ran.stdout[ran.stdout.rfind('\n', 0, start) + 1:] if start >= 0 else ''
        print(f'  printed {len(frames[name].splitlines())} lines')
        for noise in sorted({words for words in ran.stderr.splitlines() if 'warning' in words.lower()}):
            print(f'  {noise}')
    first = next(iter(frames), None)
    for name, text in frames.items():
        if not text or text != frames[first]:
            print(f'{name} does not print what {first} prints' if text else f'{name} printed no frame')
            failed += 1
    if first and not failed:
        print(f'{len(frames)} of {len(NEEDS)} languages print the same frames: {", ".join(frames)}')
    return failed


def main(arguments):
    if arguments[:1] == ['check'] and len(arguments) == 1:
        wrong = check(ROOT)
        print(*wrong or ['the README\'s five lines name programs that are there'], sep='\n')
        return bool(wrong)
    if arguments[:1] == ['run']:
        everything = '--all' in arguments
        return bool(run(ROOT, [a for a in arguments[1:] if a != '--all'], everything))
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
