#include "kit.h"

#include <argand/cell_fit.h>
#include <argand/panel_transform.h>
#include <argand/scene.h>
#include <argand/text.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kit_glyph_outlines.inc"

static const ArgandWidthPolicy width_policy = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO};

ArgandKitInk argand_kit_ink(ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const ArgandCellRect clip = argand_paint_clip(paint);
    ArgandKitInk ink = {.paint = paint, .now = argand_paint_time(paint), .still = argand_paint_motion(paint) == ARGAND_MOTION_REDUCED};
    ink.t = (double)ink.now / 1e6;
    ink.x0 = clip.origin.x > 0 ? clip.origin.x : 0;
    ink.y0 = clip.origin.y > 0 ? clip.origin.y : 0;
    ink.x1 = (int)assigned.columns;
    ink.y1 = (int)assigned.rows;
    const int cx1 = clip.origin.x + (int)clip.size.columns, cy1 = clip.origin.y + (int)clip.size.rows;
    if (cx1 < ink.x1) ink.x1 = cx1;
    if (cy1 < ink.y1) ink.y1 = cy1;
    return ink;
}

ArgandKitInk argand_kit_sub(const ArgandKitInk *ink, int x, int y, int w, int h)
{
    ArgandKitInk sub = *ink;
    sub.ox = ink->ox + x;
    sub.oy = ink->oy + y;
    sub.x0 = ink->x0 - x > 0 ? ink->x0 - x : 0;
    sub.y0 = ink->y0 - y > 0 ? ink->y0 - y : 0;
    sub.x1 = ink->x1 - x < w ? ink->x1 - x : w;
    sub.y1 = ink->y1 - y < h ? ink->y1 - y : h;
    return sub;
}

int argand_kit_w(const ArgandKitInk *ink) { return ink->x1; }
int argand_kit_h(const ArgandKitInk *ink) { return ink->y1; }

static bool inside(const ArgandKitInk *ink, int x, int y)
{
    return x >= ink->x0 && x < ink->x1 && y >= ink->y0 && y < ink->y1;
}

/* ---- what is laid over a cell ----------------------------------------- */

static uint8_t lerp8(uint8_t a, uint8_t b, double t) { return (uint8_t)((double)a + ((double)b - (double)a) * t + 0.5); }

/* The target over the colour. Where there is none (a cell the host draws under), the target itself, that thick. */
static ArgandRgba toward(ArgandRgba c, ArgandRgba target, double t)
{
    if (c.alpha != 255) {
        const double rest = c.alpha / 255.0 * (1.0 - t), alpha = t + rest;
        if (alpha <= 0.0) return c;
        ArgandRgba over = toward((ArgandRgba){c.red, c.green, c.blue, 255}, target, t / alpha);
        over.alpha = (uint8_t)(alpha * 255.0 + 0.5);
        return over;
    }
    return (ArgandRgba){lerp8(c.red, target.red, t), lerp8(c.green, target.green, t), lerp8(c.blue, target.blue, t), 255};
}

/* Blocks, braille, the corners U+25E2 and U+25E3, octants (U+1CD00 to 1CDE5), sextants and wedges (U+1FB00 to 1FB6F) carry colour the way a background does, so
 * they take the full pull. */
static bool is_fill_glyph(ArgandByteView glyph)
{
    const unsigned char *at = (const unsigned char *)glyph.data;
    if (glyph.count == 3) return at[0] == 0xe2 && ((at[1] == 0x96 && at[2] >= 0x80 && at[2] <= 0x9f) || (at[1] == 0x97 && (at[2] == 0xa2 || at[2] == 0xa3)) ||
                                                   (at[1] >= 0xa0 && at[1] <= 0xa3));
    return glyph.count == 4 && at[0] == 0xf0 && ((at[1] == 0x9c && at[2] >= 0xb4 && at[2] <= 0xb7) || (at[1] == 0x9f && at[2] >= 0xac && at[2] <= 0xad));
}

/* Where a shape has come to the colour it stands on, nothing is left to draw. */
static void let_go(ArgandShadeCell *cell)
{
    const ArgandRgba a = cell->style.foreground, b = cell->style.background;
    if (abs(a.red - b.red) < 2 && abs(a.green - b.green) < 2 && abs(a.blue - b.blue) < 2 && abs(a.alpha - b.alpha) < 2)
        cell->glyph = (ArgandByteView){" ", 1};
}

/* A fill that is seen through goes over the characters there as it does over the background. The SDK does that to what
 * is beneath a component, and everything here is of one. */
static ArgandResult cover(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const ArgandRgba *color = context;
    (void)sample;
    if (!(*keep = out->glyph.count != 0)) return ARGAND_RESULT_OK;
    out->style.foreground = toward(out->style.foreground, (ArgandRgba){color->red, color->green, color->blue, 255}, color->alpha / 255.0);
    if (is_fill_glyph(out->glyph)) let_go(out);
    return ARGAND_RESULT_OK;
}

void argand_kit_fill(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandRgba color)
{
    if (!color.alpha) return;
    int x1 = x + w, y1 = y + h;
    if (x < ink->x0) x = ink->x0;
    if (y < ink->y0) y = ink->y0;
    if (x1 > ink->x1) x1 = ink->x1;
    if (y1 > ink->y1) y1 = ink->y1;
    if (x >= x1 || y >= y1) return;
    const ArgandCellRect at = {{x + ink->ox, y + ink->oy}, {(uint32_t)(x1 - x), (uint32_t)(y1 - y)}};
    (void)argand_paint_fill(ink->paint, at, color);
    if (color.alpha != 255) (void)argand_paint_shade(ink->paint, at, cover, &color);
}

static void put(const ArgandKitInk *ink, int x, int y, const char *bytes, size_t count, uint8_t columns, ArgandRgba fg, ArgandRgba bg)
{
    if (!inside(ink, x, y) || x + columns > ink->x1) return;
    (void)argand_paint_glyph(ink->paint, (ArgandCellPoint){x + ink->ox, y + ink->oy}, (ArgandByteView){bytes, count}, columns,
                             (ArgandCellStyle){fg, bg});
}

void argand_kit_glyph(const ArgandKitInk *ink, int x, int y, const char *glyph, ArgandRgba fg, ArgandRgba bg)
{
    put(ink, x, y, glyph, strlen(glyph), 1, fg, bg);
}

static size_t utf8(uint32_t scalar, char out[4])
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) { out[0] = (char)(0xc0 | scalar >> 6); out[1] = (char)(0x80 | (scalar & 0x3f)); return 2; }
    if (scalar < 0x10000) {
        out[0] = (char)(0xe0 | scalar >> 12); out[1] = (char)(0x80 | (scalar >> 6 & 0x3f));
        out[2] = (char)(0x80 | (scalar & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | scalar >> 18); out[1] = (char)(0x80 | (scalar >> 12 & 0x3f));
    out[2] = (char)(0x80 | (scalar >> 6 & 0x3f)); out[3] = (char)(0x80 | (scalar & 0x3f));
    return 4;
}

void argand_kit_scalar(const ArgandKitInk *ink, int x, int y, uint32_t scalar, ArgandRgba fg, ArgandRgba bg)
{
    char bytes[4];
    const size_t count = utf8(scalar, bytes);
    put(ink, x, y, bytes, count, 1, fg, bg);
}

/* ---- type ------------------------------------------------------------ */

typedef struct Cluster { const char *bytes; size_t count; uint8_t columns; } Cluster;

static int clusters(const char *text, Cluster *out, int capacity, int *columns)
{
    ArgandGraphemeIterator it;
    int n = 0, total = 0;
    const ArgandByteView view = {text, strlen(text)};
    if (argand_grapheme_iterator_init(&it, view) != ARGAND_RESULT_OK) { if (columns) *columns = 0; return 0; }
    for (;;) {
        ArgandByteSpan span;
        bool available = false;
        if (argand_grapheme_iterator_next(&it, &span, &available) != ARGAND_RESULT_OK || !available) break;
        ArgandGlyphMetrics metrics = {0};
        const ArgandByteView glyph = {text + span.begin, span.end - span.begin};
        if (argand_glyph_measure(glyph, width_policy, &metrics) != ARGAND_RESULT_OK || !metrics.columns) continue;
        if (n < capacity) out[n] = (Cluster){glyph.data, glyph.count, metrics.columns};
        ++n;
        total += metrics.columns;
    }
    if (columns) *columns = total;
    return n < capacity ? n : capacity;
}

int argand_kit_measure(const char *text, int spacing)
{
    Cluster stack[512];
    int columns = 0;
    const int n = clusters(text, stack, 512, &columns);
    return n ? columns + spacing * (n - 1) : 0;
}

int argand_kit_type(const ArgandKitInk *ink, int x, int y, const char *text, const ArgandKitType *type)
{
    Cluster list[512];
    int columns = 0;
    int n = clusters(text, list, 512, &columns);
    if (!n) return 0;
    const int spacing = type->spacing;
    int total = columns + spacing * (n - 1);
    int limit = type->max > 0 ? type->max : ink->x1 - x;
    bool cut = false;
    if (type->max > 0 && total > limit) {
        /* Keep what fits and end in an ellipsis. */
        int used = 0, kept = 0;
        while (kept < n && used + list[kept].columns + (kept ? spacing : 0) <= limit - 1) {
            used += list[kept].columns + (kept ? spacing : 0);
            ++kept;
        }
        n = kept;
        total = used + 1;
        cut = true;
    }
    int at = x;
    if (type->max > 0 && type->align == ARGAND_KIT_CENTER) at = x + (limit - total) / 2;
    if (type->max > 0 && type->align == ARGAND_KIT_RIGHT) at = x + limit - total;
    const int start = at;
    const int shown = type->reveal_on ? (int)(argand_kit_clamp(type->reveal, 0.0, 1.0) * (double)n + 0.5) : n;
    for (int i = 0; i < n; ++i) {
        if (i >= shown) break;
        ArgandRgba fg = type->fg;
        if (type->gradient && total > 1) fg = argand_kit_mix(type->fg, type->fg_to, (double)(at - start) / (double)(total - 1));
        if (type->reveal_on && i == shown - 1 && shown < n) fg = argand_kit_mix(fg, argand_kit_now()->bright, 0.7);
        put(ink, at, y, list[i].bytes, list[i].count, list[i].columns, fg, type->bg);
        at += list[i].columns + spacing;
    }
    if (cut && shown >= n) {
        ArgandRgba fg = type->gradient ? type->fg_to : type->fg;
        put(ink, start + total - 1, y, "\xe2\x80\xa6", 3, 1, fg, type->bg);
    }
    return total;
}

int argand_kit_text(const ArgandKitInk *ink, int x, int y, const char *text, ArgandRgba fg)
{
    const ArgandKitType type = {.fg = fg};
    return argand_kit_type(ink, x, y, text, &type);
}

int argand_kit_textf(const ArgandKitInk *ink, int x, int y, ArgandRgba fg, const char *format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof buffer, format, args);
    va_end(args);
    return argand_kit_text(ink, x, y, buffer, fg);
}

int argand_kit_spaced(const ArgandKitInk *ink, int x, int y, const char *text, ArgandRgba fg)
{
    const ArgandKitType type = {.fg = fg, .spacing = 1};
    return argand_kit_type(ink, x, y, text, &type);
}

/* ---- frames ---------------------------------------------------------- */

void argand_kit_frame(const ArgandKitInk *ink, int x, int y, int w, int h, const ArgandKitFrame *frame)
{
    if (w < 2 || h < 2) return;
    static const char *const round[6] = {"\xe2\x95\xad", "\xe2\x95\xae", "\xe2\x95\xb0", "\xe2\x95\xaf", "\xe2\x94\x80", "\xe2\x94\x82"};
    static const char *const square[6] = {"\xe2\x94\x8c", "\xe2\x94\x90", "\xe2\x94\x94", "\xe2\x94\x98", "\xe2\x94\x80", "\xe2\x94\x82"};
    static const char *const heavy[6] = {"\xe2\x94\x8f", "\xe2\x94\x93", "\xe2\x94\x97", "\xe2\x94\x9b", "\xe2\x94\x81", "\xe2\x94\x83"};
    const char *const *set = frame->heavy ? heavy : frame->square ? square : round;
    /* Perimeter length in visual units: a row is about two columns tall. */
    const double perimeter = 2.0 * ((double)(w - 1) + 2.0 * (double)(h - 1));
    const double sheen_width = frame->sheen_width > 0.0 ? frame->sheen_width : 0.12;
    const ArgandRgba none = {0, 0, 0, 0};
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            const bool top = j == 0, bottom = j == h - 1, left = i == 0, right = i == w - 1;
            if (!top && !bottom && !left && !right) { i = w - 2; continue; }
            const char *glyph = top && left ? set[0] : top && right ? set[1] : bottom && left ? set[2] :
                                bottom && right ? set[3] : (top || bottom) ? set[4] : set[5];
            ArgandRgba color = argand_kit_mix(frame->line, frame->line_to.alpha ? frame->line_to : frame->line,
                                              ((double)i + 2.0 * (double)j) / ((double)(w - 1) + 2.0 * (double)(h - 1)));
            if (frame->sheen.alpha) {
                /* Clockwise distance from the top-left corner. */
                double d;
                if (top) d = (double)i;
                else if (right) d = (double)(w - 1) + 2.0 * (double)j;
                else if (bottom) d = (double)(w - 1) + 2.0 * (double)(h - 1) + (double)(w - 1 - i);
                else d = 2.0 * (double)(w - 1) + 2.0 * (double)(h - 1) + 2.0 * (double)(h - 1 - j);
                double delta = fabs(d / perimeter - (frame->sheen_at - floor(frame->sheen_at)));
                if (delta > 0.5) delta = 1.0 - delta;
                if (delta < sheen_width) {
                    const double k = argand_kit_smooth(1.0 - delta / sheen_width) * (double)frame->sheen.alpha / 255.0;
                    ArgandRgba lit = frame->sheen;
                    lit.alpha = 255;
                    color = argand_kit_mix(color, lit, k);
                }
            }
            argand_kit_glyph(ink, x + i, y + j, glyph, color, none);
        }
    }
}

/* ---- glass and glow -------------------------------------------------- */

typedef struct Glass { ArgandRgba tint; double veil; } Glass;

static ArgandResult glass_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const Glass *glass = context;
    (void)sample; (void)keep;
    out->style.background = toward(out->style.background, glass->tint, glass->veil);
    if (out->glyph.count) {
        out->style.foreground = toward(out->style.foreground, glass->tint, glass->veil);
        if (is_fill_glyph(out->glyph)) let_go(out);
    }
    return ARGAND_RESULT_OK;
}

static bool clip_rect(const ArgandKitInk *ink, int *x, int *y, int *w, int *h)
{
    int x1 = *x + *w, y1 = *y + *h;
    if (*x < ink->x0) *x = ink->x0;
    if (*y < ink->y0) *y = ink->y0;
    if (x1 > ink->x1) x1 = ink->x1;
    if (y1 > ink->y1) y1 = ink->y1;
    *w = x1 - *x;
    *h = y1 - *y;
    return *w > 0 && *h > 0;
}

void argand_kit_glass(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandRgba tint, double veil)
{
    if (!clip_rect(ink, &x, &y, &w, &h)) return;
    Glass glass = {tint, argand_kit_clamp(veil, 0.0, 1.0)};
    (void)argand_paint_shade(ink->paint, (ArgandCellRect){{x + ink->ox, y + ink->oy}, {(uint32_t)w, (uint32_t)h}}, glass_shade, &glass);
}

typedef struct Glow { double cx, cy, radius, strength; ArgandRgba color; } Glow;

static ArgandResult glow_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const Glow *glow = context;
    const double dx = (double)sample->position.x + 0.5 - glow->cx;
    const double dy = ((double)sample->position.y + 0.5 - glow->cy) * 2.0;
    const double d = sqrt(dx * dx + dy * dy) / glow->radius;
    if (d >= 1.0) { *keep = false; return ARGAND_RESULT_OK; }
    const double k = (1.0 - d) * (1.0 - d) * glow->strength;
    out->style.background = toward(out->style.background, glow->color, k);
    if (out->glyph.count) {
        const bool fill = is_fill_glyph(out->glyph);
        out->style.foreground = toward(out->style.foreground, glow->color, fill ? k : k * 0.5);
        if (fill) let_go(out);
    }
    return ARGAND_RESULT_OK;
}

void argand_kit_glow(const ArgandKitInk *ink, double cx, double cy, double radius, ArgandRgba color, double strength)
{
    if (radius <= 0.0 || strength <= 0.0) return;
    int x = (int)floor(cx - radius), y = (int)floor(cy - radius / 2.0);
    int w = (int)ceil(radius * 2.0) + 1, h = (int)ceil(radius) + 1;
    if (!clip_rect(ink, &x, &y, &w, &h)) return;
    Glow glow = {cx - (double)x, cy - (double)y, radius, strength, color};
    (void)argand_paint_shade(ink->paint, (ArgandCellRect){{x + ink->ox, y + ink->oy}, {(uint32_t)w, (uint32_t)h}}, glow_shade, &glow);
}

void argand_kit_bar(const ArgandKitInk *ink, int x, int y, int w, double value, ArgandRgba fill, ArgandRgba track)
{
    static const char *const eighths[9] = {" ", "\xe2\x96\x8f", "\xe2\x96\x8e", "\xe2\x96\x8d", "\xe2\x96\x8c",
                                            "\xe2\x96\x8b", "\xe2\x96\x8a", "\xe2\x96\x89", "\xe2\x96\x88"};
    const int units = (int)(argand_kit_clamp(value, 0.0, 1.0) * (double)w * 8.0 + 0.5);
    for (int i = 0; i < w; ++i) {
        int part = units - i * 8;
        if (part > 8) part = 8;
        if (part < 0) part = 0;
        argand_kit_glyph(ink, x + i, y, eighths[part], fill, track);
    }
}

/* ---- strokes --------------------------------------------------------- */

enum { POINTS = ARGAND_KIT_POINTS_ACROSS * ARGAND_KIT_POINTS_DOWN };

bool argand_kit_strokes_init(ArgandKitStrokes *strokes, int w, int h)
{
    if (strokes->points && strokes->w == w && strokes->h == h) { argand_kit_strokes_clear(strokes); return true; }
    argand_kit_strokes_free(strokes);
    if (w <= 0 || h <= 0) return false;
    const size_t n = (size_t)w * (size_t)h;
    strokes->points = calloc(n * POINTS, sizeof *strokes->points);
    strokes->drawn = calloc(n, 1);
    if (!strokes->points || !strokes->drawn) { argand_kit_strokes_free(strokes); return false; }
    strokes->w = w;
    strokes->h = h;
    return true;
}

void argand_kit_strokes_free(ArgandKitStrokes *strokes)
{
    free(strokes->points);
    free(strokes->drawn);
    memset(strokes, 0, sizeof *strokes);
}

void argand_kit_strokes_clear(ArgandKitStrokes *strokes)
{
    const size_t n = (size_t)strokes->w * (size_t)strokes->h;
    for (size_t i = 0; i < n; ++i)
        if (strokes->drawn[i]) { memset(strokes->points + i * POINTS, 0, POINTS * sizeof *strokes->points); strokes->drawn[i] = 0; }
}

void argand_kit_stroke(ArgandKitStrokes *strokes, double x0, double y0, double x1, double y1, double width, ArgandRgba color)
{
    const double r = width / 2.0, dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy;
    const int across = strokes->w * ARGAND_KIT_POINTS_ACROSS, down = strokes->h * ARGAND_KIT_POINTS_DOWN;
    const int left = (int)argand_kit_clamp(floor(fmin(x0, x1) - r), 0, across), right = (int)argand_kit_clamp(ceil(fmax(x0, x1) + r), 0, across);
    const int top = (int)argand_kit_clamp(floor(fmin(y0, y1) - r), 0, down), bottom = (int)argand_kit_clamp(ceil(fmax(y0, y1) + r), 0, down);
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) {
            const double px = x + 0.5 - x0, py = y + 0.5 - y0;
            const double t = length > 0.0 ? argand_kit_clamp((px * dx + py * dy) / length, 0.0, 1.0) : 0.0;
            const double ox = px - dx * t, oy = py - dy * t;
            if (ox * ox + oy * oy > r * r) continue;
            const size_t cell = (size_t)(y / ARGAND_KIT_POINTS_DOWN) * (size_t)strokes->w + (size_t)(x / ARGAND_KIT_POINTS_ACROSS);
            strokes->points[cell * POINTS + (size_t)(y % ARGAND_KIT_POINTS_DOWN) * ARGAND_KIT_POINTS_ACROSS + (size_t)(x % ARGAND_KIT_POINTS_ACROSS)] = color;
            strokes->drawn[cell] = 1;
        }
}

/* The character for the points of a cell: the closest shape, and where that is dots, which are too thin for a line, the
 * octant of the parts that are half drawn or more. False where that is nothing. */
static bool stroke_cell(const ArgandRgba from[POINTS], bool glow, ArgandSampledCell *cell)
{
    /* One color, the mean of what is drawn: of two, the fit would take one for the ground, and leave a hole there. */
    ArgandRgba points[POINTS];
    unsigned red = 0, green = 0, blue = 0, count = 0;
    for (int k = 0; k < POINTS; ++k) if (from[k].alpha) { red += from[k].red; green += from[k].green; blue += from[k].blue; ++count; }
    if (!count) return false;
    const ArgandRgba mean = {(uint8_t)((red + count / 2) / count), (uint8_t)((green + count / 2) / count), (uint8_t)((blue + count / 2) / count), 255};
    if (glow) {
        /* The dots of the glow follow the shape alone, so that a light that runs over a stroke leaves every dot where it is. */
        for (int k = 0; k < POINTS; ++k) points[k] = from[k].alpha ? (ArgandRgba){255, 255, 255, 255} : (ArgandRgba){0, 0, 0, 255};
        if (argand_cell_fit(points, (ArgandCellSize){ARGAND_KIT_POINTS_ACROSS, ARGAND_KIT_POINTS_DOWN}, ARGAND_GLYPH_SET_GLOW, cell) != ARGAND_RESULT_OK ||
            (cell->glyph_size == 1 && cell->glyph[0] == ' ')) return false;
        cell->style.foreground = mean;
        return true;
    }
    for (int k = 0; k < POINTS; ++k) points[k] = from[k].alpha ? mean : (ArgandRgba){0, 0, 0, 0};
    if (argand_cell_fit(points, (ArgandCellSize){ARGAND_KIT_POINTS_ACROSS, ARGAND_KIT_POINTS_DOWN}, ARGAND_GLYPH_SET_SHAPES, cell) != ARGAND_RESULT_OK) return false;
    const unsigned char *bytes = (const unsigned char *)cell->glyph;
    if (cell->glyph_size != 3 || bytes[0] != 0xe2 || bytes[1] < 0xa0 || bytes[1] > 0xa3) return true;
    ArgandRgba parts[8] = {{0}};
    bool any = false;
    for (int part = 0; part < 8; ++part) {
        int drawn = 0;
        for (int k = 0; k < 4; ++k) {
            const ArgandRgba point = points[(part / 2 * 2 + k / 2) * ARGAND_KIT_POINTS_ACROSS + part % 2 * 2 + k % 2];
            if (point.alpha && ++drawn == 2) parts[part] = point;
        }
        any = any || drawn >= 2;
    }
    return any && argand_cell_fit(parts, (ArgandCellSize){2, 4}, ARGAND_GLYPH_SET_OCTANTS, cell) == ARGAND_RESULT_OK;
}

/* The soft light of the glow under strokes: each cell's light, the mean of what is drawn in it, blurred across the cells
 * around it (less down than across, as a cell is twice as tall as it is wide) and added to what is beneath, dimly. */
typedef struct StrokeGlow { const ArgandKitStrokes *strokes; int dx, dy; } StrokeGlow;
enum { GLOW_PERCENT = 22 };     /* How bright the light beneath is, of what is drawn, in linear light. */

static double linear8(uint8_t v) { const double c = v / 255.0; return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
static uint8_t srgb8(double c)
{
    c = c <= 0.0 ? 0.0 : c >= 1.0 ? 1.0 : c;
    c = c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    return (uint8_t)(c * 255.0 + 0.5);
}

static void stroke_light(const ArgandKitStrokes *s, int i, int j, double light[3])
{
    light[0] = light[1] = light[2] = 0.0;
    if (i < 0 || j < 0 || i >= s->w || j >= s->h || !s->drawn[(size_t)j * (size_t)s->w + (size_t)i]) return;
    const ArgandRgba *p = s->points + ((size_t)j * (size_t)s->w + (size_t)i) * POINTS;
    for (int k = 0; k < POINTS; ++k)
        if (p[k].alpha) { light[0] += linear8(p[k].red); light[1] += linear8(p[k].green); light[2] += linear8(p[k].blue); }
    for (int n = 0; n < 3; ++n) light[n] /= POINTS;
}

static ArgandResult stroke_glow_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const StrokeGlow *g = context;
    static const double across[3] = {1, 4, 1}, down[3] = {1, 6, 1};
    const int i = sample->position.x + g->dx, j = sample->position.y + g->dy;
    double sum[3] = {0};
    for (int b = -1; b <= 1; ++b)
        for (int a = -1; a <= 1; ++a) {
            double light[3];
            stroke_light(g->strokes, i + a, j + b, light);
            for (int n = 0; n < 3; ++n) sum[n] += across[a + 1] * down[b + 1] * light[n];
        }
    if (sum[0] + sum[1] + sum[2] <= 0.0) { *keep = false; return ARGAND_RESULT_OK; }
    const ArgandRgba under = out->style.background;
    const double k = GLOW_PERCENT / 100.0 / (6.0 * 8.0);
    out->style.background = (ArgandRgba){srgb8(linear8(under.red) + k * sum[0]), srgb8(linear8(under.green) + k * sum[1]), srgb8(linear8(under.blue) + k * sum[2]),
                                         under.alpha ? under.alpha : 255};
    return ARGAND_RESULT_OK;
}

void argand_kit_strokes_draw(const ArgandKitStrokes *strokes, const ArgandKitInk *ink, int x, int y)
{
    const ArgandRgba none = {0, 0, 0, 0};
    if (strokes->glow) {
        int gx = x - 1, gy = y - 1, gw = strokes->w + 2, gh = strokes->h + 2;
        if (clip_rect(ink, &gx, &gy, &gw, &gh)) {
            StrokeGlow glow = {strokes, gx - x, gy - y};
            (void)argand_paint_shade(ink->paint, (ArgandCellRect){{gx + ink->ox, gy + ink->oy}, {(uint32_t)gw, (uint32_t)gh}}, stroke_glow_shade, &glow);
        }
    }
    for (int j = 0; j < strokes->h; ++j)
        for (int i = 0; i < strokes->w; ++i) {
            const size_t at = (size_t)j * (size_t)strokes->w + (size_t)i;
            ArgandSampledCell cell;
            if (!strokes->drawn[at] || !stroke_cell(strokes->points + at * POINTS, strokes->glow, &cell)) continue;
            /* What is drawn stays itself and the rest clear: a share of one in the other would show as a box. */
            const bool full = cell.glyph_size == 1 && cell.glyph[0] == ' ';
            ArgandRgba fg = full ? cell.style.background : cell.style.foreground;
            fg.alpha = 255;
            put(ink, x + i, y + j, full ? "\xe2\x96\x88" : cell.glyph, full ? 3 : cell.glyph_size, 1, fg, none);
        }
}

/* ---- hits ------------------------------------------------------------ */

static FILE *told;

void argand_kit_hits_tell(FILE *file) { told = file; }

void argand_kit_hits_clear(ArgandKitHits *hits)
{
    hits->count = hits->section = hits->unseen_count = 0;
    hits->apart = 1;
    hits->partly = false;
    if (told) fprintf(told, "list %p\n", (void *)hits);
}

static void hit(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, int w, int h, int id, int data, ArgandStopKind kind)
{
    if (hits->count >= (int)(sizeof hits->items / sizeof hits->items[0])) return;
    hits->items[hits->count++] = (ArgandKitHit){x + ink->ox, y + ink->oy, w, h, id, data};
    if (hits->partly && kind == ARGAND_STOP_CLICK) return;     /* Tab brings it wholly into view first, or waits for it. */
    if (told) fprintf(told, "%s %d %d %d %d %d %d %d\n", kind == ARGAND_STOP_CLICK ? "click" : "area", id, data, hits->section, x + ink->ox, y + ink->oy, w, h);
    if (!ink->paint || w <= 0 || h <= 0) return;
    (void)argand_paint_stop(ink->paint, &(ArgandFocusStop){.bounds = {{x + ink->ox, y + ink->oy}, {(uint32_t)w, (uint32_t)h}},
                                                           .id = id, .data = data, .section = hits->section, .kind = kind});
}

void argand_kit_hits_add(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, int w, int h, int id, int data)
{
    hit(hits, ink, x, y, w, h, id, data, ARGAND_STOP_CLICK);
}

void argand_kit_hits_area(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, int w, int h, int id, int data)
{
    hit(hits, ink, x, y, w, h, id, data, ARGAND_STOP_COVER);
}

/* The column that a byte of a line is drawn in. */
static int column_of(const char *text, size_t byte)
{
    char before[512];
    (void)snprintf(before, sizeof before, "%.*s", (int)byte, text);
    return argand_kit_measure(before, 0);
}

void argand_kit_key_hints(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, const char *text)
{
    ArgandKeyHint keys[32];
    size_t count = 0;
    if (!ink->paint || hits->partly || strlen(text) > 511 || argand_key_hints((ArgandByteView){text, strlen(text)}, keys, 32, &count)) return;
    for (size_t i = 0; i < count && i < 32; ++i) {
        const int from = column_of(text, keys[i].begin), end = column_of(text, keys[i].end), room = argand_kit_w(ink) - x;
        const int to = end < room ? end : room;
        if (to <= from) return;                                 /* it goes on beyond what is drawn */
        ArgandFocusStop stop = argand_key_hint_stop(&keys[i], (ArgandCellRect){{x + from + ink->ox, y + ink->oy}, {(uint32_t)(to - from), 1}});
        stop.section = hits->section;
        if (told) fprintf(told, "click %d %d %d %d %d %d 1\n", stop.id, stop.data, stop.section, x + from + ink->ox, y + ink->oy, to - from);
        (void)argand_paint_stop(ink->paint, &stop);
    }
}

void argand_kit_hits_chosen(const ArgandKitHits *hits, const ArgandKitInk *ink)
{
    if (!hits->count || !ink->paint) return;
    const ArgandKitHit *last = &hits->items[hits->count - 1];
    (void)argand_paint_stop(ink->paint, &(ArgandFocusStop){.id = last->id, .data = last->data, .section = hits->section, .kind = ARGAND_STOP_CHOSEN});
}

void argand_kit_hits_unchosen(const ArgandKitInk *ink)
{
    if (ink->paint) (void)argand_paint_stop(ink->paint, &(ArgandFocusStop){.id = INT32_MIN, .kind = ARGAND_STOP_CHOSEN});
}

void argand_kit_hits_section(ArgandKitHits *hits, int section)
{
    hits->section = section;
    hits->partly = false;
}

void argand_kit_hits_apart(ArgandKitHits *hits, int sections) { hits->apart = sections > 0 ? sections : 1; }

void argand_kit_hits_moving(ArgandKitHits *hits) { hits->partly = true; }

void argand_kit_hits_alone(ArgandKitHits *hits, const ArgandKitInk *ink)
{
    hits->count = hits->unseen_count = 0;
    hits->partly = false;
    if (told) fprintf(told, "alone\n");
    if (ink->paint) (void)argand_paint_stop(ink->paint, &(ArgandFocusStop){.kind = ARGAND_STOP_ALONE});
}

bool argand_kit_hits_rows(ArgandKitHits *hits, int base, int *scroll, int y, int lines, int top, int height)
{
    const int over = y - top, under = y + lines - top - height;
    hits->section = base + (over + *scroll) * (hits->apart > 0 ? hits->apart : 1);
    hits->partly = false;
    if (over >= 0 && under <= 0) return true;
    const bool shown = over + lines > 0 && over < height;
    /* What is higher than the list is looked at from its first line. */
    if (shown && lines > height && over == 0) return true;
    if (told) fprintf(told, "unseen %d\n", hits->section);
    if (height > 0 && hits->unseen_count < (int)(sizeof hits->unseen / sizeof hits->unseen[0]))
        hits->unseen[hits->unseen_count++] = (ArgandKitUnseen){hits->section, *scroll + (over < 0 || lines > height ? over : under), scroll};
    hits->partly = shown;
    return shown;
}

bool argand_kit_hits_row(ArgandKitHits *hits, int base, int *scroll, int y, int top, int height)
{
    return argand_kit_hits_rows(hits, base, scroll, y, 1, top, height);
}

bool argand_kit_hits_reveal(void *user, const ArgandFocusReveal *reveal, int32_t *section)
{
    ArgandKitHits *hits = user;
    const ArgandKitUnseen *next = NULL;
    for (int i = 0; i < hits->unseen_count; ++i) {
        const ArgandKitUnseen *one = &hits->unseen[i];
        if (reveal->reverse ? one->section < reveal->from && (!next || one->section > next->section)
                            : one->section > reveal->from && (!next || one->section < next->section)) next = one;
    }
    if (!next) return false;
    *section = next->section;
    if (!reveal->asking) *next->scroll = next->to;
    return true;
}

const ArgandKitHit *argand_kit_hits_at(const ArgandKitHits *hits, int x, int y)
{
    for (int i = hits->count - 1; i >= 0; --i) {
        const ArgandKitHit *hit = &hits->items[i];
        if (x >= hit->x && x < hit->x + hit->w && y >= hit->y && y < hit->y + hit->h) return hit;
    }
    return NULL;
}

/* ---- frames inside frames -------------------------------------------- */

static unsigned long scene_renders, scene_kept;

unsigned long argand_kit_scene_renders(bool kept) { return kept ? scene_kept : scene_renders; }

ArgandResult argand_kit_scene_render(struct ArgandScene *scene, ArgandCellSize size, const ArgandFrame **frame)
{
    ArgandTree *tree = scene ? argand_scene_tree(scene) : NULL;
    if (tree) (void)argand_tree_set_cell_pixels(tree, argand_kit_app_cell());
    const ArgandFrame *before = tree ? argand_tree_frame(tree) : NULL;
    /* With nothing pending the scene would keep its frame: paint it anyway. A pending change is painted by the
     * render itself, so either way the scene is painted once. */
    if (tree && argand_kit_app_every_frame() && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE) {
        const ArgandResult result = argand_tree_publish(tree, size);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const bool pending = tree && argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE;
    const ArgandResult result = argand_scene_render(scene, size, frame);
    /* A scene painted whole comes back in the frame before its last one. One of which some nodes were painted comes
     * back in the same frame, as a kept one does, but something was pending. */
    if (result == ARGAND_RESULT_OK && frame) {
        __atomic_fetch_add(&scene_renders, 1, __ATOMIC_RELAXED);   /* the Gallery renders on two threads */
        if (*frame == before && !pending) __atomic_fetch_add(&scene_kept, 1, __ATOMIC_RELAXED);
    }
    return result;
}

void argand_kit_clear(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandRgba color)
{
    if (!clip_rect(ink, &x, &y, &w, &h)) return;
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) (void)argand_paint_erase_glyph(ink->paint, (ArgandCellPoint){x + i + ink->ox, y + j + ink->oy});
    (void)argand_paint_fill(ink->paint, (ArgandCellRect){{x + ink->ox, y + ink->oy}, {(uint32_t)w, (uint32_t)h}}, color);
}

void argand_kit_blit(const ArgandKitInk *ink, int x, int y, int w, int h, const ArgandFrame *source, double opacity)
{
    if (!source || w <= 0 || h <= 0 || opacity <= 0.0) return;
    const ArgandCellSize size = argand_frame_size(source);
    if ((uint32_t)w > size.columns) w = (int)size.columns;
    if ((uint32_t)h > size.rows) h = (int)size.rows;
    /* The viewport is the fixed clip; keep it inside this ink's clip. */
    int vx = x, vy = y, vw = w, vh = h;
    if (!clip_rect(ink, &vx, &vy, &vw, &vh)) return;
    const ArgandPanelLayer layer = {
        .source = source,
        .region = {{vx - x, vy - y}, {(uint32_t)vw, (uint32_t)vh}},
        .viewport = {{vx + ink->ox, vy + ink->oy}, {(uint32_t)vw, (uint32_t)vh}},
        .pose = {.scale = {1.0, 1.0}, .opacity = opacity > 1.0 ? 1.0 : opacity},
    };
    (void)argand_paint_project_panels(ink->paint, &layer, 1);
}

static unsigned popcount8(unsigned v) { unsigned n = 0; for (; v; v &= v - 1) ++n; return n; }

/* The parts of an octant, two to a row from the upper left; 0 for any other scalar. */
static unsigned octant_of(uint32_t scalar)
{
    if (scalar >= 0x1cd00 && scalar <= 0x1cde5) return octant_parts[scalar - 0x1cd00];
    for (size_t i = 0; i < sizeof octants_elsewhere / sizeof *octants_elsewhere; ++i)
        if (octants_elsewhere[i].scalar == scalar) return octants_elsewhere[i].parts;
    return 0;
}

/* How much of the top and the bottom half of a cell some parts of it fill. */
static void parts_cover(unsigned parts, unsigned rows, double *top, double *bottom)
{
    for (unsigned k = 0; k < rows * 2; ++k) {
        if (!(parts >> k & 1)) continue;
        /* The middle row of three lies half in either. */
        const double above = k / 2 * 2 + 1 == rows ? 0.5 : k / 2 * 2 < rows ? 1.0 : 0.0;
        *top += above / rows;
        *bottom += (1.0 - above) / rows;
    }
}

/* How much of a wedge lies in the top and the bottom half of its cell, by the area of its outline. */
static void wedge_cover(size_t wedge, double *top, double *bottom)
{
    const unsigned points = wedge_outlines[wedge].points;
    double area = 0, upper = 0;
    for (unsigned i = 0; i < points; ++i) {
        const double x0 = wedge_outlines[wedge].at[i][0] / 6.0, y0 = wedge_outlines[wedge].at[i][1] / 6.0;
        const double x1 = wedge_outlines[wedge].at[(i + 1) % points][0] / 6.0, y1 = wedge_outlines[wedge].at[(i + 1) % points][1] / 6.0;
        area += (x0 + x1) / 2 * (y1 - y0);
        /* The part of this side in the upper half. */
        const double a = y0 < 0.5 ? y0 : 0.5, b = y1 < 0.5 ? y1 : 0.5;
        if (a != b) upper += (x0 + (x1 - x0) * ((a + b) / 2 - y0) / (y1 - y0)) * (b - a);
    }
    *top = fabs(upper) * 2;
    *bottom = (fabs(area) - fabs(upper)) * 2;
}

/* How much of the top and bottom half of a cell a glyph inks, roughly. */
static void glyph_cover(ArgandByteView glyph, double *top, double *bottom)
{
    *top = *bottom = 0.0;
    if (!glyph.count) return;
    size_t offset = 0;
    uint32_t scalar = 0;
    if (argand_utf8_decode(glyph, &offset, &scalar) != ARGAND_RESULT_OK || scalar <= 0x20) return;
    if (scalar >= 0x2800 && scalar <= 0x28ff) {
        const unsigned bits = scalar - 0x2800;
        *top = popcount8(bits & 0x1b) / 4.0 * 0.62;
        *bottom = popcount8(bits & 0xe4) / 4.0 * 0.62;
    } else if (scalar == 0x2588) *top = *bottom = 1.0;
    else if (scalar == 0x2580) *top = 1.0;
    else if (scalar >= 0x2581 && scalar <= 0x2587) {
        const double n = (double)(scalar - 0x2580);
        *bottom = n >= 4 ? 1.0 : n / 4.0;
        *top = n > 4 ? (n - 4.0) / 4.0 : 0.0;
    } else if (scalar >= 0x2589 && scalar <= 0x258f) *top = *bottom = (double)(0x2590 - scalar) / 8.0;
    else if (scalar == 0x2590) *top = *bottom = 0.5;
    else if (scalar >= 0x2591 && scalar <= 0x2593) *top = *bottom = 0.25 * (double)(scalar - 0x2590);
    else if (scalar >= 0x2500 && scalar <= 0x257f) *top = *bottom = 0.16;
    else if (scalar >= 0x2596 && scalar <= 0x259f) *top = *bottom = 0.5;
    else if (scalar >= 0x1fb00 && scalar <= 0x1fb3b) {
        unsigned parts = scalar - 0x1fb00 + 1;
        parts += parts >= 21;
        parts += parts >= 42;
        parts_cover(parts, 3, top, bottom);
    } else if (scalar >= 0x1fb3c && scalar <= 0x1fb6f) wedge_cover(scalar - 0x1fb3c, top, bottom);
    else if (octant_of(scalar)) parts_cover(octant_of(scalar), 4, top, bottom);
    else *top = *bottom = scalar < 0x80 ? 0.24 : 0.30;
}

void argand_kit_thumb(const ArgandKitInk *ink, int x, int y, int w, int h, const ArgandFrame *source, ArgandRgba fade_to, double fade)
{
    if (!source || w <= 0 || h <= 0) return;
    const ArgandCellSize size = argand_frame_size(source);
    const int sw = (int)size.columns, sh = (int)size.rows;
    if (sw <= 0 || sh <= 0) return;
    static uint8_t *halves;                 /* sw * sh * 2 half-cells, RGB */
    static size_t capacity;
    const size_t need = (size_t)sw * (size_t)sh * 6;
    if (need > capacity) {
        uint8_t *grown = realloc(halves, need);
        if (!grown) return;
        halves = grown;
        capacity = need;
    }
    for (int sy = 0; sy < sh; ++sy)
        for (int sx = 0; sx < sw; ++sx) {
            ArgandCellView cell;
            ArgandCellBackground background = {0};
            uint8_t *out = halves + ((size_t)sy * (size_t)sw + (size_t)sx) * 6;
            if (argand_frame_cell(source, (ArgandCellPoint){sx, sy}, &cell) != ARGAND_RESULT_OK) { memset(out, 0, 6); continue; }
            (void)argand_frame_background(source, (ArgandCellPoint){sx, sy}, &background);
            const ArgandRgba bg = argand_kit_flatten(fade_to, background.color);
            double top, bottom;
            glyph_cover(cell.style.foreground.alpha ? cell.glyph : (ArgandByteView){0}, &top, &bottom);
            const ArgandRgba fg = argand_kit_flatten(bg, cell.style.foreground);
            out[0] = lerp8(bg.red, fg.red, top); out[1] = lerp8(bg.green, fg.green, top); out[2] = lerp8(bg.blue, fg.blue, top);
            out[3] = lerp8(bg.red, fg.red, bottom); out[4] = lerp8(bg.green, fg.green, bottom); out[5] = lerp8(bg.blue, fg.blue, bottom);
        }
    const int rows2 = sh * 2;
    for (int j = 0; j < h; ++j) {
        if (y + j < ink->y0 || y + j >= ink->y1) continue;
        for (int i = 0; i < w; ++i) {
            if (x + i < ink->x0 || x + i >= ink->x1) continue;
            /* Two parts across and four down, and the character that comes closest to them. */
            ArgandRgba parts[8];
            for (int part = 0; part < 8; ++part) {
                const int across = 2 * i + part % 2, down = 4 * j + part / 2;
                int c0 = across * sw / (2 * w), c1 = (across + 1) * sw / (2 * w), r0 = down * rows2 / (4 * h), r1 = (down + 1) * rows2 / (4 * h);
                if (c1 <= c0) c1 = c0 + 1;
                if (r1 <= r0) r1 = r0 + 1;
                unsigned sum[3] = {0, 0, 0}, count = 0;
                for (int r = r0; r < r1 && r < rows2; ++r)
                    for (int sx = c0; sx < c1 && sx < sw; ++sx) {
                        const uint8_t *in = halves + ((size_t)(r / 2) * (size_t)sw + (size_t)sx) * 6 + (size_t)(r % 2) * 3;
                        sum[0] += in[0]; sum[1] += in[1]; sum[2] += in[2];
                        ++count;
                    }
                if (!count) count = 1;
                const ArgandRgba c = {(uint8_t)(sum[0] / count), (uint8_t)(sum[1] / count), (uint8_t)(sum[2] / count), 255};
                parts[part] = fade > 0.0 ? toward(c, fade_to, fade > 1.0 ? 1.0 : fade) : c;
            }
            ArgandSampledCell cell;
            if (argand_cell_fit(parts, (ArgandCellSize){2, 4}, ARGAND_GLYPH_SET_OCTANTS, &cell) != ARGAND_RESULT_OK) continue;
            put(ink, x + i, y + j, cell.glyph, cell.glyph_size, 1, cell.style.foreground, cell.style.background);
        }
    }
}

/* ---- source text ----------------------------------------------------- */

static bool word_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= '0' && c <= '9'); }

static bool is_keyword(const char *word, size_t n)
{
    static const char *const words[] = {"static", "const", "void", "if", "else", "for", "while", "return", "double", "int", "char",
        "fn", "let", "mut", "pub", "use", "impl", "struct", "def", "import", "from", "func", "var", "package", "type",
        "function", "export", "class", "async", "await", "bool", "true", "false", "in", "range", "self", "as"};
    for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i)
        if (strlen(words[i]) == n && !strncmp(words[i], word, n)) return true;
    return false;
}

void argand_kit_code(const ArgandKitInk *ink, int x, int y, const char *line, size_t n, int max)
{
    const ArgandKitStory *s = argand_kit_now();
    char cell[2] = {0, 0};
    int col = 0;
    bool comment = false, string = false;
    char quote = 0;
    for (size_t i = 0; i < n && col < max; ++i) {
        const char c = line[i];
        if (!string && !comment && ((c == '/' && i + 1 < n && line[i + 1] == '/') || c == '#')) comment = true;
        ArgandRgba color = s->text;
        if (comment) color = s->dim;
        else if (string) { color = s->d; if (c == quote) string = false; }
        else if (c == '"' || c == '\'') { string = true; quote = c; color = s->d; }
        else if (c >= '0' && c <= '9') color = s->c;
        else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
            size_t e = i;
            while (e < n && word_char(line[e])) ++e;
            const bool keyword = is_keyword(line + i, e - i);
            const bool call = e < n && line[e] == '(';
            const ArgandRgba word = keyword ? s->b : call ? s->c : s->text;
            for (; i < e && col < max; ++i, ++col) { cell[0] = line[i]; argand_kit_text(ink, x + col, y, cell, word); }
            --i;
            continue;
        } else if (strchr("{}()[];,.", c)) color = s->dim;
        if (c == '\t') { col += 4 - col % 4; continue; }
        if ((unsigned char)c >= 0x20 && (unsigned char)c < 0x7f) { cell[0] = c; argand_kit_text(ink, x + col, y, cell, color); }
        ++col;
    }
}

