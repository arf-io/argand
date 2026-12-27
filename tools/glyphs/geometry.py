#!/usr/bin/env python3
"""Write the shapes of the block characters that cell fitting and the painters use, from their Unicode names.

usage: geometry.py [--check]

A sextant or an octant fills some of the 2 x 3 or 2 x 4 parts of its cell, which its name numbers from the upper left,
row by row. A wedge is the part of the cell on one side of a line between two named points. From the names in
unicode/*/UnicodeData.txt this writes

    src/glyph_geometry.inc             the character of every mask, and which of 4 x 8 samples each eighth and wedge covers
    src/glyph_outlines.inc             the octants' masks and the wedges' outlines, for the GTK 4 window host
    apps/kit/kit_glyph_outlines.inc     the same, for the app kit's window
    gallery/web/glyph-geometry.mjs     the same, for the page

whose last table tools/render/cells2png.py reads too. --check writes nothing and fails when a file would change.
"""
import sys
from fractions import Fraction as F
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ACROSS, DOWN, FINE = 4, 8, 16

# What an outline's coordinates count: sixths of the cell across and down.
POINTS = {'UPPER LEFT': (0, 0), 'UPPER MIDDLE LEFT': (0, 2), 'LOWER MIDDLE LEFT': (0, 4), 'LOWER LEFT': (0, 6),
          'UPPER CENTRE': (3, 0), 'LOWER CENTRE': (3, 6),
          'UPPER RIGHT': (6, 0), 'UPPER MIDDLE RIGHT': (6, 2), 'LOWER MIDDLE RIGHT': (6, 4), 'LOWER RIGHT': (6, 6)}
CORNERS = [(0, 0), (6, 0), (6, 6), (0, 6)]
SIDES = {'UPPER': [(0, 0), (6, 0)], 'RIGHT': [(6, 0), (6, 6)], 'LOWER': [(6, 6), (0, 6)], 'LEFT': [(0, 6), (0, 0)]}

# The octant masks that are no character named BLOCK OCTANT, because they stood elsewhere before: bit k is part k + 1.
ELSEWHERE = {0: ' ', 255: 'FULL BLOCK', 0x0f: 'UPPER HALF BLOCK', 0xf0: 'LOWER HALF BLOCK', 0x55: 'LEFT HALF BLOCK', 0xaa: 'RIGHT HALF BLOCK',
             0x05: 'QUADRANT UPPER LEFT', 0x0a: 'QUADRANT UPPER RIGHT', 0x50: 'QUADRANT LOWER LEFT', 0xa0: 'QUADRANT LOWER RIGHT',
             0xa5: 'QUADRANT UPPER LEFT AND LOWER RIGHT', 0x5a: 'QUADRANT UPPER RIGHT AND LOWER LEFT',
             0xf5: 'QUADRANT UPPER LEFT AND LOWER LEFT AND LOWER RIGHT', 0x5f: 'QUADRANT UPPER LEFT AND UPPER RIGHT AND LOWER LEFT',
             0xaf: 'QUADRANT UPPER LEFT AND UPPER RIGHT AND LOWER RIGHT', 0xfa: 'QUADRANT UPPER RIGHT AND LOWER LEFT AND LOWER RIGHT',
             0xc0: 'LOWER ONE QUARTER BLOCK', 0xfc: 'LOWER THREE QUARTERS BLOCK', 0x03: 'UPPER ONE QUARTER BLOCK', 0x3f: 'UPPER THREE QUARTERS BLOCK',
             0x01: 'LEFT HALF UPPER ONE QUARTER BLOCK', 0x02: 'RIGHT HALF UPPER ONE QUARTER BLOCK',
             0x40: 'LEFT HALF LOWER ONE QUARTER BLOCK', 0x80: 'RIGHT HALF LOWER ONE QUARTER BLOCK',
             0x14: 'MIDDLE LEFT ONE QUARTER BLOCK', 0x28: 'MIDDLE RIGHT ONE QUARTER BLOCK'}


def names():
    """The name of every block character, by scalar, and the other way round."""
    data = sorted(REPO.glob('unicode/*/UnicodeData.txt'))[-1]
    found = {}
    for line in data.read_text(encoding='ascii').splitlines():
        scalar, name = line.split(';', 2)[:2]
        scalar = int(scalar, 16)
        if scalar == 0x20 or 0x2580 <= scalar <= 0x259f or 0x1cd00 <= scalar <= 0x1ceb3 or 0x1fb00 <= scalar <= 0x1fbef:
            found[scalar] = ' ' if scalar == 0x20 else name
    return found


def masks(kind, count, elsewhere, named):
    """The scalar of every mask of `count` parts."""
    scalars = {name: scalar for scalar, name in named.items()}
    out = {mask: scalars[name] for mask, name in elsewhere.items()}
    for scalar, name in named.items():
        if name.startswith(f'BLOCK {kind}-'):
            mask = sum(1 << (int(digit) - 1) for digit in name.rsplit('-', 1)[1])
            if mask in out:
                sys.exit(f'{name} has the shape of {named[out[mask]]}')
            out[mask] = scalar
    if sorted(out) != list(range(1 << count)):
        sys.exit(f'{kind}: {len(out)} of {1 << count} masks have a character')
    return [out[mask] for mask in range(1 << count)]


def side(a, b, p):
    return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])


def cut(a, b, keep):
    """The part of the cell on the side of the line a b on which `keep` lies, as an outline."""
    want = side(a, b, keep)
    out = []
    for i, p in enumerate(CORNERS):
        q = CORNERS[(i + 1) % 4]
        sp, sq = side(a, b, p) * want, side(a, b, q) * want
        if sp >= 0:
            out.append(p)
        if sp * sq < 0:
            t = F(sp, sp - sq)
            out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return [tuple(int(v) for v in p) for p in out]


def wedges(named):
    """Each wedge as (scalar, outline in sixths)."""
    out = []
    for scalar, name in sorted(named.items()):
        if ' BLOCK DIAGONAL ' in name:
            corner, line = name.split(' BLOCK DIAGONAL ')
            a, b = line.split(' TO ')
            out.append((scalar, cut(POINTS[a], POINTS[b], POINTS[corner])))
        elif name.endswith(' TRIANGULAR ONE QUARTER BLOCK'):
            out.append((scalar, SIDES[name.split()[0]] + [(3, 3)]))
        elif name.endswith(' TRIANGULAR THREE QUARTERS BLOCK'):
            there = name[:-len(' TRIANGULAR THREE QUARTERS BLOCK')].split(' AND ')
            gone = next(s for s in SIDES if s not in there)
            first, last = SIDES[gone]
            start = CORNERS.index(last)
            out.append((scalar, [CORNERS[(start + k) % 4] for k in range(4)] + [(3, 3)]))
            assert out[-1][1][3] == first
    if len(out) != 52:
        sys.exit(f'{len(out)} wedges, not 52')
    return out


def inside(outline, x, y):
    """Whether a point is in an outline, by how often a ray crosses it."""
    found = False
    for i, (ax, ay) in enumerate(outline):
        bx, by = outline[(i + 1) % len(outline)]
        if (ay > y) != (by > y) and x < ax + (bx - ax) * (y - ay) / (by - ay):
            found = not found
    return found


def covered(outlines):
    """Which of 4 x 8 samples each outline covers most of, as a mask, row by row. A sample cut exactly in half goes to
    whichever of a shape and its counterpart comes first, so that the two always make a whole cell."""
    out, shares = [], []
    for outline in outlines:
        share = [sum(inside(outline, 6 * (column + (i + .5) / FINE) / ACROSS, 6 * (row + (j + .5) / FINE) / DOWN)
                     for j in range(FINE) for i in range(FINE)) for row in range(DOWN) for column in range(ACROSS)]
        rest = [FINE ** 2 - v for v in share]
        out.append(out[shares.index(rest)] ^ 0xffffffff if rest in shares else
                   sum(1 << k for k, v in enumerate(share) if 2 * v >= FINE ** 2))
        shares.append(share)
    return out


def eighths(named):
    """The eighth blocks that are no half block and end where a sample does, as (scalar, outline in sixths)."""
    out = [(0x2580 + k, [(0, F(48 - 6 * k, 8)), (6, F(48 - 6 * k, 8)), (6, 6), (0, 6)]) for k in (1, 2, 3, 5, 6, 7)]
    out += [(0x2590 - k, [(0, 0), (F(6 * k, 8), 0), (F(6 * k, 8), 6), (0, 6)]) for k in (2, 6)]
    words = ('LOWER ONE EIGHTH', 'LOWER ONE QUARTER', 'LOWER THREE EIGHTHS', 'LOWER FIVE EIGHTHS', 'LOWER THREE QUARTERS',
             'LOWER SEVEN EIGHTHS', 'LEFT ONE QUARTER', 'LEFT THREE QUARTERS')
    for (scalar, _), word in zip(out, words):
        if named[scalar] != word + ' BLOCK':
            sys.exit(f'U+{scalar:04X} is {named[scalar]}')
    return out


def rows(values, per):
    return ['    ' + ' '.join(v + ',' for v in values[i:i + per]) for i in range(0, len(values), per)]


def utf8(scalar):
    return '"' + ''.join('\\x%02x' % b for b in chr(scalar).encode()) + '"' if scalar != 32 else '" "'


def built():
    named = names()
    halves = {0: ' ', 63: 'FULL BLOCK', 0x15: 'LEFT HALF BLOCK', 0x2a: 'RIGHT HALF BLOCK'}
    sextants, octants, cuts = masks('SEXTANT', 6, halves, named), masks('OCTANT', 8, ELSEWHERE, named), wedges(named)
    quadrants = [octants[sum((0x05 << (k // 2 * 4) << k % 2) for k in range(4) if mask >> k & 1)] for mask in range(16)]
    head = '/* Written by tools/glyphs/geometry.py from the names in UnicodeData.txt. Parts are numbered from the upper left, row by row. */'
    c = [head]
    for name, table, note in (('quadrants', quadrants, '2 x 2'), ('sextants', sextants, '2 x 3'), ('octants', octants, '2 x 4')):
        c += [f'/* The character of every mask of {note} parts. */', f'static const char glyph_{name}[{len(table)}][5] = {{',
              *rows([utf8(v) for v in table], 8), '};']
    c += ['/* The eighth blocks and the wedges, each with the samples of 4 x 8 it covers: bit k is sample k, row by row. */',
          'typedef struct GlyphShape { char utf8[5]; uint32_t mask; } GlyphShape;']
    for name, shapes in (('eighths', eighths(named)), ('wedges', cuts)):
        found = covered([outline for _, outline in shapes])
        c += [f'static const GlyphShape glyph_{name}[{len(shapes)}] = {{',
              *rows([f'{{{utf8(scalar)}, 0x{mask:08x}}}' for (scalar, _), mask in zip(shapes, found)], 4), '};']
    c.append('')
    new = [(s, m) for m, s in enumerate(octants) if 0x1cd00 <= s <= 0x1cde5]
    old = [(s, m) for m, s in enumerate(octants) if s > 0x259f and not 0x1cd00 <= s <= 0x1cde5]
    assert [s for s, _ in new] == list(range(0x1cd00, 0x1cde6))
    o = [head, '/* The parts U+1CD00 and the octants after it fill, two to a row: bit k is part k + 1. */',
         f'static const uint8_t octant_parts[{len(new)}] = {{', *rows(['0x%02x' % m for _, m in new], 20), '};',
         '/* Those of them that are not in that row. */',
         f'static const struct {{ uint32_t scalar; uint8_t parts; }} octants_elsewhere[{len(old)}] = {{',
         *rows(['{0x%05x, 0x%02x}' % pair for pair in sorted(old)], 6), '};',
         '/* The outlines of U+1FB3C to U+1FB6F, in sixths of the cell. */',
         f'static const struct {{ uint8_t points, at[5][2]; }} wedge_outlines[{len(cuts)}] = {{',
         *[f'    {{{len(outline)}, {{{", ".join("{%d, %d}" % p for p in outline)}}}}},' for _, outline in cuts], '};\n']
    js = ['// Written by tools/glyphs/geometry.py from the names in UnicodeData.txt.',
          '// The parts an octant fills, by scalar: bit k is part k + 1, two to a row from the upper left.',
          'export const OCTANTS = new Map([', *rows(['[0x%05x, %d]' % pair for pair in sorted(new + old)], 10), ']);',
          '// The outline of a wedge, in sixths of the cell: x, y, x, y ...', 'export const WEDGES = new Map([',
          *[f'    [0x{scalar:05x}, [{", ".join(str(v) for p in outline for v in p)}]],' for scalar, outline in cuts], ']);\n']
    outlines = '\n'.join(o)
    return {'src/glyph_geometry.inc': '\n'.join(c), 'src/glyph_outlines.inc': outlines, 'apps/kit/kit_glyph_outlines.inc': outlines,
            'gallery/web/glyph-geometry.mjs': '\n'.join(js)}


def main():
    if sys.argv[1:] not in ([], ['--check']):
        sys.exit(__doc__)
    changed = [name for name, text in built().items()
               if not (REPO / name).is_file() or (REPO / name).read_text(encoding='ascii') != text]
    if sys.argv[1:]:
        if changed:
            sys.exit('run tools/glyphs/geometry.py: it would change ' + ' and '.join(changed))
        return
    for name, text in built().items():
        (REPO / name).write_text(text, encoding='ascii')
    print('changed: ' + (', '.join(changed) or 'nothing'))


if __name__ == '__main__':
    main()
