#ifndef ARGAND_FINGER_WHEEL_H
#define ARGAND_FINGER_WHEEL_H

#include "component_internal.h"

#include <argand/fingers.h>

struct ArgandFingerGroup {
    ArgandFingerGroup *next;
    ArgandNodeId node;
    ArgandFingers fingers;
    double x, y, pinch;     /* What they did and no wheel has said yet. */
    ArgandCellPoint at;     /* The last middle between them that was on the node. */
    bool going;             /* They scroll, and press nothing any more. */
};

/* See that a finger can join. */
ArgandResult argand_finger_groups_reserve(ArgandTree *tree);
ArgandFingerGroup *argand_finger_group_on(const ArgandTree *tree, ArgandNodeId node);
ArgandFingerGroup *argand_finger_group_of(const ArgandTree *tree, ArgandPointerId id);
bool argand_finger_group_has(const ArgandFingerGroup *group, ArgandPointerId id);
/* A finger that went down on a node. It takes the spare group if it is the first there. */
void argand_finger_group_join(ArgandTree *tree, ArgandNodeId node, const ArgandEvent *down);
/* Out of its group, and the group with it when it was the last. */
void argand_finger_group_leave(ArgandTree *tree, ArgandPointerId id);
void argand_finger_group_drop(ArgandTree *tree, ArgandFingerGroup *group);
void argand_finger_groups_release(ArgandTree *tree);

/* What a finger's movement is as a wheel: at most one way to scroll, and notches of a pinch, negative for apart. */
typedef struct ArgandFingerWay {
    int32_t columns, rows, notches;
} ArgandFingerWay;
/* alone: one finger is enough. */
ArgandFingerWay argand_finger_group_move(ArgandTree *tree, ArgandFingerGroup *group, const ArgandEvent *move, bool alone);

#endif
