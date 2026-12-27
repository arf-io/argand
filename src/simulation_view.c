/* The simulation scene object: its definition, reconciliation by id,
 * fixed steps in a stated order and its weather program. */
#include "simulation_view_internal.h"
#include "argand_math.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

ARGAND_DECLARE_ALIGNMENT(ArgandSimulation);

/* ---- Definitions ------------------------------------------------------ */

static void *dup(const ArgandAllocator *a, const void *from, size_t count, size_t size, ArgandResult *r)
{
    if (*r || !count) return NULL;
    if (count > SIZE_MAX/size) { *r = ARGAND_RESULT_OUT_OF_RANGE; return NULL; }
    void *to = argand_heap_alloc(a,count*size);
    if (!to) { *r = ARGAND_RESULT_ALLOCATION_FAILED; return NULL; }
    memcpy(to,from,count*size);
    return to;
}

static void def_free(const ArgandAllocator *a, SimDefinition *d)
{
    void *arrays[] = {d->environment,d->triangles,d->surfaces,d->waves,d->thickness,d->changes,d->flows,d->stages,
                      d->rates,d->sinks,d->bodies,d->hulls,d->hull_vertices,d->hull_triangles,d->emitters,d->colliders};
    for (size_t i = 0; i < sizeof arrays/sizeof *arrays; ++i) argand_heap_free(a,arrays[i]);
    memset(d,0,sizeof(*d));
}

static bool finite3(ArgandVec3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }
static bool valid_sampling(ArgandGlyphStyle m) { return argand_sampling_valid(m); }

/* A limit as set, or its stock value. */
static uint32_t most(uint32_t set, uint32_t stock) { return set ? set : stock; }

/* Past a limit of the definition's (OUT_OF_RANGE), checked before anything else is. */
static bool past_limits(const ArgandSimulationOptions *o)
{
    const ArgandSimLimits *l = &o->limits;
    const uint32_t deposits = most(l->max_deposits, ARGAND_DEPOSIT_MAX);
    if (o->triangle_count > most(l->max_triangles, ARGAND_SIM_MAX_TRIANGLES) || o->flow_count > most(l->max_flows, ARGAND_SIM_MAX_FLOWS) ||
        o->sink_count > most(l->max_sinks, ARGAND_SIM_MAX_SINKS) || o->particle_capacity > most(l->max_particles, ARGAND_SIM_MAX_PARTICLES) ||
        o->deposit_capacity > deposits || o->tile_capacity > deposits || o->body_count > most(l->max_bodies, ARGAND_SIM_MAX_BODIES)) return true;
    for (size_t i = 0; i < o->flow_count; ++i) if (o->flows[i].rate_count > most(l->max_rates, ARGAND_SIM_MAX_RATES)) return true;
    for (size_t i = 0; i < o->body_count; ++i) {
        const ArgandSimHull *h = o->bodies[i].hull;
        if (h && (h->vertex_count > most(l->max_hull_vertices, ARGAND_HULL_MAX_VERTICES) ||
                  h->triangle_count > most(l->max_hull_triangles, ARGAND_HULL_MAX_TRIANGLES))) return true;
    }
    for (size_t i = 0; i < o->surface_count; ++i) if (o->surfaces[i].wave_count > most(l->max_waves, ARGAND_WATER_MAX_WAVES)) return true;
    for (size_t i = 0; i < o->thickness_count; ++i) if (o->thickness[i].change_count > most(l->max_changes, ARGAND_SIM_MAX_CHANGES)) return true;
    for (size_t i = 0; i < o->emitter_count; ++i) if (o->emitters[i].collider_count > most(l->max_colliders, ARGAND_SIM_MAX_COLLIDERS)) return true;
    return false;
}

static ArgandResult validate(const ArgandSimulationOptions *o)
{
    if (!o) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((o->triangle_count && !o->triangles) || (o->surface_count && !o->surfaces) ||
        (o->thickness_count && !o->thickness) || (o->flow_count && !o->flows) || (o->sink_count && !o->sinks) ||
        (o->body_count && !o->bodies) || (o->emitter_count && !o->emitters) ||
        (o->environment_count && !o->environment)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->surface_count > ARGAND_SIM_MAX_SURFACES ||
        o->emitter_count > ARGAND_SIM_MAX_EMITTERS || o->thickness_count > ARGAND_SIM_MAX_SURFACES || past_limits(o))
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (!argand_math_valid(&o->math) || !argand_math_valid(&o->wave_math) || !valid_sampling(o->sampling) ||
        !valid_sampling(o->mesh_sampling) || !valid_sampling(o->floor.sampling) || !isfinite(o->quantum) ||
        o->quantum < 0 || !isfinite(o->limit) || o->limit < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < o->triangle_count; ++i) {
        const ArgandSimTriangle *t = &o->triangles[i];
        if (!finite3(t->vertices[0]) || !finite3(t->vertices[1]) || !finite3(t->vertices[2]) || !isfinite(t->alpha) ||
            t->surface > ARGAND_SIM_MAX_SURFACES) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->surface_count; ++i) {
        const ArgandSimSurface *q = &o->surfaces[i];
        if (!q->id || q->id > ARGAND_SIM_MAX_SURFACES || (q->wave_count && !q->waves)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) if (o->surfaces[j].id == q->id) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (q->flow && !(q->reference_flux > 0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->flow_count; ++i) {
        const ArgandSimFlow *f = &o->flows[i];
        if (!f->id || (f->stage_count && !f->stages) || f->stage_count > ARGAND_FLOW_MAX_STAGES - 1 ||
            (f->rate_count && !f->rates)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) if (o->flows[j].id == f->id) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t k = 1; k < f->rate_count; ++k) if (f->rates[k].at_us <= f->rates[k-1].at_us) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->surface_count; ++i) {
        const ArgandSimSurface *q = &o->surfaces[i];
        if (!q->flow) continue;
        size_t k = 0;
        while (k < o->flow_count && o->flows[k].id != q->flow) ++k;
        if (k == o->flow_count || q->flow_stage >= o->flows[k].stage_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->thickness_count; ++i) {
        const ArgandSimThickness *v = &o->thickness[i];
        size_t k = 0;
        while (k < o->surface_count && o->surfaces[k].id != v->surface) ++k;
        if (k == o->surface_count || !o->surfaces[k].flow || (v->change_count && !v->changes)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) if (o->thickness[j].surface == v->surface) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->sink_count; ++i) {
        const ArgandSimSink *k = &o->sinks[i];
        bool surface = false, flow = false;
        for (size_t j = 0; j < o->surface_count; ++j) surface |= o->surfaces[j].id == k->surface;
        for (size_t j = 0; j < o->flow_count; ++j) flow |= o->flows[j].id == k->flow;
        if (!surface || !flow || !(k->fraction > 0 && k->fraction <= 1) || !(k->capacity > 0))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) if (o->sinks[j].surface == k->surface) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->body_count; ++i) {
        const ArgandSimBody *b = &o->bodies[i];
        if (!b->id || !finite3(b->position) || !finite3(b->velocity)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) if (o->bodies[j].id == b->id) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (b->hull && (!b->hull->vertices || !b->hull->triangles)) return ARGAND_RESULT_INVALID_ARGUMENT;
        /* A hull turns by torque over inertia: an axis of none cannot be stepped. */
        if (b->hull && (!finite3(b->hull->inertia) || !(b->hull->inertia.x > 0) || !(b->hull->inertia.y > 0) ||
                        !(b->hull->inertia.z > 0))) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < o->emitter_count; ++i) {
        const ArgandSimEmitter *e = &o->emitters[i];
        if (!e->id || e->shape > ARGAND_SIM_SHAPE_ELLIPSOID || e->contact > ARGAND_SIM_CONTACT_SPLASH ||
            e->ending > ARGAND_SIM_ENDING_DISPERSE || (e->collider_count && !e->colliders) || !valid_sampling(e->sampling) || !isfinite(e->rate) ||
            e->rate < 0 || (e->rate > 0 && e->count) || e->life_max_us < e->life_min_us || e->size_max < e->size_min ||
            (e->spray_flow && !(e->particle_volume > 0))) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) if (o->emitters[j].id == e->id) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (e->spray_flow) {
            bool flow = false;
            for (size_t j = 0; j < o->flow_count; ++j) flow |= o->flows[j].id == e->spray_flow;
            if (!flow) return ARGAND_RESULT_INVALID_ARGUMENT;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult def_copy(const ArgandAllocator *a, const ArgandSimulationOptions *o, SimDefinition *d)
{
    memset(d,0,sizeof(*d));
    ArgandResult r = validate(o);
    if (r) return r;
    d->o = *o;
    size_t waves = 0, changes = 0, stages = 0, rates = 0, hulls = 0, vertices = 0, faces = 0, colliders = 0;
    for (size_t i = 0; i < o->surface_count; ++i) waves += o->surfaces[i].wave_count;
    for (size_t i = 0; i < o->thickness_count; ++i) changes += o->thickness[i].change_count;
    for (size_t i = 0; i < o->flow_count; ++i) { stages += o->flows[i].stage_count; rates += o->flows[i].rate_count; }
    for (size_t i = 0; i < o->body_count; ++i)
        if (o->bodies[i].hull) {
            ++hulls;
            vertices += o->bodies[i].hull->vertex_count;
            faces += o->bodies[i].hull->triangle_count;
        }
    for (size_t i = 0; i < o->emitter_count; ++i) colliders += o->emitters[i].collider_count;
    d->environment = dup(a,o->environment,o->environment_count,sizeof(ArgandBackdropLayer),&r);
    d->triangles = dup(a,o->triangles,o->triangle_count,sizeof(ArgandSimTriangle),&r);
    d->surfaces = dup(a,o->surfaces,o->surface_count,sizeof(ArgandSimSurface),&r);
    d->thickness = dup(a,o->thickness,o->thickness_count,sizeof(ArgandSimThickness),&r);
    d->flows = dup(a,o->flows,o->flow_count,sizeof(ArgandSimFlow),&r);
    d->sinks = dup(a,o->sinks,o->sink_count,sizeof(ArgandSimSink),&r);
    d->bodies = dup(a,o->bodies,o->body_count,sizeof(ArgandSimBody),&r);
    d->emitters = dup(a,o->emitters,o->emitter_count,sizeof(ArgandSimEmitter),&r);
    if (!r && waves && !(d->waves = argand_heap_alloc(a,waves*sizeof(ArgandAngularWave)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && changes && !(d->changes = argand_heap_alloc(a,changes*sizeof(ArgandSimSectionChange)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && stages && !(d->stages = argand_heap_alloc(a,stages*sizeof(ArgandFlowStage)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && rates && !(d->rates = argand_heap_alloc(a,rates*sizeof(ArgandSimRate)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && hulls && !(d->hulls = argand_heap_alloc(a,hulls*sizeof(ArgandSimHull)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && vertices && !(d->hull_vertices = argand_heap_alloc(a,vertices*sizeof(ArgandVec3)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && faces && !(d->hull_triangles = argand_heap_alloc(a,faces*sizeof(ArgandHullTriangle)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && colliders && !(d->colliders = argand_heap_alloc(a,colliders*sizeof(uint32_t)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (r) { def_free(a,d); return r; }
    size_t at = 0;
    for (size_t i = 0; i < o->surface_count; ++i) {
        const size_t n = o->surfaces[i].wave_count;
        if (n) memcpy(d->waves+at,o->surfaces[i].waves,n*sizeof(ArgandAngularWave));
        d->surfaces[i].waves = n ? d->waves+at : NULL;
        at += n;
    }
    at = 0;
    for (size_t i = 0; i < o->thickness_count; ++i) {
        const size_t n = o->thickness[i].change_count;
        if (n) memcpy(d->changes+at,o->thickness[i].changes,n*sizeof(ArgandSimSectionChange));
        d->thickness[i].changes = n ? d->changes+at : NULL;
        at += n;
    }
    size_t sa = 0, ra = 0;
    for (size_t i = 0; i < o->flow_count; ++i) {
        const size_t ns = o->flows[i].stage_count, nr = o->flows[i].rate_count;
        if (ns) memcpy(d->stages+sa,o->flows[i].stages,ns*sizeof(ArgandFlowStage));
        if (nr) memcpy(d->rates+ra,o->flows[i].rates,nr*sizeof(ArgandSimRate));
        d->flows[i].stages = ns ? d->stages+sa : NULL;
        d->flows[i].rates = nr ? d->rates+ra : NULL;
        sa += ns;
        ra += nr;
    }
    size_t h = 0, va = 0, fa = 0;
    for (size_t i = 0; i < o->body_count; ++i) {
        if (!o->bodies[i].hull) continue;
        const ArgandSimHull *src = o->bodies[i].hull;
        d->hulls[h] = *src;
        if (src->vertex_count) memcpy(d->hull_vertices+va,src->vertices,src->vertex_count*sizeof(ArgandVec3));
        if (src->triangle_count) memcpy(d->hull_triangles+fa,src->triangles,src->triangle_count*sizeof(ArgandHullTriangle));
        d->hulls[h].vertices = src->vertex_count ? d->hull_vertices+va : NULL;
        d->hulls[h].triangles = src->triangle_count ? d->hull_triangles+fa : NULL;
        d->bodies[i].hull = &d->hulls[h++];
        va += src->vertex_count;
        fa += src->triangle_count;
    }
    at = 0;
    for (size_t i = 0; i < o->emitter_count; ++i) {
        const size_t n = o->emitters[i].collider_count;
        if (n) memcpy(d->colliders+at,o->emitters[i].colliders,n*sizeof(uint32_t));
        d->emitters[i].colliders = n ? d->colliders+at : NULL;
        at += n;
    }
    d->o.environment = d->environment;
    d->o.triangles = d->triangles;
    d->o.surfaces = d->surfaces;
    d->o.thickness = d->thickness;
    d->o.flows = d->flows;
    d->o.sinks = d->sinks;
    d->o.bodies = d->bodies;
    d->o.emitters = d->emitters;
    return ARGAND_RESULT_OK;
}

/* ---- Lookups ---------------------------------------------------------- */

const ArgandSimSurface *sim_surface(const ArgandSimulation *s, uint32_t id)
{
    return id && id <= ARGAND_SIM_MAX_SURFACES && s->surfaces[id].used ? &s->def.surfaces[s->surfaces[id].index] : NULL;
}

const ArgandSimFlow *sim_flow(const ArgandSimulation *s, uint32_t id)
{
    for (size_t i = 0; i < s->def.o.flow_count; ++i) if (s->def.flows[i].id == id) return &s->def.flows[i];
    return NULL;
}

const ArgandSimSink *sim_sink(const ArgandSimulation *s, uint32_t surface)
{
    for (size_t i = 0; i < s->def.o.sink_count; ++i) if (s->def.sinks[i].surface == surface) return &s->def.sinks[i];
    return NULL;
}

/* The flow's rate history as inputs, with extra stages appended. A history of up to the stock length is staged on the
 * stack, as a frame samples a flow several times. */
static ArgandResult flow_sample(const ArgandSimulation *s, const ArgandSimFlow *f, const ArgandFlowStage *extra, size_t extra_count, ArgandTimeUs t,
                                FlowSampleFixed *out)
{
    ArgandFlowStage stages[ARGAND_FLOW_MAX_STAGES];
    ArgandFlowInput local[ARGAND_SIM_MAX_RATES], *inputs = local;
    if (f->stage_count+extra_count > ARGAND_FLOW_MAX_STAGES || f->rate_count > SIZE_MAX/sizeof(*inputs)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (f->rate_count > ARGAND_SIM_MAX_RATES && !(inputs = argand_heap_alloc(&s->allocator,f->rate_count*sizeof(*inputs))))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    if (f->stage_count) memcpy(stages,f->stages,f->stage_count*sizeof(ArgandFlowStage));
    if (extra_count) memcpy(stages+f->stage_count,extra,extra_count*sizeof(ArgandFlowStage));
    for (size_t k = 0; k < f->rate_count; ++k)
        inputs[k] = (ArgandFlowInput){.begin_us=f->rates[k].at_us,.end_us=k+1 < f->rate_count ? f->rates[k+1].at_us : UINT64_MAX,
                                      .rate=f->rates[k].rate};
    const ArgandFlow flow = {.stages=stages,.stage_count=f->stage_count+extra_count,.inputs=inputs,.input_count=f->rate_count,
                             .method=f->method,.series_terms=f->series_terms,.scaling_norm=f->scaling_norm};
    const ArgandResult r = argand_flow_sample_fixed_(&flow,t,out);
    if (inputs != local) argand_heap_free(&s->allocator,inputs);
    return r;
}

ArgandResult sim_flow_at(const ArgandSimulation *s, const ArgandSimFlow *flow, ArgandTimeUs t, FlowSampleFixed *out)
{
    return flow_sample(s,flow,NULL,0,t,out);
}

/* A sink: received from creation, stored through a reservoir
 * of the evaporation time less what was stored at creation, decayed. */
static ArgandResult sink_raw(const ArgandSimulation *s, const ArgandSimSink *k, const ArgandSimFlow *f, ArgandTimeUs t, double *received,
                             double *stored)
{
    FlowSampleFixed sample;
    const ArgandFlowStage evaporation = {.transit_us=0,.residence_us=k->evaporation_us};
    ArgandResult r = flow_sample(s,f,&evaporation,k->evaporation_us ? 1 : 0,t,&sample);
    if (r) return r;
    *received = sample.ports[f->stage_count].volume;
    *stored = k->evaporation_us ? sample.retained[f->stage_count] : *received;
    return ARGAND_RESULT_OK;
}

ArgandResult sim_sink_at(const ArgandSimulation *s, const ArgandSimSink *k, ArgandTimeUs t, double out[3])
{
    const ArgandSimFlow *f = sim_flow(s,k->flow);
    if (!f) return ARGAND_RESULT_INVALID_ARGUMENT;
    double received, stored, first_received = 0, first_stored = 0;
    ArgandResult r = sink_raw(s,k,f,t,&received,&stored);
    if (!r && k->created_us) r = sink_raw(s,k,f,k->created_us,&first_received,&first_stored);
    if (r) return r;
    if (k->created_us) {
        received = sv_clamp(received-first_received,0,1e12);
        if (k->evaporation_us) {
            /* What was stored at creation leaves through the same reservoir. */
            const ArgandSimFlow unit = {.stages=(const ArgandFlowStage[]){{.transit_us=0,.residence_us=k->evaporation_us}},.stage_count=1,
                                        .rates=(const ArgandSimRate[]){{.at_us=0,.rate=1}},.rate_count=1,.method=f->method,
                                        .series_terms=f->series_terms,.scaling_norm=f->scaling_norm};
            FlowSampleFixed decay;
            r = flow_sample(s,&unit,NULL,0,t >= k->created_us ? t-k->created_us : 0,&decay);
            if (r) return r;
            stored = sv_clamp(stored-first_stored*(1-decay.ports[1].rate),0,received);
        } else stored = received;
    }
    const double wet = stored*k->fraction/k->capacity;
    out[0] = received*k->fraction;
    out[1] = stored*k->fraction;
    out[2] = wet < 0 ? 0 : wet > 1 ? 1 : wet;
    return ARGAND_RESULT_OK;
}

ArgandResult sim_section_at(const ArgandSimulation *s, int index, ArgandTimeUs t, ArgandFlowSection *out, double *rate,
                            ArgandFlowSectionSample *sample)
{
    const ArgandSimThickness *v = &s->def.thickness[index];
    const ArgandSimSurface *q = sim_surface(s,v->surface);
    const ArgandSimFlow *f = q ? sim_flow(s,q->flow) : NULL;
    if (!f) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandFlowSection section = v->section;
    for (size_t i = 0; i < v->change_count; ++i)
        if (v->changes[i].at_us <= t) {
            if (v->changes[i].width) section.width = v->changes[i].width;
            if (v->changes[i].speed) section.speed = v->changes[i].speed;
        }
    FlowSampleFixed flow;
    ArgandResult r = sim_flow_at(s,f,t,&flow);
    if (!r && sample) r = argand_flow_section_sample(&section,flow.ports[q->flow_stage+1].rate,sample);
    if (r) return r;
    if (out) *out = section;
    if (rate) *rate = flow.ports[q->flow_stage+1].rate;
    return ARGAND_RESULT_OK;
}

/* ---- Draws ------------------------------------------------------------ */

double sim_draw(const ArgandSimulation *s, uint32_t seed, uint64_t index, uint32_t salt)
{
    const ArgandParticleRandom *random = &s->def.o.random;
    if (random->unit) {
        const double v = random->unit(random->context,seed,index,salt);
        return v >= 0 && v < 1 ? v : 0;
    }
    const ArgandParticleEmitterOptions options = {.seed=seed};
    const ArgandParticleContext at = {.options=&options};
    double v = 0;
    return argand_particle_random(&at,index,salt,&v) == ARGAND_RESULT_OK ? v : 0;
}

static double signed_draw(const ArgandSimulation *s, uint32_t seed, uint64_t index, uint32_t salt)
{
    return sim_draw(s,seed,index,salt)*2-1;
}

static ArgandVec3 draw_direction(const ArgandSimulation *s, uint32_t seed, uint64_t index)
{
    return sv_unit(&s->def.o.math,(ArgandVec3){signed_draw(s,seed,index,100),signed_draw(s,seed,index,101),
                                          signed_draw(s,seed,index,102)});
}

static double ms(const ArgandMath *m, double degrees) { return argand_math_sin(m,degrees); }
static double mc(const ArgandMath *m, double degrees) { return argand_math_cos(m,degrees); }

ArgandVec3 sim_wind(const ArgandSimulation *s, const ArgandSimEmitter *e, ArgandVec3 p, double time)
{
    const ArgandMath *m = &s->def.o.math;
    const double scale = e->wind_scale ? e->wind_scale : 12, period = e->wind_period ? e->wind_period : 6;
    const double phase = (p.x+p.z*.63)/scale*180+time/period*360;
    return sv_add(e->wind,(ArgandVec3){ms(m,phase)*e->wind_variation.x,ms(m,phase*.73+91)*e->wind_variation.y,
                                       ms(m,phase*.87-37)*e->wind_variation.z});
}

void sim_basis(const ArgandMath *math, ArgandVec3 n, ArgandVec3 *tangent, ArgandVec3 *bitangent)
{
    const ArgandVec3 reference = fabs(n.y) > .9 ? (ArgandVec3){0,0,1} : (ArgandVec3){0,1,0};
    *tangent = sv_unit(math,sv_cross(n,reference));
    *bitangent = sv_unit(math,sv_cross(n,*tangent));
}

/* ---- Mesh ------------------------------------------------------------- */

/* The triangles, with each volume's tops and walls appended in order. */
static ArgandResult build_mesh(const ArgandAllocator *a, const SimDefinition *d, SimTriangle **out, size_t *count)
{
    size_t n = d->o.triangle_count, capacity = n;
    for (size_t v = 0; v < d->o.thickness_count; ++v) {
        size_t sources = 0;
        for (size_t i = 0; i < d->o.triangle_count; ++i) sources += d->triangles[i].surface == d->thickness[v].surface;
        capacity += sources*7;
    }
    if (capacity > most(d->o.limits.max_triangles, ARGAND_SIM_MAX_TRIANGLES)) return ARGAND_RESULT_OUT_OF_RANGE;
    SimTriangle *mesh = capacity ? argand_heap_zalloc(a,capacity*sizeof(SimTriangle)) : NULL;
    if (capacity && !mesh) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; ++i) mesh[i] = (SimTriangle){.t=d->triangles[i],.thickness=-1};
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t v = 0; v < d->o.thickness_count && !r; ++v) {
        const ArgandSimThickness *t = &d->thickness[v];
        ArgandWaterTriangle sources[ARGAND_FLOW_PRISM_MAX_SOURCES];
        size_t index[ARGAND_FLOW_PRISM_MAX_SOURCES], k = 0;
        for (size_t i = 0; i < n; ++i)
            if (mesh[i].t.surface == t->surface) {
                if (k == ARGAND_FLOW_PRISM_MAX_SOURCES) { r = ARGAND_RESULT_OUT_OF_RANGE; break; }
                sources[k] = (ArgandWaterTriangle){.vertices={mesh[i].t.vertices[0],mesh[i].t.vertices[1],mesh[i].t.vertices[2]}};
                index[k++] = i;
            }
        if (r) break;
        ArgandFlowPrismFace *faces = argand_heap_alloc(a,(k*8+1)*sizeof(ArgandFlowPrismFace));
        if (!faces) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        size_t made = 0;
        r = argand_flow_prism(sources,k,t->direction,t->section.maximum_depth,faces,k*8+1,&made);
        if (!r && n+made-k > capacity) r = ARGAND_RESULT_OUT_OF_RANGE;
        for (size_t i = 0; !r && i < made; ++i) {
            const size_t slot = i < k ? index[i] : n++;
            const ArgandSimTriangle source = mesh[index[faces[i].source]].t;
            mesh[slot] = (SimTriangle){.t={.vertices={faces[i].vertices[0],faces[i].vertices[1],faces[i].vertices[2]},
                                           .color=source.color,.alpha=source.alpha,.surface=t->surface},
                                       .prism=true,.face=faces[i],.thickness=(int)v};
        }
        argand_heap_free(a,faces);
    }
    if (r) { argand_heap_free(a,mesh); return r; }
    *out = mesh;
    *count = n;
    return ARGAND_RESULT_OK;
}

static bool same_vec(ArgandVec3 a, ArgandVec3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

static bool same_mesh(const SimDefinition *a, const SimDefinition *b)
{
    if (a->o.triangle_count != b->o.triangle_count || a->o.thickness_count != b->o.thickness_count) return false;
    /* Structure padding can differ between otherwise identical definitions. */
    for (size_t i = 0; i < a->o.triangle_count; ++i) {
        const ArgandSimTriangle *x = &a->triangles[i], *y = &b->triangles[i];
        if (x->surface != y->surface || x->alpha != y->alpha ||
            x->color.red != y->color.red || x->color.green != y->color.green ||
            x->color.blue != y->color.blue || x->color.alpha != y->color.alpha) return false;
        for (size_t k = 0; k < 3; ++k) if (!same_vec(x->vertices[k],y->vertices[k])) return false;
    }
    for (size_t i = 0; i < a->o.thickness_count; ++i) {
        const ArgandSimThickness *x = &a->thickness[i], *y = &b->thickness[i];
        if (x->surface != y->surface || x->section.width != y->section.width || x->section.speed != y->section.speed ||
            x->section.maximum_depth != y->section.maximum_depth || !same_vec(x->direction,y->direction)) return false;
    }
    return true;
}

/* Each emitter collides with its surfaces' triangles, in mesh order. */
static ArgandResult build_colliders(ArgandSimulation *s, SimEmitter *e)
{
    argand_heap_free(&s->allocator,e->colliders);
    argand_heap_free(&s->allocator,e->collider_mesh);
    e->colliders = NULL;
    e->collider_mesh = NULL;
    e->collider_count = 0;
    if (!e->def.collider_count || !s->mesh_count) return ARGAND_RESULT_OK;
    e->colliders = argand_heap_alloc(&s->allocator,s->mesh_count*sizeof(ArgandSurfaceCollider));
    e->collider_mesh = argand_heap_alloc(&s->allocator,s->mesh_count*sizeof(size_t));
    if (!e->colliders || !e->collider_mesh) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t t = 0; t < s->mesh_count; ++t) {
        const uint32_t id = s->mesh[t].t.surface;
        bool listed = false;
        for (size_t k = 0; k < e->def.collider_count; ++k) listed |= e->def.colliders[k] == id;
        const ArgandSimSurface *q = sim_surface(s,id);
        if (!id || !listed || !q || q->passive) continue;
        e->colliders[e->collider_count] = (ArgandSurfaceCollider){.vertices={s->mesh[t].t.vertices[0],s->mesh[t].t.vertices[1],
                                                                             s->mesh[t].t.vertices[2]},
                                                                  .surface=id,.waves=q->wave_count ? q->waves : NULL,
                                                                  .wave_count=q->wave_count};
        e->collider_mesh[e->collider_count++] = t;
    }
    return ARGAND_RESULT_OK;
}

/* ---- The weather program ---------------------------------------------- */

static bool program_birth(void *context, uint64_t ordinal, ArgandTimeUs *time_us)
{
    const ArgandSimulation *s = context;
    if (ordinal >= s->birth_base && ordinal < s->birth_base+s->birth_count) {
        *time_us = sim_step_time(s,s->births[ordinal-s->birth_base].step);
        return true;
    }
    /* Not scheduled yet: ask again at the next step. */
    *time_us = sim_step_time(s,s->step+1);
    return true;
}

static ArgandTimeUs tail_of(const ArgandSimEmitter *e) { return e->tail_us ? e->tail_us : 3000000; }
static uint32_t cycles_of(const ArgandSimEmitter *e) { return e->cycles ? e->cycles : 1; }

static ArgandResult program_spawn(void *context, const ArgandParticleContext *at, ArgandParticleState *p)
{
    ArgandSimulation *s = context;
    (void)at;
    const SimBirth b = s->births[p->ordinal-s->birth_base];
    const SimEmitter *slot = &s->emitters[b.emitter];
    const ArgandSimEmitter *e = &slot->def;
    const uint64_t o = b.ordinal;
    const uint32_t seed = e->seed;
    const ArgandMath *m = &s->def.o.math;
    p->life_steps = (uint32_t)((e->life_min_us+(uint64_t)((double)(e->life_max_us-e->life_min_us)*sim_draw(s,seed,o,3)))*
                               s->rate/1000000);
    if (!p->life_steps) p->life_steps = 1;
    p->size = e->size_min+(e->size_max-e->size_min)*sim_draw(s,seed,o,4);
    p->angle = sim_draw(s,seed,o,5)*360;
    ArgandVec3 w = e->shape_weights;
    if (!w.x && !w.y && !w.z) w = (ArgandVec3){1,0,0};
    const double weights = w.x+w.y+w.z, pick = sim_draw(s,seed,o,50)*weights;
    const uint32_t leaf = pick < w.x ? 0 : pick < w.x+w.y ? 1 : 2;
    const ArgandVec3 x = e->extent;
    ArgandVec3 local = {signed_draw(s,seed,o,6)*x.x*.5,signed_draw(s,seed,o,7)*x.y*.5,signed_draw(s,seed,o,8)*x.z*.5};
    switch (e->shape) {
    case ARGAND_SIM_SHAPE_POINT: local = (ArgandVec3){0,0,0}; break;
    case ARGAND_SIM_SHAPE_SPHERE: {
        const ArgandVec3 d = draw_direction(s,seed,o);
        const double r = sim_draw(s,seed,o,9);
        local = (ArgandVec3){d.x*x.x*.5*r,d.y*x.y*.5*r,d.z*x.z*.5*r};
        break;
    }
    case ARGAND_SIM_SHAPE_ELLIPSOID: {
        /* Uniform azimuth and height, the radius's cube-root CDF bisected. */
        const double z = signed_draw(s,seed,o,100), theta = sim_draw(s,seed,o,101)*360;
        const double radial = argand_math_root(m,1-z*z), u = sim_draw(s,seed,o,9);
        double lo = 0, hi = 1;
        for (int k = 0; k < 32; ++k) {
            const double mid = (lo+hi)*.5;
            if (mid*mid*mid < u) lo = mid; else hi = mid;
        }
        const double radius = (lo+hi)*.5;
        local = (ArgandVec3){radial*mc(m,theta)*x.x*.5*radius,z*x.y*.5*radius,radial*ms(m,theta)*x.z*.5*radius};
        break;
    }
    case ARGAND_SIM_SHAPE_DISC:
        local = (ArgandVec3){mc(m,p->angle)*x.x*.5*argand_math_root(m,sim_draw(s,seed,o,10)),0,
                             ms(m,p->angle)*x.z*.5*argand_math_root(m,sim_draw(s,seed,o,10))};
        break;
    case ARGAND_SIM_SHAPE_LINE: local = sv_scale(x,signed_draw(s,seed,o,11)*.5); break;
    default: break;
    }
    const ArgandVec3 pos = sv_add(e->position,local);
    const ArgandVec3 vel = sv_add(e->velocity,(ArgandVec3){e->spread.x*signed_draw(s,seed,o,12),e->spread.y*signed_draw(s,seed,o,13),
                                                  e->spread.z*signed_draw(s,seed,o,14)});
    p->position[0] = pos.x; p->position[1] = pos.y; p->position[2] = pos.z;
    p->velocity[0] = vel.x; p->velocity[1] = vel.y; p->velocity[2] = vel.z;
    p->heat = 1;
    p->phase = ARGAND_SIM_FALLING;
    p->user = sim_pack(argand_hash32(seed^(uint32_t)o),b.emitter,slot->generation,leaf);
    s->contact_used[p->slot] = false;
    if (e->spawned) {
        const ArgandResult r = e->spawned(e->user,e,p);
        if (r) return r;
    }
    return e->born ? e->born(e->user,e,o,p) : ARGAND_RESULT_OK;
}

typedef enum Outcome { ONWARD, SPLASHED, DEPOSITED } Outcome;

typedef struct Contact {
    ArgandSimulation *s;
    const SimEmitter *slot;
    ArgandParticleState *particle;
    uint32_t age;
    ArgandTimeUs now;
    Outcome outcome;
} Contact;

/* A spray droplet that lands on a surface with water cells fills its cell. */
static ArgandResult water_impact(Contact *c, const ArgandSimSurface *q, size_t mesh)
{
    const ArgandSimEmitter *e = &c->slot->def;
    if (!e->spray_flow || !q->water) return ARGAND_RESULT_OK;
    return argand_water_cell_receive(&q->water_options,&c->s->water[mesh],e->particle_volume,c->now);
}

/* A deposit on a surface triangle 0.02 off the face, or merged into a tile
 * of that triangle 0.008 off it; on the floor (q NULL) 0.02 above it, tiled
 * by floor cell. */
static ArgandResult deposit(Contact *c, const ArgandSurfaceHit *hit, const ArgandSimSurface *q, size_t mesh)
{
    ArgandSimulation *s = c->s;
    const ArgandParticleState *p = c->particle;
    const ArgandSimEmitter *e = &c->slot->def;
    ArgandDeposit d = {.id=p->ordinal+1,.group=e->id,.kind=(uint64_t)c->slot->generation*4+sim_shape(p->user),.size=p->size,
                       .angle=p->angle,.color=e->color,.user=p->user,.particle=*p};
    ArgandDepositShape tile = {.color=e->color};
    if (q) {
        const ArgandResult wet = water_impact(c,q,mesh);
        if (wet) return wet;
        d.surface = hit->surface;
        d.key[0] = (int64_t)mesh;
        d.key[1] = (int64_t)s->mesh_generation;
        d.position = sv_add(hit->position,sv_scale(hit->normal,.02));
        d.normal = hit->normal;
        bool shown;
        tile.vertex_count = 3;
        const ArgandResult r = argand_simulation_facet(s,mesh,c->now,&shown,tile.vertices);
        if (r) return r;
        for (int k = 0; k < 3; ++k) tile.vertices[k] = sv_add(tile.vertices[k],sv_scale(hit->normal,.008));
    } else {
        const ArgandSimFloor *f = &s->def.o.floor;
        const double size = f->cell_size ? f->cell_size : 3;
        d.surface = 0;
        d.position = (ArgandVec3){p->position[0],f->height+.02,p->position[2]};
        d.normal = (ArgandVec3){0,1,0};
        d.key[0] = (int64_t)floor(p->position[0]/size);
        d.key[1] = (int64_t)floor(p->position[2]/size);
        const ArgandVec3 a = {(double)d.key[0]*size,f->height+.008,(double)d.key[1]*size};
        tile.vertex_count = 4;
        tile.vertices[0] = a;
        tile.vertices[1] = sv_add(a,(ArgandVec3){size,0,0});
        tile.vertices[2] = sv_add(a,(ArgandVec3){size,0,size});
        tile.vertices[3] = sv_add(a,(ArgandVec3){0,0,size});
    }
    ArgandDepositOutcome outcome;
    return argand_deposits_add(s->deposits,&d,&tile,c->now,&outcome,NULL);
}

static ArgandResult contact(void *user, const ArgandSurfaceHit *hit, ArgandVec3 velocity, ArgandVec3 resume, ArgandContactResponse *response)
{
    Contact *c = user;
    ArgandSimulation *s = c->s;
    const ArgandSimEmitter *e = &c->slot->def;
    ArgandParticleState *p = c->particle;
    const ArgandSimSurface *q = sim_surface(s,hit->surface);
    SimSurface *state = &s->surfaces[hit->surface];
    const size_t mesh = c->slot->collider_mesh[hit->collider];
    (void)resume;
    if (!q) return ARGAND_RESULT_INVALID_ARGUMENT;
    s->contact_used[p->slot] = true;
    s->contact_normal[p->slot] = hit->normal;
    if (e->wets) { const ArgandResult r = argand_surface_response_wet(&q->response,&state->state,p->size); if (r) return r; }
    if (e->heats) { const ArgandResult r = argand_surface_response_heat(&q->response,&state->state,p->size,p->heat); if (r) return r; }
    if (q->foam) {
        const ArgandResult r = argand_foam_impact(&q->foam_options,&s->foam[mesh],p->size,
                                                  sv_dot(sv_sub(velocity,hit->surface_velocity),hit->normal));
        if (r) return r;
    }
    if (e->contact == ARGAND_SIM_CONTACT_SPLASH) {
        const ArgandResult r = water_impact(c,q,mesh);
        if (r) return r;
        c->outcome = SPLASHED;
        response->action = ARGAND_CONTACT_STOP;
        return ARGAND_RESULT_OK;
    }
    const double normal_speed = sv_dot(sv_sub(velocity,hit->surface_velocity),hit->normal);
    if (e->deposit && (fabs(normal_speed) < q->settle_speed+1 || c->age > s->rate || e->contact == ARGAND_SIM_CONTACT_REST)) {
        c->outcome = DEPOSITED;
        response->action = ARGAND_CONTACT_STOP;
        return deposit(c,hit,q,mesh);
    }
    response->restitution = q->restitution;
    response->friction = q->friction;
    return e->contacted ? e->contacted(e->user,e,hit,p,response) : ARGAND_RESULT_OK;
}

static void splash(ArgandSimulation *s, ArgandParticleState *p, const ArgandSimEmitter *e, uint64_t step)
{
    p->velocity[0] = p->velocity[1] = p->velocity[2] = 0;
    p->phase = ARGAND_SIM_SPLASH;
    p->born_step = (uint32_t)step;
    p->life_steps = e->splash_steps ? e->splash_steps : 72;
    (void)s;
}

static ArgandResult program_integrate(void *context, const ArgandParticleContext *at, ArgandParticleState *p, bool *alive)
{
    ArgandSimulation *s = context;
    const SimEmitter *slot = &s->emitters[sim_slot(p->user)];
    if (!slot->used || slot->generation != sim_generation(p->user)) { *alive = false; return ARGAND_RESULT_OK; }
    const ArgandSimEmitter *e = &slot->def;
    const ArgandTimeUs tail = tail_of(e);
    if (slot->stopping && e->ending != ARGAND_SIM_ENDING_DRAIN && at->now-slot->stop_us >= tail) {
        *alive = false;
        return ARGAND_RESULT_OK;
    }
    if (p->phase == ARGAND_SIM_SPLASH) return ARGAND_RESULT_OK;
    const ArgandMath *m = &s->def.o.math;
    const double dt = 1.0/s->rate;
    const uint32_t age = (uint32_t)(at->step-p->born_step);
    const double age_seconds = age/(double)s->rate, now = at->now/1e6;
    ArgandVec3 pos = {p->position[0],p->position[1],p->position[2]}, v = {p->velocity[0],p->velocity[1],p->velocity[2]};
    ArgandVec3 acc = sv_add(e->gravity,sv_scale(sv_sub(sim_wind(s,e,pos,now),v),e->drag));
    if (e->motion & ARGAND_SIM_FLUTTER) {
        const double phase = p->angle+age_seconds*e->flutter_hz*360;
        acc.x += ms(m,phase)*e->flutter;
        acc.z += mc(m,phase*.73)*e->flutter;
        acc.y += e->lift*fabs(ms(m,phase*.37));
    }
    const bool quench = slot->stopping && e->ending == ARGAND_SIM_ENDING_QUENCH;
    if ((e->motion & ARGAND_SIM_THERMAL) && !quench) {
        const double radius = e->radius ? e->radius : 6;
        const double h = sv_clamp((pos.y-e->position.y)/radius,0,1);
        const double dx = pos.x-e->position.x, dz = pos.z-e->position.z, r = argand_math_root(m,dx*dx+dz*dz);
        acc.y += e->heat*(1-h)*sv_clamp(1-r/radius,0,1);
        p->heat = sv_clamp(1-age_seconds/(p->life_steps/(double)s->rate),0,1);
    }
    if (slot->stopping) {
        const double since = (at->now-slot->stop_us)/1e6;
        if (quench) p->heat = sv_clamp(p->heat-dt/(tail/1e6),0,1);
        if (e->ending == ARGAND_SIM_ENDING_SETTLE) acc.y -= 10;
        else if (e->ending == ARGAND_SIM_ENDING_GUST) acc = sv_add(acc,(ArgandVec3){18,3,10});
        else if (e->ending == ARGAND_SIM_ENDING_DISPERSE && since < .5)
            acc = sv_add(acc,sv_scale(draw_direction(s,sim_seed(p->user),1),60));
    }
    v = sv_add(v,sv_scale(acc,dt));
    const ArgandVec3 from = pos;
    pos = sv_add(pos,sv_scale(v,dt));
    const bool mesh = e->collision && e->collider_count;
    if (mesh) {
        Contact c = {s,slot,p,age,at->now,ONWARD};
        const ArgandParticleSweepOptions o = {.sweep={.colliders=slot->colliders,.count=slot->collider_count,.math=&s->def.o.wave_math},
                                              .max_contacts=0,.separation=0,.contact=contact,.user=&c};
        ArgandParticleSweep result;
        const ArgandResult r = argand_particle_sweep(&o,from,v,(at->step-1)/(double)s->rate,dt,&result);
        if (r) return r;
        if (c.outcome == SPLASHED) {
            p->position[0] = result.position.x; p->position[1] = result.position.y; p->position[2] = result.position.z;
            splash(s,p,e,at->step);
            return ARGAND_RESULT_OK;
        }
        if (c.outcome == DEPOSITED) {
            *alive = false;
            return ARGAND_RESULT_OK;
        }
        pos = result.position;
        v = result.velocity;
    }
    if (fabs(pos.x) > 16000 || fabs(pos.y) > 16000 || fabs(pos.z) > 16000) {
        *alive = false;
        return ARGAND_RESULT_OK;
    }
    const ArgandSimFloor *f = &s->def.o.floor;
    if (!mesh && e->floor && f->enabled && e->collision && pos.y <= f->height) {
        pos.y = f->height+.001;
        if (e->contact == ARGAND_SIM_CONTACT_SPLASH) {
            s->floor_wetness = sv_clamp(s->floor_wetness+p->size*f->wetness_gain,0,1);
            p->position[0] = pos.x; p->position[1] = pos.y; p->position[2] = pos.z;
            splash(s,p,e,at->step);
            return ARGAND_RESULT_OK;
        }
        if (e->deposit && (fabs(v.y) < f->settle_speed+1 || age > s->rate || e->contact == ARGAND_SIM_CONTACT_REST)) {
            /* The deposit keys its cell from the held position. */
            p->position[0] = pos.x; p->position[1] = pos.y; p->position[2] = pos.z;
            for (int k = 0; k < 3; ++k) {
                double q = p->position[k];
                if (s->limit) q = q < -s->limit ? -s->limit : q > s->limit ? s->limit : q;
                q *= s->quantum;
                p->position[k] = (double)(int64_t)(q+(q < 0 ? -.5 : .5))/s->quantum;
            }
            Contact c = {s,slot,p,age,at->now,DEPOSITED};
            *alive = false;
            return deposit(&c,NULL,NULL,0);
        }
        v.y = fabs(v.y)*f->restitution;
        v.x *= 1-f->friction;
        v.z *= 1-f->friction;
    }
    p->position[0] = pos.x; p->position[1] = pos.y; p->position[2] = pos.z;
    p->velocity[0] = v.x; p->velocity[1] = v.y; p->velocity[2] = v.z;
    return e->moved ? e->moved(e->user,e,p,alive) : ARGAND_RESULT_OK;
}

/* ---- Scheduling ------------------------------------------------------- */

/* When a count emitter's birth falls due. */
static ArgandTimeUs count_time(const ArgandSimulation *s, const ArgandSimEmitter *e, uint64_t ordinal)
{
    const uint64_t within = e->count ? ordinal%e->count : 0, cycle = e->count ? ordinal/e->count : 0;
    uint64_t birth = e->start_us+(e->running_us+e->gap_us)*cycle;
    if (e->running_us) {
        const double fraction = ((double)within+(e->jitter ? sim_draw(s,e->seed,ordinal,80) : 0))/(double)(e->count ? e->count : 1);
        birth += (uint64_t)(fraction*(double)e->running_us);
    }
    return birth;
}

static ArgandTimeUs emission_end(const ArgandSimEmitter *e)
{
    return e->start_us+(e->running_us+e->gap_us)*(uint64_t)(cycles_of(e)-1)+e->running_us;
}

static bool count_due(const ArgandSimulation *s, const ArgandSimEmitter *e, uint64_t ordinal, ArgandTimeUs time)
{
    if (time < e->start_us) return false;
    if (e->rate > 0) {
        ArgandTimeUs cutoff = time;
        if (e->running_us && cutoff > e->start_us+e->running_us) cutoff = e->start_us+e->running_us;
        const double offset = (double)(ordinal+1)*1000000.0/e->rate;
        return offset < (double)(cutoff-e->start_us)+1;
    }
    return count_time(s,e,ordinal) <= time;
}

static uint64_t scheduled_limit(const ArgandSimEmitter *e) { return e->rate > 0 ? 1000000000 : (uint64_t)e->count*cycles_of(e); }

/* A spray emitter's births: whole droplets of its share of the delivered volume since it began. */
static ArgandResult spray_due(const ArgandSimulation *s, const ArgandSimEmitter *e, ArgandTimeUs time, uint64_t *out)
{
    const ArgandSimFlow *f = sim_flow(s,e->spray_flow);
    FlowSampleFixed now, first;
    ArgandResult r = sim_flow_at(s,f,time,&now);
    double initial = 0;
    if (!r && e->spray_us) {
        r = sim_flow_at(s,f,e->spray_us,&first);
        initial = first.ports[f->stage_count].volume;
    }
    if (r) return r;
    const double received = sv_clamp(now.ports[f->stage_count].volume-initial,0,86400000000.0)*e->spray_fraction;
    const double count = received/e->particle_volume;
    *out = count >= 1000000000 ? 1000000000 : (uint64_t)(int64_t)(count+1e-9);
    return ARGAND_RESULT_OK;
}

/* Births are scheduled only into slots free before the step (no slot frees
 * during births): at a full pool a count or rate emitter's due births are
 * dropped, taking no ordinal, and a spray's wait for the next step. */
static ArgandResult schedule_step(ArgandSimulation *s, uint64_t step)
{
    const ArgandTimeUs t = sim_step_time(s,step);
    size_t live = 0;
    const ArgandResult counted = argand_particle_emitter_states(s->particles,NULL,0,&live);
    if (counted) return counted;
    size_t room = s->capacity > live+s->birth_count ? s->capacity-live-s->birth_count : 0;
    for (uint32_t i = 0; i < ARGAND_SIM_MAX_EMITTERS; ++i) {
        SimEmitter *slot = &s->emitters[i];
        const ArgandSimEmitter *e = &slot->def;
        if (!slot->used) continue;
        if (e->stop_us && t > e->stop_us && !slot->stopping) {
            slot->stopping = true;
            slot->stop_us = e->stop_us;
        }
        if (slot->stopping || t < e->start_us) continue;
        uint64_t limit = scheduled_limit(e);
        if (e->spray_flow) {
            const ArgandResult r = spray_due(s,e,t,&limit);
            if (r) return r;
        }
        while (slot->scheduled < limit && (e->spray_flow || count_due(s,e,slot->scheduled,t))) {
            if (!room) {
                if (e->spray_flow) break;
                ++slot->scheduled;
                continue;
            }
            --room;
            if (s->birth_count == s->birth_capacity) {
                const size_t grown = s->birth_capacity ? s->birth_capacity*2 : 256;
                SimBirth *births = argand_heap_alloc(&s->allocator,grown*sizeof(SimBirth));
                if (!births) return ARGAND_RESULT_ALLOCATION_FAILED;
                if (s->birth_count) memcpy(births,s->births,s->birth_count*sizeof(SimBirth));
                argand_heap_free(&s->allocator,s->births);
                s->births = births;
                s->birth_capacity = grown;
            }
            s->births[s->birth_count++] = (SimBirth){.step=step,.emitter=i,.ordinal=slot->scheduled++};
        }
        const uint64_t end = emission_end(e);
        if (!e->spray_flow && e->ending != ARGAND_SIM_ENDING_DRAIN && (e->rate == 0 || e->running_us > 0) && t >= end) {
            slot->stopping = true;
            slot->stop_us = end;
        }
    }
    return ARGAND_RESULT_OK;
}

/* Drop births the emitter has consumed. */
static ArgandResult consume_births(ArgandSimulation *s)
{
    ArgandParticleClock clock;
    const ArgandResult r = argand_particle_emitter_clock(s->particles,&clock);
    if (r) return r;
    if (clock.next_ordinal <= s->birth_base) return ARGAND_RESULT_OK;
    const size_t used = (size_t)(clock.next_ordinal-s->birth_base);
    const size_t drop = used < s->birth_count ? used : s->birth_count;
    memmove(s->births,s->births+drop,(s->birth_count-drop)*sizeof(SimBirth));
    s->birth_count -= drop;
    s->birth_base += drop;
    return ARGAND_RESULT_OK;
}

/* ---- Steps ------------------------------------------------------------ */

static ArgandResult facets_of(const ArgandSimulation *s, uint32_t surface, double seconds, ArgandWaterFacet *out, size_t *count)
{
    *count = 0;
    const ArgandSimSurface *q = sim_surface(s,surface);
    for (size_t i = 0; i < s->mesh_count; ++i) {
        if (s->mesh[i].t.surface != surface || !q) continue;
        ArgandWaterFacet *f = &out[(*count)++];
        for (int k = 0; k < 3; ++k) {
            f->vertices[k] = s->mesh[i].t.vertices[k];
            f->vertical_velocity[k] = 0;
            if (!q->wave_count) continue;
            ArgandWaterWaveSample w;
            const ArgandResult r = argand_angular_wave_sample(q->waves,q->wave_count,(ArgandPoint){f->vertices[k].x,f->vertices[k].z},
                                                              seconds,&s->def.o.wave_math,&w);
            if (r) return r;
            f->vertices[k].y += w.height;
            f->vertical_velocity[k] = w.vertical_velocity;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult float_hull(ArgandSimulation *s, SimBody *b, const ArgandWaterFacet *facets, size_t count, double seconds);

/* The surface a body floats on; 0, which has no water, for a number that no surface can have. */
static uint32_t body_water(const SimBody *b)
{
    return b->def.surface <= ARGAND_SIM_MAX_SURFACES ? b->def.surface : 0;
}

static ArgandResult float_bodies(ArgandSimulation *s, double seconds)
{
    if (!s->body_count) return ARGAND_RESULT_OK;
    bool floats[ARGAND_SIM_MAX_SURFACES+1] = {false};
    for (size_t i = 0; i < s->body_count; ++i) floats[body_water(&s->bodies[i])] = true;
    ArgandWaterFacet *facets = NULL;
    if (s->mesh_count) {
        facets = argand_heap_alloc(&s->allocator,s->mesh_count*sizeof(ArgandWaterFacet));
        if (!facets) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    /* The water of a surface is lifted once a step, for every body on it: no body moves the water or another body. */
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t surface = 0; surface <= ARGAND_SIM_MAX_SURFACES && !r; ++surface) {
        if (!floats[surface]) continue;
        size_t count = 0;
        if (facets) r = facets_of(s,surface,seconds,facets,&count);
        for (size_t i = 0; i < s->body_count && !r; ++i) {
            SimBody *b = &s->bodies[i];
            if (body_water(b) != surface) continue;
            if (b->hull) { r = float_hull(s,b,facets,count,seconds); continue; }
            bool found = false;
            ArgandWaterSurfacePoint point;
            if (count) r = argand_water_facets_sample_with(facets,count,(ArgandPoint){b->state.position.x,b->state.position.z},
                                                           &s->def.o.math,&found,&point);
            if (!r) r = argand_float_sphere_step(&b->def.sphere,&b->state,found ? &point : NULL,s->rate);
        }
    }
    argand_heap_free(&s->allocator,facets);
    return r;
}

/* A hull: immersion in the lifted facets, buoyant force and
 * torque, drag toward the surface speed and a quaternion step of the local
 * angular velocity. */
static ArgandVec3 quaternion_rotate(const double q[4], ArgandVec3 v, bool inverse)
{
    ArgandVec3 axis = {q[0],q[1],q[2]};
    if (inverse) axis = sv_scale(axis,-1);
    const ArgandVec3 t = sv_scale(sv_cross(axis,v),2);
    return sv_add(v,sv_add(sv_scale(t,q[3]),sv_cross(axis,t)));
}

ArgandResult sim_hull_vertices(const SimBody *b, ArgandVec3 *out)
{
    const ArgandSimHull *h = b->def.hull;
    for (size_t k = 0; k < h->vertex_count; ++k)
        out[k] = sv_add(b->state.position,quaternion_rotate(b->orientation,sv_sub(h->vertices[k],h->center_of_mass),false));
    return ARGAND_RESULT_OK;
}

/* The rigid pose of a hull body: its center of mass and the quaternion as
 * an axis and angle. */
static ArgandFloatingBody hull_pose(const SimBody *b, double mass)
{
    const double *q = b->orientation;
    const double sine = sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]);
    const ArgandVec3 axis = sine > 0 ? (ArgandVec3){q[0]/sine,q[1]/sine,q[2]/sine} : (ArgandVec3){0,1,0};
    return (ArgandFloatingBody){.position=b->state.position,.rotation_axis=axis,.rotation_radians=2*argand_atan2(sine,q[3]),
                                .mass=mass,.principal_inertia=b->def.hull->inertia};
}

static ArgandResult float_hull(ArgandSimulation *s, SimBody *b, const ArgandWaterFacet *facets, size_t count, double seconds)
{
    const ArgandSimHull *h = b->def.hull;
    const double dt = 1.0/s->rate;
    const ArgandFloatSphereOptions *o = &b->def.sphere;
    const double mass = o->mass ? o->mass : 1000, density = o->fluid_density ? o->fluid_density : 1000;
    const double gravity = o->gravity ? o->gravity : 9.81;
    (void)seconds;
    b->state.normal = (ArgandVec3){0,1,0};
    b->state.immersion = b->state.buoyant_force = 0;
    ArgandVec3 torque = {0,0,0};
    double water_speed = 0;
    if (count) {
        ArgandWaterTriangle *water = argand_heap_alloc(&s->allocator,count*sizeof(ArgandWaterTriangle));
        if (!water) return ARGAND_RESULT_ALLOCATION_FAILED;
        size_t n = 0;
        /* Only the water that the hull can reach, however it is turned: the columns under the rest hold none of it. The
         * margin is far more than the rounding of the corners. */
        double reach = 0;
        for (size_t k = 0; k < h->vertex_count; ++k) {
            const ArgandVec3 v = sv_sub(h->vertices[k],h->center_of_mass);
            reach = fmax(reach,v.x*v.x+v.y*v.y+v.z*v.z);
        }
        const ArgandVec3 at = b->state.position;
        reach = sqrt(reach)*(1+1e-6)+1e-9*(1+fabs(at.x)+fabs(at.z));
        for (size_t i = 0; i < count; ++i) {
            const ArgandVec3 *f = facets[i].vertices;
            if (fmax(f[0].x,fmax(f[1].x,f[2].x)) < at.x-reach || fmin(f[0].x,fmin(f[1].x,f[2].x)) > at.x+reach ||
                fmax(f[0].z,fmax(f[1].z,f[2].z)) < at.z-reach || fmin(f[0].z,fmin(f[1].z,f[2].z)) > at.z+reach) continue;
            const ArgandVec3 normal = sv_cross(sv_sub(facets[i].vertices[1],facets[i].vertices[0]),
                                               sv_sub(facets[i].vertices[2],facets[i].vertices[0]));
            if (fabs(normal.y) <= 1e-12) continue;
            water[n++] = (ArgandWaterTriangle){.vertices={facets[i].vertices[0],facets[i].vertices[1],facets[i].vertices[2]}};
        }
        const ArgandFloatingBody pose = hull_pose(b,mass);
        ArgandHullImmersion immersion = {0};
        ArgandResult r = n ? argand_hull_immerse_water(b->hull,&pose,water,n,&immersion) : ARGAND_RESULT_OK;
        argand_heap_free(&s->allocator,water);
        if (r) return r;
        if (immersion.full_volume > 0 && immersion.displaced_volume > 0) {
            b->state.immersion = sv_clamp(immersion.displaced_volume/immersion.full_volume,0,1);
            b->state.buoyant_force = density*gravity*immersion.displaced_volume;
            torque = quaternion_rotate(b->orientation,sv_cross(immersion.center_offset,(ArgandVec3){0,b->state.buoyant_force,0}),true);
        }
        bool found = false;
        ArgandWaterSurfacePoint point;
        r = argand_water_facets_sample_with(facets,count,(ArgandPoint){b->state.position.x,b->state.position.z},&s->def.o.math,
                                            &found,&point);
        if (r) return r;
        if (found) { b->state.normal = point.normal; water_speed = point.vertical_velocity; }
    }
    const double drag = o->drag*b->state.immersion*dt;
    const ArgandVec3 free_velocity = sv_add(b->state.velocity,sv_scale((ArgandVec3){0,b->state.buoyant_force/mass-gravity,0},dt));
    b->state.velocity = sv_scale(sv_add(free_velocity,sv_scale((ArgandVec3){0,water_speed,0},drag)),1/(1+drag));
    b->state.position = sv_add(b->state.position,sv_scale(b->state.velocity,dt));
    ArgandVec3 w = b->angular_velocity;
    const ArgandVec3 I = h->inertia, momentum = {I.x*w.x,I.y*w.y,I.z*w.z};
    const ArgandVec3 force = sv_sub(torque,sv_cross(w,momentum));
    const ArgandVec3 angular = {force.x/I.x,force.y/I.y,force.z/I.z};
    b->angular_velocity = sv_scale(sv_add(w,sv_scale(angular,dt)),1/(1+drag));
    w = b->angular_velocity;
    ArgandVec3 q = {b->orientation[0],b->orientation[1],b->orientation[2]};
    double scalar = b->orientation[3];
    const ArgandVec3 delta = sv_add(sv_scale(w,scalar),sv_cross(q,w));
    q = sv_add(q,sv_scale(delta,.5*dt));
    scalar -= .5*dt*sv_dot((ArgandVec3){b->orientation[0],b->orientation[1],b->orientation[2]},w);
    const double norm = argand_math_root(&s->def.o.math,sv_dot(q,q)+scalar*scalar);
    if (!(norm > 0 && norm <= 1e12)) return ARGAND_RESULT_OUT_OF_RANGE;
    b->orientation[0] = q.x/norm; b->orientation[1] = q.y/norm; b->orientation[2] = q.z/norm; b->orientation[3] = scalar/norm;
    return ARGAND_RESULT_OK;
}

/* Wind lifts each deposit at its turn, step % 24 == slot % 24, when the
 * wind along its receiver exceeds the receiver's reentrain speed: it flies
 * again from 0.15 above, at the wind plus 3 along the normal, for 1800
 * steps, keeping its identity. */
static ArgandResult relift(ArgandSimulation *s, uint64_t step, ArgandTimeUs now)
{
    size_t capacity, tiles;
    ArgandResult r = argand_deposits_capacity(s->deposits,&capacity,&tiles);
    for (size_t i = 0; !r && i < capacity; ++i) {
        bool used;
        ArgandDeposit d;
        r = argand_deposits_get(s->deposits,i,&used,&d);
        if (r || !used || step%24 != i%24) continue;
        const ArgandSimSurface *q = d.surface ? sim_surface(s,d.surface) : NULL;
        if (d.surface && !q) continue;
        const double reentrain = q ? q->reentrain_speed : s->def.o.floor.reentrain_speed;
        const SimEmitter *slot = &s->emitters[sim_slot(d.user)];
        if (!(reentrain > 0) || !slot->used || slot->generation != sim_generation(d.user) ||
            (slot->stopping && slot->def.ending != ARGAND_SIM_ENDING_DRAIN)) continue;
        const ArgandVec3 normal = q ? d.normal : (ArgandVec3){0,1,0};
        const ArgandVec3 w = sim_wind(s,&slot->def,d.position,now/1e6);
        const ArgandVec3 tangent = sv_sub(w,sv_scale(normal,sv_dot(w,normal)));
        if (!(argand_math_root(&s->def.o.math,sv_dot(tangent,tangent)) > reentrain)) continue;
        const ArgandVec3 pos = sv_add(d.position,sv_scale(normal,.15)), vel = sv_add(w,sv_scale(normal,3));
        ArgandParticleState p = {.ordinal=d.particle.ordinal,.life_steps=1800,.phase=ARGAND_SIM_FALLING,
                                 .position={pos.x,pos.y,pos.z},.velocity={vel.x,vel.y,vel.z},.size=d.size,.angle=d.angle,
                                 .heat=0,.user=d.user};
        uint32_t at;
        r = argand_particle_emitter_insert(s->particles,&p,&at);
        if (r == ARGAND_RESULT_OUT_OF_RANGE) { r = ARGAND_RESULT_OK; continue; }
        if (!r) {
            s->contact_used[at] = false;
            r = argand_deposits_remove(s->deposits,i);
        }
    }
    return r;
}

static ArgandResult apply(ArgandSimulation *s, const SimDefinition *next);

static ArgandResult step(ArgandSimulation *s, uint64_t k)
{
    if (s->pending.used && s->pending.at_us < sim_step_time(s,k)) {
        SimDefinition next = s->pending.definition;
        s->pending.used = false;
        memset(&s->pending.definition,0,sizeof(s->pending.definition));
        const ArgandResult r = apply(s,&next);
        def_free(&s->allocator,&next);
        if (r) return r;
    }
    const ArgandTimeUs at = sim_step_time(s,k);
    const double seconds = (double)at/1e6;
    for (uint32_t id = 1; id <= ARGAND_SIM_MAX_SURFACES; ++id) {
        if (!s->surfaces[id].used) continue;
        const ArgandResult r = argand_surface_response_step(&s->def.surfaces[s->surfaces[id].index].response,&s->surfaces[id].state,s->rate);
        if (r) return r;
    }
    s->floor_wetness = sv_clamp(s->floor_wetness-s->def.o.floor.evaporation*(1.0/s->rate),0,1);
    ArgandResult r = schedule_step(s,k);
    s->step = k;
    if (!r) r = argand_particle_emitter_advance(s->particles,at);
    if (!r) r = consume_births(s);
    if (!r) r = argand_deposits_advance(s->deposits,at);
    if (!r) r = relift(s,k,at);
    if (!r) r = float_bodies(s,seconds);
    for (size_t i = 0; !r && i < s->mesh_count; ++i) {
        const SimTriangle *t = &s->mesh[i];
        const ArgandSimSurface *q = sim_surface(s,t->t.surface);
        if (!q || !q->foam) continue;
        const double third = 1.0/3;
        const ArgandVec3 *p = t->t.vertices;
        const double cx = (p[0].x+p[1].x+p[2].x)*third, cz = (p[0].z+p[1].z+p[2].z)*third;
        ArgandWaterWaveSample w;
        r = argand_angular_wave_sample(q->waves,q->wave_count,(ArgandPoint){cx,cz},seconds,&s->def.o.wave_math,&w);
        if (!r) r = argand_foam_step(&q->foam_options,&s->foam[i],w.laplacian,s->rate);
    }
    for (size_t j = 0; !r && j < s->def.o.surface_count; ++j) {
        const ArgandSimSurface *q = &s->def.surfaces[j];
        if (!q->foam || (q->current.x == 0 && q->current.y == 0)) continue;
        size_t n = 0;
        for (size_t i = 0; i < s->mesh_count; ++i) n += s->mesh[i].t.surface == q->id;
        if (!n) continue;
        ArgandWaterTriangle *tris = argand_heap_alloc(&s->allocator,n*sizeof(ArgandWaterTriangle));
        size_t *index = argand_heap_alloc(&s->allocator,n*sizeof(size_t));
        ArgandFoamCell *cells = argand_heap_alloc(&s->allocator,n*sizeof(ArgandFoamCell));
        ArgandFoamTransfer *moved = argand_heap_alloc(&s->allocator,n*sizeof(ArgandFoamTransfer));
        if (!tris || !index || !cells || !moved) r = ARGAND_RESULT_ALLOCATION_FAILED;
        size_t m = 0;
        for (size_t i = 0; !r && i < s->mesh_count; ++i)
            if (s->mesh[i].t.surface == q->id) {
                tris[m] = (ArgandWaterTriangle){.vertices={s->mesh[i].t.vertices[0],s->mesh[i].t.vertices[1],s->mesh[i].t.vertices[2]}};
                cells[m] = s->foam[i];
                moved[m] = s->transfer[i];
                index[m++] = i;
            }
        if (!r) r = argand_foam_transport(tris,m,q->current,cells,moved,s->rate);
        for (size_t i = 0; !r && i < m; ++i) { s->foam[index[i]] = cells[i]; s->transfer[index[i]] = moved[i]; }
        argand_heap_free(&s->allocator,tris);
        argand_heap_free(&s->allocator,index);
        argand_heap_free(&s->allocator,cells);
        argand_heap_free(&s->allocator,moved);
    }
    return r;
}

/* ---- Quiet stretches -------------------------------------------------- */

static void earlier(ArgandTimeUs *until, ArgandTimeUs at) { if (at < *until) *until = at; }

/* The first time a resting deposit or tile expires; *stir when the wind may
 * lift one again at any step (the conditions of relift that do not depend
 * on the time). */
static ArgandResult deposits_rest(const ArgandSimulation *s, ArgandTimeUs *until, bool *stir)
{
    size_t capacity, tiles;
    ArgandResult r = argand_deposits_capacity(s->deposits,&capacity,&tiles);
    for (size_t i = 0; !r && i < capacity+tiles; ++i) {
        bool used;
        ArgandDeposit d = {0};
        ArgandDepositTile t;
        r = i < capacity ? argand_deposits_get(s->deposits,i,&used,&d) : argand_deposits_tile(s->deposits,i-capacity,&used,&t);
        if (r || !used) continue;
        const uint32_t surface = i < capacity ? d.surface : t.surface;
        ArgandDepositRules rules;
        r = argand_deposits_rules(s->deposits,surface,&rules);
        if (!r && rules.retention_us) earlier(until,(i < capacity ? d.at_us : t.at_us)+rules.retention_us);
        const ArgandSimSurface *q = surface ? sim_surface(s,surface) : NULL;
        if (i >= capacity || (surface && !q)) continue;
        const SimEmitter *slot = &s->emitters[sim_slot(d.user)];
        *stir |= (q ? q->reentrain_speed : s->def.o.floor.reentrain_speed) > 0 && slot->used &&
                 slot->generation == sim_generation(d.user) && (!slot->stopping || slot->def.ending == ARGAND_SIM_ENDING_DRAIN);
    }
    return r;
}

/* A step does nothing but count when nothing flies, floats or foams, the
 * surfaces have dried and cooled, the deposits lie still and no emitter has
 * a birth or an ending due. *until is the first time that may change, or
 * zero when the next step may already do something. */
static ArgandResult quiet(const ArgandSimulation *s, ArgandTimeUs *until)
{
    *until = 0;
    const ArgandTimeUs now = sim_step_time(s,s->step);
    ArgandTimeUs next = UINT64_MAX;
    if (s->birth_count) return ARGAND_RESULT_OK;
    if (s->pending.used) earlier(&next,s->pending.at_us+1);
    if (s->body_count) return ARGAND_RESULT_OK;
    for (uint32_t i = 0; i < ARGAND_SIM_MAX_EMITTERS; ++i) {
        const SimEmitter *slot = &s->emitters[i];
        const ArgandSimEmitter *e = &slot->def;
        if (!slot->used || slot->stopping) continue;
        if (e->stop_us) earlier(&next,e->stop_us+1);
        if (now < e->start_us) { earlier(&next,e->start_us); continue; }
        if (e->spray_flow) return ARGAND_RESULT_OK;
        if (slot->scheduled < scheduled_limit(e)) {
            if (!(e->rate > 0)) earlier(&next,count_time(s,e,slot->scheduled));
            else if (!e->running_us || now < e->start_us+e->running_us) return ARGAND_RESULT_OK;
        }
        if (e->ending != ARGAND_SIM_ENDING_DRAIN && (e->rate == 0 || e->running_us > 0)) earlier(&next,emission_end(e));
    }
    if (next <= now) return ARGAND_RESULT_OK;
    if (sv_clamp(s->floor_wetness-s->def.o.floor.evaporation*(1.0/s->rate),0,1) != s->floor_wetness) return ARGAND_RESULT_OK;
    for (uint32_t id = 1; id <= ARGAND_SIM_MAX_SURFACES; ++id) {
        if (!s->surfaces[id].used) continue;
        const ArgandSimSurface *q = &s->def.surfaces[s->surfaces[id].index];
        ArgandSurfaceResponse after = s->surfaces[id].state;
        if (q->foam) return ARGAND_RESULT_OK;
        const ArgandResult r = argand_surface_response_step(&q->response,&after,s->rate);
        if (r) return r;
        if (after.wetness != s->surfaces[id].state.wetness || after.heat != s->surfaces[id].state.heat) return ARGAND_RESULT_OK;
    }
    size_t live = 0;
    bool stir = false;
    ArgandResult r = argand_particle_emitter_states(s->particles,NULL,0,&live);
    if (!r && !live) r = deposits_rest(s,&next,&stir);
    if (!r && !live && !stir && next > now) *until = next;
    return r;
}

/* Pass over the steps of a quiet stretch, up to desired. */
enum { QUIET_STEPS = 64 };         /* Fewer are walked: looking costs about a step. */
static ArgandResult pass_quiet(ArgandSimulation *s, uint64_t desired)
{
    ArgandTimeUs until;
    const ArgandResult r = quiet(s,&until);
    if (r || !until) return r;
    const ArgandTimeUs end = sim_step_time(s,desired);
    const uint64_t last = until > end ? desired : (until*s->rate-1)/1000000;
    if (last <= s->step) return ARGAND_RESULT_OK;
    ArgandParticleClock clock;
    const ArgandResult read = argand_particle_emitter_clock(s->particles,&clock);
    if (read) return read;
    clock.step = s->step = last;
    return argand_particle_emitter_restore(s->particles,&clock,NULL,0);
}

/* ---- Reconciliation --------------------------------------------------- */

static void release_emitter(ArgandSimulation *s, SimEmitter *e)
{
    argand_heap_free(&s->allocator,e->colliders);
    argand_heap_free(&s->allocator,e->collider_mesh);
    memset(e,0,sizeof(*e));
}

static ArgandResult remove_particles(ArgandSimulation *s, uint32_t slot, uint32_t generation)
{
    size_t count;
    ArgandResult r = argand_particle_emitter_states(s->particles,NULL,0,&count);
    if (r || !count) return r;
    ArgandParticleState *states = argand_heap_alloc(&s->allocator,count*sizeof(ArgandParticleState));
    if (!states) return ARGAND_RESULT_ALLOCATION_FAILED;
    r = argand_particle_emitter_states(s->particles,states,count,&count);
    for (size_t i = 0; !r && i < count; ++i)
        if (sim_slot(states[i].user) == slot && sim_generation(states[i].user) == generation)
            r = argand_particle_emitter_remove(s->particles,states[i].slot);
    argand_heap_free(&s->allocator,states);
    return r;
}

static void place_body(SimBody *b, const ArgandSimBody *def)
{
    b->state = (ArgandFloatSphere){.position=def->position,.velocity=def->velocity,.normal={0,1,0}};
    if (def->hull) {
        memcpy(b->orientation,def->hull->orientation,sizeof(b->orientation));
        if (!b->orientation[0] && !b->orientation[1] && !b->orientation[2] && !b->orientation[3]) b->orientation[3] = 1;
        b->angular_velocity = def->hull->angular_velocity;
    }
}

/* Bodies and the hulls they own. */
static void free_bodies(const ArgandAllocator *a, SimBody *bodies, size_t count)
{
    for (size_t i = 0; bodies && i < count; ++i) argand_hull_destroy(bodies[i].hull);
    argand_heap_free(a,bodies);
}

/* Make next the definition, keeping what persists by id. next's arrays move
 * into the simulation (the caller frees what remains in next). */
static ArgandResult apply(ArgandSimulation *s, const SimDefinition *next_in)
{
    SimDefinition next = *next_in;
    const ArgandAllocator *a = &s->allocator;
    /* Everything that can fail first. */
    const bool remesh = !same_mesh(&s->def,&next);
    SimTriangle *mesh = s->mesh;
    size_t mesh_count = s->mesh_count;
    ArgandFoamCell *foam = s->foam;
    ArgandFoamTransfer *transfer = s->transfer;
    ArgandWaterCell *water = s->water;
    if (remesh) {
        ArgandResult r = build_mesh(a,&next,&mesh,&mesh_count);
        if (r) return r;
        foam = mesh_count ? argand_heap_zalloc(a,mesh_count*sizeof(ArgandFoamCell)) : NULL;
        transfer = mesh_count ? argand_heap_zalloc(a,mesh_count*sizeof(ArgandFoamTransfer)) : NULL;
        water = mesh_count ? argand_heap_zalloc(a,mesh_count*sizeof(ArgandWaterCell)) : NULL;
        if (mesh_count && (!foam || !transfer || !water)) {
            argand_heap_free(a,mesh); argand_heap_free(a,foam); argand_heap_free(a,transfer); argand_heap_free(a,water);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
    }
    const size_t body_count = next.o.body_count;
    SimBody *bodies = NULL;
    ArgandResult r = body_count > SIZE_MAX/sizeof(*bodies) ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
    if (!r && body_count && !(bodies = argand_heap_zalloc(a,body_count*sizeof(*bodies)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < body_count && !r; ++i)
        if (next.bodies[i].hull) {
            const ArgandSimHull *h = next.bodies[i].hull;
            ArgandVec3 stock[ARGAND_HULL_MAX_VERTICES], *local = stock;
            if (h->vertex_count > ARGAND_HULL_MAX_VERTICES && !(local = argand_heap_alloc(a,h->vertex_count*sizeof(*local)))) {
                r = ARGAND_RESULT_ALLOCATION_FAILED;
                break;
            }
            for (size_t k = 0; k < h->vertex_count; ++k) local[k] = sv_sub(h->vertices[k],h->center_of_mass);
            r = argand_hull_create(argand_allocator_arg(a),&(ArgandHullGeometry){.vertices=local,.vertex_count=h->vertex_count,.triangles=h->triangles,
                                                   .triangle_count=h->triangle_count,.max_vertices=next.o.limits.max_hull_vertices,
                                                   .max_triangles=next.o.limits.max_hull_triangles},&bodies[i].hull);
            if (local != stock) argand_heap_free(a,local);
        }
    if (r) {
        free_bodies(a,bodies,body_count);
        if (remesh) { argand_heap_free(a,mesh); argand_heap_free(a,foam); argand_heap_free(a,transfer); argand_heap_free(a,water); }
        return r;
    }
    /* Emitter slots: kept by id, new ones the lowest free. */
    int slots[ARGAND_SIM_MAX_EMITTERS];
    bool taken[ARGAND_SIM_MAX_EMITTERS] = {0};
    for (size_t i = 0; i < next.o.emitter_count; ++i) {
        slots[i] = -1;
        for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k)
            if (s->emitters[k].used && s->emitters[k].def.id == next.emitters[i].id) { slots[i] = (int)k; taken[k] = true; }
    }
    for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS && !r; ++k)
        if (s->emitters[k].used && !taken[k]) r = remove_particles(s,k,s->emitters[k].generation);
    if (r) {
        free_bodies(a,bodies,body_count);
        if (remesh) { argand_heap_free(a,mesh); argand_heap_free(a,foam); argand_heap_free(a,transfer); argand_heap_free(a,water); }
        return r;
    }
    /* Commit. */
    if (remesh) {
        argand_heap_free(a,s->mesh); argand_heap_free(a,s->foam); argand_heap_free(a,s->transfer); argand_heap_free(a,s->water);
        s->mesh = mesh; s->mesh_count = mesh_count; s->foam = foam; s->transfer = transfer; s->water = water;
        ++s->mesh_generation;
    }
    SimDefinition old = s->def;
    s->def = next;
    memset((void *)next_in,0,sizeof(*next_in));
    SimSurface surfaces[ARGAND_SIM_MAX_SURFACES+1] = {{0}};
    for (size_t i = 0; i < s->def.o.surface_count; ++i) {
        const uint32_t id = s->def.surfaces[i].id;
        surfaces[id] = (SimSurface){.used=true,.index=i,.state=s->surfaces[id].used ? s->surfaces[id].state : (ArgandSurfaceResponse){0}};
    }
    memcpy(s->surfaces,surfaces,sizeof(surfaces));
    for (size_t i = 0; i < body_count; ++i) {
        const ArgandSimBody *d = &s->def.bodies[i];
        SimBody *b = &bodies[i];
        const SimBody *was = NULL;
        for (size_t k = 0; k < s->body_count && !was; ++k) if (s->bodies[k].id == d->id) was = &s->bodies[k];
        b->id = d->id;
        b->def = *d;
        if (was && same_vec(was->def.position,d->position) && same_vec(was->def.velocity,d->velocity) &&
            !was->def.hull == !d->hull) {
            b->state = was->state;
            memcpy(b->orientation,was->orientation,sizeof(b->orientation));
            b->angular_velocity = was->angular_velocity;
        } else place_body(b,d);
    }
    free_bodies(a,s->bodies,s->body_count);
    s->bodies = bodies;
    s->body_count = body_count;
    for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k)
        if (s->emitters[k].used && !taken[k]) release_emitter(s,&s->emitters[k]);
    for (size_t i = 0; i < s->def.o.emitter_count; ++i) {
        if (slots[i] < 0) {
            uint32_t k = 0;
            while (k < ARGAND_SIM_MAX_EMITTERS && (s->emitters[k].used || taken[k])) ++k;
            slots[i] = (int)k;
            taken[k] = true;
            s->emitters[k] = (SimEmitter){.used=true,.generation=++s->next_generation};
        }
        s->emitters[slots[i]].def = s->def.emitters[i];
    }
    for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS && !r; ++k) if (s->emitters[k].used) r = build_colliders(s,&s->emitters[k]);
    r = r ? r : argand_deposits_set_rules(s->deposits,0,&s->def.o.floor.deposits);
    for (uint32_t id = 1; id <= ARGAND_SIM_MAX_SURFACES && !r; ++id) {
        const ArgandDepositRules none = {0};
        r = argand_deposits_set_rules(s->deposits,id,s->surfaces[id].used ? &s->def.surfaces[s->surfaces[id].index].deposits : &none);
    }
    def_free(a,&old);
    return r;
}

/* ---- Public ----------------------------------------------------------- */

ArgandResult argand_simulation_create(const ArgandAllocator *allocator, const ArgandSimulationOptions *options, ArgandSimulation **out)
{
    ArgandAllocator resolved;
    if (!out || !options || !argand_allocator_get(allocator,&resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    SimDefinition def;
    ArgandResult r = def_copy(&resolved,options,&def);
    if (r) return r;
    ArgandSimulation *s = argand_allocate(&resolved,sizeof(*s),ARGAND_ALIGNMENT(ArgandSimulation));
    if (!s) { def_free(&resolved,&def); return ARGAND_RESULT_ALLOCATION_FAILED; }
    memset(s,0,sizeof(*s));
    s->allocator = resolved;
    s->rate = options->steps_per_second ? options->steps_per_second : 120;
    s->capacity = options->particle_capacity ? options->particle_capacity : 2048;
    s->quantum = options->quantum ? options->quantum : 65536;
    s->limit = options->quantum ? options->limit : 32760;
    /* Raised, a capacity may be more than a 32-bit size holds. */
    const size_t normal_bytes = (size_t)s->capacity*sizeof(ArgandVec3);
    if (normal_bytes/sizeof(ArgandVec3) == s->capacity) {
        s->contact_normal = argand_heap_zalloc(&resolved,normal_bytes);
        s->contact_used = argand_heap_zalloc(&resolved,s->capacity*sizeof(bool));
    }
    r = s->contact_normal && s->contact_used ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) r = argand_deposits_create(argand_allocator_arg(&resolved),&(ArgandDepositsOptions){.capacity=options->deposit_capacity ? options->deposit_capacity : 512,
                                                                  .tile_capacity=options->tile_capacity ? options->tile_capacity : 256,
                                                                  .max_capacity=options->limits.max_deposits},
                                   &s->deposits);
    if (!r) {
        s->program = (ArgandParticleProgram){.context=s,.birth=program_birth,.spawn=program_spawn,.integrate=program_integrate};
        ArgandParticleEmitterOptions o = argand_particle_emitter_options_default();
        o.capacity = s->capacity;
        o.max_capacity = s->capacity;   /* the view's own limit, which may be past the emitter's stock one */
        o.program = &s->program;
        o.stepping = (ArgandParticleStepping){.rate=s->rate,.quantum=s->quantum,.limit=s->limit};
        r = argand_particle_emitter_create(argand_allocator_arg(&resolved),&o,&s->particles);
    }
    if (!r) r = apply(s,&def);
    def_free(&resolved,&def);
    if (r) { argand_simulation_destroy(s); return r; }
    *out = s;
    return ARGAND_RESULT_OK;
}

void argand_simulation_destroy(ArgandSimulation *s)
{
    if (!s) return;
    const ArgandAllocator a = s->allocator;
    for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k) release_emitter(s,&s->emitters[k]);
    free_bodies(&a,s->bodies,s->body_count);
    argand_particle_emitter_destroy(s->particles);
    argand_deposits_destroy(s->deposits);
    argand_heap_free(&a,s->mesh); argand_heap_free(&a,s->foam); argand_heap_free(&a,s->transfer); argand_heap_free(&a,s->water);
    argand_heap_free(&a,s->births);
    argand_heap_free(&a,s->contact_normal);
    argand_heap_free(&a,s->contact_used);
    def_free(&a,&s->def);
    if (s->pending.used) def_free(&a,&s->pending.definition);
    argand_heap_free(&a,s->undo.definition);
    argand_heap_free(&a,s->undo.state);
    argand_release(&a,s,sizeof(*s),ARGAND_ALIGNMENT(ArgandSimulation));
}

static bool same_rates(const ArgandSimFlow *a, const ArgandSimFlow *b, ArgandTimeUs before)
{
    size_t i = 0, j = 0;
    for (;;) {
        while (i < a->rate_count && a->rates[i].at_us >= before) ++i;
        while (j < b->rate_count && b->rates[j].at_us >= before) ++j;
        if (i == a->rate_count || j == b->rate_count) return i == a->rate_count && j == b->rate_count;
        if (a->rates[i].at_us != b->rates[j].at_us || a->rates[i].rate != b->rates[j].rate) return false;
        ++i; ++j;
    }
}

/* What a definition taking effect at time now may not change. */
static ArgandResult check_history(const ArgandSimulation *s, const SimDefinition *next, ArgandTimeUs now)
{
    for (size_t i = 0; i < next->o.flow_count; ++i) {
        const ArgandSimFlow *f = &next->flows[i], *was = sim_flow(s,f->id);
        const ArgandSimFlow none = {.id=f->id};
        if (!same_rates(was ? was : &none,f,now) || (!was && f->rate_count && f->rates[0].at_us < now)) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    for (size_t i = 0; i < next->o.sink_count; ++i) {
        const ArgandSimSink *k = &next->sinks[i], *was = sim_sink(s,k->surface);
        if (was && was->created_us < now) {
            if (k->flow != was->flow || k->fraction != was->fraction || k->capacity != was->capacity ||
                k->evaporation_us != was->evaporation_us || k->created_us != was->created_us) return ARGAND_RESULT_OUT_OF_RANGE;
        } else if (k->created_us < now && now > 0) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    for (size_t i = 0; i < next->o.emitter_count; ++i) {
        const ArgandSimEmitter *e = &next->emitters[i], *was = NULL;
        for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k)
            if (s->emitters[k].used && s->emitters[k].def.id == e->id) was = &s->emitters[k].def;
        const bool running = was && was->spray_flow && was->spray_us < now;
        if (running && (e->spray_flow != was->spray_flow || e->spray_us != was->spray_us || e->spray_fraction != was->spray_fraction ||
                        e->particle_volume != was->particle_volume)) return ARGAND_RESULT_OUT_OF_RANGE;
        if (!running && e->spray_flow && e->spray_us < now && now > 0) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    return ARGAND_RESULT_OK;
}

static void forget_undo(ArgandSimulation *s)
{
    argand_heap_free(&s->allocator,s->undo.definition);
    argand_heap_free(&s->allocator,s->undo.state);
    memset(&s->undo,0,sizeof(s->undo));
}

ArgandResult argand_simulation_set(ArgandSimulation *s, const ArgandSimulationOptions *options)
{
    if (!s || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    SimDefinition next;
    ArgandResult r = def_copy(&s->allocator,options,&next);
    if (r) return r;
    uint8_t *bytes = NULL;
    size_t size = 0;
    r = sim_definition_bytes(&s->allocator,&next,&bytes,&size);
    const bool back = !r && s->undo.valid && s->undo.step == s->step && size == s->undo.definition_size &&
                      !memcmp(bytes,s->undo.definition,size);
    if (!r && !back) r = check_history(s,&next,sim_step_time(s,s->step));
    if (back) {
        /* Back to the definition before the last set, with no step since. */
        r = apply(s,&next);
        if (!r) r = argand_simulation_restore(s,s->undo.state,s->undo.state_size);
        forget_undo(s);
        argand_heap_free(&s->allocator,bytes);
        def_free(&s->allocator,&next);
        return r;
    }
    uint8_t *before = NULL, *state = NULL;
    size_t before_size = 0, state_size = 0;
    if (!r) r = sim_definition_bytes(&s->allocator,&s->def,&before,&before_size);
    if (!r) r = argand_simulation_capture(s,NULL,0,&state_size);
    if (!r && !(state = argand_heap_alloc(&s->allocator,state_size))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) r = argand_simulation_capture(s,state,state_size,&state_size);
    if (!r) r = apply(s,&next);
    argand_heap_free(&s->allocator,bytes);
    def_free(&s->allocator,&next);
    forget_undo(s);
    if (r) { argand_heap_free(&s->allocator,before); argand_heap_free(&s->allocator,state); return r; }
    s->undo.valid = true;
    s->undo.step = s->step;
    s->undo.definition = before;
    s->undo.definition_size = before_size;
    s->undo.state = state;
    s->undo.state_size = state_size;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_set_at(ArgandSimulation *s, const ArgandSimulationOptions *options, ArgandTimeUs at_us)
{
    if (!s || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (at_us <= sim_step_time(s,s->step)) {
        if (s->pending.used) { def_free(&s->allocator,&s->pending.definition); s->pending.used = false; }
        return argand_simulation_set(s,options);
    }
    SimDefinition next;
    ArgandResult r = def_copy(&s->allocator,options,&next);
    if (!r) r = check_history(s,&next,at_us);
    if (r) { def_free(&s->allocator,&next); return r; }
    if (s->pending.used) def_free(&s->allocator,&s->pending.definition);
    s->pending = (SimPending){.used=true,.at_us=at_us,.definition=next};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_advance(ArgandSimulation *s, ArgandTimeUs now)
{
    if (!s) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (now > (UINT64_MAX-1)/s->rate) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint64_t desired = ((now+1)*s->rate-1)/1000000;
    while (s->step < desired) {
        ArgandResult r = step(s,s->step+1);
        if (!r && desired-s->step >= QUIET_STEPS) r = pass_quiet(s,desired);
        if (r) return r;
    }
    if (s->pending.used && s->pending.at_us <= sim_step_time(s,s->step)) {
        SimDefinition next = s->pending.definition;
        s->pending.used = false;
        memset(&s->pending.definition,0,sizeof(s->pending.definition));
        const ArgandResult r = apply(s,&next);
        def_free(&s->allocator,&next);
        return r;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_clock(const ArgandSimulation *s, uint64_t *step_out, ArgandTimeUs *at_us)
{
    if (!s || !step_out || !at_us) return ARGAND_RESULT_INVALID_ARGUMENT;
    *step_out = s->step;
    *at_us = sim_step_time(s,s->step);
    return ARGAND_RESULT_OK;
}

const ArgandSimulationOptions *argand_simulation_options(const ArgandSimulation *s) { return s ? &s->def.o : NULL; }

/* ---- Queries ---------------------------------------------------------- */

ArgandResult argand_simulation_surface_state(const ArgandSimulation *s, uint32_t id, ArgandSurfaceResponse *out)
{
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!sim_surface(s,id)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = s->surfaces[id].state;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_body_state(const ArgandSimulation *s, uint32_t id, ArgandFloatSphere *out)
{
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t k = 0; k < s->body_count; ++k)
        if (s->bodies[k].id == id) { *out = s->bodies[k].state; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_simulation_flow_state(const ArgandSimulation *s, uint32_t id, ArgandTimeUs at, ArgandFlowSample *out)
{
    if (!s || !argand_flow_sample_storage_valid_(out)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSimFlow *f = sim_flow(s,id);
    if (!f) return ARGAND_RESULT_OUT_OF_RANGE;
    FlowSampleFixed sample;
    const ArgandResult r = sim_flow_at(s,f,at,&sample);
    return r == ARGAND_RESULT_OK ? argand_flow_sample_copy_(&sample,out) : r;
}

ArgandResult argand_simulation_sink_state(const ArgandSimulation *s, uint32_t surface, ArgandTimeUs at, double out[3])
{
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSimSink *k = sim_sink(s,surface);
    return k ? sim_sink_at(s,k,at,out) : ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_simulation_thickness_state(const ArgandSimulation *s, uint32_t surface, ArgandTimeUs at, double *rate,
                                               ArgandFlowSection *section, ArgandFlowSectionSample *out)
{
    if (!s || !rate || !section || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < s->def.o.thickness_count; ++i)
        if (s->def.thickness[i].surface == surface) return sim_section_at(s,(int)i,at,section,rate,out);
    return ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_simulation_triangle_count(const ArgandSimulation *s, size_t *count)
{
    if (!s || !count) return ARGAND_RESULT_INVALID_ARGUMENT;
    *count = s->mesh_count;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_triangle(const ArgandSimulation *s, size_t index, ArgandSimTriangle *out)
{
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= s->mesh_count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = s->mesh[index].t;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_facet(const ArgandSimulation *s, size_t index, ArgandTimeUs now, bool *shown, ArgandVec3 out[3])
{
    if (!s || !shown || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= s->mesh_count) return ARGAND_RESULT_OUT_OF_RANGE;
    const SimTriangle *t = &s->mesh[index];
    for (int k = 0; k < 3; ++k) out[k] = t->t.vertices[k];
    *shown = true;
    const ArgandSimSurface *q = sim_surface(s,t->t.surface);
    if (!q) return ARGAND_RESULT_OK;
    if (t->prism) {
        ArgandFlowSection section;
        ArgandFlowSectionSample depth;
        const ArgandResult r = sim_section_at(s,t->thickness,now,&section,NULL,&depth);
        if (r) return r;
        if (!(depth.depth > 0)) { *shown = false; return ARGAND_RESULT_OK; }
        const ArgandResult placed = argand_flow_prism_place(&t->face,s->def.thickness[t->thickness].direction,depth.depth,
                                                            section.maximum_depth,out);
        if (placed) return placed;
    }
    for (int k = 0; k < 3 && q->wave_count; ++k) {
        ArgandWaterWaveSample w;
        const ArgandResult r = argand_angular_wave_sample(q->waves,q->wave_count,(ArgandPoint){out[k].x,out[k].z},now/1e6,
                                                          &s->def.o.wave_math,&w);
        if (r) return r;
        out[k].y += w.height;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_cell_state(const ArgandSimulation *s, size_t index, ArgandFoamCell *foam, ArgandFoamTransfer *transfer,
                                          ArgandWaterCell *water)
{
    if (!s) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= s->mesh_count) return ARGAND_RESULT_OUT_OF_RANGE;
    if (foam) *foam = s->foam[index];
    if (transfer) *transfer = s->transfer[index];
    if (water) *water = s->water[index];
    return ARGAND_RESULT_OK;
}

static ArgandSimParticle particle_of(const ArgandSimulation *s, const ArgandParticleState *p)
{
    const SimEmitter *slot = &s->emitters[sim_slot(p->user)];
    return (ArgandSimParticle){.id=p->ordinal+1,.slot=p->slot,.emitter=slot->used ? slot->def.id : 0,.phase=p->phase,
                               .born_step=p->born_step,.life_steps=p->life_steps,.seed=sim_seed(p->user),.shape=sim_shape(p->user),
                               .position={p->position[0],p->position[1],p->position[2]},
                               .velocity={p->velocity[0],p->velocity[1],p->velocity[2]},.size=p->size,.angle=p->angle,.heat=p->heat,
                               .contact=s->contact_used[p->slot],.contact_normal=s->contact_normal[p->slot]};
}

ArgandResult argand_simulation_particles(const ArgandSimulation *s, ArgandSimParticle *out, size_t capacity, size_t *count)
{
    if (!s || !count || (!out && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t live;
    ArgandResult r = argand_particle_emitter_states(s->particles,NULL,0,&live);
    if (r) return r;
    *count = live;
    if (!out) return ARGAND_RESULT_OK;
    if (capacity < live) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    if (!live) return ARGAND_RESULT_OK;
    ArgandParticleState *states = argand_heap_alloc(&s->allocator,live*sizeof(ArgandParticleState));
    if (!states) return ARGAND_RESULT_ALLOCATION_FAILED;
    r = argand_particle_emitter_states(s->particles,states,live,&live);
    for (size_t i = 0; !r && i < live; ++i) out[i] = particle_of(s,&states[i]);
    argand_heap_free(&s->allocator,(void *)states);
    return r;
}

ArgandResult sim_particle_states(const ArgandSimulation *s, ArgandParticleState **out, size_t *count);
ArgandResult sim_particle_states(const ArgandSimulation *s, ArgandParticleState **out, size_t *count)
{
    size_t live;
    ArgandResult r = argand_particle_emitter_states(s->particles,NULL,0,&live);
    *out = NULL;
    *count = 0;
    if (r || !live) return r;
    ArgandParticleState *states = argand_heap_alloc(&s->allocator,live*sizeof(ArgandParticleState));
    if (!states) return ARGAND_RESULT_ALLOCATION_FAILED;
    r = argand_particle_emitter_states(s->particles,states,live,&live);
    if (r) { argand_heap_free(&s->allocator,states); return r; }
    *out = states;
    *count = live;
    return ARGAND_RESULT_OK;
}

ArgandSimParticle sim_particle_of(const ArgandSimulation *s, const ArgandParticleState *p);
ArgandSimParticle sim_particle_of(const ArgandSimulation *s, const ArgandParticleState *p) { return particle_of(s,p); }

const ArgandDeposits *argand_simulation_deposits(const ArgandSimulation *s) { return s ? s->deposits : NULL; }

ArgandResult argand_simulation_floor_wetness(const ArgandSimulation *s, double *out)
{
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = s->floor_wetness;
    return ARGAND_RESULT_OK;
}
