/* The PNG writer: what it writes is read back to the same pixels, however the rows come. With a file name it writes one
 * file there, for another program to read. */
#include "picture_write.h"

#include <argand/picture.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "picture write line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static int left = -1;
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

static uint32_t state = 1;
static uint32_t any(uint32_t below)
{
    state = state * UINT32_C(1664525) + UINT32_C(1013904223);
    return (state >> 8) % below;
}

/* One color, noise, a slope, squares, and mostly clear. */
enum { KINDS = 5 };
static void fill(ArgandRgba *out, uint32_t width, uint32_t height, int kind, bool alpha)
{
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x) {
            const uint8_t square = (x / 5 + y / 3) % 2 ? 240 : 13;
            const ArgandRgba colors[KINDS] = {
                {9, 80, 200, 255}, {(uint8_t)any(256), (uint8_t)any(256), (uint8_t)any(256), (uint8_t)any(256)}, {(uint8_t)x, (uint8_t)y, (uint8_t)(x + y), (uint8_t)(255 - x % 9)},
                {square, square, 7, 255}, {0, 0, 0, (uint8_t)(any(50) ? 0 : 255)}};
            *out = colors[kind];
            if (!alpha) out->alpha = 255;
            ++out;
        }
}

static ArgandResult write_all(const ArgandRgba *pixels, uint32_t width, uint32_t height, bool alpha, uint32_t most, ArgandAnsiBuffer *out)
{
    PngWriter *writer;
    ArgandResult result = argand_png_open(&allocator, width, height, alpha, &writer);
    if (result != ARGAND_RESULT_OK) return result;
    for (uint32_t y = 0; result == ARGAND_RESULT_OK && y < height;) {
        uint32_t rows = most ? 1 + any(most) : height;
        if (rows > height - y) rows = height - y;
        result = argand_png_rows(writer, pixels + (size_t)y * width, rows, out);
        y += rows;
    }
    if (result == ARGAND_RESULT_OK) CHECK(argand_png_rows(writer, pixels, 1, out) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_png_close(writer);
    return result;
}

static void check(uint32_t width, uint32_t height, int kind, bool alpha, uint32_t most)
{
    const size_t count = (size_t)width * height;
    ArgandRgba *pixels = malloc(count * sizeof *pixels);
    CHECK(pixels);
    fill(pixels, width, height, kind, alpha);
    ArgandAnsiBuffer file = {.allocator = allocator};
    CHECK(write_all(pixels, width, height, alpha, most, &file) == ARGAND_RESULT_OK);
    ArgandPicture *picture;
    ArgandPictureReport report;
    CHECK(argand_picture_decode((ArgandByteView){file.data, file.count}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK && !report.reason[0]);
    ArgandImageView view;
    CHECK(argand_picture_pixels(picture, 0, &view) == ARGAND_RESULT_OK && view.size.columns == width && view.size.rows == height);
    for (uint32_t y = 0; y < height; ++y) CHECK(!memcmp(view.pixels + (size_t)y * view.stride, pixels + (size_t)y * width, width * sizeof *pixels));
    /* What repeats is said once; noise costs hardly more than it is. */
    if (kind != 1 && count > 10000) CHECK(file.count < count / 4);
    CHECK(file.count < count * (alpha ? 4 : 3) * 65 / 64 + 600);
    argand_picture_release(picture);
    argand_ansi_buffer_release(&file);
    free(pixels);
    CHECK(!held);
}

int main(int count, char **names)
{
    if (count == 5) {
        static ArgandRgba pixels[300 * 200];
        const bool alpha = names[3][0] == '1';
        state = (uint32_t)atoi(names[4]) + 1;
        const uint32_t width = 1 + any(300), height = 1 + any(200);
        fill(pixels, width, height, atoi(names[2]) % KINDS, alpha);
        ArgandAnsiBuffer file = {.allocator = allocator};
        CHECK(write_all(pixels, width, height, alpha, 9, &file) == ARGAND_RESULT_OK);
        FILE *out = fopen(names[1], "wb");
        CHECK(out && fwrite(file.data, 1, file.count, out) == file.count && !fclose(out));
        printf("%u %u\n", width, height);
        out = fopen(strcat(strcpy(malloc(strlen(names[1]) + 5), names[1]), ".raw"), "wb");
        CHECK(out && fwrite(pixels, sizeof *pixels, (size_t)width * height, out) == (size_t)width * height && !fclose(out));
        return 0;
    }
    const uint32_t sizes[][2] = {{1, 1}, {1, 300}, {300, 1}, {3, 2}, {17, 31}, {130, 97}, {640, 210}, {9000, 5}};
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; ++i)
        for (int kind = 0; kind < KINDS; ++kind)
            for (int alpha = 0; alpha < 2; ++alpha)
                for (uint32_t most = 0; most < 24; most += 16) check(sizes[i][0], sizes[i][1], kind, alpha, most);

    PngWriter *writer;
    CHECK(argand_png_open(&allocator, 0, 1, true, &writer) == ARGAND_RESULT_INVALID_ARGUMENT && argand_png_open(&allocator, 1, 0, true, &writer) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_png_open(&allocator, UINT32_MAX, 1, true, &writer) == ARGAND_RESULT_OUT_OF_RANGE);
    static ArgandRgba noise[200 * 200];
    fill(noise, 200, 200, 1, true);
    int fails = 0;
    for (ArgandResult result = ARGAND_RESULT_ALLOCATION_FAILED; result != ARGAND_RESULT_OK; ++fails) {
        ArgandAnsiBuffer file = {.allocator = allocator};
        left = fails;
        result = write_all(noise, 200, 200, true, 0, &file);
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        left = -1;
        argand_ansi_buffer_release(&file);
        CHECK(!held);
    }
    CHECK(fails > 4);
    return 0;
}
