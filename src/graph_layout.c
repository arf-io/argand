#include "graph_internal.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"

ARGAND_DECLARE_ALIGNMENT(ArgandGraphLayout);
ARGAND_DECLARE_ALIGNMENT(ArgandGraphPlacement);
ARGAND_DECLARE_ALIGNMENT(ArgandGraphEdge);
ARGAND_DECLARE_ALIGNMENT(GraphArc);
ARGAND_DECLARE_ALIGNMENT(ArgandPoint);
typedef uint32_t GraphCount;
ARGAND_DECLARE_ALIGNMENT(GraphCount);

static int order_nodes(const void *a, const void *b)
{
    const ArgandGraphPlacement *left = a, *right = b;
    return (left->id > right->id) - (left->id < right->id);
}

static int order_edges(const void *a, const void *b)
{
    const ArgandGraphEdge *left = a, *right = b;
    return (left->id > right->id) - (left->id < right->id);
}

size_t argand_graph_find_node(const ArgandGraphLayout *layout, ArgandGraphId id)
{
    size_t low = 0, high = layout->node_count;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        if (layout->nodes[middle].id < id) low = middle + 1;
        else high = middle;
    }
    return low < layout->node_count && layout->nodes[low].id == id ? low : SIZE_MAX;
}

size_t argand_graph_find_edge(const ArgandGraphLayout *layout, ArgandGraphId id)
{
    size_t low = 0, high = layout->edge_count;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        if (layout->edges[middle].id < id) low = middle + 1;
        else high = middle;
    }
    return low < layout->edge_count && layout->edges[low].id == id ? low : SIZE_MAX;
}

static bool unit_coordinate(double value)
{
    return value >= 0 && value <= 1;
}

static ArgandResult validate_records(ArgandGraphLayout *layout, ArgandGraphData data)
{
    for (size_t i = 0; i < data.node_count; ++i) {
        const ArgandGraphNode node = data.nodes[i];
        if (!node.id || (node.pinned && (!unit_coordinate(node.position.x) ||
                                         !unit_coordinate(node.position.y))))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        layout->nodes[i] = (ArgandGraphPlacement){.id = node.id, .pinned = node.pinned,
                                                  .position = node.pinned ? node.position : (ArgandPoint){0}};
    }
    if (data.node_count) qsort(layout->nodes, data.node_count, sizeof(*layout->nodes), order_nodes);
    for (size_t i = 1; i < data.node_count; ++i)
        if (layout->nodes[i - 1].id == layout->nodes[i].id) return ARGAND_RESULT_INVALID_ARGUMENT;

    if (data.edge_count) {
        memcpy(layout->edges, data.edges, data.edge_count * sizeof(*data.edges));
        qsort(layout->edges, data.edge_count, sizeof(*layout->edges), order_edges);
    }
    for (size_t i = 0; i < data.edge_count; ++i) {
        const ArgandGraphEdge edge = layout->edges[i];
        if (!edge.id || (i && layout->edges[i - 1].id == edge.id))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        const size_t source = argand_graph_find_node(layout, edge.source);
        const size_t target = argand_graph_find_node(layout, edge.target);
        if (source == SIZE_MAX || target == SIZE_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
        layout->arcs[i] = (GraphArc){source, target};
    }
    return ARGAND_RESULT_OK;
}

/* Keep undirected links out of rank constraints. When a directed cycle
 * has no ready vertex, pick the lowest remaining ID and retain its rank.
 * The counts for every node come from the layout's allocator. */
static ArgandResult layered(ArgandGraphLayout *layout)
{
    const size_t n = layout->node_count;
    if (!n) return ARGAND_RESULT_OK;
    if (n > SIZE_MAX / (4 * sizeof(GraphCount) + sizeof(bool))) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t bytes = n * (4 * sizeof(GraphCount) + sizeof(bool));
    GraphCount *work = argand_allocate(&layout->allocator, bytes, ARGAND_ALIGNMENT(GraphCount));
    if (!work) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(work, 0, bytes);
    GraphCount *incoming = work, *rank = work + n, *rows = work + 2 * n, *next_row = work + 3 * n;
    bool *placed = (bool *)(void *)(work + 4 * n);
    size_t last_rank = 0;
    for (size_t i = 0; i < layout->edge_count; ++i) {
        const GraphArc arc = layout->arcs[i];
        if (layout->edges[i].directed && arc.source != arc.target) ++incoming[arc.target];
    }
    for (size_t placed_count = 0; placed_count < layout->node_count; ++placed_count) {
        size_t first = SIZE_MAX, ready = SIZE_MAX;
        for (size_t i = 0; i < layout->node_count; ++i) {
            if (placed[i]) continue;
            if (first == SIZE_MAX) first = i;
            if (!incoming[i]) {
                ready = i;
                break;
            }
        }
        const size_t node = ready != SIZE_MAX ? ready : first;
        placed[node] = true;
        if (last_rank < rank[node]) last_rank = rank[node];
        ++rows[rank[node]];
        for (size_t i = 0; i < layout->edge_count; ++i) {
            const GraphArc arc = layout->arcs[i];
            if (!layout->edges[i].directed || arc.source != node || placed[arc.target]) continue;
            --incoming[arc.target];
            if (rank[arc.target] <= rank[node]) rank[arc.target] = rank[node] + 1;
        }
    }
    for (size_t i = 0; i < layout->node_count; ++i) {
        const size_t r = rank[i], row = next_row[r]++;
        if (layout->nodes[i].pinned) continue;
        layout->nodes[i].position = (ArgandPoint){
            last_rank ? (double)r / last_rank : .5,
            rows[r] > 1 ? (double)row / (rows[r] - 1) : .5
        };
    }
    argand_release(&layout->allocator, work, bytes, ARGAND_ALIGNMENT(GraphCount));
    return ARGAND_RESULT_OK;
}

static void radial(ArgandGraphLayout *layout)
{
    for (size_t i = 0; i < layout->node_count; ++i) {
        if (layout->nodes[i].pinned) continue;
        const double angle = 6.28318530717958647692 * (double)i / layout->node_count;
        const double radius = layout->node_count > 1 ? .45 : 0;
        layout->nodes[i].position = (ArgandPoint){.5 + radius * argand_sin(angle), .5 - radius * argand_cos(angle)};
    }
}

static double clamp(double value, double minimum, double maximum)
{
    return fmin(maximum, fmax(minimum, value));
}

static void add_pair(ArgandPoint *changes, GraphArc arc, double x, double y)
{
    changes[arc.source].x += x;
    changes[arc.source].y += y;
    changes[arc.target].x -= x;
    changes[arc.target].y -= y;
}

static void force_step(ArgandGraphLayout *layout, ArgandPoint *changes, double movement)
{
    for (size_t i = 0; i < layout->node_count; ++i) {
        const ArgandPoint a = layout->nodes[i].position;
        changes[i].x += (.5 - a.x) * .1;
        changes[i].y += (.5 - a.y) * .1;
        for (size_t j = i + 1; j < layout->node_count; ++j) {
            const ArgandPoint b = layout->nodes[j].position;
            const double x = a.x == b.x && a.y == b.y ? .01 : a.x - b.x;
            const double y = a.y - b.y;
            const double factor = .003 / fmax(.0001, x * x + y * y);
            add_pair(changes, (GraphArc){i, j}, x * factor, y * factor);
        }
    }
    for (size_t i = 0; i < layout->edge_count; ++i) {
        const GraphArc arc = layout->arcs[i];
        if (arc.source == arc.target) continue;
        const ArgandPoint a = layout->nodes[arc.source].position;
        const ArgandPoint b = layout->nodes[arc.target].position;
        add_pair(changes, arc, (b.x - a.x) * .18, (b.y - a.y) * .18);
    }
    for (size_t i = 0; i < layout->node_count; ++i) {
        ArgandGraphPlacement *node = &layout->nodes[i];
        if (node->pinned) continue;
        node->position.x = clamp(node->position.x + clamp(changes[i].x, -movement, movement), 0, 1);
        node->position.y = clamp(node->position.y + clamp(changes[i].y, -movement, movement), 0, 1);
    }
}

static ArgandResult force(ArgandGraphLayout *layout, uint32_t steps)
{
    radial(layout);
    const size_t n = layout->node_count;
    if (!n) return ARGAND_RESULT_OK;
    if (n > SIZE_MAX / sizeof(ArgandPoint)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandPoint *changes = argand_allocate(&layout->allocator, n * sizeof(*changes), ARGAND_ALIGNMENT(ArgandPoint));
    if (!changes) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t step = 0; step < steps; ++step) {
        memset(changes, 0, n * sizeof(*changes));
        const double movement = .075 * (double)(steps - step) / steps;
        force_step(layout, changes, movement);
    }
    argand_release(&layout->allocator, changes, n * sizeof(*changes), ARGAND_ALIGNMENT(ArgandPoint));
    return ARGAND_RESULT_OK;
}

void argand_graph_layout_retain(ArgandGraphLayout *layout)
{
    ++layout->references;
}

void argand_graph_layout_destroy(ArgandGraphLayout *layout)
{
    if (!layout || --layout->references) return;
    const ArgandAllocator allocator = layout->allocator;
    argand_release(&allocator, layout->arcs, layout->edge_count * sizeof(*layout->arcs), ARGAND_ALIGNMENT(GraphArc));
    argand_release(&allocator, layout->edges, layout->edge_count * sizeof(*layout->edges), ARGAND_ALIGNMENT(ArgandGraphEdge));
    argand_release(&allocator, layout->nodes, layout->node_count * sizeof(*layout->nodes), ARGAND_ALIGNMENT(ArgandGraphPlacement));
    argand_release(&allocator, layout, sizeof(*layout), ARGAND_ALIGNMENT(ArgandGraphLayout));
}

static ArgandResult allocate_records(ArgandGraphLayout *layout)
{
    const ArgandAllocator *a = &layout->allocator;
    if (layout->node_count) {
        layout->nodes = argand_allocate(a, layout->node_count * sizeof(*layout->nodes), ARGAND_ALIGNMENT(ArgandGraphPlacement));
        if (!layout->nodes) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (layout->edge_count) {
        layout->edges = argand_allocate(a, layout->edge_count * sizeof(*layout->edges), ARGAND_ALIGNMENT(ArgandGraphEdge));
        if (!layout->edges) return ARGAND_RESULT_ALLOCATION_FAILED;
        layout->arcs = argand_allocate(a, layout->edge_count * sizeof(*layout->arcs), ARGAND_ALIGNMENT(GraphArc));
        if (!layout->arcs) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_layout_create(const ArgandAllocator *provided, ArgandGraphData data,
                                        ArgandGraphLayoutOptions options, ArgandGraphLayout **out)
{
    ArgandAllocator allocator;
    if (!out || !argand_allocator_get(provided, &allocator) ||
        options.kind < ARGAND_GRAPH_LAYERED || options.kind > ARGAND_GRAPH_FORCE)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t max_nodes = options.max_nodes ? options.max_nodes : ARGAND_GRAPH_MAX_NODES;
    const uint32_t max_edges = options.max_edges ? options.max_edges : ARGAND_GRAPH_MAX_EDGES;
    const uint32_t max_iterations = options.max_iterations ? options.max_iterations : ARGAND_GRAPH_MAX_ITERATIONS;
    if (data.node_count > max_nodes || data.edge_count > max_edges ||
        (options.kind == ARGAND_GRAPH_FORCE && options.force_iterations > max_iterations))
        return ARGAND_RESULT_OUT_OF_RANGE;
    if ((data.node_count && !data.nodes) || (data.edge_count && !data.edges))
        return ARGAND_RESULT_INVALID_ARGUMENT;

    ArgandGraphLayout *layout = argand_allocate(&allocator, sizeof(*layout), ARGAND_ALIGNMENT(ArgandGraphLayout));
    if (!layout) return ARGAND_RESULT_ALLOCATION_FAILED;
    *layout = (ArgandGraphLayout){.allocator=allocator, .node_count=data.node_count, .edge_count=data.edge_count,
                             .references=1};
    ArgandResult result = allocate_records(layout);
    if (result == ARGAND_RESULT_OK) result = validate_records(layout, data);
    if (result != ARGAND_RESULT_OK) {
        argand_graph_layout_destroy(layout);
        return result;
    }

    const uint32_t steps = options.force_iterations ? options.force_iterations : max_iterations < 24 ? max_iterations : 24;
    switch (options.kind) {
    case ARGAND_GRAPH_LAYERED: result = layered(layout); break;
    case ARGAND_GRAPH_RADIAL: radial(layout); break;
    case ARGAND_GRAPH_FORCE: result = force(layout, steps); break;
    }
    if (result != ARGAND_RESULT_OK) {
        argand_graph_layout_destroy(layout);
        return result;
    }
    *out = layout;
    return ARGAND_RESULT_OK;
}

const ArgandGraphPlacement *argand_graph_layout_nodes(const ArgandGraphLayout *layout, size_t *count)
{
    if (count) *count = layout ? layout->node_count : 0;
    return layout ? layout->nodes : NULL;
}

const ArgandGraphEdge *argand_graph_layout_edges(const ArgandGraphLayout *layout, size_t *count)
{
    if (count) *count = layout ? layout->edge_count : 0;
    return layout ? layout->edges : NULL;
}
