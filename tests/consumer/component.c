#include "indicator.h"
#include <argand/layout.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "Component consumer line %d: %s\n", __LINE__, #condition); \
    goto done; \
} } while (0)

static ArgandResult center_measure(const void *state, ArgandMeasureContext *context,
                                   ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)state;
    ArgandNodeId child;
    ArgandResult result = argand_measure_child_at(context, 0, &child);
    if (result != ARGAND_RESULT_OK) return result;
    return argand_measure_child(context, child, constraints, out);
}

static ArgandResult center_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    ArgandNodeId child;
    ArgandResult result = argand_layout_child_at(context, 0, &child);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandCellSize size;
    result = argand_layout_child_size(context, child, &size);
    if (result != ARGAND_RESULT_OK) return result;
    if (size.columns > assigned.columns) size.columns = assigned.columns;
    if (size.rows > assigned.rows) size.rows = assigned.rows;
    const ArgandCellRect bounds = {
        {(int32_t)((assigned.columns - size.columns) / 2),
         (int32_t)((assigned.rows - size.rows) / 2)}, size
    };
    return argand_layout_place(context, child, bounds, 0, NULL);
}

static ArgandResult center_paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

int main(int argc, char **argv)
{
    ArgandTree *tree;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK) return EXIT_FAILURE;
    int result = EXIT_FAILURE;
    IndicatorStats indicator = {0};
    ArgandNodeId root, node;
    const ArgandComponentOps center = {center_measure,center_layout,NULL,center_paint,NULL,NULL};
    const ArgandMountOptions options = {true,false,true};
    const ArgandCellSize window = {3,1};
    ArgandCellView cell;
    const ArgandCellPoint first = {1,0}, second = {2,0};
    ArgandNodeGeometry geometry;
    if (argc > 1 && !strcmp(argv[1], "stack")) {
        const ArgandBoxLayout stack = {.kind=ARGAND_BOX_LAYOUT_STACK,.horizontal=ARGAND_ALIGN_CENTER,
            .vertical=ARGAND_ALIGN_CENTER};
        REQUIRE(argand_box_layout_mount(tree, (ArgandNodeId){0}, options, &stack, &root) == ARGAND_RESULT_OK);
    } else {
        REQUIRE(argand_tree_mount(tree, (ArgandNodeId){0}, &center, NULL, options, &root) == ARGAND_RESULT_OK);
    }
    REQUIRE(indicator_mount(tree, root, &indicator, &node) == ARGAND_RESULT_OK);
    REQUIRE(argand_tree_tick(tree, 100, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandDeadline deadline = argand_tree_next_update(tree);
    REQUIRE(deadline.scheduled && deadline.at == 110);
    REQUIRE(argand_tree_publish(tree, window) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = argand_tree_frame(tree);
    REQUIRE(argand_frame_cell(frame, first, &cell) == ARGAND_RESULT_OK);
    REQUIRE(cell.owner == argand_node_owner(node) && cell.glyph.count == 1 && cell.glyph.data[0] == '-');

    REQUIRE(argand_tree_tick(tree, 110, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    REQUIRE(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
    const ArgandCellSize resized = {5,1};
    indicator.defer_paint = true;
    REQUIRE(argand_tree_publish(tree, resized) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    REQUIRE(argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
    REQUIRE(argand_tree_geometry(tree, node, &geometry) == ARGAND_RESULT_OK);
    REQUIRE(geometry.placed && geometry.bounds.origin.x == first.x && cell.glyph.data[0] == '-');

    indicator.defer_paint = false;
    REQUIRE(argand_tree_publish(tree, resized) == ARGAND_RESULT_OK);
    REQUIRE(argand_tree_geometry(tree, node, &geometry) == ARGAND_RESULT_OK);
    REQUIRE(geometry.placed && geometry.bounds.origin.x == second.x);
    REQUIRE(argand_frame_cell(argand_tree_frame(tree), second, &cell) == ARGAND_RESULT_OK);
    REQUIRE(cell.owner == argand_node_owner(node) && cell.glyph.count == 1 && cell.glyph.data[0] == '+');
    result = EXIT_SUCCESS;

done:
    argand_tree_destroy(tree);
    return indicator.disposed == 1 ? result : EXIT_FAILURE;
}
