#include <argand/cell_layer.h>
#include <argand/shade.h>
#include <argand/text.h>

#include "cell_fit_internal.h"
#include "frame_internal.h"
#include "allocator.h"

#include <math.h>
#include <string.h>

struct ArgandCellLayer {
    ArgandAllocator allocator;
    ArgandCellSize size;
    ArgandDrawnCell *cells;
    ArgandGlyphStyle glyphs;  /* The style of what was read into it, as of a frame. */
};
ARGAND_DECLARE_ALIGNMENT(ArgandCellLayer);
ARGAND_DECLARE_ALIGNMENT(ArgandDrawnCell);

static const ArgandDrawnCell empty_cell = {.scalar=32,.foreground={0,0,0,255},.background={0,0,0,255}};

static bool valid_scalar(uint32_t scalar)
{
    return scalar <= 0x10ffff && (scalar < 0xd800 || scalar > 0xdfff);
}

ArgandResult argand_cell_layer_create(const ArgandAllocator *provided, ArgandCellSize size, ArgandCellLayer **out)
{
    ArgandAllocator allocator;
    if (!out || !argand_allocator_get(provided,&allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (size.columns > INT32_MAX || size.rows > INT32_MAX ||
        (size.rows && size.columns > SIZE_MAX/sizeof(ArgandDrawnCell)/size.rows))
        return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t count = (size_t)size.columns*size.rows;
    ArgandCellLayer *layer = argand_allocate(&allocator,sizeof(*layer),ARGAND_ALIGNMENT(ArgandCellLayer));
    if (!layer) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandDrawnCell *cells = NULL;
    if (count) {
        cells = argand_allocate(&allocator,count*sizeof(*cells),ARGAND_ALIGNMENT(ArgandDrawnCell));
        if (!cells) {
            argand_release(&allocator,layer,sizeof(*layer),ARGAND_ALIGNMENT(ArgandCellLayer));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        for (size_t i = 0; i < count; ++i) cells[i] = empty_cell;
    }
    *layer = (ArgandCellLayer){allocator,size,cells,ARGAND_GLYPHS_AS_DRAWN};
    *out = layer;
    return ARGAND_RESULT_OK;
}

void argand_cell_layer_destroy(ArgandCellLayer *layer)
{
    if (!layer) return;
    const ArgandAllocator allocator = layer->allocator;
    if (layer->cells)
        argand_release(&allocator,layer->cells,(size_t)layer->size.columns*layer->size.rows*sizeof(ArgandDrawnCell),
                       ARGAND_ALIGNMENT(ArgandDrawnCell));
    argand_release(&allocator,layer,sizeof(*layer),ARGAND_ALIGNMENT(ArgandCellLayer));
}

ArgandCellSize argand_cell_layer_size(const ArgandCellLayer *layer)
{
    return layer ? layer->size : (ArgandCellSize){0,0};
}

static ArgandRgba opaque(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

static ArgandDrawnCell normalized(ArgandDrawnCell cell)
{
    cell.foreground = opaque(cell.foreground);
    cell.background = opaque(cell.background);
    return cell;
}

ArgandResult argand_cell_layer_fill(ArgandCellLayer *layer, ArgandDrawnCell cell)
{
    if (!layer || !valid_scalar(cell.scalar)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = (size_t)layer->size.columns*layer->size.rows;
    for (size_t i = 0; i < count; ++i) layer->cells[i] = normalized(cell);
    return ARGAND_RESULT_OK;
}

static ArgandDrawnCell *at(const ArgandCellLayer *layer, int64_t x, int64_t y)
{
    if (x < 0 || y < 0 || x >= layer->size.columns || y >= layer->size.rows) return NULL;
    return &layer->cells[(size_t)y*layer->size.columns+(size_t)x];
}

ArgandResult argand_cell_layer_get(const ArgandCellLayer *layer, ArgandCellPoint point, ArgandDrawnCell *out)
{
    if (!layer || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandDrawnCell *cell = at(layer,point.x,point.y);
    if (!cell) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = *cell;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_layer_set(ArgandCellLayer *layer, ArgandCellPoint point, ArgandDrawnCell value)
{
    if (!layer || !valid_scalar(value.scalar)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandDrawnCell *cell = at(layer,point.x,point.y);
    if (!cell) return ARGAND_RESULT_OUT_OF_RANGE;
    *cell = normalized(value);
    return ARGAND_RESULT_OK;
}

static size_t encode(uint32_t scalar, char out[4])
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) {
        out[0] = (char)(0xc0|(scalar >> 6)); out[1] = (char)(0x80|(scalar & 63));
        return 2;
    }
    if (scalar < 0x10000) {
        out[0] = (char)(0xe0|(scalar >> 12)); out[1] = (char)(0x80|((scalar >> 6) & 63));
        out[2] = (char)(0x80|(scalar & 63));
        return 3;
    }
    out[0] = (char)(0xf0|(scalar >> 18)); out[1] = (char)(0x80|((scalar >> 12) & 63));
    out[2] = (char)(0x80|((scalar >> 6) & 63)); out[3] = (char)(0x80|(scalar & 63));
    return 4;
}

static uint32_t decode(ArgandByteView glyph)
{
    const unsigned char *b = (const unsigned char *)glyph.data;
    if (!glyph.count) return 32;
    if (b[0] < 0x80) return b[0];
    if (glyph.count >= 2 && (b[0] & 0xe0) == 0xc0) return ((b[0] & 31u) << 6)|(b[1] & 63u);
    if (glyph.count >= 3 && (b[0] & 0xf0) == 0xe0)
        return ((b[0] & 15u) << 12)|((b[1] & 63u) << 6)|(b[2] & 63u);
    if (glyph.count >= 4)
        return ((b[0] & 7u) << 18)|((b[1] & 63u) << 12)|((b[2] & 63u) << 6)|(b[3] & 63u);
    return 0xfffd;
}

/* The layer's stock rules. */
static ArgandMixRules stocked(const ArgandCellLayer *layer, ArgandMixRules rules)
{
    if (rules.rounding == ARGAND_MIX_ROUND_STOCK) rules.rounding = ARGAND_MIX_ROUND_WEIGHTED;
    if (rules.flatten == ARGAND_FLATTEN_STOCK) rules.flatten = ARGAND_FLATTEN_HALF_BLOCKS;
    ArgandMixRules storage;
    return *argand_styled_rules(layer->glyphs,&rules,&storage);
}

static ArgandRgba mix(ArgandRgba a, ArgandRgba b, double t, const ArgandMixRules *rules)
{
    return opaque(argand_rgba_mix(a,b,t,rules));
}

static ArgandRgba flatten_cell(const ArgandDrawnCell *cell, const ArgandMixRules *rules)
{
    char bytes[4];
    return argand_glyph_flatten((ArgandByteView){bytes,encode(cell->scalar,bytes)},
                                (ArgandCellStyle){.foreground=cell->foreground,.background=cell->background},rules);
}

void argand_cell_layer_follow(ArgandCellLayer *layer, ArgandGlyphStyle style) { layer->glyphs = style; }

ArgandDrawnCell argand_cell_layer_sampled(const ArgandSampledCell *cell)
{
    return (ArgandDrawnCell){.scalar=decode((ArgandByteView){cell->glyph,cell->glyph_size}),.foreground=cell->style.foreground,.background=cell->style.background};
}

ArgandResult argand_cell_layer_read_frame(ArgandCellLayer *layer, const ArgandFrame *frame)
{
    if (!layer || !frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize size = argand_frame_size(frame);
    if (size.columns != layer->size.columns || size.rows != layer->size.rows) return ARGAND_RESULT_INVALID_ARGUMENT;
    layer->glyphs = frame->glyphs;
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView view;
            const ArgandResult status = argand_frame_cell(frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},&view);
            if (status != ARGAND_RESULT_OK) return status;
            const bool lead = view.lead.x == (int32_t)x && view.lead.y == (int32_t)y;
            layer->cells[(size_t)y*size.columns+x] = normalized((ArgandDrawnCell){
                .scalar=lead ? decode(view.glyph) : 32,.foreground=view.style.foreground,.background=view.style.background});
        }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_layer_write_frame(const ArgandCellLayer *layer, ArgandFrame *frame)
{
    if (!layer || !frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize size = argand_frame_size(frame);
    if (size.columns != layer->size.columns || size.rows != layer->size.rows) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandDrawnCell *cell = &layer->cells[(size_t)y*size.columns+x];
            char bytes[4];
            const ArgandByteView glyph = {bytes,encode(cell->scalar,bytes)};
            const ArgandResult status = argand_frame_set_glyph(frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},glyph,1,
                                                               (ArgandCellStyle){.foreground=cell->foreground,.background=cell->background},0);
            if (status != ARGAND_RESULT_OK) return status;
        }
    return ARGAND_RESULT_OK;
}

static bool valid_unit(double alpha)
{
    return alpha == alpha;
}

static void stamp(ArgandDrawnCell *cell, uint32_t scalar, ArgandRgba color, double alpha, const ArgandMixRules *rules)
{
    const ArgandRgba under = flatten_cell(cell,rules);
    cell->scalar = scalar;
    cell->foreground = mix(under,color,alpha,rules);
    cell->background = under;
}

ArgandResult argand_cell_layer_glyph(ArgandCellLayer *layer, ArgandCellPoint point, uint32_t scalar, ArgandRgba color,
                                     double alpha, ArgandMixRules rules)
{
    if (!layer || !valid_scalar(scalar) || !argand_mix_rules_valid(&rules) || !valid_unit(alpha))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    rules = stocked(layer,rules);
    ArgandDrawnCell *cell = at(layer,point.x,point.y);
    if (cell) stamp(cell,scalar,color,alpha,&rules);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_layer_tint(ArgandCellLayer *layer, ArgandCellPoint point, ArgandRgba color, double alpha,
                                    bool flatten, ArgandMixRules rules)
{
    if (!layer || !argand_mix_rules_valid(&rules) || !valid_unit(alpha)) return ARGAND_RESULT_INVALID_ARGUMENT;
    rules = stocked(layer,rules);
    ArgandDrawnCell *cell = at(layer,point.x,point.y);
    if (cell) cell->background = mix(flatten ? flatten_cell(cell,&rules) : cell->background,color,alpha,&rules);
    return ARGAND_RESULT_OK;
}

static void dot(ArgandCellLayer *layer, int64_t x, int64_t y, ArgandRgba color, double alpha, const ArgandMixRules *rules)
{
    static const uint32_t bits[8] = {1,8,2,16,4,32,64,128};
    if (x < 0 || y < 0) return;
    ArgandDrawnCell *cell = at(layer,x/2,y/4);
    if (!cell) return;
    if (cell->scalar < 0x2800 || cell->scalar > 0x28ff) {
        cell->background = flatten_cell(cell,rules);
        cell->scalar = 0x2800;
    }
    cell->scalar |= bits[(y%4)*2+x%2];
    cell->foreground = mix(cell->background,color,alpha,rules);
}

ArgandResult argand_cell_layer_dot(ArgandCellLayer *layer, ArgandCellPoint sample, ArgandRgba color, double alpha,
                                   ArgandMixRules rules)
{
    if (!layer || !argand_mix_rules_valid(&rules) || !valid_unit(alpha)) return ARGAND_RESULT_INVALID_ARGUMENT;
    rules = stocked(layer,rules);
    dot(layer,sample.x,sample.y,color,alpha,&rules);
    return ARGAND_RESULT_OK;
}

static void rounded_dot(ArgandCellLayer *layer, double x, double y, ArgandRgba color, double alpha,
                        const ArgandMixRules *rules)
{
    x = floor(x+.5);
    y = floor(y+.5);
    if (x < 0 || y < 0 || x >= layer->size.columns*2.0 || y >= layer->size.rows*4.0) return;
    dot(layer,(int64_t)x,(int64_t)y,color,alpha,rules);
}

ArgandResult argand_cell_layer_line(ArgandCellLayer *layer, double x0, double y0, double x1, double y1,
                                    ArgandRgba color, double alpha, ArgandMixRules rules)
{
    if (!layer || !argand_mix_rules_valid(&rules) || !valid_unit(alpha) || !isfinite(x0) || !isfinite(y0) ||
        !isfinite(x1) || !isfinite(y1))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    rules = stocked(layer,rules);
    x0 *= 2; x1 *= 2; y0 *= 4; y1 *= 4;
    const double dx = x1-x0, dy = y1-y0;
    double lo = 0, hi = 1;
    const double ps[4] = {-dx,dx,-dy,dy};
    const double qs[4] = {x0,layer->size.columns*2.0-1-x0,y0,layer->size.rows*4.0-1-y0};
    for (int i = 0; i < 4; ++i) {
        const double p = ps[i], q = qs[i];
        if (!p && q < 0) return ARGAND_RESULT_OK;
        if (!p) continue;
        const double v = q/p;
        if (p < 0) { if (v > lo) lo = v; }
        else if (v < hi) hi = v;
        if (lo > hi) return ARGAND_RESULT_OK;
    }
    const double ax = floor(x0+lo*dx+.5), ay = floor(y0+lo*dy+.5);
    const double bx = floor(x0+hi*dx+.5), by = floor(y0+hi*dy+.5);
    double n = fabs(bx-ax);
    if (n < fabs(by-ay)) n = fabs(by-ay);
    if (n < 1) n = 1;
    for (uint64_t j = 0; j <= (uint64_t)n; ++j)
        rounded_dot(layer,ax+(bx-ax)*j/n,ay+(by-ay)*j/n,color,alpha,&rules);
    return ARGAND_RESULT_OK;
}

ArgandCellCompositeOptions argand_cell_composite_options_default(void)
{
    return (ArgandCellCompositeOptions){.foreground_weight=1,.background_weight=1,.key={0,0,0,255}};
}

static bool same_rgb(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

ArgandResult argand_cell_layer_composite(ArgandCellLayer *host, const ArgandCellLayer *source,
                                         const ArgandCellCompositeOptions *options)
{
    if (!host || !source || !options || !argand_mix_rules_valid(&options->rules) ||
        !isfinite(options->origin_x) || !isfinite(options->origin_y) ||
        !valid_unit(options->foreground_weight) || !valid_unit(options->background_weight))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandMixRules rules = stocked(host,options->rules);
    for (uint32_t y = 0; y < source->size.rows; ++y)
        for (uint32_t x = 0; x < source->size.columns; ++x) {
            const ArgandDrawnCell *cell = &source->cells[(size_t)y*source->size.columns+x];
            const bool background = !same_rgb(cell->background,options->key);
            const bool glyph = cell->scalar != 32 && !same_rgb(cell->foreground,options->key);
            if (!background && !glyph) continue;
            int64_t tx, ty;
            if (options->placement.place) {
                ArgandCellPoint to;
                if (!options->placement.place(options->placement.context,(ArgandCellPoint){(int32_t)x,(int32_t)y},&to))
                    continue;
                tx = to.x;
                ty = to.y;
            } else {
                const double fx = floor(options->origin_x+x-options->pivot.x+.5);
                const double fy = floor(options->origin_y+y-options->pivot.y+.5);
                if (fx < 0 || fy < 0 || fx >= host->size.columns || fy >= host->size.rows) continue;
                tx = (int64_t)fx;
                ty = (int64_t)fy;
            }
            ArgandDrawnCell *target = at(host,tx,ty);
            if (!target) continue;
            if (background)
                target->background = mix(flatten_cell(target,&rules),cell->background,options->background_weight,&rules);
            if (glyph) stamp(target,cell->scalar,cell->foreground,options->foreground_weight,&rules);
        }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_layer_shade(ArgandCellLayer *layer, ArgandCellRect bounds, ArgandTimeUs now, ArgandMotionPolicy motion,
                                     ArgandMixRules rules, ArgandCellShade shade, void *context)
{
    if (!layer || !shade || !argand_mix_rules_valid(&rules) || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandMixRules stock = stocked(layer,rules);
    int64_t x0 = bounds.origin.x, y0 = bounds.origin.y;
    int64_t x1 = x0+bounds.size.columns, y1 = y0+bounds.size.rows;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > layer->size.columns) x1 = layer->size.columns;
    if (y1 > layer->size.rows) y1 = layer->size.rows;
    for (int64_t y = y0; y < y1; ++y)
        for (int64_t x = x0; x < x1; ++x) {
            ArgandDrawnCell *cell = at(layer,x,y);
            char bytes[4];
            const ArgandShadeSample sample = {
                .position={(int32_t)(x-bounds.origin.x),(int32_t)(y-bounds.origin.y)},.size=bounds.size,.now=now,.motion=motion,
                .below={.glyph={bytes,encode(cell->scalar,bytes)},.columns=1,
                        .style={.foreground=cell->foreground,.background=cell->background}},
                .cell={(int32_t)x,(int32_t)y},.rules=&stock,.glyphs=layer->glyphs};
            ArgandShadeCell out = sample.below;
            bool keep = true;
            const ArgandResult status = shade(context,&sample,&out,&keep);
            if (status != ARGAND_RESULT_OK) return status;
            if (!keep) continue;
            uint32_t scalar = 32;
            if (out.glyph.count) {
                size_t offset = 0;
                if (!out.glyph.data || argand_utf8_decode(out.glyph,&offset,&scalar) != ARGAND_RESULT_OK || offset != out.glyph.count)
                    return ARGAND_RESULT_INVALID_ARGUMENT;
            }
            *cell = normalized((ArgandDrawnCell){.scalar=scalar,.foreground=out.style.foreground,.background=out.style.background});
        }
    return ARGAND_RESULT_OK;
}
