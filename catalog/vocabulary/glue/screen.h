#ifndef CATALOG_GLUE_SCREEN_H
#define CATALOG_GLUE_SCREEN_H

/* What the screen-plane glue files (text, assets, stage, prompt) share: the
 * catalog material state and its paint, and small validation helpers. All of it
 * is compiled in the core family. */
#include "vocabulary.h"

#include <argand/color.h>

#include <stdint.h>

/* A catalog channel track. */
typedef struct CatalogTrack {
    double initial, rate, min, max, step;
    double period_us;
    int boundary, easing;
    uint32_t seed;
} CatalogTrack;

/* A catalog material slot, folded over every command. */
typedef struct CatalogMaterial {
    int used, space, scope, blend, gradient_count, color_count;
    CatalogTrack channel[4], alpha, index;
    double hue_step, spacing;
    double stops[16][3];
    uint32_t colors[64];
} CatalogMaterial;

/* The slot of material id as the scene holds it: the folded record, the
 * reset defaults of ids 0 to 3, or an unused slot. */
void screen_material_of(ArgandSceneContext *c, int id, CatalogMaterial *out);
/* The color of the slot (an unused one paints as slot 0) at an
 * absolute time and sample index, and its alpha. */
ArgandResult screen_material_paint(ArgandSceneContext *c, int id, int64_t now_us, double index, uint32_t *rgb, double *alpha);
/* The color of a slot that is the same at every time and index (static
 * tracks, uniform scope, no gradient, normal blend); fails naming at otherwise. */
ArgandResult screen_material_static(ArgandSceneContext *c, int id, const char *at, uint32_t *rgb, double *alpha);
ArgandResult screen_material_paint_slot(const CatalogMaterial *m, int64_t now_us, double index, uint32_t *rgb, double *alpha);
/* The value of a track at a time and index. */
double screen_track(const CatalogTrack *t, int64_t now_us, double index);
/* The slot as JSON (callback params) and back. */
void screen_material_put(CatalogText *t, const CatalogMaterial *m);
int screen_material_read(const ArgandJson *j, uint32_t at, CatalogMaterial *out);
/* Re-emit every text run that paints with material id (glue/text.c). */
ArgandResult screen_text_material_changed(ArgandSceneContext *c, int id);

/* The prompt view again for the current screen, without the shell (glue/prompt.c). */
ArgandResult screen_prompt_follow(ArgandSceneContext *c);

ArgandResult screen_integer_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high);
ArgandResult screen_number_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high);
/* Fails unless a present string field is one of the space-separated choices. */
ArgandResult screen_choice_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, const char *choices, int *index);
/* A catalog duration in milliseconds: 0 to max_us / 1000, a whole number of microseconds. */
ArgandResult screen_duration_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double max_us);

#endif
