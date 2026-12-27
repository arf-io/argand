/* The simulation library's scene vocabulary, written against the public
 * scene API only. The tables mirror ArgandSimulationViewOptions; absent fields
 * read as the record's zero value. */
#include <argand/scene_simulation.h>

#include <argand/simulation_view.h>

#include "canvas_internal.h"
#include "scene_backdrop.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FLD(n, t, fl, lo, hi, ch, fb, help_) {.name = n, .type = t, .flags = fl, .minimum = lo, .maximum = hi, .choices = ch, .fallback = fb, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define OBJ(n, sub, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = 0, .max_items = 0, .property = 0}
#define LST(n, sub, lo, hi, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = lo, .max_items = hi, .property = 0}
#define TUP(n, sub, fl, lo, hi, help_) {.name = n, .type = ARGAND_SCENE_TUPLE, .flags = fl, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = lo, .max_items = hi, .property = 0}
#define CBK(n, kind_, help_) {.name = n, .type = ARGAND_SCENE_CALLBACK, .flags = 0, .minimum = 0, .maximum = 0, .choices = kind_, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define NUM(n, help) FLD(n, ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, help)
#define INT(n, lo, hi, help) FLD(n, ARGAND_SCENE_INTEGER, B, lo, hi, NULL, NULL, help)
#define BOOL(n, help) FLD(n, ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, help)
#define COLOR(n, help) FLD(n, ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, help)
#define CHOICE(n, ch, help) FLD(n, ARGAND_SCENE_CHOICE, 0, 0, 0, ch, NULL, help)
#define US 86400000000.0
/* A time on the tree's clock, not a duration: up to the latest scene time, 2^53 - 1 us. */
#define CLOCK 9007199254740991.0
#define COUNT(t) (sizeof t / sizeof *t)
enum { B = ARGAND_SCENE_BOUNDED };
/* A member the row cannot do without. */
#define NEED_INT(n, lo, hi, help) FLD(n, ARGAND_SCENE_INTEGER, B | ARGAND_SCENE_REQUIRED, lo, hi, NULL, NULL, help)
#define NEED_NUM(n, help) FLD(n, ARGAND_SCENE_NUMBER, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL, help)

#define SAMPLINGS ARGAND_SAMPLING_NAMES
#define METHODS "uniformized step-exponential"

static const ArgandSceneField xyz[] = {NUM("x", NULL), NUM("y", NULL), NUM("z", NULL)};
static const ArgandSceneField xz[] = {NUM("x", NULL), NUM("z", NULL)};
static const ArgandSceneField xyzw[] = {NUM("x", NULL), NUM("y", NULL), NUM("z", NULL), NUM("w", NULL)};
static const ArgandSceneField index3[] = {INT("a", 0, 4095, NULL), INT("b", 0, 4095, NULL), INT("c", 0, 4095, NULL)};
static const ArgandSceneField wave[] = {NUM("amplitude", NULL), NUM("kx", NULL), NUM("kz", NULL), NUM("omega", NULL), NUM("phase", NULL)};
#define VEC(n, help) TUP(n, xyz, 0, 0, 0, help)

static const ArgandSceneField deposit_fields[] = {
    INT("maxIndividual", 0, 4294967295.0, NULL), INT("maxTiles", 0, 4294967295.0, NULL),
    CHOICE("overflow", "reject merge-to-tile", NULL), INT("retentionUs", 0, US, NULL), INT("fadeUs", 0, US, NULL),
    NUM("normalAgreement", "Tiles merge normals whose dot exceeds it (zero: 0.999999)."),
    CHOICE("tileColor", "first mass-mean", NULL),
};
static const ArgandSceneField camera_fields[] = {
    VEC("position", NULL), NUM("yaw", "Degrees."), NUM("pitch", NULL), NUM("roll", NULL), NUM("fov", "Zero: 60."),
    NUM("span", "Orthographic width in world units."), BOOL("orthographic", NULL),
    INT("columns", 0, 100000, "Viewport the projection is made for (zero: the node's)."), INT("rows", 0, 100000, NULL),
    NUM("near", "Zero: 0.15."), NUM("far", "Zero: 500."),
};
static const ArgandSceneField floor_fields[] = {
    BOOL("enabled", "Collides."), BOOL("visible", NULL), NUM("height", NULL), NUM("restitution", NULL), NUM("friction", NULL),
    NUM("settleSpeed", NULL), NUM("reentrainSpeed", NULL), NUM("cellSize", "Tile cells (zero: 3)."), NUM("alpha", NULL),
    NUM("evaporation", NULL), NUM("wetnessGain", NULL), OBJ("deposits", deposit_fields, NULL),
    CHOICE("sampling", SAMPLINGS, NULL), COLOR("lineColor", NULL), COLOR("matteColor", NULL),
};
static const ArgandSceneField triangle_fields[] = {
    VEC("a", NULL), VEC("b", NULL), VEC("c", NULL), COLOR("color", NULL), NUM("alpha", NULL),
    INT("surface", 0, ARGAND_SIM_MAX_SURFACES, "Zero: plain mesh."),
};
static const ArgandSceneField response_fields[] = {
    NUM("wetnessGain", NULL), NUM("evaporation", NULL), NUM("thermalEvaporation", NULL), NUM("heatGain", NULL), NUM("cooling", NULL),
};
static const ArgandSceneField foam_fields[] = {
    NUM("sourceRate", NULL), NUM("curvatureThreshold", NULL), NUM("decay", NULL), NUM("impactGain", NULL),
};
static const ArgandSceneField water_fields[] = {
    NUM("capacity", NULL), INT("evaporationUs", 0, US, NULL), CHOICE("method", METHODS, NULL),
};
static const ArgandSceneField surface_fields[] = {
    NEED_INT("id", 1, ARGAND_SIM_MAX_SURFACES, NULL), BOOL("hidden", NULL), BOOL("passive", "Not collided with."),
    OBJ("response", response_fields, NULL), NUM("darkening", NULL), NUM("heatStrength", NULL), COLOR("heatColor", NULL),
    NUM("restitution", NULL), NUM("friction", NULL), NUM("settleSpeed", NULL), NUM("reentrainSpeed", NULL),
    OBJ("deposits", deposit_fields, NULL), TUP("waves", wave, ARGAND_SCENE_LIST, 0, 4294967295u, "[amplitude, kx, kz, omega, phase] each; at most limits.maxWaves."),
    BOOL("foam", NULL), OBJ("foamOptions", foam_fields, NULL), COLOR("foamColor", NULL), TUP("current", xz, 0, 0, 0, NULL),
    BOOL("water", NULL), OBJ("waterOptions", water_fields, NULL), INT("flow", 0, 65535, NULL), INT("flowStage", 0, 7, NULL),
    NUM("referenceFlux", NULL),
};
static const ArgandSceneField change_fields[] = {INT("atUs", 0, CLOCK, NULL), NUM("width", NULL), NUM("speed", NULL)};
static const ArgandSceneField thickness_fields[] = {
    NEED_INT("surface", 1, ARGAND_SIM_MAX_SURFACES, NULL), NUM("width", NULL), NUM("speed", NULL), NUM("maximumDepth", NULL),
    CHOICE("arithmetic", "exact binary64", NULL), VEC("direction", NULL), LST("changes", change_fields, 0, 4294967295u, "At most limits.maxChanges."),
};
static const ArgandSceneField stage_fields[] = {INT("transitUs", 0, US, NULL), INT("residenceUs", 0, US, NULL)};
static const ArgandSceneField rate_fields[] = {INT("atUs", 0, CLOCK, NULL), NUM("rate", NULL)};
static const ArgandSceneField flow_fields[] = {
    NEED_INT("id", 1, 65535, NULL), LST("stages", stage_fields, 0, ARGAND_FLOW_MAX_STAGES - 1, NULL),
    LST("rates", rate_fields, 0, 4294967295u, "Each rate holds from atUs to the next; at most limits.maxRates."), CHOICE("method", METHODS, NULL),
    INT("seriesTerms", 0, 64, NULL), NUM("scalingNorm", NULL),
};
static const ArgandSceneField sink_fields[] = {
    NEED_INT("surface", 1, ARGAND_SIM_MAX_SURFACES, NULL), NEED_INT("flow", 1, 65535, NULL), NEED_NUM("fraction", NULL), NEED_NUM("capacity", NULL),
    INT("evaporationUs", 0, US, NULL), INT("createdUs", 0, CLOCK, NULL),
};
static const ArgandSceneField hull_fields[] = {
    TUP("vertices", xyz, ARGAND_SCENE_LIST, 4, 0, NULL),
    TUP("triangles", index3, ARGAND_SCENE_LIST, 4, 0, NULL), VEC("inertia", NULL), VEC("centerOfMass", NULL),
    TUP("orientation", xyzw, 0, 0, 0, "Quaternion (zero: identity)."), VEC("angularVelocity", NULL),
};
static const ArgandSceneField body_fields[] = {
    NEED_INT("id", 1, 65535, NULL), INT("surface", 0, ARGAND_SIM_MAX_SURFACES, NULL), NUM("radius", NULL), NUM("mass", NULL),
    NUM("fluidDensity", NULL), NUM("gravity", NULL), NUM("drag", NULL), VEC("position", NULL), VEC("velocity", NULL),
    COLOR("color", NULL), BOOL("hidden", NULL), OBJ("hull", hull_fields, NULL),
};
static const ArgandSceneField emitter_fields[] = {
    NEED_INT("id", 1, 65535, NULL), INT("seed", 0, 4294967295.0, NULL),
    CHOICE("shape", "box point sphere disc line ellipsoid", NULL), INT("count", 0, 1000000, NULL), INT("cycles", 0, 10000, NULL),
    NUM("rate", "Births a second, instead of count."), BOOL("jitter", NULL), INT("startUs", 0, CLOCK, NULL),
    INT("runningUs", 0, US, NULL), INT("gapUs", 0, US, NULL), INT("lifeMinUs", 0, US, NULL), INT("lifeMaxUs", 0, US, NULL),
    VEC("position", NULL), VEC("extent", NULL), VEC("velocity", NULL), VEC("spread", NULL), VEC("gravity", NULL), VEC("wind", NULL),
    VEC("windVariation", NULL), VEC("shapeWeights", NULL), NUM("drag", NULL), NUM("sizeMin", NULL), NUM("sizeMax", NULL),
    NUM("windScale", NULL), NUM("windPeriod", NULL), BOOL("flutter", "Flutter and lift."), BOOL("thermal", "Thermal lift and cooling."),
    NUM("flutterHz", NULL), NUM("flutterAmount", NULL), NUM("lift", NULL), NUM("heat", NULL), NUM("radius", NULL),
    BOOL("collision", NULL), BOOL("floor", NULL), BOOL("wets", NULL), BOOL("heats", NULL), BOOL("deposit", NULL),
    {.name = "colliders", .type = ARGAND_SCENE_INTEGER, .flags = B | ARGAND_SCENE_LIST, .minimum = 1, .maximum = ARGAND_SIM_MAX_SURFACES,
     .choices = NULL, .fallback = NULL, .help = "Surface ids; at most limits.maxColliders.", .fields = NULL, .field_count = 0,
     .min_items = 0, .max_items = 4294967295u, .property = 0},
    CHOICE("contact", "settle rest splash", NULL), INT("splashSteps", 0, 1000000, NULL),
    CHOICE("ending", "drain settle dissolve gust quench disperse", NULL), INT("tailUs", 0, US, NULL), INT("stopUs", 0, CLOCK, NULL),
    INT("sprayFlow", 0, 65535, NULL), NUM("sprayFraction", NULL), NUM("particleVolume", NULL), INT("sprayUs", 0, CLOCK, NULL),
    NUM("alpha", NULL), INT("birthFadeUs", 0, US, NULL), INT("deathFadeUs", 0, US, NULL), INT("trailUs", 0, US, NULL),
    COLOR("color", NULL), CHOICE("sampling", SAMPLINGS, NULL),
    CBK("painter", "simulation-emitter", "Provider of the emitter's paint and particle hooks."),
};
static const ArgandSceneField raster_fields[] = {
    INT("layers", 0, 64, NULL), INT("keptLayers", 0, 64, NULL), NUM("depthScale", NULL), INT("mergeDepth", 0, 1000000, NULL),
    CHOICE("sampling", SAMPLINGS, NULL),
};
static const ArgandSceneField size_fields[] = {INT("columns", 0, 100000, NULL), INT("rows", 0, 100000, NULL)};
static const ArgandSceneField limit_fields[] = {
    INT("maxTriangles", 0, 4294967295.0, "Zero: 4096, counting those a thickness adds."), INT("maxFlows", 0, 4294967295.0, "Zero: 8."),
    INT("maxSinks", 0, 4294967295.0, "Zero: 64."), INT("maxChanges", 0, 4294967295.0, "Changes to a thickness's section; zero: 64."),
    INT("maxColliders", 0, 4294967295.0, "Colliders to an emitter; zero: 64."), INT("maxParticles", 0, 4294967295.0, "The particle capacity; zero: 8192."),
    INT("maxWaves", 0, 4294967295.0, "Waves on a surface; zero: 32."), INT("maxDeposits", 0, 4294967295.0, "The deposit and tile capacities; zero: 4096 each."),
    INT("maxBodies", 0, 4294967295.0, "Zero: 64."), INT("maxRates", 0, 4294967295.0, "Rates of a flow; zero: 128."),
    INT("maxHullVertices", 0, 4294967295.0, "Vertices of a body's hull; zero: 128."),
    INT("maxHullTriangles", 0, 4294967295.0, "Triangles of a body's hull; zero: 252."),
};
static const ArgandSceneField view_fields[] = {
    COLOR("background", NULL), CHOICE("sampling", SAMPLINGS, NULL), CHOICE("meshSampling", SAMPLINGS, NULL),
    OBJ("camera", camera_fields, NULL), OBJ("floor", floor_fields, NULL),
    LST("triangles", triangle_fields, 0, 4294967295u, "At most limits.maxTriangles."), LST("surfaces", surface_fields, 0, ARGAND_SIM_MAX_SURFACES, NULL),
    LST("thickness", thickness_fields, 0, ARGAND_SIM_MAX_SURFACES, NULL), LST("flows", flow_fields, 0, 4294967295u, "At most limits.maxFlows."),
    LST("sinks", sink_fields, 0, 4294967295u, "At most limits.maxSinks."), LST("bodies", body_fields, 0, 4294967295u, "At most limits.maxBodies."),
    LST("emitters", emitter_fields, 0, ARGAND_SIM_MAX_EMITTERS, NULL),
    INT("stepsPerSecond", 0, 100000, "Zero: 120."), INT("particleCapacity", 0, 4294967295.0, "Zero: 2048; at most limits.maxParticles."),
    INT("depositCapacity", 0, 4294967295.0, "Zero: 512; at most limits.maxDeposits."),
    INT("tileCapacity", 0, 4294967295.0, "Zero: 256; at most limits.maxDeposits."),
    OBJ("limits", limit_fields, "The most of each list and capacity, zero for the stock value; past one is refused by name."),
    NUM("quantum", "Zero: 65536."), NUM("limit", NULL),
    CBK("math", "camera-math", "Degrees and square roots (stock: the C library)."),
    CBK("waveMath", "camera-math", "Waves, facet normals and sweeps."),
    CBK("random", "particle-random", "The spawn draw: double (*)(void *, uint64_t seed, uint64_t id, uint64_t salt)."),
    CBK("painters", "simulation-painters", "Provider of the scene's shade, body, floor, tile and post-particle painters."),
    OBJ("raster", raster_fields, NULL), OBJ("preferred", size_fields, NULL),
    {.name = "environment", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Backdrop layers drawn into the raster first, under the scene's camera (absent: a solid field of background).",
     .fields = scene_backdrop_layer_fields, .field_count = COUNT(scene_backdrop_layer_fields), .min_items = 0, .max_items = 64, .property = 0},
    CBK("resolve", "layer-resolve", "A cell rule replacing the raster's stock resolve: ArgandLayerResolve."),
};

typedef ArgandResult (*Provider)(void *instance, void *record);

static ArgandResult provide(ArgandSceneContext *c, ArgandSceneArg arg, void *record)
{
    if (!argand_scene_present(arg)) return ARGAND_RESULT_OK;
    const ArgandSceneCallback *cb;
    void *instance;
    ArgandResult r = argand_scene_context_instance(c, arg, &cb, &instance);
    if (r) return r;
    return ((Provider)cb->function)(instance, record) ? argand_scene_context_fail(c, arg.field->name, "Formula provider failed")
                                                        : ARGAND_RESULT_OK;
}

static void (*function_of(ArgandSceneContext *c, ArgandSceneArg arg, void **user))(void)
{
    const ArgandSceneCallback *cb;
    *user = NULL;
    if (!argand_scene_present(arg) || argand_scene_context_instance(c, arg, &cb, user)) return NULL;
    return cb->function;
}

static double num(ArgandSceneArg o, const char *name) { return argand_scene_number(argand_scene_member(o, name)); }
static int64_t integer(ArgandSceneArg o, const char *name) { return argand_scene_integer(argand_scene_member(o, name)); }
static bool flag(ArgandSceneArg o, const char *name) { return argand_scene_bool(argand_scene_member(o, name)); }
static size_t choice(ArgandSceneArg o, const char *name) { return argand_scene_choice(argand_scene_member(o, name)); }
static ArgandRgba color(ArgandSceneArg o, const char *name) { return argand_scene_color(argand_scene_member(o, name)); }
static ArgandVec3 vec(ArgandSceneArg o, const char *name)
{
    const ArgandSceneArg t = argand_scene_member(o, name);
    return (ArgandVec3){argand_scene_number(argand_scene_item(t, 0)), argand_scene_number(argand_scene_item(t, 1)), argand_scene_number(argand_scene_item(t, 2))};
}
static ArgandVec3 vec_item(ArgandSceneArg t)
{
    return (ArgandVec3){argand_scene_number(argand_scene_item(t, 0)), argand_scene_number(argand_scene_item(t, 1)), argand_scene_number(argand_scene_item(t, 2))};
}

static ArgandDepositRules rules_of(ArgandSceneArg o)
{
    return (ArgandDepositRules){.max_individual = (uint32_t)integer(o, "maxIndividual"), .max_tiles = (uint32_t)integer(o, "maxTiles"),
                                .overflow = (ArgandDepositOverflow)choice(o, "overflow"), .retention_us = (ArgandTimeUs)integer(o, "retentionUs"),
                                .fade_us = (ArgandTimeUs)integer(o, "fadeUs"), .normal_agreement = num(o, "normalAgreement"),
                                .tile_color = (ArgandDepositTileColor)choice(o, "tileColor")};
}

static ArgandResult keep(ArgandSceneContext *c, size_t count, size_t size, void **out)
{
    *out = NULL;
    return count ? argand_scene_context_keep(c, count * size, out) : ARGAND_RESULT_OK;
}

#define KEEP(ptr, count) do { ArgandResult k_ = keep(c, (count), sizeof *(ptr), (void **)&(ptr)); if (k_) return k_; } while (0)

static ArgandResult options_of(ArgandSceneContext *c, const ArgandSceneArgs *a, ArgandSimulationViewOptions *v)
{
    memset(v, 0, sizeof *v);
    ArgandSimulationOptions *o = &v->simulation;
    o->background = argand_scene_color(argand_scene_get(a, "background"));
    o->sampling = argand_scene_glyph_style(argand_scene_get(a, "sampling"));
    o->mesh_sampling = argand_scene_glyph_style(argand_scene_get(a, "meshSampling"));
    const ArgandSceneArg cam = argand_scene_get(a, "camera");
    o->camera = (ArgandSimCamera){.position = vec(cam, "position"), .yaw = num(cam, "yaw"), .pitch = num(cam, "pitch"),
                                  .roll = num(cam, "roll"), .fov = num(cam, "fov"), .span = num(cam, "span"),
                                  .orthographic = flag(cam, "orthographic"), .columns = (uint32_t)integer(cam, "columns"),
                                  .rows = (uint32_t)integer(cam, "rows"), .near_plane = num(cam, "near"), .far_plane = num(cam, "far")};
    const ArgandSceneArg f = argand_scene_get(a, "floor");
    o->floor = (ArgandSimFloor){.enabled = flag(f, "enabled"), .visible = flag(f, "visible"), .height = num(f, "height"),
                                .restitution = num(f, "restitution"), .friction = num(f, "friction"), .settle_speed = num(f, "settleSpeed"),
                                .reentrain_speed = num(f, "reentrainSpeed"), .cell_size = num(f, "cellSize"), .alpha = num(f, "alpha"),
                                .evaporation = num(f, "evaporation"), .wetness_gain = num(f, "wetnessGain"),
                                .deposits = rules_of(argand_scene_member(f, "deposits")), .sampling = argand_scene_glyph_style(argand_scene_member(f, "sampling")),
                                .line_color = color(f, "lineColor"), .matte_color = color(f, "matteColor")};
    const ArgandSceneArg tris = argand_scene_get(a, "triangles");
    ArgandSimTriangle *t;
    o->triangle_count = argand_scene_items(tris);
    KEEP(t, o->triangle_count);
    for (size_t i = 0; i < o->triangle_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(tris, i);
        t[i] = (ArgandSimTriangle){.vertices = {vec(x, "a"), vec(x, "b"), vec(x, "c")}, .color = color(x, "color"), .alpha = num(x, "alpha"),
                                   .surface = (uint32_t)integer(x, "surface")};
    }
    o->triangles = t;
    const ArgandSceneArg qs = argand_scene_get(a, "surfaces");
    ArgandSimSurface *q;
    o->surface_count = argand_scene_items(qs);
    KEEP(q, o->surface_count);
    for (size_t i = 0; i < o->surface_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(qs, i), resp = argand_scene_member(x, "response"), fo = argand_scene_member(x, "foamOptions");
        const ArgandSceneArg wo = argand_scene_member(x, "waterOptions"), waves = argand_scene_member(x, "waves"), cur = argand_scene_member(x, "current");
        ArgandAngularWave *w;
        const size_t n = argand_scene_items(waves);
        KEEP(w, n);
        for (size_t k = 0; k < n; ++k) {
            const ArgandSceneArg y = argand_scene_item(waves, k);
            w[k] = (ArgandAngularWave){.amplitude = argand_scene_number(argand_scene_item(y, 0)), .kx = argand_scene_number(argand_scene_item(y, 1)),
                                       .kz = argand_scene_number(argand_scene_item(y, 2)), .omega = argand_scene_number(argand_scene_item(y, 3)),
                                       .phase = argand_scene_number(argand_scene_item(y, 4))};
        }
        q[i] = (ArgandSimSurface){.id = (uint32_t)integer(x, "id"), .hidden = flag(x, "hidden"), .passive = flag(x, "passive"),
            .response = {.wetness_gain = num(resp, "wetnessGain"), .evaporation = num(resp, "evaporation"),
                         .thermal_evaporation = num(resp, "thermalEvaporation"), .heat_gain = num(resp, "heatGain"), .cooling = num(resp, "cooling")},
            .darkening = num(x, "darkening"), .heat_strength = num(x, "heatStrength"), .heat_color = color(x, "heatColor"),
            .restitution = num(x, "restitution"), .friction = num(x, "friction"), .settle_speed = num(x, "settleSpeed"),
            .reentrain_speed = num(x, "reentrainSpeed"), .deposits = rules_of(argand_scene_member(x, "deposits")), .waves = w, .wave_count = n,
            .foam = flag(x, "foam"), .foam_options = {.source_rate = num(fo, "sourceRate"), .curvature_threshold = num(fo, "curvatureThreshold"),
                                                      .decay = num(fo, "decay"), .impact_gain = num(fo, "impactGain")},
            .foam_color = color(x, "foamColor"), .current = {argand_scene_number(argand_scene_item(cur, 0)), argand_scene_number(argand_scene_item(cur, 1))},
            .water = flag(x, "water"), .water_options = {.capacity = num(wo, "capacity"), .evaporation_us = (ArgandTimeUs)integer(wo, "evaporationUs"),
                                                         .method = (ArgandFlowMethod)choice(wo, "method")},
            .flow = (uint32_t)integer(x, "flow"), .flow_stage = (uint32_t)integer(x, "flowStage"), .reference_flux = num(x, "referenceFlux")};
    }
    o->surfaces = q;
    const ArgandSceneArg vs = argand_scene_get(a, "thickness");
    ArgandSimThickness *th;
    o->thickness_count = argand_scene_items(vs);
    KEEP(th, o->thickness_count);
    for (size_t i = 0; i < o->thickness_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(vs, i), ch = argand_scene_member(x, "changes");
        ArgandSimSectionChange *k;
        const size_t n = argand_scene_items(ch);
        KEEP(k, n);
        for (size_t j = 0; j < n; ++j) {
            const ArgandSceneArg y = argand_scene_item(ch, j);
            k[j] = (ArgandSimSectionChange){.at_us = (ArgandTimeUs)integer(y, "atUs"), .width = num(y, "width"), .speed = num(y, "speed")};
        }
        th[i] = (ArgandSimThickness){.surface = (uint32_t)integer(x, "surface"),
                                     .section = {.width = num(x, "width"), .speed = num(x, "speed"), .maximum_depth = num(x, "maximumDepth"),
                                                 .arithmetic = (ArgandFlowSectionArithmetic)choice(x, "arithmetic")},
                                     .direction = vec(x, "direction"), .changes = k, .change_count = n};
    }
    o->thickness = th;
    const ArgandSceneArg fs = argand_scene_get(a, "flows");
    ArgandSimFlow *fl;
    o->flow_count = argand_scene_items(fs);
    KEEP(fl, o->flow_count);
    for (size_t i = 0; i < o->flow_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(fs, i), st = argand_scene_member(x, "stages"), rt = argand_scene_member(x, "rates");
        ArgandFlowStage *stages;
        ArgandSimRate *rates;
        const size_t ns = argand_scene_items(st), nr = argand_scene_items(rt);
        KEEP(stages, ns);
        KEEP(rates, nr);
        for (size_t j = 0; j < ns; ++j) {
            const ArgandSceneArg y = argand_scene_item(st, j);
            stages[j] = (ArgandFlowStage){.transit_us = (ArgandTimeUs)integer(y, "transitUs"), .residence_us = (ArgandTimeUs)integer(y, "residenceUs")};
        }
        for (size_t j = 0; j < nr; ++j) {
            const ArgandSceneArg y = argand_scene_item(rt, j);
            rates[j] = (ArgandSimRate){.at_us = (ArgandTimeUs)integer(y, "atUs"), .rate = num(y, "rate")};
        }
        fl[i] = (ArgandSimFlow){.id = (uint32_t)integer(x, "id"), .stages = stages, .stage_count = ns, .rates = rates, .rate_count = nr,
                                .method = (ArgandFlowMethod)choice(x, "method"), .series_terms = (uint32_t)integer(x, "seriesTerms"),
                                .scaling_norm = num(x, "scalingNorm")};
    }
    o->flows = fl;
    const ArgandSceneArg ks = argand_scene_get(a, "sinks");
    ArgandSimSink *sk;
    o->sink_count = argand_scene_items(ks);
    KEEP(sk, o->sink_count);
    for (size_t i = 0; i < o->sink_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(ks, i);
        sk[i] = (ArgandSimSink){.surface = (uint32_t)integer(x, "surface"), .flow = (uint32_t)integer(x, "flow"), .fraction = num(x, "fraction"),
                                .capacity = num(x, "capacity"), .evaporation_us = (ArgandTimeUs)integer(x, "evaporationUs"),
                                .created_us = (ArgandTimeUs)integer(x, "createdUs")};
    }
    o->sinks = sk;
    const ArgandSceneArg bs = argand_scene_get(a, "bodies");
    ArgandSimBody *bd;
    o->body_count = argand_scene_items(bs);
    KEEP(bd, o->body_count);
    for (size_t i = 0; i < o->body_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(bs, i), h = argand_scene_member(x, "hull");
        bd[i] = (ArgandSimBody){.id = (uint32_t)integer(x, "id"), .surface = (uint32_t)integer(x, "surface"),
                                .sphere = {.radius = num(x, "radius"), .mass = num(x, "mass"), .fluid_density = num(x, "fluidDensity"),
                                           .gravity = num(x, "gravity"), .drag = num(x, "drag")},
                                .position = vec(x, "position"), .velocity = vec(x, "velocity"), .color = color(x, "color"),
                                .hidden = flag(x, "hidden")};
        if (!argand_scene_present(h)) continue;
        const ArgandSceneArg hv = argand_scene_member(h, "vertices"), ht = argand_scene_member(h, "triangles"), ho = argand_scene_member(h, "orientation");
        ArgandSimHull *hull;
        ArgandVec3 *vertices;
        ArgandHullTriangle *faces;
        const size_t nv = argand_scene_items(hv), nt = argand_scene_items(ht);
        KEEP(hull, 1);
        KEEP(vertices, nv);
        KEEP(faces, nt);
        for (size_t j = 0; j < nv; ++j) vertices[j] = vec_item(argand_scene_item(hv, j));
        for (size_t j = 0; j < nt; ++j) {
            const ArgandSceneArg y = argand_scene_item(ht, j);
            faces[j] = (ArgandHullTriangle){{(uint32_t)argand_scene_integer(argand_scene_item(y, 0)), (uint32_t)argand_scene_integer(argand_scene_item(y, 1)),
                                             (uint32_t)argand_scene_integer(argand_scene_item(y, 2))}};
        }
        *hull = (ArgandSimHull){.vertices = vertices, .vertex_count = nv, .triangles = faces, .triangle_count = nt,
                                .inertia = vec(h, "inertia"), .center_of_mass = vec(h, "centerOfMass"),
                                .orientation = {argand_scene_number(argand_scene_item(ho, 0)), argand_scene_number(argand_scene_item(ho, 1)),
                                                argand_scene_number(argand_scene_item(ho, 2)), argand_scene_number(argand_scene_item(ho, 3))},
                                .angular_velocity = vec(h, "angularVelocity")};
        bd[i].hull = hull;
    }
    o->bodies = bd;
    const ArgandSceneArg es = argand_scene_get(a, "emitters");
    ArgandSimEmitter *em;
    o->emitter_count = argand_scene_items(es);
    KEEP(em, o->emitter_count);
    for (size_t i = 0; i < o->emitter_count; ++i) {
        const ArgandSceneArg x = argand_scene_item(es, i), cs = argand_scene_member(x, "colliders");
        uint32_t *colliders;
        const size_t nc = argand_scene_items(cs);
        KEEP(colliders, nc);
        for (size_t j = 0; j < nc; ++j) colliders[j] = (uint32_t)argand_scene_integer(argand_scene_item(cs, j));
        ArgandSimEmitter *e = &em[i];
        *e = (ArgandSimEmitter){.id = (uint32_t)integer(x, "id"), .seed = (uint32_t)integer(x, "seed"), .shape = (ArgandSimShape)choice(x, "shape"),
            .count = (uint32_t)integer(x, "count"), .cycles = (uint32_t)integer(x, "cycles"), .rate = num(x, "rate"), .jitter = flag(x, "jitter"),
            .start_us = (ArgandTimeUs)integer(x, "startUs"), .running_us = (ArgandTimeUs)integer(x, "runningUs"), .gap_us = (ArgandTimeUs)integer(x, "gapUs"),
            .life_min_us = (ArgandTimeUs)integer(x, "lifeMinUs"), .life_max_us = (ArgandTimeUs)integer(x, "lifeMaxUs"),
            .position = vec(x, "position"), .extent = vec(x, "extent"), .velocity = vec(x, "velocity"), .spread = vec(x, "spread"),
            .gravity = vec(x, "gravity"), .wind = vec(x, "wind"), .wind_variation = vec(x, "windVariation"),
            .shape_weights = vec(x, "shapeWeights"), .drag = num(x, "drag"), .size_min = num(x, "sizeMin"), .size_max = num(x, "sizeMax"),
            .wind_scale = num(x, "windScale"), .wind_period = num(x, "windPeriod"),
            .motion = (flag(x, "flutter") ? ARGAND_SIM_FLUTTER : 0u) | (flag(x, "thermal") ? ARGAND_SIM_THERMAL : 0u),
            .flutter_hz = num(x, "flutterHz"), .flutter = num(x, "flutterAmount"), .lift = num(x, "lift"), .heat = num(x, "heat"),
            .radius = num(x, "radius"), .collision = flag(x, "collision"), .floor = flag(x, "floor"), .wets = flag(x, "wets"),
            .heats = flag(x, "heats"), .deposit = flag(x, "deposit"), .colliders = colliders, .collider_count = nc,
            .contact = (ArgandSimContact)choice(x, "contact"), .splash_steps = (uint32_t)integer(x, "splashSteps"),
            .ending = (ArgandSimEnding)choice(x, "ending"), .tail_us = (ArgandTimeUs)integer(x, "tailUs"), .stop_us = (ArgandTimeUs)integer(x, "stopUs"),
            .spray_flow = (uint32_t)integer(x, "sprayFlow"), .spray_fraction = num(x, "sprayFraction"),
            .particle_volume = num(x, "particleVolume"), .spray_us = (ArgandTimeUs)integer(x, "sprayUs"), .alpha = num(x, "alpha"),
            .birth_fade_us = (ArgandTimeUs)integer(x, "birthFadeUs"), .death_fade_us = (ArgandTimeUs)integer(x, "deathFadeUs"),
            .trail_us = (ArgandTimeUs)integer(x, "trailUs"), .color = color(x, "color"), .sampling = argand_scene_glyph_style(argand_scene_member(x, "sampling"))};
        const ArgandResult r = provide(c, argand_scene_member(x, "painter"), e);
        if (r) return r;
    }
    o->emitters = em;
    o->steps_per_second = (uint32_t)argand_scene_integer(argand_scene_get(a, "stepsPerSecond"));
    o->particle_capacity = (uint32_t)argand_scene_integer(argand_scene_get(a, "particleCapacity"));
    o->deposit_capacity = (uint32_t)argand_scene_integer(argand_scene_get(a, "depositCapacity"));
    o->tile_capacity = (uint32_t)argand_scene_integer(argand_scene_get(a, "tileCapacity"));
    const ArgandSceneArg lo = argand_scene_get(a, "limits");
    o->limits = (ArgandSimLimits){.max_triangles = (uint32_t)integer(lo, "maxTriangles"), .max_flows = (uint32_t)integer(lo, "maxFlows"),
                                  .max_sinks = (uint32_t)integer(lo, "maxSinks"), .max_changes = (uint32_t)integer(lo, "maxChanges"),
                                  .max_colliders = (uint32_t)integer(lo, "maxColliders"), .max_particles = (uint32_t)integer(lo, "maxParticles"),
                                  .max_waves = (uint32_t)integer(lo, "maxWaves"), .max_deposits = (uint32_t)integer(lo, "maxDeposits"),
                                  .max_bodies = (uint32_t)integer(lo, "maxBodies"), .max_rates = (uint32_t)integer(lo, "maxRates"),
                                  .max_hull_vertices = (uint32_t)integer(lo, "maxHullVertices"),
                                  .max_hull_triangles = (uint32_t)integer(lo, "maxHullTriangles")};
    o->quantum = argand_scene_number(argand_scene_get(a, "quantum"));
    o->limit = argand_scene_number(argand_scene_get(a, "limit"));
    ArgandResult r = provide(c, argand_scene_get(a, "math"), &o->math);
    if (!r) r = provide(c, argand_scene_get(a, "waveMath"), &o->wave_math);
    if (!r) r = provide(c, argand_scene_get(a, "painters"), &o->painters);
    if (r) return r;
    o->random.unit = (double (*)(void *, uint64_t, uint64_t, uint64_t))function_of(c, argand_scene_get(a, "random"), &o->random.context);
    const ArgandSceneArg ro = argand_scene_get(a, "raster"), pr = argand_scene_get(a, "preferred");
    v->raster = (ArgandLayerRasterOptions){.layers = (uint32_t)integer(ro, "layers"), .kept_layers = (uint32_t)integer(ro, "keptLayers"),
                                           .depth_scale = num(ro, "depthScale"), .merge_depth = (uint32_t)integer(ro, "mergeDepth"),
                                           .sampling = argand_scene_glyph_style(argand_scene_member(ro, "sampling"))};
    v->preferred = (ArgandCellSize){(uint32_t)integer(pr, "columns"), (uint32_t)integer(pr, "rows")};
    ArgandBackdropLayer *layers = NULL;
    r = scene_backdrop_layers(c, argand_scene_get(a, "environment"), &layers, &o->environment_count);
    if (r) return r;
    o->environment = layers;
    v->resolve = (ArgandLayerResolve)function_of(c, argand_scene_get(a, "resolve"), &v->resolve_user);
    return ARGAND_RESULT_OK;
}

/* Why the simulation would refuse these lists, said at the row and member:
 * the ids each row needs, the ids rows name in other lists, and the ranges
 * a sink and an emitter keep. The simulation checks the same and more; this
 * names the mistakes a person editing rows makes. */
static ArgandResult row_fail(ArgandSceneContext *c, const char *list, size_t index, const char *member, const char *message)
{
    char at[96];
    snprintf(at, sizeof at, "%s[%zu].%s", list, index, member);
    return argand_scene_context_fail(c, at, message);
}

/* A list or capacity past its limit, said by name: "5000 triangles: at most 4096 (limits.maxTriangles)". */
static ArgandResult past(ArgandSceneContext *c, const char *at, size_t count, const char *what, uint32_t set, uint32_t stock, const char *name)
{
    char message[160];
    snprintf(message, sizeof message, "%zu %s: at most %u (limits.%s)", count, what, set ? set : stock, name);
    return argand_scene_context_fail(c, at, message);
}

static ArgandResult explain(ArgandSceneContext *c, const ArgandSimulationOptions *o)
{
    const ArgandSimLimits *l = &o->limits;
    const uint32_t deposits = l->max_deposits ? l->max_deposits : ARGAND_DEPOSIT_MAX;
    if (o->triangle_count > (l->max_triangles ? l->max_triangles : ARGAND_SIM_MAX_TRIANGLES))
        return past(c, "triangles", o->triangle_count, "triangles", l->max_triangles, ARGAND_SIM_MAX_TRIANGLES, "maxTriangles");
    if (o->flow_count > (l->max_flows ? l->max_flows : ARGAND_SIM_MAX_FLOWS))
        return past(c, "flows", o->flow_count, "flows", l->max_flows, ARGAND_SIM_MAX_FLOWS, "maxFlows");
    if (o->sink_count > (l->max_sinks ? l->max_sinks : ARGAND_SIM_MAX_SINKS))
        return past(c, "sinks", o->sink_count, "sinks", l->max_sinks, ARGAND_SIM_MAX_SINKS, "maxSinks");
    if (o->particle_capacity > (l->max_particles ? l->max_particles : ARGAND_SIM_MAX_PARTICLES))
        return past(c, "particleCapacity", o->particle_capacity, "particles", l->max_particles, ARGAND_SIM_MAX_PARTICLES, "maxParticles");
    if (o->deposit_capacity > deposits) return past(c, "depositCapacity", o->deposit_capacity, "deposits", l->max_deposits, ARGAND_DEPOSIT_MAX, "maxDeposits");
    if (o->tile_capacity > deposits) return past(c, "tileCapacity", o->tile_capacity, "tiles", l->max_deposits, ARGAND_DEPOSIT_MAX, "maxDeposits");
    if (o->body_count > (l->max_bodies ? l->max_bodies : ARGAND_SIM_MAX_BODIES))
        return past(c, "bodies", o->body_count, "bodies", l->max_bodies, ARGAND_SIM_MAX_BODIES, "maxBodies");
    char at[96];
    for (size_t i = 0; i < o->body_count; ++i) {
        const ArgandSimHull *h = o->bodies[i].hull;
        if (h && h->vertex_count > (l->max_hull_vertices ? l->max_hull_vertices : ARGAND_HULL_MAX_VERTICES)) {
            snprintf(at, sizeof at, "bodies[%zu].hull.vertices", i);
            return past(c, at, h->vertex_count, "vertices", l->max_hull_vertices, ARGAND_HULL_MAX_VERTICES, "maxHullVertices");
        }
        if (h && h->triangle_count > (l->max_hull_triangles ? l->max_hull_triangles : ARGAND_HULL_MAX_TRIANGLES)) {
            snprintf(at, sizeof at, "bodies[%zu].hull.triangles", i);
            return past(c, at, h->triangle_count, "triangles", l->max_hull_triangles, ARGAND_HULL_MAX_TRIANGLES, "maxHullTriangles");
        }
    }
    for (size_t i = 0; i < o->flow_count; ++i)
        if (o->flows[i].rate_count > (l->max_rates ? l->max_rates : ARGAND_SIM_MAX_RATES)) {
            snprintf(at, sizeof at, "flows[%zu].rates", i);
            return past(c, at, o->flows[i].rate_count, "rates", l->max_rates, ARGAND_SIM_MAX_RATES, "maxRates");
        }
    for (size_t i = 0; i < o->surface_count; ++i)
        if (o->surfaces[i].wave_count > (l->max_waves ? l->max_waves : ARGAND_WATER_MAX_WAVES)) {
            snprintf(at, sizeof at, "surfaces[%zu].waves", i);
            return past(c, at, o->surfaces[i].wave_count, "waves", l->max_waves, ARGAND_WATER_MAX_WAVES, "maxWaves");
        }
    for (size_t i = 0; i < o->thickness_count; ++i)
        if (o->thickness[i].change_count > (l->max_changes ? l->max_changes : ARGAND_SIM_MAX_CHANGES)) {
            snprintf(at, sizeof at, "thickness[%zu].changes", i);
            return past(c, at, o->thickness[i].change_count, "changes", l->max_changes, ARGAND_SIM_MAX_CHANGES, "maxChanges");
        }
    for (size_t i = 0; i < o->emitter_count; ++i)
        if (o->emitters[i].collider_count > (l->max_colliders ? l->max_colliders : ARGAND_SIM_MAX_COLLIDERS)) {
            snprintf(at, sizeof at, "emitters[%zu].colliders", i);
            return past(c, at, o->emitters[i].collider_count, "colliders", l->max_colliders, ARGAND_SIM_MAX_COLLIDERS, "maxColliders");
        }
    for (size_t i = 0; i < o->surface_count; ++i) {
        const ArgandSimSurface *q = &o->surfaces[i];
        for (size_t j = 0; j < i; ++j) if (o->surfaces[j].id == q->id) return row_fail(c, "surfaces", i, "id", "Another surface has this id");
        if (!q->flow) continue;
        size_t k = 0;
        while (k < o->flow_count && o->flows[k].id != q->flow) ++k;
        if (k == o->flow_count) return row_fail(c, "surfaces", i, "flow", "No flow has this id");
        if (q->flow_stage >= o->flows[k].stage_count) return row_fail(c, "surfaces", i, "flowStage", "The flow has no such stage");
        if (!(q->reference_flux > 0)) return row_fail(c, "surfaces", i, "referenceFlux", "A surface with a flow needs a flux above zero");
    }
    for (size_t i = 0; i < o->flow_count; ++i) {
        const ArgandSimFlow *f = &o->flows[i];
        for (size_t j = 0; j < i; ++j) if (o->flows[j].id == f->id) return row_fail(c, "flows", i, "id", "Another flow has this id");
        for (size_t k = 1; k < f->rate_count; ++k)
            if (f->rates[k].at_us <= f->rates[k - 1].at_us) return row_fail(c, "flows", i, "rates", "Each rate starts later than the one before");
    }
    for (size_t i = 0; i < o->thickness_count; ++i) {
        const ArgandSimThickness *v = &o->thickness[i];
        size_t k = 0;
        while (k < o->surface_count && o->surfaces[k].id != v->surface) ++k;
        if (k == o->surface_count) return row_fail(c, "thickness", i, "surface", "No surface has this id");
        if (!o->surfaces[k].flow) return row_fail(c, "thickness", i, "surface", "The surface has no flow to give it depth");
        for (size_t j = 0; j < i; ++j) if (o->thickness[j].surface == v->surface) return row_fail(c, "thickness", i, "surface", "Another row is on this surface");
    }
    for (size_t i = 0; i < o->sink_count; ++i) {
        const ArgandSimSink *k = &o->sinks[i];
        bool surface = false, flow = false;
        for (size_t j = 0; j < o->surface_count; ++j) surface |= o->surfaces[j].id == k->surface;
        for (size_t j = 0; j < o->flow_count; ++j) flow |= o->flows[j].id == k->flow;
        if (!surface) return row_fail(c, "sinks", i, "surface", "No surface has this id");
        if (!flow) return row_fail(c, "sinks", i, "flow", "No flow has this id");
        if (!(k->fraction > 0 && k->fraction <= 1)) return row_fail(c, "sinks", i, "fraction", "Above 0 and at most 1 required");
        if (!(k->capacity > 0)) return row_fail(c, "sinks", i, "capacity", "Above zero required");
        for (size_t j = 0; j < i; ++j) if (o->sinks[j].surface == k->surface) return row_fail(c, "sinks", i, "surface", "Another sink is on this surface");
    }
    for (size_t i = 0; i < o->body_count; ++i) {
        for (size_t j = 0; j < i; ++j) if (o->bodies[j].id == o->bodies[i].id) return row_fail(c, "bodies", i, "id", "Another body has this id");
        const ArgandSimHull *h = o->bodies[i].hull;
        if (!h) continue;
        if (!h->vertex_count) return row_fail(c, "bodies", i, "hull.vertices", "A hull needs its corners: at least four");
        if (!h->triangle_count) return row_fail(c, "bodies", i, "hull.triangles", "A hull needs its faces: at least four");
        if (!(h->inertia.x > 0) || !(h->inertia.y > 0) || !(h->inertia.z > 0))
            return row_fail(c, "bodies", i, "hull.inertia", "Above zero on every axis required");
    }
    for (size_t i = 0; i < o->emitter_count; ++i) {
        const ArgandSimEmitter *e = &o->emitters[i];
        for (size_t j = 0; j < i; ++j) if (o->emitters[j].id == e->id) return row_fail(c, "emitters", i, "id", "Another emitter has this id");
        if (e->rate > 0 && e->count) return row_fail(c, "emitters", i, "rate", "An emitter takes a rate or a count, not both");
        if (e->life_max_us < e->life_min_us) return row_fail(c, "emitters", i, "lifeMaxUs", "At least lifeMinUs required");
        if (e->size_max < e->size_min) return row_fail(c, "emitters", i, "sizeMax", "At least sizeMin required");
        if (e->spray_flow) {
            bool flow = false;
            for (size_t j = 0; j < o->flow_count; ++j) flow |= o->flows[j].id == e->spray_flow;
            if (!flow) return row_fail(c, "emitters", i, "sprayFlow", "No flow has this id");
            if (!(e->particle_volume > 0)) return row_fail(c, "emitters", i, "particleVolume", "A spray needs a droplet volume above zero");
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult op_view(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandSimulationViewOptions o;
    ArgandResult r = options_of(c, a, &o);
    if (!r) r = explain(c, &o.simulation);
    if (r) return r;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_simulation_view_set_at(argand_scene_context_tree(c), node, &o, argand_scene_context_authored_time(c));
    ArgandNodeId out;
    r = argand_simulation_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), argand_scene_context_mount(c), &o, &out);
    return r ? r : argand_scene_context_bind(c, out);
}

/* ---- Running state in snapshots: the capture as base64 ---------------- */

static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static ArgandResult save_view(ArgandSceneContext *c, ArgandJsonWriter *out, void *user)
{
    (void)user;
    ArgandSimulation *sim;
    ArgandResult r = argand_simulation_view_get(argand_scene_context_tree(c), argand_scene_context_node(c), &sim);
    size_t size = 0;
    if (!r) r = argand_simulation_capture(sim, NULL, 0, &size);
    if (r) return r;
    unsigned char *bytes = malloc(size);
    char *text = malloc((size + 2) / 3 * 4 + 1);
    if (!bytes || !text) { free(bytes); free(text); return ARGAND_RESULT_ALLOCATION_FAILED; }
    r = argand_simulation_capture(sim, bytes, size, &size);
    size_t n = 0;
    for (size_t i = 0; !r && i < size; i += 3) {
        const uint32_t v = (uint32_t)bytes[i] << 16 | (i + 1 < size ? (uint32_t)bytes[i + 1] << 8 : 0) | (i + 2 < size ? bytes[i + 2] : 0);
        text[n++] = alphabet[v >> 18 & 63];
        text[n++] = alphabet[v >> 12 & 63];
        text[n++] = i + 1 < size ? alphabet[v >> 6 & 63] : '=';
        text[n++] = i + 2 < size ? alphabet[v & 63] : '=';
    }
    if (!r) r = argand_json_write_string(out, (ArgandByteView){text, n});
    free(bytes);
    free(text);
    return r;
}

static ArgandResult load_view(ArgandSceneContext *c, const ArgandJson *json, uint32_t token, void *user)
{
    (void)user;
    ArgandSimulation *sim;
    ArgandResult r = argand_simulation_view_get(argand_scene_context_tree(c), argand_scene_context_node(c), &sim);
    const ArgandJsonToken *t = argand_json_token(json, token);
    if (r) return r;
    if (!t || t->type != ARGAND_JSON_STRING) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView span = argand_json_span(json, token);
    if (span.count < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView text = {span.data + 1, span.count - 2};
    size_t size = 0;
    r = argand_base64_decode(text, NULL, 0, &size);
    if (r) return r;
    unsigned char *bytes = malloc(size ? size : 1);
    if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    r = argand_base64_decode(text, bytes, size, &size);
    if (!r) r = argand_simulation_restore(sim, bytes, size);
    free(bytes);
    return r;
}

ArgandResult argand_scene_register_simulation(ArgandScene *scene)
{
    const ArgandSceneOp op = {.name = "simulation-view", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = view_fields, .field_count = COUNT(view_fields),
                              .help = "A surface simulation scene: mesh and surfaces, flows, volumes, sinks, floating bodies, weather "
                                  "emitters, the floor and a camera, stepped on the scene clock and drawn in a layer raster.",
                          .apply = op_view, .realizes = "argand_simulation_view_mount argand_simulation_view_set argand_simulation_view_set_at",
                          .save = save_view, .load = load_view};
    return argand_scene_register(scene, &op);
}
