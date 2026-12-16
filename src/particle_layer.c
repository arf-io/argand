#include "particle_internal.h"

#include <math.h>

ARGAND_DECLARE_ALIGNMENT(ArgandParticlePrimitive);

struct ArgandParticleSink {
    const ArgandAllocator *allocator;
    ArgandParticlePrimitive *items;
    size_t count, capacity, limit;
    bool overflow;
};

ArgandParticleLayerPaint argand_particle_layer_paint_default(void)
{
    return (ArgandParticleLayerPaint){.weight=1,.passes=1};
}

static bool finite3(const double v[3])
{
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

ArgandResult argand_particle_sink_add(ArgandParticleSink *sink, const ArgandParticlePrimitive *primitive)
{
    if (!sink || !primitive || primitive->kind < ARGAND_PARTICLE_PRIMITIVE_POINT ||
        primitive->kind > ARGAND_PARTICLE_PRIMITIVE_SEGMENT || !finite3(primitive->from) ||
        (primitive->kind == ARGAND_PARTICLE_PRIMITIVE_SEGMENT && !finite3(primitive->to)) ||
        !isfinite(primitive->opacity) || !isfinite(primitive->tone) || primitive->scalar > 0x10ffff ||
        (primitive->scalar >= 0xd800 && primitive->scalar <= 0xdfff))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (sink->count == sink->limit) {
        sink->overflow = true;
        return ARGAND_RESULT_OUT_OF_RANGE;
    }
    if (sink->count == sink->capacity) {
        size_t grown = sink->capacity ? sink->capacity*2 : 256;
        if (grown > sink->limit) grown = sink->limit;
        ArgandParticlePrimitive *items = argand_allocate(sink->allocator,grown*sizeof(*items),ARGAND_ALIGNMENT(ArgandParticlePrimitive));
        if (!items) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < sink->count; ++i) items[i] = sink->items[i];
        if (sink->items)
            argand_release(sink->allocator,sink->items,sink->capacity*sizeof(*items),ARGAND_ALIGNMENT(ArgandParticlePrimitive));
        sink->items = items;
        sink->capacity = grown;
    }
    sink->items[sink->count++] = *primitive;
    return ARGAND_RESULT_OK;
}

static bool valid_paint(const ArgandParticleLayerPaint *paint)
{
    return paint && isfinite(paint->origin_x) && isfinite(paint->origin_y) && isfinite(paint->weight) &&
           paint->passes && (paint->palette.count == 0 || paint->palette.colors) &&
           argand_mix_rules_valid(&paint->rules);
}

ArgandResult argand_particle_layer_project(const ArgandParticleLayerPaint *paint, const double local[3],
                                           bool *visible, double cell[2])
{
    if (!valid_paint(paint) || !local || !visible || !cell || !finite3(local)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (paint->projector.project) {
        double out[2];
        const bool shown = paint->projector.project(paint->projector.context,local,out);
        if (shown && (!isfinite(out[0]) || !isfinite(out[1]))) return ARGAND_RESULT_OUT_OF_RANGE;
        *visible = shown;
        if (shown) {
            cell[0] = out[0];
            cell[1] = out[1];
        }
        return ARGAND_RESULT_OK;
    }
    cell[0] = paint->origin_x+local[0];
    cell[1] = paint->origin_y+local[1];
    *visible = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_layer_ink(const ArgandParticleLayerPaint *paint, const ArgandParticleEmitterOptions *options,
                                       double tone, ArgandRgba *out)
{
    if (!valid_paint(paint) || !out || !isfinite(tone)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (paint->shader.shade) {
        *out = paint->shader.shade(paint->shader.context,tone);
        return ARGAND_RESULT_OK;
    }
    if (paint->palette.count) {
        const double rounded = floor(tone+.5);
        if (fabs(rounded) > 9007199254740992.0) return ARGAND_RESULT_OUT_OF_RANGE;
        const double count = (double)paint->palette.count;
        double index = fmod(rounded,count);
        if (index < 0) index += count;
        *out = paint->palette.colors[(size_t)index];
        return ARGAND_RESULT_OK;
    }
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = options->birth_color;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_primitive(const ArgandParticleLayerPaint *paint, const ArgandParticleEmitterOptions *options,
                                    ArgandCellLayer *layer, const ArgandParticlePrimitive *primitive)
{
    ArgandRgba ink;
    ArgandResult result = argand_particle_layer_ink(paint,options,primitive->tone,&ink);
    if (result != ARGAND_RESULT_OK) return result;
    const double alpha = primitive->opacity*paint->weight;
    double a[2];
    bool visible;
    result = argand_particle_layer_project(paint,primitive->from,&visible,a);
    if (result != ARGAND_RESULT_OK || !visible) return result;
    if (primitive->kind == ARGAND_PARTICLE_PRIMITIVE_POINT) {
        const double x = floor(a[0]), y = floor(a[1]);
        if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX) return ARGAND_RESULT_OK;
        return argand_cell_layer_glyph(layer,(ArgandCellPoint){(int32_t)x,(int32_t)y},primitive->scalar,ink,alpha,
                                       paint->rules);
    }
    double b[2];
    result = argand_particle_layer_project(paint,primitive->to,&visible,b);
    if (result != ARGAND_RESULT_OK || !visible) return result;
    return argand_cell_layer_line(layer,a[0],a[1],b[0],b[1],ink,alpha,paint->rules);
}

static ArgandResult collect(const ArgandParticleEmitter *emitter, ArgandTimeUs now, ArgandParticleSink *sink)
{
    const ArgandParticleProgram *program = emitter->options.program;
    const ArgandParticleContext context = {.options=&emitter->options,.now=now};
    if (program && program->emit_shared) {
        const ArgandResult result = program->emit_shared(program->context,&context,sink);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (emitter->states) {
        ArgandParticleContext at = context;
        at.step = emitter->step;
        for (uint32_t slot = 0; slot < emitter->options.capacity; ++slot) {
            if (!emitter->used[slot]) continue;
            const ArgandParticleState *state = &emitter->states[slot];
            const uint32_t rate = emitter->options.stepping.rate;
            const uint64_t birth = emitter->step-argand_particle_steps(emitter->step,state->born_step);
            const ArgandTimeUs born = birth/rate*1000000+birth%rate*1000000/rate;
            const ArgandParticleSample sample = {.id=state->ordinal,.born_us=born,.age_us=now > born ? now-born : 0,
                .lifetime_us=(ArgandTimeUs)state->life_steps*1000000/rate,
                .position={state->position[0],state->position[1]},.velocity={state->velocity[0],state->velocity[1]},
                .color=emitter->options.birth_color,.depth=state->position[2],.opacity=1};
            at.state = state;
            ArgandResult result;
            if (program && program->emit) result = program->emit(program->context,&at,&sample,sink);
            else {
                const ArgandParticlePrimitive point = {.kind=ARGAND_PARTICLE_PRIMITIVE_POINT,.pass=0,
                    .from={state->position[0],state->position[1],state->position[2]},.to={0,0,0},.opacity=1,.tone=0,.scalar='*'};
                result = argand_particle_sink_add(sink,&point);
            }
            if (result != ARGAND_RESULT_OK) return result;
        }
        return ARGAND_RESULT_OK;
    }
    const ArgandParticleRangeId range = argand_particle_recent(emitter,now);
    for (size_t i = 0; i < range.count; ++i) {
        const uint64_t id = range.first+i;
        ArgandParticleAge age;
        if (!argand_particle_alive(emitter,id,now,&age)) continue;
        ArgandParticleSample sample;
        bool live;
        ArgandResult result = argand_particle_evaluate(emitter,id,age,now,false,&sample,&live);
        if (result != ARGAND_RESULT_OK) return result;
        if (!live) continue;
        if (program && program->emit) result = program->emit(program->context,&context,&sample,sink);
        else {
            const ArgandParticlePrimitive point = {.kind=ARGAND_PARTICLE_PRIMITIVE_POINT,.pass=0,
                .from={sample.position.x,sample.position.y,sample.depth},.to={0,0,0},.opacity=sample.opacity,.tone=sample.tone,
                .scalar=sample.scalar ? sample.scalar : '*'};
            result = argand_particle_sink_add(sink,&point);
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_paint(const ArgandParticleEmitter *emitter, ArgandTimeUs now, ArgandCellLayer *layer,
                                           const ArgandParticleLayerPaint *options)
{
    if (!emitter || !layer || !valid_paint(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandParticleSink sink = {&emitter->allocator,NULL,0,0,options->primitive_limit ? options->primitive_limit : 65536,false};
    ArgandResult result = collect(emitter,now,&sink);
    if (result == ARGAND_RESULT_OK && sink.overflow) result = ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandParticleProgram *program = emitter->options.program;
    const ArgandParticleContext context = {.options=&emitter->options,.now=now};
    for (uint32_t pass = 0; result == ARGAND_RESULT_OK && pass < options->passes; ++pass) {
        for (size_t i = 0; result == ARGAND_RESULT_OK && i < sink.count; ++i)
            if (sink.items[i].pass == pass) result = paint_primitive(options,&emitter->options,layer,&sink.items[i]);
        if (result == ARGAND_RESULT_OK && program && program->paint)
            result = program->paint(program->context,&context,pass,layer,options);
    }
    if (sink.items)
        argand_release(sink.allocator,sink.items,sink.capacity*sizeof(*sink.items),ARGAND_ALIGNMENT(ArgandParticlePrimitive));
    return result;
}
