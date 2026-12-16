/* Kinetic weathers: hearth-spray embers, branchlight sparks, chrysanthemum
 * nova, wire-rain and pearl-flurry, and the ripples of opal-fronts. One
 * event at the projected emitter; every particle is a closed-form function
 * of its index and age. */
#include "weather_internal.h"

static double unit(uint32_t seed, uint64_t index, uint64_t salt)
{
    const uint32_t mixed = seed^(uint32_t)(salt*UINT64_C(2246822519))^(uint32_t)((index+1)*UINT32_C(0x9e3779b9));
    return argand_hash32(mixed)/4294967296.0;
}

static double draw(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context;
    return unit((uint32_t)seed,id,salt);
}

static double age_ms(const WeatherKinetic *k, ArgandTimeUs now) { return now/1000.0-k->start_ms; }

typedef struct Ember { double x, y, opacity, heat; uint32_t glyph; } Ember;

static Ember ember(const WeatherKinetic *k, uint32_t i, double age)
{
    const double t = (age < 0 ? 0 : age)/1000, vy = k->launch*(.72+.55*unit(k->seed,i,11));
    const double vx = (unit(k->seed,i,12)-.5)*k->spread;
    const double d = k->drag ? (1-argand_series_exp_negative(k->drag*t))/k->drag : t;
    const double x = vx*d+k->wind*t+.4*argand_series_sin(t*3+unit(k->seed,i,13)*6)*t;
    const double y = -vy*t+.5*k->gravity*t*t, life = k->life_ms*(.9+.1*unit(k->seed,i,14));
    const double fade = weather_clamp(1-age/life,0,1);
    const double flicker = .35+.65*unit(k->seed,i,(uint64_t)floor(age*k->flicker_hz/1000)+201);
    return (Ember){x,y,argand_series_pow(fade,.65)*flicker*k->brightness,.1+.4*fade,
                   k->glyphs[(uint32_t)floor(unit(k->seed,i,16)*k->glyph_count)]};
}

/* Segment hue by kind; point hue by kind. */
static double segment_hue(int kind, double heat)
{
    return kind == KINETIC_EMBERS ? 40+heat*35 : kind == KINETIC_SPARKS ? 210+heat*80 : 285+heat*90;
}
static double point_hue(int kind, double heat)
{
    return kind == KINETIC_EMBERS ? 35+heat*40 : kind == KINETIC_SPARKS ? 215+heat*60 : 285+heat*85;
}

static ArgandResult point(const WeatherKinetic *k, ArgandParticleSink *sink, double x, double y, double opacity, double heat,
                          uint32_t glyph)
{
    const ArgandParticlePrimitive p = {.kind=ARGAND_PARTICLE_PRIMITIVE_POINT,.pass=1,.from={x,y,0},.to={0,0,0},.opacity=weather_clamp(opacity,0,1),
                                       .tone=point_hue(k->kind,heat),.scalar=glyph};
    return argand_particle_sink_add(sink,&p);
}

static ArgandResult segment(const WeatherKinetic *k, ArgandParticleSink *sink, double x0, double y0, double x1, double y1,
                            double opacity, double heat)
{
    const ArgandParticlePrimitive s = {.kind=ARGAND_PARTICLE_PRIMITIVE_SEGMENT,.pass=0,.from={x0,y0,0},.to={x1,y1,0},.opacity=weather_clamp(opacity,0,1),
                                       .tone=segment_hue(k->kind,heat),.scalar=0};
    return argand_particle_sink_add(sink,&s);
}

static bool live(const WeatherKinetic *k, double age) { return age >= 0 && age < k->life_ms; }

static ArgandResult emit_shared(void *context, const ArgandParticleContext *at, ArgandParticleSink *sink)
{
    const WeatherKinetic *k = context;
    const double age = age_ms(k,at->now);
    if (k->kind != KINETIC_SPARKS || !live(k,age)) return ARGAND_RESULT_OK;
    const double envelope = argand_series_exp_negative(age/(k->life_ms*.22 > 100 ? k->life_ms*.22 : 100));
    const uint64_t phase = (uint64_t)floor(age*(k->flicker_hz > 1 ? k->flicker_hz : 1)/1000);
    const double flicker = .45+.55*unit(k->seed,phase,43);
    for (uint32_t b = 0; b < (uint32_t)k->branches; ++b) {
        const double angle = unit(k->seed,b,44)*PI*2;
        const double reach = k->reach*(.5+.5*unit(k->seed,b,45))*(.4+.6*(age/90 < 1 ? age/90 : 1));
        double x = 0, y = 0;
        for (uint32_t j = 1; j <= (uint32_t)k->segments; ++j) {
            const double u = j/k->segments, jit = (unit(k->seed,b*37+j,phase+51)-.5)*k->jitter;
            const double nx = argand_series_cos(angle)*reach*u-argand_series_sin(angle)*jit;
            const double ny = (argand_series_sin(angle)*reach*u+argand_series_cos(angle)*jit)*.5;
            ArgandResult r = segment(k,sink,x,y,nx,ny,envelope*flicker*k->brightness,.85);
            if (r == ARGAND_RESULT_OK && j%3 == 0) {
                const double a2 = angle+(unit(k->seed,j,b+71)-.5)*2.3, len = reach*.23;
                r = segment(k,sink,nx,ny,nx+argand_series_cos(a2)*len,ny+argand_series_sin(a2)*len*.5,
                            envelope*.65*k->brightness,1);
                if (r == ARGAND_RESULT_OK) r = point(k,sink,nx,ny,envelope*flicker*k->brightness,1,'*');
            }
            if (r != ARGAND_RESULT_OK) return r;
            x = nx;
            y = ny;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult emit(void *context, const ArgandParticleContext *at, const ArgandParticleSample *sample,
                         ArgandParticleSink *sink)
{
    const WeatherKinetic *k = context;
    const double age = age_ms(k,at->now), t = age/1000;
    const uint32_t i = (uint32_t)sample->id;
    const double remaining = 1-age/k->life_ms, fade = argand_series_pow(remaining,1.5);
    if (!live(k,age)) return ARGAND_RESULT_OK;
    if (k->kind == KINETIC_EMBERS) {
        const double a = age-unit(k->seed,i,9)*180;
        if (a < 0) return ARGAND_RESULT_OK;
        const Ember p = ember(k,i,a);
        ArgandResult r = point(k,sink,p.x,p.y,p.opacity,p.heat,p.glyph);
        if (r == ARGAND_RESULT_OK && k->trail_ms && p.opacity > .02) {
            const Ember q = ember(k,i,a > k->trail_ms ? a-k->trail_ms : 0);
            r = segment(k,sink,q.x,q.y,p.x,p.y,p.opacity*.25,p.heat);
        }
        return r;
    }
    if (k->kind == KINETIC_SPARKS) {
        if (i >= 40) return ARGAND_RESULT_OK;
        const double a = unit(k->seed,i,84)*PI*2, v = k->force*(.3+.7*unit(k->seed,i,85));
        return point(k,sink,argand_series_cos(a)*v*t,argand_series_sin(a)*v*t*.5+.6*t*t,
                     fade*argand_series_exp_negative(t*2)*k->brightness,.75,k->glyphs[i%k->glyph_count]);
    }
    if (k->kind == KINETIC_NOVA) {
        const double a = unit(k->seed,i,91)*PI*2, v = k->force*(.3+.9*unit(k->seed,i,92));
        const double d = k->drag ? (1-argand_series_exp_negative(k->drag*t))/k->drag : t;
        const double x = argand_series_cos(a)*v*d, y = argand_series_sin(a)*v*d*.5;
        double exposure = t-k->trail_ms/1000;
        if (exposure < 0) exposure = 0;
        const double previous = k->drag ? (1-argand_series_exp_negative(k->drag*exposure))/k->drag : exposure;
        const double flicker = .4+.6*unit(k->seed,i,(uint64_t)floor(age*k->flicker_hz/1000)+100);
        const double a0 = fade*flicker*k->brightness;
        ArgandResult r = point(k,sink,x,y,a0,.3+.7*fade,age < 150 ? '*' : k->glyphs[i%k->glyph_count]);
        if (r == ARGAND_RESULT_OK)
            r = segment(k,sink,argand_series_cos(a)*v*previous,argand_series_sin(a)*v*previous*.5,x,y,a0*.9,.7);
        if (r == ARGAND_RESULT_OK && age < k->core_ms*2 && i < 20)
            r = segment(k,sink,x*.15,y*.15,x*1.4,y*1.4,argand_series_exp_negative(age/180)*k->brightness,.95);
        return r;
    }
    if (k->kind == KINETIC_RAIN || k->kind == KINETIC_SNOW) {
        const double delay = unit(k->seed,i,120)*k->life_ms*.6, lt = (age-delay)/1000;
        if (lt < 0) return ARGAND_RESULT_OK;
        const double v = k->launch*(.4+unit(k->seed,i,121));
        const double x = (unit(k->seed,i,122)-.5)*24+k->wind*lt+(k->kind == KINETIC_SNOW ? argand_series_sin(lt*2+i)*1.7 : 0);
        return point(k,sink,x,-8+v*lt,fade*k->brightness,.6,k->kind == KINETIC_SNOW ? 0xb7 : 0x2502);
    }
    return ARGAND_RESULT_OK;
}

/* A core of glyphs brightest at the centre, over a pale tint. */
typedef struct Core { double radius, strength; ArgandFieldCenter center; } Core;

static ArgandResult core_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const Core *c = context;
    (void)keep;
    const double dist = argand_field_offset(&c->center,sample->cell).distance;
    double a = 1-dist/(c->radius*2);
    if (a < 0) a = 0;
    a *= c->strength;
    if (a <= .02) return ARGAND_RESULT_OK;
    *out = argand_shade_tint(*out,weather_rgb(0xece2f4),a*.5,true,sample->rules);
    const char *glyph = dist < 1 ? "\xe2\x9c\xb6" : dist < 3 ? "\xe2\x9c\xb3" : "\xe2\x8b\x86";
    *out = argand_shade_glyph(*out,(ArgandByteView){glyph,3},weather_rgb(0xf2eaf3),a,sample->rules);
    return ARGAND_RESULT_OK;
}

/* Core and shockwave paint directly after the primitives. */
static ArgandResult paint(void *context, const ArgandParticleContext *at, uint32_t pass, ArgandCellLayer *layer,
                          const ArgandParticleLayerPaint *options)
{
    const WeatherKinetic *k = context;
    const double age = age_ms(k,at->now), t = age/1000;
    if (pass != 1 || !live(k,age)) return ARGAND_RESULT_OK;
    const double fade = argand_series_pow(1-age/k->life_ms,1.5);
    double core = 0, radius = 0, shockwave = 0;
    if (k->kind == KINETIC_SPARKS) core = argand_series_exp_negative(age/(k->core_ms > 1 ? k->core_ms : 1))*.65*k->brightness;
    else if (k->kind == KINETIC_NOVA) {
        core = k->core_ms ? argand_newton_sqrt(weather_clamp(1-age/k->core_ms,0,1))*k->brightness : 0;
        radius = k->force*t;
        shockwave = k->shockwave*fade;
    } else if (k->kind == KINETIC_RIPPLES) {
        radius = k->force*t;
        shockwave = fade*k->brightness;
    }
    const ArgandCellSize size = argand_cell_layer_size(layer);
    const double weight = options->weight;
    if (core > .01) {
        Core c = {1+core*3,core*weight,{.x=k->x,.y=k->y,.aspect_y=2,.root=ARGAND_FIELD_ROOT_NEWTON}};
        double top = floor(k->y-c.radius), left = floor(k->x-c.radius*2), bottom = k->y+c.radius;
        double right = k->x+c.radius*2;
        if (top < 0) top = 0;
        if (left < 0) left = 0;
        if (bottom >= size.rows) bottom = size.rows-1.0;
        if (right >= size.columns) right = size.columns-1.0;
        const ArgandCellRect bounds = argand_weather_cells_between_(left,floor(right)+1,top,floor(bottom)+1);
        const ArgandResult status = argand_cell_layer_shade(layer,bounds,0,ARGAND_MOTION_FULL,options->rules,core_shade,&c);
        if (status != ARGAND_RESULT_OK) return status;
    }
    if (shockwave > .005)
        for (int j = 0; j < 96; ++j) {
            const double a = j*PI/48;
            const double sx = floor((k->x+argand_series_cos(a)*radius)*2+.5);
            const double sy = floor((k->y+argand_series_sin(a)*radius*.5)*4+.5);
            if (sx < 0 || sy < 0 || sx >= size.columns*2.0 || sy >= size.rows*4.0) continue;
            const ArgandResult status = argand_cell_layer_dot(layer,(ArgandCellPoint){(int32_t)sx,(int32_t)sy},argand_weather_ink_(k->inks,290),
                                                              shockwave*weight,options->rules);
            if (status != ARGAND_RESULT_OK) return status;
        }
    return ARGAND_RESULT_OK;
}

WeatherKinetic argand_weather_kinetic_defaults_(int kind)
{
    return (WeatherKinetic){.kind=kind,.count=52,.life_ms=5000,.launch=12,.gravity=8,.drag=.65,.wind=1.2,.flicker_hz=18,
                            .trail_ms=90,.branches=5,.segments=10,.jitter=1.2,.core_ms=260,.shockwave=0,.force=48,
                            .brightness=.85,.spread=5,.reach=17,.seed=2030,
                            .glyphs={0xb7,0x2219,0x22c5,'*','+',0x2801,0x2802,0x2804},.glyph_count=8,.weight=1};
}

/* Paint one event onto a layer through an SDK emitter whose program carries
 * the formulas above. */
ArgandResult argand_weather_kinetic_event_(WeatherKinetic *k, uint32_t event_id, ArgandTimeUs now, ArgandCellLayer *layer)
{
    k->seed ^= (uint32_t)(event_id*UINT64_C(2654435761));
    const ArgandParticleProgram program = {.context=k,.emit_shared=emit_shared,.emit=emit,.paint=paint};
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.seed = k->seed;
    options.start_us = (ArgandTimeUs)(k->start_ms*1000);
    options.period_us = 0;
    options.births_per_tick = (uint32_t)k->count;
    options.capacity = (uint32_t)k->count;
    options.lifetime_min_us = options.lifetime_max_us = (ArgandTimeUs)(k->life_ms*1000);
    options.random = (ArgandParticleRandom){.unit=draw,.context=NULL};
    options.program = &program;
    ArgandParticleEmitter *emitter;
    ArgandResult status = argand_particle_emitter_create(NULL,&options,&emitter);
    if (status != ARGAND_RESULT_OK) return status;
    ArgandParticleLayerPaint paint_options = argand_particle_layer_paint_default();
    paint_options.origin_x = k->x;
    paint_options.origin_y = k->y;
    paint_options.palette = argand_weather_inks_palette_(k->inks);
    paint_options.weight = k->weight;
    paint_options.passes = 2;
    status = argand_particle_emitter_paint(emitter,now,layer,&paint_options);
    argand_particle_emitter_destroy(emitter);
    return status;
}

ArgandResult argand_weather_kinetic_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen)
{
    double anchor[2];
    if (!argand_weather_anchor_(scene,anchor)) return ARGAND_RESULT_OK;
    WeatherKinetic k = argand_weather_kinetic_defaults_(profile);
    k.seed = scene->seeded ? scene->seed : 2030;
    k.x = anchor[0];
    k.y = anchor[1];
    k.inks = scene->inks;
    k.count = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_COUNT,count,k.count);
    k.life_ms = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_DURATION,duration_ms,k.life_ms);
    k.brightness = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_INTENSITY,intensity,k.brightness);
    k.gravity = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_GRAVITY,gravity,k.gravity);
    if (profile == KINETIC_SPARKS || profile == KINETIC_NOVA) k.force = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_SPEED,speed,k.force);
    else k.launch = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_SPEED,speed,k.launch);
    return argand_weather_kinetic_event_(&k,1,scene->now,screen);
}
