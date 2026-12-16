/* The catalog vocabulary's ops whose art is the sky family's: the
 * source sky (camera-sky's SKY_SOURCE: the environment style and the
 * trailing glyph starfield) under the catalog camera at the frame time and its
 * trail exposure earlier.
 *
 * "catalog-sky" provides a layer view's paint. Params: the world's
 * (camera {position, yaw, pitch, roll, fov, near, far, flight}, background,
 * style, viewportRows), sampling, and sky {seed, density, radius,
 * exposure, trailMs, textLightness, textChroma}. */
#include "vocabulary.h"
#include "streams.h"
#include "camera_sky.h"

#include <argand/layer_view.h>

#include <stdlib.h>

typedef struct CatalogSky { SkyOptions options; ArgandJson *params; uint32_t camera; } CatalogSky;

static double sky_number(const ArgandJson *j, uint32_t at, const char *name, double fallback)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static ArgandResult make_sky(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    CatalogSky *k = calloc(1, sizeof *k);
    if (!k) return ARGAND_RESULT_ALLOCATION_FAILED;
    static const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 16, .depth = 0};
    if (argand_json_parse(NULL, argand_json_span(params, at), &limits, &k->params, NULL)) { free(k); return ARGAND_RESULT_ALLOCATION_FAILED; }
    const ArgandJson *j = k->params;
    k->camera = argand_json_field(j, 0, "camera");
    const uint32_t sky = argand_json_field(j, 0, "sky");
    SkyOptions *o = &k->options;
    o->kind = SKY_SOURCE;
    o->background = (uint32_t)sky_number(j, 0, "background", 0x111018);
    o->style = (int)sky_number(j, 0, "style", 0);
    o->sampling = ARGAND_SAMPLE_HYBRID;
    const uint32_t sampling = argand_json_field(j, 0, "sampling");
    char mode[16] = "";
    if (sampling != ARGAND_JSON_NONE) argand_json_string(j, sampling, mode, sizeof mode, NULL);
    if (mode[0]) argand_sampling_mode_parse(mode, &o->sampling);
    o->fov = sky_number(j, k->camera, "fov", 65);
    o->near_depth = sky_number(j, k->camera, "near", .15);
    o->far_depth = sky_number(j, k->camera, "far", 500);
    o->seed = (uint32_t)sky_number(j, sky, "seed", 2030);
    o->sky_density = (unsigned)sky_number(j, sky, "density", 9);
    o->sky_radius = sky_number(j, sky, "radius", 280);
    o->sky_exposure = sky_number(j, sky, "exposure", 6500);
    o->trail_ms = sky_number(j, sky, "trailMs", 65);
    o->text_lightness = sky_number(j, sky, "textLightness", .83);
    o->text_chroma = sky_number(j, sky, "textChroma", .1);
    *instance = k;
    return ARGAND_RESULT_OK;
}

static uint32_t scalar_of(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

/* The sky rendered whole, then written over every cell. */
static ArgandResult paint_sky(void *user, ArgandCellLayer *cells, const ArgandLayerViewFrame *frame)
{
    CatalogSky *k = user;
    SkyOptions o = k->options;
    o.size = frame->cells;
    const int32_t rows = (int32_t)sky_number(k->params, 0, "viewportRows", (double)frame->cells.rows - 4);
    o.viewport = (ArgandCellSize){frame->cells.columns, rows > 0 ? (uint32_t)rows : 1};
    o.time_us = frame->now;
    const ArgandTimeUs exposure = (ArgandTimeUs)(o.trail_ms * 1000 + .5);
    if (!catalog_camera_pose(k->params, k->camera, frame->now, &o.camera) ||
        !catalog_camera_pose(k->params, k->camera, frame->now > exposure ? frame->now - exposure : 0, &o.previous))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandBackdropView view;
    Sky *sky = NULL;
    ArgandFrame *out = NULL;
    if (!camera_sky_scene(&o, &view, &sky)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = argand_frame_create(NULL, o.size, &out);
    if (!r) r = camera_sky_render(sky, &view, out) ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
    for (int32_t y = 0; !r && y < (int32_t)o.size.rows; y++)
        for (int32_t x = 0; !r && x < (int32_t)o.size.columns; x++) {
            ArgandCellView cell;
            r = argand_frame_cell(out, (ArgandCellPoint){x, y}, &cell);
            if (!r) r = argand_cell_layer_set(cells, (ArgandCellPoint){x, y}, (ArgandLayerCell){.scalar = scalar_of(cell.glyph),
                                              .foreground = cell.style.foreground, .background = cell.style.background});
        }
    argand_frame_destroy(out);
    camera_sky_free(sky);
    return r;
}

static ArgandResult fill_sky(void *instance, void *record)
{
    *(ArgandLayerViewPaint *)record = (ArgandLayerViewPaint){.paint = paint_sky, .user = instance};
    return ARGAND_RESULT_OK;
}

static void release_sky(void *user, void *instance)
{
    (void)user;
    CatalogSky *k = instance;
    if (k) argand_json_destroy(k->params);
    free(k);
}

ArgandResult catalog_register_sky(ArgandScene *scene)
{
    const ArgandSceneCallback sky = {
        .name = "catalog-sky", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_sky,
        .signature = "layer-paint", .make = make_sky, .release = release_sky,
        .help = "The source sky over the whole screen under the catalog camera and flight (camera-sky)."};
    return argand_scene_register_callback(scene, &sky);
}
