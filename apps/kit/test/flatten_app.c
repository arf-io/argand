/* An application that draws translucent colors three ways over the matte,
 * for kit_flatten. Never installed.
 *
 *   rows 0 and 1   a translucent fill (argand_kit_fill), with a translucent "A" at 0,0
 *   rows 2 and 3   argand_kit_thumb of a frame whose only cell color is a translucent panel
 *
 * Each must show what the presenter's linear-light source-over gives. */
#include "kit.h"
#include <argand/widgets.h>

static const ArgandRgba fill = {200, 100, 50, 128};
static const ArgandRgba matte = {20, 40, 200, 255};
static const ArgandRgba ghost = {255, 255, 255, 128};

typedef struct Test {
    ArgandTree *source;
} Test;

static ArgandResult stage_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context; (void)constraints;
    *preferred = (ArgandCellSize){12, 4};
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Test *test = state;
    const ArgandKitInk ink = argand_kit_ink(paint, assigned);
    argand_kit_fill(&ink, 0, 0, 12, 2, fill);
    argand_kit_text(&ink, 0, 0, "A", ghost);
    argand_kit_thumb(&ink, 0, 2, 12, 2, argand_tree_frame(test->source), matte, 0.0);
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps stage_ops = {.measure = stage_measure, .layout = stage_layout, .paint = stage_paint};

int main(int argc, char **argv)
{
    Test test = {0};
    ArgandTree *tree = NULL;
    ArgandNodeId node;
    if (argand_tree_create(NULL, &test.source) != ARGAND_RESULT_OK) return 1;
    const ArgandPanelOptions panel = {.fill = fill};
    if (argand_panel_mount(test.source, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &panel, &node) != ARGAND_RESULT_OK) return 1;
    if (argand_tree_tick(test.source, 0, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK) return 1;
    if (argand_tree_publish(test.source, (ArgandCellSize){8, 4}) != ARGAND_RESULT_OK) return 1;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK) return 1;
    if (argand_tree_mount(tree, (ArgandNodeId){0}, &stage_ops, &test, (ArgandMountOptions){.enabled = true}, &node) != ARGAND_RESULT_OK) return 1;
    const ArgandKitAppOptions options = {.name = "kit flatten", .tree = tree, .matte = matte, .size = {12, 4}};
    const int status = argand_kit_app_run(&options, &argc, argv);
    argand_tree_destroy(tree);
    argand_tree_destroy(test.source);
    return status;
}
