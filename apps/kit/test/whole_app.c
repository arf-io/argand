/* An application of two nodes side by side that both change every frame, for
 * kit_whole. Never installed.
 *
 * It names both in its invalidations, as it should. With --stale it names the
 * first only, which is the mistake kit_whole looks for in the real programs:
 * the second then keeps the letter of an earlier frame. */
#include "kit.h"

#include <string.h>

typedef struct Letter { ArgandNodeId node; char shown[2]; } Letter;
typedef struct App { ArgandTree *tree; Letter letters[2]; bool stale; } App;

static ArgandResult fit(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.max, constraints.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult letter_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult letter_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Letter *letter = state;
    const ArgandKitInk ink = argand_kit_ink(paint, assigned);
    argand_kit_text(&ink, 0, 0, letter->shown, (ArgandRgba){255, 255, 255, 255});
    return ARGAND_RESULT_OK;
}

static ArgandResult pair_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    const App *app = state;
    for (int i = 0; i < 2; ++i) {
        ArgandCellSize ignored;
        const ArgandResult result = argand_measure_child(context, app->letters[i].node, constraints, &ignored);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return fit(state, context, constraints, preferred);
}

static ArgandResult pair_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const App *app = state;
    (void)assigned;
    for (int i = 0; i < 2; ++i) {
        const ArgandResult result = argand_layout_place(context, app->letters[i].node, (ArgandCellRect){{2 * i, 0}, {1, 1}}, 0, NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult pair_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state; (void)paint; (void)assigned;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps letter_ops = {.measure = fit, .layout = letter_layout, .paint = letter_paint};
static const ArgandComponentOps pair_ops = {.measure = pair_measure, .layout = pair_layout, .paint = pair_paint};

static void frame(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    App *app = user;
    (void)now; (void)size;
    for (int i = 0; i < 2; ++i) {
        char *shown = app->letters[i].shown;
        shown[0] = (char)(shown[0] == 'z' ? 'a' : shown[0] + 1);
        if (!i || !app->stale) (void)argand_tree_invalidate(app->tree, app->letters[i].node, ARGAND_INVALIDATE_PAINT);
    }
}

int main(int argc, char **argv)
{
    App app = {.letters = {{.shown = "a"}, {.shown = "n"}}, .stale = argc > 1 && !strcmp(argv[1], "--stale")};
    if (app.stale) { argv[1] = argv[0]; ++argv; --argc; }
    ArgandNodeId pair;
    if (argand_tree_create(NULL, &app.tree) != ARGAND_RESULT_OK) return 1;
    if (argand_tree_mount(app.tree, (ArgandNodeId){0}, &pair_ops, &app, (ArgandMountOptions){.enabled = true}, &pair) != ARGAND_RESULT_OK) return 1;
    for (int i = 0; i < 2; ++i)
        if (argand_tree_mount(app.tree, pair, &letter_ops, &app.letters[i], (ArgandMountOptions){.enabled = true}, &app.letters[i].node) != ARGAND_RESULT_OK) return 1;
    const ArgandKitAppOptions options = {.name = "kit whole", .tree = app.tree, .matte = {0, 0, 0, 255}, .size = {8, 4}, .frame = frame, .user = &app};
    const int status = argand_kit_app_run(&options, &argc, argv);
    argand_tree_destroy(app.tree);
    return status;
}
