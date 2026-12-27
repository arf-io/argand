/* The integer core (src/integer) against Argand, the definition: the same
 * scene drawn by both and compared cell by cell. */
#include <argand/frame.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <argand/sky.h>
#include <argand_integer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The most a channel of a colour may differ. Argand rounds once, from doubles;
 * the core rounds its fixed point on the way. */
#define TOLERANCE 2

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static void utf8(char *out, uint32_t c)
{
    if (c < 0x80) { out[0] = (char)c; out[1] = 0; }
    else if (c < 0x800) { out[0] = (char)(0xc0 | c >> 6); out[1] = (char)(0x80 | (c & 63)); out[2] = 0; }
    else { out[0] = (char)(0xe0 | c >> 12); out[1] = (char)(0x80 | (c >> 6 & 63)); out[2] = (char)(0x80 | (c & 63)); out[3] = 0; }
}

/* The scene Argand draws for these options: the stock sky, no sampling named.
 * (A sky that names one is drawn by Argand's picture renderer, which averages
 * points over the cell; the core has the stock half blocks only.) */
static ArgandScene *scene(const ArgandIntSkyOptions *o, int haze, int stars)
{
    char j[4096], part[2048], layers[3600] = "", palette[160] = "", glyph[8];
    if (haze) {
        snprintf(layers, sizeof layers,
                 "{\"kind\":\"field\",\"field\":{\"sky\":\"haze\",\"skyOptions\":{\"background\":\"#%06x\","
                 "\"hazeDepth\":%.6f,\"hazeTurnSeconds\":%.3f,\"hazeHue\":%.3f,\"hazeRange\":%.3f,\"hazeLightness\":%.6f,"
                 "\"hazeChroma\":%.6f,\"hazeScale\":%.6f,\"hazeHeading\":%.3f,\"hazeEnergy\":%.6f}}}",
                 o->background, o->haze_depth / 1e6, o->haze_turn_ms / 1e3, o->haze_hue / 1e3, o->haze_range / 1e3,
                 o->haze_lightness / 1e6, o->haze_chroma / 1e6, o->haze_scale / 1e6, o->haze_heading / 1e3, o->haze_energy / 1e6);
    }
    if (stars) {
        for (uint32_t i = 0; i < o->palette_count; i++)
            snprintf(palette + strlen(palette), sizeof palette - strlen(palette), "%s\"#%06x\"", i ? "," : "", o->palette[i]);
        utf8(glyph, o->glyph ? o->glyph : 0xb7);
        snprintf(part, sizeof part,
                 "{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":%u,\"radius\":%u,\"perCell\":%u,"
                 "\"output\":\"glyphs\",\"trailLimit\":%u,\"hashSeed\":%u,\"style\":{%s%s%s\"color\":\"#%06x\",\"glyph\":\"%s\","
                 "%s\"trailAlpha\":%.6f,\"trailByLight\":%s},\"drift\":{\"velocity\":[%.6f,%.6f,%.6f],\"trailUs\":%u}}}",
                 o->cell_size, o->radius, o->per_cell, o->trail_limit ? o->trail_limit : 256, o->seed,
                 o->palette_count ? "\"palette\":[" : "", palette, o->palette_count ? "]," : "", o->color, glyph,
                 o->alpha ? "\"alpha\":0.5," : "", o->trail_alpha / 1e6, o->trail_by_light ? "true" : "false",
                 o->velocity[0] / 1e6, o->velocity[1] / 1e6, o->velocity[2] / 1e6, o->trail_us);
        snprintf(layers + strlen(layers), sizeof layers - strlen(layers), "%s%s", haze ? "," : "", part);
    }
    snprintf(j, sizeof j,
             "{\"op\":\"backdrop\",\"id\":\"sky\",\"frameUs\":100000,\"layers\":[%s],\"view\":{\"background\":\"#%06x\","
             "\"camera\":{\"pose\":{\"position\":[0,0,0]}},\"fovDegrees\":%.3f,\"nearDepth\":%.3f,\"farDepth\":%.3f}}",
             layers, o->background, o->fov / 1e3, o->near_depth / 1e3, o->far_depth / 1e3);
    ArgandScene *s;
    if (argand_scene_create(NULL, NULL, &s) || argand_scene_register_stock(s) || argand_scene_register_spatial(s)) exit(2);
    if (argand_scene_command(s, (ArgandByteView){j, strlen(j)})) { fprintf(stderr, "Argand refused the scene: %s\n", j); exit(2); }
    return s;
}

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static ArgandIntCell cell_of(const ArgandFrame *f, int x, int y)
{
    ArgandCellView v;
    argand_frame_cell(f, (ArgandCellPoint){x, y}, &v);
    const unsigned char *g = (const unsigned char *)v.glyph.data;
    uint32_t s = v.glyph.count ? g[0] : 32;
    if (v.glyph.count == 2) s = (g[0] & 31u) << 6 | (g[1] & 63u);
    if (v.glyph.count == 3) s = (g[0] & 15u) << 12 | (g[1] & 63u) << 6 | (g[2] & 63u);
    return (ArgandIntCell){s, rgb(v.style.foreground), rgb(v.style.background)};
}

static int apart(uint32_t a, uint32_t b)
{
    int most = 0;
    for (int s = 0; s < 24; s += 8) {
        const int d = abs((int)(a >> s & 255) - (int)(b >> s & 255));
        if (d > most) most = d;
    }
    return most;
}

typedef struct Score { long cells, exact, glyph, over, marks; int worst; } Score;

static void compare_sky(const char *name, const ArgandIntSkyOptions *o, int haze, int stars, int w, int h, int64_t t, Score *score)
{
    static ArgandIntSky sky;
    CHECK(argand_int_sky_init(&sky, o) == ARGAND_INT_OK, "%s: init", name);
    ArgandIntCell *mine = calloc((size_t)w * h, sizeof *mine);
    for (int i = 0; i < w * h; i++) mine[i] = (ArgandIntCell){32, o->background, o->background};
    if (haze) CHECK(argand_int_haze_cells(&sky, t, w, h, 0, h, mine) == ARGAND_INT_OK, "%s: haze", name);
    if (stars) CHECK(argand_int_stars_cells(&sky, t, w, h, 0, h, mine) == ARGAND_INT_OK, "%s: stars", name);
    ArgandScene *s = scene(o, haze, stars);
    const ArgandFrame *f;
    argand_scene_advance(s, t, ARGAND_MOTION_FULL);
    if (argand_scene_render(s, (ArgandCellSize){w, h}, &f)) exit(2);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            ArgandIntCell a = cell_of(f, x, y), b = mine[y * w + x];
            /* A space shows its ground only, as a half block of one colour does. */
            if (a.scalar == 32) a = (ArgandIntCell){0x2580, a.bg, a.bg};
            if (b.scalar == 32) b = (ArgandIntCell){0x2580, b.bg, b.bg};
            score->cells++;
            score->marks += a.scalar != 0x2580 || b.scalar != 0x2580;
            if (a.scalar != b.scalar) {
                score->glyph++;
                if (getenv("ARGAND_INTEGER_VERBOSE"))
                    fprintf(stderr, "%s %dx%d t=%lld (%d,%d) glyph U+%04X ours U+%04X\n", name, w, h, (long long)t, x, y, a.scalar, b.scalar);
                continue;
            }
            const int fg = apart(a.fg, b.fg), bg = apart(a.bg, b.bg), d = fg > bg ? fg : bg;
            if (d > score->worst) score->worst = d;
            score->exact += !d;
            if (d > TOLERANCE) {
                score->over++;
                if (getenv("ARGAND_INTEGER_VERBOSE"))
                    fprintf(stderr, "%s %dx%d t=%lld (%d,%d) U+%04X %06x/%06x ours %06x/%06x\n", name, w, h, (long long)t, x, y,
                            a.scalar, a.fg, a.bg, b.fg, b.bg);
            }
        }
    argand_scene_destroy(s);
    free(mine);
}

static const int SIZES[][2] = {{1, 1}, {2, 3}, {37, 11}, {80, 24}, {106, 33}, {160, 50}, {240, 67}};
static const int64_t TIMES[] = {0, 1000000, 61500000, INT64_C(3600000000), INT64_C(2592000000000), INT64_C(31536000000000),
                                INT64_C(315360000000000)};

/* The options the sweep moves through: the stock look, then seeds, speeds,
 * fields of view and haze settings away from it. */
static int variant(int n, ArgandIntSkyOptions *o, const char **name)
{
    argand_int_sky_defaults(o);
    switch (n) {
    case 0: *name = "stock"; break;
    case 1: *name = "seed 1, still"; o->seed = 1; o->velocity[0] = o->velocity[1] = o->velocity[2] = 0; break;
    case 2: *name = "seed 7, ten times as fast"; o->seed = 7; for (int k = 0; k < 3; k++) o->velocity[k] *= 10; break;
    case 3: *name = "seed 99999, slow and backwards"; o->seed = 99999; for (int k = 0; k < 3; k++) o->velocity[k] /= -20; break;
    case 4: *name = "dense, wide view"; o->seed = 4294967295u; o->per_cell = 4; o->cell_size = 9; o->radius = 54; o->fov = 120000; break;
    case 5: *name = "narrow view, long trails"; o->fov = 25000; o->trail_us = 2000000; o->trail_limit = 80; o->trail_by_light = 0; break;
    case 6: *name = "heading, energy, full wheel"; o->haze_heading = 1234500; o->haze_energy = 350000; o->haze_range = 360000;
        o->haze_hue = -200000; break;
    case 7: *name = "bright, short turn"; o->background = 0x202830; o->haze_depth = 1000000; o->haze_lightness = 700000;
        o->haze_chroma = 300000; o->haze_scale = 3300000; o->haze_turn_ms = 7000; o->haze_heading = -900000; break;
    case 8: *name = "one colour, faint, glyph"; o->palette_count = 0; o->color = 0x40c0ff; o->alpha = 500000; o->glyph = '*';
        o->trail_alpha = 300000; break;
    case 9: *name = "large scale"; o->haze_scale = 20000000; o->background = 0; o->haze_depth = 250000; break;
    default: return 0;
    }
    return 1;
}

static void sky_sweep(void)
{
    static const struct { const char *name; int haze, stars; } layers[] = {{"haze", 1, 0}, {"stars", 0, 1}, {"haze+stars", 1, 1}};
    ArgandIntSkyOptions o;
    const char *name;
    for (int l = 0; l < 3; l++) {
        Score total = {0};
        for (int v = 0; variant(v, &o, &name); v++) {
            Score score = {0};
            /* The stock look at every size and time; each other variant at
             * every time, the sizes taking turns. */
            const size_t sizes = sizeof SIZES / sizeof *SIZES;
            for (size_t t = 0; t < sizeof TIMES / sizeof *TIMES; t++)
                for (size_t s = 0; s < (v ? 1 : sizes); s++) {
                    const int *size = SIZES[v ? ((size_t)v + t) % sizes : s];
                    compare_sky(name, &o, layers[l].haze, layers[l].stars, size[0], size[1], TIMES[t], &score);
                }
            printf("%-10s %-32s cells %7ld exact %7ld glyph %4ld over %4ld worst %3d marks %6ld\n", layers[l].name, name,
                   score.cells, score.exact, score.glyph, score.over, score.worst, score.marks);
            total.cells += score.cells; total.glyph += score.glyph; total.over += score.over; total.exact += score.exact;
            if (score.worst > total.worst) total.worst = score.worst;
        }
        printf("%-10s all: cells %ld exact %ld, glyph differs %ld, over %d: %ld, worst %d\n", layers[l].name, total.cells,
               total.exact, total.glyph, TOLERANCE, total.over, total.worst);
        CHECK(!total.glyph && !total.over, "%s: the core and Argand differ (ARGAND_INTEGER_VERBOSE=1 names the cells)", layers[l].name);
    }
}

/* Pixels. The haze's reference is Argand's sky field asked once a pixel, the
 * pixel being its cell. step 1 is held to the tolerance; a coarse step is
 * held, on surfaces of 320 pixels and more, to STEP_TOLERANCE: what running
 * straight between samples costs. */
#define STEP_TOLERANCE 3

static void haze_pixels(void)
{
    static const int sizes[][2] = {{1, 1}, {17, 5}, {320, 200}, {1366, 768}};
    static const int64_t times[] = {0, INT64_C(3600000000), INT64_C(315360000000000)};
    static ArgandIntSky sky;
    ArgandIntSkyOptions o;
    argand_int_sky_defaults(&o);
    CHECK(argand_int_sky_init(&sky, &o) == ARGAND_INT_OK, "init");
    const ArgandSkyOptions so = {.set = ARGAND_SKY_SET_BACKGROUND | ARGAND_SKY_SET_HAZE_DEPTH | ARGAND_SKY_SET_HAZE_TURN |
                                        ARGAND_SKY_SET_HAZE_SCALE | ARGAND_SKY_SET_HAZE_LIGHTNESS | ARGAND_SKY_SET_HAZE_CHROMA |
                                        ARGAND_SKY_SET_HAZE_HUE | ARGAND_SKY_SET_HAZE_RANGE,
                                 .background = {10, 14, 20, 255}, .haze_depth = .55, .haze_turn_s = 120, .haze_scale = .8,
                                 .haze_lightness = .34, .haze_chroma = .09, .haze_hue = 225, .haze_range = 70};
    ArgandSky *reference;
    if (argand_sky_create(NULL, "haze", &so, &reference)) exit(2);
    int worst[3] = {0};
    for (size_t z = 0; z < sizeof sizes / sizeof *sizes; z++)
        for (size_t t = 0; t < sizeof times / sizeof *times; t++) {
            const int w = sizes[z][0], h = sizes[z][1];
            static const uint32_t steps[3] = {1, 4, 8};
            uint32_t *pixels = malloc(sizeof *pixels * (size_t)w * h * 3);
            for (int k = 0; k < 3; k++) {
                const ArgandIntSurface surface = {pixels + (size_t)k * w * h, w, h, w, 8, 16};
                CHECK(argand_int_haze_pixels(&sky, times[t], &surface, 0, h, steps[k]) == ARGAND_INT_OK, "haze pixels");
            }
            ArgandBackdropView view = {0};
            view.size = (ArgandCellSize){w, h};
            view.time = times[t];
            /* Every third pixel each way of a large surface, and its edges. */
            const int stride = w > 400 ? 3 : 1;
            for (int y = 0; y < h; y += y + stride < h - 1 || y == h - 1 ? stride : h - 1 - y)
                for (int x = 0; x < w; x += x + stride < w - 1 || x == w - 1 ? stride : w - 1 - x) {
                    double p;
                    ArgandRgba c;
                    const ArgandBackdropSample at = {.x = x, .y = y, .width = 1, .height = 1};
                    argand_sky_field_scalar(reference, &view, at, &p);
                    argand_sky_field_color(reference, &view, p, &c);
                    for (int k = 0; k < 3; k++) {
                        const int d = apart(rgb(c), pixels[(size_t)k * w * h + (size_t)y * w + x]);
                        /* A coarse step is for a screen's pixels: on a surface a
                         * few pixels wide one block spans a whole hill. */
                        if ((!k || w >= 320) && d > worst[k]) worst[k] = d;
                    }
                }
            free(pixels);
            if (getenv("ARGAND_INTEGER_VERBOSE")) fprintf(stderr, "%dx%d t=%zu worst so far %d %d %d\n", w, h, t, worst[0], worst[1], worst[2]);
        }
    printf("haze pixels, worst channel difference: step 1: %d, step 4: %d, step 8: %d\n", worst[0], worst[1], worst[2]);
    CHECK(worst[0] <= TOLERANCE, "haze pixels at step 1");
    CHECK(worst[1] <= STEP_TOLERANCE && worst[2] <= STEP_TOLERANCE, "haze pixels between samples");
    argand_sky_destroy(reference);
}

/* Stars in pixels, held to Argand's cells: every cell Argand puts a star's
 * head in has a lit pixel, and no pixel is lit further than a cell from one of
 * Argand's marks (a pixel is finer than a braille dot). */
static void star_pixels(void)
{
    enum { W = 1280, H = 800, CW = 8, CH = 16, COLUMNS = W / CW, ROWS = H / CH };
    static uint32_t pixels[W * H];
    static ArgandIntSky sky;
    ArgandIntSkyOptions o;
    argand_int_sky_defaults(&o);
    o.per_cell = 2;
    CHECK(argand_int_sky_init(&sky, &o) == ARGAND_INT_OK, "init");
    const ArgandIntSurface surface = {pixels, W, H, W, CW, CH};
    long heads = 0, unlit = 0, lit = 0, astray = 0;
    for (size_t t = 0; t < sizeof TIMES / sizeof *TIMES; t++) {
        memset(pixels, 0, sizeof pixels);
        CHECK(argand_int_stars_pixels(&sky, TIMES[t], &surface, 0, H) == ARGAND_INT_OK, "star pixels");
        ArgandScene *s = scene(&o, 0, 1);
        const ArgandFrame *f;
        argand_scene_advance(s, TIMES[t], ARGAND_MOTION_FULL);
        if (argand_scene_render(s, (ArgandCellSize){COLUMNS, ROWS}, &f)) exit(2);
        static unsigned char mark[ROWS][COLUMNS];
        for (int y = 0; y < ROWS; y++)
            for (int x = 0; x < COLUMNS; x++) {
                const uint32_t scalar = cell_of(f, x, y).scalar;
                mark[y][x] = scalar != 32;
                /* A head too faint to differ from its ground lights no pixel. */
                if (scalar != 0xb7 || apart(cell_of(f, x, y).fg, cell_of(f, x, y).bg) <= TOLERANCE) continue;
                heads++;
                int any = 0;
                /* The square is a few pixels and may cross into the next cell. */
                for (int j = y * CH - 1; j <= (y + 1) * CH; j++)
                    for (int i = x * CW - 1; i <= (x + 1) * CW; i++)
                        if (j >= 0 && i >= 0 && j < H && i < W && pixels[j * W + i]) any = 1;
                unlit += !any;
            }
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                if (!pixels[y * W + x]) continue;
                lit++;
                int near = 0;
                for (int j = y / CH - 1; j <= y / CH + 1; j++)
                    for (int i = x / CW - 1; i <= x / CW + 1; i++)
                        if (j >= 0 && i >= 0 && j < ROWS && i < COLUMNS && mark[j][i]) near = 1;
                astray += !near;
            }
        argand_scene_destroy(s);
    }
    printf("star pixels: %ld heads in Argand, %ld without a pixel; %ld pixels lit, %ld further than a cell from a mark\n",
           heads, unlit, lit, astray);
    CHECK(heads > 100 && lit > 100, "the scene has stars");
    CHECK(!unlit && !astray, "star pixels are where Argand has its stars");
}

int main(void)
{
    sky_sweep();
    haze_pixels();
    star_pixels();
    if (failures) fprintf(stderr, "%d failure(s)\n", failures);
    return failures != 0;
}
