/* Weather birth adjustments and simulation-view painters. The SDK owns
 * scheduling, motion and contact state, splash rings and plain deposits. */
#include "scene.h"

#include <math.h>

static ArgandVec3 add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static ArgandVec3 scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static ArgandVec3 cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static ArgandVec3 unit(ArgandVec3 v)
{
    const double l = argand_newton_sqrt(dot(v,v));
    return l > 1e-12 ? scale(v,1/l) : (ArgandVec3){0,1,0};
}
static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

static ArgandLayerInk ink(uint32_t color, double alpha, uint32_t owner, ArgandLayerRole role, ArgandSamplingMode sampling)
{
    return (ArgandLayerInk){.color=RGB(color),.alpha=alpha,.tag={.owner=owner,.role=role,.priority=(uint8_t)(role == ARGAND_LAYER_FILL ? 0 : 2),.sampling=sampling}};
}

static uint32_t hex(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* The surface basis of a normal: tangent and bitangent across it. */
static void basis(ArgandVec3 n, ArgandVec3 *tangent, ArgandVec3 *bitangent)
{
    const ArgandVec3 reference = fabs(n.y) > .9 ? (ArgandVec3){0,0,1} : (ArgandVec3){0,1,0};
    *tangent = unit(cross(n,reference));
    *bitangent = unit(cross(n,*tangent));
}

typedef struct Leaf {
    ArgandVec3 center;
    double size, yaw, roll, pitch, curl;
    const ArgandVec3 *normal;
} Leaf;

static ArgandVec3 leaf_vertex(const Leaf *l, double x, double y)
{
    ArgandVec3 v = {x*l->size,y*l->size,l->curl*x*x*l->size};
    const double cy = argand_table_cos(l->yaw), sy = argand_table_sin(l->yaw);
    const double X = v.x*cy-v.y*sy, Y = v.x*sy+v.y*cy;
    const double cr = argand_table_cos(l->roll), sr = argand_table_sin(l->roll);
    v = (ArgandVec3){X,Y*cr-v.z*sr,Y*sr+v.z*cr};
    const double cp = argand_table_cos(l->pitch), sp = argand_table_sin(l->pitch);
    v = (ArgandVec3){v.x*cp+v.z*sp,v.y,-v.x*sp+v.z*cp};
    if (l->normal) {
        ArgandVec3 t, b;
        basis(*l->normal,&t,&b);
        v = add(add(scale(t,v.x),scale(b,v.y)),scale(*l->normal,v.z));
    }
    return add(l->center,v);
}

/* A leaf blade: a 32-segment outline over a fan of blade triangles, a
 * midrib and three pairs of veins. A braille leaf's blade keeps its own
 * dot gaps; another sampling draws it as a cell fill. */
static ArgandResult draw_leaf(ArgandLayerRaster *r, const ArgandLayerCamera *view, const Leaf *l, uint32_t color, double alpha,
                              uint32_t shape, const Emitter *e, ArgandSamplingMode sampling, uint32_t owner, bool two_sided)
{
    const bool back = l->normal ? dot(*l->normal,sub(view->position,l->center)) < 0 :
                                  argand_table_cos(l->roll)*argand_table_cos(l->pitch) < 0;
    if (back) {
        if (!two_sided) return ARGAND_RESULT_OK;
        color = mix_rgb(color,0xbcaa7c,e->back_tint);
    }
    const bool braille = sampling == ARGAND_SAMPLE_BRAILLE;
    ArgandVec3 previous = {0};
    for (int k = 0; k <= 32; ++k) {
        const double a = k*360.0/32, lobe = shape == 1 ? (.8+.28*argand_table_cos(a*5)) : 1;
        double x = argand_table_sin(a)*.48*argand_table_sin(a*.5)*lobe;
        const double y = argand_table_cos(a);
        if (shape == 2) x *= .42;
        const ArgandVec3 v = leaf_vertex(l,x,y);
        if (k) {
            TRY(argand_layer_raster_line(r,view,previous,v,ink(color,alpha,owner,ARGAND_LAYER_DETAIL,sampling)));
            const ArgandVec3 blade[3] = {l->center,previous,v};
            TRY(argand_layer_raster_triangle(r,view,blade,ink(mix_rgb(color,0x221712,.4),alpha*e->surface_alpha,owner,
                                                              braille ? ARGAND_LAYER_BLADE : ARGAND_LAYER_FILL,
                                                              braille ? ARGAND_SAMPLE_BRAILLE : ARGAND_SAMPLE_CELL)));
        }
        previous = v;
    }
    TRY(argand_layer_raster_line(r,view,leaf_vertex(l,0,-1.3),leaf_vertex(l,0,.85),
                                 ink(mix_rgb(color,0xdfcd9c,.2),alpha,owner,ARGAND_LAYER_DETAIL,sampling)));
    for (int k = 0; k < 3; ++k) {
        const double y = -.4+k*.45;
        for (int sign = -1; sign <= 1; sign += 2)
            TRY(argand_layer_raster_line(r,view,leaf_vertex(l,0,y-.16),leaf_vertex(l,sign*.3,y+.08),
                                         ink(color,alpha*e->vein,owner,ARGAND_LAYER_DETAIL,sampling)));
    }
    return ARGAND_RESULT_OK;
}

static double signed_draw(uint32_t seed, uint32_t index, uint32_t salt) { return flow_draw(seed,index,salt)*2-1; }

static ArgandVec3 random_unit(uint32_t seed, uint32_t index)
{
    return unit((ArgandVec3){signed_draw(seed,index,100),signed_draw(seed,index,101),signed_draw(seed,index,102)});
}

/* Right-handed rotations about x, then y, then z, in degrees; zero is exact. */
static ArgandVec3 turned(ArgandVec3 v, ArgandVec3 angles)
{
    if (!angles.x && !angles.y && !angles.z) return v;
    double c = argand_table_cos(angles.x), s = argand_table_sin(angles.x);
    v = (ArgandVec3){v.x,c*v.y-s*v.z,s*v.y+c*v.z};
    c = argand_table_cos(angles.y); s = argand_table_sin(angles.y);
    v = (ArgandVec3){c*v.x+s*v.z,v.y,-s*v.x+c*v.z};
    c = argand_table_cos(angles.z); s = argand_table_sin(angles.z);
    return (ArgandVec3){c*v.x-s*v.y,s*v.x+c*v.y,v.z};
}

static ArgandResult weather_born(void *user, const ArgandSimEmitter *se, uint64_t ordinal, ArgandParticleState *p)
{
    const Emitter *e = user;
    const uint32_t seed = se->seed, o = (uint32_t)ordinal;
    ArgandVec3 pos = {p->position[0],p->position[1],p->position[2]}, vel = {p->velocity[0],p->velocity[1],p->velocity[2]};
    if (e->algorithm == BURST || e->algorithm == NOVA) {
        const ArgandVec3 authored = vel;
        ArgandVec3 direction = random_unit(seed,o);
        const int t = e->topology;
        if (t == 1) direction = (ArgandVec3){argand_table_cos(p->angle),argand_table_sin(p->angle),.02*signed_draw(seed,o,15)};
        if (t == 2) direction = unit((ArgandVec3){direction.x,.6+fabs(direction.y),direction.z});
        if (t == 3) direction = unit((ArgandVec3){argand_table_cos((o%8)*45),.7,argand_table_sin((o%8)*45)});
        if (t == 4) direction = unit((ArgandVec3){direction.x,.7+.7*fabs(direction.y),direction.z});
        const uint32_t count = se->count > 0 ? se->count : 64, index = o%count;
        if (t == 5) {
            const double y = 1-2*(index+.5)/count, azimuth = index*137.50776405003785+flow_draw(seed,0,17)*360;
            const double radial = argand_newton_sqrt(1-y*y);
            direction = (ArgandVec3){radial*argand_table_cos(azimuth),y,radial*argand_table_sin(azimuth)};
        }
        double speed = se->radius*(e->algorithm == NOVA ? 1.25 : 1.8)*(.65+.35*flow_draw(seed,o,16));
        if (t == 4) speed *= .65;
        vel = add(vel,scale(direction,speed));
        pos = se->position;
        if (e->algorithm == NOVA && t == 5 && (e->profile == 1 || e->profile == 2)) {
            const double y = 1-2*(index+.5)/count, angle = index*137.50776405003785+seed*.0001*57.29577951308232;
            const double radial = argand_newton_sqrt(1-y*y);
            double variation = 1;
            if (e->profile == 1) variation += .13*argand_table_sin(angle*3+(y*8+seed)*57.29577951308232);
            direction = (ArgandVec3){argand_table_cos(angle)*radial,y,argand_table_sin(angle)*radial};
            pos = add(se->position,scale(direction,se->radius*variation));
            vel = add(authored,scale(direction,se->radius*variation*4.2));
        }
    }
    if (e->orientation.x || e->orientation.y || e->orientation.z) {
        pos = add(se->position,turned(sub(pos,se->position),e->orientation));
        vel = turned(vel,e->orientation);
    }
    if (e->algorithm == ARC) vel = (ArgandVec3){0,0,0};
    p->position[0] = pos.x; p->position[1] = pos.y; p->position[2] = pos.z;
    p->velocity[0] = vel.x; p->velocity[1] = vel.y; p->velocity[2] = vel.z;
    return ARGAND_RESULT_OK;
}

/* exp(-x) by halving, a 20-term series and squaring back. */
static double decay(double x)
{
    if (x > 745) return 0;
    int squares = 0;
    while (x > .125) { x *= .5; squares++; }
    double result = 1, term = 1;
    for (int k = 1; k <= 20; ++k) { term *= -x/k; result += term; }
    for (int k = 0; k < squares; ++k) result *= result;
    return result;
}

/* A burst's stages: core glow, glittering fade and the residual streak. */
static void burst_stages(const Emitter *e, const ArgandSimParticle *p, double age, double life, double out[3])
{
    const double remaining = clamp(1-age/life,0,1), fade = remaining*argand_newton_sqrt(remaining);
    const uint32_t salt = (uint32_t)floor(age*e->glitter_hz)+100;
    const double random = argand_hash32(p->seed^(salt*2246822519u)^2654435761u)/4294967296.0;
    out[0] = e->core_us ? argand_newton_sqrt(clamp(1-age*1000000/e->core_us,0,1))*e->core_alpha : 0;
    out[1] = fade*(1-e->glitter_depth+e->glitter_depth*random);
    out[2] = e->residual_us && age*1000000 < e->core_us*2.0 ? decay(age*1000000/(double)e->residual_us)*e->residual_alpha : 0;
}

static void remember_core(Emitter *e, const ArgandSimParticleDraw *draw, double core)
{
    if (e->best.simulation != draw->simulation || e->best.raster != draw->raster || e->best.step != draw->step) {
        e->best.simulation = draw->simulation;
        e->best.raster = draw->raster;
        e->best.step = draw->step;
        e->best.core = 0;
    }
    if (core <= e->best.core) return;
    const ArgandSimEmitter *emitter = draw->emitter;
    double ending = 1;
    if (draw->ending && emitter->ending == ARGAND_SIM_ENDING_DISSOLVE) {
        const double tail = emitter->tail_us ? (double)emitter->tail_us : 3000000;
        uint64_t step;
        ArgandTimeUs at;
        if (argand_simulation_clock(draw->simulation,&step,&at) == ARGAND_RESULT_OK && at > draw->stop_us)
            ending = 1-clamp((double)(at-draw->stop_us)/tail,0,1);
    }
    if (draw->ending && emitter->ending == ARGAND_SIM_ENDING_QUENCH) ending = draw->particle->heat;
    e->best.slot = draw->particle->slot;
    e->best.core = core;
    e->best.ending = ending;
}

static ArgandResult weather_paint(void *user, const ArgandSimParticleDraw *draw)
{
    Emitter *e = user;
    ArgandSimParticleDraw faded = *draw;
    const ArgandSimParticleDraw *d = &faded;
    const ArgandSimParticle *p = d->particle;
    double stage[3];
    if (e->algorithm == BURST && p->phase != ARGAND_SIM_SPLASH) {
        burst_stages(e,p,d->age,d->life,stage);
        /* The core is at the emitter, independent of particle culling. */
        remember_core(e,d,stage[0]);
    }
    if (e->near_distance > 0 || e->far_distance > 0) {
        const ArgandVec3 r = sub(p->position,d->camera->position);
        const double distance = argand_newton_sqrt(dot(r,r));
        if (distance < e->near_distance || (e->far_distance > 0 && distance > e->far_distance)) return ARGAND_RESULT_OK;
        if (e->far_distance > 0 && e->far_fade > 0) faded.fade *= clamp((e->far_distance-distance)/e->far_fade,0,1);
    }
    if (p->phase == ARGAND_SIM_SPLASH) return argand_simulation_paint_particle(d);
    ArgandLayerRaster *r = d->raster;
    const ArgandLayerCamera *view = d->camera;
    const double age = d->age, life = d->life;
    double fade = d->fade;
    const uint32_t owner = d->tag.owner;
    const ArgandSamplingMode sampling = d->tag.sampling;
    const ArgandVec3 pos = p->position, velocity = p->velocity;
    uint32_t color = hex(d->emitter->color);
    const double trail_s = d->emitter->trail_us/1e6;
    if (e->algorithm == LEAF) {
        const Leaf l = {pos,p->size,p->angle+age*e->tumble.y,
                        argand_table_sin(age*d->emitter->flutter_hz*360+p->angle)*55+age*e->tumble.z,age*e->tumble.x,e->curl,NULL};
        return draw_leaf(r,view,&l,color,fade,p->shape,e,sampling,owner,e->two_sided);
    }
    if (e->algorithm == SNOW) {
        /* Three crossed strokes turning with the tumble, and a small core. */
        const double spin = age*e->tumble.y+p->angle;
        for (int k = 0; k < 3; ++k) {
            const double an = spin+k*60;
            const ArgandVec3 tip = {argand_table_cos(an)*p->size,argand_table_sin(an)*p->size,argand_table_sin(spin*.7)*p->size*.4};
            TRY(argand_layer_raster_line(r,view,sub(pos,tip),add(pos,tip),
                                         ink(mix_rgb(color,0xdbe9f1,.45),fade*.7,owner,ARGAND_LAYER_DETAIL,sampling)));
        }
        return argand_layer_raster_point(r,view,pos,p->size*.1,ink(color,fade,owner,ARGAND_LAYER_DETAIL,sampling));
    }
    if (e->algorithm == RAIN) {
        const ArgandVec3 previous = sub(pos,scale(velocity,trail_s));
        TRY(argand_layer_raster_line(r,view,previous,pos,ink(mix_rgb(color,0xaedbea,.3),fade*.7,owner,ARGAND_LAYER_DETAIL,sampling)));
        return argand_layer_raster_point(r,view,pos,p->size,ink(color,fade,owner,ARGAND_LAYER_DETAIL,sampling));
    }
    if (e->algorithm == ARC) {
        const ArgandVec3 end = add(d->emitter->position,scale(random_unit(p->seed,1),d->emitter->radius*2));
        ArgandVec3 last = pos;
        const double phase = floor(age*18);
        for (int k = 1; k <= 10; ++k) {
            const double u = k/10.0, jitter = argand_table_sin(u*180)*(.8+.3*argand_table_sin(phase*97+p->angle));
            ArgandVec3 at = add(pos,scale(sub(end,pos),u));
            at = add(at,(ArgandVec3){signed_draw(p->seed,(uint32_t)k,(uint32_t)phase+5)*jitter,signed_draw(p->seed,(uint32_t)k,(uint32_t)phase+8)*jitter,
                                     signed_draw(p->seed,(uint32_t)k,13)*jitter});
            TRY(argand_layer_raster_line(r,view,last,at,ink(mix_rgb(color,0xeef6ff,.55),fade*.8,owner,ARGAND_LAYER_DETAIL,sampling)));
            if (k == 4 || k == 7) {
                const ArgandVec3 branch = add(at,scale(random_unit(p->seed,(uint32_t)k),d->emitter->radius*.5));
                TRY(argand_layer_raster_line(r,view,at,branch,ink(color,fade*.5,owner,ARGAND_LAYER_DETAIL,sampling)));
            }
            last = at;
        }
        return ARGAND_RESULT_OK;
    }
    if (e->algorithm == BURST) {
        const ArgandVec3 previous = sub(pos,scale(velocity,trail_s));
        TRY(argand_layer_raster_line(r,view,previous,pos,ink(color,fade*stage[1]*.55,owner,ARGAND_LAYER_DETAIL,sampling)));
        TRY(argand_layer_raster_point(r,view,pos,p->size,ink(color,fade*stage[1],owner,ARGAND_LAYER_DETAIL,sampling)));
        if (stage[2] > 0) {
            const ArgandVec3 delta = sub(pos,d->emitter->position);
            TRY(argand_layer_raster_line(r,view,add(d->emitter->position,scale(delta,.15)),add(d->emitter->position,scale(delta,1.4)),
                                         ink(mix_rgb(color,0xffffff,.7),fade*stage[2],owner,ARGAND_LAYER_DETAIL,sampling)));
        }
        return ARGAND_RESULT_OK;
    }
    if (e->algorithm == CINDER) {
        /* A quenching cinder glows by its own heat. */
        const double h = d->ending && d->emitter->ending == ARGAND_SIM_ENDING_QUENCH ? p->heat : clamp(1-age/life,0,1);
        color = oklch_color(.3+.5*h,.09,15+50*h);
        fade *= .35+.65*flow_draw(p->seed,(uint32_t)(age*14),0);
    }
    const ArgandVec3 trail = sub(pos,scale(velocity,trail_s));
    TRY(argand_layer_raster_line(r,view,trail,pos,ink(color,fade*.55,owner,ARGAND_LAYER_DETAIL,sampling)));
    return argand_layer_raster_point(r,view,pos,p->size,ink(color,fade,owner,ARGAND_LAYER_DETAIL,sampling));
}

/* A settled leaf lies on the face it struck at 0.7; anything else is the stock disc. */
static ArgandResult weather_paint_deposit(void *user, const ArgandSimDepositDraw *d)
{
    const Emitter *e = user;
    if (e->algorithm != LEAF || !d->deposit) return argand_simulation_paint_deposit(d);
    const ArgandDeposit *k = d->deposit;
    const Leaf l = {k->position,k->size,k->angle,0,0,e->curl,&k->normal};
    return draw_leaf(d->raster,d->camera,&l,hex(d->emitter->color),d->fade,d->particle->shape,e,d->tag.sampling,
                     d->tag.owner,true);
}

/* One core per burst emitter at its emitter, from the frame's brightest
 * living burst, under that burst's owner. */
ArgandResult weather_cores(void *user, const ArgandSimulation *simulation, ArgandLayerRaster *raster, const ArgandLayerCamera *camera, ArgandTimeUs now)
{
    (void)user; (void)now;
    uint64_t step;
    ArgandTimeUs at;
    TRY(argand_simulation_clock(simulation,&step,&at));
    const ArgandSimulationOptions *o = argand_simulation_options(simulation);
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < o->emitter_count; ++i) {
        const ArgandSimEmitter *se = &o->emitters[i];
        Emitter *e = se->paint == weather_paint ? se->user : NULL;
        if (!e || e->algorithm != BURST || e->best.simulation != simulation || e->best.raster != raster ||
            e->best.step != step || e->best.core <= 0) continue;
        const double alpha = se->alpha*e->best.core*e->best.ending;
        const ArgandSamplingMode sampling = se->sampling == ARGAND_SAMPLE_HYBRID ? ARGAND_SAMPLE_BRAILLE : se->sampling;
        if (!result)
            result = argand_layer_raster_point(raster,camera,se->position,.5+se->radius*.15*e->best.core,
                                               ink(mix_rgb(hex(se->color),0xffffff,.8),alpha,0x20000000u|(e->best.slot+1),ARGAND_LAYER_DETAIL,sampling));
        e->best.core = 0;
    }
    return result;
}

void weather_attach(Emitter *look, ArgandSimEmitter *emitter)
{
    emitter->paint = weather_paint;
    emitter->paint_deposit = weather_paint_deposit;
    emitter->user = look;
    if (look->algorithm >= BURST || look->orientation.x || look->orientation.y || look->orientation.z)
        emitter->born = weather_born;
    if (look->algorithm == ARC) {
        /* Arcs ignore authored steady forces. Ending forces can still move them. */
        emitter->gravity = (ArgandVec3){0};
        emitter->drag = 0;
        emitter->motion = 0;
    }
}
