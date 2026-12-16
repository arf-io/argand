#ifndef ARGAND_GRAPH_H
#define ARGAND_GRAPH_H

#include <argand/event_rules.h>
#include <argand/motion.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t ArgandGraphId;   /* Zero is reserved. Node and edge IDs have separate namespaces. */
enum { ARGAND_GRAPH_MAX_NODES = 512, ARGAND_GRAPH_MAX_EDGES = 4096, ARGAND_GRAPH_MAX_ITERATIONS = 64 };

typedef struct ArgandGraphNode {
    ArgandGraphId id;
    bool pinned;
    ArgandPoint position;        /* Pinned positions are in [0,1] on each axis, with y increasing down. */
} ArgandGraphNode;

typedef struct ArgandGraphEdge { ArgandGraphId id, source, target; bool directed; } ArgandGraphEdge;
typedef struct ArgandGraphData {
    const ArgandGraphNode *nodes;
    size_t node_count;
    const ArgandGraphEdge *edges;
    size_t edge_count;
} ArgandGraphData;

typedef enum ArgandGraphLayoutKind { ARGAND_GRAPH_LAYERED, ARGAND_GRAPH_RADIAL, ARGAND_GRAPH_FORCE } ArgandGraphLayoutKind;
typedef struct ArgandGraphLayoutOptions {
    ArgandGraphLayoutKind kind;
    uint32_t force_iterations;   /* Zero selects 24 steps. Ignored by other layouts. */
} ArgandGraphLayoutOptions;

typedef ArgandGraphNode ArgandGraphPlacement;
typedef struct ArgandGraphLayout ArgandGraphLayout;

/* Builds an owned snapshot from the supplied records. Parallel edges,
 * self loops and cycles are valid. Positions and edge records are sorted
 * by ID; input order has no effect. Errors leave the output untouched. */
ArgandResult argand_graph_layout_create(const ArgandAllocator *allocator, ArgandGraphData data,
                                        ArgandGraphLayoutOptions options, ArgandGraphLayout **out);
void argand_graph_layout_destroy(ArgandGraphLayout *layout);
/* Returned arrays borrow the layout and remain valid until destruction.
 * The optional count is set to zero for a NULL layout. */
const ArgandGraphPlacement *argand_graph_layout_nodes(const ArgandGraphLayout *layout, size_t *count);
const ArgandGraphEdge *argand_graph_layout_edges(const ArgandGraphLayout *layout, size_t *count);

enum { ARGAND_GRAPH_MAX_LABEL_BYTES = 256, ARGAND_GRAPH_MAX_LABEL_COLUMNS = 24 };
typedef struct ArgandGraphLabel { ArgandGraphId node; ArgandByteView text; } ArgandGraphLabel;
typedef struct ArgandGraphViewOptions {
    ArgandGraphData data;
    ArgandGraphLayoutOptions layout;
    const ArgandGraphLabel *labels;
    size_t label_count;
    ArgandWidthPolicy width;
    ArgandCellSize preferred;
    ArgandRgba node, pinned, edge, selected, background;
} ArgandGraphViewOptions;
typedef enum ArgandGraphHitKind { ARGAND_GRAPH_HIT_NONE, ARGAND_GRAPH_HIT_NODE, ARGAND_GRAPH_HIT_EDGE } ArgandGraphHitKind;
typedef struct ArgandGraphHit { ArgandGraphHitKind kind; ArgandGraphId id; } ArgandGraphHit;
enum { ARGAND_INTENT_GRAPH_SELECTION = 0x4e470001 };

ArgandGraphViewOptions argand_graph_view_options_default(void);
/* Mount a leaf. The graph and its counted UTF-8 labels are copied. A
 * replacement retains selection by kind and ID when the item still exists. */
ArgandResult argand_graph_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                              const ArgandGraphViewOptions *options, ArgandNodeId *out);
ArgandResult argand_graph_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandGraphViewOptions *options);
ArgandResult argand_graph_view_selection(const ArgandTree *tree, ArgandNodeId node, ArgandGraphHit *out);
ArgandResult argand_graph_view_select(ArgandTree *tree, ArgandNodeId node, ArgandGraphHit selection);
/* Resolve a node marker, label cell, or edge in the last published frame.
 * No hit is {ARGAND_GRAPH_HIT_NONE, 0}. Positions use frame coordinates. */
ArgandResult argand_graph_view_hit(const ArgandTree *tree, ArgandNodeId node, ArgandCellPoint frame, ArgandGraphHit *out);
/* Primary pointer down selects the visible item. Arrow keys step through
 * visible nodes by ID. A changed user selection emits a typed intent. */
ArgandResult argand_graph_event_decode(ArgandEventIntentView intent, ArgandGraphHit *out);

#ifdef __cplusplus
}
#endif
#endif
