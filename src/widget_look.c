/* Widget looks: the travelling rule hue, the per-segment digit hue, the
 * brightening bar ink and the breathing pulse fill. */
#include <argand/widget_look.h>
#include <argand/numeric.h>
#include <argand/paint_mix.h>

#include <math.h>
#include <string.h>

static const char *const names[] = {"rule-hue", "segment-hue", "bar-ink", "pulse-fill"};
static const char *const descriptions[] = {
    "An OKLCH hue travelling along a rule and with time (a paint hook).",
    "An OKLCH hue for each digit segment, turning with time (a digits ink).",
    "Bars brightening with their level as drawn (a plot ink).",
    "A fill breathing over a widget in its ink or a pattern material (a paint hook).",
};

size_t argand_widget_look_count(void) { return sizeof names / sizeof *names; }

ArgandResult argand_widget_look_info(size_t index, ArgandNameInfo *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_widget_look_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (ArgandNameInfo){names[index], descriptions[index]};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_widget_look_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < argand_widget_look_count(); ++i)
        if (!strcmp(name, names[i])) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static const ArgandMath table = {.source = ARGAND_MATH_TABLE};
static const ArgandRgbaConversion widget_conversion = {.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR,
                                                       .chroma_steps = 16, .math = &table};
static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

ArgandRuleHue argand_rule_hue_stock(void)
{
    return (ArgandRuleHue){.lightness = .70, .chroma = .065, .column_step = 7, .step_us = 20000, .conversion = widget_conversion};
}

ArgandSegmentHue argand_segment_hue_stock(void)
{
    return (ArgandSegmentHue){.lightness = .78, .chroma = .11, .segment_step = 47, .slot_step = 90, .step_us = 20000,
                              .conversion = widget_conversion};
}

ArgandBarInk argand_bar_ink_stock(void) { return (ArgandBarInk){.ink = rgb(0x71c2bc), .toward = rgb(0xe3e1cb), .share = .3}; }

ArgandPulseFill argand_pulse_fill_stock(void)
{
    return (ArgandPulseFill){.color = rgb(0x71c2bc), .base = .2, .amplitude = .15, .scale = 1, .period_us = 1000000, .pattern = NULL,
                             .origin = {0, 0}};
}

static bool unit(double v) { return v >= 0 && v <= 1; }
static bool step(int32_t v) { return v >= -3600 && v <= 3600; }
static bool period(ArgandTimeUs v) { return v >= 1 && v <= 3600000000u; }

static ArgandResult oklch(double lightness, double chroma, double hue, ArgandRgbaConversion conversion, ArgandRgba *out)
{
    return argand_color_to_rgba_with((ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {lightness, chroma, hue}, .alpha = 1}, conversion, out);
}

ArgandResult argand_rule_hue_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    (void)keep;
    const ArgandRuleHue *h = user;
    if (!h || !cell || !unit(h->lightness) || !(h->chroma >= 0 && h->chroma <= .4) || !step(h->column_step) || !period(h->step_us))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const double hue = (double)(((int64_t)cell->lead.x * h->column_step + (int64_t)(cell->now / h->step_us)) % 360);
    return oklch(h->lightness, h->chroma, hue, h->conversion, &cell->style.foreground);
}

ArgandResult argand_segment_hue_color(void *user, ArgandDigitsSegment segment, ArgandRgba *color)
{
    const ArgandSegmentHue *h = user;
    if (!h || !color || !unit(h->lightness) || !(h->chroma >= 0 && h->chroma <= .4) || !step(h->segment_step) ||
        !step(h->slot_step) || !period(h->step_us))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    int64_t hue = ((int64_t)segment.segment * h->segment_step + (int64_t)segment.slot * h->slot_step +
                   (int64_t)(segment.now / h->step_us)) % 360;
    if (hue < 0) hue += 360;
    return oklch(h->lightness, h->chroma, (double)hue, h->conversion, color);
}

/* A channel of a mix that a level far past 1 takes past its ends: held at 0 or 255, rounded, before it is a byte. */
static uint8_t channel(double value)
{
    return value <= 0 ? 0 : value >= 255 ? 255 : (uint8_t)(value + .5);
}

ArgandResult argand_bar_ink_color(void *user, const ArgandPlotInkAt *at, ArgandRgba *color)
{
    const ArgandBarInk *k = user;
    if (!k || !at || !color || !unit(k->share) || !(at->point.y >= -1e9 && at->point.y <= 1e9)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double amount = at->point.y * k->share;
    const ArgandRgba a = k->ink, b = k->toward;
    *color = (ArgandRgba){channel(a.red + (b.red - a.red) * amount), channel(a.green + (b.green - a.green) * amount),
                          channel(a.blue + (b.blue - a.blue) * amount), 255};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pulse_fill_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandPulseFill *s = user;
    if (!s || !paint || !unit(s->base) || !unit(s->amplitude) || s->base + s->amplitude > 1 || !unit(s->scale) ||
        !period(s->period_us) || (s->pattern && !argand_pattern_material_valid(s->pattern)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const double phase = (double)(argand_paint_time(paint) % s->period_us) * 360.0 / (double)s->period_us;
    const double alpha = (s->base + s->amplitude * argand_table_sin(phase)) * s->scale;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    if (!s->pattern) return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, (ArgandRgba){s->color.red, s->color.green, s->color.blue, 255},
                                                  alpha, &tinted);
    /* A pattern material breathes cell by cell, sampled at each cell's corner. */
    ArgandResult r = ARGAND_RESULT_OK;
    for (int32_t y = 0; r == ARGAND_RESULT_OK && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; r == ARGAND_RESULT_OK && x < (int32_t)size.columns; ++x) {
            ArgandRgba c;
            r = argand_pattern_material_color(s->pattern, argand_paint_time(paint), (s->origin.x + x) * 256, (s->origin.y + y) * 256, &c);
            if (r == ARGAND_RESULT_OK)
                r = argand_paint_mix_fill(paint, (ArgandCellRect){{x, y}, {1, 1}}, (ArgandRgba){c.red, c.green, c.blue, 255}, alpha, &tinted);
        }
    return r;
}

ArgandPaintHook argand_rule_hue_hook(const ArgandRuleHue *hue)
{
    return (ArgandPaintHook){.glyph = argand_rule_hue_glyph, .repaint_us = ARGAND_FRAME_US, .user = (void *)hue};
}

ArgandDigitsInk argand_segment_hue_ink(const ArgandSegmentHue *hue)
{
    return (ArgandDigitsInk){.color = argand_segment_hue_color, .user = (void *)hue, .repaint_us = ARGAND_FRAME_US};
}

ArgandPlotInk argand_bar_ink(const ArgandBarInk *ink) { return (ArgandPlotInk){.color = argand_bar_ink_color, .user = (void *)ink, .repaint_us = 0}; }

ArgandPaintHook argand_pulse_fill_hook(const ArgandPulseFill *pulse)
{
    return (ArgandPaintHook){.after = argand_pulse_fill_paint, .repaint_us = ARGAND_FRAME_US, .user = (void *)pulse};
}
