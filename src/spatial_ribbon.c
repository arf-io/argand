#include <argand/spatial_ribbon.h>

#include "math_source_internal.h"

#include <math.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static ArgandVec3 add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static ArgandVec3 scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static ArgandVec3 cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static ArgandVec3 unit_with(const ArgandMath *math, ArgandVec3 v) { return scale(v,1/argand_math_root(math,dot(v,v))); }
static bool finite3(ArgandVec3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

/* The (sampled) polyline the strip follows. */
typedef struct Line {
    const ArgandRibbonOptions *o;
    size_t n, sub;
    double width;
} Line;

static ArgandVec3 catmull(ArgandVec3 a, ArgandVec3 b, ArgandVec3 c, ArgandVec3 d, double t)
{
    const ArgandVec3 first = scale(b,2), second = scale(sub(c,a),t);
    const ArgandVec3 third = scale(add(sub(scale(a,2),scale(b,5)),sub(scale(c,4),d)),t*t);
    const ArgandVec3 fourth = scale(add(sub(scale(b,3),a),sub(d,scale(c,3))),t*t*t);
    return scale(add(add(first,second),add(third,fourth)),.5);
}

static double control_width(const Line *l, size_t i) { return l->o->widths ? l->o->widths[i] : l->width; }

static ArgandVec3 line_point(const Line *l, size_t j)
{
    const ArgandRibbonOptions *o = l->o;
    if (l->sub <= 1) return o->points[j];
    const size_t n = o->count, i = j/l->sub, k = j%l->sub;
    if (i >= n || !k) return o->points[i < n ? i : n-1];
    const size_t prev = o->closed ? (i+n-1)%n : (i ? i-1 : 0), next = (i+1)%n;
    const size_t after = o->closed ? (i+2)%n : (i+2 < n ? i+2 : n-1);
    return catmull(o->points[prev],o->points[i],o->points[next],o->points[after],(double)k/(double)l->sub);
}

static double line_width(const Line *l, size_t j)
{
    if (l->sub <= 1) return control_width(l,j);
    const size_t n = l->o->count, i = j/l->sub, k = j%l->sub;
    if (i >= n) return control_width(l,n-1);
    const double a = control_width(l,i), b = control_width(l,(i+1)%n);
    return a+(b-a)*((double)k/(double)l->sub);
}

ArgandResult argand_ribbon_triangles(const ArgandRibbonOptions *options, ArgandVec3 *vertices, size_t capacity, size_t *count)
{
    if (!options || !count || !options->points || !argand_math_valid(options->math)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t controls = options->count;
    const bool closed = options->closed;
    if (controls < (closed ? 3u : 2u) || controls > SIZE_MAX/(12*64)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool curved = options->interpolation == ARGAND_RIBBON_CATMULL_ROM;
    if ((options->interpolation != ARGAND_RIBBON_LINEAR && !curved) || (!curved && options->subdivisions) ||
        options->subdivisions > 64) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double width = options->width == 0 ? 1 : options->width;
    const double limit = options->miter_limit == 0 ? 4 : options->miter_limit;
    ArgandVec3 up = options->up;
    if (up.x == 0 && up.y == 0 && up.z == 0) up = (ArgandVec3){0,1,0};
    if (!finite3(up) || dot(up,up) < 1e-16 || !(width > 0) || !isfinite(width) || !(limit >= 1) || !isfinite(limit))
        return ARGAND_RESULT_INVALID_ARGUMENT;
#define unit(v) unit_with(options->math,(v))
    up = unit(up);
    for (size_t i = 0; i < controls; ++i) {
        if (!finite3(options->points[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (options->widths && (!(options->widths[i] > 0) || !isfinite(options->widths[i]))) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const Line line = {options,controls,curved ? (options->subdivisions ? options->subdivisions : 8) : 1,width};
    const size_t segments = (controls-1+(closed ? 1 : 0))*line.sub, n = segments+(closed ? 0 : 1), needed = segments*6;
    for (size_t i = 0; i < n; ++i)
        if (!finite3(line_point(&line,i))) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < segments; ++i) {
        const ArgandVec3 side = cross(up,sub(line_point(&line,(i+1)%n),line_point(&line,i)));
        if (dot(side,side) < 1e-16) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < n; ++i) {
        if (!closed && (i == 0 || i == n-1)) continue;
        const ArgandVec3 in = unit(cross(up,sub(line_point(&line,i),line_point(&line,(i+n-1)%n))));
        const ArgandVec3 out = unit(cross(up,sub(line_point(&line,(i+1)%n),line_point(&line,i))));
        const ArgandVec3 sum = add(in,out);
        if (dot(sum,sum) < 1e-16) return ARGAND_RESULT_INVALID_ARGUMENT;
        const double alignment = dot(unit(sum),out);
        if (alignment <= 0 || 1/alignment > limit) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    *count = needed;
    if (!vertices || capacity < needed) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    for (size_t s = 0; s < segments; ++s) {
        ArgandVec3 left[2], right[2];
        for (int e = 0; e < 2; ++e) {
            const size_t i = (s+(size_t)e)%n;
            const size_t before = closed ? (i+segments-1)%segments : (i ? i-1 : 0);
            const size_t after = closed ? i%segments : (i < segments ? i : segments-1);
            const ArgandVec3 outgoing = unit(cross(up,sub(line_point(&line,(after+1)%n),line_point(&line,after))));
            ArgandVec3 side = outgoing;
            double factor = 1;
            if (closed || (i > 0 && i < n-1)) {
                const ArgandVec3 incoming = unit(cross(up,sub(line_point(&line,(before+1)%n),line_point(&line,before))));
                side = unit(add(incoming,outgoing));
                factor = 1/dot(side,outgoing);
            }
            const ArgandVec3 point = line_point(&line,i), offset = scale(side,line_width(&line,i)*.5*factor);
            left[e] = add(point,offset);
            right[e] = sub(point,offset);
        }
        ArgandVec3 *t = vertices+s*6;
        t[0] = left[0]; t[1] = right[0]; t[2] = left[1];
        t[3] = right[0]; t[4] = right[1]; t[5] = left[1];
    }
    return ARGAND_RESULT_OK;
#undef unit
}
