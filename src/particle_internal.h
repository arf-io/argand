#ifndef ARGAND_INTERNAL_PARTICLE_H
#define ARGAND_INTERNAL_PARTICLE_H

#include <argand/particle_effect.h>

#include "allocator.h"

struct ArgandParticleEmitter {
    ArgandAllocator allocator;
    ArgandParticleEmitterOptions options;
    ArgandParticleEffectMotion motion;
    ArgandParticleState *states;       /* Stepped emitters: capacity slots. */
    bool *used;
    uint64_t step, next_ordinal;
    bool exhausted;
    uint64_t next_serial;
};
ArgandResult argand_particle_stepping_create(ArgandParticleEmitter *emitter);
void argand_particle_stepping_destroy(ArgandParticleEmitter *emitter);

typedef struct ArgandParticleRangeId { uint64_t first; size_t count; } ArgandParticleRangeId;
typedef struct ArgandParticleAge { ArgandTimeUs born, lifetime, age; } ArgandParticleAge;

ArgandResult argand_particle_options_validate(const ArgandParticleEmitterOptions *options);
ArgandResult argand_particle_effect_motion_validate(const ArgandParticleEffectMotion *motion);
ArgandResult argand_particle_glyph_validate(ArgandByteView glyph, ArgandWidthPolicy width);
ArgandResult argand_particle_paint_validate(const ArgandParticlePaintOptions *options);
ArgandResult argand_particle_trail_validate(ArgandParticleTrailOptions trail);
ArgandParticleRangeId argand_particle_recent(const ArgandParticleEmitter *emitter, ArgandTimeUs now);
bool argand_particle_alive(const ArgandParticleEmitter *emitter, uint64_t id, ArgandTimeUs now, ArgandParticleAge *out);
ArgandResult argand_particle_sample_age(const ArgandParticleEmitter *emitter, uint64_t id, ArgandParticleAge age,
                                 bool preserve_cell, ArgandParticleSample *out);
/* Stock sample, then the program's evaluate. A dead result leaves out untouched. */
ArgandResult argand_particle_evaluate(const ArgandParticleEmitter *emitter, uint64_t id, ArgandParticleAge age, ArgandTimeUs now,
                                      bool preserve_cell, ArgandParticleSample *out, bool *alive);
uint32_t argand_particle_trail_count(ArgandParticleAge age, ArgandParticleTrailOptions trail);

/* Steps since born_step, which holds the low 32 bits of a step: exact for any
 * particle, whose life is a 32-bit count, however long the emitter has run. */
static inline uint32_t argand_particle_steps(uint64_t step, uint32_t born_step) { return (uint32_t)(step-born_step); }

#endif
