/* Sixels, read back by a reader of our own: which pixels are drawn, in which colors, and how near those are. */
#include "sixel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "sixel line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static long left = -1;
static size_t held;
static void *take(void *context, size_t size, size_t alignment)
{
    (void)context;
    (void)alignment;
    if (!left) return NULL;
    if (left > 0) --left;
    held += size;
    return malloc(size);
}
static void give(void *context, void *memory, size_t size, size_t alignment)
{
    (void)context;
    (void)alignment;
    held -= size;
    free(memory);
}
static const ArgandAllocator allocator = {.allocate = take, .release = give};

#include "sixel_reader.inc"

enum { WIDE = 97, HIGH = 53, SAMPLES = 256 };
static ArgandRgba pixels[WIDE * HIGH], shown[WIDE * HIGH];

/* Every how-many-th pixel is a sample. */
static void colors(SixelWriter *w, size_t step, unsigned most)
{
    static ArgandRgba samples[WIDE * HIGH];
    size_t count = 0;
    for (size_t i = 0; i < WIDE * HIGH; i += step) samples[count++] = pixels[i];
    argand_sixel_colors(w, samples, count, most);
}

/* The picture in pieces of so many columns and rows, each an image; returns the most colors that one of them says. */
static unsigned write(SixelWriter *w, uint32_t columns, uint32_t rows, uint32_t at_once)
{
    unsigned most = 0;
    memset(shown, 0, sizeof shown);
    for (uint32_t y = 0; y < HIGH; y += rows)
        for (uint32_t x = 0; x < WIDE; x += columns) {
            const uint32_t width = columns < WIDE - x ? columns : WIDE - x, height = rows < HIGH - y ? rows : HIGH - y;
            ArgandAnsiBuffer out = {.allocator = allocator};
            OK(argand_sixel_begin(w, width, height, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &out));
            static ArgandRgba strip[WIDE * HIGH];
            for (uint32_t j = 0; j < height; ++j) memcpy(strip + j * width, pixels + (y + j) * WIDE + x, width * sizeof *strip);
            for (uint32_t j = 0; j < height; j += at_once) OK(argand_sixel_rows(w, strip + j * width, at_once < height - j ? at_once : height - j, &out));
            CHECK(out.count > 4 && !memcmp(out.data + out.count - 2, "\x1b\\", 2));
            const SixelImage image = sixel_read(out.data + 2, out.count - 4, shown + y * WIDE + x, WIDE, width, height);
            CHECK(!image.wrong);
            CHECK(image.width == width && image.height == height);
            if (image.colors > most) most = image.colors;
            argand_ansi_buffer_release(&out);
        }
    return most;
}

/* The largest difference in a channel; a clear pixel must be left alone, and every other one drawn. */
static int apart(void)
{
    int most = 0;
    for (size_t i = 0; i < WIDE * HIGH; ++i) {
        CHECK(!shown[i].alpha == !pixels[i].alpha);
        if (!pixels[i].alpha) continue;
        const int parts[3] = {abs(shown[i].red - pixels[i].red), abs(shown[i].green - pixels[i].green), abs(shown[i].blue - pixels[i].blue)};
        for (int k = 0; k < 3; ++k) if (parts[k] > most) most = parts[k];
    }
    return most;
}

int main(void)
{
    SixelWriter *w;
    OK(argand_sixel_open(&allocator, &w));

    /* Few colors: each is there, to the hundredth that can be said, and one line of another that no sample has is too. */
    for (int i = 0; i < WIDE * HIGH; ++i) pixels[i] = (i / WIDE + i % WIDE) % 24 < 12 ? (ArgandRgba){250, 240, 10, 255} : (ArgandRgba){12, 40, 90, 255};
    for (int y = 0; y < HIGH; ++y) pixels[y * WIDE + 41] = (ArgandRgba){255, 0, 0, 255};
    static ArgandRgba two[2];
    two[0] = pixels[0];
    two[1] = pixels[13];
    argand_sixel_colors(w, two, 2, 256);
    CHECK(write(w, WIDE, HIGH, HIGH) == 3 && apart() <= 1);
    CHECK(shown[41].red == 255 && !shown[41].green && !shown[41].blue);

    /* A photograph's worth of colors, with a thin line of one that is nowhere else. */
    uint32_t seed = 3;
    for (int y = 0; y < HIGH; ++y)
        for (int x = 0; x < WIDE; ++x) {
            seed = seed * 1664525u + 1013904223u;
            pixels[y * WIDE + x] = (ArgandRgba){(uint8_t)(20 + x), (uint8_t)(40 + 2 * y + (seed >> 29)), (uint8_t)(150 - x / 2), 255};
        }
    for (int x = 0; x < WIDE; ++x) if (x % 5) pixels[20 * WIDE + x] = (ArgandRgba){255, 20, 20, 255};
    colors(w, 5, 256);
    CHECK(write(w, WIDE, HIGH, 7) <= 255 && apart() <= 18);
    static ArgandRgba whole[WIDE * HIGH];
    memcpy(whole, shown, sizeof whole);
    /* In pieces it is the same picture, pixel for pixel: their edges cannot be seen. */
    static const uint32_t pieces[][3] = {{8, 16, 1}, {WIDE, 6, 6}, {13, 5, 5}, {1, HIGH, 11}, {31, 17, 4}};
    for (size_t i = 0; i < sizeof pieces / sizeof *pieces; ++i) {
        (void)write(w, pieces[i][0], pieces[i][1], pieces[i][2]);
        CHECK(!memcmp(shown, whole, sizeof whole));
    }
    /* And it is again after another picture was written in between. */
    argand_sixel_colors(w, two, 2, 256);
    colors(w, 5, 256);
    (void)write(w, 8, 16, 16);
    CHECK(!memcmp(shown, whole, sizeof whole));

    /* A terminal with few colors gets no more than those. */
    for (unsigned most = 2; most <= 64; most *= 2) {
        colors(w, 5, most);
        CHECK(write(w, WIDE, HIGH, HIGH) <= most);
        (void)apart();
    }
    colors(w, 5, 0);
    CHECK(write(w, WIDE, HIGH, HIGH) <= 2);

    /* What a clear pixel is made of takes no color from the others: two are left, and both are exact. */
    for (int i = 0; i < WIDE * HIGH; ++i) pixels[i] = i % 3 ? (ArgandRgba){(uint8_t)i, (uint8_t)(i / 256), 77, 0} : i % 2 ? (ArgandRgba){51, 102, 153, 255} : (ArgandRgba){255, 204, 0, 255};
    colors(w, 1, 256);
    CHECK(write(w, WIDE, HIGH, HIGH) == 2 && apart() <= 1);

    /* Clear pixels, whole bands of them, a picture with nothing else, and one whose samples are all clear. */
    for (int i = 0; i < WIDE * HIGH; ++i) if (i / WIDE > 7 && i / WIDE < 31) pixels[i] = (ArgandRgba){9, 9, 9, 0};
    colors(w, 5, 256);
    (void)write(w, 40, 32, 9);
    CHECK(apart() <= 18);
    static ArgandRgba clear[4];
    argand_sixel_colors(w, clear, 4, 256);
    (void)write(w, WIDE, HIGH, HIGH);
    (void)apart();
    argand_sixel_colors(w, clear, 4, 5);
    CHECK(write(w, WIDE, HIGH, HIGH) <= 5);
    memset(pixels, 0, sizeof pixels);
    argand_sixel_colors(w, clear, 4, 256);
    CHECK(!write(w, WIDE, HIGH, HIGH) && !apart());
    argand_sixel_colors(w, NULL, 0, 256);
    CHECK(!write(w, 10, 10, 3) && !apart());

    /* What cannot be written. */
    ArgandAnsiBuffer out = {.allocator = allocator};
    CHECK(argand_sixel_begin(w, 0, 4, (ArgandCellPoint){0, 0}, &out) == ARGAND_RESULT_OUT_OF_RANGE && argand_sixel_begin(w, 4, 0, (ArgandCellPoint){0, 0}, &out) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_sixel_begin(w, 4, (1u << 20) + 1, (ArgandCellPoint){0, 0}, &out) == ARGAND_RESULT_OUT_OF_RANGE && !out.count);
    OK(argand_sixel_begin(w, 4, 2, (ArgandCellPoint){0, 0}, &out));
    CHECK(argand_sixel_rows(w, pixels, 3, &out) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_ansi_buffer_release(&out);
    argand_sixel_close(w);
    argand_sixel_close(NULL);
    CHECK(!held);
    for (left = 0; left < 3; ++left) {
        const long allowed = left;
        ArgandResult result = argand_sixel_open(&allocator, &w);
        if (result == ARGAND_RESULT_OK) {
            result = argand_sixel_begin(w, 4, 4, (ArgandCellPoint){0, 0}, &out);
            argand_ansi_buffer_release(&out);
            argand_sixel_close(w);
        }
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && !held);
        left = allowed;
    }
    return 0;
}
