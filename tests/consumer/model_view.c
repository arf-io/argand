#include <argand/model_view.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"model view line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define BYTES(text) ((ArgandByteView){text,sizeof(text)-1})

static const ArgandRgba night = {0,0,0,255}, white = {255,255,255,255};

/* A screen-filling quad at view depth `depth`, as two triangles. */
static ArgandSpatialMesh *wall(double depth, const ArgandRgba *vertex_colors, const ArgandRgba *face_colors)
{
    const ArgandSpatialVertex vertices[] = {
        {.position={-9,-9,-depth},.uv={0,0}}, {.position={9,-9,-depth},.uv={1,0}}, {.position={9,9,-depth},.uv={1,1}}, {.position={-9,9,-depth},.uv={0,1}}};
    const ArgandSpatialFace faces[] = {{.indices={0,1,2},.primitive_id=10},{.indices={0,2,3},.primitive_id=11}};
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=vertices,.vertex_count=4,.faces=faces,.face_count=2,.vertex_colors=vertex_colors,.face_colors=face_colors},&mesh));
    return mesh;
}

static const ArgandSpatialRasterOptions view = {
    .projection={.kind=ARGAND_SPATIAL_PERSPECTIVE,.half_width=1,.half_height=1,.near_depth=1,.far_depth=100}, .samples={4,4}, .background={0,0,0,255}};

static ArgandSpatialRasterSample at(const ArgandSpatialRaster *raster, int32_t x, int32_t y)
{
    ArgandSpatialRasterSample sample;
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){x,y},&sample));
    return sample;
}

static void mesh_colors(void)
{
    const ArgandRgba faces[] = {{200,0,0,255},{0,0,200,255}};
    ArgandSpatialMesh *mesh = wall(2,NULL,faces);
    ArgandSpatialMeshData data;
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(data.face_colors && data.face_colors != faces && data.face_colors[1].blue == 200 && !data.vertex_colors);
    ArgandSpatialMeshInstance draw = {.mesh=mesh,.object_id=1,.tint=white};
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&view,&draw,1,&raster));
    CHECK(at(raster,3,3).color.red == 200 && at(raster,3,3).primitive_id == 10);   /* lower right */
    CHECK(at(raster,0,0).color.blue == 200 && at(raster,0,0).primitive_id == 11);  /* upper left */
    argand_spatial_raster_destroy(raster);
    draw.tint = (ArgandRgba){255,255,255,128};
    OK(argand_spatial_rasterize(NULL,&view,&draw,1,&raster));
    CHECK(at(raster,3,3).covered && at(raster,3,3).color.red > 100 && at(raster,3,3).color.red < 200);
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);

    /* Vertex colors interpolate: red on the left edge, blue on the right. */
    const ArgandRgba corners[] = {{255,0,0,255},{0,0,255,255},{0,0,255,255},{255,0,0,255}};
    mesh = wall(9,corners,NULL);
    draw = (ArgandSpatialMeshInstance){.mesh=mesh,.tint=white};
    OK(argand_spatial_rasterize(NULL,&view,&draw,1,&raster));
    const ArgandRgba left = at(raster,0,2).color, right = at(raster,3,2).color;
    CHECK(left.red > right.red && right.blue > left.blue && left.red+left.blue >= 254);
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);

    OK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0 0 0.5 1\nf 1 2 3\n"),&mesh));
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(data.vertex_colors && data.vertex_colors[0].red == 255 && data.vertex_colors[0].green == 0);
    CHECK(data.vertex_colors[1].red == 255 && data.vertex_colors[1].blue == 255);
    CHECK(data.vertex_colors[2].green == 128 && data.vertex_colors[2].blue == 255);
    argand_spatial_mesh_destroy(mesh);
    ArgandSpatialMesh *prior = mesh = NULL;
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0 1 0\n"),&mesh) == ARGAND_RESULT_INVALID_ARGUMENT && mesh == prior);
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0 -1 0 0\n"),&mesh) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"),&mesh));
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(!data.vertex_colors);
    argand_spatial_mesh_destroy(mesh);
}

static void translucent_layers(void)
{
    ArgandSpatialMesh *back = wall(6,NULL,NULL), *glass = wall(3,NULL,NULL), *veil = wall(2,NULL,NULL);
    const ArgandSpatialMeshInstance draws[] = {
        {.mesh=glass,.object_id=2,.owner=22,.tint={0,0,255,128}},
        {.mesh=back,.object_id=1,.owner=11,.tint={255,0,0,255}},
        {.mesh=veil,.object_id=3,.owner=33,.tint={0,255,0,64}}};
    ArgandSpatialRaster *raster;
    ArgandSpatialRasterOptions options = view;
    const ArgandCompositeOptions encoded = {.space=ARGAND_COLOR_SRGB};
    options.composite = &encoded;
    OK(argand_spatial_rasterize(NULL,&options,draws,3,&raster));
    ArgandSpatialRasterSample sample = at(raster,1,1);
    /* Red wall, half blue over it, a quarter green over that; identity is the nearest. */
    CHECK(sample.covered && sample.object_id == 3 && sample.owner == 33 && sample.depth == 2);
    CHECK(abs(sample.color.red-96) <= 2 && abs(sample.color.blue-96) <= 2 && abs(sample.color.green-64) <= 2);
    argand_spatial_raster_destroy(raster);
    options.layers = 1;                 /* Only the nearest translucent layer survives. */
    OK(argand_spatial_rasterize(NULL,&options,draws,3,&raster));
    sample = at(raster,1,1);
    CHECK(sample.object_id == 3 && abs(sample.color.red-191) <= 2 && sample.color.blue <= 2);
    argand_spatial_raster_destroy(raster);
    options.layers = 17;
    ArgandSpatialRaster *prior = raster = NULL;
    CHECK(argand_spatial_rasterize(NULL,&options,draws,3,&raster) == ARGAND_RESULT_INVALID_ARGUMENT && raster == prior);
    argand_spatial_mesh_destroy(back);
    argand_spatial_mesh_destroy(glass);
    argand_spatial_mesh_destroy(veil);
}

static void lines_and_points(void)
{
    ArgandSpatialMesh *back = wall(6,NULL,NULL);
    const ArgandSpatialMeshInstance draw = {.mesh=back,.object_id=1,.tint={40,40,40,255}};
    /* One line in front of the wall across the top row, one behind it. */
    const ArgandVec3 segments[] = {{-3,2.25,-3},{3,2.25,-3}, {-8,-5.25,-7},{8,-5.25,-7}};
    const ArgandRgba ends[] = {{255,0,0,255},{0,0,255,255},white,white};
    const ArgandSpatialLines lines = {.points=segments,.count=4,.colors=ends,.object_id=7,.owner=70};
    const ArgandVec3 spots[] = {{0,0,-2},{0,0,-9}};
    const ArgandSpatialPoints points = {.points=spots,.count=2,.color={0,255,0,255},.object_id=8,.owner=80};
    ArgandSpatialRasterOptions options = view;
    options.lines = &lines;
    options.line_count = 1;
    options.points = &points;
    options.point_count = 1;
    options.samples = (ArgandCellSize){8,8};
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    ArgandSpatialRasterSample sample = at(raster,0,1);
    CHECK(sample.object_id == 7 && sample.owner == 70 && sample.depth == 3 && sample.color.red > 200);
    CHECK(at(raster,7,1).object_id == 7 && at(raster,7,1).color.blue > 200);
    CHECK(at(raster,3,1).color.red > 60 && at(raster,3,1).color.blue > 60);
    for (int32_t x = 0; x < 8; ++x) CHECK(at(raster,x,7).object_id == 1);   /* The far line is hidden. */
    /* The near point lands on the sample nearest the center; the far one is hidden. */
    int lit = 0;
    for (int32_t y = 0; y < 8; ++y) for (int32_t x = 0; x < 8; ++x) lit += at(raster,x,y).object_id == 8;
    CHECK(lit == 1 && at(raster,4,4).object_id == 8 && at(raster,4,4).depth == 2);
    argand_spatial_raster_destroy(raster);

    ArgandSpatialPoints disc = points;
    disc.radius = 2;
    options.points = &disc;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    lit = 0;
    for (int32_t y = 0; y < 8; ++y) for (int32_t x = 0; x < 8; ++x) lit += at(raster,x,y).object_id == 8;
    CHECK(lit == 12);                  /* The sample centers within two samples of (3.5, 3.5). */
    argand_spatial_raster_destroy(raster);

    /* A line on the wall itself needs a bias to win the tie. */
    const ArgandVec3 flush[] = {{-5,0.75,-6},{5,0.75,-6}};
    ArgandSpatialLines on_wall = {.points=flush,.count=2,.color=white,.object_id=9};
    options.lines = &on_wall;
    options.point_count = 0;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    CHECK(at(raster,4,3).object_id == 1);
    argand_spatial_raster_destroy(raster);
    on_wall.depth_bias = .01;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    CHECK(at(raster,4,3).object_id == 9);
    argand_spatial_raster_destroy(raster);

    ArgandSpatialPoints bad = points;
    bad.radius = -1;
    options.points = &bad;
    options.point_count = 1;
    ArgandSpatialRaster *prior = raster = NULL;
    CHECK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster) == ARGAND_RESULT_INVALID_ARGUMENT && raster == prior);
    argand_spatial_mesh_destroy(back);
}

static ArgandResult checker(void *user, const ArgandSpatialFragment *fragment, ArgandRgba *color)
{
    ++*(int *)user;
    if ((fragment->sample.x+fragment->sample.y)%2) color->alpha = 0;
    else *color = (ArgandRgba){9,8,7,255};
    return fragment->kind == ARGAND_SPATIAL_TRIANGLE && fragment->normal.z > .99 ? ARGAND_RESULT_OK :
                                                                               ARGAND_RESULT_INVALID_ARGUMENT;
}

static void light_and_shader(void)
{
    ArgandSpatialMesh *mesh = wall(4,NULL,NULL);
    const ArgandSpatialMeshInstance draw = {.mesh=mesh,.object_id=1,.tint={200,200,200,255}};
    ArgandSpatialRasterOptions options = view;
    ArgandSpatialRaster *raster;
    options.light = (ArgandSpatialLight){.direction={0,0,-1},.ambient=0};    /* Straight at the wall. */
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    CHECK(at(raster,1,1).color.red == 200);
    argand_spatial_raster_destroy(raster);
    options.light = (ArgandSpatialLight){.direction={1,0,0},.ambient=.25};   /* Grazing: ambient only. */
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    const uint8_t dim = at(raster,1,1).color.red;
    CHECK(dim > 90 && dim < 120);
    argand_spatial_raster_destroy(raster);
    options.light.ambient = 2;
    ArgandSpatialRaster *prior = raster = NULL;
    CHECK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster) == ARGAND_RESULT_INVALID_ARGUMENT && raster == prior);

    int calls = 0;
    options.light = (ArgandSpatialLight){.direction={0}};
    options.shade = checker;
    options.shade_user = &calls;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    /* Discarded samples on the shared diagonal are offered the second triangle too. */
    CHECK(calls >= 16 && at(raster,0,0).covered && at(raster,0,0).color.red == 9);
    CHECK(!at(raster,1,0).covered && at(raster,1,0).color.red == 0);
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);
}

static const char cube[] =
    "v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n"
    "v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n"
    "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

static unsigned ink(const ArgandTree *tree, ArgandCellSize size)
{
    unsigned count = 0;
    for (uint32_t y = 0; y < size.rows; ++y) for (uint32_t x = 0; x < size.columns; ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell));
        count += cell.glyph.count > 1;
    }
    return count;
}

static void mounted_view(void)
{
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES(cube),&mesh));
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    const ArgandNodeId root = {0};
    const ArgandCellSize size = {24,12};
    ArgandModelViewOptions options = argand_model_view_options(mesh);
    ArgandNodeId node;
    OK(argand_model_view_mount(tree,root,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&options,&node));
    OK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    const unsigned faces = ink(tree,size);
    CHECK(faces > 40 && faces < 24*12);
    CHECK(!argand_tree_next_update(tree).scheduled);
    bool found;
    ArgandSpatialCellHit hit;
    OK(argand_model_view_hit(tree,node,(ArgandCellPoint){12,6},&found,&hit));
    CHECK(found && hit.sample.object_id == 1 && hit.sample.depth > 0);
    OK(argand_model_view_hit(tree,node,(ArgandCellPoint){0,0},&found,&hit));
    CHECK(!found);
    OK(argand_model_view_hit(tree,node,(ArgandCellPoint){99,0},&found,&hit));
    CHECK(!found);

    /* Wire and point modes draw less ink than faces, and a zero record still paints. */
    options.draw = ARGAND_MODEL_WIRE;
    OK(argand_model_view_set(tree,node,&options));
    OK(argand_tree_publish(tree,size));
    const unsigned wire = ink(tree,size);
    CHECK(wire > 10 && wire < faces);
    options.draw = ARGAND_MODEL_POINTS;
    OK(argand_model_view_set(tree,node,&options));
    OK(argand_tree_publish(tree,size));
    const unsigned dots = ink(tree,size);
    CHECK(dots >= 4 && dots < wire);
    options.draw = ARGAND_MODEL_FACES_AND_WIRE;
    options.wire = (ArgandRgba){255,255,255,255};
    OK(argand_model_view_set(tree,node,&options));
    OK(argand_tree_publish(tree,size));
    CHECK(ink(tree,size) >= faces);
    OK(argand_model_view_set(tree,node,&(ArgandModelViewOptions){.mesh=mesh}));
    OK(argand_tree_publish(tree,size));
    ArgandCellView middle;
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){12,6},&middle));
    CHECK(middle.style.background.alpha == 255);

    /* Turning schedules repaints under full motion only, and changes the frame. */
    options = argand_model_view_options(mesh);
    options.turn_per_second = 1;
    OK(argand_model_view_set(tree,node,&options));
    OK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    const ArgandDeadline next = argand_tree_next_update(tree);
    CHECK(next.scheduled && next.at == ARGAND_FRAME_US);
    OK(argand_model_view_hit(tree,node,(ArgandCellPoint){12,6},&found,&hit));
    const double before = hit.sample.depth;
    OK(argand_tree_tick(tree,700000,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    OK(argand_model_view_hit(tree,node,(ArgandCellPoint){12,6},&found,&hit));
    CHECK(found && fabs(hit.sample.depth-before) > 1e-6);
    OK(argand_tree_tick(tree,800000,ARGAND_MOTION_REDUCED));
    CHECK(!argand_tree_next_update(tree).scheduled);

    options.draw = (ArgandModelDraw)9;
    CHECK(argand_model_view_set(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options = argand_model_view_options(NULL);
    CHECK(argand_model_view_set(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);
}

static void *counting_allocate(void *context, size_t bytes, size_t alignment)
{
    size_t *live = context;
    (void)alignment;
    if (bytes > 100000) return NULL;      /* Refuse the large edge array. */
    *live += bytes;
    return malloc(bytes);
}

static void counting_release(void *context, void *address, size_t bytes, size_t alignment)
{
    size_t *live = context;
    (void)alignment;
    *live -= bytes;
    free(address);
}

/* Defects found in review, each pinned here. */
static void regressions(void)
{
    /* A dissolve draws per sample: a half-covered wall lights about half of them. */
    ArgandSpatialMesh *mesh = wall(4,NULL,NULL);
    ArgandSpatialMeshInstance draw = {.mesh=mesh,.object_id=1,.tint={255,255,255,128}};
    ArgandSpatialRasterOptions options = view;
    options.samples = (ArgandCellSize){16,16};
    ArgandSpatialRaster *raster;
    for (uint64_t seed = 0; seed < 4; ++seed) {
        const ArgandCompositeOptions dissolve = {.blend=ARGAND_BLEND_DISSOLVE,.seed=seed};
        options.composite = &dissolve;
        OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
        int lit = 0;
        for (int32_t y = 0; y < 16; ++y) for (int32_t x = 0; x < 16; ++x) lit += at(raster,x,y).color.red > 127;
        CHECK(lit > 64 && lit < 192);
        argand_spatial_raster_destroy(raster);
    }
    options.composite = NULL;

    /* Equal depth keeps input order: the earlier translucent wall stays over the later opaque one. */
    const ArgandCompositeOptions encoded = {.space=ARGAND_COLOR_SRGB};
    options.composite = &encoded;
    const ArgandSpatialMeshInstance tie[] = {
        {.mesh=mesh,.object_id=1,.tint={255,0,0,128}}, {.mesh=mesh,.object_id=2,.tint={0,0,255,255}}};
    OK(argand_spatial_rasterize(NULL,&options,tie,2,&raster));
    ArgandSpatialRasterSample sample = at(raster,5,5);
    CHECK(sample.object_id == 1 && abs(sample.color.red-128) <= 2 && abs(sample.color.blue-127) <= 2);
    argand_spatial_raster_destroy(raster);
    /* A sample is one color: the mix of a cell's points is refused. */
    const ArgandCompositeOptions by_points = {.method=ARGAND_COMPOSITE_METHOD_SUBCELL};
    options.composite = &by_points;
    CHECK(argand_spatial_rasterize(NULL,&options,tie,2,&raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.composite = NULL;

    /* A transparent line or point still covers its samples, as a transparent triangle does. */
    const ArgandVec3 segment[] = {{-3,0.25,-2},{3,0.25,-2}}, spot[] = {{0,2.4,-3}};
    const ArgandSpatialLines lines = {.points=segment,.count=2,.color={9,9,9,0},.object_id=7};
    const ArgandSpatialPoints points = {.points=spot,.count=1,.color={9,9,9,0},.object_id=8};
    draw.tint = (ArgandRgba){40,40,40,255};
    options.lines = &lines;
    options.line_count = 1;
    options.points = &points;
    options.point_count = 1;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    int line_hits = 0, point_hits = 0;
    for (int32_t y = 0; y < 16; ++y) for (int32_t x = 0; x < 16; ++x) {
        sample = at(raster,x,y);
        line_hits += sample.object_id == 7;
        point_hits += sample.object_id == 8;
        CHECK(sample.color.red == 40);
    }
    CHECK(line_hits >= 8 && point_hits == 1);
    argand_spatial_raster_destroy(raster);

    /* A huge disc is clipped to the raster before it is walked. */
    ArgandSpatialPoints sun = points;
    sun.color = (ArgandRgba){250,0,0,255};
    sun.radius = 1e9;
    options.points = &sun;
    options.line_count = 0;
    OK(argand_spatial_rasterize(NULL,&options,&draw,1,&raster));
    CHECK(at(raster,0,0).object_id == 8 && at(raster,15,15).object_id == 8);
    argand_spatial_raster_destroy(raster);
    options.point_count = 0;

    /* Many screen-filling triangles fall back to the unbinned search with the same result. */
    enum { STACK = 400 };
    ArgandSpatialVertex *vertices = malloc(STACK*3*sizeof(*vertices));
    ArgandSpatialFace *faces = malloc(STACK*sizeof(*faces));
    CHECK(vertices && faces);
    for (uint32_t i = 0; i < STACK; ++i) {
        const double depth = 2+i*.01;
        vertices[i*3] = (ArgandSpatialVertex){.position={-90,-90,-depth},.uv={0,0}};
        vertices[i*3+1] = (ArgandSpatialVertex){.position={90,-90,-depth},.uv={0,0}};
        vertices[i*3+2] = (ArgandSpatialVertex){.position={0,90,-depth},.uv={0,0}};
        faces[i] = (ArgandSpatialFace){.indices={i*3,i*3+1,i*3+2},.primitive_id=i};
    }
    ArgandSpatialMesh *stack;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=vertices,.vertex_count=STACK*3,.faces=faces,.face_count=STACK,.vertex_colors=NULL,.face_colors=NULL},&stack));
    const ArgandSpatialMeshInstance pile = {.mesh=stack,.object_id=3,.tint=white};
    options.samples = (ArgandCellSize){24,24};
    OK(argand_spatial_rasterize(NULL,&options,&pile,1,&raster));
    CHECK(at(raster,12,12).primitive_id == 0 && at(raster,12,12).depth == 2);
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(stack);
    free(vertices);
    free(faces);
    argand_spatial_mesh_destroy(mesh);

    /* Colors counted to 255 are read on that scale for the whole file. */
    ArgandSpatialMeshData data;
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0 255 0 0\nv 1 0 0 1 1 1\nv 0 1 0 0 128 64\nf 1 2 3\n"),&mesh));
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(data.vertex_colors[0].red == 255 && data.vertex_colors[1].red == 1 && data.vertex_colors[2].green == 128);
    argand_spatial_mesh_destroy(mesh);
    ArgandSpatialMesh *prior = mesh = NULL;
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0 256 0 0\n"),&mesh) == ARGAND_RESULT_INVALID_ARGUMENT && mesh == prior);

    /* The model view rejects a bad light when it is set, and a failed mount leaks nothing. */
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES(cube),&mesh));
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    const ArgandNodeId root = {0};
    ArgandNodeId node;
    ArgandModelViewOptions model = argand_model_view_options(mesh);
    OK(argand_model_view_mount(tree,root,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&model,&node));
    model.light.ambient = 2;
    CHECK(argand_model_view_set(tree,node,&model) == ARGAND_RESULT_INVALID_ARGUMENT);
    model = argand_model_view_options(mesh);
    model.custom_camera = true;                      /* A zero camera and projection. */
    CHECK(argand_model_view_set(tree,node,&model) != ARGAND_RESULT_OK);
    OK(argand_tree_publish(tree,(ArgandCellSize){8,4}));
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);

    size_t live = 0;
    const ArgandAllocator counting = {.context=&live,.allocate=counting_allocate,.release=counting_release};
    enum { FACES = 9000 };
    const size_t room = 64+FACES*8;
    char *source = malloc(room);
    CHECK(source);
    size_t length = (size_t)snprintf(source,room,"v 0 0 0 1 0 0\nv 1 0 0 0 1 0\nv 0 1 0 0 0 1\n");
    for (int i = 0; i < FACES; ++i) length += (size_t)snprintf(source+length,room-length,"f 1 2 3\n");
    OK(argand_spatial_mesh_decode_obj(NULL,(ArgandByteView){source,length},&mesh));
    free(source);
    OK(argand_tree_create(&counting,&tree));
    const size_t before = live;
    model = argand_model_view_options(mesh);
    model.draw = ARGAND_MODEL_WIRE;
    CHECK(argand_model_view_mount(tree,root,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&model,&node) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(live == before);
    argand_tree_destroy(tree);
    CHECK(live == 0);
    argand_spatial_mesh_destroy(mesh);
}

/* Fingers on the orbit. */
static bool nobody(ArgandNodeId node) { return !node.tree; }
static bool same(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }
static ArgandTree *held;
static ArgandNodeId globe;
static const ArgandCellSize stage = {40,20};

static void show(ArgandTimeUs now)
{
    OK(argand_tree_tick(held,now,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(held,stage));
}
static ArgandNodeId told(ArgandTimeUs now, ArgandEventKind kind, ArgandPointerId id, int32_t x, int32_t y, ArgandPointerKind what)
{
    const ArgandEvent event = {.kind=kind,.at=now,.data.pointer={.id=id,.position={x,y},.has_position=true,.kind=what,
        .button=kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,.pressed=kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY}};
    ArgandDispatchResult result;
    OK(argand_tree_dispatch(held,&event,(ArgandByteView){0},NULL,&result));
    return argand_tree_capture(held,id);
}
static ArgandNodeId touched(ArgandTimeUs now, ArgandEventKind kind, ArgandPointerId id, int32_t x, int32_t y, ArgandPointerKind what)
{
    const ArgandNodeId captured = told(now,kind,id,x,y,what);
    show(now);
    return captured;
}
static ArgandModelOrbit orbit(void)
{
    ArgandModelOrbit now;
    OK(argand_model_view_orbit(held,globe,&now));
    return now;
}
static bool as_given(void) { const ArgandModelOrbit o = orbit(); return !o.azimuth && !o.elevation && o.zoom == 1; }
/* The column in the middle of what is drawn, and how many cells are. */
static double middle(unsigned *cells)
{
    double sum = 0;
    unsigned count = 0;
    for (int32_t y = 0; y < (int32_t)stage.rows; ++y)
        for (int32_t x = 0; x < (int32_t)stage.columns; ++x) {
            bool found;
            ArgandSpatialCellHit hit;
            OK(argand_model_view_hit(held,globe,(ArgandCellPoint){x,y},&found,&hit));
            if (found) { sum += x; ++count; }
        }
    if (cells) *cells = count;
    return count ? sum/count : -1;
}

static void by_hand(void)
{
    enum { DOWN = ARGAND_EVENT_POINTER_DOWN, MOVE = ARGAND_EVENT_POINTER_MOVE, UP = ARGAND_EVENT_POINTER_UP };
    const ArgandPointerKind finger = ARGAND_POINTER_FINGER, mouse = ARGAND_POINTER_MOUSE;
    const double pi = 3.14159265358979323846;
    /* A small square on the front of a body whose other corner keeps the bounds about the origin. */
    static const char front[] = "v -.2 -.2 1\nv .2 -.2 1\nv .2 .2 1\nv -.2 .2 1\nv 0 0 -1\nv 0 .01 -1\nv .01 0 -1\nf 1 2 3 4\nf 5 6 7\n";
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES(front),&mesh));
    OK(argand_tree_create(NULL,&held));
    ArgandModelViewOptions options = argand_model_view_options(mesh);
    options.azimuth = options.elevation = 0;
    OK(argand_model_view_mount(held,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.hit_testable=true},&options,&globe));
    show(1);

    /* Zero hears nothing. */
    CHECK(nobody(touched(2,DOWN,1,10,10,finger)));
    touched(3,MOVE,1,20,10,finger);
    touched(4,UP,1,20,10,finger);
    CHECK(as_given());

    options.gestures = 15;
    OK(argand_model_view_set(held,globe,&options));
    show(5);
    unsigned still, near;
    const double from = middle(&still);
    CHECK(still && fabs(from-19.5) < 1.5);
    /* A quarter of the width is an eighth of a turn, and what is in front goes with the finger. */
    CHECK(same(touched(10,DOWN,1,10,10,finger),globe));
    touched(11,MOVE,1,14,10,finger);
    CHECK(fabs(orbit().azimuth+pi/10) < 1e-9 && middle(NULL) > from+1);
    touched(12,MOVE,1,20,10,finger);
    CHECK(fabs(orbit().azimuth+pi/4) < 1e-9 && !orbit().elevation);
    touched(13,MOVE,1,20,15,finger);
    CHECK(fabs(orbit().elevation-pi/4) < 1e-9);
    touched(14,UP,1,20,15,finger);
    /* Never over a pole, however far the finger goes, and straight back from it. */
    touched(15,DOWN,1,20,0,finger);
    touched(15,MOVE,1,20,19,finger);
    CHECK(fabs(orbit().elevation-pi/2) < 1e-9);
    touched(16,MOVE,1,20,14,finger);
    CHECK(fabs(orbit().elevation-pi/4) < 1e-9);
    touched(16,MOVE,1,20,0,finger);
    touched(16,UP,1,20,0,finger);
    touched(17,DOWN,1,20,19,finger);
    touched(17,MOVE,1,20,0,finger);
    CHECK(fabs(orbit().elevation+pi/2) < 1e-9);
    touched(17,UP,1,20,0,finger);
    const ArgandModelOrbit left = orbit();
    options.light.ambient = .5;
    OK(argand_model_view_set(held,globe,&options));                 /* other options leave it */
    CHECK(orbit().azimuth == left.azimuth && orbit().elevation == left.elevation);
    show(18);

    /* A long press puts it back, in a program that does nothing else. */
    told(1000000,DOWN,1,10,10,finger);                              /* and no update runs before its time */
    CHECK(argand_tree_next_update(held).scheduled && argand_tree_next_update(held).at == 1500000);
    show(1499999);
    CHECK(argand_tree_next_update(held).scheduled && argand_tree_next_update(held).at == 1500000);
    CHECK(!as_given());
    show(1500000);
    CHECK(as_given());
    touched(1500001,UP,1,10,10,finger);

    /* Two fingers twice as far apart are twice as near; the range ends at eight. */
    touched(2000000,DOWN,1,18,10,finger);
    touched(2000001,DOWN,2,22,10,finger);
    touched(2000002,MOVE,2,26,10,finger);
    CHECK(fabs(orbit().zoom-2) < 1e-9);
    middle(&near);
    CHECK(near > still*2);
    touched(2000003,MOVE,1,0,10,finger);
    touched(2000004,MOVE,2,39,10,finger);
    CHECK(orbit().zoom == 8);
    touched(2000005,UP,1,0,10,finger);
    touched(2000006,UP,2,39,10,finger);

    /* Turned about by two: a quarter clockwise is a quarter turn. */
    OK(argand_model_view_set_orbit(held,globe,&(ArgandModelOrbit){.zoom=1}));
    touched(3000000,DOWN,1,20,10,finger);
    touched(3000001,DOWN,2,30,10,finger);
    touched(3000002,MOVE,2,20,15,finger);
    const double pushed = -5*pi/40;                                 /* The middle went 5 columns left, too. */
    CHECK(fabs(orbit().azimuth-(-pushed-pi/2)) < 1e-9);
    touched(3000003,UP,1,20,10,finger);
    touched(3000004,UP,2,20,15,finger);

    /* The mouse only when it is asked for, and each gesture alone. */
    OK(argand_model_view_set_orbit(held,globe,&(ArgandModelOrbit){.zoom=1}));
    touched(4000000,DOWN,3,10,10,mouse);
    touched(4000001,MOVE,3,20,10,mouse);
    CHECK(!as_given());
    options.gestures = ARGAND_MODEL_GESTURE_TURN;                   /* changed while the button is down */
    OK(argand_model_view_set(held,globe,&options));
    touched(4000002,UP,3,20,10,mouse);
    OK(argand_model_view_set_orbit(held,globe,&(ArgandModelOrbit){.zoom=1}));
    CHECK(nobody(touched(4000003,DOWN,3,10,10,mouse)));
    touched(4000004,UP,3,20,10,mouse);
    CHECK(as_given());
    options.gestures = ARGAND_MODEL_GESTURE_ZOOM;
    OK(argand_model_view_set(held,globe,&options));
    touched(4000005,DOWN,1,10,10,finger);
    touched(4000006,MOVE,1,20,10,finger);
    CHECK(as_given());
    /* Taken away in the middle: the finger is forgotten, and the next one starts anew. */
    options.gestures = 0;
    OK(argand_model_view_set(held,globe,&options));
    touched(4000007,MOVE,1,25,10,finger);
    options.gestures = ARGAND_MODEL_GESTURE_TURN;
    OK(argand_model_view_set(held,globe,&options));
    touched(4000008,UP,1,30,10,finger);
    CHECK(as_given());

    options.custom_camera = true;                                   /* the program's own camera is its own */
    options.camera = (ArgandSpatialCamera){.position={0,0,5},.right={1,0,0},.up={0,1,0},.backward={0,0,1}};
    options.projection = (ArgandSpatialProjection){.kind=ARGAND_SPATIAL_PERSPECTIVE,.half_width=1,.half_height=1,.near_depth=1,.far_depth=100};
    OK(argand_model_view_set(held,globe,&options));
    CHECK(nobody(touched(5000000,DOWN,1,10,10,finger)));
    touched(5000001,UP,1,20,10,finger);

    const ArgandModelOrbit wrong[] = {{0},{.zoom=9},{.zoom=.1},{.zoom=1,.azimuth=NAN},{.zoom=1,.elevation=INFINITY},{.zoom=NAN}};
    for (size_t i = 0; i < sizeof wrong/sizeof wrong[0]; ++i) CHECK(argand_model_view_set_orbit(held,globe,&wrong[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_model_view_orbit(held,globe,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.gestures = 16;
    CHECK(argand_model_view_set(held,globe,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(held);
    argand_spatial_mesh_destroy(mesh);
}

int main(void)
{
    regressions();
    mesh_colors();
    translucent_layers();
    lines_and_points();
    light_and_shader();
    mounted_view();
    by_hand();
    return 0;
}
