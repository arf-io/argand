#include <argand/graph.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "graph layout line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

typedef struct Allocation { size_t calls, live, refuse; } Allocation;
static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Allocation *a = context;
    (void)alignment;
    if (++a->calls == a->refuse) return NULL;
    void *pointer = malloc(bytes);
    if (pointer) ++a->live;
    return pointer;
}

static void release(void *context, void *pointer, size_t bytes, size_t alignment)
{
    Allocation *a = context;
    (void)bytes;
    (void)alignment;
    --a->live;
    free(pointer);
}

int main(void)
{
    const ArgandGraphNode nodes[] = {{.id=92}, {.id=17}, {.id=41},
        {.id=100, .pinned=true, .position={.25,.75}}};
    const ArgandGraphNode reordered[] = {nodes[3], nodes[0], nodes[2], nodes[1]};
    const ArgandGraphEdge edges[] = {{.id=643,.source=41,.target=92,.directed=true}, {.id=23,.source=17,.target=41,.directed=true},
        {.id=15,.source=17,.target=100,.directed=false}, {.id=34,.source=100,.target=100,.directed=true}};
    const ArgandGraphEdge swapped[] = {edges[2], edges[1], edges[3], edges[0]};
    ArgandGraphData data = {.nodes = nodes, .node_count = 4, .edges = edges, .edge_count = 4};
    const ArgandGraphData permutation = {.nodes = reordered, .node_count = 4, .edges = swapped, .edge_count = 4};
    ArgandGraphLayout *layout = NULL, *other = NULL;
    for (ArgandGraphLayoutKind kind = ARGAND_GRAPH_LAYERED; kind <= ARGAND_GRAPH_FORCE; ++kind) {
        const ArgandGraphLayoutOptions options = {.kind = kind, .force_iterations = 12};
        CHECK(argand_graph_layout_create(NULL, data, options, &layout) == ARGAND_RESULT_OK);
        CHECK(argand_graph_layout_create(NULL, permutation, options, &other) == ARGAND_RESULT_OK);
        size_t count = 0, other_count = 0;
        const ArgandGraphPlacement *positions = argand_graph_layout_nodes(layout, &count);
        const ArgandGraphPlacement *other_positions = argand_graph_layout_nodes(other, &other_count);
        CHECK(count == 4 && other_count == count);
        CHECK(positions[0].id == 17 && positions[1].id == 41 && positions[2].id == 92);
        CHECK(positions[3].id == 100 && positions[3].pinned);
        CHECK(positions[3].position.x == .25 && positions[3].position.y == .75);
        for (size_t i = 0; i < count; ++i) {
            const ArgandPoint point = positions[i].position;
            CHECK(isfinite(point.x) && point.x >= 0 && point.x <= 1);
            CHECK(isfinite(point.y) && point.y >= 0 && point.y <= 1);
            CHECK(other_positions[i].id == positions[i].id);
            CHECK(other_positions[i].position.x == point.x && other_positions[i].position.y == point.y);
        }
        if (kind == ARGAND_GRAPH_LAYERED)
            CHECK(positions[0].position.x < positions[1].position.x &&
                  positions[1].position.x < positions[2].position.x);
        const ArgandGraphEdge *published = argand_graph_layout_edges(layout, &count);
        CHECK(count == 4 && published[0].id == 15 && !published[0].directed);
        CHECK(published[2].id == 34 && published[2].source == published[2].target);
        CHECK(published[3].source == 41 && published[3].target == 92 && published[3].directed);
        argand_graph_layout_destroy(layout);
        argand_graph_layout_destroy(other);
    }

    const ArgandGraphLayoutOptions options = {.kind = ARGAND_GRAPH_LAYERED, .force_iterations = 0};
    CHECK(argand_graph_layout_create(NULL, (ArgandGraphData){0}, options, &layout) == ARGAND_RESULT_OK);
    size_t count = 1;
    CHECK(!argand_graph_layout_nodes(layout, &count) && count == 0);
    const ArgandGraphEdge dangling = {.id=1,.source=17,.target=500,.directed=true};
    ArgandGraphLayout *canary = layout;
    data.edges = &dangling;
    data.edge_count = 1;
    CHECK(argand_graph_layout_create(NULL, data, options, &layout) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(layout == canary);
    data.edges = edges;
    data.edge_count = 4;
    data.node_count = ARGAND_GRAPH_MAX_NODES + 1;
    CHECK(argand_graph_layout_create(NULL, data, options, &layout) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(layout == canary);
    data.node_count = 4;

    const ArgandGraphEdge cycle[] = {{.id=1,.source=17,.target=41,.directed=true},{.id=2,.source=41,.target=17,.directed=true},{.id=3,.source=17,.target=41,.directed=true},
                                     {.id=4,.source=41,.target=92,.directed=true}};
    data.edges = cycle;
    CHECK(argand_graph_layout_create(NULL,data,options,&other) == ARGAND_RESULT_OK);
    const ArgandGraphPlacement *ordered = argand_graph_layout_nodes(other,&count);
    CHECK(count == 4 && ordered[0].position.x < ordered[1].position.x &&
          ordered[1].position.x < ordered[2].position.x);
    argand_graph_layout_destroy(other);
    const ArgandGraphNode duplicate[] = {{.id=17},{.id=17}};
    CHECK(argand_graph_layout_create(NULL,(ArgandGraphData){.nodes=duplicate,.node_count=2},
                                     options,&layout) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandGraphNode invalid_pin = {.id=17,.pinned=true,.position={NAN,0}};
    CHECK(argand_graph_layout_create(NULL,(ArgandGraphData){.nodes=&invalid_pin,.node_count=1},
                                     options,&layout) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_graph_layout_create(NULL,data,(ArgandGraphLayoutOptions){.kind=ARGAND_GRAPH_FORCE,.force_iterations=ARGAND_GRAPH_MAX_ITERATIONS+1},
                                     &layout) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(layout == canary);

    /* The limits are the options': each at its stock value, below it and raised past it. */
    {
        enum { MANY = 1500 };
        static ArgandGraphNode many[MANY];
        static ArgandGraphEdge path[MANY];
        for (size_t i = 0; i < MANY; ++i) {
            many[i] = (ArgandGraphNode){.id = i + 1};
            path[i] = (ArgandGraphEdge){.id = i + 1, .source = i + 1, .target = i + 2, .directed = true};
        }
        ArgandGraphLayout *big = NULL;
        ArgandGraphData stock = {.nodes = many, .node_count = ARGAND_GRAPH_MAX_NODES};
        CHECK(argand_graph_layout_create(NULL, stock, options, &big) == ARGAND_RESULT_OK);
        argand_graph_layout_destroy(big);
        stock.node_count++;
        CHECK(argand_graph_layout_create(NULL, stock, options, &layout) == ARGAND_RESULT_OUT_OF_RANGE);
        const ArgandGraphData all = {.nodes = many, .node_count = MANY, .edges = path, .edge_count = MANY - 1};
        for (int kind = ARGAND_GRAPH_LAYERED; kind <= ARGAND_GRAPH_FORCE; ++kind) {
            const ArgandGraphLayoutOptions raised = {.kind = (ArgandGraphLayoutKind)kind, .force_iterations = 2, .max_nodes = MANY,
                                                     .max_edges = MANY - 1};
            big = NULL;
            CHECK(argand_graph_layout_create(NULL, all, raised, &big) == ARGAND_RESULT_OK);
            const ArgandGraphPlacement *placed = argand_graph_layout_nodes(big, &count);
            CHECK(count == MANY && placed[MANY - 1].position.x >= 0 && placed[MANY - 1].position.x <= 1);
            /* A path ranks every node apart: the first at the left, the last at the right. */
            if (kind == ARGAND_GRAPH_LAYERED) CHECK(placed[0].position.x == 0 && placed[MANY - 1].position.x == 1);
            argand_graph_layout_destroy(big);
        }
        CHECK(argand_graph_layout_create(NULL, all, (ArgandGraphLayoutOptions){.max_nodes = MANY, .max_edges = MANY - 2}, &layout) ==
              ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(argand_graph_layout_create(NULL, data, (ArgandGraphLayoutOptions){.max_nodes = 3}, &layout) == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(argand_graph_layout_create(NULL, data, (ArgandGraphLayoutOptions){.max_edges = 3}, &layout) == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(argand_graph_layout_create(NULL, data, (ArgandGraphLayoutOptions){.max_nodes = 4, .max_edges = 4}, &big) == ARGAND_RESULT_OK);
        argand_graph_layout_destroy(big);
        ArgandGraphLayoutOptions steps = {.kind = ARGAND_GRAPH_FORCE, .force_iterations = 100, .max_iterations = 100};
        CHECK(argand_graph_layout_create(NULL, data, steps, &big) == ARGAND_RESULT_OK);
        argand_graph_layout_destroy(big);
        steps.force_iterations = 101;
        CHECK(argand_graph_layout_create(NULL, data, steps, &layout) == ARGAND_RESULT_OUT_OF_RANGE);
        /* Zero iterations are 24, or the limit when it is fewer. */
        steps = (ArgandGraphLayoutOptions){.kind = ARGAND_GRAPH_FORCE, .max_iterations = 10};
        CHECK(argand_graph_layout_create(NULL, data, steps, &big) == ARGAND_RESULT_OK);
        argand_graph_layout_destroy(big);
        CHECK(layout == canary);
    }

    Allocation observed = {0};
    ArgandAllocator allocator = {.context = &observed, .allocate = allocate, .release = release};
    ArgandGraphLayout *candidate = NULL;
    CHECK(argand_graph_layout_create(&allocator, data, options, &candidate) == ARGAND_RESULT_OK);
    const size_t allocations = observed.calls;
    argand_graph_layout_destroy(candidate);
    CHECK(observed.live == 0 && allocations > 1);
    for (size_t site = 1; site <= allocations; ++site) {
        observed = (Allocation){.refuse=site};
        CHECK(argand_graph_layout_create(&allocator, data, options, &layout) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(layout == canary && observed.live == 0);
    }
    argand_graph_layout_destroy(layout);
    return 0;
}
