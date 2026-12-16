#include "spatial_projection_internal.h"
#include "spatial_geometry_internal.h"

static void segment_vertex(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                           const ArgandSpatialFraction *at, ArgandSpatialClipVertex *out)
{
    ArgandSpatialWeights weights;
    argand_spatial_exact_subtract(&weights.value[0], &at->divisor, &at->numerator);
    argand_spatial_exact_copy(&weights.value[1], &at->numerator);
    argand_spatial_exact_number(&weights.value[2], 0, 0);
    argand_spatial_exact_copy(&weights.divisor, &at->divisor);
    argand_spatial_clipped_vertex(projection, view, &weights, out);
}

static bool segment_interval(const ArgandSpatialProjection *projection, ArgandVec3 first, ArgandVec3 last,
                              ArgandSpatialFraction *begin, ArgandSpatialFraction *end)
{
    argand_spatial_fraction_set(begin,0);
    argand_spatial_fraction_set(end,1);
    for (ArgandSpatialPlane plane = ARGAND_SPATIAL_NEAR; plane <= ARGAND_SPATIAL_TOP; ++plane) {
        ArgandSpatialExact a, b;
        argand_spatial_plane_score(projection, plane, first, &a);
        argand_spatial_plane_score(projection, plane, last, &b);
        if (!argand_spatial_clip_fraction(begin,end,&a,&b)) return false;
    }
    return true;
}

ArgandResult argand_spatial_clip_segment(const ArgandSpatialProjection *projection, ArgandVec3 first, ArgandVec3 last,
                                  bool *visible, ArgandSpatialClippedSegment *out)
{
    if (!visible || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    const ArgandResult status = argand_spatial_begin_projection(projection, &saved);
    if (status != ARGAND_RESULT_OK) return status;
    if (!argand_spatial_finite_vec(first) || !argand_spatial_finite_vec(last))
        return argand_spatial_end_projection(&saved, ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialFraction begin, end;
    const bool inside = segment_interval(projection, first, last, &begin, &end);
    ArgandSpatialClippedSegment result;
    if (inside) {
        const ArgandVec3 view[3] = {first, last, {0,0,0}};
        segment_vertex(projection, view, &begin, &result.first);
        segment_vertex(projection, view, &end, &result.last);
    }
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    *visible = inside;
    if (inside) *out = result;
    return ARGAND_RESULT_OK;
}

typedef struct ArgandSpatialClipCorner {
    ArgandSpatialPlane first, second, incoming;
} ArgandSpatialClipCorner;

typedef struct ArgandSpatialClipLoop {
    ArgandSpatialClipCorner corners[ARGAND_SPATIAL_CLIP_MAX_VERTICES];
    size_t count;
} ArgandSpatialClipLoop;

static void scores(const ArgandSpatialProjection *projection, ArgandSpatialPlane plane,
                   const ArgandVec3 view[3], ArgandSpatialExact out[3])
{
    for (unsigned i = 0; i < 3; ++i) {
        if (plane >= ARGAND_SPATIAL_WEIGHT_A)
            argand_spatial_exact_number(&out[i], i == (unsigned)(plane-ARGAND_SPATIAL_WEIGHT_A), 0);
        else
            argand_spatial_plane_score(projection, plane, view[i], &out[i]);
    }
}

static bool corner_weights(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                            const ArgandSpatialClipCorner *corner, ArgandSpatialWeights *out)
{
    ArgandSpatialExact first[3], second[3];
    scores(projection, corner->first, view, first);
    scores(projection, corner->second, view, second);
    return argand_spatial_intersect_weights(first, second, out);
}

static int evaluate_boundary(const ArgandSpatialExact boundary[3], const ArgandSpatialWeights *weights)
{
    ArgandSpatialExact accumulated;
    argand_spatial_exact_number(&accumulated, 0, 0);
    for (unsigned i = 0; i < 3; ++i) {
        ArgandSpatialExact product, sum;
        argand_spatial_exact_multiply(&product, &boundary[i], &weights->value[i]);
        argand_spatial_exact_add(&sum, &accumulated, &product);
        argand_spatial_exact_copy(&accumulated, &sum);
    }
    return argand_spatial_exact_sign(&accumulated);
}

static ArgandResult clip_loop(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                              ArgandSpatialPlane clip, ArgandSpatialClipLoop *loop)
{
    ArgandSpatialExact boundary[3];
    int signs[ARGAND_SPATIAL_CLIP_MAX_VERTICES];
    bool positive = false, negative = false;
    scores(projection, clip, view, boundary);
    if (!boundary[0].negative && !boundary[1].negative && !boundary[2].negative)
        return ARGAND_RESULT_OK;
    for (size_t i = 0; i < loop->count; ++i) {
        ArgandSpatialWeights weights;
        if (!corner_weights(projection, view, &loop->corners[i], &weights)) return ARGAND_RESULT_OUT_OF_RANGE;
        signs[i] = evaluate_boundary(boundary, &weights);
        positive |= signs[i] > 0;
        negative |= signs[i] < 0;
    }
    if (!negative) return ARGAND_RESULT_OK;
    if (!positive) { loop->count = 0; return ARGAND_RESULT_OK; }

    ArgandSpatialClipLoop cut = {0};
    for (size_t i = 0; i < loop->count; ++i) {
        ArgandSpatialClipCorner corner = loop->corners[i];
        const int before = signs[i ? i-1 : loop->count-1], now = signs[i];
        if (before*now < 0) {
            if (cut.count == ARGAND_SPATIAL_CLIP_MAX_VERTICES) return ARGAND_RESULT_OUT_OF_RANGE;
            const ArgandSpatialPlane incoming = before < 0 ? clip : corner.incoming;
            cut.corners[cut.count++] = (ArgandSpatialClipCorner){corner.incoming, clip, incoming};
        }
        if (now >= 0) {
            if (cut.count == ARGAND_SPATIAL_CLIP_MAX_VERTICES) return ARGAND_RESULT_OUT_OF_RANGE;
            if (before < 0 && now == 0) corner.incoming = clip;
            cut.corners[cut.count++] = corner;
        }
    }
    *loop = cut;
    return ARGAND_RESULT_OK;
}

static ArgandResult publish_corners(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                                    const ArgandSpatialClipLoop *loop, ArgandSpatialClippedPolygon *out)
{
    out->count = loop->count < 3 ? 0 : loop->count;
    for (size_t i = 0; i < out->count; ++i) {
        ArgandSpatialWeights weights;
        if (!corner_weights(projection, view, &loop->corners[i], &weights)) return ARGAND_RESULT_OUT_OF_RANGE;
        argand_spatial_clipped_vertex(projection, view, &weights, &out->vertices[i]);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult triangle_result(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                                    ArgandSpatialClippedPolygon *out)
{
    /* Each corner is an intersection of two original boundary lines in
     * barycentric space. Keep those line identities through every cut so
     * intersections never depend on a previously rounded vertex. */
    ArgandSpatialClipLoop loop = {{
        {ARGAND_SPATIAL_WEIGHT_B, ARGAND_SPATIAL_WEIGHT_C, ARGAND_SPATIAL_WEIGHT_B},
        {ARGAND_SPATIAL_WEIGHT_C, ARGAND_SPATIAL_WEIGHT_A, ARGAND_SPATIAL_WEIGHT_C},
        {ARGAND_SPATIAL_WEIGHT_A, ARGAND_SPATIAL_WEIGHT_B, ARGAND_SPATIAL_WEIGHT_A}
    }, 3};
    for (ArgandSpatialPlane plane = ARGAND_SPATIAL_NEAR; plane <= ARGAND_SPATIAL_TOP && loop.count >= 3; ++plane) {
        const ArgandResult result = clip_loop(projection, view, plane, &loop);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return publish_corners(projection, view, &loop, out);
}

ArgandResult argand_spatial_clip_triangle(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                                   ArgandSpatialClippedPolygon *out)
{
    if (!view || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    const ArgandResult begun = argand_spatial_begin_projection(projection, &saved);
    if (begun != ARGAND_RESULT_OK) return begun;
    if (!argand_spatial_finite_vec(view[0]) || !argand_spatial_finite_vec(view[1]) || !argand_spatial_finite_vec(view[2]))
        return argand_spatial_end_projection(&saved, ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialClippedPolygon result = {0};
    const ArgandResult status = triangle_result(projection, view, &result);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}
