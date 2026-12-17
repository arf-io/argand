/* Electrical studies: five scenes of SDK electrical arcs
 * (argand_weather_arc_draw), drawn as layer raster lines among the stars. */
#include "scene.h"

#include <stdio.h>

typedef struct ArcScene { const char *name; uint32_t count; ArgandWeatherArc arcs[3]; } ArcScene;

#define P(x, y, z, parent) {{x, y, z}, parent}
#define MATERIAL {0x71, 0xc2, 0xbc, 255}   /* Each arc in material 2. */
#define POINTS (const ArgandWeatherArcPoint[])
static const ArcScene scenes[] = {
    {"electrical/fork", 1, {{1, 5, POINTS{P(0,14,0,-1), P(4,10,2,0), P(8,7,0,1), P(3,6,5,1), P(11,3,1,2)},
                             20, .4, .8, .15, 0, 300000, 400000, 0, 0, 0, MATERIAL}}},
    {"electrical/ladder", 1, {{3, 6, POINTS{P(-12,4,0,-1), P(-8,6,2,0), P(-4,5,-1,1), P(0,8,1,2), P(4,6,-2,3), P(8,9,0,4)},
                               40, .15, .9, .3, 200000, 100000, 150000, 1500000, 0, 0, MATERIAL}}},
    {"electrical/pair", 2, {{1, 3, POINTS{P(-6,12,0,-1), P(-2,4,3,0), P(-9,5,-2,0)}, 25, .8, .7, .5, 0, 600000, 300000, 0, 0, 0, MATERIAL},
                            {2, 4, POINTS{P(6,2,0,-1), P(7,9,1,0), P(3,13,-1,1), P(10,12,2,1)}, 12, .25, .85, .1,
                             500000, 250000, 250000, 0, 0, 0, MATERIAL}}},
    {"electrical/straight", 1, {{4, 4, POINTS{P(-10,10,0,-1), P(0,12,0,0), P(10,10,0,1), P(0,3,0,1)},
                                 15, 0, .9, .4, 0, 400000, 300000, 0, 0, 99, MATERIAL}}},
    {"electrical/seeded", 1, {{5, 5, POINTS{P(0,15,-2,-1), P(-5,9,0,0), P(5,9,0,0), P(-8,3,2,1), P(8,3,2,2)},
                               18, .6, .8, .2, 0, 500000, 300000, 0, 0, 4242, MATERIAL}}},
};
#undef P
#undef MATERIAL
#undef POINTS

/* An arc without a seed takes the scene seed's hash with its id. */
ArgandResult electrical_samples(const Scene *scene, int profile)
{
    const ArcScene *s = &scenes[profile];
    const ArgandWeatherView view = scene_view(scene);
    for (uint32_t k = 0; k < s->count; ++k) {
        ArgandWeatherArc a = s->arcs[k];
        if (!a.seed) a.seed = argand_hash32(scene->scene_seed^a.id);
        const ArgandResult r = argand_weather_arc_draw(&view,&a,scene->raster);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

/* The scene's arcs as catalog vocabulary commands. */
void electrical_commands(int profile, FILE *out)
{
    const ArcScene *s = &scenes[profile];
    for (uint32_t k = 0; k < s->count; ++k) {
        const ArgandWeatherArc *a = &s->arcs[k];
        fprintf(out,"{\"op\":\"electrical-arc\",\"id\":%u,",a->id);
        if (a->seed) fprintf(out,"\"seed\":%u,",a->seed);
        fprintf(out,"\"speed\":%.17g,\"jitter\":%.17g,\"alpha\":%.17g,"
                "\"flicker\":%.17g,\"delayMs\":%.17g,\"holdMs\":%.17g,\"fadeMs\":%.17g,\"repeatMs\":%.17g,\"points\":[",
                a->speed,a->jitter,a->alpha,a->flicker,a->delay_us/1000.0,a->hold_us/1000.0,a->fade_us/1000.0,
                a->period_us/1000.0);
        for (uint32_t i = 0; i < a->count; ++i)
            fprintf(out,"%s{\"position\":[%.17g,%.17g,%.17g],\"parent\":%d}",i ? "," : "",a->points[i].position.x,
                    a->points[i].position.y,a->points[i].position.z,(int)a->points[i].parent);
        fputs("]}\n",out);
    }
}
