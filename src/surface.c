#include "surface_internal.h"

#include "allocator.h"
#include "cell_blend_internal.h"
#include "color_internal.h"
#include "frame_internal.h"
#include "fp_environment_internal.h"
#include "panel_transform_internal.h"
#include "shade_internal.h"
#include <string.h>
#include "argand_math.h"

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

static int64_t right(ArgandCellRect rect)
{
    return (int64_t)rect.origin.x + rect.size.columns;
}

static int64_t bottom(ArgandCellRect rect)
{
    return (int64_t)rect.origin.y + rect.size.rows;
}

static bool rect_contains(ArgandCellRect rect, int64_t x, int64_t y)
{
    return x >= rect.origin.x && x < right(rect) && y >= rect.origin.y && y < bottom(rect);
}

static ArgandCellRect intersect(ArgandCellRect a, ArgandCellRect b)
{
    const int32_t x = a.origin.x > b.origin.x ? a.origin.x : b.origin.x;
    const int32_t y = a.origin.y > b.origin.y ? a.origin.y : b.origin.y;
    const int64_t end_x = right(a) < right(b) ? right(a) : right(b);
    const int64_t end_y = bottom(a) < bottom(b) ? bottom(a) : bottom(b);
    if (end_x <= x || end_y <= y) return (ArgandCellRect){0};
    return (ArgandCellRect){{x, y}, {(uint32_t)(end_x - x), (uint32_t)(end_y - y)}};
}

static bool translate(ArgandCellPoint origin, ArgandCellPoint local, ArgandCellPoint *out)
{
    const int64_t x = (int64_t)origin.x + local.x, y = (int64_t)origin.y + local.y;
    if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX) return false;
    *out = (ArgandCellPoint){(int32_t)x, (int32_t)y};
    return true;
}

static ArgandCellRect frame_bounds(const ArgandFrame *frame)
{
    return (ArgandCellRect){{0, 0}, argand_frame_size(frame)};
}

static ArgandResult mask_valid(const ArgandSurfaceMask *mask)
{
    if (mask->kind != ARGAND_SHAPE_RECTANGLE && mask->kind != ARGAND_SHAPE_ROUNDED && mask->kind != ARGAND_SHAPE_ELLIPSE &&
        mask->kind != ARGAND_SHAPE_DIAMOND && mask->kind != ARGAND_SHAPE_ALPHA)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (mask->kind == ARGAND_SHAPE_ROUNDED && (!isfinite(mask->radius) || mask->radius < 0.0))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (mask->kind == ARGAND_SHAPE_ALPHA && mask->bounds.size.columns && mask->bounds.size.rows) {
        const size_t columns = mask->bounds.size.columns, rows = mask->bounds.size.rows;
        if (!mask->alpha || mask->stride < columns) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (rows - 1 > (SIZE_MAX - columns) / mask->stride) return ARGAND_RESULT_OUT_OF_RANGE;
        if ((rows - 1) * mask->stride + columns > mask->count) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    }
    return ARGAND_RESULT_OK;
}

static uint8_t mask_alpha(const ArgandSurfaceMask *mask, int64_t x, int64_t y)
{
    const ArgandCellRect bounds = mask->bounds;
    if (!rect_contains(bounds, x, y)) return 0;
    if (mask->kind == ARGAND_SHAPE_RECTANGLE) return 255;
    const size_t col = (size_t)(x - bounds.origin.x), row = (size_t)(y - bounds.origin.y);
    if (mask->kind == ARGAND_SHAPE_ALPHA) return mask->alpha[row * mask->stride + col];

    if (mask->kind == ARGAND_SHAPE_DIAMOND) {
        const uint64_t width = bounds.size.columns, height = bounds.size.rows;
        const uint64_t px = 2 * (uint64_t)col + 1, py = 2 * (uint64_t)row + 1;
        const uint64_t dx = px > width ? px - width : width - px;
        const uint64_t dy = py > height ? py - height : height - py;
        return dx * height <= (height - dy) * width ? 255 : 0;
    }
    const double half_width = bounds.size.columns * 0.5, half_height = bounds.size.rows * 0.5;
    const double dx = fabs((double)col + 0.5 - half_width);
    const double dy = fabs((double)row + 0.5 - half_height);
    if (mask->kind == ARGAND_SHAPE_ROUNDED) {
        const double radius = fmin(mask->radius, fmin(half_width, half_height));
        const double edge_x = fmax(0.0, dx - (half_width - radius));
        const double edge_y = fmax(0.0, dy - (half_height - radius));
        return argand_hypot(edge_x, edge_y) <= radius ? 255 : 0;
    }
    const double u = dx / half_width, v = dy / half_height;
    return u*u + v*v <= 1.0 ? 255 : 0;
}

ArgandResult argand_surface_root(ArgandFrame *frame, ArgandSurfaceView *out)
{
    if (!frame || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellRect bounds = frame_bounds(frame);
    *out = (ArgandSurfaceView){.frame = frame, .bounds = bounds, .clip = bounds};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_child(const ArgandSurfaceView *parent, ArgandCellRect placement,
                                  const ArgandSurfaceMask *mask, ArgandSurfaceView *out)
{
    if (!parent || !parent->frame || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (const ArgandSurfaceView *ancestor = parent; ancestor; ancestor = ancestor->parent) {
        if (ancestor == out) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    ArgandSurfaceView view = {.frame = parent->frame, .parent = parent, .bounds = placement, .tap = parent->tap};
    if (!translate(parent->bounds.origin, placement.origin, &view.bounds.origin))
        return ARGAND_RESULT_OUT_OF_RANGE;
    view.clip = intersect(parent->clip, view.bounds);
    if (mask) {
        const ArgandResult valid = mask_valid(mask);
        if (valid != ARGAND_RESULT_OK) return valid;
        ArgandSurfaceMask translated = *mask;
        if (!translate(view.bounds.origin, mask->bounds.origin, &translated.bounds.origin))
            return ARGAND_RESULT_OUT_OF_RANGE;
        const ArgandResult result = argand_surface_attach_mask(&view, &translated);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = view;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_attach_mask(ArgandSurfaceView *view, const ArgandSurfaceMask *mask)
{
    const ArgandResult result = mask_valid(mask);
    if (result != ARGAND_RESULT_OK) return result;
    view->masked = true;
    view->mask = *mask;
    view->clip = intersect(view->clip, mask->bounds);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_limit(ArgandSurfaceView *view, ArgandCellPoint parent_origin, ArgandCellRect clip)
{
    if (!translate(parent_origin, clip.origin, &clip.origin)) return ARGAND_RESULT_OUT_OF_RANGE;
    view->clip = intersect(view->clip, clip);
    return ARGAND_RESULT_OK;
}

/* Every read and write through a view is cut to this. A component can make a view wider than its node, over the whole
 * frame it paints into. While the node is painted alone only its own cells can be put back, so such a view is cut to
 * them, and the mark has the tree painted instead, where the view is as wide as it was made. */
static ArgandCellRect effective_clip(const ArgandSurfaceView *view)
{
    const ArgandCellRect clip = intersect(view->clip, frame_bounds(view->frame));
    const ArgandPaintWatch *watch = view->frame->watch;
    if (!watch || !watch->alone) return clip;
    const ArgandCellRect own = intersect(clip, watch->clip);
    if (own.size.columns != clip.size.columns || own.size.rows != clip.size.rows) argand_frame_watch_read(view->frame);
    return own;
}

ArgandResult argand_surface_clip(const ArgandSurfaceView *view, ArgandCellRect *out_frame_bounds)
{
    if (!view || !view->frame || !out_frame_bounds) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out_frame_bounds = effective_clip(view);
    return ARGAND_RESULT_OK;
}

typedef struct MaskCoverage {
    double weight;
    bool visible;
} MaskCoverage;

static MaskCoverage coverage(const ArgandSurfaceView *view, ArgandCellRect clip, int64_t x, int64_t y)
{
    if (!rect_contains(clip, x, y)) return (MaskCoverage){0};
    double weight = 1.0;
    for (const ArgandSurfaceView *ancestor = view; ancestor; ancestor = ancestor->parent) {
        if (!ancestor->masked) continue;
        const uint8_t alpha = mask_alpha(&ancestor->mask, x, y);
        if (!alpha) return (MaskCoverage){0};
        weight *= alpha / 255.0;
    }
    return (MaskCoverage){weight, true};
}

bool argand_surface_contains_frame(const ArgandSurfaceView *view, ArgandCellPoint position)
{
    return coverage(view, effective_clip(view), position.x, position.y).visible;
}

ArgandResult argand_surface_coverage(const ArgandSurfaceView *view, ArgandCellPoint local, double *out)
{
    if (!view || !view->frame || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellPoint position;
    if (!translate(view->bounds.origin, local, &position)) return ARGAND_RESULT_OUT_OF_RANGE;
    const MaskCoverage sample = coverage(view, effective_clip(view), position.x, position.y);
    *out = sample.visible && sample.weight == 0.0 ? nextafter(0.0, 1.0) : sample.weight;
    return ARGAND_RESULT_OK;
}

typedef struct PaintSpan {
    const ArgandSurfaceView *view;
    ArgandCellPoint lead;
    uint8_t columns;
    double opacity, remap_opacity, weight;
} PaintSpan;

/* Beyond this many non-full masks 255*(254/255)^n is already below 0.5.
 * The space also covers the binary divisors of both opacity factors. */
enum { ALPHA_MASK_LIMIT = 2048, ALPHA_LIMBS = (8 * ALPHA_MASK_LIMIT + 2400) / 32 };
typedef struct AlphaInteger {
    uint32_t digits[ALPHA_LIMBS];
    size_t length;
} AlphaInteger;

static void alpha_multiply(AlphaInteger *integer, uint32_t scale)
{
    uint64_t carry = 0;
    for (size_t i = 0; i < integer->length; ++i) {
        const uint64_t product = (uint64_t)integer->digits[i] * scale + carry;
        integer->digits[i] = (uint32_t)product;
        carry = product >> 32;
    }
    if (carry) integer->digits[integer->length++] = (uint32_t)carry;
}

static void alpha_shift(AlphaInteger *integer, unsigned bits)
{
    const size_t words = bits / 32;
    memmove(integer->digits + words, integer->digits, integer->length * sizeof(uint32_t));
    memset(integer->digits, 0, words * sizeof(uint32_t));
    integer->length += words;
    alpha_multiply(integer, UINT32_C(1) << (bits % 32));
}

static int alpha_order(const AlphaInteger *a, const AlphaInteger *b)
{
    if (a->length != b->length) return a->length > b->length ? 1 : -1;
    for (size_t i = a->length; i-- > 0;) {
        if (a->digits[i] != b->digits[i]) return a->digits[i] > b->digits[i] ? 1 : -1;
    }
    return 0;
}

static void alpha_opacity(PaintSpan paint, AlphaInteger *out, unsigned *divisor_bits)
{
    int pose_exponent;
    const uint64_t pose = (uint64_t)ldexp(frexp(paint.opacity,&pose_exponent),53);
    if (paint.remap_opacity == 1) {
        *out = (AlphaInteger){{(uint32_t)pose,(uint32_t)(pose >> 32)},2};
        *divisor_bits = (unsigned)(53-pose_exponent);
        return;
    }
    int remap_exponent;
    const uint64_t remap = (uint64_t)ldexp(frexp(paint.remap_opacity,&remap_exponent),53);
    /* Split the two 53-bit factors into limbs. The middle and high sums
     * fit in uint64_t because the upper limbs hold at most 21 bits. */
    const uint64_t a0 = (uint32_t)pose, a1 = pose >> 32;
    const uint64_t b0 = (uint32_t)remap, b1 = remap >> 32;
    const uint64_t low = a0*b0;
    const uint64_t middle = a1*b0+a0*b1+(low >> 32);
    const uint64_t high = a1*b1+(middle >> 32);
    *out = (AlphaInteger){{(uint32_t)low,(uint32_t)middle,(uint32_t)high,(uint32_t)(high >> 32)},4};
    *divisor_bits = (unsigned)(106-pose_exponent-remap_exponent);
}

static int alpha_cell_order(PaintSpan paint, unsigned offset, uint8_t source,
                            uint32_t limit_numerator, uint32_t limit_denominator)
{
    if (!paint.opacity || !paint.remap_opacity || !source) return -1;
    unsigned divisor_bits;
    AlphaInteger numerator;
    alpha_opacity(paint,&numerator,&divisor_bits);
    AlphaInteger denominator = {{limit_numerator}, 1};
    alpha_multiply(&numerator, source * limit_denominator);
    unsigned factors = 0;
    for (const ArgandSurfaceView *view = paint.view; view; view = view->parent) {
        if (!view->masked) continue;
        const uint8_t byte = mask_alpha(&view->mask, (int64_t)paint.lead.x + offset, paint.lead.y);
        if (!byte) return -1;
        if (byte == 255) continue;
        if (++factors > ALPHA_MASK_LIMIT) return -1;
        alpha_multiply(&numerator, byte);
        alpha_multiply(&denominator, 255);
    }
    alpha_shift(&denominator,divisor_bits);
    return alpha_order(&numerator, &denominator);
}

static int compare_source_alpha(PaintSpan paint, uint8_t source,
                                uint32_t limit_numerator, uint32_t limit_denominator)
{
    int order = 1;
    for (unsigned i = 0; i < paint.columns; ++i) {
        const int cell = alpha_cell_order(paint, i, source, limit_numerator, limit_denominator);
        if (cell < 0) return -1;
        if (!cell) order = 0;
    }
    return order;
}

static bool alpha_at_least(PaintSpan paint, uint8_t source, uint8_t destination, unsigned lower)
{
    if (destination > lower) return true;
    /* Solve D + X*(255-D)/255 >= lower + 1/2 for the source alpha X. */
    return compare_source_alpha(paint, source, (2u * (lower - destination) + 1u) * 255u,
                                2u * (255u - destination)) >= 0;
}

/* This guard bounds floating-point error in the approximate byte product.
 * Close results are decided by integer comparison, including exact ties. */
static const double alpha_guard = 1e-9;

static double source_alpha(ArgandRgba source, PaintSpan paint)
{
    return source.alpha * paint.weight * paint.opacity * paint.remap_opacity;
}

static bool contributes(ArgandRgba source, PaintSpan paint)
{
    const double alpha = source_alpha(source, paint);
    return fabs(alpha - 0.5) <= alpha_guard ?
        alpha_at_least(paint, source.alpha, 0, 0) : alpha >= 0.5;
}

static uint8_t round_alpha(double alpha, ArgandRgba source, ArgandRgba destination, PaintSpan paint)
{
    const double lower = floor(alpha);
    if (fabs(alpha - lower - 0.5) <= alpha_guard) {
        return (uint8_t)((unsigned)lower +
            alpha_at_least(paint, source.alpha, destination.alpha, (unsigned)lower));
    }
    return (uint8_t)round(alpha);
}

static bool round_linear_up(uint8_t dest, uint8_t src, unsigned lower,
                            uint8_t dest_alpha, uint8_t src_alpha, PaintSpan paint)
{
    /* Compare the linear weighted byte with lower + 1/2. The sign of the
     * coefficient decides the direction of the exact alpha comparison. */
    const int source_side = 2 * ((int)src - (int)lower) - 1;
    const int dest_side = 2 * ((int)dest - (int)lower) - 1;
    const int coefficient = 255 * source_side - dest_alpha * dest_side;
    const int offset = 255 * dest_alpha * dest_side;
    if (!coefficient) return offset >= 0;
    if (coefficient > 0) {
        return offset >= 0 || compare_source_alpha(paint, src_alpha, (uint32_t)-offset,
                                                    (uint32_t)coefficient) >= 0;
    }
    return offset > 0 && compare_source_alpha(paint, src_alpha, (uint32_t)offset,
                                              (uint32_t)-coefficient) <= 0;
}

static uint8_t blend_channel(uint8_t dest, uint8_t src, uint8_t dest_alpha, uint8_t src_alpha,
                             double weight, PaintSpan paint)
{
    if (src <= 10 && dest <= 10) {
        /* Transfer encoding is linear for this entire byte interval. */
        const double byte = dest + ((double)src - dest) * weight;
        const double lower = floor(byte);
        if (fabs(byte - lower - 0.5) <= alpha_guard) {
            return (uint8_t)((unsigned)lower +
                round_linear_up(dest, src, (unsigned)lower, dest_alpha, src_alpha, paint));
        }
        return (uint8_t)round(byte);
    }
    const double base = argand_srgb_decode_byte(dest);
    const double top = argand_srgb_decode_byte(src);
    return argand_srgb_encode_byte(base + (top - base) * weight);
}

static ArgandRgba source_over(ArgandRgba destination, ArgandRgba source, PaintSpan paint)
{
    const double top = source_alpha(source, paint);
    const double alpha = top + destination.alpha * (1.0 - top / 255.0);
    const uint8_t output_alpha = round_alpha(alpha, source, destination, paint);
    if (!destination.alpha || top == 255.0) {
        source.alpha = output_alpha;
        return source;
    }
    const double weight = top / alpha;
    return (ArgandRgba){
        blend_channel(destination.red, source.red, destination.alpha, source.alpha, weight, paint),
        blend_channel(destination.green, source.green, destination.alpha, source.alpha, weight, paint),
        blend_channel(destination.blue, source.blue, destination.alpha, source.alpha, weight, paint),
        output_alpha
    };
}

static void store_background(FrameCell *cell, ArgandRgba color, ArgandOwnerToken owner)
{
    cell->background = (ArgandCellBackground){.color=color,.owner=owner};
    cell->attached_background = false;
}

static void paint_background(FrameCell *cell, ArgandRgba source, PaintSpan paint, ArgandOwnerToken owner)
{
    store_background(cell,source_over(cell->background.color,source,paint),owner);
}

/* For the node painting now: it writes a background at index, and one that is not opaque takes part of its
 * colour from the background beneath it. */
static void watch_background(const ArgandFrame *frame, size_t index, ArgandRgba source, PaintSpan paint, ArgandOwnerToken owner)
{
    if (!frame->watch) return;
    argand_frame_watch_write(frame, index, owner);
    if (source_alpha(source, paint) != 255.0) frame->watch->marks |= ARGAND_PAINT_ENTANGLED;
}

/* A background laid over a cell lies over the character in it as well: the ink takes as much of the color as the
 * ground does, and beneath an opaque one nothing is left to see. A wide character is covered where both its cells are
 * in the area, with its first. */
static void cover_glyph(ArgandFrame *frame, size_t index, ArgandRgba source, PaintSpan paint, ArgandCellRect area)
{
    FrameCell *lead = &frame->cells[index];
    if (!lead->columns) return;
    if (lead->columns == 2) {
        const MaskCoverage second = coverage(paint.view, area, (int64_t)paint.lead.x + 1, paint.lead.y);
        if (!second.visible) return;
        paint.columns = 2;
        paint.weight = fmin(paint.weight, second.weight);
    }
    if (!contributes(source, paint)) return;
    if (source_alpha(source, paint) == 255.0) { argand_frame_remove_glyph(frame, index, true); return; }
    if (!lead->foreground.alpha) return;
    argand_frame_watch_write(frame, index, lead->glyph_owner);
    /* What was seen through stays so: only its color changes. */
    const uint8_t alpha = lead->foreground.alpha;
    lead->foreground.alpha = 255;
    lead->foreground = source_over(lead->foreground, source, paint);
    lead->foreground.alpha = alpha;
}

/* A dot or two of braille is a mark, as a letter is: a star, not a part of a picture. It leaves no color where another
 * character takes its place, or a star beneath a word would stand behind one letter as a small square. */
static bool is_mark(ArgandByteView glyph)
{
    const uint8_t *b = (const uint8_t *)glyph.data;
    if (glyph.count != 3 || b[0] != 0xe2 || b[1] < 0xa0 || b[1] > 0xa3) return false;
    unsigned dots = (b[1] & 3u) << 6 | (b[2] & 63u);
    for (int kept = 0; kept < 2; ++kept) dots &= dots - 1;
    return !dots;
}

ArgandRgba argand_cell_flattened(ArgandByteView glyph, ArgandRgba ink, ArgandRgba ground)
{
    static const ArgandMixRules shapes = {.flatten = ARGAND_FLATTEN_SHAPES};
    if (!glyph.count || !ink.alpha || is_mark(glyph)) return ground;
    const double share = argand_glyph_ink_by(glyph, &shapes).coverage;
    if (!(share > 0)) return ground;
    const double top = ink.alpha * fmin(share, 1), alpha = top + ground.alpha * (1 - top / 255);
    if (!(alpha >= .5)) return ground;
    const double weight = top / alpha;
    const uint8_t from[3] = {ground.red, ground.green, ground.blue}, to[3] = {ink.red, ink.green, ink.blue};
    uint8_t out[3];
    for (unsigned k = 0; k < 3; ++k) {
        const double base = argand_srgb_decode_byte(from[k]);
        out[k] = ground.alpha ? argand_srgb_encode_byte(base + (argand_srgb_decode_byte(to[k]) - base) * weight) : to[k];
    }
    return (ArgandRgba){out[0], out[1], out[2], (uint8_t)round(alpha)};
}

/* The one color a cell shows: what a character written there stands on when the one before it goes. */
static ArgandRgba cell_color(const ArgandFrame *frame, size_t index)
{
    const FrameCell *lead = &frame->cells[argand_frame_lead(frame, index)];
    return argand_cell_flattened(lead->columns ? argand_frame_glyph_view(lead) : (ArgandByteView){0}, lead->foreground, frame->cells[index].background.color);
}

/* A tap's compositor decides one cell, which then stores its result as is. */
static ArgandResult blend_cell(const ArgandSurfaceView *view, ArgandCellPoint position, bool fill, ArgandByteView glyph,
                               uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner)
{
    const ArgandSurfaceTap *tap = view->tap;
    ArgandFrame *frame = view->frame;
    const size_t index = argand_frame_index(frame, position), lead = argand_frame_lead(frame, index);
    const FrameCell *under = &frame->cells[lead];
    const ArgandByteView beneath = argand_frame_glyph_view(under);
    const bool keep_wide = fill && under->columns == 2;
    ArgandSurfaceBlend cell = {.position = position, .fill = fill, .beneath_glyph = beneath, .beneath = {.foreground = under->foreground, .background = frame->cells[index].background.color},
                               .glyph = fill ? beneath : glyph, .style = fill ? (ArgandCellStyle){.foreground = under->foreground, .background = style.background} : style,
                               .owner = owner};
    if (tap->origin.x == INT32_MIN || tap->origin.y == INT32_MIN ||
        !translate(position, (ArgandCellPoint){-tap->origin.x, -tap->origin.y}, &cell.position))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result = tap->blend(tap->user, &cell);
    if (result != ARGAND_RESULT_OK) return result;
    if (!keep_wide && fill) columns = 1;
    FrameGlyph copy = {0};
    const bool store = !keep_wide && cell.glyph.count;
    if (store) {
        result = argand_frame_validate_glyph(cell.glyph);
        if (result == ARGAND_RESULT_OK) result = argand_frame_copy_glyph(frame, cell.glyph, &copy);
        if (result != ARGAND_RESULT_OK) return result;
    }
    /* The glyph that was here keeps its link and its letters, also where the compositor puts it back; another one
     * leads and looks as the writer says. */
    const bool kept = fill ? cell.glyph.count == beneath.count && beneath.count && !memcmp(cell.glyph.data, beneath.data, beneath.count)
                           : cell.glyph.data == beneath.data;
    const FrameCarry carried = kept ? argand_frame_carried(under) : fill ? (FrameCarry){0} : argand_frame_pen(frame);
    if (!keep_wide) {
        if (store) argand_frame_store_glyph(frame, index, copy, cell.glyph.count, columns, cell.style.foreground,
                                            carried, cell.owner, true);
        else if (under->columns) argand_frame_remove_glyph(frame, index, true);
    }
    if (frame->watch) frame->watch->marks |= ARGAND_PAINT_ENTANGLED;
    for (unsigned offset = 0; offset < (keep_wide ? 1u : columns); ++offset)
        store_background(&frame->cells[index + offset], cell.style.background, cell.owner);
    return ARGAND_RESULT_OK;
}

/* The tap is told of a fill, in its own coordinates, and may change it or drop it. */
static ArgandResult offer_fill(const ArgandSurfaceView *view, ArgandCellRect *area, ArgandRgba *color, ArgandOwnerToken *owner, bool *keep)
{
    const ArgandSurfaceTap *tap = view->tap;
    *keep = true;
    if (!tap || !tap->fill) return ARGAND_RESULT_OK;
    if (tap->origin.x == INT32_MIN || tap->origin.y == INT32_MIN) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSurfaceFill asked = {.bounds = *area, .color = *color, .owner = *owner};
    if (!translate(area->origin, (ArgandCellPoint){-tap->origin.x, -tap->origin.y}, &asked.bounds.origin)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult result = tap->fill(tap->user, &asked, keep);
    if (result != ARGAND_RESULT_OK || !*keep) return result;
    if (!translate(tap->origin, asked.bounds.origin, &area->origin)) return ARGAND_RESULT_OUT_OF_RANGE;
    area->size = asked.bounds.size;
    *color = asked.color;
    *owner = asked.owner;
    return ARGAND_RESULT_OK;
}

/* The same for a glyph. The position is the frame's, before and after. */
static ArgandResult offer_glyph(const ArgandSurfaceView *view, ArgandPlacedGlyph *glyph, bool *keep)
{
    const ArgandSurfaceTap *tap = view->tap;
    *keep = true;
    if (!tap || !tap->glyph) return ARGAND_RESULT_OK;
    if (tap->origin.x == INT32_MIN || tap->origin.y == INT32_MIN) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandPlacedGlyph asked = *glyph;
    if (!translate(glyph->position, (ArgandCellPoint){-tap->origin.x, -tap->origin.y}, &asked.position)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult result = tap->glyph(tap->user, &asked, keep);
    if (result != ARGAND_RESULT_OK || !*keep) return result;
    if ((asked.columns != 1 && asked.columns != 2) || !translate(tap->origin, asked.position, &asked.position)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *glyph = asked;
    return ARGAND_RESULT_OK;
}

static ArgandResult fill(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba background, ArgandOwnerToken owner, bool cover)
{
    if (!view || !view->frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellRect area = local;
    if (!translate(view->bounds.origin, local.origin, &area.origin)) return ARGAND_RESULT_OUT_OF_RANGE;
    bool keep;
    const ArgandResult offered = offer_fill(view, &area, &background, &owner, &keep);
    if (offered != ARGAND_RESULT_OK || !keep) return offered;
    const ArgandCellRect clip = effective_clip(view);
    area = intersect(area, clip);
    if (!background.alpha) return ARGAND_RESULT_OK;
    if (view->tap && view->tap->blend) {
        for (int64_t y = area.origin.y; y < bottom(area); ++y)
            for (int64_t x = area.origin.x; x < right(area); ++x) {
                if (!coverage(view, clip, x, y).visible) continue;
                const ArgandResult result = blend_cell(view, (ArgandCellPoint){(int32_t)x, (int32_t)y}, true,
                                                       (ArgandByteView){0}, 1, (ArgandCellStyle){.foreground = {0}, .background = background}, owner);
                if (result != ARGAND_RESULT_OK) return result;
            }
        return ARGAND_RESULT_OK;
    }
    for (int64_t y = area.origin.y; y < bottom(area); ++y) {
        for (int64_t x = area.origin.x; x < right(area); ++x) {
            const ArgandCellPoint position = {(int32_t)x, (int32_t)y};
            const PaintSpan paint = {view,position,1,1,1,coverage(view,area,x,y).weight};
            if (contributes(background, paint)) {
                const size_t index = argand_frame_index(view->frame, position);
                watch_background(view->frame, index, background, paint, owner);
                paint_background(&view->frame->cells[index], background, paint, owner);
                /* Whoever fills after its own text gives that text a ground. */
                if (cover && view->frame->cells[index].glyph_owner != owner) cover_glyph(view->frame, index, background, paint, area);
            }
        }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_fill(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba background, ArgandOwnerToken owner)
{
    return fill(view, local, background, owner, true);
}

ArgandResult argand_surface_ground(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba background, ArgandOwnerToken owner)
{
    return fill(view, local, background, owner, false);
}

ArgandResult argand_surface_store_ground(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandRgba color, ArgandOwnerToken owner)
{
    ArgandCellRect area = {{0}, {1, 1}};
    if (!translate(view->bounds.origin, local, &area.origin)) return ARGAND_RESULT_OUT_OF_RANGE;
    bool keep;
    ArgandResult result = offer_fill(view, &area, &color, &owner, &keep);
    if (result != ARGAND_RESULT_OK || !keep) return result;
    const ArgandCellRect clip = effective_clip(view);
    area = intersect(area, clip);
    for (int64_t y = area.origin.y; y < bottom(area); ++y)
        for (int64_t x = area.origin.x; x < right(area); ++x) {
            if (!coverage(view, clip, x, y).visible) continue;
            const ArgandCellPoint position = {(int32_t)x, (int32_t)y};
            if (view->tap && view->tap->blend) {
                result = blend_cell(view, position, true, (ArgandByteView){0}, 1, (ArgandCellStyle){.foreground = {0}, .background = color}, owner);
                if (result != ARGAND_RESULT_OK) return result;
                continue;
            }
            const size_t index = argand_frame_index(view->frame, position);
            argand_frame_watch_write(view->frame, index, owner);
            store_background(&view->frame->cells[index], color, owner);
        }
    return ARGAND_RESULT_OK;
}

static MaskCoverage footprint_coverage(const ArgandSurfaceView *view, ArgandCellRect clip,
                                       ArgandCellPoint position, uint8_t columns)
{
    const MaskCoverage first = coverage(view, clip, position.x, position.y);
    if (columns == 1 || !first.visible) return first;
    const MaskCoverage second = coverage(view, clip, (int64_t)position.x + 1, position.y);
    return (MaskCoverage){fmin(first.weight, second.weight), second.visible};
}

static double glyph_coverage(const ArgandSurfaceView *view, ArgandCellRect clip, const ArgandFrame *frame,
                             ArgandCellPoint position, uint8_t columns)
{
    const double weight = footprint_coverage(view, clip, position, columns).weight;
    if (!weight) return 0.0;
    const size_t first = argand_frame_index(frame, position);
    for (unsigned offset = 0; offset < columns; ++offset) {
        const size_t index = first + offset, lead = argand_frame_lead(frame, index);
        const ArgandCellPoint lead_position = {position.x + (int32_t)offset - (int32_t)(index - lead),
                                               position.y};
        if (frame->cells[lead].columns == 2 &&
            !footprint_coverage(view, clip, lead_position, 2).visible)
            return 0.0;
    }
    return weight;
}

ArgandResult argand_surface_store_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph, uint8_t columns,
                                        ArgandRgba ink, ArgandOwnerToken owner)
{
    ArgandFrame *frame = view->frame;
    ArgandPlacedGlyph placed = {.glyph = glyph, .columns = columns, .style = {.foreground = ink, .background = {0}}, .owner = owner};
    if (!translate(view->bounds.origin, local, &placed.position)) return ARGAND_RESULT_OUT_OF_RANGE;
    bool keep;
    ArgandResult result = offer_glyph(view, &placed, &keep);
    if (result != ARGAND_RESULT_OK || !keep) return result;
    if (!glyph_coverage(view, effective_clip(view), frame, placed.position, placed.columns)) return ARGAND_RESULT_OK;
    const size_t index = argand_frame_index(frame, placed.position);
    const bool held = argand_frame_holds_glyph(frame, index, placed.glyph, placed.columns);
    if (!held && (result = argand_frame_validate_glyph(placed.glyph)) != ARGAND_RESULT_OK) return result;
    if (view->tap && view->tap->blend) return blend_cell(view, placed.position, false, placed.glyph, placed.columns, placed.style, placed.owner);
    if (held) {
        argand_frame_watch_write(frame, index, frame->cells[index].glyph_owner);
        frame->cells[index].foreground = placed.style.foreground;
        return ARGAND_RESULT_OK;
    }
    const FrameCarry carried = argand_frame_carried(&frame->cells[argand_frame_lead(frame, index)]);
    FrameGlyph copy;
    if ((result = argand_frame_copy_glyph(frame, placed.glyph, &copy)) != ARGAND_RESULT_OK) return result;
    argand_frame_store_glyph(frame, index, copy, placed.glyph.count, placed.columns, placed.style.foreground, carried, placed.owner, true);
    return ARGAND_RESULT_OK;
}

/* The character a cell loses leaves its color in the ground. */
static void leave_color(ArgandFrame *frame, size_t index, ArgandRgba color)
{
    FrameCell *cell = &frame->cells[index];
    if (!memcmp(&color, &cell->background.color, sizeof color)) return;
    if (frame->watch) frame->watch->marks |= ARGAND_PAINT_ENTANGLED;
    cell->background.color = color;
    cell->attached_background = false;
}

static void make_ground(ArgandFrame *frame, size_t index, uint8_t columns)
{
    ArgandRgba colors[2] = {{0}};
    for (unsigned offset = 0; offset < columns; ++offset) colors[offset] = cell_color(frame, index + offset);
    for (unsigned offset = 0; offset < columns; ++offset) leave_color(frame, index + offset, colors[offset]);
}

/* What ink is mixed over: the ink of the same character, where the cell holds it already. Over any other it stands as it
 * is, and is seen through to the ground. */
static ArgandRgba ink_beneath(const ArgandFrame *frame, size_t index, bool held)
{
    return held ? frame->cells[index].foreground : (ArgandRgba){0};
}

/* Whether a character divides its cell between two colors, as a half block, a sextant or a shade does. Letters and lines
 * lie on their background; the two colors of these stand side by side. */
static bool divides_cell(ArgandByteView glyph)
{
    const uint8_t *b = (const uint8_t *)glyph.data;
    double share;
    if (glyph.count == 3 && b[0] == 0xe2 && (b[1] == 0x96)) return argand_cell_glyph_share(0x2000u | (b[1] & 63u) << 6 | (b[2] & 63u), &share);
    return glyph.count == 4 && b[0] == 0xf0 &&
           argand_cell_glyph_share((b[1] & 63u) << 12 | (b[2] & 63u) << 6 | (b[3] & 63u), &share);
}

static void paint_glyph(ArgandFrame *frame, size_t index, ArgandByteView glyph, FrameGlyph copy,
                        uint8_t columns, ArgandRgba foreground, FrameCarry carried, PaintSpan paint, ArgandOwnerToken owner, ArgandRgba ground)
{
    const bool held = argand_frame_holds_glyph(frame, index, glyph, columns);
    const ArgandRgba backdrop = !held && ground.alpha ? ground : ink_beneath(frame, index, held);
    if (!held) make_ground(frame, index, columns);
    argand_frame_store_glyph(frame, index, copy, glyph.count, columns,
                             source_over(backdrop, foreground, paint), carried, owner, true);
}

ArgandResult argand_surface_write_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph,
                                        uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner, bool isolate_math)
{
    if (!view || !view->frame || (columns != 1 && columns != 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellPoint position;
    if (!translate(view->bounds.origin, local, &position)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result;
    ArgandPlacedGlyph placed = {.position = position, .glyph = glyph, .columns = columns, .style = style, .owner = owner};
    bool keep;
    result = offer_glyph(view, &placed, &keep);
    if (result != ARGAND_RESULT_OK || !keep) return result;
    position = placed.position;
    glyph = placed.glyph;
    columns = placed.columns;
    style = placed.style;
    owner = placed.owner;
    ArgandFrame *frame = view->frame;
    /* A glyph the cell already holds was measured when it was stored. */
    const bool held = position.x >= 0 && position.y >= 0 && (uint32_t)position.x < frame->size.columns &&
                      (uint32_t)position.y < frame->size.rows &&
                      argand_frame_holds_glyph(frame, argand_frame_index(frame, position), glyph, columns);
    if (!held) {
        result = argand_frame_validate_glyph(glyph);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const ArgandCellRect clip = effective_clip(view);
    if (view->tap && view->tap->blend) {
        if (!glyph_coverage(view, clip, frame, position, columns)) return ARGAND_RESULT_OK;
        return blend_cell(view, position, false, glyph, columns, style, owner);
    }
    fenv_t saved;
    if (isolate_math && !argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const PaintSpan foreground = {view, position, columns, 1, 1,
                                  glyph_coverage(view, clip, frame, position, columns)};
    const bool write_ink = contributes(style.foreground, foreground);
    const size_t lead = write_ink ? argand_frame_index(frame, position) : 0;
    ArgandRgba backgrounds[2] = {{0}}, grounds[2] = {{0}};
    if (write_ink && !held)
        for (unsigned offset = 0; offset < columns; ++offset) grounds[offset] = cell_color(frame, lead + offset);
    size_t indices[2] = {0};
    for (unsigned offset = 0; offset < columns; ++offset) {
        const int64_t x = (int64_t)position.x + offset;
        const double weight = coverage(view, clip, x, position.y).weight;
        if (!weight) continue;
        const PaintSpan background = {view,{(int32_t)x,position.y},1,1,1,weight};
        if (contributes(style.background, background)) {
            const size_t index = argand_frame_index(frame, background.lead);
            indices[offset] = index;
            watch_background(frame, index, style.background, background, owner);
            backgrounds[offset] = source_over(write_ink && !held ? grounds[offset] : frame->cells[index].background.color, style.background, background);
        }
    }
    if (!write_ink)
        for (unsigned offset = 0; offset < columns; ++offset) {
            if (!backgrounds[offset].alpha || frame->cells[indices[offset]].glyph_owner == owner) continue;
            const ArgandCellPoint at = {(int32_t)((int64_t)position.x + offset), position.y};
            cover_glyph(frame, indices[offset], style.background, (PaintSpan){view,at,1,1,1,coverage(view, clip, at.x, at.y).weight}, clip);
        }
    /* Both colors of a divided cell lie over what was there: the one it is seen through to is not its other half.
     * A full block has no other half: its ink lies on the background it is given. */
    const ArgandRgba beneath = write_ink && !held && backgrounds[0].alpha && foreground.weight * style.foreground.alpha < 255 && divides_cell(glyph) &&
        memcmp(glyph.data, "\xe2\x96\x88", 3) ?
        grounds[0] : write_ink ? ink_beneath(frame, lead, held) : (ArgandRgba){0};
    const ArgandRgba ink = !write_ink ? (ArgandRgba){0} : source_over(beneath, style.foreground, foreground);
    if (isolate_math && !argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    FrameGlyph copy = {0};
    if (write_ink && !held) {
        result = argand_frame_copy_glyph(frame, glyph, &copy);
        if (result != ARGAND_RESULT_OK) return result;
    }
    for (unsigned offset = 0; write_ink && !held && offset < columns; ++offset) leave_color(frame, lead + offset, grounds[offset]);
    for (unsigned offset = 0; offset < columns; ++offset) {
        if (!backgrounds[offset].alpha) continue;
        store_background(&frame->cells[indices[offset]], backgrounds[offset], owner);
    }
    if (write_ink && held) {
        /* What storing the same glyph again leaves: its cells' backgrounds no longer attached to it. */
        argand_frame_watch_write(frame, lead, frame->cells[lead].glyph_owner);
        argand_frame_watch_write(frame, lead, owner);
        frame->cells[lead].foreground = ink;
        frame->cells[lead].glyph_owner = owner;
        argand_frame_carry(&frame->cells[lead], argand_frame_pen(frame));
        for (unsigned offset = 0; offset < columns; ++offset) frame->cells[lead + offset].attached_background = false;
    } else if (write_ink) {
        argand_frame_store_glyph(frame, lead, copy, glyph.count, columns, ink, argand_frame_pen(frame), owner, true);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_link(const ArgandSurfaceView *view, ArgandByteView address)
{
    return view ? argand_frame_link(view->frame, address) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_surface_letters(const ArgandSurfaceView *view, uint32_t letters)
{
    return view ? argand_frame_letters(view->frame, letters) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_surface_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph,
                                  uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner)
{
    return argand_surface_write_glyph(view, local, glyph, columns, style, owner, false);
}

/* Whether a cell can be a part of a picture, and which cell of the frame it is. Where the view is only partly there, or
 * someone else has a say in what is written, it stays characters. */
static bool takes_picture(const ArgandSurfaceView *view, ArgandCellPoint local, const PicturePart *part, size_t *index)
{
    ArgandCellPoint position;
    if (!part->picture || (view->tap && (view->tap->glyph || view->tap->blend)) || !translate(view->bounds.origin, local, &position) ||
        coverage(view, effective_clip(view), position.x, position.y).weight != 1.0) return false;
    *index = argand_frame_index(view->frame, position);
    return true;
}

ArgandResult argand_surface_picture_cell(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph, ArgandCellStyle style,
                                         ArgandOwnerToken owner, const PicturePart *part)
{
    size_t index = 0;
    const bool whole = takes_picture(view, local, part, &index);
    const ArgandRgba ground = whole && part->seen_through ? cell_color(view->frame, index) : (ArgandRgba){0};
    const ArgandResult result = argand_surface_write_glyph(view, local, glyph, 1, style, owner, false);
    if (result == ARGAND_RESULT_OK && whole && argand_frame_holds_glyph(view->frame, index, glyph, 1))
        argand_frame_mark_picture(view->frame, index, part, ground);
    return result;
}

ArgandResult argand_surface_picture_trace(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandOwnerToken owner, const PicturePart *part)
{
    size_t index;
    if (!takes_picture(view, local, part, &index) || !argand_frame_vacant(view->frame, index)) return ARGAND_RESULT_OK;
    /* The ink of a space is not seen. Without any, a layer would leave the cell out. */
    return argand_surface_picture_cell(view, local, (ArgandByteView){" ", 1}, (ArgandCellStyle){.foreground.alpha = 1}, owner, part);
}

ArgandResult argand_surface_erase_glyph(const ArgandSurfaceView *view, ArgandCellPoint local)
{
    if (!view || !view->frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellPoint position;
    if (!translate(view->bounds.origin, local, &position)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandCellRect clip = effective_clip(view);
    if (!coverage(view, clip, position.x, position.y).visible) return ARGAND_RESULT_OK;
    ArgandFrame *frame = view->frame;
    const size_t index = argand_frame_index(frame, position), lead = argand_frame_lead(frame, index);
    const uint8_t columns = frame->cells[lead].columns;
    position.x -= (int32_t)(index - lead);
    if (columns && footprint_coverage(view, clip, position, columns).visible)
        argand_frame_remove_glyph(frame, lead, true);
    return ARGAND_RESULT_OK;
}

typedef struct SurfaceComposition {
    ArgandFrame *target;
    ArgandFrame stage;
    bool staged;
    bool moved;             /* The layer at hand is turned, scaled or remapped. */
} SurfaceComposition;

static ArgandResult stage_composition(SurfaceComposition *composition)
{
    if (composition->staged) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_frame_stage(composition->target, &composition->stage);
    if (result == ARGAND_RESULT_OK) composition->staged = true;
    return result;
}

static const ArgandFrame *composed_frame(const SurfaceComposition *composition)
{
    return composition->staged ? &composition->stage : composition->target;
}

typedef struct SurfaceOwners {
    ArgandSurfaceOwnerPolicy policy;
    ArgandSurfaceMapOwner map;
    void *context;
    ArgandOwnerToken forced;
} SurfaceOwners;

static bool owners_valid(SurfaceOwners owners)
{
    return owners.forced || (owners.policy >= ARGAND_SURFACE_OWNERS_CLEAR &&
        owners.policy <= ARGAND_SURFACE_OWNERS_MAP &&
        (owners.policy != ARGAND_SURFACE_OWNERS_MAP || owners.map));
}

static ArgandResult map_owner(SurfaceOwners owners, ArgandOwnerToken owner, ArgandOwnerToken *out)
{
    *out = owners.forced;
    if (owners.forced || !owner || owners.policy == ARGAND_SURFACE_OWNERS_CLEAR) return ARGAND_RESULT_OK;
    if (owners.policy == ARGAND_SURFACE_OWNERS_MAP) return owners.map(owners.context,owner,out);
    *out = owner;
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_owner(SurfaceComposition *composition, SurfaceOwners owners,
                                ArgandOwnerToken source_owner, ArgandOwnerToken *out)
{
    const ArgandResult result = map_owner(owners,source_owner,out);
    return result == ARGAND_RESULT_OK ? stage_composition(composition) : result;
}

static ArgandResult stage_background(SurfaceComposition *composition, SurfaceOwners owners, size_t index,
                                     ArgandOwnerToken source_owner, ArgandRgba color)
{
    ArgandOwnerToken owner;
    const ArgandResult result = stage_owner(composition,owners,source_owner,&owner);
    if (result != ARGAND_RESULT_OK) return result;
    store_background(&composition->stage.cells[index],color,owner);
    return ARGAND_RESULT_OK;
}

static ArgandResult mapped_glyph(SurfaceComposition *composition, SurfaceOwners owners, const ArgandFrame *from,
                                 const FrameCell *source, ArgandOwnerToken *owner, FrameCarry *carried, FrameGlyph *copy)
{
    ArgandResult result = stage_owner(composition,owners,source->glyph_owner,owner);
    if (result == ARGAND_RESULT_OK) result = argand_frame_take(&composition->stage,from,argand_frame_carried(source),carried);
    if (result != ARGAND_RESULT_OK) return result;
    return argand_frame_copy_glyph(&composition->stage,argand_frame_glyph_view(source),copy);
}

/* What is seen through a picture's cell that is laid over a cell of the target, before anything of it is laid there: the
 * color it had beneath it where it comes from, over the one here. */
static ArgandRgba picture_ground(const ArgandFrame *frame, size_t index, const FrameCell *source, PaintSpan paint)
{
    if (!source->picture || !source->seen_through) return (ArgandRgba){0};
    return source->ground.alpha == 255 ? source->ground : source_over(cell_color(frame,index),source->ground,paint);
}

/* Whether a cell of a layer is a faint part of a picture that cannot be laid here: over something written, or not whole. */
static bool faint_left_out(const ArgandFrame *from, const FrameCell *source, const ArgandFrame *target, size_t index, bool whole)
{
    return source->picture && source->faint && argand_frame_picture_of(from, source) && !(whole && argand_frame_vacant(target, index));
}

/* `ground`: of a picture that is laid down whole. */
static ArgandResult stage_glyph(SurfaceComposition *composition, SurfaceOwners owners, size_t index,
                                const ArgandFrame *from, const FrameCell *source, ArgandRgba color, const ArgandRgba *ground)
{
    ArgandOwnerToken owner;
    FrameCarry carried;
    FrameGlyph copy = {0};
    const ArgandResult result = mapped_glyph(composition,owners,from,source,&owner,&carried,&copy);
    if (result != ARGAND_RESULT_OK) return result;
    argand_frame_store_glyph(&composition->stage,index,copy,source->bytes,source->columns,color,carried,owner,true);
    return ground ? argand_frame_lay_picture(&composition->stage,index,from,source,*ground) : ARGAND_RESULT_OK;
}

static ArgandResult compose_background(SurfaceComposition *composition, SurfaceOwners owners, size_t index,
                                       ArgandCellBackground source, PaintSpan paint, ArgandCellRect area, bool same)
{
    if (!contributes(source.color,paint)) return ARGAND_RESULT_OK;
    ArgandOwnerToken owner;
    const ArgandResult result = stage_owner(composition,owners,source.owner,&owner);
    if (result != ARGAND_RESULT_OK) return result;
    paint_background(&composition->stage.cells[index],source.color,paint,owner);
    if (!same) cover_glyph(&composition->stage,index,source.color,paint,area);
    return ARGAND_RESULT_OK;
}

static ArgandResult compose_cell(SurfaceComposition *composition, const ArgandSurfaceLayer *layer,
                                 SurfaceOwners owners, const ArgandSurfaceView *view, ArgandCellRect clip,
                                 ArgandCellPoint position)
{
    const PaintSpan background = {view, position, 1, layer->opacity, 1,
                                  coverage(view, clip, position.x, position.y).weight};
    if (!background.weight) return ARGAND_RESULT_OK;
    const ArgandCellPoint from = {
        (int32_t)((int64_t)layer->region.origin.x + position.x - view->bounds.origin.x),
        (int32_t)((int64_t)layer->region.origin.y + position.y - view->bounds.origin.y)
    };
    const FrameCell *source = &layer->source->cells[argand_frame_index(layer->source, from)];
    const size_t index = argand_frame_index(composition->target, position);
    /* The same character in both: where its ink is the layer has ink, and no ground, to lay over it. */
    const bool same = source->foreground.alpha && argand_frame_holds_glyph(composed_frame(composition),index,argand_frame_glyph_view(source),source->columns);
    /* What a divided cell lies over, both its colors alike, before the first of them is laid there. */
    const ArgandRgba ground = !same && source->columns == 1 && source->foreground.alpha && contributes(source->background.color,background) &&
        divides_cell(argand_frame_glyph_view(source)) ? cell_color(composed_frame(composition),index) : (ArgandRgba){0};
    const ArgandRgba through = picture_ground(composed_frame(composition),index,source,background);
    const ArgandResult result = compose_background(composition,owners,index,source->background,background,clip,same);
    if (result != ARGAND_RESULT_OK) return result;
    if (!source->columns || !source->foreground.alpha) return ARGAND_RESULT_OK;
    const ArgandFrame *current = composed_frame(composition);
    const bool whole = layer->opacity == 1 && background.weight == 1;
    if (faint_left_out(layer->source,source,current,index,whole)) return ARGAND_RESULT_OK;
    const PaintSpan foreground = {view, position, source->columns, layer->opacity, 1,
                                  glyph_coverage(view, clip, current, position, source->columns)};
    if (!contributes(source->foreground, foreground)) return ARGAND_RESULT_OK;
    ArgandOwnerToken owner;
    FrameCarry carried;
    FrameGlyph copy = {0};
    const ArgandResult mapped = mapped_glyph(composition,owners,layer->source,source,&owner,&carried,&copy);
    if (mapped != ARGAND_RESULT_OK) return mapped;
    paint_glyph(&composition->stage,index,argand_frame_glyph_view(source),copy,
                source->columns,source->foreground,carried,foreground,owner,ground);
    return whole ? argand_frame_lay_picture(&composition->stage,index,layer->source,source,through) : ARGAND_RESULT_OK;
}

/* What a cell that is laid down with a blend brings: a cell of a layer, or one that the program made. */
typedef struct LaidCell {
    ArgandShadeCell cell;
    ArgandOwnerToken ground, ink;
    const ArgandFrame *from;    /* NULL for a cell that no frame has. */
    const FrameCell *source;
} LaidCell;

/* The owner of what the cell gives: with none of its own a cell that no frame has leaves the one that is there. */
static ArgandResult laid_owner(SurfaceOwners owners, const LaidCell *laid, ArgandOwnerToken from, ArgandOwnerToken held, ArgandOwnerToken *out)
{
    if (laid->from) return map_owner(owners, from, out);
    *out = from ? from : held;
    return ARGAND_RESULT_OK;
}

/* A cell that was mixed, into the copy. `under` is the character that was there, seen from this cell. */
static ArgandResult store_blended(SurfaceComposition *composition, SurfaceOwners owners, size_t index, const LaidCell *laid, bool grounded, bool inked,
                                  const ArgandShadeCell *under, const ArgandShadeCell *made)
{
    ArgandFrame *stage = &composition->stage;
    FrameCell *cell = &stage->cells[index];
    const FrameCell *lead = &stage->cells[argand_frame_lead(stage, index)];
    const ArgandOwnerToken ground_was = cell->background.owner, ink_was = lead->columns ? lead->glyph_owner : ground_was;
    ArgandOwnerToken owner = ground_was;
    ArgandResult result = grounded ? laid_owner(owners, laid, laid->ground, ground_was, &owner) : ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK) return result;
    if (grounded || memcmp(&cell->background.color, &made->style.background, sizeof made->style.background)) store_background(cell, made->style.background, owner);
    if (!inked && (cell->continuation || (!made->glyph.count && !under->glyph.count))) return ARGAND_RESULT_OK;
    if (!made->glyph.count) {
        /* A space that was written stays one. */
        if (cell->continuation || (cell->columns && !(cell->bytes == 1 && *argand_frame_glyph_data(cell) == ' '))) argand_frame_remove_glyph(stage, index, true);
        return ARGAND_RESULT_OK;
    }
    const bool above = inked && argand_shade_same_glyph(made, &laid->cell);
    if (!above && !cell->continuation && argand_shade_same_glyph(made, under)) { cell->foreground = made->style.foreground; return ARGAND_RESULT_OK; }
    FrameCarry carried = lead->columns ? argand_frame_carried(lead) : argand_frame_pen(stage);
    owner = ink_was;
    if (inked) {
        result = laid_owner(owners, laid, laid->ink, ink_was, &owner);
        if (result == ARGAND_RESULT_OK && laid->from) result = argand_frame_take(stage, laid->from, argand_frame_carried(laid->source), &carried);
        else if (above) carried = argand_frame_pen(stage);
    } else if (grounded) result = laid_owner(owners, laid, laid->ground, ink_was, &owner);
    FrameGlyph copy;
    if (result == ARGAND_RESULT_OK) result = argand_frame_copy_glyph(stage, made->glyph, &copy);
    if (result != ARGAND_RESULT_OK) return result;
    if (made->columns == 2) leave_color(stage, index + 1, cell_color(stage, index + 1));
    argand_frame_store_glyph(stage, index, copy, made->glyph.count, made->columns, made->style.foreground, carried, owner, true);
    return ARGAND_RESULT_OK;
}

/* One cell laid over a cell of the target, by the options of a composite (cell_blend.h). */
static ArgandResult blend_over(SurfaceComposition *composition, SurfaceOwners owners, const ArgandSurfaceView *view, ArgandCellRect clip,
                               ArgandCellPoint position, const CellBlend *how, const LaidCell *laid, double opacity, uint64_t sample)
{
    const MaskCoverage mask = coverage(view, clip, position.x, position.y);
    if (!mask.visible) return ARGAND_RESULT_OK;
    const ArgandFrame *current = composed_frame(composition);
    const size_t index = argand_frame_index(current, position), lead = argand_frame_lead(current, index);
    const FrameCell *cell = &current->cells[index];
    ArgandShadeCell above = laid->cell, under = argand_shade_cell_at(current, lead);
    under.style.background = cell->background.color;
    double shares[2] = {mask.weight * opacity, mask.weight * opacity};
    bool inked = above.glyph.count && above.style.foreground.alpha;
    if (inked) {
        shares[1] = opacity * glyph_coverage(view, clip, current, position, above.columns);
        inked = shares[1] > 0;
    }
    if (!inked) above = (ArgandShadeCell){.style = {.background = above.style.background}};
    if (!inked && under.columns == 2 && index == lead) {
        /* A wide character takes of a ground what lies on both its cells. */
        const MaskCoverage second = coverage(view, clip, (int64_t)position.x + 1, position.y);
        if (second.visible) shares[1] = opacity * fmin(mask.weight, second.weight);
        else under.glyph = (ArgandByteView){0};
    }
    CellBlend apiece = *how;
    if (cell->continuation || lead != index || cell->picture) apiece.composite.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
    ArgandShadeCell made;
    ArgandResult result = argand_cell_blend_at(&apiece, &under, &above, shares, sample, position, &made);
    if (result != ARGAND_RESULT_OK) return result;
    const PaintSpan ground = {view, position, 1, opacity, 1, mask.weight};
    const bool grounded = contributes(above.style.background, ground);
    const bool alike = !memcmp(&made.style.background, &cell->background.color, sizeof cell->background.color) &&
        (cell->continuation ? !inked : argand_shade_same_glyph(&made, &under) ? !memcmp(&made.style.foreground, &under.style.foreground, sizeof(ArgandRgba)) : !made.glyph.count && !under.glyph.count);
    if (!grounded && !inked && alike) return ARGAND_RESULT_OK;
    /* The bytes of a long character may be the target's: they outlive the copy that is made of it. */
    result = stage_composition(composition);
    return result == ARGAND_RESULT_OK ? store_blended(composition, owners, index, laid, grounded, inked, &under, &made) : result;
}

static ArgandResult blend_layer_cell(SurfaceComposition *composition, const ArgandSurfaceLayer *layer, SurfaceOwners owners, const ArgandSurfaceView *view,
                                     ArgandCellRect clip, ArgandCellPoint position, const CellBlend *how)
{
    const ArgandCellPoint from = {(int32_t)((int64_t)layer->region.origin.x + position.x - view->bounds.origin.x),
                                  (int32_t)((int64_t)layer->region.origin.y + position.y - view->bounds.origin.y)};
    const size_t index = argand_frame_index(layer->source, from);
    const FrameCell *source = &layer->source->cells[index];
    /* Pixels are not mixed. */
    if (source->picture) return compose_cell(composition, layer, owners, view, clip, position);
    const LaidCell laid = {argand_shade_cell_at(layer->source, index), source->background.owner, source->glyph_owner, layer->source, source};
    const uint64_t sample = (uint64_t)((int64_t)position.y - view->bounds.origin.y) * layer->region.size.columns + (uint64_t)((int64_t)position.x - view->bounds.origin.x);
    return blend_over(composition, owners, view, clip, position, how, &laid, layer->opacity, sample);
}

static bool region_fits(const ArgandFrame *source, ArgandCellRect region)
{
    const ArgandCellSize size = argand_frame_size(source);
    return region.origin.x >= 0 && region.origin.y >= 0 &&
        right(region) <= size.columns && bottom(region) <= size.rows;
}

static ArgandResult compose_layer(SurfaceComposition *composition, const ArgandSurfaceView *parent,
                                  const ArgandSurfaceLayer *layer)
{
    const SurfaceOwners owners = {layer->owners,layer->map_owner,layer->owner_context,0};
    if (!layer->source || !argand_unit_interval(layer->opacity) || !owners_valid(owners) || !argand_cell_composite_valid(layer->composite))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellRect region = layer->region;
    if (!region_fits(layer->source,region)) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_frame_watch_read(layer->source);
    ArgandSurfaceView view;
    const ArgandResult result = argand_surface_child(parent, (ArgandCellRect){layer->position, region.size},
                                                     layer->mask, &view);
    if (result != ARGAND_RESULT_OK || !layer->opacity) return result;
    const ArgandCellRect clip = effective_clip(&view);
    const CellBlend how = argand_cell_blend_ready(layer->composite, parent->frame->glyphs, parent->frame->terminal);
    if (layer->composite) argand_frame_watch_read(parent->frame);
    for (int64_t y = clip.origin.y; y < bottom(clip); ++y) {
        for (int64_t x = clip.origin.x; x < right(clip); ++x) {
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            const ArgandResult status = layer->composite ? blend_layer_cell(composition, layer, owners, &view, clip, at, &how) :
                                                           compose_cell(composition, layer, owners, &view, clip, at);
            if (status != ARGAND_RESULT_OK) return status;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult finish_composition(SurfaceComposition *composition, ArgandResult result)
{
    if (composition->staged) {
        if (result == ARGAND_RESULT_OK) argand_frame_publish(composition->target,&composition->stage);
        else argand_frame_discard(&composition->stage);
    }
    return result;
}

ArgandResult argand_surface_compose(const ArgandSurfaceView *view, const ArgandSurfaceLayer *layers, size_t count)
{
    if (!view || !view->frame || (count && !layers)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(*layers)) return ARGAND_RESULT_OUT_OF_RANGE;
    SurfaceComposition composition = {.target = view->frame};
    for (size_t i = 0; i < count; ++i) {
        const ArgandResult result = compose_layer(&composition, view, &layers[i]);
        if (result != ARGAND_RESULT_OK) return finish_composition(&composition,result);
    }
    return finish_composition(&composition,ARGAND_RESULT_OK);
}

ArgandResult argand_surface_blend_each(const ArgandSurfaceView *view, ArgandCellRect local, SurfaceBlendSource source, void *user,
                                       const ArgandCompositeOptions *options, ArgandOwnerToken owner)
{
    if (!view || !view->frame || !argand_cell_composite_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!local.size.columns || !local.size.rows) return ARGAND_RESULT_OK;
    ArgandSurfaceView area;
    ArgandResult result = argand_surface_child(view, local, NULL, &area);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect clip = effective_clip(&area);
    const CellBlend how = argand_cell_blend_ready(options, view->frame->glyphs, view->frame->terminal);
    SurfaceComposition composition = {.target = view->frame};
    argand_frame_watch_read(view->frame);
    for (int64_t y = clip.origin.y; y < bottom(clip) && result == ARGAND_RESULT_OK; ++y)
        for (int64_t x = clip.origin.x; x < right(clip) && result == ARGAND_RESULT_OK; ++x) {
            const ArgandCellPoint at = {(int32_t)(x - area.bounds.origin.x), (int32_t)(y - area.bounds.origin.y)};
            LaidCell laid = {.ground = owner, .ink = owner};
            result = source(user, at, &laid.cell);
            if (result == ARGAND_RESULT_OK)
                result = blend_over(&composition, (SurfaceOwners){0}, &area, clip, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &how, &laid, 1,
                                    (uint64_t)at.y * local.size.columns + (uint64_t)at.x);
        }
    return finish_composition(&composition, result);
}

typedef struct GivenCells { const ArgandShadeCell *cells; uint32_t columns; } GivenCells;

static ArgandResult given_cell(void *user, ArgandCellPoint at, ArgandShadeCell *out)
{
    const GivenCells *given = user;
    const ArgandShadeCell *cell = &given->cells[(size_t)at.y * given->columns + (size_t)at.x];
    *out = *cell;
    /* The second half of a wide character. */
    if (at.x && cell[-1].glyph.count && cell[-1].columns == 2) out->glyph = (ArgandByteView){0};
    if (!out->glyph.count) return ARGAND_RESULT_OK;
    return out->columns == 1 || out->columns == 2 ? argand_frame_validate_glyph(out->glyph) : ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandResult one_color(void *user, ArgandCellPoint at, ArgandShadeCell *out)
{
    (void)at;
    out->style.background = *(const ArgandRgba *)user;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_blend_cells(const ArgandSurfaceView *view, ArgandCellRect local, const ArgandShadeCell *cells,
                                        const ArgandCompositeOptions *options, ArgandOwnerToken owner)
{
    GivenCells given = {cells, local.size.columns};
    return cells ? argand_surface_blend_each(view, local, given_cell, &given, options, owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_surface_blend_fill(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba color,
                                       const ArgandCompositeOptions *options, ArgandOwnerToken owner)
{
    return argand_surface_blend_each(view, local, one_color, &color, options, owner);
}

typedef struct ProjectedCell {
    const FrameCell *source, *glyph;
    double opacity, mask;
} ProjectedCell;

ARGAND_DECLARE_ALIGNMENT(ProjectedCell);

/* The source cell a destination cell shows, and the glyph it belongs to when the region holds all of it. */
static void sampled_cell(const ArgandPanelLayer *layer, ArgandCellPoint from, double opacity, double weight, ProjectedCell *out)
{
    const ArgandCellRect region = layer->region;
    const FrameCell *source = &layer->source->cells[argand_frame_index(layer->source,from)];
    const FrameCell *glyph = source-source->continuation;
    const int64_t lead = (int64_t)from.x-source->continuation;
    if (!glyph->columns || lead < region.origin.x || lead+glyph->columns > right(region)) glyph = NULL;
    *out = (ProjectedCell){source,glyph,opacity,weight};
}

static ArgandResult project_cell(const ArgandPanelLayer *layer, const ArgandPanelBasis *basis,
                                 const ArgandSurfaceView *view, ArgandCellRect clip, ArgandCellPoint position,
                                 ProjectedCell *out)
{
    *out = (ProjectedCell){0};
    fenv_t saved;
    if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const MaskCoverage mask = coverage(view,clip,position.x,position.y);
    const ArgandPoint destination = {(double)position.x-view->bounds.origin.x+.5,
                                  (double)position.y-view->bounds.origin.y+.5};
    ArgandPoint inverse;
    const ArgandResult inverse_result = mask.visible ?
        argand_panel_inverse_point(basis,destination,&inverse) : ARGAND_RESULT_OK;
    if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (inverse_result != ARGAND_RESULT_OK || !mask.visible) return inverse_result;
    const ArgandCellRect region = layer->region;
    ArgandPanelPixel pixel = {.source=inverse,.opacity=1};
    if (layer->remap) {
        const ArgandPanelSample sample = {.destination=destination,.source=inverse,.viewport_size=view->bounds.size,.region_size=region.size,.elapsed_us=layer->elapsed_us};
        const ArgandResult result = layer->remap(layer->remap_context,&sample,&pixel);
        if (result != ARGAND_RESULT_OK) return result;
    }
    ArgandCellPoint from;
    bool inside;
    const ArgandResult sampled = argand_panel_source_cell(pixel,region,&from,&inside);
    if (sampled != ARGAND_RESULT_OK || !inside) return sampled;
    sampled_cell(layer,from,pixel.opacity,mask.weight,out);
    return ARGAND_RESULT_OK;
}

/* A layer placed as it is: no remap, the identity pose but for its opacity, and no mask on the view or above it.
 * Each destination cell then shows the source cell at the same place in the region, with full weight, so the
 * mapping needs no geometry. */
static bool placed_plainly(const ArgandPanelLayer *layer, const ArgandSurfaceView *view)
{
    const ArgandPanelPose *pose = &layer->pose;
    if (layer->remap || pose->scale.x != 1 || pose->scale.y != 1 || pose->turns != 0 ||
        pose->offset.x != 0 || pose->offset.y != 0 || pose->anchor.x != 0 || pose->anchor.y != 0) return false;
    for (; view; view = view->parent)
        if (view->masked) return false;
    return true;
}

/* project_cell for a layer placed plainly, at a position inside the view's clip. */
static void place_cell(const ArgandPanelLayer *layer, const ArgandSurfaceView *view, ArgandCellPoint position, ProjectedCell *out)
{
    *out = (ProjectedCell){0};
    const ArgandCellRect region = layer->region;
    const int64_t column = (int64_t)position.x-view->bounds.origin.x, row = (int64_t)position.y-view->bounds.origin.y;
    if (column < 0 || row < 0 || column >= region.size.columns || row >= region.size.rows) return;
    sampled_cell(layer,(ArgandCellPoint){(int32_t)(region.origin.x+column),(int32_t)(region.origin.y+row)},1,1,out);
}

/* A projected glyph may overwrite an existing wide glyph only when the
 * remap and view admit each half of the existing glyph. */
static bool replaceable(const ArgandFrame *frame, size_t index, uint8_t width,
                        const ProjectedCell *row, size_t columns, size_t column)
{
    for (size_t i = 0; i < width; ++i) {
        const FrameCell *cell = &frame->cells[index+i];
        const size_t x = column+i;
        if (cell->continuation && (!x || !row[x-1].source)) return false;
        if (cell->columns == 2 && (x+1 >= columns || !row[x+1].source)) return false;
    }
    return true;
}

typedef struct ProjectedColors { ArgandRgba background, foreground; } ProjectedColors;

static ProjectedColors projected_colors(const ArgandFrame *frame, size_t index, PaintSpan paint,
                                        const ProjectedCell *row, size_t columns, size_t column,
                                        bool skip_glyph)
{
    ProjectedColors colors = {0};
    const ProjectedCell cell = row[column];
    const ArgandRgba background = cell.source->background.color;
    if (contributes(background,paint))
        colors.background = source_over(frame->cells[index].background.color,background,paint);
    const FrameCell *ink = cell.glyph;
    if (skip_glyph || !ink || !ink->foreground.alpha) return colors;

    paint.columns = ink->columns;
    if (paint.columns == 2) {
        if (column+1 >= columns || !row[column+1].source) return colors;
        const ProjectedCell next = row[column+1];
        if (cell.source->continuation && next.glyph != ink) return colors;
        paint.remap_opacity = fmin(cell.opacity,next.opacity);
        paint.weight = fmin(cell.mask,next.mask);
    }
    if (contributes(ink->foreground,paint) && replaceable(frame,index,paint.columns,row,columns,column)) {
        const bool held = argand_frame_holds_glyph(frame,index,argand_frame_glyph_view(ink),ink->columns);
        const ArgandRgba beneath = !held && colors.background.alpha && divides_cell(argand_frame_glyph_view(ink)) ?
            cell_color(frame,index) : ink_beneath(frame,index,held);
        colors.foreground = source_over(beneath,ink->foreground,paint);
    }
    return colors;
}

static ArgandResult compose_projected_row(SurfaceComposition *composition, SurfaceOwners owners, const ArgandFrame *from,
                                          const ArgandSurfaceView *view, ArgandCellRect clip, int32_t y,
                                          double opacity, const ProjectedCell *row)
{
    const size_t columns = clip.size.columns;
    bool occupied = false;
    for (size_t i = 0; i < columns; ++i) {
        const bool skip_glyph = occupied;
        occupied = false;
        const ProjectedCell cell = row[i];
        const FrameCell *source = cell.source;
        if (!source) continue;
        const ArgandCellPoint position = {(int32_t)((int64_t)clip.origin.x+(int64_t)i),y};
        const size_t index = argand_frame_index(composition->target,position);
        const PaintSpan paint = {view,position,1,opacity,cell.opacity,cell.mask};
        fenv_t saved;
        if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        const ProjectedColors colors = projected_colors(composed_frame(composition),index,paint,
                                                         row,columns,i,skip_glyph);
        /* Turned, scaled, remapped or let fade, a layer's pictures are characters. */
        const bool whole = !composition->moved && opacity == 1 && cell.glyph && cell.glyph->picture;
        const ArgandRgba through = whole ? picture_ground(composed_frame(composition),index,cell.glyph,paint) : (ArgandRgba){0};
        if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        if (colors.background.alpha) {
            const ArgandResult result = stage_background(composition,owners,index,source->background.owner,
                                                      colors.background);
            if (result != ARGAND_RESULT_OK) return result;
            if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            if (!colors.foreground.alpha || !argand_frame_holds_glyph(&composition->stage,index,argand_frame_glyph_view(cell.glyph),cell.glyph->columns))
                cover_glyph(&composition->stage,index,source->background.color,paint,clip);
            if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        }
        if (colors.foreground.alpha && !faint_left_out(from,cell.glyph,composed_frame(composition),index,whole)) {
            const uint8_t width = cell.glyph->columns;
            const ArgandResult staged = stage_composition(composition);
            if (staged != ARGAND_RESULT_OK) return staged;
            if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            if (!argand_frame_holds_glyph(&composition->stage,index,argand_frame_glyph_view(cell.glyph),width)) make_ground(&composition->stage,index,width);
            if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            const ArgandResult result = stage_glyph(composition,owners,index,from,cell.glyph,colors.foreground,whole ? &through : NULL);
            if (result != ARGAND_RESULT_OK) return result;
            occupied = cell.glyph->columns == 2;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult compose_projected(SurfaceComposition *composition, const ArgandSurfaceView *parent,
                                      const ArgandPanelLayer *layer, ArgandOwnerToken forced_owner)
{
    const SurfaceOwners owners = {layer->owners,layer->map_owner,layer->owner_context,forced_owner};
    if (!layer->source || !owners_valid(owners))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPanelBasis basis;
    ArgandResult result = argand_panel_basis(&layer->pose,&basis);
    if (result != ARGAND_RESULT_OK) return result;
    if (!region_fits(layer->source,layer->region)) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_frame_watch_read(layer->source);
    fenv_t saved;
    if (!argand_panel_begin_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandSurfaceView view;
    result = argand_surface_child(parent,layer->viewport,layer->mask,&view);
    if (!argand_panel_finish_geometry(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect clip = effective_clip(&view);
    if (!clip.size.columns || !clip.size.rows || !layer->region.size.columns || !layer->region.size.rows ||
        !basis.drawable) return ARGAND_RESULT_OK;
    const size_t columns = clip.size.columns;
    if (columns > SIZE_MAX/sizeof(ProjectedCell)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t bytes = columns*sizeof(ProjectedCell);
    const ArgandAllocator *allocator = &composition->target->allocator;
    ProjectedCell *row = argand_allocate(allocator,bytes,ARGAND_ALIGNMENT(ProjectedCell));
    if (!row) return ARGAND_RESULT_ALLOCATION_FAILED;
    const bool plain = placed_plainly(layer,&view);
    composition->moved = !plain;
    for (int64_t y = clip.origin.y; y < bottom(clip) && result == ARGAND_RESULT_OK; ++y) {
        for (size_t i = 0; i < columns && result == ARGAND_RESULT_OK; ++i) {
            const ArgandCellPoint position = {(int32_t)((int64_t)clip.origin.x+(int64_t)i),(int32_t)y};
            if (plain) place_cell(layer,&view,position,&row[i]);
            else result = project_cell(layer,&basis,&view,clip,position,&row[i]);
        }
        if (result == ARGAND_RESULT_OK)
            result = compose_projected_row(composition,owners,layer->source,&view,clip,(int32_t)y,layer->pose.opacity,row);
    }
    argand_release(allocator,row,bytes,ARGAND_ALIGNMENT(ProjectedCell));
    return result;
}

ArgandResult argand_panel_project_owned(const ArgandSurfaceView *view, const ArgandPanelLayer *layers, size_t count,
                                        ArgandOwnerToken owner)
{
    if (!view || !view->frame || (count && !layers)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX/sizeof(*layers)) return ARGAND_RESULT_OUT_OF_RANGE;
    SurfaceComposition composition = {.target=view->frame};
    for (size_t i = 0; i < count; ++i) {
        const ArgandResult result = compose_projected(&composition,view,&layers[i],owner);
        if (result != ARGAND_RESULT_OK) return finish_composition(&composition,result);
    }
    return finish_composition(&composition,ARGAND_RESULT_OK);
}

ArgandResult argand_surface_project_panels(const ArgandSurfaceView *view, const ArgandPanelLayer *layers, size_t count)
{
    return argand_panel_project_owned(view,layers,count,0);
}
