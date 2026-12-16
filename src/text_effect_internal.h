#ifndef ARGAND_INTERNAL_TEXT_EFFECT_H
#define ARGAND_INTERNAL_TEXT_EFFECT_H

#include <argand/component.h>
#include <argand/text_effect.h>

typedef struct EffectEntry {
    ArgandClusterView cluster;
    size_t visual, logical, rank;
    uint64_t identity;
    ArgandTimeUs start, duration;
    double exact_start, exact_span; /* Used when a schedule hook ran. */
    int32_t line_begin, line_end;
    bool tab, hooked;
} EffectEntry;

typedef struct EffectGlyph { ArgandByteView glyph; uint8_t columns; } EffectGlyph;

typedef struct EffectWork {
    const ArgandTextEffect *effect;
    ArgandWidthPolicy width;
    EffectEntry *entries;
    size_t count;
    EffectGlyph *glyphs;
    size_t glyph_count, widths[3];
    ArgandTimeUs first_start, last_end;
} EffectWork;

ArgandResult argand_text_effect_prepare(const ArgandAllocator *allocator, const ArgandTextLayout *layout,
                                        const ArgandTextEffect *effect, EffectWork *work);
void argand_text_effect_release(const ArgandAllocator *allocator, EffectWork *work);
/* A nonzero history layer contributes only while its cluster runs. */
ArgandResult argand_text_effect_sample(const EffectWork *work, const EffectEntry *entry,
                                       ArgandTimeUs elapsed, ArgandMotionPolicy motion, uint32_t history, ArgandTextPose *pose);
/* Echo layer n of a visible current pose, before decay. */
ArgandResult argand_text_effect_echo(const EffectWork *work, const EffectEntry *entry, ArgandTimeUs elapsed,
                                     ArgandMotionPolicy motion, uint32_t layer, const ArgandTextPose *current,
                                     ArgandTextPose *pose);
/* The tree time from which a mounted text effect view draws its settled
 * words: the end of its last cluster, and of the trail behind it. */
ArgandResult argand_text_effect_view_ends_(const ArgandTree *tree, ArgandNodeId node, ArgandTimeUs *out);
/* Rotate hue, and for OVER ink scale both alphas by opacity. */
ArgandResult argand_text_effect_color(const ArgandTextEffect *effect, ArgandCellStyle *color, const ArgandTextPose *pose,
                                      double opacity);

#endif
