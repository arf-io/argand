#include <argand/graph.h>

#include <stdio.h>
#include <stdlib.h>

#define VIEW(s) (ArgandByteView){s, sizeof(s)-1}
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "graph view line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static bool hit_is(ArgandTree *tree, ArgandNodeId graph, ArgandCellPoint point, ArgandGraphHitKind kind, ArgandGraphId id)
{
    ArgandGraphHit hit;
    return argand_graph_view_hit(tree, graph, point, &hit) == ARGAND_RESULT_OK &&
           hit.kind == kind && hit.id == id;
}

typedef struct Heap { size_t calls, live, reject; } Heap;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    (void)alignment;
    if (++heap->calls == heap->reject) return NULL;
    void *memory = malloc(bytes);
    if (memory) ++heap->live;
    return memory;
}

static void release(void *context, void *pointer, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    (void)bytes;
    (void)alignment;
    --heap->live;
    free(pointer);
}

static int loop_direction(void)
{
    ArgandTree *tree;
    ArgandNodeId graph;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandGraphNode root = {.id=1,.pinned=true,.position={.5,.5}};
    ArgandGraphEdge edge = {.id=98,.source=1,.target=1,.directed=true};
    ArgandGraphViewOptions view = argand_graph_view_options_default();
    view.data = (ArgandGraphData){.nodes=&root,.node_count=1,.edges=&edge,.edge_count=1};
    CHECK(argand_graph_view_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&view,&graph) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,7}) == ARGAND_RESULT_OK);
    const ArgandCellPoint preceding = {3,2};
    ArgandCellView cell;
    CHECK(hit_is(tree,graph,preceding,ARGAND_GRAPH_HIT_EDGE,98));
    CHECK(argand_frame_cell(argand_tree_frame(tree),preceding,&cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'v');
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,1}) == ARGAND_RESULT_OK);
    const ArgandCellPoint horizontal = {2,0};
    CHECK(hit_is(tree,graph,horizontal,ARGAND_GRAPH_HIT_EDGE,98));
    CHECK(argand_frame_cell(argand_tree_frame(tree),horizontal,&cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == '>');
    edge.directed = false;
    CHECK(argand_graph_view_set(tree,graph,&view) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,7}) == ARGAND_RESULT_OK);
    CHECK(hit_is(tree,graph,preceding,ARGAND_GRAPH_HIT_EDGE,98));
    CHECK(argand_frame_cell(argand_tree_frame(tree),preceding,&cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == '|');
    argand_tree_destroy(tree);
    return 0;
}

/* The 'a's of the label written on row 0. */
static int letters(ArgandTree *tree)
{
    int count = 0;
    for (int32_t x = 0; x < 60; ++x) {
        ArgandCellView cell;
        if (argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, 0}, &cell) == ARGAND_RESULT_OK &&
            cell.glyph.count == 1 && cell.glyph.data[0] == 'a') ++count;
    }
    return count;
}

/* A label's limits are the options': 256 bytes and 24 columns when they say nothing, fewer or more when set. */
static int label_limits(void)
{
    ArgandTree *tree;
    ArgandNodeId graph;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    static char text[300];
    for (size_t i = 0; i < sizeof text; ++i) text[i] = 'a';
    ArgandGraphNode node = {.id = 1, .pinned = true, .position = {0, 0}};
    ArgandGraphLabel label = {.node = 1, .text = {text, 257}};
    ArgandGraphViewOptions options = argand_graph_view_options_default();
    options.data = (ArgandGraphData){.nodes = &node, .node_count = 1};
    options.labels = &label;
    options.label_count = 1;
    const ArgandMountOptions mount = {.enabled = true};
    CHECK(argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph) == ARGAND_RESULT_OUT_OF_RANGE);
    label.text.count = 256;
    CHECK(argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){60, 1}) == ARGAND_RESULT_OK);
    const int stock = letters(tree);
    CHECK(stock > 0 && stock <= ARGAND_GRAPH_MAX_LABEL_COLUMNS);
    options.max_label_columns = 40;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){60, 1}) == ARGAND_RESULT_OK);
    const int wide = letters(tree);
    CHECK(wide > stock && wide <= 40);
    options.max_label_columns = 5;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){60, 1}) == ARGAND_RESULT_OK);
    CHECK(letters(tree) > 0 && letters(tree) <= 5);
    label.text.count = 300;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    options.max_label_bytes = 300;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OK);
    options.max_label_bytes = 299;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    /* More labels than the graph may hold nodes is refused before anything is built. */
    options.max_label_bytes = 0;
    label.text.count = 3;
    options.layout.max_nodes = 1;
    const ArgandGraphLabel two[] = {label, {.node = 2, .text = {text, 1}}};
    options.labels = two;
    options.label_count = 2;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
    return 0;
}

int main(void)
{
    CHECK(loop_direction() == 0);
    CHECK(label_limits() == 0);
    ArgandTree *tree;
    ArgandNodeId graph;
    Heap heap = {0};
    const ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    ArgandGraphViewOptions options = argand_graph_view_options_default();
    options.layout.kind = ARGAND_GRAPH_LAYERED;
    ArgandGraphNode nodes[] = {{.id=17,.pinned=true,.position={.2,.5}},
                               {.id=98,.pinned=true,.position={.8,.5}}};
    ArgandGraphEdge edges[] = {{.id=31,.source=17,.target=98,.directed=true}};
    const ArgandGraphLabel labels[] = {{.node = 17, .text = VIEW("café")}, {98, VIEW("水")}};
    options.data = (ArgandGraphData){.nodes = nodes, .node_count = 2, .edges = edges, .edge_count = 1};
    options.labels = labels;
    options.label_count = 2;
    CHECK(argand_graph_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},
                                  &options, &graph) == ARGAND_RESULT_OK);
    CHECK(hit_is(tree, graph, (ArgandCellPoint){4,2}, ARGAND_GRAPH_HIT_NONE, 0));
    CHECK(argand_tree_publish(tree, (ArgandCellSize){21,5}) == ARGAND_RESULT_OK);
    CHECK(hit_is(tree, graph, (ArgandCellPoint){4,2}, ARGAND_GRAPH_HIT_NODE, 17));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){16,2}, ARGAND_GRAPH_HIT_NODE, 98));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){6,2}, ARGAND_GRAPH_HIT_NODE, 17));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){18,2}, ARGAND_GRAPH_HIT_NODE, 98));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){19,2}, ARGAND_GRAPH_HIT_NODE, 98));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){12,2}, ARGAND_GRAPH_HIT_EDGE, 31));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){12,3}, ARGAND_GRAPH_HIT_NONE, 0));
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){15,2},&cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == '>');

    const ArgandGraphLabel invalid_label = {.node=17,.text=(ArgandByteView){"\xff",1}};
    ArgandGraphViewOptions invalid = options;
    invalid.labels = &invalid_label;
    invalid.label_count = 1;
    const ArgandFrame *frame = argand_tree_frame(tree);
    const size_t old_live = heap.live;
    CHECK(argand_graph_view_set(tree,graph,&invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_frame(tree) == frame && heap.live == old_live);
    heap.reject = heap.calls + 4;
    CHECK(argand_graph_view_set(tree,graph,&options) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_tree_frame(tree) == frame && heap.live == old_live);
    heap.reject = heap.calls + 4;
    CHECK(argand_tree_publish(tree,(ArgandCellSize){11,3}) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_tree_frame(tree) == frame && heap.live == old_live);
    CHECK(hit_is(tree, graph, (ArgandCellPoint){12,2}, ARGAND_GRAPH_HIT_EDGE, 31));
    heap.reject = 0;

    ArgandDispatchResult dispatch;
    ArgandEvent event = {.kind=ARGAND_EVENT_POINTER_DOWN, .at=1,
        .data.pointer={.id=1,.position={12,2},.button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY,.has_position=true,.modifiers=0}};
    CHECK(argand_tree_dispatch(tree, &event,(ArgandByteView){0},NULL,&dispatch) == ARGAND_RESULT_OK);
    CHECK(dispatch.consumed);
    ArgandGraphHit selection;
    CHECK(argand_graph_view_selection(tree, graph, &selection) == ARGAND_RESULT_OK);
    CHECK(selection.kind == ARGAND_GRAPH_HIT_EDGE && selection.id == 31);
    /* A graph view has no overlays: selecting one is refused, and the selection stays as it was. */
    CHECK(argand_graph_view_select(tree, graph, (ArgandGraphHit){.kind=ARGAND_GRAPH_HIT_OVERLAY,.id=31}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_graph_view_selection(tree, graph, &selection) == ARGAND_RESULT_OK && selection.kind == ARGAND_GRAPH_HIT_EDGE && selection.id == 31);
    ArgandEventIntentView intent;
    CHECK(argand_tree_peek_event_intent(tree, &intent));
    CHECK(argand_graph_event_decode(intent, &selection) == ARGAND_RESULT_OK && selection.id == 31);
    argand_tree_pop_intent(tree);

    const ArgandGraphNode reversed[] = {nodes[1], nodes[0]};
    options.data.nodes = reversed;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_selection(tree, graph, &selection) == ARGAND_RESULT_OK && selection.id == 31);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){11,3}) == ARGAND_RESULT_OK);
    CHECK(hit_is(tree, graph, (ArgandCellPoint){2,1}, ARGAND_GRAPH_HIT_NODE, 17));
    CHECK(hit_is(tree, graph, (ArgandCellPoint){8,1}, ARGAND_GRAPH_HIT_NODE, 98));
    CHECK(!argand_tree_peek_event_intent(tree, &intent));

    CHECK(argand_tree_publish(tree,(ArgandCellSize){21,5}) == ARGAND_RESULT_OK);
    options.data.edge_count = 0;
    CHECK(argand_graph_view_set(tree, graph, &options) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_selection(tree, graph, &selection) == ARGAND_RESULT_OK && !selection.id);
    CHECK(hit_is(tree, graph, (ArgandCellPoint){12,2}, ARGAND_GRAPH_HIT_EDGE, 31));
    CHECK(argand_tree_set_focus(tree,(ArgandNodeId){0}) == ARGAND_RESULT_OK);
    event.at = 2;
    event.data.pointer.id = 2;
    CHECK(argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&dispatch) == ARGAND_RESULT_OK);
    CHECK(!dispatch.consumed && !argand_tree_focus(tree).tree);
    CHECK(!argand_tree_peek_event_intent(tree,&intent));
    CHECK(argand_tree_publish(tree, (ArgandCellSize){21,5}) == ARGAND_RESULT_OK);
    CHECK(hit_is(tree, graph, (ArgandCellPoint){12,2}, ARGAND_GRAPH_HIT_NONE, 0));
    CHECK(argand_tree_remove(tree, graph) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_selection(tree, graph, &selection) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    CHECK(heap.live == 0);
    return 0;
}
