/* Observatory weathers (rain-threads, snow-dust, lantern-motes, pinfire)
 * and corona-flare: a local tile of glyphs or a Gaussian ring, placed on
 * the projected emitter. */
#include "weather_internal.h"

enum { RAIN, SNOW, MOTES, SPARKS };

typedef struct Observatory {
    int kind;
    uint32_t seed;
    double speed, intensity, duration_ms;
} Observatory;

static double unit(uint32_t seed, uint32_t index)
{
    return argand_hash32(seed^((index+1u)*2654435769u))/4294967296.0;
}

static double draw(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context;
    return unit((uint32_t)(seed+salt),(uint32_t)id);
}

/* The tile ink follows the event's hue clock. */
static ArgandRgba event_ink(const ArgandRgba *inks, uint32_t seed, double elapsed_ms)
{
    const double hue = seed*53.0+elapsed_ms*.02;
    return argand_weather_ink_(inks,floor(hue+.5));
}

static ArgandResult evaluate(void *context, const ArgandParticleContext *at, ArgandParticleSample *sample, bool *alive)
{
    const Observatory *o = context;
    const double t = at->now/1000000.0, remaining = 1-(double)at->now/(o->duration_ms*1000);
    double r, r2;
    ArgandResult status = argand_particle_random(at,sample->id,0,&r);
    if (status == ARGAND_RESULT_OK) status = argand_particle_random(at,sample->id,7919,&r2);
    if (status != ARGAND_RESULT_OK) return status;
    const uint32_t index = (uint32_t)sample->id;
    double x = 0, y = 0;
    uint32_t glyph = 0xb7;
    if (o->kind == RAIN) {
        x = (r-.5)*20;
        y = -r2*14+t*o->speed;
        glyph = index%2 ? 0x2571 : 0x2502;
    } else if (o->kind == SNOW) {
        x = (r-.5)*24+argand_series_sin(2*t+r2*2*PI)*2;
        y = -12-r2*8+t*o->speed*.4;
        glyph = (const uint32_t[]){0xb7,0x2219,0x22c5}[index%3];
    } else if (o->kind == MOTES) {
        x = (r-.5)*t*8;
        y = -t*o->speed*(.2+r2*.4);
        glyph = 0x2219;
    } else {
        x = argand_series_cos(r*2*PI)*t*o->speed*r2;
        y = argand_series_sin(r*2*PI)*t*o->speed*r2*.5+t*t*2;
    }
    sample->position = (ArgandPoint){x,y};
    sample->opacity = o->intensity*(remaining*remaining)*(.5+.5*r);
    sample->scalar = glyph;
    *alive = true;
    return ARGAND_RESULT_OK;
}

/* The tile keeps the last glyph written to each cell over transparent black. */
ArgandResult argand_weather_observatory_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen)
{
    double anchor[2];
    if (!argand_weather_anchor_(scene,anchor)) return ARGAND_RESULT_OK;
    Observatory o = {profile,scene->seeded ? scene->seed : 1,12,.6,3200};
    o.speed = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_SPEED,speed,o.speed);
    o.intensity = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_INTENSITY,intensity,o.intensity);
    o.duration_ms = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_DURATION,duration_ms,o.duration_ms);
    const double elapsed = scene->now/1000.0;
    if (elapsed >= o.duration_ms || o.intensity == 0) return ARGAND_RESULT_OK;
    const ArgandRgba ink = event_ink(scene->inks,o.seed,elapsed);
    const ArgandParticleProgram program = {.context=&o,.evaluate=evaluate};
    ArgandParticleEmitterOptions options = argand_weather_event_emitter_((uint32_t)(16+24*o.intensity+.5),0,o.duration_ms,&program);
    options.seed = o.seed;
    options.random = (ArgandParticleRandom){.unit=draw,.context=NULL};
    options.birth_color = ink;
    ArgandParticleEmitter *emitter;
    ArgandCellLayer *tile;
    ArgandResult r = argand_particle_emitter_create(NULL,&options,&emitter);
    if (r != ARGAND_RESULT_OK) return r;
    r = argand_weather_tile_create_(&tile);
    if (r == ARGAND_RESULT_OK) {
        ArgandParticleLayerPaint paint = argand_particle_layer_paint_default();
        paint.origin_x = WEATHER_TILE_COLUMNS/2;
        paint.origin_y = WEATHER_TILE_ROWS/2;
        r = argand_particle_emitter_paint(emitter,scene->now,tile,&paint);
        if (r == ARGAND_RESULT_OK) r = argand_weather_tile_composite_(screen,tile,anchor[0],anchor[1],1);
        argand_cell_layer_destroy(tile);
    }
    argand_particle_emitter_destroy(emitter);
    return r;
}

/* Corona: a ring of width w expanding at speed, its strength falling with
 * the square of the remaining time, and a three-step core glyph. */
typedef struct Corona { double radius, width, strength, age; ArgandRgba ink; ArgandFieldCenter center; } Corona;

static ArgandResult corona_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const Corona *c = context;
    (void)keep;
    const double ring = argand_field_offset(&c->center,sample->cell).distance-c->radius;
    *out = argand_shade_tint(*out,c->ink,argand_series_exp_negative(ring*ring/(c->width*c->width))*c->strength*.65,false,
                             sample->rules);
    if (sample->cell.x == WEATHER_TILE_COLUMNS/2 && sample->cell.y == WEATHER_TILE_ROWS/2 && c->age < 650) {
        const char *glyph = c->age < 200 ? "\xe2\x88\x99" : c->age < 430 ? "\xe2\x9c\xa6" : "\xe2\x9c\xa7";
        *out = argand_shade_glyph(*out,(ArgandByteView){glyph,3},c->ink,c->strength,sample->rules);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_weather_corona_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen)
{
    (void)profile;
    double anchor[2];
    if (!argand_weather_anchor_(scene,anchor)) return ARGAND_RESULT_OK;
    const double speed = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_SPEED,speed,12);
    const double width = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_WIDTH,width,1.7);
    const double intensity = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_INTENSITY,intensity,.51);
    const double duration = WEATHER_PARAMETER(scene,ARGAND_WEATHER_SET_DURATION,duration_ms,3200), id = 1;
    const double age = scene->now/1000.0;
    if (age >= duration || intensity == 0) return ARGAND_RESULT_OK;
    const double remaining = 1-age/duration;
    Corona c = {age/1000*speed,width,intensity*(remaining*remaining),age,event_ink(scene->inks,(uint32_t)id,age),
                {.x=40,.y=22,.offset_y=.5,.aspect_y=2,.root=ARGAND_FIELD_ROOT_NEWTON}};
    const double extent = c.radius+width*3;
    const ArgandCellRect bounds = argand_weather_cells_between_(fmax(0,floor(40-extent)),fmin(WEATHER_TILE_COLUMNS,40+extent),
                                                                fmax(0,floor(22-extent/2)),fmin(WEATHER_TILE_ROWS,22+extent/2));
    ArgandCellLayer *tile = NULL;
    ArgandResult r = argand_weather_tile_create_(&tile);
    if (r == ARGAND_RESULT_OK) r = argand_cell_layer_shade(tile,bounds,0,ARGAND_MOTION_FULL,(ArgandMixRules){0},corona_shade,&c);
    if (r == ARGAND_RESULT_OK) r = argand_weather_tile_composite_(screen,tile,anchor[0],anchor[1],1);
    argand_cell_layer_destroy(tile);
    return r;
}
