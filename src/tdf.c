/* TheDraw font decoding and lettering. The layout of a file and the way a
 * line of text is assembled follow tdfiglet's reading of the format
 * (https://github.com/arf-io/tdfiglet, docs/TDF-CLASSIC.md). */
#include <argand/tdf.h>

#include "cell_art_internal.h"

#include <string.h>

enum {
    header_bytes = 20, font_header_bytes = 213, glyph_slots = 94,
    descender_mark = 0x26, hard_blank = 0xff, newline = 13
};
static const size_t max_file = 16u * 1024u * 1024u;
static const char magic[] = "\x13TheDraw FONTS file\x1a";

typedef struct TdfGlyph { uint8_t width, height; size_t first; } TdfGlyph;

typedef struct TdfFont {
    char name[12];
    size_t name_length;
    ArgandTdfKind kind;
    uint8_t spacing, height;
    uint32_t defined;
    TdfGlyph glyphs[glyph_slots];   /* width zero: not defined. */
} TdfFont;

/* Each decoded cell: the stored byte and its attribute (the descender mark
 * never takes a cell). Unwritten cells of a glyph's box keep byte zero,
 * which renders as padding. */
typedef struct TdfCell { uint8_t byte, attribute; } TdfCell;

struct ArgandTdfFontSet {
    ArgandAllocator allocator;
    TdfFont *fonts;
    size_t count;
    TdfCell *cells;
    size_t cell_count;
};

ARGAND_DECLARE_ALIGNMENT(TdfFont);
ARGAND_DECLARE_ALIGNMENT(TdfCell);
ARGAND_DECLARE_ALIGNMENT(ArgandTdfFontSet);

uint32_t argand_cp437_scalar(uint8_t byte)
{
    static const uint16_t low[32] = {
        0x0000, 0x263a, 0x263b, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25d8, 0x25cb, 0x25d9, 0x2642,
        0x2640, 0x266a, 0x266b, 0x263c, 0x25ba, 0x25c4, 0x2195, 0x203c, 0x00b6, 0x00a7, 0x25ac, 0x21a8,
        0x2191, 0x2193, 0x2192, 0x2190, 0x221f, 0x2194, 0x25b2, 0x25bc
    };
    static const uint16_t high[128] = {
        0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb, 0x00e8, 0x00ef,
        0x00ee, 0x00ec, 0x00c4, 0x00c5, 0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9,
        0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192, 0x00e1, 0x00ed, 0x00f3, 0x00fa,
        0x00f1, 0x00d1, 0x00aa, 0x00ba, 0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
        0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557,
        0x255d, 0x255c, 0x255b, 0x2510, 0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f,
        0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559,
        0x2558, 0x2552, 0x2553, 0x256b, 0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
        0x03b1, 0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4,
        0x221e, 0x03c6, 0x03b5, 0x2229, 0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248,
        0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x00a0
    };
    if (byte < 32) return low[byte];
    if (byte == 127) return 0x2302;
    return byte < 128 ? byte : high[byte - 128];
}

static uint16_t le16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* Walk one glyph stream. Byte 0x26 in character position followed by a row
 * separator or the terminator is the descender mark: one byte, no
 * attribute, no cell (TDF-CLASSIC.md 3.2); any other 0x26 is an ampersand
 * cell. Rows below the declared height are descenders: the glyph is as tall
 * as its last row that holds a cell, never shorter than declared and at
 * least one row (a declared height of zero is a glyph whose only rows hang
 * below the baseline). With cells NULL it only checks and measures;
 * otherwise it writes the box of *width by *height cells measured before
 * (pre-zeroed by the caller). */
static ArgandResult walk_glyph(const unsigned char *block, size_t block_size, size_t offset, ArgandTdfKind kind,
                               uint8_t *width, uint8_t *height, TdfCell *cells)
{
    if (offset > block_size || block_size - offset < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned w = block[offset], h = block[offset + 1];
    if (!w) return ARGAND_RESULT_INVALID_ARGUMENT;
    unsigned row = 0, column = 0, filled = h ? h : 1;
    for (size_t at = offset + 2;; ) {
        if (at >= block_size) return ARGAND_RESULT_INVALID_ARGUMENT;
        const unsigned char byte = block[at++];
        if (!byte) break;
        if (byte == newline) {
            ++row;
            column = 0;
            continue;
        }
        if (byte == descender_mark && at < block_size && (block[at] == newline || !block[at])) continue;
        unsigned char attribute = 0;
        if (kind == ARGAND_TDF_COLOR) {
            if (at >= block_size) return ARGAND_RESULT_INVALID_ARGUMENT;
            attribute = block[at++];
        }
        if (row > 254 || column >= w) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (cells) cells[(size_t)row * w + column] = (TdfCell){byte, attribute};
        if (row + 1 > filled) filled = row + 1;
        ++column;
    }
    *width = (uint8_t)w;
    *height = (uint8_t)filled;
    return ARGAND_RESULT_OK;
}

/* Visit every font header; with set NULL it validates and counts. */
static ArgandResult walk_file(ArgandByteView bytes, ArgandTdfFontSet *set, size_t *fonts, size_t *cells)
{
    const unsigned char *b = (const unsigned char *)bytes.data;
    const size_t n = bytes.count;
    if (n < header_bytes || memcmp(b, magic, header_bytes)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t at = header_bytes, font_count = 0, cell_count = 0;
    while (n - at >= 4 && b[at] == 0x55 && b[at + 1] == 0xaa && b[at + 2] == 0x00 && b[at + 3] == 0xff) {
        if (n - at < font_header_bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
        const unsigned char *h = b + at;
        const unsigned name_length = h[4], kind = h[21], spacing = h[22];
        const size_t block_size = le16(h + 23);
        if (name_length > 12 || kind > ARGAND_TDF_COLOR || n - at - font_header_bytes < block_size)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        const unsigned char *block = h + font_header_bytes;
        TdfFont *font = set ? &set->fonts[font_count] : NULL;
        if (font) {
            *font = (TdfFont){.kind = (ArgandTdfKind)kind, .spacing = (uint8_t)spacing};
            size_t length = name_length;
            while (length && !h[5 + length - 1]) --length;
            memcpy(font->name, h + 5, length);
            font->name_length = length;
        }
        for (unsigned slot = 0; slot < glyph_slots; ++slot) {
            const uint16_t offset = le16(h + 25 + 2 * slot);
            if (offset == 0xffff) continue;
            uint8_t width, height;
            ArgandResult result = walk_glyph(block, block_size, offset, (ArgandTdfKind)kind, &width, &height, NULL);
            if (result != ARGAND_RESULT_OK) return result;
            const size_t box = (size_t)width * height;
            if (font) {
                TdfCell *box_cells = set->cells + cell_count;
                for (size_t i = 0; i < box; ++i) box_cells[i] = (TdfCell){0, 0};
                result = walk_glyph(block, block_size, offset, (ArgandTdfKind)kind, &width, &height, box_cells);
                if (result != ARGAND_RESULT_OK) return result;
                font->glyphs[slot] = (TdfGlyph){width, height, cell_count};
                font->defined += 1;
                if (height > font->height) font->height = height;
            }
            cell_count += box;
        }
        ++font_count;
        at += font_header_bytes + block_size;
    }
    if (!font_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    *fonts = font_count;
    *cells = cell_count;
    return ARGAND_RESULT_OK;
}

void argand_tdf_destroy(ArgandTdfFontSet *set)
{
    if (!set) return;
    const ArgandAllocator a = set->allocator;
    argand_release(&a, set->fonts, set->count * sizeof *set->fonts, ARGAND_ALIGNMENT(TdfFont));
    argand_release(&a, set->cells, set->cell_count * sizeof *set->cells, ARGAND_ALIGNMENT(TdfCell));
    argand_release(&a, set, sizeof *set, ARGAND_ALIGNMENT(ArgandTdfFontSet));
}

ArgandResult argand_tdf_decode(ArgandByteView bytes, const ArgandAllocator *allocator, ArgandTdfFontSet **out)
{
    ArgandAllocator chosen;
    if (!out || (bytes.count && !bytes.data) || !argand_allocator_get(allocator, &chosen)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (bytes.count > max_file) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t fonts, cells;
    ArgandResult result = walk_file(bytes, NULL, &fonts, &cells);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandTdfFontSet *set = argand_allocate(&chosen, sizeof *set, ARGAND_ALIGNMENT(ArgandTdfFontSet));
    if (!set) return ARGAND_RESULT_ALLOCATION_FAILED;
    *set = (ArgandTdfFontSet){chosen, NULL, fonts, NULL, cells};
    set->fonts = argand_allocate(&chosen, fonts * sizeof *set->fonts, ARGAND_ALIGNMENT(TdfFont));
    if (cells) set->cells = argand_allocate(&chosen, cells * sizeof *set->cells, ARGAND_ALIGNMENT(TdfCell));
    if (!set->fonts || (cells && !set->cells)) {
        argand_tdf_destroy(set);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    result = walk_file(bytes, set, &fonts, &cells);
    if (result != ARGAND_RESULT_OK) {
        argand_tdf_destroy(set);
        return result;
    }
    *out = set;
    return ARGAND_RESULT_OK;
}

size_t argand_tdf_font_count(const ArgandTdfFontSet *set)
{
    return set ? set->count : 0;
}

ArgandResult argand_tdf_font_info(const ArgandTdfFontSet *set, size_t font, ArgandTdfFontInfo *out)
{
    if (!set || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (font >= set->count) return ARGAND_RESULT_OUT_OF_RANGE;
    const TdfFont *f = &set->fonts[font];
    *out = (ArgandTdfFontInfo){.name = {f->name, f->name_length}, .kind = f->kind, .spacing = f->spacing, .height = f->height, .glyphs = f->defined};
    return ARGAND_RESULT_OK;
}

static const uint32_t dos[16] = {
    0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
    0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff
};

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

typedef struct Line { size_t first, last; uint32_t width, height; } Line;

/* Decode one UTF-8 scalar; malformed input yields U+FFFD and advances. */
static uint32_t next_scalar(const unsigned char *s, size_t n, size_t *at)
{
    const unsigned c = s[(*at)++];
    if (c < 0x80) return c;
    size_t more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (!more) return 0xfffd;
    while (more-- && *at < n && (s[*at] & 0xc0) == 0x80) ++*at;
    return 0xfffd;
}

static const TdfGlyph *glyph_for(const TdfFont *font, uint32_t scalar)
{
    if (scalar < 33 || scalar > 126) return NULL;
    const TdfGlyph *g = &font->glyphs[scalar - 33];
    return g->width ? g : NULL;
}

/* Columns a scalar takes on a line, glyph plus gap; zero when skipped. */
static uint64_t advance(const TdfFont *font, const ArgandTdfTextOptions *o, uint32_t scalar, uint32_t *gap)
{
    const int64_t spacing = (int64_t)font->spacing + o->extra_spacing;
    *gap = spacing < 0 ? 0 : spacing > 4096 ? 4096 : (uint32_t)spacing;
    const TdfGlyph *g = glyph_for(font, scalar);
    if (g) return (uint64_t)g->width + *gap;
    if (scalar == ' ' && o->space_columns) { *gap = 0; return o->space_columns; }
    return 0;
}

ArgandResult argand_tdf_render(const ArgandTdfFontSet *set, ArgandByteView text, const ArgandTdfTextOptions *options,
                               const ArgandAllocator *allocator, ArgandCellArt **out)
{
    if (!set || !options || !out || (text.count && !text.data) || options->font >= set->count ||
        options->space_columns > 4096 || options->extra_spacing < -4096 || options->extra_spacing > 4096)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const TdfFont *font = &set->fonts[options->font];
    if (font->kind == ARGAND_TDF_OUTLINE) {
        if (!options->outline) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (int i = 0; i < 18; ++i)
            if (!argand_art_cell_valid((ArgandDrawnCell){.scalar = options->outline->glyphs[i], .foreground = {0}, .background = {0}}) || !options->outline->glyphs[i])
                return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const unsigned char *s = (const unsigned char *)text.data;
    const ArgandCellStyle zero = {.foreground = {0, 0, 0, 0}, .background = {0, 0, 0, 0}};
    const ArgandCellStyle colors = memcmp(&options->colors, &zero, sizeof zero) ? options->colors :
                               (ArgandCellStyle){.foreground = rgb(0xdddddd), .background = rgb(0)};

    /* Measure every line before allocating. */
    uint64_t width = 0, height = 0;
    for (size_t at = 0; at <= text.count;) {
        uint64_t line_width = 0, line_height = 0;
        while (at < text.count && s[at] != '\n') {
            const uint32_t scalar = next_scalar(s, text.count, &at);
            uint32_t gap;
            line_width += advance(font, options, scalar, &gap);
            const TdfGlyph *g = glyph_for(font, scalar);
            if (g && g->height > line_height) line_height = g->height;
        }
        if (line_width > width) width = line_width;
        height += line_height;
        if (width > UINT32_MAX || height > UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
        ++at;
    }
    if (!width || !height) { width = 1; height = 1; }
    ArgandCellArt *art;
    ArgandResult result = argand_cell_art_allocate(allocator, (ArgandCellSize){(uint32_t)width, (uint32_t)height}, &art);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < art->count; ++i) art->cells[i] = (ArgandDrawnCell){.scalar = 0, .foreground = colors.foreground, .background = colors.background};

    const ArgandDrawnCell blank = {.scalar = options->transparent_blanks ? 0 : ' ', .foreground = colors.foreground, .background = colors.background};
    uint64_t top = 0;
    for (size_t at = 0; at <= text.count;) {
        const size_t start = at;
        uint32_t line_height = 0;
        while (at < text.count && s[at] != '\n') {
            const TdfGlyph *g = glyph_for(font, next_scalar(s, text.count, &at));
            if (g && g->height > line_height) line_height = g->height;
        }
        at = start;
        uint64_t x = 0;
        while (at < text.count && s[at] != '\n') {
            const uint32_t scalar = next_scalar(s, text.count, &at);
            uint32_t gap;
            const uint64_t columns = advance(font, options, scalar, &gap);
            if (!columns) continue;
            const TdfGlyph *g = glyph_for(font, scalar);
            const uint64_t box = g ? g->width : columns;
            for (uint32_t row = 0; row < line_height; ++row) {
                ArgandDrawnCell *line = art->cells + (size_t)(top + row) * art->size.columns;
                for (uint64_t column = 0; column < columns; ++column) {
                    ArgandDrawnCell cell = blank;
                    if (g && column < box) {
                        const TdfCell stored = row < g->height ?
                            set->cells[g->first + (size_t)row * g->width + column] : (TdfCell){0, 0};
                        unsigned byte = stored.byte;
                        if (font->kind == ARGAND_TDF_COLOR) {
                            const unsigned a = stored.attribute;
                            const unsigned background = options->ice_colors ? a >> 4 : (a >> 4) & 7;
                            cell = (ArgandDrawnCell){.scalar = ' ', .foreground = rgb(dos[a & 15]), .background = rgb(dos[background])};
                        } else {
                            cell = (ArgandDrawnCell){.scalar = ' ', .foreground = colors.foreground, .background = colors.background};
                        }
                        if (font->kind == ARGAND_TDF_OUTLINE && byte >= 'A' && byte <= 'R')
                            cell.scalar = options->outline->glyphs[byte - 'A'];
                        else if (font->kind == ARGAND_TDF_OUTLINE || byte == hard_blank || byte < 0x20)
                            cell.scalar = ' ';
                        else
                            cell.scalar = argand_cp437_scalar((uint8_t)byte);
                        if (cell.scalar == ' ' && options->transparent_blanks && byte != hard_blank) cell.scalar = 0;
                    }
                    line[x + column] = cell;
                }
            }
            x += columns;
        }
        top += line_height;
        ++at;
    }
    *out = art;
    return ARGAND_RESULT_OK;
}
