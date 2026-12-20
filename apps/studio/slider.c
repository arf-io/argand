/* Sliders: the track of a number, the same one wherever a number is entered.
 *
 * A number with limits a track can show slides over them: each cell of the
 * track is a place between the lowest and the highest. A number with none, or
 * with limits too far apart for a cell to mean anything, slides from the value
 * it has: the middle of the track is that value, and each cell away from it
 * adds or takes a step that suits the value's size. */
#include "studio.h"

#include <math.h>

/* The largest of 1, 2 and 5 times a power of ten that is no more than value. */
static double round_step(double value)
{
    if (!(value > 0.0)) return 0.1;
    const double power = pow(10.0, floor(log10(value) + 1e-9));
    const double lead = value / power * (1.0 + 1e-9);
    return (lead >= 5.0 ? 5.0 : lead >= 2.0 ? 2.0 : 1.0) * power;
}

Slide slide_of(bool whole, bool limited, double low, double high, double value)
{
    Slide s = {.whole = whole, .limited = limited && high > low, .low = low, .high = high};
    s.ranged = s.limited && high - low <= 1000.0;
    const double size = fabs(value);
    if (s.ranged) s.key = whole ? 1.0 : round_step((high - low) / 50.0);
    else if (whole) s.key = size < 10000.0 ? 1.0 : pow(10.0, floor(log10(size) + 1e-9) - 1.0);
    else s.key = size < 100.0 ? 0.1 : pow(10.0, floor(log10(size) + 1e-9) - 2.0);
    s.cell = whole ? round_step(size / 50.0) : size > 0.0 ? round_step(size / 20.0) : 0.1;
    if (whole && s.cell < 1.0) s.cell = 1.0;
    if (!whole && s.cell < 0.01) s.cell = 0.01;
    return s;
}

double slide_key(const Slide *s, uint32_t modifiers)
{
    if (modifiers & ARGAND_MOD_SHIFT) return s->key * 10.0;
    if (modifiers & ARGAND_MOD_ALT) return s->whole && s->key < 10.0 ? 1.0 : s->key / 10.0;
    return s->key;
}

int slide_knob(const Slide *s, double value, int width)
{
    if (width < 2) return 0;
    if (!s->ranged) return (width - 1) / 2;
    return (int)(argand_kit_clamp((value - s->low) / (s->high - s->low), 0.0, 1.0) * (width - 1) + 0.5);
}

double slide_value(const Slide *s, double from, int cell, int width)
{
    if (width < 2) return from;
    cell = cell < 0 ? 0 : cell > width - 1 ? width - 1 : cell;
    double value;
    if (s->ranged) {
        /* The ends are the limits themselves; between them, a round number in the cell. */
        if (cell == 0) return s->low;
        if (cell == width - 1) return s->high;
        const double part = (s->high - s->low) / (width - 1), step = s->whole ? 1.0 : round_step(part / 2.0);
        value = floor((s->low + cell * part) / step + 0.5) * step;
    } else value = from + (cell - (width - 1) / 2) * s->cell;
    if (s->whole) value = floor(value + 0.5);
    return s->limited ? argand_kit_clamp(value, s->low, s->high) : value;
}

void slide_paint(const ArgandKitInk *ink, int x, int y, int width, const Slide *s, int knob, bool set, bool focus)
{
    const ArgandKitStory *story = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0}, rest = focus ? story->faint : story->line, done = set ? story->c : story->dim;
    for (int i = 0; i < width; ++i) {
        if (s->ranged) {
            const bool before = knob >= 0 && i < knob;
            argand_kit_glyph(ink, x + i, y, before ? "\xe2\x94\x81" : "\xe2\x94\x80", before ? done : rest, none);
        } else {
            /* Open at both ends: it goes on from the value either way. */
            const bool end = i == 0 || i == width - 1;
            argand_kit_glyph(ink, x + i, y, i == 0 ? "\xe2\x80\xb9" : end ? "\xe2\x80\xba" : "\xe2\x94\x84", end ? story->dim : rest, none);
        }
    }
    if (knob >= 0 && knob < width) argand_kit_glyph(ink, x + knob, y, "\xe2\x97\x8f", focus ? story->bright : set ? story->c : story->dim, none);
}
