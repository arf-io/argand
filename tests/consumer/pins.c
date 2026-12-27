#include <argand/graph_spatial.h>
#include <argand/model_view.h>
#include <argand/pins.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"pins line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define BYTES(text) ((ArgandByteView){text,sizeof(text)-1})

static const ArgandRgba white = {255,255,255,255}, night = {0,0,0,255};
static const ArgandCellSize screen = {60,24};
static const double turn = 6.283185307179586;

/* A box of two by two by two around the middle of the world. */
static ArgandSpatialMesh *body(uint8_t alpha)
{
    ArgandSpatialVertex corners[8];
    for (unsigned i = 0; i < 8; ++i)
        corners[i] = (ArgandSpatialVertex){.position={i&1 ? 1 : -1,i&2 ? 1 : -1,i&4 ? 1 : -1}};
    static const uint32_t quads[6][4] = {{0,1,3,2},{4,5,7,6},{0,1,5,4},{2,3,7,6},{0,2,6,4},{1,3,7,5}};
    ArgandSpatialFace faces[12];
    ArgandRgba colors[12];
    for (unsigned i = 0; i < 6; ++i) {
        faces[2*i] = (ArgandSpatialFace){.indices={quads[i][0],quads[i][1],quads[i][2]},.primitive_id=i+1};
        faces[2*i+1] = (ArgandSpatialFace){.indices={quads[i][0],quads[i][2],quads[i][3]},.primitive_id=i+1};
        colors[2*i] = colors[2*i+1] = (ArgandRgba){200,120,40,alpha};
    }
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=corners,.vertex_count=8,.faces=faces,.face_count=12,.face_colors=colors},&mesh));
    return mesh;
}

static ArgandModelViewOptions looks(const ArgandSpatialMesh *mesh, double azimuth)
{
    return (ArgandModelViewOptions){.mesh=mesh,.background=night,.azimuth=azimuth,.elevation=.3,.distance=6};
}

static ArgandNodeId text(ArgandTree *tree, ArgandNodeId parent, ArgandByteView words)
{
    ArgandNodeId node;
    OK(argand_label_mount(tree,parent,(ArgandMountOptions){0},&(ArgandLabelOptions){.text=words,
                          .style={.width={ARGAND_WIDTH_ONE,ARGAND_WIDTH_TWO},.tab_stop=4,.color={.foreground=white}}},&node));
    return node;
}

static ArgandNodeId pinned(ArgandTree *tree, ArgandNodeId pins, ArgandPin pin, ArgandByteView words)
{
    ArgandNodeId node;
    OK(argand_pin_mount(tree,pins,(ArgandMountOptions){0},&pin,&node));
    text(tree,node,words);
    return node;
}

static ArgandPinReport report(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandPinReport out;
    OK(argand_pin_report(tree,node,&out));
    return out;
}

static bool reads(const ArgandTree *tree, ArgandCellPoint at, const char *words)
{
    for (; *words; ++words, ++at.x) {
        ArgandCellView cell;
        if (argand_frame_cell(argand_tree_frame(tree),at,&cell) != ARGAND_RESULT_OK || cell.glyph.count != 1 || cell.glyph.data[0] != *words) return false;
    }
    return true;
}

static bool crosses(ArgandCellRect a, ArgandCellRect b)
{
    return a.origin.x < b.origin.x+(int32_t)b.size.columns && b.origin.x < a.origin.x+(int32_t)a.size.columns &&
           a.origin.y < b.origin.y+(int32_t)b.size.rows && b.origin.y < a.origin.y+(int32_t)a.size.rows;
}

/* The cell in which a camera on the orbit sees a point, worked out here once more. */
static ArgandCellPoint seen_from(double azimuth, ArgandVec3 p)
{
    const double elevation = .3, distance = 6, slope = tan(.35), aspect = (screen.columns*2.)/(screen.rows*4.);
    const ArgandVec3 back = {sin(azimuth)*cos(elevation),sin(elevation),cos(azimuth)*cos(elevation)};
    const ArgandVec3 right = {cos(azimuth),0,-sin(azimuth)};
    const ArgandVec3 up = {back.y*right.z-back.z*right.y,back.z*right.x-back.x*right.z,back.x*right.y-back.y*right.x};
    const double depth = distance-(p.x*back.x+p.y*back.y+p.z*back.z);
    const double x = (p.x*right.x+p.y*right.y+p.z*right.z)/depth/(slope*aspect), y = (p.x*up.x+p.y*up.y+p.z*up.z)/depth/slope;
    return (ArgandCellPoint){(int32_t)floor((x+1)/2*screen.columns),(int32_t)floor((1-y)/2*screen.rows)};
}

/* A label on the front of the body, seen from eight places around it: it goes where the point is seen, and is away while
 * the body is between. */
static void around(void)
{
    ArgandSpatialMesh *mesh = body(255);
    ArgandTree *tree;
    ArgandNodeId pins, view;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},NULL,&pins));
    ArgandModelViewOptions options = looks(mesh,0);
    OK(argand_model_view_mount(tree,pins,(ArgandMountOptions){0},&options,&view));
    const ArgandVec3 front = {.2,.1,1};
    const ArgandNodeId label = pinned(tree,pins,(ArgandPin){.point=front,.side=ARGAND_PLACE_RIGHT},BYTES("front"));
    const ArgandNodeId through = pinned(tree,pins,(ArgandPin){.point=front,.side=ARGAND_PLACE_ABOVE,.through=true,.rank=-1},BYTES("x"));
    CHECK(report(tree,label).state == ARGAND_PIN_NOWHERE);
    const ArgandPinState expected[8] = {ARGAND_PIN_SHOWN,ARGAND_PIN_SHOWN,ARGAND_PIN_BEHIND,ARGAND_PIN_BEHIND,
                                        ARGAND_PIN_BEHIND,ARGAND_PIN_BEHIND,ARGAND_PIN_BEHIND,ARGAND_PIN_SHOWN};
    for (unsigned place = 0; place < 8; ++place) {
        options.azimuth = turn*place/8;
        OK(argand_model_view_set(tree,view,&options));
        OK(argand_tree_publish(tree,screen));
        const ArgandCellPoint at = seen_from(options.azimuth,front);
        const ArgandPinReport told = report(tree,label);
        CHECK(told.state == expected[place]);
        /* The picture says the same: what it shows in the point's cell is the front, or another face. */
        bool found;
        ArgandSpatialCellHit hit;
        OK(argand_model_view_hit(tree,view,at,&found,&hit));
        CHECK(found && (hit.sample.primitive_id == 2) == (told.state == ARGAND_PIN_SHOWN));
        if (told.state == ARGAND_PIN_SHOWN) {
            CHECK(told.at.origin.x == at.x+1 && told.at.origin.y == at.y && told.at.size.columns == 5 && told.at.size.rows == 1);
            CHECK(told.side == ARGAND_PLACE_RIGHT && reads(tree,told.at.origin,"front"));
        }
        const ArgandPinReport other = report(tree,through);
        CHECK(other.state == ARGAND_PIN_SHOWN && other.at.origin.x == at.x && other.at.origin.y == at.y-1);
        CHECK(reads(tree,other.at.origin,"x"));
    }
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);
}

/* What does not hide: a wire frame, a body one sees through, a point in front of it. */
static void bodies_that_hide_nothing(void)
{
    ArgandSpatialMesh *mesh = body(255), *glass = body(90);
    ArgandTree *tree;
    ArgandNodeId pins, view;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},NULL,&pins));
    ArgandModelViewOptions options = looks(mesh,0);
    OK(argand_model_view_mount(tree,pins,(ArgandMountOptions){0},&options,&view));
    const ArgandNodeId label = pinned(tree,pins,(ArgandPin){.point={0,0,-1}},BYTES("back"));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_BEHIND);
    options.draw = ARGAND_MODEL_WIRE;
    OK(argand_model_view_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_SHOWN);
    options.draw = ARGAND_MODEL_FACES;
    options.mesh = glass;
    OK(argand_model_view_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_SHOWN);
    options.mesh = mesh;
    options.tint = (ArgandRgba){255,255,255,100};
    OK(argand_model_view_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_SHOWN);
    options.tint = white;
    options.orthographic = true;
    OK(argand_model_view_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_BEHIND);
    /* The body moved away from in front of a point of the world, and took a point of its own with it. */
    options.orthographic = false;
    options.custom_camera = true;
    OK(argand_spatial_camera_look_at((ArgandVec3){0,0,8},(ArgandVec3){0,0,0},(ArgandVec3){0,1,0},&options.camera));
    options.projection = (ArgandSpatialProjection){.kind=ARGAND_SPATIAL_PERSPECTIVE,.half_width=1,.half_height=.8,.near_depth=.1,.far_depth=100};
    options.transform = argand_spatial_transform_identity();
    options.transform.translation = (ArgandVec3){4,0,0};
    OK(argand_model_view_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_BEHIND);
    OK(argand_pin_set(tree,label,&(ArgandPin){.point={0,0,-1},.world=true}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_SHOWN && report(tree,label).at.origin.x == 30 && report(tree,label).depth == 9);
    /* Beside the camera, and out of its sight. */
    OK(argand_pin_set(tree,label,&(ArgandPin){.point={0,0,20},.world=true,.through=true}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_OUTSIDE && report(tree,label).depth == 0);
    OK(argand_pin_set(tree,label,&(ArgandPin){.point={0,30,0},.world=true}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_OUTSIDE);
    /* A model view has no nodes. */
    OK(argand_pin_set(tree,label,&(ArgandPin){.node=3}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_NOWHERE);
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(glass);
    argand_spatial_mesh_destroy(mesh);
}

/* Pins of one point take its four sides by rank, and the fifth drops out. */
static void crowd(void)
{
    ArgandSpatialMesh *mesh = body(255);
    ArgandTree *tree;
    ArgandNodeId pins, view, label[6];
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},&(ArgandPinsOptions){0},&pins));
    for (int i = 0; i < 6; ++i)
        label[i] = pinned(tree,pins,(ArgandPin){.point={0,0,1},.rank=i,.over=i == 5},i == 5 ? BYTES("o") : BYTES("label"));
    const ArgandModelViewOptions options = looks(mesh,0);
    OK(argand_model_view_mount(tree,pins,(ArgandMountOptions){0},&options,&view));
    OK(argand_tree_publish(tree,screen));
    const ArgandCellPoint at = seen_from(0,(ArgandVec3){0,0,1});
    CHECK(report(tree,label[5]).state == ARGAND_PIN_SHOWN && report(tree,label[5]).at.origin.x == at.x && report(tree,label[5]).at.origin.y == at.y);
    const ArgandPlaceSide sides[] = {ARGAND_PLACE_BELOW,ARGAND_PLACE_ABOVE,ARGAND_PLACE_RIGHT,ARGAND_PLACE_LEFT};
    for (int i = 0; i < 4; ++i) CHECK(report(tree,label[4-i]).state == ARGAND_PIN_SHOWN && report(tree,label[4-i]).side == sides[i]);
    CHECK(report(tree,label[0]).state == ARGAND_PIN_CROWDED && report(tree,label[0]).at.size.columns == 0);
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < i; ++j)
            CHECK(report(tree,label[j]).state != ARGAND_PIN_SHOWN || !crosses(report(tree,label[i]).at,report(tree,label[j]).at));
    /* The one that dropped out comes first, and another goes. */
    OK(argand_pin_set(tree,label[0],&(ArgandPin){.point={0,0,1},.rank=9}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label[0]).side == ARGAND_PLACE_BELOW && report(tree,label[1]).state == ARGAND_PIN_CROWDED);
    /* With air between them there is no room beside for the marker's neighbors. */
    OK(argand_pins_set(tree,pins,&(ArgandPinsOptions){.gap=1}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label[0]).state == ARGAND_PIN_SHOWN && report(tree,label[5]).state == ARGAND_PIN_SHOWN);
    /* A crowd shows all, the highest rank on top. */
    OK(argand_pins_set(tree,pins,&(ArgandPinsOptions){.crowd=true}));
    OK(argand_tree_publish(tree,screen));
    for (int i = 0; i < 5; ++i) CHECK(report(tree,label[i]).state == ARGAND_PIN_SHOWN && report(tree,label[i]).side == ARGAND_PLACE_BELOW);
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);
}

/* What does not fit is not cut: it is shown when the view has room. */
static void room(void)
{
    ArgandSpatialMesh *mesh = body(255);
    ArgandTree *tree;
    ArgandNodeId pins, view;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},NULL,&pins));
    const ArgandNodeId label = pinned(tree,pins,(ArgandPin){.point={0,0,1}},BYTES("a rather long label"));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_NOWHERE);       /* There is no view yet. */
    const ArgandModelViewOptions options = looks(mesh,0);
    OK(argand_model_view_mount(tree,pins,(ArgandMountOptions){0},&options,&view));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_SHOWN);
    OK(argand_tree_publish(tree,(ArgandCellSize){12,1}));
    CHECK(report(tree,label).state == ARGAND_PIN_CROWDED);
    OK(argand_tree_publish(tree,(ArgandCellSize){0,0}));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_SHOWN);
    OK(argand_tree_remove(tree,view));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).state == ARGAND_PIN_NOWHERE);
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);
}

/* A model that turns takes its label along in the same picture, and rests with it under reduced motion. */
static void turning(void)
{
    ArgandSpatialMesh *mesh = body(255);
    ArgandTree *tree;
    ArgandNodeId pins, view;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},NULL,&pins));
    ArgandModelViewOptions options = looks(mesh,0);
    options.turn_per_second = .5;
    OK(argand_model_view_mount(tree,pins,(ArgandMountOptions){0},&options,&view));
    const ArgandNodeId label = pinned(tree,pins,(ArgandPin){.point={0,0,1},.side=ARGAND_PLACE_RIGHT},BYTES("here"));
    for (unsigned i = 0; i < 9; ++i) {
        OK(argand_tree_tick(tree,i*200000,ARGAND_MOTION_FULL));
        OK(argand_tree_publish(tree,screen));
        const ArgandCellPoint at = seen_from(i*.1,(ArgandVec3){0,0,1});
        const ArgandPinReport told = report(tree,label);
        CHECK(told.state == ARGAND_PIN_SHOWN && told.at.origin.x == at.x+1 && told.at.origin.y == at.y);
        CHECK(reads(tree,told.at.origin,"here"));
    }
    OK(argand_tree_tick(tree,2000000,ARGAND_MOTION_REDUCED));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,label).at.origin.x == seen_from(0,(ArgandVec3){0,0,1}).x+1);
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);
}

static ArgandResult nudge(void *user, const ArgandGraphSceneCardState *state, ArgandGraphSceneCard *card)
{
    if (state->node == *(const uint64_t *)user) card->hidden = true;
    return ARGAND_RESULT_OK;
}

/* Of a graph in space: beside a node's card, at a point off it, behind a card in front, gone with one that is not there. */
static void graph(void)
{
    const ArgandGraphSceneRow row = {.text={"node",4},.color={255,255,255,255}};
    const ArgandGraphSceneCard card = {.rows=&row,.row_count=1,.bordered=true,.fill={20,20,60,255}};
    ArgandGraphSceneNode nodes[] = {
        {.node={.id=1,.position={0,0,0}},.from={-20,0,0},.card=card}, {.node={.id=2,.position={20,0,0}},.from={20,0,0},.card=card},
        {.node={.id=3,.position={0,0,10}},.from={0,0,10},.card=card}};
    uint64_t gone = 9;
    ArgandGraphSceneOptions options = {.nodes=nodes,.node_count=2,.fixed=true,.background=night,.card=nudge,.user=&gone,
        .view={.position={0,0,60},.right={1,0,0},.up={0,1,0},.forward={0,0,-1},.center={60,48},.focal=120,.scale=1,.near_plane=1,.far_plane=500},
        .transition_us=1000000};
    ArgandTree *tree;
    ArgandNodeId pins, view;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},NULL,&pins));
    OK(argand_graph_scene_mount(tree,pins,(ArgandMountOptions){0},&options,&view));
    const ArgandNodeId first = pinned(tree,pins,(ArgandPin){.node=1,.side=ARGAND_PLACE_RIGHT},BYTES("one"));
    const ArgandNodeId second = pinned(tree,pins,(ArgandPin){.node=2},BYTES("two"));
    const ArgandNodeId off = pinned(tree,pins,(ArgandPin){.node=1,.point={0,8,0}},BYTES("off"));
    const ArgandNodeId none = pinned(tree,pins,(ArgandPin){.node=7},BYTES("none"));
    int32_t last = INT32_MIN;
    for (unsigned i = 0; i <= 4; ++i) {
        OK(argand_tree_tick(tree,i*250000,ARGAND_MOTION_FULL));
        OK(argand_tree_publish(tree,screen));
        const ArgandPinReport told = report(tree,first);
        CHECK(told.state == ARGAND_PIN_SHOWN && told.side == ARGAND_PLACE_RIGHT && told.at.origin.x > last && told.depth == 60);
        last = told.at.origin.x;
        /* It stands at the card's right edge, in the picture itself. */
        ArgandGraphSceneHit hit;
        OK(argand_graph_scene_hit(tree,view,(ArgandCellPoint){told.at.origin.x-1,told.at.origin.y},&hit));
        CHECK(hit.kind == ARGAND_GRAPH_HIT_NODE && hit.id == 1);
        OK(argand_graph_scene_hit(tree,view,told.at.origin,&hit));
        CHECK(hit.kind != ARGAND_GRAPH_HIT_NODE);
        CHECK(reads(tree,told.at.origin,"one"));
    }
    const ArgandPinReport below = report(tree,second), high = report(tree,off);
    CHECK(below.state == ARGAND_PIN_SHOWN && below.side == ARGAND_PLACE_BELOW);
    /* Sixteen samples up from the middle, which is four cells, and below that. */
    CHECK(high.state == ARGAND_PIN_SHOWN && high.at.origin.x == 30 && high.at.origin.y == 12-4+1);
    CHECK(report(tree,none).state == ARGAND_PIN_NOWHERE);
    /* A third card comes in front of the first. */
    options.node_count = 3;
    options.transition_us = 0;
    OK(argand_graph_scene_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,first).state == ARGAND_PIN_BEHIND && report(tree,second).state == ARGAND_PIN_SHOWN);
    gone = 3;
    OK(argand_graph_scene_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,first).state == ARGAND_PIN_SHOWN);
    /* The node's own card is not shown: the pin goes by the point. An overlay lies over everything. */
    gone = 1;
    options.node_count = 2;
    OK(argand_graph_scene_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,first).state == ARGAND_PIN_SHOWN && report(tree,first).at.origin.x == 31);
    ArgandGraphSceneCard over = card;
    over.origin = (ArgandCellPoint){28,11};
    options.overlays = &over;
    options.overlay_count = 1;
    OK(argand_graph_scene_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,first).state == ARGAND_PIN_BEHIND);
    /* Out of the camera's sight. */
    options.view.position.x = 500;
    OK(argand_graph_scene_set(tree,view,&options));
    OK(argand_tree_publish(tree,screen));
    CHECK(report(tree,first).state == ARGAND_PIN_OUTSIDE);
    argand_tree_destroy(tree);
}

static void refused(void)
{
    ArgandTree *tree;
    ArgandNodeId pins, node = {0}, label;
    ArgandPinReport told;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_pins_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},NULL,&pins));
    CHECK(argand_pins_mount(tree,pins,(ArgandMountOptions){0},NULL,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},&(ArgandPin){0},&node) != ARGAND_RESULT_OK);
    label = text(tree,pins,BYTES("not a pin"));
    CHECK(argand_pin_mount(tree,label,(ArgandMountOptions){0},&(ArgandPin){0},&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_mount(tree,pins,(ArgandMountOptions){0},NULL,&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_mount(tree,pins,(ArgandMountOptions){0},&(ArgandPin){.point={0,NAN,0}},&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_mount(tree,pins,(ArgandMountOptions){0},&(ArgandPin){.side=(ArgandPlaceSide)4},&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_mount(tree,pins,(ArgandMountOptions){0},&(ArgandPin){.align=(ArgandAlign)3},&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!node.tree);
    OK(argand_pin_mount(tree,pins,(ArgandMountOptions){0},&(ArgandPin){0},&node));
    CHECK(argand_pin_set(tree,node,&(ArgandPin){.point={INFINITY,0,0}}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_set(tree,pins,&(ArgandPin){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pins_set(tree,node,&(ArgandPinsOptions){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pins_set(tree,pins,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_report(tree,label,&told) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pin_report(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* The child that is not a pin fills the node, as the view would. */
    OK(argand_tree_publish(tree,screen));
    CHECK(reads(tree,(ArgandCellPoint){0,0},"not a pin"));
    argand_tree_destroy(tree);
}

int main(void)
{
    around();
    bodies_that_hide_nothing();
    crowd();
    room();
    turning();
    graph();
    refused();
    return EXIT_SUCCESS;
}
