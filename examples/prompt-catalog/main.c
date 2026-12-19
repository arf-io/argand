/* Prompt Catalog: prompt presentations, cursor modes, the typing-weather
 * link, status and indicator states, drawn with stock SDK components and
 * a look supplied as options and callbacks.
 *
 *   prompt_catalog <scene> <time_us> [--dump PATH] [--effects PATH] [--backdrop PATH]
 *
 * Each scene is an 80 x 24 screen over a solid environment (0x111018),
 * a header bar on row 0 and the stock compact prompt on the bottom rows. Scripted input is applied on
 * the scene clock. --effects writes the accepted-input records. --backdrop
 * paints a cell dump beneath everything, standing in for scene layers that
 * belong to other components (stars, fields, particle weather).
 */
#include "looks.h"

#include <argand/component.h>
#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/notification.h>
#include <argand/paint_mix.h>
#include <argand/paint_view.h>
#include <argand/present.h>
#include <argand/prompt.h>
#include <argand/prompt_material.h>
#include <argand/viewport.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})
enum { MAX_W = 160, MAX_H = 52 };
static uint32_t W = 80, H = 24;
static ArgandMotionPolicy motion = ARGAND_MOTION_FULL;

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandMountOptions focusable = {.enabled = true, .focusable = true, .hit_testable = true};

typedef struct Catalog {
    ArgandTree *tree;
    ArgandNodeId layers;       /* Full-screen stack: every scene layer overlaps. */
    ArgandNodeId prompt;
    ArgandEditor *editor;
    ArgandPromptOptions options;
    ArgandPromptLabel labels[8];   /* The labels of the options last built. */
    ArgandTimeUs now;
} Catalog;

static ArgandResult check(ArgandResult result, const char *what)
{
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "prompt_catalog: %s failed (%d)\n", what, (int)result);
    return result;
}

/* A layer holding one child at a fixed rectangle of the screen. */
static ArgandResult place(Catalog *c, int32_t x, int32_t y, uint32_t columns, uint32_t rows, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK,
                            .padding = {.left = (uint32_t)x, .top = (uint32_t)y, .right = 0, .bottom = 0},
                            .fallback = {.columns = {.min = columns, .max = columns, .bounded = true}, .rows = {.min = rows, .max = rows, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    return argand_box_layout_mount(c->tree, c->layers, plain, &layout, out);
}

/* A layer whose child takes its own height and sits bottom rows above the
 * bottom edge, as the prompt bands do. */
static ArgandResult place_bottom(Catalog *c, int32_t x, uint32_t columns, uint32_t bottom, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = (uint32_t)x, .top = 0, .right = 0, .bottom = bottom},
                            .vertical = ARGAND_ALIGN_END,
                            .fallback = {.columns = {.min = columns, .max = columns, .bounded = true}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false}};
    return argand_box_layout_mount(c->tree, c->layers, plain, &layout, out);
}

/* ---- Header bar: a label over a 0.9 mix of 0x0b1118. ------------------ */

static ArgandResult header(Catalog *c)
{
    ArgandNodeId band, label;
    static const ArgandPaintHook fill = {.before = prompt_header_fill};
    const ArgandLabelOptions text = {.text = TEXT("ARGAND | F1 Help | F6 Reader"),
                                     .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                  .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = RGB(0xbcc3bbu), .background = {0}}}};
    const ArgandLabelOptions narrow = {.text = TEXT("ARGAND | F1 help"), .style = text.style};
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 1, .top = 0, .right = 1, .bottom = 0},
                            .fallback = {.columns = {.min = 0, .max = W - 2, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = true, .grow_rows = false}};
    ArgandResult r = place(c, 0, 0, W, 1, &band);
    ArgandNodeId inner;
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, band, plain, &layout, &inner);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(c->tree, inner, &fill);
    if (r == ARGAND_RESULT_OK) r = argand_label_mount(c->tree, inner, plain, W < 60 ? &narrow : &text, &label);
    return r;
}

/* ---- Backdrop: a cell dump replayed beneath the scene. ------------------ */

typedef struct Backdrop { uint32_t glyph[MAX_W * MAX_H], fg[MAX_W * MAX_H], bg[MAX_W * MAX_H]; } Backdrop;
static Backdrop backdrop;

static ArgandResult backdrop_measure(const void *s, ArgandMeasureContext *m, ArgandConstraints b, ArgandCellSize *out)
{
    (void)s; (void)m;
    *out = (ArgandCellSize){b.columns.max, b.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult leaf_layout(const void *s, ArgandLayoutContext *l, ArgandCellSize a)
{
    (void)s; (void)l; (void)a;
    return ARGAND_RESULT_OK;
}
static size_t encode(uint32_t scalar, char *out)
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) { out[0] = (char)(0xc0 | scalar >> 6); out[1] = (char)(0x80 | (scalar & 63)); return 2; }
    out[0] = (char)(0xe0 | scalar >> 12); out[1] = (char)(0x80 | ((scalar >> 6) & 63));
    out[2] = (char)(0x80 | (scalar & 63));
    return 3;
}
static ArgandResult backdrop_paint(const void *s, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)s; (void)size;
    for (int32_t y = 0; y < (int32_t)H; ++y)
        for (int32_t x = 0; x < (int32_t)W; ++x) {
            const size_t i = (size_t)y * W + x;
            ArgandResult r = argand_paint_fill(paint, (ArgandCellRect){{x, y}, {1, 1}}, RGB(backdrop.bg[i]));
            if (r != ARGAND_RESULT_OK) return r;
            if (backdrop.glyph[i] == 32 || (backdrop.glyph[i] == 0x2580 && backdrop.fg[i] == backdrop.bg[i]))
                continue;
            char utf8[4];
            r = argand_paint_glyph(paint, (ArgandCellPoint){x, y}, (ArgandByteView){utf8, encode(backdrop.glyph[i], utf8)}, 1,
                                   (ArgandCellStyle){.foreground = RGB(backdrop.fg[i]), .background = RGB(backdrop.bg[i])});
            if (r != ARGAND_RESULT_OK) return r;
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult load_backdrop(Catalog *c, const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) return ARGAND_RESULT_INVALID_ARGUMENT;
    unsigned x, y, g, f, b;
    while (fscanf(in, "%u %u %u %u %u", &x, &y, &g, &f, &b) == 5)
        if (x < W && y < H) {
            backdrop.glyph[y * W + x] = g; backdrop.fg[y * W + x] = f; backdrop.bg[y * W + x] = b;
        }
    fclose(in);
    static const ArgandComponentOps ops = {.measure = backdrop_measure, .layout = leaf_layout, .update = NULL, .paint = backdrop_paint, .event = NULL, .dispose = NULL};
    ArgandNodeId node;
    return argand_tree_mount(c->tree, c->layers, &ops, NULL, plain, &node);
}

/* ---- The prompt looks, as options. ------------------------------- */

typedef enum Mode { MARQUEE, GROW, VIM_INLINE, VIM_FULL } Mode;

static ArgandPromptOptions compact(Catalog *c, Mode mode)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.labels = c->labels;
    o.editor = c->editor;
    o.flow = mode == MARQUEE ? ARGAND_PROMPT_MARQUEE : ARGAND_PROMPT_GROW;
    o.insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = mode == MARQUEE ? 1 : 2, .bottom = 0};
    o.fill = (ArgandTint){.color = RGB(0x0b121bu), .alpha = .22};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.text = (ArgandTint){.color = RGB(0xe4dacc), .alpha = 1};
    o.selection = (ArgandTint){.color = RGB(0x43637fu), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = RGB(0xaaa0a2u), .style = argand_caret_breathe};
    o.min_rows = 1;
    o.max_rows = mode == VIM_FULL ? H - 6 : 8 < H - 5 ? 8 : H - 5;
    c->labels[o.label_count++] = (ArgandPromptLabel){.text = TEXT(">"), .anchor = ARGAND_PROMPT_TOP_LEFT, .offset = {0, 0}, .max_columns = 1, .ink = {.color = RGB(0xbbd7c5u), .alpha = 1}, .above = true, .source = ARGAND_PROMPT_LABEL_TEXT};
    if (mode >= VIM_INLINE) {
        o.extra_rows = 2;
        o.insets.top = 2;
        o.insets.bottom = 1;
        /* The full band starts on row 3; its last scroll row lies under the
         * bottom border, which the prompt clipped. */
        if (mode == VIM_FULL) { o.min_rows = o.max_rows; o.insets.bottom = 0; }
        o.fill = (ArgandTint){.color = RGB(0x14202au), .alpha = .22};
        o.framed = true;
        o.border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
        o.border_ink = (ArgandTint){.color = RGB(0x789b9du), .alpha = .9};
        c->labels[o.label_count++] = (ArgandPromptLabel){.text = TEXT("VIM STYLE / NORMAL: i insert, u undo, arrows move"),
                                                        .anchor = ARGAND_PROMPT_TOP_LEFT, .offset = {2, 1}, .max_columns = W - 4, .ink = {.color = RGB(0xc6afc7u), .alpha = 1}, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
    }
    o.repaint_us = ARGAND_FRAME_US;
    o.effects = (ArgandInputEffectOptions){.enabled = true, .paste = ARGAND_PASTE_EACH, .intensity = .65};
    return o;
}

/* The framed presentation of the prompt source. */
typedef struct Framed {
    Mode mode;
    ArgandBorderStyle border;
    bool none, numbers;
    uint32_t pad_x, pad_y, margin;
    double alpha;
    uint32_t background, foreground, accent, selection;
    double hue_step, hue_speed;
    ArgandTimeUs hue_period_us;
} Framed;

static Framed framed_default(void)
{
    return (Framed){MARQUEE, ARGAND_BORDER_ROUNDED, false, true, 1, 0, 1, .32, 0x10161e, 0xdedbd2, 0x8ccfc4, 0x385763,
                    0, 0, 1000000};
}

static Framed hue_framed;

/* The source hue: the foreground's OKLCH hue turned by hueStep per
 * cluster and hueSpeed per hue period, lightness and chroma rounded. */
static ArgandResult source_hue(void *user, size_t cluster, ArgandTimeUs now, ArgandRgba *color)
{
    const Framed *f = user;
    ArgandColor lch;
    ArgandResult r = argand_color_convert(argand_color_from_rgba(RGB(f->foreground)), ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &lch);
    if (r != ARGAND_RESULT_OK) return r;
    const double ms = (double)(now / 1000);
    lch.channel[0] = floor(lch.channel[0] * 1000 + .5) / 1000;
    lch.channel[1] = floor(lch.channel[1] * 10000 + .5) / 10000;
    double hue = lch.channel[2] + (double)cluster * f->hue_step + ms / (double)(f->hue_period_us / 1000) * f->hue_speed;
    hue = floor(hue * 1000 + .5) / 1000;
    lch.channel[2] = fmod(fmod(hue, 360) + 360, 360);
    return argand_color_to_rgba_quantized(lch,ARGAND_GAMUT_REDUCE_CHROMA,ARGAND_QUANTIZE_LINEAR,color);
}

typedef struct FramedGeometry { int32_t x, y; uint32_t columns, rows; } FramedGeometry;

static ArgandPromptOptions framed(Catalog *c, const Framed *f, ArgandCellSize *rect, int32_t *x)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.labels = c->labels;
    const bool vim = f->mode >= VIM_INLINE, full = f->mode == VIM_FULL;
    const uint32_t border = !f->none || vim;
    const uint32_t margin = f->margin < (W > 12 ? (W - 12) / 2 : 0) ? f->margin : (W > 12 ? (W - 12) / 2 : 0);
    uint32_t width = W - 2 * margin;
    if (vim && !full && width > 88) width = 88;
    *x = (int32_t)(full || !vim ? margin : (W - width) / 2);
    o.editor = c->editor;
    o.flow = f->mode == MARQUEE ? ARGAND_PROMPT_MARQUEE : ARGAND_PROMPT_GROW;
    o.insets = (ArgandBoxInsets){.left = border + f->pad_x, .top = border + f->pad_y, .right = border + f->pad_x,
                                 .bottom = border + f->pad_y + (vim ? 1 : 0)};
    const int32_t avail = H - 9 - 2 * (int32_t)border - 2 * (int32_t)f->pad_y - (vim ? 1 : 0);
    const uint32_t most = avail > 1 ? (uint32_t)avail : 1;
    if (f->mode == GROW) { o.min_rows = 1 < most ? 1 : most; o.max_rows = 7 < most ? 7 : most; }
    else if (full) o.min_rows = o.max_rows = H - 8 - 2 * f->pad_y;
    else if (vim) {
        const int32_t inline_rows = 12 - 2 * (int32_t)border - 2 * (int32_t)f->pad_y - 1;
        o.min_rows = o.max_rows = (uint32_t)(inline_rows < 1 ? 1 : (int32_t)most < inline_rows ? (int32_t)most : inline_rows);
    }
    o.fill = (ArgandTint){.color = RGB(f->background), .alpha = f->alpha};
    o.fill_mix = (ArgandMixOptions){.ink = ARGAND_MIX_INK_ALL, .erase = ARGAND_MIX_ERASE_TEXT};
    o.framed = border;
    o.border = argand_border_glyphs(vim && f->none ? ARGAND_BORDER_ROUNDED : f->border);
    o.border_ink = (ArgandTint){.color = RGB(f->accent), .alpha = 1};
    const ArgandTint accent = {.color = RGB(f->accent), .alpha = 1};
    if (vim) {
        static const char title[] = " VIM MODE \xc2\xb7 NORMAL ";
        c->labels[o.label_count++] = (ArgandPromptLabel){.text = TEXT(title), .anchor = ARGAND_PROMPT_TOP_LEFT, .offset = {2, 0},
                                                        .max_columns = width > 21 ? width - 21 : 0, .ink = accent, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        c->labels[o.label_count++] = (ArgandPromptLabel){.text = TEXT("[ - ]"), .anchor = ARGAND_PROMPT_TOP_RIGHT, .offset = {17, 0}, .max_columns = 0,
                                                        .ink = {.color = RGB(0xdcc17eu), .alpha = 1}, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        c->labels[o.label_count++] = (ArgandPromptLabel){.text = full ? TEXT("[ \xe2\x97\x87 ]") : TEXT("[ \xe2\x96\xa1 ]"),
                                                        .anchor = ARGAND_PROMPT_TOP_RIGHT, .offset = {12, 0}, .max_columns = 0, .ink = {.color = RGB(0x8ccfc4u), .alpha = 1}, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        c->labels[o.label_count++] = (ArgandPromptLabel){.text = TEXT("[ \xc3\x97 ]"), .anchor = ARGAND_PROMPT_TOP_RIGHT, .offset = {7, 0}, .max_columns = 0,
                                                        .ink = {.color = RGB(0xe2a4adu), .alpha = 1}, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        c->labels[o.label_count++] = (ArgandPromptLabel){
            .text = TEXT("Esc NORMAL \xc2\xb7 i INSERT \xc2\xb7 :w checkpoint \xc2\xb7 :q close view \xc2\xb7 drag \xe2\x86\x98 resize"),
            .anchor = ARGAND_PROMPT_BOTTOM_LEFT, .offset = {2, 2}, .max_columns = width - 3, .ink = accent, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        c->labels[o.label_count++] = (ArgandPromptLabel){.text = TEXT("\xe2\x86\x98 "), .anchor = ARGAND_PROMPT_BOTTOM_RIGHT, .offset = {3, 1}, .max_columns = 0,
                                                        .ink = accent, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        if (f->numbers) o.gutter = (ArgandPromptGutter){.enabled = true, .min_columns = 3, .ink = {.color = RGB(0x83929eu), .alpha = 1}};
    } else {
        if (border)
            c->labels[o.label_count++] = (ArgandPromptLabel){.text = f->mode == GROW ? TEXT(" GROWING PROMPT ") :
                                                            TEXT(" SCROLLING PROMPT "), .anchor = ARGAND_PROMPT_TOP_LEFT, .offset = {2, 0},
                                                            .max_columns = width - 3, .ink = accent, .above = false, .source = ARGAND_PROMPT_LABEL_TEXT};
        o.prefix = argand_mark_text("> ");
        o.prefix_ink = accent;
    }
    o.text = (ArgandTint){.color = RGB(f->foreground), .alpha = 1};
    if (f->hue_step || f->hue_speed) {
        hue_framed = *f;
        o.ink = source_hue;
        o.ink_user = &hue_framed;
    }
    o.newline = argand_glyph_text("\xe2\x86\xb5");
    o.selection = (ArgandTint){.color = RGB(f->selection), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH_ON_SPACE, .glyph = argand_glyph_text("\xe2\x96\x8f"),
                                   .color = RGB(f->accent), .alpha = 1, .tint_alpha = .18};
    o.repaint_us = ARGAND_FRAME_US;
    o.effects = (ArgandInputEffectOptions){.enabled = true, .paste = ARGAND_PASTE_EACH, .intensity = .65};
    *rect = (ArgandCellSize){width, 0};
    return o;
}

/* The prompt-appearance cursor: a shape glyph written over the caret
 * cell, in place of the stock caret. */
typedef struct Appearance {
    const char *glyph;
    uint32_t color, secondary;
    ArgandTimeUs blink_us;
    double duty;
    ArgandCaretInk ink;
    ArgandTimeUs period_us;
    bool braille;
} Appearance;

static void appearance(ArgandPromptOptions *o, const Appearance *a)
{
    o->caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH, .glyph = argand_glyph_text(a->glyph), .color = RGB(a->color),
                                    .secondary = RGB(a->secondary), .alpha = 1, .ink = a->ink,
                                    .ink_period_us = a->period_us, .blink_us = a->blink_us, .duty = a->duty};
    /* The options are kept and set again, so the frames live as long as the program. */
    static ArgandGlyph orbit[8];
    if (a->braille && argand_glyph_pattern("\xe2\xa0\x81\xe2\xa0\x88\xe2\xa0\x90\xe2\xa0\xa0"
                                           "\xe2\xa2\x80\xe2\xa1\x80\xe2\xa0\x84\xe2\xa0\x82", 100000, orbit, 8,
                                           &o->caret.frames) != ARGAND_RESULT_OK)
        o->caret.frames = (ArgandGlyphPattern){0};
}

/* ---- Scenes. -------------------------------------------------------- */

static const char MESSAGE[] = "Write a message";
static const char SOURCE[] = "Editable source \xc3\xa9 / two words / A second source line";
static const char GROW_TEXT[] = "First line of a growing prompt\nsecond line that is long enough to wrap around "
                                "the eighty column screen width easily\nthird";
static const char VIM_TEXT[] = "line one\nline two";
static char long_text[256];

static ArgandResult publish(Catalog *c);

static ArgandResult mount_prompt(Catalog *c, const ArgandPromptOptions *o, int32_t x, uint32_t columns, uint32_t bottom)
{
    ArgandNodeId slot;
    c->options = *o;
    ArgandResult r = check(place_bottom(c, x, columns, bottom, &slot), "prompt slot");
    if (r == ARGAND_RESULT_OK) r = check(argand_prompt_mount(c->tree, slot, focusable, &c->options, &c->prompt), "prompt");
    if (r == ARGAND_RESULT_OK) r = publish(c);
    if (r == ARGAND_RESULT_OK) r = check(argand_tree_set_focus(c->tree, c->prompt), "focus");
    return r;
}

static ArgandResult publish(Catalog *c)
{
    ArgandResult r = argand_tree_tick(c->tree, c->now, motion);
    return r == ARGAND_RESULT_OK ? argand_tree_publish(c->tree, (ArgandCellSize){W, H}) : r;
}

static ArgandResult draft(Catalog *c, const char *text, size_t caret)
{
    ArgandResult r = publish(c);  /* Geometry for placing the drafted clusters. */
    return r == ARGAND_RESULT_OK ? argand_prompt_draft(c->tree, c->prompt, (ArgandByteView){text, strlen(text)}, caret) : r;
}

static ArgandResult key(Catalog *c, uint32_t code, uint32_t modifiers)
{
    ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = c->now, .data.key = {.key = code, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}};
    ArgandDispatchResult out;
    ArgandResult r = publish(c);
    return r == ARGAND_RESULT_OK ? argand_tree_dispatch(c->tree, &event, (ArgandByteView){0}, NULL, &out) : r;
}

/* Text and paste events on the scene clock, applied up to the sample time. */
typedef struct Step { ArgandTimeUs at; bool paste; const char *text; } Step;
static const Step typing[] = {
    {0, false, "N"}, {80000, false, "o"}, {160000, false, "c"}, {240000, false, "t"},
    {400000, true, "urne weather"}, {700000, false, "!"}, {900000, true, " again"},
};

static ArgandResult type(Catalog *c, const Step *steps, size_t count, ArgandTimeUs until)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < count && r == ARGAND_RESULT_OK && steps[i].at <= until; ++i) {
        c->now = steps[i].at;
        r = publish(c);
        const ArgandEvent event = {.kind = steps[i].paste ? ARGAND_EVENT_PASTE : ARGAND_EVENT_TEXT, .at = c->now,
                                   .data.text = {steps[i].text, strlen(steps[i].text)}};
        ArgandDispatchResult out;
        if (r == ARGAND_RESULT_OK) r = argand_tree_dispatch(c->tree, &event, (ArgandByteView){0}, NULL, &out);
    }
    return r;
}

static const ArgandEditorBinding bindings[] = {
    {.chord = {.key = ARGAND_KEY_LEFT, .modifiers = 0}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, .slot = 0, .extend = false, .repeat = true},
    {.chord = {.key = ARGAND_KEY_LEFT, .modifiers = ARGAND_MOD_SHIFT}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, .slot = 0, .extend = true, .repeat = true},
    {.chord = {.key = ARGAND_KEY_RIGHT, .modifiers = 0}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_NEXT_CLUSTER, .slot = 0, .extend = false, .repeat = true},
    {.chord = {.key = ARGAND_KEY_RIGHT, .modifiers = ARGAND_MOD_SHIFT}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_NEXT_CLUSTER, .slot = 0, .extend = true, .repeat = true},
    {.chord = {.key = ARGAND_KEY_BACKSPACE, .modifiers = 0}, .action = ARGAND_EDITOR_ACTION_DELETE_PREVIOUS, .move = 0, .slot = 0, .extend = false, .repeat = true},
};
static const ArgandEditorKeyMap keymap = {.bindings = bindings, .count = sizeof(bindings) / sizeof(*bindings), .registers = NULL};

static ArgandResult first_scalar(void *user, ArgandPaintCell *cell, bool *keep)
{
    (void)user; (void)keep;
    const unsigned char lead = cell->glyph.count ? (unsigned char)cell->glyph.data[0] : 0;
    const size_t length = lead < 0x80 ? 1 : (lead & 0xe0) == 0xc0 ? 2 : (lead & 0xf0) == 0xe0 ? 3 : 4;
    if (cell->glyph.count > length) cell->glyph.count = length;
    return ARGAND_RESULT_OK;
}

typedef struct Variant { ArgandPromptUnit unit; bool text_rows; bool long_band; } Variant;
static Variant variant;

static ArgandResult compact_scene(Catalog *c, Mode mode, const char *text, size_t caret)
{
    ArgandPromptOptions o = compact(c, mode);
    o.unit = variant.unit;
    o.bare_marks = true;       /* the example's scalar layout stores a lone mark alone in its cell */
    o.size_by_text_rows = variant.text_rows;
    if (variant.long_band) {
        /* The full band scrolls 18 rows but shows 17: the last scroll row
         * lies under its bottom border. */
        o.min_rows = o.max_rows = H - 7;
        o.insets.bottom = 1;
        o.overhang_rows = 1;
    }
    o.keys = &keymap;
    const uint32_t bottom = mode >= VIM_INLINE ? 1 : 2;
    ArgandResult r = mount_prompt(c, &o, 0, W, bottom);
    if (r == ARGAND_RESULT_OK && text) r = draft(c, text, caret);
    return r;
}

static ArgandResult cursor_scene(Catalog *c, const Appearance *a, size_t caret)
{
    ArgandPromptOptions o = compact(c, MARQUEE);
    appearance(&o, a);
    ArgandResult r = mount_prompt(c, &o, 0, W, 2);
    return r == ARGAND_RESULT_OK ? draft(c, MESSAGE, caret) : r;
}

static ArgandResult framed_scene(Catalog *c, const Framed *f, const char *text)
{
    ArgandCellSize rect;
    int32_t x;
    ArgandPromptOptions o = framed(c, f, &rect, &x);
    o.keys = &keymap;
    ArgandResult r = mount_prompt(c, &o, x, rect.columns, 2);
    return r == ARGAND_RESULT_OK ? draft(c, text, strlen(text)) : r;
}

static ArgandResult typing_scene(Catalog *c, ArgandPastePolicy paste, const char *drafted, ArgandTimeUs until)
{
    ArgandPromptOptions o = compact(c, MARQUEE);
    o.effects.paste = paste;
    o.effects.intensity = .6;
    ArgandResult r = mount_prompt(c, &o, 0, W, 2);
    if (r == ARGAND_RESULT_OK && drafted) r = draft(c, drafted, strlen(drafted));
    return r == ARGAND_RESULT_OK ? type(c, typing, sizeof(typing) / sizeof(*typing), until) : r;
}

/* The atlas states: a drafted message, a steady bar cursor, then one "!". */
static ArgandResult atlas_prompt(Catalog *c, bool typed, ArgandTimeUs until)
{
    ArgandPromptOptions o = compact(c, MARQUEE);
    appearance(&o, &(Appearance){"\xe2\x94\x82", 0xa3cabe, 0, 0, 0, 0, 0, false});
    o.effects.paste = ARGAND_PASTE_BURST;
    o.effects.intensity = .6;
    ArgandResult r = mount_prompt(c, &o, 0, W, 2);
    if (r == ARGAND_RESULT_OK) r = draft(c, MESSAGE, strlen(MESSAGE));
    static const Step bang[] = {{0, false, "!"}};
    return r == ARGAND_RESULT_OK && typed ? type(c, bang, 1, until) : r;
}


/* ---- Status areas, as the area and status commands. ---------------- */

/* Material colors: the stock slots 2 and 3, and the recipes' OKLCH
 * slots 2 (l .82 c .065 h 180) and 3 (l .80 c .09 h 325). */
enum { INK = 0x71c2bc, STOCK3 = 0xb0a9e1, MATERIAL2 = 0x95d2c6, MATERIAL3 = 0xdcaade };
typedef struct AreaLook {
    int32_t x, y;
    uint32_t w, h;
    int padding;               /* -1: the default of 1. */
    ArgandBorderStyle border;
    bool none;
    double alpha, speed_x, speed_y;
    ArgandTimeUs fade_us, gap_us;
    ArgandStatusLayout layout;
    uint32_t ink;
} AreaLook;

static AreaLook area_look(int32_t x, int32_t y, uint32_t w, uint32_t h)
{
    return (AreaLook){x, y, w, h, -1, ARGAND_BORDER_ROUNDED, false, .4, 8, 1, 500000, 300000, ARGAND_STATUS_ORDERED, INK};
}

/* Fill 0x122028 at the area alpha; frame and text in the material color,
 * the frame at 0.7; buttons filled 0x27433d (used: 0x17262b) at 0.78,
 * framed at 0.9 (0.4) and labelled at 1 (0.45) of the message coverage. */
static ArgandStatusAreaOptions area_options(const AreaLook *a)
{
    ArgandStatusAreaOptions o = {0};
    o.fill = (ArgandTint){.color = RGB(0x122028u), .alpha = a->alpha};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.framed = !a->none;
    o.border = argand_border_glyphs(a->border);
    o.border_ink = (ArgandTint){.color = RGB(a->ink), .alpha = .7};
    o.padding = a->padding < 0 ? 1 : (uint32_t)a->padding;
    o.layout = a->layout;
    o.speed_x = a->speed_x;
    o.speed_y = a->speed_y;
    o.fade_us = a->fade_us;
    o.gap_us = a->gap_us;
    o.text = (ArgandTint){.color = RGB(a->ink), .alpha = 1};
    o.action_border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.action = (ArgandStatusActionStyle){.fill = {.color = RGB(0x27433du), .alpha = .78}, .border = {.color = RGB(a->ink), .alpha = .9}, .label = {.color = RGB(a->ink), .alpha = 1}};
    o.action_used = (ArgandStatusActionStyle){.fill = {.color = RGB(0x17262bu), .alpha = .78}, .border = {.color = RGB(a->ink), .alpha = .4}, .label = {.color = RGB(a->ink), .alpha = .45}};
    return o;
}

static ArgandResult mount_area(Catalog *c, ArgandNodeId parent, const AreaLook *a, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK,
                            .padding = {.left = (uint32_t)a->x, .top = (uint32_t)a->y, .right = 0, .bottom = 0},
                            .fallback = {.columns = {.min = a->w, .max = a->w, .bounded = true}, .rows = {.min = a->h, .max = a->h, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandNodeId slot;
    const ArgandStatusAreaOptions o = area_options(a);
    ArgandResult r = argand_box_layout_mount(c->tree, parent.tree ? parent : c->layers, plain, &layout, &slot);
    return r == ARGAND_RESULT_OK ? argand_status_area_mount(c->tree, slot, focusable, &o, out) : r;
}

/* The fallback status line: row H-1 from column 1, material 2. */
static ArgandResult status_bar(Catalog *c, uint32_t ink, ArgandNodeId *out)
{
    AreaLook a = area_look(1, (int32_t)H - 1, W - 2, 1);
    a.padding = 0;
    a.none = true;
    a.alpha = 0;
    a.ink = ink;
    return mount_area(c, (ArgandNodeId){0}, &a, out);
}

static ArgandResult post(Catalog *c, ArgandNodeId area, ArgandTimeUs at, ArgandStatusMessage m)
{
    if (at > c->now) c->now = at;
    ArgandResult r = publish(c);
    return r == ARGAND_RESULT_OK ? argand_status_post(c->tree, area, &m, NULL) : r;
}

static ArgandStatusMessage message(const char *text, ArgandStatusMode mode, ArgandTimeUs duration_us)
{
    return (ArgandStatusMessage){.text = {text, strlen(text)}, .mode = mode, .duration_us = duration_us};
}

static const char HORIZONTAL[] = "A horizontal marquee scrolls a message longer than its area";
static const char STACKED[] = "Line one\nLine two\nLine three";

static ArgandResult status_modes(Catalog *c)
{
    static const struct { int32_t x, y; ArgandBorderStyle border; bool none; double alpha, sx, sy; ArgandTimeUs fade;
                          const char *text; ArgandStatusMode mode; ArgandTimeUs duration; } rows[] = {
        {1, 2, ARGAND_BORDER_ROUNDED, false, .5, 8, 1, 500000, "Static message stays put", ARGAND_STATUS_STATIC, 0},
        {41, 2, ARGAND_BORDER_SQUARE, false, .4, 8, 1, 500000, HORIZONTAL, ARGAND_STATUS_HORIZONTAL, 0},
        {1, 7, ARGAND_BORDER_DOUBLE, false, .6, 8, 2, 500000, STACKED, ARGAND_STATUS_VERTICAL, 0},
        {41, 7, ARGAND_BORDER_HEAVY, false, .3, 8, 1, 800000, "Fading in and out", ARGAND_STATUS_FADE, 2600000},
        {1, 12, ARGAND_BORDER_ROUNDED, true, .7, 8, 1, 500000, "Pop appears at once", ARGAND_STATUS_POP, 0},
        {41, 12, ARGAND_BORDER_ROUNDED, false, .45, 10, 1, 500000, HORIZONTAL, ARGAND_STATUS_HORIZONTAL_FADE, 2600000},
        {1, 16, ARGAND_BORDER_DOUBLE, false, .5, 8, 1.5, 300000, STACKED, ARGAND_STATUS_VERTICAL_FADE, 2600000},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < sizeof(rows) / sizeof(*rows) && r == ARGAND_RESULT_OK; ++i) {
        AreaLook a = area_look(rows[i].x, rows[i].y, 38, 4);
        a.padding = 0;
        a.border = rows[i].border;
        a.none = rows[i].none;
        a.alpha = rows[i].alpha;
        a.speed_x = rows[i].sx;
        a.speed_y = rows[i].sy;
        a.fade_us = rows[i].fade;
        ArgandNodeId node;
        r = mount_area(c, (ArgandNodeId){0}, &a, &node);
        if (r == ARGAND_RESULT_OK) r = post(c, node, 0, message(rows[i].text, rows[i].mode, rows[i].duration));
    }
    return r;
}

static ArgandResult status_queue(Catalog *c, ArgandTimeUs until)
{
    AreaLook a = area_look(2, 3, 60, 5);
    a.border = ARGAND_BORDER_DOUBLE;
    a.alpha = .37;
    a.layout = ARGAND_STATUS_QUEUE;
    a.ink = MATERIAL3;
    ArgandNodeId queue, counted;
    ArgandResult r = mount_area(c, (ArgandNodeId){0}, &a, &queue);
    ArgandStatusMessage first = message("First in the queue", ARGAND_STATUS_STATIC, 400000);
    ArgandStatusMessage high = message("Highest priority goes next", ARGAND_STATUS_STATIC, 500000);
    high.priority = 50;
    ArgandStatusMessage dwell = message("Derived dwell from its length", ARGAND_STATUS_FADE, 0);
    dwell.dwell_per_cluster_us = 40000;
    dwell.min_duration_us = 500000;
    dwell.max_duration_us = 3000000;
    ArgandStatusMessage later = message("Posted later, still waits", ARGAND_STATUS_STATIC, 0);
    later.priority = 10;
    if (r == ARGAND_RESULT_OK) r = post(c, queue, 0, first);
    if (r == ARGAND_RESULT_OK) r = post(c, queue, 0, high);
    if (r == ARGAND_RESULT_OK) r = post(c, queue, 0, dwell);
    AreaLook b = area_look(2, 10, 60, 4);
    b.layout = ARGAND_STATUS_QUEUE;
    if (r == ARGAND_RESULT_OK) r = mount_area(c, (ArgandNodeId){0}, &b, &counted);
    ArgandStatusMessage repeat = message("Counted repeat", ARGAND_STATUS_STATIC, 0);
    repeat.key = TEXT("k");
    repeat.coalesce = ARGAND_STATUS_COALESCE_COUNT;
    for (int i = 0; i < 3 && r == ARGAND_RESULT_OK; ++i) r = post(c, counted, 0, repeat);
    if (r == ARGAND_RESULT_OK && until >= 300000) r = post(c, queue, 300000, later);
    return r;
}

static ArgandResult status_actions(Catalog *c)
{
    AreaLook a = area_look(3, 3, 72, 9);
    a.alpha = .58;
    a.layout = ARGAND_STATUS_QUEUE;
    a.ink = MATERIAL2;
    ArgandNodeId node;
    ArgandResult r = mount_area(c, (ArgandNodeId){0}, &a, &node);
    static const ArgandStatusAction actions[] = {
        {.id = 1, .label = {"Inspect evidence", 16}, .value = 40, .dismiss = false}, {.id = 2, .label = {"Keep reading", 12}, .value = 40, .dismiss = false},
        {.id = 3, .label = {"A third action wraps onto the next row", 38}, .value = 1, .dismiss = false}};
    ArgandStatusMessage m = message("The latest build is ready for inspection.\nThis record stays until acknowledged",
                                    ARGAND_STATUS_POP, 0);
    m.id = 40;
    m.important = true;
    m.priority = 80;
    m.actions = actions;
    m.action_count = 3;
    return r == ARGAND_RESULT_OK ? post(c, node, 0, m) : r;
}

static ArgandResult status_direct(Catalog *c)
{
    AreaLook a = area_look(4, 3, 50, 10);
    a.border = ARGAND_BORDER_HEAVY;
    a.alpha = .3;
    a.layout = ARGAND_STATUS_DIRECT;
    a.speed_x = 6;
    ArgandNodeId outer, inner, layer;
    ArgandResult r = mount_area(c, (ArgandNodeId){0}, &a, &outer);
    ArgandStatusMessage one = message("At five, one", ARGAND_STATUS_STATIC, 0);
    one.position = (ArgandCellPoint){5, 1};
    ArgandStatusMessage two = message("Lower right", ARGAND_STATUS_FADE, 0);
    two.position = (ArgandCellPoint){28, 5};
    if (r == ARGAND_RESULT_OK) r = post(c, outer, 0, one);
    if (r == ARGAND_RESULT_OK) r = post(c, outer, 0, two);
    /* A nested area sits in a stack inside its parent, at its own offset. */
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK,
                           .fallback = {.columns = {.min = 0, .max = UINT32_MAX, .bounded = false}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}, .grow_columns = true, .grow_rows = true}};
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, outer, plain, &stack, &layer);
    AreaLook b = area_look(4, 5, 30, 3);
    b.padding = 0;
    b.border = ARGAND_BORDER_SQUARE;
    b.alpha = .5;
    if (r == ARGAND_RESULT_OK) r = mount_area(c, layer, &b, &inner);
    return r == ARGAND_RESULT_OK ? post(c, inner, 0, message("Nested inside its parent and scrolling past its edge",
                                                        ARGAND_STATUS_HORIZONTAL, 0)) : r;
}

/* ---- Indicators: the frame sequence on the wait indicator. -------- */

static ArgandResult indicator(Catalog *c, int32_t x, int32_t y, const char *sequence, ArgandTimeUs step, uint32_t ink)
{
    ArgandNodeId slot, node;
    const ArgandWaitOptions o = {.phase_us = step, .sequence = {sequence, strlen(sequence)}, .ink = RGB(ink),
                                 .ink_alpha = 1};
    ArgandResult r = place(c, x, y, 1, 1, &slot);
    return r == ARGAND_RESULT_OK ? argand_wait_mount(c->tree, slot, plain, o, &node) : r;
}

/* The cursor indicator: no glyph, a background pulse of its color at
 * 0.4 + 0.3 sin(t / 10000 degrees), 0.5 under reduced motion. */
static ArgandResult pulse(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const uint32_t *ink = user;
    const ArgandTimeUs now = argand_paint_time(paint);
    const double alpha = argand_paint_motion(paint) == ARGAND_MOTION_FULL ?
        .4 + .3 * sin(fmod((double)now / 10000.0, 360.0) * 3.14159265358979323846 / 180.0) : .5;
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, RGB(*ink), alpha,
                                 &(ArgandMixOptions){.ink = ARGAND_MIX_INK_TINTED});
}

static ArgandResult cursor_indicator(Catalog *c, int32_t x, int32_t y, const uint32_t *ink)
{
    ArgandNodeId slot, node;
    const ArgandPaintHook hook = {.before = pulse, .replace = true, .repaint_us = 16000, .user = (void *)ink};
    ArgandResult r = place(c, x, y, 1, 1, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_cursor_mount(c->tree, slot, plain, (ArgandCursorOptions){.visible = true}, &node);
    return r == ARGAND_RESULT_OK ? argand_tree_set_paint_hook(c->tree, node, &hook) : r;
}

static const uint32_t default_ink = INK;

static ArgandResult indicators(Catalog *c)
{
    ArgandResult r = indicator(c, 10, 5, "\xe2\x97\x90\xe2\x97\x93\xe2\x97\x91\xe2\x97\x92", 150000, INK);
    if (r == ARGAND_RESULT_OK)
        r = indicator(c, 15, 5, "\xe2\xa0\x81\xe2\xa0\x82\xe2\xa0\x84\xe2\xa1\x80\xe2\xa2\x80\xe2\xa0\xa0"
                                "\xe2\xa0\x90\xe2\xa0\x88", 90000, INK);
    if (r == ARGAND_RESULT_OK) r = indicator(c, 20, 5, "0123456789ABCDEF", 70000, INK);
    if (r == ARGAND_RESULT_OK) r = indicator(c, 25, 5, "-\\|/", 120000, MATERIAL3);
    if (r == ARGAND_RESULT_OK) r = cursor_indicator(c, 30, 5, &default_ink);
    return r;
}

/* ---- The atlas recipes: Notification Atelier and Status Orchestra. ----- */

static ArgandResult atlas_status(Catalog *c)
{
    AreaLook a = area_look(7, 7, 103, 10);
    a.alpha = .58;
    a.layout = ARGAND_STATUS_QUEUE;
    a.ink = MATERIAL2;
    AreaLook b = area_look(13, 19, 123, 7);
    b.border = ARGAND_BORDER_DOUBLE;
    b.alpha = .37;
    b.layout = ARGAND_STATUS_QUEUE;
    b.ink = MATERIAL3;
    b.gap_us = 700000;
    ArgandNodeId top, bottom, bar;
    ArgandResult r = mount_area(c, (ArgandNodeId){0}, &a, &top);
    static const ArgandStatusAction actions[] = {{.id = 1, .label = {"Inspect evidence", 16}, .value = 40, .dismiss = false},
                                                 {.id = 2, .label = {"Keep reading", 12}, .value = 40, .dismiss = false}};
    ArgandStatusMessage build = message("The latest build is ready for inspection.\n"
                                        "This important record stays available until explicitly acknowledged",
                                        ARGAND_STATUS_POP, 0);
    build.id = 40;
    build.important = true;
    build.priority = 80;
    build.actions = actions;
    build.action_count = 2;
    if (r == ARGAND_RESULT_OK) r = post(c, top, 0, build);
    if (r == ARGAND_RESULT_OK) r = mount_area(c, (ArgandNodeId){0}, &b, &bottom);
    ArgandStatusMessage health = message("Telemetry: identical updates share this record; repetitions are counted",
                                         ARGAND_STATUS_HORIZONTAL_FADE, 14000000);
    health.key = TEXT("agent-health");
    health.coalesce = ARGAND_STATUS_COALESCE_COUNT;
    for (int i = 0; i < 3 && r == ARGAND_RESULT_OK; ++i) {
        health.id = i ? 0 : 50;
        r = post(c, bottom, 0, health);
    }
    ArgandStatusMessage dwell = message("This message derives its dwell from its complete length", ARGAND_STATUS_FADE, 0);
    dwell.id = 51;
    dwell.dwell_per_cluster_us = 90000;
    dwell.min_duration_us = 2000000;
    dwell.max_duration_us = 10000000;
    if (r == ARGAND_RESULT_OK) r = post(c, bottom, 0, dwell);
    if (r == ARGAND_RESULT_OK)
        r = indicator(c, 8, 29, "\xe2\x97\x90\xe2\x97\x93\xe2\x97\x91\xe2\x97\x92", 160000, MATERIAL2);
    if (r == ARGAND_RESULT_OK) r = status_bar(c, MATERIAL2, &bar);
    ArgandStatusMessage note = message("Action buttons queue intentions only. Neither a shell nor a provider is invoked",
                                       ARGAND_STATUS_HORIZONTAL, 0);
    note.id = 99;
    return r == ARGAND_RESULT_OK ? post(c, bar, 0, note) : r;
}

static ArgandResult atlas_indicator(Catalog *c)
{
    AreaLook a = area_look(8, 5, 100, 8);
    a.alpha = .5;
    a.speed_x = 10;
    AreaLook b = area_look(3, 3, 90, 3);
    b.border = ARGAND_BORDER_DOUBLE;
    b.alpha = .25;
    b.speed_x = 7;
    b.ink = STOCK3;
    AreaLook t = area_look(20, 18, 77, 6);
    t.alpha = .72;
    t.fade_us = 800000;
    ArgandNodeId outer, layer, inner, toast;
    ArgandResult r = mount_area(c, (ArgandNodeId){0}, &a, &outer);
    if (r == ARGAND_RESULT_OK) r = post(c, outer, 0, message("STATUS AREA", ARGAND_STATUS_HORIZONTAL, 30000000));
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK,
                           .fallback = {.columns = {.min = 0, .max = UINT32_MAX, .bounded = false}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}, .grow_columns = true, .grow_rows = true}};
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, outer, plain, &stack, &layer);
    if (r == ARGAND_RESULT_OK) r = mount_area(c, layer, &b, &inner);
    if (r == ARGAND_RESULT_OK)
        r = post(c, inner, 0, message("A nested message drifts independently inside its parent clipping region",
                                      ARGAND_STATUS_HORIZONTAL_FADE, 30000000));
    if (r == ARGAND_RESULT_OK) r = mount_area(c, (ArgandNodeId){0}, &t, &toast);
    if (r == ARGAND_RESULT_OK)
        r = post(c, toast, 0, message("TOAST / Waiting for native contract qualification.\n", ARGAND_STATUS_FADE, 12000000));
    if (r == ARGAND_RESULT_OK) r = indicator(c, 10, 27, "\xe2\x97\x90\xe2\x97\x93\xe2\x97\x91\xe2\x97\x92", 150000, INK);
    if (r == ARGAND_RESULT_OK)
        r = indicator(c, 15, 27, "\xe2\xa0\x81\xe2\xa0\x82\xe2\xa0\x84\xe2\xa1\x80\xe2\xa2\x80\xe2\xa0\xa0"
                                 "\xe2\xa0\x90\xe2\xa0\x88", 90000, INK);
    return r;
}


/* ---- The window reader: retained window text over the whole screen. ---- */

static ArgandResult opaque_panel(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user;   /* The reader owns its ink plane: nothing beneath shows through. */
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, RGB(0x101923u), 1,
                                 &(ArgandMixOptions){.erase = ARGAND_MIX_ERASE_ALL});
}

static ArgandResult text_at(Catalog *c, ArgandNodeId parent, int32_t x, int32_t y, uint32_t columns, ArgandByteView text,
                            uint32_t color)
{
    ArgandNodeId slot, node;
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK,
                            .padding = {.left = (uint32_t)x, .top = (uint32_t)y, .right = 0, .bottom = 0},
                            .fallback = {.columns = {.min = 0, .max = columns, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    const ArgandLabelOptions label = {.text = text, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                         .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = RGB(color), .background = {0}}}};
    ArgandResult r = argand_box_layout_mount(c->tree, parent, plain, &layout, &slot);
    return r == ARGAND_RESULT_OK ? argand_label_mount(c->tree, slot, plain, &label, &node) : r;
}

static char notes[4096];

/* Panel (1,1) to (W-2,H-2) with a rounded 0xa3cabe frame; "Reader" on the
 * frame at column 3; the window title, a blank row and the document wrapped
 * at W-4 columns in a viewport of H-4 rows scrolled a page per PageDown;
 * the key help on the bottom frame. */
static ArgandResult reader(Catalog *c, unsigned pages)
{
    for (int i = 0, at = 0; i < 40; ++i)
        at += snprintf(notes + at, sizeof(notes) - (size_t)at, i % 3 == 0 ?
                       "%sLine %02d: the reader pages through retained window text, wrapping long lines at the inner "
                       "width of the screen." : "%sLine %02d: short", i ? "\n" : "", i);
    ArgandNodeId frame, panel, view, column, title, body;
    const ArgandPaintHook opaque = {.before = opaque_panel};
    const ArgandPanelOptions options = {.framed = true, .border = {.foreground = RGB(0xa3cabeu), .background = {0}},
                                        .glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
    ArgandResult r = place(c, 1, 1, W - 2, H - 2, &frame);
    if (r == ARGAND_RESULT_OK) r = argand_panel_mount(c->tree, frame, plain, &options, &panel);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(c->tree, panel, &opaque);
    if (r == ARGAND_RESULT_OK) r = argand_viewport_mount(c->tree, panel, plain, (ArgandViewportOptions){.scroll_columns = false, .scroll_rows = true, .requested = {0, 0}}, &view);
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .gap = 1,
                           .fallback = {.columns = {.min = W - 4, .max = W - 4, .bounded = true}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false}};
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, view, plain, &stack, &column);
    const ArgandLabelStyle wrap = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_CLUSTER, .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4,
                                   .ellipsis = false, .color = {.foreground = RGB(0xd7dccau), .background = {0}}};
    ArgandLabelOptions heading = {.text = TEXT("Field notes"), .style = wrap};
    ArgandLabelOptions document = {.text = {notes, strlen(notes)}, .style = wrap};
    document.style.color.foreground = RGB(0xe0dcd0u);
    if (r == ARGAND_RESULT_OK) r = argand_label_mount(c->tree, column, plain, &heading, &title);
    if (r == ARGAND_RESULT_OK) r = argand_label_mount(c->tree, column, plain, &document, &body);
    if (r == ARGAND_RESULT_OK) r = text_at(c, c->layers, 3, 1, W - 6, TEXT("Reader"), 0xc6dace);
    if (r == ARGAND_RESULT_OK)
        r = text_at(c, c->layers, 2, (int32_t)H - 2, W - 4, W < 40 ? TEXT("PgUp/Dn Esc F6") :
                    TEXT("PgUp/PgDn: scroll | Esc: exit | F6: next window"), 0xa3cabe);
    if (r == ARGAND_RESULT_OK && pages) r = publish(c);
    if (r == ARGAND_RESULT_OK && pages)
        r = argand_viewport_set(c->tree, view, (ArgandViewportOptions){.scroll_columns = false, .scroll_rows = true, .requested = {0, pages * (H - 4)}});
    return r;
}

/* The stock compact prompt the screen always shows. */
static ArgandResult stock_prompt(Catalog *c)
{
    ArgandPromptOptions o = compact(c, MARQUEE);
    return mount_prompt(c, &o, 0, W, 2);
}

#include "first_prompt.inc"
#include "vim.inc"

/* Keys typed into the first-prompt surfaces on the scene clock. */
static const Step first_typing[] = {
    {0, false, " "}, {120000, false, "a"}, {240000, false, "n"}, {360000, false, "d"},
    {700000, true, " more light"}, {1500000, false, "!"},
};

static ArgandResult build(Catalog *c, const char *name, ArgandTimeUs until)
{
    const size_t all = SIZE_MAX;
    #define IS(s) (!strcmp(name, s))
    #define END(t) strlen(t)
    (void)all;
    if (IS("status-modes")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? status_modes(c) : r; }
    if (IS("status-queue")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? status_queue(c, until) : r; }
    if (IS("status-actions")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? status_actions(c) : r; }
    if (IS("status-direct")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? status_direct(c) : r; }
    if (IS("status-bar")) {
        ArgandNodeId bar;
        ArgandResult r = stock_prompt(c);
        if (r == ARGAND_RESULT_OK) r = status_bar(c, INK, &bar);
        return r == ARGAND_RESULT_OK ? post(c, bar, 0, message("Action buttons queue intentions only. Neither a shell "
                                                         "nor a provider is invoked by this bar",
                                                         ARGAND_STATUS_HORIZONTAL, 0)) : r;
    }
    if (IS("reader-top")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? reader(c, 0) : r; }
    if (IS("reader-paged")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? reader(c, 1) : r; }
    if (IS("reader-end")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? reader(c, 4) : r; }
    if (IS("indicator")) { ArgandResult r = stock_prompt(c); return r == ARGAND_RESULT_OK ? indicators(c) : r; }
    if (IS("atlas-status")) return atlas_status(c);
    if (IS("atlas-indicator")) return atlas_indicator(c);
    if (IS("typing-embers")) return typing_scene(c, ARGAND_PASTE_EACH, NULL, until);
    if (IS("typing-burst")) return typing_scene(c, ARGAND_PASTE_BURST, NULL, until);
    if (IS("typing-off")) return typing_scene(c, ARGAND_PASTE_OFF, NULL, until);
    if (IS("typing-fields")) return typing_scene(c, ARGAND_PASTE_EACH, "Draft ", until);
    if (IS("atlas-prompt-cursor")) return atlas_prompt(c, false, until);
    if (IS("atlas-prompt-typing")) return atlas_prompt(c, true, until);
    static const char unicode[] = "Cafe\xcc\x81 \xe4\xb8\x96\xe7\x95\x8c\ttab, na\xc3\xafve";
    if (IS("compact-scalar")) { variant.unit = ARGAND_PROMPT_SCALAR; return compact_scene(c, MARQUEE, unicode, END(unicode)); }
    if (IS("compact-grapheme")) {
        static const char wide[] = "Wide \xe4\xb8\x96\xe7\x95\x8c and plain text";
        return compact_scene(c, MARQUEE, wide, END(wide));
    }
    if (IS("compact-grapheme-marks")) {
        /* A glyph hook keeps each cluster's first scalar: the scalar
         * grapheme presentation. */
        static const char marks[] = "Cafe\xcc\x81 na\xcc\x88ive \xe4\xb8\x96\xe7\x95\x8c";
        static const ArgandPaintHook first = {.glyph = first_scalar};
        ArgandResult r = compact_scene(c, MARQUEE, marks, END(marks));
        return r == ARGAND_RESULT_OK ? argand_tree_set_paint_hook(c->tree, c->prompt, &first) : r;
    }
    if (IS("compact-grow-full-row")) {
        static char full[128];
        int at = snprintf(full, sizeof(full), "First line\n");
        for (int i = 0; i < 76; ++i) full[at++] = (char)('a' + i % 26);
        full[at] = 0;
        variant.text_rows = true;
        return compact_scene(c, GROW, full, END(full));
    }
    if (IS("compact-vim-full-long")) {
        static char lines[1024];
        for (int i = 0, at = 0; i < 22; ++i)
            at += snprintf(lines + at, sizeof(lines) - (size_t)at, "%sline %02d of a long vim document", i ? "\n" : "", i);
        variant.long_band = true;
        return compact_scene(c, VIM_FULL, lines, END(lines));
    }
    if (IS("typing-scalar")) {
        ArgandPromptOptions o = compact(c, MARQUEE);
        o.unit = ARGAND_PROMPT_SCALAR;
        o.bare_marks = true;
        o.effects.intensity = .6;
        static const Step steps[] = {{0, false, "Cafe\xcc\x81"}, {90000, true, " \xe4\xb8\x96\xe7\x95\x8c!"}};
        ArgandResult r = mount_prompt(c, &o, 0, W, 2);
        return r == ARGAND_RESULT_OK ? type(c, steps, 2, until) : r;
    }
    static const char vim_text[] = "one two three\nfour, five six\n  seven \xc3\xa9 eight";
    if (IS("vim-compact")) return vim_scene(c, false, false, vim_text);
    static const char vim_long[] = "first line\na second line that runs on past the width of the vim band so that "
                                   "it wraps onto a second visual row\nshort\n\nlast \xc3\xa9 line";
    if (IS("vim-full")) return vim_scene(c, false, true, vim_long);
    if (IS("vim-framed")) return vim_scene(c, true, false, vim_text);
    if (IS("vim-framed-full")) return vim_scene(c, true, true, vim_long);
    if (IS("first-layer")) {
        fp_layer = (FpLayer){true, 12, 3, 56, 16, .85, .55, true};
        fp_layer_stars = true;
        return first_prompt(c, "liquid-linen", NULL, 0, until);
    }
    if (!strncmp(name, "first-select-", 13)) {
        ArgandResult r = first_prompt(c, name + 13, NULL, 0, until);
        for (int i = 0; i < 3 && r == ARGAND_RESULT_OK; ++i) r = key(c, ARGAND_KEY_LEFT, 0);
        for (int i = 0; i < 2 && r == ARGAND_RESULT_OK; ++i) r = key(c, ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT);
        return r;
    }
    if (!strncmp(name, "first-cursor-", 13)) { fp_appearance = true; return first_prompt(c, name + 13, NULL, 0, until); }
    if (!strncmp(name, "first-typed-", 12))
        return first_prompt(c, name + 12, first_typing, sizeof(first_typing) / sizeof(*first_typing), until);
    if (!strncmp(name, "first-", 6)) return first_prompt(c, name + 6, NULL, 0, until);
    if (IS("compact-empty")) return compact_scene(c, MARQUEE, NULL, 0);
    if (IS("compact-text")) return compact_scene(c, MARQUEE, SOURCE, END(SOURCE));
    if (IS("compact-scroll")) return compact_scene(c, MARQUEE, long_text, END(long_text));
    if (IS("compact-middle")) return compact_scene(c, MARQUEE, long_text, 40);
    if (IS("compact-select")) {
        ArgandResult r = compact_scene(c, MARQUEE, "Select some words", 17);
        for (int i = 0; i < 3 && r == ARGAND_RESULT_OK; ++i) r = key(c, ARGAND_KEY_LEFT, ARGAND_MOD_SHIFT);
        return r;
    }
    if (IS("compact-grow")) return compact_scene(c, GROW, GROW_TEXT, END(GROW_TEXT));
    if (IS("compact-vim-inline")) return compact_scene(c, VIM_INLINE, VIM_TEXT, END(VIM_TEXT));
    if (IS("compact-vim-full")) return compact_scene(c, VIM_FULL, VIM_TEXT, END(VIM_TEXT));
    static const char bar[] = "\xe2\x94\x82", block[] = "\xe2\x96\x88";
    if (IS("cursor-bar")) return cursor_scene(c, &(Appearance){bar, 0xa3cabe, 0, 0, 0, 0, 0, false}, END(MESSAGE));
    if (IS("cursor-block")) return cursor_scene(c, &(Appearance){block, 0xc7aed7, 0, 0, 0, 0, 0, false}, 6);
    if (IS("cursor-half"))
        return cursor_scene(c, &(Appearance){"\xe2\x96\x8c", 0xe2a4ad, 0, 0, 0, 0, 0, false}, END(MESSAGE));
    if (IS("cursor-underline"))
        return cursor_scene(c, &(Appearance){"\xe2\x96\x81", 0xdcc17e, 0, 0, 0, 0, 0, false}, END(MESSAGE));
    if (IS("cursor-braille"))
        return cursor_scene(c, &(Appearance){"\xe2\xa0\x81", 0x8ccfc4, 0, 0, 0, 0, 0, true}, END(MESSAGE));
    if (IS("cursor-custom"))
        return cursor_scene(c, &(Appearance){"\xe2\x9c\xa6", 0xf1ad80, 0, 0, 0, 0, 0, false}, END(MESSAGE));
    if (IS("cursor-blink"))
        return cursor_scene(c, &(Appearance){bar, 0xa3cabe, 0, 600000, .5, 0, 0, false}, END(MESSAGE));
    /* The pulse turns cos() of the period phase in degrees through
     * 2 pi, a period 180 / pi times longer than the authored one. */
    if (IS("cursor-pulse"))
        return cursor_scene(c, &(Appearance){block, 0xa3cabe, 0xc7aed7, 0, 0, ARGAND_CARET_INK_PULSE,
                                             (ArgandTimeUs)(40000.0 * 180.0 / 3.14159265358979323846 + .5), false},
                            END(MESSAGE));
    if (IS("cursor-cycle"))
        return cursor_scene(c, &(Appearance){block, 0xa3cabe, 0xc7aed7, 0, 0, ARGAND_CARET_INK_CYCLE, 2000000, false},
                            END(MESSAGE));
    Framed f = framed_default();
    if (IS("framed-marquee")) return framed_scene(c, &f, "Framed prompt text");
    if (IS("framed-scroll")) return framed_scene(c, &f, long_text);
    if (IS("framed-grow")) { f.mode = GROW; f.border = ARGAND_BORDER_SQUARE; return framed_scene(c, &f, GROW_TEXT); }
    if (IS("framed-hue")) {
        f.border = ARGAND_BORDER_DOUBLE; f.hue_step = 18; f.hue_speed = 120;
        return framed_scene(c, &f, SOURCE);
    }
    if (IS("framed-select")) {
        f.border = ARGAND_BORDER_HEAVY; f.selection = 0x6a4c7a; f.pad_x = 2; f.margin = 3;
        ArgandResult r = framed_scene(c, &f, "Select the last words here");
        for (int i = 0; i < 2 && r == ARGAND_RESULT_OK; ++i) r = key(c, ARGAND_KEY_LEFT, ARGAND_MOD_SHIFT);
        return r;
    }
    if (IS("framed-plain")) {
        f.none = true; f.background = 0x1a2433; f.alpha = .6; f.accent = 0xe2a4ad;
        return framed_scene(c, &f, "No border, just the strip");
    }
    if (IS("framed-vim-inline")) { f.mode = VIM_INLINE; return framed_scene(c, &f, VIM_TEXT); }
    if (IS("framed-vim-full")) { f.mode = VIM_FULL; return framed_scene(c, &f, GROW_TEXT); }
    #undef IS
    #undef END
    fprintf(stderr, "prompt_catalog: unknown scene %s\n", name);
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

/* The first scalar of a cell's cluster, as the cells hold one scalar. */
static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (b[0] < 0x80) return b[0];
    if ((b[0] & 0xe0) == 0xc0 && g.count >= 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if ((b[0] & 0xf0) == 0xe0 && g.count >= 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    if (g.count >= 4) return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
    return 0xfffd;
}

static unsigned rgb(ArgandRgba c) { return ((unsigned)c.red << 16) | ((unsigned)c.green << 8) | c.blue; }

static ArgandResult dump_frame(Catalog *c, const char *path)
{
    const ArgandFrame *frame = argand_tree_frame(c->tree);
    FILE *out = fopen(path, "w");
    bool ok = out != NULL;
    for (int32_t y = 0; ok && y < (int32_t)H; ++y)
        for (int32_t x = 0; ok && x < (int32_t)W; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            /* The second column of a wide glyph is a blank cell, as in the grid. */
            const bool lead = cell.glyph.count && cell.lead.x == x;
            if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, lead ? decode(cell.glyph) : 32,
                            rgb(lead ? cell.style.foreground : cell.style.background), rgb(cell.style.background));
        }
    if (out && fclose(out)) ok = false;
    return ok ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fputs("usage: prompt_catalog <scene> <time_us> [--dump PATH] [--effects PATH] [--backdrop PATH]\n", stderr);
        return 2;
    }
    const char *dump = NULL, *effects = NULL, *under = NULL, *keys = NULL, *trace = NULL;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--dump")) dump = argv[i + 1];
        else if (!strcmp(argv[i], "--effects")) effects = argv[i + 1];
        else if (!strcmp(argv[i], "--backdrop")) under = argv[i + 1];
        else if (!strcmp(argv[i], "--keys")) keys = argv[i + 1];
        else if (!strcmp(argv[i], "--trace")) trace = argv[i + 1];
    }
    for (int i = 0, at = 0; i < 18; ++i) at += snprintf(long_text + at, sizeof(long_text) - (size_t)at, "%sword%02d",
                                                        i ? " " : "", i);
    const ArgandTimeUs sample = (ArgandTimeUs)strtoull(argv[2], NULL, 10);
    const char *scene = argv[1];
    if (!strncmp(scene, "reduced-", 8)) { motion = ARGAND_MOTION_REDUCED; scene += 8; }
    if (!strncmp(argv[1], "atlas-status", 12) || !strncmp(argv[1], "atlas-indicator", 15)) { W = 160; H = 52; }
    if (!strncmp(scene, "first-", 6) && strcmp(scene, "first-layer")) { W = 96; H = 40; }
    Catalog c = {0};
    ArgandNodeId root;
    const ArgandPanelOptions screen = {.fill = RGB(0x111018u)};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK,
                           .fallback = {.columns = {.min = W, .max = W, .bounded = true}, .rows = {.min = H, .max = H, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    if (check(argand_tree_create(NULL, &c.tree), "tree") ||
        check(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &c.editor), "editor") ||
        check(argand_panel_mount(c.tree, (ArgandNodeId){0}, plain, &screen, &root), "screen") ||
        check(argand_box_layout_mount(c.tree, root, plain, &stack, &c.layers), "layers") ||
        (under && check(load_backdrop(&c, under), "backdrop")) ||
        check(build(&c, scene, sample), scene) ||
        (!under && (strncmp(scene, "first-", 6) || !strcmp(scene, "first-layer")) && check(header(&c), "header"))) return 1;  /* A backdrop already holds the header. */
    c.now = sample;
    if (check(publish(&c), "publish")) return 1;
    if (keys && trace) {
        const ArgandResult traced = check(vim_trace(&c, keys, trace), "trace");
        argand_tree_destroy(c.tree);
        argand_modal_editor_destroy(vim_modal);
        argand_editor_destroy(c.editor);
        return traced == ARGAND_RESULT_OK ? 0 : 1;
    }
    const ArgandFrame *frame = argand_tree_frame(c.tree);
    int ok = 1;
    if (effects && c.prompt.tree) {
        FILE *out = fopen(effects, "w");
        ArgandInputEffect records[256];
        size_t count = 0;
        ok = out && argand_prompt_input_effects(c.tree, c.prompt, records, 256, &count) == ARGAND_RESULT_OK;
        for (size_t i = 0; ok && i < count; ++i)
            fprintf(out, "%llu\t%d\t%llu\t%d\t%d\t%.*s\t%g\n", (unsigned long long)records[i].serial,
                    (int)records[i].kind, (unsigned long long)records[i].at, records[i].cell.x, records[i].cell.y,
                    (int)records[i].text.length, records[i].text.utf8, records[i].intensity);
        if (out && fclose(out)) ok = 0;
    }
    if (dump) {
        FILE *out = fopen(dump, "w");
        ok = ok && out != NULL;
        for (int32_t y = 0; ok && y < (int32_t)H; ++y)
            for (int32_t x = 0; ok && x < (int32_t)W; ++x) {
                ArgandCellView cell;
                ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
                /* The second column of a wide glyph is a blank cell, as in the grid. */
                const bool lead = cell.glyph.count && cell.lead.x == x;
                if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, lead ? decode(cell.glyph) : 32,
                                rgb(lead ? cell.style.foreground : cell.style.background), rgb(cell.style.background));
            }
        if (out && fclose(out)) ok = 0;
    } else {
        ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false, .utf8 = true,
                                                          .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                          .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                         .matte = RGB(0x111018u), .write = file_write, .write_context = stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        ok = ok && argand_frame_present(&sink, frame, NULL, 0) == ARGAND_RESULT_OK;
    }
    argand_tree_destroy(c.tree);
    argand_editor_destroy(c.editor);
    return ok ? 0 : 1;
}
