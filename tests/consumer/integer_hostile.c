/* The integer core (src/integer) against sizes and values nobody should pass:
 * refusals write nothing, extremes stay inside the caller's memory, and drawing
 * in bands is drawing at once. Run under the sanitizers (ARGAND_SANITIZE). */
#include <argand_integer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static long checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static uint32_t random_state = 12345;
static uint32_t next(void)
{
    random_state = random_state * 1664525u + 1013904223u;
    return random_state ^ random_state >> 17;
}

/* Exactly the size asked for, so that the address sanitizer sees one past it. */
static void *exactly(size_t bytes)
{
    void *p = malloc(bytes);
    if (!p) exit(2);
    memset(p, 0x5a, bytes);
    return p;
}

static int untouched(const void *p, size_t bytes)
{
    for (size_t i = 0; i < bytes; i++)
        if (((const unsigned char *)p)[i] != 0x5a) return 0;
    return 1;
}

static ArgandIntSky sky;

static void refusals(void)
{
    ArgandIntSkyOptions o;
    argand_int_sky_defaults(&o);
    argand_int_sky_defaults(NULL);
    CHECK(argand_int_sky_init(NULL, &o) == ARGAND_INT_INVALID_ARGUMENT, "null sky");
    CHECK(argand_int_sky_init(&sky, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null options");
    ArgandIntSky *fresh = exactly(sizeof *fresh);
    ArgandIntCell *cells = exactly(sizeof *cells * 4);
    uint32_t *pixels = exactly(sizeof *pixels * 16);
    ArgandIntSurface s = {pixels, 4, 4, 4, 8, 16};
    CHECK(argand_int_haze_cells(fresh, 0, 2, 2, 0, 2, cells) == ARGAND_INT_INVALID_ARGUMENT, "sky not initialised");
    CHECK(argand_int_stars_cells(fresh, 0, 2, 2, 0, 2, cells) == ARGAND_INT_INVALID_ARGUMENT, "sky not initialised");
    CHECK(argand_int_haze_pixels(fresh, 0, &s, 0, 4, 4) == ARGAND_INT_INVALID_ARGUMENT, "sky not initialised");
    CHECK(argand_int_stars_pixels(fresh, 0, &s, 0, 4) == ARGAND_INT_INVALID_ARGUMENT, "sky not initialised");
    CHECK(argand_int_sky_init(&sky, &o) == ARGAND_INT_OK, "stock");

    /* Each member one step outside its range. */
#define REFUSE(member, value) do { argand_int_sky_defaults(&o); o.member = (value); \
    CHECK(argand_int_sky_init(fresh, &o) == ARGAND_INT_OUT_OF_RANGE && untouched(fresh, sizeof *fresh), #member " = " #value); } while (0)
    REFUSE(haze_depth, -1); REFUSE(haze_depth, 1000001); REFUSE(haze_lightness, -1); REFUSE(haze_lightness, 1000001);
    REFUSE(haze_chroma, -1); REFUSE(haze_chroma, 400001); REFUSE(haze_scale, 49999); REFUSE(haze_scale, 20000001);
    REFUSE(haze_energy, -1); REFUSE(haze_energy, 1000001); REFUSE(haze_turn_ms, 999); REFUSE(haze_turn_ms, 86400001);
    REFUSE(haze_hue, -360001); REFUSE(haze_hue, 360001); REFUSE(haze_range, -1); REFUSE(haze_range, 360001);
    REFUSE(haze_heading, -3600001); REFUSE(haze_heading, 3600001); REFUSE(cell_size, 0); REFUSE(cell_size, 257);
    REFUSE(radius, 0); REFUSE(radius, 73); REFUSE(per_cell, 5); REFUSE(fov, 9999); REFUSE(fov, 170001);
    REFUSE(near_depth, 99); REFUSE(far_depth, 199); REFUSE(far_depth, 1024001); REFUSE(velocity[0], 1000000001);
    REFUSE(velocity[2], -1000000001); REFUSE(velocity[1], INT32_MIN); REFUSE(trail_us, 10000001); REFUSE(alpha, -1);
    REFUSE(alpha, 1000001); REFUSE(trail_alpha, -1); REFUSE(trail_alpha, 1000001); REFUSE(trail_by_light, 2);
    REFUSE(trail_limit, 257); REFUSE(palette_count, 9); REFUSE(glyph, 31); REFUSE(glyph, 0x110000); REFUSE(glyphs[2], 7);
#undef REFUSE

    CHECK(argand_int_haze_cells(&sky, 0, 2, 2, 0, 2, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null cells");
    static const struct { int64_t t; uint32_t w, h; } bad[] = {
        {-1, 2, 2}, {ARGAND_INT_MAX_TIME_US + 1, 2, 2}, {INT64_MIN, 2, 2}, {INT64_MAX, 2, 2}, {0, 0, 2}, {0, 2, 0},
        {0, ARGAND_INT_MAX_COLUMNS + 1, 1}, {0, 1, ARGAND_INT_MAX_ROWS + 1}, {0, UINT32_MAX, UINT32_MAX}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(argand_int_haze_cells(&sky, bad[i].t, bad[i].w, bad[i].h, 0, 2, cells) == ARGAND_INT_OUT_OF_RANGE, "haze %zu", i);
        CHECK(argand_int_stars_cells(&sky, bad[i].t, bad[i].w, bad[i].h, 0, 2, cells) == ARGAND_INT_OUT_OF_RANGE, "stars %zu", i);
    }
    const ArgandIntSurface surfaces[] = {
        {NULL, 4, 4, 4, 8, 16}, {pixels, 0, 4, 4, 8, 16}, {pixels, 4, 0, 4, 8, 16}, {pixels, 4, 4, 3, 8, 16},
        {pixels, ARGAND_INT_MAX_WIDTH + 1, 1, ARGAND_INT_MAX_WIDTH + 1, 8, 16},
        {pixels, 1, ARGAND_INT_MAX_HEIGHT + 1, 1, 8, 16}, {pixels, 4, 4, UINT32_MAX, 8, 16}, {pixels, 4, 4, 4, 0, 16},
        {pixels, 4, 4, 4, 8, 0}, {pixels, 4, 4, 4, 65, 16}, {pixels, 4, 4, 4, 8, 129}};
    for (size_t i = 0; i < sizeof surfaces / sizeof *surfaces; i++) {
        CHECK(argand_int_haze_pixels(&sky, 0, &surfaces[i], 0, 4, 4) == ARGAND_INT_INVALID_ARGUMENT, "surface %zu", i);
        CHECK(argand_int_stars_pixels(&sky, 0, &surfaces[i], 0, 4) == ARGAND_INT_INVALID_ARGUMENT, "surface %zu", i);
    }
    CHECK(argand_int_haze_pixels(&sky, 0, NULL, 0, 4, 4) == ARGAND_INT_INVALID_ARGUMENT, "null surface");
    static const uint32_t steps[] = {0, 3, 5, 32, UINT32_MAX};
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++)
        CHECK(argand_int_haze_pixels(&sky, 0, &s, 0, 4, steps[i]) == ARGAND_INT_OUT_OF_RANGE, "step %u", steps[i]);
    CHECK(argand_int_haze_pixels(&sky, -1, &s, 0, 4, 4) == ARGAND_INT_OUT_OF_RANGE, "negative time");
    CHECK(argand_int_stars_pixels(&sky, INT64_MAX, &s, 0, 4) == ARGAND_INT_OUT_OF_RANGE, "late time");
    /* Rows outside draw nothing. */
    CHECK(argand_int_haze_cells(&sky, 0, 2, 2, 2, UINT32_MAX, cells) == ARGAND_INT_OK, "rows below");
    CHECK(argand_int_stars_cells(&sky, 0, 2, 2, UINT32_MAX, UINT32_MAX, cells) == ARGAND_INT_OK, "rows far below");
    CHECK(argand_int_haze_pixels(&sky, 0, &s, 4, UINT32_MAX, 8) == ARGAND_INT_OK, "rows below");
    CHECK(argand_int_stars_pixels(&sky, 0, &s, UINT32_MAX, 1) == ARGAND_INT_OK, "rows far below");
    CHECK(argand_int_haze_pixels(&sky, 0, &s, 0, 0, 8) == ARGAND_INT_OK, "no rows");
    CHECK(untouched(cells, sizeof *cells * 4) && untouched(pixels, sizeof *pixels * 16), "refused and empty calls write nothing");
    free(fresh); free(cells); free(pixels);
}

/* A value at or between the ends of its range, the ends favoured. */
static int64_t any(int64_t lo, int64_t hi)
{
    const uint32_t r = next();
    if (r % 4 == 0) return lo;
    if (r % 4 == 1) return hi;
    return lo + (int64_t)((((uint64_t)next() << 32) | next()) % (uint64_t)(hi - lo + 1));
}

static void any_sky(ArgandIntSkyOptions *o)
{
    argand_int_sky_defaults(o);
    o->background = next(); o->haze_depth = any(0, 1000000); o->haze_lightness = any(0, 1000000);
    o->haze_chroma = any(0, 400000); o->haze_scale = any(50000, 20000000); o->haze_energy = any(0, 1000000);
    o->haze_turn_ms = any(1000, 86400000); o->haze_hue = any(-360000, 360000); o->haze_range = any(0, 360000);
    o->haze_heading = any(-3600000, 3600000); o->cell_size = any(1, 256);
    o->radius = any(1, (int64_t)o->cell_size * ARGAND_INT_MAX_REACH); o->per_cell = next() % 2;
    o->fov = any(10000, 170000); o->near_depth = any(100, 1024000); o->far_depth = any(o->near_depth, 1024000);
    for (int k = 0; k < 3; k++) o->velocity[k] = any(-1000000000, 1000000000);
    o->trail_us = any(0, 10000000); o->alpha = any(0, 1000000); o->trail_alpha = any(0, 1000000);
    o->trail_by_light = next() & 1; o->trail_limit = any(0, 256); o->seed = next(); o->color = next();
    o->palette_count = any(0, 8);
    for (int i = 0; i < 8; i++) o->palette[i] = next();
}

/* Every extreme together, over surfaces of exactly the memory claimed. */
static void extremes(void)
{
    for (int round = 0; round < 150; round++) {
        ArgandIntSkyOptions o;
        any_sky(&o);
        if (round < 4) {          /* The most stars, the furthest, the widest. */
            o.cell_size = 256; o.radius = 256 * ARGAND_INT_MAX_REACH; o.per_cell = 4; o.near_depth = 100;
            o.far_depth = 1024000; o.fov = round & 1 ? 170000 : 10000; o.trail_us = 10000000; o.trail_limit = 0;
            for (int k = 0; k < 3; k++) o.velocity[k] = round & 2 ? -1000000000 : 1000000000;
        }
        CHECK(argand_int_sky_init(&sky, &o) == ARGAND_INT_OK, "round %d: init", round);
        const int64_t t = round % 5 == 0 ? ARGAND_INT_MAX_TIME_US : any(0, ARGAND_INT_MAX_TIME_US);
        const uint32_t w = round % 7 == 0 ? ARGAND_INT_MAX_COLUMNS : any(1, 90);
        const uint32_t h = round % 7 == 0 ? 3 : round % 11 == 0 ? ARGAND_INT_MAX_ROWS : any(1, 40);
        ArgandIntCell *cells = exactly(sizeof *cells * w * h);
        CHECK(argand_int_haze_cells(&sky, t, w, h, 0, h, cells) == ARGAND_INT_OK, "round %d: haze", round);
        CHECK(argand_int_stars_cells(&sky, t, w, h, 0, h, cells) == ARGAND_INT_OK, "round %d: stars", round);
        for (uint32_t i = 0; i < w * h; i++)
            if (cells[i].scalar > 0x10ffff || cells[i].fg > 0xffffff || cells[i].bg > 0xffffff) {
                CHECK(0, "round %d: cell %u holds %x %x %x", round, i, cells[i].scalar, cells[i].fg, cells[i].bg);
                break;
            }
        free(cells);
        const uint32_t pw = round % 9 == 0 ? ARGAND_INT_MAX_WIDTH : any(1, 200);
        const uint32_t ph = round % 9 == 0 ? 2 : any(1, 120);
        const uint32_t stride = pw + next() % 5;
        const uint32_t cw = round < 4 ? 1 : any(1, ARGAND_INT_MAX_CELL_WIDTH), ch = any(1, ARGAND_INT_MAX_CELL_HEIGHT);
        uint32_t *pixels = exactly(sizeof *pixels * ((size_t)stride * (ph - 1) + pw));
        const ArgandIntSurface s = {pixels, pw, ph, stride, cw, ch};
        CHECK(argand_int_haze_pixels(&sky, t, &s, 0, ph, 1u << (next() % 5)) == ARGAND_INT_OK, "round %d: haze pixels", round);
        CHECK(argand_int_stars_pixels(&sky, t, &s, 0, ph) == ARGAND_INT_OK, "round %d: star pixels", round);
        for (uint32_t y = 0; y + 1 < ph; y++)      /* Past the width is not drawn. */
            CHECK(untouched(pixels + (size_t)y * stride + pw, (stride - pw) * sizeof *pixels), "round %d: stride gap", round);
        free(pixels);
    }
}

/* Rows drawn in bands, in any order, are the rows drawn at once. */
static void bands(void)
{
    enum { W = 100, H = 41, PW = 333, PH = 187 };
    ArgandIntSkyOptions o;
    argand_int_sky_defaults(&o);
    o.per_cell = 4;
    CHECK(argand_int_sky_init(&sky, &o) == ARGAND_INT_OK, "init");
    static ArgandIntCell whole[W * H], parts[W * H];
    static uint32_t whole_pixels[PW * PH], part_pixels[PW * PH];
    const ArgandIntSurface a = {whole_pixels, PW, PH, PW, 8, 16}, b = {part_pixels, PW, PH, PW, 8, 16};
    for (int64_t t = 0; t < 5; t++) {
        argand_int_haze_cells(&sky, t * 1234567, W, H, 0, H, whole);
        argand_int_stars_cells(&sky, t * 1234567, W, H, 0, H, whole);
        argand_int_haze_pixels(&sky, t * 1234567, &a, 0, PH, 8);
        argand_int_stars_pixels(&sky, t * 1234567, &a, 0, PH);
        const int tall = 1 + (int)t * 3;
        for (int top = (H - 1) / tall * tall; top >= 0; top -= tall) {
            argand_int_haze_cells(&sky, t * 1234567, W, H, top, tall, parts);
            argand_int_stars_cells(&sky, t * 1234567, W, H, top, tall, parts);
        }
        for (int top = (PH - 1) / tall * tall; top >= 0; top -= tall) {
            argand_int_haze_pixels(&sky, t * 1234567, &b, top, tall, 8);
            argand_int_stars_pixels(&sky, t * 1234567, &b, top, tall);
        }
        CHECK(!memcmp(whole, parts, sizeof whole), "cells in bands of %d", tall);
        CHECK(!memcmp(whole_pixels, part_pixels, sizeof whole_pixels), "pixels in bands of %d", tall);
    }
}

/* A font that hands out bitmaps of exactly the size the core is told. */
typedef struct Font { uint32_t cell_width, cell_height; uint8_t *bits[3]; } Font;

static const uint8_t *bitmap(void *user, uint32_t scalar, uint32_t columns)
{
    Font *f = user;
    return scalar == 'n' ? NULL : f->bits[columns];
}

static void font_open(Font *f, uint32_t w, uint32_t h)
{
    f->cell_width = w;
    f->cell_height = h;
    f->bits[0] = NULL;
    for (uint32_t c = 1; c <= 2; c++) {
        const size_t bytes = (size_t)((w * c + 7) / 8) * h;
        f->bits[c] = exactly(bytes);
        memset(f->bits[c], 0xff, bytes);
    }
}

static void font_close(Font *f) { free(f->bits[1]); free(f->bits[2]); }

static void text_refusals(void)
{
    static const ArgandIntGlyph good[2] = {{'a', 0, 0, 1}, {'b', 1, 0, 1}};
    uint32_t rank[2], index = 7;
    ArgandIntText *t = exactly(sizeof *t);
    CHECK(argand_int_text_name(argand_int_text_count()) == NULL && argand_int_text_name(UINT32_MAX) == NULL, "name outside");
    CHECK(argand_int_text_find("glyph", &index) == ARGAND_INT_INVALID_ARGUMENT && index == 7, "a prefix of a name");
    CHECK(argand_int_text_find("glyph-rains", &index) == ARGAND_INT_INVALID_ARGUMENT, "a name and more");
    CHECK(argand_int_text_find(NULL, &index) == ARGAND_INT_INVALID_ARGUMENT, "null name");
    CHECK(argand_int_text_find("glyph-rain", NULL) == ARGAND_INT_INVALID_ARGUMENT, "null index");
    CHECK(argand_int_text_init(NULL, 0, 0, good, 2, rank, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null text");
    CHECK(argand_int_text_init(t, argand_int_text_count(), 0, good, 2, rank, NULL) == ARGAND_INT_INVALID_ARGUMENT, "no such one");
    CHECK(argand_int_text_init(t, 0, 0, NULL, 2, rank, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null glyphs");
    CHECK(argand_int_text_init(t, 0, 0, good, 2, NULL, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null rank");
    CHECK(argand_int_text_init(t, 0, 0, good, ARGAND_INT_MAX_GLYPHS + 1, rank, NULL) == ARGAND_INT_OUT_OF_RANGE, "too long");
#define REFUSE(member, value) do { ArgandIntTextOptions o = {0}; o.member = (value); \
    CHECK(argand_int_text_init(t, 0, 0, good, 2, rank, &o) == ARGAND_INT_OUT_OF_RANGE, #member " = " #value); } while (0)
    REFUSE(set, 1u << 12); REFUSE(duration_us, 60000001); REFUSE(stagger_us, 10000001); REFUSE(jitter_us, 10000001);
    REFUSE(delay_us, UINT32_MAX); REFUSE(distance, -1); REFUSE(distance, 100001); REFUSE(scatter, 120001);
    REFUSE(variation, 2000001); REFUSE(wind, INT32_MIN); REFUSE(overshoot, 3001); REFUSE(cycles, 50001);
    REFUSE(scramble_hz, 120001); REFUSE(hue_spread, -360001); REFUSE(trail_length, 9); REFUSE(batch, 129);
    REFUSE(easing, 10); REFUSE(hide, 2); REFUSE(reverse_order, 2); REFUSE(random_order, 2); REFUSE(local, 2);
    REFUSE(source, 2); REFUSE(width, 1025); REFUSE(ink, 0x1000000);
#undef REFUSE
    static const uint32_t surrogate[] = {'a', 0xd800};
    ArgandIntTextOptions o = {.alphabet = surrogate, .alphabet_count = 2};
    CHECK(argand_int_text_init(t, 0, 0, good, 2, rank, &o) == ARGAND_INT_OUT_OF_RANGE, "surrogate letter");
    o.alphabet_count = 0;
    CHECK(argand_int_text_init(t, 0, 0, good, 2, rank, &o) == ARGAND_INT_OUT_OF_RANGE, "empty alphabet");
    o.alphabet_count = ARGAND_INT_MAX_ALPHABET + 1;
    CHECK(argand_int_text_init(t, 0, 0, good, 2, rank, &o) == ARGAND_INT_OUT_OF_RANGE, "long alphabet");
    static const ArgandIntGlyph bad[] = {
        {0x110000, 0, 0, 1}, {0xdfff, 0, 0, 1}, {'a', -1, 0, 1}, {'a', 4097, 0, 1}, {'a', 0, -1, 1}, {'a', 0, 4097, 1},
        {'a', 0, 0, 0}, {'a', 0, 0, 3}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        CHECK(argand_int_text_init(t, 0, 0, &bad[i], 1, rank, NULL) == ARGAND_INT_OUT_OF_RANGE, "glyph %zu", i);
    CHECK(untouched(t, sizeof *t), "a refused init writes nothing");

    ArgandIntCell cells[4];
    uint32_t pixels[16];
    memset(cells, 0x5a, sizeof cells);
    memset(pixels, 0x5a, sizeof pixels);
    const ArgandIntSurface surface = {pixels, 4, 4, 4, 8, 16};
    ArgandIntPose pose;
    int64_t end;
    Font f;
    font_open(&f, 8, 16);
    CHECK(argand_int_text_cells(t, 0, 0, 0, 2, 2, cells) == ARGAND_INT_INVALID_ARGUMENT, "not initialised");
    CHECK(argand_int_text_pose(t, 0, 0, 0, &pose) == ARGAND_INT_INVALID_ARGUMENT, "not initialised");
    CHECK(argand_int_text_end(t, &end) == ARGAND_INT_INVALID_ARGUMENT, "not initialised");
    CHECK(argand_int_text_pixels(t, 0, 0, 0, &surface, bitmap, &f) == ARGAND_INT_INVALID_ARGUMENT, "not initialised");
    CHECK(argand_int_text_init(t, 2, 9, good, 2, rank, NULL) == ARGAND_INT_OK, "init");
    CHECK(argand_int_text_pose(t, 2, 0, 0, &pose) == ARGAND_INT_INVALID_ARGUMENT, "no such glyph");
    CHECK(argand_int_text_pose(t, 0, 0, 9, &pose) == ARGAND_INT_OUT_OF_RANGE, "no such trail");
    CHECK(argand_int_text_pose(t, 0, -1, 0, &pose) == ARGAND_INT_OUT_OF_RANGE, "negative time");
    CHECK(argand_int_text_end(t, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null end");
    CHECK(argand_int_text_cells(t, INT64_MAX, 0, 0, 2, 2, cells) == ARGAND_INT_OUT_OF_RANGE, "late");
    CHECK(argand_int_text_cells(t, 0, 0, 0, 0, 2, cells) == ARGAND_INT_OUT_OF_RANGE, "no columns");
    CHECK(argand_int_text_cells(t, 0, INT32_MIN, 0, 2, 2, cells) == ARGAND_INT_OUT_OF_RANGE, "far column");
    CHECK(argand_int_text_cells(t, 0, 0, INT32_MAX, 2, 2, cells) == ARGAND_INT_OUT_OF_RANGE, "far row");
    CHECK(argand_int_text_cells(t, 0, 0, 0, 2, 2, NULL) == ARGAND_INT_INVALID_ARGUMENT, "null cells");
    CHECK(argand_int_text_pixels(t, 0, 0, 0, &surface, NULL, NULL) == ARGAND_INT_INVALID_ARGUMENT, "no font");
    CHECK(argand_int_text_pixels(t, 0, 0, 0, NULL, bitmap, &f) == ARGAND_INT_INVALID_ARGUMENT, "no surface");
    CHECK(argand_int_text_pixels(t, 0, 70000, 0, &surface, bitmap, &f) == ARGAND_INT_OUT_OF_RANGE, "far column");
    CHECK(untouched(cells, sizeof cells) && untouched(pixels, sizeof pixels), "refused calls write nothing");
    CHECK(argand_int_text_init(t, 0, 0, NULL, 0, NULL, NULL) == ARGAND_INT_OK, "an empty text");
    CHECK(argand_int_text_end(t, &end) == ARGAND_INT_OK && end == 0, "which is over at once");
    CHECK(argand_int_text_cells(t, 0, 0, 0, 2, 2, cells) == ARGAND_INT_OK && untouched(cells, sizeof cells), "and draws nothing");
    font_close(&f);
    free(t);
}

/* Every transition with the longest text and values at the ends of their ranges,
 * over grids and surfaces of exactly the memory claimed. */
static void text_extremes(void)
{
    static uint32_t alphabet[ARGAND_INT_MAX_ALPHABET];
    for (uint32_t i = 0; i < ARGAND_INT_MAX_ALPHABET; i++) alphabet[i] = next() % 0xd800;
    for (uint32_t round = 0; round < 6 * argand_int_text_count(); round++) {
        const uint32_t transition = round % argand_int_text_count();
        const uint32_t n = round % 50 == 0 ? ARGAND_INT_MAX_GLYPHS : any(0, 40);
        ArgandIntGlyph *glyphs = exactly(sizeof *glyphs * n);
        uint32_t *rank = exactly(sizeof *rank * n);
        for (uint32_t i = 0; i < n; i++)
            glyphs[i] = (ArgandIntGlyph){next() % 9 == 0 ? '\n' : next() % 0x3000 + 32, (int16_t)any(0, 4096),
                                         (int16_t)any(0, 4096), (uint8_t)(1 + next() % 2)};
        if (round % 3 == 0)
            for (uint32_t i = 0; i < n; i++) { glyphs[i].column = (int16_t)(i % 30); glyphs[i].row = (int16_t)(i / 30 % 8); }
        ArgandIntTextOptions o = {
            .set = next() & 0xfff, .duration_us = any(0, 60000000), .stagger_us = any(0, 10000000),
            .jitter_us = any(0, 10000000), .delay_us = any(0, 60000000), .distance = any(0, 100000),
            .scatter = any(0, 120000), .variation = any(0, 2000000), .wind = any(-100000, 100000),
            .overshoot = any(0, 3000), .cycles = any(0, 50000), .scramble_hz = any(0, 120000),
            .hue_spread = any(-360000, 360000), .trail_length = any(0, 8), .batch = any(0, 128), .easing = any(0, 9),
            .hide = next() & 1, .reverse_order = next() & 1, .random_order = next() & 1, .local = next() % 8 == 0,
            .source = next() & 1, .width = any(0, 1024), .ink = next() & 0xffffff,
            .alphabet = round & 1 ? alphabet : NULL, .alphabet_count = any(1, ARGAND_INT_MAX_ALPHABET)};
        ArgandIntText t;
        CHECK(argand_int_text_init(&t, transition, next(), glyphs, n, rank, &o) == ARGAND_INT_OK, "round %u: init", round);
        /* The order is a permutation. */
        uint8_t seen[ARGAND_INT_MAX_GLYPHS] = {0};
        for (uint32_t i = 0; i < n; i++) {
            CHECK(rank[i] < n && !seen[rank[i]], "round %u: rank %u of %u", round, rank[i], i);
            if (rank[i] < n) seen[rank[i]] = 1;
        }
        int64_t end = 0;
        CHECK(argand_int_text_end(&t, &end) == ARGAND_INT_OK, "round %u: end", round);
        const int64_t times[] = {0, end / 2, end ? end - 1 : 0, end, ARGAND_INT_MAX_TIME_US, any(0, end)};
        const uint32_t w = any(1, 80), h = any(1, 30);
        const uint32_t pw = any(1, 300), ph = any(1, 200), cw = any(1, ARGAND_INT_MAX_CELL_WIDTH),
                       ch = any(1, ARGAND_INT_MAX_CELL_HEIGHT);
        ArgandIntCell *cells = exactly(sizeof *cells * w * h);
        for (uint32_t i = 0; i < w * h; i++) cells[i] = (ArgandIntCell){' ', 0, 0};
        uint32_t *pixels = exactly(sizeof *pixels * pw * ph);
        const ArgandIntSurface surface = {pixels, pw, ph, pw, cw, ch};
        Font f;
        font_open(&f, cw, ch);
        for (size_t k = 0; k < sizeof times / sizeof *times; k++) {
            const int32_t x = any(-65536, 65536) % (k & 1 ? 65536 : 40), y = any(-65536, 65536) % (k & 1 ? 65536 : 20);
            CHECK(argand_int_text_cells(&t, times[k], x, y, w, h, cells) == ARGAND_INT_OK, "round %u: cells", round);
            CHECK(argand_int_text_pixels(&t, times[k], x, y, &surface, bitmap, &f) == ARGAND_INT_OK, "round %u: pixels", round);
            if (n) {
                ArgandIntPose pose;
                const uint32_t i = next() % n;
                CHECK(argand_int_text_pose(&t, i, times[k], next() % 9, &pose) == ARGAND_INT_OK, "round %u: pose", round);
                CHECK(pose.alpha <= 16777216 && pose.color <= 0xffffff && pose.scalar <= 0x10ffff, "round %u: pose %u %x %x",
                      round, pose.alpha, pose.color, pose.scalar);
            }
        }
        /* No second half of a wide glyph is left without its first. */
        for (uint32_t i = 0; i < w * h; i++)
            if (cells[i].fg > 0xffffff || cells[i].bg > 0xffffff || cells[i].scalar > 0x10ffff ||
                (!cells[i].scalar && (i % w == 0 || !cells[i - 1].scalar))) {
                CHECK(0, "round %u: cell %u holds %x", round, i, cells[i].scalar);
                break;
            }
        font_close(&f);
        free(cells); free(pixels); free(glyphs); free(rank);
    }
}

/* Settled, a text's pixels are its glyphs' bitmaps in their cells; half way,
 * a glyph's bitmap stands where its pose says, to the pixel. */
static void text_pixels(void)
{
    enum { W = 320, H = 200, CW = 8, CH = 16 };
    static const ArgandIntGlyph glyphs[] = {{'a', 0, 0, 1}, {0x6f22, 1, 0, 2}, {'n', 3, 0, 1}, {' ', 4, 0, 1}, {'z', 0, 2, 1}};
    static uint32_t pixels[W * H];
    uint32_t rank[5];
    const ArgandIntSurface surface = {pixels, W, H, W, CW, CH};
    Font f;
    font_open(&f, CW, CH);
    for (uint32_t transition = 0; transition < argand_int_text_count(); transition++) {
        ArgandIntText t;
        int64_t end;
        CHECK(argand_int_text_init(&t, transition, 4, glyphs, 5, rank, NULL) == ARGAND_INT_OK, "init");
        argand_int_text_end(&t, &end);
        memset(pixels, 0, sizeof pixels);
        CHECK(argand_int_text_pixels(&t, end, 3, 4, &surface, bitmap, &f) == ARGAND_INT_OK, "settled");
        ArgandIntPose pose;
        argand_int_text_pose(&t, 0, end, 0, &pose);
        long wrong = 0;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                const int in = (y / CH == 4 && x / CW >= 3 && x / CW < 6) || (y / CH == 6 && x / CW == 3);
                wrong += in != (pixels[y * W + x] != 0);
            }
        CHECK(!wrong, "%s settled: %ld pixels", argand_int_text_name(transition), wrong);

        /* One glyph, no echoes, on black: every lit pixel is inside its pose. */
        static const ArgandIntGlyph one = {'a', 10, 5, 1};
        ArgandIntTextOptions o = {.set = 1u << 11};
        CHECK(argand_int_text_init(&t, transition, 4, &one, 1, rank, &o) == ARGAND_INT_OK, "one");
        argand_int_text_end(&t, &end);
        for (int k = 1; k < 8; k++) {
            memset(pixels, 0, sizeof pixels);
            argand_int_text_pixels(&t, end * k / 8, 0, 0, &surface, bitmap, &f);
            argand_int_text_pose(&t, 0, end * k / 8, 0, &pose);
            const int64_t left = 10 * CW + ((pose.x * CW + 32768) >> 16), top = 5 * CH + ((pose.y * CH + 32768) >> 16);
            wrong = 0;
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++)
                    if (pixels[y * W + x])
                        wrong += x < left || x >= left + CW || y < top || y >= top + CH;
            CHECK(!wrong, "%s at %d/8: %ld pixels outside the pose", argand_int_text_name(transition), k, wrong);
        }
    }
    font_close(&f);
}

int main(void)
{
    refusals();
    text_refusals();
    text_extremes();
    text_pixels();
    extremes();
    bands();
    printf("integer_hostile: %ld checks, %d failed\n", checks, failures);
    return failures != 0;
}
