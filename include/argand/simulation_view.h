#ifndef ARGAND_SIMULATION_VIEW_H
#define ARGAND_SIMULATION_VIEW_H

#include <argand/backdrop.h>
#include <argand/component.h>
#include <argand/deposit.h>
#include <argand/layer_raster.h>
#include <argand/particle.h>
#include <argand/simulation.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A surface simulation scene as one object: a mesh of plain and named
 * surfaces (wetness, heat and foam response, waves, water cells, deposit
 * rules), flows with stages, rate histories, surfaces that follow them,
 * water volumes (thickness), sinks and sprays, floating spheres and hulls,
 * weather emitters with colliders and endings, the floor, one deposit
 * store and a camera. It steps at a fixed rate (stock 120 per second) in
 * a fixed order, and draws into an ArgandLayerRaster in this order: environment, floor, mesh, bodies, particles, deposits,
 * tiles. ArgandSimulation is the object; argand_simulation_view_mount makes it a
 * tree node that steps on the tree's clock and paints its raster.
 *
 * Everything is data in ArgandSimulationOptions; zero is stock throughout,
 * where stock means off or none for physical coefficients (a zero record
 * is an inert, empty scene) and the documented value where zero would be
 * degenerate. Formulas are callbacks: the degree and wave math, the random
 * draw, and painters for surfaces, bodies, the floor, particles, deposits
 * and tiles, each with a stock the caller can call itself.
 *
 * One step k (time k * 1e6 / rate microseconds) runs, in order:
 *   1. a change made with argand_simulation_set_at for an earlier time;
 *   2. each surface's wetness and heat decay (argand_surface_response_step),
 *      and the floor's wetness;
 *   3. births, in emitter slot order then ordinal, into the lowest free
 *      particle slots; an emitter whose emission ended with an ending
 *      starts stopping;
 *   4. particles in slot order: expiry by life or ending tail, then
 *      gravity, drag toward the gusting wind, flutter, thermal lift and the
 *      ending's force, the move, and contacts (argand_particle_sweep against
 *      the emitter's surfaces, or the floor plane), each contact wetting,
 *      heating, foaming, filling a water cell, splashing, depositing or
 *      bouncing by the emitter's and the surface's rules; positions and
 *      velocities are then held in 1 / quantum units;
 *   5. deposits whose retention ran out, then wind re-lifting each fourth
 *      ... (step % 24 == slot % 24) deposit whose tangential wind exceeds
 *      its receiver's reentrain_speed back into the air;
 *   6. bodies float on their surface's lifted facets;
 *   7. foam is sourced by curvature and decays, then drifts with each
 *      surface's current.
 * Emitters keep the lowest free slot they were given; a definition is
 * matched to the running state by id. */

enum {
    ARGAND_SIM_MAX_SURFACES = 255, ARGAND_SIM_MAX_TRIANGLES = 4096, ARGAND_SIM_MAX_EMITTERS = 32, ARGAND_SIM_MAX_BODIES = 64,
    ARGAND_SIM_MAX_FLOWS = 8, ARGAND_SIM_MAX_RATES = 128, ARGAND_SIM_MAX_SINKS = 64, ARGAND_SIM_MAX_CHANGES = 64,
    ARGAND_SIM_MAX_COLLIDERS = 64, ARGAND_SIM_MAX_PARTICLES = 8192
};

typedef struct ArgandSimulation ArgandSimulation;

/* One mesh triangle. Surface zero is plain mesh: drawn, never collided. */
typedef struct ArgandSimTriangle {
    ArgandVec3 vertices[3];
    ArgandRgba color;              /* Alpha is ignored. */
    double alpha;
    uint32_t surface;
} ArgandSimTriangle;

/* A named surface, 1 to ARGAND_SIM_MAX_SURFACES. hidden surfaces are not drawn
 * and passive ones are not collided with. Contacts use restitution,
 * friction and settle_speed (a SETTLE contact slower than settle_speed + 1
 * deposits). Deposits on it follow deposits, and wind lifts them again
 * above reentrain_speed (zero: never). Waves lift its vertices (in
 * wave_math). foam sources and decays foam per triangle, drifting by
 * current; water keeps a water cell per triangle. A nonzero flow makes its
 * alpha follow that flow's stage flow_stage outlet rate over
 * reference_flux, clamped to 0..1. */
typedef struct ArgandSimSurface {
    uint32_t id;
    bool hidden, passive;
    ArgandSurfaceResponseOptions response;
    double darkening, heat_strength;
    ArgandRgba heat_color;
    double restitution, friction, settle_speed, reentrain_speed;
    ArgandDepositRules deposits;
    const ArgandAngularWave *waves;
    size_t wave_count;
    bool foam;
    ArgandFoamOptions foam_options;
    ArgandRgba foam_color;
    ArgandPoint current;
    bool water;
    ArgandWaterCellOptions water_options;
    uint32_t flow, flow_stage;
    double reference_flux;
} ArgandSimSurface;

/* A water volume over a surface bound to a flow (argand_flow_prism): its
 * triangles become the prism's bottoms in place and the tops and walls
 * follow the mesh, in thickness order; depth follows the stage's outlet
 * rate through the section. A change sets width and speed (zero keeps
 * either) from at_us. */
typedef struct ArgandSimSectionChange { ArgandTimeUs at_us; double width, speed; } ArgandSimSectionChange;
typedef struct ArgandSimThickness {
    uint32_t surface;
    ArgandFlowSection section;
    ArgandVec3 direction;
    const ArgandSimSectionChange *changes;
    size_t change_count;
} ArgandSimThickness;

/* A flow: stages and a rate history, each rate holding from at_us until
 * the next (ascending). */
typedef struct ArgandSimRate { ArgandTimeUs at_us; double rate; } ArgandSimRate;
typedef struct ArgandSimFlow {
    uint32_t id;
    const ArgandFlowStage *stages;
    size_t stage_count;
    const ArgandSimRate *rates;
    size_t rate_count;
    ArgandFlowMethod method;
    uint32_t series_terms;
    double scaling_norm;
} ArgandSimFlow;

/* A sink takes fraction of a flow's last outlet onto a surface from
 * created_us: received and stored volumes count from then; stored water
 * evaporates through a reservoir of evaporation_us (zero: none). Its
 * wetness, stored / capacity, darkens the surface. */
typedef struct ArgandSimSink {
    uint32_t surface, flow;
    double fraction, capacity;
    ArgandTimeUs evaporation_us, created_us;
} ArgandSimSink;

/* A convex hull body (argand_hull_create geometry, body space): principal
 * inertia (above zero on every axis), center of mass, orientation
 * quaternion (x, y, z, w; zero is identity) and local angular velocity. */
typedef struct ArgandSimHull {
    const ArgandVec3 *vertices;
    size_t vertex_count;
    const ArgandHullTriangle *triangles;
    size_t triangle_count;
    ArgandVec3 inertia, center_of_mass;
    double orientation[4];
    ArgandVec3 angular_velocity;
} ArgandSimHull;

/* A floating body on a surface's water: a sphere (argand_float_sphere_step)
 * or, with a hull, a rigid hull immersed in the lifted facets. position
 * and velocity are where it starts; giving a running body other ones
 * places it again, other fields keep its motion. */
typedef struct ArgandSimBody {
    uint32_t id, surface;
    ArgandFloatSphereOptions sphere;
    ArgandVec3 position, velocity;
    ArgandRgba color;
    bool hidden;
    const ArgandSimHull *hull;
} ArgandSimBody;

typedef enum ArgandSimShape {
    ARGAND_SIM_SHAPE_BOX, ARGAND_SIM_SHAPE_POINT, ARGAND_SIM_SHAPE_SPHERE, ARGAND_SIM_SHAPE_DISC, ARGAND_SIM_SHAPE_LINE,
    ARGAND_SIM_SHAPE_ELLIPSOID     /* Uniform in the volume: radius by bisected cube root. */
} ArgandSimShape;
/* What a contact does. SETTLE deposits a slow (or over a second old)
 * particle and bounces the rest; REST deposits any; SPLASH stops it as a
 * ring for splash_steps. Without deposit every contact but SPLASH bounces. */
typedef enum ArgandSimContact { ARGAND_SIM_CONTACT_SETTLE, ARGAND_SIM_CONTACT_REST, ARGAND_SIM_CONTACT_SPLASH } ArgandSimContact;
/* How an emitter ends once its emission is over (or at stop_us), over
 * tail_us: DRAIN lets particles live out; the others end every particle at
 * the tail, SETTLE pulling it down, DISSOLVE fading it, GUST blowing it
 * away, QUENCH cooling it (THERMAL emitters), DISPERSE scattering it for
 * half a second. */
typedef enum ArgandSimEnding {
    ARGAND_SIM_ENDING_DRAIN, ARGAND_SIM_ENDING_SETTLE, ARGAND_SIM_ENDING_DISSOLVE, ARGAND_SIM_ENDING_GUST, ARGAND_SIM_ENDING_QUENCH,
    ARGAND_SIM_ENDING_DISPERSE
} ArgandSimEnding;
enum { ARGAND_SIM_FLUTTER = 1, ARGAND_SIM_THERMAL = 2 };
enum { ARGAND_SIM_FALLING = 1, ARGAND_SIM_SPLASH = 2 };

typedef struct ArgandSimParticleDraw ArgandSimParticleDraw;
typedef struct ArgandSimDepositDraw ArgandSimDepositDraw;

/* A weather emitter.
 *   schedule  count births per cycle spread over running_us (with jitter a
 *             seeded offset within each interval), cycles (zero: 1)
 *             gap_us apart, from start_us; or rate births a second over
 *             running_us (zero: unbounded); or, with spray_flow, whole
 *             droplets of spray_fraction of the flow's delivered volume
 *             since spray_us over particle_volume.
 *   spawn     life between life_min_us and life_max_us, size, angle, a
 *             leaf shape by shape_weights (zero: the first), position by
 *             shape within extent around position, velocity plus spread.
 *   motion    gravity, drag toward wind plus wind_variation gusting over
 *             wind_scale units and wind_period seconds (zero: 12 and 6);
 *             FLUTTER adds flutter and lift at flutter_hz, THERMAL a lift
 *             of heat within radius of position and a cooling particle.
 *   contact   collision with the colliders (surface ids), or with none
 *             listed the floor when floor is set; wets and heats the
 *             surface struck; then contact and deposit.
 *   ending    ending over tail_us (zero: 3 s); stop_us stops it early.
 *   look      alpha, birth and death fades, trail, color, sampling
 *             (HYBRID: braille), splash_steps (zero: 72), and paint
 *             painters with user (NULL: the stock ones). */
typedef struct ArgandSimEmitter {
    uint32_t id, seed;
    ArgandSimShape shape;
    uint32_t count, cycles;
    double rate;
    bool jitter;
    ArgandTimeUs start_us, running_us, gap_us, life_min_us, life_max_us;
    ArgandVec3 position, extent, velocity, spread, gravity, wind, wind_variation, shape_weights;
    double drag, size_min, size_max, wind_scale, wind_period;
    uint32_t motion;
    double flutter_hz, flutter, lift, heat, radius;
    bool collision, floor, wets, heats, deposit;
    const uint32_t *colliders;
    size_t collider_count;
    ArgandSimContact contact;
    uint32_t splash_steps;
    ArgandSimEnding ending;
    ArgandTimeUs tail_us, stop_us;
    uint32_t spray_flow;
    double spray_fraction, particle_volume;
    ArgandTimeUs spray_us;
    double alpha;
    ArgandTimeUs birth_fade_us, death_fade_us, trail_us;
    ArgandRgba color;
    ArgandGlyphStyle sampling;
    ArgandResult (*paint)(void *user, const ArgandSimParticleDraw *draw);
    ArgandResult (*paint_deposit)(void *user, const ArgandSimDepositDraw *draw);
    /* The particle program after the stock one (NULL: none). spawned
     * adjusts a new particle; moved adjusts one after its step's motion and
     * contacts, before it is held to the quantum (clearing *alive ends it);
     * contacted adjusts the response the stock rule gave a contact. A
     * state's user word and phase belong to the view. */
    ArgandResult (*spawned)(void *user, const struct ArgandSimEmitter *emitter, ArgandParticleState *state);
    ArgandResult (*moved)(void *user, const struct ArgandSimEmitter *emitter, ArgandParticleState *state, bool *alive);
    ArgandResult (*contacted)(void *user, const struct ArgandSimEmitter *emitter, const ArgandSurfaceHit *hit, const ArgandParticleState *state,
                              ArgandContactResponse *response);
    void *user;
    /* After spawned, with the birth's ordinal within this emitter (the
     * index its spawn draws and its seed are keyed by). */
    ArgandResult (*born)(void *user, const struct ArgandSimEmitter *emitter, uint64_t ordinal, ArgandParticleState *state);
} ArgandSimEmitter;

/* The floor plane: collides when enabled (for emitters with floor and no
 * colliders), drawn when visible as lines every 5 units over +-50 at
 * alpha and a matte at alpha * 0.18. A splash on it adds size *
 * wetness_gain to its wetness, which evaporates per second. Deposits on
 * it are surface 0 and tile by cell_size cells (zero: 3). */
typedef struct ArgandSimFloor {
    bool enabled, visible;
    double height, restitution, friction, settle_speed, reentrain_speed, cell_size, alpha, evaporation, wetness_gain;
    ArgandDepositRules deposits;
    ArgandGlyphStyle sampling;   /* HYBRID: half blocks. */
    ArgandRgba line_color, matte_color;
} ArgandSimFloor;

/* The view: yaw, pitch, roll and fov in degrees through math; orthographic
 * with span world units across (zero: perspective). The projection is made
 * for a viewport of columns by rows (zero: the raster's), centered on its
 * top-left area. Zero fov selects 60, near and far 0.15 and 500. */
typedef struct ArgandSimCamera {
    ArgandVec3 position;
    double yaw, pitch, roll, fov, span;
    bool orthographic;
    uint32_t columns, rows;
    double near_plane, far_plane;
} ArgandSimCamera;

/* A live particle. id is the birth's global ordinal plus one; emitter is
 * the emitter's id, seed the particle's own seed and shape its leaf shape. */
typedef struct ArgandSimParticle {
    uint64_t id;
    uint32_t slot, emitter, phase, born_step, life_steps, seed, shape;
    ArgandVec3 position, velocity;
    double size, angle, heat;
    bool contact;
    ArgandVec3 contact_normal;     /* The last surface struck. */
} ArgandSimParticle;

/* What a painter sees. tag is the owner the stock painter draws with (detail,
 * priority 2, the emitter's sampling); fade has the alpha, the birth and
 * death fades and the ending's applied; ending is set once the emitter
 * has begun its ending. */
struct ArgandSimParticleDraw {
    ArgandLayerRaster *raster;
    const ArgandLayerCamera *camera;
    const ArgandSimulation *simulation;
    const ArgandSimEmitter *emitter;
    const ArgandSimParticle *particle;
    uint64_t step;
    ArgandTimeUs now;
    double age, life, fade;
    bool ending;
    ArgandLayerTag tag;
    ArgandTimeUs stop_us;          /* When the ending began, once ending is set. */
};
/* A deposit, or a tile when tile is set; fade is the receiver's retention
 * fade, and for a deposit already times 0.7. emitter is NULL when the
 * depositing emitter is gone; particle is the deposit's particle (a tile's
 * first) as it settled. */
struct ArgandSimDepositDraw {
    ArgandLayerRaster *raster;
    const ArgandLayerCamera *camera;
    const ArgandSimulation *simulation;
    const ArgandSimEmitter *emitter;
    const ArgandSimParticle *particle;
    const ArgandDeposit *deposit;
    const ArgandDepositTile *tile;
    size_t slot;
    ArgandTimeUs now;
    double fade;
    ArgandLayerTag tag;
};
/* A mesh triangle about to be drawn: the surface's state and the inputs of
 * the stock shade. ink arrives with the triangle's color and alpha times
 * flow_alpha and its tag; the stock shade mixes the color toward black by
 * wetness * darkening, toward heat_color by heat * heat_strength and toward
 * foam_color by foam, then darkens it by up to 35 percent of the wetter of
 * the water cell and the sink, truncating. */
typedef struct ArgandSimSurfaceDraw {
    const ArgandSimulation *simulation;
    const ArgandSimSurface *surface;  /* NULL for plain mesh. */
    size_t triangle;
    ArgandVec3 vertices[3];
    ArgandSurfaceResponse response;
    double foam, water_wetness, sink_wetness, flow_alpha;
    ArgandTimeUs now;
} ArgandSimSurfaceDraw;
typedef struct ArgandSimBodyDraw {
    ArgandLayerRaster *raster;
    const ArgandLayerCamera *camera;
    const ArgandSimulation *simulation;
    const ArgandSimBody *body;
    ArgandFloatSphere state;
    const ArgandVec3 *hull_vertices;  /* World positions of the hull's vertices; NULL for a sphere. */
    ArgandLayerTag tag;
} ArgandSimBodyDraw;
typedef struct ArgandSimFloorDraw {
    ArgandLayerRaster *raster;
    const ArgandLayerCamera *camera;
    const ArgandSimulation *simulation;
    const ArgandSimFloor *floor;
    double wetness;
} ArgandSimFloorDraw;

/* Replaceable formulas, each with its user; NULL is stock. */
typedef struct ArgandSimPainters {
    ArgandResult (*shade)(void *user, const ArgandSimSurfaceDraw *draw, ArgandLayerInk *ink);
    ArgandResult (*body)(void *user, const ArgandSimBodyDraw *draw);
    ArgandResult (*floor)(void *user, const ArgandSimFloorDraw *draw);
    ArgandResult (*tile)(void *user, const ArgandSimDepositDraw *draw);
    void *user;
    /* After every particle is drawn, before the deposits (NULL: nothing). */
    ArgandResult (*particles)(void *user, const ArgandSimulation *simulation, ArgandLayerRaster *raster, const ArgandLayerCamera *camera,
                              ArgandTimeUs now);
} ArgandSimPainters;

/* math: degrees (camera, wind gusts, flutter, rings) and square roots;
 * wave_math: the waves, facet normals and sweeps (argand_angular_wave_sample,
 * argand_surface_sweep); random: the spawn draws (salts 3 life, 4 size, 5
 * angle, 6-8 position, 9 radius, 10 disc, 11 line, 12-14 spread, 50 leaf
 * shape, 80 jitter, 100-102 directions), the particle's own seed being
 * argand_hash32(emitter seed ^ ordinal). quantum: positions and velocities in
 * 1 / quantum units clamped to +-limit (zero: 65536 and 32760). */
/* The most a definition may hold, each zero for its stock value: triangles,
 * counting those a thickness adds (ARGAND_SIM_MAX_TRIANGLES); flows, sinks,
 * changes to a thickness's section and colliders to an emitter (_FLOWS,
 * _SINKS, _CHANGES, _COLLIDERS); the particle capacity (_PARTICLES); waves
 * on a surface (ARGAND_WATER_MAX_WAVES); the deposit and tile capacities
 * (ARGAND_DEPOSIT_MAX); bodies, and rates of a flow (_BODIES, _RATES); the
 * vertices and triangles of a body's hull (ARGAND_HULL_MAX_VERTICES,
 * ARGAND_HULL_MAX_TRIANGLES). Past one is OUT_OF_RANGE. Each costs time a step or a frame, and the capacities
 * their memory, held from creation. */
typedef struct ArgandSimLimits {
    uint32_t max_triangles, max_flows, max_sinks, max_changes, max_colliders, max_particles, max_waves, max_deposits;
    uint32_t max_bodies, max_rates, max_hull_vertices, max_hull_triangles;
} ArgandSimLimits;

typedef struct ArgandSimulationOptions {
    ArgandRgba background;
    ArgandGlyphStyle sampling, mesh_sampling;  /* The raster's unclaimed cells; the mesh (HYBRID: half blocks). */
    ArgandSimCamera camera;
    const ArgandBackdropLayer *environment;  /* NULL: a solid field of background. */
    size_t environment_count;
    ArgandSimFloor floor;
    const ArgandSimTriangle *triangles;
    size_t triangle_count;
    const ArgandSimSurface *surfaces;
    size_t surface_count;
    const ArgandSimThickness *thickness;
    size_t thickness_count;
    const ArgandSimFlow *flows;
    size_t flow_count;
    const ArgandSimSink *sinks;
    size_t sink_count;
    const ArgandSimBody *bodies;
    size_t body_count;
    const ArgandSimEmitter *emitters;
    size_t emitter_count;
    uint32_t steps_per_second, particle_capacity, deposit_capacity, tile_capacity;
    double quantum, limit;
    ArgandMath math, wave_math;
    ArgandParticleRandom random;
    ArgandSimPainters painters;
    ArgandSimLimits limits;
} ArgandSimulationOptions;

/* The options are copied, callbacks and their users borrowed. */
ArgandResult argand_simulation_create(const ArgandAllocator *allocator, const ArgandSimulationOptions *options, ArgandSimulation **out);
void argand_simulation_destroy(ArgandSimulation *simulation);
/* Replace the definition now, keeping the running state of every surface,
 * flow, body and emitter whose id remains (a body whose start changed is
 * placed again) and of the mesh while its triangles and volumes are
 * unchanged; removed emitters take their particles with them. Setting the
 * definition that was in force before the last set, before any step has
 * run since, restores the state it had (a rolled-back change loses
 * nothing). History already simulated cannot change: a flow rate before
 * now, a sink's creation or a spray's start before now, or a change to a
 * sink or spray already running is OUT_OF_RANGE. The capacities, rate and
 * quantum are fixed at creation. All or nothing. */
ArgandResult argand_simulation_set(ArgandSimulation *simulation, const ArgandSimulationOptions *options);
/* The same, taking effect as argand_simulation_set would once the simulation
 * has run every step due by at_us: before the first step after at_us, or
 * now when that time has passed. A later call replaces a pending one. */
ArgandResult argand_simulation_set_at(ArgandSimulation *simulation, const ArgandSimulationOptions *options, ArgandTimeUs at_us);
/* Run every step due by now (time only moves forward). */
ArgandResult argand_simulation_advance(ArgandSimulation *simulation, ArgandTimeUs now);
/* The last step run and its time. */
ArgandResult argand_simulation_clock(const ArgandSimulation *simulation, uint64_t *step, ArgandTimeUs *at_us);
const ArgandSimulationOptions *argand_simulation_options(const ArgandSimulation *simulation);

/* The camera's projection for a raster of cells. */
ArgandResult argand_simulation_camera(const ArgandSimulation *simulation, ArgandCellSize cells, ArgandLayerCamera *out);
/* Everything of the scene at now into a raster the caller made and cleared. */
ArgandResult argand_simulation_draw(const ArgandSimulation *simulation, ArgandLayerRaster *raster, ArgandTimeUs now);
/* Parts of the scene, in the same order, into a raster that may already
 * hold other drawing. parts is a mask of ARGAND_SIM_DRAW_* (zero: all).
 * camera overrides the projection of geometry (NULL: use the simulation
 * camera for the raster size). Backdrops use the authored camera. */
enum {
    ARGAND_SIM_DRAW_ENVIRONMENT = 1u << 0, ARGAND_SIM_DRAW_FLOOR = 1u << 1, ARGAND_SIM_DRAW_MESH = 1u << 2, ARGAND_SIM_DRAW_BODIES = 1u << 3,
    ARGAND_SIM_DRAW_PARTICLES = 1u << 4, ARGAND_SIM_DRAW_DEPOSITS = 1u << 5
};
typedef struct ArgandSimulationDraw {
    unsigned parts;
    const ArgandLayerCamera *camera;
} ArgandSimulationDraw;
ArgandResult argand_simulation_draw_with(const ArgandSimulation *simulation, ArgandLayerRaster *raster, ArgandTimeUs now, const ArgandSimulationDraw *draw);

/* State. Unknown ids are OUT_OF_RANGE. */
ArgandResult argand_simulation_surface_state(const ArgandSimulation *simulation, uint32_t id, ArgandSurfaceResponse *out);
ArgandResult argand_simulation_body_state(const ArgandSimulation *simulation, uint32_t id, ArgandFloatSphere *out);
ArgandResult argand_simulation_flow_state(const ArgandSimulation *simulation, uint32_t id, ArgandTimeUs at, ArgandFlowSample *out);
/* received, stored and wetness of the sink on a surface. */
ArgandResult argand_simulation_sink_state(const ArgandSimulation *simulation, uint32_t surface, ArgandTimeUs at, double out[3]);
/* The volume over a surface: the stage's outlet rate, the section in force
 * and its sample. */
ArgandResult argand_simulation_thickness_state(const ArgandSimulation *simulation, uint32_t surface, ArgandTimeUs at, double *rate,
                                               ArgandFlowSection *section, ArgandFlowSectionSample *out);
/* Mesh triangles after volumes are added; a triangle as drawn at a time
 * (shown false for a volume face at zero depth); its foam, foam transfers
 * and water cell. */
ArgandResult argand_simulation_triangle_count(const ArgandSimulation *simulation, size_t *count);
ArgandResult argand_simulation_triangle(const ArgandSimulation *simulation, size_t index, ArgandSimTriangle *out);
ArgandResult argand_simulation_facet(const ArgandSimulation *simulation, size_t index, ArgandTimeUs at, bool *shown, ArgandVec3 out[3]);
ArgandResult argand_simulation_cell_state(const ArgandSimulation *simulation, size_t index, ArgandFoamCell *foam,
                                          ArgandFoamTransfer *transfer, ArgandWaterCell *water);
/* Live particles in slot order; buffer rules as argand_particle_emitter_states. */
ArgandResult argand_simulation_particles(const ArgandSimulation *simulation, ArgandSimParticle *out, size_t capacity, size_t *count);
const ArgandDeposits *argand_simulation_deposits(const ArgandSimulation *simulation);
ArgandResult argand_simulation_floor_wetness(const ArgandSimulation *simulation, double *out);

/* The whole running state (not the definition) as bytes, little-endian and
 * self-checking; restore needs a simulation made from the same definition
 * and replaces its state wholesale or not at all. NULL buffer queries the
 * size; a short capacity is INSUFFICIENT_BUFFER. */
ArgandResult argand_simulation_capture(const ArgandSimulation *simulation, void *buffer, size_t capacity, size_t *size);
ArgandResult argand_simulation_restore(ArgandSimulation *simulation, const void *buffer, size_t size);

/* The stock formulas, for painters that add to them. */
ArgandResult argand_simulation_paint_particle(const ArgandSimParticleDraw *draw);
ArgandResult argand_simulation_paint_deposit(const ArgandSimDepositDraw *draw);
ArgandResult argand_simulation_paint_tile(const ArgandSimDepositDraw *draw);
ArgandResult argand_simulation_shade(const ArgandSimSurfaceDraw *draw, ArgandLayerInk *ink);
ArgandResult argand_simulation_paint_body(const ArgandSimBodyDraw *draw);
ArgandResult argand_simulation_paint_floor(const ArgandSimFloorDraw *draw);

/* The tree node: a leaf that measures to preferred on an unbounded axis
 * and fills a bounded one, steps its simulation to the tree's time on
 * update, and paints a layer raster of its cells (raster options with
 * cells ignored; zero sampling is options.sampling) drawn at that time.
 * Under full motion it asks to be updated at each step. */
typedef struct ArgandSimulationViewOptions {
    ArgandSimulationOptions simulation;
    ArgandLayerRasterOptions raster;
    ArgandLayerResolve resolve;
    void *resolve_user;
    ArgandCellSize preferred;
} ArgandSimulationViewOptions;

ArgandResult argand_simulation_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                          const ArgandSimulationViewOptions *options, ArgandNodeId *out);
/* Redefine as argand_simulation_set; set_at as argand_simulation_set_at. */
ArgandResult argand_simulation_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandSimulationViewOptions *options);
ArgandResult argand_simulation_view_set_at(ArgandTree *tree, ArgandNodeId node, const ArgandSimulationViewOptions *options,
                                           ArgandTimeUs at_us);
/* The node's simulation, for queries and captures; borrowed. */
ArgandResult argand_simulation_view_get(ArgandTree *tree, ArgandNodeId node, ArgandSimulation **out);

#ifdef __cplusplus
}
#endif
#endif
