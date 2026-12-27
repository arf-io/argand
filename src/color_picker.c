/* A color picker as an object: its options, the color, and what a key, a press, the wheel or typed text does. It is
 * drawn by color_picker_paint.c, which leaves what can be pressed, and mounted by color_picker_view.c. */
#include "glyphs_internal.h"
#include "color_picker_internal.h"
#include "component_internal.h"
#include "heap_internal.h"

#include <argand/text.h>

#include <math.h>
#include <string.h>

/* ---- options --------------------------------------------------------- */

/* The tabs, OKLCH first, and the key of each. */
static const struct { ArgandColorSpace space; char key; } spaces[PICKER_SPACES] = {
    {ARGAND_COLOR_OKLCH, 'o'}, {ARGAND_COLOR_OKLAB, 'l'}, {ARGAND_COLOR_SRGB, 'r'}, {ARGAND_COLOR_LINEAR_SRGB, 'i'}, {ARGAND_COLOR_HSL, 'h'}, {ARGAND_COLOR_HSV, 'v'}, {ARGAND_COLOR_CMYK, 'c'},
};

static bool utf8(const char *text) { return !text || argand_utf8_validate((ArgandByteView){text, strlen(text)}, NULL) == ARGAND_RESULT_OK; }
static bool utf8_view(ArgandByteView text) { return !text.count || (text.data && argand_utf8_validate(text, NULL) == ARGAND_RESULT_OK); }

static bool options_valid(const ArgandColorPickerOptions *o)
{
    if (o->form < ARGAND_COLOR_PICKER_SHEET || o->form > ARGAND_COLOR_PICKER_SWATCHES_ONLY || o->parts > ARGAND_COLOR_PICKER_ALL || o->spaces >= 1u << PICKER_SPACES ||
        !argand_glyphs_whole(o->glyphs) || o->channel > ALPHA || o->palette_sets > 7 || o->give_sets > 7 ||
        (o->gamut != ARGAND_GAMUT_CLIP && o->gamut != ARGAND_GAMUT_REDUCE_CHROMA && o->gamut != ARGAND_GAMUT_DEFAULT) ||
        (o->palette_count && !o->palettes) || !utf8(o->title)) return false;
    if (o->palette_count > 4096) return false;
    for (size_t i = 0; i < o->palette_count; ++i) {
        const ArgandNamedPalette *p = &o->palettes[i];
        if (!p->colors.count || !p->colors.colors || p->colors.count > 4096 || !utf8_view(p->name) || !utf8_view(p->id)) return false;
    }
    for (int k = 0; o->words && k < ARGAND_COLOR_WORDS; ++k) if (!utf8(o->words[k])) return false;
    return true;
}

/* One block for every string and color of the options: measured with NULL, then written. */
static size_t copy_options(const ArgandColorPickerOptions *o, char *block, ArgandColorPicker *p)
{
    size_t at = 0;
#define TEXT(from, count, to) do { const size_t n_ = (count); if (block) { char *t_ = block + at; if (n_) memcpy(t_, (from), n_); t_[n_] = 0; to = t_; } at += n_ + 1; } while (0)
    const size_t palettes = o->palette_count * sizeof(ArgandNamedPalette);
    if (block) p->own = (ArgandNamedPalette *)(void *)block;
    at += palettes;
    for (size_t i = 0; i < o->palette_count; ++i) {
        const size_t bytes = o->palettes[i].colors.count * sizeof(ArgandRgba);
        if (block) {
            p->own[i] = o->palettes[i];
            p->own[i].group = p->own[i].note = (ArgandByteView){NULL, 0};
            memcpy(block + at, o->palettes[i].colors.colors, bytes);
            p->own[i].colors.colors = (const ArgandRgba *)(const void *)(block + at);
        }
        at += bytes;
    }
    for (size_t i = 0; i < o->palette_count; ++i) {
        TEXT(o->palettes[i].id.data, o->palettes[i].id.count, p->own[i].id.data);
        TEXT(o->palettes[i].name.data, o->palettes[i].name.count, p->own[i].name.data);
    }
    if (o->title) TEXT(o->title, strlen(o->title), p->options.title);
    for (int k = 0; o->words && k < ARGAND_COLOR_WORDS; ++k) if (o->words[k]) TEXT(o->words[k], strlen(o->words[k]), p->words[k]);
#undef TEXT
    return at;
}

static bool part_there(const ArgandColorPicker *p, int part);

static bool only(const ArgandColorPicker *p) { return p->options.form >= ARGAND_COLOR_PICKER_FIELD_ONLY; }
static bool has(const ArgandColorPicker *p, uint32_t part) { return (p->options.parts & part) != 0; }

/* The first part there is, beginning with the one that is the point of the form. */
static int first_part(const ArgandColorPicker *p)
{
    if (p->options.form == ARGAND_COLOR_PICKER_TRACK_ONLY) return PICKER_CHANNEL + (int)p->options.channel;
    if (p->options.form == ARGAND_COLOR_PICKER_STRIP && p->color.space == ARGAND_COLOR_OKLCH && part_there(p, PICKER_CHANNEL + 2)) return PICKER_CHANNEL + 2;
    if (argand_picker_palettes_shown(p)) return PICKER_SWATCHES;
    if (part_there(p, PICKER_FIELD)) return PICKER_FIELD;
    for (int part = PICKER_CHANNEL; part < PICKER_PARTS; ++part) if (part_there(p, part)) return part;
    return PICKER_TABS;
}

static int tab_of(const ArgandColorPicker *p, ArgandColorSpace space)
{
    for (int i = 0; i < p->tab_count; ++i) if (p->tabs[i] == (int)space) return i;
    return -1;
}

/* The color is in a space that is offered, and the tab is that of it. */
static void settle(ArgandColorPicker *p)
{
    if (p->options.opaque) p->color.alpha = 1;
    if (tab_of(p, p->color.space) < 0 && p->tabs[0] != PICKER_PALETTE_TAB) (void)argand_picker_to(&p->color, (ArgandColorSpace)p->tabs[0], p->options.gamut);
    if (p->tab >= p->tab_count || p->tabs[p->tab] != PICKER_PALETTE_TAB) {
        const int tab = tab_of(p, p->color.space);
        p->tab = tab < 0 ? 0 : tab;
    }
    const size_t count = argand_color_picker_palette_count(p);
    if (p->palette >= count) p->palette = count ? count - 1 : 0;
    PickerPalette shown;
    if (!count || !argand_picker_palette(p, p->palette, &shown)) p->swatch = 0;
    else if (p->swatch >= shown.count) p->swatch = shown.count - 1;
    if (!part_there(p, p->part)) p->part = first_part(p);
}

ArgandResult argand_color_picker_set_page(ArgandColorPicker *p, const ArgandPagePalette *page)
{
    ArgandPagePalette velvet;
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!page) { (void)argand_page_palette_get(0, &velvet); page = &velvet; }
    memcpy(p->role, page->roles, sizeof p->role);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_picker_configure(ArgandColorPicker *p, const ArgandColorPickerOptions *options)
{
    static const ArgandColorPickerOptions stock = {0};
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!options) options = &stock;
    if (!options_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColorPicker next = {.allocator = p->allocator, .options = *options};
    const size_t bytes = copy_options(options, NULL, &next);
    if (!(next.copied = argand_heap_alloc(&p->allocator, bytes + 1))) return ARGAND_RESULT_ALLOCATION_FAILED;
    next.options.title = NULL;
    (void)copy_options(options, next.copied, &next);
    ArgandColorPickerOptions *o = &next.options;
    if (!o->parts) o->parts = ARGAND_COLOR_PICKER_ALL;
    if (!o->spaces) o->spaces = (1u << PICKER_SPACES) - 1;
    if (!o->glyphs) o->glyphs = ARGAND_GLYPHS_FINEST;
    if (!o->give_sets) o->give_sets = 7;
    if (o->palette && o->form == ARGAND_COLOR_PICKER_SWATCHES_ONLY && o->palette >= argand_color_picker_palette_count(&next)) {
        argand_heap_free(&p->allocator, next.copied);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    (void)argand_color_picker_set_page(p, o->page);
    o->page = NULL;
    o->words = NULL;
    o->palettes = NULL;
    argand_heap_free(&p->allocator, p->copied);
    const bool first = !p->copied;
    if (o->form == ARGAND_COLOR_PICKER_SWATCHES_ONLY && (first || p->options.palette != o->palette || p->options.form != o->form)) p->palette = o->palette;
    if (p->options.gamut != o->gamut) p->match_known = false;
    p->copied = next.copied;
    p->own = next.own;
    p->options = next.options;
    memcpy(p->words, next.words, sizeof p->words);
    p->tab_count = 0;
    const bool palettes = has(p, ARGAND_COLOR_PICKER_PALETTES) && !only(p) && o->form != ARGAND_COLOR_PICKER_STRIP && argand_color_picker_palette_count(p);
    /* With nothing in it that shows a color space, there are the palettes alone. */
    if (!palettes || has(p, ARGAND_COLOR_PICKER_SPACES) || has(p, ARGAND_COLOR_PICKER_FIELD) || has(p, ARGAND_COLOR_PICKER_TRACKS))
        for (int i = 0; i < PICKER_SPACES; ++i) if (o->spaces & 1u << spaces[i].space) p->tabs[p->tab_count++] = (int)spaces[i].space;
    if (palettes) p->tabs[p->tab_count++] = PICKER_PALETTE_TAB;
    p->painted = 0;
    settle(p);
    return ARGAND_RESULT_OK;
}

static bool color_usable(ArgandColor color)
{
    ArgandColor out;
    return argand_color_convert(color, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &out) == ARGAND_RESULT_OK;
}

ArgandResult argand_color_picker_create(const ArgandAllocator *allocator, const ArgandColorPickerOptions *options, ArgandColor color, ArgandColorPicker **out)
{
    ArgandAllocator resolved;
    if (!out || !color_usable(color) || !argand_allocator_get(allocator, &resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColorPicker *p = argand_heap_zalloc(&resolved, sizeof *p);
    if (!p) return ARGAND_RESULT_ALLOCATION_FAILED;
    p->allocator = resolved;
    p->color = p->before = color;
    p->had = true;
    p->across = 4;
    const ArgandResult result = argand_color_picker_configure(p, options);
    if (result != ARGAND_RESULT_OK) { argand_color_picker_destroy(p); return result; }
    p->part = first_part(p);
    *out = p;
    return ARGAND_RESULT_OK;
}

void argand_color_picker_destroy(ArgandColorPicker *p)
{
    if (!p) return;
    const ArgandAllocator allocator = p->allocator;
    argand_heap_free(&allocator, p->copied);
    argand_heap_free(&allocator, p->field.cells);
    for (int k = 0; k < 5; ++k) argand_heap_free(&allocator, p->track[k].cells);
    argand_heap_free(&allocator, p->hits);
    argand_heap_free(&allocator, p);
}

ArgandColor argand_color_picker_color(const ArgandColorPicker *p) { return p ? p->color : (ArgandColor){.space = ARGAND_COLOR_SRGB, .alpha = 1}; }

static uint8_t byte_of(double alpha) { return (uint8_t)(alpha * 255 + 0.5); }

bool argand_picker_take(ArgandColorPicker *p, ArgandColor color)
{
    if (!color_usable(color) || (argand_picker_same(p->color, color) && p->color.alpha == color.alpha)) return false;
    p->color = color;
    settle(p);
    return true;
}

ArgandResult argand_color_picker_set_color(ArgandColorPicker *p, ArgandColor color)
{
    if (!p || !color_usable(color)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandRgba a = argand_picker_shown(p->color, p->options.gamut), b = argand_picker_shown(color, p->options.gamut);
    if (a.red == b.red && a.green == b.green && a.blue == b.blue && (p->options.opaque || byte_of(p->color.alpha) == byte_of(color.alpha)) &&
        !(color.space == p->color.space && !argand_picker_same(p->color, color))) return ARGAND_RESULT_OK;
    const bool palettes = argand_picker_palettes_shown(p);
    p->color = color;
    /* A color said in hexadecimal digits is an sRGB one only for want of another: it goes into the space in use. */
    if (color.space == ARGAND_COLOR_SRGB && p->tabs[p->tab] != ARGAND_COLOR_SRGB && !palettes) (void)argand_picker_to(&p->color, (ArgandColorSpace)p->tabs[p->tab], ARGAND_GAMUT_CLIP);
    settle(p);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_picker_restore(ArgandColorPicker *p, ArgandColor color)
{
    if (!p || !color_usable(color)) return ARGAND_RESULT_INVALID_ARGUMENT;
    (void)argand_picker_take(p, color);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_picker_set_before(ArgandColorPicker *p, const ArgandColor *before)
{
    if (!p || (before && !color_usable(*before))) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->had = before != NULL;
    if (before) p->before = *before;
    return ARGAND_RESULT_OK;
}

bool argand_color_picker_typing(const ArgandColorPicker *p, ArgandByteView *text)
{
    if (!p || !p->typing) return false;
    if (text) *text = (ArgandByteView){p->typed, strlen(p->typed)};
    return true;
}

/* ---- what is there --------------------------------------------------- */

ArgandColorSpace argand_picker_space(const ArgandColorPicker *p) { return p->color.space; }
bool argand_picker_palettes_shown(const ArgandColorPicker *p)
{
    return p->options.form == ARGAND_COLOR_PICKER_SWATCHES_ONLY || (p->tab_count && p->tabs[p->tab] == PICKER_PALETTE_TAB);
}
bool argand_picker_wheel(const ArgandColorPicker *p) { return p->options.form == ARGAND_COLOR_PICKER_WHEEL || p->options.form == ARGAND_COLOR_PICKER_WHEEL_ONLY; }
bool argand_picker_has_field(const ArgandColorPicker *p) { return !argand_picker_palettes_shown(p) && (argand_picker_wheel(p) || argand_picker_axes(p->color.space).across >= 0); }

static bool offered(const ArgandColorPicker *p, int part)
{
    const ArgandColorPickerForm form = p->options.form;
    const bool channel = part >= PICKER_CHANNEL && part < PICKER_CHANNEL + (int)argand_color_channel_count(p->color.space);
    if (form == ARGAND_COLOR_PICKER_FIELD_ONLY || form == ARGAND_COLOR_PICKER_WHEEL_ONLY) return part == PICKER_FIELD;
    if (form == ARGAND_COLOR_PICKER_TRACK_ONLY) return part == PICKER_CHANNEL + (int)p->options.channel;
    if (form == ARGAND_COLOR_PICKER_SWATCHES_ONLY) return part == PICKER_SWATCHES;
    if (form == ARGAND_COLOR_PICKER_STRIP)
        return part == PICKER_ENTRY ? has(p, ARGAND_COLOR_PICKER_ENTRY) : part == PICKER_ALPHA ? has(p, ARGAND_COLOR_PICKER_ALPHA) && !p->options.opaque : channel && has(p, ARGAND_COLOR_PICKER_TRACKS);
    const bool palettes = argand_picker_palettes_shown(p);
    switch (part) {
    case PICKER_TABS: return has(p, ARGAND_COLOR_PICKER_SPACES) && p->tab_count > 1;
    case PICKER_PALETTE: case PICKER_SWATCHES: return palettes;
    case PICKER_FIELD: return has(p, ARGAND_COLOR_PICKER_FIELD) && argand_picker_has_field(p);
    case PICKER_ALPHA: return has(p, ARGAND_COLOR_PICKER_ALPHA);
    case PICKER_ENTRY: return has(p, ARGAND_COLOR_PICKER_ENTRY);
    case PICKER_MATCH: return has(p, ARGAND_COLOR_PICKER_MATCHES);
    default: return channel && !palettes && has(p, ARGAND_COLOR_PICKER_TRACKS);
    }
}

/* Offered, and in the last picture: a part there was no room for takes no keys. */
static bool part_there(const ArgandColorPicker *p, int part) { return offered(p, part) && (!p->painted || (p->painted & 1u << part)); }

ArgandResult argand_color_picker_show_palette(ArgandColorPicker *p, size_t index)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_color_picker_palette_count(p)) return ARGAND_RESULT_OUT_OF_RANGE;
    p->palette = index;
    if ((int)index < p->palette_first) p->palette_first = (int)index;
    if (p->palette_rows > 0 && (int)index >= p->palette_first + p->palette_rows) p->palette_first = (int)index - p->palette_rows + 1;
    PickerPalette palette;
    if (argand_picker_palette(p, index, &palette) && p->swatch >= palette.count) p->swatch = palette.count - 1;
    return ARGAND_RESULT_OK;
}

static void step_palette(ArgandColorPicker *p, int index)
{
    const int count = (int)argand_color_picker_palette_count(p);
    if (count) (void)argand_color_picker_show_palette(p, (size_t)(index < 0 ? 0 : index >= count ? count - 1 : index));
}

/* ---- changes --------------------------------------------------------- */

static void say(ArgandColorPicker *p, ArgandByteView first, ArgandByteView second, bool warned)
{
    size_t at = 0;
    const ArgandByteView parts[2] = {first, second};
    for (int k = 0; k < 2; ++k) {
        size_t n = parts[k].count;
        if (n > sizeof p->said - 2 - at) n = 0;
        if (k && n) p->said[at++] = ' ';
        if (n) memcpy(p->said + at, parts[k].data, n);
        at += n;
    }
    p->said[at] = 0;
    p->warned = warned;
}

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

static void refuse(ArgandColorPicker *p, ArgandColorPickerWord word, const char *what, ArgandColorPickerReply *reply)
{
    say(p, what ? view(what) : argand_picker_word(p, word, 1 << 20, NULL), what ? argand_picker_word(p, word, 1 << 20, NULL) : (ArgandByteView){NULL, 0}, true);
    reply->changes |= ARGAND_COLOR_PICKER_REFUSED;
    reply->refused = word;
    reply->text = view(p->said);
}

static const char *channel_name(const ArgandColorPicker *p, int channel)
{
    ArgandColorChannel of = {.name = "alpha"};
    if (channel != ALPHA) (void)argand_color_channel(p->color.space, (uint32_t)channel, &of);
    return of.name;
}

static double *slot_of(ArgandColor *color, int channel) { return channel == ALPHA ? &color->alpha : &color->channel[channel]; }

static void set_channel(ArgandColorPicker *p, int channel, double value, ArgandColorPickerReply *reply)
{
    double *slot = slot_of(&p->color, channel);
    if (channel == ALPHA && p->options.opaque) { refuse(p, ARGAND_COLOR_WORD_SOLID, "alpha:", reply); return; }
    if (*slot == value) return;
    *slot = value;
    reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
}

static void limits(const ArgandColorPicker *p, int channel, ArgandColorChannel *of)
{
    *of = (ArgandColorChannel){"alpha", 0, 1, 0, 1, false};
    if (channel != ALPHA) (void)argand_color_channel(p->color.space, (uint32_t)channel, of);
}

static double clamp(double value, double low, double high) { return value < low ? low : value > high ? high : value; }
static double turned(double hue) { return hue - floor(hue / 360.0) * 360.0; }

/* One press of an arrow is a fiftieth of the track, as a round number; with Shift ten times as far, with Alt a tenth. */
static void step_channel(ArgandColorPicker *p, int channel, double presses, uint32_t modifiers, ArgandColorPickerReply *reply)
{
    ArgandColorChannel of;
    limits(p, channel, &of);
    const double range = of.high - of.low, step = (range > 100 ? 5 : range > 0.9 ? 0.02 : range > 0.5 ? 0.01 : 0.005) * (modifiers & ARGAND_MOD_SHIFT ? 10 : modifiers & ARGAND_MOD_ALT ? 0.1 : 1);
    double value = floor((*slot_of(&p->color, channel) + presses * step) * 1e7 + 0.5) / 1e7;
    value = of.turns ? turned(value) : clamp(value, of.minimum, of.maximum);
    set_channel(p, channel, value, reply);
}

static void show_tab(ArgandColorPicker *p, int tab, ArgandColorPickerReply *reply)
{
    tab = (tab + p->tab_count) % p->tab_count;
    p->typing = false;
    if (tab == p->tab) return;
    /* The same look in the other space. */
    if (p->tabs[tab] != PICKER_PALETTE_TAB && (int)p->color.space != p->tabs[tab]) {
        if (!argand_picker_to(&p->color, (ArgandColorSpace)p->tabs[tab], p->options.gamut)) return;
        reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
    }
    p->tab = tab;
    p->painted = 0;
    if (p->part != PICKER_TABS) p->part = first_part(p);
}

static void take_swatch(ArgandColorPicker *p, int index, ArgandColorPickerReply *reply)
{
    PickerPalette palette;
    if (!argand_picker_palette(p, p->palette, &palette) || index < 0 || index >= palette.count) return;
    /* Another color, as solid as the one before it, in the space in use. */
    const double alpha = p->color.alpha;
    const ArgandColorSpace space = p->color.space;
    p->swatch = index;
    p->color = argand_color_from_rgba(argand_picker_palette_color(&palette, index));
    (void)argand_picker_to(&p->color, space, ARGAND_GAMUT_CLIP);
    p->color.alpha = alpha;
    reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
}

static void give(ArgandColorPicker *p, ArgandColorPickerReply *reply)
{
    PickerPalette palette;
    if (!p->options.give || !argand_picker_palette(p, p->palette, &palette)) return;
    if (!(p->options.give_sets & palette.set)) {
        char name[96];
        const ArgandByteView called = argand_picker_palette_name(&palette);
        const size_t n = called.count < sizeof name ? called.count : 0;
        if (n) memcpy(name, called.data, n);
        name[n] = 0;
        refuse(p, ARGAND_COLOR_WORD_CANNOT_GIVE, name, reply);
        return;
    }
    reply->changes |= ARGAND_COLOR_PICKER_GIVEN;
    reply->palette = p->palette;
}

/* The color that match k is here: as solid as this one, in this space. A text color is solid: it is there to be read. */
static ArgandColor match_color(const ArgandColorPicker *p, int k)
{
    ArgandColor color = p->match[k];
    color.alpha = 1;
    (void)argand_picker_to(&color, p->color.space, ARGAND_GAMUT_CLIP);
    if (k != MATCH_TEXT) color.alpha = p->color.alpha;
    return color;
}

static void take_match(ArgandColorPicker *p, int k, ArgandColorPickerReply *reply)
{
    if (k < 0 || k >= MATCHES) return;
    argand_picker_matches(p);
    p->match_at = k;
    p->color = p->match_took = match_color(p, k);
    p->match_kept = true;
    reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
}

static void copy(ArgandColorPicker *p, ArgandColor color, ArgandColorPickerReply *reply)
{
    size_t n = 0;
    const ArgandByteView words = argand_picker_word(p, ARGAND_COLOR_WORD_COPIED, 1 << 20, NULL);
    char text[ARGAND_COLOR_TEXT_BYTES];
    if (argand_color_format(color, text, sizeof text, &n) != ARGAND_RESULT_OK) return;
    say(p, words, (ArgandByteView){text, n}, false);
    const size_t length = strlen(p->said);
    reply->changes |= ARGAND_COLOR_PICKER_COPIED;
    reply->text = length >= n ? (ArgandByteView){p->said + length - n, n} : view(p->said);
}

static void take_nearest(ArgandColorPicker *p, ArgandColorPickerReply *reply)
{
    if (!argand_picker_outside(p->color)) return;
    p->color = argand_picker_nearest(p->color);
    reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
}

/* What was typed for the part the keys go to. */
static void take_typed(ArgandColorPicker *p, ArgandColorPickerReply *reply)
{
    p->typing = false;
    if (!p->typed[0]) return;
    if (p->part == PICKER_ENTRY) {
        ArgandColor color;
        const char *at = p->typed;
        while (*at == ' ') ++at;
        /* The # that began the typing may stand before a space's name. */
        ArgandResult result = argand_color_parse(view(at), &color);
        if (result != ARGAND_RESULT_OK && *at == '#') result = argand_color_parse(view(at + 1), &color);
        if (result != ARGAND_RESULT_OK || (p->options.opaque && color.alpha < 1)) { refuse(p, ARGAND_COLOR_WORD_BAD_COLOR, NULL, reply); return; }
        /* Digits go into the space in use; a named space is gone to where it is offered. */
        const bool digits = strpbrk(at, " ,(") == NULL;
        if (digits || tab_of(p, color.space) < 0) (void)argand_picker_to(&color, p->color.space, p->options.gamut);
        p->color = color;
        if (tab_of(p, color.space) >= 0 && (!digits || !argand_picker_palettes_shown(p)) && p->tab != tab_of(p, color.space)) { p->tab = tab_of(p, color.space); p->painted = 0; }
        p->part = first_part(p);
        reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
        return;
    }
    const int channel = p->part - PICKER_CHANNEL;
    ArgandColorChannel of;
    double value;
    limits(p, channel, &of);
    if (!argand_color_number_typed_(p->typed, strlen(p->typed), &value)) { refuse(p, ARGAND_COLOR_WORD_BAD_NUMBER, channel_name(p, channel), reply); return; }
    set_channel(p, channel, clamp(value, of.minimum, of.maximum), reply);
}

/* ---- the pointer ----------------------------------------------------- */

static const PickerHit *hit_at(const ArgandColorPicker *p, int x, int y)
{
    for (size_t i = p->hit_count; i--;) {
        const PickerHit *h = &p->hits[i];
        if (x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h) return h;
    }
    return NULL;
}

static void drag_to(ArgandColorPicker *p, int x, int y, ArgandColorPickerReply *reply)
{
    /* A key or the program can go to another space while something is held. Its channels are not in that one, which may
     * have no field at all, so nothing moves until the pointer is let go or the space is back. */
    if (p->color.space != p->drag_space) return;
    const PickerHit hit = p->drag;
    const int cx = x < hit.x ? 0 : x >= hit.x + hit.w ? hit.w - 1 : x - hit.x, cy = y < hit.y ? 0 : y >= hit.y + hit.h ? hit.h - 1 : y - hit.y;
    if (hit.id == PICKER_HIT_WHEEL) {
        /* Beyond the edge the hue still follows the pointer. */
        const int wx = x - hit.x, wy = y - hit.y;
        if (wx == p->drag_x && wy == p->drag_y) return;
        p->drag_x = wx;
        p->drag_y = wy;
        PickerPolar polar = argand_picker_polar((ArgandPoint){wx + 0.5, wy + 0.5}, hit.w, hit.h);
        polar.hue = floor(polar.hue * 10 + 0.5) / 10;
        polar.out = floor(clamp(polar.out, 0, 1) * 1000 + 0.5) / 1000;
        p->color = argand_picker_polar_color(p->color, polar);
        reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
        return;
    }
    if (cx == p->drag_x && cy == p->drag_y) return;
    const ArgandColorSpace space = p->color.space;
    if (hit.id == PICKER_HIT_TRACK) {
        p->drag_x = cx;
        set_channel(p, hit.data, argand_picker_value(space, hit.data, cx, hit.w), reply);
        return;
    }
    /* A channel whose cell has not changed keeps the value it has. */
    const PickerAxes axes = argand_picker_axes(space);
    if (cx != p->drag_x) p->color.channel[axes.across] = argand_picker_value(space, axes.across, cx, hit.w);
    if (cy != p->drag_y) p->color.channel[axes.up] = argand_picker_value(space, axes.up, hit.h - 1 - cy, hit.h);
    p->drag_x = cx;
    p->drag_y = cy;
    reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
}

static void drag_start(ArgandColorPicker *p, const PickerHit *hit, int x, int y, ArgandColorPickerReply *reply)
{
    const ArgandColorSpace space = p->color.space;
    p->drag = *hit;
    p->drag_space = space;
    if (hit->id == PICKER_HIT_TRACK) {
        p->drag_x = argand_picker_knob(space, hit->data, *slot_of(&p->color, hit->data), hit->w);
        p->drag_y = y - hit->y;
    } else if (hit->id == PICKER_HIT_WHEEL) {
        const ArgandPoint knob = argand_picker_polar_point(argand_picker_polar_of(p->color), hit->w, hit->h);
        p->drag_x = (int)floor(knob.x);
        p->drag_y = (int)floor(knob.y);
    } else {
        const PickerAxes axes = argand_picker_axes(space);
        p->drag_x = argand_picker_knob(space, axes.across, p->color.channel[axes.across], hit->w);
        p->drag_y = hit->h - 1 - argand_picker_knob(space, axes.up, p->color.channel[axes.up], hit->h);
    }
    p->dragging = true;
    reply->changes |= ARGAND_COLOR_PICKER_HELD;
    reply->capture = ARGAND_CAPTURE_TAKE;
    drag_to(p, x, y, reply);
}

static void leave(ArgandColorPicker *p, ArgandColorPickerReply *reply)
{
    if (p->had && !(argand_picker_same(p->color, p->before) && p->color.alpha == p->before.alpha)) {
        p->color = p->before;
        settle(p);
        reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
    }
    reply->changes |= ARGAND_COLOR_PICKER_LEFT;
}

static void press(ArgandColorPicker *p, int x, int y, bool secondary, ArgandColorPickerReply *reply)
{
    const PickerHit *found = hit_at(p, x, y);
    const ArgandColorSpace space = p->color.space;
    const PickerHit hit = found ? *found : (PickerHit){0};
    if (p->typing && hit.id != PICKER_HIT_BACK) take_typed(p, reply);
    if (!found || hit.id == PICKER_HIT_KEEP) {
        if (p->options.dialog) reply->changes |= ARGAND_COLOR_PICKER_KEPT;
        return;
    }
    /* What was typed went to another space: what was pressed is no longer there. */
    if (p->color.space != space) return;
    switch (hit.id) {
    case PICKER_HIT_BACK: p->typing = false; leave(p, reply); break;
    case PICKER_HIT_TAB: show_tab(p, hit.data, reply); break;
    case PICKER_HIT_NEAREST: take_nearest(p, reply); break;
    case PICKER_HIT_PALETTE: p->part = PICKER_PALETTE; step_palette(p, hit.data); break;
    case PICKER_HIT_GIVE: give(p, reply); break;
    case PICKER_HIT_SWATCH: p->part = PICKER_SWATCHES; take_swatch(p, hit.data, reply); break;
    case PICKER_HIT_MATCH:
        p->part = PICKER_MATCH;
        p->match_at = hit.data;
        if (secondary) copy(p, match_color(p, hit.data), reply);
        else take_match(p, hit.data, reply);
        break;
    case PICKER_HIT_ENTRY: p->part = PICKER_ENTRY; p->typing = true; p->typed[0] = 0; break;
    case PICKER_HIT_VALUE:
        if (p->part == PICKER_CHANNEL + hit.data && !(hit.data == ALPHA && p->options.opaque)) { p->typing = true; p->typed[0] = 0; }
        p->part = PICKER_CHANNEL + hit.data;
        break;
    case PICKER_HIT_FIELD: case PICKER_HIT_WHEEL: p->part = PICKER_FIELD; drag_start(p, &hit, x, y, reply); break;
    case PICKER_HIT_TRACK:
        p->part = PICKER_CHANNEL + hit.data;
        if (hit.data == ALPHA && p->options.opaque) refuse(p, ARGAND_COLOR_WORD_SOLID, "alpha:", reply);
        else drag_start(p, &hit, x, y, reply);
        break;
    default: break;
    }
}

/* ---- keys ------------------------------------------------------------ */

/* The next part there is. In a dialog it goes round; elsewhere, past the last, the key goes on to the next node. */
static bool next_part(ArgandColorPicker *p, int direction)
{
    for (int part = p->part + direction, left = PICKER_PARTS; left--; part += direction) {
        if (part < 0 || part >= PICKER_PARTS) {
            if (!p->options.dialog) return false;
            part = (part + PICKER_PARTS) % PICKER_PARTS;
        }
        if (part_there(p, part)) { p->part = part; return true; }
    }
    return false;
}

/* Over the colors of the palette, the last row as long as it is. */
static void step_swatch(ArgandColorPicker *p, int dx, int dy)
{
    PickerPalette palette;
    if (!argand_picker_palette(p, p->palette, &palette)) return;
    const int count = palette.count, across = p->across > 0 ? p->across : 1, rows = (count + across - 1) / across;
    if (dx < 0 && p->swatch % across == 0 && p->palette_rows > 1 && part_there(p, PICKER_PALETTE)) { p->part = PICKER_PALETTE; return; }
    if (dx) p->swatch = (p->swatch + dx + count) % count;
    else if (dy) {
        int row = (p->swatch / across - dy + rows) % rows;
        if (row * across + p->swatch % across >= count) row = dy > 0 ? row - 1 : 0;
        p->swatch = row * across + p->swatch % across;
    }
}

/* The wheel takes the arrows as its hue and how far out; a field as its two channels. */
static void step_field(ArgandColorPicker *p, int dx, int dy, uint32_t modifiers, ArgandColorPickerReply *reply)
{
    if (argand_picker_wheel(p)) {
        const double far = modifiers & ARGAND_MOD_SHIFT ? 10 : modifiers & ARGAND_MOD_ALT ? 0.1 : 1;
        PickerPolar polar = argand_picker_polar_of(p->color);
        polar.hue = turned(polar.hue + dx * 5 * far);
        polar.out = clamp(polar.out + dy * 0.02 * far, 0, 1);
        p->color = argand_picker_polar_color(p->color, polar);
        reply->changes |= ARGAND_COLOR_PICKER_CHANGED;
        return;
    }
    const PickerAxes axes = argand_picker_axes(p->color.space);
    step_channel(p, dx ? axes.across : axes.up, dx + dy, modifiers, reply);
}

static void arrows(ArgandColorPicker *p, int dx, int dy, uint32_t modifiers, ArgandColorPickerReply *reply)
{
    const int part = p->part;
    if (part == PICKER_TABS) show_tab(p, p->tab + (dx ? dx : -dy), reply);
    else if (part == PICKER_PALETTE) {
        /* In a list right goes on to the colors, and left comes back from them; a narrow place has no list. */
        if (dx > 0 && p->palette_rows > 1) p->part = PICKER_SWATCHES;
        else if (dy || p->palette_rows <= 1) step_palette(p, (int)p->palette + (dx ? dx : -dy));
    }
    else if (part == PICKER_SWATCHES) step_swatch(p, dx, dy);
    else if (part == PICKER_MATCH) {
        /* Over the colors that are there: a grey has no hue to turn. */
        const int least = p->match_grey ? MATCH_LIGHTER : 0, count = MATCHES - least;
        p->match_at = least + (p->match_at - least + dx - dy + 2 * count) % count;
    }
    else if (part == PICKER_FIELD) step_field(p, dx, dy, modifiers, reply);
    else if (part >= PICKER_CHANNEL && part <= PICKER_ALPHA) {
        /* In a strip the rows are the channels. */
        if (dy && p->options.form == ARGAND_COLOR_PICKER_STRIP) (void)next_part(p, -dy);
        else step_channel(p, part - PICKER_CHANNEL, dx + dy, modifiers, reply);
    }
}

static void drop_last(char *text)
{
    size_t at = strlen(text);
    while (at && ((unsigned char)text[--at] & 0xc0) == 0x80) {}
    text[at] = 0;
}

static void take_text(ArgandColorPicker *p, ArgandByteView text)
{
    size_t length = strlen(p->typed);
    for (size_t i = 0, n; i < text.count; i += n) {
        for (n = 1; i + n < text.count && ((unsigned char)text.data[i + n] & 0xc0) == 0x80;) ++n;
        if ((unsigned char)text.data[i] < 0x20 || text.data[i] == 0x7f) continue;
        if (length + n + 1 > sizeof p->typed) break;
        memcpy(p->typed + length, text.data + i, n);
        length += n;
        p->typed[length] = 0;
    }
}

static bool types(const ArgandKeyInput *key) { return !(key->modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_SUPER)) && key->key >= 0x20 && key->key < ARGAND_KEY_ESCAPE; }

/* True when the key is the picker's; *text when its character is still to come. */
static bool key(ArgandColorPicker *p, const ArgandKeyInput *input, bool *text, ArgandColorPickerReply *reply)
{
    const uint32_t code = input->key, modifiers = input->modifiers;
    if (p->typing) {
        if (code == ARGAND_KEY_ENTER) take_typed(p, reply);
        else if (code == ARGAND_KEY_TAB) { take_typed(p, reply); (void)next_part(p, modifiers & ARGAND_MOD_SHIFT ? -1 : 1); }
        else if (code == ARGAND_KEY_ESCAPE) p->typing = false;
        else if (code == ARGAND_KEY_BACKSPACE) drop_last(p->typed);
        else if ((modifiers & ARGAND_MOD_CONTROL) && code == 'u') p->typed[0] = 0;
        else if ((modifiers & ARGAND_MOD_CONTROL) && (code == 'c' || code == 'x')) {
            say(p, view(p->typed), (ArgandByteView){NULL, 0}, false);
            reply->changes |= ARGAND_COLOR_PICKER_COPIED;
            reply->text = view(p->said);
            if (code == 'x') p->typed[0] = 0;
        } else *text = types(input);
        return true;
    }
    if (modifiers & ARGAND_MOD_CONTROL) {
        if (code != 'c' && code != 'x') return false;
        copy(p, p->part == PICKER_MATCH && code == 'c' ? match_color(p, p->match_at) : p->color, reply);
        return true;
    }
    if (code == ARGAND_KEY_ESCAPE) {
        if (!p->options.dialog) return false;
        leave(p, reply);
        return true;
    }
    if (code == ARGAND_KEY_TAB) return next_part(p, modifiers & ARGAND_MOD_SHIFT ? -1 : 1);
    if (code == ARGAND_KEY_ENTER) {
        if (p->part == PICKER_ENTRY) {
            /* What is there, as words, to change. */
            size_t n;
            if (argand_color_format(p->color, p->typed, sizeof p->typed, &n) != ARGAND_RESULT_OK) p->typed[0] = 0;
            p->typing = true;
        } else reply->changes |= ARGAND_COLOR_PICKER_KEPT;
        return true;
    }
    const int dx = code == ARGAND_KEY_RIGHT ? 1 : code == ARGAND_KEY_LEFT ? -1 : 0, dy = code == ARGAND_KEY_UP ? 1 : code == ARGAND_KEY_DOWN ? -1 : 0;
    if (dx || dy) { arrows(p, dx, dy, modifiers, reply); return true; }
    const int channel = p->part - PICKER_CHANNEL;
    const bool on_channel = channel >= 0 && channel <= ALPHA;
    if (p->part == PICKER_PALETTE) {
        const int page = p->palette_rows > 1 ? p->palette_rows - 1 : 8;
        if (code == ARGAND_KEY_PAGE_UP || code == ARGAND_KEY_PAGE_DOWN) { step_palette(p, (int)p->palette + (code == ARGAND_KEY_PAGE_UP ? -page : page)); return true; }
        if (code == ARGAND_KEY_HOME || code == ARGAND_KEY_END) { step_palette(p, code == ARGAND_KEY_HOME ? 0 : (int)argand_color_picker_palette_count(p) - 1); return true; }
        if (code == ' ') { p->part = PICKER_SWATCHES; return true; }
    }
    if (on_channel && (code == ARGAND_KEY_HOME || code == ARGAND_KEY_END)) {
        ArgandColorChannel of;
        limits(p, channel, &of);
        set_channel(p, channel, code == ARGAND_KEY_HOME ? of.low : of.high, reply);
        return true;
    }
    if (code == 'u' && argand_picker_palettes_shown(p) && p->options.give) { give(p, reply); return true; }
    if (code == ' ' && p->part == PICKER_SWATCHES) { take_swatch(p, p->swatch, reply); return true; }
    if (code == ' ' && p->part == PICKER_MATCH) { take_match(p, p->match_at, reply); return true; }
    const bool digit = (code >= '0' && code <= '9') || code == '.' || code == '-' || code == '+';
    const bool hexadecimal = digit || (code >= 'a' && code <= 'f') || (code >= 'A' && code <= 'F');
    if ((code == '#' && part_there(p, PICKER_ENTRY)) || (p->part == PICKER_ENTRY && hexadecimal) ||
        (on_channel && digit && !only(p) && !(channel == ALPHA && p->options.opaque))) {
        if (code == '#') p->part = PICKER_ENTRY;
        p->typing = true;
        p->typed[0] = 0;
        *text = true;
        return true;
    }
    if (code == 'n' && !only(p)) { take_nearest(p, reply); return true; }
    if (code == 'm' && part_there(p, PICKER_MATCH)) {
        p->part = PICKER_MATCH;
        if (p->match_grey && p->match_at < MATCH_LIGHTER) p->match_at = MATCH_LIGHTER;
        return true;
    }
    if (offered(p, PICKER_TABS) || p->options.form == ARGAND_COLOR_PICKER_STRIP)
        for (int i = 0; i < p->tab_count; ++i) {
            char letter = argand_picker_word(p, ARGAND_COLOR_WORD_PALETTES, 0, NULL).data[0];
            if (letter >= 'A' && letter <= 'Z') letter = (char)(letter | 0x20);
            for (int s = 0; s < PICKER_SPACES && p->tabs[i] != PICKER_PALETTE_TAB; ++s) if ((int)spaces[s].space == p->tabs[i]) letter = spaces[s].key;
            if (code == (uint32_t)(unsigned char)letter) { show_tab(p, i, reply); return true; }
        }
    return false;
}

ArgandResult argand_color_picker_event(ArgandColorPicker *p, const ArgandEvent *event, const ArgandCellPoint *at, ArgandColorPickerReply *reply)
{
    if (!p || !event || !reply) return ARGAND_RESULT_INVALID_ARGUMENT;
    *reply = (ArgandColorPickerReply){.paint = true, .consume = true};
    const bool dialog = p->options.dialog;
    switch (event->kind) {
    case ARGAND_EVENT_KEY: {
        bool text = false;
        if (event->data.key.state == ARGAND_KEY_RELEASE) { reply->paint = false; reply->consume = dialog; break; }
        p->said[0] = 0;
        const bool took = key(p, &event->data.key, &text, reply);
        reply->consume = (took || dialog) && !text;
        reply->paint = took;
        break;
    }
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        if (event->kind == ARGAND_EVENT_PASTE && !p->typing && offered(p, PICKER_ENTRY)) { p->part = PICKER_ENTRY; p->typing = true; p->typed[0] = 0; }
        if (p->typing) take_text(p, event->data.text);
        else { reply->paint = false; reply->consume = dialog; }
        break;
    case ARGAND_EVENT_POINTER_DOWN:
        if (!at) { reply->paint = false; reply->consume = dialog; break; }
        p->said[0] = 0;
        reply->capture = ARGAND_CAPTURE_TAKE;
        press(p, at->x, at->y, (event->data.pointer.button & ARGAND_BUTTON_SECONDARY) != 0, reply);
        break;
    case ARGAND_EVENT_POINTER_MOVE:
        if (p->dragging && at) drag_to(p, at->x, at->y, reply);
        reply->paint = reply->changes != 0;
        reply->consume = p->dragging || dialog;
        break;
    case ARGAND_EVENT_POINTER_UP: case ARGAND_EVENT_POINTER_CANCEL: case ARGAND_EVENT_HOST_CANCEL:
        if (event->kind == ARGAND_EVENT_POINTER_UP) reply->capture = ARGAND_CAPTURE_RELEASE;
        if (p->dragging) reply->changes |= ARGAND_COLOR_PICKER_RELEASED;
        p->dragging = false;
        break;
    case ARGAND_EVENT_WHEEL: {
        const PickerHit *hit = at ? hit_at(p, at->x, at->y) : NULL;
        const int way = event->data.wheel.dy > 0 ? 1 : event->data.wheel.dy < 0 ? -1 : 0;
        reply->consume = reply->paint = false;
        if (hit && way && hit->id == PICKER_HIT_PALETTE && p->palette_rows > 1) {
            const int last = (int)argand_color_picker_palette_count(p) - p->palette_rows, first = p->palette_first + way * 3;
            p->palette_first = first > last ? last : first;
            if (p->palette_first < 0) p->palette_first = 0;
            reply->consume = reply->paint = true;
        }
        if (hit && (hit->id == PICKER_HIT_TRACK || hit->id == PICKER_HIT_VALUE)) {
            p->part = PICKER_CHANNEL + hit->data;
            step_channel(p, hit->data, -event->data.wheel.dy, event->data.wheel.modifiers, reply);
            reply->consume = reply->paint = true;
        }
        reply->consume = reply->consume || dialog;
        break;
    }
    case ARGAND_EVENT_FOCUS_GAIN: reply->consume = false; break;
    case ARGAND_EVENT_FOCUS_LOSS: reply->consume = false; break;
    default: reply->consume = reply->paint = false; break;
    }
    return ARGAND_RESULT_OK;
}
