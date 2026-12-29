#ifndef ARGAND_SIMULATION_VIEW_INTERNAL_H
#define ARGAND_SIMULATION_VIEW_INTERNAL_H

#include <argand/simulation_view.h>

#include "allocator.h"
#include "canvas_internal.h"
#include "heap_internal.h"
#include "inner_names.h"
#include "math_source_internal.h"
#include "simulation_flow_internal.h"

#include <math.h>
#include <string.h>

/* A deep copy of ArgandSimulationOptions: every array is owned. */
typedef struct SimDefinition {
    ArgandSimulationOptions o;
    ArgandBackdropLayer *environment;
    ArgandSimTriangle *triangles;
    ArgandSimSurface *surfaces;
    ArgandAngularWave *waves;          /* All surfaces' waves, back to back. */
    ArgandSimThickness *thickness;
    ArgandSimSectionChange *changes;
    ArgandSimFlow *flows;
    ArgandFlowStage *stages;
    ArgandSimRate *rates;
    ArgandSimSink *sinks;
    ArgandSimBody *bodies;
    ArgandSimHull *hulls;
    ArgandVec3 *hull_vertices;
    ArgandHullTriangle *hull_triangles;
    ArgandSimEmitter *emitters;
    uint32_t *colliders;
} SimDefinition;

/* One drawn and simulated mesh triangle, after volumes are added. */
typedef struct SimTriangle {
    ArgandSimTriangle t;
    bool prism;
    ArgandFlowPrismFace face;
    int thickness;                     /* Index of its volume, -1 for none. */
} SimTriangle;

typedef struct SimSurface {
    bool used;
    size_t index;                      /* In the definition's surfaces. */
    ArgandSurfaceResponse state;
} SimSurface;

typedef struct SimBody {
    uint32_t id;
    ArgandSimBody def;
    ArgandFloatSphere state;
    ArgandHull *hull;
    double orientation[4];
    ArgandVec3 angular_velocity;
} SimBody;

/* An emitter slot: its definition and running state. */
typedef struct SimEmitter {
    bool used;
    uint32_t generation;               /* Distinguishes the emitters a slot has held. */
    ArgandSimEmitter def;
    uint64_t scheduled;                /* Ordinals scheduled so far. */
    bool stopping;
    ArgandTimeUs stop_us;
    ArgandSurfaceCollider *colliders;  /* Its surfaces' triangles in mesh order. */
    size_t *collider_mesh;
    size_t collider_count;
} SimEmitter;

typedef struct SimBirth { uint64_t step; uint32_t emitter; uint64_t ordinal; } SimBirth;

typedef struct SimPending { bool used; ArgandTimeUs at_us; SimDefinition definition; } SimPending;

struct ArgandSimulation {
    ArgandAllocator allocator;
    SimDefinition def;
    uint32_t rate, capacity;
    double quantum, limit;
    /* Mesh. */
    SimTriangle *mesh;
    size_t mesh_count;
    uint64_t mesh_generation;
    ArgandFoamCell *foam;
    ArgandFoamTransfer *transfer;
    ArgandWaterCell *water;
    SimSurface surfaces[ARGAND_SIM_MAX_SURFACES+1];  /* By id. */
    SimBody *bodies;                   /* One for each of the definition's, in its order. */
    size_t body_count;
    SimEmitter emitters[ARGAND_SIM_MAX_EMITTERS];
    uint32_t next_generation;
    /* Births: ordinals base .. base + birth_count - 1 of the global schedule. */
    SimBirth *births;
    size_t birth_count, birth_capacity;
    uint64_t birth_base;
    ArgandParticleEmitter *particles;
    ArgandParticleProgram program;
    ArgandDeposits *deposits;
    ArgandVec3 *contact_normal;
    bool *contact_used;
    double floor_wetness;
    uint64_t step;
    SimPending pending;
    /* The definition and state before the last immediate set, at its step:
     * setting that definition again before a step restores the state. */
    struct { bool valid; uint64_t step; uint8_t *definition, *state; size_t definition_size, state_size; } undo;
};

/* User word of a particle: its seed, emitter slot, emitter generation and leaf shape. */
static inline uint64_t sim_pack(uint32_t seed, uint32_t slot, uint32_t generation, uint32_t shape)
{
    return (uint64_t)seed | (uint64_t)(slot & 255) << 32 | (uint64_t)(shape & 3) << 40 | (uint64_t)(generation & 0xfffff) << 42;
}
static inline uint32_t sim_seed(uint64_t u) { return (uint32_t)u; }
static inline uint32_t sim_slot(uint64_t u) { return (uint32_t)(u >> 32) & 255; }
static inline uint32_t sim_shape(uint64_t u) { return (uint32_t)(u >> 40) & 3; }
static inline uint32_t sim_generation(uint64_t u) { return (uint32_t)(u >> 42) & 0xfffff; }

static inline ArgandVec3 sv_add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static inline ArgandVec3 sv_sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static inline ArgandVec3 sv_scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static inline double sv_dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static inline ArgandVec3 sv_cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static inline double sv_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline ArgandVec3 sv_unit(const ArgandMath *math, ArgandVec3 v)
{
    const double l = argand_math_root(math,sv_dot(v,v));
    return l > 1e-12 ? sv_scale(v,1/l) : (ArgandVec3){0,1,0};
}
static inline ArgandGlyphStyle sim_dictated(ArgandGlyphStyle policy, ArgandGlyphStyle family)
{
    return policy == ARGAND_GLYPHS_HYBRID ? family : policy;
}
static inline ArgandTimeUs sim_step_time(const ArgandSimulation *s, uint64_t step) { return step/s->rate*1000000+step%s->rate*1000000/s->rate; }

const ArgandSimSurface *sim_surface(const ArgandSimulation *s, uint32_t id);
const ArgandSimFlow *sim_flow(const ArgandSimulation *s, uint32_t id);
const ArgandSimSink *sim_sink(const ArgandSimulation *s, uint32_t surface);
ArgandResult sim_flow_at(const ArgandSimulation *s, const ArgandSimFlow *flow, ArgandTimeUs t, FlowSampleFixed *out);
ArgandResult sim_sink_at(const ArgandSimulation *s, const ArgandSimSink *sink, ArgandTimeUs t, double out[3]);
ArgandResult sim_section_at(const ArgandSimulation *s, int thickness, ArgandTimeUs t, ArgandFlowSection *out, double *rate,
                            ArgandFlowSectionSample *sample);
double sim_draw(const ArgandSimulation *s, uint32_t seed, uint64_t index, uint32_t salt);
ArgandVec3 sim_wind(const ArgandSimulation *s, const ArgandSimEmitter *e, ArgandVec3 p, double seconds);
void sim_basis(const ArgandMath *math, ArgandVec3 n, ArgandVec3 *tangent, ArgandVec3 *bitangent);
ArgandResult sim_hull_vertices(const SimBody *b, ArgandVec3 *out);
/* A definition as canonical bytes (owned by the allocator) for comparing
 * definitions: values and function pointers, not users or contexts. */
ArgandResult sim_definition_bytes(const ArgandAllocator *allocator, const SimDefinition *d, uint8_t **out, size_t *size);

#endif
