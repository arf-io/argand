/* Run on the measurement host. Scene time is fixed; clock() measures the
 * process CPU cost of the same sequence of input changes on each run. */
#include "../../src/component_internal.h"
#include "counting_allocator.h"
#include <argand/cell_fit.h>
#include <argand/controls.h>
#include <argand/scene.h>
#include <argand/widgets.h>
#ifdef ARGAND_BENCH_SPATIAL
#include <argand/scene_spatial.h>
#endif
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char dashboard[] =
    "[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\",\"item\":{\"growColumns\":true}},"
    "{\"op\":\"progress\",\"id\":\"gauge\",\"parent\":\"root\",\"maximum\":100,\"hitTestable\":true,"
    "\"filled\":{\"foreground\":\"#55aacc\"},\"remaining\":{\"foreground\":\"#334455\"}},"
    "{\"op\":\"label\",\"id\":\"title\",\"parent\":\"root\",\"text\":\"Transfer\",\"foreground\":\"#eeeeee\"}]";

#ifdef ARGAND_BENCH_SPATIAL
static const char sky[] =
    "[{\"op\":\"box\",\"id\":\"layers\",\"kind\":\"stack\",\"item\":{\"growColumns\":true,\"growRows\":true}},"
    "{\"op\":\"backdrop\",\"id\":\"sky\",\"parent\":\"layers\",\"frameUs\":16000,"
    "\"layers\":[{\"kind\":\"field\",\"field\":{\"sky\":\"haze\"}}],\"view\":{\"background\":\"#101820\"}},"
    "{\"op\":\"label\",\"id\":\"title\",\"parent\":\"layers\",\"text\":\"Forecast\",\"foreground\":\"#eeeeee\"}]";
#endif

/* The cells the last publish painted: the clip of each node it painted. */
static uint64_t cells_painted(const ArgandTree *tree, ArgandCellSize size)
{
    const ArgandTreeDamage *damage = argand_tree_damage_record(tree);
    uint64_t cells = 0;
    if (damage->reason == ARGAND_DAMAGE_PARTIAL) {
        for (size_t i = 0; i < damage->count; ++i)
            cells += (uint64_t)damage->rects[i].size.columns * damage->rects[i].size.rows;
        return cells;
    }
    for (size_t i = 0; i < tree->committed.count; ++i) {
        const ArgandCellRect clip = argand_render_clip(&tree->committed.placements[tree->committed.order[i].slot], size);
        cells += (uint64_t)clip.size.columns * clip.size.rows;
    }
    return cells;
}

static void print(const char *name, unsigned frames, const ArgandRenderCounters *before, const ArgandRenderCounters *after,
                  size_t allocations, uint64_t cells, clock_t ticks)
{
    printf("{\"screen\":\"%s\",\"frames\":%u,\"columns\":200,\"rows\":60,"
           "\"publishes\":%" PRIu64 ",\"nodes_painted\":%" PRIu64 ",\"allocations\":%zu,"
           "\"full_frame_copies\":%" PRIu64 ",\"cells_copied\":%" PRIu64 ",\"partial\":%" PRIu64
           ",\"cells_painted\":%" PRIu64 ",\"leaves_measured\":%" PRIu64 ",\"cpu_seconds\":%.9f}\n",
           name, frames, after->publishes - before->publishes, after->nodes_painted - before->nodes_painted, allocations,
           after->full_frame_copies - before->full_frame_copies, after->cells_copied - before->cells_copied,
           after->partial - before->partial, cells, after->leaves_measured - before->leaves_measured, (double)ticks / CLOCKS_PER_SEC);
}

/* A screen of stock components in one panel. One of them changes at each frame: the progress bar, the scroll bar, the
 * button a pointer presses and lets go, the selected row of the list, or the title's text. `large` is a table of a
 * thousand labels under a bar that moves. */
enum { PANEL, COLUMN, TITLE, BAR, SCROLL, BUTTONS, SAVE, LOAD, LIST, NOTE, PARTS = NOTE + 8 };
static const char *const changing[] = {"bar", "scroll", "button", "choice", "label", "large"};

static ArgandResult mount_controls(ArgandTree *tree, ArgandNodeId part[PARTS])
{
    const ArgandMountOptions still = {.enabled = true}, live = {.enabled = true, .focusable = true, .hit_testable = true};
    const ArgandRgba ink = {220, 225, 230, 255}, fill = {20, 28, 36, 255};
    const ArgandPanelOptions panel = {.fill = fill, .framed = true, .border = {.foreground = {90, 110, 130, 255}}};
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.grow_columns = true}};
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_ROW, .gap = 2};
    const ArgandProgressOptions bar = {.maximum = 1000, .filled = {.foreground = {80, 170, 200, 255}},
                                       .remaining = {.foreground = {50, 65, 80, 255}}};
    const ArgandScrollBarOptions scroll = {.content = 500, .viewport = 50, .thumb = bar.filled, .track = bar.remaining};
    ArgandLabelOptions label = {.text = {"Transfer", 8}, .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4,
                                                             .color = {.foreground = ink}}};
    const ArgandChoiceEntry entries[] = {{.label = {"First", 5}}, {.label = {"Second", 6}}, {.label = {"Third", 5}},
                                         {.label = {"Fourth", 6}}, {.label = {"Fifth", 5}}, {.label = {"Sixth", 5}}};
    const ArgandControlStyle style = argand_control_style_default();
    const ArgandChoiceOptions list = {.kind = ARGAND_CHOICE_LIST, .entries = entries, .count = 6, .style = &style};
    ArgandResult result = argand_panel_mount(tree, (ArgandNodeId){0}, still, &panel, &part[PANEL]);
    if (!result) result = argand_box_layout_mount(tree, part[PANEL], still, &column, &part[COLUMN]);
    if (!result) result = argand_label_mount(tree, part[COLUMN], still, &label, &part[TITLE]);
    if (!result) result = argand_progress_mount(tree, part[COLUMN], still, bar, &part[BAR]);
    if (!result) result = argand_scrollbar_mount(tree, part[COLUMN], live, scroll, &part[SCROLL]);
    if (!result) result = argand_box_layout_mount(tree, part[COLUMN], still, &row, &part[BUTTONS]);
    if (!result) result = argand_button_mount(tree, part[BUTTONS], live, (ArgandByteView){"Save", 4}, &style, &part[SAVE]);
    if (!result) result = argand_button_mount(tree, part[BUTTONS], live, (ArgandByteView){"Load", 4}, &style, &part[LOAD]);
    if (!result) result = argand_choice_mount(tree, part[COLUMN], live, &list, &part[LIST]);
    label.text = (ArgandByteView){"A line of text that stays as it is", 34};
    for (size_t i = NOTE; !result && i < PARTS; ++i) result = argand_label_mount(tree, part[COLUMN], still, &label, &part[i]);
    return result;
}

static ArgandResult mount_large(ArgandTree *tree, ArgandNodeId part[PARTS])
{
    const ArgandMountOptions still = {.enabled = true};
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.grow_columns = true}};
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_ROW, .gap = 2};
    const ArgandProgressOptions bar = {.maximum = 1000, .filled = {.foreground = {80, 170, 200, 255}},
                                       .remaining = {.foreground = {50, 65, 80, 255}}};
    ArgandLabelOptions label = {.style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4,
                                          .color = {.foreground = {220, 225, 230, 255}}}};
    ArgandResult result = argand_box_layout_mount(tree, (ArgandNodeId){0}, still, &column, &part[COLUMN]);
    if (!result) result = argand_progress_mount(tree, part[COLUMN], still, bar, &part[BAR]);
    for (unsigned y = 0; !result && y < 50; ++y) {
        ArgandNodeId line, cell;
        result = argand_box_layout_mount(tree, part[COLUMN], still, &row, &line);
        for (unsigned x = 0; !result && x < 20; ++x) {
            char text[16];
            label.text = (ArgandByteView){text, (size_t)snprintf(text, sizeof text, "%02u:%02u.%03u", y, x, (y * 37 + x * 11) % 1000)};
            result = argand_label_mount(tree, line, still, &label, &cell);
        }
    }
    return result;
}

static ArgandResult change_control(ArgandTree *tree, const ArgandNodeId part[PARTS], const char *name, unsigned frame)
{
    if (!strcmp(name, "bar") || !strcmp(name, "large")) {
        ArgandProgressOptions bar;
        const ArgandResult result = argand_progress_get(tree, part[BAR], &bar);
        bar.value = frame * 7 % (bar.maximum + 1);
        return result ? result : argand_progress_set(tree, part[BAR], bar);
    }
    if (!strcmp(name, "scroll")) {
        ArgandScrollBarOptions scroll;
        const ArgandResult result = argand_scrollbar_get(tree, part[SCROLL], &scroll);
        scroll.offset = frame * 7 % (scroll.content - scroll.viewport + 1);
        return result ? result : argand_scrollbar_set(tree, part[SCROLL], scroll);
    }
    if (!strcmp(name, "label")) {
        const ArgandLabelOptions label = {.text = frame % 2 ? (ArgandByteView){"Transfer", 8} : (ArgandByteView){"Transfer of one file", 20},
                                          .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4,
                                                    .color = {.foreground = {220, 225, 230, 255}}}};
        return argand_label_set(tree, part[TITLE], &label);
    }
    if (!strcmp(name, "choice")) return argand_choice_set(tree, part[LIST], frame % 6);
    ArgandNodeGeometry at;
    ArgandResult result = argand_tree_geometry(tree, part[SAVE], &at);
    const ArgandEvent event = {.kind = frame % 2 ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP, .at = frame,
                               .data.pointer = {.position = at.bounds.origin, .has_position = true, .button = ARGAND_BUTTON_PRIMARY,
                                                .pressed = frame % 2 ? ARGAND_BUTTON_PRIMARY : 0}};
    ArgandDispatchResult dispatched;
    if (!result) result = argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &dispatched);
    argand_tree_pop_intent(tree);
    return result;
}

static ArgandResult sample_controls(const char *name, unsigned frames)
{
    CountingHeap heap = {0};
    const ArgandAllocator allocator = counting_allocator(&heap);
    const ArgandCellSize size = {200, 60};
    ArgandNodeId part[PARTS];
    ArgandTree *tree = NULL;
    ArgandRenderCounters before = {0};
    size_t allocations = 0;
    uint64_t cells = 0;
    clock_t start = 0;
    ArgandResult result = argand_tree_create(&allocator, &tree);
    if (!result) result = (strcmp(name, "large") ? mount_controls : mount_large)(tree, part);
    /* The warm frames of the other screens, and a press and a release, so that every buffer has its size. */
    for (unsigned i = 0; !result && i < frames + 4; ++i) {
        if (i == 4) {
            before = tree->render;
            allocations = heap.calls;
            cells = 0;
            start = clock();
        }
        if (i) result = change_control(tree, part, name, i);
        if (!result) result = argand_tree_publish(tree, size);
        if (!result) cells += cells_painted(tree, size);
    }
    if (!result) print(name, frames, &before, &tree->render, heap.calls - allocations, cells, clock() - start);
    else fprintf(stderr, "%s: result %d\n", name, (int)result);
    argand_tree_destroy(tree);
    return heap.live ? ARGAND_RESULT_CALLBACK_FAILED : result;
}

static bool controls_screen(const char *name)
{
    for (size_t i = 0; i < sizeof changing / sizeof *changing; ++i) if (!strcmp(name, changing[i])) return true;
    return false;
}

static ArgandResult sample(const char *name, unsigned frames)
{
    const bool changing_gauge = strcmp(name, "dashboard") == 0;
    const char *document = dashboard;
    CountingHeap heap = {0};
    ArgandAllocator allocator = counting_allocator(&heap);
    ArgandScene *scene = NULL;
    ArgandResult result = argand_scene_create(&allocator, NULL, &scene);
    if (!result) result = argand_scene_register_stock(scene);
#ifdef ARGAND_BENCH_SPATIAL
    if (!result && !strcmp(name, "sky")) {
        document = sky;
        result = argand_scene_register_spatial(scene);
    }
#endif
    if (!result) result = argand_scene_command(scene, (ArgandByteView){document, strlen(document)});
    ArgandTree *tree = scene ? argand_scene_tree(scene) : NULL;
    ArgandNodeId gauge = {0};
    ArgandProgressOptions bar = {0};
    const ArgandFrame *frame;
    const ArgandCellSize size = {200, 60};
    ArgandRenderCounters before = {0};
    clock_t start = 0;
    size_t allocations = 0;
    uint64_t cells = 0;
    /* Two warm frames populate both retained snapshots on changing screens. */
    for (unsigned i = 0; !result && i < frames + 2; ++i) {
        if (i == 2) {
            before = tree->render;
            allocations = heap.calls;
            cells = 0;
            start = clock();
            if (start == (clock_t)-1) { result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY; break; }
        }
        if (i && changing_gauge) {
            bar.value = i % (bar.maximum + 1);
            result = argand_progress_set(tree, gauge, bar);
        }
        if (!result) result = argand_scene_advance(scene, (ArgandTimeUs)i * 16000, ARGAND_MOTION_FULL);
        const uint64_t published = tree ? tree->render.publishes : 0;
        if (!result) result = argand_scene_render(scene, size, &frame);
        if (!result && tree->render.publishes != published) cells += cells_painted(tree, size);
        if (!result && !i && changing_gauge) {
            result = argand_tree_hit(tree, (ArgandCellPoint){0, 0}, &gauge);
            if (!result) result = argand_progress_get(tree, gauge, &bar);
        }
    }
    if (!result) {
        const clock_t end = clock();
        if (end == (clock_t)-1 || end < start) result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        else print(name, frames, &before, &tree->render, heap.calls - allocations, cells, end - start);
    }
    if (result && scene) fprintf(stderr, "%s: %s (result %d)\n", name, argand_scene_error(scene), (int)result);
    argand_scene_destroy(scene);
    return heap.live ? ARGAND_RESULT_CALLBACK_FAILED : result;
}

/* A plane of 200 by 60 cells that changes everywhere at each frame, fitted cell by cell from samples made before the clock
 * starts: rings over a sweep of colors, so that next to no cell is of one color. "fit" is in true color, "fit-palette"
 * for a terminal of xterm's 256 colors, each with the sets that zero is there: the finest, and
 * quadrants, shades and braille. */
enum { FIT_COLUMNS = 200, FIT_ROWS = 60, FIT_CELLS = FIT_COLUMNS * FIT_ROWS, FIT_POINTS = 32, FIT_PLANES = 4 };

static bool fit_screen(const char *name) { return !strcmp(name, "fit") || !strcmp(name, "fit-palette"); }

static ArgandRgba fit_sample(unsigned plane, unsigned x, unsigned y)
{
    const int dx = (int)x - FIT_COLUMNS * 2, dy = (int)y - FIT_ROWS * 4;
    const unsigned ring = ((unsigned)(dx * dx + dy * dy) / 64 + plane * 32) % 128, up = ring < 64 ? ring * 4 : (127 - ring) * 4;
    return (ArgandRgba){(uint8_t)(x * 255 / (FIT_COLUMNS * 4)), (uint8_t)up, (uint8_t)(255 - y * 255 / (FIT_ROWS * 8)), 255};
}

static ArgandResult sample_fit(const char *name, unsigned frames)
{
    ArgandRgba *points = malloc(sizeof *points * FIT_PLANES * FIT_CELLS * FIT_POINTS);
    if (!points) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (unsigned i = 0; i < FIT_PLANES * FIT_CELLS * FIT_POINTS; ++i) {
        const unsigned cell = i / FIT_POINTS % FIT_CELLS, point = i % FIT_POINTS;
        points[i] = fit_sample(i / FIT_POINTS / FIT_CELLS, cell % FIT_COLUMNS * 4 + point % 4, cell / FIT_COLUMNS * 8 + point / 4);
    }
    ArgandCellFitOptions options = {.terminal.depth = strcmp(name, "fit") ? ARGAND_DEPTH_PALETTE : ARGAND_DEPTH_TRUECOLOR};
    ArgandResult result = ARGAND_RESULT_OK;
    uint64_t shapes = 0;
    const clock_t start = clock();
    for (unsigned frame = 0; !result && frame < frames; ++frame)
        for (unsigned cell = 0; !result && cell < FIT_CELLS; ++cell) {
            ArgandSampledCell out;
            options.cell = (ArgandCellPoint){(int32_t)(cell % FIT_COLUMNS), (int32_t)(cell / FIT_COLUMNS)};
            result = argand_cell_fit_for(points + ((size_t)(frame % FIT_PLANES) * FIT_CELLS + cell) * FIT_POINTS, (ArgandCellSize){4, 8}, &options, &out);
            shapes += !result && !(out.glyph_size == 1 && out.glyph[0] == ' ');
        }
    const clock_t end = clock();
    free(points);
    if (!result && (start == (clock_t)-1 || end == (clock_t)-1 || end < start)) result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!result)
        printf("{\"screen\":\"%s\",\"frames\":%u,\"columns\":%d,\"rows\":%d,\"cells_fitted\":%" PRIu64 ",\"cells_with_a_shape\":%" PRIu64
               ",\"cpu_seconds\":%.9f}\n",
               name, frames, FIT_COLUMNS, FIT_ROWS, (uint64_t)frames * FIT_CELLS, shapes, (double)(end - start) / CLOCKS_PER_SEC);
    else fprintf(stderr, "%s: result %d\n", name, (int)result);
    return result;
}

int main(int argc, char **argv)
{
    unsigned frames = 1000;
    if (argc != 2 && argc != 3) goto usage;
    if (strcmp(argv[1], "quiet") && strcmp(argv[1], "dashboard") && !controls_screen(argv[1]) && !fit_screen(argv[1])
#ifdef ARGAND_BENCH_SPATIAL
        && strcmp(argv[1], "sky")
#endif
    ) goto usage;
    if (argc == 3) {
        char *end;
        if (!argv[2][0] || strspn(argv[2], "0123456789") != strlen(argv[2])) goto usage;
        unsigned long n = strtoul(argv[2], &end, 10);
        if (*end || !n || n > 1000000) goto usage;
        frames = (unsigned)n;
    }
    return (fit_screen(argv[1]) ? sample_fit : controls_screen(argv[1]) ? sample_controls : sample)(argv[1], frames) != ARGAND_RESULT_OK;
usage:
    fputs("usage: argand-bench quiet|dashboard|bar|scroll|button|choice|label|large|fit|fit-palette"
#ifdef ARGAND_BENCH_SPATIAL
          "|sky"
#endif
          " [frames: 1..1000000]\n", stderr);
    return 2;
}
