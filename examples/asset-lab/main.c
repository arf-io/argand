/* Asset Lab: TheDraw lettering, TrueType type on the sample grid, named
 * palettes, the SDK's stock materials and the example's cell-art composition,
 * all through the public SDK.
 *
 *   asset_lab                                 everything, to the terminal
 *   asset_lab cell-art OPACITY [--dump PATH]  art over half blocks, braille and text
 *   asset_lab material NAME TIME_US [--palettes FILE] [--widget rule|text] [--data] [--dump PATH]
 *   asset_lab tdf TEXT [--dump PATH]          TheDraw color lettering
 *   asset_lab ttf TEXT [--dump PATH]          TrueType text, braille samples
 *   asset_lab palettes FILE [--dump PATH]     swatches of a palettes.json
 *   asset_lab materials                       the SDK's stock material names
 *   asset_lab old SCENE ARGS...               a scene as catalog vocabulary commands, as JSON
 *   asset_lab write-tdf PATH | write-ttf PATH the example's own font files
 *   asset_lab coverage TEXT                   per-sample TrueType coverage (x y share)
 *   asset_lab oklch                           "L C h" rows to RGB24, the example's conversion rule
 *
 * `old` prints a scene as catalog commands built from the same data, so a
 * catalog replay and the example read one definition. */
#include "asset_lab.h"

#include <argand/prompt_material.h>
#include <argand/canvas.h>
#include <argand/cell_art.h>
#include <argand/component.h>
#include <argand/layout.h>
#include <argand/material.h>
#include <argand/outline_font.h>
#include <argand/palette.h>
#include <argand/pattern_material.h>
#include <argand/present.h>
#include <argand/prompt.h>
#include <argand/editor.h>
#include <argand/tdf.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
/* The example's sine and cosine: the SDK's 4096-step table. */
static const ArgandMath table = {.source = ARGAND_MATH_TABLE};

static const char *option(int argc, char **argv, const char *name);
static int tdf_art(const char *text, ArgandCellArt **out);

/* --- Output ------------------------------------------------------------ */

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    if (g.count == 4) return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
    return 0xfffd;
}

static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

/* x y scalar fg bg per cell, like examples/widget-sheet, or the terminal. */
static int emit(const ArgandFrame *frame, const char *dump)
{
    const ArgandCellSize size = argand_frame_size(frame);
    if (dump) {
        FILE *out = fopen(dump, "w");
        int ok = out != NULL;
        for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
            for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
                ArgandCellView cell;
                ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
                if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, cell.glyph.count ? decode(cell.glyph) : 32,
                                packed(cell.style.foreground), packed(cell.style.background));
            }
        if (out && fclose(out)) ok = 0;
        return ok ? 0 : 1;
    }
    ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false, .utf8 = true,
                                                      .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                      .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                     .matte = RGB(0x0b1528), .write = file_write, .write_context = stdout};
    const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
    const int ok = argand_frame_present(&sink, frame, NULL, 0) == ARGAND_RESULT_OK;
    fputs("\n", stdout);
    return ok ? 0 : 1;
}

static ArgandResult check(ArgandResult result, const char *what)
{
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "asset_lab: %s failed (%d)\n", what, (int)result);
    return result;
}

/* A screen: a full panel and a stack of positioned layers. */
typedef struct Screen { ArgandTree *tree; ArgandNodeId stack; ArgandCellSize size; } Screen;

static ArgandResult screen_open(Screen *s, ArgandCellSize size, ArgandRgba background)
{
    ArgandNodeId root;
    const ArgandPanelOptions panel = {.fill = background};
    /* A full-screen stack, so a layer can also align to the bottom edge. */
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK,
                           .fallback = {.columns = {.min = size.columns, .max = size.columns, .bounded = true}, .rows = {.min = size.rows, .max = size.rows, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    s->size = size;
    ArgandResult r = argand_tree_create(NULL, &s->tree);
    if (r == ARGAND_RESULT_OK) r = argand_panel_mount(s->tree, (ArgandNodeId){0}, plain, &panel, &root);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(s->tree, root, plain, &stack, &s->stack);
    return r;
}

/* A layer whose content sits at (x, y) and keeps its preferred size. */
static ArgandResult layer(Screen *s, int32_t x, int32_t y, ArgandNodeId *out)
{
    const ArgandBoxLayout place = {.kind = ARGAND_BOX_LAYOUT_STACK,
                           .padding = {.left = (uint32_t)x, .top = (uint32_t)y, .right = 0, .bottom = 0},
                           .fallback = {.columns = {.min = 0, .max = 0, .bounded = false}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false}};
    return argand_box_layout_mount(s->tree, s->stack, plain, &place, out);
}

static int screen_finish(Screen *s, ArgandTimeUs now, const char *dump)
{
    int status = 1;
    if (check(argand_tree_tick(s->tree, now, ARGAND_MOTION_FULL), "tick") == ARGAND_RESULT_OK &&
        check(argand_tree_publish(s->tree, s->size), "publish") == ARGAND_RESULT_OK)
        status = emit(argand_tree_frame(s->tree), dump);
    argand_tree_destroy(s->tree);
    return status;
}

/* --- Cell art over mixed glyph families -------------------------------- */

typedef struct ArtSpec { const char *glyphs[6]; uint32_t fg[6], bg[6]; } ArtSpec;
static const ArtSpec under_rows[2] = {
    {{"▀", "⣕", "█", "q", "▄", " "}, {0x42b8bc, 0xc586e1, 0x6f9f4a, 0xe2d9c9, 0xffca71, 0}, {0x101319, 0x221d33, 0x0b1528, 0x31354f, 0x240b15, 0x7e2244}},
    {{"⠿", "▀", "A", "█", "⡇", "▒"}, {0x8fbbde, 0xdc6470, 0x9fb9b0, 0x2857a0, 0xe5c2a9, 0x91a78e}, {0x162c58, 0x11100e, 0x504565, 0x0b111c, 0x3a2f4c, 0x101010}},
};
static const ArtSpec over_rows[2] = {
    {{"A", "R", "F", "█", "", "▓"}, {0xe2d9c9, 0xb6a4c4, 0xae7357, 0x4dab91, 0, 0x693cc7}, {0x31354f, 0x655679, 0x11100e, 0x2a2a2a, 0, 0x100e1b}},
    {{"A", "R", "F", "█", "x", ""}, {0x9fb9b0, 0xc7bca7, 0xee7f2d, 0x42aebb, 0xffffff, 0}, {0x475e55, 0x0b1528, 0x741c27, 0x153044, 0x000000, 0}},
};

static uint32_t scalar_of(const char *utf8)
{
    return *utf8 ? decode((ArgandByteView){utf8, strlen(utf8)}) : 0;
}

static void art_cells(const ArtSpec rows[2], ArgandDrawnCell cells[12])
{
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 6; ++c)
            cells[r * 6 + c] = (ArgandDrawnCell){.scalar = scalar_of(rows[r].glyphs[c]), .foreground = RGB(rows[r].fg[c]), .background = RGB(rows[r].bg[c])};
}

static int scene_cell_art(double opacity, const char *dump)
{
    ArgandDrawnCell under[12], over[12];
    art_cells(under_rows, under);
    art_cells(over_rows, over);
    Screen s;
    ArgandNodeId a, b, node;
    const ArgandCellArtOptions bottom = {.art = {.cells = under, .size = {6, 2}}, .opacity = 1, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    const ArgandCellArtOptions top = {.art = {.cells = over, .size = {6, 2}}, .opacity = opacity, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    if (check(screen_open(&s, (ArgandCellSize){40, 12}, RGB(0x0b1528)), "screen") ||
        check(layer(&s, 2, 2, &a), "layer") || check(argand_cell_art_mount(s.tree, a, plain, &bottom, &node), "under") ||
        check(layer(&s, 3, 3, &b), "layer") || check(argand_cell_art_mount(s.tree, b, plain, &top, &node), "over"))
        return 1;
    return screen_finish(&s, 0, dump);
}

static void print_art_command(int id, const ArgandDrawnCell *cells, ArgandCellSize size, int x, int y, double alpha, bool first,
                              const char *layer)
{
    printf("%s{\"op\": \"cell-art\", \"id\": %d, \"width\": %u, \"height\": %u, \"x\": %d, \"y\": %d, "
           "\"alpha\": %.17g, \"layer\": \"%s\", \"cells\": [", first ? "" : ", ", id, size.columns, size.rows,
           x, y, alpha, layer);
    for (size_t i = 0; i < (size_t)size.columns * size.rows; ++i)
        printf("%s[%u, %u, %u]", i ? ", " : "", cells[i].scalar, packed(cells[i].foreground),
               packed(cells[i].background));
    printf("]}");
}


/* Art beneath or above the text widget: a 0.3-alpha fill of
 * 0x142029 and its label, over a 0x101319 screen. */
static int scene_art_widget(bool overlay, const char *dump)
{
    ArgandDrawnCell under[12];
    art_cells(under_rows, under);
    Screen s;
    ArgandNodeId a, place, sized, slot, node;
    const ArgandCellArtOptions art = {.art = {.cells = under, .size = {6, 2}}, .opacity = 1, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    const ArgandPanelOptions panel = {.fill = {0x14, 0x20, 0x29, 77}};
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK,
                         .fallback = {.columns = {.min = 60, .max = 60, .bounded = true}, .rows = {.min = 3, .max = 3, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    const ArgandLabelOptions label = {.text = TEXT("Text"), .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                                 .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = RGB(0x71c2bc), .background = {0, 0, 0, 0}}}};
    if (check(screen_open(&s, (ArgandCellSize){80, 24}, RGB(0x101319)), "screen")) return 1;
    if (!overlay && (check(layer(&s, 9, 5, &a), "layer") || check(argand_cell_art_mount(s.tree, a, plain, &art, &node), "art")))
        return 1;
    /* The widget mixes its 0.3 fill and its text over what is
     * beneath in encoded sRGB, tinting half blocks and braille. */
    static const ArgandMaterialMix fill_rule = {.fill_alpha = .3, .fill = {.ink = ARGAND_MIX_INK_TINTED}};
    static const ArgandMaterialMix text_rule = {0};
    static ArgandMaterialHook fill_hook, text_hook;
    fill_hook = (ArgandMaterialHook){.mix = &fill_rule};
    text_hook = (ArgandMaterialHook){.mix = &text_rule};
    const ArgandPaintHook fill_paint = argand_material_hook(&fill_hook), text_paint = argand_material_hook(&text_hook);
    if (check(layer(&s, 8, 5, &place), "layer") || check(argand_box_layout_mount(s.tree, place, plain, &box, &sized), "box") ||
        check(argand_panel_mount(s.tree, sized, plain, &panel, &slot), "slot") ||
        check(argand_tree_set_paint_hook(s.tree, slot, &fill_paint), "fill rule") ||
        check(argand_label_mount(s.tree, slot, plain, &label, &node), "label") ||
        check(argand_tree_set_paint_hook(s.tree, node, &text_paint), "text rule")) return 1;
    if (overlay && (check(layer(&s, 9, 5, &a), "layer") || check(argand_cell_art_mount(s.tree, a, plain, &art, &node), "art")))
        return 1;
    return screen_finish(&s, 0, dump);
}

/* --- Cell art on a whole screen --------------------------------------- */

/* The screen's chrome, as examples/prompt-catalog draws it: the
 * header bar on row 0 (a label over a 0.9 mix of 0x0b1118) and the stock
 * compact prompt on the bottom rows (a 0.22 tint, a breathing caret). */
static ArgandResult header_fill(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user;
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, RGB(0x0b1118u), .9, NULL);
}

static ArgandResult chrome_header(Screen *s)
{
    static const ArgandPaintHook fill = {.before = header_fill};
    const ArgandLabelOptions text = {.text = TEXT("ARGAND | F1 Help | F6 Reader"),
                                     .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                  .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = RGB(0xbcc3bbu), .background = {0, 0, 0, 0}}}};
    const ArgandBoxLayout band = {.kind = ARGAND_BOX_LAYOUT_STACK,
                          .fallback = {.columns = {.min = s->size.columns, .max = s->size.columns, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    const ArgandBoxLayout inset = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 1, .top = 0, .right = 1, .bottom = 0},
                           .fallback = {.columns = {.min = 0, .max = s->size.columns - 2, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = true, .grow_rows = false}};
    ArgandNodeId place, sized, inner, label;
    ArgandResult r = layer(s, 0, 0, &place);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(s->tree, place, plain, &band, &sized);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(s->tree, sized, plain, &inset, &inner);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(s->tree, inner, &fill);
    if (r == ARGAND_RESULT_OK) r = argand_label_mount(s->tree, inner, plain, &text, &label);
    return r;
}

static ArgandResult chrome_prompt(Screen *s, ArgandEditor *editor, ArgandPromptOptions *o)
{
    *o = argand_prompt_options_default();
    o->editor = editor;
    o->flow = ARGAND_PROMPT_MARQUEE;
    o->insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = 1, .bottom = 0};
    o->fill = (ArgandTint){.color = RGB(0x0b121bu), .alpha = .22};
    o->fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o->text = (ArgandTint){.color = RGB(0xe4dacc), .alpha = 1};
    o->selection = (ArgandTint){.color = RGB(0x43637fu), .alpha = .8};
    o->caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = RGB(0xaaa0a2u), .style = argand_caret_breathe};
    o->min_rows = 1;
    o->max_rows = 8;
    static ArgandPromptLabel chevron;   /* The prompt copies it; set_prompt may read it again. */
    chevron = (ArgandPromptLabel){.text = TEXT(">"), .anchor = ARGAND_PROMPT_TOP_LEFT, .max_columns = 1,
                                  .ink = {.color = RGB(0xbbd7c5u), .alpha = 1}, .above = true};
    o->labels = &chevron;
    o->label_count = 1;
    o->repaint_us = ARGAND_FRAME_US;
    const ArgandBoxLayout bottom = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 0, .top = 0, .right = 0, .bottom = 2},
                            .vertical = ARGAND_ALIGN_END,
                            .fallback = {.columns = {.min = s->size.columns, .max = s->size.columns, .bounded = true}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false}};
    ArgandNodeId slot, prompt;
    ArgandResult r = argand_box_layout_mount(s->tree, s->stack, plain, &bottom, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_prompt_mount(s->tree, slot, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, o, &prompt);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(s->tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(s->tree, s->size);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_focus(s->tree, prompt);
    return r;
}

/* Lettering and a small art block as one screen's background (or overlay)
 * layer, under the 0.3-alpha text widget, the header and the
 * prompt. Over time the art fades and slides as the example's cell-art
 * commands would move it: alpha 1, 0.5, 0.25 and two columns per 0.6 s. */
typedef struct ArtScreen { double alpha; int32_t shift; } ArtScreen;
static ArtScreen art_screen_at(ArgandTimeUs now)
{
    const int step = now >= 1200000 ? 2 : now >= 600000 ? 1 : 0;
    return (ArtScreen){step == 2 ? .25 : step == 1 ? .5 : 1, 2 * step};
}

static int scene_art_screen(bool overlay, ArgandTimeUs now, const char *dump)
{
    ArgandCellArt *letters = NULL;
    if (tdf_art("ARGAND", &letters)) return 1;
    ArgandDrawnCell block[12];
    art_cells(under_rows, block);
    const ArtScreen at = art_screen_at(now);
    Screen s;
    ArgandEditor *editor = NULL;
    static ArgandPromptOptions prompt;
    ArgandNodeId a, b, node, place, sized, slot;
    const ArgandCellArtOptions big = {.art = argand_cell_art_view(letters), .opacity = at.alpha, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    const ArgandCellArtOptions small = {.art = {.cells = block, .size = {6, 2}}, .opacity = at.alpha, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    static const ArgandMaterialMix fill_rule = {.fill_alpha = .3, .fill = {.ink = ARGAND_MIX_INK_TINTED}};
    static const ArgandMaterialMix text_rule = {0};
    static ArgandMaterialHook fill_hook, text_hook;
    fill_hook = (ArgandMaterialHook){.mix = &fill_rule};
    text_hook = (ArgandMaterialHook){.mix = &text_rule};
    const ArgandPaintHook fill_paint = argand_material_hook(&fill_hook), text_paint = argand_material_hook(&text_hook);
    const ArgandPanelOptions panel = {.fill = RGB(0x142029)};
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK,
                         .fallback = {.columns = {.min = 40, .max = 40, .bounded = true}, .rows = {.min = 5, .max = 5, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    const ArgandLabelOptions label = {.text = TEXT("Text over art"), .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE,
                                      .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = RGB(0x71c2bc), .background = {0, 0, 0, 0}}}};
    int status = 1;
    if (check(screen_open(&s, (ArgandCellSize){80, 24}, RGB(0x111018)), "screen") ||
        check(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor), "editor")) goto done;
    if (!overlay && (check(layer(&s, 4 + at.shift, 10, &a), "layer") ||
                     check(argand_cell_art_mount(s.tree, a, plain, &big, &node), "letters") ||
                     check(layer(&s, 30 + at.shift, 20, &b), "layer") ||
                     check(argand_cell_art_mount(s.tree, b, plain, &small, &node), "block"))) goto done;
    if (check(layer(&s, 8, 9, &place), "layer") || check(argand_box_layout_mount(s.tree, place, plain, &box, &sized), "box") ||
        check(argand_panel_mount(s.tree, sized, plain, &panel, &slot), "widget") ||
        check(argand_tree_set_paint_hook(s.tree, slot, &fill_paint), "fill rule") ||
        check(argand_label_mount(s.tree, slot, plain, &label, &node), "label") ||
        check(argand_tree_set_paint_hook(s.tree, node, &text_paint), "text rule") ||
        check(chrome_prompt(&s, editor, &prompt), "prompt") || check(chrome_header(&s), "header")) goto done;
    if (overlay && (check(layer(&s, 4 + at.shift, 10, &a), "layer") ||
                    check(argand_cell_art_mount(s.tree, a, plain, &big, &node), "letters") ||
                    check(layer(&s, 30 + at.shift, 20, &b), "layer") ||
                    check(argand_cell_art_mount(s.tree, b, plain, &small, &node), "block"))) goto done;
    for (ArgandTimeUs t = 0; t < now; t += 100000)
        if (check(argand_tree_tick(s.tree, t, ARGAND_MOTION_FULL), "tick") || check(argand_tree_publish(s.tree, s.size), "publish"))
            goto done;
    status = screen_finish(&s, now, dump);
    s.tree = NULL;
done:
    if (s.tree) argand_tree_destroy(s.tree);
    argand_editor_destroy(editor);
    argand_cell_art_destroy(letters);
    return status;
}

/* --- Materials --------------------------------------------------------- */

/* The SDK's 24 stock materials (<argand/pattern_material.h>): 12 channel
 * materials and 12 pattern materials, each over a palette of its own.
 * --palettes FILE replaces a pattern material's palette and base with the
 * named palette of the same id from a palettes.json. */
static const char *const pattern_names[] = {"solid", "linear", "diagonal", "wave", "rotating-linear", "plasma",
                                            "concentric", "moire", "aurora", "interference", "chevrons", "diamond"};
/* The palette each pattern material is drawn in, by palettes.json id. */
static const char *const pattern_palettes[] = {"black-creme", "neon-dreams", "molten-lava", "saas-blue", "rainbow-bright",
                                               "smart-dark", "copper", "lavender-hush", "aurora", "vapor",
                                               "primary-kitsch", "gold"};

static bool is_pattern(const char *name)
{
    size_t index;
    ArgandStockMaterialInfo info;
    return argand_material_stock_find(name, &index) == ARGAND_RESULT_OK && argand_material_stock_info(index, &info) == ARGAND_RESULT_OK &&
           info.pattern;
}

/* The stock material, its pattern palette and base replaced from FILE when given. */
static int load_material(const char *name, const char *palettes_path, ArgandStockMaterial *out)
{
    ArgandMaterialStockOptions options = {0};
    ArgandPaletteSet *set = NULL;
    static char text[1 << 20];
    if (palettes_path && is_pattern(name)) {
        ArgandStockMaterial stock;
        if (check(argand_material_stock(name, NULL, &stock), name)) return 1;
        FILE *file = fopen(palettes_path, "rb");
        const size_t length = file ? fread(text, 1, sizeof text, file) : 0;
        if (file) fclose(file);
        const char *id = pattern_palettes[stock.pattern.kind];
        ArgandNamedPalette palette;
        if (check(argand_palette_set_decode_json((ArgandByteView){text, length}, NULL, NULL, &set), "palettes") ||
            check(argand_palette_set_find(set, (ArgandByteView){id, strlen(id)}, &palette), id)) {
            argand_palette_set_destroy(set);
            return 1;
        }
        options.palette = (ArgandPaletteView){.colors = palette.colors.colors,
                                              .count = palette.colors.count > 32 ? 32 : palette.colors.count};
        options.base = palette.background;
        options.base.alpha = 255;
    }
    const ArgandResult r = check(argand_material_stock(name, &options, out), name);
    argand_palette_set_destroy(set);
    return r != ARGAND_RESULT_OK;
}

static const char *const boundaries[] = {"clamp", "loop", "reverse", "random", "smooth-random"};
static const char *easing_name(ArgandEasing e)
{
    static const ArgandEasing sdk[] = {ARGAND_LINEAR, ARGAND_EASE_IN, ARGAND_EASE_OUT, ARGAND_SMOOTH, ARGAND_SMOOTHER, ARGAND_SINE, ARGAND_STEP_END};
    static const char *const names[] = {"linear", "ease-in", "ease-out", "smooth", "smoother", "sine", "step"};
    for (size_t i = 0; i < sizeof sdk / sizeof *sdk; ++i) if (sdk[i] == e) return names[i];
    return "linear";
}

static void print_track(const ArgandPaintTrack *t)
{
    printf("{\"initial\": %.17g, \"rate\": %.17g, \"min\": %.17g, \"max\": %.17g, \"step\": %.17g, \"periodMs\": %u, "
           "\"boundary\": \"%s\", \"easing\": \"%s\", \"seed\": %u}", t->initial, t->rate, t->minimum, t->maximum, t->step,
           (unsigned)(t->period_us / 1000), boundaries[t->boundary], easing_name(t->easing), t->seed);
}

/* The catalog material command of a stock material: its space and channel
 * names, tracks, stops and colors, or its pattern. */
static void print_material_command(const ArgandStockMaterial *m)
{
    if (m->ink.kind == ARGAND_PAINT_SAMPLER) {
        const ArgandPatternMaterial *p = &m->pattern;
        printf("{\"op\": \"material\", \"id\": 2, \"pattern\": {\"kind\": \"%s\", \"periodMs\": %u, \"baseRgb\": %u, "
               "\"brightnessMilli\": %d, \"saturationMilli\": %d, \"palette\": [", pattern_names[p->kind],
               p->period_ms, packed(p->base), p->brightness, p->saturation);
        for (uint32_t i = 0; i < p->palette_count; ++i) printf("%s%u", i ? ", " : "", packed(p->palette[i]));
        printf("]}}");
        return;
    }
    const ArgandPaintChannels *c = &m->ink.content.channels;
    const char *space = "rgb", *keys = "rgb";
    switch (c->space) {
    case ARGAND_COLOR_OKLCH: space = "oklch"; keys = "lch"; break;
    case ARGAND_COLOR_OKLAB: space = "oklab"; keys = "lab"; break;
    case ARGAND_COLOR_HSL: space = "hsl"; keys = "hsl"; break;
    case ARGAND_COLOR_HSV: space = "hsb"; keys = "hsv"; break;
    case ARGAND_COLOR_LINEAR_SRGB: space = "linear-rgb"; break;
    case ARGAND_COLOR_CMYK: space = "cmyk"; keys = "cmyk"; break;
    default: if (c->palette.count) { space = "indexed"; keys = "i"; } break;
    }
    printf("{\"op\": \"material\", \"id\": 2, \"space\": \"%s\", \"channels\": {", space);
    for (size_t k = 0; k < strlen(keys); ++k) {
        printf("%s\"%c\": ", k ? ", " : "", keys[k]);
        print_track(&c->channel[k]);
    }
    printf("}");
    if (c->stop_count) {
        printf(", \"gradient\": [");
        for (size_t i = 0; i < c->stop_count; ++i)
            printf("%s[%.17g, %.17g, %.17g]", i ? ", " : "", c->stops[i].channel[0], c->stops[i].channel[1], c->stops[i].channel[2]);
        printf("], \"index\": ");
        print_track(&c->stop_position);
    }
    if (c->palette.count) {
        printf(", \"colors\": [");
        for (size_t i = 0; i < c->palette.count; ++i) printf("%s%u", i ? ", " : "", packed(c->palette.colors[i]));
        printf("]");
    }
    printf("}");
}

/* The widget atlas screen: 80 x 24, a 0.3-alpha widget fill. */
static const char widget_screen[] =
    "{\"op\": \"resize\", \"width\": 80, \"height\": 24}, "
    "{\"op\": \"environment\", \"style\": \"solid\", \"background\": 1053465, \"stars\": 0}";

/* The SDK's own pattern fields, set from the pattern's
 * parameters where the field has the same geometry: solid, linear,
 * concentric (radial), diamond and chevrons. Distances become cells per
 * cycle, the 1024-step phase a looping tween and the palette a repeating
 * smoothstep ramp in encoded sRGB. Returns false for the other kinds. */
static bool pattern_as_data(const ArgandPatternMaterial *c, ArgandPaint *paint, ArgandTween *phase, ArgandRgba colors[32])
{
    static const ArgandPattern kinds[] = {ARGAND_PATTERN_LINEAR, ARGAND_PATTERN_CONCENTRIC, ARGAND_PATTERN_DIAMOND, ARGAND_PATTERN_CHEVRONS};
    static const ArgandPaintPattern fields[] = {ARGAND_PAINT_LINEAR, ARGAND_PAINT_RADIAL, ARGAND_PAINT_DIAMOND, ARGAND_PAINT_CHEVRONS};
    if (c->kind == ARGAND_PATTERN_SOLID) {
        *paint = (ArgandPaint){.kind = ARGAND_PAINT_SOLID, .opacity = 1};
        paint->content.solid = argand_color_from_rgba((ArgandRgba){c->base.red, c->base.green, c->base.blue, 255});
        return true;
    }
    int k = -1;
    for (int i = 0; i < 4; ++i) if (c->kind == kinds[i]) k = i;
    if (k < 0) return false;
    for (uint32_t i = 0; i < c->palette_count; ++i) colors[i] = (ArgandRgba){c->palette[i].red, c->palette[i].green, c->palette[i].blue, 255};
    *phase = (ArgandTween){.from = 0, .to = 1, .duration_us = (uint64_t)c->period_ms * 1000, .delay_us = 0, .easing = ARGAND_LINEAR, .repeat = ARGAND_LOOP};
    const double cells = c->scale / 256.0, aspect = c->aspect / 1000.0;
    const bool focused = k == 1 || k == 2;
    *paint = (ArgandPaint){.kind = ARGAND_PAINT_PALETTE, .opacity = 1};
    paint->field = (ArgandPaintField){.pattern = fields[k], .origin_x = focused ? c->focus_x / 256.0 : -c->origin_x,
                                      .origin_y = focused ? c->focus_y / 256.0 : -c->origin_y, .scale_x = cells, .scale_y = cells / aspect,
                                      .angle_degrees = 0, .rotation = ARGAND_PATTERN_TURN_FIXED, .rotation_period_us = 0, .swing_degrees = 0, .reverse_rotation = false, .phase = c->phase / 1024.0, .wave_amplitude = 0, .phase_track = phase};
    paint->content.palette = (ArgandPaletteRamp){.palette = {.colors = colors, .count = c->palette_count}, .filter = ARGAND_PALETTE_LINEAR, .address = ARGAND_PAINT_REPEAT,
        .interpolation = {.space = ARGAND_COLOR_SRGB, .gamut = ARGAND_GAMUT_CLIP, .hue = ARGAND_HUE_SHORTER, .alpha = ARGAND_ALPHA_STRAIGHT}, .easing = ARGAND_SMOOTH};
    return true;
}

/* A material on a 60 x 3 widget at (8, 5): on a rule's travelling glyphs
 * or on a label's text, sampled from the screen's origin. */
static int scene_material(const char *name, bool rule, bool data, ArgandTimeUs now, const char *palettes,
                          const char *dump)
{
    static ArgandStockMaterial material;
    static ArgandTween phase;
    static ArgandRgba ramp[32];
    if (load_material(name, palettes, &material)) return 1;
    if (data && material.ink.kind == ARGAND_PAINT_SAMPLER && !pattern_as_data(&material.pattern, &material.ink, &phase, ramp)) {
        fprintf(stderr, "asset_lab: %s has no SDK field of the same geometry\n", name);
        return 2;
    }
    material.hook.origin = (ArgandCellPoint){8, 5};
    Screen s;
    ArgandNodeId place, slot, node;
    const ArgandRgba fill = RGB(0x11171e), ink = RGB(0x71c2bc);
    const ArgandPanelOptions panel = {.fill = fill};
    if (check(screen_open(&s, (ArgandCellSize){80, 24}, RGB(0x101319)), "screen") ||
        check(layer(&s, 8, 5, &place), "layer")) return 1;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK,
                         .fallback = {.columns = {.min = 60, .max = 60, .bounded = true}, .rows = {.min = 3, .max = 3, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandNodeId sized;
    if (check(argand_box_layout_mount(s.tree, place, plain, &box, &sized), "box") ||
        check(argand_panel_mount(s.tree, sized, plain, &panel, &slot), "slot")) return 1;
    const ArgandPaintHook paint_hook = argand_material_stock_hook(&material);
    if (rule) {
        ArgandGlyph strokes[6];  /* The rule copies them when it is mounted. */
        ArgandRuleOptions options = {.color = {.foreground = ink, .background = fill}};
        if (check(argand_glyph_pattern("─·_‾-━", 150000, strokes, 6, &options.pattern), "pattern") ||
            check(argand_rule_mount(s.tree, slot, plain, options, &node), "rule") ||
            check(argand_tree_set_paint_hook(s.tree, node, &paint_hook), "hook")) return 1;
    } else {
        /* The hook recolors the label's text as the tree paints it, on the
         * hook's repaint cadence: the label carries no color of its own. */
        const ArgandLabelOptions label = {.text = TEXT("Text"), .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                                     .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = ink, .background = fill}}};
        if (check(argand_label_mount(s.tree, slot, plain, &label, &node), "label") ||
            check(argand_tree_set_paint_hook(s.tree, node, &paint_hook), "hook")) return 1;
    }
    /* Run the tree from zero, so the frame is what a live tree shows at now. */
    for (ArgandTimeUs t = 0; t < now; t += 100000)
        if (check(argand_tree_tick(s.tree, t, ARGAND_MOTION_FULL), "tick") || check(argand_tree_publish(s.tree, s.size), "publish"))
            return 1;
    return screen_finish(&s, now, dump);
}

/* --- TheDraw and TrueType ---------------------------------------------- */

static unsigned char font_bytes[1 << 16];

static int tdf_art(const char *text, ArgandCellArt **out)
{
    const size_t n = lab_tdf_font(font_bytes, sizeof font_bytes);
    ArgandTdfFontSet *set;
    if (!n || check(argand_tdf_decode((ArgandByteView){(const char *)font_bytes, n}, NULL, &set), "tdf")) return 1;
    const ArgandTdfTextOptions options = {.font = 0};
    const ArgandResult r = argand_tdf_render(set, (ArgandByteView){text, strlen(text)}, &options, NULL, out);
    argand_tdf_destroy(set);
    return check(r, "lettering") != ARGAND_RESULT_OK;
}

/* TrueType text on a braille canvas, read back as cell art. */
static const char *font_path;   /* --font: draw with this file instead of the lab font. */

static int ttf_art(const char *text, ArgandCanvas **keep, ArgandCellArt **out)
{
    size_t n = 0;
    if (font_path) {
        FILE *f = fopen(font_path, "rb");
        if (f) { n = fread(font_bytes, 1, sizeof font_bytes, f); fclose(f); }
    } else {
        n = lab_ttf_font(font_bytes, sizeof font_bytes);
    }
    ArgandOutlineFont *font;
    if (!n || check(argand_outline_font_decode((ArgandByteView){(const char *)font_bytes, n}, NULL, &font), "ttf")) return 1;
    ArgandOutlineTextOptions o = {.size = 32, .x = 2, .y = 34, .ink = {.color = RGB(0xe2d9c9), .owner = 1, .composite = NULL}, .kerning = true};
    double width;
    ArgandCanvas *canvas = NULL;
    ArgandFrame *frame = NULL;
    int status = 1;
    if (check(argand_outline_text_measure(font, (ArgandByteView){text, strlen(text)}, &o, &width), "measure") == ARGAND_RESULT_OK &&
        check(argand_canvas_create(NULL, (ArgandCellSize){(uint32_t)width + 4, 40}, &canvas), "canvas") == ARGAND_RESULT_OK &&
        check(argand_canvas_clear(canvas, RGB(0x0b1528)), "clear") == ARGAND_RESULT_OK &&
        check(argand_outline_text_draw(font, canvas, (ArgandByteView){text, strlen(text)}, &o, NULL), "draw") == ARGAND_RESULT_OK &&
        check(argand_canvas_render(canvas, ARGAND_GLYPHS_BRAILLE, NULL, &frame), "render") == ARGAND_RESULT_OK) {
        const ArgandCellSize size = argand_frame_size(frame);
        ArgandCellArt *art;
        if (check(argand_cell_art_create(NULL, size, &art), "art") == ARGAND_RESULT_OK) {
            status = 0;
            for (int32_t y = 0; y < (int32_t)size.rows && !status; ++y)
                for (int32_t x = 0; x < (int32_t)size.columns && !status; ++x) {
                    ArgandCellView cell;
                    status = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK;
                    const uint32_t scalar = cell.glyph.count ? decode(cell.glyph) : ' ';
                    ArgandRgba fg = cell.style.foreground, bg = cell.style.background;
                    fg.alpha = bg.alpha = 255;
                    if (!status) status = argand_cell_art_set(art, (ArgandCellPoint){x, y}, (ArgandDrawnCell){.scalar = scalar, .foreground = fg, .background = bg}) != ARGAND_RESULT_OK;
                }
            if (status) argand_cell_art_destroy(art); else *out = art;
        }
    }
    argand_frame_destroy(frame);
    if (keep && !status) *keep = canvas; else argand_canvas_destroy(canvas);
    argand_outline_font_destroy(font);
    return status;
}

static int scene_art(ArgandCellArt *art, ArgandCellSize size, const char *dump)
{
    Screen s;
    ArgandNodeId place, node;
    const ArgandCellArtOptions options = {.art = argand_cell_art_view(art), .opacity = 1, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    int status = 1;
    if (!check(screen_open(&s, size, RGB(0x0b1528)), "screen") && !check(layer(&s, 2, 2, &place), "layer") &&
        !check(argand_cell_art_mount(s.tree, place, plain, &options, &node), "art"))
        status = screen_finish(&s, 0, dump);
    argand_cell_art_destroy(art);
    return status;
}

static ArgandCellSize art_screen(const ArgandCellArt *art)
{
    const ArgandCellSize a = argand_cell_art_view(art).size;
    return (ArgandCellSize){a.columns + 4, a.rows + 8};  /* clear of the example's status and prompt rows */
}

/* --- Palettes ---------------------------------------------------------- */

static int scene_palettes(const char *path, const char *dump)
{
    FILE *file = fopen(path, "rb");
    static char text[1 << 20];
    const size_t length = file ? fread(text, 1, sizeof text, file) : 0;
    if (file) fclose(file);
    ArgandPaletteSet *set;
    if (check(argand_palette_set_decode_json((ArgandByteView){text, length}, NULL, NULL, &set), "palettes")) return 1;
    const size_t count = argand_palette_set_count(set);
    Screen s;
    if (check(screen_open(&s, (ArgandCellSize){72, (uint32_t)count + 2}, RGB(0x0b1528)), "screen")) return 1;
    for (size_t i = 0; i < count; ++i) {
        ArgandNamedPalette p;
        argand_palette_set_entry(set, i, &p);
        ArgandNodeId place, node;
        const ArgandLabelOptions name = {.text = p.id, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                            .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = p.ink, .background = p.background}}};
        if (check(layer(&s, 1, (int32_t)i + 1, &place), "layer") || check(argand_label_mount(s.tree, place, plain, &name, &node), "name"))
            return 1;
        for (size_t c = 0; c < p.colors.count && c < 8; ++c) {
            ArgandNodeId swatch;
            const ArgandPanelOptions fill = {.fill = p.colors.colors[c]};
            const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK,
                         .fallback = {.columns = {.min = 5, .max = 5, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
            ArgandNodeId sized;
            if (check(layer(&s, 20 + 6 * (int32_t)c, (int32_t)i + 1, &place), "layer") ||
                check(argand_box_layout_mount(s.tree, place, plain, &box, &sized), "box") ||
                check(argand_panel_mount(s.tree, sized, plain, &fill, &swatch), "swatch")) return 1;
        }
    }
    const int status = screen_finish(&s, 0, dump);
    argand_palette_set_destroy(set);
    return status;
}

/* --- Catalog vocabulary commands ---------------------------------------- */

static int print_old(int argc, char **argv)
{
    if (argc >= 4 && !strcmp(argv[2], "cell-art")) {
        ArgandDrawnCell under[12], over[12];
        art_cells(under_rows, under);
        art_cells(over_rows, over);
        printf("[{\"op\": \"resize\", \"width\": 40, \"height\": 12}, "
               "{\"op\": \"environment\", \"style\": \"solid\", \"background\": %u, \"stars\": 0}, ", 0x0b1528u);
        print_art_command(1, under, (ArgandCellSize){6, 2}, 2, 2, 1, true, "overlay");
        print_art_command(2, over, (ArgandCellSize){6, 2}, 3, 3, atof(argv[3]), false, "overlay");
        printf("]\n");
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[2], "art-screen")) {
        const bool overlay = !strcmp(argv[3], "overlay");
        const ArtScreen at = art_screen_at((ArgandTimeUs)strtoull(argv[4], NULL, 10));
        ArgandCellArt *letters = NULL;
        if (tdf_art("ARGAND", &letters)) return 1;
        ArgandDrawnCell block[12];
        art_cells(under_rows, block);
        const ArgandCellArtView v = argand_cell_art_view(letters);
        const char *where = overlay ? "overlay" : "background";
        printf("[{\"op\": \"resize\", \"width\": 80, \"height\": 24}, "
               "{\"op\": \"environment\", \"style\": \"solid\", \"stars\": 0}, ");
        print_art_command(1, v.cells, v.size, 4 + at.shift, 10, at.alpha, true, where);
        print_art_command(2, block, (ArgandCellSize){6, 2}, 30 + at.shift, 20, at.alpha, false, where);
        printf(", {\"op\": \"widget\", \"id\": 1, \"kind\": \"text\", \"x\": 8, \"y\": 9, \"width\": 40, "
               "\"height\": 5, \"text\": \"Text over art\", \"alpha\": 0.3}]\n");
        argand_cell_art_destroy(letters);
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[2], "art-widget")) {
        ArgandDrawnCell under[12];
        art_cells(under_rows, under);
        const bool overlay = !strcmp(argv[3], "overlay");
        printf("[%s, ", widget_screen);
        if (!overlay) print_art_command(1, under, (ArgandCellSize){6, 2}, 9, 5, 1, true, overlay ? "overlay" : "background"), printf(", ");
        printf("{\"op\": \"widget\", \"id\": 1, \"kind\": \"text\", \"x\": 8, \"y\": 5, \"width\": 60, \"height\": 3, "
               "\"text\": \"Text\", \"alpha\": 0.3}");
        if (overlay) printf(", "), print_art_command(1, under, (ArgandCellSize){6, 2}, 9, 5, 1, true, overlay ? "overlay" : "background");
        printf("]\n");
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[2], "material")) {
        ArgandStockMaterial m;
        const char *palettes = option(argc, argv, "--palettes"), *widget = option(argc, argv, "--widget");
        const bool rule = widget ? !strcmp(widget, "rule") : is_pattern(argv[3]);
        if (load_material(argv[3], palettes, &m)) return 2;
        printf("[%s, ", widget_screen);
        print_material_command(&m);
        printf(", {\"op\": \"widget\", \"id\": 1, \"kind\": \"%s\", \"x\": 8, \"y\": 5, \"width\": 60, \"height\": 3, "
               "\"text\": \"Text\", \"value\": 0.35, \"min\": 0, \"max\": 1, \"data\": [0.15, 0.8, 0.35, 0.65], "
               "\"alpha\": 0.3}]\n", rule ? "rule" : "text");
        return 0;
    }
    if (argc >= 4 && (!strcmp(argv[2], "tdf") || !strcmp(argv[2], "ttf"))) {
        ArgandCellArt *art = NULL;
        if (!strcmp(argv[2], "tdf") ? tdf_art(argv[3], &art) : ttf_art(argv[3], NULL, &art)) return 1;
        const ArgandCellArtView v = argand_cell_art_view(art);
        const ArgandCellSize screen = art_screen(art);
        printf("[{\"op\": \"resize\", \"width\": %u, \"height\": %u}, "
               "{\"op\": \"environment\", \"style\": \"solid\", \"background\": %u, \"stars\": 0}, ",
               screen.columns, screen.rows, 0x0b1528u);
        print_art_command(1, v.cells, v.size, 2, 2, 1, true, "overlay");
        printf("]\n");
        argand_cell_art_destroy(art);
        return 0;
    }
    return 2;
}

static int write_file(const char *path, size_t (*build)(unsigned char *, size_t))
{
    const size_t n = build(font_bytes, sizeof font_bytes);
    FILE *f = fopen(path, "wb");
    const int ok = n && f && fwrite(font_bytes, 1, n, f) == n;
    if (f && fclose(f)) return 1;
    return ok ? 0 : 1;
}

static int coverage(const char *text)
{
    ArgandCanvas *canvas = NULL;
    ArgandCellArt *art = NULL;
    if (ttf_art(text, &canvas, &art)) return 1;
    argand_cell_art_destroy(art);
    const ArgandCellSize size = argand_canvas_size(canvas);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCanvasPixel p;
            argand_canvas_pixel(canvas, (ArgandCellPoint){x, y}, &p);
            if (p.covered && packed(p.color) == 0xe2d9c9) printf("%d %d\n", x, y);
        }
    argand_canvas_destroy(canvas);
    return 0;
}

static int oklch(void)
{
    double l, c, h;
    while (scanf("%lf %lf %lf", &l, &c, &h) == 3) {
        ArgandRgba o = {0};
        argand_color_to_rgba_with((ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {l, c, h, 0}, .alpha = 1},
                                  (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16, .math = &table}, &o);
        printf("%u\n", packed(o));
    }
    return 0;
}

static const char *option(int argc, char **argv, const char *name)
{
    for (int i = 1; i + 1 < argc; ++i) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}

int main(int argc, char **argv)
{
    font_path = option(argc, argv, "--font");
    const char *dump = option(argc, argv, "--dump"), *palettes = option(argc, argv, "--palettes");
    const char *mode = argc > 1 ? argv[1] : "all";
    if (!strcmp(mode, "art-screen") && argc >= 4)
        return scene_art_screen(!strcmp(argv[2], "overlay"), (ArgandTimeUs)strtoull(argv[3], NULL, 10), dump);
    if (!strcmp(mode, "art-widget") && argc >= 3) return scene_art_widget(!strcmp(argv[2], "overlay"), dump);
    if (!strcmp(mode, "cell-art") && argc >= 3) return scene_cell_art(atof(argv[2]), dump);
    if (!strcmp(mode, "material") && argc >= 4) {
        size_t index;
        if (argand_material_stock_find(argv[2], &index)) { fprintf(stderr, "asset_lab: unknown material %s\n", argv[2]); return 2; }
        const char *widget = option(argc, argv, "--widget");
        const bool rule = widget ? !strcmp(widget, "rule") : is_pattern(argv[2]);
        bool data = false;
        for (int i = 4; i < argc; ++i) data |= !strcmp(argv[i], "--data");
        return scene_material(argv[2], rule, data, (ArgandTimeUs)strtoull(argv[3], NULL, 10), palettes, dump);
    }
    if ((!strcmp(mode, "tdf") || !strcmp(mode, "ttf")) && argc >= 3) {
        ArgandCellArt *art = NULL;
        if (!strcmp(mode, "tdf") ? tdf_art(argv[2], &art) : ttf_art(argv[2], NULL, &art)) return 1;
        return scene_art(art, art_screen(art), dump);
    }
    if (!strcmp(mode, "palettes") && argc >= 3) return scene_palettes(argv[2], dump);
    if (!strcmp(mode, "materials")) {
        for (size_t i = 0; i < argand_material_stock_count(); ++i) {
            ArgandStockMaterialInfo info;
            if (argand_material_stock_info(i, &info) == ARGAND_RESULT_OK) puts(info.name);
        }
        return 0;
    }
    if (!strcmp(mode, "old")) return print_old(argc, argv);
    if (!strcmp(mode, "write-tdf") && argc >= 3) return write_file(argv[2], lab_tdf_font);
    if (!strcmp(mode, "write-ttf") && argc >= 3) return write_file(argv[2], lab_ttf_font);
    if (!strcmp(mode, "coverage") && argc >= 3) return coverage(argv[2]);
    if (!strcmp(mode, "oklch")) return oklch();
    if (!strcmp(mode, "all")) {
        ArgandCellArt *art = NULL;
        int status = tdf_art("ARGAND", &art) || scene_art(art, art_screen(art), NULL);
        art = NULL;
        status |= ttf_art("ARF", NULL, &art) || scene_art(art, art_screen(art), NULL);
        status |= scene_cell_art(.5, NULL);
        for (size_t i = 0; i < argand_material_stock_count(); ++i) {
            ArgandStockMaterialInfo info;
            status |= argand_material_stock_info(i, &info) != ARGAND_RESULT_OK ||
                      scene_material(info.name, info.pattern, false, 1200000, palettes, NULL);
        }
        if (palettes) status |= scene_palettes(palettes, NULL);
        return status;
    }
    fputs("usage: asset_lab [cell-art OPACITY | material NAME TIME_US | tdf TEXT | ttf TEXT | palettes FILE |\n"
          "                  materials | old SCENE ... | write-tdf PATH | write-ttf PATH | coverage TEXT | oklch]\n"
          "                 [--palettes FILE] [--dump PATH]\n", stderr);
    return 2;
}
