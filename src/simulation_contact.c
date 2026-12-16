#include "simulation_internal.h"
#include "math_source_internal.h"

#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

static ArgandVec3 v_add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static ArgandVec3 v_sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static ArgandVec3 v_scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static double v_dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static ArgandVec3 v_cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }

typedef struct Sweep {
    const ArgandSurfaceSweepOptions *options;
} Sweep;

static ArgandVec3 v_unit(const Sweep *s, ArgandVec3 v)
{
    const double length = argand_math_root(s->options->math,v_dot(v,v));
    return length > 1e-12 ? v_scale(v,1/length) : (ArgandVec3){0,1,0};
}

static bool moving(const ArgandSurfaceCollider *c) { return c->waves && c->wave_count; }

static ArgandResult wave_at(const Sweep *s, const ArgandSurfaceCollider *c, ArgandVec3 rest, double seconds,
                            double *height, double *velocity)
{
    ArgandWaterWaveSample w;
    const ArgandResult r = argand_angular_wave_sample(c->waves,c->wave_count,(ArgandPoint){rest.x,rest.z},seconds,
                                                      s->options->math,&w);
    if (r != ARGAND_RESULT_OK) return r;
    *height = w.height;
    *velocity = w.vertical_velocity;
    return ARGAND_RESULT_OK;
}

/* A fixed triangle: Moller-Trumbore with relative tolerances; the normal
 * faces against the motion. */
static bool static_hit(const Sweep *s, const ArgandVec3 *t, ArgandVec3 from, ArgandVec3 delta, double *fraction, ArgandVec3 *normal)
{
    const ArgandVec3 e1 = v_sub(t[1],t[0]), e2 = v_sub(t[2],t[0]), p = v_cross(delta,e2);
    const double determinant = v_dot(e1,p);
    const double scale = argand_math_root(s->options->math,v_dot(e1,e1)*v_dot(e2,e2)*v_dot(delta,delta));
    if (fabs(determinant) <= scale*1e-12) return false;
    const ArgandVec3 offset = v_sub(from,t[0]);
    const double inverse = 1/determinant, u = v_dot(offset,p)*inverse;
    if (u < -1e-10 || u > 1+1e-10) return false;
    const ArgandVec3 q = v_cross(offset,e1);
    const double v = v_dot(delta,q)*inverse;
    if (v < -1e-10 || u+v > 1+1e-10) return false;
    const double at = v_dot(e2,q)*inverse;
    if (at < 0 || at > 1) return false;
    *fraction = at;
    *normal = v_unit(s,v_cross(e1,e2));
    if (v_dot(*normal,delta) > 0) *normal = v_scale(*normal,-1);
    return true;
}

typedef struct WaveSweep {
    const Sweep *sweep;
    const ArgandSurfaceCollider *collider;
    ArgandVec3 from, delta;
    double start, duration, weights[3], rates[3];
} WaveSweep;

/* Height of the swept point above the displaced triangle at a fraction of
 * the step, with its derivative, the displaced triangle and its speed. */
static ArgandResult gap(const WaveSweep *q, double fraction, double *out, double *derivative, ArgandVec3 *shape,
                        ArgandVec3 *surface_velocity)
{
    const ArgandVec3 *base = q->collider->vertices;
    double y = 0, dy = 0, velocity = 0;
    const double seconds = q->start+fraction*q->duration;
    for (int k = 0; k < 3; ++k) {
        double height, speed;
        const ArgandResult r = wave_at(q->sweep,q->collider,base[k],seconds,&height,&speed);
        if (r != ARGAND_RESULT_OK) return r;
        const double weight = q->weights[k]+q->rates[k]*fraction;
        ArgandVec3 point = base[k];
        point.y += height;
        y += weight*point.y;
        dy += q->rates[k]*point.y+weight*q->duration*speed;
        velocity += weight*speed;
        if (shape) shape[k] = point;
    }
    if (derivative) *derivative = q->delta.y-dy;
    if (surface_velocity) *surface_velocity = (ArgandVec3){0,velocity,0};
    *out = q->from.y+fraction*q->delta.y-y;
    return ARGAND_RESULT_OK;
}

/* A wave-lifted triangle: bracket the time the point is inside the
 * triangle's xz projection, then subdivide left first with a bound on the
 * gap's slope and curvature until the crossing is within 1e-10. */
static ArgandResult wave_hit(const Sweep *s, const ArgandSurfaceCollider *c, ArgandVec3 from, ArgandVec3 to, double start,
                             double duration, double maximum, bool *found, ArgandSurfaceHit *out)
{
    *found = false;
    const ArgandVec3 *base = c->vertices;
    const ArgandVec3 ab = v_sub(base[1],base[0]), ac = v_sub(base[2],base[0]), ap = v_sub(from,base[0]);
    const ArgandVec3 delta = v_sub(to,from);
    const double determinant = ab.x*ac.z-ab.z*ac.x;
    if (determinant == 0) {
        ArgandVec3 normal = v_unit(s,v_cross(ab,ac));
        const double direction = v_dot(normal,delta);
        if (direction == 0) return ARGAND_RESULT_OK;
        const double at = -v_dot(normal,ap)/direction;
        if (at < 0 || at > maximum) return ARGAND_RESULT_OK;
        ArgandVec3 points[3] = {base[0],base[1],base[2]};
        double velocities[3];
        for (int k = 0; k < 3; ++k) {
            double height;
            const ArgandResult r = wave_at(s,c,points[k],start+at*duration,&height,&velocities[k]);
            if (r != ARGAND_RESULT_OK) return r;
            points[k].y += height;
        }
        const ArgandVec3 point = v_add(from,v_scale(delta,at)), e1 = v_sub(points[1],points[0]);
        const ArgandVec3 e2 = v_sub(points[2],points[0]), offset = v_sub(point,points[0]);
        const double aa = v_dot(e1,e1), bb = v_dot(e2,e2), cross = v_dot(e1,e2), denominator = aa*bb-cross*cross;
        if (denominator <= 0) return ARGAND_RESULT_OK;
        const double u = (v_dot(offset,e1)*bb-v_dot(offset,e2)*cross)/denominator;
        const double v = (v_dot(offset,e2)*aa-v_dot(offset,e1)*cross)/denominator;
        if (u < 0 || v < 0 || u+v > 1) return ARGAND_RESULT_OK;
        if (direction > 0) normal = v_scale(normal,-1);
        *out = (ArgandSurfaceHit){.fraction=at,.position=point,.normal=normal,
                                  .surface_velocity={0,(1-u-v)*velocities[0]+u*velocities[1]+v*velocities[2],0}};
        *found = true;
        return ARGAND_RESULT_OK;
    }
    WaveSweep q = {.sweep=s,.collider=c,.from=from,.delta=delta,.start=start,.duration=duration};
    q.weights[1] = (ap.x*ac.z-ap.z*ac.x)/determinant;
    q.weights[2] = (ab.x*ap.z-ab.z*ap.x)/determinant;
    q.weights[0] = 1-q.weights[1]-q.weights[2];
    q.rates[1] = (delta.x*ac.z-delta.z*ac.x)/determinant;
    q.rates[2] = (ab.x*delta.z-ab.z*delta.x)/determinant;
    q.rates[0] = -q.rates[1]-q.rates[2];
    double low = 0, high = maximum;
    for (int k = 0; k < 3; ++k) {
        if (q.rates[k] == 0) {
            if (q.weights[k] < -1e-10) return ARGAND_RESULT_OK;
        } else {
            const double edge = -q.weights[k]/q.rates[k];
            if (q.rates[k] > 0) { if (edge > low) low = edge; }
            else if (edge < high) high = edge;
        }
    }
    if (low > high || high < 0 || low > maximum) return ARGAND_RESULT_OK;
    if (low < 0) low = 0;
    if (high > maximum) high = maximum;
    double amplitude = 0, speed = 0, acceleration = 0;
    for (size_t i = 0; i < c->wave_count; ++i) {
        const ArgandAngularWave *w = &c->waves[i];
        amplitude += fabs(w->amplitude);
        speed += fabs(w->amplitude*w->omega);
        acceleration += fabs(w->amplitude*w->omega*w->omega);
    }
    const double rates = fabs(q.rates[0])+fabs(q.rates[1])+fabs(q.rates[2]);
    const double limit = fabs(delta.y-q.rates[0]*base[0].y-q.rates[1]*base[1].y-q.rates[2]*base[2].y)+
        amplitude*rates+duration*speed;
    if (limit < 1e-14) return ARGAND_RESULT_OK;
    const double second = 2*duration*speed*rates+duration*duration*acceleration;
    struct { double low, high, left, right; } stack[64];
    size_t size = 1;
    unsigned work = 0;
    ArgandResult r;
    stack[0].low = low;
    stack[0].high = high;
    if ((r = gap(&q,low,&stack[0].left,NULL,NULL,NULL)) != ARGAND_RESULT_OK) return r;
    if ((r = gap(&q,high,&stack[0].right,NULL,NULL,NULL)) != ARGAND_RESULT_OK) return r;
    while (size) {
        if (++work > 4096) return ARGAND_RESULT_OUT_OF_RANGE;
        --size;
        const double a = stack[size].low, b = stack[size].high, ga = stack[size].left, gb = stack[size].right;
        const double mid = (a+b)*.5, error = second*(b-a)*(b-a)/8+1e-12;
        if ((ga > error && gb > error) || (ga < -error && gb < -error)) continue;
        double g;
        if ((r = gap(&q,mid,&g,NULL,NULL,NULL)) != ARGAND_RESULT_OK) return r;
        if (fabs(g) > limit*(b-a)*.5+1e-12) continue;
        if (b-a <= 1e-10) {
            if (mid <= 1e-10 || (ga > 0 && gb > 0) || (ga < 0 && gb < 0)) continue;
            double derivative, ignored;
            ArgandVec3 shape[3], velocity;
            if ((r = gap(&q,mid,&ignored,&derivative,shape,&velocity)) != ARGAND_RESULT_OK) return r;
            if (fabs(derivative) < 1e-12) continue;
            ArgandVec3 normal = v_unit(s,v_cross(v_sub(shape[1],shape[0]),v_sub(shape[2],shape[0])));
            const ArgandVec3 relative = v_sub(v_scale(delta,1/duration),velocity);
            if (v_dot(normal,relative) > 0) normal = v_scale(normal,-1);
            *out = (ArgandSurfaceHit){.fraction=mid,.position=v_add(from,v_scale(delta,mid)),.normal=normal,
                                      .surface_velocity=velocity};
            *found = true;
            return ARGAND_RESULT_OK;
        }
        if (size+2 > 64) return ARGAND_RESULT_OUT_OF_RANGE;
        stack[size].low = mid; stack[size].high = b; stack[size].left = g; stack[size++].right = gb;
        stack[size].low = a; stack[size].high = mid; stack[size].left = ga; stack[size++].right = g;
    }
    return ARGAND_RESULT_OK;
}

static bool earlier(const ArgandSurfaceHit *hit, size_t index, bool found, const ArgandSurfaceHit *best)
{
    return !found || hit->fraction < best->fraction-1e-12 ||
        (fabs(hit->fraction-best->fraction) <= 1e-12 && index < best->collider);
}

static ArgandResult sweep(const Sweep *s, ArgandVec3 first, ArgandVec3 last, double start, double duration, bool *found,
                          ArgandSurfaceHit *out)
{
    const ArgandSurfaceSweepOptions *o = s->options;
    const ArgandVec3 delta = v_sub(last,first);
    ArgandSurfaceHit best = {.fraction=2};
    bool any = false;
    if (v_dot(delta,delta) != 0)
        for (size_t i = 0; i < o->count; ++i) {
            const ArgandSurfaceCollider *c = &o->colliders[i];
            if (moving(c)) continue;
            ArgandSurfaceHit hit = {.collider=i,.surface=c->surface};
            if (!static_hit(s,c->vertices,first,delta,&hit.fraction,&hit.normal)) continue;
            if (earlier(&hit,i,any,&best)) { best = hit; any = true; }
        }
    if (any) best.position = v_add(first,v_scale(delta,best.fraction));
    if (duration > 0)
        for (size_t i = 0; i < o->count; ++i) {
            const ArgandSurfaceCollider *c = &o->colliders[i];
            if (!moving(c)) continue;
            ArgandSurfaceHit hit;
            bool hit_found;
            const ArgandResult r = wave_hit(s,c,first,last,start,duration,any ? best.fraction : 1,&hit_found,&hit);
            if (r != ARGAND_RESULT_OK) return r;
            hit.collider = i;
            hit.surface = c->surface;
            if (hit_found && earlier(&hit,i,any,&best)) { best = hit; any = true; }
        }
    *found = any;
    if (any) *out = best;
    return ARGAND_RESULT_OK;
}

static bool valid_sweep(const ArgandSurfaceSweepOptions *o)
{
    if (!o || (o->count && !o->colliders) || !argand_math_valid(o->math)) return false;
    for (size_t i = 0; i < o->count; ++i) {
        const ArgandSurfaceCollider *c = &o->colliders[i];
        if (!argand_simulation_vector(c->vertices[0]) || !argand_simulation_vector(c->vertices[1]) ||
            !argand_simulation_vector(c->vertices[2]) || (c->wave_count && !c->waves) ||
            c->wave_count > ARGAND_WATER_MAX_WAVES) return false;
    }
    return true;
}

ArgandResult argand_surface_sweep(const ArgandSurfaceSweepOptions *options, ArgandVec3 first, ArgandVec3 last, double start,
                                  double duration, bool *found, ArgandSurfaceHit *out)
{
    if (!found || !out || !valid_sweep(options) || !argand_simulation_vector(first) || !argand_simulation_vector(last) ||
        !isfinite(start) || !isfinite(duration) || duration < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const Sweep s = {options};
    bool any = false;
    ArgandSurfaceHit hit;
    ArgandResult r = sweep(&s,first,last,start,duration,&any,&hit);
    r = argand_simulation_finish(&saved,r);
    if (r != ARGAND_RESULT_OK) return r;
    *found = any;
    if (any) *out = hit;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_sweep(const ArgandParticleSweepOptions *options, ArgandVec3 position, ArgandVec3 velocity, double start,
                                   double duration, ArgandParticleSweep *out)
{
    if (!options || !out || !options->contact || !valid_sweep(&options->sweep) || !argand_simulation_vector(position) ||
        !argand_simulation_vector(velocity) || !isfinite(start) || !isfinite(duration) || !(duration > 0) ||
        !isfinite(options->separation) || options->separation < 0 || options->max_contacts > 64)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned contacts = options->max_contacts ? options->max_contacts : 4;
    const double separation = options->separation != 0 ? options->separation : .001;
    const Sweep s = {&options->sweep};
    ArgandParticleSweep result = {0};
    double remaining = duration;
    ArgandVec3 current = position, v = velocity;
    for (unsigned k = 0; k < contacts; ++k) {
        const ArgandVec3 target = v_add(current,v_scale(v,remaining));
        fenv_t saved;
        if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        bool found = false;
        ArgandSurfaceHit hit;
        ArgandResult r = sweep(&s,current,target,start+(duration-remaining),remaining,&found,&hit);
        r = argand_simulation_finish(&saved,r);
        if (r != ARGAND_RESULT_OK) return r;
        if (!found) {
            result.position = target;
            result.velocity = v;
            *out = result;
            return ARGAND_RESULT_OK;
        }
        current = v_add(hit.position,v_scale(hit.normal,separation));
        ++result.contacts;
        ArgandContactResponse response = {.action=ARGAND_CONTACT_REFLECT,.restitution=0,.friction=0};
        r = options->contact(options->user,&hit,v,current,&response);
        if (r != ARGAND_RESULT_OK) return r;
        if (response.action == ARGAND_CONTACT_STOP) {
            result.position = current;
            result.velocity = v;
            result.stopped = true;
            *out = result;
            return ARGAND_RESULT_OK;
        }
        if (response.action != ARGAND_CONTACT_REFLECT) return ARGAND_RESULT_CALLBACK_FAILED;
        const ArgandVec3 relative = v_sub(v,hit.surface_velocity);
        const double normal_speed = v_dot(relative,hit.normal);
        if (normal_speed < 0) {
            const ArgandVec3 tangent = v_sub(relative,v_scale(hit.normal,normal_speed));
            v = v_add(hit.surface_velocity,v_sub(v_scale(tangent,1-response.friction),
                                                 v_scale(hit.normal,normal_speed*response.restitution)));
        }
        remaining *= 1-hit.fraction;
        if (remaining <= 1e-12) {
            result.position = current;
            result.velocity = v;
            *out = result;
            return ARGAND_RESULT_OK;
        }
    }
    result.position = current;
    result.velocity = v;
    result.exhausted = true;
    *out = result;
    return ARGAND_RESULT_OK;
}
