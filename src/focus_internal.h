#ifndef ARGAND_INTERNAL_FOCUS_H
#define ARGAND_INTERNAL_FOCUS_H

#include "component_internal.h"

/* Tab, Enter and Space over the stops of a tree (argand/focus.h). component_input.c decides when a key comes here, and has
 * what moves the focus and gives events to a node; component_focus.c decides where it goes. */

/* Of component_input.c. */
bool argand_input_visible(const ArgandPlacement *place);
bool argand_input_within(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId root);
void argand_input_focus(ArgandTree *tree, ArgandNodeId node, ArgandTimeUs at);
/* One event to one node, and what it answers. */
ArgandResult argand_input_offer(ArgandTree *tree, ArgandNodeId node, const ArgandEvent *event, bool *consumed);
/* A press and a release of the first button at a cell of the frame; then the pointer is gone from the node.
 * taken: a component did something with either. */
ArgandResult argand_input_click(ArgandTree *tree, ArgandNodeId node, ArgandCellPoint at, ArgandTimeUs time, bool *taken);

/* Whether the tree has Tab before the component does. */
bool argand_focus_takes_tab(ArgandTree *tree);
/* Tab: false when it leaves the tree. */
ArgandResult argand_focus_step(ArgandTree *tree, bool reverse, ArgandTimeUs at, bool *used);
/* Enter or Space, in any state of the key: whether it was for a stop. */
ArgandResult argand_focus_press(ArgandTree *tree, const ArgandEvent *event, bool *used);
/* Where the last event was such a key and no component took the click: a scene has rules for that. Else the null node. */
ArgandNodeId argand_focus_untaken(const ArgandTree *tree);
/* The stop at a cell of the frame that presses a key, if a click there is one on such a stop. near: or near it, by the size of a finger. */
bool argand_focus_key_at(ArgandTree *tree, ArgandCellPoint at, bool near, ArgandNodeId *node, ArgandFocusStop *stop);
bool argand_focus_same_stop(const ArgandFocusStop *a, const ArgandFocusStop *b);
/* A click on such a stop, and a key that a component pressed. */
void argand_focus_press_stop(ArgandTree *tree, const ArgandFocusStop *stop);
void argand_focus_press_key(ArgandTree *tree, ArgandKeyInput key);
/* A key is about to be dispatched. True: a stop pressed it. */
bool argand_focus_making(ArgandTree *tree, const ArgandEvent *event);
/* The node a key goes to. */
/* A program gives a node the focus: keys pressed there still go to what had it. */
void argand_focus_given(ArgandTree *tree, ArgandNodeId node);
ArgandNodeId argand_focus_key_target(const ArgandTree *tree);
/* What was typed went to the component, or it used a key. */
void argand_focus_typed(ArgandTree *tree);
void argand_focus_key_used(ArgandTree *tree, uint32_t key);
/* A button went down at a cell of the frame, and the component has had it. */
/* key: on a stop that presses one. */
void argand_focus_pointed(ArgandTree *tree, const ArgandPointerInput *input, bool key);
/* Whether something is being typed into what has the focus. */
bool argand_focus_typing(ArgandTree *tree);
/* A publish succeeded: find the stop that has the focus again, and draw the mark. */
void argand_focus_settle(ArgandTree *tree);

/* Of viewport.c. Whether the viewport can bring a rectangle, in cells of the frame, into its view, and how far what is in
 * it then moves. With move it asks for that; it is so after the next publish. */
bool argand_viewport_bring(ArgandTree *tree, uint32_t slot, ArgandCellRect rect, bool move, ArgandCellPoint *by);

#endif
