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
    if (ramp->count == 1 || ramp->count > ARGAND_GLYPH_RAMP_STEPS) return false;
    for (uint8_t i = 0; i < ramp->count; ++i)
        if (!ramp->steps[i].length || !argand_glyph_valid(ramp->steps[i])) return false;
    return true;
}

bool argand_glyph_pattern_valid(const ArgandGlyphPattern *pattern)
{
    if (pattern->count > ARGAND_GLYPH_PATTERN_STEPS) return false;
    for (uint8_t i = 0; i < pattern->count; ++i)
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

static ArgandGlyphRamp ramp_of(const char *const *steps, uint8_t count)
{
    ArgandGlyphRamp ramp = {.count = count};
    for (uint8_t i = 0; i < count; ++i) ramp.steps[i] = argand_glyph_text(steps[i]);
    return ramp;
}

ArgandGlyphRamp argand_glyph_ramp(ArgandGlyphRampKind kind)
{
    static const char *const solid[] = {" ","█"};
    static const char *const right[] = {" ","▏","▎","▍","▌","▋","▊","▉","█"};
    static const char *const up[] = {" ","▁","▂","▃","▄","▅","▆","▇","█"};
    static const char *const braille_right[] = {" ","⡇","⣿"};
    static const char *const braille_up[] = {" ","⣀","⣤","⣶","⣿"};
    static const char *const shade[] = {" ","░","▒","▓","█"};
    static const char *const squares[] = {"□","■"};
    static const char *const line[] = {"─","▄"};
    static const char *const ascii[] = {"-","#"};
    switch (kind) {
    case ARGAND_RAMP_SOLID: return ramp_of(solid,2);
    case ARGAND_RAMP_EIGHTHS_RIGHT: return ramp_of(right,9);
    case ARGAND_RAMP_EIGHTHS_UP: return ramp_of(up,9);
    case ARGAND_RAMP_BRAILLE_RIGHT: return ramp_of(braille_right,3);
    case ARGAND_RAMP_BRAILLE_UP: return ramp_of(braille_up,5);
    case ARGAND_RAMP_SHADE: return ramp_of(shade,5);
    case ARGAND_RAMP_SQUARES: return ramp_of(squares,2);
    case ARGAND_RAMP_LINE: return ramp_of(line,2);
    case ARGAND_RAMP_ASCII: return ramp_of(ascii,2);
    }
    return (ArgandGlyphRamp){0};
}

ArgandGlyphPattern argand_glyph_pattern(const char *utf8, ArgandTimeUs step_us)
{
    ArgandGlyphPattern pattern = {.step_us = step_us};
    if (!utf8) return pattern;
    const ArgandByteView text = {utf8,strlen(utf8)};
    size_t offset = 0;
    while (offset < text.count) {
        const size_t first = offset;
        uint32_t scalar;
        if (pattern.count == ARGAND_GLYPH_PATTERN_STEPS ||
            argand_utf8_decode(text,&offset,&scalar) != ARGAND_RESULT_OK) return (ArgandGlyphPattern){0};
        const ArgandGlyph glyph = argand_glyph_utf8((ArgandByteView){utf8 + first,offset - first});
        if (!glyph.length) return (ArgandGlyphPattern){0};
        pattern.glyphs[pattern.count++] = glyph;
    }
    return pattern;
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
