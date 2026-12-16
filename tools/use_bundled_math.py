#!/usr/bin/env python3
"""Point the library's sources at the bundled math (src/argand_math.h).

  use_bundled_math.py [--check] [ROOT]

Rewrites calls to the C library's transcendental functions in ROOT/src
(default: this repository) to their <argand/numeric.h> names, so frames
do not depend on the platform's libm: sin -> argand_sin, and likewise cos,
tan, atan, atan2, exp, expm1, log, log1p, pow, cbrt and hypot. A file it
changes gets #include "argand_math.h" after its last include. Comments and
string literals are left alone, as are member names (a.sin(), p->exp()).
Running it twice changes nothing the second time.

Operations IEEE 754 rounds exactly (sqrt, fma, floor, fmod, ...) are left
on <math.h>; see src/argand_math.h. Any other libm name the sources use (asin,
tanh, log2, float variants, a function pointer to sin, ...) is reported,
not rewritten, and makes the exit status 1 so it is not missed. --check
reports what would change without writing.
"""
import re, sys
from pathlib import Path

BUNDLED = ['sin', 'cos', 'tan', 'atan', 'atan2', 'exp', 'expm1', 'log', 'log1p', 'pow', 'cbrt', 'hypot']
EXACT = ['sqrt', 'fma', 'floor', 'ceil', 'round', 'trunc', 'nearbyint', 'rint', 'lround', 'llround', 'lrint',
         'llrint', 'fmod', 'remainder', 'remquo', 'fabs', 'fmin', 'fmax', 'fdim', 'copysign', 'frexp', 'ldexp',
         'scalbn', 'scalbln', 'ilogb', 'logb', 'modf', 'nextafter', 'nexttoward']
OTHER = ['asin', 'acos', 'sinh', 'cosh', 'tanh', 'asinh', 'acosh', 'atanh', 'exp2', 'log2', 'log10', 'erf',
         'erfc', 'tgamma', 'lgamma', 'sincos', '__sincos', '__sincos_stret', 'exp10', '__exp10']
LIBM = set(BUNDLED + EXACT + OTHER)
LIBM |= {name + suffix for name in list(LIBM) for suffix in ('f', 'l')}
LIBM |= {'__builtin_' + name for name in list(LIBM)}
SKIP = {'argand_math.h'}

TOKEN = re.compile(r'''(?P<skip>//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')'''
                   r'''|(?P<name>(?<![\w.])(?<!->)[A-Za-z_]\w*)''', re.S)

def rewrite(text):
    """Return (new text, rewritten count, uncovered [(line, name, how)])."""
    out, count, uncovered, at = [], 0, [], 0
    for match in TOKEN.finditer(text):
        name = match.group('name')
        if not name or name not in LIBM:
            continue
        follows = text[match.end():match.end() + 40].lstrip()
        call = follows.startswith('(')
        line = text.count('\n', 0, match.start()) + 1
        if name in BUNDLED and call:
            out.append(text[at:match.start()]); out.append('argand_' + name); at = match.end(); count += 1
        elif name.lstrip('_').startswith('builtin_') or name in OTHER or name[:-1] in LIBM - set(EXACT) or call:
            if name in EXACT:
                continue
            uncovered.append((line, name, 'call' if call else 'reference'))
        elif name in BUNDLED and not declares(text, name):
            # sin passed as a function pointer still reaches the C library.
            uncovered.append((line, name, 'reference'))
    out.append(text[at:])
    return ''.join(out), count, uncovered

def declares(text, name):
    """The file declares a variable or parameter of this name (not a libm use)."""
    return re.search(r'(?:\b(?:double|float|int|unsigned|long|size_t|bool|u?int\w*_t|Argand\w+|const)\s*\*?\s*'
                     r'|,\s*)' + re.escape(name) + r'\s*[,;=)\[]', text) is not None

def add_include(text):
    if re.search(r'^\s*#\s*include\s+"argand_math\.h"', text, re.M):
        return text
    includes = list(re.finditer(r'^\s*#\s*include\s+[<"][^>"]+[>"][^\n]*\n', text, re.M))
    position = includes[-1].end() if includes else 0
    return text[:position] + '#include "argand_math.h"\n' + text[position:]

def main(argv):
    check = '--check' in argv
    args = [a for a in argv if a != '--check']
    root = Path(args[0]) if args else Path(__file__).resolve().parents[1]
    files = sorted(p for p in (root / 'src').glob('*.[ch]') if p.name not in SKIP)
    total, changed, missed = 0, 0, []
    for path in files:
        text = path.read_text()
        new, count, uncovered = rewrite(text)
        missed += [(path.relative_to(root), *u) for u in uncovered]
        if count:
            new = add_include(new)
        if new != text:
            changed += 1; total += count
            print(f'{path.relative_to(root)}: {count} call(s)')
            if not check:
                path.write_text(new)
    print(f'{"would rewrite" if check else "rewrote"} {total} call(s) in {changed} file(s)')
    for path, line, name, how in missed:
        print(f'{path}:{line}: {name}: {how} not covered by the bundled math', file=sys.stderr)
    return 1 if missed else 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
