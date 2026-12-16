#include <argand/spatial_surface.h>

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"spatial surface line %d: %s\n",__LINE__,#condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static bool close_vec(ArgandVec3 actual, ArgandVec3 expected)
{
    return fabs(actual.x-expected.x) <= 1e-14 && fabs(actual.y-expected.y) <= 1e-14 &&
        fabs(actual.z-expected.z) <= 1e-14;
}

static int pose_and_velocity(void)
{
    const ArgandSpatialSurfaceMotion motion = {.pivot={2,3,4},.linear_velocity={2,-1,.5},.angular_velocity={0,0,1}};
    const ArgandVec3 initial = {4,3,4};
    const double quarter = 0x1.921fb54442d18p0;
    ArgandSpatialSurfaceSample sample;
    OK(argand_spatial_surface_sample(&motion,quarter,initial,&sample));
    CHECK(close_vec(sample.position,(ArgandVec3){2+2*quarter,5-quarter,4+.5*quarter}));
    CHECK(close_vec(sample.velocity,(ArgandVec3){0,-1,.5}));
    ArgandSpatialTransform pose;
    OK(argand_spatial_surface_pose(&motion,quarter,&pose));
    ArgandVec3 transformed;
    OK(argand_spatial_transform_point(&pose,initial,&transformed));
    CHECK(close_vec(transformed,sample.position));

    OK(argand_spatial_surface_sample(&motion,-quarter,initial,&sample));
    CHECK(close_vec(sample.position,(ArgandVec3){2-2*quarter,1+quarter,4-.5*quarter}));
    CHECK(close_vec(sample.velocity,(ArgandVec3){4,-1,.5}));
    OK(argand_spatial_surface_sample(&motion,0,initial,&sample));
    CHECK(close_vec(sample.position,initial) && close_vec(sample.velocity,(ArgandVec3){2,1,.5}));

    const ArgandSpatialSurfaceMotion wide = {.pivot={-DBL_MAX,0,0},.linear_velocity={DBL_MAX,0,0},.angular_velocity={0,0,0}};
    OK(argand_spatial_surface_sample(&wide,2,(ArgandVec3){-DBL_MAX,0,0},&sample));
    CHECK(sample.position.x == DBL_MAX && sample.velocity.x == DBL_MAX);
    const ArgandSpatialTransform prior = pose;
    CHECK(argand_spatial_surface_pose(&wide,2,&pose) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(pose.translation.x == prior.translation.x && pose.linear[0][1] == prior.linear[0][1]);

    const ArgandSpatialSurfaceMotion fast = {.pivot={0,0,0},.linear_velocity={0,0,0},.angular_velocity={DBL_MAX,DBL_MAX,0}};
    OK(argand_spatial_surface_pose(&fast,DBL_MIN,&pose));
    OK(argand_spatial_transform_direction(&pose,(ArgandVec3){1,1,0},&transformed));
    CHECK(close_vec(transformed,(ArgandVec3){1,1,0}));
    CHECK(argand_spatial_surface_pose(&fast,2,&pose) == ARGAND_RESULT_OUT_OF_RANGE);
    return 0;
}

static int contacts(void)
{
    const ArgandSpatialSweepTriangle triangles[] = {
        {.initial={{0,0,0},{2,0,0},{0,2,0}},.displacement={0,0,0},.object_id=11,.primitive_id=101},
        {.initial={{0,0,0},{2,0,0},{0,2,0}},.displacement={0,0,2},.object_id=12,.primitive_id=102},
        {.initial={{0,0,0},{0,2,0},{2,0,0}},.displacement={0,0,2},.object_id=13,.primitive_id=103},
        {.initial={{0,0,2},{0,0,2},{0,0,2}},.displacement={0,0,0},.object_id=14,.primitive_id=104}
    };
    ArgandSpatialContact hit;
    bool found;
    OK(argand_spatial_sweep_point((ArgandVec3){.5,.5,3},(ArgandVec3){.5,.5,-1},triangles,4,&found,&hit));
    CHECK(found && hit.fraction == .5 && hit.object_id == 12 && hit.primitive_id == 102 && hit.triangle_index == 1);
    CHECK(close_vec(hit.position,(ArgandVec3){.5,.5,1}) && close_vec(hit.weights,(ArgandVec3){.5,.25,.25}));
    CHECK(close_vec(hit.normal,(ArgandVec3){0,0,1}));

    OK(argand_spatial_sweep_point((ArgandVec3){-2,1,0},(ArgandVec3){2,1,0},triangles,1,&found,&hit));
    CHECK(found && hit.fraction == .5 && close_vec(hit.position,(ArgandVec3){0,1,0}));
    CHECK(close_vec(hit.weights,(ArgandVec3){.5,0,.5}));
    OK(argand_spatial_sweep_point((ArgandVec3){0,0,0},(ArgandVec3){-2,1,0},triangles,1,&found,&hit));
    CHECK(found && hit.fraction == 0 && close_vec(hit.weights,(ArgandVec3){1,0,0}));
    OK(argand_spatial_sweep_point((ArgandVec3){0,2,3},(ArgandVec3){0,2,0},triangles,1,&found,&hit));
    CHECK(found && hit.fraction == 1 && close_vec(hit.weights,(ArgandVec3){0,0,1}));
    OK(argand_spatial_sweep_point((ArgandVec3){0,0,0},(ArgandVec3){0,0,0},triangles+2,1,&found,&hit));
    CHECK(found && hit.fraction == 0 && close_vec(hit.normal,(ArgandVec3){0,0,-1}));

    OK(argand_spatial_sweep_point((ArgandVec3){-1,0,0},(ArgandVec3){0,-1,0},triangles,1,&found,&hit));
    CHECK(!found && hit.primitive_id == 103);
    OK(argand_spatial_sweep_point((ArgandVec3){0},(ArgandVec3){0},NULL,0,&found,&hit));
    CHECK(!found && hit.primitive_id == 103);
    return 0;
}

static int wide_range_and_rollback(void)
{
    ArgandSpatialSweepTriangle triangles[] = {
        {.initial={{-DBL_MAX,0,0},{DBL_MAX,0,0},{0,2,0}},.displacement={0,0,0},.object_id=1,.primitive_id=20},
        {.initial={{-DBL_MAX,0,0x1p-1074},{DBL_MAX,0,0x1p-1074},{0,2,0x1p-1074}},.displacement={0,0,0},.object_id=2,.primitive_id=21}
    };
    const ArgandVec3 first = {0,0,DBL_MAX}, last = {0,0,-DBL_MAX};
    ArgandSpatialContact hit = {0};
    bool found = false;
    OK(argand_spatial_sweep_point(first,last,triangles,2,&found,&hit));
    CHECK(found && hit.object_id == 2 && hit.fraction == .5 && hit.position.z == 0x1p-1074);
    CHECK(close_vec(hit.weights,(ArgandVec3){.5,.5,0}));

    const uint64_t signaling_nan = UINT64_C(0x7ff0000000000001);
    memcpy(&triangles[1].displacement.x,&signaling_nan,sizeof(signaling_nan));
#if !defined(__wasm__)
    fenv_t saved;
    CHECK(fegetenv(&saved) == 0);
    CHECK(fesetround(FE_UPWARD) == 0 && feclearexcept(FE_ALL_EXCEPT) == 0 && feraiseexcept(FE_DIVBYZERO) == 0);
#endif
    CHECK(argand_spatial_sweep_point(first,last,triangles,2,&found,&hit) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(found && hit.object_id == 2);
    const ArgandSpatialSurfaceMotion invalid = {.pivot={0,0,0},.linear_velocity=triangles[1].displacement,.angular_velocity={0,0,0}};
    ArgandSpatialSurfaceSample sample = {.position={1,2,3},.velocity={4,5,6}};
    CHECK(argand_spatial_surface_sample(&invalid,0,(ArgandVec3){0},&sample) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(sample.position.x == 1 && sample.velocity.z == 6);
#if !defined(__wasm__)
    CHECK(fegetround() == FE_UPWARD && fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    CHECK(fesetenv(&saved) == 0);
#endif
    return 0;
}

int main(void)
{
    return pose_and_velocity() || contacts() || wide_range_and_rollback();
}
