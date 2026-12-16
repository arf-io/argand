/* World weathers: starburst, forked-voltage, solar-cinders, leaf-ribbon,
 * storm-volume, snowfall-volume and ejecta-shell are particles in emitter
 * space, each projected on its own; pressure-shell is a studio ripple tile
 * laid on the emitter's oriented plane. */
#include "weather_internal.h"

enum { STARBURST, FORKED, CINDERS, RIBBON, STORM, SNOWFALL, EJECTA, PRESSURE };

typedef struct World {
    const WeatherScene *scene;
    int kind;
    uint32_t seed, count;
    double scale, gravity, life_ms;
} World;

static double unit(uint32_t seed, uint32_t index)
{
    return argand_hash32(seed^((index+1u)*2654435761u))/4294967296.0;
}

static double draw(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context;
    return unit((uint32_t)seed,(uint32_t)(id*4+salt));
}

static double soft(double x)
{
    x = weather_clamp(x,0,1);
    return x*x*(3-2*x);
}

static void ballistic(double theta, double lat, double rr, double speed, double g, double t, double out[3])
{
    out[0] = argand_series_cos(theta)*rr*speed*t;
    out[1] = lat*speed*t-g*t*t*.5;
    out[2] = argand_series_sin(theta)*rr*speed*t;
}

static void rising(double a, double b, double r, double scale, double g, double t, double out[3])
{
    out[0] = (a-.5)*scale*4*t+argand_series_sin(t*2+b*20)*scale*.4;
    out[1] = scale*(3+5*b)*t-g*t*t*.5;
    out[2] = (r-.5)*scale*4*t;
}

static void branch_point(double angle, uint32_t branch, double scale, double age, double v, double out[3])
{
    out[0] = argand_series_cos(angle)*scale*18*v+argand_series_sin(v*45+branch*3+floor(age*16))*scale*.5;
    out[1] = argand_series_sin(angle)*scale*18*v+argand_series_sin(v*63+branch*5)*scale*.6;
    out[2] = argand_series_sin(branch*7)*v*scale*7;
}

static ArgandResult emit(void *context, const ArgandParticleContext *at, const ArgandParticleSample *sample,
                         ArgandParticleSink *sink)
{
    const World *w = context;
    const double age = (double)at->now/1000/1000, life = w->life_ms/1000;
    const double fade = soft((1-age/life)*2), rise = soft(age/.12);
    const uint32_t i = (uint32_t)sample->id, seed = w->seed;
    const double a = unit(seed,i*4), v = unit(seed,i*4+1), r = unit(seed,i*4+2);
    const double wave = argand_series_sin(age*(9+12*a)+v*60), flicker = .7+.3*wave*wave;
    double alpha = fade*rise, hue, p[3], previous[3] = {0,0,0};
    uint32_t glyph;
    bool trail = false;
    if (w->kind == EJECTA) {
        const double latitude = 1-2*(i+.5)/w->count, ring = argand_newton_sqrt(1-latitude*latitude);
        const double angle = i*2.399963229728653+seed*.0001;
        const double radius = w->scale*(1+age*4.2)*(1+.13*argand_series_sin(angle*3+latitude*8+seed));
        const double clump = argand_series_sin(angle*2+latitude*9+seed);
        p[0] = argand_series_cos(angle)*ring*radius;
        p[1] = latitude*radius;
        p[2] = argand_series_sin(angle)*ring*radius;
        alpha *= .3+.7*clump*clump;
        hue = 25+260*age/life+60*a;
        glyph = 0xb7;
    } else if (w->kind == STARBURST) {
        const double theta = a*2*PI, lat = v*2-1, rr = argand_newton_sqrt(1-lat*lat), speed = w->scale*(4+r*12);
        ballistic(theta,lat,rr,speed,w->gravity,age,p);
        ballistic(theta,lat,rr,speed,w->gravity,age > .045 ? age-.045 : 0,previous);
        trail = true;
        hue = a*360;
        alpha *= flicker;
        glyph = 0x2219;
    } else if (w->kind == CINDERS || w->kind == RIBBON) {
        rising(a,v,r,w->scale,w->gravity,age,p);
        rising(a,v,r,w->scale,w->gravity,age > .06 ? age-.06 : 0,previous);
        trail = true;
        alpha *= flicker;
        hue = w->kind == RIBBON ? 35+v*95 : 15+v*60;
        glyph = w->kind == RIBBON ? (argand_series_sin(age*4+a*50) > 0 ? 0x2312 : 0x223c) : 0x2219;
    } else if (w->kind == FORKED) {
        uint32_t branches = w->count/14;
        if (branches < 3) branches = 3;
        const uint32_t branch = i%branches, segment = i/branches, steps = (w->count+branches-1)/branches;
        const double t = (double)segment/steps, angle = unit(seed,branch+800)*2*PI;
        branch_point(angle,branch,w->scale,age,t,p);
        branch_point(angle,branch,w->scale,age,t > .1 ? t-.1 : 0,previous);
        trail = true;
        hue = 205+v*100;
        const double strike = life < .85 ? life : .85;
        alpha *= weather_clamp(1-age/strike,0,1)*flicker;
        glyph = segment%3 == 0 ? 0x22c6 : 0xb7;
    } else {
        p[0] = (a-.5)*50*w->scale;
        p[1] = (v-.5)*30*w->scale-age*(w->kind == STORM ? 17 : 4);
        p[2] = (r-.5)*30*w->scale;
        alpha *= flicker;
        hue = w->kind == STORM ? 205 : 240;
        glyph = w->kind == STORM ? 0x2571 : 0xb7;
        if (w->kind == SNOWFALL) p[0] += argand_series_sin(age*1.6+v*22)*3;
    }
    /* Each trail is drawn from the particle back to its earlier position,
     * immediately before the particle's own glyph. */
    if (trail) {
        const ArgandParticlePrimitive line = {.kind=ARGAND_PARTICLE_PRIMITIVE_SEGMENT,.pass=0,.from={p[0],p[1],p[2]},
                                              .to={previous[0],previous[1],previous[2]},.opacity=alpha*.65,.tone=hue,.scalar=0};
        const ArgandResult status = argand_particle_sink_add(sink,&line);
        if (status != ARGAND_RESULT_OK) return status;
    }
    const ArgandParticlePrimitive point = {.kind=ARGAND_PARTICLE_PRIMITIVE_POINT,.pass=0,.from={p[0],p[1],p[2]},.to={0,0,0},.opacity=alpha*.9,.tone=hue,.scalar=glyph};
    return argand_particle_sink_add(sink,&point);
}

/* Emitter space keeps +Z toward the viewer; the world is -Z forward. */
static bool project(void *context, const double local[3], double cell[2])
{
    const WeatherScene *scene = context;
    const double world[3] = {scene->emitter[0]+local[0],scene->emitter[1]+local[1],scene->emitter[2]-local[2]};
    double p[3];
    if (!argand_weather_project_(scene,ARGAND_WEATHER_TRIG_SERIES,world,p)) return false;
    cell[0] = p[0]*.5;
    cell[1] = p[1]*.25;
    return true;
}

static void rotate(const double a[3], double v[3])
{
    if (!a[0] && !a[1] && !a[2]) return;
    double c = argand_series_cos(a[0]*PI/180), s = argand_series_sin(a[0]*PI/180), x = v[0], y = v[1], z = v[2];
    v[1] = c*y-s*z; v[2] = s*y+c*z;
    c = argand_series_cos(a[1]*PI/180); s = argand_series_sin(a[1]*PI/180); x = v[0]; z = v[2];
    v[0] = c*x+s*z; v[2] = -s*x+c*z;
    c = argand_series_cos(a[2]*PI/180); s = argand_series_sin(a[2]*PI/180); x = v[0]; y = v[1];
    v[0] = c*x-s*y; v[1] = s*x+c*y;
}

typedef struct Plane { const WeatherScene *scene; double right[3], up[3], scale; } Plane;

/* A tile cell's place: its offset from the tile centre on the plane, two
 * world units per row, projected to the nearest cell. */
static bool place(void *context, ArgandCellPoint source, ArgandCellPoint *destination)
{
    const Plane *plane = context;
    const WeatherScene *scene = plane->scene;
    double v[3], p[3];
    for (int k = 0; k < 3; ++k)
        v[k] = scene->emitter[k]+(plane->right[k]*(source.x-WEATHER_TILE_COLUMNS/2)+
                                  plane->up[k]*(-(source.y-WEATHER_TILE_ROWS/2)*2))*plane->scale;
    if (!argand_weather_project_(scene,ARGAND_WEATHER_TRIG_SERIES,v,p)) return false;
    const double x = floor(p[0]*.5+.5), y = floor(p[1]*.25+.5);
    if (x < 0 || y < 0 || x >= scene->size.columns || y >= scene->size.rows) return false;
    *destination = (ArgandCellPoint){(int32_t)x,(int32_t)y};
    return true;
}

static ArgandResult pressure_shell(const WeatherScene *scene, double scale, double life_ms, ArgandCellLayer *screen)
{
    const double elapsed = scene->now/1000.0;
    if (elapsed >= life_ms) return ARGAND_RESULT_OK;
    WeatherStudio b = argand_weather_studio_defaults_();
    b.seed = 1;
    b.duration_ms = (uint32_t)life_ms;
    b.speed = 2048;
    b.width = 384;
    b.opacity = 600;
    b.rings = 4;
    b.strength = 1000;
    const ArgandWeatherOptions *o = scene->options;
    if (o->set & ARGAND_WEATHER_SET_SPEED) b.speed = (uint32_t)floor(o->speed*256+.5);
    if (o->set & ARGAND_WEATHER_SET_OPACITY) b.opacity = (uint32_t)floor(o->opacity*1000+.5);
    if (o->set & ARGAND_WEATHER_SET_RINGS) b.rings = o->rings;
    Plane plane = {scene,{1,0,0},{0,1,0},scale};
    rotate(scene->orientation,plane.right);
    rotate(scene->orientation,plane.up);
    ArgandCellLayer *tile = NULL;
    ArgandResult r = argand_weather_tile_create_(&tile);
    if (r == ARGAND_RESULT_OK) r = argand_weather_studio_tile_(&b,(uint64_t)elapsed,tile);
    if (r == ARGAND_RESULT_OK) {
        ArgandCellCompositeOptions options = argand_cell_composite_options_default();
        options.placement = (ArgandCellPlacement){.place=place,.context=&plane};
        options.foreground_weight = .95;
        options.background_weight = .7;
        r = argand_cell_layer_composite(screen,tile,&options);
    }
    argand_cell_layer_destroy(tile);
    return r;
}

ArgandResult argand_weather_world_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen)
{
    World w = {scene,profile,scene->seeded ? scene->seed : 2654436959u,160,.65,8,5000};
    w.life_ms = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_DURATION,duration_ms,w.life_ms);
    if (profile == PRESSURE)
        return pressure_shell(scene,WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_SCALE,scale,.8273569514946142),w.life_ms,screen);
    w.count = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_COUNT,count,w.count);
    w.scale = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_SCALE,scale,w.scale);
    w.gravity = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_GRAVITY,gravity,w.gravity);
    if (scene->now/1000.0 >= w.life_ms) return ARGAND_RESULT_OK;
    const ArgandParticleProgram program = {.context=&w,.emit=emit};
    ArgandParticleEmitterOptions options = argand_weather_event_emitter_(w.count,0,w.life_ms,&program);
    options.seed = w.seed;
    options.random = (ArgandParticleRandom){.unit=draw,.context=NULL};
    ArgandParticleEmitter *emitter;
    ArgandResult r = argand_particle_emitter_create(NULL,&options,&emitter);
    if (r != ARGAND_RESULT_OK) return r;
    ArgandParticleLayerPaint paint = argand_particle_layer_paint_default();
    paint.projector = (ArgandParticleProjector){.project=project,.context=(void *)scene};
    paint.palette = argand_weather_inks_palette_(scene->inks);
    r = argand_particle_emitter_paint(emitter,scene->now,screen,&paint);
    argand_particle_emitter_destroy(emitter);
    return r;
}
