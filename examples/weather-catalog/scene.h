#ifndef WEATHER_CATALOG_SCENE_H
#define WEATHER_CATALOG_SCENE_H

#include <argand/cell_layer.h>
#include <argand/field.h>
#include <argand/shade.h>
#include <argand/backdrop.h>
#include <argand/layer_raster.h>
#include <argand/editor.h>
#include <argand/component.h>
#include <argand/numeric.h>
#include <argand/weather.h>

#include <math.h>
#include <stdio.h>
#include <stdint.h>

#define PI 3.14159265358979323846

/* The catalogue study scene: a pinhole camera over the cell grid, the
 * emitter's world position and the clock. The weather itself is the SDK's
 * (<argand/weather.h>); this is the composition it is drawn in. */
typedef struct Camera {
    double position[3], yaw, pitch, roll, fov, near, far;
    bool orthographic;
    double span;                /* Orthographic: world units across the screen. */
} Camera;

typedef struct Scene {
    ArgandCellSize size;
    int32_t viewport_rows;      /* Rows above the status and prompt lines. */
    Camera camera;
    double emitter[3];
    double orientation[3];      /* Authored birth orientation, degrees. */
    ArgandTimeUs now;
    uint32_t seed;              /* Replaces the identity's seed when seeded. */
    bool seeded;
    const char *particles;      /* Stepped identities: write particle states here. */
    uint32_t scene_seed;        /* The scene's seed: stars and emitter seeds. */
    uint32_t background;        /* The environment's solid color. */
    unsigned stars;             /* Default starfield density; zero hides it. */
    double star_far;            /* Starfield radius in world units; zero is 150. */
    double life_min_ms, life_max_ms;   /* Stepped identities: lifetime override when nonzero. */
    ArgandLayerRaster *raster;  /* The scene's samples: environment and stepped weather. */
    int env_style;              /* The sky field (<argand/sky.h>): 0 solid, 1 linear, 2 plasma, 3 wave, 4 caustic, 5 contours. */
    const char *status_text;    /* A horizontal status message on the bottom row, or NULL. */
    double prompt_alpha;        /* The prompt band's fill; zero is 0.22. */
    const char *draft;          /* Text drafted into the prompt, or NULL. */
    struct { int32_t x, y; const char *text; uint32_t color; } labels[4];   /* Text widgets. */
    int label_count;
    /* Stepped identities: at reemit_us, release reemit_count particles
     * of floor tile reemit_tile at reemit_velocity (the aggregate-reemit op). */
    ArgandTimeUs reemit_us;
    uint32_t reemit_tile, reemit_count;
    double reemit_velocity[3];
    const ArgandRgba *inks;     /* The weather's 360 inks, or NULL for the SDK's. */
} Scene;

/* Fragment owners in the scene raster. */
enum { STAR_OWNER = 0x10000000u, PARTICLE_OWNER = 0x20000000u, DEPOSIT_OWNER = 0x30000000u, TILE_OWNER = 3 };
ArgandResult environment_draw(const Scene *scene, ArgandLayerRaster *raster);
ArgandResult chrome_compose(const Scene *scene, const ArgandCellLayer *layer, ArgandTree **tree, ArgandEditor **editor);

/* The scene as the SDK's weather view and frame, and its camera. */
ArgandWeatherCamera scene_weather_camera(const Scene *scene);
ArgandWeatherView scene_view(const Scene *scene);
ArgandLayerViewFrame scene_frame(const Scene *scene);
ArgandLayerCamera scene_layer_view(const Scene *scene);
/* Project a world point to 2 x 4 sample coordinates and depth (table sine). */
bool scene_project(const Scene *scene, const double world[3], double out[3]);
/* The scene's options for a weather: its camera and viewport, and the
 * seed, lifetime, re-emission and inks it sets where the weather takes them. */
ArgandWeatherOptions scene_weather_options(const Scene *scene, const char *weather);

/* The painters' wheel of 360 inks: the SDK's (table) or argand_color_to_rgba's
 * OKLCH conversion (--wheel sdk). */
typedef enum WheelSource { WHEEL_TABLE, WHEEL_SDK } WheelSource;
extern WheelSource wheel_source;
const ArgandRgba *scene_inks(void);

static inline ArgandRgba rgb(uint32_t v)
{
    return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255};
}

/* Electrical studies (electrical.c): each a scene of SDK arcs. */
ArgandResult electrical_samples(const Scene *scene, int profile);
void electrical_commands(int profile, FILE *out);

/* The visible floor guide at height h, alpha and sampling. */
ArgandResult floor_draw(ArgandLayerRaster *raster, const ArgandLayerCamera *view, double h, double alpha, ArgandSamplingMode sampling);

void atlas_floor_setup(Scene *scene);
ArgandResult atlas_floor_samples(const Scene *scene, int profile);
void atlas_field_setup(Scene *scene);
void atlas_emitter_setup(Scene *scene);
ArgandResult atlas_emitter_samples(const Scene *scene, int profile);
ArgandResult atlas_field_samples(const Scene *scene, int profile);

/* A stepped weather's particle states as "serial phase x y z vx vy vz born
 * life" lines, positions and velocities in 1/65536 units. */
int volume_dump(const ArgandParticleEmitter *emitter, const char *path);

#endif
