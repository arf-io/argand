#include <argand/paint_mix.h>
#include <argand/text.h>

#include "cell_fit_internal.h"
#include "controls_internal.h"
#include "surface_internal.h"
#include "reading_internal.h"

#include <math.h>
#include <string.h>

static const ArgandMixRules *rules_of(const ArgandMixOptions *options)
{
    return options ? &options->rules : NULL;
}

static ArgandRgba mix_with(const ArgandMixOptions *options, ArgandRgba from, ArgandRgba to, double alpha)
{
    return argand_rgba_mix(from,to,alpha,rules_of(options));
}

/* The same over what the paint's tree has drawn, which its glyph style decides. */
static const ArgandMixRules *rules_over(const ArgandPaintContext *paint, const ArgandMixOptions *options, ArgandMixRules *storage)
{
    return argand_styled_rules(argand_paint_glyph_style(paint),rules_of(options),storage);
}

static ArgandRgba opaque(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

bool argand_paint_peek(const ArgandPaintContext *paint, ArgandCellPoint local, ArgandCellView *out)
{
    if (!paint || !out) return false;
    double weight;
    if (argand_surface_coverage(paint->surface,local,&weight) != ARGAND_RESULT_OK || !(weight > 0)) return false;
    const ArgandCellPoint origin = paint->surface->bounds.origin;
    const int64_t x = (int64_t)origin.x + local.x, y = (int64_t)origin.y + local.y;
    if (x < 0 || y < 0 || x > INT32_MAX || y > INT32_MAX) return false;
    return argand_frame_cell(paint->surface->frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},out) == ARGAND_RESULT_OK;
}


/* Rewrite the existing single-column glyph at a cell with new colors,
 * keeping its owner. Wide glyphs and long clusters keep their ink. */
static ArgandResult restyle(ArgandPaintContext *paint, ArgandCellPoint local, const ArgandCellView *cell, ArgandCellStyle style)
{
    char copy[64];
    if (cell->glyph_columns != 1 || cell->glyph.count > sizeof(copy)) return ARGAND_RESULT_OK;
    memcpy(copy,cell->glyph.data,cell->glyph.count);
    return argand_paint_glyph_again(paint,local,cell,(ArgandByteView){copy,cell->glyph.count},style,cell->owner);
}

ArgandResult argand_paint_mix_fill(ArgandPaintContext *paint, ArgandCellRect bounds, ArgandRgba color, double alpha,
                                   const ArgandMixOptions *options)
{
    if (!paint || !isfinite(alpha) || (options && (options->ink > ARGAND_MIX_INK_ALL ||
        options->erase > ARGAND_MIX_ERASE_ALL || !argand_mix_rules_valid(&options->rules))))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandMixInk ink = options ? options->ink : ARGAND_MIX_INK_KEEP;
    const ArgandMixErase erase = options ? options->erase : ARGAND_MIX_ERASE_NONE;
    ArgandMixRules storage;
    const ArgandMixRules *over = rules_over(paint,options,&storage);
    const int64_t right = (int64_t)bounds.origin.x + bounds.size.columns;
    const int64_t bottom = (int64_t)bounds.origin.y + bounds.size.rows;
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t x0 = bounds.origin.x > clip.origin.x ? bounds.origin.x : clip.origin.x;
    const int64_t y0 = bounds.origin.y > clip.origin.y ? bounds.origin.y : clip.origin.y;
    const int64_t x1 = right < (int64_t)clip.origin.x + clip.size.columns ? right :
        (int64_t)clip.origin.x + clip.size.columns;
    const int64_t y1 = bottom < (int64_t)clip.origin.y + clip.size.rows ? bottom :
        (int64_t)clip.origin.y + clip.size.rows;
    for (int64_t y = y0; y < y1; ++y) {
        for (int64_t x = x0; x < x1; ++x) {
            const ArgandCellPoint local = {(int32_t)x,(int32_t)y};
            ArgandCellView cell;
            if (!argand_paint_peek(paint,local,&cell)) continue;
            const ArgandRgba background = opaque(mix_with(options,cell.style.background,color,alpha));
            ArgandResult result = argand_surface_ground(paint->surface,(ArgandCellRect){local,{1,1}},background,paint->owner);
            if (result != ARGAND_RESULT_OK) return result;
            if (!cell.glyph.count || cell.lead.x != paint->surface->bounds.origin.x + local.x) continue;
            const ArgandGlyphInk kind = argand_glyph_ink_by(cell.glyph,over);
            if (erase == ARGAND_MIX_ERASE_ALL || (erase == ARGAND_MIX_ERASE_TEXT && !kind.decorative)) {
                result = argand_surface_erase_glyph(paint->surface,local);
            } else if (ink == ARGAND_MIX_INK_ALL || (ink == ARGAND_MIX_INK_TINTED && kind.tint)) {
                const ArgandCellStyle style = {.foreground=opaque(mix_with(options,cell.style.foreground,color,alpha)),.background=background};
                result = restyle(paint,local,&cell,style);
            }
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_paint_mix_cell(ArgandPaintContext *paint, ArgandCellPoint lead, ArgandByteView glyph, ArgandTint ink, ArgandTint scrim,
                                   const ArgandMixOptions *options)
{
    if (!paint || !isfinite(ink.alpha) || !isfinite(scrim.alpha) || !glyph.count || !glyph.data ||
        (options && !argand_mix_rules_valid(&options->rules)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!(ink.alpha > 0)) return ARGAND_RESULT_OK;
    /* Under a width policy a wide cluster takes two columns, both in the
     * lead cell's colors; without one every glyph takes one. */
    uint8_t columns = 1;
    ArgandGlyphMetrics metrics;
    if (options && options->width.ambiguous && options->width.emoji &&
        argand_glyph_measure(glyph,options->width,&metrics) == ARGAND_RESULT_OK && metrics.columns > 1) columns = 2;
    ArgandCellView cell;
    if (!argand_paint_peek(paint,lead,&cell)) return ARGAND_RESULT_OK;
    ArgandMixRules storage;
    ArgandRgba background = argand_glyph_flatten(cell.glyph,cell.style,rules_over(paint,options,&storage));
    if (scrim.alpha > 0) background = opaque(mix_with(options,background,scrim.color,scrim.alpha));
    /* The node's paint hook listens on the surface and sees this glyph there. */
    const ArgandCellStyle style = {.foreground=opaque(mix_with(options,background,ink.color,ink.alpha)),.background=background};
    return argand_surface_glyph(paint->surface,lead,glyph,columns,style,paint->owner);
}

ArgandResult argand_paint_mix_glyph(ArgandPaintContext *paint, ArgandCellPoint lead, ArgandByteView glyph, ArgandRgba color,
                                    double alpha, const ArgandMixOptions *options)
{
    return argand_paint_mix_cell(paint,lead,glyph,(ArgandTint){.color=color,.alpha=alpha},(ArgandTint){.color={0},.alpha=0},options);
}

/* ---- Layers ---------------------------------------------------------- */

typedef enum LayerKind { TEXT_LAYER, FRAME_LAYER } LayerKind;
typedef struct Layer {
    ArgandAllocator allocator;
    LayerKind kind;
    ArgandMixTextOptions text;
    ArgandMixFrameOptions frame;
    char *bytes;
    size_t count;
} Layer;
ARGAND_DECLARE_ALIGNMENT(Layer);

static ArgandResult measure_layer(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){bounds.columns.bounded ? bounds.columns.max : 0,bounds.rows.bounded ? bounds.rows.max : 0};
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs layer_cadence(const Layer *l)
{
    return l->kind == TEXT_LAYER ? l->text.repaint_us : l->frame.repaint_us;
}

static ArgandResult update_layer(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const ArgandTimeUs step = layer_cadence(value);
    if (!step || info.motion != ARGAND_MOTION_FULL) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    const ArgandTimeUs wait = step - info.now % step;
    if (wait <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now + wait};
    return ARGAND_RESULT_OK;
}

static ArgandResult layer_cell(ArgandPaintContext *paint, ArgandCellPoint at, ArgandByteView glyph, ArgandTint ink, ArgandTint scrim,
                               ArgandMixInkAt ink_at, void *user, size_t index, const ArgandMixOptions *mix)
{
    if (ink_at) {
        const ArgandResult r = ink_at(user,at,index,argand_paint_time(paint),&ink);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return argand_paint_mix_cell(paint,at,glyph,ink,scrim,mix);
}

static ArgandResult paint_text_layer(const Layer *l, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandMixTextOptions *o = &l->text;
    const ArgandByteView text = {l->bytes,l->count};
    ArgandGraphemeIterator it;
    ArgandResult r = argand_grapheme_iterator_init(&it,text);
    int64_t x = 0, y = 0;
    size_t index = 0;
    ArgandByteSpan span;
    bool more;
    while (r == ARGAND_RESULT_OK && (r = argand_grapheme_iterator_next(&it,&span,&more)) == ARGAND_RESULT_OK && more) {
        const ArgandByteView glyph = {text.data + span.begin,span.end - span.begin};
        if (glyph.data[0] == '\n' || (glyph.count == 2 && glyph.data[0] == '\r')) { x = 0; ++y; ++index; continue; }
        if (x < size.columns && y < size.rows)
            r = layer_cell(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},glyph.data[0] == '\t' ? (ArgandByteView){" ",1} : glyph,
                           o->ink,o->scrim,o->ink_at,o->user,index,&o->mix);
        ++x;
        ++index;
    }
    return r;
}

static ArgandResult paint_frame_layer(const Layer *l, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandMixFrameOptions *o = &l->frame;
    if (size.columns < 2 || size.rows < 2) return ARGAND_RESULT_OK;
    const ArgandBorderGlyphs stock = argand_border_glyphs(ARGAND_BORDER_SQUARE);
    #define STROKE(m) (o->glyphs.m.length ? (ArgandByteView){o->glyphs.m.utf8,o->glyphs.m.length} : \
                       (ArgandByteView){stock.m.utf8,stock.m.length})
    const ArgandByteView h = STROKE(horizontal), v = STROKE(vertical), tl = STROKE(top_left), tr = STROKE(top_right),
                     bl = STROKE(bottom_left), br = STROKE(bottom_right);
    #undef STROKE
    const uint32_t w = size.columns, ht = size.rows;
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t i = 0; i < w && r == ARGAND_RESULT_OK; ++i) {
        r = layer_cell(paint,(ArgandCellPoint){(int32_t)i,0},i == 0 ? tl : i == w - 1 ? tr : h,o->ink,o->scrim,o->ink_at,
                       o->user,i,&o->mix);
        if (r == ARGAND_RESULT_OK)
            r = layer_cell(paint,(ArgandCellPoint){(int32_t)i,(int32_t)ht - 1},i == 0 ? bl : i == w - 1 ? br : h,o->ink,
                           o->scrim,o->ink_at,o->user,(size_t)w + ht + i,&o->mix);
    }
    for (uint32_t i = 1; i + 1 < ht && r == ARGAND_RESULT_OK; ++i) {
        r = layer_cell(paint,(ArgandCellPoint){0,(int32_t)i},v,o->ink,o->scrim,o->ink_at,o->user,i,&o->mix);
        if (r == ARGAND_RESULT_OK)
            r = layer_cell(paint,(ArgandCellPoint){(int32_t)w - 1,(int32_t)i},v,o->ink,o->scrim,o->ink_at,o->user,
                           (size_t)w + i,&o->mix);
    }
    return r;
}

static ArgandResult paint_layer(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Layer *l = value;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    return l->kind == TEXT_LAYER ? paint_text_layer(l,paint,size) : paint_frame_layer(l,paint,size);
}

static void dispose_layer(void *value)
{
    Layer *l = value;
    const ArgandAllocator allocator = l->allocator;
    if (l->bytes) argand_release(&allocator,l->bytes,l->count ? l->count : 1,1);
    argand_release(&allocator,l,sizeof(*l),ARGAND_ALIGNMENT(Layer));
}

static const ArgandComponentOps layer_ops = {.measure=measure_layer,.layout=argand_control_leaf,.update=update_layer,.paint=paint_layer,.event=NULL,.dispose=dispose_layer};

static bool tint_ok(ArgandTint t) { return isfinite(t.alpha) && t.alpha >= 0 && t.alpha <= 1; }
static bool mix_ok(const ArgandMixOptions *m)
{
    return m->ink <= ARGAND_MIX_INK_ALL && m->erase <= ARGAND_MIX_ERASE_ALL && argand_mix_rules_valid(&m->rules);
}

/* Validate and adopt options into l; text is copied. */
static ArgandResult adopt_layer(Layer *l, LayerKind kind, const void *options)
{
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    char *bytes = NULL;
    size_t count = 0;
    if (kind == TEXT_LAYER) {
        const ArgandMixTextOptions *o = options;
        if (!tint_ok(o->ink) || !tint_ok(o->scrim) || !mix_ok(&o->mix) || (o->text.count && !o->text.data) ||
            argand_utf8_validate(o->text,NULL) != ARGAND_RESULT_OK)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        count = o->text.count;
        bytes = argand_allocate(&l->allocator,count ? count : 1,1);
        if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (count) memcpy(bytes,o->text.data,count);
        l->text = *o;
    } else {
        const ArgandMixFrameOptions *o = options;
        if (!tint_ok(o->ink) || !tint_ok(o->scrim) || !mix_ok(&o->mix)) return ARGAND_RESULT_INVALID_ARGUMENT;
        l->frame = *o;
    }
    if (l->bytes) argand_release(&l->allocator,l->bytes,l->count ? l->count : 1,1);
    l->bytes = bytes;
    l->count = count;
    if (kind == TEXT_LAYER) l->text.text = (ArgandByteView){bytes,count};
    l->kind = kind;
    return ARGAND_RESULT_OK;
}

static ArgandResult describe_text(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const Layer *l = value;
    return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_TEXT,.name={l->bytes,l->count}});
}

static ArgandResult mount_layer(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, LayerKind kind, const void *options,
                                ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree,parent,out);
    if (r != ARGAND_RESULT_OK) return r;
    tree->busy = true;
    Layer *l = argand_allocate(&tree->allocator,sizeof(*l),ARGAND_ALIGNMENT(Layer));
    tree->busy = false;
    if (!l) return ARGAND_RESULT_ALLOCATION_FAILED;
    *l = (Layer){.allocator = tree->allocator};
    r = adopt_layer(l,kind,options);
    if (r == ARGAND_RESULT_OK) r = argand_tree_mount(tree,parent,&layer_ops,l,mount,out);
    if (r != ARGAND_RESULT_OK) dispose_layer(l);
    else argand_tree_describes(tree,*out,kind == TEXT_LAYER ? describe_text : argand_reading_holder);
    return r;
}

static ArgandResult set_layer(ArgandTree *tree, ArgandNodeId node, LayerKind kind, const void *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult r = argand_control_lookup(tree,node,&layer_ops,&state);
    if (r != ARGAND_RESULT_OK) return r;
    Layer *l = state;
    if (l->kind != kind) return ARGAND_RESULT_INVALID_ARGUMENT;
    r = adopt_layer(l,kind,options);
    if (r == ARGAND_RESULT_OK) argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return r;
}

ArgandResult argand_mix_text_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMixTextOptions *options,
                                   ArgandNodeId *out)
{
    return mount_layer(tree,parent,mount,TEXT_LAYER,options,out);
}
ArgandResult argand_mix_text_set(ArgandTree *tree, ArgandNodeId node, const ArgandMixTextOptions *options)
{
    return set_layer(tree,node,TEXT_LAYER,options);
}
ArgandResult argand_mix_frame_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMixFrameOptions *options,
                                    ArgandNodeId *out)
{
    return mount_layer(tree,parent,mount,FRAME_LAYER,options,out);
}
ArgandResult argand_mix_frame_set(ArgandTree *tree, ArgandNodeId node, const ArgandMixFrameOptions *options)
{
    return set_layer(tree,node,FRAME_LAYER,options);
}
