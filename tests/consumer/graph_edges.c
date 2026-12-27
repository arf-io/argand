/* Edges that look their own way: color, weight, label and a light that travels along them, and what is refused. */
#include <argand/graph.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VIEW(s) (ArgandByteView){s, sizeof(s) - 1}
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "graph edges line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandRgba red = {255, 0, 0, 255}, white = {255, 255, 255, 255};
static ArgandTree *tree;
static ArgandNodeId graph;
static ArgandCellSize size;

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
    (void)bytes, (void)alignment;
    --heap->live;
    free(pointer);
}

static ArgandCellView cell(int32_t x, int32_t y)
{
    ArgandCellView out;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &out));
    return out;
}

static bool colored(int32_t x, int32_t y, ArgandRgba want)
{
    const ArgandRgba got = cell(x, y).style.foreground;
    return !memcmp(&got, &want, sizeof got);
}

static const char *row(int32_t y)
{
    static char text[512];
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        const ArgandCellView view = cell(x, y);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    while (at && text[at - 1] == ' ') --at;
    text[at] = 0;
    return text;
}

static bool reads(int32_t y, const char *want)
{
    if (!strcmp(row(y), want)) return true;
    fprintf(stderr, "row %d is \"%s\", not \"%s\"\n", y, row(y), want);
    return false;
}

static ArgandGraphHit hit(int32_t x, int32_t y)
{
    ArgandGraphHit out;
    OK(argand_graph_view_hit(tree, graph, (ArgandCellPoint){x, y}, &out));
    return out;
}

static void show(const ArgandGraphViewOptions *options, ArgandCellSize on)
{
    size = on;
    if (graph.tree) OK(argand_graph_view_set(tree, graph, options));
    else {
        OK(argand_tree_create(NULL, &tree));
        OK(argand_graph_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .hit_testable = true}, options, &graph));
    }
    OK(argand_tree_publish(tree, size));
}

static void at(ArgandTimeUs now, ArgandMotionPolicy motion)
{
    OK(argand_tree_tick(tree, now, motion));
    OK(argand_tree_publish(tree, size));
}

static void done(void)
{
    argand_tree_destroy(tree);
    tree = NULL;
    graph = (ArgandNodeId){0};
}

/* Two nodes at the ends of a row of 21 cells: the edge between them has 19. */
static const ArgandGraphNode ends[] = {{.id = 1, .pinned = true, .position = {0, .5}}, {.id = 2, .pinned = true, .position = {1, .5}}};
static const ArgandGraphEdge along[] = {{.id = 7, .source = 1, .target = 2, .directed = true}, {.id = 8, .source = 1, .target = 1}};

static ArgandGraphViewOptions pair(const ArgandGraphEdgeLook *looks, size_t count)
{
    ArgandGraphViewOptions options = argand_graph_view_options_default();
    options.data = (ArgandGraphData){.nodes = ends, .node_count = 2, .edges = along, .edge_count = 1};
    options.edge_looks = looks;
    options.edge_look_count = count;
    return options;
}

static void colors_weights_and_labels(void)
{
    ArgandGraphViewOptions options = pair(NULL, 0);
    show(&options, (ArgandCellSize){21, 3});
    CHECK(reads(1, "@------------------>@") && colored(5, 1, options.edge));
    ArgandGraphEdgeLook look = {.edge = 7, .color = red};
    options = pair(&look, 1);
    show(&options, size);
    CHECK(reads(1, "@------------------>@") && colored(5, 1, red) && !cell(5, 1).letters);
    look.weight = 1.9;
    show(&options, size);
    CHECK(reads(1, "@------------------>@"));
    look = (ArgandGraphEdgeLook){.edge = 7, .weight = 2, .label = VIEW("calls")};
    show(&options, size);
    CHECK(reads(1, "@━━━━━━ calls ━━━━━>@") && colored(3, 1, options.edge) && colored(9, 1, options.edge));
    CHECK(cell(3, 1).letters == ARGAND_LETTERS_BOLD && !cell(9, 1).letters);
    for (int32_t x = 1; x < 20; ++x) CHECK(hit(x, 1).kind == ARGAND_GRAPH_HIT_EDGE && hit(x, 1).id == 7);
    CHECK(hit(0, 1).kind == ARGAND_GRAPH_HIT_NODE);
    /* A chosen edge and its label have the color of what is chosen. */
    OK(argand_graph_view_select(tree, graph, (ArgandGraphHit){ARGAND_GRAPH_HIT_EDGE, 7}));
    OK(argand_tree_publish(tree, size));
    CHECK(colored(3, 1, options.selected) && colored(9, 1, options.selected));
    /* Where box drawing has two columns, the letters alone say it. */
    options.width.ambiguous = ARGAND_WIDTH_TWO;
    show(&options, size);
    CHECK(reads(1, "@------ calls ----->@") && cell(3, 1).letters == ARGAND_LETTERS_BOLD);
    done();
}

/* A label has a place without a node or a node's label in it, or none. */
static void where_labels_go(void)
{
    static const ArgandGraphNode three[] = {{.id = 1, .pinned = true, .position = {0, 0}}, {.id = 2, .pinned = true, .position = {1, 0}},
                                            {.id = 3, .pinned = true, .position = {.5, 0}}};
    const ArgandGraphLabel name = {.node = 3, .text = VIEW("mid")};
    ArgandGraphEdgeLook looks[] = {{.edge = 7, .label = VIEW("ab")}};
    ArgandGraphViewOptions options = pair(looks, 1);
    options.data = (ArgandGraphData){.nodes = three, .node_count = 3, .edges = along, .edge_count = 1};
    options.labels = &name;
    options.label_count = 1;
    show(&options, (ArgandCellSize){25, 1});
    CHECK(reads(0, "@----- ab --@-mid------>@"));        /* A third of the way, where the middle has a node. */
    looks[0].label = VIEW("too long");
    show(&options, size);
    CHECK(reads(0, "@-----------@-mid------>@"));
    /* Two edges on one line: the heavier has the middle, whatever their order. */
    static const ArgandGraphEdge both[] = {{.id = 7, .source = 1, .target = 2}, {.id = 9, .source = 1, .target = 2}};
    ArgandGraphEdgeLook two[] = {{.edge = 7, .label = VIEW("big"), .weight = 3, .color = red}, {.edge = 9, .label = VIEW("sm"), .color = white}};
    options = pair(two, 2);
    options.data = (ArgandGraphData){.nodes = ends, .node_count = 2, .edges = both, .edge_count = 2};
    show(&options, (ArgandCellSize){25, 1});
    CHECK(reads(0, "@━━━━━ sm  big ━━━━━━━━━@"));
    CHECK(hit(12, 0).id == 7 && hit(2, 0).id == 7);
    /* A long one ends in an ellipsis where the limit says so. */
    two[0].label = VIEW("a very long label");
    options.max_label_columns = 6;
    options.edge_look_count = 1;
    show(&options, size);
    CHECK(strstr(row(0), " a ver… "));
    done();

    /* Down a column it stands across the line, without room beside it. */
    static const ArgandGraphNode down[] = {{.id = 1, .pinned = true, .position = {.5, 0}}, {.id = 2, .pinned = true, .position = {.5, 1}}};
    const ArgandGraphEdgeLook look = {.edge = 7, .weight = 2, .label = VIEW("abc")};
    options = pair(&look, 1);
    options.data.nodes = down;
    show(&options, (ArgandCellSize){9, 7});
    CHECK(reads(1, "    ┃") && reads(3, "   abc") && reads(5, "    v"));
    done();
}

static void loops(void)
{
    static const ArgandGraphNode one = {.id = 1, .pinned = true, .position = {.5, .5}};
    const ArgandGraphEdgeLook look = {.edge = 8, .color = red, .pulse_us = 300000, .pulse_color = white};
    ArgandGraphViewOptions options = pair(&look, 1);
    options.data = (ArgandGraphData){.nodes = &one, .node_count = 1, .edges = &along[1], .edge_count = 1};
    show(&options, (ArgandCellSize){7, 7});
    at(1, ARGAND_MOTION_FULL);
    CHECK(cell(2, 3).glyph.data[0] == '*' && colored(2, 2, red));
    at(100001, ARGAND_MOTION_FULL);
    CHECK(cell(2, 2).glyph.data[0] == '*');
    at(200001, ARGAND_MOTION_FULL);
    CHECK(cell(3, 2).glyph.data[0] == '*' && cell(3, 3).glyph.data[0] == '@');
    done();
}

/* The light goes from the source to the target in the time given, over and over, and only then is anything painted. */
static void pulses(void)
{
    ArgandGraphEdgeLook look = {.edge = 7, .color = red, .pulse_us = 1900000, .pulse_color = white};
    ArgandGraphViewOptions options = pair(&look, 1);
    show(&options, (ArgandCellSize){21, 1});
    at(0, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@*----------------->@") && colored(1, 0, white) && colored(2, 0, red));
    at(500000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@-----*------------>@") && colored(6, 0, white));
    const ArgandRgba near = cell(5, 0).style.foreground, far = cell(4, 0).style.foreground;
    CHECK(near.green > far.green && far.green > 0 && colored(3, 0, red) && hit(6, 0).id == 7);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 600000);    /* And not before. */
    at(600000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@------*----------->@"));
    at(1850000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@------------------*@"));
    at(1900000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@*----------------->@"));
    CHECK(argand_tree_next_update(tree).at == 2000000);

    look.pulse_phase = .5;
    show(&options, size);
    at(3800000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@---------*-------->@"));
    look.pulse_color = (ArgandRgba){0};
    show(&options, size);
    CHECK(colored(10, 0, options.selected));                                  /* The stock color of it. */
    /* A program may set the clock before it shows its first frame. */
    done();
    OK(argand_tree_create(NULL, &tree));
    OK(argand_graph_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &options, &graph));
    at(0, ARGAND_MOTION_FULL);
    CHECK(argand_tree_next_update(tree).at == 100000);
    at(100000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@----------*------->@") && argand_tree_next_update(tree).at - 150000 <= 1);
    /* Without motion there is no light, and nothing to wait for. */
    at(3900000, ARGAND_MOTION_REDUCED);
    CHECK(reads(0, "@------------------>@"));
    CHECK(!argand_tree_next_update(tree).scheduled);
    /* Nor between neighbors, who have no cell between them. */
    show(&options, (ArgandCellSize){2, 1});
    at(4000000, ARGAND_MOTION_FULL);
    CHECK(reads(0, "@@"));
    done();
}

static void refused(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context = &heap, .allocate = allocate, .release = release};
    OK(argand_tree_create(&allocator, &tree));
    const ArgandMountOptions mount = {.enabled = true};
    static const struct { ArgandGraphEdgeLook look; ArgandResult result; } bad[] = {
        {{.edge = 0}, ARGAND_RESULT_INVALID_ARGUMENT}, {{.edge = 9}, ARGAND_RESULT_INVALID_ARGUMENT},
        {{.edge = 7, .weight = -1}, ARGAND_RESULT_INVALID_ARGUMENT}, {{.edge = 7, .weight = INFINITY}, ARGAND_RESULT_INVALID_ARGUMENT},
        {{.edge = 7, .pulse_phase = 1.5}, ARGAND_RESULT_INVALID_ARGUMENT}, {{.edge = 7, .label = {NULL, 3}}, ARGAND_RESULT_INVALID_ARGUMENT},
        {{.edge = 7, .label = {"\xff", 1}}, ARGAND_RESULT_INVALID_ARGUMENT},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        const ArgandGraphViewOptions options = pair(&bad[i].look, 1);
        const ArgandResult result = argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph);
        if (result != bad[i].result) fprintf(stderr, "look %zu gave %d\n", i, (int)result);
        CHECK(result == bad[i].result);
    }
    static const ArgandGraphEdgeLook twice[] = {{.edge = 7}, {.edge = 7, .weight = 2}};
    ArgandGraphViewOptions options = pair(twice, 2);
    CHECK(argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph) == ARGAND_RESULT_INVALID_ARGUMENT);
    options = pair(NULL, 1);
    CHECK(argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandGraphEdgeLook look = {.edge = 7, .label = VIEW("a name"), .weight = 4};
    options = pair(&look, 1);
    options.max_label_bytes = 3;
    CHECK(argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph) == ARGAND_RESULT_OUT_OF_RANGE);
    options.max_label_bytes = 0;
    const size_t before = heap.live;
    ArgandResult result = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 1; result != ARGAND_RESULT_OK; ++i) {
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && heap.live == before && i < 200);
        heap.reject = heap.calls + i;
        result = argand_graph_view_mount(tree, (ArgandNodeId){0}, mount, &options, &graph);
    }
    heap.reject = 0;
    size = (ArgandCellSize){21, 1};
    OK(argand_tree_publish(tree, size));
    CHECK(strstr(row(0), " a name "));
    done();
    CHECK(!heap.live);
}

int main(void)
{
    colors_weights_and_labels();
    where_labels_go();
    loops();
    pulses();
    refused();
    return 0;
}
