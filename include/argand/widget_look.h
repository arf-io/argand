#ifndef ARGAND_WIDGET_LOOK_H
#define ARGAND_WIDGET_LOOK_H

#include <argand/paint.h>
#include <argand/pattern_material.h>
#include <argand/plot.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Widget looks ----------------------------------------------------------
 *
 * Four named looks for stock widgets, each a plain record (zero is not
 * stock: start from the _stock function) and an entry point of the kind
 * its component takes, so any widget can wear it:
 *   rule-hue     a paint hook glyph callback: each glyph an OKLCH hue that
 *                travels along the node and with time, hue = (column *
 *                column_step + now / step_us) mod 360 degrees, at lightness
 *                and chroma, converted by conversion.
 *   segment-hue  a digits ink: each segment its own OKLCH hue that turns
 *                with time, hue = (segment * segment_step + slot *
 *                slot_step + now / step_us) mod 360.
 *   bar-ink      a plot ink: a bar brightens with its level as drawn, the
 *                ink mixed toward `toward` by share * the datum's y (0..1),
 *                rounded per channel.
 *   pulse-fill   a paint hook `after` callback: a fill breathing over the
 *                node at alpha (base + amplitude sin(360 t / period)) * scale
 *                on the table sine, in color, or, with a pattern, in the
 *                pattern material's color at each cell's corner (origin
 *                offsets the node to the screen); half blocks and braille
 *                beneath take the tint. */
typedef struct ArgandWidgetLookInfo { const char *name, *description; } ArgandWidgetLookInfo;

size_t argand_widget_look_count(void);
ArgandResult argand_widget_look_info(size_t index, ArgandWidgetLookInfo *out);
/* The index of a look by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_widget_look_find(const char *name, size_t *index);

/* Ranges: lightness 0..1, chroma 0..0.4, finite; column_step, segment_step
 * and slot_step +-3600; step_us 1..3600000000; a conversion
 * argand_color_to_rgba_with takes. */
typedef struct ArgandRuleHue {
    double lightness, chroma;
    int32_t column_step;
    ArgandTimeUs step_us;
    ArgandRgbaConversion conversion;
} ArgandRuleHue;
typedef struct ArgandSegmentHue {
    double lightness, chroma;
    int32_t segment_step, slot_step;
    ArgandTimeUs step_us;
    ArgandRgbaConversion conversion;
} ArgandSegmentHue;
/* share 0..1; colors are read without their alpha and written opaque. */
typedef struct ArgandBarInk { ArgandRgba ink, toward; double share; } ArgandBarInk;
/* base, amplitude 0..1, base + amplitude <= 1; scale 0..1; period_us
 * 1..3600000000; pattern NULL or valid (argand_pattern_material_valid). */
typedef struct ArgandPulseFill {
    ArgandRgba color;
    double base, amplitude, scale;
    ArgandTimeUs period_us;
    const ArgandPatternMaterial *pattern;
    ArgandCellPoint origin;
} ArgandPulseFill;

/* The stock records: the rule's lightness 0.70, chroma 0.065, 7 degrees a
 * column, a degree every 20 ms; the segments' lightness 0.78, chroma 0.11,
 * 47 degrees a segment, 90 a slot, a degree every 20 ms; both converted
 * with the table cosine, 16 chroma bisection steps and the byte nearest in
 * linear light. The bar ink #71c2bc toward #e3e1cb by 0.3. The pulse in
 * #71c2bc at 0.2 + 0.15 sin, a cycle a second, scale 1, no pattern. */
ArgandRuleHue argand_rule_hue_stock(void);
ArgandSegmentHue argand_segment_hue_stock(void);
ArgandBarInk argand_bar_ink_stock(void);
ArgandPulseFill argand_pulse_fill_stock(void);

/* The entry points; user is the record, borrowed while installed. An
 * invalid record fails the frame. */
ArgandResult argand_rule_hue_glyph(void *user, ArgandPaintCell *cell, bool *keep);
ArgandResult argand_segment_hue_color(void *user, ArgandDigitsSegment segment, ArgandRgba *color);
ArgandResult argand_bar_ink_color(void *user, const ArgandPlotInkAt *at, ArgandRgba *color);
ArgandResult argand_pulse_fill_paint(void *user, ArgandPaintContext *paint, ArgandCellSize assigned);

/* Ready to install: a paint hook (repainting every 20 ms), a digits ink
 * (20 ms), a plot ink and a paint hook (20 ms) over the borrowed record. */
ArgandPaintHook argand_rule_hue_hook(const ArgandRuleHue *hue);
ArgandDigitsInk argand_segment_hue_ink(const ArgandSegmentHue *hue);
ArgandPlotInk argand_bar_ink(const ArgandBarInk *ink);
ArgandPaintHook argand_pulse_fill_hook(const ArgandPulseFill *pulse);

#ifdef __cplusplus
}
#endif
#endif
