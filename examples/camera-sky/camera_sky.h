#ifndef CAMERA_SKY_H
#define CAMERA_SKY_H

#include <argand/backdrop.h>
#include <stdio.h>

typedef enum SkyKind { SKY_ENVIRONMENT, SKY_SOURCE, SKY_APPLICATION } SkyKind;

typedef struct SkyOptions {
    SkyKind kind;
    ArgandCellSize size, viewport;
    ArgandTimeUs time_us;
    uint32_t seed, background;
    int style;
    ArgandSamplingMode sampling;
    unsigned stars;
    double star_far;
    ArgandCameraPose camera, previous;
    double fov, near_depth, far_depth;
    unsigned sky_density;
    double sky_radius, sky_exposure, trail_ms, text_lightness, text_chroma;
    int app_style, app_sampling;
    bool observatory;
} SkyOptions;

typedef struct Sky Sky;

int camera_sky_poses(FILE *in, FILE *out);
int camera_sky_scene(const SkyOptions *options, ArgandBackdropView *view, Sky **out);
int camera_sky_render(Sky *sky, const ArgandBackdropView *view, ArgandFrame *frame);
/* The scene's backdrop layers, for a host that mounts them (argand_backdrop_mount). */
const ArgandBackdropLayer *camera_sky_layers(const Sky *sky, size_t *count);
void camera_sky_free(Sky *sky);
int camera_sky_style(const char *name);
int camera_sky_app_style(const char *name);

#endif
