/* The example's command keys over the SDK's text transition options. */
#include "transitions.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* OKLCH (.76, .08, hue 290 / 55 / 190 / 290). */
const uint32_t tt_palette[4] = {0xb0a9e1, 0xd9a480, 0x71c2bc, 0xb0a9e1};

int tt_decode(const char *s, size_t n, uint32_t *out, int capacity)
{
    const unsigned char *b = (const unsigned char *)s;
    int count = 0;
    for (size_t i = 0; i < n && count < capacity;) {
        uint32_t c = b[i];
        int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        c &= extra == 3 ? 7 : extra == 2 ? 15 : extra == 1 ? 31 : 127;
        for (int k = 1; k <= extra && i + k < n; ++k) c = (c << 6) | (b[i + k] & 63);
        out[count++] = c;
        i += 1 + extra;
    }
    return count;
}

int tt_find(const char *name)
{
    size_t index;
    if (!strncmp(name, "text/", 5)) name += 5;
    return argand_text_transition_find(name, &index) == ARGAND_RESULT_OK ? (int)index : -1;
}

int tt_defaults(Run *q, const char *name, uint32_t seed)
{
    const int index = tt_find(name);
    ArgandTextTransitionInfo info;
    memset(q, 0, sizeof(*q));
    if (index < 0 || argand_text_transition_info((size_t)index, &info) != ARGAND_RESULT_OK) return 0;
    snprintf(q->name, sizeof(q->name), "%s", info.name);
    q->seed = seed;
    q->material = 2;
    q->options.position = (ArgandCellPoint){8, 12};
    q->options.width = 100;
    return 1;
}

static int truth(const char *value, double v) { return !strcmp(value, "true") || v != 0; }

int tt_set_param(Run *q, const char *key, const char *value)
{
    ArgandTextTransitionOptions *o = &q->options;
    const double v = atof(value);
    if (!strcmp(key, "text")) {
        snprintf(q->text, sizeof(q->text), "%s", value);
        for (char *s = q->text; (s = strstr(s, "\\n"));) { s[0] = '\n'; memmove(s + 1, s + 2, strlen(s + 2) + 1); }
    } else if (!strcmp(key, "x")) o->position.x = (int)v;
    else if (!strcmp(key, "y")) o->position.y = (int)v;
    else if (!strcmp(key, "width")) o->width = (uint32_t)(int)v;
    else if (!strcmp(key, "durationMs")) { o->duration_us = (uint64_t)(v * 1000); o->set |= ARGAND_TEXT_TRANSITION_SET_DURATION; }
    else if (!strcmp(key, "staggerMs")) { o->stagger_us = (uint64_t)(v * 1000); o->set |= ARGAND_TEXT_TRANSITION_SET_STAGGER; }
    else if (!strcmp(key, "jitterMs")) { o->jitter_us = (uint64_t)(v * 1000); o->set |= ARGAND_TEXT_TRANSITION_SET_JITTER; }
    else if (!strcmp(key, "delayMs")) o->delay_us = (uint64_t)(v * 1000);
    else if (!strcmp(key, "batchSize")) o->batch = (uint32_t)(int)v;
    else if (!strcmp(key, "distance")) { o->distance = v; o->set |= ARGAND_TEXT_TRANSITION_SET_DISTANCE; }
    else if (!strcmp(key, "scatter")) { o->scatter = v; o->set |= ARGAND_TEXT_TRANSITION_SET_SCATTER; }
    else if (!strcmp(key, "variation")) { o->variation = v; o->set |= ARGAND_TEXT_TRANSITION_SET_VARIATION; }
    else if (!strcmp(key, "wind")) { o->wind = v; o->set |= ARGAND_TEXT_TRANSITION_SET_WIND; }
    else if (!strcmp(key, "overshoot")) { o->overshoot = v; o->set |= ARGAND_TEXT_TRANSITION_SET_OVERSHOOT; }
    else if (!strcmp(key, "cycles")) { o->cycles = v; o->set |= ARGAND_TEXT_TRANSITION_SET_CYCLES; }
    else if (!strcmp(key, "scrambleHz")) { o->scramble_hz = v; o->set |= ARGAND_TEXT_TRANSITION_SET_SCRAMBLE; }
    else if (!strcmp(key, "hueSpread")) { o->hue_spread = v; o->set |= ARGAND_TEXT_TRANSITION_SET_HUE_SPREAD; }
    else if (!strcmp(key, "trailLength")) { o->trail_length = (uint32_t)(int)v; o->set |= ARGAND_TEXT_TRANSITION_SET_TRAILS; }
    else if (!strcmp(key, "material")) q->material = (int)v;
    else if (!strcmp(key, "seed")) q->seed = (uint32_t)strtoul(value, NULL, 10);
    else if (!strcmp(key, "reverseOrder")) o->reverse_order = truth(value, v);
    else if (!strcmp(key, "randomOrder")) o->random_order = truth(value, v);
    else if (!strcmp(key, "phase")) o->hide = !strcmp(value, "hide");
    else if (!strcmp(key, "local")) o->local = truth(value, v);
    else if (!strcmp(key, "phaseModel")) {
        static const char *const models[] = {"canonical", "source", "reverse-show", "source-paint"};
        int k = 0;
        while (k < 4 && strcmp(value, models[k])) ++k;
        if (k == 4) return 0;
        o->model = (ArgandTextTransitionModel)k;
    } else if (!strcmp(key, "screenWidth")) o->screen.columns = (uint32_t)(int)v;
    else if (!strcmp(key, "screenHeight")) o->screen.rows = (uint32_t)(int)v;
    else if (!strcmp(key, "startUs")) o->start_us = (ArgandTimeUs)(int64_t)v;
    else if (!strcmp(key, "alphabet")) snprintf(q->alphabet, sizeof(q->alphabet), "%s", value);
    else if (!strcmp(key, "easing")) {
        static const char *const names[] = {"linear", "ease-in", "ease-out", "smooth", "smoother", "sine",
                                            "step", "cubic", "back", "bounce"};
        static const ArgandTextTransitionEasing easings[] = {
            ARGAND_TEXT_TRANSITION_EASE_LINEAR, ARGAND_TEXT_TRANSITION_EASE_IN, ARGAND_TEXT_TRANSITION_EASE_OUT,
            ARGAND_TEXT_TRANSITION_EASE_SMOOTH, ARGAND_TEXT_TRANSITION_EASE_SMOOTHER, ARGAND_TEXT_TRANSITION_EASE_SINE,
            ARGAND_TEXT_TRANSITION_EASE_STEP, ARGAND_TEXT_TRANSITION_EASE_CUBIC, ARGAND_TEXT_TRANSITION_EASE_BACK,
            ARGAND_TEXT_TRANSITION_EASE_BOUNCE};
        int k = 0;
        while (k < 10 && strcmp(value, names[k])) ++k;
        if (k == 10) return 0;
        o->easing = easings[k];
    } else return 0;
    return 1;
}

ArgandResult tt_start(Run *q)
{
    const uint32_t ink = tt_palette[q->material >= 0 && q->material < 4 ? q->material : 0];
    q->options.ink = (ArgandRgba){(uint8_t)(ink >> 16), (uint8_t)(ink >> 8), (uint8_t)ink, 255};
    q->options.alphabet = (ArgandByteView){q->alphabet, strlen(q->alphabet)};
    tt_stop(q);
    return argand_text_transition_create(NULL, q->name, q->seed, (ArgandByteView){q->text, strlen(q->text)}, &q->options, &q->transition);
}

void tt_stop(Run *q)
{
    argand_text_transition_destroy(q->transition);
    q->transition = NULL;
}
