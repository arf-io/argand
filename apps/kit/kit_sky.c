/* The living sky: the SDK's backdrop engine under a slowly drifting camera.
 *
 * Two layers, both the SDK's own: a field (an aurora in the colours of the
 * story, sampled at half-cell height, or the SDK's stock haze sky field)
 * and a lattice starfield projected in three dimensions, so stars at
 * different depths slide past each other when the camera turns. */
#include "kit_sky.h"

#include <argand/numeric.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { HUES = 48, LEVELS = 32, GRID_W = 64, GRID_H = 24, HUE_STEPS = 4096 };

struct ArgandKitSky {
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandBackdropLayer layers[3];
    ArgandBackdropOptions options;
    ArgandStarHash far_hash, near_hash;
    ArgandKitSpring yaw, pitch;
    double heading;
    ArgandRgba lut[HUES][LEVELS];
    ArgandRgba lut_ink;
    int lut_story;
    float level[GRID_H + 1][GRID_W + 1], hue[GRID_H + 1][GRID_W + 1];
    double energy;
    ArgandVec3 stream;
    double haze, haze_turn, roam;
    ArgandSky *haze_sky;            /* the SDK's haze field, while there is a haze */
    ArgandSkyOptions haze_options;
    ArgandKitSpring energy_spring;
    ArgandTimeUs now;
};

static void build_lut(ArgandKitSky *sky)
{
    const ArgandKitStory *story = argand_kit_now();
    for (int h = 0; h < HUES; ++h) {
        const ArgandRgba tint = argand_kit_ramp(story, (double)h / HUES);
        for (int l = 0; l < LEVELS; ++l)
            sky->lut[h][l] = argand_kit_mix(story->ink, tint, 0.62 * (double)l / (LEVELS - 1));
    }
    sky->lut_ink = story->ink;
}

static ArgandResult field_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample sample, double *out)
{
    const ArgandKitSky *sky = user;
    const double w = view->size.columns ? (double)view->size.columns : 1.0;
    const double h = view->size.rows ? (double)view->size.rows : 1.0;
    double gx = (sample.x + sample.width * 0.5) / w * GRID_W, gy = (sample.y + sample.height * 0.5) / h * GRID_H;
    if (gx < 0) gx = 0;
    if (gy < 0) gy = 0;
    if (gx > GRID_W - 0.001) gx = GRID_W - 0.001;
    if (gy > GRID_H - 0.001) gy = GRID_H - 0.001;
    const int ix = (int)gx, iy = (int)gy;
    const double fx = gx - ix, fy = gy - iy;
#define BILERP(grid) ((grid[iy][ix] * (1 - fx) + grid[iy][ix + 1] * fx) * (1 - fy) + \
                      (grid[iy + 1][ix] * (1 - fx) + grid[iy + 1][ix + 1] * fx) * fy)
    const double level = BILERP(sky->level), hue = BILERP(sky->hue);
#undef BILERP
    /* One number carries both: the whole part is the hue band, the fraction the level. */
    *out = floor(argand_kit_clamp(hue, 0.0, 0.9999) * HUE_STEPS) + argand_kit_clamp(level, 0.0, 0.999);
    return ARGAND_RESULT_OK;
}

static ArgandResult field_color(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out)
{
    const ArgandKitSky *sky = user;
    (void)view;
    const double hue = fmod(floor(scalar), HUE_STEPS) / HUE_STEPS * HUES;
    const int h0 = (int)hue % HUES, h1 = (h0 + 1) % HUES;
    const double hf = hue - floor(hue);
    const double level = (scalar - floor(scalar)) * (LEVELS - 1);
    const int l0 = (int)level, l1 = l0 + 1 < LEVELS ? l0 + 1 : l0;
    const double lf = level - l0;
    double rgb[3];
    for (int k = 0; k < 3; ++k) {
        const uint8_t *a = &sky->lut[h0][l0].red, *b = &sky->lut[h1][l0].red;
        const uint8_t *c = &sky->lut[h0][l1].red, *d = &sky->lut[h1][l1].red;
        const double low = a[k] + (b[k] - a[k]) * hf, high = c[k] + (d[k] - c[k]) * hf;
        rgb[k] = low + (high - low) * lf;
    }
    *out = (ArgandRgba){(uint8_t)(rgb[0] + 0.5), (uint8_t)(rgb[1] + 0.5), (uint8_t)(rgb[2] + 0.5), 255};
    return ARGAND_RESULT_OK;
}

static ArgandResult star_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth,
                              ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    const ArgandKitSky *sky = user;
    (void)depth; (void)capacity;   /* one mark, and the capacity is at least one */
    const ArgandKitStory *story = argand_kit_now();
    (void)view;
    /* The twinkle is the layer's (ArgandStarfield.style.twinkle): the SDK scales
     * these marks, and the streak, by each star's own light. */
    const double near = 1.0 - argand_kit_clamp(distance / 90.0, 0.0, 1.0);
    const double alpha = argand_kit_clamp((0.7 + 0.6 * star->luminance * star->luminance) * (0.8 + 0.5 * near), 0.0, 1.0);
    const ArgandRgba tint = argand_kit_mix(story->bright, argand_kit_ramp(story, star->hue), 0.32);
    memset(out, 0, sizeof *out);
    out->color = tint;
    out->mark_count = 1;
    marks[0] = (ArgandStarMark){0, 0, alpha * (0.55 + 0.45 * sky->energy), 0, true, ARGAND_STAR_MARK_ALWAYS};
    if (star->luminance > 0.62 && near > 0.12) {
        /* The brighter ones get a glyph instead of a dot: a point, a star,
         * and for the few brightest and nearest a four-pointed one. */
        marks[0].dot = false;
        marks[0].scalar = star->luminance > 0.965 && near > 0.4 ? 0x2726 : star->luminance > 0.88 ? 0x22c6 : 0x00b7;
        marks[0].alpha = argand_kit_clamp(alpha * 1.3, 0.0, 1.0);
    }
    /* A streak behind a star that is streaming: longer and brighter the
     * nearer it passes. */
    if (sky->layers[1].stars.drift.trail_us) out->trail_alpha = argand_kit_clamp(alpha * (0.35 + 0.65 * near), 0.0, 1.0);
    return ARGAND_RESULT_OK;
}

static ArgandResult star_at(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t index,
                            ArgandStar *out)
{
    ArgandKitSky *sky = user;
    const ArgandResult result = argand_star_hash(&sky->far_hash, view, cx, cy, cz, index, out);
    const double size = sky->layers[1].stars.cell_size;
    out->position = (ArgandVec3){(cx + out->position.x) * size, (cy + out->position.y) * size, (cz + out->position.z) * size};
    return result;
}

static void refresh_grid(ArgandKitSky *sky, double t)
{
    for (int y = 0; y <= GRID_H; ++y)
        for (int x = 0; x <= GRID_W; ++x) {
            const double u = (double)x / GRID_W, v = (double)y / GRID_H;
            /* Curtains: stretched along x, flowing slowly, brighter in a band that wanders. */
            const double flow = argand_kit_noise(u * 2.2 + sky->heading * 0.01, v * 1.1, t * 0.05);
            const double curtain = argand_kit_noise(u * 5.0 + flow * 1.6 + t * 0.03, v * 1.8 - t * 0.02, t * 0.09);
            const double band = exp(-pow((v - (0.34 + 0.22 * (flow - 0.5))) * 2.6, 2.0));
            const double vignette = 1.0 - 0.55 * pow(fabs(u - 0.5) * 2.0, 2.4);
            double level = (0.10 + 0.90 * curtain * curtain) * (0.25 + 0.75 * band) * vignette;
            level *= 0.55 + 0.45 * sky->energy;
            sky->level[y][x] = (float)argand_kit_clamp(level, 0.0, 1.0);
            sky->hue[y][x] = (float)(fmod(0.08 + flow * 0.55 + u * 0.18 + t * 0.004, 1.0));
        }
}

ArgandKitSky *argand_kit_sky_mount(ArgandTree *tree, ArgandNodeId parent, ArgandNodeId *out)
{
    ArgandKitSky *sky = calloc(1, sizeof *sky);
    if (!sky) return NULL;
    sky->tree = tree;
    sky->far_hash.seed = 2030;
    sky->near_hash.seed = 77;
    sky->energy = 1.0;
    sky->roam = 1.0;
    sky->haze_turn = 90.0;
    sky->lut_story = -1;
    argand_kit_spring_set(&sky->yaw, 0.0, 0.9, 0);
    argand_kit_spring_set(&sky->pitch, 0.0, 0.9, 0);
    argand_kit_spring_set(&sky->energy_spring, 1.0, 0.5, 0);
    build_lut(sky);
    refresh_grid(sky, 0.0);

    sky->layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    sky->layers[0].field = (ArgandBackdropField){.scalar = field_scalar, .color = field_color, .user = sky,
                                                 .grid = ARGAND_GLYPHS_HALF_BLOCK, .sampling = ARGAND_GLYPHS_SHAPES};
    sky->layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
    sky->layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 22, .radius = 95, .per_cell = 2,
                                             .output = ARGAND_STARS_GLYPHS, .star = star_at, .look = star_look, .user = sky,
                                             .tag = {.sampling = ARGAND_GLYPHS_SHAPES}};
    /* Every star keeps its own time: a swell and fade, 1.4 to 4.2 seconds a
     * turn, down to a fifth of its light. */
    sky->layers[1].stars.style.twinkle = (ArgandTwinkle){.shape = ARGAND_TWINKLE_SINE, .period_us = 1400000,
                                                         .period_range_us = 2800000, .floor = 0.2, .peak = 1.0,
                                                         .exponent = 1.6};
    sky->layers[1].stars.trail_limit = 26;
    sky->options.layers = sky->layers;
    sky->options.count = 2;
    sky->options.view.background = argand_kit_now()->ink;
    sky->options.view.fov_degrees = 70;
    sky->options.view.near_depth = 0.2;
    sky->options.view.far_depth = 400;
    sky->options.repaint_us = ARGAND_FRAME_US;
    if (argand_backdrop_mount(tree, parent, (ArgandMountOptions){true, false, false}, &sky->options, &sky->node) != ARGAND_RESULT_OK) {
        free(sky);
        return NULL;
    }
    if (out) *out = sky->node;
    return sky;
}

void argand_kit_sky_free(ArgandKitSky *sky)
{
    if (!sky) return;
    argand_sky_destroy(sky->haze_sky);
    free(sky);
}

void argand_kit_sky_turn(ArgandKitSky *sky, double yaw_degrees, double pitch_degrees, ArgandTimeUs now)
{
    argand_kit_spring_to(&sky->yaw, yaw_degrees, now);
    argand_kit_spring_to(&sky->pitch, pitch_degrees, now);
}

void argand_kit_sky_stream(ArgandKitSky *sky, double yaw_degrees, double pitch_degrees, double speed, ArgandTimeUs trail_us)
{
    const double yaw = yaw_degrees * 3.14159265358979323846 / 180.0, pitch = pitch_degrees * 3.14159265358979323846 / 180.0;
    /* The camera looks along +z; stars heading for it travel toward -z. */
    sky->stream = (ArgandVec3){sin(yaw) * cos(pitch) * speed, sin(pitch) * speed, -cos(yaw) * cos(pitch) * speed};
    sky->layers[1].stars.drift.trail_us = speed > 0.0 ? trail_us : 0;
}

void argand_kit_sky_stars(ArgandKitSky *sky, double cell_size, uint32_t per_cell)
{
    sky->layers[1].stars.cell_size = cell_size >= 8.0 ? cell_size : 8.0;
    sky->layers[1].stars.per_cell = per_cell ? (per_cell < 8 ? per_cell : 8) : 1;
}

/* The clouds keep to the hues of the story's own accents. */
static void haze_hues(ArgandSkyOptions *haze) { argand_kit_hues(argand_kit_now(), &haze->haze_hue, &haze->haze_range); }

/* The haze is the SDK's stock sky field: the kit only says how deep, how
 * fast it turns, and each frame which way the camera faces and how quiet
 * the sky should be. */
void argand_kit_sky_haze(ArgandKitSky *sky, double depth, double turn_seconds)
{
    sky->haze = argand_kit_clamp(depth, 0.0, 1.0);
    sky->haze_turn = turn_seconds > 1.0 ? turn_seconds : 90.0;
    if (sky->haze <= 0.0) {
        argand_sky_destroy(sky->haze_sky);
        sky->haze_sky = NULL;
        sky->layers[0].field = (ArgandBackdropField){.scalar = field_scalar, .color = field_color, .user = sky, .grid = ARGAND_GLYPHS_HALF_BLOCK, .sampling = ARGAND_GLYPHS_SHAPES};
        return;
    }
    sky->haze_options = (ArgandSkyOptions){.set = ARGAND_SKY_SET_BACKGROUND | ARGAND_SKY_SET_HAZE_DEPTH | ARGAND_SKY_SET_HAZE_TURN | ARGAND_SKY_SET_HAZE_HEADING |
                                               ARGAND_SKY_SET_HAZE_ENERGY | ARGAND_SKY_SET_HAZE_HUE | ARGAND_SKY_SET_HAZE_RANGE | ARGAND_SKY_SET_SAMPLING,
                                       .background = argand_kit_now()->ink, .haze_depth = sky->haze, .haze_turn_s = sky->haze_turn,
                                       .haze_heading = 0.0, .haze_energy = 1.0, .sampling = ARGAND_GLYPHS_SHAPES};
    haze_hues(&sky->haze_options);
    if (sky->haze_sky && argand_sky_update(sky->haze_sky, &sky->haze_options) == ARGAND_RESULT_OK) return;
    ArgandBackdropLayer layers[ARGAND_SKY_LAYERS];
    size_t count = 0;
    if (!sky->haze_sky && argand_sky_create(NULL, "haze", &sky->haze_options, &sky->haze_sky) != ARGAND_RESULT_OK) return;
    if (argand_sky_layers(sky->haze_sky, layers, &count) == ARGAND_RESULT_OK) sky->layers[0] = layers[0];
}

void argand_kit_sky_roam(ArgandKitSky *sky, double amount) { sky->roam = amount > 0.0 ? amount : 0.0; }

void argand_kit_sky_energy(ArgandKitSky *sky, double energy, ArgandTimeUs now) { argand_kit_spring_to(&sky->energy_spring, energy, now); }

void argand_kit_sky_update(ArgandKitSky *sky, ArgandTimeUs now)
{
    const double t = (double)now / 1e6;
    sky->now = now;
    sky->energy = argand_kit_spring_at(&sky->energy_spring, now);
    const ArgandKitStory *story = argand_kit_now();
    sky->heading = argand_kit_spring_at(&sky->yaw, now);
    if (sky->haze_sky) {
        sky->haze_options.background = story->ink;
        haze_hues(&sky->haze_options);
        sky->haze_options.haze_heading = argand_kit_clamp(sky->heading, -3600.0, 3600.0);
        sky->haze_options.haze_energy = argand_kit_clamp(sky->energy, 0.0, 1.0);
        (void)argand_sky_update(sky->haze_sky, &sky->haze_options);
    } else {
        if (memcmp(&sky->lut_ink, &story->ink, sizeof story->ink) || sky->lut_story != argand_kit_story_index()) {
            build_lut(sky);
            sky->lut_story = argand_kit_story_index();
        }
        refresh_grid(sky, argand_kit_app_reduced() ? 0.0 : t);
    }
    ArgandBackdropView *view = &sky->options.view;
    view->background = story->ink;
    const double drift = argand_kit_app_reduced() ? 0.0 : t;
    /* A camera that roams further also turns faster, up to twice as fast. */
    const double r = sky->roam, pace = drift * (r > 1.0 ? (r < 4.0 ? 1.0 + (r - 1.0) / 3.0 : 2.0) : 1.0);
    view->camera.position = (ArgandVec3){sin(drift * 0.021) * 6.0, cos(drift * 0.017) * 2.0, drift * 0.35};
    view->camera.yaw = sky->heading + sin(pace * 0.05) * 1.5 * r;
    view->camera.pitch = argand_kit_spring_at(&sky->pitch, now) + cos(pace * 0.04) * 1.0 * (1.0 + (r - 1.0) * 0.5);
    view->camera.roll = sin(pace * 0.03) * 1.2 * (1.0 + (r - 1.0) * 0.5);
    sky->layers[1].stars.drift.velocity = argand_kit_app_reduced() ? (ArgandVec3){0, 0, 0} : sky->stream;
    (void)argand_backdrop_set(sky->tree, sky->node, &sky->options);
}
