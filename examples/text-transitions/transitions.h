#ifndef TEXT_TRANSITIONS_H
#define TEXT_TRANSITIONS_H

/* A run of one of the SDK's named text transitions (<argand/text_transition.h>),
 * set up from the example's command keys. Shared by the text-transitions
 * example, the scene-json runner and the catalog vocabulary, which take the
 * same keys. */
#include <argand/text_transition.h>

#include <stdint.h>

#define MAX_TEXT 2048            /* The longest text of one run, in code points. */

typedef struct Run {
    char name[64];               /* The SDK name, without a "text/" prefix. */
    uint32_t seed;
    char text[MAX_TEXT * 4 + 1];
    char alphabet[256 * 4 + 1];
    int material;                /* Index into tt_palette: the run's ink. */
    ArgandTextTransitionOptions options;
    ArgandTextTransition *transition; /* Made by tt_start. */
} Run;

/* The example's four materials, by the run's material index (anything
 * else is the first). */
extern const uint32_t tt_palette[4];

int tt_decode(const char *s, size_t n, uint32_t *out, int capacity);
/* The SDK index of a name, with or without "text/"; -1 when unknown. */
int tt_find(const char *name);
/* A run of a named transition with a seed: x 8, y 12, width 100, material 2.
 * False for an unknown name. */
int tt_defaults(Run *q, const char *name, uint32_t seed);
/* One command key (text x y width durationMs staggerMs jitterMs delayMs
 * batchSize distance scatter variation wind overshoot cycles scrambleHz
 * hueSpread material seed alphabet easing phase reverseOrder randomOrder
 * trailLength local phaseModel screenWidth screenHeight startUs); false
 * for an unknown key or value. */
int tt_set_param(Run *q, const char *key, const char *value);
/* Make the run's transition from its keys, its material ink and its text. */
ArgandResult tt_start(Run *q);
void tt_stop(Run *q);

#endif
