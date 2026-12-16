/* A map from colors to colors, made of pairs. */
#include <argand/color_map.h>

#include "allocator.h"
#include "color_internal.h"
#include "component_internal.h"
#include "color_map_internal.h"

#include <string.h>

/* Steps of 8 from 0 to 248, and 255. A color between them is blended from the corners of its tetrahedron. */
enum { STEPS = 33, NODES = STEPS * STEPS * STEPS, SLOTS = 2 * ARGAND_COLOR_MAP_PAIRS };
static const double ONE = 256; /* A channel is kept in 256ths of a byte. */

typedef struct Lab { double v[3]; } Lab;
/* The encoded bytes of a node's color in 256ths; `known` once it has been worked out. */
typedef struct Node { uint16_t v[3], known; } Node;

struct ArgandColorMap {
    ArgandAllocator allocator;
    uint32_t count;
    uint64_t identity;                 /* Of the pairs, never zero: maps of the same pairs show the same. */
    double turn[3][3], shift[3];       /* The affine map that comes nearest to all pairs. */
    Lab from[ARGAND_COLOR_MAP_PAIRS], rest[ARGAND_COLOR_MAP_PAIRS]; /* Where a pair starts, and what the affine map leaves of it. */
    ArgandColorPair pairs[ARGAND_COLOR_MAP_PAIRS];
    uint16_t slots[SLOTS];             /* The pairs by color, one more than the index; zero is free. */
    Node nodes[NODES];
};
ARGAND_DECLARE_ALIGNMENT(ArgandColorMap);

static Lab lab_of(ArgandRgba c)
{
    const double r = argand_srgb_decode_byte(c.red), g = argand_srgb_decode_byte(c.green), b = argand_srgb_decode_byte(c.blue);
    if (c.red == c.green && c.green == c.blue) return (Lab){{argand_cbrt(r), 0, 0}};
    const double l = argand_cbrt(0.4122214708*r + 0.5363325363*g + 0.0514459929*b);
    const double m = argand_cbrt(0.2119034982*r + 0.6806995451*g + 0.1073969566*b);
    const double s = argand_cbrt(0.0883024619*r + 0.2817188376*g + 0.6299787005*b);
    return (Lab){{0.2104542553*l + 0.7936177850*m - 0.0040720468*s, 1.9779984951*l - 2.4285922050*m + 0.4505937099*s,
                  0.0259040371*l + 0.7827717662*m - 0.8086757660*s}};
}

static Lab turned(const ArgandColorMap *map, const Lab *c)
{
    Lab out;
    for (int i = 0; i < 3; ++i) out.v[i] = map->turn[i][0]*c->v[0] + map->turn[i][1]*c->v[1] + map->turn[i][2]*c->v[2] + map->shift[i];
    return out;
}

static uint32_t key_of(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }
static uint32_t slot_of(uint32_t key) { return (key * 2654435761u >> 16) % SLOTS; }

/* The pair that starts at exactly this color, or NULL. */
static const ArgandColorPair *exact(const ArgandColorMap *map, uint32_t key)
{
    for (uint32_t at = slot_of(key);; at = (at + 1) % SLOTS) {
        if (!map->slots[at]) return NULL;
        const ArgandColorPair *pair = &map->pairs[map->slots[at] - 1];
        if (key_of(pair->from) == key) return pair;
    }
}

/* The affine map nearest to the pairs, drawn toward the identity where they say little: a few pairs shift the colors,
 * many in a row turn dark to light. */
static void fit(ArgandColorMap *map, const Lab *to)
{
    const double n = map->count, hold = .0005 * n;
    Lab a = {{0}}, b = {{0}};
    for (uint32_t i = 0; i < map->count; ++i)
        for (int k = 0; k < 3; ++k) { a.v[k] += map->from[i].v[k] / n; b.v[k] += to[i].v[k] / n; }
    double s[3][3] = {{hold, 0, 0}, {0, hold, 0}, {0, 0, hold}}, t[3][3] = {{hold, 0, 0}, {0, hold, 0}, {0, 0, hold}};
    for (uint32_t i = 0; i < map->count; ++i)
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                s[r][c] += (map->from[i].v[r] - a.v[r]) * (map->from[i].v[c] - a.v[c]);
                t[r][c] += (to[i].v[r] - b.v[r]) * (map->from[i].v[c] - a.v[c]);
            }
    double inverse[3][3];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            inverse[c][r] = s[(r + 1) % 3][(c + 1) % 3]*s[(r + 2) % 3][(c + 2) % 3] - s[(r + 1) % 3][(c + 2) % 3]*s[(r + 2) % 3][(c + 1) % 3];
    const double determinant = s[0][0]*inverse[0][0] + s[0][1]*inverse[1][0] + s[0][2]*inverse[2][0];
    for (int r = 0; r < 3; ++r) {
        map->shift[r] = b.v[r];
        for (int c = 0; c < 3; ++c) {
            map->turn[r][c] = (t[r][0]*inverse[0][c] + t[r][1]*inverse[1][c] + t[r][2]*inverse[2][c]) / determinant;
            map->shift[r] -= map->turn[r][c] * a.v[c];
        }
    }
}

size_t argand_color_map_size_(void) { return sizeof(ArgandColorMap); }

ArgandResult argand_color_map_init_(void *memory, const ArgandColorPair *pairs, size_t count)
{
    if (!pairs || !count || count > ARGAND_COLOR_MAP_PAIRS) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColorMap *map = memory;
    memset(map, 0, sizeof *map);
    map->count = (uint32_t)count;
    Lab to[ARGAND_COLOR_MAP_PAIRS];
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t key = key_of(pairs[i].from);
        if (exact(map, key)) return ARGAND_RESULT_INVALID_ARGUMENT;
        uint32_t at = slot_of(key);
        while (map->slots[at]) at = (at + 1) % SLOTS;
        map->pairs[i] = pairs[i];
        map->slots[at] = (uint16_t)(i + 1);
        map->from[i] = lab_of(pairs[i].from);
        to[i] = lab_of(pairs[i].to);
    }
    map->identity = 14695981039346656037u;
    for (uint32_t i = 0; i < count; ++i)
        map->identity = ((map->identity ^ key_of(pairs[i].from)) * 1099511628211u ^ key_of(pairs[i].to)) * 1099511628211u;
    if (!map->identity) map->identity = 1;
    fit(map, to);
    for (uint32_t i = 0; i < count; ++i) {
        const Lab near = turned(map, &map->from[i]);
        for (int k = 0; k < 3; ++k) map->rest[i].v[k] = to[i].v[k] - near.v[k];
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_map_create(const ArgandAllocator *allocator, const ArgandColorPair *pairs, size_t count, ArgandColorMap **out)
{
    ArgandAllocator resolved;
    if (!out || !argand_allocator_get(allocator, &resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColorMap *map = argand_allocate(&resolved, sizeof *map, ARGAND_ALIGNMENT(ArgandColorMap));
    if (!map) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult result = argand_color_map_init_(map, pairs, count);
    map->allocator = resolved;
    if (result != ARGAND_RESULT_OK) {
        argand_release(&resolved, map, sizeof *map, ARGAND_ALIGNMENT(ArgandColorMap));
        return result;
    }
    *out = map;
    return ARGAND_RESULT_OK;
}

size_t argand_color_map_story_pairs_(const ArgandPagePalette *from, const ArgandPagePalette *to, ArgandColorPair out[ARGAND_PAGE_ROLES])
{
    size_t count = 0;
    for (int i = 0; i < ARGAND_PAGE_ROLES; ++i) {
        bool seen = false;
        for (size_t k = 0; k < count && !seen; ++k) seen = key_of(out[k].from) == key_of(from->roles[i]);
        if (!seen) out[count++] = (ArgandColorPair){from->roles[i], to->roles[i]};
    }
    return count;
}

ArgandResult argand_color_map_story(const ArgandAllocator *allocator, const ArgandPagePalette *from, const ArgandPagePalette *to, ArgandColorMap **out)
{
    if (!from || !to || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColorPair pairs[ARGAND_PAGE_ROLES];
    const size_t count = argand_color_map_story_pairs_(from, to, pairs);
    return argand_color_map_create(allocator, pairs, count, out);
}

uint64_t argand_color_map_identity(const ArgandColorMap *map) { return map ? map->identity : 0; }

void argand_color_map_destroy(ArgandColorMap *map)
{
    if (!map) return;
    const ArgandAllocator allocator = map->allocator;
    argand_release(&allocator, map, sizeof *map, ARGAND_ALIGNMENT(ArgandColorMap));
}

/* Linear light of an OKLab color; whether a screen can show it. */
static bool light_of(const Lab *c, double amount, double out[3])
{
    double l = c->v[0] + (0.3963377774*c->v[1] + 0.2158037573*c->v[2]) * amount, m = c->v[0] - (0.1055613458*c->v[1] + 0.0638541728*c->v[2]) * amount,
           s = c->v[0] - (0.0894841775*c->v[1] + 1.2914855480*c->v[2]) * amount;
    l *= l * l;
    m *= m * m;
    s *= s * s;
    out[0] = 4.0767416621*l - 3.3077115913*m + 0.2309699292*s;
    out[1] = -1.2684380046*l + 2.6097574011*m - 0.3413193965*s;
    out[2] = -0.0041960863*l - 0.7034186147*m + 1.7076147010*s;
    for (int k = 0; k < 3; ++k) if (out[k] < -1e-4 || out[k] > 1.0001) return false;
    return true;
}

static uint16_t stored(double linear)
{
    const double byte = argand_srgb_encode(linear < 0 ? 0 : linear > 1 ? 1 : linear) * 255;
    return (uint16_t)(byte * ONE + .5);
}

/* A step in hue counts three times a step in lightness, so that an accent does not pull at the greys beside it; and the
 * third power of the distance keeps a blend of two pairs close to even. Both were chosen over every pair of the stock
 * palettes: the greys of each stay in order in all the others. What no screen can show keeps its lightness and hue and
 * loses as much of its color as it must: with each channel cut off by itself a near black came out yellow on a page that
 * is light, and not white. */
static void work_out(const ArgandColorMap *map, Node *node, uint32_t x, uint32_t y, uint32_t z)
{
    const ArgandRgba c = {(uint8_t)(x == 32 ? 255 : x * 8), (uint8_t)(y == 32 ? 255 : y * 8), (uint8_t)(z == 32 ? 255 : z * 8), 255};
    const Lab at = lab_of(c);
    Lab to = turned(map, &at);
    double sum = 0, rest[3] = {0};
    for (uint32_t i = 0; i < map->count; ++i) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += (k ? 9 : 1) * (at.v[k] - map->from[i].v[k]) * (at.v[k] - map->from[i].v[k]);
        const double weight = 1 / (d*sqrt(d) + 1e-9);
        sum += weight;
        for (int k = 0; k < 3; ++k) rest[k] += weight * map->rest[i].v[k];
    }
    for (int k = 0; k < 3; ++k) to.v[k] += rest[k] / sum;
    to.v[0] = to.v[0] < 0 ? 0 : to.v[0] > 1 ? 1 : to.v[0];
    double light[3];
    if (!light_of(&to, 1, light)) {
        double less = 0, more = 1;
        for (int step = 0; step < 12; ++step) {
            const double middle = (less + more) / 2;
            if (light_of(&to, middle, light)) less = middle; else more = middle;
        }
        (void)light_of(&to, less, light);
    }
    for (int k = 0; k < 3; ++k) node->v[k] = stored(light[k]);
    node->known = 1;
}

static const Node *node_at(const ArgandColorMap *map, uint32_t x, uint32_t y, uint32_t z)
{
    Node *node = (Node *)&map->nodes[(x * STEPS + y) * STEPS + z]; /* What is worked out is kept: see the header. */
    if (!node->known) work_out(map, node, x, y, z);
    return node;
}

ArgandRgba argand_color_map_apply(const ArgandColorMap *map, ArgandRgba color)
{
    if (!map || !color.alpha) return color;
    const ArgandColorPair *pair = exact(map, key_of(color));
    if (pair) return (ArgandRgba){pair->to.red, pair->to.green, pair->to.blue, color.alpha};
    const uint8_t channel[3] = {color.red, color.green, color.blue};
    uint32_t at[3], part[3], order[3] = {0, 1, 2};
    for (int k = 0; k < 3; ++k) {
        at[k] = channel[k] >> 3;
        /* In 56ths, which 8 and the 7 of the last step both divide. */
        part[k] = channel[k] < 248 ? (channel[k] & 7u) * 7 : (channel[k] - 248u) * 8;
    }
    /* From the near corner to the far one along the largest part first: the four corners of one tetrahedron. */
    for (int i = 0; i < 2; ++i)
        for (int k = 0; k < 2 - i; ++k)
            if (part[order[k]] < part[order[k + 1]]) { const uint32_t swap = order[k]; order[k] = order[k + 1]; order[k + 1] = swap; }
    uint32_t sum[3] = {0}, before = 56;
    for (int corner = 0; corner < 4; ++corner) {
        const uint32_t next = corner < 3 ? part[order[corner]] : 0, weight = before - next;
        if (weight) {
            const Node *node = node_at(map, at[0], at[1], at[2]);
            for (int k = 0; k < 3; ++k) sum[k] += weight * node->v[k];
        }
        if (corner < 3) ++at[order[corner]];
        before = next;
        if (!before) break;
    }
    return (ArgandRgba){(uint8_t)((sum[0] + 28 * 256) / (56 * 256)), (uint8_t)((sum[1] + 28 * 256) / (56 * 256)), (uint8_t)((sum[2] + 28 * 256) / (56 * 256)), color.alpha};
}

ArgandResult argand_color_map_shade(void *map, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    if (!map || !sample || !out || !keep) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = sample->below;
    out->style.foreground = argand_color_map_apply(map, out->style.foreground);
    out->style.background = argand_color_map_apply(map, out->style.background);
    *keep = true;
    return ARGAND_RESULT_OK;
}
