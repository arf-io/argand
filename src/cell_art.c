/* Retained cell art and its composition rule. The flatten-and-mix rule
 * flattens the cell beneath to one color, then mixes ink and background
 * over it at the art's opacity. */
#include <argand/cell_art.h>

#include "cell_fit_internal.h"
#include "cell_art_internal.h"
#include "color_internal.h"
#include "component_internal.h"
#include "frame_internal.h"
#include "reading_internal.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandDrawnCell);
ARGAND_DECLARE_ALIGNMENT(ArgandCellArt);

bool argand_art_cell_valid(ArgandDrawnCell cell)
{
    const uint32_t s = cell.scalar;
    return s == 0 || (s >= 32 && s <= 0x10ffffu && !(s >= 0xd800u && s <= 0xdfffu));
}

ArgandResult argand_cell_art_allocate(const ArgandAllocator *allocator, ArgandCellSize size, ArgandCellArt **out)
{
    ArgandAllocator chosen;
    if (!out || !argand_allocator_get(allocator, &chosen) || !size.columns || !size.rows)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((uint64_t)size.columns * size.rows > SIZE_MAX / sizeof(ArgandDrawnCell)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t count = (size_t)size.columns * size.rows;
    ArgandCellArt *art = argand_allocate(&chosen, sizeof *art, ARGAND_ALIGNMENT(ArgandCellArt));
    if (!art) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandDrawnCell *cells = argand_allocate(&chosen, count * sizeof *cells, ARGAND_ALIGNMENT(ArgandDrawnCell));
    if (!cells) {
        argand_release(&chosen, art, sizeof *art, ARGAND_ALIGNMENT(ArgandCellArt));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *art = (ArgandCellArt){chosen, cells, size, count};
    *out = art;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_art_create(const ArgandAllocator *allocator, ArgandCellSize size, ArgandCellArt **out)
{
    ArgandCellArt *art;
    const ArgandResult result = argand_cell_art_allocate(allocator, size, &art);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < art->count; ++i) art->cells[i] = (ArgandDrawnCell){0};
    *out = art;
    return ARGAND_RESULT_OK;
}

void argand_cell_art_destroy(ArgandCellArt *art)
{
    if (!art) return;
    const ArgandAllocator allocator = art->allocator;
    argand_release(&allocator, art->cells, art->count * sizeof *art->cells, ARGAND_ALIGNMENT(ArgandDrawnCell));
    argand_release(&allocator, art, sizeof *art, ARGAND_ALIGNMENT(ArgandCellArt));
}

ArgandCellArtView argand_cell_art_view(const ArgandCellArt *art)
{
    return art ? (ArgandCellArtView){.cells = art->cells, .size = art->size} : (ArgandCellArtView){0};
}

ArgandResult argand_cell_art_set(ArgandCellArt *art, ArgandCellPoint at, ArgandDrawnCell cell)
{
    if (!art || !argand_art_cell_valid(cell)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (at.x < 0 || at.y < 0 || (uint32_t)at.x >= art->size.columns || (uint32_t)at.y >= art->size.rows)
        return ARGAND_RESULT_OUT_OF_RANGE;
    art->cells[(size_t)at.y * art->size.columns + (size_t)at.x] = cell;
    return ARGAND_RESULT_OK;
}

static ArgandRgba rgb24(uint32_t value)
{
    return (ArgandRgba){(uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value, 255};
}

ArgandResult argand_cell_art_from_words(const uint32_t *words, size_t count, ArgandCellSize size,
                                        const ArgandAllocator *allocator, ArgandCellArt **out)
{
    if (!out || !size.columns || !size.rows || (count && !words)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t cells = (uint64_t)size.columns * size.rows;
    if (cells > SIZE_MAX / 3 || count != (size_t)cells * 3) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < count; i += 3)
        if (!argand_art_cell_valid((ArgandDrawnCell){.scalar = words[i], .foreground = {0}, .background = {0}}) ||
            words[i + 1] > 0xffffffu || words[i + 2] > 0xffffffu)
            return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellArt *art;
    const ArgandResult result = argand_cell_art_allocate(allocator, size, &art);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < art->count; ++i)
        art->cells[i] = (ArgandDrawnCell){.scalar = words[3 * i], .foreground = rgb24(words[3 * i + 1]), .background = rgb24(words[3 * i + 2])};
    *out = art;
    return ARGAND_RESULT_OK;
}

static bool view_valid(ArgandCellArtView art)
{
    if (!art.size.columns || !art.size.rows || !art.cells) return false;
    if ((uint64_t)art.size.columns * art.size.rows > SIZE_MAX / sizeof(ArgandDrawnCell)) return false;
    const size_t count = (size_t)art.size.columns * art.size.rows;
    for (size_t i = 0; i < count; ++i)
        if (!argand_art_cell_valid(art.cells[i])) return false;
    return true;
}

static bool options_valid(const ArgandCellArtOptions *options)
{
    return options && argand_unit_interval(options->opacity) &&
           argand_mix_rules_valid(&options->mix) &&
           view_valid(options->art);
}

static ArgandRgba opaque(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

static size_t encode_utf8(uint32_t scalar, char *out)
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) {
        out[0] = (char)(0xc0 | (scalar >> 6)); out[1] = (char)(0x80 | (scalar & 63)); return 2;
    }
    if (scalar < 0x10000) {
        out[0] = (char)(0xe0 | (scalar >> 12)); out[1] = (char)(0x80 | ((scalar >> 6) & 63));
        out[2] = (char)(0x80 | (scalar & 63)); return 3;
    }
    out[0] = (char)(0xf0 | (scalar >> 18)); out[1] = (char)(0x80 | ((scalar >> 12) & 63));
    out[2] = (char)(0x80 | ((scalar >> 6) & 63)); out[3] = (char)(0x80 | (scalar & 63));
    return 4;
}

typedef ArgandResult (*WriteGlyph)(void *target, ArgandCellPoint local, ArgandByteView glyph, ArgandCellStyle style);

static ArgandResult draw(const ArgandSurfaceView *view, ArgandCellPoint at, const ArgandCellArtOptions *options,
                         WriteGlyph write, void *target)
{
    if (!view || !view->frame || !options_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double t = options->opacity;
    if (t <= 0) return ARGAND_RESULT_OK;
    const ArgandCellArtView art = options->art;
    const ArgandCellSize extent = argand_frame_size(view->frame);
    for (uint32_t row = 0; row < art.size.rows; ++row) {
        for (uint32_t column = 0; column < art.size.columns; ++column) {
            const ArgandDrawnCell cell = art.cells[(size_t)row * art.size.columns + column];
            if (!cell.scalar) continue;
            const int64_t lx = (int64_t)at.x + column, ly = (int64_t)at.y + row;
            const int64_t fx = view->bounds.origin.x + lx, fy = view->bounds.origin.y + ly;
            if (lx < INT32_MIN || lx > INT32_MAX || ly < INT32_MIN || ly > INT32_MAX ||
                fx < 0 || fy < 0 || fx >= extent.columns || fy >= extent.rows) continue;
            const ArgandCellPoint local = {(int32_t)lx, (int32_t)ly};
            double coverage;
            if (argand_surface_coverage(view, local, &coverage) != ARGAND_RESULT_OK || coverage <= 0) continue;
            ArgandCellView beneath;
            ArgandResult result = argand_frame_cell(view->frame, (ArgandCellPoint){(int32_t)fx, (int32_t)fy}, &beneath);
            if (result != ARGAND_RESULT_OK) return result;
            ArgandCellStyle style = {.foreground = cell.foreground, .background = cell.background};
            if (beneath.style.background.alpha == 255) {
                ArgandMixRules storage;
                const ArgandRgba base = argand_glyph_flatten(beneath.glyph, beneath.style, argand_styled_rules(view->frame->glyphs, &options->mix, &storage));
                style.foreground = opaque(argand_rgba_mix(base, cell.foreground, t, &options->mix));
                style.background = opaque(argand_rgba_mix(base, cell.background, t, &options->mix));
            } else {
                const uint8_t alpha = (uint8_t)(t * 255.0 + .5);
                style.foreground.alpha = (uint8_t)(cell.foreground.alpha * alpha / 255);
                style.background.alpha = (uint8_t)(cell.background.alpha * alpha / 255);
            }
            char bytes[4];
            ArgandByteView glyph = {bytes, encode_utf8(cell.scalar, bytes)};
            if (argand_frame_validate_glyph(glyph) != ARGAND_RESULT_OK) glyph = (ArgandByteView){"\xef\xbf\xbd", 3};
            result = write(target, local, glyph, style);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

typedef struct SurfaceTarget { const ArgandSurfaceView *view; ArgandOwnerToken owner; } SurfaceTarget;

static ArgandResult write_surface(void *target, ArgandCellPoint local, ArgandByteView glyph, ArgandCellStyle style)
{
    const SurfaceTarget *s = target;
    return argand_surface_glyph(s->view, local, glyph, 1, style, s->owner);
}

static ArgandResult write_paint(void *target, ArgandCellPoint local, ArgandByteView glyph, ArgandCellStyle style)
{
    return argand_paint_glyph(target, local, glyph, 1, style);
}

ArgandResult argand_surface_cell_art(const ArgandSurfaceView *view, ArgandCellPoint at,
                                     const ArgandCellArtOptions *options, ArgandOwnerToken owner)
{
    SurfaceTarget target = {view, owner};
    return draw(view, at, options, write_surface, &target);
}

ArgandResult argand_paint_cell_art(ArgandPaintContext *paint, ArgandCellPoint at, const ArgandCellArtOptions *options)
{
    if (!paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    return draw(paint->surface, at, options, write_paint, paint);
}

/* The stock component owns a copy of its cells. */
typedef struct ArtState {
    ArgandAllocator allocator;
    ArgandCellArtOptions options;
    ArgandDrawnCell *cells;
    size_t count;
} ArtState;
ARGAND_DECLARE_ALIGNMENT(ArtState);

static void dispose_art(void *value)
{
    ArtState *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_release(&allocator, state->cells, state->count * sizeof *state->cells, ARGAND_ALIGNMENT(ArgandDrawnCell));
    argand_release(&allocator, state, sizeof *state, ARGAND_ALIGNMENT(ArtState));
}

static ArgandResult copy_art(const ArgandAllocator *allocator, const ArgandCellArtOptions *options, ArtState **out)
{
    if (!options_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = (size_t)options->art.size.columns * options->art.size.rows;
    ArtState *state = argand_allocate(allocator, sizeof *state, ARGAND_ALIGNMENT(ArtState));
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandDrawnCell *cells = argand_allocate(allocator, count * sizeof *cells, ARGAND_ALIGNMENT(ArgandDrawnCell));
    if (!cells) {
        argand_release(allocator, state, sizeof *state, ARGAND_ALIGNMENT(ArtState));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memcpy(cells, options->art.cells, count * sizeof *cells);
    *state = (ArtState){*allocator, *options, cells, count};
    state->options.art.cells = cells;
    *out = state;
    return ARGAND_RESULT_OK;
}

static uint32_t limit(uint32_t value, ArgandExtentRange range)
{
    if (value < range.min) return range.min;
    return range.bounded && value > range.max ? range.max : value;
}

static ArgandResult measure_art(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                ArgandCellSize *out)
{
    const ArtState *state = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){limit(state->options.art.size.columns, bounds.columns),
                            limit(state->options.art.size.rows, bounds.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_art(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult paint_art(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)assigned;
    const ArtState *state = value;
    return argand_paint_cell_art(paint, (ArgandCellPoint){0, 0}, &state->options);
}

static const ArgandComponentOps art_ops = {.measure = measure_art, .layout = arrange_art, .update = NULL, .paint = paint_art, .event = NULL, .dispose = dispose_art};

ArgandResult argand_cell_art_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   const ArgandCellArtOptions *options, ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (argand_node_null(parent)) {
        if (tree->root != ARGAND_NO_SLOT) return ARGAND_RESULT_INVALID_ARGUMENT;
    } else {
        const ArgandResult result = argand_node_validate(tree, parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    ArtState *state;
    tree->busy = true;
    ArgandResult result = copy_art(&tree->allocator, options, &state);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_tree_mount(tree, parent, &art_ops, state, mount, out);
    if (result != ARGAND_RESULT_OK) dispose_art(state);
    else argand_tree_describes(tree, *out, argand_reading_drawing);
    return result;
}

ArgandResult argand_cell_art_update(ArgandTree *tree, ArgandNodeId node, const ArgandCellArtOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mounted = &tree->nodes[node.slot];
    if (mounted->ops.measure != art_ops.measure) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArtState *state;
    tree->busy = true;
    result = copy_art(&tree->allocator, options, &state);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    ArtState *old = mounted->state;
    mounted->state = state;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    dispose_art(old);
    return ARGAND_RESULT_OK;
}
