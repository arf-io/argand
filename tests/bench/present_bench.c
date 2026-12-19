/* Present an animated 240x70 frame through the full and differential
 * presenters into a counting sink; print bytes and CPU microseconds per
 * frame. usage: argand_present_bench [frames [indexed-frames]]
 * Indexed full repaints search the palette for every cell, so that mode
 * runs fewer frames by default. */
#include <argand/present.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The host's buffered full repaint (internal to the core library). */
ArgandResult argand_ansi_diff_present_full(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                           bool synchronized);

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); exit(1); } } while (0)
enum { COLUMNS = 240, ROWS = 70, BAND = 2, GLYPH_CHANGES = 300 };

typedef struct Sink { unsigned long long bytes, calls; } Sink;

static ArgandResult count(void *context, ArgandByteView bytes)
{
    Sink *sink = context;
    sink->bytes += bytes.count;
    ++sink->calls;
    return ARGAND_RESULT_OK;
}

static const char *const glyphs[] = {"a", "x", "#", "*", "\xe2\xa0\xbf", "\xe2\xa3\x80", "\xe2\x96\x80",
                                     "\xe2\x96\x88", "\xe2\x94\x80", "o"};
#define GLYPH_COUNT (sizeof(glyphs) / sizeof(glyphs[0]))

/* Random truecolor ink per changed glyph, or a UI-like set of four inks. */
static bool few_inks;
static const ArgandRgba inks[] = {{230, 230, 230, 255}, {120, 200, 255, 255}, {255, 190, 90, 255}, {140, 230, 140, 255}};

typedef struct Scene {
    unsigned char glyph[ROWS][COLUMNS];
    ArgandRgba ink[ROWS][COLUMNS];
    uint64_t seed;
} Scene;

static uint32_t rnd(Scene *s, uint32_t n)
{
    s->seed ^= s->seed << 13; s->seed ^= s->seed >> 7; s->seed ^= s->seed << 17;
    return (uint32_t)(s->seed % n);
}

static ArgandRgba background(uint32_t x, uint32_t y, unsigned t)
{
    const uint32_t band = (t / 2) % ROWS;   /* the band moves down a row every other frame */
    if ((y + ROWS - band) % ROWS < BAND)
        return (ArgandRgba){(uint8_t)(40 + x * 200 / COLUMNS), (uint8_t)(20 + x * 60 / COLUMNS), 120, 255};
    return (ArgandRgba){12, 14, 22, 255};
}

static void paint(ArgandFrame *frame, Scene *s, uint32_t x, uint32_t y, unsigned t)
{
    const char *g = glyphs[s->glyph[y][x]];
    const ArgandCellStyle style = {s->ink[y][x], background(x, y, t)};
    CHECK(argand_frame_set_glyph(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, (ArgandByteView){g, strlen(g)}, 1,
                                 style, 1) == ARGAND_RESULT_OK);
}

/* Advance the scene to frame t: repaint the rows the band left or entered and change some glyphs. */
static void animate(ArgandFrame *frame, Scene *s, unsigned t)
{
    if (t == 0) {
        for (uint32_t y = 0; y < ROWS; ++y)
            for (uint32_t x = 0; x < COLUMNS; ++x) {
                s->glyph[y][x] = (unsigned char)rnd(s, GLYPH_COUNT);
                s->ink[y][x] = (ArgandRgba){200, (uint8_t)(100 + rnd(s, 150)), 90, 255};
                paint(frame, s, x, y, t);
            }
        return;
    }
    const uint32_t band = (t / 2) % ROWS, previous = ((t - 1) / 2) % ROWS;
    if (band != previous) {
        for (uint32_t x = 0; x < COLUMNS; ++x) {
            paint(frame, s, x, previous, t);
            paint(frame, s, x, (band + BAND - 1) % ROWS, t);
        }
    }
    for (unsigned i = 0; i < GLYPH_CHANGES; ++i) {
        const uint32_t x = rnd(s, COLUMNS), y = rnd(s, ROWS);
        s->glyph[y][x] = (unsigned char)rnd(s, GLYPH_COUNT);
        s->ink[y][x] = few_inks ? inks[rnd(s, 4)]
                                : (ArgandRgba){(uint8_t)(150 + rnd(s, 100)), (uint8_t)(100 + rnd(s, 150)), 90, 255};
        paint(frame, s, x, y, t);
    }
}

typedef enum Mode { FULL, FULL_BUFFERED, DIFFERENTIAL } Mode;
static const char *const names[] = {"full argand_ansi_present", "full, one buffered write", "differential",
                                    "differential, 4 inks"};

static void run(ArgandColorMode color, Mode mode, unsigned frames, const ArgandPaletteView *palette)
{
    Sink sink = {0};
    const ArgandAnsiPresenter presenter = {
        .capabilities = {.color = color, .interactive = true, .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                         .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}},
        .matte = {0, 0, 0, 0}, .palette = *palette, .write = count, .write_context = &sink};
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL, (ArgandCellSize){COLUMNS, ROWS}, &frame) == ARGAND_RESULT_OK);
    ArgandAnsiDiff *diff;
    CHECK(argand_ansi_diff_create(NULL, &diff) == ARGAND_RESULT_OK);
    static Scene scene;
    memset(&scene, 0, sizeof scene);
    scene.seed = 0x2545f4914f6cdd1du;
    clock_t spent = 0, first = 0;
    unsigned long long first_bytes = 0;
    for (unsigned t = 0; t <= frames; ++t) {
        animate(frame, &scene, t);
        const unsigned long long bytes_before = sink.bytes;
        const clock_t start = clock();
        ArgandResult result;
        if (mode == FULL) result = argand_ansi_present((void *)&presenter, frame, NULL, 0);
        else if (mode == FULL_BUFFERED) result = argand_ansi_diff_present_full(diff, &presenter, frame, true);
        else result = argand_ansi_diff_present(diff, &presenter, frame, NULL, true);
        const clock_t elapsed = clock() - start;
        CHECK(result == ARGAND_RESULT_OK);
        /* Frame 0 is the initial full paint; report it apart from the animation. */
        if (t == 0) {
            first = elapsed;
            first_bytes = sink.bytes - bytes_before;
            sink.bytes = sink.calls = 0;
        } else {
            spent += elapsed;
        }
    }
    const ArgandAnsiDiffStats stats = argand_ansi_diff_stats(diff);
    const int name = mode == DIFFERENTIAL && few_inks ? 3 : (int)mode;
    printf("  %-26s %4u frames %9.0f bytes/frame %8.1f writes/frame %8.1f us/frame", names[name], frames,
           (double)sink.bytes / frames, (double)sink.calls / frames,
           (double)spent * 1e6 / CLOCKS_PER_SEC / frames);
    if (mode == DIFFERENTIAL)
        printf("  (%.0f cells, %.0f runs changed/frame; first paint %llu bytes in %.0f us)",
               (double)(stats.cells_changed - COLUMNS * ROWS) / frames, (double)stats.runs / frames,
               first_bytes, (double)first * 1e6 / CLOCKS_PER_SEC);
    printf("\n");
    if (mode == DIFFERENTIAL && !few_inks) {
        /* Nothing changed: the diff alone. */
        const unsigned repeats = 2000;
        const unsigned long long before = sink.bytes;
        const clock_t start = clock();
        for (unsigned i = 0; i < repeats; ++i) CHECK(argand_ansi_diff_present(diff, &presenter, frame, NULL, true) == ARGAND_RESULT_OK);
        const clock_t elapsed = clock() - start;
        CHECK(sink.bytes == before);
        printf("  %-26s %4u frames %9d bytes/frame %8d writes/frame %8.1f us/frame\n", "differential, unchanged",
               repeats, 0, 0, (double)elapsed * 1e6 / CLOCKS_PER_SEC / repeats);
    }
    argand_ansi_diff_destroy(diff);
    argand_frame_destroy(frame);
}

int main(int argc, char **argv)
{
    const unsigned frames = argc > 1 ? (unsigned)strtoul(argv[1], NULL, 10) : 600;
    const unsigned indexed_frames = argc > 2 ? (unsigned)strtoul(argv[2], NULL, 10) : 40;
    CHECK(frames > 0 && indexed_frames > 0);
    ArgandRgba colors[ARGAND_XTERM256_COLORS];
    CHECK(argand_xterm256_palette(colors, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
    const ArgandPaletteView palette = {colors, ARGAND_XTERM256_COLORS};
    printf("%dx%d animation: a %d-row gradient band moving a row every other frame, "
           "%d glyph changes per frame; CPU time per present\n", COLUMNS, ROWS, BAND, GLYPH_CHANGES);
    const ArgandColorMode modes[] = {ARGAND_COLOR_TRUECOLOR, ARGAND_COLOR_INDEXED};
    for (int m = 0; m < 2; ++m) {
        printf("%s\n", modes[m] == ARGAND_COLOR_TRUECOLOR ? "truecolor" : "indexed (xterm 256)");
        const unsigned count = modes[m] == ARGAND_COLOR_INDEXED ? indexed_frames : frames;
        for (int mode = FULL; mode <= DIFFERENTIAL; ++mode)
            run(modes[m], (Mode)mode, mode == DIFFERENTIAL ? frames : count, &palette);
        few_inks = true;
        run(modes[m], DIFFERENTIAL, frames, &palette);
        few_inks = false;
    }
    return 0;
}
