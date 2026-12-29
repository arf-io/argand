#ifndef ARGAND_PRESENT_INTERNAL_H
#define ARGAND_PRESENT_INTERNAL_H

#include <argand/present.h>

ArgandResult argand_ansi_present_in_place(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame);

/* The reference xterm palette, in storage that stays. */
ArgandPaletteView argand_xterm256_view(void);

/* The palette a presenter writes with. */
static inline ArgandPaletteView argand_presenter_palette(const ArgandAnsiPresenter *presenter)
{
    ArgandPaletteView palette = presenter->palette.count ? presenter->palette : argand_xterm256_view();
    if (presenter->capabilities.color == ARGAND_COLOR_SIXTEEN) {
        if (palette.count < 16) palette = argand_xterm256_view();
        palette.count = 16;
    }
    return palette;
}
/* Whether its colors are the nearest of a palette. */
static inline bool argand_color_by_palette(ArgandColorMode mode) { return mode == ARGAND_COLOR_INDEXED || mode == ARGAND_COLOR_SIXTEEN; }
/* The depth a choice stands for; `automatic` is what AUTO comes to. */
ArgandColorMode argand_color_choice_mode(ArgandColorChoice choice, ArgandColorMode automatic);
/* What a terminal with these capabilities shows, as a tree is told it (component.h). */
ArgandTerminalColors argand_presenter_colors(const ArgandAnsiPresenter *presenter);

/* The pixels of a cell: none given, or both and of a size that a screen has. */
static inline bool argand_cell_pixels_valid(ArgandCellSize cell)
{
    return !cell.columns == !cell.rows && cell.columns <= 4096 && cell.rows <= 4096;
}

static inline bool argand_ansi_capabilities_valid(ArgandTerminalCapabilities capabilities,
                                               ArgandPaletteView palette)
{
    if (capabilities.color < ARGAND_COLOR_MONO || capabilities.color > ARGAND_COLOR_SIXTEEN ||
        (capabilities.width.ambiguous != ARGAND_WIDTH_ONE && capabilities.width.ambiguous != ARGAND_WIDTH_TWO) ||
        (capabilities.width.emoji != ARGAND_WIDTH_ONE && capabilities.width.emoji != ARGAND_WIDTH_TWO) ||
        (unsigned)capabilities.pictures.way > ARGAND_PICTURES_SIXEL || !argand_cell_pixels_valid(capabilities.pictures.cell) ||
        capabilities.pictures.colors == 1 || !capabilities.pictures.image_pixels.columns != !capabilities.pictures.image_pixels.rows ||
        (capabilities.letters & ~(uint32_t)ARGAND_LETTERS_ALL))
        return false;
    /* Fewer colours with no palette (a count of zero) are written in the reference xterm palette. */
    if (capabilities.interactive && argand_color_by_palette(capabilities.color) && palette.count) {
        if (!palette.colors || palette.count > 256) return false;
        for (size_t i = 0; i < palette.count; ++i)
            if (palette.colors[i].alpha != 255) return false;
    }
    return true;
}

/* Per-cell resolution shared by the full and differential presenters, so
 * the two cannot drift. A cell presents `columns` (1 or 2) terminal columns:
 * its glyph, a dotted-circle base plus an isolated mark, `?`/`??` for a
 * glyph the terminal cannot show in place, or spaces. */
enum { ARGAND_ANSI_GLYPH_BASED = 1, ARGAND_ANSI_GLYPH_SUPPORTED = 2 };
enum { ARGAND_ANSI_BASED_LIMIT = 32 };  /* Longest isolated mark given a base. */
typedef enum ArgandAnsiGlyphKind { ARGAND_ANSI_SPACE, ARGAND_ANSI_FALLBACK, ARGAND_ANSI_GLYPH } ArgandAnsiGlyphKind;

/* Neighbour-independent class of a glyph: zero or ARGAND_ANSI_GLYPH_* flags. */
uint8_t argand_ansi_glyph_class(ArgandTerminalCapabilities capabilities, ArgandByteView glyph, uint8_t columns);
/* The bytes a supported glyph goes out as; `based` holds 3 + ARGAND_ANSI_BASED_LIMIT bytes. */
ArgandByteView argand_ansi_glyph_candidate(uint8_t glyph_class, ArgandByteView glyph, char *based);
/* `previous` is what the cell to the left in the row went out as, empty at a row start. */
ArgandAnsiGlyphKind argand_ansi_glyph_kind(uint8_t glyph_class, size_t glyph_bytes, uint8_t foreground_alpha,
                                           ArgandByteView previous, ArgandByteView candidate);
ArgandByteView argand_ansi_glyph_bytes(ArgandAnsiGlyphKind kind, ArgandByteView candidate, uint8_t columns);
/* Terminal colour codes: 0xRRGGBB for truecolor, palette indexes for indexed and sixteen.
 * Not called for monochrome. */
ArgandResult argand_ansi_cell_colors(const ArgandAnsiPresenter *presenter, ArgandCellStyle style,
                                     uint32_t *foreground, uint32_t *background);
/* Append `38;2;R;G;B`, `38;5;N` or `3N`-style parameters for one code; returns the end. */
char *argand_ansi_put_color(char *at, ArgandColorMode mode, bool foreground, uint32_t code);
char *argand_ansi_put_decimal(char *at, uint32_t value);

/* The number of a linked glyph as the presenter sends it: zero when links are off, or the address is unknown or too
 * long. */
const struct ArgandLinkEntry *argand_ansi_link(ArgandTerminalCapabilities capabilities, const ArgandFrame *frame, uint32_t link);
/* What opens a link before its address: OSC 8 with an id, so that the pieces of one link light up together. The
 * address and ARGAND_ANSI_STRING_END follow. Returns the end; at most ARGAND_ANSI_LINK_START bytes. */
enum { ARGAND_ANSI_LINK_START = 20 };
char *argand_ansi_put_link(char *at, uint32_t hash);
#define ARGAND_ANSI_STRING_END "\x1b\\"
/* What turns a terminal's letters from one set of ARGAND_LETTERS_ marks into another: SGR 1, 3, 4 and 9 for those
 * that begin and 22, 23, 24 and 29 for those that end, in one sequence. Nothing when they are the same. Returns
 * the end; at most ARGAND_ANSI_LETTERS bytes. */
enum { ARGAND_ANSI_LETTERS = 16 };
char *argand_ansi_put_letters(char *at, uint32_t from, uint32_t to);
#define ARGAND_ANSI_LINK_END "\x1b]8;;" ARGAND_ANSI_STRING_END

/* A growable output buffer. */
typedef struct ArgandAnsiBuffer {
    ArgandAllocator allocator;
    char *data;
    size_t count, capacity;
} ArgandAnsiBuffer;
/* Make room for `extra` more bytes; returns where they go or NULL. */
char *argand_ansi_buffer_reserve(ArgandAnsiBuffer *buffer, size_t extra);
ArgandResult argand_ansi_buffer_append(ArgandAnsiBuffer *buffer, ArgandByteView bytes);
void argand_ansi_buffer_release(ArgandAnsiBuffer *buffer);

/* Damage a presenter may take: NULL, or a known reason with at most ARGAND_DAMAGE_RECTS rectangles, and
 * rectangles wherever the count is not zero. */
bool argand_damage_view_valid(const ArgandDamageView *damage);

/* Encode a full presentation (clear and repaint, or plain rows) into a
 * buffer instead of writing per cell. `clear` is used when interactive. */
ArgandResult argand_ansi_encode_full(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame, ArgandByteView clear,
                                     ArgandAnsiBuffer *buffer);

/* The full repaint of argand_ansi_present (ESC[2J then every cell), or plain
 * rows, accumulated in the differ's buffer and written in one call. With
 * `synchronized`, interactive output is bracketed by DEC 2026. The differ
 * forgets what the terminal shows; its statistics count the frame. */
ArgandResult argand_ansi_diff_present_full(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                           bool synchronized);

#endif
