#!/usr/bin/env python3
"""Checks that every name a library shares with a program it is linked into begins with argand_.

    inner_names.py NM LIBRARY...

The names that are the library's own business are given an argand_inner_ name in src/inner_names.h. One that is left out
could be taken by a program's own function of that name, and the linker says nothing."""
import subprocess
import sys

# What a compiler puts there itself: instrumentation, and helpers of a sanitizer or of a coverage run.
COMPILER = ('__', 'asan.', 'llvm.')


def shared(listing, leading):
    """The names in what nm -g printed that are defined and can be seen from outside."""
    names = set()
    for line in listing.splitlines():
        words = line.split()
        if len(words) < 2 or len(words[-2]) != 1 or words[-2] in 'Uwv':
            continue
        name = words[-1]
        names.add(name[1:] if leading and name.startswith('_') else name)
    return names


def left_out(names):
    return sorted(n for n in names if not n.startswith(('argand_',) + COMPILER))


def main(nm, *libraries):
    wrong = 0
    for library in libraries:
        run = subprocess.run([nm, '-g', library], capture_output=True, text=True)
        if run.returncode:
            print(f'{library}: {run.stderr.strip()}')
            return 2
        lines = run.stdout
        leading = any(word.startswith('_argand_') for line in lines.splitlines() for word in line.split()[-1:])
        names = shared(lines, leading)
        if not any(n.startswith('argand_') for n in names):
            print(f'{library}: no name of Argand was found in it, so nothing was checked')
            return 2
        for name in left_out(names):
            print(f'{library}: {name} can be taken by a program that has one of the same name; give it a line in src/inner_names.h')
            wrong += 1
    print(f'{wrong} names left out')
    return 1 if wrong else 0


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    sys.exit(main(*sys.argv[1:]))
