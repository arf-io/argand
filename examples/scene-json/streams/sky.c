/* The camera-sky example's skies, compiled from its own sky.c, which
 * composes them from the SDK (<argand/sky.h>): the sky field and the
 * starfield of a backdrop layer, and the example's table trigonometry for
 * flights. A document can name the same skies directly with a layer's
 * `sky` field instead.
 *
 * "camera-sky-field" and "camera-sky-stars" provide a backdrop layer's
 * callbacks and context. Params are the example's sky options: sky
 * (environment, stars or source), style (an environment style name),
 * background, seed, stars, starFar, fov, viewport [columns, rows], near,
 * far, and layer (the index of the layer in the example's scene). The
 * layer's grid, sampling, lattice and tag are the document's data. */
#include "streams.h"

#include "../../camera-sky/sky.c"
#include "../../camera-sky/source/look_math.h"

static bool option(const ArgandJson *params, uint32_t at, const char *name, double *out) { return param_number(params, at, name, out); }

static ArgandResult make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    SkyOptions o = {0};
    char text[32];
    o.kind = SKY_ENVIRONMENT;
    o.seed = 2030;
    o.background = 0x111018;
    o.sampling = ARGAND_SAMPLE_HYBRID;
    o.star_far = 150;
    o.fov = 65;
    double v;
    param_text(params, at, "sky", text, sizeof text);
    if (!strcmp(text, "stars")) { o.style = 0; o.stars = 150; }
    else if (!strcmp(text, "source")) o.kind = SKY_SOURCE;
    if (param_text(params, at, "style", text, sizeof text)[0] && (o.style = camera_sky_style(text)) < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (option(params, at, "background", &v)) o.background = (uint32_t)v;
    if (option(params, at, "seed", &v)) o.seed = (uint32_t)v;
    if (option(params, at, "stars", &v)) o.stars = (unsigned)v;
    if (option(params, at, "starFar", &v)) o.star_far = v;
    if (option(params, at, "fov", &v)) o.fov = v;
    const uint32_t viewport = argand_json_field(params, at, "viewport");
    if (viewport != ARGAND_JSON_NONE && argand_json_token(params, viewport)->count == 2)
        o.viewport = (ArgandCellSize){(uint32_t)argand_json_token(params, viewport + 1)->number, (uint32_t)argand_json_token(params, viewport + 2)->number};
    ArgandBackdropView view;
    Sky *sky;
    if (!camera_sky_scene(&o, &view, &sky)) return ARGAND_RESULT_INVALID_ARGUMENT;
    double layer = 0;
    option(params, at, "layer", &layer);
    if (layer < 0 || (size_t)layer >= sky->count) { camera_sky_free(sky); return ARGAND_RESULT_OUT_OF_RANGE; }
    sky->count = (size_t)layer;   /* The provider's layer; the scene is otherwise the example's. */
    *instance = sky;
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_field(void *instance, void *record)
{
    const Sky *sky = instance;
    const ArgandBackdropField *f = &sky->layers[sky->count].field;
    ArgandBackdropField *out = record;
    out->scalar = f->scalar;
    out->color = f->color;
    out->threshold = f->threshold;
    out->contrast = f->contrast;
    out->user = f->user;
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_stars(void *instance, void *record)
{
    const Sky *sky = instance;
    const ArgandStarfield *s = &sky->layers[sky->count].stars;
    ArgandStarfield *out = record;
    out->star = s->star;
    out->look = s->look;
    out->project = s->project;
    out->visible = s->visible;
    out->user = s->user;
    return ARGAND_RESULT_OK;
}

static ArgandResult table_math(void *instance, void *record)
{
    (void)instance;
    *(ArgandMath *)record = look_table_math;
    return ARGAND_RESULT_OK;
}

static void release(void *user, void *instance) { (void)user; camera_sky_free(instance); }

ArgandResult register_sky_stream(ArgandScene *scene)
{
    const ArgandSceneCallback callbacks[] = {
        {.name = "camera-sky-field", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_field,
         .signature = "backdrop-field", .make = make, .release = release,
         .help = "The camera-sky environment field of a layer: params {sky, style, background, seed, stars, starFar, fov, viewport, layer}."},
        {.name = "camera-sky-stars", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_stars,
         .signature = "backdrop-stars", .make = make, .release = release,
         .help = "The camera-sky starfield of a layer: the same params."},
        {.name = "camera-sky-table-math", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))table_math,
         .signature = "camera-math", .help = "The example's table trigonometry for flights and rigs."},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < sizeof callbacks / sizeof *callbacks; i++) r = argand_scene_register_callback(scene, &callbacks[i]);
    return r;
}
