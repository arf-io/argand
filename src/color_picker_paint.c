/* How a color picker is drawn: a sheet in two columns, one column, a strip, or one piece alone. Everything that can be
 * pressed is noted as it is drawn. What the field, the wheel and the tracks sample is kept in cells and sampled again
 * only for another color, size, ground or glyph style, so a picker nobody moves samples nothing. */
#include "color_picker_internal.h"
#include "component_internal.h"
#include "heap_internal.h"

#include <argand/blend.h>
#include <argand/text.h>

#include <math.h>
#include <string.h>

typedef struct Ink {
    ArgandPaintContext *paint;
    ArgandColorPicker *p;
    const ArgandRgba *role;
    int x0, y0, x1, y1;
    bool focused;
    ArgandResult result;        /* the first failure */
} Ink;

static const ArgandRgba none = {0, 0, 0, 0};

static void note(Ink *ink, ArgandResult result) { if (ink->result == ARGAND_RESULT_OK) ink->result = result; }

static void fill(Ink *ink, int x, int y, int w, int h, ArgandRgba color)
{
    int x1 = x + w, y1 = y + h;
    if (x < ink->x0) x = ink->x0;
    if (y < ink->y0) y = ink->y0;
    if (x1 > ink->x1) x1 = ink->x1;
    if (y1 > ink->y1) y1 = ink->y1;
    if (x < x1 && y < y1 && color.alpha) note(ink, argand_paint_fill(ink->paint, (ArgandCellRect){{x, y}, {(uint32_t)(x1 - x), (uint32_t)(y1 - y)}}, color));
}

static void put(Ink *ink, int x, int y, ArgandByteView glyph, uint8_t columns, ArgandRgba fg, ArgandRgba bg)
{
    if (x >= ink->x0 && x + columns <= ink->x1 && y >= ink->y0 && y < ink->y1)
        note(ink, argand_paint_glyph(ink->paint, (ArgandCellPoint){x, y}, glyph, columns, (ArgandCellStyle){fg, bg}));
}

static void glyph(Ink *ink, int x, int y, const char *utf8, ArgandRgba fg, ArgandRgba bg) { put(ink, x, y, (ArgandByteView){utf8, strlen(utf8)}, 1, fg, bg); }

/* Text in at most `most` columns, where a longer one ends in an ellipsis; the columns it took. */
static int write_spaced(Ink *ink, int x, int y, ArgandByteView text, ArgandRgba color, int most, int apart)
{
    ArgandGraphemeIterator it;
    const int whole = argand_picker_columns(text);
    const bool cut = whole > most && !apart;
    int at = 0;
    if (!text.count || most < 1 || argand_grapheme_iterator_init(&it, text) != ARGAND_RESULT_OK) return 0;
    for (;;) {
        ArgandByteSpan span;
        bool there = false;
        ArgandGlyphMetrics metrics = {0};
        if (argand_grapheme_iterator_next(&it, &span, &there) != ARGAND_RESULT_OK || !there) return at;
        const ArgandByteView one = {text.data + span.begin, span.end - span.begin};
        if (argand_glyph_measure(one, (ArgandWidthPolicy){ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, &metrics) != ARGAND_RESULT_OK || !metrics.columns) continue;
        if (at + metrics.columns > most - (cut ? 1 : 0)) {
            if (cut) { glyph(ink, x + at, y, "\xe2\x80\xa6", color, none); ++at; }
            return at;
        }
        put(ink, x + at, y, one, metrics.columns, color, none);
        at += metrics.columns + apart;
    }
}

static int write_most(Ink *ink, int x, int y, ArgandByteView text, ArgandRgba color, int most) { return write_spaced(ink, x, y, text, color, most, 0); }
static int write_text(Ink *ink, int x, int y, const char *text, ArgandRgba color) { return write_most(ink, x, y, (ArgandByteView){text, strlen(text)}, color, 1 << 20); }
static int write_word(Ink *ink, int x, int y, ArgandColorPickerWord word, ArgandRgba color, int room)
{
    return write_most(ink, x, y, argand_picker_word(ink->p, word, room, NULL), color, room);
}

/* Pressed here until something drawn later covers it. */
static void hit(Ink *ink, int x, int y, int w, int h, int id, int data)
{
    ArgandColorPicker *p = ink->p;
    if (w < 1 || h < 1) return;
    if (p->hit_count == p->hit_capacity) {
        const size_t more = p->hit_capacity ? p->hit_capacity * 2 : 96;
        PickerHit *grown = argand_heap_resize(&p->allocator, p->hits, more * sizeof *grown);
        if (!grown) { note(ink, ARGAND_RESULT_ALLOCATION_FAILED); return; }
        p->hits = grown;
        p->hit_capacity = more;
    }
    p->hits[p->hit_count++] = (PickerHit){x, y, w, h, id, data};
}

static void shown_part(Ink *ink, int part) { ink->p->painted |= 1u << part; }
static bool focus(const Ink *ink, int part) { return ink->focused && ink->p->part == part; }
static void mark(Ink *ink, int x, int y) { glyph(ink, x, y, "\xe2\x96\xb8", ink->role[ARGAND_PAGE_C], none); }

static ArgandRgba over(ArgandRgba below, ArgandRgba above)
{
    ArgandRgba out = below;
    if (above.alpha == 255) return above;
    (void)argand_rgba_composite(below, above, NULL, &out);
    return out;
}

/* Black or white, whichever is read on it. */
static ArgandRgba on_color(ArgandRgba ground)
{
    return 0.299 * ground.red + 0.587 * ground.green + 0.114 * ground.blue > 140.0 ? (ArgandRgba){0, 0, 0, 255} : (ArgandRgba){255, 255, 255, 255};
}

/* The board a clear color is seen on. */
static ArgandRgba board(int x, int y) { return ((x >> 1) + y) & 1 ? (ArgandRgba){96, 96, 96, 255} : (ArgandRgba){160, 160, 160, 255}; }

static void swatch(Ink *ink, int x, int y, int w, int h, ArgandRgba color)
{
    if (color.alpha == 255) { fill(ink, x, y, w, h, color); return; }
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) fill(ink, x + i, y + j, 1, 1, over(board(i, j), color));
}

/* ---- sampling -------------------------------------------------------- */

typedef struct Sampler { ArgandColorPicker *p; ArgandColor color; ArgandRgba ground, opaque; int kind, channel, w, h; PickerAxes axes; } Sampler;

static double part_of(double at, int cells)
{
    const double t = cells < 2 ? 0.5 : (at - 0.5) / (cells - 1);
    return t < 0 ? 0 : t > 1 ? 1 : t;
}

static double along(ArgandColorSpace space, int channel, double t)
{
    double low, high;
    argand_picker_range(space, channel, &low, &high);
    return low + (high - low) * t;
}

/* A color no screen shows is nearly the ground, so the edge of what it shows is seen. */
static ArgandRgba seen(const Sampler *s, ArgandColor color)
{
    ArgandRgba out;
    if (argand_picker_in_gamut(color, &out)) return out;
    const ArgandColor ground = argand_color_from_rgba(s->ground), dim = argand_color_from_rgba(out);
    ArgandColor mixed;
    const ArgandColorInterpolation how = {.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_CLIP};
    return argand_color_mix(ground, dim, 0.2, how, &mixed) == ARGAND_RESULT_OK ? argand_picker_shown(mixed, ARGAND_GAMUT_CLIP) : s->ground;
}

static ArgandResult sample(void *context, const ArgandSubcellQuery *query, ArgandRgba *out, double *level)
{
    const Sampler *s = context;
    ArgandColor color = s->color;
    ++s->p->samples;
    *level = 1;
    if (s->kind == PICKER_HIT_WHEEL) {
        const PickerPolar polar = argand_picker_polar(query->position, s->w, s->h);
        *out = polar.out > 1 ? s->ground : seen(s, argand_picker_polar_color(color, polar));
        return ARGAND_RESULT_OK;
    }
    const double x = part_of(query->position.x, s->w);
    if (s->kind == PICKER_HIT_FIELD) {
        color.channel[s->axes.across] = along(color.space, s->axes.across, x);
        color.channel[s->axes.up] = along(color.space, s->axes.up, 1 - part_of(query->position.y, s->h));
    } else if (s->channel == ALPHA) {
        ArgandRgba veil = s->opaque;
        veil.alpha = (uint8_t)(255 * x + 0.5);
        *out = over(board((int)query->position.x, (int)query->position.y), veil);
        return ARGAND_RESULT_OK;
    } else color.channel[s->channel] = along(color.space, s->channel, x);
    *out = seen(s, color);
    return ARGAND_RESULT_OK;
}

static bool same_rgba(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* Whether the cells were sampled for this color, but for the channels they go over. */
static bool fresh(const PickerCells *cells, const Sampler *s, ArgandGlyphStyle glyphs)
{
    if (!cells->known || cells->w != s->w || cells->h != s->h || cells->kind != s->kind || cells->glyphs != glyphs || !same_rgba(cells->ground, s->ground)) return false;
    if (s->kind == PICKER_HIT_TRACK && s->channel == ALPHA) return same_rgba(cells->opaque, s->opaque);
    if (cells->of.space != s->color.space) return false;
    if (s->kind == PICKER_HIT_FIELD) return cells->of.channel[s->axes.fixed] == s->color.channel[s->axes.fixed];
    ArgandColor of = cells->of;
    if (s->kind == PICKER_HIT_TRACK) of.channel[s->channel] = s->color.channel[s->channel];
    /* Round the wheel the hue and the chroma change, in the spaces that have them. */
    else if (of.space == ARGAND_COLOR_OKLCH) { of.channel[1] = s->color.channel[1]; of.channel[2] = s->color.channel[2]; }
    else if (of.space == ARGAND_COLOR_OKLAB || of.space == ARGAND_COLOR_HSV || of.space == ARGAND_COLOR_HSL) {
        const int own = of.space == ARGAND_COLOR_OKLAB ? 2 : 0;
        of.channel[1] = s->color.channel[1];
        of.channel[own] = s->color.channel[own];
    }
    return argand_picker_same(of, s->color);
}

static void cells_at(Ink *ink, PickerCells *cells, Sampler *s, int x, int y)
{
    ArgandColorPicker *p = ink->p;
    const ArgandGlyphStyle tree = argand_paint_glyph_style(ink->paint), glyphs = tree ? tree : p->options.glyphs;
    const size_t count = (size_t)s->w * (size_t)s->h;
    if (!fresh(cells, s, glyphs)) {
        if (count > cells->capacity) {
            ArgandShadeCell *more = argand_heap_alloc(&p->allocator, count * sizeof *more);
            if (!more) { note(ink, ARGAND_RESULT_ALLOCATION_FAILED); return; }
            argand_heap_free(&p->allocator, cells->cells);
            cells->cells = more;
            cells->capacity = count;
        }
        ArgandSubcellPaint paint = {.layout = ARGAND_SUBCELL_FINEST, .sample = sample, .sample_context = s, .ink = ink->role[ARGAND_PAGE_TEXT], .paper = s->ground};
        cells->known = false;
        for (int j = 0; j < s->h; ++j)
            for (int i = 0; i < s->w; ++i) {
                const ArgandShadeSample at = {.position = {i, j}, .size = {(uint32_t)s->w, (uint32_t)s->h}, .cell = {i, j}, .glyphs = glyphs};
                ArgandShadeCell cell = {0};
                bool keep = true;
                const ArgandResult result = argand_shade_subcells(&paint, &at, &cell, &keep);
                if (result != ARGAND_RESULT_OK) { note(ink, result); return; }
                cells->cells[j * s->w + i] = cell;
            }
        cells->w = s->w;
        cells->h = s->h;
        cells->kind = s->kind;
        cells->of = s->color;
        cells->ground = s->ground;
        cells->opaque = s->opaque;
        cells->glyphs = glyphs;
        cells->known = true;
    }
    for (int j = 0; j < s->h; ++j)
        for (int i = 0; i < s->w; ++i) {
            const ArgandShadeCell *cell = &cells->cells[j * s->w + i];
            if (cell->glyph.count && !(cell->glyph.count == 1 && cell->glyph.data[0] == ' ')) put(ink, x + i, y + j, cell->glyph, 1, cell->style.foreground, cell->style.background);
            /* Round a wheel the page stays as it is. */
            else if (s->kind != PICKER_HIT_WHEEL || !same_rgba(cell->style.background, s->ground)) fill(ink, x + i, y + j, 1, 1, cell->style.background);
        }
}

static void knob(Ink *ink, int x, int y, ArgandRgba on) { glyph(ink, x, y, "\xe2\x97\x8f", on_color(on), on); }

/* The field, or the wheel as large as it goes in the middle of the place. */
static void paint_area(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    const bool wheel = argand_picker_wheel(p);
    if (w < 2 || h < 1) return;
    if (wheel) {
        const int wide = w < 2 * h ? w : 2 * h, high = (wide + 1) / 2;
        x += (w - wide) / 2;
        y += (h - high) / 2;
        w = wide;
        h = high;
    }
    Sampler s = {.p = p, .color = p->color, .ground = ink->role[ARGAND_PAGE_DEEP], .kind = wheel ? PICKER_HIT_WHEEL : PICKER_HIT_FIELD, .w = w, .h = h, .axes = argand_picker_axes(p->color.space)};
    if (wheel) s.ground = ink->role[p->options.dialog ? ARGAND_PAGE_RAISED : ARGAND_PAGE_INK];
    s.color.alpha = 1;
    cells_at(ink, &p->field, &s, x, y);
    const ArgandRgba here = argand_picker_shown(p->color, p->options.gamut);
    if (wheel) {
        const ArgandPoint at = argand_picker_polar_point(argand_picker_polar_of(p->color), w, h);
        const int kx = (int)floor(at.x), ky = (int)floor(at.y);
        knob(ink, x + (kx < 0 ? 0 : kx >= w ? w - 1 : kx), y + (ky < 0 ? 0 : ky >= h ? h - 1 : ky), here);
    } else knob(ink, x + argand_picker_knob(p->color.space, s.axes.across, p->color.channel[s.axes.across], w), y + h - 1 - argand_picker_knob(p->color.space, s.axes.up, p->color.channel[s.axes.up], h), here);
    hit(ink, x, y, w, h, s.kind, 0);
    shown_part(ink, PICKER_FIELD);
}

static ArgandByteView join(char *out, size_t size, const ArgandByteView *parts, size_t count)
{
    size_t at = 0;
    for (size_t k = 0; k < count; ++k) {
        if (parts[k].count > size - at) break;
        if (parts[k].count) memcpy(out + at, parts[k].data, parts[k].count);
        at += parts[k].count;
    }
    return (ArgandByteView){out, at};
}

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

/* "chroma across, lightness up", or with arrows where there is less room. */
static void caption(Ink *ink, int x, int y, int w)
{
    ArgandColorPicker *p = ink->p;
    const bool wheel = argand_picker_wheel(p), on = focus(ink, PICKER_FIELD);
    const PickerAxes axes = argand_picker_axes(p->color.space);
    ArgandColorChannel over_ = {.name = "hue"}, high = {.name = p->color.space == ARGAND_COLOR_OKLCH || p->color.space == ARGAND_COLOR_OKLAB ? "chroma" : "saturation"};
    if (!wheel) {
        (void)argand_color_channel(p->color.space, (uint32_t)axes.across, &over_);
        (void)argand_color_channel(p->color.space, (uint32_t)axes.up, &high);
    }
    char text[128];
    const ArgandByteView words[] = {view(over_.name), view(" "), argand_picker_word(p, wheel ? ARGAND_COLOR_WORD_ROUND : ARGAND_COLOR_WORD_ACROSS, 1 << 20, NULL), view(", "), view(high.name), view(" "),
                                    argand_picker_word(p, wheel ? ARGAND_COLOR_WORD_OUTWARD : ARGAND_COLOR_WORD_UP, 1 << 20, NULL)};
    const ArgandByteView arrows[] = {view(over_.name), view(wheel ? " \xe2\x86\xbb " : " \xe2\x86\x92 "), view(high.name), view(wheel ? " \xe2\x86\x97" : " \xe2\x86\x91")};
    ArgandByteView all = join(text, sizeof text, words, 7);
    if (argand_picker_columns(all) > w - 2) all = join(text, sizeof text, arrows, 4);   /* what is beside the field begins where it ends */
    if (on) mark(ink, x, y);
    write_most(ink, x + 2, y, all, ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_DIM], w - 2);
}

/* ---- tracks ---------------------------------------------------------- */

static void track_cells(Ink *ink, int x, int y, int w, int h, int channel)
{
    ArgandColorPicker *p = ink->p;
    if (w < 2 || h < 1) return;
    const ArgandRgba opaque = argand_picker_shown(p->color, p->options.gamut);
    const double value = channel == ALPHA ? p->color.alpha : p->color.channel[channel];
    Sampler s = {.p = p, .color = p->color, .ground = ink->role[ARGAND_PAGE_DEEP], .opaque = opaque, .kind = PICKER_HIT_TRACK, .channel = channel, .w = w, .h = h};
    s.color.alpha = 1;
    cells_at(ink, &p->track[channel], &s, x, y);
    const int at = argand_picker_knob(p->color.space, channel, value, w);
    ArgandRgba here = opaque;
    if (channel == ALPHA) {
        here.alpha = (uint8_t)(p->color.alpha * 255 + 0.5);
        here = over(board(at, 0), here);
    }
    if (argand_picker_outside(p->color) && channel != ALPHA) here = seen(&s, s.color);
    knob(ink, x + at, y + (h - 1) / 2, here);
    hit(ink, x, y, w, h, PICKER_HIT_TRACK, channel);
}

static int value_text(const ArgandColorPicker *p, int channel, char out[24])
{
    ArgandColorChannel of = {.turns = false};
    if (channel != ALPHA) (void)argand_color_channel(p->color.space, (uint32_t)channel, &of);
    const double value = channel == ALPHA ? p->color.alpha : p->color.channel[channel];
    (void)argand_color_number_(value, of.turns ? 2 : 4, out);
    return (int)strlen(out);
}

/* The value, or what is being typed for it, ending before column x1. */
static void value_at(Ink *ink, int x1, int y, int channel)
{
    ArgandColorPicker *p = ink->p;
    const bool on = focus(ink, PICKER_CHANNEL + channel), typing = on && p->typing;
    char number[24], text[ARGAND_COLOR_TEXT_BYTES + 8];
    (void)value_text(p, channel, number);
    const ArgandByteView parts[] = {view(typing ? p->typed : number), view(typing ? "\xe2\x96\x8f" : "")};
    const ArgandByteView all = join(text, sizeof text, parts, 2);
    const int n = argand_picker_columns(all);
    if (typing) fill(ink, x1 - n - 1, y, n + 1, 1, ink->role[ARGAND_PAGE_INK]);
    write_most(ink, x1 - n, y, all, ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], n);
}

/* The name and the number, then the track under them, or all in one line. */
static void paint_track(Ink *ink, int x, int y, int w, int channel, bool line)
{
    ArgandColorPicker *p = ink->p;
    const bool on = focus(ink, PICKER_CHANNEL + channel);
    ArgandColorChannel of = {.name = NULL};
    if (on) mark(ink, x, y);
    if (channel != ALPHA) (void)argand_color_channel(p->color.space, (uint32_t)channel, &of);
    const ArgandRgba name = ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT];
    if (of.name) write_text(ink, x + 2, y, of.name, name);
    else write_word(ink, x + 2, y, ARGAND_COLOR_WORD_ALPHA, name, 10);
    shown_part(ink, PICKER_CHANNEL + channel);
    if (channel == ALPHA && p->options.opaque) {
        write_word(ink, x + 9, y, ARGAND_COLOR_WORD_SOLID, ink->role[ARGAND_PAGE_DIM], w - 9);
        if (!line) fill(ink, x, y + 1, w, 1, argand_picker_shown(p->color, p->options.gamut));
        return;
    }
    value_at(ink, x + w, y, channel);
    hit(ink, x, y, w, 1, PICKER_HIT_VALUE, channel);
    if (line) track_cells(ink, x + 13, y, w - 21, 1, channel);
    else track_cells(ink, x, y + 1, w, 1, channel);
}

static ArgandByteView hex_text(ArgandRgba color, char out[12])
{
    static const char digits[] = "0123456789abcdef";
    const uint8_t bytes[4] = {color.red, color.green, color.blue, color.alpha};
    const int count = color.alpha == 255 ? 6 : 8;
    out[0] = '#';
    for (int k = 0; k < count; ++k) out[1 + k] = digits[k % 2 ? bytes[k / 2] & 15 : bytes[k / 2] >> 4];
    return (ArgandByteView){out, (size_t)count + 1};
}

static ArgandRgba with_alpha(const ArgandColorPicker *p, ArgandColor color)
{
    ArgandRgba out = argand_picker_shown(color, p->options.gamut);
    out.alpha = p->options.opaque ? 255 : (uint8_t)(color.alpha * 255.0 + 0.5);
    return out;
}

/* The color in digits, or what is being typed, over w columns. */
static void digits_at(Ink *ink, int x, int y, int w)
{
    ArgandColorPicker *p = ink->p;
    const bool on = focus(ink, PICKER_ENTRY), typing = on && p->typing;
    char text[ARGAND_COLOR_TEXT_BYTES + 8], digits[12];
    const ArgandByteView parts[] = {typing ? view(p->typed) : hex_text(with_alpha(p, p->color), digits), view(typing ? "\xe2\x96\x8f" : "")};
    ArgandByteView all = join(text, sizeof text, parts, 2);
    /* The end of a long entry is what is being typed. */
    while (all.count && argand_picker_columns(all) > w) do { ++all.data; --all.count; } while (all.count && ((unsigned char)*all.data & 0xc0) == 0x80);
    fill(ink, x, y, w, 1, ink->role[typing ? ARGAND_PAGE_INK : ARGAND_PAGE_DEEP]);
    write_most(ink, x, y, all, ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], w);
    shown_part(ink, PICKER_ENTRY);
}

static void paint_entry(Ink *ink, int x, int y, int w)
{
    const bool on = focus(ink, PICKER_ENTRY);
    if (on) mark(ink, x, y);
    write_word(ink, x + 2, y, ARGAND_COLOR_WORD_HEX, ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], 4);
    digits_at(ink, x + 7, y, w - 7);
    hit(ink, x, y, w, 1, PICKER_HIT_ENTRY, 0);
}

/* ---- the colors that go with it -------------------------------------- */

/* Text on a ground: how far apart they are, "4.6:1". */
static ArgandByteView ratio_text(double far, bool whole, bool on, char out[24])
{
    char number[24];
    (void)argand_color_number_(floor(far * 10 + 0.5) / 10, 4, number);
    const size_t n = strlen(number);
    const ArgandByteView parts[] = {view(on ? "\xe2\x96\xb8" : " "), view("Aa "), {number, n}, view(strchr(number, '.') ? "" : ".0"), view(whole ? ":1" : "")};
    return join(out, 24, parts, 5);
}

static void match_at(Ink *ink, int x, int y, int w, int h, int at, bool on)
{
    ArgandColorPicker *p = ink->p;
    if (at == MATCH_TEXT) {
        /* Written on the color it is for. */
        char text[24];
        fill(ink, x, y, w, h, argand_picker_shown(p->match_of, p->options.gamut));
        write_most(ink, x, y, ratio_text(p->match_far, w >= 10, on, text), p->match_shown[at], w);
        return;
    }
    ArgandRgba color = p->match_shown[at];
    color.alpha = p->options.opaque ? 255 : (uint8_t)(p->color.alpha * 255 + 0.5);
    swatch(ink, x, y, w, h, color);
    if (on) glyph(ink, x, y, "\xe2\x96\xb8", on_color(p->match_shown[at]), p->match_shown[at]);
}

/* Each group under its name. */
static void paint_matches(Ink *ink, int x, int y, int w, int tall)
{
    ArgandColorPicker *p = ink->p;
    const bool wide = w >= 72;
    int used = 0;
    argand_picker_matches(p);
    shown_part(ink, PICKER_MATCH);
    for (int g = 0; g < MATCH_GROUPS; ++g) used += wide ? argand_picker_groups[g].width : argand_picker_groups[g].narrow;
    int gap = (w - used) / (MATCH_GROUPS - 1);
    gap = gap < 1 ? 1 : gap > 3 ? 3 : gap;
    for (int g = 0; g < MATCH_GROUPS; ++g) {
        const int first = argand_picker_groups[g].first, count = argand_picker_groups[g].count, gw = wide ? argand_picker_groups[g].width : argand_picker_groups[g].narrow;
        const bool here = focus(ink, PICKER_MATCH) && p->match_at >= first && p->match_at < first + count;
        if (g < MATCH_HUE_GROUPS && p->match_grey) {
            /* No hue to turn. */
            if (!g) write_word(ink, x, y, ARGAND_COLOR_WORD_GREY, ink->role[ARGAND_PAGE_DIM], (wide ? 43 : 29) + 3 * gap);
            x += gw + gap;
            continue;
        }
        write_word(ink, x, y, argand_picker_groups[g].word, ink->role[here ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], gw);
        const int each = count == 2 ? (gw - 1) / 2 : gw;
        for (int k = 0; k < count; ++k) {
            const int at = first + k, cx = x + k * (gw - each);
            match_at(ink, cx, y + 1, each, tall, at, here && p->match_at == at);
            hit(ink, cx, y, each, 1 + tall, PICKER_HIT_MATCH, at);
        }
        x += gw + gap;
    }
}

/* All of them in a row, and the name of the one that is chosen, where there is a column's room. */
static void paint_matches_row(Ink *ink, int x, int y, int w)
{
    ArgandColorPicker *p = ink->p;
    argand_picker_matches(p);
    shown_part(ink, PICKER_MATCH);
    const bool on = focus(ink, PICKER_MATCH);
    const int least = p->match_grey ? MATCH_LIGHTER : 0, at = p->match_at < least ? least : p->match_at, text = w >= 34 ? 7 : 3, each = (w - text - 1) / (MATCHES - 1);
    if (each < 1) return;
    if (on) mark(ink, x, y);
    write_word(ink, x + 2, y, on ? argand_picker_groups[argand_picker_match_group(at)].word : ARGAND_COLOR_WORD_MATCHES, ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_DIM], w - 2);
    for (int k = least; k < MATCHES; ++k) {
        const int cx = x + (k == MATCH_TEXT ? w - text : k * each), cw = k == MATCH_TEXT ? text : each;
        if (k == MATCH_TEXT && text == 3) {
            fill(ink, cx, y + 1, cw, 1, argand_picker_shown(p->match_of, p->options.gamut));
            write_text(ink, cx, y + 1, on && at == k ? "\xe2\x96\xb8" "Aa" : " Aa", p->match_shown[k]);
        } else match_at(ink, cx, y + 1, cw, 1, k, on && at == k);
        hit(ink, cx, y + 1, cw, 1, PICKER_HIT_MATCH, k);
    }
}

/* ---- palettes -------------------------------------------------------- */

static ArgandByteView number_text(size_t value, char out[24])
{
    (void)argand_color_number_((double)value, 4, out);
    return view(out);
}

/* The list: the one that is shown, marked; in a narrow place that one alone, between two arrows. */
static void paint_palettes(Ink *ink, int x, int y, int w, int rows)
{
    ArgandColorPicker *p = ink->p;
    const int count = (int)argand_color_picker_palette_count(p), here = (int)p->palette;
    const bool on = focus(ink, PICKER_PALETTE);
    PickerPalette palette;
    shown_part(ink, PICKER_PALETTE);
    if (rows == 1) {
        char first[24], last[24], text[64];
        p->palette_rows = 1;
        if (!argand_picker_palette(p, p->palette, &palette)) return;
        glyph(ink, x, y, "\xe2\x80\xb9", ink->role[on ? ARGAND_PAGE_C : ARGAND_PAGE_DIM], none);
        const int n = write_most(ink, x + 2, y, argand_picker_palette_name(&palette), ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], w - 4);
        glyph(ink, x + 3 + n, y, "\xe2\x80\xba", ink->role[on ? ARGAND_PAGE_C : ARGAND_PAGE_DIM], none);
        const ArgandByteView parts[] = {number_text((size_t)here + 1, first), view(w >= n + 18 ? " of " : "/"), number_text((size_t)count, last)};
        const ArgandByteView all = join(text, sizeof text, parts, 3);
        if (w >= n + 6 + (int)all.count) write_most(ink, x + 6 + n, y, all, ink->role[ARGAND_PAGE_DIM], 20);
        hit(ink, x, y, 2, 1, PICKER_HIT_PALETTE, here ? here - 1 : count - 1);
        hit(ink, x + 2, y, n + 2, 1, PICKER_HIT_PALETTE, (here + 1) % count);
        return;
    }
    if (p->palette_rows != rows) {
        p->palette_rows = rows;
        (void)argand_color_picker_show_palette(p, p->palette);
    }
    if (p->palette_first > count - rows) p->palette_first = count > rows ? count - rows : 0;
    for (int i = 0; i < rows && p->palette_first + i < count; ++i) {
        const int at = p->palette_first + i;
        const bool shown = at == here;
        if (!argand_picker_palette(p, (size_t)at, &palette)) continue;
        if (shown) {
            fill(ink, x, y + i, w, 1, ink->role[ARGAND_PAGE_LINE]);
            glyph(ink, x, y + i, "\xe2\x96\xb8", ink->role[on ? ARGAND_PAGE_C : ARGAND_PAGE_DIM], none);
        }
        /* A page's palette by its five accents, another by its first five colors. */
        const int own = palette.roles ? 5 : (int)palette.named.colors.count;
        for (int k = 0; k < 5 && k < own; ++k) fill(ink, x + 2 + k, y + i, 1, 1, argand_picker_palette_color(&palette, palette.roles ? ARGAND_PAGE_A + k : k));
        write_most(ink, x + 8, y + i, argand_picker_palette_name(&palette), ink->role[shown ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], w - 9);
        hit(ink, x, y + i, w, 1, PICKER_HIT_PALETTE, at);
    }
    /* How far down the list this is. */
    if (count > rows) {
        const int thumb = rows * rows / count > 0 ? rows * rows / count : 1, at = p->palette_first * (rows - thumb) / (count - rows);
        for (int i = 0; i < rows; ++i) glyph(ink, x + w, y + i, "\xe2\x94\x82", ink->role[i >= at && i < at + thumb ? ARGAND_PAGE_DIM : ARGAND_PAGE_LINE], none);
    }
}

/* The colors of the palette: four to a row, over their names where there is room and beside them where there is less;
 * more than go so, as plain cells. */
static void paint_swatches(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    PickerPalette palette;
    if (w < 1 || h < 1 || !argand_picker_palette(p, p->palette, &palette)) return;
    shown_part(ink, PICKER_SWATCHES);
    const int count = palette.count, columns = w >= 44 ? 4 : w >= 20 ? 2 : 1, rows = (count + columns - 1) / columns;
    if (rows > h) {
        int across = w / 2 < 1 ? 1 : w / 2;
        if (across > count) across = count;
        while (across > 1 && (count + across - 2) / (across - 1) <= h) --across;
        const int each = w / across < 1 ? 1 : w / across;
        p->across = across;
        for (int k = 0; k < count && k / across < h; ++k) {
            const ArgandRgba color = argand_picker_palette_color(&palette, k);
            swatch(ink, x + k % across * each, y + k / across, each, 1, color);
            if (focus(ink, PICKER_SWATCHES) && p->swatch == k) glyph(ink, x + k % across * each, y + k / across, "\xe2\x96\xb8", on_color(color), none);
            hit(ink, x + k % across * each, y + k / across, each, 1, PICKER_HIT_SWATCH, k);
        }
        return;
    }
    const int cell = w / columns, pitch = h >= rows * 3 ? 3 : w >= 44 && h >= rows * 2 ? 2 : 1;
    p->across = columns;
    for (int k = 0; k < count; ++k) {
        const int at = x + k % columns * cell, row = y + k / columns * pitch, under = row + pitch - 1;
        const bool on = focus(ink, PICKER_SWATCHES) && p->swatch == k;
        char called[12];
        if (pitch == 1) swatch(ink, at + 1, row, 2, 1, argand_picker_palette_color(&palette, k));
        else swatch(ink, at, row, cell - 2, pitch - 1, argand_picker_palette_color(&palette, k));
        if (on) mark(ink, at, under);
        write_most(ink, at + (pitch == 1 ? 4 : 2), under, view(argand_picker_palette_called(&palette, k, called)), ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], cell - (pitch == 1 ? 4 : 2));
        hit(ink, at, row, pitch == 1 ? cell : cell - 2, pitch, PICKER_HIT_SWATCH, k);
    }
}

/* The list, the colors, what can be done with the palette, and whose colors they are. */
static void paint_palette_tab(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    const bool narrow = w < 70;
    const int list = narrow ? 0 : 31, top = narrow ? 2 : 0, room = h - 2 - top;
    PickerPalette palette;
    if (h < 3 || !argand_picker_palette(p, p->palette, &palette)) return;
    paint_palettes(ink, x, y, narrow ? w : list - 2, narrow ? 1 : h - 2);
    paint_swatches(ink, x + list, y + top, w - list, room);
    if (p->options.give && (p->options.give_sets & palette.set)) {
        const bool given = p->options.given == p->palette + 1;
        const ArgandByteView word = argand_picker_word(p, given ? ARGAND_COLOR_WORD_GIVEN : ARGAND_COLOR_WORD_GIVE, w - list - 2, NULL);
        const int n = argand_picker_columns(word) + 2;
        if (!given) {
            fill(ink, x + list, y + h - 2, n, 1, ink->role[ARGAND_PAGE_LINE]);
            hit(ink, x + list, y + h - 2, n, 1, PICKER_HIT_GIVE, 0);
        }
        write_most(ink, x + list + (given ? 0 : 1), y + h - 2, word, ink->role[given ? ARGAND_PAGE_DIM : ARGAND_PAGE_TEXT], w - list);
    }
    char text[256];
    const ArgandByteView parts[] = {argand_picker_word(p, ARGAND_COLOR_WORD_COLORS_OF, w, NULL), view(" "), argand_picker_palette_name(&palette), view(". "), argand_picker_word(p, ARGAND_COLOR_WORD_TAKE, w, NULL)};
    write_most(ink, x, y + h - 1, join(text, sizeof text, parts, 5), ink->role[ARGAND_PAGE_DIM], w);
}

/* ---- the sheet ------------------------------------------------------- */

static const struct { ArgandColorSpace space; const char *name, *brief; int at; } tabs[PICKER_SPACES] = {
    {ARGAND_COLOR_OKLCH, "OKLCH", "OKLCH", 0}, {ARGAND_COLOR_OKLAB, "OKLab", "OKLab", 2}, {ARGAND_COLOR_SRGB, "sRGB", "sRGB", 1}, {ARGAND_COLOR_LINEAR_SRGB, "linear RGB", "linear", 1},
    {ARGAND_COLOR_HSL, "HSL", "HSL", 0}, {ARGAND_COLOR_HSV, "HSV", "HSV", 2}, {ARGAND_COLOR_CMYK, "CMYK", "CMYK", 0},
};

static ArgandByteView tab_name(const ArgandColorPicker *p, int tab, bool brief, int *at)
{
    *at = 0;
    if (p->tabs[tab] == PICKER_PALETTE_TAB) return argand_picker_word(p, ARGAND_COLOR_WORD_PALETTES, brief ? 7 : 1 << 20, NULL);
    for (int i = 0; i < PICKER_SPACES; ++i)
        if ((int)tabs[i].space == p->tabs[tab]) { *at = tabs[i].at; return view(brief ? tabs[i].brief : tabs[i].name); }
    return (ArgandByteView){NULL, 0};
}

/* The spaces, each with its key picked out; where they do not go in a line, the one in use between two arrows. */
static void paint_tabs(Ink *ink, int x, int y, int w)
{
    ArgandColorPicker *p = ink->p;
    const bool on = focus(ink, PICKER_TABS);
    int letter, whole = 0, brief = 0;
    for (int i = 0; i < p->tab_count; ++i) {
        whole += argand_picker_columns(tab_name(p, i, false, &letter)) + 3;
        brief += argand_picker_columns(tab_name(p, i, true, &letter)) + 2;
    }
    shown_part(ink, PICKER_TABS);
    if (brief > w) {
        glyph(ink, x, y, "\xe2\x80\xb9", ink->role[on ? ARGAND_PAGE_C : ARGAND_PAGE_DIM], none);
        const int n = write_most(ink, x + 2, y, tab_name(p, p->tab, false, &letter), ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], w - 4);
        glyph(ink, x + 3 + n, y, "\xe2\x80\xba", ink->role[on ? ARGAND_PAGE_C : ARGAND_PAGE_DIM], none);
        hit(ink, x, y, 2, 1, PICKER_HIT_TAB, (p->tab + p->tab_count - 1) % p->tab_count);
        hit(ink, x + 2, y, n + 2, 1, PICKER_HIT_TAB, (p->tab + 1) % p->tab_count);
        return;
    }
    const bool narrow = whole - 1 > w;
    if (on) mark(ink, x - 1, y);
    for (int i = 0; i < p->tab_count; ++i) {
        const ArgandByteView name = tab_name(p, i, narrow, &letter);
        const bool here = p->tab == i;
        const int n = argand_picker_columns(name) + 2;
        ArgandRgba lit = ink->role[ARGAND_PAGE_C];
        lit.alpha = 235;
        fill(ink, x, y, n, 1, here ? lit : ink->role[ARGAND_PAGE_DEEP]);
        write_most(ink, x + 1, y, name, ink->role[here ? ARGAND_PAGE_INK : ARGAND_PAGE_TEXT], n);
        if (!here) put(ink, x + 1 + letter, y, (ArgandByteView){name.data + letter, 1}, 1, ink->role[ARGAND_PAGE_C], none);
        hit(ink, x, y, n, 1, PICKER_HIT_TAB, i);
        x += n + (narrow ? 0 : 1);
    }
}

/* The color now and as it was, over two rows or one, then what a screen makes of it, where `rows` has room. */
static void paint_compare(Ink *ink, int x, int y, int w, int rows)
{
    ArgandColorPicker *p = ink->p;
    const bool out = argand_picker_outside(p->color);
    int a, b;
    const ArgandByteView now = argand_picker_word(p, ARGAND_COLOR_WORD_NOW, 3, &a), was = argand_picker_word(p, ARGAND_COLOR_WORD_WAS, 3, &b);
    a = a > 3 ? a : 3;
    b = b > 3 ? b : 3;
    const int sw = (w - 4 - a - b) / 2, sh = rows < 2 || (out && rows < 4) ? 1 : 2, second = x + a + 1 + sw + 2;
    write_most(ink, x, y, now, ink->role[ARGAND_PAGE_DIM], a);
    swatch(ink, x + a + 1, y, sw, sh, with_alpha(p, p->color));
    write_most(ink, second, y, was, ink->role[ARGAND_PAGE_DIM], b);
    if (p->had) swatch(ink, second + b + 1, y, sw, sh, with_alpha(p, p->before));
    else write_word(ink, second + b + 1, y, ARGAND_COLOR_WORD_NOT_SET, ink->role[ARGAND_PAGE_DIM], sw);
    if (out && rows > 1) {
        char text[160], digits[12];
        if (rows < 4) {
            const int n = write_word(ink, x, y + 1, ARGAND_COLOR_WORD_OUTSIDE_NEAREST, ink->role[ARGAND_PAGE_WARN], w);
            hit(ink, x, y + 1, n + 4, 1, PICKER_HIT_NEAREST, 0);
            return;
        }
        const ArgandRgba near = argand_picker_shown(argand_picker_nearest(p->color), ARGAND_GAMUT_CLIP);
        const ArgandByteView first[] = {argand_picker_word(p, ARGAND_COLOR_WORD_OUTSIDE, w, NULL), view(" "), hex_text(argand_picker_shown(p->color, p->options.gamut), digits)};
        write_most(ink, x, y + 2, join(text, sizeof text, first, 3), ink->role[ARGAND_PAGE_WARN], w);
        const ArgandByteView then[] = {argand_picker_word(p, ARGAND_COLOR_WORD_NEAREST, w, NULL), view(" "), hex_text(near, digits)};
        const int n = write_most(ink, x, y + 3, join(text, sizeof text, then, 3), ink->role[ARGAND_PAGE_TEXT], w);
        fill(ink, x + n + 1, y + 3, 3, 1, near);
        hit(ink, x, y + 3, n + 4, 1, PICKER_HIT_NEAREST, 0);
    } else if (p->options.few_colors && rows > 2) write_word(ink, x, y + 2, ARGAND_COLOR_WORD_FEWER, ink->role[ARGAND_PAGE_DIM], w);
}

static void paint_hint(Ink *ink, int x, int y, int w)
{
    ArgandColorPicker *p = ink->p;
    if (p->said[0]) { write_most(ink, x, y, view(p->said), ink->role[p->warned ? ARGAND_PAGE_WARN : ARGAND_PAGE_TEXT], w); return; }
    write_word(ink, x, y, p->part == PICKER_MATCH ? ARGAND_COLOR_WORD_HINT_MATCHES : p->part == PICKER_PALETTE ? ARGAND_COLOR_WORD_HINT_PALETTES :
               argand_picker_palettes_shown(p) ? ARGAND_COLOR_WORD_HINT_SWATCHES : ARGAND_COLOR_WORD_HINT, ink->role[ARGAND_PAGE_DIM], w);
}

static bool has(const ArgandColorPicker *p, uint32_t part) { return (p->options.parts & part) != 0; }

/* What is under the tabs, in two columns: the field on the left, what is now, the tracks and the entry on the right. */
static void paint_two(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    const bool entry = has(p, ARGAND_COLOR_PICKER_ENTRY), alpha = has(p, ARGAND_COLOR_PICKER_ALPHA);
    if (argand_picker_palettes_shown(p)) {
        const int foot = (alpha ? 2 : 0) + (entry ? 1 : 0);
        paint_palette_tab(ink, x, y, w, h - foot);
        if (alpha) paint_track(ink, x, y + h - foot, w, ALPHA, false);
        if (entry) paint_entry(ink, x, y + h - 1, w);
        return;
    }
    const int count = has(p, ARGAND_COLOR_PICKER_TRACKS) ? (int)argand_color_channel_count(p->color.space) : 0, rows = count + (alpha ? 1 : 0);
    const bool field = has(p, ARGAND_COLOR_PICKER_FIELD) && argand_picker_has_field(p), right = rows || entry || has(p, ARGAND_COLOR_PICKER_COMPARE);
    int fw = 0;
    if (field) {
        fw = right ? w * 47 / 100 : w;
        if (fw > 3 && h > 2) {
            paint_area(ink, x, y, fw, h - 1);
            caption(ink, x, y + h - 1, fw);
        }
        fw += 3;
    }
    if (!right) return;
    const int rx = x + fw, rw = w - fw, left = h - (entry ? 1 : 0), compare = has(p, ARGAND_COLOR_PICKER_COMPARE) ? 1 : 0;
    /* A row for each channel, with air between them where there is room, and on one line where there is little. Over
     * them the color now and as it was. */
    const int pitch = left - 4 * compare >= rows * 3 ? 3 : left - 2 * compare >= rows * 2 || rw < 40 ? 2 : 1;
    const int spare = left - rows * pitch, head = !compare ? 0 : spare >= 4 ? 4 : spare < 2 ? 2 : spare;
    if (compare) paint_compare(ink, rx, y, rw, head);
    for (int k = 0; k < count; ++k) paint_track(ink, rx, y + head + k * pitch, rw, k, pitch == 1);
    if (alpha) paint_track(ink, rx, y + head + count * pitch, rw, ALPHA, pitch == 1);
    if (entry) paint_entry(ink, rx, y + h - 1, rw);
}

/* The same in one column, for as many of the parts as there are rows: the field gives way first to one-line tracks. */
static void paint_one(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    const bool palettes = argand_picker_palettes_shown(p), entry = has(p, ARGAND_COLOR_PICKER_ENTRY), alpha = has(p, ARGAND_COLOR_PICKER_ALPHA);
    const int count = !palettes && has(p, ARGAND_COLOR_PICKER_TRACKS) ? (int)argand_color_channel_count(p->color.space) : 0, rows = count + (alpha ? 1 : 0);
    int compare = has(p, ARGAND_COLOR_PICKER_COMPARE) ? h >= 18 ? 2 : 1 : 0;
    const bool field = palettes || (has(p, ARGAND_COLOR_PICKER_FIELD) && argand_picker_has_field(p));
    const int rest = h - (compare ? compare + (h >= 18) : 0) - (entry ? 1 : 0), pitch = w < 28 || rest - rows * 2 >= (field ? 5 : 0) ? 2 : 1;
    if (compare && h < rows * pitch + (entry ? 1 : 0) + 1) compare = 0;
    if (compare) { paint_compare(ink, x, y, w, compare); y += compare + (h >= 18); h -= compare + (h >= 18); }
    int area = h - rows * pitch - (entry ? 1 : 0);
    if (field && area >= 3) {
        if (palettes) paint_palette_tab(ink, x, y, w, area);
        else {
            /* No higher than it is wide, as it is seen. */
            if (area - 1 > w / 2 + 1) area = w / 2 + 2;
            paint_area(ink, x, y, w, area - 1);
            caption(ink, x, y + area - 1, w);
        }
        y += area;
    }
    for (int k = 0; k < count; ++k) paint_track(ink, x, y + k * pitch, w, k, pitch == 1);
    if (alpha) paint_track(ink, x, y + count * pitch, w, ALPHA, pitch == 1);
    if (entry) paint_entry(ink, x, y + rows * pitch, w);
}

static void paint_sheet(Ink *ink, int bx, int by, int bw, int bh)
{
    ArgandColorPicker *p = ink->p;
    const bool dialog = p->options.dialog, hints = has(p, ARGAND_COLOR_PICKER_HINTS), row = has(p, ARGAND_COLOR_PICKER_SPACES) && p->tab_count > 1;
    const int x = dialog ? bx + 3 : bx, w = dialog ? bw - 6 : bw;
    int y = by, foot = by + bh;
    if (dialog) {
        /* What it is for, and the two ways out: in fewer words where they would stand on it. */
        int kw, pw, tw;
        const ArgandByteView title = argand_picker_word(p, ARGAND_COLOR_WORD_TITLE, w / 3, &tw);
        const int named = p->options.title ? argand_picker_columns(view(p->options.title)) : 0;
        const int each = (w - 2 * tw - (named ? 2 + (named < 16 ? named : 16) : 0) - 2) / 2 - 2;
        const ArgandByteView keep = argand_picker_word(p, ARGAND_COLOR_WORD_KEEP, each, &kw), back = argand_picker_word(p, ARGAND_COLOR_WORD_BACK, each, &pw);
        kw += 2;
        pw += 2;
        const int tx = x + write_spaced(ink, x, by + 1, title, ink->role[ARGAND_PAGE_DIM], w - kw - pw - 2, 1) + 2;
        if (p->options.title) write_most(ink, tx, by + 1, view(p->options.title), ink->role[ARGAND_PAGE_BRIGHT], x + w - kw - pw - 3 - tx);
        fill(ink, x + w - kw - pw - 1, by + 1, kw, 1, ink->role[ARGAND_PAGE_LINE]);
        write_most(ink, x + w - kw - pw, by + 1, keep, ink->role[ARGAND_PAGE_TEXT], kw);
        hit(ink, x + w - kw - pw - 1, by + 1, kw, 1, PICKER_HIT_KEEP, 0);
        fill(ink, x + w - pw, by + 1, pw, 1, ink->role[ARGAND_PAGE_LINE]);
        write_most(ink, x + w - pw + 1, by + 1, back, ink->role[ARGAND_PAGE_TEXT], pw);
        hit(ink, x + w - pw, by + 1, pw, 1, PICKER_HIT_BACK, 0);
        y = by + 2;
        foot = by + bh - 1;
    }
    if (row) paint_tabs(ink, x, y, w);
    y = dialog ? by + (bh < 22 ? 3 : 4) : y + (row ? bh < 16 ? 1 : 2 : 0);
    if (hints && (dialog || bh >= 12)) paint_hint(ink, x, --foot, w);
    if (dialog || hints) --foot;
    int h = foot - y;
    const bool column = p->options.form == ARGAND_COLOR_PICKER_COLUMN || w < 44;
    if (has(p, ARGAND_COLOR_PICKER_MATCHES)) {
        if (column) {
            if (h >= 14) { paint_matches_row(ink, x, foot - 2, w); h -= 3; }
        } else if (h >= 9) {
            /* They stand under the rest, across the sheet. */
            const int tall = h >= 26 ? 2 : 1;
            paint_matches(ink, x, y + h - 1 - tall, w, tall);
            h -= 1 + tall + (h >= 20 ? 1 : 0);
        }
    }
    if (column) paint_one(ink, x, y, w, h);
    else paint_two(ink, x, y, w, h);
}

/* A row for each channel: the color, its digits where there is room, the name, the track and the number. A strip with
 * fewer rows than channels shows the ones round the one in use. */
static void paint_strip(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    const int count = has(p, ARGAND_COLOR_PICKER_TRACKS) ? (int)argand_color_channel_count(p->color.space) : 0;
    const bool alpha = has(p, ARGAND_COLOR_PICKER_ALPHA) && !p->options.opaque, entry = has(p, ARGAND_COLOR_PICKER_ENTRY) && w >= 34;
    const int rows = count + (alpha ? 1 : 0), at = p->part == PICKER_ALPHA ? count : p->part >= PICKER_CHANNEL && p->part < PICKER_CHANNEL + count ? p->part - PICKER_CHANNEL : -1;
    /* Out of focus a single row is the hue's, which says most. */
    int first = at >= 0 ? at : p->color.space == ARGAND_COLOR_OKLCH ? 2 : 0;
    if (first > rows - h) first = rows > h ? rows - h : 0;
    const int digits = entry ? 12 : 0, left = x + 5 + digits, tall = h < rows || !rows ? h : rows;
    if (focus(ink, PICKER_ENTRY)) mark(ink, x, y);
    swatch(ink, x + 1, y, 3, tall, with_alpha(p, p->color));
    if (entry) {
        digits_at(ink, x + 5, y, 10);
        hit(ink, x + 1, y, 14, 1, PICKER_HIT_ENTRY, 0);
    }
    for (int k = 0; k < tall && first + k < rows; ++k) {
        const int channel = first + k < count ? first + k : ALPHA, name = w - digits >= 40 ? 11 : 0;
        const bool on = focus(ink, PICKER_CHANNEL + channel);
        ArgandColorChannel of = {.name = NULL};
        if (channel != ALPHA) (void)argand_color_channel(p->color.space, (uint32_t)channel, &of);
        if (on) mark(ink, left, y + k);
        if (name && of.name) write_most(ink, left + 2, y + k, view(of.name), ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], name - 1);
        else if (name) write_word(ink, left + 2, y + k, ARGAND_COLOR_WORD_ALPHA, ink->role[on ? ARGAND_PAGE_BRIGHT : ARGAND_PAGE_TEXT], name - 1);
        hit(ink, left, y + k, x + w - left, 1, PICKER_HIT_VALUE, channel);
        track_cells(ink, left + 2 + name, y + k, x + w - 8 - (left + 2 + name), 1, channel);
        value_at(ink, x + w, y + k, channel);
        shown_part(ink, PICKER_CHANNEL + channel);
    }
    /* Every channel can be gone to, though one row shows one of them. */
    for (int k = 0; k < rows; ++k) shown_part(ink, k < count ? PICKER_CHANNEL + k : PICKER_ALPHA);
}

/* ---- frames ---------------------------------------------------------- */

/* A rounded frame whose line goes from one accent to another, over a cleared ground. */
static void paint_frame(Ink *ink, int x, int y, int w, int h)
{
    const ArgandColor from = argand_color_from_rgba(ink->role[ARGAND_PAGE_C]), to = argand_color_from_rgba(ink->role[ARGAND_PAGE_B]);
    const ArgandColorInterpolation how = {.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_CLIP};
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i)
            if (x + i >= ink->x0 && x + i < ink->x1 && y + j >= ink->y0 && y + j < ink->y1) note(ink, argand_paint_erase_glyph(ink->paint, (ArgandCellPoint){x + i, y + j}));
    fill(ink, x, y, w, h, ink->role[ARGAND_PAGE_RAISED]);
    if (w < 2 || h < 2) return;
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; i += j == 0 || j == h - 1 ? 1 : w - 1) {
            ArgandColor mixed = from;
            (void)argand_color_mix(from, to, (double)(i + 2 * j) / (w - 1 + 2 * (h - 1)), how, &mixed);
            const bool top = j == 0, foot = j == h - 1, left = i == 0, right = i == w - 1;
            glyph(ink, x + i, y + j, top && left ? "\xe2\x95\xad" : top && right ? "\xe2\x95\xae" : foot && left ? "\xe2\x95\xb0" : foot && right ? "\xe2\x95\xaf" : top || foot ? "\xe2\x94\x80" : "\xe2\x94\x82",
                  argand_picker_shown(mixed, ARGAND_GAMUT_CLIP), none);
        }
}

ArgandCellSize argand_color_picker_preferred(const ArgandColorPicker *p)
{
    if (!p) return (ArgandCellSize){0, 0};
    const uint32_t rows = argand_color_channel_count(p->color.space) + (has(p, ARGAND_COLOR_PICKER_ALPHA) && !p->options.opaque ? 1 : 0);
    PickerPalette palette;
    switch (p->options.form) {
    case ARGAND_COLOR_PICKER_COLUMN: return p->options.dialog ? (ArgandCellSize){40, 34} : (ArgandCellSize){34, 30};
    case ARGAND_COLOR_PICKER_STRIP: return (ArgandCellSize){64, has(p, ARGAND_COLOR_PICKER_TRACKS) ? rows : 1};
    case ARGAND_COLOR_PICKER_FIELD_ONLY: return (ArgandCellSize){32, 12};
    case ARGAND_COLOR_PICKER_WHEEL_ONLY: return (ArgandCellSize){32, 16};
    case ARGAND_COLOR_PICKER_TRACK_ONLY: return (ArgandCellSize){32, 1};
    case ARGAND_COLOR_PICKER_SWATCHES_ONLY: return (ArgandCellSize){argand_picker_palette(p, p->palette, &palette) ? (uint32_t)palette.count * 3 : 1, 1};
    default: return p->options.dialog ? (ArgandCellSize){96, 33} : (ArgandCellSize){90, 28};
    }
}

/* One piece alone: the swatches as even cells over the whole place. */
/* How many stand side by side so that each comes nearest to a square, a cell being twice as high as it is wide, and
 * without empty places unless that makes them less than half as large. */
static int squarest(int count, int w, int h)
{
    const int first = (count + h - 1) / h < w ? (count + h - 1) / h : w;
    int best[2] = {first, first}, most[2] = {0, 0};
    for (int a = first; a <= count && a <= w; ++a) {
        const int rows = (count + a - 1) / a, high = 2 * h / rows, least = w / a < high ? w / a : high;
        for (int full = count % a == 0; full >= 0; --full) if (least >= most[full]) { best[full] = a; most[full] = least; }
    }
    return 2 * most[1] >= most[0] ? best[1] : best[0];
}

static void paint_grid(Ink *ink, int x, int y, int w, int h)
{
    ArgandColorPicker *p = ink->p;
    PickerPalette palette;
    if (!argand_picker_palette(p, p->palette, &palette)) return;
    const int count = palette.count, across = squarest(count, w, h);
    p->across = across;
    shown_part(ink, PICKER_SWATCHES);
    for (int k = 0; k < count; ++k) {
        const int i = k % across, j = k / across, cx = x + i * w / across, cw = x + (i + 1) * w / across - cx, rows = (count + across - 1) / across;
        const int cy = y + j * h / rows, ch = y + (j + 1) * h / rows - cy;
        const ArgandRgba color = argand_picker_palette_color(&palette, k);
        if (ch < 1) continue;
        swatch(ink, cx, cy, cw, ch, color);
        if (focus(ink, PICKER_SWATCHES) && p->swatch == k) glyph(ink, cx + (cw - 1) / 2, cy + (ch - 1) / 2, "\xe2\x97\x8f", on_color(color), none);
        hit(ink, cx, cy, cw, ch, PICKER_HIT_SWATCH, k);
    }
}

ArgandResult argand_color_picker_paint(ArgandColorPicker *p, ArgandPaintContext *paint, ArgandCellRect area, bool focused)
{
    if (!p || !paint || area.size.columns > 4096 || area.size.rows > 4096) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int x = area.origin.x, y = area.origin.y, w = (int)area.size.columns, h = (int)area.size.rows;
    Ink ink = {.paint = paint, .p = p, .role = p->role, .x0 = x, .y0 = y, .x1 = x + w, .y1 = y + h, .focused = focused};
    if (clip.origin.x > ink.x0) ink.x0 = clip.origin.x;
    if (clip.origin.y > ink.y0) ink.y0 = clip.origin.y;
    if (clip.origin.x + (int)clip.size.columns < ink.x1) ink.x1 = clip.origin.x + (int)clip.size.columns;
    if (clip.origin.y + (int)clip.size.rows < ink.y1) ink.y1 = clip.origin.y + (int)clip.size.rows;
    p->hit_count = 0;
    p->painted = 0;
    ++p->paints;
    if (w < 1 || h < 1) return ARGAND_RESULT_OK;
    hit(&ink, x, y, w, h, PICKER_HIT_BOX, 0);
    if (p->options.dialog && p->options.form <= ARGAND_COLOR_PICKER_COLUMN) paint_frame(&ink, x, y, w, h);
    switch (p->options.form) {
    case ARGAND_COLOR_PICKER_STRIP: paint_strip(&ink, x, y, w, h); break;
    case ARGAND_COLOR_PICKER_FIELD_ONLY: if (argand_picker_has_field(p)) paint_area(&ink, x, y, w, h); break;
    case ARGAND_COLOR_PICKER_WHEEL_ONLY: paint_area(&ink, x, y, w, h); break;
    case ARGAND_COLOR_PICKER_TRACK_ONLY:
        if (p->options.channel == ALPHA || p->options.channel < argand_color_channel_count(p->color.space)) track_cells(&ink, x, y, w, h, (int)p->options.channel);
        shown_part(&ink, PICKER_CHANNEL + (int)p->options.channel);
        break;
    case ARGAND_COLOR_PICKER_SWATCHES_ONLY: paint_grid(&ink, x, y, w, h); break;
    default: paint_sheet(&ink, x, y, w, h); break;
    }
    return ink.result;
}
