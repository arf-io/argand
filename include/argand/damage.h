#ifndef ARGAND_DAMAGE_H
#define ARGAND_DAMAGE_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What a publish changed, for a presenter that sends or uploads only what
 * changed. Every successful publish (argand_tree_publish) has a generation,
 * counted from 1, and its damage:
 *   PARTIAL  every cell outside the rectangles is the same as in the
 *            generation before, glyph, colours, owner and all. The
 *            rectangles do not overlap; there may be none.
 *   any other reason: any cell may differ; the reason says why the whole
 *            frame was painted. Treating partial damage as full is never
 *            wrong, only slower.
 * A presenter that did not show the generation before has missed what it
 * changed: it takes the frame as full (GAP is that reason for its own use;
 * a tree does not give it). */
typedef enum ArgandDamageReason {
    ARGAND_DAMAGE_PARTIAL,       /* Only the rectangles changed. */
    ARGAND_DAMAGE_FIRST,         /* No frame was shown yet. */
    ARGAND_DAMAGE_RESIZE,        /* The frame size changed. */
    ARGAND_DAMAGE_LAYOUT,        /* A layout invalidation: mount, removal, move, options, or a component's request. */
    ARGAND_DAMAGE_UNNAMED,       /* A paint invalidation that named no node. */
    ARGAND_DAMAGE_EXPLICIT,      /* Nothing was invalidated: the caller asked for the tree to be painted. */
    ARGAND_DAMAGE_POST_PROCESS,  /* A frame post-process is installed; it may rewrite any cell. */
    ARGAND_DAMAGE_MOTION,        /* The motion policy changed. */
    ARGAND_DAMAGE_GLYPHS,        /* The glyph style changed, or what the terminal shows. */
    ARGAND_DAMAGE_COLORS,        /* The color map changed. */
    ARGAND_DAMAGE_HOOK,          /* An invalidated node has a paint hook. */
    ARGAND_DAMAGE_OVERLAP,       /* A node painted later lies over an invalidated node, or reads the frame. */
    ARGAND_DAMAGE_BENEATH,       /* What lies beneath an invalidated node is not in the frame any more. */
    ARGAND_DAMAGE_MANY,          /* More nodes were invalidated than the damage holds (ARGAND_DAMAGE_RECTS). */
    ARGAND_DAMAGE_REPLAN,        /* A node painted alone did what cannot be followed; the tree was painted instead. */
    ARGAND_DAMAGE_GAP            /* For a presenter: it missed a generation. */
} ArgandDamageReason;

enum { ARGAND_DAMAGE_RECTS = 8 };

typedef struct ArgandDamageView {
    uint64_t generation;         /* Zero before the first publish, with reason FIRST. */
    ArgandDamageReason reason;
    const ArgandCellRect *rects; /* Frame coordinates; borrowed until the next successful publish or the tree's end. */
    size_t count;                /* At most ARGAND_DAMAGE_RECTS; zero unless the reason is PARTIAL. */
} ArgandDamageView;

struct ArgandTree;   /* ArgandTree, component.h */

/* The damage of the tree's last successful publish. A failed publish leaves
 * it as it was. WRONG_PHASE during a publish; INVALID_ARGUMENT without a
 * tree or out. */
ArgandResult argand_tree_damage(const struct ArgandTree *tree, ArgandDamageView *out);

/* A name for a reason ("partial", "first", ... "gap"), or NULL for none. */
const char *argand_damage_reason_name(ArgandDamageReason reason);

#ifdef __cplusplus
}
#endif
#endif
