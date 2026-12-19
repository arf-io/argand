#ifndef ARGAND_PARTICLE_H
#define ARGAND_PARTICLE_H

#include <argand/cell_layer.h>
#include <argand/color.h>
#include <argand/component.h>
#include <argand/motion.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The stock limits, which a zero in the record's max_ member selects. */
enum {
    ARGAND_PARTICLE_MAX_CAPACITY = 4096, ARGAND_PARTICLE_MAX_BATCH = 4096,
    ARGAND_PARTICLE_MAX_TRAIL_SAMPLES = 16, ARGAND_PARTICLE_MAX_GLYPH_BYTES = 128
};

typedef struct ArgandParticleRange { ArgandPoint min, max; } ArgandParticleRange;

/* A unit draw in [0, 1) for (seed, particle ID, salt). A NULL unit selects
 * the stock SplitMix64 stream. Stock properties use salts 0 to 8 and read
 * a result outside [0, 1) as zero; argand_particle_random reports it. */
typedef struct ArgandParticleRandom {
    double (*unit)(void *context, uint64_t seed, uint64_t id, uint64_t salt);
    void *context;
} ArgandParticleRandom;
typedef struct ArgandParticleProgram ArgandParticleProgram;
typedef struct ArgandDeposits ArgandDeposits;  /* <argand/deposit.h> */
struct ArgandDeposit;
struct ArgandDepositShape;
struct ArgandDepositTile;

/* A nonzero rate makes the emitter a fixed-step simulation. Step k is at
 * floor(k * 1000000 / rate) microseconds and argand_particle_emitter_advance
 * runs every step due by a time. A step first spawns, in ordinal order and
 * into the lowest free slots, each ordinal whose birth time has come; then
 * in slot order it frees particles whose age in steps reached their life
 * and integrates the rest. With a quantum, each position and velocity
 * component is then clamped to +-limit (zero: no clamp) and rounded half
 * away from zero to a multiple of 1 / quantum. */
typedef struct ArgandParticleStepping {
    uint32_t rate;
    double quantum, limit;
    /* Particles whose integrate set settled and cleared alive go to this
     * store (<argand/deposit.h>), borrowed: program->settle describes the
     * deposit, the store's rules keep it, merge it into a tile or reject
     * it. NULL keeps none. */
    ArgandDeposits *deposits;
} ArgandParticleStepping;

/* One simulated particle. phase and user belong to the program. */
typedef struct ArgandParticleState {
    uint64_t ordinal;
    uint64_t serial;                   /* Creation order over births and re-emissions, from zero. */
    uint32_t slot, born_step, life_steps, phase;
    double position[3], velocity[3];
    double size, angle, heat;
    uint64_t user;
    bool settled;                      /* Set by integrate to become a deposit. */
} ArgandParticleState;

typedef struct ArgandParticleEmitterOptions {
    uint64_t seed, stream;
    ArgandTimeUs start_us, period_us;   /* Zero period produces one batch. */
    uint64_t emission_limit;           /* Zero allows the full representable schedule. */
    uint32_t births_per_tick, capacity;
    ArgandTimeUs lifetime_min_us, lifetime_max_us;
    ArgandParticleRange origin, velocity;
    ArgandPoint acceleration;
    ArgandRgba birth_color, end_color;
    ArgandEasing color_easing;
    ArgandParticleRandom random;
    const ArgandParticleProgram *program;  /* Borrowed; must outlive the emitter. */
    ArgandParticleStepping stepping;
    /* The most births_per_tick and capacity may be; zero: ARGAND_PARTICLE_MAX_BATCH and _CAPACITY. */
    uint32_t max_births_per_tick, max_capacity;
} ArgandParticleEmitterOptions;

typedef struct ArgandParticleEmitter ArgandParticleEmitter;
typedef struct ArgandParticleSample {
    uint64_t id;                       /* Zero-based birth ordinal. */
    ArgandTimeUs born_us, age_us, lifetime_us;
    double progress;
    ArgandPoint position, velocity;
    ArgandRgba color;
    /* Program state. Stock sampling sets depth zero, opacity to the color's
     * alpha / 255, tone zero and scalar zero. */
    double depth, opacity, tone;
    uint32_t scalar;
} ArgandParticleSample;
/* max_samples is the most samples may be; zero: ARGAND_PARTICLE_MAX_TRAIL_SAMPLES. */
typedef struct ArgandParticleTrailOptions { ArgandTimeUs spacing_us; uint32_t samples, max_samples; } ArgandParticleTrailOptions;

ArgandParticleEmitterOptions argand_particle_emitter_options_default(void);
ArgandResult argand_particle_emitter_create(const ArgandAllocator *allocator, const ArgandParticleEmitterOptions *options,
                                            ArgandParticleEmitter **out);
void argand_particle_emitter_destroy(ArgandParticleEmitter *emitter);
/* Sample live particles among the newest capacity scheduled births, in ID
 * order. NULL/zero queries the count. Insufficient capacity writes only
 * the required count. Other failures leave both outputs untouched. */
ArgandResult argand_particle_emitter_sample(const ArgandParticleEmitter *emitter, ArgandTimeUs now,
                                            ArgandParticleSample *samples, size_t capacity, size_t *count);
/* Pure analytic trajectory, independent of the presentation budget.
 * An unborn, expired or unscheduled ID gives alive=false and no sample. */
ArgandResult argand_particle_emitter_particle(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs now,
                                              bool *alive, ArgandParticleSample *out);
/* Samples behind a live head with the given ID, oldest first. Does not
 * include the head or any time before birth. Uses the same buffer rules. */
ArgandResult argand_particle_emitter_trail(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs now,
                                           ArgandParticleTrailOptions trail, ArgandParticleSample *samples,
                                           size_t capacity, size_t *count);
/* Next admitted birth, expiry or full-motion sample. A zero frame interval
 * selects 16 ms. No deadline beyond the representable clock is returned. */
ArgandResult argand_particle_emitter_deadline(const ArgandParticleEmitter *emitter, ArgandTimeUs now,
                                              ArgandMotionPolicy motion, ArgandTimeUs frame_interval_us, ArgandDeadline *out);

typedef struct ArgandParticlePaintOptions {
    ArgandByteView glyph;               /* One display cell under width. */
    ArgandWidthPolicy width;
    ArgandParticleTrailOptions trail;
    double trail_opacity;
    uint32_t max_glyph_bytes;           /* The most bytes in glyph; zero: ARGAND_PARTICLE_MAX_GLYPH_BYTES. */
} ArgandParticlePaintOptions;
typedef struct ArgandParticleViewOptions {
    ArgandParticleEmitterOptions emitter;
    ArgandParticlePaintOptions paint;
    ArgandCellSize preferred;
    ArgandTimeUs frame_interval_us;
} ArgandParticleViewOptions;

ArgandParticlePaintOptions argand_particle_paint_options_default(void);
ArgandParticleViewOptions argand_particle_view_options_default(void);
/* Draw in component-local cell coordinates. Reduced motion keeps births
 * and expiry while using stationary birth positions and no trails. */
ArgandResult argand_particle_emitter_draw(const ArgandParticleEmitter *emitter, ArgandPaintContext *paint, ArgandTimeUs now,
                                          ArgandMotionPolicy motion, const ArgandParticlePaintOptions *options);
/* A timed leaf with owned emitter settings and glyph bytes. Set replaces
 * its complete configuration and keeps the latest observed motion policy. */
ArgandResult argand_particle_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                        const ArgandParticleViewOptions *options, ArgandNodeId *out);
ArgandResult argand_particle_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandParticleViewOptions *options);

/* Programs: user formulas over the emitter's schedule, random source and
 * primitive painter. Each callback is optional and receives the context
 * below; a callback error stops the call that invoked it. */
typedef struct ArgandParticleContext {
    const ArgandParticleEmitterOptions *options;
    ArgandTimeUs now;
    uint64_t step;                     /* Stepped emitters: the current step. */
    const ArgandParticleState *state;  /* Stepped emitters: the particle being emitted. */
} ArgandParticleContext;
/* The emitter's unit draw: options->random, or the stock stream. */
ArgandResult argand_particle_random(const ArgandParticleContext *context, uint64_t id, uint64_t salt, double *out);

typedef enum ArgandParticlePrimitiveKind {
    ARGAND_PARTICLE_PRIMITIVE_POINT,   /* A glyph stamped in the cell under from. */
    ARGAND_PARTICLE_PRIMITIVE_SEGMENT  /* A braille line from from to to. */
} ArgandParticlePrimitiveKind;
typedef struct ArgandParticlePrimitive {
    ArgandParticlePrimitiveKind kind;
    uint32_t pass;                     /* Passes paint in ascending order. */
    double from[3], to[3];             /* Program-local coordinates. */
    double opacity, tone;
    uint32_t scalar;
} ArgandParticlePrimitive;
typedef struct ArgandParticleSink ArgandParticleSink;
/* Append in paint order within the primitive's pass. */
ArgandResult argand_particle_sink_add(ArgandParticleSink *sink, const ArgandParticlePrimitive *primitive);

typedef struct ArgandParticleLayerPaint ArgandParticleLayerPaint;
struct ArgandParticleProgram {
    void *context;
    /* Replace the stock sample of a scheduled, unexpired particle. Clearing
     * *alive omits it from sampling, counts, trails and painting. */
    ArgandResult (*evaluate)(void *context, const ArgandParticleContext *at, ArgandParticleSample *sample, bool *alive);
    /* Primitives that belong to the emitter as a whole, before any particle's. */
    ArgandResult (*emit_shared)(void *context, const ArgandParticleContext *at, ArgandParticleSink *sink);
    /* Primitives for one live particle. NULL emits a pass-zero point at
     * (x, y, depth) with the sample's scalar, opacity and tone. */
    ArgandResult (*emit)(void *context, const ArgandParticleContext *at, const ArgandParticleSample *sample,
                         ArgandParticleSink *sink);
    /* Direct painting after each pass's primitives: glows, cores, rings. */
    ArgandResult (*paint)(void *context, const ArgandParticleContext *at, uint32_t pass, ArgandCellLayer *layer,
                          const ArgandParticleLayerPaint *options);
    /* Stepped emitters. birth gives an ordinal's birth time, false past the
     * schedule; birth times never decrease. A time after the step being
     * run defers the ordinal to a later step and asks again then, so a
     * schedule can grow as it runs. spawn fills a new particle,
     * whose ordinal, slot and born_step are set. integrate advances one
     * live particle by one step; clearing *alive frees its slot. Required
     * for a stepped emitter: birth and spawn. */
    bool (*birth)(void *context, uint64_t ordinal, ArgandTimeUs *time_us);
    ArgandResult (*spawn)(void *context, const ArgandParticleContext *at, ArgandParticleState *state);
    ArgandResult (*integrate)(void *context, const ArgandParticleContext *at, ArgandParticleState *state, bool *alive);
    /* Settling. settle describes the deposit a settling particle makes,
     * prefilled with id serial + 1, surface zero, the state's position,
     * size, angle and user, unit mass, the normal (0, 1, 0) and the state
     * itself as particle; shape is the tile it opens, if it opens one,
     * prefilled zero. Clearing *accept drops the particle (NULL: as
     * prefilled). reemit adjusts the re-emission index of a tile (see
     * argand_particle_emitter_reemit); NULL keeps the copy as made. */
    ArgandResult (*settle)(void *context, const ArgandParticleContext *at, const ArgandParticleState *state,
                           struct ArgandDeposit *deposit, struct ArgandDepositShape *shape, bool *accept);
    ArgandResult (*reemit)(void *context, const ArgandParticleContext *at, const struct ArgandDepositTile *tile, uint64_t index,
                           ArgandParticleState *state);
};

/* Run a stepped emitter's steps due by now. Time only moves forward: an
 * earlier now does nothing. WRONG_PHASE for an analytic emitter. A stepped
 * emitter has no analytic schedule: sample, particle, trail, deadline and
 * draw return WRONG_PHASE for it, and views and effects refuse stepping;
 * read it with argand_particle_emitter_states or argand_particle_emitter_paint. */
ArgandResult argand_particle_emitter_advance(ArgandParticleEmitter *emitter, ArgandTimeUs now);
/* Live particles of a stepped emitter in slot order; buffer rules as
 * argand_particle_emitter_sample. */
ArgandResult argand_particle_emitter_states(const ArgandParticleEmitter *emitter, ArgandParticleState *states,
                                            size_t capacity, size_t *count);
/* Release count particles held by the stepping store's tile in slot, at
 * the current step, into the lowest free particle slots. Each starts as a
 * copy of the particle of the tile's first deposit with a new serial, born at the current step (so its first
 * integrate sees age one), not settled, at the given velocity; reemit then
 * adjusts it with indices released, released + 1, ...; it is quantized and
 * integrates like any particle. The store then takes count from the tile
 * (argand_deposits_take). All or nothing: WRONG_PHASE without a store,
 * OUT_OF_RANGE for no tile held in slot, a count above its count or fewer
 * free particle slots than count; a callback error undoes the call.
 * Births are unaffected. */
ArgandResult argand_particle_emitter_reemit(ArgandParticleEmitter *emitter, uint32_t slot, uint32_t count,
                                            const double velocity[3]);
/* A copy of state in the lowest free slot (written to slot, which may be
 * NULL): a new serial, born at the current step, not settled, quantized.
 * OUT_OF_RANGE with no slot free. */
ArgandResult argand_particle_emitter_insert(ArgandParticleEmitter *emitter, const ArgandParticleState *state, uint32_t *slot);
/* Free a live particle's slot. */
ArgandResult argand_particle_emitter_remove(ArgandParticleEmitter *emitter, uint32_t slot);
/* A stepped emitter's counters, which with its states (in slot order, as
 * argand_particle_emitter_states gives them) are all of its state. restore
 * replaces both; states must have ascending slots below the capacity. */
typedef struct ArgandParticleClock {
    uint64_t step, next_ordinal, next_serial;
    bool exhausted;                    /* birth reported the end of the schedule. */
} ArgandParticleClock;
ArgandResult argand_particle_emitter_clock(const ArgandParticleEmitter *emitter, ArgandParticleClock *out);
ArgandResult argand_particle_emitter_restore(ArgandParticleEmitter *emitter, const ArgandParticleClock *clock,
                                             const ArgandParticleState *states, size_t count);

/* Local coordinates to cell coordinates; false culls the vertex. */
typedef struct ArgandParticleProjector {
    bool (*project)(void *context, const double local[3], double cell[2]);
    void *context;
} ArgandParticleProjector;
/* Tone to ink. NULL with an empty palette uses the birth color. */
typedef struct ArgandParticleShader {
    ArgandRgba (*shade)(void *context, double tone);
    void *context;
} ArgandParticleShader;
struct ArgandParticleLayerPaint {
    double origin_x, origin_y;         /* Cell of local (0, 0) without a projector. */
    ArgandParticleProjector projector;
    ArgandParticleShader shader;
    ArgandPaletteView palette;         /* palette[floor(tone + 0.5) mod count]. */
    double weight;                     /* Multiplies every primitive's opacity. */
    uint32_t passes;                   /* Passes 0 to passes - 1 are painted. */
    uint32_t primitive_limit;          /* Zero selects 65536. */
    ArgandMixRules rules;
};
/* Weight one, one pass, origin zero, stock rules. */
ArgandParticleLayerPaint argand_particle_layer_paint_default(void);
/* The paint's own mappings, for program paint callbacks. */
ArgandResult argand_particle_layer_project(const ArgandParticleLayerPaint *paint, const double local[3],
                                           bool *visible, double cell[2]);
ArgandResult argand_particle_layer_ink(const ArgandParticleLayerPaint *paint, const ArgandParticleEmitterOptions *options,
                                       double tone, ArgandRgba *out);
/* Sample live particles in ID order, collect shared then per-particle
 * primitives, and paint pass by pass onto the layer. A point stamps its
 * scalar at the floor of its projected cell; a segment is drawn only when
 * both ends project. Exceeding the limit returns OUT_OF_RANGE unpainted. */
ArgandResult argand_particle_emitter_paint(const ArgandParticleEmitter *emitter, ArgandTimeUs now, ArgandCellLayer *layer,
                                           const ArgandParticleLayerPaint *options);

#ifdef __cplusplus
}
#endif
#endif
