/* Stepped weather: silver-squall rain and snowglobe snow are simulated, not
 * sampled. A stepped emitter runs 120 steps a second with positions and
 * velocities held in 1/65536 units; these formulas spawn a particle in a box
 * around the emitter and integrate gravity, drag toward a gusting wind and,
 * for snow, flutter and lift. Rain striking the floor becomes a spreading
 * ring for 72 steps. Settled snow is a deposit; past the floor's individual
 * limit it merges into per-cell tiles, which can re-emit it. */
#include "weather_internal.h"

#include "allocator.h"

enum { FALLING = 0, SPLASH = 2 };

static double unit(uint32_t seed, uint32_t index, uint32_t salt)
{
    return (argand_hash32(seed^(index*0x9e3779b9u)^(salt*0x85ebca6bu)) >> 8)/16777216.0;
}

/* The stored position: 1/65536 units, rounded half away from zero. */
static double q16(double v)
{
    v *= 65536;
    return (double)(int64_t)(v+(v < 0 ? -.5 : .5))/65536;
}

static double signed_unit(uint32_t seed, uint32_t index, uint32_t salt)
{
    return unit(seed,index,salt)*2-1;
}

/* Births spread evenly over the running time, one cycle. */
static bool birth(void *context, uint64_t ordinal, ArgandTimeUs *time_us)
{
    const WeatherVolume *v = context;
    if (ordinal >= v->count) return false;
    *time_us = (ArgandTimeUs)((double)ordinal/v->count*v->running_us);
    return true;
}

static ArgandResult spawn(void *context, const ArgandParticleContext *at, ArgandParticleState *p)
{
    const WeatherVolume *v = context;
    (void)at;
    const uint32_t i = (uint32_t)p->ordinal, s = v->seed;
    p->life_steps = (uint32_t)(((uint64_t)v->life_min_us+(uint64_t)((v->life_max_us-v->life_min_us)*unit(s,i,3)))*120/1000000);
    if (!p->life_steps) p->life_steps = 1;
    p->size = v->size_min+(v->size_max-v->size_min)*unit(s,i,4);
    p->angle = unit(s,i,5)*360;
    for (int k = 0; k < 3; ++k) {
        p->position[k] = v->position[k]+signed_unit(s,i,6+k)*v->extent[k]*.5;
        p->velocity[k] = v->velocity[k]+v->spread[k]*signed_unit(s,i,12+k);
    }
    p->heat = 1;
    p->phase = FALLING;
    p->user = argand_hash32(s^i);         /* The particle's own seed. */
    return ARGAND_RESULT_OK;
}

/* A settled particle is a floor deposit; past the floor's individual
 * limit it merges into the tile of its floor cell, which keeps the opening
 * particle's ink at that moment. */
static ArgandResult settle(void *context, const ArgandParticleContext *at, const ArgandParticleState *p, ArgandDeposit *deposit,
                           ArgandDepositShape *shape, bool *accept)
{
    const WeatherVolume *v = context;
    (void)accept;
    deposit->key[0] = (int64_t)floor(p->position[0]/v->cell_size);
    deposit->key[1] = (int64_t)floor(p->position[2]/v->cell_size);
    if (v->settle_ink) return v->settle_ink(v->settle_user,p->serial+1,at->now,&shape->color);
    shape->color = weather_rgb(0x71c2bc);
    return ARGAND_RESULT_OK;
}

/* A released particle: seeded from the tile's first and its index, at a
 * random point of the cell 0.15 above the floor. */
static ArgandResult reemit(void *context, const ArgandParticleContext *at, const ArgandDepositTile *tile, uint64_t index,
                           ArgandParticleState *p)
{
    const WeatherVolume *v = context;
    (void)at;
    const uint32_t seed = argand_hash32((uint32_t)tile->first.user^(uint32_t)index);
    p->user = seed;
    p->position[0] = ((double)tile->key[0]+unit(seed,0,201))*v->cell_size;
    p->position[1] = v->floor+.15;
    p->position[2] = ((double)tile->key[1]+unit(seed,0,202))*v->cell_size;
    p->heat = 1;
    p->phase = FALLING;
    return ARGAND_RESULT_OK;
}

static void wind_at(const WeatherVolume *v, const double p[3], double time, double out[3])
{
    const double phase = (p[0]+p[2]*.63)/v->wind_scale*180+time/v->wind_period*360;
    out[0] = v->wind[0]+argand_table_sin(phase)*v->variation[0];
    out[1] = v->wind[1]+argand_table_sin(phase*.73+91)*v->variation[1];
    out[2] = v->wind[2]+argand_table_sin(phase*.87-37)*v->variation[2];
}

static ArgandResult integrate(void *context, const ArgandParticleContext *at, ArgandParticleState *p, bool *alive)
{
    const WeatherVolume *v = context;
    if (p->phase == SPLASH) return ARGAND_RESULT_OK;
    const double dt = 1.0/120.0, now = at->now/1e6, age = (uint32_t)(at->step-p->born_step)/120.0;
    double wind[3], acc[3];
    wind_at(v,p->position,now,wind);
    for (int k = 0; k < 3; ++k) acc[k] = v->gravity[k]+(wind[k]-p->velocity[k])*v->drag;
    if (v->kind == VOLUME_SNOW || v->kind == VOLUME_LEAVES) {
        const double phase = p->angle+age*v->flutter_hz*360;
        acc[0] += argand_table_sin(phase)*v->flutter;
        acc[2] += argand_table_cos(phase*.73)*v->flutter;
        acc[1] += v->lift*fabs(argand_table_sin(phase*.37));
    }
    for (int k = 0; k < 3; ++k) p->velocity[k] += acc[k]*dt;
    for (int k = 0; k < 3; ++k) p->position[k] += p->velocity[k]*dt;
    if (fabs(p->position[0]) > 16000 || fabs(p->position[1]) > 16000 || fabs(p->position[2]) > 16000) {
        *alive = false;
        return ARGAND_RESULT_OK;
    }
    if (p->position[1] <= v->floor) {
        p->position[1] = v->floor+.001;
        if (v->kind == VOLUME_RAIN) {
            p->phase = SPLASH;
            p->born_step = (uint32_t)at->step;
            p->life_steps = 72;
            p->velocity[0] = p->velocity[1] = p->velocity[2] = 0;
            return ARGAND_RESULT_OK;
        }
        /* Snow settles: a deposit 0.02 above the floor at the stored
         * position. */
        p->position[0] = q16(p->position[0]);
        p->position[1] = v->floor+.02;
        p->position[2] = q16(p->position[2]);
        p->settled = true;
        *alive = false;
    }
    return ARGAND_RESULT_OK;
}

static WeatherVolume volume(int kind, uint32_t scene_seed)
{
    WeatherVolume v = {.kind=kind,.seed=argand_hash32(scene_seed^1u),.count=40,.running_us=2000000,.life_min_us=3000000,
                       .life_max_us=4000000,.size_min=.9,.size_max=2.1,.position={-6,17,0},.extent={26,5,23},
                       .spread={1,1,1},.gravity={0,-4,0},.wind={2.2,.1,1.3},.variation={.8,.15,1},.wind_scale=12,
                       .wind_period=6,.flutter_hz=1.4,.flutter=.5,.lift=.3,.floor=0,.deposit_limit=256,
                       .tile_limit=128,.cell_size=3};
    if (kind == VOLUME_RAIN) {
        v.velocity[0] = 1; v.velocity[1] = -20;
        v.drag = .12;
    } else {
        v.velocity[1] = -.6;
        v.drag = 2.1;
    }
    return v;
}

ArgandResult argand_weather_volume_prepare_(WeatherStepped *s, int kind, const WeatherScene *scene)
{
    const ArgandWeatherOptions *o = scene->options;
    s->volume = volume(kind,scene->seeded ? scene->seed : 2030);
    WeatherVolume *v = &s->volume;
    if (o->set & ARGAND_WEATHER_SET_EMITTER) {
        v->position[0] = o->emitter.x;
        v->position[1] = o->emitter.y;
        v->position[2] = o->emitter.z;
    }
    if (o->set & ARGAND_WEATHER_SET_COUNT) v->count = o->count;
    if (o->set & ARGAND_WEATHER_SET_RUNNING) v->running_us = o->running_ms*1000;
    if (o->set & ARGAND_WEATHER_SET_VELOCITY) {
        v->velocity[0] = o->velocity.x;
        v->velocity[1] = o->velocity.y;
        v->velocity[2] = o->velocity.z;
    }
    if (o->set & ARGAND_WEATHER_SET_DRAG) v->drag = o->drag;
    if (o->set & ARGAND_WEATHER_SET_DEPOSITS) v->deposit_limit = o->deposits;
    if (o->set & ARGAND_WEATHER_SET_LIFETIME) {
        v->life_min_us = o->lifetime_min_ms*1000;
        v->life_max_us = o->lifetime_max_ms*1000;
    }
    if (o->set & ARGAND_WEATHER_SET_SETTLE_INK) {
        v->settle_ink = o->settle_ink;
        v->settle_user = o->settle_user;
    }
    s->program = (ArgandParticleProgram){.context=v,.birth=birth,.spawn=spawn,.integrate=integrate,.settle=settle,
                                         .reemit=reemit};
    return ARGAND_RESULT_OK;
}

void argand_weather_volume_release_(WeatherStepped *s)
{
    argand_particle_emitter_destroy(s->emitter);
    argand_deposits_destroy(s->deposits);
    s->emitter = NULL;
    s->deposits = NULL;
}

ArgandResult argand_weather_volume_simulate_(const ArgandAllocator *allocator, WeatherStepped *s, const WeatherScene *scene)
{
    argand_weather_volume_release_(s);
    const WeatherVolume *v = &s->volume;
    const ArgandDepositsOptions store = {.capacity=v->deposit_limit,.tile_capacity=v->tile_limit};
    ArgandResult made = argand_deposits_create(allocator,&store,&s->deposits);
    if (made == ARGAND_RESULT_OK)
        made = argand_deposits_set_rules(s->deposits,0,&(ArgandDepositRules){.max_individual=v->deposit_limit,
                                                                             .max_tiles=v->tile_limit,
                                                                             .overflow=ARGAND_DEPOSIT_MERGE_TO_TILE});
    if (made != ARGAND_RESULT_OK) return made;
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.capacity = 4096;
    options.program = &s->program;
    options.stepping = (ArgandParticleStepping){.rate=120,.quantum=65536,.limit=32760,.deposits=s->deposits};
    ArgandResult r = argand_particle_emitter_create(allocator,&options,&s->emitter);
    const ArgandWeatherOptions *o = scene->options;
    if (r == ARGAND_RESULT_OK && (o->set & ARGAND_WEATHER_SET_REEMIT) && o->reemit.at_us <= scene->now) {
        const double velocity[3] = {o->reemit.velocity.x,o->reemit.velocity.y,o->reemit.velocity.z};
        r = argand_particle_emitter_advance(s->emitter,o->reemit.at_us);
        if (r == ARGAND_RESULT_OK) r = argand_particle_emitter_reemit(s->emitter,o->reemit.tile,o->reemit.count,velocity);
    }
    if (r == ARGAND_RESULT_OK) r = argand_particle_emitter_advance(s->emitter,scene->now);
    return r;
}

/* Drawing: each live particle becomes depth-sorted fragments in the
 * raster, tagged with its slot: rain a trail 0.12 s long and a disc, snow
 * three crossed strokes and a small disc, a splash an 18-sided ring growing
 * 3 units a second on the floor, a settled flake a disc at 0.7. The
 * raster's cell rule then resolves them. */
enum { MATERIAL = 0x71c2bc, PARTICLE_OWNER = 0x20000000u, DEPOSIT_OWNER = 0x30000000u, TILE_OWNER = 3 };

static ArgandRgba tinted(uint32_t with, double t)
{
    return argand_rgba_mix(weather_rgb(MATERIAL),weather_rgb(with),t,&(ArgandMixRules){.rounding = ARGAND_MIX_ROUND_NEAREST});
}

static ArgandLayerTag tag(uint32_t owner)
{
    return (ArgandLayerTag){.owner=owner,.role=ARGAND_LAYER_DETAIL,.priority=2,.sampling=ARGAND_GLYPHS_BRAILLE};
}

static ArgandResult particle(ArgandLayerRaster *r, const ArgandLayerCamera *view, const WeatherVolume *v, const ArgandParticleState *p,
                             uint64_t step)
{
    const double age = (uint32_t)(step-p->born_step)/120.0, life = p->life_steps/120.0;
    const double fade = weather_clamp(age/(.12+.001),0,1)*weather_clamp((life-age)/(.7+.001),0,1)*.95;
    const ArgandVec3 pos = {p->position[0],p->position[1],p->position[2]};
    const ArgandLayerTag owner = tag(PARTICLE_OWNER|(p->slot+1));
    ArgandResult status = ARGAND_RESULT_OK;
    if (p->phase == SPLASH) {
        const double radius = age*3;
        for (int k = 0; k < 18 && status == ARGAND_RESULT_OK; ++k) {
            const ArgandVec3 u = {pos.x+argand_table_cos(k*20)*radius,pos.y+.035,pos.z+argand_table_sin(k*20)*radius};
            const ArgandVec3 w = {pos.x+argand_table_cos((k+1)*20)*radius,pos.y+.035,pos.z+argand_table_sin((k+1)*20)*radius};
            status = argand_layer_raster_line(r,view,u,w,(ArgandLayerInk){.color=weather_rgb(MATERIAL),.alpha=fade*.45,.tag=owner});
        }
        return status;
    }
    if (v->kind == VOLUME_RAIN) {
        const ArgandVec3 tail = {pos.x-p->velocity[0]*.12,pos.y-p->velocity[1]*.12,pos.z-p->velocity[2]*.12};
        status = argand_layer_raster_line(r,view,tail,pos,(ArgandLayerInk){.color=tinted(0xaedbea,.3),.alpha=fade*.7,.tag=owner});
        return status == ARGAND_RESULT_OK ? argand_layer_raster_point(r,view,pos,p->size,(ArgandLayerInk){.color=weather_rgb(MATERIAL),.alpha=fade,.tag=owner})
                                      : status;
    }
    const double spin = age*65+p->angle;
    for (int k = 0; k < 3 && status == ARGAND_RESULT_OK; ++k) {
        const double an = spin+k*60;
        const ArgandVec3 tip = {argand_table_cos(an)*p->size,argand_table_sin(an)*p->size,argand_table_sin(spin*.7)*p->size*.4};
        status = argand_layer_raster_line(r,view,(ArgandVec3){pos.x-tip.x,pos.y-tip.y,pos.z-tip.z},
                                          (ArgandVec3){pos.x+tip.x,pos.y+tip.y,pos.z+tip.z},
                                          (ArgandLayerInk){.color=tinted(0xdbe9f1,.45),.alpha=fade*.7,.tag=owner});
    }
    return status == ARGAND_RESULT_OK ? argand_layer_raster_point(r,view,pos,p->size*.1,(ArgandLayerInk){.color=weather_rgb(MATERIAL),.alpha=fade,.tag=owner})
                                  : status;
}

ArgandResult argand_weather_volume_draw_(WeatherStepped *s, const WeatherScene *scene)
{
    if (!s->emitter) return ARGAND_RESULT_WRONG_PHASE;
    ArgandParticleState *states = malloc(4096*sizeof *states);
    if (!states) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t count = 0;
    ArgandResult r = argand_particle_emitter_states(s->emitter,states,4096,&count);
    const ArgandLayerCamera view = argand_weather_layer_camera_(scene);
    const uint64_t step = ((scene->now+1)*120-1)/1000000;
    for (size_t i = 0; r == ARGAND_RESULT_OK && i < count; ++i) r = particle(scene->raster,&view,&s->volume,&states[i],step);
    free(states);
    size_t slots = 0, tiles = 0;
    if (r == ARGAND_RESULT_OK) r = argand_deposits_capacity(s->deposits,&slots,&tiles);
    for (size_t i = 0; r == ARGAND_RESULT_OK && i < slots; ++i) {
        bool used;
        ArgandDeposit d;
        r = argand_deposits_get(s->deposits,i,&used,&d);
        if (r != ARGAND_RESULT_OK || !used) continue;
        r = argand_layer_raster_point(scene->raster,&view,d.position,d.size,
                                      (ArgandLayerInk){.color=weather_rgb(MATERIAL),.alpha=.7,.tag=tag(DEPOSIT_OWNER|(uint32_t)(i+1))});
    }
    if (r == ARGAND_RESULT_OK) r = argand_weather_volume_tiles_(s,scene);
    return r;
}

/* Each tile covers its floor cell 0.008 above the floor with two
 * triangles at 0.055 per particle within [0.08, 0.6], all tiles under one
 * owner, half-block sampled, after the deposits. */
ArgandResult argand_weather_volume_tiles_(WeatherStepped *s, const WeatherScene *scene)
{
    if (!s->deposits) return ARGAND_RESULT_WRONG_PHASE;
    size_t slots = 0, count = 0;
    ArgandResult r = argand_deposits_capacity(s->deposits,&slots,&count);
    const ArgandLayerCamera view = argand_weather_layer_camera_(scene);
    const ArgandLayerTag owner = {.owner=TILE_OWNER,.role=ARGAND_LAYER_FILL,.priority=0,.sampling=ARGAND_GLYPHS_HALF_BLOCK};
    const double size = s->volume.cell_size, y = s->volume.floor+.008;
    for (size_t i = 0; r == ARGAND_RESULT_OK && i < count; ++i) {
        bool used;
        ArgandDepositTile tile;
        r = argand_deposits_tile(s->deposits,i,&used,&tile);
        if (r != ARGAND_RESULT_OK || !used) continue;
        const ArgandDepositTile *t = &tile;
        const ArgandVec3 a = {(double)t->key[0]*size,y,(double)t->key[1]*size}, b = {a.x+size,y,a.z},
                     d = {a.x,y,a.z+size}, e = {a.x+size,y,a.z+size};
        const ArgandLayerInk ink = {.color=t->shape.color,.alpha=weather_clamp(t->count*.055,.08,.6),.tag=owner};
        r = argand_layer_raster_triangle(scene->raster,&view,(ArgandVec3[3]){a,b,e},ink);
        if (r == ARGAND_RESULT_OK) r = argand_layer_raster_triangle(scene->raster,&view,(ArgandVec3[3]){a,e,d},ink);
    }
    return r;
}
