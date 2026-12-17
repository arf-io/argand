/* The study's environment: a sky field of <argand/sky.h> (solid, or the
 * scene's style) under the study starfield, drawn by the SDK backdrop into
 * the scene's layer raster so that stars and simulated weather share each
 * sample's fragment list. The stars keep the SDK's formulas and project
 * through the scene's own camera, which may be orthographic. */
#include "scene.h"

#include <argand/sky.h>

typedef struct Stars { ArgandSky *sky; const Scene *scene; } Stars;

static ArgandResult star_cell(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t k, ArgandStar *out)
{
    return argand_sky_study_star(((const Stars *)user)->sky, view, x, y, z, k, out);
}

static ArgandResult star_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth,
                              ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    return argand_sky_study_look(((const Stars *)user)->sky, view, star, distance, depth, out, marks, capacity);
}

/* The scene projection, truncated to whole samples. */
static ArgandResult star_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                                 bool *visible, double *x, double *y, double *depth)
{
    (void)view; (void)camera;
    const Stars *s = user;
    double p[3];
    *visible = false;
    const double point[3] = {world.x, world.y, world.z};
    if (!scene_project(s->scene, point, p) || !(fabs(p[0]) < 1e9 && fabs(p[1]) < 1e9))
        return ARGAND_RESULT_OK;
    *x = (double)(int)p[0];
    *y = (double)(int)p[1];
    *depth = p[2];
    *visible = true;
    return ARGAND_RESULT_OK;
}

ArgandResult environment_draw(const Scene *scene, ArgandLayerRaster *raster)
{
    static const char *const styles[] = {"solid", "linear", "plasma", "wave", "caustic", "contours"};
    if (scene->env_style < 0 || scene->env_style > 5) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSkyOptions o = {
        .set = ARGAND_SKY_SET_BACKGROUND | ARGAND_SKY_SET_SEED | ARGAND_SKY_SET_STAR_COUNT | ARGAND_SKY_SET_STAR_FAR,
        .background = rgb(scene->background), .stars = scene->stars ? ARGAND_SKY_STUDY_STARS : ARGAND_SKY_NO_STARS,
        .seed = scene->scene_seed, .star_count = scene->stars, .star_far = scene->star_far > 0 ? scene->star_far : 150};
    Stars stars = {NULL, scene};
    ArgandBackdropLayer layers[ARGAND_SKY_LAYERS];
    size_t count = 0;
    ArgandResult r = argand_sky_create(NULL, styles[scene->env_style], &o, &stars.sky);
    if (r == ARGAND_RESULT_OK) r = argand_sky_layers(stars.sky, layers, &count);
    if (r == ARGAND_RESULT_OK && count > 1) {
        layers[1].stars.star = star_cell;
        layers[1].stars.look = star_look;
        layers[1].stars.project = star_project;
        layers[1].stars.user = &stars;
    }
    const Camera *c = &scene->camera;
    const ArgandBackdropView view = {
        .size = scene->size, .time = scene->now, .background = rgb(scene->background),
        .camera = {.position = {c->position[0], c->position[1], c->position[2]}, .yaw = c->yaw, .pitch = c->pitch, .roll = c->roll},
        .fov_degrees = c->fov, .near_depth = c->near, .far_depth = c->far, .target = raster};
    if (r == ARGAND_RESULT_OK) r = argand_backdrop_render(layers, count, &view, NULL);
    argand_sky_destroy(stars.sky);
    return r;
}
