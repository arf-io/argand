/* What a frame of the integer core costs, optimised: the best of several runs
 * for each part at two screens. A measurement, printed; it fails only if the
 * core refuses a call. */
#define _POSIX_C_SOURCE 200809L
#include <argand_integer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RUNS 5

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static uint8_t bits[64 * 8];
static const uint8_t *font(void *user, uint32_t scalar, uint32_t columns)
{
    (void)user; (void)scalar; (void)columns;
    return bits;
}

#define OK(call) do { if ((call) != ARGAND_INT_OK) { fprintf(stderr, "refused: %s\n", #call); exit(1); } } while (0)
/* The time of the fastest of RUNS frames, each a different moment. */
#define BEST(name, call) do { double best = 1e30; for (int run = 0; run < RUNS; run++) { const int64_t t = 7000000 + run * 40000; \
    const double from = now(); OK(call); const double took = now() - from; if (took < best) best = took; } \
    printf("  %-28s %8.3f ms\n", name, best); } while (0)

int main(void)
{
    static const struct { uint32_t width, height, cell_width, cell_height; } screens[] = {{1366, 768, 8, 16}, {2880, 1800, 16, 32}};
    static ArgandIntSky sky, heavy;
    ArgandIntSkyOptions o;
    argand_int_sky_defaults(&o);
    OK(argand_int_sky_init(&sky, &o));
    o.per_cell = 4;
    OK(argand_int_sky_init(&heavy, &o));

    /* A screenful of text, half way through the transition with the most echoes' work. */
    static ArgandIntGlyph glyphs[1000];
    static uint32_t rank[1000];
    for (int i = 0; i < 1000; i++) glyphs[i] = (ArgandIntGlyph){'a' + i % 26, (int16_t)(i % 80), (int16_t)(i / 80), 1};
    ArgandIntText text;
    uint32_t prism;
    int64_t end;
    OK(argand_int_text_find("prism-weave", &prism));
    OK(argand_int_text_init(&text, prism, 1, glyphs, 1000, rank, NULL));
    OK(argand_int_text_end(&text, &end));
    memset(bits, 0x3c, sizeof bits);

    for (size_t s = 0; s < sizeof screens / sizeof *screens; s++) {
        const uint32_t w = screens[s].width, h = screens[s].height;
        const uint32_t columns = w / screens[s].cell_width, rows = h / screens[s].cell_height;
        uint32_t *pixels = calloc((size_t)w * h, sizeof *pixels);
        ArgandIntCell *cells = calloc((size_t)columns * rows, sizeof *cells);
        if (!pixels || !cells) return 1;
        const ArgandIntSurface surface = {pixels, w, h, w, screens[s].cell_width, screens[s].cell_height};
        printf("%ux%u, %ux%u cells, best of %d\n", w, h, columns, rows, RUNS);
        BEST("haze cells", argand_int_haze_cells(&sky, t, columns, rows, 0, rows, cells));
        BEST("stars cells", argand_int_stars_cells(&sky, t, columns, rows, 0, rows, cells));
        BEST("stars cells, four a cell", argand_int_stars_cells(&heavy, t, columns, rows, 0, rows, cells));
        BEST("text cells, 1000 glyphs", argand_int_text_cells(&text, end / 2 + t % 1000, 0, 0, columns, rows, cells));
        BEST("haze pixels, step 8", argand_int_haze_pixels(&sky, t, &surface, 0, h, 8));
        BEST("haze pixels, step 4", argand_int_haze_pixels(&sky, t, &surface, 0, h, 4));
        BEST("haze pixels, step 1", argand_int_haze_pixels(&sky, t, &surface, 0, h, 1));
        BEST("stars pixels", argand_int_stars_pixels(&sky, t, &surface, 0, h));
        BEST("stars pixels, four a cell", argand_int_stars_pixels(&heavy, t, &surface, 0, h));
        BEST("text pixels, 1000 glyphs", argand_int_text_pixels(&text, end / 2 + t % 1000, 0, 0, &surface, font, NULL));
        free(pixels);
        free(cells);
    }
    return 0;
}
