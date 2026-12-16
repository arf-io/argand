/* What a color picker knows: its words, its palettes, where a value stands on a track or a wheel, what a screen shows
 * of a color, and the colors that go with one. Nothing here draws or listens. */
#include "color_picker_internal.h"
#include "argand_math.h"

#include <argand/text.h>

#include <math.h>
#include <string.h>

/* ---- words ----------------------------------------------------------- */

static const char *const stock_words[ARGAND_COLOR_WORDS] = {
    [ARGAND_COLOR_WORD_TITLE] = "COLOR", [ARGAND_COLOR_WORD_KEEP] = "enter: keep\nkeep", [ARGAND_COLOR_WORD_BACK] = "esc: put back\nback",
    [ARGAND_COLOR_WORD_NOW] = "now", [ARGAND_COLOR_WORD_WAS] = "was", [ARGAND_COLOR_WORD_NOT_SET] = "not set",
    [ARGAND_COLOR_WORD_HEX] = "hex", [ARGAND_COLOR_WORD_ALPHA] = "alpha", [ARGAND_COLOR_WORD_SOLID] = "always 1 here",
    [ARGAND_COLOR_WORD_OUTSIDE] = "outside sRGB, shown as", [ARGAND_COLOR_WORD_NEAREST] = "n: take the nearest,",
    [ARGAND_COLOR_WORD_OUTSIDE_NEAREST] = "outside sRGB, n: nearest\nn: nearest", [ARGAND_COLOR_WORD_FEWER] = "this terminal shows fewer colors\nfewer colors here",
    [ARGAND_COLOR_WORD_PALETTES] = "palettes", [ARGAND_COLOR_WORD_COLORS_OF] = "The colors of", [ARGAND_COLOR_WORD_TAKE] = "Click one to take it.",
    [ARGAND_COLOR_WORD_GIVE] = "u: use this palette", [ARGAND_COLOR_WORD_GIVEN] = "the palette in use", [ARGAND_COLOR_WORD_CANNOT_GIVE] = "cannot be used here.",
    [ARGAND_COLOR_WORD_COMPLEMENT] = "complement\nopposite", [ARGAND_COLOR_WORD_SPLIT] = "split complement\nsplit", [ARGAND_COLOR_WORD_TRIAD] = "triad",
    [ARGAND_COLOR_WORD_NEIGHBORS] = "neighbors\nnear", [ARGAND_COLOR_WORD_LIGHTER] = "lighter\nlight", [ARGAND_COLOR_WORD_DARKER] = "darker\ndark",
    [ARGAND_COLOR_WORD_TEXT] = "text on it\ntext", [ARGAND_COLOR_WORD_MATCHES] = "goes with it", [ARGAND_COLOR_WORD_GREY] = "a grey goes with every hue\na grey: every hue goes",
    [ARGAND_COLOR_WORD_ACROSS] = "across", [ARGAND_COLOR_WORD_UP] = "up", [ARGAND_COLOR_WORD_ROUND] = "round", [ARGAND_COLOR_WORD_OUTWARD] = "outward",
    [ARGAND_COLOR_WORD_BAD_COLOR] = "Type #rrggbb, or a space and its channels: oklch 0.7 0.12 250.", [ARGAND_COLOR_WORD_BAD_NUMBER] = "takes a number.",
    [ARGAND_COLOR_WORD_COPIED] = "Copied",
    [ARGAND_COLOR_WORD_HINT] = "arrows move, shift far, alt fine \xc2\xb7 tab: next part \xc2\xb7 #: type it \xc2\xb7 m: what goes with it\n"
                           "arrows, shift far \xc2\xb7 tab: next part \xc2\xb7 #: type it \xc2\xb7 m: what goes with it\n"
                           "tab: next part \xc2\xb7 #: type it \xc2\xb7 m: what goes with it\ntab: next part \xc2\xb7 #: type it",
    [ARGAND_COLOR_WORD_HINT_MATCHES] = "arrows, then space or a click: take it \xc2\xb7 ctrl+c or right-click: copy\narrows, then space or a click: take it\narrows, then space",
    [ARGAND_COLOR_WORD_HINT_PALETTES] = "up and down: another palette \xc2\xb7 right: its colors\nup and down: another palette",
    [ARGAND_COLOR_WORD_HINT_SWATCHES] = "arrows, then space or a click: take a color \xc2\xb7 left: the palettes\narrows, then space or a click: take a color\narrows, then space",
};

const char *argand_color_picker_word(ArgandColorPickerWord word) { return word >= 0 && word < ARGAND_COLOR_WORDS ? stock_words[word] : NULL; }

int argand_picker_columns(ArgandByteView text)
{
    ArgandGraphemeIterator it;
    int total = 0;
    if (!text.count || argand_grapheme_iterator_init(&it, text) != ARGAND_RESULT_OK) return 0;
    for (;;) {
        ArgandByteSpan span;
        bool there = false;
        if (argand_grapheme_iterator_next(&it, &span, &there) != ARGAND_RESULT_OK || !there) return total;
        ArgandGlyphMetrics metrics = {0};
        if (argand_glyph_measure((ArgandByteView){text.data + span.begin, span.end - span.begin}, (ArgandWidthPolicy){ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, &metrics) == ARGAND_RESULT_OK) total += metrics.columns;
    }
}

ArgandByteView argand_picker_word(const ArgandColorPicker *p, ArgandColorPickerWord word, int room, int *columns)
{
    const char *at = p->words[word] ? p->words[word] : stock_words[word];
    for (;;) {
        const char *end = strchr(at, '\n');
        const ArgandByteView one = {at, end ? (size_t)(end - at) : strlen(at)};
        const int wide = argand_picker_columns(one);
        if (wide <= room || !end) { if (columns) *columns = wide; return one; }
        at = end + 1;
    }
}

/* ---- what a screen shows --------------------------------------------- */

static bool perceptual(ArgandColorSpace space) { return space == ARGAND_COLOR_OKLAB || space == ARGAND_COLOR_OKLCH; }

ArgandRgba argand_picker_shown(ArgandColor color, ArgandGamutPolicy gamut)
{
    ArgandRgba out = {0, 0, 0, 255};
    color.alpha = 1.0;
    (void)argand_color_to_rgba(color, gamut, &out);
    return out;
}

bool argand_picker_in_gamut(ArgandColor color, ArgandRgba *shown)
{
    ArgandColor linear;
    color.alpha = 1.0;
    const bool in = !perceptual(color.space) || argand_color_convert(color, ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_REJECT, &linear) == ARGAND_RESULT_OK;
    if (shown) *shown = argand_picker_shown(in && perceptual(color.space) ? linear : color, ARGAND_GAMUT_CLIP);
    return in;
}

/* A color on the very edge is written to four places, which may fall a hair outside: what is shown is then that color,
 * and it is not marked. */
bool argand_picker_outside(ArgandColor color)
{
    color.alpha = 1.0;
    if (argand_picker_in_gamut(color, NULL)) return false;
    ArgandColor lab, rgb, back;
    if (argand_color_convert(color, ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &lab) != ARGAND_RESULT_OK || argand_color_convert(color, ARGAND_COLOR_SRGB, ARGAND_GAMUT_CLIP, &rgb) != ARGAND_RESULT_OK ||
        argand_color_convert(rgb, ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &back) != ARGAND_RESULT_OK) return true;
    double far = 0;
    for (int k = 0; k < 3; ++k) far += (lab.channel[k] - back.channel[k]) * (lab.channel[k] - back.channel[k]);
    return sqrt(far) > 0.003;
}

bool argand_picker_to(ArgandColor *color, ArgandColorSpace space, ArgandGamutPolicy gamut)
{
    ArgandColor out;
    if (color->space == space) return true;
    if (argand_color_convert(*color, space, gamut, &out) != ARGAND_RESULT_OK) return false;
    *color = out;
    return true;
}

/* The same lightness and hue with less chroma. */
ArgandColor argand_picker_nearest(ArgandColor color)
{
    ArgandColor rgb, out = color;
    if (argand_color_convert(color, ARGAND_COLOR_SRGB, ARGAND_GAMUT_REDUCE_CHROMA, &rgb) == ARGAND_RESULT_OK) {
        out = rgb;
        (void)argand_picker_to(&out, color.space, ARGAND_GAMUT_CLIP);
    }
    return out;
}

bool argand_picker_same(ArgandColor a, ArgandColor b)
{
    return a.space == b.space && a.channel[0] == b.channel[0] && a.channel[1] == b.channel[1] && a.channel[2] == b.channel[2] &&
           (a.space != ARGAND_COLOR_CMYK || a.channel[3] == b.channel[3]);
}

/* ---- places ---------------------------------------------------------- */

PickerAxes argand_picker_axes(ArgandColorSpace space)
{
    switch (space) {
    case ARGAND_COLOR_HSL: case ARGAND_COLOR_HSV: case ARGAND_COLOR_OKLAB: return (PickerAxes){1, 2, 0};
    case ARGAND_COLOR_OKLCH: return (PickerAxes){1, 0, 2};
    default: return (PickerAxes){-1, -1, -1};
    }
}

void argand_picker_range(ArgandColorSpace space, int channel, double *low, double *high)
{
    ArgandColorChannel of = {.low = 0, .high = 1};
    if (channel != ALPHA) (void)argand_color_channel(space, (uint32_t)channel, &of);
    *low = of.low;
    *high = of.high;
}

static double clamp(double value, double low, double high) { return value < low ? low : value > high ? high : value; }

int argand_picker_knob(ArgandColorSpace space, int channel, double value, int width)
{
    double low, high;
    argand_picker_range(space, channel, &low, &high);
    return width < 2 ? 0 : (int)(clamp((value - low) / (high - low), 0, 1) * (width - 1) + 0.5);
}

/* The largest of 1, 2 and 5 times a power of ten that is no more than value. */
static double round_step(double value)
{
    double power = 1;
    while (power > value) power /= 10;
    while (power * 10 <= value * (1 + 1e-9)) power *= 10;
    const double lead = value / power * (1 + 1e-9);
    return (lead >= 5 ? 5 : lead >= 2 ? 2 : 1) * power;
}

double argand_picker_value(ArgandColorSpace space, int channel, int cell, int width)
{
    double low, high;
    argand_picker_range(space, channel, &low, &high);
    if (width < 2) return (low + high) / 2;
    /* The ends are the limits themselves; between them, a round number in the cell. */
    if (cell <= 0) return low;
    if (cell >= width - 1) return high;
    const double part = (high - low) / (width - 1), step = round_step(part / 2);
    /* What a step of ten thousandths gives is written to as many places. */
    const double value = floor((low + cell * part) / step + 0.5) * step;
    return clamp(floor(value * 1e6 + 0.5) / 1e6, low, high);
}

/* A cell is twice as high as it is wide: the disc is as wide as it can be in both. */
static double radius(int w, int h) { return (w < 2 * h ? w : 2 * h) / 2.0; }

PickerPolar argand_picker_polar(ArgandPoint at, int w, int h)
{
    const double r = radius(w, h), x = (at.x - w / 2.0) / r, y = (h / 2.0 - at.y) * 2 / r;
    double hue = argand_atan2(y, x) * (180 / 3.14159265358979323846);
    if (hue < 0) hue += 360;
    return (PickerPolar){hue, sqrt(x * x + y * y)};
}

ArgandPoint argand_picker_polar_point(PickerPolar polar, int w, int h)
{
    const double r = radius(w, h) * polar.out, angle = polar.hue * (3.14159265358979323846 / 180);
    return (ArgandPoint){w / 2.0 + r * argand_cos(angle), h / 2.0 - r * argand_sin(angle) / 2};
}

/* OKLab has its wheel in OKLCH, and the spaces without a hue have that of HSV. */
static ArgandColorSpace wheel_space(ArgandColorSpace space)
{
    return perceptual(space) ? ARGAND_COLOR_OKLCH : space == ARGAND_COLOR_HSL ? ARGAND_COLOR_HSL : ARGAND_COLOR_HSV;
}

PickerPolar argand_picker_polar_of(ArgandColor color)
{
    (void)argand_picker_to(&color, wheel_space(color.space), ARGAND_GAMUT_CLIP);
    const bool ok = color.space == ARGAND_COLOR_OKLCH;
    double low, high;
    argand_picker_range(color.space, 1, &low, &high);
    const double hue = color.channel[ok ? 2 : 0];
    return (PickerPolar){hue - floor(hue / 360) * 360, clamp(color.channel[1] / high, 0, 1)};
}

ArgandColor argand_picker_polar_color(ArgandColor base, PickerPolar polar)
{
    const ArgandColorSpace space = base.space;
    (void)argand_picker_to(&base, wheel_space(space), ARGAND_GAMUT_CLIP);
    double low, high;
    argand_picker_range(base.space, 1, &low, &high);
    base.channel[base.space == ARGAND_COLOR_OKLCH ? 2 : 0] = polar.hue;
    base.channel[1] = clamp(polar.out, 0, 1) * high;
    (void)argand_picker_to(&base, space, ARGAND_GAMUT_CLIP);
    return base;
}

/* ---- palettes -------------------------------------------------------- */

enum { PALETTE_COLORS = 256 };

static size_t set_count(const ArgandColorPicker *p, uint32_t set)
{
    const uint32_t sets = p->options.palette_sets ? p->options.palette_sets : 7;
    return !(sets & set) ? 0 : set == ARGAND_COLOR_PICKER_OWN ? p->options.palette_count : set == ARGAND_COLOR_PICKER_PAGES ? argand_page_palette_count() : argand_shipped_palette_count();
}

size_t argand_color_picker_palette_count(const ArgandColorPicker *p)
{
    return p ? set_count(p, ARGAND_COLOR_PICKER_OWN) + set_count(p, ARGAND_COLOR_PICKER_PAGES) + set_count(p, ARGAND_COLOR_PICKER_SHIPPED) : 0;
}

bool argand_picker_palette(const ArgandColorPicker *p, size_t index, PickerPalette *out)
{
    memset(out, 0, sizeof *out);
    for (uint32_t set = 1; set <= ARGAND_COLOR_PICKER_SHIPPED; set *= 2) {
        const size_t count = set_count(p, set);
        if (index >= count) { index -= count; continue; }
        out->set = set;
        if (set == ARGAND_COLOR_PICKER_PAGES) {
            out->roles = argand_page_palette_get(index, &out->page) == ARGAND_RESULT_OK;
            out->count = ARGAND_PAGE_ROLES;
            return out->roles;
        }
        if (set == ARGAND_COLOR_PICKER_OWN) out->named = p->own[index];
        else if (argand_shipped_palette_get(index, &out->named) != ARGAND_RESULT_OK) return false;
        out->count = (int)(out->named.colors.count < PALETTE_COLORS ? out->named.colors.count : PALETTE_COLORS) + (out->named.background.alpha ? 1 : 0) + (out->named.ink.alpha ? 1 : 0);
        return true;
    }
    return false;
}

ArgandRgba argand_picker_palette_color(const PickerPalette *palette, int index)
{
    if (palette->roles) return palette->page.roles[index];
    const int own = (int)(palette->named.colors.count < PALETTE_COLORS ? palette->named.colors.count : PALETTE_COLORS);
    return index < own ? palette->named.colors.colors[index] : index == own && palette->named.background.alpha ? palette->named.background : palette->named.ink;
}

const char *argand_picker_palette_called(const PickerPalette *palette, int index, char out[12])
{
    static const char *const accents[5] = {"accent a", "accent b", "accent c", "accent d", "accent e"};
    static const char digits[] = "0123456789abcdef";
    if (palette->roles) return index >= ARGAND_PAGE_A && index <= ARGAND_PAGE_E ? accents[index - ARGAND_PAGE_A] : index == ARGAND_PAGE_WARN ? "warning" : argand_page_role_name((ArgandPageRole)index);
    const int own = (int)(palette->named.colors.count < PALETTE_COLORS ? palette->named.colors.count : PALETTE_COLORS);
    if (index >= own) return index == own && palette->named.background.alpha ? "ground" : "text";
    const ArgandRgba color = palette->named.colors.colors[index];
    const uint8_t bytes[3] = {color.red, color.green, color.blue};
    out[0] = '#';
    for (int k = 0; k < 6; ++k) out[1 + k] = digits[k % 2 ? bytes[k / 2] & 15 : bytes[k / 2] >> 4];
    out[7] = 0;
    return out;
}

/* "Titanium", and of "Soft Gold / quiet money" the first half. */
ArgandByteView argand_picker_palette_name(const PickerPalette *palette)
{
    if (palette->roles) return (ArgandByteView){palette->page.title, strlen(palette->page.title)};
    ArgandByteView name = palette->named.name.count ? palette->named.name : palette->named.id;
    for (size_t k = 0; k + 2 < name.count; ++k)
        if (!memcmp(name.data + k, " / ", 3)) { name.count = k; break; }
    return name;
}

ArgandResult argand_color_picker_palette(const ArgandColorPicker *p, size_t index, ArgandPagePalette *page, ArgandByteView *name)
{
    PickerPalette palette;
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!argand_picker_palette(p, index, &palette)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (page && palette.roles) *page = palette.page;
    else if (page) {
        const ArgandResult result = argand_page_palette_make(palette.named.colors, palette.named.background, palette.named.ink, page);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (name) *name = argand_picker_palette_name(&palette);
    return ARGAND_RESULT_OK;
}

/* ---- the colors that go with it -------------------------------------- */

/* The word over each group, how wide it is drawn, and the colors in it. */
const struct PickerGroup argand_picker_groups[MATCH_GROUPS] = {
    {ARGAND_COLOR_WORD_COMPLEMENT, 10, 8, 0, 1}, {ARGAND_COLOR_WORD_SPLIT, 16, 7, 1, 2}, {ARGAND_COLOR_WORD_TRIAD, 7, 7, 3, 2}, {ARGAND_COLOR_WORD_NEIGHBORS, 10, 7, 5, 2},
    {ARGAND_COLOR_WORD_LIGHTER, 7, 5, MATCH_LIGHTER, 1}, {ARGAND_COLOR_WORD_DARKER, 6, 4, MATCH_DARKER, 1}, {ARGAND_COLOR_WORD_TEXT, 10, 8, MATCH_TEXT, 1},
};
/* How far round the hues each of the first seven is. */
static const double turns[MATCH_LIGHTER] = {180, 150, 210, 120, 240, -30, 30};

int argand_picker_match_group(int match)
{
    int at = 0;
    while (at + 1 < MATCH_GROUPS && match >= argand_picker_groups[at + 1].first) ++at;
    return at;
}

/* How much light a color gives, 0 to 1, and how far apart two are: 1 to 21. Text is read from 4.5. */
static double luminance(ArgandRgba color)
{
    ArgandColor linear;
    color.alpha = 255;
    if (argand_color_convert(argand_color_from_rgba(color), ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_CLIP, &linear) != ARGAND_RESULT_OK) return 0;
    return 0.2126 * linear.channel[0] + 0.7152 * linear.channel[1] + 0.0722 * linear.channel[2];
}

static double apart(ArgandRgba a, ArgandRgba b)
{
    const double x = luminance(a), y = luminance(b);
    return ((x > y ? x : y) + 0.05) / ((x > y ? y : x) + 0.05);
}

/* A text color for a ground: nearly white or nearly black with a little of its hue, whichever is further from it, and
 * white or black where that is not far enough. */
static ArgandColor text_for(ArgandColor ground, ArgandRgba on, double *far)
{
    ArgandColor best = ground;
    *far = 0;
    for (int plain = 0; plain < 2 && *far < 4.5; ++plain)
        for (int dark = 0; dark < 2; ++dark) {
            ArgandColor text = {.space = ARGAND_COLOR_OKLCH, .alpha = 1, .channel = {plain ? !dark : dark ? 0.2 : 0.97, 0, ground.channel[2], 0}};
            const double most = dark ? 0.04 : 0.02;
            if (!plain) text.channel[1] = ground.channel[1] < most ? ground.channel[1] : most;
            text = argand_picker_nearest(text);
            const double ratio = apart(argand_picker_shown(text, ARGAND_GAMUT_CLIP), on);
            if (ratio > *far) { *far = ratio; best = text; }
        }
    return best;
}

/* Worked out again only for another color. One of them taken leaves them as they are: they go with the color they were
 * made for, so another can be tried. */
void argand_picker_matches(ArgandColorPicker *p)
{
    if (!(p->match_kept && argand_picker_same(p->color, p->match_took))) p->match_kept = false;
    const ArgandColor of = p->match_kept ? p->match_of : p->color;
    if (p->match_known && argand_picker_same(of, p->match_of)) return;
    p->match_of = of;
    p->match_known = true;
    ArgandColor base = of;
    base.alpha = 1;
    (void)argand_picker_to(&base, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP);
    p->match_grey = base.channel[1] < 0.02;
    for (int k = 0; k < MATCH_TEXT; ++k) {
        ArgandColor one = base;
        if (k < MATCH_LIGHTER) {
            one.channel[2] += turns[k];
            one.channel[2] -= floor(one.channel[2] / 360.0) * 360.0;
        } else one.channel[0] = clamp(one.channel[0] + (k == MATCH_LIGHTER ? 0.1 : -0.1), 0, 1);
        p->match[k] = argand_picker_nearest(one);
    }
    p->match[MATCH_TEXT] = text_for(base, argand_picker_shown(of, p->options.gamut), &p->match_far);
    for (int k = 0; k < MATCHES; ++k) p->match_shown[k] = argand_picker_shown(p->match[k], ARGAND_GAMUT_CLIP);
}
