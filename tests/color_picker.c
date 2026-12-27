/* The color picker: colors as words, what may be asked of it, every form at every size, what a press on each place of a
 * field, a wheel and a track comes to, the keys, typing, the palettes, the colors that go with one, a drag as one step,
 * the component with its intent, and that a picker nobody moves samples nothing. */
#include "../src/color_picker_internal.h"
#include "../src/component_internal.h"

#include <argand/frame.h>
#include <argand/layout.h>
#include <argand/text.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); } } while (0)
#define OK(expression) CHECK((expression) == ARGAND_RESULT_OK)
#define REFUSED(expression) CHECK((expression) == ARGAND_RESULT_INVALID_ARGUMENT)

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }
static uint32_t hex(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }
static ArgandColor oklch(double l, double c, double h) { return (ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {l, c, h, 0}, .alpha = 1}; }

/* ---- a page that has a picker somewhere in it ------------------------- */

typedef struct Page { ArgandTree *tree; ArgandNodeId node; ArgandColorPicker *picker; ArgandCellRect area; bool focused; } Page;

static ArgandResult page_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    *out = (ArgandCellSize){bounds.columns.max, bounds.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult page_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size) { (void)state; (void)context; (void)size; return ARGAND_RESULT_OK; }
static ArgandResult page_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Page *page = state;
    OK(argand_paint_fill(paint, (ArgandCellRect){{0, 0}, size}, rgb(0x010203)));
    return argand_color_picker_paint(page->picker, paint, page->area, page->focused);
}

static const ArgandCellSize screen = {120, 44};

static void page_open(Page *page, const ArgandColorPickerOptions *options, ArgandColor color, ArgandCellRect area)
{
    static const ArgandComponentOps ops = {.measure = page_measure, .layout = page_layout, .paint = page_paint};
    *page = (Page){.area = area, .focused = true};
    OK(argand_color_picker_create(NULL, options, color, &page->picker));
    OK(argand_tree_create(NULL, &page->tree));
    OK(argand_tree_mount(page->tree, (ArgandNodeId){0}, &ops, page, (ArgandMountOptions){.enabled = true}, &page->node));
    OK(argand_tree_publish(page->tree, screen));
}
static void page_draw(Page *page) { OK(argand_tree_invalidate(page->tree, page->node, ARGAND_INVALIDATE_PAINT)); OK(argand_tree_publish(page->tree, screen)); }
static void page_close(Page *page) { argand_tree_destroy(page->tree); argand_color_picker_destroy(page->picker); }

static ArgandCellView cell_at(const Page *page, int x, int y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(page->tree), (ArgandCellPoint){x, y}, &cell));
    return cell;
}

/* The characters of a row of the area, blanks for anything wider than ASCII. */
static const char *row_of(const Page *page, int row)
{
    static char text[256];
    const int w = (int)page->area.size.columns;
    for (int i = 0; i < w; ++i) {
        const ArgandCellView cell = cell_at(page, page->area.origin.x + i, page->area.origin.y + row);
        text[i] = cell.glyph.count == 1 ? cell.glyph.data[0] : ' ';
    }
    text[w] = 0;
    return text;
}
static bool written(const Page *page, const char *words)
{
    for (int y = 0; y < (int)page->area.size.rows; ++y) if (strstr(row_of(page, y), words)) return true;
    return false;
}

static ArgandColorPickerReply send(Page *page, ArgandEvent event, int x, int y)
{
    ArgandColorPickerReply reply;
    const ArgandCellPoint at = {x, y};
    const bool pointer = event.kind == ARGAND_EVENT_POINTER_DOWN || event.kind == ARGAND_EVENT_POINTER_MOVE || event.kind == ARGAND_EVENT_POINTER_UP || event.kind == ARGAND_EVENT_WHEEL;
    OK(argand_color_picker_event(page->picker, &event, pointer ? &at : NULL, &reply));
    page_draw(page);
    return reply;
}
static ArgandColorPickerReply key(Page *page, uint32_t code, uint32_t modifiers)
{
    return send(page, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = code, .modifiers = modifiers}}, 0, 0);
}
static ArgandColorPickerReply type(Page *page, const char *words)
{
    return send(page, (ArgandEvent){.kind = ARGAND_EVENT_TEXT, .data.text = {words, strlen(words)}}, 0, 0);
}
static ArgandColorPickerReply pointer(Page *page, ArgandEventKind kind, int x, int y, uint32_t button)
{
    return send(page, (ArgandEvent){.kind = kind, .data.pointer = {.button = button, .has_position = true}}, x, y);
}
static const PickerHit *find(const Page *page, int id, int data)
{
    for (size_t i = 0; i < page->picker->hit_count; ++i)
        if (page->picker->hits[i].id == id && (data < 0 || page->picker->hits[i].data == data)) return &page->picker->hits[i];
    return NULL;
}
static ArgandColorPickerReply click(Page *page, int id, int data)
{
    const PickerHit *hit = find(page, id, data);
    if (!hit) fprintf(stderr, "nothing to press: %d %d\n", id, data);
    CHECK(hit);
    const ArgandColorPickerReply reply = pointer(page, ARGAND_EVENT_POINTER_DOWN, hit->x, hit->y, ARGAND_BUTTON_PRIMARY);
    const ArgandColorPickerReply up = pointer(page, ARGAND_EVENT_POINTER_UP, 0, 0, ARGAND_BUTTON_PRIMARY);
    CHECK(up.capture == ARGAND_CAPTURE_RELEASE);
    return reply;
}
static double channel(const Page *page, int k) { const ArgandColor c = argand_color_picker_color(page->picker); return k == ALPHA ? c.alpha : c.channel[k]; }
static bool near(double a, double b) { return fabs(a - b) < 1e-9; }

/* ---- colors as words -------------------------------------------------- */

static void words(void)
{
    static const struct { const char *typed, *written; } good[] = {
        {"#ff8800", "srgb 1 0.5333 0"}, {"ff8800", "srgb 1 0.5333 0"}, {"#f80", "srgb 1 0.5333 0"}, {"#ff880080", "srgb 1 0.5333 0 0.502"},
        {"oklch 0.72 0.11 250", "oklch 0.72 0.11 250"}, {"hsl(200, 0.5, 0.6 / 0.8)", "hsl 200 0.5 0.6 0.8"}, {"  oklab .5 -.1 +.05 ", "oklab 0.5 -0.1 0.05"},
        {"cmyk 0.1 0.2 0.3 0.4", "cmyk 0.1 0.2 0.3 0.4"}, {"cmyk 0.1 0.2 0.3 0.4 0.5", "cmyk 0.1 0.2 0.3 0.4 0.5"}, {"linear-srgb 1 0 0", "linear-srgb 1 0 0"},
        {"hsv 359.999 1 1", "hsv 360 1 1"}, {"oklch 007. 0 0", NULL}, {"oklch 0.50004 0.12346 12.005", "oklch 0.5 0.1235 12.01"}, {"hsl -30 0.5 0.5", "hsl -30 0.5 0.5"}};
    for (size_t i = 0; i < sizeof good / sizeof *good; ++i) {
        ArgandColor color;
        char text[ARGAND_COLOR_TEXT_BYTES];
        size_t n = 0;
        const ArgandResult result = argand_color_parse((ArgandByteView){good[i].typed, strlen(good[i].typed)}, &color);
        if (!good[i].written) { CHECK(result == ARGAND_RESULT_OUT_OF_RANGE); continue; }
        CHECK(result == ARGAND_RESULT_OK);
        OK(argand_color_format(color, text, sizeof text, &n));
        if (strcmp(text, good[i].written)) fprintf(stderr, "%s is written %s\n", good[i].typed, text);
        CHECK(!strcmp(text, good[i].written) && n == strlen(text));
    }
    static const char *const bad[] = {"", "#", "#ff", "#ff88", "#ggg000", "fff", "red", "oklch", "oklch 0.5 0.1", "oklch 0.5 0.1 20 1 1", "oklch a b c", "hsl 1e 1 1", "oklch 0.5 0.1 nan", "oklch 0.5 . 2", "lab 1 1 1", "oklch 0.5 0.1 --2"};
    ArgandColor color = {.alpha = 0.25};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) REFUSED(argand_color_parse((ArgandByteView){bad[i], strlen(bad[i])}, &color));
    static const char *const wide[] = {"srgb 1.1 0 0", "oklch 0.5 -0.1 20", "oklch 0.5 0.1 20 1.5", "hsl 20 2 1"};
    for (size_t i = 0; i < sizeof wide / sizeof *wide; ++i) CHECK(argand_color_parse((ArgandByteView){wide[i], strlen(wide[i])}, &color) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(color.alpha == 0.25);
    REFUSED(argand_color_parse((ArgandByteView){NULL, 3}, &color));
    REFUSED(argand_color_parse((ArgandByteView){"#fff", 4}, NULL));
    char small[8];
    CHECK(argand_color_format(oklch(0.5, 0.1, 20), small, sizeof small, NULL) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    REFUSED(argand_color_format((ArgandColor){.space = (ArgandColorSpace)9}, small, sizeof small, NULL));
    for (int space = 0; space < 7; ++space) {
        ArgandColorSpace back;
        const char *name = argand_color_space_name((ArgandColorSpace)space);
        CHECK(name && argand_color_space_parse(name, &back) == ARGAND_RESULT_OK && back == (ArgandColorSpace)space);
        for (uint32_t k = 0; k < argand_color_channel_count(back); ++k) {
            ArgandColorChannel of;
            OK(argand_color_channel(back, k, &of));
            CHECK(of.name && of.minimum <= of.low && of.low < of.high && of.high <= of.maximum && of.turns == !strcmp(of.name, "hue"));
        }
        ArgandColorChannel none;
        REFUSED(argand_color_channel(back, argand_color_channel_count(back), &none));
    }
    CHECK(!argand_color_space_name((ArgandColorSpace)7) && !argand_color_channel_count((ArgandColorSpace)-1));
    /* What a track can be set to holds all of sRGB. */
    for (int i = 0; i < 4096; ++i) {
        ArgandColor lch, lab;
        const ArgandColor from = argand_color_from_rgba((ArgandRgba){(uint8_t)((i >> 8) * 17), (uint8_t)((i >> 4 & 15) * 17), (uint8_t)((i & 15) * 17), 255});
        OK(argand_color_convert(from, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &lch));
        OK(argand_color_convert(from, ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &lab));
        CHECK(lch.channel[1] < 0.34 && fabs(lab.channel[1]) < 0.34 && fabs(lab.channel[2]) < 0.34);
    }
}

/* ---- options ---------------------------------------------------------- */

static void options(void)
{
    ArgandColorPicker *p = NULL;
    const ArgandRgba red = {255, 0, 0, 255};
    const ArgandNamedPalette empty = {.name = {"none", 4}}, broken = {.name = {"\xff", 1}, .colors = {&red, 1}};
    const char *words[ARGAND_COLOR_WORDS] = {[ARGAND_COLOR_WORD_HEX] = "\xc3"};
    const ArgandColorPickerOptions bad[] = {
        {.form = (ArgandColorPickerForm)8}, {.form = (ArgandColorPickerForm)-1}, {.parts = 512}, {.spaces = 128}, {.channel = 5}, {.glyphs = (ArgandGlyphStyle)(ARGAND_GLYPHS_SHAPES_SEXTANTS + 1)}, {.palette_sets = 8}, {.give_sets = 8}, {.gamut = ARGAND_GAMUT_REJECT}, {.gamut = (ArgandGamutPolicy)-1}, {.gamut = (ArgandGamutPolicy)(ARGAND_GAMUT_DEFAULT + 1)},
        {.palette_count = 1}, {.palettes = &empty, .palette_count = 1}, {.palettes = &broken, .palette_count = 1}, {.title = "\xe2\x82"}, {.words = words},
        {.form = ARGAND_COLOR_PICKER_SWATCHES_ONLY, .palette = 57}, {.form = ARGAND_COLOR_PICKER_SWATCHES_ONLY, .palette_sets = ARGAND_COLOR_PICKER_PAGES, .palette = 9}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) REFUSED(argand_color_picker_create(NULL, &bad[i], oklch(0.5, 0.1, 20), &p));
    REFUSED(argand_color_picker_create(NULL, NULL, (ArgandColor){.space = (ArgandColorSpace)12, .alpha = 1}, &p));
    REFUSED(argand_color_picker_create(NULL, NULL, oklch(NAN, 0, 0), &p));
    REFUSED(argand_color_picker_create(NULL, NULL, oklch(0.5, 0.1, 20), NULL));
    CHECK(!p);
    OK(argand_color_picker_create(NULL, NULL, oklch(0.5, 0.1, 20), &p));
    CHECK(argand_color_picker_palette_count(p) == 57);
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) REFUSED(argand_color_picker_configure(p, &bad[i]));
    /* What is refused leaves it as it was, and what is taken is copied. */
    CHECK(argand_picker_same(argand_color_picker_color(p), oklch(0.5, 0.1, 20)) && p->options.parts == ARGAND_COLOR_PICKER_ALL);
    {
        char title[] = "ink", name[] = "Mine / of today";
        ArgandRgba colors[] = {{1, 2, 3, 255}, {4, 5, 6, 255}};
        const ArgandNamedPalette own = {.name = {name, strlen(name)}, .colors = {colors, 2}, .ink = {9, 9, 9, 255}};
        OK(argand_color_picker_configure(p, &(ArgandColorPickerOptions){.title = title, .palettes = &own, .palette_count = 1}));
        memset(title, 'x', 3);
        memset(name, 'x', sizeof name - 1);
        memset(colors, 0, sizeof colors);
    }
    ArgandByteView name;
    ArgandPagePalette page;
    OK(argand_color_picker_palette(p, 0, &page, &name));
    CHECK(argand_color_picker_palette_count(p) == 58 && name.count == 4 && !memcmp(name.data, "Mine", 4) && hex(page.roles[ARGAND_PAGE_INK]) == 0x010203 && hex(page.roles[ARGAND_PAGE_A]) == 0x040506 && !strcmp(p->options.title, "ink"));
    OK(argand_color_picker_palette(p, 1, &page, &name));
    CHECK(!strcmp(page.name, "velvet") && name.count == strlen(page.title));
    CHECK(argand_color_picker_palette(p, 58, &page, &name) == ARGAND_RESULT_OUT_OF_RANGE && argand_color_picker_show_palette(p, 58) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_color_picker_destroy(p);
    argand_color_picker_destroy(NULL);
    for (int k = 0; k < ARGAND_COLOR_WORDS; ++k) CHECK(argand_color_picker_word((ArgandColorPickerWord)k));
    CHECK(!argand_color_picker_word(ARGAND_COLOR_WORDS));
    /* The table is the file's; the page palettes' test compares them. */
    ArgandNamedPalette shipped;
    size_t index;
    for (size_t i = 0; i < argand_shipped_palette_count(); ++i) {
        OK(argand_shipped_palette_get(i, &shipped));
        CHECK(argand_shipped_palette_find(shipped.id, &index) == ARGAND_RESULT_OK && index == i);
    }
    CHECK(argand_shipped_palette_get(48, &shipped) == ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(argand_shipped_palette_find((ArgandByteView){"nothing", 7}, &index));
    REFUSED(argand_shipped_palette_find((ArgandByteView){"", 0}, &index));
}

/* ---- every form at every size ----------------------------------------- */

static void sizes(void)
{
    static const ArgandColorSpace spaces[] = {ARGAND_COLOR_OKLCH, ARGAND_COLOR_SRGB, ARGAND_COLOR_CMYK, ARGAND_COLOR_HSV};
    unsigned drawn = 0;
    for (int form = 0; form <= ARGAND_COLOR_PICKER_SWATCHES_ONLY; ++form)
        for (int dialog = 0; dialog < 2; ++dialog)
            for (int k = 0; k < 4; ++k) {
                ArgandColor color = oklch(0.7, 0.2, 150);
                OK(argand_color_convert(color, spaces[k], ARGAND_GAMUT_CLIP, &color));
                Page page;
                page_open(&page, &(ArgandColorPickerOptions){.form = (ArgandColorPickerForm)form, .dialog = dialog != 0, .title = "a title", .give = true, .glyphs = ARGAND_GLYPHS_CELL}, color, (ArgandCellRect){{3, 2}, {1, 1}});
                for (uint32_t w = 0; w <= 110; w += w < 12 ? 1 : 7)
                    for (uint32_t h = 0; h <= 40; h += h < 6 ? 1 : 3) {
                        page.area.size = (ArgandCellSize){w, h};
                        for (int turn = 0; turn < 2; ++turn) {
                            if (turn) (void)key(&page, 'p', 0);
                            page_draw(&page);
                            ++drawn;
                            /* Nothing beside it is touched, and all that can be pressed lies in it. */
                            for (uint32_t y = 0; y < screen.rows; ++y)
                                for (uint32_t x = 0; x < screen.columns; ++x)
                                    if (x < 3 || y < 2 || x >= 3 + w || y >= 2 + h) {
                                        const ArgandCellView cell = cell_at(&page, (int)x, (int)y);
                                        CHECK(!cell.glyph.count && hex(cell.style.background) == 0x010203);
                                    }
                        }
                        if (form <= ARGAND_COLOR_PICKER_WHEEL) (void)key(&page, ARGAND_KEY_ESCAPE, 0);
                    }
                page_close(&page);
            }
    printf("color picker: 8 forms, %u pictures, nothing beside them touched\n", drawn);
}

/* ---- places ----------------------------------------------------------- */

static bool knob_there(const Page *page, int x, int y)
{
    const ArgandCellView cell = cell_at(page, x, y);
    return cell.glyph.count == 3 && !memcmp(cell.glyph.data, "\xe2\x97\x8f", 3);
}

/* A press on any cell of a field, a wheel or a track puts the knob there, and the color is what was drawn there. */
static void places(void)
{
    unsigned pressed = 0;
    for (int form = ARGAND_COLOR_PICKER_FIELD_ONLY; form <= ARGAND_COLOR_PICKER_TRACK_ONLY; ++form)
        for (int space = 0; space < 7; ++space) {
            if (form == ARGAND_COLOR_PICKER_FIELD_ONLY && argand_picker_axes((ArgandColorSpace)space).across < 0) continue;
            for (int k = 0; k < (form == ARGAND_COLOR_PICKER_TRACK_ONLY ? 4 : 1); ++k) {
                if (form == ARGAND_COLOR_PICKER_TRACK_ONLY && k >= (int)argand_color_channel_count((ArgandColorSpace)space)) continue;
                ArgandColor color = oklch(0.6, 0.08, 40);
                OK(argand_color_convert(color, (ArgandColorSpace)space, ARGAND_GAMUT_CLIP, &color));
                Page page;
                page_open(&page, &(ArgandColorPickerOptions){.form = (ArgandColorPickerForm)form, .channel = (uint32_t)k, .glyphs = ARGAND_GLYPHS_CELL}, color, (ArgandCellRect){{5, 4}, {31, form == ARGAND_COLOR_PICKER_TRACK_ONLY ? 1 : 13}});
                const PickerHit area = *find(&page, form == ARGAND_COLOR_PICKER_FIELD_ONLY ? PICKER_HIT_FIELD : form == ARGAND_COLOR_PICKER_WHEEL_ONLY ? PICKER_HIT_WHEEL : PICKER_HIT_TRACK, -1);
                for (int y = area.y; y < area.y + area.h; ++y)
                    for (int x = area.x; x < area.x + area.w; ++x) {
                        if (form == ARGAND_COLOR_PICKER_WHEEL_ONLY && argand_picker_polar((ArgandPoint){x - area.x + 0.5, y - area.y + 0.5}, area.w, area.h).out > 1) continue;
                        ArgandRgba there = cell_at(&page, x, y).style.background;
                        const bool same_base = pointer(&page, ARGAND_EVENT_POINTER_DOWN, x, y, ARGAND_BUTTON_PRIMARY).changes & ARGAND_COLOR_PICKER_CHANGED;
                        (void)pointer(&page, ARGAND_EVENT_POINTER_UP, x, y, ARGAND_BUTTON_PRIMARY);
                        if (!knob_there(&page, x, y)) {
                            char text[ARGAND_COLOR_TEXT_BYTES];
                            OK(argand_color_format(argand_color_picker_color(page.picker), text, sizeof text, NULL));
                            fprintf(stderr, "form %d %s channel %d: no knob at %d,%d with %s\n", form, argand_color_space_name((ArgandColorSpace)space), k, x - area.x, y - area.y, text);
                        }
                        CHECK(knob_there(&page, x, y));
                        const ArgandColor now = argand_color_picker_color(page.picker);
                        const ArgandRgba shown = argand_picker_shown(now, ARGAND_GAMUT_CLIP);
                        /* A value in a cell is rounded, so the color is near the one drawn, and a step is at most a cell. */
                        if (same_base && argand_picker_in_gamut(now, NULL) && form == ARGAND_COLOR_PICKER_TRACK_ONLY)
                            CHECK(abs(shown.red - there.red) < 30 && abs(shown.green - there.green) < 30 && abs(shown.blue - there.blue) < 30);
                        ++pressed;
                    }
                page_close(&page);
            }
        }
    printf("color picker: %u cells pressed, the knob at each\n", pressed);
}

/* ---- keys and typing -------------------------------------------------- */

static void keys(void)
{
    Page page;
    page_open(&page, &(ArgandColorPickerOptions){.dialog = true, .title = "foreground"}, oklch(0.6, 0.1, 250), (ArgandCellRect){{2, 1}, {96, 33}});
    CHECK(written(&page, "foreground") && written(&page, "enter: keep") && written(&page, "linear RGB") && written(&page, "split complement") && written(&page, "chroma across, lightness up"));
    /* The field's arrows are its two channels; Shift goes far, Alt a little. */
    CHECK(key(&page, ARGAND_KEY_RIGHT, 0).changes == ARGAND_COLOR_PICKER_CHANGED && near(channel(&page, 1), 0.105));
    (void)key(&page, ARGAND_KEY_UP, 0);
    CHECK(near(channel(&page, 0), 0.62));
    (void)key(&page, ARGAND_KEY_DOWN, ARGAND_MOD_SHIFT);
    CHECK(near(channel(&page, 0), 0.42));
    (void)key(&page, ARGAND_KEY_DOWN, ARGAND_MOD_ALT);
    CHECK(near(channel(&page, 0), 0.418));
    /* From the field to the lightness, where a digit begins a number and its text comes after. */
    CHECK(key(&page, ARGAND_KEY_TAB, 0).consume);
    ArgandColorPickerReply reply = key(&page, '0', 0);
    CHECK(!reply.consume && argand_color_picker_typing(page.picker, NULL));
    (void)type(&page, "0.75");
    ArgandByteView typed;
    CHECK(argand_color_picker_typing(page.picker, &typed) && typed.count == 4);
    CHECK(key(&page, ARGAND_KEY_ENTER, 0).changes == ARGAND_COLOR_PICKER_CHANGED && near(channel(&page, 0), 0.75) && !argand_color_picker_typing(page.picker, NULL));
    /* What is no number is refused and said; one beyond the limits stands at the limit. */
    (void)key(&page, '-', 0);
    (void)type(&page, "-.-");
    reply = key(&page, ARGAND_KEY_ENTER, 0);
    CHECK(reply.changes == ARGAND_COLOR_PICKER_REFUSED && reply.refused == ARGAND_COLOR_WORD_BAD_NUMBER && !strncmp(reply.text.data, "lightness takes a number.", reply.text.count) && near(channel(&page, 0), 0.75));
    CHECK(written(&page, "lightness takes a number."));
    (void)key(&page, '9', 0);
    (void)type(&page, "9");
    (void)key(&page, ARGAND_KEY_ENTER, 0);
    CHECK(near(channel(&page, 0), 1) && !written(&page, "takes a number"));
    /* A hue goes round. */
    (void)key(&page, ARGAND_KEY_TAB, 0);
    (void)key(&page, ARGAND_KEY_TAB, 0);
    for (int i = 0; i < 23; ++i) (void)key(&page, ARGAND_KEY_RIGHT, 0);
    CHECK(near(channel(&page, 2), 5));
    (void)key(&page, ARGAND_KEY_LEFT, ARGAND_MOD_SHIFT);
    CHECK(near(channel(&page, 2), 315));
    /* A color typed: digits go into the space in use, a named space is gone to. */
    (void)key(&page, '#', 0);
    (void)type(&page, "#ff8800");
    CHECK(key(&page, ARGAND_KEY_ENTER, 0).changes == ARGAND_COLOR_PICKER_CHANGED);
    CHECK(argand_color_picker_color(page.picker).space == ARGAND_COLOR_OKLCH && hex(argand_picker_shown(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP)) == 0xff8800 && written(&page, "#ff8800"));
    (void)key(&page, '#', 0);
    (void)type(&page, "#hsl 200 0.5 0.6");
    (void)key(&page, ARGAND_KEY_ENTER, 0);
    CHECK(argand_color_picker_color(page.picker).space == ARGAND_COLOR_HSL && near(channel(&page, 0), 200) && written(&page, "saturation across, lightness up"));
    (void)key(&page, '#', 0);
    (void)type(&page, "blue");
    reply = key(&page, ARGAND_KEY_ENTER, 0);
    CHECK(reply.changes == ARGAND_COLOR_PICKER_REFUSED && reply.refused == ARGAND_COLOR_WORD_BAD_COLOR && near(channel(&page, 0), 200));
    /* Each space by its key, with the same look. */
    static const struct { char key; ArgandColorSpace space; } spaces[] = {{'o', ARGAND_COLOR_OKLCH}, {'l', ARGAND_COLOR_OKLAB}, {'r', ARGAND_COLOR_SRGB}, {'i', ARGAND_COLOR_LINEAR_SRGB}, {'h', ARGAND_COLOR_HSL}, {'v', ARGAND_COLOR_HSV}, {'c', ARGAND_COLOR_CMYK}};
    const uint32_t look = hex(argand_picker_shown(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP));
    (void)key(&page, ARGAND_KEY_ESCAPE, 0);  /* back to the color from before: typing nothing */
    OK(argand_color_picker_set_color(page.picker, argand_color_from_rgba(rgb(look))));
    for (int i = 0; i < 7; ++i) {
        (void)key(&page, (uint32_t)spaces[i].key, 0);
        const ArgandRgba shown = argand_picker_shown(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP);
        CHECK(argand_color_picker_color(page.picker).space == spaces[i].space && abs((int)(hex(shown) >> 16) - (int)(look >> 16)) <= 1);
    }
    /* Outside what a screen shows: said, and the nearest is one key away. */
    OK(argand_color_picker_set_color(page.picker, oklch(0.7, 0.3, 200)));
    page_draw(&page);
    CHECK(written(&page, "outside sRGB, shown as #") && written(&page, "n: take the nearest, #"));
    CHECK(key(&page, 'n', 0).changes == ARGAND_COLOR_PICKER_CHANGED && fabs(channel(&page, 0) - 0.7) < 0.002);
    CHECK(!written(&page, "outside sRGB") && fabs(channel(&page, 2) - 200) < 1.5);
    CHECK(!key(&page, 'n', 0).changes);
    /* Copied as it is typed, and Enter and Escape. */
    OK(argand_color_picker_set_color(page.picker, oklch(0.5, 0.05, 20)));
    reply = key(&page, 'c', ARGAND_MOD_CONTROL);
    CHECK(reply.changes == ARGAND_COLOR_PICKER_COPIED && reply.text.count == strlen("oklch 0.5 0.05 20") && !memcmp(reply.text.data, "oklch 0.5 0.05 20", reply.text.count) && written(&page, "Copied oklch 0.5 0.05 20"));
    CHECK(key(&page, ARGAND_KEY_ENTER, 0).changes == ARGAND_COLOR_PICKER_KEPT);
    CHECK(key(&page, ARGAND_KEY_ESCAPE, 0).changes == (ARGAND_COLOR_PICKER_LEFT | ARGAND_COLOR_PICKER_CHANGED) && argand_picker_same(argand_color_picker_color(page.picker), oklch(0.6, 0.1, 250)));
    CHECK(key(&page, ARGAND_KEY_ESCAPE, 0).changes == ARGAND_COLOR_PICKER_LEFT);
    CHECK(click(&page, PICKER_HIT_KEEP, -1).changes == ARGAND_COLOR_PICKER_KEPT && click(&page, PICKER_HIT_BACK, -1).changes == ARGAND_COLOR_PICKER_LEFT);
    CHECK(pointer(&page, ARGAND_EVENT_POINTER_DOWN, 110, 40, ARGAND_BUTTON_PRIMARY).changes == ARGAND_COLOR_PICKER_KEPT);
    page_close(&page);

    /* A color without an alpha keeps it at 1 and says so. */
    page_open(&page, &(ArgandColorPickerOptions){.opaque = true}, (ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {0.6, 0.1, 250}, .alpha = 0.4}, (ArgandCellRect){{0, 0}, {90, 28}});
    CHECK(near(channel(&page, ALPHA), 1) && written(&page, "always 1 here"));
    (void)key(&page, '#', 0);
    (void)type(&page, "#11223380");
    CHECK(key(&page, ARGAND_KEY_ENTER, 0).refused == ARGAND_COLOR_WORD_BAD_COLOR);
    page_close(&page);
}

/* ---- drags, the wheel and one step to undo ----------------------------- */

static void drags(void)
{
    Page page;
    page_open(&page, NULL, oklch(0.6, 0.1, 250), (ArgandCellRect){{0, 0}, {90, 28}});
    const PickerHit hue = *find(&page, PICKER_HIT_TRACK, 2);
    ArgandColorPickerReply reply = pointer(&page, ARGAND_EVENT_POINTER_DOWN, hue.x + 5, hue.y, ARGAND_BUTTON_PRIMARY);
    CHECK(reply.changes == (ARGAND_COLOR_PICKER_HELD | ARGAND_COLOR_PICKER_CHANGED) && reply.capture == ARGAND_CAPTURE_TAKE);
    const double first = channel(&page, 2);
    /* A color the program sets back as #rrggbb while it is dragged changes nothing. */
    ArgandColor back = argand_color_from_rgba(argand_picker_shown(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP));
    OK(argand_color_picker_set_color(page.picker, back));
    CHECK(near(channel(&page, 2), first) && argand_color_picker_color(page.picker).space == ARGAND_COLOR_OKLCH);
    CHECK(pointer(&page, ARGAND_EVENT_POINTER_MOVE, hue.x + 20, hue.y + 9, 0).changes == ARGAND_COLOR_PICKER_CHANGED && channel(&page, 2) > first);
    CHECK(!pointer(&page, ARGAND_EVENT_POINTER_MOVE, hue.x + 20, hue.y + 3, 0).changes);
    (void)pointer(&page, ARGAND_EVENT_POINTER_MOVE, hue.x + 900, hue.y, 0);
    CHECK(near(channel(&page, 2), 360));
    CHECK(pointer(&page, ARGAND_EVENT_POINTER_UP, 0, 0, ARGAND_BUTTON_PRIMARY).changes == ARGAND_COLOR_PICKER_RELEASED);
    CHECK(!pointer(&page, ARGAND_EVENT_POINTER_MOVE, hue.x + 3, hue.y, 0).paint);
    /* A key that goes to a space with no field, or with other channels, while the pointer holds one: what is held is no
     * longer there to be moved, and it is let go as ever. */
    static const int held[2] = {PICKER_HIT_FIELD, PICKER_HIT_TRACK};
    for (int i = 0; i < 2; ++i) {
        OK(argand_color_picker_set_color(page.picker, oklch(0.6, 0.1, 250)));
        page_draw(&page);
        const PickerHit part = *find(&page, held[i], 0);
        (void)pointer(&page, ARGAND_EVENT_POINTER_DOWN, part.x + 5, part.y, ARGAND_BUTTON_PRIMARY);
        (void)key(&page, 'r', 0);
        const ArgandColor before = argand_color_picker_color(page.picker);
        CHECK(before.space != ARGAND_COLOR_OKLCH);
        CHECK(!pointer(&page, ARGAND_EVENT_POINTER_MOVE, part.x + 12, part.y + 3, 0).changes);
        const ArgandColor after = argand_color_picker_color(page.picker);
        CHECK(after.space == before.space && near(after.channel[0], before.channel[0]) && near(after.channel[1], before.channel[1]) && near(after.channel[2], before.channel[2]));
        CHECK(pointer(&page, ARGAND_EVENT_POINTER_UP, 0, 0, ARGAND_BUTTON_PRIMARY).changes == ARGAND_COLOR_PICKER_RELEASED);
        (void)key(&page, 'o', 0);
    }
    /* The wheel turns the track it is over. */
    const double alpha = channel(&page, ALPHA);
    const PickerHit clear = *find(&page, PICKER_HIT_TRACK, ALPHA);
    reply = send(&page, (ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.dy = 1}}, clear.x, clear.y);
    CHECK(reply.consume && near(channel(&page, ALPHA), alpha - 0.02));
    CHECK(!send(&page, (ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.dy = 1}}, 1, 27).consume);
    page_close(&page);

    /* Round the wheel, and beyond its edge the hue follows still. */
    page_open(&page, &(ArgandColorPickerOptions){.form = ARGAND_COLOR_PICKER_WHEEL_ONLY}, oklch(0.7, 0.1, 20), (ArgandCellRect){{0, 0}, {40, 20}});
    (void)pointer(&page, ARGAND_EVENT_POINTER_DOWN, 30, 9, ARGAND_BUTTON_PRIMARY);
    (void)pointer(&page, ARGAND_EVENT_POINTER_MOVE, 20, -60, 0);
    CHECK(fabs(channel(&page, 2) - 90) < 1 && near(channel(&page, 1), 0.34) && near(channel(&page, 0), 0.7));
    (void)pointer(&page, ARGAND_EVENT_POINTER_UP, 0, 0, ARGAND_BUTTON_PRIMARY);
    (void)key(&page, ARGAND_KEY_LEFT, 0);
    (void)key(&page, ARGAND_KEY_DOWN, ARGAND_MOD_SHIFT);
    CHECK(fabs(channel(&page, 2) - 85) < 1 && fabs(channel(&page, 1) - 0.272) < 1e-6);
    page_close(&page);
}

/* What a program does to it: undo, its own colors while they fade, and the rule for what no screen shows. */
static void programs(void)
{
    Page page;
    const ArgandColor vivid = oklch(0.5, 0.3, 185);
    page_open(&page, NULL, vivid, (ArgandCellRect){{0, 0}, {90, 28}});
    char clipped[10], reduced[10];
    snprintf(clipped, sizeof clipped, "#%06x", hex(argand_picker_shown(vivid, ARGAND_GAMUT_CLIP)));
    snprintf(reduced, sizeof reduced, "#%06x", hex(argand_picker_shown(vivid, ARGAND_GAMUT_REDUCE_CHROMA)));
    CHECK(strcmp(clipped, reduced) && written(&page, clipped));
    OK(argand_color_picker_configure(page.picker, &(ArgandColorPickerOptions){.gamut = ARGAND_GAMUT_REDUCE_CHROMA}));
    page_draw(&page);
    CHECK(written(&page, reduced) && !written(&page, clipped));
    /* There and back while it runs: the default of a gamut is reduced chroma, zero clips. The nearest color, which is
     * written beside it, has its chroma reduced either way. */
    OK(argand_color_picker_configure(page.picker, &(ArgandColorPickerOptions){0}));
    page_draw(&page);
    CHECK(written(&page, clipped));
    OK(argand_color_picker_configure(page.picker, &(ArgandColorPickerOptions){.gamut = ARGAND_GAMUT_DEFAULT}));
    page_draw(&page);
    CHECK(written(&page, reduced) && !written(&page, clipped));
    OK(argand_color_picker_configure(page.picker, &(ArgandColorPickerOptions){.gamut = ARGAND_GAMUT_REDUCE_CHROMA}));
    page_draw(&page);
    /* In another space it looks the same. */
    (void)key(&page, 'r', 0);
    CHECK(argand_color_picker_color(page.picker).space == ARGAND_COLOR_SRGB && written(&page, reduced));
    /* Undo: the color in the space it had, though it shows as the one that is there. */
    OK(argand_color_picker_set_color(page.picker, argand_color_picker_color(page.picker)));
    OK(argand_color_picker_restore(page.picker, vivid));
    page_draw(&page);
    CHECK(argand_picker_same(argand_color_picker_color(page.picker), vivid) && written(&page, "chroma"));
    CHECK(argand_color_picker_restore(page.picker, (ArgandColor){.space = (ArgandColorSpace)9}) == ARGAND_RESULT_INVALID_ARGUMENT && argand_color_picker_restore(NULL, vivid) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Its own colors, and nothing else of it. */
    ArgandPagePalette ember;
    size_t at;
    OK(argand_page_palette_find("ember", &at));
    OK(argand_page_palette_get(at, &ember));
    (void)key(&page, ARGAND_KEY_TAB, 0);
    const int part = page.picker->part;
    OK(argand_color_picker_set_page(page.picker, &ember));
    CHECK(page.picker->part == part && page.picker->options.gamut == ARGAND_GAMUT_REDUCE_CHROMA && !memcmp(page.picker->role, ember.roles, sizeof ember.roles) && argand_color_picker_set_page(NULL, &ember) == ARGAND_RESULT_INVALID_ARGUMENT);
    page_close(&page);
}

/* ---- palettes and the colors that go with it --------------------------- */

static void palettes(void)
{
    /* Palettes and nothing else: there is no color space to open on. */
    Page alone;
    page_open(&alone, &(ArgandColorPickerOptions){.parts = ARGAND_COLOR_PICKER_PALETTES | ARGAND_COLOR_PICKER_HINTS, .give = true}, oklch(0.5, 0.1, 20), (ArgandCellRect){{0, 0}, {60, 18}});
    CHECK(written(&alone, "Velvet Circuitry") && written(&alone, "u: use this palette") && !written(&alone, "OKLCH") && !written(&alone, "lightness"));
    CHECK(!key(&alone, 'l', 0).changes && argand_color_picker_color(alone.picker).space == ARGAND_COLOR_OKLCH);
    page_close(&alone);
    /* Round a wheel the page stays as it is. */
    page_open(&alone, &(ArgandColorPickerOptions){.form = ARGAND_COLOR_PICKER_WHEEL_ONLY}, oklch(0.5, 0.1, 20), (ArgandCellRect){{4, 2}, {40, 20}});
    CHECK(hex(cell_at(&alone, 4, 2).style.background) == 0x010203 && hex(cell_at(&alone, 43, 21).style.background) == 0x010203);
    page_close(&alone);

    const ArgandRgba colors[] = {rgb(0x112233), rgb(0x445566), rgb(0x778899)};
    const ArgandNamedPalette own = {.id = {"mine", 4}, .name = {"Mine", 4}, .colors = {colors, 3}};
    Page page;
    page_open(&page, &(ArgandColorPickerOptions){.palettes = &own, .palette_count = 1, .give = true, .given = 2, .give_sets = ARGAND_COLOR_PICKER_OWN | ARGAND_COLOR_PICKER_PAGES}, (ArgandColor){.space = ARGAND_COLOR_HSL, .channel = {10, 0.5, 0.5}, .alpha = 0.5},
              (ArgandCellRect){{0, 0}, {90, 28}});
    CHECK(!key(&page, 'p', 0).changes && written(&page, "The colors of Mine. Click one to take it.") && written(&page, "Velvet Circuitry") && written(&page, "#445566") && written(&page, "u: use this palette"));
    (void)key(&page, ARGAND_KEY_RIGHT, 0);
    CHECK(key(&page, ' ', 0).changes == ARGAND_COLOR_PICKER_CHANGED && hex(argand_picker_shown(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP)) == 0x445566);
    CHECK(argand_color_picker_color(page.picker).space == ARGAND_COLOR_HSL && near(channel(&page, ALPHA), 0.5));
    /* Left of the first column is the list. */
    (void)key(&page, ARGAND_KEY_LEFT, 0);
    (void)key(&page, ARGAND_KEY_LEFT, 0);
    (void)key(&page, ARGAND_KEY_DOWN, 0);
    CHECK(written(&page, "The colors of Velvet Circuitry.") && written(&page, "the palette in use") && !written(&page, "u: use"));
    (void)key(&page, ARGAND_KEY_DOWN, 0);
    ArgandColorPickerReply reply = key(&page, 'u', 0);
    CHECK(reply.changes == ARGAND_COLOR_PICKER_GIVEN && reply.palette == 2);
    ArgandPagePalette tidal;
    OK(argand_color_picker_palette(page.picker, reply.palette, &tidal, NULL));
    CHECK(!strcmp(tidal.name, "tidal"));
    CHECK(click(&page, PICKER_HIT_GIVE, -1).changes == ARGAND_COLOR_PICKER_GIVEN);
    (void)key(&page, ARGAND_KEY_END, 0);
    CHECK(page.picker->palette == 57 && written(&page, "ground") && !written(&page, "use this palette"));
    /* One of no set that can be given is refused by name. */
    reply = key(&page, 'u', 0);
    CHECK(reply.changes == ARGAND_COLOR_PICKER_REFUSED && reply.refused == ARGAND_COLOR_WORD_CANNOT_GIVE && strstr(page.picker->said, "cannot be used here.") && strlen(page.picker->said) > 22);
    (void)key(&page, ARGAND_KEY_HOME, 0);
    (void)key(&page, ARGAND_KEY_PAGE_DOWN, 0);
    CHECK(page.picker->palette == (size_t)page.picker->palette_rows - 1);
    const PickerHit list = *find(&page, PICKER_HIT_PALETTE, -1);
    CHECK(send(&page, (ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.dy = 1}}, list.x, list.y).consume && page.picker->palette_first == 3);
    /* The colors that go with it stay while one after another is tried. */
    (void)key(&page, 'o', 0);
    OK(argand_color_picker_set_color(page.picker, oklch(0.7, 0.1, 30)));
    (void)key(&page, 'm', 0);
    CHECK(written(&page, "arrows, then space or a click: take it"));
    ArgandRgba kept[MATCHES];
    memcpy(kept, page.picker->match_shown, sizeof kept);
    CHECK(key(&page, ' ', 0).changes == ARGAND_COLOR_PICKER_CHANGED && fabs(channel(&page, 2) - 210) < 1);
    CHECK(!memcmp(kept, page.picker->match_shown, sizeof kept));
    (void)key(&page, ARGAND_KEY_RIGHT, 0);
    (void)key(&page, ' ', 0);
    CHECK(fabs(channel(&page, 2) - 180) < 1);
    (void)click(&page, PICKER_HIT_MATCH, MATCH_TEXT);
    CHECK(near(channel(&page, ALPHA), 1) && page.picker->match_far >= 4.5);
    const PickerHit *hit = find(&page, PICKER_HIT_MATCH, MATCH_DARKER);
    reply = pointer(&page, ARGAND_EVENT_POINTER_DOWN, hit->x, hit->y, ARGAND_BUTTON_SECONDARY);
    CHECK(reply.changes == ARGAND_COLOR_PICKER_COPIED && reply.text.count > 8 && !memcmp(reply.text.data, "oklch 0.6", 9));
    /* A grey has no hue to turn. */
    OK(argand_color_picker_set_color(page.picker, oklch(0.5, 0, 0)));
    page_draw(&page);
    CHECK(written(&page, "a grey goes with every hue") && !find(&page, PICKER_HIT_MATCH, 0));
    page_close(&page);

    page_open(&page, &(ArgandColorPickerOptions){.form = ARGAND_COLOR_PICKER_SWATCHES_ONLY, .palettes = &own, .palette_count = 1}, oklch(0.5, 0.1, 20), (ArgandCellRect){{0, 0}, {30, 2}});
    CHECK(hex(cell_at(&page, 2, 1).style.background) == 0x112233 && hex(cell_at(&page, 29, 0).style.background) == 0x778899);
    (void)pointer(&page, ARGAND_EVENT_POINTER_DOWN, 15, 1, ARGAND_BUTTON_PRIMARY);
    CHECK(hex(argand_picker_shown(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP)) == 0x445566);
    page_close(&page);
}

/* ---- sampling --------------------------------------------------------- */

static bool only_glyphs(const Page *page, const PickerHit *area, const char *allowed)
{
    for (int y = area->y; y < area->y + area->h; ++y)
        for (int x = area->x; x < area->x + area->w; ++x) {
            const ArgandCellView cell = cell_at(page, x, y);
            if (cell.glyph.count && !(cell.glyph.count == 3 && (!memcmp(cell.glyph.data, allowed, 3) || !memcmp(cell.glyph.data, "\xe2\x97\x8f", 3)))) return false;
        }
    return true;
}

static void sampling(void)
{
    Page page;
    page_open(&page, NULL, oklch(0.6, 0.1, 250), (ArgandCellRect){{0, 0}, {90, 28}});
    const unsigned first = page.picker->samples;
    CHECK(first > 1000);
    for (int i = 0; i < 5; ++i) page_draw(&page);
    (void)key(&page, ARGAND_KEY_TAB, 0);
    CHECK(page.picker->samples == first);
    /* The chroma goes over the field and its own track: the two other tracks and the alpha's are sampled again. */
    (void)key(&page, ARGAND_KEY_TAB, 0);
    (void)key(&page, ARGAND_KEY_RIGHT, 0);
    const unsigned step = page.picker->samples - first;
    CHECK(step > 0 && step < first / 4);
    /* A tree with a glyph style of its own has the picker in it. */
    static const struct { ArgandGlyphStyle style; const char *glyph; } styles[] = {{ARGAND_GLYPHS_HALF_BLOCK, "\xe2\x96\x80"}, {ARGAND_GLYPHS_CELL, " "}};
    const PickerHit field = *find(&page, PICKER_HIT_FIELD, -1);
    CHECK(!only_glyphs(&page, &field, styles[0].glyph));
    for (int i = 0; i < 2; ++i) {
        OK(argand_tree_set_glyph_style(page.tree, styles[i].style));
        page_draw(&page);
        CHECK(only_glyphs(&page, &field, i ? "\xe2\x97\x8f" : styles[i].glyph));
    }
    OK(argand_tree_set_glyph_style(page.tree, ARGAND_GLYPHS_AS_DRAWN));
    OK(argand_color_picker_configure(page.picker, &(ArgandColorPickerOptions){.glyphs = ARGAND_GLYPHS_HALF_BLOCK}));
    page_draw(&page);
    CHECK(only_glyphs(&page, &field, styles[0].glyph));
    page_close(&page);
    printf("color picker: %u samples for a sheet, %u for a step of the chroma, none for five more pictures\n", first, step);
}

/* ---- the component ---------------------------------------------------- */

typedef struct Told { unsigned count; ArgandColorPickerEvent last; ArgandNodeId source; } Told;
static void told(ArgandTree *tree, Told *out)
{
    ArgandIntentView view;
    while (argand_tree_peek_intent(tree, &view)) {
        OK(argand_color_picker_event_decode(view, &out->last));
        out->source = view.source;
        ++out->count;
        argand_tree_pop_intent(tree);
    }
}

static ArgandDispatchResult strike(ArgandTree *tree, uint32_t code, const char *text)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = code, .state = ARGAND_KEY_PRESS}};
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    ArgandDispatchResult result;
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){text, text ? strlen(text) : 0}, &policy, &result));
    return result;
}

static void component(void)
{
    ArgandTree *tree;
    ArgandNodeId root, node[2];
    ArgandColor color;
    const ArgandMountOptions mount = {.enabled = true, .focusable = true, .hit_testable = true};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.grow_columns = true, .grow_rows = true}}, &root));
    OK(argand_color_picker_view_mount(tree, root, mount, &(ArgandColorPickerOptions){.form = ARGAND_COLOR_PICKER_STRIP}, oklch(0.6, 0.1, 250), &node[0]));
    OK(argand_color_picker_view_mount(tree, root, mount, &(ArgandColorPickerOptions){.form = ARGAND_COLOR_PICKER_TRACK_ONLY, .channel = 2}, oklch(0.6, 0.1, 250), &node[1]));
    ArgandNodeId none = {0};
    REFUSED(argand_color_picker_view_mount(tree, root, mount, &(ArgandColorPickerOptions){.parts = 1u << 30}, oklch(0.6, 0.1, 250), &none));
    CHECK(!none.tree);
    OK(argand_tree_publish(tree, (ArgandCellSize){70, 6}));
    OK(argand_tree_set_focus(tree, node[0]));
    Told out = {0};
    told(tree, &out);
    CHECK(!out.count);
    (void)strike(tree, ARGAND_KEY_RIGHT, NULL);
    told(tree, &out);
    CHECK(out.count == 1 && out.last.changes == ARGAND_COLOR_PICKER_CHANGED && argand_node_same(out.source, node[0]) && near(out.last.color.channel[2], 255) && near(out.last.color.channel[0], 0.6));
    OK(argand_color_picker_view_get(tree, node[0], &color));
    CHECK(near(color.channel[2], 255));
    /* What a program sets is not reported. */
    OK(argand_color_picker_view_set(tree, node[1], color));
    OK(argand_tree_publish(tree, (ArgandCellSize){70, 6}));
    told(tree, &out);
    CHECK(out.count == 1);
    /* Text reaches what is being typed; then Tab goes through the channels and on to the next picker. */
    CHECK(strike(tree, '3', "3").text_delivered);
    (void)strike(tree, '0', "0");
    (void)strike(tree, ARGAND_KEY_ENTER, NULL);
    told(tree, &out);
    CHECK(out.count == 2 && near(out.last.color.channel[2], 30));
    for (int i = 0; i < 3 && argand_node_same(argand_tree_focus(tree), node[0]); ++i) (void)strike(tree, ARGAND_KEY_TAB, NULL);
    CHECK(argand_node_same(argand_tree_focus(tree), node[1]));
    (void)strike(tree, ARGAND_KEY_END, NULL);
    told(tree, &out);
    CHECK(out.count == 3 && near(out.last.color.channel[2], 360) && argand_node_same(out.source, node[1]));
    CHECK(!strike(tree, ARGAND_KEY_ESCAPE, NULL).consumed);
    OK(argand_color_picker_view_configure(tree, node[1], &(ArgandColorPickerOptions){.form = ARGAND_COLOR_PICKER_WHEEL_ONLY}));
    REFUSED(argand_color_picker_view_configure(tree, node[1], &(ArgandColorPickerOptions){.channel = 9}));
    REFUSED(argand_color_picker_view_get(tree, root, &color));
    REFUSED(argand_color_picker_view_set(tree, node[1], oklch(INFINITY, 0, 0)));
    OK(argand_tree_publish(tree, (ArgandCellSize){70, 20}));
    /* Only a whole payload of this kind is read. */
    char bytes[60] = {1};
    ArgandColorPickerEvent event;
    REFUSED(argand_color_picker_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_COLOR, .payload = {bytes, 48}}, &event));
    OK(argand_color_picker_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_COLOR, .payload = {bytes, 49}}, &event));
    REFUSED(argand_color_picker_event_decode((ArgandIntentView){.kind = 7, .payload = {bytes, 49}}, &event));
    bytes[8] = 7;
    REFUSED(argand_color_picker_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_COLOR, .payload = {bytes, 49}}, &event));
    argand_tree_destroy(tree);
}

static int next(int limit)
{
    static uint32_t seed = 20261214;
    seed = seed * 1664525u + 1013904223u;
    return (int)((seed >> 8) % (uint32_t)limit);
}

/* Any keys, presses and sizes in any order: no failure, and a color that is one. */
static void anything(void)
{
    static const uint32_t codes[] = {ARGAND_KEY_TAB, ARGAND_KEY_ENTER, ARGAND_KEY_ESCAPE, ARGAND_KEY_BACKSPACE, ARGAND_KEY_UP, ARGAND_KEY_DOWN, ARGAND_KEY_LEFT, ARGAND_KEY_RIGHT, ARGAND_KEY_HOME, ARGAND_KEY_END, ARGAND_KEY_PAGE_UP, ARGAND_KEY_PAGE_DOWN,
                                     ' ', '#', '1', '.', '-', 'a', 'o', 'l', 'r', 'i', 'h', 'v', 'c', 'p', 'm', 'n', 'u', 'z'};
    for (int form = 0; form <= ARGAND_COLOR_PICKER_SWATCHES_ONLY; ++form) {
        Page page;
        page_open(&page, &(ArgandColorPickerOptions){.form = (ArgandColorPickerForm)form, .dialog = form % 2 == 0, .give = true, .glyphs = ARGAND_GLYPHS_HALF_BLOCK}, oklch(0.6, 0.1, 250), (ArgandCellRect){{2, 1}, {90, 28}});
        for (int i = 0; i < 3000; ++i) {
            const int what = next(10), x = next(120) - 5, y = next(44) - 3;
            if (what < 5) (void)key(&page, codes[next((int)(sizeof codes / sizeof *codes))], next(8) ? 0 : (uint32_t)next(8));
            else if (what == 5) (void)type(&page, next(2) ? "0.5" : "\xc3\xa9#12");
            else if (what == 6) (void)pointer(&page, ARGAND_EVENT_POINTER_DOWN, x, y, next(4) ? ARGAND_BUTTON_PRIMARY : ARGAND_BUTTON_SECONDARY);
            else if (what == 7) (void)pointer(&page, ARGAND_EVENT_POINTER_MOVE, x, y, 0);
            else if (what == 8) (void)pointer(&page, ARGAND_EVENT_POINTER_UP, x, y, ARGAND_BUTTON_PRIMARY);
            else {
                page.area.size = (ArgandCellSize){(uint32_t)next(100), (uint32_t)next(40)};
                page.picker->painted = 0;
                page_draw(&page);
            }
            ArgandRgba shown;
            OK(argand_color_to_rgba(argand_color_picker_color(page.picker), ARGAND_GAMUT_CLIP, &shown));
        }
        page_close(&page);
    }
}

int main(void)
{
    words();
    options();
    sizes();
    places();
    keys();
    drags();
    programs();
    palettes();
    sampling();
    component();
    anything();
    return 0;
}
