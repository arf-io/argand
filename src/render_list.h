#ifndef ARGAND_INTERNAL_RENDER_LIST_H
#define ARGAND_INTERNAL_RENDER_LIST_H

#include <argand/base.h>

enum { ARGAND_RENDER_LIST_VERSION = 1, ARGAND_LIST_HEADER = 40, ARGAND_LIST_PAINT_NODE = 0x8001,
       ARGAND_LIST_NODE_BYTES = 16 };

/* Header flags. A list without ARGAND_LIST_SOME names every placed node, in paint order. With it, the list names
 * some of them, still in paint order: the nodes a publish paints again in the frame the tree already shows. */
enum { ARGAND_LIST_SOME = 1 };

/* Only the candidate snapshot owns this storage. The CPU node command refers
 * to a live placement in that snapshot and expires when publication ends. */
typedef struct ArgandRenderList {
    unsigned char *bytes;
    size_t capacity;
    size_t length;
} ArgandRenderList;

/* Why a publish painted every placed node. ARGAND_DAMAGE_NONE: it did not, and painted the invalidated nodes alone. */
typedef enum ArgandDamageReason {
    ARGAND_DAMAGE_NONE,
    ARGAND_DAMAGE_FIRST,         /* No frame was shown yet. */
    ARGAND_DAMAGE_RESIZE,        /* The frame size changed. */
    ARGAND_DAMAGE_LAYOUT,        /* A layout invalidation: mount, removal, move, options, or a component's request. */
    ARGAND_DAMAGE_UNNAMED,       /* A paint invalidation that named no node. */
    ARGAND_DAMAGE_EXPLICIT,      /* Nothing was invalidated: the caller asked for the tree to be painted. */
    ARGAND_DAMAGE_POST_PROCESS,  /* A frame post-process is installed; it may rewrite any cell. */
    ARGAND_DAMAGE_MOTION,        /* The motion policy changed. */
    ARGAND_DAMAGE_GLYPHS,        /* The glyph style changed. */
    ARGAND_DAMAGE_COLORS,        /* The color map changed. */
    ARGAND_DAMAGE_HOOK,          /* An invalidated node has a paint hook. */
    ARGAND_DAMAGE_OVERLAP,       /* A node painted later lies over an invalidated node, or reads the frame. */
    ARGAND_DAMAGE_BENEATH,       /* What lies beneath an invalidated node is not in the frame any more. */
    ARGAND_DAMAGE_MANY,          /* More nodes were invalidated than a damage record holds. */
    ARGAND_DAMAGE_REPLAN,        /* A node painted alone did what cannot be followed; the tree was painted instead. */
    ARGAND_DAMAGE_REASONS
} ArgandDamageReason;

/* What a publish changed. With a reason, any cell may differ from the generation before. Without one, the cells
 * outside the rectangles (disjoint, in frame coordinates) are the generation before's, cell for cell. */
enum { ARGAND_DAMAGE_RECTS = 8 };
typedef struct ArgandTreeDamage {
    uint64_t generation;
    ArgandDamageReason reason;
    ArgandCellRect rects[ARGAND_DAMAGE_RECTS];
    size_t count;
} ArgandTreeDamage;

typedef struct ArgandRenderCounters {
    uint64_t publishes, nodes_painted, full_frame_copies, cells_copied;
    uint64_t partial;                       /* Publishes that painted invalidated nodes alone. */
    uint64_t full[ARGAND_DAMAGE_REASONS];   /* Publishes that painted every node, by reason. */
    uint64_t leaves_measured;               /* Measure callbacks of nodes without children. */
    uint64_t cells_saved;                   /* Cells set aside for those nodes, so a failed paint can be undone. */
} ArgandRenderCounters;

/* What a node's paint did to the frame, kept with its placement. It decides whether the node can later be painted
 * again alone, with what lies beneath it still in the frame. */
enum {
    ARGAND_PAINT_READ_TIME = 1,   /* Read the time: a later time paints it again. */
    ARGAND_PAINT_READ_FRAME = 2,  /* Read cells of the frame, copied it, or changed cells beyond its clip: what it paints,
                                   * or what it does to them, may follow any node painted before it. */
    ARGAND_PAINT_ENTANGLED = 4    /* Did what cannot be undone or repeated without what lay beneath: replaced, removed
                                   * or recoloured a glyph that was not its own; wrote a background that mixes with
                                   * the one beneath, or resets it; read the frame; wrote through a copy of the
                                   * frame; wrote for another owner, or outside its own clip. */
};

/* Set on a frame for the length of one node's paint. */
typedef struct ArgandPaintWatch {
    uint64_t owner;             /* The painting node's owner token. */
    ArgandCellRect clip;        /* Its clip, cut to the frame. */
    bool alone;                 /* Painted alone in the shown frame: only the cells of the clip can be put back. */
    unsigned marks;
} ArgandPaintWatch;

#endif
