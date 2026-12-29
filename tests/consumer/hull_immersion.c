#include <argand/simulation.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "simulation_worker.h"

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"hull immersion line %d: %s\n",__LINE__,#test); return 1; \
} } while (0)
#define OK(call) CHECK((call)==ARGAND_RESULT_OK)

static const ArgandVec3 cube[] = {
    {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
    {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}
};
static const ArgandHullTriangle cube_faces[] = {
    {.indices={0,2,1}},{.indices={0,3,2}},{.indices={4,5,6}},{.indices={4,6,7}},{.indices={0,1,5}},{.indices={0,5,4}},
    {.indices={3,7,6}},{.indices={3,6,2}},{.indices={0,4,7}},{.indices={0,7,3}},{.indices={1,2,6}},{.indices={1,6,5}}
};
static const ArgandHullGeometry box = {.vertices=cube,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
static const ArgandFloatingBody still = {.mass=3,.principal_inertia={2,2,2}};

static bool close_value(double a, double b)
{
    return fabs(a-b)<=3e-12*fmax(1,fabs(b));
}

static bool close_point(ArgandVec3 a, ArgandVec3 b)
{
    return close_value(a.x,b.x) && close_value(a.y,b.y) && close_value(a.z,b.z);
}

static int planes(void)
{
    ArgandHull *hull;
    OK(argand_hull_create(NULL,&box,&hull));
    ArgandWaterPlane plane = {.point={0,0,0},.normal={0,1,0}};
    ArgandHullImmersion wet;
    for (int height=-2;height<=2;++height) {
        plane.point.y = height;
        OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
        CHECK(wet.full_volume==8 && wet.displaced_volume==4*fmin(2,fmax(0,height+1)));
        CHECK(close_point(wet.center,(ArgandVec3){0,height==0 ? -.5 : 0,0}));
    }

    plane = (ArgandWaterPlane){.point={0,.25,0},.normal={-.125,1,.125}};
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    CHECK(close_value(wet.displaced_volume,5));
    CHECK(close_point(wet.center,(ArgandVec3){1.0/30,-89.0/240,-1.0/30}));
    ArgandBuoyancy force;
    OK(argand_hull_buoyancy(&wet,&still,1,10,&force));
    CHECK(close_point(force.lift,(ArgandVec3){0,50,0}));
    CHECK(close_point(force.weight,(ArgandVec3){0,-30,0}));
    CHECK(close_point(force.force,(ArgandVec3){0,20,0}));
    CHECK(close_point(force.torque,(ArgandVec3){5.0/3,0,5.0/3}));
    /* Positive normal scaling, including a subnormal normal, preserves the cut. */
    plane.normal = (ArgandVec3){-0x1p-1074,0x1p-1071,0x1p-1074};
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    CHECK(close_value(wet.displaced_volume,5));
    CHECK(close_point(wet.center,(ArgandVec3){1.0/30,-89.0/240,-1.0/30}));

    ArgandFloatingBody translated = still;
    translated.position = (ArgandVec3){8,9,10};
    translated.rotation_axis = (ArgandVec3){0,0,1};
    translated.rotation_radians = acos(0.0);
    ArgandSpatialTransform pose;
    ArgandVec3 origin;
    OK(argand_floating_body_transform(&translated,&pose));
    OK(argand_spatial_transform_point(&pose,(ArgandVec3){0},&origin));
    CHECK(close_point(origin,translated.position));
    plane = (ArgandWaterPlane){.point=translated.position,.normal={0,1,0}};
    OK(argand_hull_immerse_plane(hull,&translated,&plane,&wet));
    CHECK(close_value(wet.displaced_volume,4));
    CHECK(close_point(wet.center,(ArgandVec3){8,8.5,10}));
    CHECK(close_point(wet.center_offset,(ArgandVec3){0,-.5,0}));
    plane.point.y -= 2;
    OK(argand_hull_immerse_plane(hull,&translated,&plane,&wet));
    OK(argand_hull_buoyancy(&wet,&translated,1,10,&force));
    CHECK(wet.displaced_volume==0 && close_point(force.force,(ArgandVec3){0,-30,0}));
    CHECK(close_point(force.torque,(ArgandVec3){0}));
    argand_hull_destroy(hull);
    return 0;
}

static int tetrahedron(void)
{
    const ArgandVec3 vertices[] = {{0,0,0},{1,0,0},{0,1,0},{0,0,1}};
    const ArgandHullTriangle faces[] = {{.indices={0,2,1}},{.indices={0,1,3}},{.indices={0,3,2}},{.indices={1,2,3}}};
    const ArgandHullGeometry geometry = {.vertices=vertices,.vertex_count=4,.triangles=faces,.triangle_count=4};
    ArgandHull *hull;
    OK(argand_hull_create(NULL,&geometry,&hull));
    ArgandHullImmersion wet;
    const ArgandWaterPlane surface = {.point={0,.5,0},.normal={0,1,0}};
    OK(argand_hull_immerse_plane(hull,&still,&surface,&wet));
    CHECK(wet.full_volume==1.0/6 && close_value(wet.displaced_volume,7.0/48));
    CHECK(close_point(wet.center,(ArgandVec3){15.0/56,11.0/56,15.0/56}));
    argand_hull_destroy(hull);

    /* The thin body would collapse if each vertex were translated first. */
    ArgandVec3 thin[8];
    for (size_t i=0;i<8;++i) thin[i] = (ArgandVec3){cube[i].x,cube[i].y*0x1p-40,cube[i].z};
    const ArgandHullGeometry sheet = {.vertices=thin,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
    OK(argand_hull_create(NULL,&sheet,&hull));
    ArgandFloatingBody body = still;
    body.position.y = 999999;
    const ArgandWaterPlane level = {.point={0,999999,0},.normal={0,1,0}};
    OK(argand_hull_immerse_plane(hull,&body,&level,&wet));
    CHECK(wet.full_volume==0x1p-37 && wet.displaced_volume==0x1p-38);
    CHECK(wet.center.y==body.position.y && wet.center_offset.y==-0x1p-41);
    argand_hull_destroy(hull);

    /* The cut lies between adjacent authored coordinates in the local mesh. */
    for (size_t i=0;i<8;++i)
        thin[i].y = cube[i].y<0 ? nextafter(1e6,0) : 1e6;
    OK(argand_hull_create(NULL,&sheet,&hull));
    body.position.y = -1e6;
    const ArgandWaterPlane between = {.point={0,-0x1p-34,0},.normal={0,1,0}};
    OK(argand_hull_immerse_plane(hull,&body,&between,&wet));
    CHECK(wet.full_volume==0x1p-31 && wet.displaced_volume==0x1p-32);
    CHECK(wet.center.y==-3*0x1p-35);
    argand_hull_destroy(hull);
    return 0;
}

static int water_patches(void)
{
    ArgandVec3 points[8];
    for (size_t i=0;i<8;++i)
        points[i] = (ArgandVec3){(cube[i].x+1)/2,(cube[i].y+1)/2,(cube[i].z+1)/2};
    const ArgandHullGeometry unit = {.vertices=points,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
    ArgandHull *hull;
    OK(argand_hull_create(NULL,&unit,&hull));
    /* Projected diagonal partitions the field y=min(x,z). */
    ArgandWaterTriangle water[] = {{.vertices={{0,0,0},{1,0,0},{1,1,1}}},
                                   {.vertices={{0,0,0},{0,0,1},{1,1,1}}}};
    ArgandHullImmersion wet;
    OK(argand_hull_immerse_water(hull,&still,water,2,&wet));
    CHECK(wet.full_volume==1 && close_value(wet.displaced_volume,1.0/3));
    CHECK(close_point(wet.center,(ArgandVec3){.625,.25,.625}));
    OK(argand_hull_immerse_water(hull,&still,water,1,&wet));
    CHECK(close_value(wet.displaced_volume,1.0/6));
    CHECK(close_point(wet.center,(ArgandVec3){.75,.25,.5}));
    for (unsigned i=0;i<2;++i)
        for (unsigned j=0;j<3;++j) water[i].vertices[j].y = .5;
    OK(argand_hull_immerse_water(hull,&still,water,2,&wet));
    CHECK(close_value(wet.displaced_volume,.5));
    CHECK(close_point(wet.center,(ArgandVec3){.5,.25,.5}));
    OK(argand_hull_immerse_water(hull,&still,NULL,0,&wet));
    CHECK(wet.full_volume==1 && wet.displaced_volume==0 && close_point(wet.center,(ArgandVec3){0}));
    /* Any number of triangles: the half-filled cube under 2, 8 and 1152 of them is the same to the last bit, and one
     * of them given twice is refused wherever it is. */
    enum { SIDE = 24 };
    static ArgandWaterTriangle fine[2*SIDE*SIDE+1];
    for (int side=1;side<=SIDE;side*=side==2 ? 12 : 2) {
        size_t n = 0;
        for (int z=0;z<side;++z) {
            for (int x=0;x<side;++x) {
                const double x0 = -1+4.0*x/side, x1 = -1+4.0*(x+1)/side, z0 = -1+4.0*z/side, z1 = -1+4.0*(z+1)/side;
                fine[n++] = (ArgandWaterTriangle){.vertices={{x0,.5,z0},{x0,.5,z1},{x1,.5,z0}}};
                fine[n++] = (ArgandWaterTriangle){.vertices={{x1,.5,z0},{x0,.5,z1},{x1,.5,z1}}};
            }
        }
        ArgandHullImmersion filled;
        OK(argand_hull_immerse_water(hull,&still,fine,n,&filled));
        CHECK(filled.displaced_volume==.5 && filled.center.x==.5 && filled.center.y==.25 && filled.center.z==.5);
        fine[n] = fine[n/2];
        CHECK(argand_hull_immerse_water(hull,&still,fine,n+1,&filled)==ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(filled.displaced_volume==.5);
    }
    OK(argand_hull_immerse_water(hull,&still,water,1,&wet));
    const ArgandHullImmersion prior = wet;
    water[1] = water[0];
    CHECK(argand_hull_immerse_water(hull,&still,water,2,&wet)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(wet.displaced_volume==prior.displaced_volume && close_point(wet.center,prior.center));
    water[0].vertices[1].x = 0;
    CHECK(argand_hull_immerse_water(hull,&still,water,1,&wet)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(wet.displaced_volume==prior.displaced_volume);
    argand_hull_destroy(hull);
    return 0;
}

static int coplanar_patch(void)
{
    const double scale = 100000;
    ArgandVec3 points[8];
    for (size_t i=0;i<8;++i) {
        const double x = 1.5*scale*(cube[i].x+1);
        points[i] = (ArgandVec3){x,3*x+.5*scale*(cube[i].y+1),1.5*scale*(cube[i].z+1)};
    }
    const ArgandHullGeometry geometry = {.vertices=points,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
    ArgandHull *hull;
    OK(argand_hull_create(NULL,&geometry,&hull));
    ArgandWaterTriangle water = {.vertices={{scale,3*scale,-scale},{3*scale,9*scale,2*scale},{0,0,2*scale}}};
    const ArgandWaterPlane plane = {.point={0,0,0},.normal={-3,1,0}};
    ArgandHullImmersion wet;
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    CHECK(wet.displaced_volume==0);
    OK(argand_hull_immerse_water(hull,&still,&water,1,&wet));
    CHECK(wet.displaced_volume==0 && close_point(wet.center,(ArgandVec3){0}));
    for (unsigned i=0;i<3;++i) water.vertices[i].y += 100;
    OK(argand_hull_immerse_water(hull,&still,&water,1,&wet));
    CHECK(close_value(wet.displaced_volume,400*scale*scale));
    argand_hull_destroy(hull);
    return 0;
}

static int narrow_immersion(void)
{
    double edge = 999999;
    const double height = 0x1p-33;
    ArgandVec3 points[8];
    for (size_t i=0;i<8;++i) {
        const double x = .5*edge*(cube[i].x+1);
        points[i] = (ArgandVec3){x,x+.5*height*(cube[i].y+1),.5*edge*(cube[i].z+1)};
    }
    const ArgandHullGeometry geometry = {.vertices=points,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
    ArgandHull *hull;
    OK(argand_hull_create(NULL,&geometry,&hull));
    ArgandWaterPlane plane = {.point={0,.5*height,0},.normal={-1,1,0}};
    ArgandHullImmersion wet;
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    CHECK(wet.full_volume==edge*edge*height);
    CHECK(close_value(wet.displaced_volume,wet.full_volume/2));
    CHECK(close_point(wet.center,(ArgandVec3){edge/2,edge/2+height/4,edge/2}));
    argand_hull_destroy(hull);

    edge = 1e6;
    for (size_t i=0;i<8;++i)
        points[i] = (ArgandVec3){.5*edge*(cube[i].x+1),cube[i].y,.5*edge*(cube[i].z+1)};
    OK(argand_hull_create(NULL,&geometry,&hull));
    const double slope = 0x1p-75;
    plane = (ArgandWaterPlane){.point={0,-1,0},.normal={-slope,1,0}};
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    const double expected = edge*edge*edge*slope/2;
    CHECK(fabs(wet.displaced_volume-expected)<=3e-12*expected);
    CHECK(close_point(wet.center,(ArgandVec3){2*edge/3,-1,edge/2}));
    ArgandBuoyancy force;
    OK(argand_hull_buoyancy(&wet,&still,1e6,1e6,&force));
    CHECK(close_value(force.lift.y,expected*1e12));
    argand_hull_destroy(hull);
    return 0;
}

typedef struct RefinementMemory { size_t live, attempts, fail_at; } RefinementMemory;

static void *allocate_refinement(void *context, size_t bytes, size_t alignment)
{
    (void)alignment;
    RefinementMemory *memory = context;
    if (memory->attempts++==memory->fail_at) return NULL;
    void *pointer = malloc(bytes);
    if (pointer) ++memory->live;
    return pointer;
}

static void release_refinement(void *context, void *pointer, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    RefinementMemory *memory = context;
    --memory->live;
    free(pointer);
}

static int finite_water_midpoint(void)
{
    ArgandVec3 points[8];
    for (size_t i=0;i<8;++i)
        points[i] = (ArgandVec3){.5*cube[i].x,.5*cube[i].y,.5*cube[i].z};
    const ArgandHullGeometry geometry = {.vertices=points,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
    RefinementMemory memory = {.fail_at=SIZE_MAX};
    const ArgandAllocator allocator = {.context=&memory,.allocate=allocate_refinement,.release=release_refinement};
    ArgandHull *hull;
    OK(argand_hull_create(&allocator,&geometry,&hull));
    ArgandWaterTriangle patch[32];
    size_t count = 0;
    for (int x=-2;x<2;++x) {
        for (int z=-2;z<2;++z) {
            const ArgandVec3 a = {x,0,z}, b = {x+1,0,z}, c = {x+1,0,z+1}, d = {x,0,z+1};
            patch[count++] = (ArgandWaterTriangle){.vertices={a,b,c}};
            patch[count++] = (ArgandWaterTriangle){.vertices={a,c,d}};
        }
    }
    ArgandFloatingBody body = still;
    body.position.y = -0x1p-54;
    const size_t attempts = memory.attempts;
    ArgandHullImmersion wet;
    /* The exact displaced volume is the midpoint above one half. */
    OK(argand_hull_immerse_water(hull,&body,patch,count,&wet));
    CHECK(wet.full_volume==1 && wet.displaced_volume==.5);
    CHECK(memory.attempts>attempts && memory.live==1);
    memory.fail_at = memory.attempts;
    wet = (ArgandHullImmersion){.full_volume=3};
    CHECK(argand_hull_immerse_water(hull,&body,patch,count,&wet)==ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(wet.full_volume==3 && memory.live==1);
    argand_hull_destroy(hull);
    CHECK(memory.live==0);
    return 0;
}

static int rounding_and_symmetry(void)
{
    ArgandVec3 points[8];
    for (size_t i=0;i<8;++i)
        points[i] = (ArgandVec3){1e6*cube[i].x,1e6*cube[i].y,1e6*cube[i].z};
    const ArgandHullGeometry geometry = {.vertices=points,.vertex_count=8,.triangles=cube_faces,.triangle_count=12};
    ArgandHull *hull;
    OK(argand_hull_create(NULL,&geometry,&hull));
    ArgandHullImmersion wet;
    ArgandWaterPlane plane = {.point={0,0,0},.normal={0,3,-1}};
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    ArgandBuoyancy force;
    OK(argand_hull_buoyancy(&wet,&still,1e6,1e6,&force));
    CHECK(wet.displaced_volume==4e18 && fabs(force.torque.z)<=3e-12);
    argand_hull_destroy(hull);

    const double tiny = 0x1p-1074;
    for (size_t i=0;i<8;++i)
        points[i] = (ArgandVec3){(cube[i].x+1)/2,(cube[i].y+1)/2,cube[i].z<0 ? 0 : tiny};
    RefinementMemory memory = {.fail_at=SIZE_MAX};
    const ArgandAllocator allocator = {.context=&memory,.allocate=allocate_refinement,.release=release_refinement};
    OK(argand_hull_create(&allocator,&geometry,&hull));
    for (unsigned i=0;i<3;++i) {
        plane = (ArgandWaterPlane){.point={.5,.5,i==0 ? tiny : 0},.normal={-1,3,i==2 ? 0 : -1}};
        OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
        CHECK(wet.full_volume==tiny && wet.displaced_volume==(i==1 ? tiny : 0));
        CHECK(memory.live==1);
    }
    size_t failures = 0;
    for (size_t i=0;i<8;++i) {
        memory.fail_at = memory.attempts+i;
        wet = (ArgandHullImmersion){.full_volume=3};
        const ArgandResult status = argand_hull_immerse_plane(hull,&still,&plane,&wet);
        CHECK(memory.live==1);
        if (status==ARGAND_RESULT_ALLOCATION_FAILED) {
            ++failures;
            CHECK(wet.full_volume==3);
        } else CHECK(status==ARGAND_RESULT_OK && wet.displaced_volume==0);
    }
    CHECK(failures>=2);
    argand_hull_destroy(hull);
    CHECK(memory.live==0);
    return 0;
}

typedef struct Memory { bool fail; size_t bytes, alignment; unsigned allocated, released; } Memory;
static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Memory *memory = context;
    if (memory->fail) return NULL;
    memory->bytes = bytes;
    memory->alignment = alignment;
    ++memory->allocated;
    return malloc(bytes);
}

static void release(void *context, void *pointer, size_t bytes, size_t alignment)
{
    Memory *memory = context;
    if (memory->bytes==bytes && memory->alignment==alignment) ++memory->released;
    free(pointer);
}

static int failure_and_ownership(void)
{
    Memory memory = {.fail=true};
    const ArgandAllocator allocator = {.context=&memory,.allocate=allocate,.release=release};
    ArgandHull *hull = NULL;
    CHECK(argand_hull_create(&allocator,&box,&hull)==ARGAND_RESULT_ALLOCATION_FAILED && !hull);
    memory.fail = false;
    ArgandHullTriangle faces[12];
    ArgandVec3 vertices[8];
    for (size_t i=0;i<12;++i) faces[i] = cube_faces[i];
    for (size_t i=0;i<8;++i) vertices[i] = cube[i];
    ArgandHullGeometry mesh = {.vertices=vertices,.vertex_count=8,.triangles=faces,.triangle_count=11};
    CHECK(argand_hull_create(&allocator,&mesh,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    mesh.triangle_count = 12;
    faces[0] = (ArgandHullTriangle){.indices={0,1,2}};
    CHECK(argand_hull_create(&allocator,&mesh,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    faces[0] = cube_faces[0];
    vertices[6] = vertices[5];
    CHECK(argand_hull_create(&allocator,&mesh,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    vertices[6] = (ArgandVec3){.5,.5,.5};
    CHECK(argand_hull_create(&allocator,&mesh,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    vertices[6] = cube[6];
    OK(argand_hull_create(&allocator,&mesh,&hull));
    CHECK(memory.allocated==1 && memory.released==0);
    vertices[0].y = NAN;
    faces[0].indices[0] = 999;
    ArgandHullImmersion result = {.full_volume=7};
    ArgandWaterPlane plane = {.point={0,0,0},.normal={0,-1,0}};
    CHECK(argand_hull_immerse_plane(hull,&still,&plane,&result)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(result.full_volume==7);
    plane.normal.y = 1;
    const int before = fegetround();
    CHECK(fesetround(FE_UPWARD)==0);
    OK(argand_hull_immerse_plane(hull,&still,&plane,&result));
    CHECK(fegetround()==FE_UPWARD && fesetround(before)==0);
    CHECK(result.full_volume==8 && result.displaced_volume==4);
    ArgandFloatingBody body = still;
    body.rotation_radians = 1;
    ArgandSpatialTransform untouched = {.translation={1,2,3}};
    CHECK(argand_floating_body_transform(&body,&untouched)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(close_point(untouched.translation,(ArgandVec3){1,2,3}));
    ArgandBuoyancy force = {.lift={0,5,0}};
    CHECK(argand_hull_buoyancy(&result,&still,-1,10,&force)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(force.lift.y==5);
    argand_hull_destroy(hull);
    argand_hull_destroy(NULL);
    CHECK(memory.allocated==1 && memory.released==1);
    return 0;
}

/* A drum of two rings, upright between y = -1 and 1: 2 * ring vertices, 4 * ring - 4 triangles. */
static size_t drum(unsigned ring, ArgandVec3 *vertices, ArgandHullTriangle *triangles)
{
    size_t count = 0;
    const double angle = 2*acos(-1.0)/ring;
    for (unsigned i=0;i<ring;++i) {
        vertices[i] = (ArgandVec3){cos(i*angle),-1,sin(i*angle)};
        vertices[ring+i] = (ArgandVec3){vertices[i].x,1,vertices[i].z};
        const unsigned j = (i+1)%ring;
        triangles[count++] = (ArgandHullTriangle){.indices={i,ring+i,ring+j}};
        triangles[count++] = (ArgandHullTriangle){.indices={i,ring+j,j}};
    }
    for (unsigned i=1;i+1<ring;++i) {
        triangles[count++] = (ArgandHullTriangle){.indices={0,i,i+1}};
        triangles[count++] = (ArgandHullTriangle){.indices={ring,ring+i+1,ring+i}};
    }
    return count;
}

static int half_under(const ArgandHull *hull, unsigned ring)
{
    const ArgandWaterPlane plane = {.point={0,0,0},.normal={0,1,0}};
    ArgandHullImmersion wet;
    OK(argand_hull_immerse_plane(hull,&still,&plane,&wet));
    const double area = ring*sin(2*acos(-1.0)/ring)/2;
    CHECK(close_value(wet.full_volume,2*area) && close_value(wet.displaced_volume,area));
    CHECK(close_point(wet.center,(ArgandVec3){0,-.5,0}));
    /* The same through water triangles: a square and a half of a square, each past the drum's edge. */
    const ArgandWaterTriangle water[] = {{.vertices={{-2,0,-2},{-2,0,2},{2,0,-2}}},{.vertices={{2,0,-2},{-2,0,2},{2,0,2}}}};
    ArgandHullImmersion patch;
    OK(argand_hull_immerse_water(hull,&still,water,2,&patch));
    CHECK(close_value(patch.displaced_volume,area) && close_point(patch.center,(ArgandVec3){0,-.5,0}));
    return 0;
}

/* The stock limits, past them, and raised: a hull's sizes are settings. */
static int hull_sizes(void)
{
    enum { STOCK = ARGAND_HULL_MAX_VERTICES/2, LARGE = 150 };
    static ArgandVec3 vertices[2*LARGE];
    static ArgandHullTriangle triangles[4*LARGE];
    size_t count = drum(STOCK,vertices,triangles);
    CHECK(count==ARGAND_HULL_MAX_TRIANGLES);
    ArgandHullGeometry geometry = {.vertices=vertices,.vertex_count=2*STOCK,.triangles=triangles,.triangle_count=count};
    ArgandHull *hull = NULL;
    OK(argand_hull_create(NULL,&geometry,&hull));
    if (half_under(hull,STOCK)) return 1;
    argand_hull_destroy(hull);
    hull = NULL;
    /* Lowered, each is refused alone. */
    geometry.max_vertices = 2*STOCK-1;
    CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_OUT_OF_RANGE && !hull);
    geometry.max_vertices = 0;
    geometry.max_triangles = (uint32_t)count-1;
    CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_OUT_OF_RANGE && !hull);
    /* Past the stock sizes: refused until both are raised, and one past what they are raised to. */
    for (unsigned ring=STOCK+1;ring<=LARGE;ring+=LARGE-STOCK-1) {
        count = drum(ring,vertices,triangles);
        geometry = (ArgandHullGeometry){.vertices=vertices,.vertex_count=2*ring,.triangles=triangles,.triangle_count=count};
        CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_OUT_OF_RANGE && !hull);
        geometry.max_vertices = 2*ring;
        CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_OUT_OF_RANGE && !hull);
        geometry.max_triangles = (uint32_t)count-1;
        CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_OUT_OF_RANGE && !hull);
        geometry.max_triangles = (uint32_t)count;
        OK(argand_hull_create(NULL,&geometry,&hull));
        if (half_under(hull,ring)) return 1;
        argand_hull_destroy(hull);
        hull = NULL;
    }
    /* A large one is checked as a small one is: a missing face, a face turned over, far too many vertices. */
    geometry.triangle_count = count-2;
    CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    geometry.triangle_count = count;
    const ArgandHullTriangle kept = triangles[7];
    triangles[7] = (ArgandHullTriangle){.indices={kept.indices[0],kept.indices[2],kept.indices[1]}};
    CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    triangles[7] = kept;
    geometry.triangle_count = 4;
    CHECK(argand_hull_create(NULL,&geometry,&hull)==ARGAND_RESULT_INVALID_ARGUMENT && !hull);
    geometry.triangle_count = count;
    /* What checking it takes is given back, and either allocation may be refused. */
    RefinementMemory memory = {.fail_at=0};
    const ArgandAllocator allocator = {.context=&memory,.allocate=allocate_refinement,.release=release_refinement};
    CHECK(argand_hull_create(&allocator,&geometry,&hull)==ARGAND_RESULT_ALLOCATION_FAILED && !hull && !memory.live);
    memory = (RefinementMemory){.fail_at=1};
    CHECK(argand_hull_create(&allocator,&geometry,&hull)==ARGAND_RESULT_ALLOCATION_FAILED && !hull && !memory.live);
    memory = (RefinementMemory){.fail_at=SIZE_MAX};
    OK(argand_hull_create(&allocator,&geometry,&hull));
    CHECK(memory.attempts==2 && memory.live==1);
    argand_hull_destroy(hull);
    CHECK(!memory.live);
    return 0;
}

static int run_contract(void)
{
    return planes() || tetrahedron() || water_patches() || coplanar_patch() ||
           narrow_immersion() || rounding_and_symmetry() || finite_water_midpoint() ||
           failure_and_ownership() || hull_sizes();
}
