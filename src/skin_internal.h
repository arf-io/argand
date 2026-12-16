#ifndef ARGAND_INTERNAL_SKIN_H
#define ARGAND_INTERNAL_SKIN_H

#include <argand/skin.h>

bool argand_glyph_ramp_valid(const ArgandGlyphRamp *ramp);
bool argand_glyph_pattern_valid(const ArgandGlyphPattern *pattern);
bool argand_border_glyphs_valid(const ArgandBorderGlyphs *border);
/* The glyph's bytes, or the NUL-terminated stock glyph when it is empty. */
ArgandByteView argand_glyph_view(const ArgandGlyph *glyph, const char *stock);
ArgandByteView argand_glyph_pattern_at(const ArgandGlyphPattern *pattern, int64_t index, ArgandTimeUs now,
                                       ArgandMotionPolicy motion, const char *stock);

#endif
