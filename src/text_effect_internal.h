#ifndef ARGAND_INTERNAL_TEXT_EFFECT_H
#define ARGAND_INTERNAL_TEXT_EFFECT_H

#include <argand/component.h>
#include <argand/text_effect.h>

/* A letter, or a character that is not in the text, on its path. */
typedef struct Traveller {
    ArgandPoint home, other;     /* Cells of the layout. */
    double other_row;
    uint64_t who, group;         /* What its own chances and those of its group go by. */
    uint32_t ring;
    double turn;                 /* Its place on the ring, in turns. */
} Traveller;

typedef struct EffectEntry {
    ArgandClusterView cluster;
    size_t visual, logical, rank;
    uint64_t identity;
    ArgandTimeUs start, duration;
    double exact_start, exact_span; /* Used when a schedule hook ran. */
    int32_t line_begin, line_end;
    bool tab, hooked, blank;     /* A blank does not travel. */
    Traveller way;
    double natural;              /* How long the path takes by itself. */
} EffectEntry;

typedef struct EffectFlight { Traveller way; double start, natural; } EffectFlight;

typedef struct EffectGlyph { ArgandByteView glyph; uint8_t columns; } EffectGlyph;

typedef struct EffectWork {
    const ArgandTextEffect *effect;
    ArgandWidthPolicy width;
    EffectEntry *entries;
    size_t count;
    EffectGlyph *glyphs;
    size_t glyph_count, widths[3];
    ArgandTimeUs first_start, last_end;
    /* What the members path, light, sparks and extras need. */
    ArgandTextEffect forward;    /* The effect as it reveals, when it hides by playing backwards. */
    bool playing, mirrored;
    size_t last_rank;
    ArgandPoint middle, half;    /* Of the text, in cells. */
    ArgandTimeUs arrived, length; /* Every letter is home, blanks counted; nothing moves any more. */
    EffectFlight *flights;       /* The copies of all extras, one extra after the other. */
    size_t flight_count;
    size_t *begun;               /* The entries by their start, when something writes. */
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
/* ---- text_path.c ---- */
bool argand_text_path_valid_(const ArgandTextEffect *effect);
/* Whether every character that stands in for a letter can be drawn. */
ArgandResult argand_text_path_glyphs_(const ArgandTextEffect *effect, ArgandWidthPolicy width);
/* The ranks of all entries, which stand in visual order. */
ArgandResult argand_text_path_ranks_(const ArgandAllocator *allocator, EffectWork *work);
/* Everybody's way, for a path or extras. */
ArgandResult argand_text_path_travellers_(const ArgandAllocator *allocator, EffectWork *work);
ArgandResult argand_text_path_natural_(const EffectWork *work, EffectEntry *entry);
/* The flights of the extras and the length of the whole, once every entry has its slot. */
ArgandResult argand_text_path_finish_(const ArgandAllocator *allocator, EffectWork *work);
void argand_text_path_release_(const ArgandAllocator *allocator, EffectWork *work);
/* Put a letter that runs on its way into the pose; before that at its start. */
ArgandResult argand_text_path_pose_(const EffectWork *work, const EffectEntry *entry, double age, double span, bool running,
                                    ArgandTextPose *pose);
/* What the lights leave of a letter's strength at a cell, and their color. */
ArgandResult argand_text_path_light_(const EffectWork *work, ArgandTimeUs elapsed, ArgandPoint at, ArgandTextPose *pose);
size_t argand_text_path_extras_(const EffectWork *work);
/* Copy n of all extras, and spark n of a letter that has arrived. The pose's opacity is zero where there is none. */
ArgandResult argand_text_path_extra_(const EffectWork *work, size_t n, ArgandTimeUs elapsed, ArgandClusterView *cluster, ArgandTextPose *pose);
ArgandResult argand_text_path_spark_(const EffectWork *work, const EffectEntry *entry, uint32_t n, ArgandTimeUs elapsed,
                                     ArgandClusterView *cluster, ArgandTextPose *pose);
/* color with a tint over it, whose alpha says how much of it is hidden. */
ArgandRgba argand_text_path_tint_(ArgandRgba color, ArgandRgba tint);
/* Copy the arrays that path, light, sparks and extras borrow into one block and point the effect at them. */
ArgandResult argand_text_path_copy_(const ArgandAllocator *allocator, ArgandTextEffect *effect, void **block);
ArgandResult argand_text_effect_glyph_(ArgandByteView glyph, ArgandWidthPolicy width, uint8_t *columns);

/* Rotate hue, and for OVER ink scale both alphas by opacity. */
ArgandResult argand_text_effect_color(const ArgandTextEffect *effect, ArgandCellStyle *color, const ArgandTextPose *pose,
                                      double opacity);

#endif
