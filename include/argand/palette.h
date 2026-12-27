#ifndef ARGAND_PALETTE_H
#define ARGAND_PALETTE_H

#include <argand/color.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Named palettes in the palettes.json format:
 * a JSON array of objects, each with a string "id", an array "colors" of
 * "#rrggbb" strings or 0..0xffffff integers, and optional "background"
 * and "ink" colors and "name", "group" and "note" strings. In place of
 * "colors" an object "apart" with a "count", and "contrast", "lightness",
 * "chroma" and "turn" as wanted, has them made by argand_colors_apart for
 * the background. Other members are skipped. Strings are borrowed from the set and are UTF-8 without a
 * terminator; an absent background or ink has alpha zero. */
typedef struct ArgandNamedPalette {
    ArgandByteView id, name, group, note;
    ArgandRgba background, ink;
    ArgandPaletteView colors;
} ArgandNamedPalette;

typedef struct ArgandPaletteSet ArgandPaletteSet;

/* Zero limits are 4096 palettes of at most 256 colors each; the input is
 * at most 16 MiB and nests at most 64 deep. Malformed JSON, a duplicate
 * member, a duplicate id, a wrong type or a color out of range is
 * INVALID_ARGUMENT; exceeding a limit is OUT_OF_RANGE. Errors leave *out
 * unchanged. */
typedef struct ArgandPaletteLimits { uint32_t max_palettes, max_colors; } ArgandPaletteLimits;
ArgandResult argand_palette_set_decode_json(ArgandByteView json, const ArgandPaletteLimits *limits,
                                            const ArgandAllocator *allocator, ArgandPaletteSet **out);
void argand_palette_set_destroy(ArgandPaletteSet *set);
size_t argand_palette_set_count(const ArgandPaletteSet *set);
ArgandResult argand_palette_set_entry(const ArgandPaletteSet *set, size_t index, ArgandNamedPalette *out);
ArgandResult argand_palette_set_find(const ArgandPaletteSet *set, ArgandByteView id, ArgandNamedPalette *out);

/* The palettes the SDK ships (palettes/argand.json), in their order and
 * without reading any file: the strings and the colors are the library's
 * own, and stay. An unknown id is INVALID_ARGUMENT. */
size_t argand_shipped_palette_count(void);
ArgandResult argand_shipped_palette_get(size_t index, ArgandNamedPalette *out);
ArgandResult argand_shipped_palette_find(ArgandByteView id, size_t *index);

/* "#rrggbb" or "#rgb", either case, opaque. */
ArgandResult argand_color_parse_hex(ArgandByteView text, ArgandRgba *out);
/* Entry 0..255 of the xterm palette: the 16 VGA colors, the 6x6x6 cube
 * and the 24 grays, as the ANSI importer uses them. */
ArgandResult argand_palette_xterm(uint32_t index, ArgandRgba *out);

#ifdef __cplusplus
}
#endif
#endif
