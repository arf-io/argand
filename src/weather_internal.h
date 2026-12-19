#ifndef ARGAND_WEATHER_INTERNAL_H
#define ARGAND_WEATHER_INTERNAL_H

#include <argand/weather.h>
#include <argand/field.h>
#include <argand/numeric.h>
#include <argand/scene.h>
#include <argand/shade.h>

#include <math.h>

#define PI 3.14159265358979323846

/* What a weather's formulas read for one frame: the view, the emitter in
 * world space, the weather's clock, its seed and parameters, its inks and,
 * in the sample stage, the raster. */
typedef struct WeatherScene {
    ArgandCellSize size;
    int32_t viewport_rows;
    ArgandWeatherCamera camera;
    double emitter[3];
    double orientation[3];
    ArgandTimeUs now;
    uint32_t seed;
    bool seeded;
    ArgandLayerRaster *raster;
    const ArgandWeatherOptions *options;  /* Parameters: the set bits replace stock values. */
    const ArgandRgba *inks;               /* 360 inks. */
} WeatherScene;

/* A parameter: the option when its bit is set, else the stock value. */
#define WEATHER_PARAMETER(scene, bit, member, stock) (((scene)->options->set & (bit)) ? (scene)->options->member : (stock))

static inline ArgandRgba weather_rgb(uint32_t v)
{
    return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255};
}
static inline double weather_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The painters draw an 80 x 44 local tile centred on (40, 22) and place it
 * with its centre on an anchor: backgrounds at 0.7 and glyphs at 0.95 of
 * weight. */
enum { WEATHER_TILE_COLUMNS = 80, WEATHER_TILE_ROWS = 44 };
ArgandResult argand_weather_tile_create_(ArgandCellLayer **out);
ArgandResult argand_weather_tile_composite_(ArgandCellLayer *screen, const ArgandCellLayer *tile, double x, double y, double weight);
/* An emitter configured for one event: count particles, all born at
 * start_ms, living life_ms. */
ArgandParticleEmitterOptions argand_weather_event_emitter_(uint32_t count, double start_ms, double life_ms, const ArgandParticleProgram *program);
/* Cells x in [left, right) and y in [top, bottom) for integral left, top. */
ArgandCellRect argand_weather_cells_between_(double left, double right, double top, double bottom);
/* The ink of a whole hue, and the inks as a palette. */
ArgandRgba argand_weather_ink_(const ArgandRgba *inks, double hue);
ArgandPaletteView argand_weather_inks_palette_(const ArgandRgba *inks);
/* The stock inks: the hue wheel at lightness 0.83, chroma 0.1. */
void argand_weather_stock_inks_(ArgandRgba out[360]);

/* The view's projection and its layer camera (weather.c). */
bool argand_weather_project_(const WeatherScene *scene, ArgandWeatherTrig trig, const double world[3], double out[3]);
bool argand_weather_anchor_(const WeatherScene *scene, double out[2]);
ArgandLayerCamera argand_weather_layer_camera_(const WeatherScene *scene);

/* The painted families (weather_paint.c): one paints at scene->now. */
ArgandResult argand_weather_kinetic_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);
ArgandResult argand_weather_atelier_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);
ArgandResult argand_weather_observatory_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);
ArgandResult argand_weather_corona_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);
ArgandResult argand_weather_studio_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);
ArgandResult argand_weather_world_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);
ArgandResult argand_weather_thermal_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen);

/* The kinetic event, shared with opal-fronts (the ripples kind). */
enum { KINETIC_EMBERS, KINETIC_SPARKS, KINETIC_NOVA, KINETIC_RAIN, KINETIC_SNOW, KINETIC_RIPPLES };
typedef struct WeatherKinetic {
    int kind;
    double count, life_ms, launch, gravity, drag, wind, flicker_hz, trail_ms, branches, segments, jitter,
           core_ms, shockwave, force, brightness, spread, reach;
    uint32_t seed, glyphs[8], glyph_count;
    double start_ms;            /* Event clock origin. */
    double x, y;                /* Event cell position. */
    double weight;
    const ArgandRgba *inks;
} WeatherKinetic;
WeatherKinetic argand_weather_kinetic_defaults_(int kind);
ArgandResult argand_weather_kinetic_event_(WeatherKinetic *k, uint32_t event_id, ArgandTimeUs now, ArgandCellLayer *layer);

/* Argand Stage ripples: integer rings in Q8 cell units, coloured by a palette
 * cycled with distance; shared by pearl-bloom, pressure-shell and silk-tide. */
typedef struct WeatherStudio {
    uint32_t seed, duration_ms, speed, width, opacity, rings, aspect, strength, wave_scale;
    uint32_t palette_count, palette[5];
} WeatherStudio;
WeatherStudio argand_weather_studio_defaults_(void);
ArgandResult argand_weather_studio_tile_(const WeatherStudio *studio, uint64_t age_ms, ArgandCellLayer *tile);

/* Stepped weather (weather_volume.c): the volume's numbers, its program
 * and its floor store, owned by the weather. */
enum { VOLUME_LEAVES = 0, VOLUME_RAIN = 1, VOLUME_SNOW = 2 };
typedef struct WeatherVolume {
    int kind;
    uint32_t seed, count;
    double running_us, life_min_us, life_max_us, size_min, size_max;
    double position[3], extent[3], velocity[3], spread[3], gravity[3], wind[3], variation[3];
    double drag, wind_scale, wind_period, flutter_hz, flutter, lift, floor;
    uint32_t deposit_limit;    /* The floor's individual deposits. */
    uint32_t tile_limit;       /* The floor's merged tiles. */
    double cell_size;          /* The floor's tile cell, world units. */
    ArgandWeatherSettleInk settle_ink;
    void *settle_user;
} WeatherVolume;
typedef struct WeatherStepped {
    WeatherVolume volume;
    ArgandParticleProgram program;
    ArgandParticleEmitter *emitter;
    ArgandDeposits *deposits;
} WeatherStepped;
/* The volume of a stepped weather (kind), seeded and with its options. */
ArgandResult argand_weather_volume_prepare_(WeatherStepped *s, int kind, const WeatherScene *scene);
ArgandResult argand_weather_volume_simulate_(const ArgandAllocator *allocator, WeatherStepped *s, const WeatherScene *scene);
ArgandResult argand_weather_volume_draw_(WeatherStepped *s, const WeatherScene *scene);
ArgandResult argand_weather_volume_tiles_(WeatherStepped *s, const WeatherScene *scene);
void argand_weather_volume_release_(WeatherStepped *s);

/* The four surface field painters (weather_field.c), on a tile. */
ArgandResult argand_surface_field_tile_(const ArgandSurfaceField *field, int algorithm, ArgandTimeUs age_us, const ArgandRgba *inks,
                                        ArgandCellLayer *tile);

/* A weather built in memory the caller owns (argand_weather_size_ bytes), so a
 * scene element can keep it for one realization. init validates exactly as
 * create does. A stepped weather built so releases its simulation after
 * every draw; argand_weather_destroy leaves such a block alone. */
size_t argand_weather_size_(void);
ArgandResult argand_weather_init_(void *memory, const char *name, const ArgandWeatherOptions *options);

/* The scene's weather and surface field fields (scene_spatial.c). */
#define WEATHER_NAMES "hearth-spray branchlight chrysanthemum wire-rain pearl-flurry fractured-sun livewire copper-cinders " \
    "slantfall crystalline-drift rain-threads snow-dust lantern-motes pinfire corona-flare pearl-bloom starburst " \
    "forked-voltage solar-cinders leaf-ribbon storm-volume snowfall-volume ejecta-shell pressure-shell thermal-cinders " \
    "autumn-drift silver-squall snowglobe"
#define SURFACE_FIELD_NAMES "silk-tide satin-rings opal-fronts interference-tide"

#endif
