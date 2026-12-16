#include "spatial_internal.h"
#include "allocator.h"
#include "spatial_norm_internal.h"

typedef struct ArgandSpatialSegment {
    ArgandVec3 start, end, tangent;
    double cumulative;
} ArgandSpatialSegment;

struct ArgandSpatialPath {
    ArgandAllocator allocator;
    size_t count;
    ArgandRepeat boundary;
    ArgandSpatialSegment segments[];
};

ARGAND_DECLARE_ALIGNMENT(ArgandAllocator);
ARGAND_DECLARE_ALIGNMENT(ArgandSpatialSegment);

static size_t path_alignment(void)
{
    const size_t allocator = ARGAND_ALIGNMENT(ArgandAllocator), segment = ARGAND_ALIGNMENT(ArgandSpatialSegment);
    return allocator > segment ? allocator : segment;
}

static size_t path_bytes(size_t count)
{
    return sizeof(ArgandSpatialPath) + count * sizeof(ArgandSpatialSegment);
}

static ArgandResult prepare_segments(ArgandSpatialPath *path, const ArgandSpatialPathOptions *options)
{
    double cumulative = 0;
    for (size_t i = 0; i < path->count; ++i) {
        const ArgandVec3 a = options->points[i], b = options->points[(i+1)%options->count];
        const ArgandScaledSum delta[] = {argand_spatial_difference(b.x, a.x), argand_spatial_difference(b.y, a.y),
                                         argand_spatial_difference(b.z, a.z)};
        const ArgandScaledSum squared = argand_spatial_norm_squared(delta);
        ArgandVec3 tangent;
        if (!argand_spatial_unit_sums(delta, &tangent)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const double next = argand_spatial_round_length(&squared, cumulative);
        if (!isfinite(next) || next <= cumulative) return ARGAND_RESULT_OUT_OF_RANGE;
        path->segments[i] = (ArgandSpatialSegment){a, b, tangent, next};
        cumulative = next;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_spatial_path_create(const ArgandAllocator *provided, const ArgandSpatialPathOptions *options,
                                 ArgandSpatialPath **out)
{
    ArgandAllocator allocator;
    if (!options || !options->points || !out || options->count < (options->closed ? 3u : 2u) ||
        options->boundary < ARGAND_ONCE || options->boundary > ARGAND_PING_PONG ||
        !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t segments = options->closed ? options->count : options->count-1;
    if (segments > (SIZE_MAX-sizeof(ArgandSpatialPath))/sizeof(ArgandSpatialSegment)) return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < options->count; ++i)
        if (!argand_spatial_finite_vec(options->points[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSpatialPath *path = argand_allocate(&allocator, path_bytes(segments), path_alignment());
    if (!path) return ARGAND_RESULT_ALLOCATION_FAILED;
    path->allocator = allocator;
    path->count = segments;
    path->boundary = options->boundary;
    ArgandResult result = ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (argand_begin_standard_fp(&saved)) {
        result = prepare_segments(path, options);
        if (!argand_finish_standard_fp(&saved)) result = ARGAND_RESULT_OUT_OF_RANGE;
    }
    if (result != ARGAND_RESULT_OK) {
        argand_spatial_path_destroy(path);
        return result;
    }
    *out = path;
    return ARGAND_RESULT_OK;
}

void argand_spatial_path_destroy(ArgandSpatialPath *path)
{
    if (!path) return;
    const ArgandAllocator allocator = path->allocator;
    argand_release(&allocator, path, path_bytes(path->count), path_alignment());
}

ArgandResult argand_spatial_path_length(const ArgandSpatialPath *path, double *out)
{
    if (!path || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = path->segments[path->count-1].cumulative;
    return ARGAND_RESULT_OK;
}

static double path_distance(ArgandRepeat boundary, double distance, double length, int *direction)
{
    if (boundary == ARGAND_ONCE) return fmax(0, fmin(length, distance));
    if (boundary == ARGAND_LOOP) {
        const double remainder = fmod(distance, length);
        return remainder < 0 ? length+remainder : remainder;
    }
    int legs;
    const double remainder = remquo(distance, length, &legs);
    const bool reversed = legs%2 != 0;
    *direction = (reversed != (remainder < 0)) ? -1 : 1;
    return reversed ? length-fabs(remainder) : fabs(remainder);
}

static double interpolate(double a, double b, const ArgandScaledSum *left, const ArgandScaledSum *right,
                          const ArgandScaledSum *span, ArgandScaledTerm divisor)
{
    ArgandScaledSum weighted = {0};
    argand_scaled_add_sum(&weighted, left, argand_scaled_term(a, 0));
    argand_scaled_add_sum(&weighted, right, argand_scaled_term(b, 0));
    return argand_scaled_quotient(&weighted, span, divisor);
}

static ArgandVec3 position_at(ArgandSpatialSegment segment, double begin, double at)
{
    const double end = segment.cumulative;
    if (at == begin) return segment.start;
    if (at == end) return segment.end;
    /* Keep cumulative-distance differences and weighted endpoint products
     * together. The normalized fraction alone can round to zero. */
    ArgandScaledSum left = {0}, right = {0}, span = {0};
    argand_scaled_add(&left, argand_scaled_term(end, 0));
    argand_scaled_add(&left, argand_scaled_term(-at, 0));
    argand_scaled_add(&right, argand_scaled_term(at, 0));
    argand_scaled_add(&right, argand_scaled_term(-begin, 0));
    argand_scaled_add(&span, argand_scaled_term(end, 0));
    argand_scaled_add(&span, argand_scaled_term(-begin, 0));
    const ArgandScaledTerm divisor = argand_scaled_value(&span);
    const ArgandVec3 a = segment.start, b = segment.end;
    return (ArgandVec3){interpolate(a.x, b.x, &left, &right, &span, divisor),
                        interpolate(a.y, b.y, &left, &right, &span, divisor),
                        interpolate(a.z, b.z, &left, &right, &span, divisor)};
}

ArgandResult argand_spatial_path_sample(const ArgandSpatialPath *path, double distance, ArgandSpatialPathSample *out)
{
    if (!path || !out || !isfinite(distance)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    const double length = path->segments[path->count-1].cumulative;
    int direction = 1;
    const double at = path_distance(path->boundary, distance, length, &direction);
    size_t lower = 0, upper = path->count-1;
    while (lower < upper) {
        const size_t center = lower+(upper-lower)/2;
        const double end = path->segments[center].cumulative;
        if (at < end || (at == end && direction < 0)) upper = center;
        else lower = center+1;
    }
    const ArgandSpatialSegment selected = path->segments[lower];
    const double start = lower ? path->segments[lower-1].cumulative : 0;
    const ArgandSpatialPathSample sample = {
        .position = position_at(selected, start, at),
        .tangent = {direction*selected.tangent.x, direction*selected.tangent.y, direction*selected.tangent.z},
        .distance = at == 0 ? 0 : at,
        .length = length
    };
    const bool finite = argand_spatial_finite_vec(sample.position);
    if (!argand_finish_standard_fp(&saved) || !finite) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = sample;
    return ARGAND_RESULT_OK;
}
