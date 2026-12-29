/* A picture in a box of cells: where it sits, and what one output pixel of
 * the box shows of it. */
#include "picture_internal.h"
#include "color_internal.h"

#include <math.h>

enum { LARGEST_SPAN = 1 << 24 };

/* One direction of the picture in the box. Output position p shows source
 * position (p - origin) / scale + low, within low to high. */
typedef struct Axis { double origin, scale, low, high; } Axis;

/* The source pixels one output pixel covers along an axis, and how much of
 * the output pixel lies in the picture. */
typedef struct Span { double from, to, inside; } Span;

static bool share(double value) { return value >= 0.0 && value <= 1.0; }

ArgandResult argand_picture_look_validate(const ArgandPictureLook *look)
{
    if (!look || look->fit < ARGAND_PICTURE_CONTAIN || look->fit > ARGAND_PICTURE_NONE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandPictureCrop c = look->crop;
    const bool good = look->align_x >= -1.0 && look->align_x <= 1.0 && look->align_y >= -1.0 && look->align_y <= 1.0 &&
                      share(look->transparency) && c.x >= 0.0 && c.x < 1.0 && c.y >= 0.0 && c.y < 1.0 && share(c.width) &&
                      share(c.height) && c.x + c.width <= 1.0 + 1e-9 && c.y + c.height <= 1.0 + 1e-9;
    return good ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

bool argand_picture_look_equal(const ArgandPictureLook *a, const ArgandPictureLook *b)
{
    return a->fit == b->fit && a->align_x == b->align_x && a->align_y == b->align_y && a->crop.x == b->crop.x &&
           a->crop.y == b->crop.y && a->crop.width == b->crop.width && a->crop.height == b->crop.height &&
           a->transparency == b->transparency && a->nearest == b->nearest;
}

ArgandCellSize argand_picture_cells(uint32_t width, uint32_t height, ArgandCellSize cell, uint32_t columns)
{
    if (!width || !height) return (ArgandCellSize){1, 1};
    cell = argand_picture_cell(cell);
    ArgandCellSize size = {columns ? columns : ((uint64_t)width + ARGAND_PICTURE_CELL_WIDTH / 2) / ARGAND_PICTURE_CELL_WIDTH, 0};
    if (!size.columns) size.columns = 1;
    const double rows = (columns ? (double)columns * height / width : (double)height / ARGAND_PICTURE_CELL_WIDTH) * cell.columns / cell.rows;
    size.rows = rows >= LARGEST_SPAN ? LARGEST_SPAN : (size_t)(rows + 0.5);
    if (!size.rows) size.rows = 1;
    return size;
}

static void axis_place(Axis *axis, double box, double align)
{
    axis->origin = (box - (axis->high - axis->low) * axis->scale) * (align + 1.0) / 2.0;
}

static void place(uint32_t width, uint32_t height, const ArgandPictureDraw *draw, Axis *x, Axis *y)
{
    const ArgandPictureCrop c = draw->look.crop;
    const double box_width = (double)draw->box.columns * (double)draw->cell.columns, box_height = (double)draw->box.rows * (double)draw->cell.rows;
    x->low = c.x * width;
    y->low = c.y * height;
    x->high = c.width > 0.0 ? fmin(x->low + c.width * width, width) : width;
    y->high = c.height > 0.0 ? fmin(y->low + c.height * height, height) : height;
    x->scale = box_width / (x->high - x->low);
    y->scale = box_height / (y->high - y->low);
    if (draw->look.fit == ARGAND_PICTURE_CONTAIN) x->scale = y->scale = fmin(x->scale, y->scale);
    else if (draw->look.fit == ARGAND_PICTURE_COVER) x->scale = y->scale = fmax(x->scale, y->scale);
    else if (draw->look.fit == ARGAND_PICTURE_NONE) x->scale = y->scale = (double)draw->cell.columns / ARGAND_PICTURE_CELL_WIDTH;
    axis_place(x, box_width, draw->look.align_x);
    axis_place(y, box_height, draw->look.align_y);
}

static Span span_at(const Axis *axis, double position)
{
    const double step = 1.0 / axis->scale, at = axis->low + (position - axis->origin) * step;
    const Span span = {fmax(at, axis->low), fmin(at + step, axis->high), 0.0};
    /* What rounding leaves at an edge is not a sliver of the picture. */
    const double inside = (span.to - span.from) * axis->scale;
    return (Span){span.from, span.to, inside < 1e-6 ? 0.0 : inside > 1.0 - 1e-6 ? 1.0 : inside};
}

/* Whole pixels end at whole pixels, too: no half clear ones along the edge of the picture. */
static Span edge(Span span, const Axis *axis, bool nearest)
{
    if (nearest && axis->scale > 1.0) span.inside = span.inside >= 0.5 ? 1.0 : 0.0;
    return span;
}

/* The source pixels and their weights for a span: what it covers when the
 * picture shrinks; its middle, between two pixels, when it grows. */
typedef struct Taps { size_t first, last; double from, to, blend; } Taps;

static Taps taps(const Axis *axis, Span span, bool nearest)
{
    const size_t lowest = (size_t)axis->low, highest = (size_t)ceil(axis->high) - 1;
    Taps t = {.from = span.from, .to = span.to};
    if (axis->scale <= 1.0) {
        t.first = (size_t)span.from;
        const double end = ceil(span.to);
        t.last = end > span.from ? (size_t)end - 1 : t.first;
    } else {
        const double middle = (span.from + span.to) / 2.0, left = nearest ? middle : fmax(middle - 0.5, 0.0);
        t.first = (size_t)left;
        t.blend = left - floor(left);
        t.last = nearest ? t.first : t.first + 1;
    }
    if (t.first < lowest) t.first = lowest;
    if (t.last > highest) t.last = highest;
    if (t.first > t.last) t.first = t.last;
    return t;
}

static double weight(const Axis *axis, const Taps *t, size_t at)
{
    if (t->first == t->last) return 1.0;
    if (axis->scale <= 1.0) return fmin((double)at + 1.0, t->to) - fmax((double)at, t->from);
    return at == t->first ? 1.0 - t->blend : t->blend;
}

/* The source pixels that show in a cell of the box, or in it without its outermost `rim`, a share of the cell. */
typedef struct Shown { size_t first, last; bool any, all; } Shown;

static Shown shown_in(const Axis *axis, double wide, int32_t cell, double rim, bool nearest)
{
    const double from = axis->low + ((cell + rim) * wide - axis->origin) / axis->scale, to = from + (1.0 - 2.0 * rim) * wide / axis->scale;
    if (from >= axis->high || to <= axis->low) return (Shown){0};
    /* A pixel that grew is mixed with the next one, half a pixel on. */
    const double next = axis->scale > 1.0 && !nearest ? 0.5 : 0.0;
    return (Shown){.first = (size_t)fmax(from - next, axis->low), .last = (size_t)ceil(fmin(to + next, axis->high)) - 1, .any = true,
                   .all = from >= axis->low - 1e-6 && to <= axis->high + 1e-6};
}

bool argand_picture_covers(const ArgandImageView *pixels, const ArgandPictureDraw *draw, bool opaque, int32_t column, int32_t row)
{
    if (draw->look.transparency > 0.0) return false;
    Axis across, down;
    place(pixels->size.columns, pixels->size.rows, draw, &across, &down);
    const Shown x = shown_in(&across, draw->cell.columns, column, 0.0, draw->look.nearest), y = shown_in(&down, draw->cell.rows, row, 0.0, draw->look.nearest);
    if (!x.all || !y.all) return false;
    for (size_t j = y.first; !opaque && j <= y.last; ++j)
        for (size_t i = x.first; i <= x.last; ++i)
            if (pixels->pixels[j * pixels->stride + i].alpha != 255) return false;
    return true;
}

bool argand_picture_touches(const ArgandImageView *pixels, const ArgandPictureDraw *draw, int32_t column, int32_t row)
{
    if (!(draw->look.transparency < 1.0)) return false;
    const double rim = 1.0 / 64.0;          /* what is less than that is not seen */
    Axis across, down;
    place(pixels->size.columns, pixels->size.rows, draw, &across, &down);
    const Shown x = shown_in(&across, draw->cell.columns, column, rim, draw->look.nearest), y = shown_in(&down, draw->cell.rows, row, rim, draw->look.nearest);
    if (!x.any || !y.any) return false;
    for (size_t j = y.first; j <= y.last; ++j)
        for (size_t i = x.first; i <= x.last; ++i)
            if (pixels->pixels[j * pixels->stride + i].alpha) return true;
    return false;
}

ArgandResult argand_picture_draw(ArgandPicture *picture, const ArgandPictureDraw *draw, ArgandRgba *out, size_t stride, size_t count)
{
    if (!picture || !draw || (!out && count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_picture_look_validate(&draw->look);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect area = draw->area;
    if (!draw->box.columns || !draw->box.rows || !draw->cell.columns || !draw->cell.rows || draw->cell.columns > 4096 ||
        draw->cell.rows > 4096 || draw->box.columns > LARGEST_SPAN / draw->cell.columns || draw->box.rows > LARGEST_SPAN / draw->cell.rows ||
        area.size.columns > LARGEST_SPAN || area.size.rows > LARGEST_SPAN) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!area.size.columns || !area.size.rows) return ARGAND_RESULT_OK;
    if (stride < area.size.columns) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (stride > (SIZE_MAX - area.size.columns) / area.size.rows || (area.size.rows - 1) * stride + area.size.columns > count)
        return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    return argand_picture_sample(picture, draw, draw->cell.columns, draw->cell.rows, out, stride);
}

ArgandResult argand_picture_sample(ArgandPicture *picture, const ArgandPictureDraw *draw, double across, double down, ArgandRgba *out, size_t stride)
{
    ArgandImageView view;
    const ArgandResult result = argand_picture_pixels(picture, draw->frame, &view);
    if (result == ARGAND_RESULT_OK) argand_picture_sample_pixels(&view, draw, across, down, out, stride);
    return result;
}

void argand_picture_sample_pixels(const ArgandImageView *pixels, const ArgandPictureDraw *draw, double wide, double high, ArgandRgba *out, size_t stride)
{
    const ArgandCellRect area = draw->area;
    const ArgandImageView view = *pixels;
    Axis across, down;
    place(view.size.columns, view.size.rows, draw, &across, &down);
    across.origin *= wide / draw->cell.columns;
    across.scale *= wide / draw->cell.columns;
    down.origin *= high / draw->cell.rows;
    down.scale *= high / draw->cell.rows;
    double linear[256];
    for (unsigned i = 0; i < 256; ++i) linear[i] = argand_srgb_decode_byte((uint8_t)i);
    const double opacity = 1.0 - draw->look.transparency;
    for (size_t y = 0; y < area.size.rows; ++y) {
        ArgandRgba *line = out + y * stride;
        const Span rows = edge(span_at(&down, (double)area.origin.y + (double)y), &down, draw->look.nearest);
        const Taps ty = rows.inside > 0.0 ? taps(&down, rows, draw->look.nearest) : (Taps){0};
        for (size_t x = 0; x < area.size.columns; ++x) {
            const Span columns = edge(span_at(&across, (double)area.origin.x + (double)x), &across, draw->look.nearest);
            line[x] = (ArgandRgba){0};
            const double inside = rows.inside * columns.inside;
            if (!(inside > 0.0)) continue;
            const Taps tx = taps(&across, columns, draw->look.nearest);
            double red = 0.0, green = 0.0, blue = 0.0, alpha = 0.0, total = 0.0;
            for (size_t sy = ty.first; sy <= ty.last; ++sy) {
                const double wy = weight(&down, &ty, sy);
                const ArgandRgba *source = view.pixels + sy * view.stride;
                for (size_t sx = tx.first; sx <= tx.last; ++sx) {
                    const ArgandRgba p = source[sx];
                    const double w = wy * weight(&across, &tx, sx), a = w * p.alpha;
                    red += a * linear[p.red];
                    green += a * linear[p.green];
                    blue += a * linear[p.blue];
                    alpha += a;
                    total += w;
                }
            }
            if (!(alpha > 0.0) || !(total > 0.0)) continue;
            line[x] = (ArgandRgba){argand_srgb_encode_byte(red / alpha), argand_srgb_encode_byte(green / alpha), argand_srgb_encode_byte(blue / alpha),
                               (uint8_t)(alpha / total * inside * opacity + 0.5)};
        }
    }
}
