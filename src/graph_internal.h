#ifndef ARGAND_INTERNAL_GRAPH_H
#define ARGAND_INTERNAL_GRAPH_H

#include <argand/graph.h>

#include "allocator.h"

typedef struct GraphArc { size_t source, target; } GraphArc;

struct ArgandGraphLayout {
    ArgandAllocator allocator;
    ArgandGraphPlacement *nodes;
    ArgandGraphEdge *edges;
    GraphArc *arcs;
    size_t node_count, edge_count, references;
};

void argand_graph_layout_retain(ArgandGraphLayout *layout);
size_t argand_graph_find_node(const ArgandGraphLayout *layout, ArgandGraphId id);
size_t argand_graph_find_edge(const ArgandGraphLayout *layout, ArgandGraphId id);

#endif
