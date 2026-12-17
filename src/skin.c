#include "skin_internal.h"

#include <argand/text.h>

#include <string.h>

ArgandGlyph argand_glyph_utf8(ArgandByteView utf8)
{
    ArgandGlyph glyph = {0};
    if (!utf8.data || !utf8.count || utf8.count > ARGAND_GLYPH_BYTES) return glyph;
    ArgandGlyphMetrics metrics;
    if (argand_glyph_measure(utf8,(ArgandWidthPolicy){.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},&metrics) != ARGAND_RESULT_OK ||
        metrics.columns != 1) return glyph;
    memcpy(glyph.utf8,utf8.data,utf8.count);
    glyph.length = (uint8_t)utf8.count;
    return glyph;
}

ArgandGlyph argand_glyph_text(const char *utf8)
{
    return utf8 ? argand_glyph_utf8((ArgandByteView){utf8,strlen(utf8)}) : (ArgandGlyph){0};
}

ArgandGlyph argand_glyph_scalar(uint32_t scalar)
{
    char bytes[4];
    size_t count = 0;
    if (scalar < 0x80) bytes[count++] = (char)scalar;
    else if (scalar < 0x800) {
        bytes[count++] = (char)(0xc0 | (scalar >> 6));
        bytes[count++] = (char)(0x80 | (scalar & 0x3f));
    } else if (scalar < 0x10000) {
        bytes[count++] = (char)(0xe0 | (scalar >> 12));
        bytes[count++] = (char)(0x80 | ((scalar >> 6) & 0x3f));
        bytes[count++] = (char)(0x80 | (scalar & 0x3f));
    } else if (scalar <= 0x10ffff) {
        bytes[count++] = (char)(0xf0 | (scalar >> 18));
        bytes[count++] = (char)(0x80 | ((scalar >> 12) & 0x3f));
        bytes[count++] = (char)(0x80 | ((scalar >> 6) & 0x3f));
        bytes[count++] = (char)(0x80 | (scalar & 0x3f));
    }
    return argand_glyph_utf8((ArgandByteView){bytes,count});
}

bool argand_glyph_valid(ArgandGlyph glyph)
{
    if (!glyph.length) return true;
    if (glyph.length > ARGAND_GLYPH_BYTES) return false;
    return argand_glyph_utf8((ArgandByteView){glyph.utf8,glyph.length}).length == glyph.length;
}

bool argand_glyph_ramp_valid(const ArgandGlyphRamp *ramp)
{
    if (ramp->count == 1 || (ramp->count && !ramp->steps)) return false;
    for (uint32_t i = 0; i < ramp->count; ++i)
        if (!ramp->steps[i].length || !argand_glyph_valid(ramp->steps[i])) return false;
    return true;
}

bool argand_glyph_pattern_valid(const ArgandGlyphPattern *pattern)
{
    if (pattern->count && !pattern->glyphs) return false;
    for (uint32_t i = 0; i < pattern->count; ++i)
        if (!pattern->glyphs[i].length || !argand_glyph_valid(pattern->glyphs[i])) return false;
    return true;
}

bool argand_border_glyphs_valid(const ArgandBorderGlyphs *border)
{
    return argand_glyph_valid(border->horizontal) && argand_glyph_valid(border->vertical) &&
           argand_glyph_valid(border->top_left) && argand_glyph_valid(border->top_right) &&
           argand_glyph_valid(border->bottom_left) && argand_glyph_valid(border->bottom_right);
}

ArgandByteView argand_glyph_view(const ArgandGlyph *glyph, const char *stock)
{
    return glyph->length ? (ArgandByteView){glyph->utf8,glyph->length} : (ArgandByteView){stock,strlen(stock)};
}

/* A glyph from a string literal, as argand_glyph_text builds it. */
#define GLYPH(s) {s, (uint8_t)(sizeof(s) - 1)}
#define RAMP(steps) ((ArgandGlyphRamp){steps, (uint32_t)(sizeof(steps) / sizeof(*(steps)))})

ArgandGlyphRamp argand_glyph_ramp(ArgandGlyphRampKind kind)
{
    static const ArgandGlyph solid[] = {GLYPH(" "),GLYPH("█")};
    static const ArgandGlyph right[] = {GLYPH(" "),GLYPH("▏"),GLYPH("▎"),GLYPH("▍"),GLYPH("▌"),GLYPH("▋"),GLYPH("▊"),GLYPH("▉"),GLYPH("█")};
    static const ArgandGlyph up[] = {GLYPH(" "),GLYPH("▁"),GLYPH("▂"),GLYPH("▃"),GLYPH("▄"),GLYPH("▅"),GLYPH("▆"),GLYPH("▇"),GLYPH("█")};
    static const ArgandGlyph braille_right[] = {GLYPH(" "),GLYPH("⡇"),GLYPH("⣿")};
    static const ArgandGlyph braille_up[] = {GLYPH(" "),GLYPH("⣀"),GLYPH("⣤"),GLYPH("⣶"),GLYPH("⣿")};
    static const ArgandGlyph shade[] = {GLYPH(" "),GLYPH("░"),GLYPH("▒"),GLYPH("▓"),GLYPH("█")};
    static const ArgandGlyph squares[] = {GLYPH("□"),GLYPH("■")};
    static const ArgandGlyph line[] = {GLYPH("─"),GLYPH("▄")};
    static const ArgandGlyph ascii[] = {GLYPH("-"),GLYPH("#")};
    switch (kind) {
    case ARGAND_RAMP_SOLID: return RAMP(solid);
    case ARGAND_RAMP_EIGHTHS_RIGHT: return RAMP(right);
    case ARGAND_RAMP_EIGHTHS_UP: return RAMP(up);
    case ARGAND_RAMP_BRAILLE_RIGHT: return RAMP(braille_right);
    case ARGAND_RAMP_BRAILLE_UP: return RAMP(braille_up);
    case ARGAND_RAMP_SHADE: return RAMP(shade);
    case ARGAND_RAMP_SQUARES: return RAMP(squares);
    case ARGAND_RAMP_LINE: return RAMP(line);
    case ARGAND_RAMP_ASCII: return RAMP(ascii);
    }
    return (ArgandGlyphRamp){0};
}
#undef RAMP

/* Each scalar of text as one glyph, counted; written to glyphs when given. */
static bool pattern_glyphs(ArgandByteView text, ArgandGlyph *glyphs, size_t *count)
{
    size_t offset = 0, n = 0;
    while (offset < text.count) {
        const size_t first = offset;
        uint32_t scalar;
        if (argand_utf8_decode(text,&offset,&scalar) != ARGAND_RESULT_OK) return false;
        const ArgandGlyph glyph = argand_glyph_utf8((ArgandByteView){text.data + first,offset - first});
        if (!glyph.length) return false;
        if (glyphs) glyphs[n] = glyph;
        ++n;
    }
    *count = n;
    return true;
}

ArgandResult argand_glyph_pattern(const char *utf8, ArgandTimeUs step_us, ArgandGlyph *glyphs, size_t capacity,
                                  ArgandGlyphPattern *out)
{
    if (!utf8 || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView text = {utf8,strlen(utf8)};
    size_t count;
    if (!pattern_glyphs(text,NULL,&count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > capacity || count > UINT32_MAX || (count && !glyphs)) return ARGAND_RESULT_OUT_OF_RANGE;
    pattern_glyphs(text,glyphs,&count);
    *out = (ArgandGlyphPattern){.glyphs = count ? glyphs : NULL, .count = (uint32_t)count, .step_us = step_us};
    return ARGAND_RESULT_OK;
}

ArgandByteView argand_glyph_pattern_at(const ArgandGlyphPattern *pattern, int64_t index, ArgandTimeUs now,
                                       ArgandMotionPolicy motion, const char *stock)
{
    if (!pattern->count) return (ArgandByteView){stock,strlen(stock)};
    int64_t phase = index + pattern->offset;
    if (pattern->step_us && motion == ARGAND_MOTION_FULL) {
        const int64_t steps = (int64_t)((now / pattern->step_us) % pattern->count);
        phase += pattern->backward ? -steps : steps;
    }
    phase %= pattern->count;
    if (phase < 0) phase += pattern->count;
    return argand_glyph_view(&pattern->glyphs[phase],stock);
}

ArgandBorderGlyphs argand_border_glyphs(ArgandBorderStyle style)
{
    static const char *const sets[][6] = {
        {"─","│","┌","┐","└","┘"},
        {"─","│","╭","╮","╰","╯"},
        {"═","║","╔","╗","╚","╝"},
        {"━","┃","┏","┓","┗","┛"},
        {"-","|","+","+","+","+"},
    };
    if (style < ARGAND_BORDER_SQUARE || style > ARGAND_BORDER_ASCII) return (ArgandBorderGlyphs){0};
    const char *const *set = sets[style];
    return (ArgandBorderGlyphs){.horizontal=argand_glyph_text(set[0]),.vertical=argand_glyph_text(set[1]),.top_left=argand_glyph_text(set[2]),
                                .top_right=argand_glyph_text(set[3]),.bottom_left=argand_glyph_text(set[4]),.bottom_right=argand_glyph_text(set[5])};
}
