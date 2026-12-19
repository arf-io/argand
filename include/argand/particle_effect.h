#ifndef ARGAND_PARTICLE_EFFECT_H
#define ARGAND_PARTICLE_EFFECT_H

#include <argand/particle.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandParticleEffectMotion {
    bool radial;
    double direction_turns, sweep_turns;  /* The arc starts at direction. */
    double speed_min, speed_max;         /* Replaces Cartesian velocity in radial mode. */
    ArgandPoint sway_amplitude;
    ArgandTimeUs sway_period_us;          /* Zero disables sway. */
    ArgandTimeUs glitter_period_us;       /* Zero disables stepped opacity variation. */
    uint8_t glitter_min_alpha;            /* Minimum multiplier on a 0–255 scale. */
} ArgandParticleEffectMotion;

typedef struct ArgandParticleEffectOptions {
    ArgandParticleViewOptions view;
    ArgandParticleEffectMotion motion;
} ArgandParticleEffectOptions;

typedef enum ArgandParticleRecipe {
    ARGAND_PARTICLE_RECIPE_BURST,
    ARGAND_PARTICLE_RECIPE_NOVA,
    ARGAND_PARTICLE_RECIPE_GLITTER,
    ARGAND_PARTICLE_RECIPE_RAIN,
    ARGAND_PARTICLE_RECIPE_SNOW,
    ARGAND_PARTICLE_RECIPE_EMBERS,
    ARGAND_PARTICLE_RECIPE_LEAVES,
    ARGAND_PARTICLE_RECIPE_SPARKS,
    ARGAND_PARTICLE_RECIPE_FIREWORK
} ArgandParticleRecipe;

/* Produces editable settings. Glyph views refer to immutable static bytes. */
ArgandResult argand_particle_effect_recipe(ArgandParticleRecipe recipe, ArgandParticleEffectOptions *out);
/* Standalone creation consumes only view.emitter and motion. The result is a
 * normal emitter for sampling, trails, deadlines and direct drawing. */
ArgandResult argand_particle_effect_emitter_create(const ArgandAllocator *allocator, const ArgandParticleEffectOptions *options,
                                                   ArgandParticleEmitter **out);
ArgandResult argand_particle_effect_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                          const ArgandParticleEffectOptions *options, ArgandNodeId *out);
ArgandResult argand_particle_effect_set(ArgandTree *tree, ArgandNodeId node, const ArgandParticleEffectOptions *options);

/* The stock limit of a branch's segments, which a zero max_segments selects. */
enum { ARGAND_VISUAL_BRANCH_MAX_SEGMENTS = 256 };

typedef struct ArgandVisualBranchOptions {
    uint64_t seed, stream;
    ArgandCellPoint start, end;
    uint32_t trunk_segments, branch_count, branch_segments;
    uint32_t jitter_cells, branch_reach_cells;
    ArgandTimeUs start_us, lifetime_us, reveal_us, flicker_us;
    ArgandRgba color;
    uint8_t flicker_min_alpha;
    /* The most segments, trunk and branches together; zero: ARGAND_VISUAL_BRANCH_MAX_SEGMENTS. */
    uint32_t max_segments;
} ArgandVisualBranchOptions;

typedef struct ArgandVisualBranchSegment {
    uint32_t id, parent_id;   /* UINT32_MAX for the first segment. */
    ArgandCellPoint start, end;
    ArgandRgba color;
} ArgandVisualBranchSegment;

ArgandVisualBranchOptions argand_visual_branch_options_default(void);
/* Count query and insufficient-buffer behavior match particle sampling.
 * The returned prefix is in trunk-first, branch-major segment order. */
ArgandResult argand_visual_branch_sample(const ArgandVisualBranchOptions *options, ArgandTimeUs now, ArgandMotionPolicy motion,
                                         ArgandVisualBranchSegment *segments, size_t capacity, size_t *count);
ArgandResult argand_visual_branch_deadline(const ArgandVisualBranchOptions *options, ArgandTimeUs now, ArgandMotionPolicy motion,
                                           ArgandTimeUs frame_interval_us, ArgandDeadline *out);
/* Rasterize the sampled segments with an authored one-cell glyph. */
ArgandResult argand_visual_branch_draw(const ArgandVisualBranchOptions *options, ArgandPaintContext *paint, ArgandTimeUs now,
                                       ArgandMotionPolicy motion, ArgandByteView glyph, ArgandWidthPolicy width);

#ifdef __cplusplus
}
#endif
#endif
