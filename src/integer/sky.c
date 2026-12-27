// SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0
/* The haze of src/sky.c and the drifting lattice stars of src/backdrop.c (with
 * the stock look and src/cell_layer.c's marks), for a camera at rest at the
 * origin looking down -z. */
#include "internal.h"

/* ---- options ---- */

void argand_int_sky_defaults(ArgandIntSkyOptions *out)
{
    if (!out) return;
    /* Member by member: a struct assignment may call memcpy. */
    out->background = 0x0a0e14;
    out->haze_depth = 550000; out->haze_lightness = 340000; out->haze_chroma = 90000;
    out->haze_scale = 800000; out->haze_energy = 1000000; out->haze_turn_ms = 120000;
    out->haze_hue = 225000; out->haze_range = 70000; out->haze_heading = 0;
    out->cell_size = 12; out->radius = 72; out->per_cell = 1; out->fov = 70000;
    out->near_depth = 200; out->far_depth = 400000;
    out->velocity[0] = 3080000; out->velocity[1] = 3070000; out->velocity[2] = -5330000;
    out->trail_us = 320000; out->alpha = 0; out->trail_alpha = 900000; out->trail_by_light = 1; out->trail_limit = 26;
    out->seed = 2030; out->color = 0xebebf5;
    out->palette[0] = 0xf0434f; out->palette[1] = 0xc465f5; out->palette[2] = 0xff8b3d;
    for (unsigned i = 3; i < ARGAND_INT_MAX_PALETTE; i++) out->palette[i] = 0;
    out->palette_count = 3;
    out->glyph = 0xb7;
    out->glyphs[0] = out->glyphs[1] = out->glyphs[2] = 0;
}

static int glyph_ok(uint32_t c) { return !c || (c >= 32 && c <= 0x10ffff); }

static int options_ok(const ArgandIntSkyOptions *o)
{
    for (int k = 0; k < 3; k++)
        if (!within(o->velocity[k], -1000000000, 1000000000)) return 0;
    return within(o->haze_depth, 0, 1000000) && within(o->haze_lightness, 0, 1000000) && within(o->haze_chroma, 0, 400000) &&
           within(o->haze_scale, 50000, 20000000) && within(o->haze_energy, 0, 1000000) &&
           within(o->haze_turn_ms, 1000, 86400000) && within(o->haze_hue, -360000, 360000) &&
           within(o->haze_range, 0, 360000) && within(o->haze_heading, -3600000, 3600000) &&
           within(o->cell_size, 1, 256) && within(o->radius, 1, (int64_t)o->cell_size * ARGAND_INT_MAX_REACH) &&
           o->per_cell <= ARGAND_INT_MAX_PER_CELL && within(o->fov, 10000, 170000) && within(o->near_depth, 100, 1024000) &&
           within(o->far_depth, o->near_depth, 1024000) && o->trail_us <= 10000000 && within(o->alpha, 0, 1000000) &&
           within(o->trail_alpha, 0, 1000000) && o->trail_by_light <= 1 && o->trail_limit <= 256 &&
           o->palette_count <= ARGAND_INT_MAX_PALETTE && glyph_ok(o->glyph) && glyph_ok(o->glyphs[0]) &&
           glyph_ok(o->glyphs[1]) && glyph_ok(o->glyphs[2]);
}

static int64_t millionths(int32_t v) { return (int64_t)v * ONE30 / 1000000; }

ArgandIntResult argand_int_sky_init(ArgandIntSky *sky, const ArgandIntSkyOptions *o)
{
    if (!sky || !o) return ARGAND_INT_INVALID_ARGUMENT;
    if (!options_ok(o)) return ARGAND_INT_OUT_OF_RANGE;
    sky->ready = 0;
    const unsigned char *from = (const unsigned char *)o;
    unsigned char *to = (unsigned char *)&sky->options;
    for (size_t i = 0; i < sizeof *o; i++) to[i] = from[i];
    int64_t paper[3];
    argand_int_rgb_to_lab(o->background, paper);
    for (int d = 0; d < 360; d++) {
        /* The hue of this whole degree, in thousandths, halves up. */
        const int64_t turn = o->haze_range < 360000 ? ((int64_t)o->haze_range * (180 - magnitude(180 - d)) + 90) / 180
                                                    : d * INT64_C(1000);
        int64_t hue = (o->haze_hue + turn) % 360000;
        if (hue < 0) hue += 360000;
        const uint32_t angle = (uint32_t)(((uint64_t)hue << 32) / 360000u);
        const int64_t l = millionths(o->haze_lightness), c = millionths(o->haze_chroma);
        uint32_t ink;
        if (o->haze_lightness == 0) ink = 0;
        else if (o->haze_lightness == 1000000) ink = 0xffffff;
        else {
            const int64_t lab[3] = {l, m30(c, argand_int_sin(angle + 0x40000000u)), m30(c, argand_int_sin(angle))};
            ink = argand_int_lab_reduced(lab, 16);
        }
        int64_t tint[3];
        argand_int_rgb_to_lab(ink, tint);
        for (int k = 0; k <= 32; k++) {
            const int64_t amount = millionths(o->haze_depth) * k / 32;
            int64_t lab[3];
            for (int i = 0; i < 3; i++) lab[i] = paper[i] + m30(tint[i] - paper[i], amount);
            const uint32_t rgb = argand_int_lab_clipped(lab);
            sky->ramp[d][k][0] = (uint8_t)(rgb >> 16);
            sky->ramp[d][k][1] = (uint8_t)(rgb >> 8);
            sky->ramp[d][k][2] = (uint8_t)rgb;
        }
    }
    sky->ready = ARGAND_INT_READY_SKY;
    return ARGAND_INT_OK;
}

/* ---- haze ---- */

static int64_t smooth24(int64_t t)
{
    t = clip(t, 0, ONE24);
    return m24(m24(t, t), 3 * ONE24 - 2 * t);
}

static int64_t lattice(uint32_t x, uint32_t y, uint32_t z)   /* Q24 in [0, 1] */
{
    const uint32_t h = argand_int_hash(x * 73856093u ^ y * 19349663u ^ z * 83492791u) & 0xffffu;
    return (int64_t)h << 8 | h >> 8;                          /* h / 65535 */
}

static int64_t noise(int64_t x, int64_t y, int64_t z)
{
    const uint32_t ix = (uint32_t)(x >> 24), iy = (uint32_t)(y >> 24), iz = (uint32_t)(z >> 24);
    const int64_t ux = smooth24(x & (ONE24 - 1)), uy = smooth24(y & (ONE24 - 1)), uz = smooth24(z & (ONE24 - 1));
    int64_t plane[2];
    for (unsigned k = 0; k < 2; k++) {
        const int64_t a = lattice(ix, iy, iz + k), b = lattice(ix + 1, iy, iz + k);
        const int64_t c = lattice(ix, iy + 1, iz + k), d = lattice(ix + 1, iy + 1, iz + k);
        plane[k] = a + m24(b - a, ux) + m24(c - a, uy) + m24(m24(a - b - c + d, ux), uy);
    }
    return plane[0] + m24(plane[1] - plane[0], uz);
}

/* time (us) x per_second (millionths), as Q24. */
static int64_t at_rate(int64_t time_us, int64_t per_second)
{
    const int64_t units = (time_us / 1000000) * per_second + (time_us % 1000000) * per_second / 1000000;
    return (units / 1000000) * ONE24 + (units % 1000000) * ONE24 / 1000000;
}

typedef struct { int64_t t04, t02, t015, t07, t03, t10, heading; uint32_t turned; } HazeTime;

static void haze_time(const ArgandIntSky *sky, int64_t time_us, HazeTime *h)
{
    const int64_t turn_us = (int64_t)sky->options.haze_turn_ms * 1000;
    h->t04 = at_rate(time_us, 40000);
    h->t02 = at_rate(time_us, 20000);
    h->t015 = at_rate(time_us, 15000);
    h->t07 = at_rate(time_us, 70000);
    h->t03 = at_rate(time_us, 30000);
    h->t10 = at_rate(time_us, 100000);
    h->heading = (int64_t)sky->options.haze_heading * ONE24 / 100000;
    h->turned = (uint32_t)((uint64_t)((time_us % turn_us) * ONE24 / turn_us) << 8);
}

/* The haze's colour at u, v (Q24 across and down the screen). */
static uint32_t haze_sample(const ArgandIntSky *sky, const HazeTime *h, int64_t u, int64_t v)
{
    const ArgandIntSkyOptions *o = &sky->options;
    const int64_t us = u * o->haze_scale / 1000000, vs = v * o->haze_scale / 1000000;
    const int64_t flow = noise(us * 16 / 10 + h->heading, vs * 12 / 10, h->t04);
    const int64_t cloud = noise(us * 34 / 10 + flow * 14 / 10 + h->t02, vs * 26 / 10 - h->t015, h->t07);
    const int64_t fine = noise(us * 7 - h->t03, vs * 5, h->t10);
    int64_t level = smooth24(((72 * cloud + 28 * fine) / 100 - ONE24 * 3 / 10) * 100 / 42);
    level = clip(level * (1000000 + o->haze_energy) / 2000000, 0, ONE24);
    const uint32_t hue = (uint32_t)((uint64_t)((flow * 42 + u * 20 + v * 10) / 100) << 8) + h->turned;   /* wraps */
    const int tenths = (int)(((uint64_t)hue * 3600) >> 32);
    const int64_t at = level * 32;                            /* Q24 */
    const int l0 = (int)(at >> 24), l1 = l0 < 32 ? l0 + 1 : 32, d0 = tenths / 10, d1 = (d0 + 1) % 360, f = tenths % 10;
    const int64_t g = at & (ONE24 - 1);
    uint32_t rgb = 0;
    for (int k = 0; k < 3; k++) {
        const int a0 = sky->ramp[d0][l0][k], b0 = sky->ramp[d1][l0][k], a1 = sky->ramp[d0][l1][k], b1 = sky->ramp[d1][l1][k];
        const int64_t low = a0 * 10 + (b0 - a0) * f, high = a1 * 10 + (b1 - a1) * f;
        rgb = rgb << 8 | (uint32_t)((low * ONE24 + (high - low) * g + 5 * ONE24) / (10 * ONE24));
    }
    return rgb;
}

static int grid_ok(uint32_t columns, uint32_t rows)
{
    return within(columns, 1, ARGAND_INT_MAX_COLUMNS) && within(rows, 1, ARGAND_INT_MAX_ROWS);
}

ArgandIntResult argand_int_haze_cells(const ArgandIntSky *sky, int64_t time_us, uint32_t columns, uint32_t rows,
                                      uint32_t first_row, uint32_t row_count, ArgandIntCell *cells)
{
    if (!argand_int_sky_ok(sky) || !cells) return ARGAND_INT_INVALID_ARGUMENT;
    if (!grid_ok(columns, rows) || !within(time_us, 0, ARGAND_INT_MAX_TIME_US)) return ARGAND_INT_OUT_OF_RANGE;
    HazeTime h;
    haze_time(sky, time_us, &h);
    for (uint32_t y = first_row; y < rows && y - first_row < row_count; y++) {
        const int64_t top = (4 * (int64_t)y + 1) * ONE24 / (4 * (int64_t)rows);
        const int64_t bottom = (4 * (int64_t)y + 3) * ONE24 / (4 * (int64_t)rows);
        for (uint32_t x = 0; x < columns; x++) {
            const int64_t u = (2 * (int64_t)x + 1) * ONE24 / (2 * (int64_t)columns);
            ArgandIntCell *c = &cells[(size_t)y * columns + x];
            c->scalar = 0x2580;
            c->fg = haze_sample(sky, &h, u, top);
            c->bg = haze_sample(sky, &h, u, bottom);
        }
    }
    return ARGAND_INT_OK;
}

/* One sample at a pixel position, held inside the surface. */
static uint32_t pixel_sample(const ArgandIntSky *sky, const HazeTime *h, const ArgandIntSurface *s, uint32_t x, uint32_t y)
{
    return haze_sample(sky, h, (2 * (int64_t)x + 1) * ONE24 / (2 * (int64_t)s->width),
                       (2 * (int64_t)y + 1) * ONE24 / (2 * (int64_t)s->height));
}

/* Red and blue, or green, of two colours weighted `step - a` and `a`: the
 * channels stay apart while the weights of all four corners add to at most
 * 256, so two are blended at once. */
static uint32_t along(uint32_t left, uint32_t right, uint32_t a, uint32_t step)
{
    return left * (step - a) + right * a;
}

ArgandIntResult argand_int_haze_pixels(const ArgandIntSky *sky, int64_t time_us, const ArgandIntSurface *s,
                                       uint32_t first_row, uint32_t row_count, uint32_t step)
{
    if (!argand_int_sky_ok(sky) || !argand_int_surface_ok(s)) return ARGAND_INT_INVALID_ARGUMENT;
    if (!within(time_us, 0, ARGAND_INT_MAX_TIME_US) || (step != 1 && step != 2 && step != 4 && step != 8 && step != 16))
        return ARGAND_INT_OUT_OF_RANGE;
    if (first_row >= s->height) return ARGAND_INT_OK;
    const uint32_t end = row_count < s->height - first_row ? first_row + row_count : s->height;
    HazeTime h;
    haze_time(sky, time_us, &h);
    if (step == 1) {
        for (uint32_t y = first_row; y < end; y++)
            for (uint32_t x = 0; x < s->width; x++) s->pixels[(size_t)y * s->stride + x] = pixel_sample(sky, &h, s, x, y);
        return ARGAND_INT_OK;
    }
    const unsigned square = step == 2 ? 2 : step == 4 ? 4 : step == 8 ? 6 : 8;
    /* Blocks sit on the surface's grid, so bands join without a seam. */
    for (uint32_t top = first_row - first_row % step; top < end; top += step) {
        const uint32_t below = top + step < s->height ? top + step : s->height - 1;
        uint32_t c[4];                                        /* above left, above right, below left, below right */
        c[1] = pixel_sample(sky, &h, s, 0, top);
        c[3] = pixel_sample(sky, &h, s, 0, below);
        for (uint32_t left = 0; left < s->width; left += step) {
            const uint32_t right = left + step < s->width ? left + step : s->width - 1;
            c[0] = c[1];
            c[2] = c[3];
            c[1] = pixel_sample(sky, &h, s, right, top);
            c[3] = pixel_sample(sky, &h, s, right, below);
            /* The last block is cut at the edge: its far corner is nearer. */
            const uint32_t tall = below > top ? below - top : 1, wide = right > left ? right - left : 1;
            const uint32_t half = step * step / 2;
            for (uint32_t b = 0; b < step && top + b < end; b++) {
                if (top + b < first_row) continue;
                uint32_t *row = s->pixels + (size_t)(top + b) * s->stride;
                const uint32_t down = tall == step ? b : b * step / tall;
                const uint32_t lrb = along(c[0] & 0xff00ff, c[2] & 0xff00ff, down, step);
                const uint32_t rrb = along(c[1] & 0xff00ff, c[3] & 0xff00ff, down, step);
                const uint32_t lg = along(c[0] & 0x00ff00, c[2] & 0x00ff00, down, step);
                const uint32_t rg = along(c[1] & 0x00ff00, c[3] & 0x00ff00, down, step);
                for (uint32_t a = 0; a < step && left + a < s->width; a++) {
                    const uint32_t over = wide == step ? a : a * step / wide;
                    row[left + a] = ((along(lrb, rrb, over, step) + half * 0x10001u) >> square & 0xff00ff) |
                                    ((along(lg, rg, over, step) + (half << 8)) >> square & 0x00ff00);
                }
            }
        }
    }
    return ARGAND_INT_OK;
}

/* ---- stars ---- */

/* One star that is on the screen: where it is, in cells Q16, and its tail. */
typedef struct Star {
    int64_t x, y, tail_x, tail_y, light, trail_alpha;         /* light and alpha Q24 */
    uint32_t color, glyph;
    int has_tail;
} Star;

typedef struct Field {
    int64_t size, reach, focal, near, far;                    /* world Q24, focal cells Q16 */
    int64_t carried[3], tail[3], lo[3], hi[3];
    int64_t half_x, half_y, columns, rows;                    /* cells Q16 */
    int drifts;
} Field;

/* floor(a * f / b) for b > 0 and f > 0, where a * f alone overflows: divide
 * first, then the remainder. A wide surface seen narrowly and far (f can be
 * 2^32, b 2^34) still overflows there, so a and b give up low bits, at most
 * sixteen of them and none at a text grid's sizes. */
static int64_t project(int64_t a, int64_t f, int64_t b)
{
    while (b > INT64_MAX / f) { a >>= 1; b >>= 1; }
    const int64_t q = divide_down(a, b);
    return q * f + (a - q * b) * f / b;
}

static void field_of(const ArgandIntSky *sky, int64_t time_us, int64_t columns_q16, int64_t rows_q16, Field *f)
{
    const ArgandIntSkyOptions *o = &sky->options;
    f->size = (int64_t)o->cell_size * ONE24;
    f->reach = (int64_t)o->radius * ONE24;
    const uint32_t half = (uint32_t)(((uint64_t)o->fov << 31) / 360000u);   /* half the fov, in turns */
    f->focal = columns_q16 * argand_int_sin(half + 0x40000000u) / (2 * argand_int_sin(half));
    f->near = (int64_t)o->near_depth * ONE24 / 1000;
    f->far = (int64_t)o->far_depth * ONE24 / 1000;
    f->columns = columns_q16;
    f->rows = rows_q16;
    f->half_x = columns_q16 / 2;
    f->half_y = rows_q16 / 2;
    f->drifts = o->velocity[0] || o->velocity[1] || o->velocity[2];
    const int64_t shown = time_us > (int64_t)o->trail_us ? (int64_t)o->trail_us : time_us;
    for (int k = 0; k < 3; k++) {
        const int64_t v = o->velocity[k];                     /* millionths of a unit a second */
        const int64_t whole = (time_us / 1000000) * v + (time_us % 1000000) * v / 1000000;
        /* A lattice starts over after 2^30 cells, as backdrop.c's carried(). */
        const int64_t way = whole % (((int64_t)o->cell_size << 30) * 1000000);
        f->carried[k] = (way / 1000000) * ONE24 + (way % 1000000) * ONE24 / 1000000;
        f->tail[k] = (v * shown / 1000000) * ONE24 / 1000000;
        f->lo[k] = divide_down(-f->carried[k] - f->reach, f->size);
        f->hi[k] = divide_down(-f->carried[k] + f->reach, f->size);
    }
}

/* Star i of a lattice cell: 0 when it does not show. */
static int star_at(const ArgandIntSky *sky, const Field *f, const int64_t cell[3], uint32_t i, Star *out)
{
    const ArgandIntSkyOptions *o = &sky->options;
    const uint32_t seed = argand_int_hash(o->seed ^ (uint32_t)cell[0] * 73856093u ^ (uint32_t)cell[1] * 19349663u ^
                                          (uint32_t)cell[2] * 83492791u);
    uint32_t u[5];
    for (unsigned n = 0; n < 5; n++) u[n] = argand_int_hash(seed ^ ((i * 6 + n + 1u) * 0x9e3779b1u));
    int64_t p[3];
    for (int k = 0; k < 3; k++) {
        p[k] = cell[k] * f->size + (int64_t)(((uint64_t)u[k] * o->cell_size) >> 8) + f->carried[k];
        if (p[k] > f->reach || p[k] < -f->reach) return 0;
    }
    const int64_t depth = -p[2];
    if (depth < f->near || depth > f->far) return 0;
    uint64_t sum = 0;
    for (int k = 0; k < 3; k++) sum += (uint64_t)(magnitude(p[k]) >> 8) * (uint64_t)(magnitude(p[k]) >> 8);
    const int64_t distance = argand_int_root(sum) << 8;
    if (distance >= f->reach) return 0;
    out->x = f->half_x + project(p[0], f->focal, depth);
    out->y = f->half_y - project(p[1], f->focal / 2, depth);
    if (out->x < 0 || out->y < 0 || out->x >= f->columns || out->y >= f->rows) return 0;
    /* (1 - distance / radius) * (.35 + .65 * luminance) */
    const int64_t light = m24(ONE24 - distance * ONE24 / f->reach, ONE24 * 35 / 100 + (int64_t)(u[3] >> 8) * 65 / 100);
    if (light <= 0) return 0;
    out->light = o->alpha ? light * o->alpha / 1000000 : light;
    if (out->light <= 0) return 0;
    out->color = o->palette_count ? o->palette[((uint64_t)u[4] * o->palette_count) >> 32] : o->color;
    out->glyph = o->glyph ? o->glyph : 0xb7;
    static const uint8_t steps[3] = {45, 62, 80};
    for (int k = 0; k < 3; k++)
        if (light >= ONE24 * steps[k] / 100 && o->glyphs[k]) out->glyph = o->glyphs[k];
    out->has_tail = 0;
    out->trail_alpha = (o->trail_by_light ? light : ONE24) * o->trail_alpha / 1000000;
    if (out->trail_alpha <= 0 || !o->trail_us || !f->drifts) return 1;
    const int64_t back = depth + f->tail[2];                  /* the tail's depth */
    if (back < f->near || back > f->far) return 1;
    const int64_t tx = f->half_x + project(p[0] - f->tail[0], f->focal, back);
    const int64_t ty = f->half_y - project(p[1] - f->tail[1], f->focal / 2, back);
    const int64_t limit = (int64_t)(o->trail_limit ? o->trail_limit : 256) << 16;
    const int64_t ex = out->x - tx, ey = (out->y - ty) * 2;
    if (ex >= limit || ex <= -limit || ey >= limit || ey <= -limit) return 1;
    if ((uint64_t)(ex * ex) + (uint64_t)(ey * ey) >= (uint64_t)(limit * limit)) return 1;
    out->tail_x = tx;
    out->tail_y = ty;
    out->has_tail = 1;
    return 1;
}

/* ---- stars in cells ---- */

typedef struct Grid { uint32_t columns, rows, first, end; ArgandIntCell *cells; } Grid;

/* What shows under a new mark: half blocks average, other glyphs their ground. */
static uint32_t under(const ArgandIntCell *c)
{
    if (c->scalar != 0x2580 && c->scalar != 0x2584 && c->scalar != 0x258c && c->scalar != 0x2590) return c->bg;
    return argand_int_mix(c->bg, c->fg, ONE24 / 2);
}

static void dot(const Grid *g, int64_t x, int64_t y, uint32_t color, int64_t alpha)
{
    static const uint8_t bits[8] = {1, 8, 2, 16, 4, 32, 64, 128};
    if (x < 0 || y < 0 || x >= (int64_t)g->columns * 2 || y >= (int64_t)g->rows * 4) return;
    if (y / 4 < g->first || y / 4 >= g->end) return;
    ArgandIntCell *c = &g->cells[(size_t)(y / 4) * g->columns + (size_t)(x / 2)];
    if (c->scalar < 0x2800 || c->scalar > 0x28ff) { c->bg = under(c); c->scalar = 0x2800; }
    c->scalar |= bits[(y % 4) * 2 + x % 2];
    c->fg = argand_int_mix(c->bg, color, alpha);
}

/* A braille line between two points in cells Q16, clipped to the screen
 * first, as argand_cell_layer_line. */
static void line(const Grid *g, const Star *s)
{
    const int64_t x0 = s->x * 2, x1 = s->tail_x * 2, y0 = s->y * 4, y1 = s->tail_y * 4;
    const int64_t dx = x1 - x0, dy = y1 - y0;
    const int64_t p[4] = {-dx, dx, -dy, dy};
    const int64_t q[4] = {x0, (((int64_t)g->columns * 2 - 1) << 16) - x0, y0, (((int64_t)g->rows * 4 - 1) << 16) - y0};
    int64_t lo = 0, hi = ONE24;
    for (int i = 0; i < 4; i++) {
        if (!p[i]) { if (q[i] < 0) return; continue; }
        const int64_t v = q[i] * ONE24 / p[i];
        if (p[i] < 0) { if (v > lo) lo = v; } else if (v < hi) hi = v;
        if (lo > hi) return;
    }
    const int64_t ax = (x0 + m24(lo, dx) + 32768) >> 16, ay = (y0 + m24(lo, dy) + 32768) >> 16;
    const int64_t bx = (x0 + m24(hi, dx) + 32768) >> 16, by = (y0 + m24(hi, dy) + 32768) >> 16;
    int64_t n = magnitude(bx - ax) > magnitude(by - ay) ? magnitude(bx - ax) : magnitude(by - ay);
    if (n < 1) n = 1;
    for (int64_t j = 0; j <= n; j++)
        dot(g, divide_down(2 * (ax * n + (bx - ax) * j) + n, 2 * n), divide_down(2 * (ay * n + (by - ay) * j) + n, 2 * n),
            s->color, s->trail_alpha);
}

static void star_cells(const Grid *g, const Star *s)
{
    if (s->has_tail) line(g, s);
    const int64_t y = s->y >> 16;
    if (y < g->first || y >= g->end) return;
    ArgandIntCell *c = &g->cells[(size_t)y * g->columns + (size_t)(s->x >> 16)];
    const uint32_t ground = under(c);
    c->scalar = s->glyph;
    c->fg = argand_int_mix(ground, s->color, s->light);
    c->bg = ground;
}

/* ---- stars in pixels ---- */

typedef struct Canvas { const ArgandIntSurface *s; int64_t first, end, size; } Canvas;

static void block(const Canvas *c, int64_t x, int64_t y, uint32_t color, int64_t alpha)
{
    for (int64_t j = y; j < y + c->size; j++) {
        if (j < c->first || j >= c->end) continue;
        for (int64_t i = x; i < x + c->size; i++) {
            if (i < 0 || i >= c->s->width) continue;
            uint32_t *at = &c->s->pixels[(size_t)j * c->s->stride + (size_t)i];
            *at = argand_int_mix(*at, color, alpha);
        }
    }
}

/* The star a square of about a quarter of a cell's width, its trail a line of
 * pixels that weakens towards the tail. */
static void star_pixels(const Canvas *c, const Star *s)
{
    const int64_t x = s->x * c->s->cell_width >> 16, y = s->y * c->s->cell_height >> 16;
    if (s->has_tail) {
        const int64_t tx = divide_down(s->tail_x * c->s->cell_width, ONE16), ty = divide_down(s->tail_y * c->s->cell_height, ONE16);
        int64_t n = magnitude(tx - x) > magnitude(ty - y) ? magnitude(tx - x) : magnitude(ty - y);
        const int64_t most = (int64_t)c->s->width + c->s->height;
        if (n > most) n = most;                               /* bounded work; a longer trail is drawn sparser */
        for (int64_t j = n; j > 0; j--) {
            const int64_t px = x + (tx - x) * j / n, py = y + (ty - y) * j / n;
            if (px < 0 || py < c->first || px >= c->s->width || py >= c->end) continue;
            uint32_t *at = &c->s->pixels[(size_t)py * c->s->stride + (size_t)px];
            *at = argand_int_mix(*at, s->color, s->trail_alpha * (4 * n - 3 * j) / (4 * n));
        }
    }
    block(c, x - c->size / 2, y - c->size / 2, s->color, s->light);
}

/* ---- the lattice ---- */

static void run(const ArgandIntSky *sky, const Field *f, const Grid *grid, const Canvas *canvas)
{
    int64_t cell[3];
    for (cell[2] = f->lo[2]; cell[2] <= f->hi[2]; cell[2]++)
        for (cell[1] = f->lo[1]; cell[1] <= f->hi[1]; cell[1]++)
            for (cell[0] = f->lo[0]; cell[0] <= f->hi[0]; cell[0]++)
                for (uint32_t i = 0; i < sky->options.per_cell; i++) {
                    Star star;
                    if (!star_at(sky, f, cell, i, &star)) continue;
                    if (grid) star_cells(grid, &star); else star_pixels(canvas, &star);
                }
}

ArgandIntResult argand_int_stars_cells(const ArgandIntSky *sky, int64_t time_us, uint32_t columns, uint32_t rows,
                                       uint32_t first_row, uint32_t row_count, ArgandIntCell *cells)
{
    if (!argand_int_sky_ok(sky) || !cells) return ARGAND_INT_INVALID_ARGUMENT;
    if (!grid_ok(columns, rows) || !within(time_us, 0, ARGAND_INT_MAX_TIME_US)) return ARGAND_INT_OUT_OF_RANGE;
    if (first_row >= rows) return ARGAND_INT_OK;
    const Grid g = {columns, rows, first_row, row_count < rows - first_row ? first_row + row_count : rows, cells};
    Field f;
    field_of(sky, time_us, (int64_t)columns << 16, (int64_t)rows << 16, &f);
    run(sky, &f, &g, NULL);
    return ARGAND_INT_OK;
}

ArgandIntResult argand_int_stars_pixels(const ArgandIntSky *sky, int64_t time_us, const ArgandIntSurface *s,
                                        uint32_t first_row, uint32_t row_count)
{
    if (!argand_int_sky_ok(sky) || !argand_int_surface_ok(s)) return ARGAND_INT_INVALID_ARGUMENT;
    if (!within(time_us, 0, ARGAND_INT_MAX_TIME_US)) return ARGAND_INT_OUT_OF_RANGE;
    if (first_row >= s->height) return ARGAND_INT_OK;
    const Canvas canvas = {s, first_row, row_count < s->height - first_row ? first_row + row_count : s->height,
                           s->cell_width >= 4 ? s->cell_width / 4 : 1};
    Field f;
    /* The screen in cells, a part cell at the edge included. */
    field_of(sky, time_us, (int64_t)s->width * ONE16 / s->cell_width, (int64_t)s->height * ONE16 / s->cell_height, &f);
    run(sky, &f, NULL, &canvas);
    return ARGAND_INT_OK;
}
