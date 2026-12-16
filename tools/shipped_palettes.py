#!/usr/bin/env python3
"""Writes src/shipped_palettes.c from palettes/argand.json, or with --check says whether it is as it would be written.

The library has the palettes as tables, so a program needs no file to offer them."""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'src', 'shipped_palettes.c')


def rgba(color):
    return '{%d, %d, %d, 255}' % tuple(int(color[i:i + 2], 16) for i in (1, 3, 5)) if color else '{0, 0, 0, 0}'


def view(text):
    if not text:
        return '{NULL, 0}'
    if not text.isascii():
        sys.exit(f'{text}: only ASCII is written here')
    return '{%s, %d}' % (json.dumps(text), len(text))


def source():
    with open(os.path.join(ROOT, 'palettes', 'argand.json'), encoding='utf-8') as file:
        palettes = json.load(file)
    colors, entries, at = [], [], 0
    for palette in palettes:
        colors.append('    ' + ', '.join(rgba(c) for c in palette['colors']) + ',')
        entries.append('    {%s, %s, %s, %s,\n     %s, %s, {colors + %d, %d}},' % (
            *(view(palette.get(key)) for key in ('id', 'name', 'group', 'note')), rgba(palette.get('background')), rgba(palette.get('ink')), at,
            len(palette['colors'])))
        at += len(palette['colors'])
    return '''/* The palettes of palettes/argand.json. Written by tools/shipped_palettes.py: change the file, then run it. */
#include <argand/palette.h>

#include <string.h>

static const ArgandRgba colors[] = {
%s
};

static const ArgandNamedPalette palettes[] = {
%s
};

size_t argand_shipped_palette_count(void) { return sizeof palettes / sizeof *palettes; }

ArgandResult argand_shipped_palette_get(size_t index, ArgandNamedPalette *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_shipped_palette_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = palettes[index];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_shipped_palette_find(ArgandByteView id, size_t *index)
{
    if (!index || (!id.data && id.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < argand_shipped_palette_count(); ++i)
        if (palettes[i].id.count == id.count && id.count && !memcmp(palettes[i].id.data, id.data, id.count)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}
''' % ('\n'.join(colors), '\n'.join(entries))


def main():
    text = source()
    if sys.argv[1:] == ['--check']:
        with open(OUT, encoding='utf-8') as file:
            if file.read() != text:
                sys.exit('src/shipped_palettes.c is not what palettes/argand.json says: run tools/shipped_palettes.py')
        print('The shipped palettes are right.')
    elif sys.argv[1:]:
        sys.exit(__doc__)
    else:
        with open(OUT, 'w', encoding='utf-8', newline='\n') as file:
            file.write(text)


if __name__ == '__main__':
    main()
