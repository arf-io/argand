/* A picture as characters: each cell sampled and fitted the way every other sampled thing in the SDK is
 * (cell_fit.h, canvas.h), and kept, because the same picture is drawn again each time anything moves. */
#include "picture_internal.h"
#include "canvas_internal.h"
#include "cell_fit_internal.h"

enum { MOST_POINTS = 32, WHOLE_CELLS = 1 << 18, MOST_CELLS = 1 << 22 };

ARGAND_DECLARE_ALIGNMENT(PictureCell);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(ArgandByteView);
ARGAND_DECLARE_ALIGNMENT(ArgandCellStyle);

/* The points a style looks at in a cell: exactly its parts where it has parts, four by eight where it looks for edges. */
static ArgandCellSize points_of(ArgandGlyphStyle style)
{
    switch (style) {
    case ARGAND_GLYPHS_CELL: return (ArgandCellSize){1, 1};
    case ARGAND_GLYPHS_HALF_BLOCK: return (ArgandCellSize){1, 2};
    case ARGAND_GLYPHS_QUADRANT: return (ArgandCellSize){2, 2};
    case ARGAND_GLYPHS_SEXTANT: return (ArgandCellSize){2, 3};
    default: return argand_glyphs_fine(style) ? (ArgandCellSize){4, 8} : (ArgandCellSize){2, 4};
    }
}

/* A space has ink too: that makes it a character of its own, which takes the place of the one beneath. */
static void finish(PictureCell *out, ArgandByteView glyph, ArgandCellStyle colors)
{
    if (glyph.count == 1) colors.foreground = colors.background;
    *out = (PictureCell){.ink = colors.foreground, .paper = colors.background};
    if (!out->ink.alpha && !out->paper.alpha) return;
    /* One scalar, so it fits; a Release build's compiler has to be told. */
    const size_t bytes = glyph.count < sizeof out->glyph ? glyph.count : sizeof out->glyph;
    for (size_t i = 0; i < bytes; ++i) out->glyph[i] = glyph.data[i];
    out->bytes = (uint8_t)bytes;
}

static ArgandResult fit_cell(ArgandGlyphStyle style, ArgandCellSize points, const ArgandRgba *samples, PictureCell *out)
{
    unsigned clear = 0;
    const unsigned count = points.columns * points.rows;
    while (clear < count && !samples[clear].alpha) ++clear;
    *out = (PictureCell){0};
    if (clear == count) return ARGAND_RESULT_OK;
    if (argand_glyphs_fit_set(style)) {
        ArgandByteView glyph;
        ArgandCellStyle colors;
        const ArgandResult result = argand_cell_fit_glyph(samples, points, argand_glyphs_fit_set(style), &glyph, &colors);
        if (result != ARGAND_RESULT_OK) return result;
        finish(out, glyph, colors);
        return ARGAND_RESULT_OK;
    }
    ArgandCellSamples cell = {0};
    for (unsigned i = 0; i < 8; ++i) cell.pixels[i].color = samples[i / 2 * points.rows / 4 * points.columns + i % 2 * points.columns / 2];
    ArgandSampledCell sampled;
    const ArgandResult result = argand_cell_sample_with(&cell, (ArgandSampleOptions){.mode = style, .average = ARGAND_AVERAGE_LINEAR}, &sampled);
    if (result != ARGAND_RESULT_OK) return result;
    finish(out, (ArgandByteView){sampled.glyph, sampled.glyph_size}, sampled.style);
    return ARGAND_RESULT_OK;
}

/* The most opaque point of a cell. The others become darker by as much as they are clearer, since a glow knows no clear. */
static uint8_t dim(ArgandRgba *first, size_t line)
{
    unsigned most = 0;
    for (unsigned p = 0; p < MOST_POINTS; ++p) {
        const unsigned alpha = first[p / 4 * line + p % 4].alpha;
        if (alpha > most) most = alpha;
    }
    for (unsigned p = 0; most && p < MOST_POINTS; ++p) {
        ArgandRgba *c = &first[p / 4 * line + p % 4];
        c->red = (uint8_t)(c->red * c->alpha / most);
        c->green = (uint8_t)(c->green * c->alpha / most);
        c->blue = (uint8_t)(c->blue * c->alpha / most);
    }
    return (uint8_t)most;
}

/* The dots of a glow are sharpened against what is around them, so it is drawn all at once. */
static ArgandResult glow(const ArgandAllocator *a, ArgandRgba *samples, ArgandCellSize size, PictureCell *out)
{
    const size_t cells = (size_t)size.columns * size.rows, line = (size_t)size.columns * 4;
    for (size_t i = 0; i < cells; ++i) out[i] = (PictureCell){.ink.alpha = dim(samples + i / size.columns * line * 8 + i % size.columns * 4, line)};
    ArgandByteView *glyphs = argand_allocate(a, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
    ArgandCellStyle *styles = argand_allocate(a, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
    ArgandResult result = glyphs && styles ? argand_cells_glow(a, samples, size.columns, size.rows, glyphs, styles) : ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < cells; ++i) {
        const uint8_t alpha = out[i].ink.alpha;
        if (!alpha) continue;
        styles[i].foreground.alpha = styles[i].background.alpha = alpha;
        finish(&out[i], glyphs[i], styles[i]);
    }
    argand_release(a, glyphs, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
    argand_release(a, styles, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
    return result;
}

void argand_picture_fit_free(const ArgandAllocator *allocator, PictureFit *fit)
{
    argand_release(allocator, fit->cells, (size_t)fit->window.size.columns * fit->window.size.rows * sizeof *fit->cells, ARGAND_ALIGNMENT(PictureCell));
    fit->cells = NULL;
}

static bool same_window(ArgandCellRect a, ArgandCellRect b)
{
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.size.columns == b.size.columns && a.size.rows == b.size.rows;
}

ArgandResult argand_picture_fit(ArgandPicture *picture, uint32_t frame, const ArgandPictureLook *look, ArgandCellSize box, ArgandCellSize shape,
                                ArgandGlyphStyle style, ArgandCellRect seen, const PictureFit **out)
{
    /* A box is fitted whole, so that scrolling over it costs nothing; of one far larger than a screen, what is seen. */
    const ArgandCellRect window = (uint64_t)box.columns * box.rows <= WHOLE_CELLS ? (ArgandCellRect){{0, 0}, box} : seen;
    PictureFit *oldest = &picture->fits[0];
    for (unsigned i = 0; i < PICTURE_FITS; ++i) {
        PictureFit *fit = &picture->fits[i];
        if (fit->cells && fit->frame == frame && fit->box.columns == box.columns && fit->box.rows == box.rows && fit->shape.columns == shape.columns &&
            fit->shape.rows == shape.rows && fit->style == style && same_window(fit->window, window) && argand_picture_look_equal(&fit->look, look)) {
            fit->used = ++picture->fit_clock;
            *out = fit;
            return ARGAND_RESULT_OK;
        }
        if (!fit->cells ? oldest->cells != NULL : oldest->cells && fit->used < oldest->used) oldest = fit;
    }
    if (window.size.columns > MOST_CELLS / window.size.rows) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandAllocator *a = &picture->allocator;
    const ArgandCellSize points = points_of(style);
    const unsigned count = points.columns * points.rows;
    const bool whole = style == ARGAND_GLYPHS_GLOW;
    const uint32_t rows = whole ? window.size.rows : 1;
    const size_t line = (size_t)window.size.columns * points.columns, bytes = line * points.rows * rows * sizeof(ArgandRgba);
    ArgandRgba *samples = argand_allocate(a, bytes, ARGAND_ALIGNMENT(ArgandRgba));
    PictureFit next = {.frame = frame, .look = *look, .box = box, .shape = shape, .style = style, .window = window};
    if (samples) next.cells = argand_allocate(a, (size_t)window.size.columns * window.size.rows * sizeof *next.cells, ARGAND_ALIGNMENT(PictureCell));
    ArgandResult result = next.cells ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t row = 0; result == ARGAND_RESULT_OK && row < window.size.rows; row += rows) {
        const ArgandPictureDraw draw = {.frame = frame, .look = *look, .box = box, .cell = shape,
                                        .area = {{window.origin.x * (int32_t)points.columns, (window.origin.y + (int32_t)row) * (int32_t)points.rows},
                                                 {(uint32_t)line, points.rows * rows}}};
        result = argand_picture_sample(picture, &draw, points.columns, points.rows, samples, line);
        if (whole) {
            if (result == ARGAND_RESULT_OK) result = glow(a, samples, window.size, next.cells);
            break;
        }
        for (uint32_t column = 0; result == ARGAND_RESULT_OK && column < window.size.columns; ++column) {
            ArgandRgba cell[MOST_POINTS];
            for (unsigned i = 0; i < count; ++i) cell[i] = samples[i / points.columns * line + (size_t)column * points.columns + i % points.columns];
            result = fit_cell(style, points, cell, &next.cells[(size_t)row * window.size.columns + column]);
        }
    }
    argand_release(a, samples, bytes, ARGAND_ALIGNMENT(ArgandRgba));
    ArgandImageView pixels;
    if (result == ARGAND_RESULT_OK) result = argand_picture_pixels(picture, frame, &pixels);
    const ArgandPictureDraw draw = {.frame = frame, .look = *look, .box = box, .cell = shape};
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < (size_t)window.size.columns * window.size.rows; ++i) {
        const int32_t x = window.origin.x + (int32_t)(i % window.size.columns), y = window.origin.y + (int32_t)(i / window.size.columns);
        next.cells[i].covers = argand_picture_covers(&pixels, &draw, !picture->transparent, x, y);
        next.cells[i].touches = !next.cells[i].bytes && argand_picture_touches(&pixels, &draw, x, y);
    }
    if (result != ARGAND_RESULT_OK) {
        argand_picture_fit_free(a, &next);
        return result;
    }
    argand_picture_fit_free(a, oldest);
    next.used = ++picture->fit_clock;
    *oldest = next;
    *out = oldest;
    return ARGAND_RESULT_OK;
}
