/* The catalog simulation ops on the simulation view (<argand/simulation_view.h>).
 *
 * A catalog scene keeps one simulation: a mesh of up to 256 triangles over
 * 16 named surfaces, their waves, foam and water,
 * flows with stages and a rate history, sinks, sprays and volumes
 * (flow.c, flow_thickness.c), floating bodies, and every weather emitter
 * colliding with them. Its commands are imperative: each changes that state
 * at the scene time it runs. Here every simulation command is kept, with
 * its scene time, in one log record (old.simulation); the log replays into
 * a model of the simulation state with the catalog validation, and the model, the
 * emitter, floor, camera and environment records become one
 * "simulation-view" element (shell.simulation), redefined from the time of
 * each command. While that element exists it is the world: it draws the
 * environment, floor, mesh, bodies and particles into one raster under the
 * shell's content and chrome, and emitter and floor commands drive it.
 *
 * Compiled inside the float family (glue/float.c): the ribbon square root
 * comes from the surface-flow-float example, and the element names the
 * float stream's callbacks. Material slots come from the catalog's assets. */
#include "vocabulary.h"

#include <argand/layout.h>
#include <argand/spatial_ribbon.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SURFACES = 16, MESH = 256, FLOWS = 8, BODIES = 64, EMITTERS = 16, RATES = 128, CHANGES = 64, WAVES = 32 };

typedef struct Tri { ArgandVec3 v[3]; uint32_t color; double alpha; int surface; } Tri;

typedef struct Surf {
    bool used, collide, visible;
    double restitution, friction, settle, reentrain;
    double max_individual, max_tiles, retention_us, fade_us;
    int overflow;
    double wet_gain, evaporation, heat_gain, cooling, thermal_evaporation, darkening, heat_tint;
    uint32_t heat_color;
    int wave_count;
    double waves[WAVES][5];
    bool foam, foam_enabled;
    double source_rate, threshold, decay, impact_gain, current[2];
    uint32_t foam_color;
    bool water;
    double water_capacity, water_evaporation_us;
    uint32_t flow;
    int stage;
    double reference;
    bool sink;
    uint32_t sink_flow;
    double sink_fraction, sink_capacity, sink_evaporation_us, sink_us;
    bool thick;
    int faces;                     /* The volume's tops and walls, after the mesh. */
    double width, speed, max_depth;
    ArgandVec3 direction;
    int change_count;
    double changes[CHANGES][3];
} Surf;

typedef struct Flow {
    bool used;
    uint32_t id;
    int count, epochs;
    char names[8][32];
    double delay[8], tail[8], at[RATES], rate[RATES];
} Flow;

typedef struct Body {
    bool used, visible;
    uint32_t id, surface, color;
    double mass, radius, density, gravity, drag;
    ArgandVec3 position, velocity;
} Body;

typedef struct Spray { bool used; uint32_t emitter, flow; double fraction, volume, at; } Spray;

typedef struct Model {
    Surf surfaces[SURFACES];
    Tri mesh[MESH];
    int mesh_count, mesh_sampling;
    Flow flows[FLOWS];
    Body bodies[BODIES];
    Spray sprays[EMITTERS];
    const char *error;
} Model;

/* ---- reading catalog JSON ---- */

static const ArgandJsonToken *tok(const ArgandJson *j, uint32_t t) { return t == ARGAND_JSON_NONE ? NULL : argand_json_token(j, t); }
static uint32_t at_key(const ArgandJson *j, uint32_t o, const char *k) { return o == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, o, k); }
static bool has(const ArgandJson *j, uint32_t o, const char *k) { return at_key(j, o, k) != ARGAND_JSON_NONE; }

/* A scalar field: absent keeps *out; present must be a number in range. */
static bool scalar(const ArgandJson *j, uint32_t o, const char *k, double *out, double lo, double hi)
{
    const ArgandJsonToken *t = tok(j, at_key(j, o, k));
    if (!t) return true;
    if (t->type != ARGAND_JSON_NUMBER || !(t->number >= lo && t->number <= hi)) return false;
    *out = t->number;
    return true;
}

static bool integer(const ArgandJson *j, uint32_t o, const char *k, double *out, double lo, double hi)
{
    const ArgandJsonToken *t = tok(j, at_key(j, o, k));
    if (!t) return true;
    if (t->type != ARGAND_JSON_NUMBER || !(t->number >= lo && t->number <= hi) || t->number != floor(t->number)) return false;
    *out = t->number;
    return true;
}

static bool boolean(const ArgandJson *j, uint32_t o, const char *k, bool *out)
{
    const ArgandJsonToken *t = tok(j, at_key(j, o, k));
    if (!t) return true;
    if (t->type != ARGAND_JSON_TRUE && t->type != ARGAND_JSON_FALSE) return false;
    *out = t->type == ARGAND_JSON_TRUE;
    return true;
}

/* A duration field: milliseconds to whole microseconds, at most max_us. */
static bool duration(const ArgandJson *j, uint32_t o, const char *k, double *out_us, double max_us)
{
    const ArgandJsonToken *t = tok(j, at_key(j, o, k));
    if (!t) return true;
    const double us = t && t->type == ARGAND_JSON_NUMBER ? t->number * 1000 : -1;
    if (!(us >= 0 && us <= max_us) || us != floor(us)) return false;
    *out_us = us;
    return true;
}

/* A whole number of microseconds, absent is zero (flow.c integerField). */
static bool micros(const ArgandJson *j, uint32_t o, const char *k, double *out)
{
    const ArgandJsonToken *t = tok(j, at_key(j, o, k));
    *out = 0;
    if (!t) return true;
    if (t->type != ARGAND_JSON_NUMBER || !(t->number >= 0 && t->number <= 86400000000.0) || t->number != floor(t->number)) return false;
    *out = t->number;
    return true;
}

static bool number_at(const ArgandJson *j, uint32_t t, double *out)
{
    const ArgandJsonToken *x = tok(j, t);
    if (!x || x->type != ARGAND_JSON_NUMBER) return false;
    *out = x->number;
    return true;
}

static bool vector_of(const ArgandJson *j, uint32_t t, ArgandVec3 *out, double lo, double hi)
{
    const ArgandJsonToken *a = tok(j, t);
    if (!a || a->type != ARGAND_JSON_ARRAY || a->count != 3) return false;
    double v[3];
    uint32_t item = argand_json_first(j, t);
    for (int k = 0; k < 3; k++, item = argand_json_after(j, t, item))
        if (!number_at(j, item, &v[k]) || !(v[k] >= lo && v[k] <= hi)) return false;
    *out = (ArgandVec3){v[0], v[1], v[2]};
    return true;
}

static bool vector(const ArgandJson *j, uint32_t o, const char *k, ArgandVec3 *out, double lo, double hi)
{
    const uint32_t t = at_key(j, o, k);
    return t == ARGAND_JSON_NONE || vector_of(j, t, out, lo, hi);
}

static bool text_of(const ArgandJson *j, uint32_t t, char *out, size_t size)
{
    const ArgandJsonToken *x = tok(j, t);
    return x && x->type == ARGAND_JSON_STRING && argand_json_string(j, t, out, size, NULL) == ARGAND_RESULT_OK;
}

static int sampling_choice(const ArgandJson *j, uint32_t t)
{
    static const char *const names[] = {"cell", "half", "braille", "hybrid"};
    for (int k = 0; k < 4; k++)
        if (argand_json_string_equal(j, t, names[k])) return k;
    return -1;
}

/* Only the listed members. */
static bool allowed(const ArgandJson *j, uint32_t o, const char *list)
{
    if (!tok(j, o) || tok(j, o)->type != ARGAND_JSON_OBJECT) return false;
    for (uint32_t k = argand_json_first(j, o); k != ARGAND_JSON_NONE; k = argand_json_after(j, o, k)) {
        char name[64];
        if (argand_json_string(j, k, name, sizeof name, NULL)) return false;
        const size_t n = strlen(name);
        bool found = false;
        for (const char *p = list; *p && !found;) {
            while (*p == ' ') p++;
            const char *end = strchr(p, ' ');
            const size_t len = end ? (size_t)(end - p) : strlen(p);
            found = len == n && !strncmp(p, name, n);
            p += len;
        }
        if (!found) return false;
    }
    return true;
}

static int fail(Model *m, const char *why) { m->error = why; return -1; }

/* ---- the simulation geometry ---- */

static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static ArgandVec3 add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x + b.x, a.y + b.y, a.z + b.z}; }
static ArgandVec3 scale(ArgandVec3 a, double k) { return (ArgandVec3){a.x * k, a.y * k, a.z * k}; }
static ArgandVec3 cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static bool degenerate(const Tri *t) { const ArgandVec3 n = cross(sub(t->v[1], t->v[0]), sub(t->v[2], t->v[0])); return dot(n, n) <= 1e-16; }

static Surf *surface_at(Model *m, double id) { return id >= 1 && id <= SURFACES ? &m->surfaces[(int)id - 1] : NULL; }
static bool named(Model *m, double id) { const Surf *q = surface_at(m, id); return q && q->used; }

static void surface_defaults(Surf *q)
{
    memset(q, 0, sizeof *q);
    q->used = q->collide = q->visible = true;
    q->restitution = .18; q->friction = .65; q->settle = .6; q->reentrain = 6;
    q->max_individual = 256; q->max_tiles = 128; q->overflow = 1;
    q->wet_gain = .03; q->evaporation = .04; q->heat_gain = .02; q->cooling = .1;
    q->thermal_evaporation = .25; q->darkening = .35; q->heat_color = 0xff8844; q->heat_tint = .4;
}

static int surface_command(Model *m, const ArgandJson *j)
{
    if (!allowed(j, 0, "op id collisionEnabled renderVisible restitution friction settleSpeed reentrainWindSpeed maxIndividual "
                       "maxTiles overflow retentionMs fadeMs wetnessGain evaporation heatGain cooling thermalEvaporation "
                       "wetnessDarkening heatColor heatTintStrength"))
        return fail(m, "Unknown surface setting");
    double id = 0;
    if (!integer(j, 0, "id", &id, 1, SURFACES) || !id) return fail(m, "Surface id must be 1..16");
    Surf *q = surface_at(m, id), was = *q;
    if (!q->used) surface_defaults(q);
    double color = q->heat_color;
    if (!boolean(j, 0, "collisionEnabled", &q->collide) || !boolean(j, 0, "renderVisible", &q->visible) ||
        !integer(j, 0, "maxIndividual", &q->max_individual, 0, 512) || !integer(j, 0, "maxTiles", &q->max_tiles, 0, 256) ||
        !integer(j, 0, "heatColor", &color, 0, 0xffffff) || !scalar(j, 0, "restitution", &q->restitution, 0, 1) ||
        !scalar(j, 0, "friction", &q->friction, 0, 1) || !scalar(j, 0, "settleSpeed", &q->settle, 0, 30) ||
        !scalar(j, 0, "reentrainWindSpeed", &q->reentrain, 0, 256) || !scalar(j, 0, "wetnessGain", &q->wet_gain, 0, 10) ||
        !scalar(j, 0, "evaporation", &q->evaporation, 0, 10) || !scalar(j, 0, "heatGain", &q->heat_gain, 0, 10) ||
        !scalar(j, 0, "cooling", &q->cooling, 0, 10) || !scalar(j, 0, "thermalEvaporation", &q->thermal_evaporation, 0, 10) ||
        !scalar(j, 0, "wetnessDarkening", &q->darkening, 0, 1) || !scalar(j, 0, "heatTintStrength", &q->heat_tint, 0, 1) ||
        !duration(j, 0, "retentionMs", &q->retention_us, 86400000000.0) || !duration(j, 0, "fadeMs", &q->fade_us, 60000000.0)) {
        *q = was;
        return fail(m, "Invalid bounded surface setting");
    }
    q->heat_color = (uint32_t)color;
    const uint32_t overflow = at_key(j, 0, "overflow");
    if (overflow != ARGAND_JSON_NONE) {
        if (argand_json_string_equal(j, overflow, "reject-new")) q->overflow = 0;
        else if (argand_json_string_equal(j, overflow, "merge-to-field")) q->overflow = 1;
        else { *q = was; return fail(m, "Unknown surface overflow policy"); }
    }
    if (q->overflow && !q->max_tiles) { *q = was; return fail(m, "Surface aggregation requires a bounded nonempty tile destination"); }
    if (q->retention_us && q->fade_us > q->retention_us) { *q = was; return fail(m, "Surface fade must fit retention"); }
    return 0;
}

/* A mesh edit drops what lived on the triangles it replaced. */
static void mesh_changed(Model *m, bool append)
{
    if (append) return;
    for (int i = 0; i < SURFACES; i++) m->surfaces[i].thick = false;
}

static int set_sampling(Model *m, const ArgandJson *j, const char *failure)
{
    const uint32_t t = at_key(j, 0, "sampling");
    if (t == ARGAND_JSON_NONE) return 0;
    const int k = sampling_choice(j, t);
    if (k < 0) return fail(m, failure);
    m->mesh_sampling = k;
    return 0;
}

static int append_subdivided(Model *m, const Tri *source, int n)
{
    if (n == 1) { m->mesh[m->mesh_count++] = *source; return 1; }
    ArgandVec3 lattice[17][17];
    for (int i = 0; i <= n; i++)
        for (int k = 0; k <= n - i; k++)
            lattice[i][k] = !i && !k ? source->v[0] : i == n ? source->v[1] : k == n ? source->v[2] :
                scale(add(scale(source->v[0], n - i - k), add(scale(source->v[1], i), scale(source->v[2], k))), 1.0 / n);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < n - i; k++)
            for (int inverted = 0; inverted < (i + k < n - 1 ? 2 : 1); inverted++) {
                Tri child = *source;
                if (!inverted) { child.v[0] = lattice[i][k]; child.v[1] = lattice[i + 1][k]; child.v[2] = lattice[i][k + 1]; }
                else { child.v[0] = lattice[i + 1][k]; child.v[1] = lattice[i + 1][k + 1]; child.v[2] = lattice[i][k + 1]; }
                if (degenerate(&child)) return 0;
                m->mesh[m->mesh_count++] = child;
            }
    return 1;
}

static int mesh_command(Model *m, const ArgandJson *j)
{
    if (!allowed(j, 0, "op triangles sampling append subdivisions")) return fail(m, "Unknown mesh setting");
    double subdivisions = 1;
    if (!integer(j, 0, "subdivisions", &subdivisions, 1, 16)) return fail(m, "Mesh subdivisions must be integer1..16");
    bool append = false;
    if (!boolean(j, 0, "append", &append)) return fail(m, "Mesh append must be boolean");
    if (set_sampling(m, j, "Invalid mesh sampling")) return -1;
    const uint32_t a = at_key(j, 0, "triangles");
    if (a == ARGAND_JSON_NONE) return has(j, 0, "sampling") && !has(j, 0, "subdivisions") ? 0 : fail(m, "Mesh subdivision needs triangles");
    const int base = append ? m->mesh_count : 0, n = (int)subdivisions;
    if (tok(j, a)->type != ARGAND_JSON_ARRAY || base + (double)tok(j, a)->count * n * n > MESH) return fail(m, "Expanded triangle capacity");
    m->mesh_count = base;
    for (uint32_t t = argand_json_first(j, a); t != ARGAND_JSON_NONE; t = argand_json_after(j, a, t)) {
        Tri q = {.color = 0x809caa, .alpha = 1};
        double color = q.color, id = 0;
        if (!allowed(j, t, "a b c color alpha surfaceId") || !has(j, t, "a") || !has(j, t, "b") || !has(j, t, "c") ||
            !vector(j, t, "a", &q.v[0], -1e300, 1e300) || !vector(j, t, "b", &q.v[1], -1e300, 1e300) ||
            !vector(j, t, "c", &q.v[2], -1e300, 1e300) || !integer(j, t, "color", &color, 0, 0xffffff) ||
            !scalar(j, t, "alpha", &q.alpha, 0, 1) || !integer(j, t, "surfaceId", &id, 0, SURFACES))
            return fail(m, "Triangle validation");
        if (id && !named(m, id)) return fail(m, "Triangle surface does not exist");
        if (degenerate(&q)) return fail(m, "Degenerate triangle");
        q.color = (uint32_t)color;
        q.surface = (int)id;
        if (!append_subdivided(m, &q, n)) return fail(m, "Degenerate subdivided triangle");
    }
    mesh_changed(m, append);
    return 0;
}

static ArgandVec3 model_rotate(ArgandVec3 v, ArgandVec3 angles)
{
    double c = argand_table_cos(angles.x), s = argand_table_sin(angles.x);
    v = (ArgandVec3){v.x, c * v.y - s * v.z, s * v.y + c * v.z};
    c = argand_table_cos(angles.y); s = argand_table_sin(angles.y);
    v = (ArgandVec3){c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
    c = argand_table_cos(angles.z); s = argand_table_sin(angles.z);
    return (ArgandVec3){c * v.x - s * v.y, s * v.x + c * v.y, v.z};
}

static int model_import(Model *m, const ArgandJson *j)
{
    if (!allowed(j, 0, "op schema units coordinates vertices materials triangles transform sampling append")) return fail(m, "Unknown model field");
    if (!argand_json_string_equal(j, at_key(j, 0, "schema"), "argand.model/v1") ||
        !argand_json_string_equal(j, at_key(j, 0, "coordinates"), "right-handed-y-up"))
        return fail(m, "Explicit model schema and coordinates required");
    bool append = false;
    if (!boolean(j, 0, "append", &append)) return fail(m, "Model append must be boolean");
    const int base = append ? m->mesh_count : 0;
    const uint32_t u = at_key(j, 0, "units");
    double units = 1;
    if (argand_json_string_equal(j, u, "centimeters")) units = .01;
    else if (argand_json_string_equal(j, u, "millimeters")) units = .001;
    else if (!argand_json_string_equal(j, u, "meters")) return fail(m, "Explicit model units required");
    ArgandVec3 position = {0, 0, 0}, orientation = {0, 0, 0}, size = {1, 1, 1};
    const uint32_t transform = at_key(j, 0, "transform");
    if (transform != ARGAND_JSON_NONE) {
        if (!allowed(j, transform, "position orientation scale") || !vector(j, transform, "position", &position, -16000, 16000) ||
            !vector(j, transform, "orientation", &orientation, -3600, 3600) || !vector(j, transform, "scale", &size, .000001, 1000))
            return fail(m, "Model transform bounds");
    }
    const uint32_t vertices = at_key(j, 0, "vertices"), materials = at_key(j, 0, "materials"), triangles = at_key(j, 0, "triangles");
    if (!tok(j, vertices) || tok(j, vertices)->type != ARGAND_JSON_ARRAY || tok(j, vertices)->count < 3 || tok(j, vertices)->count > 1024 ||
        !tok(j, materials) || tok(j, materials)->type != ARGAND_JSON_ARRAY || tok(j, materials)->count < 1 || tok(j, materials)->count > 32 ||
        !tok(j, triangles) || tok(j, triangles)->type != ARGAND_JSON_ARRAY || tok(j, triangles)->count > MESH)
        return fail(m, "Model pool capacity");
    static ArgandVec3 points[1024];
    uint32_t colors[32];
    double alphas[32];
    uint32_t k = 0;
    for (uint32_t t = argand_json_first(j, vertices); t != ARGAND_JSON_NONE; t = argand_json_after(j, vertices, t), k++) {
        ArgandVec3 p;
        if (!vector_of(j, t, &p, -16000, 16000)) return fail(m, "Model vertex bounds");
        p = add(position, model_rotate((ArgandVec3){p.x * size.x * units, p.y * size.y * units, p.z * size.z * units}, orientation));
        if (!(fabs(p.x) <= 16000 && fabs(p.y) <= 16000 && fabs(p.z) <= 16000)) return fail(m, "Transformed model vertex bounds");
        points[k] = p;
    }
    k = 0;
    for (uint32_t t = argand_json_first(j, materials); t != ARGAND_JSON_NONE; t = argand_json_after(j, materials, t), k++) {
        double color = 0, alpha = 1;
        if (!allowed(j, t, "color alpha") || !has(j, t, "color") || !integer(j, t, "color", &color, 0, 0xffffff) ||
            !scalar(j, t, "alpha", &alpha, 0, 1))
            return fail(m, "Model material validation");
        colors[k] = (uint32_t)color;
        alphas[k] = alpha;
    }
    if (set_sampling(m, j, "Invalid model sampling")) return -1;
    if (base + (int)tok(j, triangles)->count > MESH) return fail(m, "Combined model triangle capacity");
    m->mesh_count = base;
    for (uint32_t t = argand_json_first(j, triangles); t != ARGAND_JSON_NONE; t = argand_json_after(j, triangles, t)) {
        double material = 0, surface = 0;
        const uint32_t a = at_key(j, t, "indices");
        if (!allowed(j, t, "indices material surfaceId") || !tok(j, a) || tok(j, a)->type != ARGAND_JSON_ARRAY || tok(j, a)->count != 3 ||
            !has(j, t, "material") || !integer(j, t, "material", &material, 0, tok(j, materials)->count - 1) ||
            !integer(j, t, "surfaceId", &surface, 0, SURFACES) || (surface && !named(m, surface)))
            return fail(m, "Model triangle references");
        Tri q = {.color = colors[(int)material], .alpha = alphas[(int)material], .surface = (int)surface};
        int n = 0;
        for (uint32_t x = argand_json_first(j, a); x != ARGAND_JSON_NONE; x = argand_json_after(j, a, x), n++) {
            double v;
            if (!number_at(j, x, &v) || !(v >= 0 && v <= tok(j, vertices)->count - 1) || v != floor(v)) return fail(m, "Model vertex reference");
            q.v[n] = points[(int)v];
        }
        if (degenerate(&q)) return fail(m, "Degenerate imported triangle");
        m->mesh[m->mesh_count++] = q;
    }
    mesh_changed(m, append);
    return 0;
}

static int ribbon_command(Model *m, const ArgandJson *j, const ArgandMath *math)
{
    if (!allowed(j, 0, "op points width widths up closed miterLimit color alpha surfaceId sampling append interpolation subdivisions"))
        return fail(m, "Unknown ribbon setting");
    const uint32_t a = at_key(j, 0, "points");
    bool closed = false, append = false;
    double width = 1, alpha = 1, limit = 4, color = 0x809caa, surface = 0, subdivisions = 8;
    ArgandVec3 up = {0, 1, 0};
    if (!tok(j, a) || tok(j, a)->type != ARGAND_JSON_ARRAY || !boolean(j, 0, "closed", &closed) || !scalar(j, 0, "width", &width, .000001, 1000) ||
        !scalar(j, 0, "alpha", &alpha, 0, 1) || !scalar(j, 0, "miterLimit", &limit, 1, 100) || !integer(j, 0, "color", &color, 0, 0xffffff) ||
        !integer(j, 0, "surfaceId", &surface, 0, SURFACES) || (surface && !named(m, surface)))
        return fail(m, "Invalid ribbon parameters");
    if (!boolean(j, 0, "append", &append)) return fail(m, "Ribbon append must be boolean");
    const int base = append ? m->mesh_count : 0, n = (int)tok(j, a)->count, segments = n - 1 + closed;
    if (n < (closed ? 3 : 2) || segments > MESH / 2 || base + segments * 2 > MESH) return fail(m, "Ribbon point capacity");
    if (!vector(j, 0, "up", &up, -16000, 16000)) return fail(m, "Invalid ribbon up");
    if (dot(up, up) < 1e-16) return fail(m, "Ribbon up cannot be zero");
    ArgandVec3 points[129];
    double widths[129];
    int i = 0;
    for (uint32_t t = argand_json_first(j, a); t != ARGAND_JSON_NONE; t = argand_json_after(j, a, t), i++) {
        if (!vector_of(j, t, &points[i], -16000, 16000)) return fail(m, "Ribbon point bounds");
        widths[i] = width;
    }
    const uint32_t w = at_key(j, 0, "widths");
    if (w != ARGAND_JSON_NONE) {
        if (tok(j, w)->type != ARGAND_JSON_ARRAY || (int)tok(j, w)->count != n || has(j, 0, "width"))
            return fail(m, "Ribbon widths must match points and exclude width");
        i = 0;
        for (uint32_t t = argand_json_first(j, w); t != ARGAND_JSON_NONE; t = argand_json_after(j, w, t), i++)
            if (!number_at(j, t, &widths[i]) || !(widths[i] >= .000001 && widths[i] <= 1000)) return fail(m, "Ribbon width bounds");
    }
    const uint32_t interpolation = at_key(j, 0, "interpolation");
    bool curved = false;
    if (interpolation != ARGAND_JSON_NONE) {
        if (argand_json_string_equal(j, interpolation, "catmull-rom")) curved = true;
        else if (!argand_json_string_equal(j, interpolation, "linear")) return fail(m, "Unknown ribbon interpolation");
    }
    if (!integer(j, 0, "subdivisions", &subdivisions, 1, 16) || (!curved && has(j, 0, "subdivisions")))
        return fail(m, "Ribbon subdivisions require catmull-rom");
    if (curved && (segments * subdivisions > MESH / 2 || base + segments * subdivisions * 2 > MESH)) return fail(m, "Spline ribbon capacity");
    if (set_sampling(m, j, "Invalid ribbon sampling")) return -1;
    const ArgandRibbonOptions o = {.points = points, .count = (size_t)n, .widths = w != ARGAND_JSON_NONE ? widths : NULL, .width = width, .up = up,
                                   .closed = closed, .miter_limit = limit, .interpolation = curved ? ARGAND_RIBBON_CATMULL_ROM : ARGAND_RIBBON_LINEAR,
                                   .subdivisions = curved ? (uint32_t)subdivisions : 0, .math = math};
    static ArgandVec3 v[MESH * 3];
    size_t count = 0;
    if (argand_ribbon_triangles(&o, v, MESH * 3, &count)) return fail(m, "Ribbon reverses direction, exceeds its miter or is degenerate");
    if (base + (int)(count / 3) > MESH) return fail(m, "Ribbon point capacity");
    m->mesh_count = base;
    for (size_t k = 0; k < count; k += 3) {
        Tri q = {.v = {v[k], v[k + 1], v[k + 2]}, .color = (uint32_t)color, .alpha = alpha, .surface = (int)surface};
        if (degenerate(&q)) return fail(m, "Degenerate ribbon triangle");
        m->mesh[m->mesh_count++] = q;
    }
    mesh_changed(m, append);
    return 0;
}

static Flow *flow_named(Model *m, double id)
{
    for (int i = 0; i < FLOWS; i++)
        if (m->flows[i].used && m->flows[i].id == id) return &m->flows[i];
    return NULL;
}

static int stage_named(const Flow *f, const char *name)
{
    for (int k = 0; f && k < f->count; k++)
        if (!strcmp(f->names[k], name)) return k;
    return -1;
}

static int waterfall_command(Model *m, const ArgandJson *j)
{
    if (!allowed(j, 0, "op channelSurfaceId sheetSurfaceId flowId channelStage sheetStage referenceFlux drop color alpha"))
        return fail(m, "Unknown waterfall field");
    double channel = 0, sheet = 0, flow = 0, color = 0x809caa, drop = 0, reference = 0, alpha = 1;
    char channel_name[32], sheet_name[32];
    if (!integer(j, 0, "channelSurfaceId", &channel, 1, SURFACES) || !integer(j, 0, "sheetSurfaceId", &sheet, 1, SURFACES) || !channel ||
        !sheet || channel == sheet || !named(m, channel) || !named(m, sheet) || !integer(j, 0, "flowId", &flow, 1, 65535) || !flow ||
        !scalar(j, 0, "drop", &drop, .000001, 16000) || !drop || !scalar(j, 0, "referenceFlux", &reference, .000001, 1000000) ||
        !reference || !integer(j, 0, "color", &color, 0, 0xffffff) || !scalar(j, 0, "alpha", &alpha, 0, 1) ||
        !text_of(j, at_key(j, 0, "channelStage"), channel_name, 32) || !text_of(j, at_key(j, 0, "sheetStage"), sheet_name, 32))
        return fail(m, "Invalid waterfall parameters");
    const Flow *f = flow_named(m, flow);
    if (!f) return fail(m, "Unknown waterfall flow");
    const int cs = stage_named(f, channel_name), ss = stage_named(f, sheet_name);
    if (cs < 0 || ss <= cs) return fail(m, "Waterfall stages must follow channel then sheet");
    int end = -1;
    for (int i = 0; i < m->mesh_count; i++)
        if (m->mesh[i].surface == (int)channel) end = i;
    if (end < 1 || m->mesh[end - 1].surface != (int)channel || m->mesh_count + 2 > MESH)
        return fail(m, "Waterfall needs a channel ribbon lip and mesh capacity");
    const Tri a = m->mesh[end - 1], b = m->mesh[end];
    if (dot(sub(a.v[1], b.v[0]), sub(a.v[1], b.v[0])) || dot(sub(a.v[2], b.v[2]), sub(a.v[2], b.v[2])))
        return fail(m, "Channel end is not a shared ribbon pair");
    const ArgandVec3 left = a.v[2], right = b.v[1], down = {0, -drop, 0}, bottom_left = add(left, down), bottom_right = add(right, down);
    const ArgandVec3 normal = cross(sub(right, left), down);
    if (dot(normal, normal) <= 1e-16 || bottom_left.y < -16000 || bottom_right.y < -16000) return fail(m, "Invalid falling sheet geometry");
    m->mesh[m->mesh_count++] = (Tri){.v = {left, right, bottom_left}, .color = (uint32_t)color, .alpha = alpha, .surface = (int)sheet};
    m->mesh[m->mesh_count++] = (Tri){.v = {right, bottom_right, bottom_left}, .color = (uint32_t)color, .alpha = alpha, .surface = (int)sheet};
    Surf *c = surface_at(m, channel), *s = surface_at(m, sheet);
    c->flow = s->flow = (uint32_t)flow;
    c->stage = cs;
    s->stage = ss;
    c->reference = s->reference = reference;
    return 0;
}

static int mesh_style(Model *m, const ArgandJson *j)
{
    if (!allowed(j, 0, "op triangleIndex alpha color sampling")) return fail(m, "Unknown mesh style setting");
    int first = 0, end = m->mesh_count, faces = 0;
    for (int i = 0; i < SURFACES; i++) faces += m->surfaces[i].thick ? m->surfaces[i].faces : 0;
    const uint32_t target = at_key(j, 0, "triangleIndex");
    if (target != ARGAND_JSON_NONE) {
        double x;
        if (!number_at(j, target, &x) || x < 0 || x >= m->mesh_count + faces || x != floor(x)) return fail(m, "Unknown mesh triangle");
        if (x >= m->mesh_count) return fail(m, "mesh-style of a flow volume's faces is not supported by the catalog vocabulary so far");
        first = (int)x;
        end = first + 1;
    }
    const uint32_t alpha = at_key(j, 0, "alpha"), color = at_key(j, 0, "color"), sampling = at_key(j, 0, "sampling");
    if (alpha == ARGAND_JSON_NONE && color == ARGAND_JSON_NONE && sampling == ARGAND_JSON_NONE) return fail(m, "Mesh appearance setting required");
    double a = 0, c = 0;
    if ((alpha != ARGAND_JSON_NONE && !number_at(j, alpha, &a)) || (color != ARGAND_JSON_NONE && !number_at(j, color, &c)))
        return fail(m, "Invalid mesh appearance scalar");
    if ((alpha != ARGAND_JSON_NONE && !(a >= 0 && a <= 1)) || (color != ARGAND_JSON_NONE && (!(c >= 0 && c <= 0xffffff) || c != floor(c))))
        return fail(m, "Invalid mesh appearance setting");
    if (sampling != ARGAND_JSON_NONE) {
        if (sampling_choice(j, sampling) < 0) return fail(m, "Invalid mesh sampling");
        if (target != ARGAND_JSON_NONE) return fail(m, "Invalid mesh appearance setting");
        m->mesh_sampling = sampling_choice(j, sampling);
    }
    for (int i = first; i < end; i++) {
        if (alpha != ARGAND_JSON_NONE) m->mesh[i].alpha = a;
        if (color != ARGAND_JSON_NONE) m->mesh[i].color = (uint32_t)c;
    }
    return 0;
}

static int waves_command(Model *m, const ArgandJson *j)
{
    double id;
    const uint32_t waves = at_key(j, 0, "waves");
    if (!allowed(j, 0, "op surfaceId waves") || !number_at(j, at_key(j, 0, "surfaceId"), &id) || id < 1 || id > SURFACES || id != floor(id) ||
        !named(m, id) || !tok(j, waves) || tok(j, waves)->type != ARGAND_JSON_ARRAY || tok(j, waves)->count > WAVES)
        return fail(m, "Invalid surface wave configuration");
    Surf *q = surface_at(m, id);
    double list[WAVES][5], amplitude = 0;
    int n = 0;
    for (uint32_t t = argand_json_first(j, waves); t != ARGAND_JSON_NONE; t = argand_json_after(j, waves, t), n++) {
        if (tok(j, t)->type != ARGAND_JSON_ARRAY || tok(j, t)->count != 5) return fail(m, "Invalid surface wave configuration");
        int k = 0;
        for (uint32_t x = argand_json_first(j, t); x != ARGAND_JSON_NONE; x = argand_json_after(j, t, x), k++)
            if (!number_at(j, x, &list[n][k]) || !isfinite(list[n][k])) return fail(m, "Invalid surface wave configuration");
        amplitude += fabs(list[n][0]);
    }
    if (amplitude > 256) return fail(m, "Invalid surface wave configuration");
    if (n && q->thick) return fail(m, "Invalid surface wave configuration");
    memcpy(q->waves, list, sizeof list);
    q->wave_count = n;
    return 0;
}

static int foam_command(Model *m, const ArgandJson *j, bool clear)
{
    double id = 0;
    if (!integer(j, 0, "surfaceId", &id, 1, SURFACES) || id < 1 || !named(m, id)) return fail(m, "Foam requires named surfaceId");
    if (clear) return fail(m, "clear-surface-foam is not supported by the catalog vocabulary so far");
    if (!allowed(j, 0, "op surfaceId enabled sourceRate curvatureThreshold decay impactGain color")) return fail(m, "Unknown foam setting");
    Surf *q = surface_at(m, id), was = *q;
    if (!q->foam) {
        q->foam = q->foam_enabled = true;
        q->source_rate = .1; q->threshold = 1; q->decay = 1; q->impact_gain = .001; q->foam_color = 0xf0f4ef;
    }
    double color = q->foam_color;
    if (!boolean(j, 0, "enabled", &q->foam_enabled) || !integer(j, 0, "color", &color, 0, 0xffffff) ||
        !scalar(j, 0, "sourceRate", &q->source_rate, 0, 1000) || !scalar(j, 0, "curvatureThreshold", &q->threshold, 0, 1000000) ||
        !scalar(j, 0, "decay", &q->decay, 0, 1000) || !scalar(j, 0, "impactGain", &q->impact_gain, 0, 1000)) {
        *q = was;
        return fail(m, "Invalid foam scalar");
    }
    if (!q->foam_enabled) { *q = was; return fail(m, "surface-foam.enabled false is not supported by the catalog vocabulary so far"); }
    q->foam_color = (uint32_t)color;
    return 0;
}

static int foam_transport(Model *m, const ArgandJson *j)
{
    double id, x, z;
    const uint32_t v = at_key(j, 0, "velocity");
    if (!allowed(j, 0, "op surfaceId velocity") || !number_at(j, at_key(j, 0, "surfaceId"), &id) || id < 1 || id > SURFACES || id != floor(id) ||
        !named(m, id) || !surface_at(m, id)->foam || !tok(j, v) || tok(j, v)->type != ARGAND_JSON_ARRAY || tok(j, v)->count != 2 ||
        !number_at(j, argand_json_first(j, v), &x) || !number_at(j, argand_json_after(j, v, argand_json_first(j, v)), &z) ||
        !(x >= -1000 && x <= 1000 && z >= -1000 && z <= 1000))
        return fail(m, "Invalid foam transport configuration");
    Surf *q = surface_at(m, id);
    q->current[0] = x;
    q->current[1] = z;
    return 0;
}

/* ---- flows (flow.c) ---- */

static double sum_fractions(const Model *m, double flow)
{
    double sum = 0;
    for (int i = 0; i < SURFACES; i++)
        if (m->surfaces[i].sink && m->surfaces[i].sink_flow == flow) sum += m->surfaces[i].sink_fraction;
    for (int i = 0; i < EMITTERS; i++)
        if (m->sprays[i].used && m->sprays[i].flow == flow) sum += m->sprays[i].fraction;
    return sum;
}

static int flow_command(Model *m, const ArgandJson *j, double now)
{
    const bool change = argand_json_string_equal(j, at_key(j, 0, "op"), "flow-rate");
    if (!allowed(j, 0, change ? "op id flux" : "op id flux stages")) return fail(m, "Unknown flow field");
    double id, rate;
    if (!number_at(j, at_key(j, 0, "id"), &id) || !(id >= 1 && id <= 65535) || id != floor(id) || !number_at(j, at_key(j, 0, "flux"), &rate) ||
        !(rate >= 0 && rate <= 1000000))
        return fail(m, "Invalid flow id or flux");
    Flow *f = flow_named(m, id);
    if (change) {
        if (!f) return fail(m, "Unknown flow or rate history capacity");
        int k = f->epochs - 1;
        if (f->rate[k] == rate) return 0;
        if (f->at[k] != now) {
            if (f->epochs == RATES) return fail(m, "Unknown flow or rate history capacity");
            k = f->epochs++;
        }
        f->at[k] = now;
        f->rate[k] = rate;
        return 0;
    }
    if (f) return fail(m, "Flow already exists; change its rate instead");
    for (int i = 0; i < FLOWS && !f; i++)
        if (!m->flows[i].used) f = &m->flows[i];
    if (!f) return fail(m, "Flow capacity");
    const uint32_t stages = at_key(j, 0, "stages");
    if (!tok(j, stages) || tok(j, stages)->type != ARGAND_JSON_ARRAY || tok(j, stages)->count < 1 || tok(j, stages)->count > 8)
        return fail(m, "Flow stages required");
    Flow n = {.used = true, .id = (uint32_t)id, .count = (int)tok(j, stages)->count, .epochs = 1, .at = {now}, .rate = {rate}};
    int k = 0;
    for (uint32_t t = argand_json_first(j, stages); t != ARGAND_JSON_NONE; t = argand_json_after(j, stages, t), k++)
        if (tok(j, t)->type != ARGAND_JSON_OBJECT || !allowed(j, t, "name delayUs tailUs") || !text_of(j, at_key(j, t, "name"), n.names[k], 32) ||
            !micros(j, t, "delayUs", &n.delay[k]) || !micros(j, t, "tailUs", &n.tail[k]))
            return fail(m, "Invalid flow stage");
    for (k = 0; k < n.count; k++) {
        if (!n.names[k][0] || (n.tail[k] && n.tail[k] < 1000)) return fail(m, "Invalid flow stage name or timing");
        for (int q = 0; q < k; q++)
            if (!strcmp(n.names[q], n.names[k])) return fail(m, "Invalid flow stage name or timing");
    }
    *f = n;
    return 0;
}

static int flow_surface(Model *m, const ArgandJson *j)
{
    const bool remove = argand_json_string_equal(j, at_key(j, 0, "op"), "remove-flow-surface");
    if (!allowed(j, 0, remove ? "op surfaceId" : "op surfaceId flowId stage referenceFlux")) return fail(m, "Unknown flow surface field");
    double id;
    if (!number_at(j, at_key(j, 0, "surfaceId"), &id) || !(id >= 1 && id <= SURFACES) || id != floor(id)) return fail(m, "Invalid flow surface id");
    Surf *q = surface_at(m, id);
    if (remove && q->thick) return fail(m, "Remove flow thickness before its surface binding");
    if (remove) { q->flow = 0; q->stage = 0; q->reference = 0; return 0; }
    double flow, reference;
    char stage[32];
    if (!q->used || !number_at(j, at_key(j, 0, "flowId"), &flow) || !(flow >= 1 && flow <= 65535) || flow != floor(flow) ||
        !number_at(j, at_key(j, 0, "referenceFlux"), &reference) || !(reference > 0 && reference <= 1000000) ||
        !text_of(j, at_key(j, 0, "stage"), stage, 32))
        return fail(m, "Invalid flow surface binding");
    const int index = stage_named(flow_named(m, flow), stage);
    if (index < 0) return fail(m, "Unknown flow or stage");
    q->flow = (uint32_t)flow;
    q->stage = index;
    q->reference = reference;
    return 0;
}

static int flow_sink(Model *m, const ArgandJson *j, double now)
{
    double id, flow, fraction, capacity, evaporation;
    if (!allowed(j, 0, "op surfaceId flowId fraction evaporationUs capacity") || !number_at(j, at_key(j, 0, "surfaceId"), &id) ||
        !(id >= 1 && id <= SURFACES) || id != floor(id) || !number_at(j, at_key(j, 0, "flowId"), &flow) || !(flow >= 1 && flow <= 65535) ||
        flow != floor(flow) || !number_at(j, at_key(j, 0, "fraction"), &fraction) || !(fraction > 0 && fraction <= 1) ||
        !number_at(j, at_key(j, 0, "capacity"), &capacity) || !(capacity > 0 && capacity <= 1000000) || !micros(j, 0, "evaporationUs", &evaporation))
        return fail(m, "Invalid flow sink");
    Surf *q = surface_at(m, id);
    if (!q->used || q->sink) return fail(m, "Flow sink target unavailable");
    if (!flow_named(m, flow) || (evaporation && evaporation < 1000) || sum_fractions(m, flow) + fraction > 1)
        return fail(m, "Invalid sink allocation or evaporation");
    q->sink = true;
    q->sink_flow = (uint32_t)flow;
    q->sink_fraction = fraction;
    q->sink_capacity = capacity;
    q->sink_evaporation_us = evaporation;
    q->sink_us = now;
    return 0;
}

static int thickness_command(Model *m, const ArgandJson *j, double now)
{
    const uint32_t op = at_key(j, 0, "op");
    double id;
    if (argand_json_string_equal(j, op, "flow-thickness-settings")) {
        int fields = 0;
        double width = 0, speed = 0;
        if (!allowed(j, 0, "op surfaceId width speed") || !number_at(j, at_key(j, 0, "surfaceId"), &id) || id < 1 || id > SURFACES || id != floor(id))
            return fail(m, "Invalid hydraulic settings shape or dimensions");
        const char *names[2] = {"width", "speed"};
        double *values[2] = {&width, &speed};
        for (int k = 0; k < 2; k++) {
            const uint32_t at = at_key(j, 0, names[k]);
            if (at == ARGAND_JSON_NONE) continue;
            if (!number_at(j, at, values[k]) || !(*values[k] >= .000001 && *values[k] <= 10000)) return fail(m, "Invalid hydraulic settings shape or dimensions");
            fields++;
        }
        if (!fields) return fail(m, "Invalid hydraulic settings shape or dimensions");
        Surf *q = surface_at(m, id);
        if (!q->thick) return fail(m, "Flow thickness does not exist");
        if (q->change_count && q->changes[q->change_count - 1][0] == now) {
            if (width) q->changes[q->change_count - 1][1] = width;
            if (speed) q->changes[q->change_count - 1][2] = speed;
            return 0;
        }
        if (q->change_count == CHANGES) return fail(m, "Hydraulic settings exceed retained flux capacity");
        q->changes[q->change_count][0] = now;
        q->changes[q->change_count][1] = width;
        q->changes[q->change_count][2] = speed;
        q->change_count++;
        return 0;
    }
    const bool remove = argand_json_string_equal(j, op, "remove-flow-thickness");
    if (!allowed(j, 0, remove ? "op surfaceId" : "op surfaceId width speed maxDepth direction") || !number_at(j, at_key(j, 0, "surfaceId"), &id) ||
        id < 1 || id > SURFACES || id != floor(id))
        return fail(m, "Invalid flow thickness target");
    Surf *q = surface_at(m, id);
    if (remove) {
        if (!q->thick) return fail(m, "Flow thickness does not exist");
        q->thick = false;
        q->change_count = 0;
        return 0;
    }
    if (q->thick || !q->used || !q->flow || q->wave_count)
        return fail(m, "Thickness requires an unowned surface with a flow binding and no wave field");
    double width, speed, depth;
    ArgandVec3 direction = {0, 1, 0};
    if (!number_at(j, at_key(j, 0, "width"), &width) || !number_at(j, at_key(j, 0, "speed"), &speed) || !number_at(j, at_key(j, 0, "maxDepth"), &depth))
        return fail(m, "Thickness requires width, speed and maxDepth");
    const uint32_t v = at_key(j, 0, "direction");
    if (v != ARGAND_JSON_NONE) {
        if (tok(j, v)->type != ARGAND_JSON_ARRAY || tok(j, v)->count != 3) return fail(m, "Thickness direction requires XYZ");
        if (!vector_of(j, v, &direction, -1, 1)) return fail(m, "Invalid thickness direction");
    }
    const double length = argand_newton_sqrt(dot(direction, direction));
    if (!(length > .000001)) return fail(m, "Thickness direction must be nonzero");
    direction = scale(direction, 1 / length);
    if (!(width >= .000001 && width <= 10000 && speed >= .000001 && speed <= 10000 && depth >= .000001 && depth <= 64))
        return fail(m, "Thickness dimensions exceed range");
    int count = 0, boundary = 0;
    const Tri *sources[MESH];
    for (int i = 0; i < m->mesh_count; i++)
        if (m->mesh[i].surface == (int)id) sources[count++] = &m->mesh[i];
    if (!count) return fail(m, "Thickness needs authored surface triangles");
    for (int i = 0; i < count; i++) {
        const ArgandVec3 normal = cross(sub(sources[i]->v[1], sources[i]->v[0]), sub(sources[i]->v[2], sources[i]->v[0]));
        if (fabs(dot(normal, direction)) <= 1e-12 * argand_newton_sqrt(dot(normal, normal))) return fail(m, "Thickness direction lies in a source face");
        for (int edge = 0; edge < 3; edge++) {
            const ArgandVec3 a = sources[i]->v[edge], b = sources[i]->v[(edge + 1) % 3];
            int matches = 0;
            for (int other = 0; other < count; other++)
                for (int k = 0; other != i && k < 3; k++) {
                    const ArgandVec3 u = sources[other]->v[k], v = sources[other]->v[(k + 1) % 3];
                    const bool au = a.x == u.x && a.y == u.y && a.z == u.z, bv = b.x == v.x && b.y == v.y && b.z == v.z;
                    const bool av = a.x == v.x && a.y == v.y && a.z == v.z, bu = b.x == u.x && b.y == u.y && b.z == u.z;
                    matches += (au && bv) || (av && bu);
                }
            if (matches > 1) return fail(m, "Thickness requires manifold source edges");
            boundary += !matches;
        }
    }
    int faces = 0;
    for (int i = 0; i < SURFACES; i++) faces += m->surfaces[i].thick ? m->surfaces[i].faces : 0;
    if (!boundary || m->mesh_count + faces + count + 2 * boundary > MESH) return fail(m, "Thickness mesh capacity or missing boundary");
    q->thick = true;
    q->faces = count + 2 * boundary;
    q->width = width;
    q->speed = speed;
    q->max_depth = depth;
    q->direction = direction;
    q->change_count = 0;
    return 0;
}

static int surface_water(Model *m, const ArgandJson *j)
{
    double id, capacity, evaporation;
    if (!allowed(j, 0, "op surfaceId capacity evaporationUs") || !number_at(j, at_key(j, 0, "surfaceId"), &id) || !(id >= 1 && id <= SURFACES) ||
        id != floor(id) || !number_at(j, at_key(j, 0, "capacity"), &capacity) || !(capacity > 0 && capacity <= 1000000) ||
        !micros(j, 0, "evaporationUs", &evaporation))
        return fail(m, "Invalid surface water configuration");
    Surf *q = surface_at(m, id);
    if (!q->used || q->water) return fail(m, "Surface water target unavailable or already configured");
    if (evaporation && evaporation < 1000) return fail(m, "Invalid water evaporation time");
    q->water = true;
    q->water_capacity = capacity;
    q->water_evaporation_us = evaporation;
    return 0;
}

static int float_body(Model *m, const ArgandJson *j)
{
    double id;
    if (!number_at(j, at_key(j, 0, "id"), &id) || id < 1 || id > 65535 || id != floor(id)) return fail(m, "Float body id 1..65535 required");
    Body *b = NULL;
    for (int i = 0; i < BODIES && !b; i++)
        if (m->bodies[i].used && m->bodies[i].id == id) b = &m->bodies[i];
    if (argand_json_string_equal(j, at_key(j, 0, "op"), "remove-float-body")) {
        if (!allowed(j, 0, "op id")) return fail(m, "Unknown float body removal setting");
        if (b) memset(b, 0, sizeof *b);
        return 0;
    }
    if (!allowed(j, 0, "op id surfaceId position velocity mass radius fluidDensity gravity drag visible color")) return fail(m, "Unknown float body setting");
    for (int i = 0; i < BODIES && !b; i++)
        if (!m->bodies[i].used) {
            b = &m->bodies[i];
            *b = (Body){.used = true, .visible = true, .id = (uint32_t)id, .mass = 1000, .radius = 1, .density = 1000, .gravity = 9.81,
                        .drag = 2, .color = 0xd9aa66};
        }
    if (!b) return fail(m, "Float body capacity");
    Body was = *b;
    double surface = b->surface, color = b->color;
    if (!integer(j, 0, "surfaceId", &surface, 1, SURFACES) || !integer(j, 0, "color", &color, 0, 0xffffff) ||
        !scalar(j, 0, "mass", &b->mass, .001, 1000000) || !scalar(j, 0, "radius", &b->radius, .005, 64) ||
        !scalar(j, 0, "fluidDensity", &b->density, 0, 100000) || !scalar(j, 0, "gravity", &b->gravity, 0, 256) ||
        !scalar(j, 0, "drag", &b->drag, 0, 1000) || !boolean(j, 0, "visible", &b->visible)) {
        *b = was.surface ? was : (Body){0};
        return fail(m, "Invalid float body scalar");
    }
    b->surface = (uint32_t)surface;
    b->color = (uint32_t)color;
    if (!vector(j, 0, "position", &b->position, -16000, 16000) || !vector(j, 0, "velocity", &b->velocity, -16000, 16000)) {
        *b = was.surface ? was : (Body){0};
        return fail(m, "Float body vector");
    }
    if (!named(m, b->surface)) {
        *b = was.surface ? was : (Body){0};
        return fail(m, "Float body requires a valid named surface");
    }
    return 0;
}

/* ---- the log ---- */

typedef struct EmitterFacts { bool exists; double count, rate; } EmitterFacts;
static EmitterFacts emitter_facts(ArgandSceneContext *c, double id)
{
    char name[64];
    catalog_record_id("emitter", id, name);
    const ArgandJson *r = catalog_record(c, name);
    if (!r) return (EmitterFacts){false, 0, 0};
    return (EmitterFacts){true, catalog_number(r, "count", -1), catalog_number(r, "rate", 0)};
}

static int flow_spray(Model *m, ArgandSceneContext *c, const ArgandJson *j, double now, int (*default_count)(ArgandSceneContext *, double))
{
    double emitter, flow, fraction, volume;
    if (!allowed(j, 0, "op flowId emitterId fraction particleVolume") || !number_at(j, at_key(j, 0, "emitterId"), &emitter) ||
        !(emitter >= 1 && emitter <= 65535) || emitter != floor(emitter) || !number_at(j, at_key(j, 0, "flowId"), &flow) ||
        !(flow >= 1 && flow <= 65535) || flow != floor(flow) || !number_at(j, at_key(j, 0, "fraction"), &fraction) ||
        !(fraction > 0 && fraction <= 1) || !number_at(j, at_key(j, 0, "particleVolume"), &volume) || !(volume >= .000000001 && volume <= 1000000))
        return fail(m, "Invalid flow spray");
    Spray *slot = NULL;
    for (int i = 0; i < EMITTERS; i++)
        if (m->sprays[i].used && m->sprays[i].emitter == emitter) return fail(m, "Spray requires an unused zero-count emitter");
    const EmitterFacts e = emitter_facts(c, emitter);
    const double count = e.count >= 0 ? e.count : default_count(c, emitter);
    if (!e.exists || count || e.rate) return fail(m, "Spray requires an unused zero-count emitter");
    if (!flow_named(m, flow)) return fail(m, "Unknown spray flow");
    if (sum_fractions(m, flow) + fraction > 1) return fail(m, "Flow spray allocation rejected");
    for (int i = 0; i < EMITTERS && !slot; i++)
        if (!m->sprays[i].used) slot = &m->sprays[i];
    if (!slot) return fail(m, "Flow spray allocation rejected");
    *slot = (Spray){.used = true, .emitter = (uint32_t)emitter, .flow = (uint32_t)flow, .fraction = fraction, .volume = volume, .at = now};
    return 0;
}

static int default_count(ArgandSceneContext *c, double id);

static bool thickened(const Model *m, double id) { return id >= 1 && id <= SURFACES && m->surfaces[(int)id - 1].thick; }

/* While a flow-thickness volume exists only
 * appends (and a waterfall off the volumes) may change the mesh. */
static bool geometry_edit_allowed(const Model *m, const ArgandJson *j, const char *op)
{
    bool any = false;
    for (int i = 0; i < SURFACES; i++) any |= m->surfaces[i].thick;
    if (!any || !strcmp(op, "surface")) return true;
    if (!strcmp(op, "waterfall")) {
        double channel = 0, sheet = 0;
        return number_at(j, at_key(j, 0, "channelSurfaceId"), &channel) && number_at(j, at_key(j, 0, "sheetSurfaceId"), &sheet) &&
               !thickened(m, channel) && !thickened(m, sheet);
    }
    const ArgandJsonToken *append = tok(j, at_key(j, 0, "append"));
    return append && append->type == ARGAND_JSON_TRUE;
}

/* The section a volume has now: its last width and speed. */
static void section_now(const Surf *q, double *width, double *speed)
{
    *width = q->width;
    *speed = q->speed;
    for (int k = 0; k < q->change_count; k++) {
        if (q->changes[k][1]) *width = q->changes[k][1];
        if (q->changes[k][2]) *speed = q->changes[k][2];
    }
}

/* A valid flow thickness: every rate of a volume's flow fits
 * its section, and a volume's surface gains no faces of its own. */
static int volumes_valid(Model *m, const char *failure)
{
    for (int i = 0; i < SURFACES; i++) {
        const Surf *q = &m->surfaces[i];
        if (!q->thick) continue;
        const Flow *f = flow_named(m, q->flow);
        double width, speed;
        section_now(q, &width, &speed);
        for (int k = 0; f && k < f->epochs; k++)
            if (f->rate[k] > width * speed * q->max_depth) return fail(m, failure);
    }
    return 0;
}

/* One catalog command into the model, at its scene time. */
static int apply_command(Model *m, ArgandSceneContext *c, const ArgandJson *j, double now, const ArgandMath *ribbon_math);
static int apply_one(Model *m, ArgandSceneContext *c, const ArgandJson *j, double now, const ArgandMath *ribbon_math)
{
    char op[48];
    if (!text_of(j, at_key(j, 0, "op"), op, sizeof op)) return fail(m, "Unknown op");
    if ((!strcmp(op, "surface") || !strcmp(op, "mesh") || !strcmp(op, "ribbon") || !strcmp(op, "model-import") || !strcmp(op, "waterfall")) &&
        !geometry_edit_allowed(m, j, op))
        return fail(m, "Remove owned flow thickness before replacing geometry");
    int thick_before[SURFACES], counts[SURFACES] = {0};
    for (int i = 0; i < SURFACES; i++) thick_before[i] = m->surfaces[i].thick;
    for (int i = 0; i < m->mesh_count; i++)
        if (m->mesh[i].surface > 0) counts[m->mesh[i].surface - 1]++;
    if (apply_command(m, c, j, now, ribbon_math)) return -1;
    int after[SURFACES] = {0};
    for (int i = 0; i < m->mesh_count; i++)
        if (m->mesh[i].surface > 0) after[m->mesh[i].surface - 1]++;
    for (int i = 0; i < SURFACES; i++)
        if (thick_before[i] && m->surfaces[i].thick && after[i] != counts[i])
            return fail(m, !strcmp(op, "flow-thickness") ? "Flow thickness ownership or capacity rejected" : "Invalid mesh collision index");
    return volumes_valid(m, !strcmp(op, "flow-thickness") ? "Flow thickness ownership or capacity rejected" :
                            !strcmp(op, "flow-thickness-settings") ? "Hydraulic settings exceed retained flux capacity" :
                            "Unknown flow or rate history capacity");
}

static int apply_command(Model *m, ArgandSceneContext *c, const ArgandJson *j, double now, const ArgandMath *ribbon_math)
{
    char op[48];
    if (!text_of(j, at_key(j, 0, "op"), op, sizeof op)) return fail(m, "Unknown op");
    if (!strcmp(op, "surface")) return surface_command(m, j);
    if (!strcmp(op, "mesh")) return mesh_command(m, j);
    if (!strcmp(op, "ribbon")) return ribbon_command(m, j, ribbon_math);
    if (!strcmp(op, "model-import")) return model_import(m, j);
    if (!strcmp(op, "waterfall")) return waterfall_command(m, j);
    if (!strcmp(op, "mesh-style")) return mesh_style(m, j);
    if (!strcmp(op, "surface-waves")) return waves_command(m, j);
    if (!strcmp(op, "surface-foam")) return foam_command(m, j, false);
    if (!strcmp(op, "clear-surface-foam")) return foam_command(m, j, true);
    if (!strcmp(op, "surface-foam-transport")) return foam_transport(m, j);
    if (!strcmp(op, "flow") || !strcmp(op, "flow-rate")) return flow_command(m, j, now);
    if (!strcmp(op, "flow-surface") || !strcmp(op, "remove-flow-surface")) return flow_surface(m, j);
    if (!strcmp(op, "flow-sink")) return flow_sink(m, j, now);
    if (!strcmp(op, "flow-spray")) return flow_spray(m, c, j, now, default_count);
    if (!strcmp(op, "flow-thickness") || !strcmp(op, "flow-thickness-settings") || !strcmp(op, "remove-flow-thickness"))
        return thickness_command(m, j, now);
    if (!strcmp(op, "surface-water")) return surface_water(m, j);
    if (!strcmp(op, "float-body") || !strcmp(op, "remove-float-body")) return float_body(m, j);
    /* An emitter that joined the simulation: its record is the emitter. */
    if (!strcmp(op, "emitter")) return 0;
    return fail(m, "Unknown simulation op");
}

static const ArgandJsonLimits big = {.bytes = 0, .tokens = 1u << 20, .depth = 0};

/* The log's text, or "[]". */
static ArgandByteView log_text(ArgandSceneContext *c, const ArgandJson **record)
{
    *record = catalog_record(c, "old.simulation");
    const uint32_t at = *record ? argand_json_field(*record, 0, "log") : ARGAND_JSON_NONE;
    if (at == ARGAND_JSON_NONE || argand_json_token(*record, at)->type != ARGAND_JSON_ARRAY) return (ArgandByteView){"[]", 2};
    return argand_json_span(*record, at);
}

/* Replay the log; with next, the command (text) at now after it. */
static ArgandResult replay(ArgandSceneContext *c, Model *m, const ArgandMath *math, ArgandByteView next, double now)
{
    memset(m, 0, sizeof *m);
    m->mesh_sampling = 1;
    const ArgandJson *record;
    const ArgandByteView text = log_text(c, &record);
    ArgandJson *j = NULL;
    ArgandResult r = argand_json_parse(NULL, text, &big, &j, NULL);
    for (uint32_t e = r ? ARGAND_JSON_NONE : argand_json_first(j, 0); !r && e != ARGAND_JSON_NONE; e = argand_json_after(j, 0, e)) {
        const uint32_t cmd = argand_json_field(j, e, "command");
        double at = 0;
        number_at(j, argand_json_field(j, e, "atUs"), &at);
        ArgandJson *one = NULL;
        if ((r = argand_json_parse(NULL, argand_json_span(j, cmd), &big, &one, NULL))) break;
        if (apply_one(m, c, one, at, math)) {
            char message[200];
            snprintf(message, sizeof message, "the simulation's history no longer replays: %s", m->error);
            r = argand_scene_context_fail(c, NULL, message);
        }
        argand_json_destroy(one);
    }
    argand_json_destroy(j);
    if (r || !next.count) return r;
    ArgandJson *one = NULL;
    if ((r = argand_json_parse(NULL, next, &big, &one, NULL))) return r;
    if (apply_one(m, c, one, now, math)) r = argand_scene_context_fail(c, NULL, m->error);
    argand_json_destroy(one);
    return r;
}

/* ---- the element ---- */

static const char *const samplings[] = {"cell", "half-block", "braille", "hybrid"};

static void put_color(CatalogText *t, const char *key, uint32_t v) { catalog_put(t, ",\"%s\":\"#%06x\"", key, v & 0xffffffu); }
static void put_vec(CatalogText *t, const char *key, ArgandVec3 v) { catalog_put(t, ",\"%s\":[%.17g,%.17g,%.17g]", key, v.x, v.y, v.z); }

static ArgandVec3 record_vec(const ArgandJson *r, const char *name, ArgandVec3 fallback)
{
    const uint32_t at = r ? argand_json_field(r, 0, name) : ARGAND_JSON_NONE;
    ArgandVec3 v = fallback;
    return at != ARGAND_JSON_NONE && vector_of(r, at, &v, -1e300, 1e300) ? v : fallback;
}

static int sampling_of(const ArgandJson *r, const char *name, int fallback)
{
    const uint32_t at = r ? argand_json_field(r, 0, name) : ARGAND_JSON_NONE;
    const int k = at != ARGAND_JSON_NONE ? sampling_choice(r, at) : -1;
    return k < 0 ? fallback : k;
}

/* The viewport in the workbench presentation: the screen less the
 * prompt rows and three chrome rows (an inactive prompt has none). */
static uint32_t viewport_rows(ArgandSceneContext *c)
{
    const CatalogSize size = catalog_size(c);
    char presentation[16];
    catalog_text(catalog_record(c, "old.environment"), "presentation", presentation, sizeof presentation, "workbench");
    const int prompt = catalog_bool(catalog_record(c, "old.prompt"), "active", true) ? 1 : 0;
    const int rows = !strcmp(presentation, "canvas") ? (prompt ? (int)size.rows - 1 - 2 : (int)size.rows) : (int)size.rows - prompt - 3;
    return rows < 6 && strcmp(presentation, "canvas") ? 6 : rows < 1 ? 1 : (uint32_t)rows;
}

static void put_rules(CatalogText *t, double individual, double tiles, int overflow, double retention, double fade)
{
    catalog_put(t, ",\"deposits\":{\"maxIndividual\":%.0f,\"maxTiles\":%.0f,\"overflow\":\"%s\",\"retentionUs\":%.0f,\"fadeUs\":%.0f}",
                individual, tiles, overflow ? "merge-to-tile" : "reject", retention, fade);
}

/* old.floor (world.c validates it) as the view's floor. */
static void put_floor(CatalogText *t, ArgandSceneContext *c)
{
    const ArgandJson *f = catalog_record(c, "old.floor");
    char overflow[24];
    catalog_text(f, "overflow", overflow, sizeof overflow, "merge-to-field");
    catalog_put(t, ",\"floor\":{\"enabled\":%s,\"visible\":%s,\"height\":%.17g,\"restitution\":%.17g,\"friction\":%.17g,"
                   "\"settleSpeed\":%.17g,\"reentrainSpeed\":%.17g,\"cellSize\":%.17g,\"alpha\":%.17g,\"evaporation\":%.17g,"
                   "\"wetnessGain\":0.03",
                catalog_bool(f, "enabled", true) ? "true" : "false", catalog_bool(f, "visible", false) ? "true" : "false",
                catalog_number(f, "height", 0), catalog_number(f, "restitution", .18), catalog_number(f, "friction", .65),
                catalog_number(f, "settleSpeed", .6), catalog_number(f, "reentrainWindSpeed", 6), catalog_number(f, "cellSize", 3),
                catalog_number(f, "alpha", .15), catalog_number(f, "evaporation", .04));
    put_rules(t, catalog_number(f, "maxIndividual", 256), catalog_number(f, "maxTiles", 128), strcmp(overflow, "reject-new") != 0,
              catalog_number(f, "retentionMs", 0) * 1000, catalog_number(f, "fadeMs", 0) * 1000);
    catalog_put(t, ",\"sampling\":\"%s\",\"lineColor\":\"#547b77\",\"matteColor\":\"#374238\"}", samplings[sampling_of(f, "sampling", 1)]);
}

static void put_camera(CatalogText *t, ArgandSceneContext *c)
{
    const ArgandJson *cam = catalog_record(c, "old.camera");
    const ArgandVec3 position = record_vec(cam, "position", (ArgandVec3){0, 10, 48});
    catalog_put(t, ",\"camera\":{\"position\":[%.17g,%.17g,%.17g],\"yaw\":%.17g,\"pitch\":%.17g,\"roll\":%.17g,\"fov\":%.17g,"
                   "\"span\":%.17g,\"orthographic\":%s,\"columns\":%u,\"rows\":%u,\"near\":%.17g,\"far\":%.17g}",
                position.x, position.y, position.z, catalog_number(cam, "yaw", 0), catalog_number(cam, "pitch", -8),
                catalog_number(cam, "roll", 0), catalog_number(cam, "fov", 65), catalog_number(cam, "span", 65),
                catalog_bool(cam, "orthographic", false) ? "true" : "false", catalog_size(c).columns, viewport_rows(c),
                catalog_number(cam, "near", .15), catalog_number(cam, "far", 500));
}

static void put_surfaces(CatalogText *t, const Model *m)
{
    catalog_put(t, ",\"surfaces\":[");
    bool first = true;
    for (int i = 0; i < SURFACES; i++) {
        const Surf *q = &m->surfaces[i];
        if (!q->used) continue;
        catalog_put(t, "%s{\"id\":%d,\"hidden\":%s,\"passive\":%s,\"response\":{\"wetnessGain\":%.17g,\"evaporation\":%.17g,"
                       "\"thermalEvaporation\":%.17g,\"heatGain\":%.17g,\"cooling\":%.17g},\"darkening\":%.17g,\"heatStrength\":%.17g",
                    first ? "" : ",", i + 1, q->visible ? "false" : "true", q->collide ? "false" : "true", q->wet_gain, q->evaporation,
                    q->thermal_evaporation, q->heat_gain, q->cooling, q->darkening, q->heat_tint);
        first = false;
        put_color(t, "heatColor", q->heat_color);
        catalog_put(t, ",\"restitution\":%.17g,\"friction\":%.17g,\"settleSpeed\":%.17g,\"reentrainSpeed\":%.17g", q->restitution,
                    q->friction, q->settle, q->reentrain);
        put_rules(t, q->max_individual, q->max_tiles, q->overflow, q->retention_us, q->fade_us);
        if (q->wave_count) {
            catalog_put(t, ",\"waves\":[");
            for (int k = 0; k < q->wave_count; k++)
                catalog_put(t, "%s[%.17g,%.17g,%.17g,%.17g,%.17g]", k ? "," : "", q->waves[k][0], q->waves[k][1], q->waves[k][2],
                            q->waves[k][3], q->waves[k][4]);
            catalog_put(t, "]");
        }
        if (q->foam) {
            catalog_put(t, ",\"foam\":true,\"foamOptions\":{\"sourceRate\":%.17g,\"curvatureThreshold\":%.17g,\"decay\":%.17g,"
                           "\"impactGain\":%.17g}",
                        q->source_rate, q->threshold, q->decay, q->impact_gain);
            put_color(t, "foamColor", q->foam_color);
            catalog_put(t, ",\"current\":[%.17g,%.17g]", q->current[0], q->current[1]);
        }
        if (q->water)
            catalog_put(t, ",\"water\":true,\"waterOptions\":{\"capacity\":%.17g,\"evaporationUs\":%.0f,\"method\":\"step-exponential\"}",
                        q->water_capacity, q->water_evaporation_us);
        if (q->flow) catalog_put(t, ",\"flow\":%u,\"flowStage\":%d,\"referenceFlux\":%.17g", q->flow, q->stage, q->reference);
        catalog_put(t, "}");
    }
    catalog_put(t, "]");
}

static void put_model(CatalogText *t, const Model *m)
{
    catalog_put(t, ",\"meshSampling\":\"%s\",\"triangles\":[", samplings[m->mesh_sampling]);
    for (int i = 0; i < m->mesh_count; i++) {
        const Tri *q = &m->mesh[i];
        catalog_put(t, "%s{\"a\":[%.17g,%.17g,%.17g],\"b\":[%.17g,%.17g,%.17g],\"c\":[%.17g,%.17g,%.17g],\"color\":\"#%06x\","
                       "\"alpha\":%.17g,\"surface\":%d}",
                    i ? "," : "", q->v[0].x, q->v[0].y, q->v[0].z, q->v[1].x, q->v[1].y, q->v[1].z, q->v[2].x, q->v[2].y, q->v[2].z,
                    q->color, q->alpha, q->surface);
    }
    catalog_put(t, "]");
    put_surfaces(t, m);
    catalog_put(t, ",\"thickness\":[");
    bool first = true;
    for (int i = 0; i < SURFACES; i++) {
        const Surf *q = &m->surfaces[i];
        if (!q->thick) continue;
        catalog_put(t, "%s{\"surface\":%d,\"width\":%.17g,\"speed\":%.17g,\"maximumDepth\":%.17g,\"arithmetic\":\"binary64\"",
                    first ? "" : ",", i + 1, q->width, q->speed, q->max_depth);
        first = false;
        put_vec(t, "direction", q->direction);
        catalog_put(t, ",\"changes\":[");
        for (int k = 0; k < q->change_count; k++)
            catalog_put(t, "%s{\"atUs\":%.0f,\"width\":%.17g,\"speed\":%.17g}", k ? "," : "", q->changes[k][0], q->changes[k][1], q->changes[k][2]);
        catalog_put(t, "]}");
    }
    catalog_put(t, "],\"flows\":[");
    first = true;
    for (int i = 0; i < FLOWS; i++) {
        const Flow *f = &m->flows[i];
        if (!f->used) continue;
        catalog_put(t, "%s{\"id\":%u,\"stages\":[", first ? "" : ",", f->id);
        first = false;
        for (int k = 0; k < f->count; k++)
            catalog_put(t, "%s{\"transitUs\":%.0f,\"residenceUs\":%.0f}", k ? "," : "", f->delay[k], f->tail[k]);
        catalog_put(t, "],\"rates\":[");
        for (int k = 0; k < f->epochs; k++) catalog_put(t, "%s{\"atUs\":%.0f,\"rate\":%.17g}", k ? "," : "", f->at[k], f->rate[k]);
        catalog_put(t, "],\"method\":\"step-exponential\"}");
    }
    catalog_put(t, "],\"sinks\":[");
    first = true;
    for (int i = 0; i < SURFACES; i++) {
        const Surf *q = &m->surfaces[i];
        if (!q->sink) continue;
        catalog_put(t, "%s{\"surface\":%d,\"flow\":%u,\"fraction\":%.17g,\"capacity\":%.17g,\"evaporationUs\":%.0f,\"createdUs\":%.0f}",
                    first ? "" : ",", i + 1, q->sink_flow, q->sink_fraction, q->sink_capacity, q->sink_evaporation_us, q->sink_us);
        first = false;
    }
    catalog_put(t, "],\"bodies\":[");
    first = true;
    for (int i = 0; i < BODIES; i++) {
        const Body *b = &m->bodies[i];
        if (!b->used) continue;
        catalog_put(t, "%s{\"id\":%u,\"surface\":%u,\"radius\":%.17g,\"mass\":%.17g,\"fluidDensity\":%.17g,\"gravity\":%.17g,\"drag\":%.17g",
                    first ? "" : ",", b->id, b->surface, b->radius, b->mass, b->density, b->gravity, b->drag);
        first = false;
        put_vec(t, "position", b->position);
        put_vec(t, "velocity", b->velocity);
        put_color(t, "color", b->color);
        catalog_put(t, ",\"hidden\":%s}", b->visible ? "false" : "true");
    }
    catalog_put(t, "]");
}

/* ---- emitters in the simulation ---- */

static const struct { const char *effect; int algorithm; } effects[] = {
    {"weather/pearl-bloom", 4}, {"weather/corona-flare", 4}, {"weather/pinfire", 6}, {"weather/lantern-motes", 3},
    {"weather/rain-threads", 1}, {"weather/snow-dust", 2}, {"weather/chrysanthemum", 4}, {"weather/branchlight", 6},
    {"weather/hearth-spray", 3}, {"weather/wire-rain", 1}, {"weather/pearl-flurry", 2}, {"weather/fractured-sun", 4},
    {"weather/livewire", 6}, {"weather/copper-cinders", 3}, {"weather/slantfall", 1}, {"weather/crystalline-drift", 2},
    {"weather/ejecta-shell", 5}, {"weather/starburst", 4}, {"weather/forked-voltage", 6}, {"weather/solar-cinders", 3},
    {"weather/leaf-ribbon", 0}, {"weather/storm-volume", 1}, {"weather/snowfall-volume", 2}, {"weather/pressure-shell", 5},
    {"weather/thermal-cinders", 3}, {"weather/autumn-drift", 0}, {"weather/silver-squall", 1}, {"weather/snowglobe", 2}};

static int algorithm_of(const char *effect)
{
    for (size_t i = 0; i < sizeof effects / sizeof *effects; i++)
        if (!strcmp(effects[i].effect, effect)) return effects[i].algorithm;
    return -1;
}

static int emitter_algorithm(const ArgandJson *r)
{
    char effect[96];
    catalog_text(r, "effect", effect, sizeof effect, "weather/autumn-drift");
    return algorithm_of(effect);
}

typedef struct WeatherDefaults {
    double count, size_min, size_max, drag, life_min, life_max, running;
    int material, topology;
    const char *shape;
    ArgandVec3 position, extent, velocity, spread, gravity, wind;
    bool deposit, collision;
} WeatherDefaults;

static WeatherDefaults weather_defaults(int algorithm)
{
    WeatherDefaults d = {.count=100,.size_min=.6,.size_max=1.4,.drag=1.4,.life_min=8000,.life_max=14000,.running=8000,
                         .material=1,.shape="box",.position={0,18,0},.extent={28,6,22},
                         .velocity={0,-1,0},.spread={1,1,1},.gravity={0,-4,0},.wind={1.5,0,.8},.deposit=true,.collision=true};
    if (algorithm == RAIN) {
        d.count = 800; d.velocity = (ArgandVec3){1,-20,0}; d.gravity = (ArgandVec3){0,-9,0};
        d.size_min = .04; d.size_max = .18; d.drag = .12; d.deposit = false; d.material = 2;
    } else if (algorithm == SNOW) {
        d.count = 240; d.velocity = (ArgandVec3){0,-.6,0}; d.gravity = (ArgandVec3){0,-1,0};
        d.drag = 2.1; d.size_min = .16; d.size_max = .55; d.material = 2;
    } else if (algorithm == CINDER) {
        d.count = 240; d.position = (ArgandVec3){0,.3,0}; d.extent = (ArgandVec3){3,.4,3}; d.velocity = (ArgandVec3){0,7,0};
        d.spread = (ArgandVec3){2,4,2}; d.gravity = (ArgandVec3){0,-6,0}; d.life_min = 2000; d.life_max = 9000;
        d.size_min = .03; d.size_max = .16;
    } else if (algorithm >= BURST) {
        d.running = 0; d.position = (ArgandVec3){0,10,0}; d.extent = (ArgandVec3){.1,.1,.1}; d.shape = "point";
        d.deposit = d.collision = false; d.gravity = (ArgandVec3){0,-1.5,0}; d.wind = (ArgandVec3){0};
        d.drag = .16; d.life_min = 2200; d.life_max = 6000; d.size_min = .07; d.size_max = .16;
        if (algorithm == NOVA) {
            d.gravity = d.spread = (ArgandVec3){0}; d.topology = 5; d.drag = 0; d.life_min = 4500; d.life_max = 7000;
        } else if (algorithm == ARC) {
            d.gravity = (ArgandVec3){0}; d.shape = "box"; d.extent = (ArgandVec3){15,9,12};
            d.count = 24; d.life_min = 500; d.life_max = 1400;
        }
    }
    return d;
}

static int default_count(ArgandSceneContext *c, double id)
{
    char name[64];
    catalog_record_id("emitter", id, name);
    return (int)weather_defaults(emitter_algorithm(catalog_record(c, name))).count;
}

/* The float family's formulas (glue/float.c). */
static uint32_t material_ink(int material);
static CatalogMaterialStatic sample_material;

static ArgandResult put_emitter(CatalogText *t, ArgandSceneContext *c, const ArgandJson *r, double id, const Model *m, bool *first)
{
    const int a = emitter_algorithm(r);
    const WeatherDefaults d = weather_defaults(a);
    const int material = (int)catalog_number(r, "old.material", d.material);
    uint32_t color;
    if (sample_material) {
        double alpha;
        const ArgandResult result = sample_material(c, material, "material", &color, &alpha);
        if (result) return result;
        if (alpha != 1)
            return argand_scene_context_fail(c, "material", "A translucent material is not drawn by the catalog vocabulary in a simulation");
    } else {
        color = material_ink(material);
    }
    static const char *const names[] = {"leaf", "rain", "snow", "cinder", "burst", "nova", "arc"};
    static const char *const shapes[] = {"point", "box", "sphere", "disc", "line"};
    static const char *const endings[] = {"drain", "settle", "dissolve", "gust", "quench", "disperse"};
    const double seed_default = (double)argand_hash32((uint32_t)catalog_number(catalog_record(c, "old.shell"), "seed", 2030) ^ (uint32_t)id);
    const double created = catalog_number(r, "old.atUs", 0);
    const double start = catalog_number(r, "startTimeUs", created);
    char shape_name[16], ending_name[16], schedule[24], distribution[16];
    catalog_text(r, "shape", shape_name, sizeof shape_name, d.shape);
    catalog_text(r, "endStyle", ending_name, sizeof ending_name, "drain");
    catalog_text(r, "schedule", schedule, sizeof schedule, "uniform");
    catalog_text(r, "distribution", distribution, sizeof distribution, "legacy");
    int shape = 1, ending = 0;
    for (int k = 0; k < 5; k++) if (!strcmp(shapes[k], shape_name)) shape = k;
    for (int k = 0; k < 6; k++) if (!strcmp(endings[k], ending_name)) ending = k;
    static const char *const sdk_shapes[] = {"point", "box", "sphere", "disc", "line"};
    const char *sdk_shape = shape == 2 && !strcmp(distribution, "uniform") ? "ellipsoid" : sdk_shapes[shape];
    /* Colliders: the floor alone unless an explicit selection. */
    const uint32_t colliders = argand_json_field(r, 0, "colliders");
    bool floor_hit = true;
    char list[256] = "";
    if (colliders != ARGAND_JSON_NONE) {
        floor_hit = false;
        const uint32_t fl = argand_json_field(r, colliders, "floor"), surfaces = argand_json_field(r, colliders, "surfaces");
        if (fl != ARGAND_JSON_NONE) floor_hit = argand_json_token(r, fl)->type == ARGAND_JSON_TRUE;
        size_t n = 0;
        for (uint32_t s = surfaces != ARGAND_JSON_NONE ? argand_json_first(r, surfaces) : ARGAND_JSON_NONE; s != ARGAND_JSON_NONE; s = argand_json_after(r, surfaces, s))
            n += (size_t)snprintf(list + n, sizeof list - n, "%s%.0f", n ? "," : "", argand_json_token(r, s)->number);
    }
    catalog_put(t, "%s{\"id\":%.0f,\"seed\":%.0f,\"shape\":\"%s\",\"count\":%.0f,\"cycles\":%.0f,\"rate\":%.17g,\"jitter\":%s,"
                   "\"startUs\":%.0f,\"runningUs\":%.0f,\"gapUs\":%.0f,\"lifeMinUs\":%.0f,\"lifeMaxUs\":%.0f",
                *first ? "" : ",", id, catalog_number(r, "seed", seed_default), sdk_shape, catalog_number(r, "count", catalog_number(r, "rate", 0) > 0 ? 0 : d.count),
                catalog_number(r, "cycles", 1), catalog_number(r, "rate", 0), strcmp(schedule, "seeded-jitter") ? "false" : "true", start,
                catalog_number(r, "runningTimeMs", d.running) * 1000, catalog_number(r, "gapMs", 0) * 1000,
                catalog_number(r, "lifetimeMinMs", d.life_min) * 1000, catalog_number(r, "lifetimeMaxMs", d.life_max) * 1000);
    *first = false;
    put_vec(t, "position", record_vec(r, "position", d.position));
    put_vec(t, "extent", record_vec(r, "extent", d.extent));
    put_vec(t, "velocity", record_vec(r, "velocity", d.velocity));
    put_vec(t, "spread", record_vec(r, "spread", d.spread));
    put_vec(t, "gravity", record_vec(r, "gravity", d.gravity));
    put_vec(t, "wind", record_vec(r, "wind", d.wind));
    put_vec(t, "windVariation", record_vec(r, "windVariation", (ArgandVec3){.8, .15, 1}));
    put_vec(t, "shapeWeights", record_vec(r, "shapeWeights", (ArgandVec3){1, 0, 0}));
    catalog_put(t, ",\"drag\":%.17g,\"sizeMin\":%.17g,\"sizeMax\":%.17g,\"windScale\":%.17g,\"windPeriod\":%.17g,\"flutter\":%s,"
                   "\"thermal\":%s,\"flutterHz\":%.17g,\"flutterAmount\":%.17g,\"lift\":%.17g,\"heat\":%.17g,\"radius\":%.17g",
                catalog_number(r, "drag", d.drag), catalog_number(r, "sizeMin", d.size_min), catalog_number(r, "sizeMax", d.size_max),
                catalog_number(r, "windScale", 12), catalog_number(r, "windPeriodSeconds", 6), a == 0 || a == 2 ? "true" : "false",
                a == 3 ? "true" : "false", catalog_number(r, "flutterHz", 1.4), catalog_number(r, "flutterAmount", .5),
                catalog_number(r, "lift", .3), catalog_number(r, "heat", 12), catalog_number(r, "radius", 6));
    catalog_put(t, ",\"collision\":%s,\"floor\":%s,\"wets\":%s,\"heats\":%s,\"deposit\":%s,\"colliders\":[%s],\"contact\":\"%s\"",
                catalog_bool(r, "collision", d.collision) ? "true" : "false", floor_hit && !list[0] ? "true" : "false", a == 1 ? "true" : "false",
                a == 3 ? "true" : "false", catalog_bool(r, "deposit", d.deposit) ? "true" : "false", list,
                a == 1 ? "splash" : a == 3 ? "settle" : "rest");
    catalog_put(t, ",\"ending\":\"%s\",\"tailUs\":%.0f,\"alpha\":%.17g,\"birthFadeUs\":%.0f,\"deathFadeUs\":%.0f,\"trailUs\":%.0f",
                endings[ending], catalog_number(r, "tailMs", 3000) * 1000, catalog_number(r, "alpha", .95),
                catalog_number(r, "birthFadeMs", 120) * 1000, catalog_number(r, "deathFadeMs", 700) * 1000, catalog_number(r, "trailMs", 120) * 1000);
    put_color(t, "color", color);
    catalog_put(t, ",\"sampling\":\"%s\"", samplings[sampling_of(r, "sampling", 2)]);
    for (int i = 0; i < EMITTERS; i++)
        if (m->sprays[i].used && m->sprays[i].emitter == id)
            catalog_put(t, ",\"sprayFlow\":%u,\"sprayFraction\":%.17g,\"particleVolume\":%.17g,\"sprayUs\":%.0f", m->sprays[i].flow,
                        m->sprays[i].fraction, m->sprays[i].volume, m->sprays[i].at);
    const ArgandVec3 tumble = record_vec(r, "tumble", (ArgandVec3){45, 65, 90});
    catalog_put(t, ",\"painter\":{\"callback\":\"float-weather\",\"params\":{\"algorithm\":\"%s\",\"tumble\":[%.17g,%.17g,%.17g],"
                   "\"surfaceAlpha\":%.17g,\"vein\":%.17g,\"curl\":%.17g,\"backTint\":%.17g,\"twoSided\":%s",
                names[a], tumble.x, tumble.y, tumble.z, catalog_number(r, "surfaceAlpha", .22), catalog_number(r, "veinContrast", .75),
                catalog_number(r, "curl", 0), catalog_number(r, "backTint", .3), catalog_bool(r, "twoSided", true) ? "true" : "false");
    put_vec(t, "birthOrientation", record_vec(r, "birthOrientation", (ArgandVec3){0}));
    catalog_put(t, ",\"topology\":%.0f,\"profile\":%d,\"coreUs\":%.0f,\"nearDistance\":%.17g,\"farDistance\":%.17g,\"farFadeDistance\":%.17g}}}",
                catalog_number(r, "topology", d.topology), a == NOVA ? 2 : 0, catalog_number(r, "coreMs", 120) * 1000,
                catalog_number(r, "nearDistance", .001), catalog_number(r, "farDistance", 10000), catalog_number(r, "farFadeDistance", 0));
    return ARGAND_RESULT_OK;
}

/* ---- the world while a simulation exists ---- */

static bool simulating(ArgandSceneContext *c)
{
    const ArgandJson *record;
    const ArgandByteView log = log_text(c, &record);
    return log.count > 2;
}

static bool element_exists(ArgandSceneContext *c, const char *id)
{
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        if (!strcmp(argand_scene_context_element_at(c, i, &op), id)) return true;
    }
    return false;
}

static const ArgandMath *ribbon_math;

static ArgandResult compose(ArgandSceneContext *c, const Model *m)
{
    const ArgandJson *env = catalog_record(c, "old.environment");
    uint32_t background = 0x111018;
    catalog_color(env, "background", &background);
    char style[16];
    catalog_text(env, "style", style, sizeof style, "solid");
    if (catalog_number(env, "stars", 150) != 0)
        return argand_scene_context_fail(c, "environment.stars", "the starfield of a simulation is not drawn by the catalog vocabulary so far");
    if (strcmp(style, "solid"))
        return argand_scene_context_fail(c, "environment.style", "background styles of a simulation are not drawn by the catalog vocabulary so far");
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"simulation-view\",\"id\":\"shell.simulation\",\"parent\":\"shell.stage\"");
    put_color(&t, "background", background);
    catalog_put(&t, ",\"sampling\":\"%s\"", samplings[sampling_of(env, "sampling", 3)]);
    put_camera(&t, c);
    put_floor(&t, c);
    put_model(&t, m);
    catalog_put(&t, ",\"emitters\":[");
    bool first = true, burst = false;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *id = argand_scene_context_element_at(c, i, &op);
        if (strcmp(op, "catalog.emitter")) continue;
        const ArgandJson *r = catalog_record(c, id);
        char effect[96];
        catalog_text(r, "effect", effect, sizeof effect, "weather/autumn-drift");
        const int algorithm = algorithm_of(effect);
        /* Ejecta also needs the source's optical age, hue and transform. */
        if (algorithm < 0 || !strcmp(effect, "weather/ejecta-shell")) {
            catalog_text_free(&t);
            return argand_scene_context_fail(c, "effect", "The emitter's appearance is not drawn by the catalog vocabulary in a simulation");
        }
        burst |= algorithm == BURST;
        const ArgandResult emitted = put_emitter(&t, c, r, atof(id + strlen("old.emitter-")), m, &first);
        if (emitted) { catalog_text_free(&t); return emitted; }
    }
    catalog_put(&t, "],\"math\":\"float-table-math\",\"waveMath\":\"float-wave-math\",\"random\":\"float-random\"%s}",
                burst ? ",\"painters\":\"float-weather-cores\"" : "");
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

/* The simulation is the world once it draws something: triangles, bodies
 * or emitters. Until then the shell's world stands (a bare flow or surface
 * draws nothing); the view, mounted later, simulates
 * from time zero, so nothing logged before is lost. */
static bool draws(ArgandSceneContext *c, const Model *m)
{
    if (m->mesh_count) return true;
    for (int i = 0; i < BODIES; i++)
        if (m->bodies[i].used) return true;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        argand_scene_context_element_at(c, i, &op);
        if (!strcmp(op, "catalog.emitter")) return true;
    }
    return false;
}

static ArgandResult sync_world(ArgandSceneContext *c)
{
    Model *m = simulating(c) ? malloc(sizeof *m) : NULL;
    ArgandResult r = simulating(c) && !m ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK;
    if (!r && m) r = replay(c, m, ribbon_math, (ArgandByteView){NULL, 0}, 0);
    if (!r && m && draws(c, m)) r = compose(c, m);
    else if (!r && element_exists(c, "shell.simulation")) {
        CatalogText t = {0};
        catalog_put(&t, "{\"op\":\"remove\",\"id\":\"shell.simulation\"}");
        r = catalog_run(c, &t);
        catalog_text_free(&t);
    }
    free(m);
    return r;
}

/* The command as the log keeps it: the op and every supported field present. */
static void put_command(CatalogText *t, const ArgandSceneArgs *a, const CatalogOp *op)
{
    catalog_put(t, "{\"op\":\"%s\"", op->name);
    for (const char *p = op->supported; p && *p;) {
        while (*p == ' ') p++;
        const char *end = strchr(p, ' ');
        const size_t k = end ? (size_t)(end - p) : strlen(p);
        char name[64];
        snprintf(name, sizeof name, "%.*s", (int)k, p);
        p += k;
        uint32_t token;
        const ArgandJson *j = k ? argand_scene_json(argand_scene_get(a, name), &token) : NULL;
        if (!j) continue;
        const ArgandByteView span = argand_json_span(j, token);
        catalog_put(t, ",\"%s\":%.*s", name, (int)span.count, span.data);
    }
    catalog_put(t, "}");
}

static const ArgandSceneField log_fields[] = {
    {.name = "log", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE,
     .help = "The catalog simulation commands in order, each {atUs, command}, replayed into the simulation-view element."},
};

static ArgandResult log_realize(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    if (argand_scene_context_node(c).tree) return ARGAND_RESULT_OK;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId out;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c),
                                                   (ArgandMountOptions){.enabled = false, .focusable = false, .hit_testable = false}, &box, &out);
    return r ? r : argand_scene_context_bind(c, out);
}

static ArgandResult log_append(ArgandSceneContext *c, const CatalogText *command, double now)
{
    const ArgandJson *record;
    const ArgandByteView log = log_text(c, &record);
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.simulation\",\"id\":\"old.simulation\",\"parent\":\"shell.records\",\"log\":%.*s%s{\"atUs\":%.0f,\"command\":",
                (int)(log.count - 1), log.data, log.count > 2 ? "," : "", now);
    catalog_put(&t, "%.*s}]}", (int)command->length, command->data);
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

/* A simulation op: validated by replaying the log with it, then logged. */
static ArgandResult op_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    const CatalogOp *op = user;
    CatalogText command = {0};
    put_command(&command, a, op);
    if (command.failed) return ARGAND_RESULT_ALLOCATION_FAILED;
    const double now = (double)argand_scene_context_time(c);
    Model *m = malloc(sizeof *m);
    ArgandResult r = m ? replay(c, m, ribbon_math, (ArgandByteView){command.data, command.length}, now) : ARGAND_RESULT_ALLOCATION_FAILED;
    free(m);
    if (!r) r = log_append(c, &command, now);
    catalog_text_free(&command);
    return r ? r : sync_world(c);
}

/* ---- emitter and floor: WORLD's ops, the simulation's while it exists ---- */

static CatalogOp world_emitter, world_floor;

static const char *const emitter_sim_fields =
    "id effect seed count runningTimeMs startTimeUs position extent velocity spread gravity wind windVariation drag lift flutterHz "
    "flutterAmount tumble sizeMin sizeMax lifetimeMinMs lifetimeMaxMs material alpha deposit collision colliders shape distribution "
    "schedule endStyle tailMs heat radius trailMs birthFadeMs deathFadeMs windScale windPeriodSeconds shapeWeights cycles gapMs rate "
    "veinContrast curl backTint twoSided sampling surfaceAlpha birthOrientation topology coreMs nearDistance farDistance farFadeDistance";

static bool listed(const char *list, const char *name)
{
    const size_t n = strlen(name);
    for (const char *p = list; p && *p;) {
        while (*p == ' ') p++;
        const char *end = strchr(p, ' ');
        const size_t k = end ? (size_t)(end - p) : strlen(p);
        if (k == n && !strncmp(p, name, n)) return true;
        p += k;
    }
    return false;
}

/* Fail on a present field the active route does not list. */
static ArgandResult route_fields(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *all, const char *route)
{
    for (const char *p = all; p && *p;) {
        while (*p == ' ') p++;
        const char *end = strchr(p, ' ');
        const size_t k = end ? (size_t)(end - p) : strlen(p);
        char name[64];
        snprintf(name, sizeof name, "%.*s", (int)k, p);
        p += k;
        if (k && argand_scene_present(argand_scene_get(a, name)) && !listed(route, name))
            return argand_scene_context_fail(c, name, simulating(c) ? "field not supported by the catalog vocabulary in a simulation"
                                                                : "field not supported by the catalog vocabulary");
    }
    return ARGAND_RESULT_OK;
}

static char emitter_all[2048], emitter_drives[512];

static ArgandResult range(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double lo, double hi, bool whole, const char *message)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= lo && x <= hi && (!whole || x == floor(x)) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, message);
}

static ArgandResult vector_range(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double lo, double hi)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    for (size_t k = 0; argand_scene_present(v) && k < 3; k++) {
        const double x = argand_scene_number(argand_scene_item(v, k));
        if (!(x >= lo && x <= hi)) return argand_scene_context_fail(c, name, "Invalid vector parameter");
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult choice_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, const char *list)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const ArgandByteView s = argand_scene_text(v);
    char text[32];
    snprintf(text, sizeof text, "%.*s", (int)s.count, s.data);
    return listed(list, text) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid choice");
}

/* commands.c emitter, for an emitter in the simulation. */
static ArgandResult sim_emitter_check(ArgandSceneContext *c, const ArgandSceneArgs *a)
{
    ArgandResult r = route_fields(c, a, emitter_all, emitter_sim_fields);
    if (r) return r;
    const double id = argand_scene_number(argand_scene_get(a, "id"));
    char name[64];
    catalog_record_id("emitter", id, name);
    if (catalog_record(c, name)) return argand_scene_context_fail(c, NULL, "Emitter already exists; use forces/stop or clear before replacement");
    size_t emitters = 0;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        argand_scene_context_element_at(c, i, &op);
        emitters += !strcmp(op, "catalog.emitter");
    }
    if (emitters >= EMITTERS) return argand_scene_context_fail(c, NULL, "Emitter capacity");
    const ArgandSceneArg effect = argand_scene_get(a, "effect");
    if (argand_scene_present(effect)) {
        const ArgandByteView v = argand_scene_text(effect);
        char text[96];
        snprintf(text, sizeof text, "%.*s", (int)v.count, v.data);
        const int algorithm = algorithm_of(text);
        if (algorithm < 0) return argand_scene_context_fail(c, "effect", "Unknown native particle effect");
        if (!strcmp(text, "weather/ejecta-shell"))
            return argand_scene_context_fail(c, "effect", "Ejecta-shell optics are not drawn by the catalog vocabulary in a simulation");
    }
    if (!r) r = range(c, a, "count", 0, 100000, true, "Invalid integer parameter: count");
    if (!r) r = range(c, a, "rate", 0, 10000, false, "Invalid numeric parameter: rate");
    if (!r && argand_scene_present(argand_scene_get(a, "rate")) && argand_scene_present(argand_scene_get(a, "count")))
        r = argand_scene_context_fail(c, NULL, "Use rate or count, not both");
    if (!r) r = range(c, a, "cycles", 1, 10000, true, "Invalid integer parameter: cycles");
    if (!r) r = range(c, a, "gapMs", 0, 60000, false, "Invalid duration: gapMs");
    if (!r && argand_scene_number(argand_scene_get(a, "rate")) > 0 && argand_scene_present(argand_scene_get(a, "cycles")) && argand_scene_number(argand_scene_get(a, "cycles")) != 1)
        r = argand_scene_context_fail(c, NULL, "Rate emission does not use repeat cycles");
    if (!r) r = range(c, a, "veinContrast", 0, 1, false, "Invalid numeric parameter: veinContrast");
    if (!r) r = range(c, a, "curl", -2, 2, false, "Invalid numeric parameter: curl");
    if (!r) r = range(c, a, "backTint", 0, 1, false, "Invalid numeric parameter: backTint");
    if (!r) r = choice_in(c, a, "sampling", "cell half braille hybrid");
    if (!r) r = range(c, a, "surfaceAlpha", 0, 1, false, "Invalid numeric parameter: surfaceAlpha");
    if (!r) r = range(c, a, "topology", 0, 5, true, "Invalid burst topology");
    if (!r) r = range(c, a, "coreMs", 0, 10000, false, "Invalid duration: coreMs");
    if (!r) r = range(c, a, "nearDistance", .001, 1000, false, "Invalid distance: nearDistance");
    if (!r) r = range(c, a, "farDistance", .01, 10000, false, "Invalid distance: farDistance");
    if (!r) r = range(c, a, "farFadeDistance", 0, 10000, false, "Invalid distance: farFadeDistance");
    if (!r) r = range(c, a, "seed", 0, 4294967295.0, true, "Seed uint32");
    if (!r) r = range(c, a, "runningTimeMs", 0, 86400000000.0 / 1000, false, "Invalid duration: runningTimeMs");
    if (!r) r = range(c, a, "startTimeUs", (double)argand_scene_context_time(c), CATALOG_LAST_US, true, "Emitter cannot be scheduled in the past");
    if (!r) r = range(c, a, "lifetimeMinMs", 1, 3600000, false, "Lifetime bounds");
    if (!r) r = range(c, a, "lifetimeMaxMs", 1, 3600000, false, "Lifetime bounds");
    if (!r) r = vector_range(c, a, "position", -16000, 16000);
    if (!r) r = vector_range(c, a, "extent", 0, 2000);
    if (!r) r = vector_range(c, a, "velocity", -256, 256);
    if (!r) r = vector_range(c, a, "spread", 0, 128);
    if (!r) r = vector_range(c, a, "birthOrientation", -3600, 3600);
    if (!r) r = vector_range(c, a, "gravity", -256, 256);
    if (!r) r = vector_range(c, a, "wind", -256, 256);
    if (!r) r = vector_range(c, a, "windVariation", 0, 128);
    if (!r) r = vector_range(c, a, "tumble", -720, 720);
    if (!r) r = vector_range(c, a, "shapeWeights", 0, 1);
    if (!r) r = range(c, a, "drag", 0, 30, false, "Invalid numeric parameter: drag");
    if (!r) r = range(c, a, "lift", 0, 20, false, "Invalid numeric parameter: lift");
    if (!r) r = range(c, a, "flutterHz", 0, 30, false, "Invalid numeric parameter: flutterHz");
    if (!r) r = range(c, a, "flutterAmount", 0, 10, false, "Invalid numeric parameter: flutterAmount");
    if (!r) r = range(c, a, "sizeMin", .005, 64, false, "Invalid numeric parameter: sizeMin");
    if (!r) r = range(c, a, "sizeMax", .005, 64, false, "Invalid numeric parameter: sizeMax");
    if (!r) r = range(c, a, "alpha", 0, 1, false, "Invalid numeric parameter: alpha");
    if (!r) r = range(c, a, "heat", 0, 64, false, "Invalid numeric parameter: heat");
    if (!r) r = range(c, a, "radius", .1, 200, false, "Invalid numeric parameter: radius");
    if (!r) r = range(c, a, "windScale", .1, 1000, false, "Invalid numeric parameter: windScale");
    if (!r) r = range(c, a, "windPeriodSeconds", .1, 120, false, "Invalid numeric parameter: windPeriodSeconds");
    if (!r) r = range(c, a, "material", 0, 15, true, "Invalid material id");
    if (!r) r = choice_in(c, a, "shape", "point box sphere disc line");
    if (!r) r = choice_in(c, a, "distribution", "legacy uniform");
    if (!r) r = choice_in(c, a, "schedule", "uniform seeded-jitter");
    if (!r) r = choice_in(c, a, "endStyle", "drain settle dissolve gust quench disperse");
    if (!r) r = range(c, a, "tailMs", 0, 3600000, false, "Invalid duration: tailMs");
    if (!r) r = range(c, a, "trailMs", 0, 2000, false, "Invalid duration: trailMs");
    if (!r) r = range(c, a, "birthFadeMs", 0, 60000, false, "Invalid duration: birthFadeMs");
    if (!r) r = range(c, a, "deathFadeMs", 0, 60000, false, "Invalid duration: deathFadeMs");
    if (r) return r;
    /* The merged emitter's rules, over the algorithm's defaults. */
    char effect_text[96] = "weather/autumn-drift";
    if (argand_scene_present(effect)) snprintf(effect_text, sizeof effect_text, "%.*s", (int)argand_scene_text(effect).count, argand_scene_text(effect).data);
    const int algorithm = algorithm_of(effect_text);
    const WeatherDefaults defaults = weather_defaults(algorithm);
#define MERGED(name, fallback) (argand_scene_present(argand_scene_get(a, name)) ? argand_scene_number(argand_scene_get(a, name)) : (fallback))
    const double size_min = MERGED("sizeMin", defaults.size_min), size_max = MERGED("sizeMax", defaults.size_max);
    const double life_min = MERGED("lifetimeMinMs", defaults.life_min), life_max = MERGED("lifetimeMaxMs", defaults.life_max);
    const double start = MERGED("startTimeUs", (double)argand_scene_context_time(c)), running = MERGED("runningTimeMs", defaults.running) * 1000;
    const double cycles = MERGED("cycles", 1), gap = MERGED("gapMs", 0) * 1000;
    const double near_distance = MERGED("nearDistance", .001), far_distance = MERGED("farDistance", 10000);
    const double far_fade = MERGED("farFadeDistance", 0);
#undef MERGED
    if (!(near_distance < far_distance && far_fade <= far_distance-near_distance))
        return argand_scene_context_fail(c, "farDistance", "Invalid emitter distance fade bounds");
    if (argand_scene_present(argand_scene_get(a, "surfaceAlpha")) && algorithm != 0)
        return argand_scene_context_fail(c, NULL, "surfaceAlpha is a leaf surface setting");
    if (!(life_min >= 1 && life_min <= life_max)) return argand_scene_context_fail(c, NULL, "Lifetime bounds");
    if (!(size_min <= size_max)) return argand_scene_context_fail(c, NULL, "Size bounds");
    const ArgandSceneArg weights = argand_scene_get(a, "shapeWeights");
    if (argand_scene_present(weights) && !(argand_scene_number(argand_scene_item(weights, 0)) + argand_scene_number(argand_scene_item(weights, 1)) +
                                           argand_scene_number(argand_scene_item(weights, 2)) > 0))
        return argand_scene_context_fail(c, NULL, "Positive shape weight required");
    if (start + (running + gap) * (cycles - 1) + running > CATALOG_LAST_US) return argand_scene_context_fail(c, NULL, "Emission exceeds scene clock range");
    const ArgandSceneArg end_style = argand_scene_get(a, "endStyle");
    if (argand_scene_present(end_style) && argand_scene_text(end_style).count == 6 && !memcmp(argand_scene_text(end_style).data, "quench", 6) &&
        algorithm != CINDER && algorithm != BURST && algorithm != NOVA)
        return argand_scene_context_fail(c, NULL, "Unsupported effect ending");
    const ArgandSceneArg distribution = argand_scene_get(a, "distribution"), shape = argand_scene_get(a, "shape");
    if (argand_scene_present(distribution) && argand_scene_text(distribution).count == 7 &&
        !(argand_scene_present(shape) && argand_scene_text(shape).count == 6 && !memcmp(argand_scene_text(shape).data, "sphere", 6)))
        return argand_scene_context_fail(c, "distribution", "the uniform distribution of shapes other than the sphere is not drawn by the catalog vocabulary so far");
    /* The deposit and collision the emitter has: given, or its algorithm's. */
    const ArgandSceneArg deposit = argand_scene_get(a, "deposit"), collision = argand_scene_get(a, "collision");
    const bool deposits = argand_scene_present(deposit) ? argand_scene_bool(deposit) : defaults.deposit;
    const bool collides = argand_scene_present(collision) ? argand_scene_bool(collision) : defaults.collision;
    const ArgandSceneArg colliders = argand_scene_get(a, "colliders");
    if (argand_scene_present(colliders)) {
        r = catalog_members(c, colliders, "colliders", "floor surfaces");
        uint32_t token;
        const ArgandJson *j = argand_scene_json(colliders, &token);
        const uint32_t fl = argand_json_field(j, token, "floor"), surfaces = argand_json_field(j, token, "surfaces");
        const bool floor_hit = fl != ARGAND_JSON_NONE && argand_json_token(j, fl)->type == ARGAND_JSON_TRUE;
        if (!r && fl != ARGAND_JSON_NONE && argand_json_token(j, fl)->type != ARGAND_JSON_TRUE && argand_json_token(j, fl)->type != ARGAND_JSON_FALSE)
            r = argand_scene_context_fail(c, "colliders.floor", "Collider floor must be boolean");
        if (!r && surfaces != ARGAND_JSON_NONE && (argand_json_token(j, surfaces)->type != ARGAND_JSON_ARRAY || argand_json_token(j, surfaces)->count > SURFACES))
            r = argand_scene_context_fail(c, "colliders.surfaces", "Bounded collider surface array required");
        Model *m = r ? NULL : malloc(sizeof *m);
        if (!r && !m) r = ARGAND_RESULT_ALLOCATION_FAILED;
        if (!r) r = replay(c, m, ribbon_math, (ArgandByteView){NULL, 0}, 0);
        uint32_t mask = 0;
        size_t count = 0;
        for (uint32_t s = !r && surfaces != ARGAND_JSON_NONE ? argand_json_first(j, surfaces) : ARGAND_JSON_NONE; !r && s != ARGAND_JSON_NONE;
             s = argand_json_after(j, surfaces, s), count++) {
            double n;
            if (!number_at(j, s, &n) || !(n >= 1 && n <= SURFACES) || n != floor(n)) r = argand_scene_context_fail(c, "colliders.surfaces", "Invalid collider surface id");
            else if (!named(m, n)) r = argand_scene_context_fail(c, "colliders.surfaces", "Collider surface does not exist");
            else if (mask & (1u << (int)n)) r = argand_scene_context_fail(c, "colliders.surfaces", "Duplicate collider surface id");
            else mask |= 1u << (int)n;
        }
        free(m);
        if (!r && floor_hit && count)
            r = argand_scene_context_fail(c, "colliders.floor", "the floor and surfaces together are not drawn by the catalog vocabulary so far");
        if (!r && deposits && !floor_hit && !count) r = argand_scene_context_fail(c, NULL, "Deposition requires a selected collider");
    }
    if (!r && deposits && !collides) r = argand_scene_context_fail(c, NULL, "Deposition requires collision");
    return r;
}

/* An emitter with a field WORLD's route does not take joins the simulation
 * (and with it the world); every other emitter keeps WORLD's route. */
static bool beyond_world(const ArgandSceneArgs *a)
{
    for (const char *p = emitter_sim_fields; *p;) {
        while (*p == ' ') p++;
        const char *end = strchr(p, ' ');
        const size_t k = end ? (size_t)(end - p) : strlen(p);
        char name[64];
        snprintf(name, sizeof name, "%.*s", (int)k, p);
        p += k;
        if (k && argand_scene_present(argand_scene_get(a, name)) && !listed(world_emitter.supported, name)) return true;
    }
    return false;
}

static ArgandResult emitter_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    if (simulating(c) || beyond_world(a)) return sim_emitter_check(c, a);
    ArgandResult r = route_fields(c, a, emitter_all, world_emitter.supported);
    return r ? r : world_emitter.check ? world_emitter.check(c, a, &world_emitter) : ARGAND_RESULT_OK;
}

/* The record keeps its creation time (the emitter's start). */
static ArgandResult emitter_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    char id[64];
    catalog_record_id("emitter", argand_scene_number(argand_scene_get(a, "id")), id);
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.emitter\",\"id\":\"%s\",\"old.atUs\":%lld}", id, (long long)argand_scene_context_time(c));
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    if (r) return r;
    if (!simulating(c) && beyond_world(a)) {
        CatalogText marker = {0};
        catalog_put(&marker, "{\"op\":\"emitter\",\"id\":%.0f}", argand_scene_number(argand_scene_get(a, "id")));
        r = log_append(c, &marker, (double)argand_scene_context_time(c));
        catalog_text_free(&marker);
        if (r) return r;
    }
    if (simulating(c)) return sync_world(c);
    return world_emitter.apply ? world_emitter.apply(c, a, &world_emitter) : ARGAND_RESULT_OK;
}

static ArgandResult floor_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    return world_floor.check ? world_floor.check(c, a, &world_floor) : ARGAND_RESULT_OK;
}

static ArgandResult floor_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    if (!simulating(c)) return world_floor.apply ? world_floor.apply(c, a, &world_floor) : ARGAND_RESULT_OK;
    const ArgandJson *floor = catalog_record(c, "old.floor");
    char overflow[24];
    catalog_text(floor, "overflow", overflow, sizeof overflow, "merge-to-field");
    if (!strcmp(overflow, "merge-to-field") && !(catalog_number(floor, "maxTiles", 128) > 0))
        return argand_scene_context_fail(c, NULL, "Merge-to-field requires a bounded nonempty tile destination");
    const double retention = catalog_number(floor, "retentionMs", 0);
    if (retention && catalog_number(floor, "fadeMs", 0) > retention) return argand_scene_context_fail(c, NULL, "Deposit fade must fit retention duration");
    return sync_world(c);
}

/* ---- registration ---- */

static ArgandResult register_simulation(ArgandScene *scene, const ArgandMath *math, CatalogMaterialStatic material_static)
{
    sample_material = material_static;
    ribbon_math = math;
    static const ArgandSceneOp log = {.name = "catalog.simulation", .help = "The catalog simulation commands, in order, with their scene times.",
                                      .kind = ARGAND_SCENE_OP_ELEMENT, .fields = log_fields, .field_count = 1, .apply = log_realize};
    ArgandResult r = argand_scene_register(scene, &log);
    static const struct { const char *name, *supported, *drives; } ops[] = {
        {"surface", "id collisionEnabled renderVisible restitution friction settleSpeed reentrainWindSpeed maxIndividual maxTiles overflow "
                    "retentionMs fadeMs wetnessGain evaporation heatGain cooling thermalEvaporation wetnessDarkening heatColor heatTintStrength",
         "simulation-view surfaces: response, darkening, heat tint, contact, deposit rules"},
        {"mesh", "triangles sampling append subdivisions", "simulation-view triangles and meshSampling"},
        {"ribbon", "points width widths up closed miterLimit color alpha surfaceId sampling append interpolation subdivisions",
         "argand_ribbon_triangles (the Newton square root) into simulation-view triangles"},
        {"model-import", "schema units coordinates vertices materials triangles transform sampling append", "simulation-view triangles"},
        {"waterfall", "channelSurfaceId sheetSurfaceId flowId channelStage sheetStage referenceFlux drop color alpha",
         "simulation-view triangles (the falling sheet) and surface flow bindings"},
        {"mesh-style", "triangleIndex alpha color sampling", "simulation-view triangle colors, alphas and meshSampling"},
        {"surface-waves", "surfaceId waves", "simulation-view surface waves"},
        {"surface-foam", "surfaceId enabled sourceRate curvatureThreshold decay impactGain color", "simulation-view surface foam"},
        {"surface-foam-transport", "surfaceId velocity", "simulation-view surface current"},
        {"flow", "id flux stages", "simulation-view flows: stages and rate history"},
        {"flow-rate", "id flux", "simulation-view flow rate history"},
        {"flow-surface", "surfaceId flowId stage referenceFlux", "simulation-view surface flow, flowStage, referenceFlux"},
        {"remove-flow-surface", "surfaceId", "simulation-view surface flow binding"},
        {"flow-sink", "surfaceId flowId fraction evaporationUs capacity", "simulation-view sinks"},
        {"flow-spray", "flowId emitterId fraction particleVolume", "simulation-view emitter sprayFlow, sprayFraction, particleVolume, sprayUs"},
        {"flow-thickness", "surfaceId width speed maxDepth direction", "simulation-view thickness"},
        {"flow-thickness-settings", "surfaceId width speed", "simulation-view thickness changes"},
        {"remove-flow-thickness", "surfaceId", "simulation-view thickness"},
        {"surface-water", "surfaceId capacity evaporationUs", "simulation-view surface water cells"},
        {"float-body", "id surfaceId position velocity mass radius fluidDensity gravity drag visible color", "simulation-view bodies (spheres)"},
        {"remove-float-body", "id", "simulation-view bodies"},
    };
    for (size_t i = 0; !r && i < sizeof ops / sizeof *ops; i++)
        r = catalog_implement(scene, &(CatalogOp){.name = ops[i].name, .supported = ops[i].supported, .drives = ops[i].drives,
                                                  .apply = op_apply, .flags = CATALOG_NO_RECORD});
    /* The emitter and floor: WORLD's route, unless a simulation exists. */
    const CatalogOp *emitter = catalog_implementation("emitter"), *floor = catalog_implementation("floor");
    if (!r && emitter) {
        world_emitter = *emitter;
        snprintf(emitter_drives, sizeof emitter_drives, "in a simulation: simulation-view emitters (float-weather painters); otherwise: %s",
                 world_emitter.drives ? world_emitter.drives : "");
        snprintf(emitter_all, sizeof emitter_all, "%s", emitter_sim_fields);
        for (const char *p = world_emitter.supported; p && *p;) {
            while (*p == ' ') p++;
            const char *end = strchr(p, ' ');
            const size_t k = end ? (size_t)(end - p) : strlen(p);
            char name[64];
            snprintf(name, sizeof name, "%.*s", (int)k, p);
            p += k;
            if (k && !listed(emitter_all, name)) {
                const size_t n = strlen(emitter_all);
                snprintf(emitter_all + n, sizeof emitter_all - n, " %s", name);
            }
        }
        r = catalog_implement(scene, &(CatalogOp){.name = "emitter", .supported = emitter_all,
                                                  .drives = emitter_drives,
                                                  .check = emitter_check, .apply = emitter_apply, .realize = world_emitter.realize,
                                                  .layer = world_emitter.layer, .flags = world_emitter.flags, .fixed = world_emitter.fixed});
    }
    if (!r && floor) {
        world_floor = *floor;
        r = catalog_implement(scene, &(CatalogOp){.name = "floor", .supported = world_floor.supported,
                                                  .drives = "in a simulation: simulation-view floor; otherwise: see world.c",
                                                  .check = floor_check, .apply = floor_apply, .realize = world_floor.realize,
                                                  .layer = world_floor.layer, .flags = world_floor.flags, .fixed = world_floor.fixed});
    }
    return r ? r : catalog_add_shell_hook(sync_world);
}
