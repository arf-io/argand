#include "finger_wheel.h"
#include "surface_internal.h"

#include <math.h>

/* So much farther apart, or closer, is a notch of the wheel. */
#define NOTCH 1.25

static const ArgandFingersOptions moves_only = {.no_turn = true, .no_long_press = true, .no_swipe = true};

ARGAND_DECLARE_ALIGNMENT(ArgandFingerGroup);

static void release_group(ArgandTree *tree, ArgandFingerGroup *group)
{
    argand_release(&tree->allocator, group, sizeof *group, ARGAND_ALIGNMENT(ArgandFingerGroup));
}

ArgandResult argand_finger_groups_reserve(ArgandTree *tree)
{
    if (tree->spare_group) return ARGAND_RESULT_OK;
    tree->spare_group = argand_allocate(&tree->allocator, sizeof *tree->spare_group, ARGAND_ALIGNMENT(ArgandFingerGroup));
    return tree->spare_group ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

bool argand_finger_group_has(const ArgandFingerGroup *group, ArgandPointerId id)
{
    for (uint32_t i = 0; i < group->fingers.count; ++i) if (group->fingers.finger[i].id == id) return true;
    return false;
}

ArgandFingerGroup *argand_finger_group_on(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandFingerGroup *group = tree->finger_groups;
    while (group && !argand_node_same(group->node, node)) group = group->next;
    return group;
}

ArgandFingerGroup *argand_finger_group_of(const ArgandTree *tree, ArgandPointerId id)
{
    ArgandFingerGroup *group = tree->finger_groups;
    while (group && !argand_finger_group_has(group, id)) group = group->next;
    return group;
}

/* Another number of fingers begins anew: what the others had not done to the end is forgotten. */
static void begin_anew(ArgandFingerGroup *group)
{
    group->x = group->y = 0;
    group->pinch = 1;
}

/* The event was checked as it came in, so it cannot be refused here. */
static ArgandFingersReport tell(ArgandFingerGroup *group, const ArgandFingersOptions *options, const ArgandEvent *event)
{
    ArgandFingersReport report = {.pinch = 1};
    (void)argand_fingers_event(&group->fingers, options, event, &report);
    return report;
}

void argand_finger_group_join(ArgandTree *tree, ArgandNodeId node, const ArgandEvent *down)
{
    ArgandFingerGroup *group = argand_finger_group_on(tree, node);
    if (!group) {
        group = tree->spare_group;
        if (!group) return;
        tree->spare_group = NULL;
        *group = (ArgandFingerGroup){.next = tree->finger_groups, .node = node, .at = down->data.pointer.position};
        tree->finger_groups = group;
    }
    (void)tell(group, &moves_only, down);
    begin_anew(group);
}

void argand_finger_group_drop(ArgandTree *tree, ArgandFingerGroup *group)
{
    ArgandFingerGroup **link = &tree->finger_groups;
    while (*link != group) link = &(*link)->next;
    *link = group->next;
    if (tree->spare_group) release_group(tree, group);
    else tree->spare_group = group;
}

void argand_finger_group_leave(ArgandTree *tree, ArgandPointerId id)
{
    ArgandFingerGroup *group = argand_finger_group_of(tree, id);
    if (!group) return;
    const ArgandEvent gone = {.kind = ARGAND_EVENT_POINTER_CANCEL, .data.pointer_cancel = {.id = id}};
    (void)tell(group, &moves_only, &gone);
    begin_anew(group);
    if (!group->fingers.count) argand_finger_group_drop(tree, group);
}

void argand_finger_groups_release(ArgandTree *tree)
{
    while (tree->finger_groups) {
        ArgandFingerGroup *group = tree->finger_groups;
        tree->finger_groups = group->next;
        release_group(tree, group);
    }
    if (tree->spare_group) release_group(tree, tree->spare_group);
    tree->spare_group = NULL;
}

/* The whole cells of a way, the rest of which stays for the next event. */
static int32_t whole(double *way)
{
    const double cells = *way > INT32_MAX ? INT32_MAX : *way < -INT32_MAX ? -INT32_MAX : trunc(*way);
    *way -= cells;
    return (int32_t)cells;
}

ArgandFingerWay argand_finger_group_move(ArgandTree *tree, ArgandFingerGroup *group, const ArgandEvent *move, bool alone)
{
    ArgandFingersOptions options = moves_only;
    const ArgandCellSize pixels = tree->cell_pixels;
    if (pixels.columns && pixels.rows) options.cell_aspect = (double)pixels.rows / pixels.columns;
    const ArgandFingers before = group->fingers;
    const ArgandFingersReport report = tell(group, &options, move);
    const bool together = report.count > 1;
    const ArgandFingerWheel wheel = tree->finger_wheel;
    if (wheel.scroll != ARGAND_FINGER_SCROLL_OFF && (together || (wheel.scroll == ARGAND_FINGER_SCROLL_ONE && alone))) {
        /* What is shown goes with the fingers, so what comes into view lies the other way. */
        group->x -= together ? report.pan_x : group->fingers.finger[0].x - before.finger[0].x;
        group->y -= together ? report.pan_y : group->fingers.finger[0].y - before.finger[0].y;
    }
    if (wheel.pinch && together) group->pinch *= report.pinch;
    const ArgandPlacement *place = argand_tree_placement(tree, group->node);
    if (report.x > INT32_MIN && report.x < INT32_MAX && report.y > INT32_MIN && report.y < INT32_MAX) {
        const ArgandCellPoint middle = {(int32_t)floor(report.x), (int32_t)floor(report.y)};
        if (place && argand_surface_contains_frame(&place->surface, middle)) group->at = middle;
    }
    ArgandFingerWay way = {0};
    /* A finger that rests is never quite still, and a column is half as wide as a row is high. */
    if (group->going || fabs(group->y) >= 1 || fabs(group->x) >= 2) {
        way.columns = whole(&group->x);
        way.rows = whole(&group->y);
    }
    for (; group->pinch >= NOTCH; group->pinch /= NOTCH) --way.notches;
    for (; group->pinch <= 1 / NOTCH; group->pinch *= NOTCH) ++way.notches;
    return way;
}
