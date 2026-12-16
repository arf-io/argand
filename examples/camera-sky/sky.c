/* The example's skies, composed from the SDK: the sky fields and starfields
 * of <argand/sky.h>, and the window backgrounds with the warp's starfield
 * of <argand/window_background_warp.h> for the application skies. This
 * file chooses which and sets the view; every formula is the SDK's. */
#include "camera_sky.h"

#include <argand/sky.h>
#include <argand/window_background_warp.h>

#include <stdlib.h>
#include <string.h>

static ArgandRgba rgba(uint32_t rgb) { return (ArgandRgba){(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, 255}; }

struct Sky {
    ArgandSky *sky;
    ArgandWindowBackground *background;
    ArgandBackdropLayer layers[4];
    size_t count;
};

static int application(const SkyOptions *o, Sky *sky)
{
    static const ArgandWindowBackgroundSampling samplings[] = {ARGAND_WINDOW_BACKGROUND_HALF, ARGAND_WINDOW_BACKGROUND_VERTICAL,
                                                               ARGAND_WINDOW_BACKGROUND_BRAILLE, ARGAND_WINDOW_BACKGROUND_CELL};
    ArgandWindowBackgroundInfo info;
    const ArgandWindowPaletteOptions po = {.set = ARGAND_WINDOW_PALETTE_SET_BACKGROUND, .background = rgba(o->background)};
    ArgandWindowPalette palette;
    /* A blank cell's foreground is its own background, as the sky's cell grid draws it. */
    const ArgandWindowBackgroundOptions wo = {.sampling = samplings[o->app_sampling], .palette = &palette,
                                              .variant = o->observatory ? ARGAND_WINDOW_BACKGROUND_OBSERVATORY : ARGAND_WINDOW_BACKGROUND_WORKSPACE,
                                              .cell_ink = ARGAND_WINDOW_BACKGROUND_CELL_MATCH};
    if (argand_window_background_info((size_t)o->app_style, &info) || argand_window_palette_prepare(&po, &palette) ||
        argand_window_background_create(NULL, info.name, &wo, &sky->background) ||
        argand_window_background_warp(sky->background, sky->layers))
        return 0;
    /* The warp flies its starfield; every other style twinkles in its cells. */
    sky->count = strcmp(info.name, "warp") ? 1 : ARGAND_WINDOW_WARP_LAYERS;
    return 1;
}

int camera_sky_scene(const SkyOptions *o, ArgandBackdropView *view, Sky **out)
{
    Sky *sky = calloc(1, sizeof(*sky));
    if (!sky) return 0;
    *view = (ArgandBackdropView){0};
    view->size = o->size;
    view->time = o->time_us;
    view->background = rgba(o->background);
    view->camera = o->camera;
    view->fov_degrees = o->fov;
    view->near_depth = o->near_depth;
    view->far_depth = o->far_depth;
    if (o->kind == SKY_APPLICATION) {
        if (!application(o, sky)) { camera_sky_free(sky); return 0; }
        *out = sky;
        return 1;
    }
    ArgandSkyInfo info;
    ArgandSkyOptions so = {.set = ARGAND_SKY_SET_BACKGROUND | ARGAND_SKY_SET_SAMPLING | ARGAND_SKY_SET_SEED, .background = rgba(o->background),
                           .sampling = o->sampling, .seed = o->seed};
    if (o->kind == SKY_ENVIRONMENT && o->stars) {
        so.stars = ARGAND_SKY_STUDY_STARS;
        so.set |= ARGAND_SKY_SET_STAR_COUNT | ARGAND_SKY_SET_STAR_FAR;
        so.star_count = o->stars;
        so.star_far = o->star_far;
        so.viewport = o->viewport;
        /* The fragment store: six layers, three kept, depth in 1/1024
         * units, duplicates within two units merged. */
        view->raster = (ArgandLayerRasterOptions){.layers = 6, .kept_layers = 3, .depth_scale = 1024, .merge_depth = 2};
    }
    if (o->kind == SKY_SOURCE) {
        so.stars = ARGAND_SKY_SOURCE_STARS;
        so.set |= ARGAND_SKY_SET_DENSITY | ARGAND_SKY_SET_RADIUS | ARGAND_SKY_SET_EXPOSURE | ARGAND_SKY_SET_TRAIL | ARGAND_SKY_SET_TEXT_LIGHTNESS |
                  ARGAND_SKY_SET_TEXT_CHROMA;
        so.density = o->sky_density;
        so.radius = o->sky_radius;
        so.exposure = o->sky_exposure;
        so.trail_ms = o->trail_ms;
        so.text_lightness = o->text_lightness;
        so.text_chroma = o->text_chroma;
        view->previous = o->previous;
        view->has_previous = o->trail_ms > 0;
    }
    if (argand_sky_info((size_t)o->style, &info) || argand_sky_create(NULL, info.name, &so, &sky->sky) ||
        argand_sky_layers(sky->sky, sky->layers, &sky->count)) {
        camera_sky_free(sky);
        return 0;
    }
    *out = sky;
    return 1;
}

const ArgandBackdropLayer *camera_sky_layers(const Sky *sky, size_t *count)
{
    *count = sky->count;
    return sky->layers;
}

int camera_sky_render(Sky *sky, const ArgandBackdropView *view, ArgandFrame *frame)
{
    return argand_backdrop_render(sky->layers, sky->count, view, frame) == ARGAND_RESULT_OK;
}

void camera_sky_free(Sky *sky)
{
    if (!sky) return;
    argand_sky_destroy(sky->sky);
    argand_window_background_destroy(sky->background);
    free(sky);
}

int camera_sky_app_style(const char *name)
{
    size_t index;
    return argand_window_background_find(name, &index) ? -1 : (int)index;
}

int camera_sky_style(const char *name)
{
    size_t index;
    return argand_sky_find(name, &index) ? -1 : (int)index;
}
