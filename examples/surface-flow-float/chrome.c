/* The screen around the scene, drawn after resolving the scene's cells: the node card travelling its path, the status line,
 * the compact prompt and the header bar. The scene is the stock simulation
 * view; everything else is stock SDK components and paint hooks over it,
 * in that order. The looks are the prompt stream's options
 * (examples/prompt-catalog), repeated here as data. */
#include "scene.h"

#include <argand/component.h>
#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/notification.h>
#include <argand/paint_mix.h>
#include <argand/prompt.h>
#include <argand/widgets.h>

#include <math.h>
#include <string.h>

#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandMountOptions focusable = {.enabled = true, .focusable = true, .hit_testable = true};

typedef struct Screen {
    const Scene *scene;
    const ArgandSimulation *simulation;
    ArgandTimeUs now;
    ArgandTree *tree;
    ArgandNodeId layers;
    ArgandCellSize size;
} Screen;

static ArgandResult band(Screen *c, ArgandBoxInsets padding, ArgandBoxItem item, ArgandAlign cross, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = padding, .horizontal = ARGAND_ALIGN_START,
                                    .vertical = cross, .fallback = item};
    return argand_box_layout_mount(c->tree, c->layers, plain, &layout, out);
}

static ArgandResult full_layer(Screen *c, const ArgandPaintHook *hook)
{
    const uint32_t w = c->size.columns, h = c->size.rows;
    const ArgandBoxItem whole = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = h, .max = h, .bounded = true}, .grow_columns = false, .grow_rows = false};
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                    .fallback = whole};
    ArgandNodeId slot, layer;
    ArgandResult r = band(c, (ArgandBoxInsets){0}, whole, ARGAND_ALIGN_START, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, slot, plain, &layout, &layer);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(c->tree, layer, hook);
    return r;
}

/* ---- The node card ---------------------------------------------------- */

static size_t text_length(const char *s) { return s ? strlen(s) : 0; }

/* A card of the graph: width from its longest line plus two
 * cells of padding each side (22 to 44), its kind then its label, centred
 * on the node's projected position; a panel of 0x14202a at 0.91 and a
 * rounded border in the node's color, both faded by distance. */
static ArgandResult node_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Screen *c = user;
    const Scene *s = c->scene;
    (void)size;
    ArgandSpatialPath *path = NULL;
    const ArgandSpatialPathOptions o = {.points = s->chrome.path, .count = s->chrome.path_count, .closed = true, .boundary = ARGAND_LOOP};
    ArgandSpatialPathSample at;
    ArgandResult r = argand_spatial_path_create(NULL, &o, &path);
    if (r == ARGAND_RESULT_OK) r = argand_spatial_path_sample(path, s->chrome.path_speed * (c->now / 1e6), &at);
    argand_spatial_path_destroy(path);
    if (r != ARGAND_RESULT_OK) return r;
    ArgandLayerCamera view;
    TRY(argand_simulation_camera(c->simulation, c->size, &view));
    bool visible;
    ArgandPoint p;
    double z;
    TRY(argand_layer_camera_project(&view, at.position, &visible, &p, &z));
    if (!visible) return ARGAND_RESULT_OK;
    const double x = p.x, y = p.y;
    const char *kind = "sample", *label = s->chrome.node_label;
    const int pad = 2, inner_min = (int)(text_length(label) > text_length(kind) ? text_length(label) : text_length(kind));
    int width = inner_min + 2 * pad;
    width = width < 22 ? 22 : width > 44 ? 44 : width;
    const int height = 2 * pad + 2;
    const int left = (int)floor(x / 2 - width / 2.0 + .5), top = (int)floor(y / 4 - height / 2.0 + .5);
    if (left + width < 0 || left >= (int)c->size.columns || top + height < 1) return ARGAND_RESULT_OK;
    double fade = 150 / (z + 30);
    fade = fade < .25 ? .25 : fade > 1 ? 1 : fade;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    const ArgandRgba ink = RGB(s->chrome.node_color);
    r = argand_paint_mix_fill(paint, (ArgandCellRect){{left, top}, {(uint32_t)width, (uint32_t)height}}, RGB(0x14202a), .91 * fade,
                              &tinted);
    for (int yy = top; yy < top + height && r == ARGAND_RESULT_OK; ++yy)
        for (int xx = left; xx < left + width && r == ARGAND_RESULT_OK; ++xx)
            r = argand_paint_mix_glyph(paint, (ArgandCellPoint){xx, yy}, TEXT(" "), RGB(0), 1, NULL);
    const ArgandBorderGlyphs b = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    for (int xx = left + 1; xx < left + width - 1 && r == ARGAND_RESULT_OK; ++xx) {
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){xx, top}, (ArgandByteView){b.horizontal.utf8, b.horizontal.length}, ink, fade, NULL);
        if (r == ARGAND_RESULT_OK) r = argand_paint_mix_glyph(paint, (ArgandCellPoint){xx, top + height - 1}, (ArgandByteView){b.horizontal.utf8, b.horizontal.length}, ink, fade, NULL);
    }
    for (int yy = top + 1; yy < top + height - 1 && r == ARGAND_RESULT_OK; ++yy) {
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left, yy}, (ArgandByteView){b.vertical.utf8, b.vertical.length}, ink, fade, NULL);
        if (r == ARGAND_RESULT_OK) r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left + width - 1, yy}, (ArgandByteView){b.vertical.utf8, b.vertical.length}, ink, fade, NULL);
    }
    if (r == ARGAND_RESULT_OK) r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left, top}, (ArgandByteView){b.top_left.utf8, b.top_left.length}, ink, fade, NULL);
    if (r == ARGAND_RESULT_OK) r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left + width - 1, top}, (ArgandByteView){b.top_right.utf8, b.top_right.length}, ink, fade, NULL);
    if (r == ARGAND_RESULT_OK) r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left, top + height - 1}, (ArgandByteView){b.bottom_left.utf8, b.bottom_left.length}, ink, fade, NULL);
    if (r == ARGAND_RESULT_OK)
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left + width - 1, top + height - 1}, (ArgandByteView){b.bottom_right.utf8, b.bottom_right.length}, ink, fade, NULL);
    for (int i = 0; kind[i] && r == ARGAND_RESULT_OK; ++i)
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left + pad + i, top + pad}, (ArgandByteView){&kind[i], 1}, ink, fade, NULL);
    for (int i = 0; label[i] && r == ARGAND_RESULT_OK; ++i)
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){left + pad + i, top + pad + 1}, (ArgandByteView){&label[i], 1},
                                   RGB(0xe4dfd2), fade, NULL);
    return r;
}

/* ---- Status, prompt, header ------------------------------------------- */

/* The fallback status line: the bottom row from column 1, unframed and
 * unfilled, in material 2's ink, carrying one message posted at the start. */
static ArgandResult status_line(Screen *c, const char *text, uint32_t ink)
{
    const uint32_t w = c->size.columns - 2;
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 1, .top = c->size.rows - 1, .right = 0, .bottom = 0},
                                    .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                    .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandStatusAreaOptions o = {0};
    o.fill = (ArgandTint){.color = RGB(0x122028), .alpha = 0};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.border_ink = (ArgandTint){.color = RGB(ink), .alpha = .7};
    o.layout = ARGAND_STATUS_ORDERED;
    o.speed_x = 8;
    o.speed_y = 1;
    o.fade_us = 500000;
    o.gap_us = 300000;
    o.text = (ArgandTint){.color = RGB(ink), .alpha = 1};
    o.action_border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.action = (ArgandStatusActionStyle){.fill = {.color = RGB(0x27433d), .alpha = .78}, .border = {.color = RGB(ink), .alpha = .9}, .label = {.color = RGB(ink), .alpha = 1}};
    o.action_used = (ArgandStatusActionStyle){.fill = {.color = RGB(0x17262b), .alpha = .78}, .border = {.color = RGB(ink), .alpha = .4}, .label = {.color = RGB(ink), .alpha = .45}};
    ArgandNodeId slot, area;
    ArgandResult r = argand_box_layout_mount(c->tree, c->layers, plain, &layout, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_status_area_mount(c->tree, slot, focusable, &o, &area);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(c->tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(c->tree, c->size);
    const ArgandStatusMessage m = {.text = {text, strlen(text)}, .mode = ARGAND_STATUS_HORIZONTAL};
    if (r == ARGAND_RESULT_OK) r = argand_status_post(c->tree, area, &m, NULL);
    return r;
}

/* The compact caret breathes: 0xaaa0a2 tinted into the cell at 0.25 +
 * 0.15 sin(t / 12000 degrees), with the example's table sine. */
static ArgandResult breathe(void *user, ArgandCaretState *caret)
{
    (void)user;
    caret->tint_alpha = caret->motion == ARGAND_MOTION_FULL ? .25 + .15 * argand_table_sin((double)caret->now / 12000.0) : .4;
    return ARGAND_RESULT_OK;
}

static ArgandResult prompt(Screen *c, ArgandEditor *editor)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.editor = editor;
    o.flow = ARGAND_PROMPT_MARQUEE;
    o.insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = 1, .bottom = 0};
    o.fill = (ArgandTint){.color = RGB(0x0b121b), .alpha = .22};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.text = (ArgandTint){.color = RGB(0xe4dacc), .alpha = 1};
    o.selection = (ArgandTint){.color = RGB(0x43637f), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = RGB(0xaaa0a2), .style = breathe};
    o.min_rows = 1;
    o.max_rows = 8 < c->size.rows - 5 ? 8 : c->size.rows - 5;
    static ArgandPromptLabel chevron;   /* The prompt copies it; set_prompt may read it again. */
    chevron = (ArgandPromptLabel){.text = TEXT(">"), .anchor = ARGAND_PROMPT_TOP_LEFT, .max_columns = 1,
                                  .ink = {.color = RGB(0xbbd7c5), .alpha = 1}, .above = true};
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
    return r;
}

/* The header bar: 0x0b1118 mixed in at 0.9, tinting half blocks and
 * braille, then the title over it. */
static ArgandResult header_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Screen *c = user;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    ArgandResult r = argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, RGB(0x0b1118), .9, &tinted);
    const char *title = c->size.columns < 60 ? "ARGAND | F1 help" : "ARGAND | F1 Help | F6 Reader";
    for (int32_t i = 0; r == ARGAND_RESULT_OK && title[i] && i + 1 < (int32_t)size.columns - 1; ++i)
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){i + 1, 0}, (ArgandByteView){&title[i], 1}, RGB(0xbcc3bb), 1, NULL);
    return r;
}

static ArgandResult header(Screen *c, const ArgandPaintHook *hook)
{
    const uint32_t w = c->size.columns;
    ArgandNodeId slot, bar;
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                 .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandResult r = band(c, (ArgandBoxInsets){0}, (ArgandBoxItem){.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}, ARGAND_ALIGN_START, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, slot, plain, &row, &bar);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(c->tree, bar, hook);
    return r;
}

ArgandResult screen_frame(Scene *s, ArgandTimeUs now, FrameUse use, void *user)
{
    Screen screen_state = {0};
    Screen *c = &screen_state;
    c->scene = s;
    c->now = now;
    c->size = (ArgandCellSize){s->width, s->height};
    const uint32_t w = c->size.columns, h = c->size.rows;
    ArgandNodeId root, view;
    const ArgandPanelOptions screen = {.fill = s->sim.background};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                   .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = h, .max = h, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandSimulationViewOptions options;
    scene_options(s, &options);
    ArgandEditor *editor = NULL;
    ArgandSimulation *simulation = NULL;
    ArgandResult r = argand_tree_create(NULL, &c->tree);
    if (r == ARGAND_RESULT_OK) r = argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor);
    if (r == ARGAND_RESULT_OK) r = argand_panel_mount(c->tree, (ArgandNodeId){0}, plain, &screen, &root);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(c->tree, root, plain, &stack, &c->layers);
    if (r == ARGAND_RESULT_OK) r = argand_simulation_view_mount(c->tree, c->layers, plain, &options, &view);
    if (r == ARGAND_RESULT_OK) r = argand_simulation_view_get(c->tree, view, &simulation);
    c->simulation = simulation;
    ArgandPaintHook node_hook = {.after = node_paint, .user = c}, header_hook = {.after = header_paint, .user = c};
    if (r == ARGAND_RESULT_OK && s->chrome.node_label) r = full_layer(c, &node_hook);
    if (r == ARGAND_RESULT_OK && s->chrome.prompt) r = prompt(c, editor);
    if (r == ARGAND_RESULT_OK && s->chrome.status) r = status_line(c, s->chrome.status, s->chrome.status_color ? s->chrome.status_color : 0x71c2bc);
    if (r == ARGAND_RESULT_OK && s->chrome.header) r = header(c, &header_hook);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(c->tree, now, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(c->tree, c->size);
    if (r == ARGAND_RESULT_OK) r = use(argand_tree_frame(c->tree), simulation, user);
    argand_tree_destroy(c->tree);
    argand_editor_destroy(editor);
    return r;
}
