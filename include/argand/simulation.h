#ifndef ARGAND_SIMULATION_H
#define ARGAND_SIMULATION_H

#include <argand/numeric.h>
#include <argand/motion.h>
#include <argand/spatial.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ARGAND_FLOW_MAX_STAGES bounds a flow's stages, which size its records. The
 * others are stock values for the simulation view's settings (ArgandSimLimits)
 * and the scene's: the functions here take as many waves, inputs and
 * droplets as the caller gives, each costing its share of the time. */
enum { ARGAND_WATER_MAX_WAVES = 32, ARGAND_FLOW_MAX_STAGES = 8,
       ARGAND_FLOW_MAX_INPUTS = 64, ARGAND_SPRAY_MAX_DROPLETS = 4096 };

typedef struct ArgandWaterWave {
    double amplitude;
    ArgandPoint cycles_per_unit;   /* World x and z. */
    double cycles_per_second;      /* Positive frequency subtracts phase. */
    double phase_turns;
} ArgandWaterWave;

typedef struct ArgandWaterWaveSample {
    double height;
    ArgandPoint gradient;
    ArgandVec3 normal;
    double vertical_velocity, laplacian;
} ArgandWaterWaveSample;

ArgandResult argand_water_wave_sample(const ArgandWaterWave *waves, size_t count, ArgandPoint xz,
                               double seconds, ArgandWaterWaveSample *out);

/* The same field in angular units, evaluated directly in binary64 in wave
 * order: each wave takes theta = kx * x + kz * z - omega * t + phase and
 * adds amplitude * cos(theta) to the height. Sine and cosine of theta
 * (radians) come from math (<argand/numeric.h>); its stock is the C
 * library. */
typedef struct ArgandAngularWave { double amplitude, kx, kz, omega, phase; } ArgandAngularWave;

ArgandResult argand_angular_wave_sample(const ArgandAngularWave *waves, size_t count, ArgandPoint xz, double seconds,
                                        const ArgandMath *math, ArgandWaterWaveSample *out);

typedef struct ArgandFlowStage {
    ArgandTimeUs transit_us, residence_us;
} ArgandFlowStage;

typedef struct ArgandFlowInput {
    ArgandTimeUs begin_us, end_us;  /* Half-open interval. Gaps supply zero. */
    double rate;
} ArgandFlowInput;

/* How the reservoir chain is evaluated.
 *   UNIFORMIZED  Poisson-weighted uniformization, columns renormalized so
 *                roundoff cannot create or destroy volume (stock).
 *   STEP_EXPONENTIAL  each input adds rate * (R(a) - R(b)), R the unit-step
 *                response at a = (t - begin - delay) / 1e6 seconds and b
 *                likewise from its end (zero before it). R comes from the
 *                exponential of the chain's generator augmented with an
 *                integrating state, by a series_terms-term Taylor series
 *                (zero: 24) after halving the time until every rate times
 *                it is at most scaling_norm (zero: 0.25), then squaring
 *                back. Outlet rate is clamped to 0..1 of the input and R to
 *                0..elapsed; each port's volume to 0..the previous port's. */
typedef enum ArgandFlowMethod { ARGAND_FLOW_UNIFORMIZED, ARGAND_FLOW_STEP_EXPONENTIAL } ArgandFlowMethod;

typedef struct ArgandFlow {
    const ArgandFlowStage *stages;
    size_t stage_count;
    const ArgandFlowInput *inputs;
    size_t input_count;
    ArgandFlowMethod method;
    uint32_t series_terms;          /* STEP_EXPONENTIAL only; at most 64. */
    double scaling_norm;            /* STEP_EXPONENTIAL only. */
} ArgandFlow;

typedef struct ArgandFlowPort {
    double volume, rate;
} ArgandFlowPort;

/* A sample in the caller's storage. The caller sets ports, retained and
 * capacity; a sample writes stage_count, the inlet and each stage's outlet
 * to ports[0..stage_count], and each stage's transit plus reservoir volume
 * to retained[0..stage_count - 1]. ports holds capacity + 1 ports and
 * retained capacity values (it may be NULL when capacity is zero). A
 * capacity below the flow's stage count is OUT_OF_RANGE and writes
 * nothing. */
typedef struct ArgandFlowSample {
    size_t stage_count;
    ArgandFlowPort *ports;          /* Inlet, then successive outlets. */
    double *retained;               /* Transit plus reservoir per stage. */
    size_t capacity;                /* Stages the storage holds. */
} ArgandFlowSample;

ArgandResult argand_flow_sample(const ArgandFlow *flow, ArgandTimeUs time, ArgandFlowSample *out);

/* EXACT rounds each result once from exact arithmetic (stock).
 * BINARY64 evaluates depth = rate / (width * speed) and capacity =
 * (width * speed) * maximum_depth with every operation rounded, then
 * clamps depth to 0..maximum_depth. */
typedef enum ArgandFlowSectionArithmetic { ARGAND_FLOW_SECTION_EXACT, ARGAND_FLOW_SECTION_BINARY64 } ArgandFlowSectionArithmetic;

typedef struct ArgandFlowSection {
    double width, speed, maximum_depth;
    ArgandFlowSectionArithmetic arithmetic;
} ArgandFlowSection;

typedef struct ArgandFlowSectionSample {
    double depth, carried_rate, excess_rate;
} ArgandFlowSectionSample;

ArgandResult argand_flow_section_sample(const ArgandFlowSection *section, double rate,
                                 ArgandFlowSectionSample *out);
/* Interpolate selected parts of a mesh between a dry point and the full depth. */
ArgandResult argand_flow_section_point(ArgandVec3 dry, ArgandVec3 depth_direction, double depth,
                                double weight, ArgandVec3 *out);


typedef struct ArgandSprayOptions {
    ArgandVec3 origin, velocity, velocity_spread, acceleration;
    ArgandTimeUs lifetime_us;
    double droplet_volume;
    uint64_t seed, stream;
} ArgandSprayOptions;

typedef struct ArgandSprayBatch {
    ArgandSprayOptions options;
    ArgandTimeUs birth_us;
    uint64_t first_id;
    size_t count;
    double emitted_volume, remaining_volume;
} ArgandSprayBatch;

typedef struct ArgandSpraySample {
    uint64_t id;
    ArgandVec3 position, velocity;
    double volume, progress;
} ArgandSpraySample;

/* Exchange available volume for a bounded batch. The batch owns its options by value. */
ArgandResult argand_spray_emit(const ArgandSprayOptions *options, double available_volume, size_t capacity,
                      uint64_t first_id, ArgandTimeUs birth, ArgandSprayBatch *out);
/* An inactive droplet writes only active=false. */
ArgandResult argand_spray_sample(const ArgandSprayBatch *batch, size_t index, ArgandTimeUs now,
                                 bool *active, ArgandSpraySample *out);

enum { ARGAND_TRANSPORT_MAX_CELLS = 128, ARGAND_TRANSPORT_MAX_EDGES = 512,
       ARGAND_TRANSPORT_DRAIN = ARGAND_TRANSPORT_MAX_CELLS };

typedef struct ArgandThermalStore {
    double heat_capacity, energy;
} ArgandThermalStore;

typedef struct ArgandThermalPair {
    ArgandThermalStore first, second;
} ArgandThermalPair;

/* Conductive contact between two isolated stores of constant heat capacity. */
ArgandResult argand_thermal_exchange(const ArgandThermalPair *stores, double conductance,
                               ArgandTimeUs elapsed, ArgandThermalPair *out);

typedef struct ArgandTransportCell {
    double water, foam, energy;
} ArgandTransportCell;

typedef struct ArgandTransportCellOptions {
    double water_capacity, foam_capacity, substrate_heat_capacity;
    double inlet_rate, inlet_temperature;
    double foam_generation, foam_decay;
    double evaporation, latent_heat;
    double ambient_temperature, ambient_conductance, power;
} ArgandTransportCellOptions;

typedef struct ArgandTransportEdge {
    size_t source, destination;  /* Destination may be ARGAND_TRANSPORT_DRAIN. */
    double water_rate, foam_rate, conductance;
} ArgandTransportEdge;

typedef struct ArgandTransportOptions {
    const ArgandTransportCellOptions *cells;
    size_t cell_count;
    const ArgandTransportEdge *edges;
    size_t edge_count;
    double water_heat_capacity; /* Per unit of volume. */
} ArgandTransportOptions;

typedef struct ArgandTransportBudget {
    double water_inlet, water_drained, water_spilled, water_evaporated;
    double foam_generated, foam_drained, foam_spilled, foam_decayed;
    double heat_inlet, heat_drained, heat_spilled, heat_evaporated, heat_latent;
    double heat_applied, heat_ambient; /* Signed positive into the network. */
} ArgandTransportBudget;

/* The caller owns all arrays. A failed step preserves cells and budget.
 * A nonempty step with positive elapsed time may fail to allocate scratch storage.
 * Elapsed time is caller supplied. Budget may be NULL. */
ArgandResult argand_surface_transport_step(const ArgandTransportOptions *options, ArgandTransportCell *cells,
                                     ArgandTimeUs elapsed, ArgandTransportBudget *budget);

enum { ARGAND_HULL_MAX_VERTICES = 128, ARGAND_HULL_MAX_TRIANGLES = 252,
       ARGAND_WATER_MAX_TRIANGLES = 64 /* What a query holds without an allocation; more are taken. */ };

typedef struct ArgandHull ArgandHull;
typedef struct ArgandHullTriangle { uint32_t indices[3]; } ArgandHullTriangle;
typedef struct ArgandHullGeometry {
    const ArgandVec3 *vertices;
    size_t vertex_count;
    const ArgandHullTriangle *triangles;
    size_t triangle_count;
    uint32_t max_vertices, max_triangles; /* Most of each, past which is OUT_OF_RANGE; zero: the stock 128 and 252. */
} ArgandHullGeometry;

/* The hull copies one closed, outward-wound convex boundary in body space.
 * Checking it is exact: the time grows with vertices times triangles, and
 * with the square of the triangles that lie in one plane. */
ArgandResult argand_hull_create(const ArgandAllocator *allocator, const ArgandHullGeometry *geometry, ArgandHull **out);
void argand_hull_destroy(ArgandHull *hull);

typedef struct ArgandFloatingBody {
    ArgandVec3 position;          /* World center of mass, whose local position is zero. */
    ArgandVec3 rotation_axis;     /* World axis of the body-to-world orientation. */
    double rotation_radians;
    double mass;
    ArgandVec3 principal_inertia;  /* Positive moments along the local axes. */
    ArgandVec3 linear_velocity, angular_velocity; /* World axes, per second. */
} ArgandFloatingBody;

ArgandResult argand_floating_body_transform(const ArgandFloatingBody *body, ArgandSpatialTransform *out);

typedef struct ArgandWaterPlane { ArgandVec3 point, normal; } ArgandWaterPlane;
typedef struct ArgandWaterTriangle { ArgandVec3 vertices[3]; } ArgandWaterTriangle;
typedef struct ArgandHullImmersion {
    double full_volume, displaced_volume;
    ArgandVec3 center;            /* World center of displaced water, zero when dry. */
    ArgandVec3 center_offset;     /* World displacement from the body's center of mass. */
} ArgandHullImmersion;

/* Either immersion query may allocate temporary clipping storage and use
 * the hull allocator to resolve a rounding midpoint. */
/* Water lies below the plane, whose normal must have positive y. */
ArgandResult argand_hull_immerse_plane(const ArgandHull *hull, const ArgandFloatingBody *body,
                                       const ArgandWaterPlane *plane, ArgandHullImmersion *out);
/* Water exists below finite XZ triangles with disjoint projected interiors,
 * any number of them; each is compared with every other. */
ArgandResult argand_hull_immerse_water(const ArgandHull *hull, const ArgandFloatingBody *body,
                                       const ArgandWaterTriangle *triangles, size_t count,
                                       ArgandHullImmersion *out);

/* A water volume over a surface: the surface's triangles are its bottom,
 * a copy offset by direction * maximum_depth its top, and two wall faces
 * stand on every boundary edge (an edge used by one triangle only). Faces
 * are wound outward. The first count faces are the bottoms in source order,
 * each reversed when its normal points along direction; then, per source
 * triangle, its top and the walls of its boundary edges in edge order
 * (a->b, b->c, c->a). Each wall edge (a, b) gives (a, b, A) and (b, B, A),
 * capitals at full depth. Vertices are stored at full depth; weight 1
 * marks a vertex that moves with the water's depth. */
enum { ARGAND_FLOW_PRISM_MAX_SOURCES = 256 };
typedef enum ArgandFlowPrismRole { ARGAND_FLOW_PRISM_BOTTOM, ARGAND_FLOW_PRISM_TOP, ARGAND_FLOW_PRISM_WALL } ArgandFlowPrismRole;
typedef struct ArgandFlowPrismFace {
    ArgandVec3 vertices[3];
    uint8_t weights[3];
    ArgandFlowPrismRole role;
    size_t source;
} ArgandFlowPrismFace;

/* Shared edges match by exact vertex equality; an edge shared by more
 * than two triangles, a surface without a boundary, a degenerate face or
 * a direction within 1e-12 of a face plane is INVALID_ARGUMENT. direction
 * must be unit length within 1e-6 and maximum_depth positive. The
 * capacity counts faces; too little writes only the count with
 * INSUFFICIENT_BUFFER. */
ArgandResult argand_flow_prism(const ArgandWaterTriangle *triangles, size_t count, ArgandVec3 direction, double maximum_depth,
                               ArgandFlowPrismFace *faces, size_t capacity, size_t *face_count);
/* The face at a water depth: each weighted vertex moves by
 * direction * (depth - maximum_depth), in binary64. */
ArgandResult argand_flow_prism_place(const ArgandFlowPrismFace *face, ArgandVec3 direction, double depth, double maximum_depth,
                                     ArgandVec3 out[3]);

typedef struct ArgandBuoyancy {
    ArgandVec3 lift, weight, force, torque; /* Torque is about the body's center of mass. */
} ArgandBuoyancy;

/* Use the immersion from the same body placement. Gravity acts along -Y. */
ArgandResult argand_hull_buoyancy(const ArgandHullImmersion *immersion, const ArgandFloatingBody *body,
                                  double density, double gravity, ArgandBuoyancy *out);

typedef struct ArgandLinearStore { double mass; ArgandVec3 velocity; } ArgandLinearStore;
typedef struct ArgandLinearPair { ArgandLinearStore first, second; } ArgandLinearPair;

typedef struct ArgandAngularStore { ArgandVec3 inertia, velocity; } ArgandAngularStore;
typedef struct ArgandAngularPair { ArgandAngularStore first, second; } ArgandAngularPair;

typedef struct ArgandDragResult {
    ArgandVec3 first_velocity, second_velocity;
    ArgandVec3 impulse_on_second;
    double dissipated_energy;
} ArgandDragResult;

/* Isolated exchange in one shared frame. The impulse on the first store
 * is the negative of impulse_on_second. */
ArgandResult argand_linear_drag_exchange(const ArgandLinearPair *stores, double conductance, ArgandTimeUs elapsed,
                                  ArgandDragResult *out);
/* Diagonal inertias and conductances use the same explicit principal frame. */
ArgandResult argand_angular_drag_exchange(const ArgandAngularPair *stores, ArgandVec3 conductance, ArgandTimeUs elapsed,
                                   ArgandDragResult *out);

typedef struct ArgandBodyLoad { ArgandVec3 force, torque; } ArgandBodyLoad;

/* Advance under a world-frame load about the center of mass. The input and
 * output snapshots may alias. Time or range failures preserve the output. */
ArgandResult argand_floating_body_step(const ArgandFloatingBody *body, const ArgandBodyLoad *load,
                                ArgandTimeUs elapsed, ArgandFloatingBody *out);

/* Fixed-step surface models. A step lasts 1 / steps_per_second seconds and
 * divides every per-second rate by steps_per_second; zero selects 120. */

/* The water surface at one XZ position: height, unit normal (positive y)
 * and the vertical speed of the surface there. */
typedef struct ArgandWaterSurfacePoint {
    double height;
    ArgandVec3 normal;
    double vertical_velocity;
} ArgandWaterSurfacePoint;

/* One displaced water facet and the vertical speed of each vertex. */
typedef struct ArgandWaterFacet {
    ArgandVec3 vertices[3];
    double vertical_velocity[3];
} ArgandWaterFacet;

/* The highest facet whose XZ projection holds xz, the first on ties. The
 * normal is the facet normal turned upward; the speed interpolates the
 * vertex speeds at the hit. A successful miss writes only found=false. */
ArgandResult argand_water_facets_sample(const ArgandWaterFacet *facets, size_t count, ArgandPoint xz,
                                        bool *found, ArgandWaterSurfacePoint *out);
/* The same with the square root of the normal's length from math; its stock
 * is the C library's; argand_newton_sqrt is a Newton iteration with pinned results. */
ArgandResult argand_water_facets_sample_with(const ArgandWaterFacet *facets, size_t count, ArgandPoint xz,
                                             const ArgandMath *math, bool *found, ArgandWaterSurfacePoint *out);

/* A sphere riding a water surface: spherical-cap immersion below the
 * tangent plane, vertical buoyancy, and drag toward the surface speed in
 * proportion to immersion. Zero radius, mass, fluid_density or gravity
 * select 1, 1000, 1000 and 9.81. */
typedef struct ArgandFloatSphereOptions {
    double radius, mass, fluid_density, gravity, drag;
} ArgandFloatSphereOptions;

typedef struct ArgandFloatSphere {
    ArgandVec3 position, velocity, normal;
    double immersion;              /* Displaced fraction of the sphere, 0 to 1. */
    double buoyant_force;
} ArgandFloatSphere;

/* Integrate one step: the free velocity takes the buoyant and gravity
 * acceleration, then v = (v_free + w * k) / (1 + k) with k = drag *
 * immersion * dt and w the surface speed, then the position moves by v * dt.
 * A NULL water point leaves the sphere dry. Failures preserve the sphere. */
ArgandResult argand_float_sphere_step(const ArgandFloatSphereOptions *options, ArgandFloatSphere *sphere,
                                      const ArgandWaterSurfacePoint *water, double steps_per_second);

/* Swept contact of a moving point with surface triangles. A collider
 * with waves is a triangle whose rest vertices are each lifted by the
 * wave field's height at their x and z at the time of contact (vertices
 * move vertically only); any other collider is fixed. */
typedef struct ArgandSurfaceCollider {
    ArgandVec3 vertices[3];
    uint32_t surface;                /* Reported with a hit. */
    const ArgandAngularWave *waves;  /* Borrowed; NULL or zero count is fixed. */
    size_t wave_count;
} ArgandSurfaceCollider;

typedef struct ArgandSurfaceSweepOptions {
    const ArgandSurfaceCollider *colliders;
    size_t count;
    const ArgandMath *math;        /* Waves as in argand_angular_wave_sample; normals' square root (stock: the C library's). */
} ArgandSurfaceSweepOptions;

/* The normal is the struck face's unit normal turned against the motion
 * relative to the surface; surface_velocity is the struck point's. */
typedef struct ArgandSurfaceHit {
    double fraction;               /* Of the segment. */
    ArgandVec3 position, normal, surface_velocity;
    size_t collider;
    uint32_t surface;
} ArgandSurfaceHit;

/* The earliest contact of a point moving from first to last over the
 * seconds [start, start + duration]. Fixed triangles: a segment-triangle
 * test whose edges extend by 1e-10 in barycentric terms, rejecting a
 * segment within 1e-12 of the face plane relative to the edge and segment
 * lengths. Wave triangles: the interval in which the point lies over the
 * triangle's rest xz projection is subdivided, earliest half first, with
 * bounds on the height gap's slope and curvature from the waves'
 * amplitudes and frequencies, to a crossing within 1e-10 of the segment;
 * only crossings before the earliest fixed contact count, and more than
 * 4096 subdivisions are OUT_OF_RANGE. A hit earlier by more than 1e-12
 * wins; closer than that, the lower collider index. A successful miss
 * writes only found=false. */
ArgandResult argand_surface_sweep(const ArgandSurfaceSweepOptions *options, ArgandVec3 first, ArgandVec3 last, double start,
                                  double duration, bool *found, ArgandSurfaceHit *out);

/* What a particle does at a contact: stop there, or leave with its
 * velocity relative to the surface split at the normal, the tangential
 * part scaled by 1 - friction and an approaching normal part reversed and
 * scaled by restitution. */
typedef enum ArgandContactAction { ARGAND_CONTACT_REFLECT, ARGAND_CONTACT_STOP } ArgandContactAction;
typedef struct ArgandContactResponse { ArgandContactAction action; double restitution, friction; } ArgandContactResponse;

/* contact sees each hit with the velocity that struck and the point the
 * particle continues from (hit + normal * separation); it fills the
 * response, which starts as a reflection with zero restitution and
 * friction. Zero max_contacts selects 4 (at most 64); zero separation
 * selects 0.001. */
typedef struct ArgandParticleSweepOptions {
    ArgandSurfaceSweepOptions sweep;
    uint32_t max_contacts;
    double separation;
    ArgandResult (*contact)(void *user, const ArgandSurfaceHit *hit, ArgandVec3 velocity, ArgandVec3 resume,
                            ArgandContactResponse *response);
    void *user;
} ArgandParticleSweepOptions;

typedef struct ArgandParticleSweep {
    ArgandVec3 position, velocity;
    uint32_t contacts;
    bool stopped;                  /* A contact stopped the particle at position. */
    bool exhausted;                /* Contacts ran out; position is the last resume point. */
} ArgandParticleSweep;

/* Move a particle with constant velocity for duration seconds from start,
 * resolving contacts in time order: after each reflection the remaining
 * time shrinks by the hit fraction and the sweep continues from the
 * resume point; under 1e-12 seconds left ends the motion there. */
ArgandResult argand_particle_sweep(const ArgandParticleSweepOptions *options, ArgandVec3 position, ArgandVec3 velocity, double start,
                                   double duration, ArgandParticleSweep *out);

/* Wetness and heat of a surface, both 0 to 1. Impacts add size * gain
 * (heat also scales by the particle heat). A step first evaporates
 * wetness at evaporation + thermal_evaporation * heat, then cools heat. */
typedef struct ArgandSurfaceResponseOptions {
    double wetness_gain, evaporation, thermal_evaporation;
    double heat_gain, cooling;
} ArgandSurfaceResponseOptions;

typedef struct ArgandSurfaceResponse { double wetness, heat; } ArgandSurfaceResponse;

ArgandResult argand_surface_response_wet(const ArgandSurfaceResponseOptions *options, ArgandSurfaceResponse *state,
                                         double size);
ArgandResult argand_surface_response_heat(const ArgandSurfaceResponseOptions *options, ArgandSurfaceResponse *state,
                                          double size, double heat);
/* Add amounts that are already scaled by their gains, clamping to 0..1. */
ArgandResult argand_surface_response_add(ArgandSurfaceResponse *state, double wetness, double heat);
ArgandResult argand_surface_response_step(const ArgandSurfaceResponseOptions *options, ArgandSurfaceResponse *state,
                                          double steps_per_second);

/* Foam density on one facet, 0 to 1, with its exact budget:
 * generated = density + decayed + saturated (less any transfers). */
typedef struct ArgandFoamOptions {
    double source_rate, curvature_threshold, decay, impact_gain;
} ArgandFoamOptions;

typedef struct ArgandFoamCell { double density, generated, decayed, saturated; } ArgandFoamCell;

/* Add foam; density above 1 moves to saturated. */
ArgandResult argand_foam_add(ArgandFoamCell *cell, double amount);
/* An impact adds impact_gain * size^2 * normal_speed. */
ArgandResult argand_foam_impact(const ArgandFoamOptions *options, ArgandFoamCell *cell, double size, double normal_speed);
/* One step: where |curvature| exceeds the threshold by e the surface
 * sources source_rate * e / (1 + e) per second, then density decays as
 * density / (1 + decay * dt). */
ArgandResult argand_foam_step(const ArgandFoamOptions *options, ArgandFoamCell *cell, double curvature,
                              double steps_per_second);

/* Foam carried by a horizontal current across the shared edges of one
 * surface's triangles (rest positions; edges shared by exact vertex
 * equality). Per step, each cell with foam sends rate / steps_per_second
 * through every edge whose outward xz normal (toward the neighbour's
 * centroid, length the edge's) has rate = velocity . normal / projected
 * area > 0, scaled down together when they exceed the cell's density;
 * all cells then take their net change, clamped at 0 and saturating above
 * 1. transfers (optional, one per cell) accumulate the amounts moved. An
 * edge shared by more than two triangles or a cell with projected area
 * under 1e-12 is INVALID_ARGUMENT. */
typedef struct ArgandFoamTransfer { double incoming, outgoing; } ArgandFoamTransfer;
ArgandResult argand_foam_transport(const ArgandWaterTriangle *triangles, size_t count, ArgandPoint velocity, ArgandFoamCell *cells,
                                   ArgandFoamTransfer *transfers, double steps_per_second);

/* Water retained on one surface cell since its last change at at_us.
 * Stored water evaporates continuously with time constant evaporation_us;
 * zero keeps it. Wetness is stored / capacity, at most 1. Zero capacity
 * selects 1. The evaporated fraction is 1 - exp(-t / tau) from the C
 * library, or with STEP_EXPONENTIAL the one-reservoir step response of
 * ArgandFlow with stock terms and scaling. */
typedef struct ArgandWaterCellOptions {
    double capacity;
    ArgandTimeUs evaporation_us;
    ArgandFlowMethod method;
} ArgandWaterCellOptions;
typedef struct ArgandWaterCell { double received, stored; ArgandTimeUs at_us; } ArgandWaterCell;
typedef struct ArgandWaterCellSample { double received, stored, wetness; } ArgandWaterCellSample;

/* Times before at_us are WRONG_PHASE. */
ArgandResult argand_water_cell_sample(const ArgandWaterCellOptions *options, const ArgandWaterCell *cell, ArgandTimeUs now,
                                      ArgandWaterCellSample *out);
/* Settle evaporation to now, then add volume to the received and stored totals. */
ArgandResult argand_water_cell_receive(const ArgandWaterCellOptions *options, ArgandWaterCell *cell, double volume, ArgandTimeUs now);

/* Surface color: the base mixes toward wet_color by wetness * darkening,
 * then toward heat_color by heat * heat_strength, then toward foam_color
 * by foam. Each mix rounds the encoded channels to nearest; alpha is kept. */
typedef struct ArgandSurfaceResponseShade {
    double wetness, darkening;
    ArgandRgba wet_color;
    double heat, heat_strength;
    ArgandRgba heat_color;
    double foam;
    ArgandRgba foam_color;
} ArgandSurfaceResponseShade;

ArgandResult argand_surface_response_shade(const ArgandSurfaceResponseShade *shade, ArgandRgba base, ArgandRgba *out);

#ifdef __cplusplus
}
#endif
#endif
