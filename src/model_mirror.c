#include "model_mirror_internal.h"

#include "allocator.h"
#include "color_internal.h"
#include "spatial_mesh_internal.h"

#include <math.h>
#include <string.h>

/* The map is an octahedron unfolded into a square: every direction is in it once, and nowhere is it more than twice as
 * coarse as elsewhere. A step in it is 1.1 degrees at the most. */
enum { SIDE = 256 };
/* A light is this wide in the mirror, so that none falls between two places of the map: the cosine of 1.4 degrees. */
static const double SPREAD = 0x1.ffd8dfa8becd4p-1;
static const float GLINT = 0.85f;
/* In the middle of it is a spark with an edge, which is what makes a mirror look hard: the map is too coarse for one, so
 * each place of it knows the brightest light near it, and the surface asks how far off that is. Its radius squared, for
 * 0.45 degrees; how much brighter it is than the light itself, which most often makes it as bright as can be; and how much
 * of the light is around it. */
static const float SPARK = 6.2e-5f, SPARKLE = 6.0f, HALO = 0.6f;

typedef struct Spark { float toward[3], light[3]; } Spark;

struct ModelMirror {
    ArgandAllocator allocator;
    float *map;                     /* SIDE * SIDE of red, green and blue, in linear light. */
    Spark *sparks;                  /* As many: the brightest light near each place. */
    uint64_t mapped;                /* The lights in it. */
    float ground[3], right[3], up[3], backward[3], key[3], strength;
    bool parallel, keyed;
    uint64_t stamp;
};
ARGAND_DECLARE_ALIGNMENT(ModelMirror);
ARGAND_DECLARE_ALIGNMENT(float);
ARGAND_DECLARE_ALIGNMENT(Spark);

/* By way of double: tools/use_bundled_math.py knows the functions for that. */
static float root_of(float v) { return (float)sqrt((double)v); }
static float size_of(float v) { return (float)fabs((double)v); }
static int floor_of(float v) { return (int)floor((double)v); }

static uint64_t mixed(uint64_t hash, const void *bytes, size_t count)
{
    const unsigned char *at = bytes;
    while (count) {
        uint64_t word = 0;
        const size_t n = count < sizeof word ? count : sizeof word;
        memcpy(&word, at, n);
        hash = (hash ^ word) * UINT64_C(0x9e3779b97f4a7c15);
        hash ^= hash >> 32;
        at += n;
        count -= n;
    }
    return hash;
}

/* ---- the map ---------------------------------------------------------- */

static void place_of(const float d[3], float *x, float *y)
{
    const float sum = size_of(d[0]) + size_of(d[1]) + size_of(d[2]);
    float u = d[0] / sum, v = d[1] / sum;
    if (d[2] < 0) {
        const float a = (1 - size_of(v)) * (u < 0 ? -1.0f : 1.0f), b = (1 - size_of(u)) * (v < 0 ? -1.0f : 1.0f);
        u = a;
        v = b;
    }
    *x = (u * 0.5f + 0.5f) * SIDE - 0.5f;
    *y = (v * 0.5f + 0.5f) * SIDE - 0.5f;
}

/* Over an edge of the square one comes back in on the same edge, as far from its other end. */
static size_t index_of(int x, int y)
{
    if (x < 0) { x = -1 - x; y = SIDE - 1 - y; } else if (x >= SIDE) { x = 2 * SIDE - 1 - x; y = SIDE - 1 - y; }
    if (y < 0) { y = -1 - y; x = SIDE - 1 - x; } else if (y >= SIDE) { y = 2 * SIDE - 1 - y; x = SIDE - 1 - x; }
    return ((size_t)y * SIDE + (size_t)x) * 3;
}

static ArgandVec3 toward_of(size_t index)
{
    double u = ((double)(index / 3 % SIDE) + 0.5) * 2 / SIDE - 1, v = ((double)(index / 3 / SIDE) + 0.5) * 2 / SIDE - 1;
    const double z = 1 - fabs(u) - fabs(v);
    if (z < 0) {
        const double a = (1 - fabs(v)) * (u < 0 ? -1 : 1), b = (1 - fabs(u)) * (v < 0 ? -1 : 1);
        u = a;
        v = b;
    }
    const double length = sqrt(u * u + v * v + z * z);
    return (ArgandVec3){u / length, v / length, z / length};
}

typedef struct Told { uint64_t hash; } Told;

static ArgandResult tell(void *user, ArgandVec3 toward, ArgandRgba color, double alpha)
{
    Told *told = user;
    const double all[4] = {toward.x, toward.y, toward.z, alpha};
    told->hash = mixed(mixed(told->hash, all, sizeof all), &color, sizeof color);
    return ARGAND_RESULT_OK;
}

/* Whether a spark is the one seen of two in one place, whatever their order. */
static bool outshines(const Spark *a, const Spark *b)
{
    const float most = a->light[0] + a->light[1] + a->light[2], other = b->light[0] + b->light[1] + b->light[2];
    return most != other ? most > other : memcmp(a, b, sizeof *a) > 0;
}

/* Of two lights in one place the brighter is seen, so their order does not count. */
static ArgandResult put(void *user, ArgandVec3 toward, ArgandRgba color, double alpha)
{
    enum { REACH = 4 };             /* Further than SPREAD where the map is finest. */
    ModelMirror *m = user;
    float *map = m->map;
    const double light[3] = {argand_srgb_decode_byte(color.red) * alpha, argand_srgb_decode_byte(color.green) * alpha,
                             argand_srgb_decode_byte(color.blue) * alpha};
    float x, y;
    place_of((const float[3]){(float)toward.x, (float)toward.y, (float)toward.z}, &x, &y);
    const int left = floor_of(x + 0.5f), top = floor_of(y + 0.5f);
    const Spark spark = {{(float)toward.x, (float)toward.y, (float)toward.z}, {(float)light[0], (float)light[1], (float)light[2]}};
    for (int j = top - 1; j <= top + 1; ++j)
        for (int i = left - 1; i <= left + 1; ++i) {
            Spark *at = m->sparks + index_of(i, j) / 3;
            if (outshines(&spark, at)) *at = spark;
        }
    for (int j = top - REACH; j <= top + REACH; ++j)
        for (int i = left - REACH; i <= left + REACH; ++i) {
            const size_t at = index_of(i, j);
            const ArgandVec3 d = toward_of(at);
            const double near = (d.x * toward.x + d.y * toward.y + d.z * toward.z - SPREAD) / (1 - SPREAD);
            if (!(near > 0)) continue;
            const double share = (near >= 0.5 ? 1 : near * 2) * (double)HALO;
            for (int k = 0; k < 3; ++k) if ((float)(light[k] * share) > map[at + (size_t)k]) map[at + (size_t)k] = (float)(light[k] * share);
        }
    return ARGAND_RESULT_OK;
}

static void copied(float out[3], ArgandVec3 v)
{
    out[0] = (float)v.x;
    out[1] = (float)v.y;
    out[2] = (float)v.z;
}

static double product(ArgandVec3 a, ArgandVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

ArgandResult argand_model_mirror_look(ModelMirror **mirror, const ArgandAllocator *allocator, const ArgandModelViewOptions *options,
                                      const ArgandSpatialCamera *camera, const ArgandSpatialProjection *projection, const ArgandNode *node,
                                      SeenLights lights)
{
    enum { SIZE = SIDE * SIDE * 3 };
    ModelMirror *m = *mirror;
    if (!m) {
        if (!(m = argand_allocate(allocator, sizeof *m, ARGAND_ALIGNMENT(ModelMirror)))) return ARGAND_RESULT_ALLOCATION_FAILED;
        memset(m, 0, sizeof *m);
        m->allocator = *allocator;
        if (!(m->map = argand_allocate(allocator, SIZE * sizeof *m->map, ARGAND_ALIGNMENT(float))) ||
            !(m->sparks = argand_allocate(allocator, SIZE / 3 * sizeof *m->sparks, ARGAND_ALIGNMENT(Spark)))) {
            argand_model_mirror_destroy(m);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        *mirror = m;
    }
    /* The lights are asked for each time, since a callback may give others without a word; they are drawn when they are others. */
    Told told = {1};
    lights.light = tell;
    lights.user = &told;
    ArgandResult result = node->lights(node->state, &lights);
    if (result != ARGAND_RESULT_OK) return result;
    told.hash |= 1;
    if (told.hash != m->mapped) {
        memset(m->map, 0, SIZE * sizeof *m->map);
        memset(m->sparks, 0, SIZE / 3 * sizeof *m->sparks);
        m->mapped = 0;
        lights.light = put;
        lights.user = m;
        if ((result = node->lights(node->state, &lights)) != ARGAND_RESULT_OK) return result;
        m->mapped = told.hash;
    }
    m->ground[0] = (float)argand_srgb_decode_byte(lights.ground.red);
    m->ground[1] = (float)argand_srgb_decode_byte(lights.ground.green);
    m->ground[2] = (float)argand_srgb_decode_byte(lights.ground.blue);
    copied(m->right, lights.right);
    copied(m->up, lights.up);
    copied(m->backward, lights.backward);
    ArgandVec3 key = options->light.direction;
    if (!options->light.view_space) key = (ArgandVec3){product(key, camera->right), product(key, camera->up), product(key, camera->backward)};
    const double length = sqrt(product(key, key));
    m->keyed = length > 0;
    copied(m->key, m->keyed ? (ArgandVec3){-key.x / length, -key.y / length, -key.z / length} : (ArgandVec3){0});
    m->strength = (float)options->mirror.strength;
    m->parallel = projection->kind == ARGAND_SPATIAL_ORTHOGRAPHIC;
    const uint32_t parallel = m->parallel;
    uint64_t stamp = mixed(m->mapped, m->ground, sizeof m->ground);
    stamp = mixed(mixed(mixed(stamp, m->right, sizeof m->right), m->up, sizeof m->up), m->backward, sizeof m->backward);
    stamp = mixed(mixed(mixed(stamp, m->key, sizeof m->key), &m->strength, sizeof m->strength), &parallel, sizeof parallel);
    m->stamp = stamp ? stamp : 1;
    return ARGAND_RESULT_OK;
}

void argand_model_mirror_destroy(ModelMirror *m)
{
    if (!m) return;
    const ArgandAllocator allocator = m->allocator;
    argand_release(&allocator, m->map, SIDE * SIDE * 3 * sizeof *m->map, ARGAND_ALIGNMENT(float));
    argand_release(&allocator, m->sparks, SIDE * SIDE * sizeof *m->sparks, ARGAND_ALIGNMENT(Spark));
    argand_release(&allocator, m, sizeof *m, ARGAND_ALIGNMENT(ModelMirror));
}

uint64_t argand_model_mirror_stamp(const ModelMirror *m) { return m ? m->stamp : 0; }

/* ---- the surface ------------------------------------------------------ */

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void light_from(const ModelMirror *m, const float d[3], float out[3])
{
    float x, y;
    place_of(d, &x, &y);
    const int left = floor_of(x), top = floor_of(y);
    const float over = x - (float)left, down = y - (float)top;
    const float *a = m->map + index_of(left, top), *b = m->map + index_of(left + 1, top);
    const float *c = m->map + index_of(left, top + 1), *e = m->map + index_of(left + 1, top + 1);
    for (int k = 0; k < 3; ++k) {
        const float high = a[k] + (b[k] - a[k]) * over, low = c[k] + (e[k] - c[k]) * over;
        out[k] = high + (low - high) * down;
    }
    const Spark *spark = m->sparks + index_of(floor_of(x + 0.5f), floor_of(y + 0.5f)) / 3;
    const float off[3] = {spark->toward[0] - d[0], spark->toward[1] - d[1], spark->toward[2] - d[2]};
    const float inside = (SPARK - dot(off, off)) / SPARK * 4;       /* Its edge is an eighth of it wide. */
    if (inside > 0) for (int k = 0; k < 3; ++k) out[k] += spark->light[k] * SPARKLE * (inside < 1 ? inside : 1);
}

void argand_model_mirror_shine(const ModelMirror *m, const float at[3], const float normal[3], const float base[3], float light[3])
{
    float sight[3] = {0, 0, -1};
    if (!m->parallel) {
        const float far = root_of(dot(at, at));
        if (!(far > 0)) return;
        for (int k = 0; k < 3; ++k) sight[k] = at[k] / far;
    }
    if (!(dot(normal, normal) > 0.25f)) return;     /* No surface here. */
    const float into = 2 * dot(sight, normal);
    float back[3], way[3], seen[3];
    for (int k = 0; k < 3; ++k) back[k] = sight[k] - into * normal[k];
    for (int k = 0; k < 3; ++k) way[k] = back[0] * m->right[k] + back[1] * m->up[k] + back[2] * m->backward[k];
    light_from(m, way, seen);
    float glint = m->keyed ? dot(back, m->key) : 0;
    glint = glint > 0 ? glint : 0;
    for (int k = 0; k < 5; ++k) glint *= glint;
    for (int k = 0; k < 3; ++k) {
        const float thrown = base[k] * (m->ground[k] + seen[k] + GLINT * glint);
        light[k] += (thrown - light[k]) * m->strength;
    }
}

ArgandRgba argand_model_mirror_color(const ModelMirror *m, ArgandVec3 at, ArgandVec3 normal, ArgandRgba base, ArgandRgba lit)
{
    const float place[3] = {(float)at.x, (float)at.y, (float)at.z}, facing[3] = {(float)normal.x, (float)normal.y, (float)normal.z};
    const float own[3] = {(float)argand_srgb_decode_byte(base.red), (float)argand_srgb_decode_byte(base.green), (float)argand_srgb_decode_byte(base.blue)};
    float light[3] = {(float)argand_srgb_decode_byte(lit.red), (float)argand_srgb_decode_byte(lit.green), (float)argand_srgb_decode_byte(lit.blue)};
    argand_model_mirror_shine(m, place, facing, own, light);
    return (ArgandRgba){argand_srgb_encode_byte(light[0]), argand_srgb_encode_byte(light[1]), argand_srgb_encode_byte(light[2]), lit.alpha};
}

static ArgandVec3 unit(ArgandVec3 v)
{
    const double length = sqrt(product(v, v));
    return length > 0 ? (ArgandVec3){v.x / length, v.y / length, v.z / length} : (ArgandVec3){0};
}

void argand_model_normals(const ArgandSpatialMesh *mesh, const ArgandVec3 *at, ArgandVec3 *faces, ArgandVec3 *vertices)
{
    if (vertices) for (size_t i = 0; i < mesh->vertex_count; ++i) vertices[i] = (ArgandVec3){0};
    for (size_t f = 0; f < mesh->face_count; ++f) {
        const uint32_t *k = mesh->faces[f].indices;
        const ArgandVec3 a = at[k[0]], b = at[k[1]], c = at[k[2]];
        const ArgandVec3 u = {b.x - a.x, b.y - a.y, b.z - a.z}, v = {c.x - a.x, c.y - a.y, c.z - a.z};
        const ArgandVec3 n = {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        if (faces) faces[f] = unit(n);
        for (int i = 0; vertices && i < 3; ++i) {       /* A larger face counts for more. */
            vertices[k[i]].x += n.x;
            vertices[k[i]].y += n.y;
            vertices[k[i]].z += n.z;
        }
    }
    if (vertices) for (size_t i = 0; i < mesh->vertex_count; ++i) vertices[i] = unit(vertices[i]);
}
