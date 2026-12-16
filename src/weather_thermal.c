/* Thermal weathers: thermal-cinders rise, arc over and burn out;
 * autumn-drift leaves fall turning, drawn as outline, midrib and veins.
 * Both are drawn in emitter space and projected through the camera. */
#include "weather_internal.h"

enum { CINDERS, LEAVES };

typedef struct Thermal {
    const WeatherScene *scene;
    int kind;
    uint32_t seed;
    double life_ms;
} Thermal;

static double unit(uint32_t seed, uint32_t index)
{
    return argand_hash32(seed^((index+1u)*2654435769u))/4294967296.0;
}

static double draw(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context;
    return unit((uint32_t)seed,(uint32_t)(id+salt));
}

static double sine(double radians) { return argand_table_sin(radians*180/PI); }
static double cosine(double radians) { return argand_table_cos(radians*180/PI); }

static void ember_at(uint32_t seed, uint32_t i, double t, double out[3])
{
    const double rise = .5+unit(seed,i*11)*.45, h = 8+unit(seed,i*11+1)*13, fall = 2.9+unit(seed,i*11+2)*1.6;
    const double u = 1-t/rise;
    const double y = t < rise ? h*(1-u*u) : h*(1-argand_series_pow_unit(weather_clamp((t-rise)/fall,0,1),1.6));
    const double drift = (unit(seed,i*11+3)-.5)*4, swirl = unit(seed,i*11+4)*2*PI;
    out[0] = drift*t*.55+sine(t*2.3+swirl)*(t*.6 < 2 ? t*.6 : 2);
    out[1] = y > 0 ? y : 0;
    out[2] = (unit(seed,i*11+5)-.5)*t*2+cosine(t+swirl)*t*.2;
}

static ArgandResult add(ArgandParticleSink *sink, uint32_t pass, const double a[3], const double b[3], double opacity,
                        double hue, uint32_t glyph)
{
    const ArgandParticlePrimitive p = {.kind=pass ? ARGAND_PARTICLE_PRIMITIVE_POINT : ARGAND_PARTICLE_PRIMITIVE_SEGMENT,.pass=pass,
                                       .from={a[0],a[1],a[2]},.to={b[0],b[1],b[2]},.opacity=opacity,.tone=hue,.scalar=glyph};
    return argand_particle_sink_add(sink,&p);
}

static void leaf_vertex(const double center[3], double scale, const double turn[4], double x, double y, double out[3])
{
    const double ca = turn[0], sa = turn[1], cr = turn[2], sr = turn[3], u = (x*sa+y*ca)*scale;
    out[0] = center[0]+(x*ca-y*sa)*scale;
    out[1] = center[1]+u*cr;
    out[2] = center[2]+u*sr;
}

static ArgandResult emit(void *context, const ArgandParticleContext *at, const ArgandParticleSample *sample,
                         ArgandParticleSink *sink)
{
    const Thermal *th = context;
    const double t = (double)at->now/1000/1000;
    const uint32_t i = (uint32_t)sample->id, seed = th->seed;
    if (th->kind == CINDERS) {
        const double tt = t-unit(seed,i*11+6)*.23;
        if (tt < 0) return ARGAND_RESULT_OK;
        const bool survivor = unit(seed,i*11+7) < .12;
        const double burnout = survivor ? th->life_ms/1000 : 1.25+unit(seed,i*11+8)*3.1;
        if (tt > burnout) return ARGAND_RESULT_OK;
        double p[3];
        ember_at(seed,i,tt,p);
        const bool ground = p[1] < .02;
        const double fade = weather_clamp((burnout-tt)/.65,0,1), flicker = .5+.5*unit(seed+i,(uint32_t)floor(tt*12));
        const double alpha = fade*flicker*(ground ? .35 : weather_clamp(1-tt*.075,.3,1)), heat = weather_clamp(1-tt/6,0,1);
        ArgandResult r = add(sink,1,p,p,alpha,18+heat*38,ground ? 0xb7 : flicker > .92 ? 0x2727 : flicker > .75 ? 0x2219 : 0xb7);
        if (r == ARGAND_RESULT_OK && !ground) {
            double previous[3];
            ember_at(seed,i,tt > .055 ? tt-.055 : 0,previous);
            r = add(sink,0,previous,p,alpha*.45,28+heat*30,0);
        }
        return r;
    }
    const double tt = t-unit(seed,i*9)*.45;
    if (tt < 0) return ARGAND_RESULT_OK;
    const double phase = unit(seed,i*9+1)*2*PI, h = 12+unit(seed,i*9+2)*10, scale = 1.1+unit(seed,i*9+3)*1.1;
    const double y = h-tt*(2.8+unit(seed,i*9+5));
    const double center[3] = {(unit(seed,i*9+4)-.5)*28+tt*1.5+sine(tt*1.7+phase)*2,y > 0 ? y : 0,
                              (unit(seed,i*9+6)-.5)*17+sine(tt*.8+phase)*3};
    const double yaw = phase+tt*(.7+unit(seed,i*9+7)), roll = sine(tt*2+phase)*1.15;
    const double turn[4] = {cosine(yaw),sine(yaw),cosine(roll),sine(roll)};
    const double alpha = weather_clamp((th->life_ms/1000-tt)/1.1,0,1)*(center[1] < .1 ? .65 : 1);
    const double hue = 28+unit(seed,i*9+8)*60;
    double previous[3] = {0,0,0}, v[3], a[3], b[3];
    for (int k = 0; k < 17; ++k) {
        const double angle = k*2*PI/16;
        leaf_vertex(center,scale,turn,sine(angle)*.48*sine(angle/2),cosine(angle),v);
        if (k) {
            const ArgandResult r = add(sink,0,previous,v,alpha*.85,hue,0);
            if (r != ARGAND_RESULT_OK) return r;
        }
        previous[0] = v[0]; previous[1] = v[1]; previous[2] = v[2];
    }
    leaf_vertex(center,scale,turn,0,-1.25,a);
    leaf_vertex(center,scale,turn,0,.85,b);
    ArgandResult r = add(sink,0,a,b,alpha*.9,hue+12,0);
    static const double veins[3] = {-.4,.15,.6};
    for (int k = 0; r == ARGAND_RESULT_OK && k < 3; ++k) {
        leaf_vertex(center,scale,turn,0,veins[k]-.2,a);
        leaf_vertex(center,scale,turn,.3,veins[k]+.05,b);
        r = add(sink,0,a,b,alpha*.45,hue+6,0);
    }
    return r;
}

static bool project(void *context, const double local[3], double cell[2])
{
    const WeatherScene *scene = context;
    const double world[3] = {scene->emitter[0]+local[0],scene->emitter[1]+local[1],scene->emitter[2]-local[2]};
    double p[3];
    if (!argand_weather_project_(scene,ARGAND_WEATHER_TRIG_TABLE,world,p)) return false;
    cell[0] = p[0]*.5;
    cell[1] = p[1]*.25;
    return true;
}

ArgandResult argand_weather_thermal_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen)
{
    Thermal th = {scene,profile,scene->seeded ? scene->seed : 2654436959u,6500};
    th.life_ms = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_DURATION,duration_ms,th.life_ms);
    if (scene->now/1000.0 >= th.life_ms) return ARGAND_RESULT_OK;
    const ArgandParticleProgram program = {.context=&th,.emit=emit};
    const uint32_t count = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_COUNT,count,profile == CINDERS ? 88u : 20u);
    ArgandParticleEmitterOptions options = argand_weather_event_emitter_(count,0,th.life_ms,&program);
    options.seed = th.seed;
    options.random = (ArgandParticleRandom){.unit=draw,.context=NULL};
    ArgandParticleEmitter *emitter;
    ArgandResult r = argand_particle_emitter_create(NULL,&options,&emitter);
    if (r != ARGAND_RESULT_OK) return r;
    ArgandParticleLayerPaint paint = argand_particle_layer_paint_default();
    paint.projector = (ArgandParticleProjector){.project=project,.context=(void *)scene};
    paint.palette = argand_weather_inks_palette_(scene->inks);
    paint.passes = 2;
    r = argand_particle_emitter_paint(emitter,scene->now,screen,&paint);
    argand_particle_emitter_destroy(emitter);
    return r;
}
