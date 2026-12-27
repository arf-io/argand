#include "kit.h"

/* The shell lays every child over the whole window, in mount order. */
static ArgandResult shell_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state;
    const ArgandCellSize size = {constraints.columns.bounded ? constraints.columns.max : 132,
                                 constraints.rows.bounded ? constraints.rows.max : 40};
    ArgandNodeId child = {0};
    for (;;) {
        if (argand_measure_child_after(context, child, &child) != ARGAND_RESULT_OK || !child.tree) break;
        ArgandCellSize ignored;
        const ArgandConstraints exact = {{size.columns, size.columns, true}, {size.rows, size.rows, true}};
        const ArgandResult result = argand_measure_child(context, child, exact, &ignored);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *preferred = size;
    return ARGAND_RESULT_OK;
}

static ArgandResult shell_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    ArgandNodeId child = {0};
    int32_t z = 0;
    for (;;) {
        if (argand_layout_child_after(context, child, &child) != ARGAND_RESULT_OK || !child.tree) break;
        const ArgandResult result = argand_layout_place(context, child, (ArgandCellRect){{0, 0}, assigned}, z++, NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult shell_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state; (void)paint; (void)assigned;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps shell_ops = {.measure = shell_measure, .layout = shell_layout, .paint = shell_paint};

ArgandResult argand_kit_shell_mount(ArgandTree *tree, ArgandNodeId *out)
{
    return argand_tree_mount(tree, (ArgandNodeId){0}, &shell_ops, NULL, (ArgandMountOptions){true, false, false}, out);
}

