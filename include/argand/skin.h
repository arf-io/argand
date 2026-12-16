#ifndef ARGAND_SKIN_H
#define ARGAND_SKIN_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The glyphs a stock component draws with. Every skin field is optional:
 * a zero value selects the component's stock look, so a zero-initialized
 * options record always paints. Skins are plain values and copy with the
 * options that carry them. */

/* One single-column grapheme cluster of UTF-8, held inline. A zero length
 * is the empty glyph, which a skin field reads as "use the stock glyph". */
enum { ARGAND_GLYPH_BYTES = 15 };
typedef struct ArgandGlyph { char utf8[ARGAND_GLYPH_BYTES]; uint8_t length; } ArgandGlyph;

/* Malformed, multi-cluster, wide, zero-width or oversized input returns the
 * empty glyph. A lone combining mark is not zero-width: it is presented on
 * a dotted circle in one column, so it is a glyph. argand_glyph_text reads a
 * NUL-terminated string. */
ArgandGlyph argand_glyph_utf8(ArgandByteView utf8);
ArgandGlyph argand_glyph_text(const char *utf8);
ArgandGlyph argand_glyph_scalar(uint32_t scalar);
/* True for the empty glyph and for any glyph the constructors can return. */
bool argand_glyph_valid(ArgandGlyph glyph);

/* Coverage steps for one cell, from untouched (first) to full (last). A
 * bar with a nine-step ramp resolves an eighth of a cell. Two steps give
 * whole cells. A count of zero selects the component's stock ramp. */
enum { ARGAND_GLYPH_RAMP_STEPS = 9 };
typedef struct ArgandGlyphRamp { ArgandGlyph steps[ARGAND_GLYPH_RAMP_STEPS]; uint8_t count; } ArgandGlyphRamp;
typedef enum ArgandGlyphRampKind {
    ARGAND_RAMP_SOLID,          /* space, full block */
    ARGAND_RAMP_EIGHTHS_RIGHT,  /* left-anchored eighth blocks, growing right */
    ARGAND_RAMP_EIGHTHS_UP,     /* bottom-anchored eighth blocks, growing up */
    ARGAND_RAMP_BRAILLE_RIGHT,  /* braille columns, growing right */
    ARGAND_RAMP_BRAILLE_UP,     /* braille rows, growing up */
    ARGAND_RAMP_SHADE,          /* space, light, medium, dark, full */
    ARGAND_RAMP_SQUARES,        /* hollow square, filled square */
    ARGAND_RAMP_LINE,           /* light line, lower half block */
    ARGAND_RAMP_ASCII           /* '-', '#' */
} ArgandGlyphRampKind;
ArgandGlyphRamp argand_glyph_ramp(ArgandGlyphRampKind kind);

/* Glyphs repeated along a run of cells. Cell i shows
 * glyphs[(i + offset + elapsed / step_us) mod count], so a nonzero step
 * makes the pattern travel under full motion; backward subtracts the
 * steps instead, so it travels toward the start. A count of zero selects
 * the component's stock glyph. */
enum { ARGAND_GLYPH_PATTERN_STEPS = 8 };
typedef struct ArgandGlyphPattern {
    ArgandGlyph glyphs[ARGAND_GLYPH_PATTERN_STEPS];
    uint8_t count;
    int32_t offset;
    ArgandTimeUs step_us;
    bool backward;
} ArgandGlyphPattern;
/* A pattern of one glyph per scalar in a NUL-terminated string, at most
 * ARGAND_GLYPH_PATTERN_STEPS. Invalid input returns the empty pattern. */
ArgandGlyphPattern argand_glyph_pattern(const char *utf8, ArgandTimeUs step_us);

/* The six strokes of a rectangular frame. An empty member falls back to
 * the stock stroke for that position. */
typedef struct ArgandBorderGlyphs {
    ArgandGlyph horizontal, vertical, top_left, top_right, bottom_left, bottom_right;
} ArgandBorderGlyphs;
typedef enum ArgandBorderStyle {
    ARGAND_BORDER_SQUARE, ARGAND_BORDER_ROUNDED, ARGAND_BORDER_DOUBLE, ARGAND_BORDER_HEAVY, ARGAND_BORDER_ASCII
} ArgandBorderStyle;
ArgandBorderGlyphs argand_border_glyphs(ArgandBorderStyle style);

#ifdef __cplusplus
}
#endif
#endif
