#include "particle_internal.h"

#include "controls_internal.h"
#include "fp_environment_internal.h"
#include "reading_internal.h"

#include <math.h>
#include <string.h>

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

typedef struct ParticleView {
    ArgandParticleEmitter emitter;
    ArgandParticlePaintOptions paint;
    char *glyph;                       /* glyph_bytes of it, from the allocator; paint.glyph points here. */
    size_t glyph_bytes;
    ArgandCellSize preferred;
    ArgandTimeUs frame_interval, now;
    ArgandMotionPolicy motion;
} ParticleView;

ARGAND_DECLARE_ALIGNMENT(ParticleView);

ArgandParticlePaintOptions argand_particle_paint_options_default(void)
{
    return (ArgandParticlePaintOptions){.glyph={"·",2},.width={ARGAND_WIDTH_ONE,ARGAND_WIDTH_TWO},.trail_opacity=.35};
}

ArgandParticleViewOptions argand_particle_view_options_default(void)
{
    return (ArgandParticleViewOptions){.emitter=argand_particle_emitter_options_default(),
                                       .paint=argand_particle_paint_options_default(),.preferred={32,9}};
}

ArgandResult argand_particle_paint_validate(const ArgandParticlePaintOptions *options)
{
    if (!options || !options->glyph.count || !options->glyph.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const bool valid_opacity = options->trail_opacity >= 0 && options->trail_opacity <= 1;
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!valid_opacity) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->glyph.count > (options->max_glyph_bytes ? options->max_glyph_bytes : ARGAND_PARTICLE_MAX_GLYPH_BYTES))
        return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult trail = argand_particle_trail_validate(options->trail);
    if (trail != ARGAND_RESULT_OK) return trail;
    return argand_particle_glyph_validate(options->glyph,options->width);
}

ArgandResult argand_particle_glyph_validate(ArgandByteView glyph, ArgandWidthPolicy width)
{
    if (!glyph.count || !glyph.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandGlyphMetrics metrics;
    const ArgandResult result = argand_glyph_measure(glyph,width,&metrics);
    if (result != ARGAND_RESULT_OK) return result;
    if (metrics.columns != 1 || (metrics.presentation != ARGAND_GLYPH_PRESENTATION_TEXT && metrics.presentation != ARGAND_GLYPH_PRESENTATION_EMOJI))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

static ArgandResult stamp(ArgandPaintContext *paint, ArgandCellRect clip, ArgandByteView glyph, ArgandParticleSample sample,
                          double opacity, uint32_t numerator, uint32_t denominator)
{
    if (!sample.color.alpha) return ARGAND_RESULT_OK;
    /* Sample conversion is pure. Restore the caller environment before
     * paint, which may invoke the caller's frame allocator. */
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const ArgandPoint point = sample.position;
    sample.color.alpha = (uint8_t)round(sample.color.alpha*opacity*numerator/denominator);
    const bool visible = sample.color.alpha && point.x >= clip.origin.x && point.y >= clip.origin.y &&
        point.x < (double)clip.origin.x+clip.size.columns && point.y < (double)clip.origin.y+clip.size.rows &&
        point.x < (double)INT32_MAX+1 && point.y < (double)INT32_MAX+1;
    ArgandCellPoint cell = {0};
    if (visible) cell = (ArgandCellPoint){(int32_t)floor(point.x),(int32_t)floor(point.y)};
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!visible) return ARGAND_RESULT_OK;
    return argand_paint_glyph(paint,cell,glyph,1,(ArgandCellStyle){.foreground=sample.color});
}

static ArgandResult draw_particles(const ArgandParticleEmitter *emitter, ArgandPaintContext *paint, ArgandTimeUs now,
                                   ArgandMotionPolicy motion, const ArgandParticlePaintOptions *options)
{
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    ArgandParticleEmitter stationary;
    if (motion == ARGAND_MOTION_REDUCED) {
        stationary = *emitter;
        stationary.motion.sway_period_us = 0;
        emitter = &stationary;
    }
    const ArgandParticleRangeId range = argand_particle_recent(emitter,now);
    for (size_t i = 0; i < range.count; ++i) {
        const uint64_t id = range.first+i;
        ArgandParticleAge age;
        if (!argand_particle_alive(emitter,id,now,&age)) continue;
        if (motion == ARGAND_MOTION_REDUCED) age.age = 0;
        /* Below this cutoff even the largest alpha rounds to zero. */
        const uint32_t length = options->trail_opacity >= 1.0/1024 ?
                                argand_particle_trail_count(age,options->trail) : 0;
        for (uint32_t j = 0; j < length; ++j) {
            ArgandParticleAge earlier = age;
            earlier.age -= (length-j)*options->trail.spacing_us;
            ArgandParticleSample sample;
            bool live;
            ArgandResult result = argand_particle_evaluate(emitter,id,earlier,now-(length-j)*options->trail.spacing_us,
                                                           true,&sample,&live);
            if (result != ARGAND_RESULT_OK) return result;
            if (!live) continue;
            result = stamp(paint,clip,options->glyph,sample,options->trail_opacity,j+1,length+1);
            if (result != ARGAND_RESULT_OK) return result;
        }
        ArgandParticleSample sample;
        bool live;
        ArgandResult result = argand_particle_evaluate(emitter,id,age,now,true,&sample,&live);
        if (result == ARGAND_RESULT_OK && live) result = stamp(paint,clip,options->glyph,sample,1,1,1);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_draw(const ArgandParticleEmitter *emitter, ArgandPaintContext *paint, ArgandTimeUs now,
                                          ArgandMotionPolicy motion, const ArgandParticlePaintOptions *options)
{
    if (!emitter || !paint || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_particle_paint_validate(options);
    return result == ARGAND_RESULT_OK ? draw_particles(emitter,paint,now,motion,options) : result;
}

static ArgandResult measure_view(const void *value, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *out)
{
    const ParticleView *view = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit(view->preferred,constraints);
    return ARGAND_RESULT_OK;
}

static ArgandResult update_view(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    ParticleView *view = value;
    view->now = info.now;
    view->motion = info.motion;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return argand_particle_emitter_deadline(&view->emitter,view->now,view->motion,view->frame_interval,&reply->next);
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)assigned;
    const ParticleView *view = value;
    return draw_particles(&view->emitter,paint,view->now,view->motion,&view->paint);
}

static void dispose_view(void *value)
{
    ParticleView *view = value;
    const ArgandAllocator allocator = view->emitter.allocator;
    if (view->glyph) argand_release(&allocator,view->glyph,view->glyph_bytes,1);
    argand_release(&allocator,view,sizeof(*view),ARGAND_ALIGNMENT(ParticleView));
}

static const ArgandComponentOps view_ops = {
    .measure=measure_view,.layout=argand_control_leaf,.update=update_view,.paint=paint_view,.event=NULL,.dispose=dispose_view
};

static ArgandResult validate_view(const ArgandParticleViewOptions *options, const ArgandParticleEffectMotion *motion)
{
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->emitter.stepping.rate) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_particle_options_validate(&options->emitter);
    if (result == ARGAND_RESULT_OK && motion) result = argand_particle_effect_motion_validate(motion);
    return result == ARGAND_RESULT_OK ? argand_particle_paint_validate(&options->paint) : result;
}

/* The glyph is copied first, as it may be the view's own: nothing changes when that fails. */
static ArgandResult copy_options(ParticleView *view, const ArgandParticleViewOptions *options,
                                 const ArgandParticleEffectMotion *motion)
{
    const size_t bytes = options->paint.glyph.count;
    char *glyph = argand_allocate(&view->emitter.allocator,bytes,1);
    if (!glyph) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(glyph,options->paint.glyph.data,bytes);
    if (view->glyph) argand_release(&view->emitter.allocator,view->glyph,view->glyph_bytes,1);
    view->glyph = glyph;
    view->glyph_bytes = bytes;
    view->emitter.options = options->emitter;
    view->emitter.motion = motion ? *motion : (ArgandParticleEffectMotion){0};
    view->paint = options->paint;
    view->paint.glyph.data = view->glyph;
    view->preferred = options->preferred;
    view->frame_interval = options->frame_interval_us;
    return ARGAND_RESULT_OK;
}

static ArgandResult mount_view(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandParticleViewOptions *options, const ArgandParticleEffectMotion *motion,
                               ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    result = validate_view(options,motion);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ParticleView *view = argand_allocate(&tree->allocator,sizeof(*view),ARGAND_ALIGNMENT(ParticleView));
    tree->busy = false;
    if (!view) return ARGAND_RESULT_ALLOCATION_FAILED;
    *view = (ParticleView){.emitter={.allocator=tree->allocator},.now=tree->watermark,.motion=ARGAND_MOTION_FULL};
    tree->busy = true;
    result = copy_options(view,options,motion);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,parent,&view_ops,view,mount,out);
    if (result == ARGAND_RESULT_OK) argand_tree_describes(tree, *out, argand_reading_drawing);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_view(view);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_particle_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                        const ArgandParticleViewOptions *options, ArgandNodeId *out)
{
    return mount_view(tree,parent,mount,options,NULL,out);
}

ArgandResult argand_particle_effect_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                          const ArgandParticleEffectOptions *options, ArgandNodeId *out)
{
    return mount_view(tree,parent,mount,options ? &options->view : NULL,options ? &options->motion : NULL,out);
}

static ArgandResult set_view(ArgandTree *tree, ArgandNodeId node, const ArgandParticleViewOptions *options,
                             const ArgandParticleEffectMotion *motion)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult result = argand_control_lookup(tree,node,&view_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    result = validate_view(options,motion);
    if (result != ARGAND_RESULT_OK) return result;
    ParticleView *view = state;
    tree->busy = true;
    result = copy_options(view,options,motion);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    view->now = tree->watermark;
    tree->nodes[node.slot].deadline = (ArgandDeadline){.scheduled=true,.at=view->now};
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandParticleViewOptions *options)
{
    return set_view(tree,node,options,NULL);
}

ArgandResult argand_particle_effect_set(ArgandTree *tree, ArgandNodeId node, const ArgandParticleEffectOptions *options)
{
    return set_view(tree,node,options ? &options->view : NULL,options ? &options->motion : NULL);
}
