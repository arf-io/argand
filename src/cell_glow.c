/* ShadyTerm's glow style, which Pup Hedon suggested: dithered braille, its dots sharpened to stand out, on a dim and
 * blurred copy of the picture. The rules are those of shadyterm (https://github.com/arf-io/shadyterm) by DLV,
 * Apache-2.0, written again in C for pictures of 4 x 8 points a cell: each dot is the mean of the 2 x 2 points behind it. */
#include "cell_fit_internal.h"
#include "color_internal.h"
#include "allocator.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(uint32_t);
ARGAND_DECLARE_ALIGNMENT(double);

enum { DOTS_X = 2, DOTS_Y = 4, DOTS = 8, RADIUS = 4 };
static const double GLOW = .12;          /* How bright the copy beneath is, in linear light. */
static const double SHARPNESS = 2.0;     /* How much a dot's difference from what is around it is made more. */
/* The order in which dots light as a cell grows brighter, and their bits in a braille character. */
static const unsigned char ranks[DOTS] = {0, 4, 6, 2, 1, 5, 7, 3};
static const unsigned char braille_bits[DOTS] = {1, 8, 2, 16, 4, 32, 64, 128};

static uint8_t brightness(const ArgandRgba *c)
{
    const uint8_t m = c->red > c->green ? c->red : c->green;
    return m > c->blue ? m : c->blue;
}

/* Exaggerates the contrast of each dot with the dots up to RADIUS away, without changing its hue. */
static void sharpen(ArgandRgba *dots, uint32_t *totals, size_t width, size_t height)
{
    const size_t stride = width + 1;
    memset(totals, 0, stride * sizeof *totals);
    for (size_t y = 0; y < height; ++y) {
        uint32_t row = 0;
        totals[(y + 1) * stride] = 0;
        for (size_t x = 0; x < width; ++x) {
            row += brightness(&dots[y * width + x]);
            totals[(y + 1) * stride + x + 1] = totals[y * stride + x + 1] + row;
        }
    }
    for (size_t y = 0; y < height; ++y)
        for (size_t x = 0; x < width; ++x) {
            ArgandRgba *dot = &dots[y * width + x];
            const double own = brightness(dot);
            if (own == 0) continue;
            const size_t left = x > RADIUS ? x - RADIUS : 0, right = x + RADIUS + 1 < width ? x + RADIUS + 1 : width;
            const size_t top = y > RADIUS ? y - RADIUS : 0, bottom = y + RADIUS + 1 < height ? y + RADIUS + 1 : height;
            const uint32_t total = totals[bottom * stride + right] + totals[top * stride + left] - totals[bottom * stride + left] - totals[top * stride + right];
            const double average = (double)total / (double)((right - left) * (bottom - top));
            double lit = own + SHARPNESS * (own - average);
            lit = lit < 0 ? 0 : lit > 255 ? 255 : lit;
            const double gain = lit / own;
#define GAIN(c) { const double v = dot->c * gain + .5; dot->c = (uint8_t)(v > 255 ? 255 : v); }
            GAIN(red) GAIN(green) GAIN(blue)
#undef GAIN
        }
}

/* Blurs the cells' colors along one way: step 1 along a row, step columns down a column. */
static void blur(const double (*in)[3], double (*out)[3], uint32_t columns, uint32_t rows, size_t step, const double kernel[3])
{
    const size_t count = (size_t)columns * rows;
    for (size_t i = 0; i < count; ++i) {
        const size_t at = step == 1 ? i % columns : i / columns, length = step == 1 ? columns : rows;
        double total[3] = {0}, weights = 0;
        for (size_t k = 0; k < 3; ++k) {
            if (at + k < 1 || at + k - 1 >= length) continue;          /* Past the edge: nothing. */
            const double *c = in[i + k * step - step];
            for (unsigned n = 0; n < 3; ++n) total[n] += kernel[k] * c[n];
            weights += kernel[k];
        }
        for (unsigned n = 0; n < 3; ++n) out[i][n] = total[n] / weights;
    }
}

ArgandResult argand_cells_glow(const ArgandAllocator *allocator, const ArgandRgba *points, uint32_t columns, uint32_t rows, ArgandByteView *glyphs, ArgandCellStyle *styles)
{
    /* The allocator as the SDK holds one: no functions is the C library's. */
    static const ArgandAllocator stock = {0};
    const ArgandAllocator *heap = allocator ? allocator : &stock;
    if (!points || !glyphs || !styles || !columns || !rows || columns > 16384 || rows > 16384 || !heap->allocate != !heap->release)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t cells = (size_t)columns * rows, width = (size_t)columns * DOTS_X, height = (size_t)rows * DOTS_Y, across = (size_t)columns * 4;
    const size_t dots_bytes = width * height * sizeof(ArgandRgba), totals_bytes = (width + 1) * (height + 1) * sizeof(uint32_t),
                 light_bytes = cells * sizeof(double[3]);
    ArgandRgba *dots = argand_allocate(heap, dots_bytes, ARGAND_ALIGNMENT(ArgandRgba));
    uint32_t *totals = argand_allocate(heap, totals_bytes, ARGAND_ALIGNMENT(uint32_t));
    double (*light)[3] = argand_allocate(heap, light_bytes, ARGAND_ALIGNMENT(double));
    double (*blurred)[3] = argand_allocate(heap, light_bytes, ARGAND_ALIGNMENT(double));
    ArgandResult result = dots && totals && light && blurred ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (result == ARGAND_RESULT_OK) {
        /* Each dot is the mean of the 2 x 2 points behind it; each cell's light, the mean of its dots in linear light. */
        for (size_t y = 0; y < height; ++y)
            for (size_t x = 0; x < width; ++x) {
                const ArgandRgba *a = points + y * 2 * across + x * 2, *b = a + across;
#define MEAN(c) (uint8_t)((a[0].c + a[1].c + b[0].c + b[1].c + 2) / 4)
                dots[y * width + x] = (ArgandRgba){MEAN(red), MEAN(green), MEAN(blue), 255};
#undef MEAN
            }
        for (size_t i = 0; i < cells; ++i) {
            const size_t x0 = i % columns * DOTS_X, y0 = i / columns * DOTS_Y;
            double sum[3] = {0};
            for (size_t d = 0; d < DOTS; ++d) {
                const ArgandRgba *c = &dots[(y0 + d / DOTS_X) * width + x0 + d % DOTS_X];
                sum[0] += argand_srgb_decode_byte(c->red);
                sum[1] += argand_srgb_decode_byte(c->green);
                sum[2] += argand_srgb_decode_byte(c->blue);
            }
            for (unsigned n = 0; n < 3; ++n) light[i][n] = sum[n] / DOTS;
        }
        /* A cell is twice as tall as it is wide: less blur down than across. */
        static const double along[3] = {1, 4, 1}, down[3] = {1, 6, 1};
        blur((const double (*)[3])light, blurred, columns, rows, 1, along);
        blur((const double (*)[3])blurred, light, columns, rows, columns, down);
        sharpen(dots, totals, width, height);
        for (size_t i = 0; i < cells; ++i) {
            const size_t x0 = i % columns * DOTS_X, y0 = i / columns * DOTS_Y;
            const ArgandRgba ground = {argand_srgb_encode_byte(light[i][0] * GLOW), argand_srgb_encode_byte(light[i][1] * GLOW), argand_srgb_encode_byte(light[i][2] * GLOW), 255};
            const ArgandRgba *cell[DOTS];
            unsigned brightest = 0;
            for (unsigned d = 0; d < DOTS; ++d) {
                cell[d] = &dots[(y0 + d / DOTS_X) * width + x0 + d % DOTS_X];
                const uint8_t b = brightness(cell[d]), top = brightness(cell[brightest]);
                if (b > top || (b == top && ranks[d] < ranks[brightest])) brightest = d;
            }
            if (!brightness(cell[brightest])) {
                glyphs[i] = (ArgandByteView){" ", 1};
                styles[i] = (ArgandCellStyle){.foreground = ground, .background = ground};
                continue;
            }
            /* One dot is always lit, so that dark places fade out evenly; the others by ordered dithering. */
            unsigned mask = braille_bits[brightest], lit = 0;
            for (unsigned d = 0; d < DOTS; ++d)
                if (brightness(cell[d]) / 255.0 > (ranks[d] + .5) / DOTS) mask |= braille_bits[d];
            double sum[3] = {0};
            for (unsigned d = 0; d < DOTS; ++d) {
                lit += (mask & braille_bits[d]) != 0;
                sum[0] += argand_srgb_decode_byte(cell[d]->red);
                sum[1] += argand_srgb_decode_byte(cell[d]->green);
                sum[2] += argand_srgb_decode_byte(cell[d]->blue);
            }
            /* The light of all eight dots goes to those that are lit. */
            const ArgandRgba ink = {argand_srgb_encode_byte(sum[0] / lit > 1 ? 1 : sum[0] / lit), argand_srgb_encode_byte(sum[1] / lit > 1 ? 1 : sum[1] / lit),
                                    argand_srgb_encode_byte(sum[2] / lit > 1 ? 1 : sum[2] / lit), 255};
            glyphs[i] = (ArgandByteView){argand_braille_glyphs[mask], 3};
            styles[i] = (ArgandCellStyle){.foreground = ink, .background = ground};
        }
    }
    if (dots) argand_release(heap, dots, dots_bytes, ARGAND_ALIGNMENT(ArgandRgba));
    if (totals) argand_release(heap, totals, totals_bytes, ARGAND_ALIGNMENT(uint32_t));
    if (light) argand_release(heap, light, light_bytes, ARGAND_ALIGNMENT(double));
    if (blurred) argand_release(heap, blurred, light_bytes, ARGAND_ALIGNMENT(double));
    return result;
}

ArgandResult argand_cell_glow(const ArgandRgba samples[32], ArgandByteView *glyph, ArgandCellStyle *style)
{
    if (!glyph || !style) return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_cells_glow(NULL, samples, 1, 1, glyph, style);
}
