#ifndef ARGAND_PRESENT_INTERNAL_H
#define ARGAND_PRESENT_INTERNAL_H

#include <argand/present.h>

ArgandResult argand_ansi_present_in_place(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame);

static inline bool argand_ansi_capabilities_valid(ArgandTerminalCapabilities capabilities,
                                               ArgandPaletteView palette)
{
    if (capabilities.color < ARGAND_COLOR_MONO || capabilities.color > ARGAND_COLOR_TRUECOLOR ||
        (capabilities.width.ambiguous != ARGAND_WIDTH_ONE && capabilities.width.ambiguous != ARGAND_WIDTH_TWO) ||
        (capabilities.width.emoji != ARGAND_WIDTH_ONE && capabilities.width.emoji != ARGAND_WIDTH_TWO))
        return false;
    if (capabilities.interactive && capabilities.color == ARGAND_COLOR_INDEXED) {
        if (!palette.colors || !palette.count || palette.count > 256) return false;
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
/* Terminal colour codes: 0xRRGGBB for truecolor, palette indexes for indexed.
 * Not called for monochrome. */
ArgandResult argand_ansi_cell_colors(const ArgandAnsiPresenter *presenter, ArgandCellStyle style,
                                     uint32_t *foreground, uint32_t *background);
/* Append `\x1b[38;2;R;G;Bm`-style parameters for one code; returns the end. */
char *argand_ansi_put_color(char *at, ArgandColorMode mode, bool foreground, uint32_t code);
char *argand_ansi_put_decimal(char *at, uint32_t value);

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
