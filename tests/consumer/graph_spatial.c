#include <argand/graph_spatial.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"graph spatial line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static bool same(ArgandVec3 a, ArgandVec3 b) { return !memcmp(&a,&b,sizeof(a)); }
static bool near(double a, double b) { return fabs(a-b) < 1e-9; }

static ArgandGraphSpatialPlacement placed[16];

static ArgandResult lay(const ArgandGraphSpatialNode *nodes, size_t n, const ArgandGraphSpatialEdge *edges, size_t m,
                        ArgandGraphSpatialLayoutOptions options, ArgandGraphSpatialSummary *summary)
{
    const ArgandGraphSpatialData data = {.nodes=nodes,.node_count=n,.edges=edges,.edge_count=m};
    return argand_graph_spatial_layout(NULL,&data,&options,placed,summary);
}

/* Two linked nodes: ranks 0 and 1 a layer gap plus a node height apart,
 * staggered in depth, centred on the origin. */
static void packed_chain(void)
{
    const ArgandGraphSpatialNode nodes[] = {{.id=2,.pinned=false,.position={0},.width=0,.height=0},{.id=1,.pinned=false,.position={0},.width=0,.height=0}};
    const ArgandGraphSpatialEdge edges[] = {{.source=1,.target=2,.weight=0}};
    ArgandGraphSpatialSummary summary;
    OK(lay(nodes,2,edges,1,(ArgandGraphSpatialLayoutOptions){0},&summary));
    CHECK(placed[0].id == 2 && placed[1].id == 1);
    CHECK(same(placed[1].position,(ArgandVec3){0,10,2}) && same(placed[0].position,(ArgandVec3){0,-10,-2}));
    CHECK(placed[1].rank == 0 && placed[0].rank == 1 && summary.ranks == 2 && summary.components == 1);
    CHECK(summary.groups == 2 && !summary.cycle_nodes);
    ArgandGraphSpatialLayoutOptions across = {.axis = ARGAND_GRAPH_SPATIAL_ACROSS};
    OK(lay(nodes,2,edges,1,across,NULL));
    CHECK(same(placed[1].position,(ArgandVec3){-10,0,2}));
    ArgandGraphSpatialLayoutOptions flat = {.flat = true};
    OK(lay(nodes,2,edges,1,flat,NULL));
    CHECK(placed[0].position.z == 0 && placed[1].position.z == 0);
}

/* A cycle shares one rank; a self loop counts as a cycle; components pack. */
static void packed_groups(void)
{
    const ArgandGraphSpatialNode nodes[] = {{.id=1,.pinned=false,.position={0},.width=0,.height=0},{.id=2,.pinned=false,.position={0},.width=0,.height=0},{.id=3,.pinned=false,.position={0},.width=0,.height=0},{.id=10,.pinned=false,.position={0},.width=0,.height=0}};
    const ArgandGraphSpatialEdge edges[] = {{.source=1,.target=2,.weight=0},{.source=2,.target=1,.weight=0},{.source=2,.target=3,.weight=0},{.source=10,.target=10,.weight=0}};
    ArgandGraphSpatialSummary summary;
    OK(lay(nodes,4,edges,4,(ArgandGraphSpatialLayoutOptions){0},&summary));
    CHECK(placed[0].rank == 0 && placed[1].rank == 0 && placed[2].rank == 1);
    CHECK(placed[0].group == placed[1].group && placed[2].group != placed[0].group);
    CHECK(summary.cycle_nodes == 3 && summary.components == 2);
    CHECK(placed[3].component != placed[0].component && placed[3].position.x > placed[2].position.x);
}

/* Input order does not matter to the packed layout, and the result is
 * the same on every run. */
static void packed_deterministic(void)
{
    ArgandGraphSpatialNode nodes[] = {{.id=1,.pinned=false,.position={0},.width=0,.height=0},{.id=2,.pinned=false,.position={0},.width=0,.height=0},{.id=3,.pinned=false,.position={0},.width=0,.height=0},{.id=12,.pinned=false,.position={0},.width=0,.height=0}};
    const ArgandGraphSpatialEdge edges[] = {{.source=1,.target=2,.weight=0},{.source=1,.target=3,.weight=2},{.source=3,.target=12,.weight=0}};
    const ArgandGraphSpatialLayoutOptions force = {.mode = ARGAND_GRAPH_SPATIAL_FORCE, .packed = {.seed = 77}};
    OK(lay(nodes,4,edges,3,force,NULL));
    ArgandGraphSpatialPlacement first[4];
    memcpy(first,placed,sizeof(first));
    OK(lay(nodes,4,edges,3,force,NULL));
    CHECK(!memcmp(first,placed,sizeof(first)));
    const ArgandGraphSpatialNode reversed[] = {nodes[3],nodes[2],nodes[1],nodes[0]};
    OK(lay(reversed,4,edges,3,force,NULL));
    for (int i = 0; i < 4; i++) CHECK(placed[3-i].id == first[i].id && same(placed[3-i].position,first[i].position));
    ArgandGraphSpatialLayoutOptions other = force;
    other.packed.seed = 78;
    OK(lay(nodes,4,edges,3,other,NULL));
    CHECK(!same(placed[0].position,first[0].position));
}

/* Pinned nodes stay exactly where they are put, in every mode. */
static void pins(void)
{
    const ArgandGraphSpatialNode nodes[] = {{.id=1,.pinned=true,.position={5,-7,3},.width=0,.height=0},{.id=2,.pinned=false,.position={0},.width=0,.height=0},{.id=3,.pinned=false,.position={0},.width=0,.height=0}};
    const ArgandGraphSpatialEdge edges[] = {{.source=1,.target=2,.weight=0},{.source=2,.target=3,.weight=0}};
    for (int kind = ARGAND_GRAPH_SPATIAL_PACKED; kind <= ARGAND_GRAPH_SPATIAL_GRID; kind++)
        for (int mode = ARGAND_GRAPH_SPATIAL_LAYERED; mode <= ARGAND_GRAPH_SPATIAL_RADIAL; mode++) {
            const ArgandGraphSpatialLayoutOptions options = {.kind = (ArgandGraphSpatialKind)kind,
                                                             .mode = (ArgandGraphSpatialMode)mode};
            OK(lay(nodes,3,edges,2,options,NULL));
            CHECK(same(placed[0].position,(ArgandVec3){5,-7,3}));
        }
}

/* Grid: columns in input order on the pitch, odd ranks staggered, the
 * pitch raised by the widest node, cycle members on rank 1. */
static void grid(void)
{
    const ArgandGraphSpatialNode nodes[] = {{.id=9,.pinned=false,.position={0},.width=0,.height=0},{.id=4,.pinned=false,.position={0},.width=0,.height=0},{.id=5,.pinned=false,.position={0},.width=0,.height=0},{.id=6,.pinned=false,.position={0},.width=50,.height=0}};
    const ArgandGraphSpatialEdge edges[] = {{.source=9,.target=4,.weight=0},{.source=9,.target=5,.weight=0},{.source=6,.target=6,.weight=0}};
    const ArgandGraphSpatialLayoutOptions options = {.kind = ARGAND_GRAPH_SPATIAL_GRID,
                                                     .grid = {.spacing = 10, .origin = {0,12,0}}};
    ArgandGraphSpatialSummary summary;
    OK(lay(nodes,4,edges,3,options,&summary));
    CHECK(summary.cycle_nodes == 1 && summary.ranks == 2);
    CHECK(same(placed[0].position,(ArgandVec3){0,12+6.5*.5,0}));
    CHECK(near(placed[1].position.x,-50) && near(placed[2].position.x,0) && near(placed[3].position.x,50));
    CHECK(near(placed[1].position.y,12-6.5*.5) && near(placed[1].position.z,2));
}

static ArgandResult place_line(void *user, const ArgandGraphSpatialData *data, ArgandGraphSpatialPlacement *out)
{
    CHECK(user == (void *)&placed);
    for (size_t i = 0; i < data->node_count; i++)
        out[i] = (ArgandGraphSpatialPlacement){.id=data->nodes[i].id,.position={(double)i,0,0},.rank=0,.component=0,.group=0};
    return ARGAND_RESULT_OK;
}

static double counted_hypot(void *user, double x, double y, double z)
{
    ++*(int *)user;
    return sqrt(x*x+y*y+z*z);
}

static void callbacks(void)
{
    const ArgandGraphSpatialNode nodes[] = {{.id=1,.pinned=false,.position={0},.width=0,.height=0},{.id=2,.pinned=false,.position={0},.width=0,.height=0}};
    const ArgandGraphSpatialLayoutOptions custom = {.kind = ARGAND_GRAPH_SPATIAL_CALLBACK, .place = place_line,
                                                    .place_user = &placed};
    OK(lay(nodes,2,NULL,0,custom,NULL));
    CHECK(same(placed[1].position,(ArgandVec3){1,0,0}));
    int calls = 0;
    const ArgandGraphSpatialLayoutOptions force = {.mode = ARGAND_GRAPH_SPATIAL_FORCE,
        .packed = {.iterations = 3}, .math = {.length = counted_hypot, .user = &calls}};
    OK(lay(nodes,2,NULL,0,force,NULL));
    CHECK(calls == 3);
}

static void rejected(void)
{
    const ArgandGraphSpatialNode nodes[] = {{.id=1,.pinned=false,.position={0},.width=0,.height=0},{.id=1,.pinned=false,.position={0},.width=0,.height=0}};
    const ArgandGraphSpatialEdge missing[] = {{.source=1,.target=3,.weight=0}}, heavy[] = {{.source=1,.target=1,.weight=101}};
    ArgandGraphSpatialPlacement before = placed[0];
    CHECK(lay(nodes,2,NULL,0,(ArgandGraphSpatialLayoutOptions){0},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(lay(nodes,1,missing,1,(ArgandGraphSpatialLayoutOptions){0},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(lay(nodes,1,heavy,1,(ArgandGraphSpatialLayoutOptions){0},NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(lay(nodes,1,NULL,0,(ArgandGraphSpatialLayoutOptions){.packed = {.iterations = 801}},NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(lay(nodes,1,NULL,0,(ArgandGraphSpatialLayoutOptions){.packed = {.exact = true}},NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(lay(nodes,1,NULL,0,(ArgandGraphSpatialLayoutOptions){.kind = ARGAND_GRAPH_SPATIAL_CALLBACK},NULL) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(lay(nodes,1,NULL,0,(ArgandGraphSpatialLayoutOptions){.kind = ARGAND_GRAPH_SPATIAL_GRID,
          .grid = {.spacing = 200}},NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!memcmp(&before,&placed[0],sizeof(before)));
    ArgandGraphSpatialSummary summary = {.ranks=1,.components=1,.groups=1,.cycle_nodes=1};
    OK(lay(nodes,0,NULL,0,(ArgandGraphSpatialLayoutOptions){0},&summary));
    CHECK(!summary.ranks && !summary.components);
}

/* The limits are the layout options': 512 nodes and 4096 edges when they say nothing, fewer or more when set. */
static void limits(void)
{
    enum { MANY = 600 };
    static ArgandGraphSpatialNode many[MANY];
    static ArgandGraphSpatialEdge chain[MANY];
    static ArgandGraphSpatialPlacement out[MANY];
    for (size_t i = 0; i < MANY; i++) {
        many[i] = (ArgandGraphSpatialNode){.id = i + 1};
        chain[i] = (ArgandGraphSpatialEdge){.source = i + 1, .target = i + 2 <= MANY ? i + 2 : 1, .weight = 1};
    }
    ArgandGraphSpatialData data = {.nodes = many, .node_count = ARGAND_GRAPH_SPATIAL_MAX_NODES};
    ArgandGraphSpatialLayoutOptions options = {0};
    OK(argand_graph_spatial_layout(NULL, &data, &options, out, NULL));
    data.node_count++;
    CHECK(argand_graph_spatial_layout(NULL, &data, &options, out, NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    data = (ArgandGraphSpatialData){.nodes = many, .node_count = MANY, .edges = chain, .edge_count = MANY - 1};
    options.max_nodes = MANY;
    OK(argand_graph_spatial_layout(NULL, &data, &options, out, NULL));
    bool last = false;
    for (size_t i = 0; i < MANY; i++) last = last || out[i].id == MANY;
    CHECK(last);
    options.max_edges = MANY - 2;
    CHECK(argand_graph_spatial_layout(NULL, &data, &options, out, NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    options = (ArgandGraphSpatialLayoutOptions){.max_nodes = 2};
    data = (ArgandGraphSpatialData){.nodes = many, .node_count = 3};
    CHECK(argand_graph_spatial_layout(NULL, &data, &options, out, NULL) == ARGAND_RESULT_OUT_OF_RANGE);
}

int main(void)
{
    packed_chain();
    packed_groups();
    packed_deterministic();
    pins();
    grid();
    callbacks();
    rejected();
    limits();
    puts("graph spatial ok");
    return 0;
}
