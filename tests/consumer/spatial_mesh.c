#include <argand/spatial_mesh.h>
#include <argand/component.h>

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"spatial mesh line %d: %s\n",__LINE__,#condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define BYTES(value) (ArgandByteView){value,sizeof(value)-1}

static const char model[] =
    "# concave face with relative coordinates and UVs\r\n"
    "mtllib untouched-reference.mtl\n"
    "v -2 -2 -3\nv 2 -2 -3\nv 2 2 -3\nv -0e999 0 -3\nv -2 2 -3\n"
    "vt 0 0\nvt 1 0\nvt 1 1\nvt .5 .5\nvt 0 1\nvn 0 0 1\n"
    "f -5/-5/1 -4/-4/1 -3/-3/1 -2/-2/1 -1/-1/1 # next line optional";

static const ArgandSpatialVertex triangle[] = {
    {.position={-2,-2,-2},.uv={0,0}}, {.position={2,-2,-2},.uv={1,0}}, {.position={0,2,-4},.uv={1,1}}
};
static const ArgandSpatialFace faces[] = {{.indices={0,1,2},.primitive_id=123456}};

static int ownership_and_models(void)
{
    ArgandSpatialVertex mutable_vertices[3];
    memcpy(mutable_vertices,triangle,sizeof(triangle));
    ArgandSpatialMesh *mesh;
    ArgandSpatialMeshData data = {.vertices=mutable_vertices,.vertex_count=3,.faces=faces,.face_count=1};
    OK(argand_spatial_mesh_create(NULL,&data,&mesh));
    mutable_vertices[1].position.x = 100;
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(data.vertices != mutable_vertices && data.vertices[1].position.x == 2);
    CHECK(data.faces[0].primitive_id == 123456);
    const ArgandSpatialFace bad = {.indices={0,1,3},.primitive_id=5};
    data.faces = &bad;
    ArgandSpatialMesh *prior = mesh;
    CHECK(argand_spatial_mesh_create(NULL,&data,&mesh) == ARGAND_RESULT_INVALID_ARGUMENT && mesh == prior);
    argand_spatial_mesh_destroy(mesh);

    OK(argand_spatial_mesh_decode_obj(NULL,BYTES(model),&mesh));
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(data.vertex_count == 5 && data.face_count == 3);
    CHECK(data.vertices[3].position.x == 0 && signbit(data.vertices[3].position.x));
    CHECK(data.vertices[3].uv.x == .5 && data.vertices[3].uv.y == .5);
    double twice_area = 0;
    for (size_t i = 0; i < data.face_count; ++i) {
        const ArgandSpatialFace face = data.faces[i];
        const ArgandVec3 a = data.vertices[face.indices[0]].position;
        const ArgandVec3 b = data.vertices[face.indices[1]].position;
        const ArgandVec3 c = data.vertices[face.indices[2]].position;
        const double area = (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        CHECK(area > 0 && face.primitive_id == i);
        twice_area += area;
    }
    CHECK(twice_area == 24);
    prior = mesh;
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0\nf 1 2 3"),&mesh) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 1e1000 0 0"),&mesh) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("curv 1 2"),&mesh) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    /* Crossing and nonplanar polygons are rejected only on request. */
    const ArgandSpatialObjOptions strict = {.strict_polygons=true};
    CHECK(argand_spatial_mesh_decode_obj_with(NULL,BYTES("v 0 0 0\nv 1 1 0\nv 1 0 0\nv 0 1 0\nf 1 2 3 4"),&strict,&mesh)
          == ARGAND_RESULT_INVALID_ARGUMENT && mesh == prior);
    CHECK(argand_spatial_mesh_decode_obj_with(NULL,BYTES("v 0 0 0\nv 1 0 0\nv 1 1 1\nv 0 1 0\nf 1 2 3 4"),&strict,&mesh)
          == ARGAND_RESULT_INVALID_ARGUMENT && mesh == prior);
    ArgandSpatialMesh *loose;
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0\nv 1 0 0\nv 1 1 1\nv 0 1 0\nf 1 2 3 4"),&loose));
    OK(argand_spatial_mesh_data(loose,&data));
    CHECK(data.vertex_count == 4 && data.face_count == 2);
    argand_spatial_mesh_destroy(loose);
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0\nv 1 1 0\nv 1 0 0\nv 0 1 0\nf 1 2 3 4"),&loose));
    OK(argand_spatial_mesh_data(loose,&data));
    CHECK(data.face_count == 2 && data.faces[0].indices[0] == 0 && data.faces[1].indices[0] == 0);
    argand_spatial_mesh_destroy(loose);
    OK(argand_spatial_mesh_data(mesh,&data));
    const char prefix[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf ";
    char overlong[sizeof(prefix)-1+ARGAND_SPATIAL_OBJ_MAX_NUMBER_BYTES+5];
    size_t length = sizeof(prefix)-1;
    memcpy(overlong,prefix,length);
    memset(overlong+length,'0',ARGAND_SPATIAL_OBJ_MAX_NUMBER_BYTES);
    length += ARGAND_SPATIAL_OBJ_MAX_NUMBER_BYTES;
    memcpy(overlong+length,"1 2 3",5);
    CHECK(argand_spatial_mesh_decode_obj(NULL,(ArgandByteView){overlong,sizeof(overlong)},&mesh)
          == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(mesh == prior);
    argand_spatial_mesh_destroy(mesh);

    const char last_finite[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
                               "vt 1.7976931348623158e308 -1.7976931348623158e308\nf 1/1 2 3";
    OK(argand_spatial_mesh_decode_obj(NULL,BYTES(last_finite),&mesh));
    OK(argand_spatial_mesh_data(mesh,&data));
    CHECK(data.vertices[0].uv.x == DBL_MAX && data.vertices[0].uv.y == -DBL_MAX);
    prior = mesh;
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 1.7976931348623159e308 0 0"),&mesh)
          == ARGAND_RESULT_OUT_OF_RANGE && mesh == prior);
    argand_spatial_mesh_destroy(mesh);
    return 0;
}

/* The first coordinate of a triangle whose first corner's x is number, read with at most most bytes a number. */
static double first_x(const char *number, uint32_t most, ArgandResult *result)
{
    static char text[24576];
    snprintf(text,sizeof text,"v %s 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3",number);
    const ArgandSpatialObjOptions options = {.max_number_bytes=most};
    ArgandSpatialMesh *mesh = NULL;
    ArgandSpatialMeshData data;
    double x = NAN;
    *result = argand_spatial_mesh_decode_obj_with(NULL,(ArgandByteView){text,strlen(text)},&options,&mesh);
    if (*result == ARGAND_RESULT_OK && argand_spatial_mesh_data(mesh,&data) == ARGAND_RESULT_OK) x = data.vertices[0].position.x;
    argand_spatial_mesh_destroy(mesh);
    return x;
}

/* A number's length is a setting (max_number_bytes, zero: 128), and a number of any length rounds to the nearest
 * double, as strtod does. */
static int long_numbers(void)
{
    ArgandResult r;
    CHECK(first_x("1.25",0,&r) == 1.25 && r == ARGAND_RESULT_OK);
    first_x("1.25",3,&r);
    CHECK(r == ARGAND_RESULT_OUT_OF_RANGE);
    static char number[24000];
    /* 0.5 written in 407 bytes: past the stock 128, read once raised. */
    snprintf(number,sizeof number,"0.%0400d5e400",0);
    first_x(number,0,&r);
    CHECK(r == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(first_x(number,500,&r) == 0.5 && r == ARGAND_RESULT_OK);
    /* Halfway between 1 and the next double, which rounds to 1 (even). A 1 nine hundred digits later, past the 800
     * digits read exactly, puts it past halfway; zeros there do not. */
    static const char half[] = "1.00000000000000011102230246251565404236316680908203125";
    snprintf(number,sizeof number,"%s",half);
    CHECK(first_x(number,0,&r) == 1.0 && r == ARGAND_RESULT_OK);
    snprintf(number,sizeof number,"%s%0900d",half,0);
    CHECK(first_x(number,1000,&r) == 1.0 && r == ARGAND_RESULT_OK && strtod(number,NULL) == 1.0);
    snprintf(number,sizeof number,"%s%0900d1",half,0);
    CHECK(first_x(number,1000,&r) == nextafter(1.0,2.0) && r == ARGAND_RESULT_OK && strtod(number,NULL) == nextafter(1.0,2.0));
    /* Digits before the point past the 800 read exactly are powers of ten; very small and very large numbers. */
    snprintf(number,sizeof number,"1%0900de-900",0);
    CHECK(first_x(number,1000,&r) == 1.0 && r == ARGAND_RESULT_OK);
    snprintf(number,sizeof number,"1%0900d",0);
    first_x(number,1000,&r);
    CHECK(r == ARGAND_RESULT_OUT_OF_RANGE);
    snprintf(number,sizeof number,"0.%0900d1e600",0);
    CHECK(first_x(number,1000,&r) == strtod("1e-301",NULL) && r == ARGAND_RESULT_OK);
    snprintf(number,sizeof number,"0.%0900d1e-600",0);
    const double tiny = first_x(number,1000,&r);
    CHECK(tiny == 0.0 && !signbit(tiny) && r == ARGAND_RESULT_OK);
    CHECK(first_x("-4.9406564584124654e-324",0,&r) == -nextafter(0.0,1.0) && r == ARGAND_RESULT_OK);
    /* 1 written with 600 zeros after the point: read exactly, an exponent of -600 alone would have made it zero. */
    snprintf(number,sizeof number,"1.%0600d",0);
    CHECK(first_x(number,1000,&r) == 1.0 && r == ARGAND_RESULT_OK);
    /* An exponent past what is counted is held there, not cut short, so twenty thousand zeros do not cancel it. */
    snprintf(number,sizeof number,"0.%020000d5e200000",0);
    first_x(number,20100,&r);
    CHECK(r == ARGAND_RESULT_OUT_OF_RANGE);
    snprintf(number,sizeof number,"1%020000de-200000",0);
    const double gone = first_x(number,20100,&r);
    CHECK(gone == 0.0 && r == ARGAND_RESULT_OK);
    snprintf(number,sizeof number,"0.%020000d5e20001",0);
    CHECK(first_x(number,20100,&r) == 5.0 && r == ARGAND_RESULT_OK);
    return 0;
}

/* Files as other programs write them: the same two triangles each time. */
static int written_by_other_programs(void)
{
#define CORNERS "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
    static const struct { const char *what, *text; } files[] = {
        {"as it is", CORNERS "f 1 2 3 4\n"},
        {"a byte order mark", "\xef\xbb\xbf" CORNERS "f 1 2 3 4\n"},
        {"a byte order mark before a comment", "\xef\xbb\xbf# made on Windows\r\n" CORNERS "f 1 2 3 4\r\n"},
        {"lines that end in a return alone", "v 0 0 0\rv 1 0 0\rv 1 1 0\rv 0 1 0\rf 1 2 3 4\r"},
        {"a statement carried on", CORNERS "f 1 2 \\\n 3 4\n"},
        {"one carried on right after a number, on Windows", CORNERS "f 1 2\\\r\n3 4\r\n"},
        {"one carried on twice", CORNERS "f 1 \\\n2 \\\n3 4"},
        {"a comment that ends in a backslash", "# C:\\models\\\n" CORNERS "f 1 2 3 4\n"},
        {"loose edges and points", CORNERS "l 1 2 3\np 4\nf 1 2 3 4\n"},
        {"a weight after each corner", "v 0 0 0 1.0\nv 1 0 0 1\nv 1 1 0 2.5\nv 0 1 0 1\nf 1 2 3 4\n"},
        {"how it should be rendered", "mg off\nbevel on\nc_interp off\nd_interp off\nlod 2\nshadow_obj a.obj\ntrace_obj a.obj\n"
                                      "maplib a.map\nusemap off\n" CORNERS "f 1 2 3 4\n"},
    };
#undef CORNERS
    for (size_t i = 0; i < sizeof(files)/sizeof(*files); ++i) {
        ArgandSpatialMesh *mesh = NULL;
        ArgandSpatialMeshData data;
        if (argand_spatial_mesh_decode_obj(NULL,(ArgandByteView){files[i].text,strlen(files[i].text)},&mesh) != ARGAND_RESULT_OK) {
            fprintf(stderr,"spatial mesh: a file with %s was refused\n",files[i].what);
            return 1;
        }
        OK(argand_spatial_mesh_data(mesh,&data));
        const bool same = data.vertex_count == 4 && data.face_count == 2 && !data.vertex_colors &&
                          data.vertices[0].position.x == 0 && data.vertices[1].position.x == 1 &&
                          data.vertices[2].position.x == 1 && data.vertices[2].position.y == 1 &&
                          data.vertices[3].position.x == 0 && data.vertices[3].position.y == 1;
        if (!same) fprintf(stderr,"spatial mesh: a file with %s was not read as it is\n",files[i].what);
        argand_spatial_mesh_destroy(mesh);
        if (!same) return 1;
    }
    /* What is left out would be missed: a curve, a surface, half a colour. */
    ArgandSpatialMesh *none = NULL;
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0\nv 1 0 0\nv 1 1 0\nf 1 2 3\nsurf 0 1 0 1 1 2 3"),&none)
          == ARGAND_RESULT_UNSUPPORTED_CAPABILITY && !none);
    CHECK(argand_spatial_mesh_decode_obj(NULL,BYTES("v 0 0 0 .5 .5\nv 1 0 0\nv 1 1 0\nf 1 2 3"),&none)
          == ARGAND_RESULT_INVALID_ARGUMENT && !none);
    return 0;
}

static const ArgandSpatialRasterOptions options = {
    .projection={.kind=ARGAND_SPATIAL_PERSPECTIVE,.half_width=1,.half_height=1,.near_depth=1,.far_depth=8},
    .samples={3,3}, .background={4,8,16,255}
};
static const ArgandRgba pixels[] = {{0,255,0,255},{1,2,3,255},{100,100,100,255},{240,120,60,255}};
static const ArgandImageView texture = {.pixels=pixels,.size={2,2},.stride=2,.count=4};

static ArgandSpatialMeshInstance instance(const ArgandSpatialMesh *mesh)
{
    return (ArgandSpatialMeshInstance){
        .mesh=mesh, .object_id=71, .owner=81, .tint={255,255,255,255},
        .texture=&texture, .sampling={.filter=ARGAND_IMAGE_NEAREST,.horizontal=ARGAND_PAINT_PAD,.vertical=ARGAND_PAINT_PAD}
    };
}

static int rasterization(void)
{
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=triangle,.vertex_count=3,.faces=faces,.face_count=1},&mesh));
    ArgandSpatialMeshInstance draws[2] = {instance(mesh),instance(mesh)};
    draws[1].object_id = 72;
    draws[1].owner = 82;
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&options,draws,2,&raster));
    ArgandSpatialRasterSample sample;
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){1,1},&sample));
    CHECK(sample.covered && sample.owner == 81 && sample.object_id == 71 && sample.primitive_id == 123456);
    CHECK(sample.depth == 3 && sample.uv.x == .75 && sample.uv.y == .5);
    CHECK(sample.color.red == 240 && sample.color.green == 120 && sample.color.blue == 60);
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){1,0},&sample));
    CHECK(!sample.covered && sample.color.blue == 16 && sample.object_id == 0);

    ArgandSpatialRaster *prior = raster;
    ArgandSpatialRasterOptions budget = options;
    budget.sample_limit = 8;
    CHECK(argand_spatial_rasterize(NULL,&budget,draws,2,&raster) == ARGAND_RESULT_OUT_OF_RANGE && raster == prior);
    budget.sample_limit = 9;
    budget.triangle_limit = 1;
    CHECK(argand_spatial_rasterize(NULL,&budget,draws,2,&raster) == ARGAND_RESULT_OUT_OF_RANGE && raster == prior);
    argand_spatial_raster_destroy(raster);

    ArgandSpatialTransform transform = argand_spatial_transform_identity();
    transform.translation.z = 1;
    draws[1].transform = &transform;
    draws[1].texture = NULL;
    draws[1].tint = (ArgandRgba){40,80,120,255};
    ArgandSpatialCamera camera;
    OK(argand_spatial_camera_look_at((ArgandVec3){0,0,1},(ArgandVec3){0,0,0},(ArgandVec3){0,1,0},&camera));
    budget = options;
    budget.camera = &camera;
    OK(argand_spatial_rasterize(NULL,&budget,draws,2,&raster));
    argand_spatial_mesh_destroy(mesh);
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){1,1},&sample));
    CHECK(sample.object_id == 72 && sample.owner == 82 && sample.depth == 3);
    CHECK(sample.color.blue == 120);
    ArgandFrame *frame;
    OK(argand_spatial_raster_frame(raster,ARGAND_GLYPHS_BRAILLE,NULL,&frame));
    argand_spatial_raster_destroy(raster);
    const ArgandCellSize size = argand_frame_size(frame);
    CHECK(size.columns == 2 && size.rows == 1);
    ArgandCellView cell;
    OK(argand_frame_cell(frame,(ArgandCellPoint){0,0},&cell));
    CHECK(cell.glyph.count && cell.owner == 82);
    argand_frame_destroy(frame);
    return 0;
}

static int closed_clip_contact(void)
{
    const ArgandSpatialVertex contact[] = {
        {.position={0,0,-1},.uv={.25,.75}}, {.position={-1,-1,-.5},.uv={0,0}}, {.position={1,-1,-.5},.uv={1,0}}
    };
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=contact,.vertex_count=3,.faces=faces,.face_count=1},&mesh));
    const ArgandSpatialMeshInstance draw = {.mesh=mesh, .object_id=4, .owner=5};
    ArgandSpatialRasterOptions grid = options;
    grid.projection.kind = ARGAND_SPATIAL_ORTHOGRAPHIC;
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&grid,&draw,1,&raster));
    ArgandSpatialRasterSample sample;
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){1,1},&sample));
    CHECK(sample.covered && sample.depth == 1 && sample.object_id == 4 && sample.owner == 5);
    CHECK(sample.uv.x == .25 && sample.uv.y == .75 && sample.color.blue == grid.background.blue);
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){1,2},&sample));
    CHECK(!sample.covered);
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);
    return 0;
}

static int exact_grid_center(void)
{
    const ArgandSpatialVertex edge[] = {
        {.position={1,-1,-2},.uv={.25,0}}, {.position={2,0,-2},.uv={1,0}}, {.position={1,1,-2},.uv={.25,1}}
    };
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=edge,.vertex_count=3,.faces=faces,.face_count=1},&mesh));
    const ArgandSpatialMeshInstance draw = {.mesh=mesh, .object_id=4, .owner=5};
    ArgandSpatialRasterOptions grid = options;
    grid.samples = (ArgandCellSize){3,1};
    grid.projection.half_width = .75;
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&grid,&draw,1,&raster));
    ArgandSpatialRasterSample sample;
    OK(argand_spatial_raster_sample(raster,(ArgandCellPoint){2,0},&sample));
    CHECK(sample.covered && sample.depth == 2 && sample.uv.x == .25 && sample.uv.y == .5);
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);
    return 0;
}

typedef struct MountedRaster {
    const ArgandSpatialRaster *raster;
    ArgandGlyphStyle mode;
    ArgandNodeId node;
} MountedRaster;

static ArgandResult raster_measure(const void *value, ArgandMeasureContext *context,
                                ArgandConstraints constraints, ArgandCellSize *out)
{
    const MountedRaster *mounted = value;
    ArgandCellSize child;
    const ArgandResult status = argand_measure_child(context,mounted->node,(ArgandConstraints){0},&child);
    *out = (ArgandCellSize){constraints.columns.min,constraints.rows.min};
    return status;
}

static ArgandResult raster_layout(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)size;
    const MountedRaster *mounted = value;
    const ArgandRowSpan span = {.first={1,1},.columns=1};
    return argand_layout_place(context,mounted->node,(ArgandCellRect){{1,0},{3,3}},0,&(ArgandClipMask){.spans=&span,.count=1});
}

static ArgandResult raster_paint(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)size;
    const MountedRaster *mounted = value;
    return argand_spatial_raster_paint(mounted->raster,paint,(ArgandCellPoint){-1,1},mounted->mode);
}

static ArgandResult raster_leaf_measure(const void *value, ArgandMeasureContext *context,
                                     ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)value;
    (void)context;
    *out = (ArgandCellSize){constraints.columns.min,constraints.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult raster_leaf_layout(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)value;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult raster_container_paint(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)value;
    (void)paint;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult translucent_paint(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    ArgandResult status = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},(ArgandRgba){173,82,37,255});
    if (status != ARGAND_RESULT_OK) return status;
    fenv_t saved;
    if (fegetenv(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const int modes[] = {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
    for (unsigned i = 0; i < sizeof(modes)/sizeof(modes[0]); ++i) {
        if (fesetround(modes[i]) || feclearexcept(FE_ALL_EXCEPT) || feraiseexcept(FE_DIVBYZERO)) {
            status = ARGAND_RESULT_OUT_OF_RANGE;
            break;
        }
        const int before = fetestexcept(FE_ALL_EXCEPT);
        status = argand_spatial_raster_paint(value,paint,(ArgandCellPoint){(int32_t)i,0},ARGAND_GLYPHS_CELL);
        if (fegetround() != modes[i] || fetestexcept(FE_ALL_EXCEPT) != before)
            status = ARGAND_RESULT_OUT_OF_RANGE;
        if (status != ARGAND_RESULT_OK) break;
    }
    return fesetenv(&saved) == 0 ? status : ARGAND_RESULT_OUT_OF_RANGE;
}

static int translucent_composition(void)
{
    const ArgandSpatialRasterOptions grid = {
        .projection={.kind=ARGAND_SPATIAL_ORTHOGRAPHIC,.half_width=1,.half_height=1,.near_depth=1,.far_depth=3},.samples={2,4},.background={37,82,173,117}
    };
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&grid,NULL,0,&raster));
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    ArgandNodeId node;
    const ArgandComponentOps ops = {.measure=raster_leaf_measure,.layout=raster_leaf_layout,.paint=translucent_paint};
    OK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,raster,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,1}));
    argand_tree_destroy(tree);
    argand_spatial_raster_destroy(raster);
    return 0;
}

static int mounted_paint_and_hit(void)
{
    const ArgandSpatialVertex vertices[] = {{.position={-4,-4,-2},.uv={0,0}},{.position={4,-4,-2},.uv={1,0}},{.position={0,6,-2},.uv={0,1}}};
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=vertices,.vertex_count=3,.faces=faces,.face_count=1},&mesh));
    const ArgandSpatialRasterOptions grid = {
        .projection={.kind=ARGAND_SPATIAL_ORTHOGRAPHIC,.half_width=1,.half_height=1,.near_depth=1,.far_depth=3},.samples={5,7},.background={14,17,19,255}
    };
    const ArgandSpatialMeshInstance draw = {.mesh=mesh,.object_id=50,.owner=81,.tint={30,80,160,255}};
    ArgandSpatialRaster *raster;
    OK(argand_spatial_rasterize(NULL,&grid,&draw,1,&raster));
    argand_spatial_mesh_destroy(mesh);
    const ArgandCellSize cells = argand_spatial_raster_cell_size(raster);
    CHECK(cells.columns == 3 && cells.rows == 2);
    ArgandSpatialCellHit hit;
    bool found = false;
    OK(argand_spatial_raster_cell_hit(raster,(ArgandCellPoint){2,1},&found,&hit));
    CHECK(found && hit.sample_position.x == 4 && hit.sample_position.y == 5);
    CHECK(hit.sample.object_id == 50 && hit.sample.owner == 81 && hit.sample.primitive_id == 123456);
    CHECK(argand_spatial_raster_cell_hit(raster,(ArgandCellPoint){3,1},&found,&hit) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(found && hit.sample_position.y == 5);
    ArgandSpatialRaster *clear;
    OK(argand_spatial_rasterize(NULL,&grid,NULL,0,&clear));
    OK(argand_spatial_raster_cell_hit(clear,(ArgandCellPoint){0,0},&found,&hit));
    CHECK(!found && hit.sample.object_id == 50);
    argand_spatial_raster_destroy(clear);

    ArgandFrame *direct;
    OK(argand_spatial_raster_frame(raster,ARGAND_GLYPHS_BRAILLE,NULL,&direct));
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    ArgandNodeId parent;
    const ArgandMountOptions passive = {.enabled=true,.focusable=false,.hit_testable=false};
    const ArgandComponentOps layout = {.measure=raster_measure,.layout=raster_layout,.paint=raster_container_paint};
    const ArgandComponentOps paint = {.measure=raster_leaf_measure,.layout=raster_leaf_layout,.paint=raster_paint};
    MountedRaster mounted = {raster,ARGAND_GLYPHS_BRAILLE,{0}};
    OK(argand_tree_mount(tree,(ArgandNodeId){0},&layout,&mounted,passive,&parent));
    OK(argand_tree_mount(tree,parent,&paint,&mounted,passive,&mounted.node));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,3}));
    const ArgandFrame *frame = argand_tree_frame(tree);
    ArgandCellView reference, visible, hidden;
    OK(argand_frame_cell(direct,(ArgandCellPoint){2,0},&reference));
    OK(argand_frame_cell(frame,(ArgandCellPoint){2,1},&visible));
    OK(argand_frame_cell(frame,(ArgandCellPoint){1,1},&hidden));
    CHECK(reference.glyph.count && visible.glyph.count == reference.glyph.count);
    CHECK(memcmp(visible.glyph.data,reference.glyph.data,reference.glyph.count) == 0);
    CHECK(visible.style.foreground.blue == reference.style.foreground.blue);
    CHECK(visible.owner == argand_node_owner(mounted.node) && !hidden.glyph.count);
    mounted.mode = (ArgandGlyphStyle)-1;
    OK(argand_tree_invalidate(tree,mounted.node,ARGAND_INVALIDATE_PAINT));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,3}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_frame(tree) == frame);
    argand_tree_destroy(tree);
    argand_frame_destroy(direct);
    argand_spatial_raster_destroy(raster);
    return 0;
}

typedef struct Allocation {
    void *address;
    size_t bytes, alignment;
} Allocation;
typedef struct Faults {
    Allocation active[16];
    unsigned calls, refuse;
} Faults;

static void *reserve(void *context, size_t bytes, size_t alignment)
{
    Faults *state = context;
    if (++state->calls == state->refuse) return NULL;
    for (unsigned i = 0; i < 16; ++i) {
        if (!state->active[i].address) {
            void *address = malloc(bytes);
            state->active[i] = (Allocation){address,bytes,alignment};
            return address;
        }
    }
    abort();
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    Faults *state = context;
    for (unsigned i = 0; i < 16; ++i) {
        if (state->active[i].address == address) {
            if (state->active[i].bytes != bytes || state->active[i].alignment != alignment) abort();
            state->active[i].address = NULL;
            free(address);
            return;
        }
    }
    abort();
}

static int allocation_rollback(void)
{
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=triangle,.vertex_count=3,.faces=faces,.face_count=1},&mesh));
    const ArgandSpatialMeshInstance draw = instance(mesh);
    for (unsigned fail = 1; fail <= 5; ++fail) {
        Faults state = {.refuse=fail};
        const ArgandAllocator allocator = {.context=&state,.allocate=reserve,.release=release};
        ArgandSpatialMesh *mesh_out = mesh;
        CHECK(argand_spatial_mesh_decode_obj(&allocator,BYTES(model),&mesh_out) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(mesh_out == mesh);
        state.calls = 0;
        ArgandSpatialRaster *raster = NULL;
        CHECK(argand_spatial_rasterize(&allocator,&options,&draw,1,&raster) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!raster);
        for (unsigned i = 0; i < 16; ++i) CHECK(!state.active[i].address);
    }
    argand_spatial_mesh_destroy(mesh);
    return 0;
}

/* A unit square traced by corners points along its edges as one face, read with at most most corners a face: the
 * result, and through faces and area the triangles it was cut into. */
static ArgandResult square_face(size_t corners, uint32_t most, size_t *faces, double *area)
{
    static char text[1 << 16];
    size_t at = 0;
    for (size_t i = 0; i < corners; ++i) {
        const size_t side = corners / 4, edge = i / side;
        const double t = (double)(i % side) / (double)side;
        const double x = edge == 0 ? t : edge == 1 ? 1 : edge == 2 ? 1 - t : 0;
        const double y = edge == 0 ? 0 : edge == 1 ? t : edge == 2 ? 1 : 1 - t;
        at += (size_t)snprintf(text + at,sizeof text - at,"v %.17g %.17g 0\n",x,y);
    }
    at += (size_t)snprintf(text + at,sizeof text - at,"f");
    for (size_t i = 1; i <= corners; ++i) at += (size_t)snprintf(text + at,sizeof text - at," %zu",i);
    CHECK(at + 2 < sizeof text);
    const ArgandSpatialObjOptions options = {.max_face_vertices=most};
    ArgandSpatialMesh *mesh = NULL;
    ArgandSpatialMeshData data;
    const ArgandResult result = argand_spatial_mesh_decode_obj_with(NULL,(ArgandByteView){text,at},&options,&mesh);
    *faces = 0;
    *area = 0;
    if (result == ARGAND_RESULT_OK && argand_spatial_mesh_data(mesh,&data) == ARGAND_RESULT_OK) {
        *faces = data.face_count;
        for (size_t f = 0; f < data.face_count; ++f) {
            const ArgandVec3 p = data.vertices[data.faces[f].indices[0]].position, q = data.vertices[data.faces[f].indices[1]].position,
                             r = data.vertices[data.faces[f].indices[2]].position;
            *area += fabs((q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y)) / 2;
        }
    }
    argand_spatial_mesh_destroy(mesh);
    return result;
}

/* A face's corners are a setting (max_face_vertices, zero: 256): 256 at the stock, one more refused; lowered to three,
 * a square is refused; raised to 1000, a face of 1000 corners is cut into 998 triangles that cover it once. */
static int many_corners(void)
{
    size_t faces;
    double area;
    CHECK(square_face(256,0,&faces,&area) == ARGAND_RESULT_OK && faces == 254 && fabs(area - 1) < 1e-9);
    CHECK(square_face(260,0,&faces,&area) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(square_face(4,3,&faces,&area) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(square_face(4,4,&faces,&area) == ARGAND_RESULT_OK && faces == 2 && fabs(area - 1) < 1e-12);
    CHECK(square_face(1000,1000,&faces,&area) == ARGAND_RESULT_OK && faces == 998 && fabs(area - 1) < 1e-9);
    CHECK(square_face(1000,999,&faces,&area) == ARGAND_RESULT_OUT_OF_RANGE);
    return 0;
}

int main(void)
{
    return ownership_and_models() || written_by_other_programs() || rasterization() || closed_clip_contact() || exact_grid_center() ||
        mounted_paint_and_hit() || translucent_composition() || allocation_rollback() || long_numbers() ||
        many_corners();
}
