#ifndef ARGAND_POPOVER_H
#define ARGAND_POPOVER_H

#include <argand/modal.h>
#include <argand/placement.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandPopoverOptions {
    ArgandNodeId anchor;     /* The node it stands beside: one inside the stack, in its content or a layer beneath. */
    ArgandCellRect at;       /* With no anchor: a stack-local rectangle, or a point, to stand beside. */
    ArgandCellSize size;     /* Its content's size; zero columns or rows take the content's own. */
    ArgandPlaceSide side;    /* The side wanted: below when zero. */
    ArgandAlign align;       /* Along that side: lined up with the anchor's start, middle or end. */
    bool stay;               /* A press outside leaves it open; otherwise the press asks for it to close. */
} ArgandPopoverOptions;

/* A popover: a modal layer pushed on a modal stack (<argand/modal.h>) that
 * stands beside a node of the stack instead of where its bounds say. Its
 * content is mounted as children of the returned layer, and placed beside the
 * anchor by argand_place: on the wanted side when it fits there whole, then
 * the others, then moved and made smaller to stay inside the stack. The
 * content takes `size`, or the size it measures for itself where `size` says
 * zero. It is placed where this publication places the anchor, in that same
 * publication; while the anchor is placed nowhere, the content is placed
 * nowhere.
 *
 * Being a modal layer, it is dismissible: Escape emits
 * ARGAND_INTENT_MODAL_DISMISS, and so does a press outside its content unless
 * `stay` is set; the press is consumed either way, so a press on the anchor
 * that opened it closes it rather than opening it again. The host answers
 * with argand_modal_dismiss, which restores the focus held when it was
 * pushed. Focus moves into it when the tree publishes, as into every top
 * layer, when its content takes focus. argand_modal_layer_set changes its
 * dismissibility and backdrop; its bounds give way to the anchor.
 *
 * An anchor outside the stack, inside the popover itself or in a layer above
 * it, or a side or alignment out of range, is ARGAND_RESULT_INVALID_ARGUMENT;
 * so, for argand_popover_set, is an anchor in a part of the stack's content
 * mounted after the popover, which is laid out after it. */
ArgandResult argand_popover_push(ArgandTree *tree, ArgandNodeId stack, const ArgandPopoverOptions *options, ArgandNodeId *out);
/* Replace a pushed popover's anchor, size, side, alignment and stay. A plain
 * modal layer is ARGAND_RESULT_INVALID_ARGUMENT. */
ArgandResult argand_popover_set(ArgandTree *tree, ArgandNodeId popover, const ArgandPopoverOptions *options);
/* Where the last publication put its content: the stack-local rectangle, the
 * side and whether it was moved or made smaller. ARGAND_RESULT_OUT_OF_RANGE
 * when it put it nowhere. */
ArgandResult argand_popover_placed(const ArgandTree *tree, ArgandNodeId popover, ArgandPlaced *out);

#ifdef __cplusplus
}
#endif
#endif
