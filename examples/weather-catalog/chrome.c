/* The study screen's chrome over the scene: the Workbench header
 * bar on row 0 and the stock compact prompt on the bottom rows, drawn by
 * the SDK's label and prompt components after the scene and its weather. The looks are the prompt stream's options
 * (examples/prompt-catalog), repeated here as data. */
#include "scene.h"

#include <argand/component.h>
#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/notification.h>
#include <argand/paint_mix.h>
#include <argand/prompt.h>
#include <argand/widgets.h>

#include <string.h>

#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandMountOptions focusable = {.enabled = true, .focusable = true, .hit_testable = true};

typedef struct Chrome {
    double prompt_alpha;
    const char *draft;
    ArgandTree *tree;
    ArgandNodeId layers;
    const ArgandCellLayer *scene;
    ArgandCellSize size;
} Chrome;

static ArgandResult scene_measure(const void *state, ArgandMeasureContext *m, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state; (void)m;
    *out = (ArgandCellSize){bounds.columns.max, bounds.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult scene_layout(const void *state, ArgandLayoutContext *l, ArgandCellSize area)
{
    (void)state; (void)l; (void)area;
    return ARGAND_RESULT_OK;
}

static size_t utf8(uint32_t s, char out[4])
{
    if (s < 0x80) { out[0] = (char)s; return 1; }
    if (s < 0x800) { out[0] = (char)(0xc0 | s >> 6); out[1] = (char)(0x80 | (s & 63)); return 2; }
    out[0] = (char)(0xe0 | s >> 12); out[1] = (char)(0x80 | ((s >> 6) & 63)); out[2] = (char)(0x80 | (s & 63));
    return 3;
}

/* The scene, cell for cell, as the bottom layer. */
static ArgandResult scene_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Chrome *c = state;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandDrawnCell cell;
            ArgandResult r = argand_cell_layer_get(c->scene, (ArgandCellPoint){x, y}, &cell);
            if (r == ARGAND_RESULT_OK) r = argand_paint_fill(paint, (ArgandCellRect){{x, y}, {1, 1}}, cell.background);
            if (r == ARGAND_RESULT_OK && cell.scalar != 32) {
                char bytes[4];
                r = argand_paint_glyph(paint, (ArgandCellPoint){x, y}, (ArgandByteView){bytes, utf8(cell.scalar, bytes)}, 1,
                                       (ArgandCellStyle){.foreground = cell.foreground, .background = cell.background});
            }
            if (r != ARGAND_RESULT_OK) return r;
        }
    return ARGAND_RESULT_OK;
}

/* The header bar: 0x0b1118 mixed in at 0.9, tinting half blocks and
 * braille, then the title, each glyph folding the ink it covers into the
 * background first, so text over a painted cell keeps its colour. */
static ArgandResult header_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Chrome *c = user;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    ArgandResult r = argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, rgb(0x0b1118), .9, &tinted);
    const char *title = c->size.columns < 60 ? "ARGAND | F1 help" : "ARGAND | F1 Help | F6 Reader";
    for (int32_t i = 0; r == ARGAND_RESULT_OK && title[i] && i + 1 < (int32_t)size.columns - 1; ++i)
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){i + 1, 0}, (ArgandByteView){&title[i], 1}, rgb(0xbcc3bb), 1, NULL);
    return r;
}

static ArgandResult band(Chrome *c, ArgandBoxInsets padding, ArgandBoxItem item, ArgandAlign cross, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = padding, .vertical = cross, .fallback = item};
    return argand_box_layout_mount(c->tree, c->layers, plain, &layout, out);
}

static ArgandResult header(Chrome *c)
{
    static ArgandPaintHook hook;
    hook = (ArgandPaintHook){.after = header_paint, .user = c};
    const uint32_t w = c->size.columns;
    ArgandNodeId slot, bar;
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandResult r = band(c, (ArgandBoxInsets){0}, (ArgandBoxItem){.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}, ARGAND_ALIGN_START, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, slot, plain, &row, &bar);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(c->tree, bar, &hook);
    return r;
}

/* The compact prompt's caret breathes: 0xaaa0a2 tinted into the cell at
 * 0.25 + 0.15 sin(t / 12000 degrees). */
static ArgandResult breathe(void *user, ArgandCaretState *caret)
{
    (void)user;
    caret->tint_alpha = caret->motion == ARGAND_MOTION_FULL ?
        .25 + .15 * sin(fmod((double)caret->now / 12000.0, 360.0) * PI / 180.0) : .4;
    return ARGAND_RESULT_OK;
}

static ArgandResult prompt(Chrome *c, ArgandEditor *editor)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.editor = editor;
    o.flow = ARGAND_PROMPT_MARQUEE;
    o.insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = 1, .bottom = 0};
    o.fill = (ArgandTint){.color = rgb(0x0b121b), .alpha = c->prompt_alpha ? c->prompt_alpha : .22};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.text = (ArgandTint){.color = rgb(0xe4dacc), .alpha = 1};
    o.selection = (ArgandTint){.color = rgb(0x43637f), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = rgb(0xaaa0a2), .style = breathe};
    o.min_rows = 1;
    o.max_rows = 8 < c->size.rows - 5 ? 8 : c->size.rows - 5;
    static ArgandPromptLabel chevron;   /* The prompt copies it; set_prompt may read it again. */
    chevron = (ArgandPromptLabel){.text = TEXT(">"), .anchor = ARGAND_PROMPT_TOP_LEFT, .max_columns = 1,
                                  .ink = {.color = rgb(0xbbd7c5), .alpha = 1}, .above = true};
    o.labels = &chevron;
    o.label_count = 1;
    o.repaint_us = ARGAND_FRAME_US;
    ArgandNodeId slot, node;
    const uint32_t w = c->size.columns;
    ArgandResult r = band(c, (ArgandBoxInsets){.left = 0, .top = 0, .right = 0, .bottom = 2}, (ArgandBoxItem){.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false},
                          ARGAND_ALIGN_END, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_prompt_mount(c->tree, slot, focusable, &o, &node);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(c->tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(c->tree, c->size);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_focus(c->tree, node);
    if (r == ARGAND_RESULT_OK && c->draft)
        r = argand_prompt_draft(c->tree, node, (ArgandByteView){c->draft, strlen(c->draft)}, strlen(c->draft));
    return r;
}

/* The fallback status line: the bottom row from column 1, unframed and
 * unfilled, in material 2, carrying one message posted at the start. */
static ArgandResult status_line(Chrome *c, const char *text)
{
    const uint32_t w = c->size.columns - 2;
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 1, .top = c->size.rows - 1, .right = 0, .bottom = 0},
                                    .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandStatusAreaOptions o = {0};
    o.fill = (ArgandTint){.color = rgb(0x122028), .alpha = 0};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.border_ink = (ArgandTint){.color = rgb(0x71c2bc), .alpha = .7};
    o.layout = ARGAND_STATUS_ORDERED;
    o.speed_x = 8;
    o.speed_y = 1;
    o.fade_us = 500000;
    o.gap_us = 300000;
    o.text = (ArgandTint){.color = rgb(0x71c2bc), .alpha = 1};
    o.action_border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.action = (ArgandStatusActionStyle){.fill = {.color = rgb(0x27433d), .alpha = .78}, .border = {.color = rgb(0x71c2bc), .alpha = .9}, .label = {.color = rgb(0x71c2bc), .alpha = 1}};
    o.action_used = (ArgandStatusActionStyle){.fill = {.color = rgb(0x17262b), .alpha = .78}, .border = {.color = rgb(0x71c2bc), .alpha = .4}, .label = {.color = rgb(0x71c2bc), .alpha = .45}};
    ArgandNodeId slot, area;
    ArgandResult r = argand_box_layout_mount(c->tree, c->layers, plain, &layout, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_status_area_mount(c->tree, slot, focusable, &o, &area);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(c->tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(c->tree, c->size);
    const ArgandStatusMessage m = {.text = {text, strlen(text)}, .mode = ARGAND_STATUS_HORIZONTAL};
    if (r == ARGAND_RESULT_OK) r = argand_status_post(c->tree, area, &m, NULL);
    return r;
}

/* Text widgets: each glyph written over the scene, folding the ink it
 * covers into the background, in the label's color. */
typedef struct Labels { const Scene *scene; } Labels;
static Labels labels;

static ArgandResult labels_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Labels *l = user;
    (void)size;
    ArgandResult r = ARGAND_RESULT_OK;
    for (int k = 0; k < l->scene->label_count && r == ARGAND_RESULT_OK; ++k) {
        const char *text = l->scene->labels[k].text;
        for (int32_t i = 0; text[i] && r == ARGAND_RESULT_OK; ++i)
            r = argand_paint_mix_glyph(paint, (ArgandCellPoint){l->scene->labels[k].x + i, l->scene->labels[k].y},
                                       (ArgandByteView){&text[i], 1}, rgb(l->scene->labels[k].color), 1, NULL);
    }
    return r;
}

ArgandResult chrome_compose(const Scene *scene, const ArgandCellLayer *layer, ArgandTree **tree_out, ArgandEditor **editor_out)
{
    static Chrome chrome;
    Chrome *c = &chrome;
    memset(c, 0, sizeof(*c));
    c->scene = layer;
    c->size = scene->size;
    c->prompt_alpha = scene->prompt_alpha;
    c->draft = scene->draft;
    ArgandNodeId root, leaf;
    const ArgandPanelOptions screen = {.fill = rgb(scene->background)};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK,
                                   .fallback = {.columns = {.min = c->size.columns, .max = c->size.columns, .bounded = true}, .rows = {.min = c->size.rows, .max = c->size.rows, .bounded = true},
                                                .grow_columns = false, .grow_rows = false}};
    static const ArgandComponentOps ops = {.measure = scene_measure, .layout = scene_layout, .update = NULL, .paint = scene_paint, .event = NULL, .dispose = NULL};
    ArgandEditor *editor = NULL;
    ArgandResult r = argand_tree_create(NULL, &c->tree);
    if (r == ARGAND_RESULT_OK) r = argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor);
    if (r == ARGAND_RESULT_OK) r = argand_panel_mount(c->tree, (ArgandNodeId){0}, plain, &screen, &root);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, root, plain, &stack, &c->layers);
    if (r == ARGAND_RESULT_OK) r = argand_tree_mount(c->tree, c->layers, &ops, c, plain, &leaf);
    static ArgandPaintHook text_hook;
    ArgandNodeId text_slot, text_layer;
    labels = (Labels){scene};
    text_hook = (ArgandPaintHook){.after = labels_paint, .user = &labels};
    if (r == ARGAND_RESULT_OK && scene->label_count) {
        r = band(c, (ArgandBoxInsets){0}, (ArgandBoxItem){.columns = {.min = c->size.columns, .max = c->size.columns, .bounded = true},
                                                   .rows = {.min = c->size.rows, .max = c->size.rows, .bounded = true}, .grow_columns = false, .grow_rows = false},
                 ARGAND_ALIGN_START, &text_slot);
        const ArgandBoxLayout whole = {.kind = ARGAND_BOX_LAYOUT_STACK,
                                       .fallback = {.columns = {.min = c->size.columns, .max = c->size.columns, .bounded = true},
                                                    .rows = {.min = c->size.rows, .max = c->size.rows, .bounded = true}, .grow_columns = false, .grow_rows = false}};
        if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, text_slot, plain, &whole, &text_layer);
        if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(c->tree, text_layer, &text_hook);
    }
    if (r == ARGAND_RESULT_OK) r = prompt(c, editor);
    if (r == ARGAND_RESULT_OK && scene->status_text) r = status_line(c, scene->status_text);
    if (r == ARGAND_RESULT_OK) r = header(c);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(c->tree, scene->now, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(c->tree, c->size);
    *tree_out = c->tree;
    *editor_out = editor;
    return r;
}
