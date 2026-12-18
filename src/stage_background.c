/* Stage backgrounds: the pattern field with ripple impulses, and the star
 * and nova lattice, as backdrop layers. Integer formulas throughout; the
 * field's color is the pattern material's. */
#include "stage_background_internal.h"

#include "allocator.h"

#include <math.h>
#include <string.h>

enum { ACTIVE_LIMIT = 512 };

struct ArgandStage {
    ArgandStageBackground o;
    ArgandStageImpulse impulses[ARGAND_STAGE_IMPULSES];
    /* The impulses live at the last drawn time and size: x, y, strength,
     * nova, time low and high words, id. */
    int32_t active[ACTIVE_LIMIT][8];
    uint32_t active_count;
    uint64_t active_time;
    ArgandCellSize active_size;
    bool active_valid;
    ArgandAllocator allocator;
    size_t bytes;
};

static const char *const names[] = {"solid", "linear", "diagonal", "wave", "rotating-linear", "plasma", "concentric",
                                    "moire", "aurora", "interference", "chevrons", "diamond"};
static const char *const descriptions[] = {
    "The base color alone under the stars and ripples.",
    "Bands sweeping across the columns.",
    "Bands sweeping along the diagonal.",
    "Bands bent by a sine running down the rows.",
    "Bands turning about a pivot.",
    "Four sines across the columns, rows, diagonal and rings, drifting apart.",
    "Rings spreading from the focus.",
    "Two close sines beating against each other.",
    "Curtains hanging from the top, bending in a slow wave.",
    "Three crossing sines.",
    "Zigzag bands.",
    "Diamonds widening from the focus.",
};

size_t argand_stage_background_count(void) { return sizeof names / sizeof *names; }

ArgandResult argand_stage_background_info(size_t index, ArgandNameInfo *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_stage_background_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (ArgandNameInfo){names[index], descriptions[index]};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_stage_background_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < argand_stage_background_count(); ++i)
        if (!strcmp(name, names[i])) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandRgba rgba_of(uint32_t c) { return (ArgandRgba){(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255}; }
static uint32_t packed_of(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

ArgandResult argand_stage_background_stock(const char *name, ArgandStageBackground *out)
{
    size_t index;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult r = argand_stage_background_find(name, &index);
    if (r) return r;
    static const ArgandRgba stars[] = {{0xb6, 0xa4, 0xc4, 255}, {0x9f, 0xb9, 0xb0, 255}, {0xc7, 0xbc, 0xa7, 255},
                                       {0x9c, 0xac, 0xca, 255}, {0xc6, 0xa0, 0xaa, 255}, {0xad, 0xbd, 0xbb, 255}};
    static const uint32_t glyphs[] = {'.', 0xb7, 0x2219, 0x22c5, 0x2801, 0x2802, 0x2804, 0x2840, 0x2808, 0x2810, 0x2820, 0x2880};
    static const uint32_t novas[] = {0xb7, 0x2219, '*', 0x2726, 0x2727};
    ArgandStageBackground b;
    memset(&b, 0, sizeof b);
    b.pattern = argand_pattern_material_defaults();
    b.pattern.kind = (ArgandPattern)index;
    b.grid = ARGAND_GLYPHS_HALF_BLOCK;
    b.ink = rgba_of(0xe2d9c9);
    b.stars = true;
    b.seed = 7319;
    b.star_density = 38; b.star_min_ms = 4400; b.star_range_ms = 8200; b.star_duty = 540; b.star_peak = 730;
    b.star_attack = 340;
    b.star_glyphs = glyphs;
    b.star_glyph_count = 12;
    b.star_colors = stars;
    b.star_color_count = 6;
    b.nova_chance = 30; b.nova_cycle_ms = 45000; b.nova_duration_ms = 3600;
    b.nova_glyphs = novas;
    b.nova_glyph_count = 5;
    b.ripple_speed = 2560; b.ripple_width = 384; b.ripple_life_ms = 3200; b.ripple_opacity = 280; b.ripple_rings = 2;
    *out = b;
    return ARGAND_RESULT_OK;
}

static bool within(int64_t v, int64_t lo, int64_t hi) { return v >= lo && v <= hi; }

bool argand_stage_background_valid(const ArgandStageBackground *b)
{
    const ArgandGlyphStyle grid = b ? argand_glyph_style_or(b->grid, ARGAND_GLYPHS_CELL) : ARGAND_GLYPHS_AS_DRAWN;
    if (!b || !argand_pattern_material_valid(&b->pattern) ||
        (grid != ARGAND_GLYPHS_CELL && grid != ARGAND_GLYPHS_HALF_BLOCK && grid != ARGAND_GLYPHS_HALF_COLUMNS && grid != ARGAND_GLYPHS_BRAILLE)) return false;
    const int64_t day = 86400000;
    if (!within(b->star_density, 0, 1000) || !within(b->star_duty, 0, 1000) || !within(b->star_peak, 0, 1000) ||
        !within(b->star_attack, 0, 1000) || !within(b->nova_chance, 0, 1000) || !within(b->ripple_opacity, 0, 1000) ||
        !within(b->star_min_ms, 1, day) || !within(b->star_range_ms, 0, day) || !within(b->nova_cycle_ms, 1, day) ||
        !within(b->nova_duration_ms, 1, day) || !within(b->ripple_life_ms, 1, day) ||
        !b->star_glyph_count || !b->star_glyphs || !b->star_color_count || !b->star_colors ||
        !b->nova_glyph_count || !b->nova_glyphs || !within(b->ripple_speed, 0, 1000000) ||
        !within(b->ripple_width, 1, 1048576) || !within(b->ripple_rings, 0, 16) || b->impulse_count > ARGAND_STAGE_IMPULSES ||
        (b->impulse_count && !b->impulses))
        return false;
    for (size_t i = 0; i < b->impulse_count; ++i) {
        const ArgandStageImpulse *e = &b->impulses[i];
        if (!within(e->x, -1073741824, 1073741824) || !within(e->y, -1073741824, 1073741824) ||
            e->at_ms >= UINT64_C(1) << 53 || !within(e->strength, 0, 1000) || (unsigned)e->kind > ARGAND_STAGE_NOVA)
            return false;
    }
    return true;
}

/* The stage, then its copies of the palette, the star colors, the star
 * glyphs and the nova glyphs, each from a multiple of eight bytes. */
static size_t rounded(size_t n) { return (n + 7) & ~(size_t)7; }
typedef struct StageTail { size_t palette, star_colors, star_glyphs, nova_glyphs, bytes; } StageTail;

static bool stage_tail(const ArgandStageBackground *b, StageTail *out)
{
    const size_t most = (SIZE_MAX - 64) / 4 / 4;
    if (b->pattern.palette_count > most || b->star_color_count > most || b->star_glyph_count > most ||
        b->nova_glyph_count > most || sizeof(ArgandRgba) != 4) return false;
    out->palette = rounded(sizeof(ArgandStage));
    out->star_colors = out->palette + rounded(b->pattern.palette_count * sizeof(ArgandRgba));
    out->star_glyphs = out->star_colors + rounded(b->star_color_count * sizeof(ArgandRgba));
    out->nova_glyphs = out->star_glyphs + rounded(b->star_glyph_count * sizeof(uint32_t));
    out->bytes = out->nova_glyphs + rounded(b->nova_glyph_count * sizeof(uint32_t));
    return true;
}

static const ArgandStageBackground *or_stock(const ArgandStageBackground *background, ArgandStageBackground *stock)
{
    if (background) return background;
    argand_stage_background_stock("plasma", stock);
    return stock;
}

size_t argand_stage_size_(const ArgandStageBackground *background)
{
    ArgandStageBackground stock;
    StageTail tail;
    background = or_stock(background, &stock);
    return argand_stage_background_valid(background) && stage_tail(background, &tail) ? tail.bytes : 0;
}

ArgandResult argand_stage_init_(void *memory, const ArgandStageBackground *background)
{
    ArgandStageBackground stock;
    StageTail tail;
    if (!memory) return ARGAND_RESULT_INVALID_ARGUMENT;
    background = or_stock(background, &stock);
    if (!argand_stage_background_valid(background) || !stage_tail(background, &tail)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandStage *stage = memory;
    unsigned char *bytes = memory;
    memset(stage, 0, sizeof *stage);
    stage->o = *background;
    if (background->impulse_count)
        memcpy(stage->impulses, background->impulses, background->impulse_count * sizeof *stage->impulses);
    stage->o.impulses = stage->impulses;
    ArgandRgba *palette = (ArgandRgba *)(void *)(bytes + tail.palette), *colors = (ArgandRgba *)(void *)(bytes + tail.star_colors);
    uint32_t *stars = (uint32_t *)(void *)(bytes + tail.star_glyphs), *novas = (uint32_t *)(void *)(bytes + tail.nova_glyphs);
    memcpy(palette, background->pattern.palette, background->pattern.palette_count * sizeof *palette);
    memcpy(colors, background->star_colors, background->star_color_count * sizeof *colors);
    memcpy(stars, background->star_glyphs, background->star_glyph_count * sizeof *stars);
    memcpy(novas, background->nova_glyphs, background->nova_glyph_count * sizeof *novas);
    stage->o.pattern.palette = palette;
    stage->o.star_colors = colors;
    stage->o.star_glyphs = stars;
    stage->o.nova_glyphs = novas;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_stage_create(const ArgandAllocator *allocator, const ArgandStageBackground *background, ArgandStage **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t bytes = argand_stage_size_(background);
    if (!bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandStage *stage = argand_allocate(&a, bytes, 8);
    if (!stage) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult r = argand_stage_init_(stage, background);
    if (r) { argand_release(&a, stage, bytes, 8); return r; }
    stage->allocator = a;
    stage->bytes = bytes;
    *out = stage;
    return ARGAND_RESULT_OK;
}

void argand_stage_destroy(ArgandStage *stage)
{
    if (!stage || !stage->bytes) return;
    const ArgandAllocator a = stage->allocator;
    argand_release(&a, stage, stage->bytes, 8);
}

const ArgandStageBackground *argand_stage_background(const ArgandStage *stage) { return stage ? &stage->o : NULL; }

/* ---- the formulas ---- */

static int32_t clamp_i(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }
static int32_t smooth_i(int32_t p) { return (int32_t)((int64_t)p * p * (3000 - 2 * p) / 1000000); }
static uint32_t hash_i(uint32_t v) { v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; return v ^ (v >> 16); }
static int32_t red_i(uint32_t c) { return c >> 16 & 255; }
static int32_t green_i(uint32_t c) { return c >> 8 & 255; }
static int32_t blue_i(uint32_t c) { return c & 255; }
static uint32_t rgb_i(int r, int g, int b)
{
    return (uint32_t)clamp_i(r, 0, 255) << 16 | (uint32_t)clamp_i(g, 0, 255) << 8 | (uint32_t)clamp_i(b, 0, 255);
}
static uint32_t mix_i(uint32_t a, uint32_t b, int32_t p)
{
    p = clamp_i(p, 0, 1000);
    return rgb_i(red_i(a) + (red_i(b) - red_i(a)) * p / 1000, green_i(a) + (green_i(b) - green_i(a)) * p / 1000,
                 blue_i(a) + (blue_i(b) - blue_i(a)) * p / 1000);
}
static uint64_t sqrt_i(uint64_t n)
{
    uint64_t r = 0, b = UINT64_C(1) << 62;
    while (b > n) b >>= 2;
    while (b) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static int32_t abs_i(int32_t x) { return x < 0 ? -x : x; }
static uint64_t event_time(const int32_t *v) { return ((uint64_t)(uint32_t)v[1] << 32) | (uint32_t)v[0]; }
static uint32_t stage_glyph(uint32_t g)
{
    if ((g >= 0x2190 && g <= 0x22ff) || (g >= 0x2500 && g <= 0x25ff) || g == 0x2726 || g == 0x2727 || g == 0x203a ||
        g == 0x2039 || g == 0xd7 || g == 0xb0)
        return g;
    return (g >= 32 && g <= 126) || (g >= 0x2800 && g <= 0x28ff) || g == 0xb7 || g == 0x2022 || g == 0x2219 ||
           g == 0x22c5 || g == 0x22c6 || g == 0x207a || g == 0x2217 ? g : '?';
}
static uint32_t cell_hash(uint32_t seed, int32_t x, int32_t y)
{
    return hash_i(seed ^ (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu);
}
static int32_t floor_div(int32_t n, int32_t d) { const int32_t q = n / d; return n < 0 && n % d ? q - 1 : q; }
static uint64_t distance_i(int32_t x, int32_t y) { return sqrt_i((uint64_t)((int64_t)x * x) + (uint64_t)((int64_t)y * y)); }

static uint32_t palette_at(const ArgandStage *stage, int64_t phase)
{
    const ArgandPatternMaterial *p = &stage->o.pattern;
    ArgandRgba c = {0};
    if (p->palette_hook.color) p->palette_hook.color(p->palette_hook.user, p, phase, &c);
    else argand_pattern_material_palette(p, phase, &c);
    return packed_of(c);
}

static uint64_t clock_ms(const ArgandStage *stage, const ArgandBackdropView *view)
{
    return stage->o.pattern.motion ? view->time / 1000 : 0;
}

static void active_impulses(ArgandStage *stage, uint64_t time_ms, ArgandCellSize size)
{
    if (stage->active_valid && stage->active_time == time_ms && stage->active_size.columns == size.columns &&
        stage->active_size.rows == size.rows)
        return;
    const ArgandStageBackground *o = &stage->o;
    const int32_t origin_x = o->pattern.origin_x, origin_y = o->pattern.origin_y;
    uint32_t count = 0;
    for (size_t i = 0; i < o->impulse_count; ++i) {
        const ArgandStageImpulse *e = &o->impulses[i];
        const uint64_t life = e->kind ? (uint64_t)o->nova_duration_ms : (uint64_t)o->ripple_life_ms;
        if (time_ms >= e->at_ms && time_ms - e->at_ms < life && count < ACTIVE_LIMIT) {
            const int32_t v[8] = {e->x, e->y, e->strength, (int32_t)e->kind, (int32_t)(uint32_t)e->at_ms,
                                  (int32_t)(uint32_t)(e->at_ms >> 32), (int32_t)e->id, 0};
            memcpy(stage->active[count++], v, sizeof v);
        }
    }
    if (o->stars && o->nova_chance) {
        const int32_t x0 = floor_div(origin_x, 32), x1 = floor_div(origin_x + (int32_t)size.columns - 1, 32);
        const int32_t y0 = floor_div(origin_y, 16), y1 = floor_div(origin_y + (int32_t)size.rows - 1, 16);
        for (int32_t ty = y0; ty <= y1; ++ty)
            for (int32_t tx = x0; tx <= x1; ++tx) {
                const uint32_t h = cell_hash(o->seed ^ 14593, tx, ty), period = (uint32_t)o->nova_cycle_ms;
                const uint32_t offset = hash_i(h) % period;
                uint64_t cycle = time_ms / period;
                uint32_t within_cycle = (uint32_t)(time_ms % period) + offset;
                if (within_cycle >= period) { within_cycle -= period; ++cycle; }
                for (int back = 0; back <= o->nova_duration_ms / o->nova_cycle_ms + 1; ++back) {
                    if (cycle < (uint64_t)back) break;
                    const uint64_t age = (uint64_t)within_cycle + (uint64_t)back * period;
                    if (age > time_ms || age >= (uint32_t)o->nova_duration_ms ||
                        hash_i(h ^ (uint32_t)(cycle - (uint64_t)back)) % 1000 >= (uint32_t)o->nova_chance)
                        continue;
                    const int32_t wx = tx * 32 + 1 + (int32_t)(hash_i(h ^ 7u) % 30), wy = ty * 16 + 1 + (int32_t)(hash_i(h ^ 19u) % 14);
                    if (count >= ACTIVE_LIMIT) goto done;
                    const uint64_t at = time_ms - age;
                    const int32_t e[8] = {(wx - origin_x) * 256, (wy - origin_y) * 256, 850, 1,
                                          (int32_t)(uint32_t)at, (int32_t)(uint32_t)(at >> 32), (int32_t)h, 0};
                    memcpy(stage->active[count++], e, sizeof e);
                    break;
                }
            }
    }
done:
    stage->active_count = count;
    stage->active_time = time_ms;
    stage->active_size = size;
    stage->active_valid = true;
}

static ArgandResult field_sample(const ArgandStage *stage, uint64_t t, int x, int y, uint32_t *out)
{
    const ArgandStageBackground *o = &stage->o;
    ArgandRgba sampled;
    const ArgandResult result = argand_pattern_material_color(&o->pattern, t * 1000, x, y, &sampled);
    if (result != ARGAND_RESULT_OK) return result;
    uint32_t color = packed_of(sampled);
    for (uint32_t i = 0; i < stage->active_count; ++i) {
        const int32_t *e = stage->active[i];
        const uint64_t age = t - event_time(&e[4]);
        const int life = e[3] ? o->nova_duration_ms : o->ripple_life_ms;
        const int dx = x - e[0], dy = (int)((int64_t)(y - e[1]) * o->pattern.aspect / 1000);
        const int64_t radius = (int64_t)age * o->ripple_speed / 1000;
        if ((int64_t)abs_i(dx) > radius + o->ripple_width || (int64_t)abs_i(dy) > radius + o->ripple_width) continue;
        const int distance = (int)distance_i(dx, dy);
        const int fade = smooth_i(1000 - (int)(age * 1000 / (uint32_t)life));
        int peak = 0;
        for (int k = 0; k < o->ripple_rings; ++k) {
            const int64_t r = radius - (int64_t)k * o->ripple_width * 4;
            if (r < 0) continue;
            int64_t delta = (int64_t)distance - r;
            if (delta < 0) delta = -delta;
            if (delta < o->ripple_width) {
                int a = smooth_i(1000 - (int)(delta * 1000 / o->ripple_width));
                a = a * fade / 1000;
                a = a * e[2] / 1000;
                a = a * o->ripple_opacity / 1000;
                a = a * 1000 / (1000 + k * 420);
                if (a > peak) peak = a;
            }
        }
        if (peak)
            color = mix_i(color, palette_at(stage, (int64_t)(uint32_t)e[6] % 1024 + (int64_t)distance * 1024 / o->pattern.scale),
                          peak);
    }
    *out = color;
    return ARGAND_RESULT_OK;
}

/* The field's scalar is the sampled color itself, at the Q8 sample point
 * of the sample: whole cells at their corner, halves a quarter cell either
 * side of it. */
ArgandResult argand_stage_field_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample sample, double *out)
{
    ArgandStage *stage = user;
    if (!stage || !view || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t t = clock_ms(stage, view);
    active_impulses(stage, t, view->size);
    const int32_t cx = (int32_t)floor(sample.x), cy = (int32_t)floor(sample.y);
    int32_t x = cx * 256, y = cy * 256;
    if (argand_glyph_style_or(stage->o.grid, ARGAND_GLYPHS_CELL) == ARGAND_GLYPHS_HALF_BLOCK) y += sample.y > cy ? 64 : -64;
    if (argand_glyph_style_or(stage->o.grid, ARGAND_GLYPHS_CELL) == ARGAND_GLYPHS_HALF_COLUMNS) x += sample.x > cx ? 64 : -64;
    uint32_t color;
    const ArgandResult result = field_sample(stage, t, x, y, &color);
    if (result == ARGAND_RESULT_OK) *out = (double)color;
    return result;
}

ArgandResult argand_stage_field_color(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out)
{
    (void)user;
    (void)view;
    if (!out || !(scalar >= 0 && scalar <= 16777215)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = rgba_of((uint32_t)scalar);
    return ARGAND_RESULT_OK;
}

static uint32_t flattened(const ArgandDrawnCell *cell)
{
    const uint32_t g = cell->scalar;
    return g == 0x2580 || g == 0x2584 || g == 0x258c || g == 0x2590 ?
           mix_i(packed_of(cell->background), packed_of(cell->foreground), 500) : packed_of(cell->background);
}

/* The braille dither, the ink and the stars, over the field. */
ArgandResult argand_stage_stars_paint(void *user, const ArgandBackdropView *view, ArgandCellLayer *cells)
{
    ArgandStage *stage = user;
    if (!stage || !view || !cells) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandStageBackground *o = &stage->o;
    const uint64_t t = clock_ms(stage, view);
    const ArgandCellSize size = argand_cell_layer_size(cells);
    active_impulses(stage, t, view->size);
    static const uint32_t bits[8] = {1, 8, 2, 16, 4, 32, 64, 128};
    const int32_t origin_x = o->pattern.origin_x, origin_y = o->pattern.origin_y;
    const ArgandRgba ink = {o->ink.red, o->ink.green, o->ink.blue, 255};
    const ArgandRgba base = {o->pattern.base.red, o->pattern.base.green, o->pattern.base.blue, 255};
    for (int y = 0; y < (int)size.rows; ++y)
        for (int x = 0; x < (int)size.columns; ++x) {
            ArgandDrawnCell cell;
            ArgandResult result = argand_cell_layer_get(cells, (ArgandCellPoint){x, y}, &cell);
            if (result != ARGAND_RESULT_OK) return result;
            if (argand_glyph_style_or(o->grid, ARGAND_GLYPHS_CELL) == ARGAND_GLYPHS_CELL) cell.foreground = ink;
            if (argand_glyph_style_or(o->grid, ARGAND_GLYPHS_CELL) == ARGAND_GLYPHS_BRAILLE) {
                uint32_t mask = 0;
                for (int k = 0; k < 8; ++k) {
                    uint32_t v;
                    result = field_sample(stage, t, x * 256 + (k % 2 ? 64 : -64), y * 256 + (k / 2) * 64 - 96, &v);
                    if (result != ARGAND_RESULT_OK) return result;
                    const int l = (red_i(v) + green_i(v) + blue_i(v)) / 3;
                    if (l > 12 + (int)(hash_i((uint32_t)(x * 8 + k) ^ (uint32_t)y * 307u) % 105)) mask |= bits[k];
                }
                cell.scalar = 0x2800 + mask;
                cell.foreground = rgba_of(mix_i(packed_of(cell.background), palette_at(stage, (int64_t)x * 1024 / o->pattern.scale * 256), 480));
                cell.background = base;
            }
            const uint32_t h = cell_hash(o->seed, x + origin_x, y + origin_y);
            const int wx = x + origin_x, wy = y + origin_y, tx = floor_div(wx, 32), ty = floor_div(wy, 16);
            const uint32_t nh = cell_hash(o->seed ^ 14593, tx, ty);
            const int candidate = o->nova_chance && wx == tx * 32 + 1 + (int32_t)(hash_i(nh ^ 7u) % 30) &&
                                  wy == ty * 16 + 1 + (int32_t)(hash_i(nh ^ 19u) % 14);
            if (o->stars && (candidate || h % 1000 < (uint32_t)o->star_density)) {
                const uint32_t period = (uint32_t)o->star_min_ms + hash_i(h ^ 13u) % ((uint32_t)o->star_range_ms + 1);
                const uint32_t p = (uint32_t)((t % period + hash_i(h ^ 97u) % period) % period);
                uint32_t duration = (uint32_t)((uint64_t)period * (uint32_t)o->star_duty / 1000);
                if (duration < 2) duration = 2;
                uint32_t attack = (uint32_t)((uint64_t)duration * (uint32_t)o->star_attack / 1000);
                if (attack < 1) attack = 1;
                if (attack >= duration) attack = duration - 1;
                int a = 0;
                if (p < duration) a = p < attack ? smooth_i((int)((uint64_t)p * 1000 / attack)) :
                                                   smooth_i((int)((uint64_t)(duration - p) * 1000 / (duration - attack)));
                a = a * o->star_peak / 1000;
                if (a > 6) {
                    const uint32_t bg = flattened(&cell);
                    cell.background = rgba_of(bg);
                    cell.scalar = stage_glyph(o->star_glyphs[hash_i(h ^ 31u) % o->star_glyph_count]);
                    cell.foreground = rgba_of(mix_i(bg, packed_of(o->star_colors[hash_i(h ^ 79u) % o->star_color_count]), a));
                }
            }
            for (uint32_t i = 0; i < stage->active_count; ++i) {
                const int32_t *e = stage->active[i];
                if (!e[3] || e[0] / 256 != x || e[1] / 256 != y) continue;
                const int pp = (int)((t - event_time(&e[4])) * 1000 / (uint32_t)o->nova_duration_ms);
                const int envelope = pp < 240 ? smooth_i(pp * 1000 / 240) : smooth_i((1000 - pp) * 1000 / 760);
                const int index = envelope * ((int)o->nova_glyph_count - 1) / 1000;
                const uint32_t bg = flattened(&cell);
                cell.background = rgba_of(bg);
                cell.scalar = stage_glyph(o->nova_glyphs[index]);
                cell.foreground = rgba_of(mix_i(bg, packed_of(o->star_colors[(uint32_t)e[6] % o->star_color_count]), envelope));
            }
            result = argand_cell_layer_set(cells, (ArgandCellPoint){x, y}, cell);
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_stage_layers(ArgandStage *stage, ArgandBackdropLayer layers[ARGAND_STAGE_LAYERS])
{
    if (!stage || !layers) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* Braille is drawn over whole cells. */
    const ArgandGlyphStyle grid = argand_glyph_style_or(stage->o.grid, ARGAND_GLYPHS_CELL);
    memset(layers, 0, ARGAND_STAGE_LAYERS * sizeof *layers);
    layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    layers[0].field = (ArgandBackdropField){.scalar = argand_stage_field_scalar, .color = argand_stage_field_color, .user = stage,
                                            .grid = grid == ARGAND_GLYPHS_BRAILLE ? ARGAND_GLYPHS_CELL : grid};
    layers[1].kind = ARGAND_BACKDROP_LAYER_PAINT;
    layers[1].paint = (ArgandBackdropPaint){.paint = argand_stage_stars_paint, .user = stage};
    stage->active_valid = false;
    return ARGAND_RESULT_OK;
}
