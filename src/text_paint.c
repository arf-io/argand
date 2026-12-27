#include "cell_fit_internal.h"
#include "text_paint_internal.h"

#include "color_internal.h"
#include "frame_internal.h"
#include "text_effect_internal.h"

#include <math.h>
#include "argand_math.h"

/* The style of the last span that holds the cluster, else the text's own. */
static ArgandTextPaintStyle text_style(const ArgandTextPaintOptions *options, ArgandClusterView cluster, bool *spanned)
{
    *spanned = false;
    if (cluster.id) {
        for (size_t i = options->count; i-- > 0;) {
            const ArgandTextPaintSpan span = options->spans[i];
            if (cluster.source.begin >= span.source.begin && cluster.source.begin < span.source.end) {
                *spanned = true;
                return span.style;
            }
        }
    }
    return options->base;
}

static ArgandResult paint_style(ArgandTextPaintStyle style, ArgandClusterView cluster,
                             const ArgandTextPaintOptions *options, ArgandTimeUs elapsed, ArgandCellStyle *out)
{
    const ArgandPaintSample sample = {.x = cluster.position.x + 0.5, .y = cluster.position.y + 0.5,
                                   .elapsed_us = elapsed, .motion = options->motion};
    ArgandCellStyle result = style.color;
    if (style.foreground) {
        const ArgandResult status = argand_paint_sample_rgba(style.foreground, sample, options->gamut,
                                                             &result.foreground);
        if (status != ARGAND_RESULT_OK) return status;
    }
    if (style.background) {
        const ArgandResult status = argand_paint_sample_rgba(style.background, sample, options->gamut,
                                                             &result.background);
        if (status != ARGAND_RESULT_OK) return status;
    }
    *out = result;
    return ARGAND_RESULT_OK;
}

typedef struct TextDrawing {
    const ArgandSurfaceView *target;
    const ArgandTextLayout *layout;
    const ArgandTextPaintOptions *options;
    const EffectWork *effect;
    ArgandSurfaceView view;
    ArgandFrame stage;
    int64_t left, top, right, bottom, origin_x, origin_y;
    ArgandCellRect clip;
    ArgandOwnerToken owner;
    ArgandTextStyleResolve resolve_style;
    void *style_context;
    bool stage_frame, force_owner, staged;
    bool loose;                /* What is drawn is not of the text: no background and no link. */
    uint32_t link;             /* Where text without a link of its own leads. */
    uint8_t letters;           /* The letters of the view's writing, which every text has beside its own. */
} TextDrawing;

static ArgandResult placed(ArgandTextRounding rounding, int64_t base, double offset, int64_t *out)
{
    double cell;
    if (rounding == ARGAND_TEXT_ROUND_NEAREST) {
        cell = round(offset);
        if (cell < INT32_MIN || cell > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
        *out = base + (int32_t)cell;
        return ARGAND_RESULT_OK;
    }
    const double at = (double)base + offset;
    cell = rounding == ARGAND_TEXT_ROUND_FLOOR ? floor(at) : floor(at + 0.5);
    if (!(cell - (double)base >= INT32_MIN && cell - (double)base <= INT32_MAX)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (int64_t)cell;
    return ARGAND_RESULT_OK;
}

static ArgandRgba mix_opaque(ArgandRgba from, ArgandRgba to, double amount, const ArgandMixRules *rules)
{
    ArgandRgba out = argand_rgba_mix(from,to,amount,rules);
    out.alpha = 255;
    return out;
}

/* The color a cell shows when its glyph is replaced, ignoring alpha. */
static ArgandResult apparent_color(const ArgandFrame *frame, ArgandCellPoint at, const ArgandMixRules *rules, ArgandRgba *out)
{
    ArgandCellView cell;
    const ArgandResult result = argand_frame_cell(frame,at,&cell);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandMixRules storage;
    *out = argand_glyph_flatten(cell.glyph_columns == 1 ? cell.glyph : (ArgandByteView){0},cell.style,argand_styled_rules(frame->glyphs,rules,&storage));
    return ARGAND_RESULT_OK;
}

static ArgandResult flatten_glyph(TextDrawing *draw, int64_t x, int64_t y, int64_t begin, int64_t end,
                                  ArgandByteView glyph, uint8_t columns, ArgandCellStyle color, ArgandOwnerToken owner,
                                  double opacity)
{
    const ArgandMixRules *rules = &draw->effect->effect->mix;
    ArgandRgba lead = {0};
    for (int64_t px = begin; px < end; ++px) {
        const ArgandCellPoint at = {(int32_t)px,(int32_t)y};
        ArgandRgba backdrop;
        ArgandResult result = apparent_color(draw->view.frame,at,rules,&backdrop);
        if (result != ARGAND_RESULT_OK) return result;
        if (color.background.alpha)
            backdrop = mix_opaque(backdrop,color.background,opacity*color.background.alpha/255.0,rules);
        result = argand_surface_fill(&draw->view,(ArgandCellRect){at,{1,1}},backdrop,owner);
        /* The character there is in the backdrop already. */
        if (result == ARGAND_RESULT_OK) result = argand_surface_erase_glyph(&draw->view,at);
        if (result != ARGAND_RESULT_OK) return result;
        if (px == x) lead = backdrop;
    }
    const ArgandCellStyle ink = {.foreground=mix_opaque(lead,color.foreground,opacity*color.foreground.alpha/255.0,rules),.background={0}};
    return argand_surface_glyph(&draw->view,(ArgandCellPoint){(int32_t)x,(int32_t)y},glyph,columns,ink,owner);
}

static ArgandResult draw_cluster(TextDrawing *draw, ArgandClusterView cluster, bool tab, ArgandTextPose pose,
                                 ArgandTimeUs elapsed, double opacity)
{
    const ArgandTextRounding rounding = draw->effect ? draw->effect->effect->rounding : ARGAND_TEXT_ROUND_NEAREST;
    int64_t x, y;
    const int64_t base_x = pose.placed ? draw->origin_x : draw->left + cluster.position.x;
    const int64_t base_y = pose.placed ? draw->origin_y : draw->top + cluster.position.y;
    ArgandResult placement = placed(rounding,base_x,pose.offset.x,&x);
    if (placement == ARGAND_RESULT_OK) placement = placed(rounding,base_y,pose.offset.y,&y);
    if (placement != ARGAND_RESULT_OK) return placement;
    const int64_t begin = x > draw->clip.origin.x ? x : draw->clip.origin.x;
    const int64_t end = x + cluster.columns < draw->right ? x + cluster.columns : draw->right;
    const bool stamp = pose.stamp && draw->effect && draw->effect->effect->ink == ARGAND_TEXT_INK_FLATTEN;
    if ((!opacity && !stamp) || y < draw->clip.origin.y || y >= draw->bottom || begin >= end) return ARGAND_RESULT_OK;
    bool visible = false;
    for (int64_t px = begin; px < end && !visible; ++px) {
        double coverage;
        const ArgandResult result = argand_surface_coverage(&draw->view,(ArgandCellPoint){(int32_t)px,(int32_t)y},&coverage);
        if (result != ARGAND_RESULT_OK) return result;
        visible = coverage != 0;
    }
    if (!visible) return ARGAND_RESULT_OK;

    bool spanned;
    ArgandTextPaintStyle style = text_style(draw->options,cluster,&spanned);
    if (draw->resolve_style) {
        const ArgandResult result = draw->resolve_style(draw->style_context, cluster, &style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (draw->force_owner) style.owner = draw->owner;
    ArgandCellStyle color;
    ArgandResult result = paint_style(style,cluster,draw->options,elapsed,&color);
    if (result == ARGAND_RESULT_OK && (pose.recolor || (pose.own_style && spanned))) {
        const ArgandCellStyle own = color;
        color = pose.color;
        if (!pose.recolor) {
            ArgandTextPaintStyle base = draw->options->base;
            if (draw->resolve_style) result = draw->resolve_style(draw->style_context, cluster, &base);
            if (result == ARGAND_RESULT_OK) result = paint_style(base,cluster,draw->options,elapsed,&color);
        }
        if (pose.keep_spans && spanned) {
            if (style.foreground || own.foreground.alpha) color.foreground = own.foreground;
            if (style.background || own.background.alpha) color.background = own.background;
        }
    }
    if (draw->loose) color.background = (ArgandRgba){0};
    if (result == ARGAND_RESULT_OK && draw->effect) result = argand_text_effect_color(draw->effect->effect,&color,&pose,opacity);
    const bool flatten = draw->effect && draw->effect->effect->ink == ARGAND_TEXT_INK_FLATTEN;
    if (result != ARGAND_RESULT_OK || (!color.foreground.alpha && !color.background.alpha)) return result;
    if (draw->stage_frame && !draw->staged) {
        result = argand_frame_stage(draw->target->frame,&draw->stage);
        if (result != ARGAND_RESULT_OK) return result;
        draw->staged = true;
        draw->view.frame = &draw->stage;
    }
    if (style.link.count && !draw->loose) {
        result = argand_links_number(draw->view.frame->links,style.link,&draw->view.frame->link);
        if (result != ARGAND_RESULT_OK) return result;
    } else draw->view.frame->link = draw->link;
    draw->view.frame->letters = (uint8_t)(draw->letters | style.letters);
    if (flatten && !tab)
        return flatten_glyph(draw,x,y,begin,end,pose.glyph,(uint8_t)cluster.columns,color,style.owner,opacity);
    if (flatten) {
        for (int64_t px = begin; px < end && result == ARGAND_RESULT_OK; ++px)
            result = flatten_glyph(draw,px,y,px,px+1,pose.glyph,1,color,style.owner,opacity);
        return result;
    }
    if (!tab)
        return argand_surface_glyph(&draw->view,(ArgandCellPoint){(int32_t)x,(int32_t)y},pose.glyph,
                                    (uint8_t)cluster.columns,color,style.owner);
    for (int64_t px = begin; px < end && result == ARGAND_RESULT_OK; ++px)
        result = argand_surface_glyph(&draw->view,(ArgandCellPoint){(int32_t)px,(int32_t)y},pose.glyph,1,color,style.owner);
    return result;
}

/* The clock of the materials, which goes on while a hiding effect plays backwards. */
static ArgandTimeUs paint_clock(const TextDrawing *draw, ArgandTimeUs elapsed)
{
    return draw->effect && draw->effect->mirrored ? draw->effect->length-elapsed : elapsed;
}

static ArgandResult draw_echoes(TextDrawing *draw, const EffectEntry *entry, ArgandTimeUs elapsed,
                                const ArgandTextPose *current)
{
    const ArgandTextTrails trails = draw->effect->effect->trails;
    const bool rising = trails.mode == ARGAND_TEXT_TRAIL_ECHO_RISING;
    if ((trails.mode != ARGAND_TEXT_TRAIL_ECHO && !rising) || !trails.count || !trails.decay ||
        (!rising && !current->opacity) || draw->options->motion == ARGAND_MOTION_REDUCED) return ARGAND_RESULT_OK;
    for (uint32_t k = 0; k < trails.count; ++k) {
        const uint32_t n = rising ? k + 1 : trails.count - k;
        ArgandTextPose echo;
        ArgandResult result = argand_text_effect_echo(draw->effect,entry,elapsed,draw->options->motion,n,current,&echo);
        const double opacity = echo.opacity * argand_pow(trails.decay,(double)n);
        if (result == ARGAND_RESULT_OK && (opacity > 0 || echo.stamp))
            result = draw_cluster(draw,entry->cluster,entry->tab,echo,paint_clock(draw,elapsed),opacity);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

/* Whether a letter is on its way at a time, and so above those that stand. */
static bool on_its_way(const EffectEntry *entry, ArgandTimeUs elapsed)
{
    return elapsed >= entry->start && elapsed-entry->start < entry->duration;
}

/* What flies about the letters, over all of them. */
static ArgandResult draw_loose(TextDrawing *draw, ArgandTimeUs elapsed)
{
    const EffectWork *work = draw->effect;
    if (!work->playing || draw->options->motion == ARGAND_MOTION_REDUCED) return ARGAND_RESULT_OK;
    draw->loose = true;
    ArgandResult result = ARGAND_RESULT_OK;
    ArgandClusterView cluster;
    ArgandTextPose pose;
    const size_t extras = argand_text_path_extras_(work);
    for (size_t i = 0; i < extras && result == ARGAND_RESULT_OK; ++i) {
        result = argand_text_path_extra_(work,i,elapsed,&cluster,&pose);
        if (result != ARGAND_RESULT_OK || !pose.opacity) continue;
        result = argand_text_path_light_(work,elapsed,(ArgandPoint){cluster.position.x,cluster.position.y},&pose);
        if (result == ARGAND_RESULT_OK) result = draw_cluster(draw,cluster,false,pose,paint_clock(draw,elapsed),pose.opacity);
    }
    for (size_t i = 0; work->effect->sparks.count && i < work->count; ++i)
        for (uint32_t n = 0; n < work->effect->sparks.count && result == ARGAND_RESULT_OK; ++n) {
            result = argand_text_path_spark_(work,&work->entries[i],n,elapsed,&cluster,&pose);
            if (result != ARGAND_RESULT_OK || !(pose.opacity > 0)) continue;
            /* A spark has the color of its letter. */
            ArgandTextPose letter;
            result = argand_text_effect_sample(work,&work->entries[i],elapsed,draw->options->motion,0,&letter);
            pose.own_style = letter.own_style;
            pose.keep_spans = letter.keep_spans;
            if (result == ARGAND_RESULT_OK) result = draw_cluster(draw,cluster,false,pose,paint_clock(draw,elapsed),pose.opacity);
        }
    draw->loose = false;
    return result;
}

/* With `part` only the letters that stand (0) or are on their way (1). */
static ArgandResult draw_pass(TextDrawing *draw, ArgandTimeUs elapsed, uint32_t trail, double opacity, int part)
{
    const ArgandTextLayout *layout = draw->layout;
    const ArgandByteView source = argand_text_layout_source(layout);
    const size_t count = argand_text_layout_cluster_count(layout);
    for (size_t i = 0; i < count; ++i) {
        ArgandClusterView cluster;
        ArgandTextPose pose;
        bool tab;
        ArgandResult result;
        if (draw->effect) {
            const EffectEntry *entry = &draw->effect->entries[i];
            if (part >= 0 && on_its_way(entry,elapsed) != (part == 1)) continue;
            cluster = entry->cluster;
            tab = entry->tab;
            result = argand_text_effect_sample(draw->effect,entry,elapsed,draw->options->motion,trail,&pose);
            if (result == ARGAND_RESULT_OK && !trail) result = draw_echoes(draw,entry,elapsed,&pose);
        } else {
            result = argand_text_layout_cluster(layout,i,&cluster);
            if (result != ARGAND_RESULT_OK) return result;
            tab = cluster.source.end-cluster.source.begin == 1 && source.data[cluster.source.begin] == '\t';
            pose = (ArgandTextPose){.glyph=cluster.glyph,.opacity=1};
        }
        if (result != ARGAND_RESULT_OK) return result;
        result = draw_cluster(draw,cluster,tab,pose,paint_clock(draw,elapsed),pose.opacity * opacity);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_trails(TextDrawing *draw, ArgandTimeUs elapsed)
{
    const EffectWork *work = draw->effect;
    const ArgandTextTrails trails = work->effect->trails;
    if (trails.mode != ARGAND_TEXT_TRAIL_HISTORY || !trails.count || !trails.decay ||
        draw->options->motion == ARGAND_MOTION_REDUCED ||
        !work->last_end || elapsed < work->first_start) return ARGAND_RESULT_OK;
    const uint64_t oldest = (elapsed-work->first_start) / trails.spacing_us;
    const uint64_t newest = elapsed >= work->last_end ? (elapsed-work->last_end) / trails.spacing_us + 1 : 1;
    uint64_t n = oldest < trails.count ? oldest : trails.count;
    for (; n >= newest; --n) {
        const double opacity = argand_pow(trails.decay,(double)n);
        if (!opacity) continue;
        const ArgandResult result = draw_pass(draw,elapsed-n*trails.spacing_us,(uint32_t)n,opacity,-1);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_effect(TextDrawing *draw)
{
    const EffectWork *work = draw->effect;
    ArgandTimeUs elapsed = draw->options->elapsed_us;
    if (work->mirrored) {
        if (elapsed >= work->length || draw->options->motion == ARGAND_MOTION_REDUCED) return ARGAND_RESULT_OK;
        elapsed = work->length-elapsed;
    }
    ArgandResult result = draw_trails(draw,elapsed);
    const bool paths = work->effect->path.count != 0;
    if (result == ARGAND_RESULT_OK) result = draw_pass(draw,elapsed,0,1,paths ? 0 : -1);
    if (result == ARGAND_RESULT_OK && paths) result = draw_pass(draw,elapsed,0,1,1);
    return result == ARGAND_RESULT_OK ? draw_loose(draw,elapsed) : result;
}

static ArgandResult paint_text(const ArgandSurfaceView *view, ArgandCellPoint position,
                               const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                               const ArgandTextEffect *effect, bool stage_frame,
                               bool force_owner, ArgandOwnerToken owner,
                               ArgandTextStyleResolve resolve_style, void *style_context)
{
    if (!view || !layout || !options || (options->count && !options->spans) ||
        !argand_gamut_valid(options->gamut) ||
        (options->motion != ARGAND_MOTION_FULL && options->motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > SIZE_MAX / sizeof(*options->spans)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (options->base.link.count && !argand_link_valid(options->base.link)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->base.letters & ~(uint32_t)ARGAND_LETTERS_ALL) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView source = argand_text_layout_source(layout);
    for (size_t i = 0; i < options->count; ++i) {
        const ArgandByteSpan span = options->spans[i].source;
        if (span.begin > span.end || span.end > source.count) return ARGAND_RESULT_OUT_OF_RANGE;
        if (options->spans[i].style.link.count && !argand_link_valid(options->spans[i].style.link)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (options->spans[i].style.letters & ~(uint32_t)ARGAND_LETTERS_ALL) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    ArgandCellRect clip;
    ArgandResult result = argand_surface_clip(view,&clip);
    if (result != ARGAND_RESULT_OK) return result;
    const int64_t left = (int64_t)view->bounds.origin.x + position.x;
    const int64_t top = (int64_t)view->bounds.origin.y + position.y;
    if (left < INT32_MIN || left > INT32_MAX || top < INT32_MIN || top > INT32_MAX)
        return ARGAND_RESULT_OUT_OF_RANGE;

    EffectWork work = {0};
    TextDrawing draw = {.target=view,.layout=layout,.options=options,.effect=effect ? &work : NULL,
        .view=*view,.left=left,.top=top,.origin_x=view->bounds.origin.x,.origin_y=view->bounds.origin.y,.right=(int64_t)clip.origin.x+clip.size.columns,
        .bottom=(int64_t)clip.origin.y+clip.size.rows,.clip=clip,.owner=owner,
        .stage_frame=stage_frame,.force_owner=force_owner,
        .resolve_style=resolve_style,.style_context=style_context,.link=view->frame->link,.letters=view->frame->letters};
    draw.view.bounds.origin = (ArgandCellPoint){0};
    if (effect) result = argand_text_effect_prepare(&view->frame->allocator,layout,effect,&work);
    if (result == ARGAND_RESULT_OK && clip.size.columns && clip.size.rows)
        result = effect ? draw_effect(&draw) : draw_pass(&draw,options->elapsed_us,0,1,-1);
    view->frame->link = draw.link;
    view->frame->letters = draw.letters;
    if (draw.staged) {
        if (result == ARGAND_RESULT_OK) argand_frame_publish(view->frame,&draw.stage);
        else argand_frame_discard(&draw.stage);
    }
    if (effect) argand_text_effect_release(&view->frame->allocator,&work);
    return result;
}

ArgandResult argand_text_paint(const ArgandSurfaceView *view, ArgandCellPoint position,
                               const ArgandTextLayout *layout, const ArgandTextPaintOptions *options)
{
    return paint_text(view,position,layout,options,NULL,true,false,0,NULL,NULL);
}

ArgandResult argand_text_paint_candidate(const ArgandSurfaceView *view, ArgandCellPoint position,
                                         const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                         ArgandOwnerToken owner)
{
    return paint_text(view,position,layout,options,NULL,false,true,owner,NULL,NULL);
}

ArgandResult argand_text_paint_resolved(const ArgandSurfaceView *view, ArgandCellPoint position,
                                        const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                        ArgandTextStyleResolve resolve, void *context, bool mounted, ArgandOwnerToken owner)
{
    return paint_text(view, position, layout, options, NULL, true, mounted, owner, resolve, context);
}

ArgandResult argand_text_effect_paint(const ArgandSurfaceView *view, ArgandCellPoint position,
                                      const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                      const ArgandTextEffect *effect)
{
    return effect ? paint_text(view,position,layout,options,effect,true,false,0,NULL,NULL) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_text_effect_paint_owner(const ArgandSurfaceView *view, ArgandCellPoint position,
                                            const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                            const ArgandTextEffect *effect, ArgandOwnerToken owner)
{
    return effect ? paint_text(view,position,layout,options,effect,true,true,owner,NULL,NULL) : ARGAND_RESULT_INVALID_ARGUMENT;
}
