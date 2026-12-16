#include <argand/spatial.h>

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "spatial line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const double quarter_turn = 0x1.921fb54442d18p+0;

static bool close_vec(ArgandVec3 value, ArgandVec3 expected)
{
    return fabs(value.x - expected.x) <= 2e-13 * fmax(1, fabs(expected.x)) &&
           fabs(value.y - expected.y) <= 2e-13 * fmax(1, fabs(expected.y)) &&
           fabs(value.z - expected.z) <= 2e-13 * fmax(1, fabs(expected.z));
}

static int vectors_and_affine(void)
{
    const ArgandVec3 x = {1, 0, 0}, y = {0, 1, 0}, z = {0, 0, 1};
    ArgandVec3 result;
    double scalar;
    OK(argand_spatial_vec_add(x, y, &result));
    CHECK(close_vec(result, (ArgandVec3){1, 1, 0}));
    OK(argand_spatial_vec_subtract(x, y, &result));
    CHECK(close_vec(result, (ArgandVec3){1, -1, 0}));
    OK(argand_spatial_vec_scale(y, -2, &result));
    CHECK(close_vec(result, (ArgandVec3){0, -2, 0}));
    OK(argand_spatial_vec_cross(x, y, &result));
    CHECK(close_vec(result, z));
    OK(argand_spatial_vec_dot((ArgandVec3){DBL_MAX, DBL_MAX, 3}, (ArgandVec3){2, -2, 2}, &scalar));
    CHECK(scalar == 6);
    OK(argand_spatial_vec_length((ArgandVec3){2, 3, 6}, &scalar));
    CHECK(scalar == 7);
    const double tiny = nextafter(0, 1);
    OK(argand_spatial_vec_normalize((ArgandVec3){tiny, tiny, 0}, &result));
    CHECK(close_vec(result, (ArgandVec3){sqrt(.5), sqrt(.5), 0}));
    OK(argand_spatial_vec_normalize((ArgandVec3){DBL_MAX, DBL_MAX, 0}, &result));
    CHECK(close_vec(result, (ArgandVec3){sqrt(.5), sqrt(.5), 0}));
    CHECK(argand_spatial_vec_length((ArgandVec3){DBL_MAX, DBL_MAX, 0}, &scalar) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(scalar == 7);
    const ArgandVec3 edge = {0x1.feff55d05f4e4p+1023, 0x1.ff41ddaceaf7fp+1019, 0x1.133451915936ep+1016};
    OK(argand_spatial_vec_length(edge, &scalar));
    CHECK(scalar == nextafter(DBL_MAX, 0));

    ArgandSpatialTransformOptions options = argand_spatial_transform_options_default();
    options.translation = (ArgandVec3){3, 4, 5};
    options.pivot = x;
    options.scale = (ArgandVec3){2, -3, 4};
    options.rotation_axis = z;
    options.rotation_radians = quarter_turn;
    ArgandSpatialTransform first;
    OK(argand_spatial_transform_create(&options, &first));
    OK(argand_spatial_transform_point(&first, (ArgandVec3){2, 1, 2}, &result));
    CHECK(close_vec(result, (ArgandVec3){7, 6, 13}));
    OK(argand_spatial_transform_direction(&first, x, &result));
    CHECK(close_vec(result, (ArgandVec3){0, 2, 0}));

    ArgandSpatialTransform second = argand_spatial_transform_identity();
    second.linear[1][0] = 2;
    second.translation = y;
    ArgandSpatialTransform combined = second;
    OK(argand_spatial_transform_compose(&combined, &first, &combined));
    OK(argand_spatial_transform_point(&combined, (ArgandVec3){2, 1, 2}, &result));
    CHECK(close_vec(result, (ArgandVec3){7, 21, 13}));
    OK(argand_spatial_transform_inverse(&combined, &combined));
    OK(argand_spatial_transform_point(&combined, result, &result));
    CHECK(close_vec(result, (ArgandVec3){2, 1, 2}));

    const ArgandSpatialTransform wide = {.linear = {{0x1p800, 0, 0}, {0, 0x1p-600, 0}, {0, 0, 0x1p800}}};
    OK(argand_spatial_transform_inverse(&wide, &combined));
    CHECK(combined.linear[0][0] == 0x1p-800 && combined.linear[1][1] == 0x1p600 &&
          combined.linear[2][2] == 0x1p-800);
    const ArgandSpatialTransform singular = {0};
    CHECK(argand_spatial_transform_inverse(&singular, &combined) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(combined.linear[0][0] == 0x1p-800);
    second.linear[0][0] = DBL_MAX;
    second.linear[0][1] = -DBL_MAX;
    second.translation = (ArgandVec3){7, 0, 0};
    OK(argand_spatial_transform_point(&second, (ArgandVec3){2, 2, 1}, &result));
    CHECK(close_vec(result, (ArgandVec3){7, 6, 1}));
    CHECK(argand_spatial_transform_point(&second, (ArgandVec3){2, 0, 0}, &result) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(result.x == 7);
    return 0;
}

typedef struct Budget { size_t size, alignment; unsigned calls, live; bool refuse; } Budget;

static void *reserve(void *context, size_t size, size_t alignment)
{
    Budget *budget = context;
    ++budget->calls;
    if (budget->refuse || budget->live) return NULL;
    void *memory = malloc(size);
    if (memory) {
        budget->size = size;
        budget->alignment = alignment;
        ++budget->live;
    }
    return memory;
}

static void release(void *context, void *memory, size_t size, size_t alignment)
{
    Budget *budget = context;
    if (budget->live != 1 || size != budget->size || alignment != budget->alignment) abort();
    --budget->live;
    free(memory);
}

static int paths(void)
{
    ArgandVec3 points[] = {{0, 0, 0}, {3, 4, 0}, {3, 4, 12}};
    ArgandSpatialPathOptions options = {.points = points, .count = 3, .closed = false, .boundary = ARGAND_PING_PONG};
    Budget budget = {.refuse = true};
    const ArgandAllocator allocator = {.context = &budget, .allocate = reserve, .release = release};
    ArgandSpatialPath *path = NULL;
    CHECK(argand_spatial_path_create(&allocator, &options, &path) == ARGAND_RESULT_ALLOCATION_FAILED && !path);
    budget.refuse = false;
    OK(argand_spatial_path_create(&allocator, &options, &path));
    CHECK(budget.calls == 2 && budget.live == 1);
    points[0].x = 999;
    budget.refuse = true;
    double length;
    OK(argand_spatial_path_length(path, &length));
    CHECK(length == 17);
    ArgandSpatialPathSample sample;
    OK(argand_spatial_path_sample(path, 2.5, &sample));
    CHECK(close_vec(sample.position, (ArgandVec3){1.5, 2, 0}));
    CHECK(close_vec(sample.tangent, (ArgandVec3){.6, .8, 0}));
    OK(argand_spatial_path_sample(path, 5, &sample));
    CHECK(close_vec(sample.tangent, (ArgandVec3){0, 0, 1}));
    OK(argand_spatial_path_sample(path, -5, &sample));
    CHECK(sample.distance == 5 && close_vec(sample.tangent, (ArgandVec3){-.6, -.8, 0}));
    OK(argand_spatial_path_sample(path, 17, &sample));
    CHECK(sample.position.z == 12 && sample.tangent.z == -1);
    OK(argand_spatial_path_sample(path, 34, &sample));
    CHECK(sample.distance == 0 && sample.position.x == 0 && sample.tangent.x > 0);
    CHECK(argand_spatial_path_sample(path, NAN, &sample) == ARGAND_RESULT_INVALID_ARGUMENT && sample.distance == 0);
    argand_spatial_path_destroy(path);
    CHECK(!budget.live && budget.calls == 2);

    points[0].x = 0;
    options.closed = true;
    options.boundary = ARGAND_LOOP;
    OK(argand_spatial_path_create(NULL, &options, &path));
    OK(argand_spatial_path_sample(path, -6.5, &sample));
    CHECK(sample.length == 30 && close_vec(sample.position, (ArgandVec3){1.5, 2, 6}));
    CHECK(close_vec(sample.tangent, (ArgandVec3){-3.0/13, -4.0/13, -12.0/13}));
    argand_spatial_path_destroy(path);

    points[2] = points[1];
    path = NULL;
    CHECK(argand_spatial_path_create(NULL, &options, &path) == ARGAND_RESULT_INVALID_ARGUMENT && !path);
    options.count = SIZE_MAX;
    CHECK(argand_spatial_path_create(NULL, &options, &path) == ARGAND_RESULT_OUT_OF_RANGE && !path);
    const ArgandVec3 wide[] = {{0, 0, 0}, {0x1p1023, 0, 0}};
    options = (ArgandSpatialPathOptions){.points = wide, .count = 2, .closed = false, .boundary = ARGAND_PING_PONG};
    OK(argand_spatial_path_create(NULL, &options, &path));
    OK(argand_spatial_path_sample(path, -0x1p1022, &sample));
    CHECK(sample.position.x == 0x1p1022 && sample.tangent.x == -1);
    for (int exponent = -1074; exponent < 1023; exponent += 73) {
        const double distance = scalbn(1, exponent);
        OK(argand_spatial_path_sample(path, distance, &sample));
        CHECK(sample.position.x == distance && sample.distance == distance && sample.tangent.x == 1);
        OK(argand_spatial_path_sample(path, -distance, &sample));
        CHECK(sample.position.x == distance && sample.distance == distance && sample.tangent.x == -1);
    }
    argand_spatial_path_destroy(path);
    const ArgandVec3 edge[] = {{0}, {0x1.feff55d05f4e4p+1023, 0x1.ff41ddaceaf7fp+1019, 0x1.133451915936ep+1016}};
    options = (ArgandSpatialPathOptions){.points = edge, .count = 2, .closed = false, .boundary = ARGAND_ONCE};
    OK(argand_spatial_path_create(NULL, &options, &path));
    OK(argand_spatial_path_length(path, &length));
    CHECK(length == nextafter(DBL_MAX, 0));
    argand_spatial_path_destroy(path);
    const ArgandVec3 cumulative[] = {{0}, {1, 0, 0}, {2, 0x1.8p-26, 0}};
    options = (ArgandSpatialPathOptions){.points = cumulative, .count = 3, .closed = false, .boundary = ARGAND_ONCE};
    OK(argand_spatial_path_create(NULL, &options, &path));
    OK(argand_spatial_path_length(path, &length));
    CHECK(length == 0x1.0000000000001p+1);
    argand_spatial_path_destroy(path);
    return 0;
}

static int cameras(void)
{
    const ArgandVec3 origin = {0}, up = {0, 1, 0}, eye = {0, 0, 5};
    ArgandSpatialCamera camera;
    ArgandVec3 view;
    OK(argand_spatial_camera_look_at(eye, origin, up, &camera));
    OK(argand_spatial_camera_to_view(&camera, (ArgandVec3){2, 3, 1}, &view));
    CHECK(close_vec(view, (ArgandVec3){2, 3, -4}));
    OK(argand_spatial_camera_fly(&camera, (ArgandVec3){1, 2, -3}, quarter_turn, 0, 0, &camera));
    CHECK(close_vec(camera.position, (ArgandVec3){1, 2, 2}));
    OK(argand_spatial_camera_to_view(&camera, (ArgandVec3){-2, 2, 2}, &view));
    CHECK(close_vec(view, (ArgandVec3){0, 0, -3}));
    OK(argand_spatial_camera_orbit(origin, 5, quarter_turn, quarter_turn, &camera));
    CHECK(close_vec(camera.position, (ArgandVec3){0, 5, 0}));
    OK(argand_spatial_camera_to_view(&camera, origin, &view));
    CHECK(close_vec(view, (ArgandVec3){0, 0, -5}));
    CHECK(argand_spatial_camera_orbit(origin, -1, 0, 0, &camera) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_spatial_camera_look_at(origin, origin, up, &camera) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_spatial_camera_look_at(eye, origin, eye, &camera) == ARGAND_RESULT_INVALID_ARGUMENT);

    OK(argand_spatial_camera_look_at((ArgandVec3){DBL_MAX, 0, 0}, (ArgandVec3){-DBL_MAX, 0, 0},
                                     (ArgandVec3){DBL_MAX, nextafter(0, 1), 0}, &camera));
    CHECK(close_vec(camera.backward, (ArgandVec3){1, 0, 0}));
    OK(argand_spatial_camera_to_view(&camera, (ArgandVec3){DBL_MAX, 2, 3}, &view));
    CHECK(close_vec(view, (ArgandVec3){-3, 2, 0}));
    camera.up = camera.right;
    CHECK(argand_spatial_camera_to_view(&camera, origin, &view) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(view.x == -3);
    return 0;
}

static int numeric_environment(void)
{
#if !defined(__wasm__)
    fenv_t saved;
    CHECK(fegetenv(&saved) == 0);
    CHECK(fesetround(FE_DOWNWARD) == 0);
    CHECK(feclearexcept(FE_ALL_EXCEPT) == 0 && feraiseexcept(FE_DIVBYZERO) == 0);
    double dot;
    OK(argand_spatial_vec_dot((ArgandVec3){1, 0x1p-52, 0x1p-54}, (ArgandVec3){1, .5, 1}, &dot));
    CHECK(dot == 0x1.0000000000001p0);
    CHECK(fegetround() == FE_DOWNWARD && fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    CHECK(fesetenv(&saved) == 0);
#endif
    return 0;
}

/* A basis off orthonormal by about 1e-9, as tabulated sines give, is
 * refused at the stock tolerance and used as given with a wider one. */
static int camera_tolerance(void)
{
    ArgandSpatialCamera camera = {.position = {0, 0, 0}, .right = {1+1e-9, 0, 0}, .up = {0, 1, 0}, .backward = {0, 0, 1}, .tolerance = 0};
    ArgandVec3 view;
    CHECK(argand_spatial_camera_to_view(&camera, (ArgandVec3){2, 3, -4}, &view) == ARGAND_RESULT_INVALID_ARGUMENT);
    camera.tolerance = 1e-8;
    OK(argand_spatial_camera_to_view(&camera, (ArgandVec3){2, 3, -4}, &view));
    CHECK(view.x == 2*(1+1e-9) && view.y == 3 && view.z == -4);
    camera.tolerance = -1;
    CHECK(argand_spatial_camera_to_view(&camera, (ArgandVec3){2, 3, -4}, &view) == ARGAND_RESULT_INVALID_ARGUMENT);
    return 0;
}

int main(void)
{
    return vectors_and_affine() || paths() || cameras() || numeric_environment() || camera_tolerance();
}
