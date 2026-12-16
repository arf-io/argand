/* Drive two level gauges headless: keys, a press, a programmatic write and
 * reduced motion, on a clock this program supplies. Prints each frame as
 * text and the intents it drains; with --dump DIR also writes cell dumps
 * for tools/render/cells2png.py.
 *
 *   level_demo [--dump DIR] */
#include "level.h"

#include <argand/layout.h>
#include <argand/text.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ArgandCellSize screen = {30, 12};
static const char *dump_dir;

/* A host loop: tick at every deadline that falls due on the way to now. */
static ArgandResult run_to(ArgandTree *tree, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    for (ArgandDeadline next = argand_tree_next_update(tree); next.scheduled && next.at < now; next = argand_tree_next_update(tree)) {
        const ArgandResult result = argand_tree_tick(tree, next.at, motion);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return argand_tree_tick(tree, now, motion);
}

static void drain(ArgandTree *tree, const char *when)
{
    ArgandEventIntentView view;
    int seen = 0;
    for (; argand_tree_peek_event_intent(tree, &view); argand_tree_pop_intent(tree), ++seen)
        if (view.intent.kind == LEVEL_INTENT && view.payload_kind == ARGAND_INTENT_FIELDS && view.field_count == 1 &&
            view.fields[0].id == LEVEL_FIELD_VALUE && view.fields[0].value.kind == ARGAND_VALUE_REAL)
            printf("%s: intent from node %u: value %.2f\n", when, (unsigned)view.intent.source.slot,
                   view.fields[0].value.as.real);
    if (!seen) printf("%s: no intent\n", when);
}

static uint32_t scalar_of(ArgandByteView glyph)
{
    uint32_t scalar = 0xfffd;
    size_t offset = 0;
    return argand_utf8_decode(glyph, &offset, &scalar) == ARGAND_RESULT_OK ? scalar : 0xfffd;
}

static int show(ArgandTree *tree, const char *name)
{
    if (argand_tree_publish(tree, screen) != ARGAND_RESULT_OK) return 0;
    const ArgandFrame *frame = argand_tree_frame(tree);
    FILE *dump = NULL;
    if (dump_dir) {
        char path[512];
        snprintf(path, sizeof path, "%s/%s.cells", dump_dir, name);
        if (!(dump = fopen(path, "w"))) return 0;
    }
    printf("-- %s\n", name);
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y) {
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) continue;
            const bool lead = cell.glyph.count && cell.lead.x == x;
            if (lead) fwrite(cell.glyph.data, 1, cell.glyph.count, stdout);
            else if (!cell.glyph.count) putchar(' ');
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            if (dump)
                fprintf(dump, "%d\t%d\t%u\t%u\t%u\n", x, y, lead ? scalar_of(cell.glyph) : 32,
                        ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                        ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
        }
        putchar('\n');
    }
    return !dump || fclose(dump) == 0;
}

static ArgandResult key(ArgandTree *tree, ArgandTimeUs at, uint32_t code)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = at, .data.key = {code, 0, ARGAND_KEY_PRESS}};
    ArgandDispatchResult routed;
    return argand_tree_dispatch(tree, &event, (ArgandByteView){NULL, 0}, NULL, &routed);
}

static ArgandResult press(ArgandTree *tree, ArgandTimeUs at, ArgandCellPoint where)
{
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = at,
                         .data.pointer = {1, where, ARGAND_BUTTON_PRIMARY, ARGAND_BUTTON_PRIMARY, true, 0}};
    ArgandDispatchResult routed;
    ArgandResult result = argand_tree_dispatch(tree, &event, (ArgandByteView){NULL, 0}, NULL, &routed);
    event.kind = ARGAND_EVENT_POINTER_UP;
    event.data.pointer.pressed = 0;
    return result != ARGAND_RESULT_OK ? result : argand_tree_dispatch(tree, &event, (ArgandByteView){NULL, 0}, NULL, &routed);
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--dump")) dump_dir = argv[2];
    else if (argc != 1) { fprintf(stderr, "usage: level_demo [--dump DIR]\n"); return 2; }
    ArgandTree *tree;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK) return 1;
    int ok = 0;
    const ArgandMountOptions plain = {true, false, false}, interactive = {true, true, true};
    const ArgandPanelOptions page = {.fill = {0x0c, 0x0d, 0x16, 255}, .padding = {3, 1, 3, 1}};
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_ROW, .gap = 6, .fallback = {.grow_rows = true}};
    const LevelOptions cpu = {.value = 0.35, .caption = {"CPU", 3}};
    const LevelOptions tank = {.value = 0.8, .ink = {0xaf, 0x88, 0xbb, 255}, .caption = {"\xe6\xb0\xb4\xe4\xbd\x8d", 6}};
    const LevelOptions wrong = {.value = 2.0};
    ArgandNodeId root, box, a, b, refused;
    ArgandNodeGeometry where;
    if (argand_panel_mount(tree, (ArgandNodeId){0}, plain, &page, &root) != ARGAND_RESULT_OK ||
        argand_box_layout_mount(tree, root, plain, &row, &box) != ARGAND_RESULT_OK ||
        level_mount(tree, box, interactive, &cpu, &a) != ARGAND_RESULT_OK ||
        level_mount(tree, box, interactive, &tank, &b) != ARGAND_RESULT_OK) goto done;
    printf("mount with value 2.0: %s\n", level_mount(tree, box, interactive, &wrong, &refused) ==
           ARGAND_RESULT_INVALID_ARGUMENT ? "refused" : "ACCEPTED");

    if (run_to(tree, 0, ARGAND_MOTION_FULL) || !show(tree, "t0000")) goto done;
    /* Two key presses at 200 ms raise the first gauge by 0.2. */
    if (argand_tree_set_focus(tree, a) || run_to(tree, 200000, ARGAND_MOTION_FULL) ||
        key(tree, 200000, ARGAND_KEY_UP) || key(tree, 200000, ARGAND_KEY_UP)) goto done;
    drain(tree, "keys");
    if (run_to(tree, 420000, ARGAND_MOTION_FULL) || !show(tree, "t0420")) goto done;
    /* A press on the top row of the second gauge fills it. */
    if (run_to(tree, 1000000, ARGAND_MOTION_FULL) || argand_tree_geometry(tree, b, &where)) goto done;
    if (press(tree, 1000000, where.bounds.origin)) goto done;
    drain(tree, "press");
    /* The application writes the first gauge's value: no intent. */
    const ArgandValue low = {.kind = ARGAND_VALUE_REAL, .as.real = 0.1}, high = {.kind = ARGAND_VALUE_REAL, .as.real = 1.5};
    if (argand_tree_property_set(tree, (ArgandPropertyRef){a, ARGAND_PROPERTY_VALUE}, low)) goto done;
    printf("write 1.5: %s\n", argand_tree_property_set(tree, (ArgandPropertyRef){a, ARGAND_PROPERTY_VALUE}, high) ==
           ARGAND_RESULT_OUT_OF_RANGE ? "refused" : "ACCEPTED");
    drain(tree, "write");
    if (run_to(tree, 2000000, ARGAND_MOTION_FULL) || !show(tree, "t2000")) goto done;
    /* Under reduced motion the gauges settle and stop asking for ticks. */
    if (run_to(tree, 2100000, ARGAND_MOTION_REDUCED)) goto done;
    printf("reduced motion: next update %s\n", argand_tree_next_update(tree).scheduled ? "SCHEDULED" : "none");
    ok = 1;
done:
    argand_tree_destroy(tree);  /* disposes every gauge */
    return ok ? 0 : 1;
}
