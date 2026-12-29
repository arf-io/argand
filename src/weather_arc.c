/* Electrical arcs: a tree of points grows from its root at a leader speed,
 * every branch starting when the leader reaches its parent, holds, then
 * fades, optionally repeating. Each straight segment is redrawn 30 times a
 * second as twelve jittered steps across its direction, and the whole arc
 * flickers on the same clock. Drawn as layer raster lines. */
#include "weather_internal.h"
#include "allocator.h"
#include "layer_raster_internal.h"

#include <stddef.h>

ARGAND_DECLARE_ALIGNMENT(double);

static double unit(uint32_t seed, uint32_t index, uint32_t salt)
{
    return (argand_hash32(seed^(index*0x9e3779b9u)^(salt*0x85ebca6bu)) >> 8)/16777216.0;
}

static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static ArgandVec3 add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static ArgandVec3 scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static ArgandVec3 cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static ArgandVec3 normal(ArgandVec3 v)
{
    const double l = argand_newton_sqrt(dot(v,v));
    return l > 1e-12 ? scale(v,1/l) : (ArgandVec3){0,1,0};
}
static ArgandVec3 at(const ArgandWeatherArc *a, int i) { return a->points[i].position; }

static bool bounded(double v) { return v >= -1e300 && v <= 1e300; }

static bool arc_valid(const ArgandWeatherArc *a)
{
    if ((a->count && !a->points) || a->count > (uint32_t)INT32_MAX || !(a->speed > 0 && a->speed <= 1e12) || !(a->jitter >= 0 && a->jitter <= 1e6) ||
        !(a->alpha >= 0 && a->alpha <= 1) || !(a->flicker >= 0 && a->flicker <= 1))
        return false;
    for (uint32_t i = 0; i < a->count; ++i) {
        const ArgandVec3 p = a->points[i].position;
        if (!bounded(p.x) || !bounded(p.y) || !bounded(p.z)) return false;
        if (!i) continue;
        const int parent = a->points[i].parent;
        if (parent < 0 || parent >= (int)i) return false;
        const ArgandVec3 d = sub(p,a->points[parent].position);
        if (!(dot(d,d) >= 1e-16)) return false;
    }
    return true;
}

/* distance holds count values; the first is zero. */
static ArgandResult draw_arc(const ArgandWeatherView *v, const ArgandWeatherArc *a, ArgandLayerRaster *raster,
                             const ArgandLayerCamera *camera, double *distance)
{
    const ArgandLayerCamera view = *camera;
    double maximum = 0;
    for (uint32_t i = 1; i < a->count; ++i) {
        const ArgandVec3 d = sub(at(a,(int)i),at(a,a->points[i].parent));
        distance[i] = distance[a->points[i].parent]+argand_newton_sqrt(dot(d,d));
        if (distance[i] > maximum) maximum = distance[i];
    }
    uint64_t age = v->now > a->start_us ? (uint64_t)(v->now - a->start_us) : 0;
    if (a->period_us) age %= (uint64_t)a->period_us;
    if (age < (uint64_t)a->delay_us) return ARGAND_RESULT_OK;
    const double time = (age-(uint64_t)a->delay_us)/1000000.0, leader_time = maximum/a->speed;
    const double hold = a->hold_us/1000000.0, fade = a->fade_us/1000000.0;
    int phase = time < leader_time ? 1 : time < leader_time+hold ? 2 : fade && time < leader_time+hold+fade ? 3 : 4;
    if (phase == 4) return ARGAND_RESULT_OK;
    const uint32_t seed = a->seed, epoch = (uint32_t)(v->now/33333);
    double opacity = a->alpha*(phase == 3 ? weather_clamp((leader_time+hold+fade-time)/fade,0,1) : 1);
    opacity *= 1-a->flicker*unit(seed,epoch,0);
    if (opacity <= 0) return ARGAND_RESULT_OK;
    const ArgandLayerInk ink = {.color=a->color,.alpha=opacity,.tag={.owner=0x70000000u|a->id,.role=ARGAND_LAYER_DETAIL,.priority=2,.sampling=ARGAND_GLYPHS_BRAILLE}};
    const double leader = time*a->speed;
    for (uint32_t i = 1; i < a->count; ++i) {
        const int parent = a->points[i].parent;
        const double length = distance[i]-distance[parent], fraction = weather_clamp((leader-distance[parent])/length,0,1);
        if (fraction <= 0) continue;
        const ArgandVec3 from = at(a,parent), to = add(from,scale(sub(at(a,(int)i),from),fraction));
        if (!a->jitter) {
            const ArgandResult r = argand_layer_raster_line(raster,&view,from,to,ink);
            if (r != ARGAND_RESULT_OK) return r;
            continue;
        }
        const ArgandVec3 direction = normal(sub(to,from));
        const ArgandVec3 reference = fabs(direction.y) > .9 ? (ArgandVec3){0,0,1} : (ArgandVec3){0,1,0};
        const ArgandVec3 u = normal(cross(direction,reference)), w = normal(cross(direction,u));
        ArgandVec3 last = from;
        for (int point = 1; point <= 12; ++point) {
            const double step = point/12.0;
            ArgandVec3 next = add(from,scale(sub(to,from),step));
            if (point < 12) {
                const uint32_t key = i*32+(uint32_t)point;
                const double envelope = argand_table_sin(step*180)*a->jitter;
                next = add(next,add(scale(u,(unit(seed,key,epoch)*2-1)*envelope),
                                    scale(w,(unit(seed,key,epoch+1)*2-1)*envelope)));
            }
            const ArgandResult r = argand_layer_raster_line(raster,&view,last,next,ink);
            if (r != ARGAND_RESULT_OK) return r;
            last = next;
        }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_weather_arc_draw(const ArgandWeatherView *v, const ArgandWeatherArc *a, ArgandLayerRaster *raster)
{
    ArgandLayerCamera view;
    if (!a || !raster || argand_weather_view_camera(v,&view) || !arc_valid(a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* Each point's distance from the root along the tree: on the stack for small arcs, else from the raster's allocator. */
    enum { LOCAL_POINTS = 64 };
    double local[LOCAL_POINTS] = {0}, *distance = local;
    const ArgandAllocator *allocator = argand_layer_raster_allocator_(raster);
    if (a->count > LOCAL_POINTS) {
#if SIZE_MAX / 8 < INT32_MAX       /* only where a size_t cannot hold the distances (8-byte doubles) of every count arc_valid allows */
        if ((size_t)a->count > SIZE_MAX / sizeof *distance) return ARGAND_RESULT_OUT_OF_RANGE;
#endif
        if (!(distance = argand_allocate(allocator,a->count * sizeof *distance,ARGAND_ALIGNMENT(double))))
            return ARGAND_RESULT_ALLOCATION_FAILED;
        distance[0] = 0;
    }
    const ArgandResult result = draw_arc(v,a,raster,&view,distance);
    if (distance != local) argand_release(allocator,distance,a->count * sizeof *distance,ARGAND_ALIGNMENT(double));
    return result;
}
