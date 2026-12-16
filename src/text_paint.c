#include "cell_fit_internal.h"
#include "text_paint_internal.h"

#include "color_internal.h"
#include "frame_internal.h"
#include "text_effect_internal.h"

#include <math.h>
#include "argand_math.h"

static ArgandTextPaintStyle text_style(const ArgandTextPaintOptions *options, ArgandClusterView cluster)
{
    if (cluster.id) {
        for (size_t i = options->count; i-- > 0;) {
            const ArgandTextPaintSpan span = options->spans[i];
            if (cluster.source.begin >= span.source.begin && cluster.source.begin < span.source.end)
                return span.style;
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

    ArgandTextPaintStyle style = text_style(draw->options,cluster);
    if (draw->resolve_style) {
        const ArgandResult result = draw->resolve_style(draw->style_context, cluster, &style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (draw->force_owner) style.owner = draw->owner;
    ArgandCellStyle color;
    ArgandResult result = paint_style(style,cluster,draw->options,elapsed,&color);
    if (pose.recolor) color = pose.color;
    if (result == ARGAND_RESULT_OK && draw->effect) result = argand_text_effect_color(draw->effect->effect,&color,&pose,opacity);
    const bool flatten = draw->effect && draw->effect->effect->ink == ARGAND_TEXT_INK_FLATTEN;
    if (result != ARGAND_RESULT_OK || (!color.foreground.alpha && !color.background.alpha)) return result;
    if (draw->stage_frame && !draw->staged) {
        result = argand_frame_stage(draw->target->frame,&draw->stage);
        if (result != ARGAND_RESULT_OK) return result;
        draw->staged = true;
        draw->view.frame = &draw->stage;
    }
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
            result = draw_cluster(draw,entry->cluster,entry->tab,echo,elapsed,opacity);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_pass(TextDrawing *draw, ArgandTimeUs elapsed, uint32_t trail, double opacity)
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
        result = draw_cluster(draw,cluster,tab,pose,elapsed,pose.opacity * opacity);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_trails(TextDrawing *draw)
{
    const EffectWork *work = draw->effect;
    const ArgandTextTrails trails = work->effect->trails;
    const ArgandTimeUs elapsed = draw->options->elapsed_us;
    if (trails.mode != ARGAND_TEXT_TRAIL_HISTORY || !trails.count || !trails.decay ||
        draw->options->motion == ARGAND_MOTION_REDUCED ||
        !work->last_end || elapsed < work->first_start) return ARGAND_RESULT_OK;
    const uint64_t oldest = (elapsed-work->first_start) / trails.spacing_us;
    const uint64_t newest = elapsed >= work->last_end ? (elapsed-work->last_end) / trails.spacing_us + 1 : 1;
    uint64_t n = oldest < trails.count ? oldest : trails.count;
    for (; n >= newest; --n) {
        const double opacity = argand_pow(trails.decay,(double)n);
        if (!opacity) continue;
        const ArgandResult result = draw_pass(draw,elapsed-n*trails.spacing_us,(uint32_t)n,opacity);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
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
    const ArgandByteView source = argand_text_layout_source(layout);
    for (size_t i = 0; i < options->count; ++i) {
        const ArgandByteSpan span = options->spans[i].source;
        if (span.begin > span.end || span.end > source.count) return ARGAND_RESULT_OUT_OF_RANGE;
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
        .resolve_style=resolve_style,.style_context=style_context};
    draw.view.bounds.origin = (ArgandCellPoint){0};
    if (effect) result = argand_text_effect_prepare(&view->frame->allocator,layout,effect,&work);
    if (result == ARGAND_RESULT_OK && clip.size.columns && clip.size.rows) {
        if (effect) result = draw_trails(&draw);
        if (result == ARGAND_RESULT_OK) result = draw_pass(&draw,options->elapsed_us,0,1);
    }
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
