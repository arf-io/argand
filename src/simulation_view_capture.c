/* The running state of a simulation as little-endian bytes with a
 * trailing checksum, and its restore. */
#include "simulation_view_internal.h"

/* 1 and 2 are the same bytes: the number went up with nothing else, so both are read. */
enum { MAGIC = 0x4e545356u, VERSION = 2 };

typedef struct Out { uint8_t *p; size_t n, capacity; } Out;
typedef struct In { const uint8_t *p; size_t n, at; bool bad; } In;

static void put(Out *o, const void *bytes, size_t n)
{
    if (o->p && o->n+n <= o->capacity) memcpy(o->p+o->n,bytes,n);
    o->n += n;
}
static void u64(Out *o, uint64_t v)
{
    uint8_t b[8];
    for (int k = 0; k < 8; ++k) b[k] = (uint8_t)(v >> (8*k));
    put(o,b,8);
}
static void f64(Out *o, double v) { uint64_t bits; memcpy(&bits,&v,8); u64(o,bits); }
static void vec(Out *o, ArgandVec3 v) { f64(o,v.x); f64(o,v.y); f64(o,v.z); }
static void rgba(Out *o, ArgandRgba c) { u64(o,(uint64_t)c.red | (uint64_t)c.green << 8 | (uint64_t)c.blue << 16 | (uint64_t)c.alpha << 24); }

static uint64_t g64(In *i)
{
    if (i->at+8 > i->n) { i->bad = true; return 0; }
    uint64_t v = 0;
    for (int k = 0; k < 8; ++k) v |= (uint64_t)i->p[i->at+k] << (8*k);
    i->at += 8;
    return v;
}
static double gf(In *i) { const uint64_t bits = g64(i); double v; memcpy(&v,&bits,8); return v; }
static ArgandVec3 gv(In *i) { ArgandVec3 v; v.x = gf(i); v.y = gf(i); v.z = gf(i); return v; }
static ArgandRgba gc(In *i) { const uint64_t v = g64(i); return (ArgandRgba){(uint8_t)v,(uint8_t)(v >> 8),(uint8_t)(v >> 16),(uint8_t)(v >> 24)}; }

static uint64_t fnv(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603u;
    for (size_t k = 0; k < n; ++k) { h ^= p[k]; h *= 1099511628211u; }
    return h;
}

static void particle(Out *o, const ArgandParticleState *p)
{
    u64(o,p->ordinal); u64(o,p->serial); u64(o,p->slot); u64(o,p->born_step); u64(o,p->life_steps); u64(o,p->phase);
    for (int k = 0; k < 3; ++k) f64(o,p->position[k]);
    for (int k = 0; k < 3; ++k) f64(o,p->velocity[k]);
    f64(o,p->size); f64(o,p->angle); f64(o,p->heat); u64(o,p->user); u64(o,p->settled);
}
static ArgandParticleState get_particle(In *i)
{
    ArgandParticleState p = {0};
    p.ordinal = g64(i); p.serial = g64(i); p.slot = (uint32_t)g64(i); p.born_step = (uint32_t)g64(i);
    p.life_steps = (uint32_t)g64(i); p.phase = (uint32_t)g64(i);
    for (int k = 0; k < 3; ++k) p.position[k] = gf(i);
    for (int k = 0; k < 3; ++k) p.velocity[k] = gf(i);
    p.size = gf(i); p.angle = gf(i); p.heat = gf(i); p.user = g64(i); p.settled = g64(i) != 0;
    return p;
}

static void deposit(Out *o, const ArgandDeposit *d)
{
    u64(o,d->id); u64(o,d->surface); u64(o,d->group);
    for (int k = 0; k < 4; ++k) u64(o,(uint64_t)d->key[k]);
    u64(o,d->kind); vec(o,d->position); vec(o,d->normal); f64(o,d->size); f64(o,d->angle); f64(o,d->mass);
    rgba(o,d->color); u64(o,d->user); particle(o,&d->particle); u64(o,d->at_us);
}
static ArgandDeposit get_deposit(In *i)
{
    ArgandDeposit d = {0};
    d.id = g64(i); d.surface = (uint32_t)g64(i); d.group = (uint32_t)g64(i);
    for (int k = 0; k < 4; ++k) d.key[k] = (int64_t)g64(i);
    d.kind = g64(i); d.position = gv(i); d.normal = gv(i); d.size = gf(i); d.angle = gf(i); d.mass = gf(i);
    d.color = gc(i); d.user = g64(i); d.particle = get_particle(i); d.at_us = g64(i);
    return d;
}

static ArgandResult write_state(const ArgandSimulation *s, Out *o)
{
    u64(o,MAGIC); u64(o,VERSION); u64(o,s->rate); u64(o,s->capacity); u64(o,s->mesh_count);
    u64(o,s->step); f64(o,s->floor_wetness); u64(o,s->mesh_generation); u64(o,s->next_generation);
    for (uint32_t id = 1; id <= ARGAND_SIM_MAX_SURFACES; ++id)
        if (s->surfaces[id].used) { u64(o,id); f64(o,s->surfaces[id].state.wetness); f64(o,s->surfaces[id].state.heat); }
    u64(o,0);
    for (size_t i = 0; i < s->mesh_count; ++i) {
        const ArgandFoamCell *f = &s->foam[i];
        f64(o,f->density); f64(o,f->generated); f64(o,f->decayed); f64(o,f->saturated);
        f64(o,s->transfer[i].incoming); f64(o,s->transfer[i].outgoing);
        f64(o,s->water[i].received); f64(o,s->water[i].stored); u64(o,s->water[i].at_us);
    }
    for (size_t k = 0; k < s->body_count; ++k) {
        const SimBody *b = &s->bodies[k];
        u64(o,b->id); vec(o,b->state.position); vec(o,b->state.velocity); vec(o,b->state.normal);
        f64(o,b->state.immersion); f64(o,b->state.buoyant_force);
        for (int j = 0; j < 4; ++j) f64(o,b->orientation[j]);
        vec(o,b->angular_velocity);
    }
    u64(o,0);
    for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k) {
        const SimEmitter *e = &s->emitters[k];
        u64(o,e->used ? e->def.id : 0);
        if (!e->used) continue;
        u64(o,e->generation); u64(o,e->scheduled); u64(o,e->stopping); u64(o,e->stop_us);
    }
    u64(o,s->birth_base); u64(o,s->birth_count);
    for (size_t k = 0; k < s->birth_count; ++k) { u64(o,s->births[k].step); u64(o,s->births[k].emitter); u64(o,s->births[k].ordinal); }
    ArgandParticleClock clock;
    ArgandResult r = argand_particle_emitter_clock(s->particles,&clock);
    if (r) return r;
    u64(o,clock.step); u64(o,clock.next_ordinal); u64(o,clock.next_serial); u64(o,clock.exhausted);
    size_t count;
    r = argand_particle_emitter_states(s->particles,NULL,0,&count);
    if (r) return r;
    ArgandParticleState *states = count ? argand_heap_alloc(&s->allocator,count*sizeof(ArgandParticleState)) : NULL;
    if (count && !states) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (count) r = argand_particle_emitter_states(s->particles,states,count,&count);
    u64(o,count);
    for (size_t k = 0; !r && k < count; ++k) particle(o,&states[k]);
    argand_heap_free(&s->allocator,states);
    if (r) return r;
    for (uint32_t k = 0; k < s->capacity; ++k) { u64(o,s->contact_used[k]); vec(o,s->contact_normal[k]); }
    size_t capacity, tiles;
    r = argand_deposits_capacity(s->deposits,&capacity,&tiles);
    if (r) return r;
    u64(o,capacity); u64(o,tiles);
    for (size_t k = 0; k < capacity; ++k) {
        bool used;
        ArgandDeposit d;
        r = argand_deposits_get(s->deposits,k,&used,&d);
        if (r) return r;
        u64(o,used);
        if (used) deposit(o,&d);
    }
    for (size_t k = 0; k < tiles; ++k) {
        bool used;
        ArgandDepositTile t;
        r = argand_deposits_tile(s->deposits,k,&used,&t);
        if (r) return r;
        u64(o,used);
        if (!used) continue;
        u64(o,t.surface); u64(o,t.group);
        for (int j = 0; j < 4; ++j) u64(o,(uint64_t)t.key[j]);
        u64(o,t.kind); vec(o,t.normal);
        for (int j = 0; j < 4; ++j) vec(o,t.shape.vertices[j]);
        u64(o,t.shape.vertex_count); rgba(o,t.shape.color); u64(o,t.shape.user);
        u64(o,t.count); f64(o,t.mass); u64(o,t.released); u64(o,t.opened_us); u64(o,t.at_us);
        deposit(o,&t.first);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_simulation_capture(const ArgandSimulation *s, void *buffer, size_t capacity, size_t *size)
{
    if (!s || !size || (!buffer && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Out measure = {0};
    ArgandResult r = write_state(s,&measure);
    if (r) return r;
    *size = measure.n+8;
    if (!buffer) return ARGAND_RESULT_OK;
    if (capacity < *size) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    Out o = {.p=buffer,.capacity=capacity};
    r = write_state(s,&o);
    if (r) return r;
    u64(&o,fnv(buffer,measure.n));
    return ARGAND_RESULT_OK;
}

typedef struct Restored {
    ArgandSurfaceResponse surfaces[ARGAND_SIM_MAX_SURFACES+1];
    SimEmitter emitters[ARGAND_SIM_MAX_EMITTERS];
} Restored;

ArgandResult argand_simulation_restore(ArgandSimulation *s, const void *buffer, size_t size)
{
    if (!s || !buffer || size < 16) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint8_t *bytes = buffer;
    In tail = {.p=bytes,.n=size,.at=size-8};
    if (g64(&tail) != fnv(bytes,size-8)) return ARGAND_RESULT_INVALID_ARGUMENT;
    In in = {.p=bytes,.n=size-8};
    In *i = &in;
    const uint64_t magic = g64(i), version = g64(i);
    if (magic != MAGIC || version < 1 || version > VERSION || g64(i) != s->rate || g64(i) != s->capacity || g64(i) != s->mesh_count)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandAllocator *a = &s->allocator;
    Restored *x = argand_heap_zalloc(a,sizeof(*x));
    /* By the simulation's own order; an id of none has not been read. */
    SimBody *bodies = s->body_count ? argand_heap_zalloc(a,s->body_count*sizeof(*bodies)) : NULL;
    ArgandFoamCell *foam = s->mesh_count ? argand_heap_alloc(a,s->mesh_count*sizeof(ArgandFoamCell)) : NULL;
    ArgandFoamTransfer *transfer = s->mesh_count ? argand_heap_alloc(a,s->mesh_count*sizeof(ArgandFoamTransfer)) : NULL;
    ArgandWaterCell *water = s->mesh_count ? argand_heap_alloc(a,s->mesh_count*sizeof(ArgandWaterCell)) : NULL;
    ArgandVec3 *normals = argand_heap_alloc(a,s->capacity*sizeof(ArgandVec3));
    bool *contacts = argand_heap_alloc(a,s->capacity*sizeof(bool));
    ArgandParticleState *states = NULL;
    SimBirth *births = NULL;
    ArgandDeposits *store = NULL;
    ArgandResult r = !x || (s->body_count && !bodies) || !normals || !contacts || (s->mesh_count && (!foam || !transfer || !water)) ? ARGAND_RESULT_ALLOCATION_FAILED
                                                                                                 : ARGAND_RESULT_OK;
    const uint64_t step = g64(i);
    const double floor_wetness = gf(i);
    const uint64_t mesh_generation = g64(i), next_generation = g64(i);
    for (uint64_t id = g64(i); !r && id && !i->bad; id = g64(i)) {
        if (id > ARGAND_SIM_MAX_SURFACES || !s->surfaces[id].used) { r = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        x->surfaces[id].wetness = gf(i);
        x->surfaces[id].heat = gf(i);
    }
    for (size_t k = 0; !r && k < s->mesh_count; ++k) {
        foam[k] = (ArgandFoamCell){.density=gf(i),.generated=gf(i),.decayed=gf(i),.saturated=gf(i)};
        transfer[k].incoming = gf(i);
        transfer[k].outgoing = gf(i);
        water[k].received = gf(i);
        water[k].stored = gf(i);
        water[k].at_us = g64(i);
    }
    for (uint64_t id = g64(i); !r && id && !i->bad; id = g64(i)) {
        size_t k = 0;
        while (k < s->body_count && s->bodies[k].id != id) ++k;
        if (k == s->body_count || bodies[k].id) { r = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        SimBody *b = &bodies[k];
        b->id = s->bodies[k].id;
        b->state.position = gv(i); b->state.velocity = gv(i); b->state.normal = gv(i);
        b->state.immersion = gf(i); b->state.buoyant_force = gf(i);
        for (int j = 0; j < 4; ++j) b->orientation[j] = gf(i);
        b->angular_velocity = gv(i);
    }
    for (size_t k = 0; !r && k < s->body_count; ++k) if (!bodies[k].id) r = ARGAND_RESULT_INVALID_ARGUMENT;
    /* Emitters return to their captured slots: a definition made again from
     * the same record may have given them others. */
    int from[ARGAND_SIM_MAX_EMITTERS];
    for (uint32_t k = 0; !r && k < ARGAND_SIM_MAX_EMITTERS; ++k) {
        const uint64_t id = g64(i);
        from[k] = -1;
        if (!id) continue;
        for (uint32_t j = 0; j < ARGAND_SIM_MAX_EMITTERS; ++j)
            if (s->emitters[j].used && s->emitters[j].def.id == id) from[k] = (int)j;
        if (from[k] < 0) { r = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        x->emitters[k].used = true;
        x->emitters[k].generation = (uint32_t)g64(i);
        x->emitters[k].scheduled = g64(i);
        x->emitters[k].stopping = g64(i) != 0;
        x->emitters[k].stop_us = g64(i);
    }
    size_t captured = 0, current = 0;
    for (uint32_t k = 0; !r && k < ARGAND_SIM_MAX_EMITTERS; ++k) { captured += x->emitters[k].used; current += s->emitters[k].used; }
    if (!r && captured != current) r = ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t birth_base = g64(i), birth_count = g64(i);
    if (!r && (i->bad || birth_count > (i->n-i->at)/24)) r = ARGAND_RESULT_INVALID_ARGUMENT;
    if (!r && birth_count && !(births = argand_heap_alloc(a,(size_t)birth_count*sizeof(SimBirth)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint64_t k = 0; !r && k < birth_count; ++k) {
        births[k].step = g64(i);
        births[k].emitter = (uint32_t)g64(i);
        births[k].ordinal = g64(i);
        if (births[k].emitter >= ARGAND_SIM_MAX_EMITTERS) r = ARGAND_RESULT_INVALID_ARGUMENT;
    }
    ArgandParticleClock clock = {0};
    clock.step = g64(i); clock.next_ordinal = g64(i); clock.next_serial = g64(i); clock.exhausted = g64(i) != 0;
    const uint64_t count = g64(i);
    if (!r && (i->bad || count > s->capacity)) r = ARGAND_RESULT_INVALID_ARGUMENT;
    if (!r && count && !(states = argand_heap_alloc(a,(size_t)count*sizeof(ArgandParticleState)))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint64_t k = 0; !r && k < count; ++k) states[k] = get_particle(i);
    for (uint32_t k = 0; !r && k < s->capacity; ++k) { contacts[k] = g64(i) != 0; normals[k] = gv(i); }
    size_t capacity = 0, tiles = 0;
    if (!r) r = argand_deposits_capacity(s->deposits,&capacity,&tiles);
    if (!r && (g64(i) != capacity || g64(i) != tiles)) r = ARGAND_RESULT_INVALID_ARGUMENT;
    if (!r) r = argand_deposits_create(argand_allocator_arg(a),&(ArgandDepositsOptions){.capacity=(uint32_t)capacity,.tile_capacity=(uint32_t)tiles,
                                                                                       .max_capacity=s->def.o.limits.max_deposits},&store);
    if (!r) r = argand_deposits_copy(s->deposits,store);
    for (size_t k = 0; !r && k < capacity && !i->bad; ++k) {
        const bool used = g64(i) != 0;
        ArgandDeposit d = used ? get_deposit(i) : (ArgandDeposit){0};
        r = argand_deposits_put(store,k,used,&d);
    }
    for (size_t k = 0; !r && k < tiles && !i->bad; ++k) {
        const bool used = g64(i) != 0;
        ArgandDepositTile t = {0};
        if (used) {
            t.surface = (uint32_t)g64(i); t.group = (uint32_t)g64(i);
            for (int j = 0; j < 4; ++j) t.key[j] = (int64_t)g64(i);
            t.kind = g64(i); t.normal = gv(i);
            for (int j = 0; j < 4; ++j) t.shape.vertices[j] = gv(i);
            t.shape.vertex_count = (uint32_t)g64(i); t.shape.color = gc(i); t.shape.user = g64(i);
            t.count = (uint32_t)g64(i); t.mass = gf(i); t.released = g64(i); t.opened_us = g64(i); t.at_us = g64(i);
            t.first = get_deposit(i);
        }
        r = argand_deposits_put_tile(store,k,used,&t);
    }
    if (!r && (i->bad || i->at != i->n || clock.step != step)) r = ARGAND_RESULT_INVALID_ARGUMENT;
    /* The emitter refuses bad states before changing anything. */
    if (!r) r = argand_particle_emitter_restore(s->particles,&clock,states,(size_t)count);
    if (!r) {
        r = argand_deposits_copy(store,s->deposits);
        s->step = step;
        s->floor_wetness = floor_wetness;
        s->mesh_generation = mesh_generation;
        s->next_generation = next_generation;
        for (uint32_t id = 1; id <= ARGAND_SIM_MAX_SURFACES; ++id) if (s->surfaces[id].used) s->surfaces[id].state = x->surfaces[id];
        if (s->mesh_count) {
            memcpy(s->foam,foam,s->mesh_count*sizeof(ArgandFoamCell));
            memcpy(s->transfer,transfer,s->mesh_count*sizeof(ArgandFoamTransfer));
            memcpy(s->water,water,s->mesh_count*sizeof(ArgandWaterCell));
        }
        for (size_t k = 0; k < s->body_count; ++k) {
            s->bodies[k].state = bodies[k].state;
            memcpy(s->bodies[k].orientation,bodies[k].orientation,sizeof(bodies[k].orientation));
            s->bodies[k].angular_velocity = bodies[k].angular_velocity;
        }
        SimEmitter seated[ARGAND_SIM_MAX_EMITTERS];
        memset(seated,0,sizeof(seated));
        for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k) if (from[k] >= 0) seated[k] = s->emitters[from[k]];
        memcpy(s->emitters,seated,sizeof(seated));
        for (uint32_t k = 0; k < ARGAND_SIM_MAX_EMITTERS; ++k) {
            if (!s->emitters[k].used) continue;
            s->emitters[k].generation = x->emitters[k].generation;
            s->emitters[k].scheduled = x->emitters[k].scheduled;
            s->emitters[k].stopping = x->emitters[k].stopping;
            s->emitters[k].stop_us = x->emitters[k].stop_us;
        }
        argand_heap_free(a,s->births);
        s->births = births;
        s->birth_count = s->birth_capacity = (size_t)birth_count;
        s->birth_base = birth_base;
        births = NULL;
        memcpy(s->contact_used,contacts,s->capacity*sizeof(bool));
        memcpy(s->contact_normal,normals,s->capacity*sizeof(ArgandVec3));
    }
    argand_deposits_destroy(store);
    argand_heap_free(a,bodies);
    argand_heap_free(a,births);
    argand_heap_free(a,states);
    argand_heap_free(a,x);
    argand_heap_free(a,foam);
    argand_heap_free(a,transfer);
    argand_heap_free(a,water);
    argand_heap_free(a,normals);
    argand_heap_free(a,contacts);
    return r;
}

/* ---- Definitions as canonical bytes ----------------------------------- */

/* Users and contexts are left out: a definition realized again (a scene's
 * rollback making fresh callback instances) is the same definition. */
static void ptr(Out *o, const void *p) { (void)o; (void)p; }
static void fptr(Out *o, void (*f)(void)) { u64(o,(uint64_t)(uintptr_t)f); }
static void math(Out *o, const ArgandMath *m)
{
    u64(o,m->source); u64(o,m->unit); fptr(o,(void (*)(void))m->sine); fptr(o,(void (*)(void))m->cosine);
    fptr(o,(void (*)(void))m->arc_tangent); fptr(o,(void (*)(void))m->square_root); fptr(o,(void (*)(void))m->length); ptr(o,m->user);
}
static void mix_rules(Out *o, const ArgandMixRules *r)
{
    u64(o,r->rounding); u64(o,r->flatten); u64(o,r->scale); fptr(o,(void (*)(void))r->classify); fptr(o,(void (*)(void))r->mix); ptr(o,r->user);
}
/* A backdrop layer by its fields and formulas, never its users or padding. */
static void layer(Out *o, const ArgandBackdropLayer *l)
{
    u64(o,l->kind);
    const ArgandBackdropField *f = &l->field;
    fptr(o,(void (*)(void))f->scalar); fptr(o,(void (*)(void))f->color); fptr(o,(void (*)(void))f->threshold);
    fptr(o,(void (*)(void))f->contrast); ptr(o,f->user); u64(o,f->grid); u64(o,f->sampling); u64(o,f->average); rgba(o,f->background);
    const ArgandStarfield *s = &l->stars;
    u64(o,s->source); f64(o,s->cell_size); f64(o,s->radius); u64(o,s->per_cell); u64(o,s->max_extent); u64(o,s->cull);
    u64(o,s->mirror_z); u64(o,s->count); u64(o,s->output); f64(o,s->trail_limit); fptr(o,(void (*)(void))s->star);
    fptr(o,(void (*)(void))s->look); fptr(o,(void (*)(void))s->project); fptr(o,(void (*)(void))s->visible); ptr(o,s->user);
    mix_rules(o,&s->paint); u64(o,s->tag.owner); u64(o,s->tag.role); u64(o,s->tag.priority); u64(o,s->tag.sampling);
    fptr(o,(void (*)(void))l->cells.cell); ptr(o,l->cells.user); mix_rules(o,&l->cells.paint);
    fptr(o,(void (*)(void))l->paint.paint); ptr(o,l->paint.user);
}
static void rules(Out *o, const ArgandDepositRules *r)
{
    u64(o,r->max_individual); u64(o,r->max_tiles); u64(o,r->overflow); u64(o,r->retention_us); u64(o,r->fade_us);
    f64(o,r->normal_agreement); u64(o,r->tile_color);
}

static void definition(Out *o, const SimDefinition *d)
{
    const ArgandSimulationOptions *x = &d->o;
    rgba(o,x->background); u64(o,x->sampling); u64(o,x->mesh_sampling);
    const ArgandSimCamera *c = &x->camera;
    vec(o,c->position); f64(o,c->yaw); f64(o,c->pitch); f64(o,c->roll); f64(o,c->fov); f64(o,c->span); u64(o,c->orthographic);
    u64(o,c->columns); u64(o,c->rows); f64(o,c->near_plane); f64(o,c->far_plane);
    u64(o,x->environment_count);
    for (size_t i = 0; i < x->environment_count; ++i) layer(o,&x->environment[i]);
    const ArgandSimFloor *f = &x->floor;
    u64(o,f->enabled); u64(o,f->visible); f64(o,f->height); f64(o,f->restitution); f64(o,f->friction); f64(o,f->settle_speed);
    f64(o,f->reentrain_speed); f64(o,f->cell_size); f64(o,f->alpha); f64(o,f->evaporation); f64(o,f->wetness_gain);
    rules(o,&f->deposits); u64(o,f->sampling); rgba(o,f->line_color); rgba(o,f->matte_color);
    u64(o,x->triangle_count);
    for (size_t i = 0; i < x->triangle_count; ++i) {
        const ArgandSimTriangle *t = &x->triangles[i];
        vec(o,t->vertices[0]); vec(o,t->vertices[1]); vec(o,t->vertices[2]); rgba(o,t->color); f64(o,t->alpha); u64(o,t->surface);
    }
    u64(o,x->surface_count);
    for (size_t i = 0; i < x->surface_count; ++i) {
        const ArgandSimSurface *q = &x->surfaces[i];
        u64(o,q->id); u64(o,q->hidden); u64(o,q->passive);
        f64(o,q->response.wetness_gain); f64(o,q->response.evaporation); f64(o,q->response.thermal_evaporation);
        f64(o,q->response.heat_gain); f64(o,q->response.cooling); f64(o,q->darkening); f64(o,q->heat_strength); rgba(o,q->heat_color);
        f64(o,q->restitution); f64(o,q->friction); f64(o,q->settle_speed); f64(o,q->reentrain_speed); rules(o,&q->deposits);
        u64(o,q->wave_count);
        for (size_t k = 0; k < q->wave_count; ++k) {
            f64(o,q->waves[k].amplitude); f64(o,q->waves[k].kx); f64(o,q->waves[k].kz); f64(o,q->waves[k].omega); f64(o,q->waves[k].phase);
        }
        u64(o,q->foam); f64(o,q->foam_options.source_rate); f64(o,q->foam_options.curvature_threshold); f64(o,q->foam_options.decay);
        f64(o,q->foam_options.impact_gain); rgba(o,q->foam_color); f64(o,q->current.x); f64(o,q->current.y);
        u64(o,q->water); f64(o,q->water_options.capacity); u64(o,q->water_options.evaporation_us); u64(o,q->water_options.method);
        u64(o,q->flow); u64(o,q->flow_stage); f64(o,q->reference_flux);
    }
    u64(o,x->thickness_count);
    for (size_t i = 0; i < x->thickness_count; ++i) {
        const ArgandSimThickness *t = &x->thickness[i];
        u64(o,t->surface); f64(o,t->section.width); f64(o,t->section.speed); f64(o,t->section.maximum_depth);
        u64(o,t->section.arithmetic); vec(o,t->direction); u64(o,t->change_count);
        for (size_t k = 0; k < t->change_count; ++k) { u64(o,t->changes[k].at_us); f64(o,t->changes[k].width); f64(o,t->changes[k].speed); }
    }
    u64(o,x->flow_count);
    for (size_t i = 0; i < x->flow_count; ++i) {
        const ArgandSimFlow *g = &x->flows[i];
        u64(o,g->id); u64(o,g->stage_count);
        for (size_t k = 0; k < g->stage_count; ++k) { u64(o,g->stages[k].transit_us); u64(o,g->stages[k].residence_us); }
        u64(o,g->rate_count);
        for (size_t k = 0; k < g->rate_count; ++k) { u64(o,g->rates[k].at_us); f64(o,g->rates[k].rate); }
        u64(o,g->method); u64(o,g->series_terms); f64(o,g->scaling_norm);
    }
    u64(o,x->sink_count);
    for (size_t i = 0; i < x->sink_count; ++i) {
        const ArgandSimSink *k = &x->sinks[i];
        u64(o,k->surface); u64(o,k->flow); f64(o,k->fraction); f64(o,k->capacity); u64(o,k->evaporation_us); u64(o,k->created_us);
    }
    u64(o,x->body_count);
    for (size_t i = 0; i < x->body_count; ++i) {
        const ArgandSimBody *b = &x->bodies[i];
        u64(o,b->id); u64(o,b->surface); f64(o,b->sphere.radius); f64(o,b->sphere.mass); f64(o,b->sphere.fluid_density);
        f64(o,b->sphere.gravity); f64(o,b->sphere.drag); vec(o,b->position); vec(o,b->velocity); rgba(o,b->color); u64(o,b->hidden);
        u64(o,b->hull != NULL);
        if (!b->hull) continue;
        const ArgandSimHull *h = b->hull;
        u64(o,h->vertex_count);
        for (size_t k = 0; k < h->vertex_count; ++k) vec(o,h->vertices[k]);
        u64(o,h->triangle_count);
        for (size_t k = 0; k < h->triangle_count; ++k) for (int j = 0; j < 3; ++j) u64(o,h->triangles[k].indices[j]);
        vec(o,h->inertia); vec(o,h->center_of_mass);
        for (int j = 0; j < 4; ++j) f64(o,h->orientation[j]);
        vec(o,h->angular_velocity);
    }
    u64(o,x->emitter_count);
    for (size_t i = 0; i < x->emitter_count; ++i) {
        const ArgandSimEmitter *e = &x->emitters[i];
        u64(o,e->id); u64(o,e->seed); u64(o,e->shape); u64(o,e->count); u64(o,e->cycles); f64(o,e->rate); u64(o,e->jitter);
        u64(o,e->start_us); u64(o,e->running_us); u64(o,e->gap_us); u64(o,e->life_min_us); u64(o,e->life_max_us);
        vec(o,e->position); vec(o,e->extent); vec(o,e->velocity); vec(o,e->spread); vec(o,e->gravity); vec(o,e->wind);
        vec(o,e->wind_variation); vec(o,e->shape_weights); f64(o,e->drag); f64(o,e->size_min); f64(o,e->size_max);
        f64(o,e->wind_scale); f64(o,e->wind_period); u64(o,e->motion); f64(o,e->flutter_hz); f64(o,e->flutter); f64(o,e->lift);
        f64(o,e->heat); f64(o,e->radius); u64(o,e->collision); u64(o,e->floor); u64(o,e->wets); u64(o,e->heats); u64(o,e->deposit);
        u64(o,e->collider_count);
        for (size_t k = 0; k < e->collider_count; ++k) u64(o,e->colliders[k]);
        u64(o,e->contact); u64(o,e->splash_steps); u64(o,e->ending); u64(o,e->tail_us); u64(o,e->stop_us); u64(o,e->spray_flow);
        f64(o,e->spray_fraction); f64(o,e->particle_volume); u64(o,e->spray_us); f64(o,e->alpha); u64(o,e->birth_fade_us);
        u64(o,e->death_fade_us); u64(o,e->trail_us); rgba(o,e->color); u64(o,e->sampling); fptr(o,(void (*)(void))e->paint);
        fptr(o,(void (*)(void))e->paint_deposit); fptr(o,(void (*)(void))e->spawned); fptr(o,(void (*)(void))e->moved);
        fptr(o,(void (*)(void))e->contacted); ptr(o,e->user); fptr(o,(void (*)(void))e->born);
    }
    u64(o,x->steps_per_second); u64(o,x->particle_capacity); u64(o,x->deposit_capacity); u64(o,x->tile_capacity);
    f64(o,x->quantum); f64(o,x->limit); math(o,&x->math); math(o,&x->wave_math);
    fptr(o,(void (*)(void))x->random.unit); ptr(o,x->random.context);
    fptr(o,(void (*)(void))x->painters.shade); fptr(o,(void (*)(void))x->painters.body); fptr(o,(void (*)(void))x->painters.floor);
    fptr(o,(void (*)(void))x->painters.tile); ptr(o,x->painters.user); fptr(o,(void (*)(void))x->painters.particles);
    const ArgandSimLimits *l = &x->limits;
    u64(o,l->max_triangles); u64(o,l->max_flows); u64(o,l->max_sinks); u64(o,l->max_changes); u64(o,l->max_colliders);
    u64(o,l->max_particles); u64(o,l->max_waves); u64(o,l->max_deposits);
    u64(o,l->max_bodies); u64(o,l->max_rates); u64(o,l->max_hull_vertices); u64(o,l->max_hull_triangles);
}

ArgandResult sim_definition_bytes(const ArgandAllocator *allocator, const SimDefinition *d, uint8_t **out, size_t *size)
{
    Out measure = {0};
    definition(&measure,d);
    uint8_t *bytes = argand_heap_alloc(allocator,measure.n ? measure.n : 1);
    if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    Out o = {.p=bytes,.capacity=measure.n};
    definition(&o,d);
    *out = bytes;
    *size = measure.n;
    return ARGAND_RESULT_OK;
}
