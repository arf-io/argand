/* Drawing the simulation scene in its stated order, its stock
 * painters, its tree node and its captures. */
#include "simulation_view_internal.h"

#include "controls_internal.h"
#include "reading_internal.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

ArgandResult sim_particle_states(const ArgandSimulation *s, ArgandParticleState **out, size_t *count);
ArgandSimParticle sim_particle_of(const ArgandSimulation *s, const ArgandParticleState *p);

#define TRY(call) do { const ArgandResult status_ = (call); if (status_ != ARGAND_RESULT_OK) return status_; } while (0)

static ArgandRgba opaque(ArgandRgba c) { c.alpha = 255; return c; }

static ArgandLayerInk ink(ArgandRgba color, double alpha, ArgandLayerTag tag) { return (ArgandLayerInk){.color=opaque(color),.alpha=alpha,.tag=tag}; }

/* ---- Camera ----------------------------------------------------------- */

ArgandResult argand_simulation_camera(const ArgandSimulation *s, ArgandCellSize cells, ArgandLayerCamera *out)
{
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSimCamera *c = &s->def.o.camera;
    const ArgandMath *m = &s->def.o.math;
    const double columns = c->columns ? c->columns : cells.columns, rows = c->rows ? c->rows : cells.rows;
    const double fov = c->fov ? c->fov : 60;
    const double cy = argand_math_cos(m,c->yaw), sy = argand_math_sin(m,c->yaw), cp = argand_math_cos(m,c->pitch);
    const double sp = argand_math_sin(m,c->pitch), cr = argand_math_cos(m,c->roll), sr = argand_math_sin(m,c->roll);
    const ArgandVec3 a = {cy,0,sy}, b = {-sy*sp,cp,cy*sp};
    *out = (ArgandLayerCamera){
        .position=c->position,
        .forward={sy*cp,sp,-cy*cp},
        .right={a.x*cr+b.x*sr,a.y*cr+b.y*sr,a.z*cr+b.z*sr},
        .up={b.x*cr+a.x*-sr,b.y*cr+a.y*-sr,b.z*cr+a.z*-sr},
        .center={columns,rows*2.0},
        .focal=rows*2*argand_math_cos(m,fov*.5)/argand_math_sin(m,fov*.5),
        .scale=c->span ? columns*2/c->span : 0,
        .near_plane=c->near_plane ? c->near_plane : .15,.far_plane=c->far_plane ? c->far_plane : 500,
        .orthographic=c->orthographic,
    };
    return ARGAND_RESULT_OK;
}

/* ---- Stock painters --------------------------------------------------- */

ArgandResult argand_simulation_paint_floor(const ArgandSimFloorDraw *d)
{
    if (!d || !d->raster || !d->camera || !d->floor) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSimFloor *f = d->floor;
    const ArgandGlyphStyle sampling = sim_dictated(f->sampling,ARGAND_GLYPHS_HALF_BLOCK);
    const ArgandLayerTag lines = {.owner=1,.role=sampling == ARGAND_GLYPHS_BRAILLE ? ARGAND_LAYER_DETAIL : ARGAND_LAYER_FILL,.priority=0,
                                  .sampling=sampling};
    const ArgandLayerTag matte = {.owner=1,.role=ARGAND_LAYER_FILL,.priority=0,.sampling=sampling};
    const double h = f->height;
    for (int i = -10; i <= 10; ++i) {
        TRY(argand_layer_raster_line(d->raster,d->camera,(ArgandVec3){i*5,h,-50},(ArgandVec3){i*5,h,50},ink(f->line_color,f->alpha,lines)));
        TRY(argand_layer_raster_line(d->raster,d->camera,(ArgandVec3){-50,h,i*5},(ArgandVec3){50,h,i*5},ink(f->line_color,f->alpha,lines)));
    }
    const ArgandVec3 a[3] = {{-50,h,-50},{50,h,-50},{50,h,50}}, b[3] = {{-50,h,-50},{50,h,50},{-50,h,50}};
    TRY(argand_layer_raster_triangle(d->raster,d->camera,a,ink(f->matte_color,f->alpha*.18,matte)));
    return argand_layer_raster_triangle(d->raster,d->camera,b,ink(f->matte_color,f->alpha*.18,matte));
}

ArgandResult argand_simulation_shade(const ArgandSimSurfaceDraw *d, ArgandLayerInk *out)
{
    if (!d || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSimSurface *q = d->surface;
    if (!q) return ARGAND_RESULT_OK;
    const ArgandSurfaceResponseShade shade = {
        .wetness=d->response.wetness,.darkening=q->darkening,.wet_color={0,0,0,255},
        .heat=d->response.heat,.heat_strength=q->heat_strength,.heat_color=opaque(q->heat_color),
        .foam=q->foam ? d->foam : 0,.foam_color=opaque(q->foam_color)};
    ArgandRgba color = out->color;
    TRY(argand_surface_response_shade(&shade,color,&color));
    const double local = d->sink_wetness > d->water_wetness ? d->sink_wetness : d->water_wetness, dim = 1-.35*local;
    out->color = (ArgandRgba){(uint8_t)(color.red*dim),(uint8_t)(color.green*dim),(uint8_t)(color.blue*dim),255};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_paint_body(const ArgandSimBodyDraw *d)
{
    if (!d || !d->raster || !d->camera || !d->body) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandLayerInk fill = ink(d->body->color,1,d->tag);
    if (d->hull_vertices) {
        const ArgandSimHull *h = d->body->hull;
        for (size_t k = 0; k < h->triangle_count; ++k) {
            const ArgandVec3 face[3] = {d->hull_vertices[h->triangles[k].indices[0]],d->hull_vertices[h->triangles[k].indices[1]],
                                        d->hull_vertices[h->triangles[k].indices[2]]};
            TRY(argand_layer_raster_triangle(d->raster,d->camera,face,fill));
        }
        return ARGAND_RESULT_OK;
    }
    const ArgandVec3 p = d->state.position;
    const double r = d->body->sphere.radius ? d->body->sphere.radius : 1;
    const ArgandVec3 v[6] = {{p.x+r,p.y+0,p.z+0},{p.x+0,p.y+0,p.z+r},{p.x-r,p.y+0,p.z+0},{p.x+0,p.y+0,p.z-r},
                             {p.x+0,p.y+r,p.z+0},{p.x+0,p.y-r,p.z+0}};
    for (int k = 0; k < 4; ++k)
        for (int pole = 4; pole < 6; ++pole) {
            const ArgandVec3 face[3] = {v[k],v[(k+1)%4],v[pole]};
            TRY(argand_layer_raster_triangle(d->raster,d->camera,face,fill));
        }
    return ARGAND_RESULT_OK;
}

/* A splash is an 18-sided ring growing 3 units a second across the surface
 * it struck at 0.45; otherwise a trail at 0.55 behind a disc of its size. */
ArgandResult argand_simulation_paint_particle(const ArgandSimParticleDraw *d)
{
    if (!d || !d->raster || !d->camera || !d->particle || !d->emitter || !d->simulation) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSimParticle *p = d->particle;
    const ArgandMath *m = &d->simulation->def.o.math;
    const ArgandRgba color = d->emitter->color;
    if (p->phase == ARGAND_SIM_SPLASH) {
        const double radius = d->age*3;
        ArgandVec3 tangent = {1,0,0}, bitangent = {0,0,1}, normal = {0,1,0};
        if (p->contact) {
            normal = p->contact_normal;
            sim_basis(m,normal,&tangent,&bitangent);
        }
        const ArgandVec3 offset = sv_add(p->position,sv_scale(normal,.035));
        for (int k = 0; k < 18; ++k) {
            const ArgandVec3 u = sv_add(offset,sv_add(sv_scale(tangent,argand_math_cos(m,k*20)*radius),
                                                      sv_scale(bitangent,argand_math_sin(m,k*20)*radius)));
            const ArgandVec3 w = sv_add(offset,sv_add(sv_scale(tangent,argand_math_cos(m,(k+1)*20)*radius),
                                                      sv_scale(bitangent,argand_math_sin(m,(k+1)*20)*radius)));
            TRY(argand_layer_raster_line(d->raster,d->camera,u,w,ink(color,d->fade*.45,d->tag)));
        }
        return ARGAND_RESULT_OK;
    }
    const ArgandVec3 trail = sv_sub(p->position,sv_scale(p->velocity,d->emitter->trail_us/1e6));
    TRY(argand_layer_raster_line(d->raster,d->camera,trail,p->position,ink(color,d->fade*.55,d->tag)));
    return argand_layer_raster_point(d->raster,d->camera,p->position,p->size,ink(color,d->fade,d->tag));
}

ArgandResult argand_simulation_paint_deposit(const ArgandSimDepositDraw *d)
{
    if (!d || !d->raster || !d->camera || !d->deposit) return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_layer_raster_point(d->raster,d->camera,d->deposit->position,d->deposit->size,
                                     ink(d->deposit->color,d->fade,d->tag));
}

ArgandResult argand_simulation_paint_tile(const ArgandSimDepositDraw *d)
{
    if (!d || !d->raster || !d->camera || !d->tile) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandDepositShape *shape = &d->tile->shape;
    const ArgandLayerInk fill = ink(shape->color,sv_clamp(d->tile->count*.055,.08,.6)*d->fade,d->tag);
    if (shape->vertex_count >= 3) TRY(argand_layer_raster_triangle(d->raster,d->camera,shape->vertices,fill));
    if (shape->vertex_count == 4) {
        const ArgandVec3 second[3] = {shape->vertices[0],shape->vertices[2],shape->vertices[3]};
        TRY(argand_layer_raster_triangle(d->raster,d->camera,second,fill));
    }
    return ARGAND_RESULT_OK;
}

/* ---- Drawing ---------------------------------------------------------- */

static ArgandResult solid(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out)
{
    (void)user; (void)scalar;
    *out = view->background;
    return ARGAND_RESULT_OK;
}

static ArgandResult environment(const ArgandSimulation *s, ArgandCellSize cells, ArgandTimeUs now, ArgandLayerRaster *raster)
{
    const ArgandSimulationOptions *o = &s->def.o;
    const ArgandSimCamera *c = &o->camera;
    const ArgandBackdropLayer stock = {.kind=ARGAND_BACKDROP_LAYER_FIELD,.field={.color=solid,.grid=ARGAND_GLYPHS_SAMPLES,.sampling=o->sampling}};
    const ArgandBackdropView view = {.size=cells,.time=now,.background=opaque(o->background),
                                     .camera={.position=c->position,.yaw=c->yaw,.pitch=c->pitch,.roll=c->roll},
                                     .fov_degrees=c->fov ? c->fov : 60,.near_depth=c->near_plane ? c->near_plane : .15,
                                     .far_depth=c->far_plane ? c->far_plane : 500,.target=raster};
    return o->environment_count ? argand_backdrop_render(o->environment,o->environment_count,&view,NULL)
                                : argand_backdrop_render(&stock,1,&view,NULL);
}

static ArgandResult draw_mesh(const ArgandSimulation *s, ArgandLayerRaster *r, const ArgandLayerCamera *view, ArgandTimeUs now)
{
    const ArgandSimulationOptions *o = &s->def.o;
    const ArgandGlyphStyle sampling = sim_dictated(o->mesh_sampling,ARGAND_GLYPHS_HALF_BLOCK);
    double alpha[ARGAND_SIM_MAX_SURFACES+1], wet[ARGAND_SIM_MAX_SURFACES+1];
    for (uint32_t id = 0; id <= ARGAND_SIM_MAX_SURFACES; ++id) {
        alpha[id] = 1;
        wet[id] = 0;
        const ArgandSimSurface *q = sim_surface(s,id);
        if (!q) continue;
        if (q->flow) {
            FlowSampleFixed flow;
            TRY(sim_flow_at(s,sim_flow(s,q->flow),now,&flow));
            const double a = flow.ports[q->flow_stage+1].rate/q->reference_flux;
            alpha[id] = a < 0 ? 0 : a > 1 ? 1 : a;
        }
        const ArgandSimSink *k = sim_sink(s,id);
        if (k) {
            double sink[3];
            TRY(sim_sink_at(s,k,now,sink));
            wet[id] = sink[2];
        }
    }
    for (size_t i = 0; i < s->mesh_count; ++i) {
        const SimTriangle *t = &s->mesh[i];
        const ArgandSimSurface *q = sim_surface(s,t->t.surface);
        bool shown;
        ArgandSimSurfaceDraw d = {.simulation=s,.surface=q,.triangle=i,.now=now};
        TRY(argand_simulation_facet(s,i,now,&shown,d.vertices));
        if (!shown || (q && q->hidden)) continue;
        ArgandLayerInk fill = {.color=opaque(t->t.color),.alpha=t->t.alpha,
                               .tag={.owner=q ? 0x40000000u|t->t.surface : 2,.role=ARGAND_LAYER_FILL,.priority=0,.sampling=sampling}};
        if (q) {
            ArgandWaterCellSample held = {0};
            if (q->water) TRY(argand_water_cell_sample(&q->water_options,&s->water[i],now,&held));
            d.response = s->surfaces[t->t.surface].state;
            d.foam = s->foam[i].density;
            d.water_wetness = held.wetness;
            d.sink_wetness = wet[t->t.surface];
            d.flow_alpha = alpha[t->t.surface];
            fill.alpha = t->t.alpha*alpha[t->t.surface];
        } else d.flow_alpha = 1;
        TRY(o->painters.shade ? o->painters.shade(o->painters.user,&d,&fill) : argand_simulation_shade(&d,&fill));
        TRY(argand_layer_raster_triangle(r,view,d.vertices,fill));
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_bodies(const ArgandSimulation *s, ArgandLayerRaster *r, const ArgandLayerCamera *view)
{
    const ArgandSimulationOptions *o = &s->def.o;
    for (size_t i = 0; i < s->body_count; ++i) {
        const SimBody *b = &s->bodies[i];
        if (b->def.hidden) continue;
        ArgandVec3 stock[ARGAND_HULL_MAX_VERTICES], *vertices = stock;
        const size_t count = b->def.hull ? b->def.hull->vertex_count : 0;
        if (count > ARGAND_HULL_MAX_VERTICES && !(vertices = argand_heap_alloc(&s->allocator,count*sizeof(*vertices)))) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (count) sim_hull_vertices(b,vertices);
        const ArgandSimBodyDraw d = {.raster=r,.camera=view,.simulation=s,.body=&b->def,.state=b->state,
                                     .hull_vertices=b->def.hull ? vertices : NULL,
                                     .tag={.owner=0x41000000u|b->id,.role=ARGAND_LAYER_FILL,.priority=0,
                                           .sampling=sim_dictated(o->mesh_sampling,ARGAND_GLYPHS_HALF_BLOCK)}};
        const ArgandResult painted = o->painters.body ? o->painters.body(o->painters.user,&d) : argand_simulation_paint_body(&d);
        if (vertices != stock) argand_heap_free(&s->allocator,vertices);
        if (painted) return painted;
    }
    return ARGAND_RESULT_OK;
}

static const SimEmitter *emitter_of(const ArgandSimulation *s, uint64_t user)
{
    const SimEmitter *e = &s->emitters[sim_slot(user)];
    return e->used && e->generation == sim_generation(user) ? e : NULL;
}

static ArgandResult draw_particles(const ArgandSimulation *s, ArgandLayerRaster *r, const ArgandLayerCamera *view, ArgandTimeUs now)
{
    ArgandParticleState *states;
    size_t count;
    TRY(sim_particle_states(s,&states,&count));
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < count && !result; ++i) {
        const ArgandParticleState *p = &states[i];
        const SimEmitter *slot = emitter_of(s,p->user);
        if (!slot) continue;
        const ArgandSimEmitter *e = &slot->def;
        const double age = (double)(uint32_t)(s->step-p->born_step)/s->rate, life = p->life_steps/(double)s->rate;
        double fade = sv_clamp(age/(e->birth_fade_us/1e6+.001),0,1)*sv_clamp((life-age)/(e->death_fade_us/1e6+.001),0,1)*e->alpha;
        const ArgandTimeUs tail = e->tail_us ? e->tail_us : 3000000;
        if (slot->stopping && e->ending == ARGAND_SIM_ENDING_DISSOLVE)
            fade *= 1-sv_clamp((double)(sim_step_time(s,s->step)-slot->stop_us)/(double)tail,0,1);
        if (slot->stopping && e->ending == ARGAND_SIM_ENDING_QUENCH) fade *= p->heat;
        const ArgandSimParticle particle = sim_particle_of(s,p);
        const ArgandSimParticleDraw d = {.raster=r,.camera=view,.simulation=s,.emitter=e,.particle=&particle,.step=s->step,.now=now,
                                         .age=age,.life=life,.fade=fade,.ending=slot->stopping,
                                         .tag={.owner=0x20000000u|(p->slot+1),.role=ARGAND_LAYER_DETAIL,.priority=2,
                                               .sampling=sim_dictated(e->sampling,ARGAND_GLYPHS_BRAILLE)},
                                         .stop_us=slot->stopping ? slot->stop_us : 0};
        result = e->paint ? e->paint(e->user,&d) : argand_simulation_paint_particle(&d);
    }
    argand_heap_free(&s->allocator,states);
    return result;
}

static ArgandResult draw_deposits(const ArgandSimulation *s, ArgandLayerRaster *r, const ArgandLayerCamera *view, ArgandTimeUs now)
{
    const ArgandSimulationOptions *o = &s->def.o;
    const ArgandTimeUs at = sim_step_time(s,s->step);
    size_t capacity, tiles;
    TRY(argand_deposits_capacity(s->deposits,&capacity,&tiles));
    for (size_t i = 0; i < capacity; ++i) {
        bool used;
        ArgandDeposit d;
        TRY(argand_deposits_get(s->deposits,i,&used,&d));
        if (!used) continue;
        ArgandDepositRules rules;
        double fade;
        TRY(argand_deposits_rules(s->deposits,d.surface,&rules));
        TRY(argand_deposits_fade(&rules,d.at_us,at,&fade));
        const SimEmitter *slot = emitter_of(s,d.user);
        const ArgandSimEmitter *e = slot ? &slot->def : NULL;
        const ArgandSimParticle particle = sim_particle_of(s,&d.particle);
        const ArgandSimDepositDraw draw = {.raster=r,.camera=view,.simulation=s,.emitter=e,.particle=&particle,.deposit=&d,.slot=i,
                                           .now=now,.fade=.7*fade,
                                           .tag={.owner=0x30000000u|(uint32_t)(i+1),.role=ARGAND_LAYER_DETAIL,.priority=2,
                                                 .sampling=sim_dictated(e ? e->sampling : ARGAND_GLYPHS_HYBRID,ARGAND_GLYPHS_BRAILLE)}};
        TRY(e && e->paint_deposit ? e->paint_deposit(e->user,&draw) : argand_simulation_paint_deposit(&draw));
    }
    for (size_t i = 0; i < tiles; ++i) {
        bool used;
        ArgandDepositTile t;
        TRY(argand_deposits_tile(s->deposits,i,&used,&t));
        if (!used) continue;
        ArgandDepositRules rules;
        double fade;
        TRY(argand_deposits_rules(s->deposits,t.surface,&rules));
        TRY(argand_deposits_fade(&rules,t.at_us,at,&fade));
        const SimEmitter *slot = emitter_of(s,t.first.user);
        const ArgandSimParticle particle = sim_particle_of(s,&t.first.particle);
        const ArgandLayerTag tag = t.surface ? (ArgandLayerTag){.owner=0x40010000u|(uint32_t)(i+1),.role=ARGAND_LAYER_FILL,.priority=0,
                                                                .sampling=sim_dictated(o->mesh_sampling,ARGAND_GLYPHS_HALF_BLOCK)}
                                         : (ArgandLayerTag){.owner=3,.role=ARGAND_LAYER_FILL,.priority=0,
                                                            .sampling=sim_dictated(o->floor.sampling,ARGAND_GLYPHS_HALF_BLOCK)};
        const ArgandSimDepositDraw draw = {.raster=r,.camera=view,.simulation=s,.emitter=slot ? &slot->def : NULL,.particle=&particle,
                                           .tile=&t,.slot=i,
                                           .now=now,.fade=fade,.tag=tag};
        TRY(o->painters.tile ? o->painters.tile(o->painters.user,&draw) : argand_simulation_paint_tile(&draw));
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_draw_with(const ArgandSimulation *s, ArgandLayerRaster *raster, ArgandTimeUs now, const ArgandSimulationDraw *draw)
{
    if (!s || !raster) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned geometry = ARGAND_SIM_DRAW_FLOOR|ARGAND_SIM_DRAW_MESH|ARGAND_SIM_DRAW_BODIES|ARGAND_SIM_DRAW_PARTICLES|ARGAND_SIM_DRAW_DEPOSITS;
    const unsigned parts = draw && draw->parts ? draw->parts : ~0u;
    const ArgandCellSize samples = argand_layer_raster_samples(raster), cells = {samples.columns/2,samples.rows/4};
    const ArgandSimulationOptions *o = &s->def.o;
    if (parts & ARGAND_SIM_DRAW_ENVIRONMENT) TRY(environment(s,cells,now,raster));
    if (!(parts & geometry)) return ARGAND_RESULT_OK;
    ArgandLayerCamera view;
    if (draw && draw->camera) view = *draw->camera;
    else TRY(argand_simulation_camera(s,cells,&view));
    if ((parts & ARGAND_SIM_DRAW_FLOOR) && o->floor.visible) {
        const ArgandSimFloorDraw d = {.raster=raster,.camera=&view,.simulation=s,.floor=&o->floor,.wetness=s->floor_wetness};
        TRY(o->painters.floor ? o->painters.floor(o->painters.user,&d) : argand_simulation_paint_floor(&d));
    }
    if (parts & ARGAND_SIM_DRAW_MESH) TRY(draw_mesh(s,raster,&view,now));
    if (parts & ARGAND_SIM_DRAW_BODIES) TRY(draw_bodies(s,raster,&view));
    if (parts & ARGAND_SIM_DRAW_PARTICLES) {
        TRY(draw_particles(s,raster,&view,now));
        if (o->painters.particles) TRY(o->painters.particles(o->painters.user,s,raster,&view,now));
    }
    return parts & ARGAND_SIM_DRAW_DEPOSITS ? draw_deposits(s,raster,&view,now) : ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_draw(const ArgandSimulation *s, ArgandLayerRaster *raster, ArgandTimeUs now)
{
    return argand_simulation_draw_with(s,raster,now,NULL);
}

/* ---- The tree node ---------------------------------------------------- */

typedef struct View {
    ArgandAllocator allocator;
    ArgandSimulation *simulation;
    ArgandLayerRasterOptions raster;
    ArgandLayerResolve resolve;
    void *resolve_user;
    ArgandCellSize preferred;
} View;

static void dispose_view(void *value)
{
    View *v = value;
    const ArgandAllocator a = v->allocator;
    argand_simulation_destroy(v->simulation);
    argand_heap_free(&a,v);
}

static ArgandResult measure_view(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const View *v = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit(v->preferred,bounds);
    if (bounds.columns.bounded) out->columns = bounds.columns.max;
    if (bounds.rows.bounded) out->rows = bounds.rows.max;
    return ARGAND_RESULT_OK;
}

static ArgandResult update_view(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    View *v = value;
    TRY(argand_simulation_advance(v->simulation,info.now));
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (info.motion == ARGAND_MOTION_FULL) {
        const ArgandTimeUs next = sim_step_time(v->simulation,v->simulation->step+1);
        reply->next = (ArgandDeadline){.scheduled=true,.at=next > info.now ? next : info.now+1};
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const View *v = value;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ArgandLayerRasterOptions *o = &v->raster;
    const ArgandLayerRasterOptions ro = {.cells=assigned,.layers=o->layers,.kept_layers=o->kept_layers,.depth_scale=o->depth_scale,
                                         .merge_depth=o->merge_depth,
                                         .sampling=o->sampling ? o->sampling : v->simulation->def.o.sampling,
                                         .glyphs=o->glyphs};
    ArgandLayerRaster *raster = NULL;
    ArgandResult r = argand_layer_raster_create(argand_allocator_arg(&v->allocator),&ro,&raster);
    if (!r) r = argand_layer_raster_clear(raster,opaque(v->simulation->def.o.background));
    if (!r) r = argand_simulation_draw(v->simulation,raster,argand_paint_time(paint));
    if (!r) r = argand_layer_raster_paint(raster,paint,(ArgandCellPoint){0,0},v->resolve,v->resolve_user);
    argand_layer_raster_destroy(raster);
    return r;
}

static const ArgandComponentOps view_ops = {.measure=measure_view,.layout=argand_control_leaf,.update=update_view,.paint=paint_view,
                                            .event=NULL,.dispose=dispose_view};

ArgandResult argand_simulation_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandSimulationViewOptions *options,
                                          ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree,parent,out);
    if (r) return r;
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    View *v = argand_heap_zalloc(&tree->allocator,sizeof *v);
    r = v ? argand_simulation_create(argand_allocator_arg(&tree->allocator),&options->simulation,&v->simulation)
          : ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (r) { argand_heap_free(&tree->allocator,v); return r; }
    v->allocator = tree->allocator;
    v->raster = options->raster;
    v->resolve = options->resolve;
    v->resolve_user = options->resolve_user;
    v->preferred = options->preferred;
    r = argand_tree_mount(tree,parent,&view_ops,v,mount,out);
    if (r) dispose_view(v);
    else argand_tree_describes(tree,*out,argand_reading_drawing);
    return r;
}

static ArgandResult view_lookup(ArgandTree *tree, ArgandNodeId node, View **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    TRY(argand_control_lookup(tree,node,&view_ops,&state));
    *out = state;
    return ARGAND_RESULT_OK;
}

static ArgandResult view_set(ArgandTree *tree, ArgandNodeId node, const ArgandSimulationViewOptions *options, bool timed, ArgandTimeUs at)
{
    View *v;
    TRY(view_lookup(tree,node,&v));
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    const ArgandResult r = timed ? argand_simulation_set_at(v->simulation,&options->simulation,at)
                             : argand_simulation_set(v->simulation,&options->simulation);
    tree->busy = false;
    if (r) return r;
    v->raster = options->raster;
    v->resolve = options->resolve;
    v->resolve_user = options->resolve_user;
    v->preferred = options->preferred;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandSimulationViewOptions *options)
{
    return view_set(tree,node,options,false,0);
}

ArgandResult argand_simulation_view_set_at(ArgandTree *tree, ArgandNodeId node, const ArgandSimulationViewOptions *options, ArgandTimeUs at_us)
{
    return view_set(tree,node,options,true,at_us);
}

ArgandResult argand_simulation_view_get(ArgandTree *tree, ArgandNodeId node, ArgandSimulation **out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    View *v;
    TRY(view_lookup(tree,node,&v));
    *out = v->simulation;
    return ARGAND_RESULT_OK;
}
