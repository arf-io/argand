#ifndef ARGAND_SPLIT_H
#define ARGAND_SPLIT_H

#include <argand/controls.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when a person moves an edge of a split; argand_split_move_decode reads it. */
enum { ARGAND_INTENT_SPLIT = 0x4e550004 };

/* No edge: what ArgandSplitState.dragged holds when no pointer holds one. */
#define ARGAND_SPLIT_NONE SIZE_MAX

typedef struct ArgandSplitOptions {
    const double *shares;            /* each part's share of the room, count of them; NULL: equal shares */
    const uint32_t *least;           /* each part's least size in cells along the split; NULL: 1 each */
    size_t count;                    /* entries in shares and least; a part past them has share 1 and least 1 */
    ArgandTimeUs double_press_us;    /* two presses on one edge within this put it back; 0: 400 ms */
    bool stacked;                    /* parts one above another, edges across; otherwise side by side */
    bool ascii;                      /* '|' and '-' in place of line drawing */
    const ArgandControlStyle *style; /* NULL: the stock control style. normal: the edges, dimmed halfway to the
                                      * background; engaged's background: an edge a pointer holds; focused: the
                                      * edge the keys move, while the split has focus */
} ArgandSplitOptions;

typedef struct ArgandSplitState {
    size_t parts;    /* the children */
    size_t edge;     /* the edge the keys move: 0 is between the first and second part */
    size_t dragged;  /* the edge a pointer holds, or ARGAND_SPLIT_NONE */
} ArgandSplitState;

/* What one ARGAND_INTENT_SPLIT says: the edge, the cell it stands on along the split after the move, counted from
 * the split's start, and whether the move is finished: a release (or the system taking the pointer away), a key or
 * a double press. Every move of one drag before its finish belongs to that drag, so one drag can be one undo step. */
typedef struct ArgandSplitMove {
    size_t edge;
    uint32_t at;
    bool done;
} ArgandSplitMove;

/* A split: its children are its parts, side by side, or one above another
 * when stacked, with an edge a cell wide between each two. Each part is
 * given its share of the room, but never less than its least size; when the
 * room is too small for every least size, the first parts keep theirs and
 * the last give way, and a part that is left no room is not placed. The
 * shares are kept as the split is resized, so the parts keep their
 * proportions.
 *
 * A press on an edge takes the pointer, not the focus, and drags the edge
 * between its neighbours' least sizes until the pointer is released; a
 * second press on the same edge within double_press_us puts it back where
 * the configured shares place it. With the split focused, Left and Right
 * (Up and Down when stacked) move the edge the keys move a cell, Home and
 * End as far as the least sizes let it go, Space goes on to the next edge
 * and Enter puts it back; keys to a part stay the part's. A drag or a key
 * that moves an edge makes every share the part's size, so the parts stay
 * where the person put them.
 *
 * A person's move emits ARGAND_INTENT_SPLIT before anything changes, and
 * nothing is emitted when nothing moves, except the end of a drag. Mount,
 * configure and set refuse a share that is not finite and above zero with
 * ARGAND_RESULT_INVALID_ARGUMENT, and change nothing. The shares and least
 * sizes are copied. */
ArgandResult argand_split_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandSplitOptions *options, ArgandNodeId *out);
/* Replace everything, the shares included; a drag ends without an intent. */
ArgandResult argand_split_configure(ArgandTree *tree, ArgandNodeId node, const ArgandSplitOptions *options);
/* Set the shares from the program, as a saved arrangement: no intent is emitted, and the configured shares stay
 * where a double press puts an edge back. A part past count has share 1. */
ArgandResult argand_split_set(ArgandTree *tree, ArgandNodeId node, const double *shares, size_t count);
ArgandResult argand_split_get(const ArgandTree *tree, ArgandNodeId node, ArgandSplitState *out);
/* Each part's size in cells along the split at the last publication, as many as capacity holds; count is the
 * number of parts. */
ArgandResult argand_split_sizes(const ArgandTree *tree, ArgandNodeId node, uint32_t *out, size_t capacity,
                                size_t *count);
ArgandResult argand_split_move_decode(ArgandIntentView intent, ArgandSplitMove *out);

#ifdef __cplusplus
}
#endif

#endif
