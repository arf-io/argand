#include <argand/simulation.h>
#include "simulation_internal.h"
#include "math_source_internal.h"
#include <math.h>
#include "argand_math.h"

/* Every product is rounded on its own so a step reproduces one binary64
 * evaluation order on every compiler. */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

static const double pi = 3.14159265358979323846;

/* The stock trigonometry of angular waves. This is the one seam to switch
 * when the SDK bundles its deterministic math module. */
static void stock_sincos(double radians, double *sine, double *cosine)
{
    *sine = argand_sin(radians);
    *cosine = argand_cos(radians);
}
static void wave_sincos(const ArgandMath *m, double radians, double *sine, double *cosine)
{
    if (!m) { stock_sincos(radians,sine,cosine); return; }
    if (m->sine) *sine = m->sine(m->user,argand_math_in(m,radians,ARGAND_ANGLE_RADIANS));
    else if (!argand_math_source_sin(m,radians,ARGAND_ANGLE_RADIANS,sine)) *sine = argand_sin(radians);
    if (m->cosine) *cosine = m->cosine(m->user,argand_math_in(m,radians,ARGAND_ANGLE_RADIANS));
    else if (!argand_math_source_cos(m,radians,ARGAND_ANGLE_RADIANS,cosine)) *cosine = argand_cos(radians);
}

ArgandResult argand_angular_wave_sample(const ArgandAngularWave *waves, size_t count, ArgandPoint xz, double seconds,
                                        const ArgandMath *math, ArgandWaterWaveSample *out)
{
    if (!out || (count && !waves) || !argand_math_valid(math)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > ARGAND_WATER_MAX_WAVES) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!isfinite(xz.x) || !isfinite(xz.y) || !isfinite(seconds)) return ARGAND_RESULT_INVALID_ARGUMENT;
    double h = 0, dx = 0, dz = 0, velocity = 0, laplacian = 0;
    for (size_t i = 0; i < count; ++i) {
        const ArgandAngularWave w = waves[i];
        if (!isfinite(w.amplitude) || !isfinite(w.kx) || !isfinite(w.kz) || !isfinite(w.omega) || !isfinite(w.phase))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        const double theta = w.kx*xz.x+w.kz*xz.y-w.omega*seconds+w.phase;
        double s, c;
        wave_sincos(math,theta,&s,&c);
        h += w.amplitude*c;
        dx -= w.amplitude*w.kx*s;
        dz -= w.amplitude*w.kz*s;
        velocity += w.amplitude*w.omega*s;
        laplacian -= w.amplitude*(w.kx*w.kx+w.kz*w.kz)*c;
    }
    const double length = sqrt(1+dx*dx+dz*dz);
    const ArgandWaterWaveSample result = {.height=h,.gradient={dx,dz},.normal={-dx/length,1/length,-dz/length},.vertical_velocity=velocity,.laplacian=laplacian};
    if (!isfinite(h) || !isfinite(length) || !isfinite(velocity) || !isfinite(laplacian)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = result;
    return ARGAND_RESULT_OK;
}

static bool finite3(ArgandVec3 v)
{
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

static double clamp(double v, double low, double high)
{
    return v < low ? low : v > high ? high : v;
}

static double step_rate(double steps_per_second)
{
    return steps_per_second == 0 ? 120 : steps_per_second;
}

static bool valid_rate(double steps_per_second)
{
    return isfinite(steps_per_second) && steps_per_second >= 0;
}

static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static ArgandVec3 cross(ArgandVec3 a, ArgandVec3 b)
{
    return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}

static double facet_speed(const ArgandWaterFacet *facet, ArgandVec3 point)
{
    const ArgandVec3 ab = sub(facet->vertices[1],facet->vertices[0]);
    const ArgandVec3 ac = sub(facet->vertices[2],facet->vertices[0]);
    const ArgandVec3 ap = sub(point,facet->vertices[0]);
    const double aa = dot(ab,ab), bb = dot(ac,ac), mixed = dot(ab,ac), denominator = aa*bb-mixed*mixed;
    if (denominator <= 0) return 0;
    const double u = (dot(ap,ab)*bb-dot(ap,ac)*mixed)/denominator;
    const double v = (dot(ap,ac)*aa-dot(ap,ab)*mixed)/denominator;
    const double weights[3] = {1-u-v,u,v};
    double speed = 0;
    for (int i = 0; i < 3; ++i) speed += weights[i]*facet->vertical_velocity[i];
    return speed;
}

ArgandResult argand_water_facets_sample(const ArgandWaterFacet *facets, size_t count, ArgandPoint xz,
                                        bool *found, ArgandWaterSurfacePoint *out)
{
    return argand_water_facets_sample_with(facets,count,xz,NULL,found,out);
}

ArgandResult argand_water_facets_sample_with(const ArgandWaterFacet *facets, size_t count, ArgandPoint xz,
                                             const ArgandMath *math, bool *found, ArgandWaterSurfacePoint *out)
{
    if (!found || !out || (count && !facets) || !isfinite(xz.x) || !isfinite(xz.y) || !argand_math_valid(math))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < count; ++i)
        for (int k = 0; k < 3; ++k)
            if (!finite3(facets[i].vertices[k]) || !isfinite(facets[i].vertical_velocity[k]))
                return ARGAND_RESULT_INVALID_ARGUMENT;
    bool hit = false;
    ArgandWaterSurfacePoint best = {0};
    for (size_t i = 0; i < count; ++i) {
        const ArgandWaterFacet *f = &facets[i];
        const ArgandVec3 a = f->vertices[0], ab = sub(f->vertices[1],a), ac = sub(f->vertices[2],a);
        const double det = ab.x*ac.z-ab.z*ac.x;
        const double scale = argand_math_root(math,(ab.x*ab.x+ab.z*ab.z)*(ac.x*ac.x+ac.z*ac.z));
        if (fabs(det) <= 1e-12*(1+scale)) continue;
        const double u = ((xz.x-a.x)*ac.z-(xz.y-a.z)*ac.x)/det;
        const double v = (ab.x*(xz.y-a.z)-ab.z*(xz.x-a.x))/det;
        if (u < -1e-10 || v < -1e-10 || u+v > 1+1e-10) continue;
        const double height = a.y+u*ab.y+v*ac.y;
        if (hit && height <= best.height) continue;
        ArgandVec3 n = cross(ab,ac);
        const double length = argand_math_root(math,dot(n,n));
        if (length > 1e-12) {
            const double inverse = 1/length;
            n = (ArgandVec3){n.x*inverse,n.y*inverse,n.z*inverse};
        } else {
            n = (ArgandVec3){0,1,0};
        }
        if (n.y < 0) n = (ArgandVec3){n.x*-1,n.y*-1,n.z*-1};
        n = (ArgandVec3){clamp(n.x,-1,1),clamp(n.y,-1,1),clamp(n.z,-1,1)};
        best.height = height;
        best.normal = n;
        best.vertical_velocity = facet_speed(f,(ArgandVec3){xz.x,height,xz.y});
        hit = true;
    }
    *found = hit;
    if (hit) *out = best;
    return ARGAND_RESULT_OK;
}

static ArgandFloatSphereOptions sphere_options(const ArgandFloatSphereOptions *options)
{
    ArgandFloatSphereOptions o = options ? *options : (ArgandFloatSphereOptions){0};
    if (o.radius == 0) o.radius = 1;
    if (o.mass == 0) o.mass = 1000;
    if (o.fluid_density == 0) o.fluid_density = 1000;
    if (o.gravity == 0) o.gravity = 9.81;
    return o;
}

ArgandResult argand_float_sphere_step(const ArgandFloatSphereOptions *options, ArgandFloatSphere *sphere,
                                      const ArgandWaterSurfacePoint *water, double steps_per_second)
{
    if (!sphere || !valid_rate(steps_per_second)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandFloatSphereOptions o = sphere_options(options);
    if (!(o.radius > 0) || !isfinite(o.radius) || !(o.mass > 0) || !isfinite(o.mass) ||
        !(o.fluid_density >= 0) || !isfinite(o.fluid_density) || !(o.gravity >= 0) ||
        !isfinite(o.gravity) || !(o.drag >= 0) || !isfinite(o.drag))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!finite3(sphere->position) || !finite3(sphere->velocity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (water && (!isfinite(water->height) || !finite3(water->normal) || !isfinite(water->vertical_velocity)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const double dt = 1.0/step_rate(steps_per_second);
    ArgandFloatSphere s = *sphere;
    double water_speed = 0;
    s.normal = (ArgandVec3){0,1,0};
    s.immersion = s.buoyant_force = 0;
    if (water) {
        s.normal = water->normal;
        const double r = o.radius;
        const double cap = clamp(r-(s.position.y-water->height)*s.normal.y,0,2*r);
        const double volume = pi*cap*cap*(r-cap/3);
        s.immersion = clamp(volume/(4*pi*r*r*r/3),0,1);
        s.buoyant_force = o.fluid_density*o.gravity*volume;
        water_speed = water->vertical_velocity;
    }
    const double acceleration = s.buoyant_force/o.mass-o.gravity;
    const double drag = o.drag*s.immersion*dt;
    const ArgandVec3 free = {s.velocity.x+0*dt,s.velocity.y+acceleration*dt,s.velocity.z+0*dt};
    const double inverse = 1/(1+drag);
    s.velocity = (ArgandVec3){(free.x+0*drag)*inverse,(free.y+water_speed*drag)*inverse,(free.z+0*drag)*inverse};
    s.position = (ArgandVec3){s.position.x+s.velocity.x*dt,s.position.y+s.velocity.y*dt,s.position.z+s.velocity.z*dt};
    if (!finite3(s.position) || !finite3(s.velocity) || !isfinite(s.buoyant_force)) return ARGAND_RESULT_OUT_OF_RANGE;
    *sphere = s;
    return ARGAND_RESULT_OK;
}

static bool valid_response(const ArgandSurfaceResponseOptions *o)
{
    return o && isfinite(o->wetness_gain) && isfinite(o->evaporation) && isfinite(o->thermal_evaporation) &&
        isfinite(o->heat_gain) && isfinite(o->cooling);
}

static bool valid_state(const ArgandSurfaceResponse *s)
{
    return s && isfinite(s->wetness) && isfinite(s->heat);
}

ArgandResult argand_surface_response_add(ArgandSurfaceResponse *state, double wetness, double heat)
{
    if (!valid_state(state) || !isfinite(wetness) || !isfinite(heat)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (wetness != 0) state->wetness = clamp(state->wetness+wetness,0,1);
    if (heat != 0) state->heat = clamp(state->heat+heat,0,1);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_response_wet(const ArgandSurfaceResponseOptions *options, ArgandSurfaceResponse *state,
                                         double size)
{
    if (!valid_response(options) || !valid_state(state) || !isfinite(size)) return ARGAND_RESULT_INVALID_ARGUMENT;
    state->wetness = clamp(state->wetness+size*options->wetness_gain,0,1);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_response_heat(const ArgandSurfaceResponseOptions *options, ArgandSurfaceResponse *state,
                                          double size, double heat)
{
    if (!valid_response(options) || !valid_state(state) || !isfinite(size) || !isfinite(heat))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    state->heat = clamp(state->heat+size*options->heat_gain*heat,0,1);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_surface_response_step(const ArgandSurfaceResponseOptions *options, ArgandSurfaceResponse *state,
                                          double steps_per_second)
{
    if (!valid_response(options) || !valid_state(state) || !valid_rate(steps_per_second))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const double rate = step_rate(steps_per_second);
    state->wetness = clamp(state->wetness-(options->evaporation+options->thermal_evaporation*state->heat)/rate,0,1);
    state->heat = clamp(state->heat-options->cooling/rate,0,1);
    return ARGAND_RESULT_OK;
}

static bool valid_foam(const ArgandFoamOptions *o)
{
    return o && isfinite(o->source_rate) && o->source_rate >= 0 && isfinite(o->curvature_threshold) &&
        isfinite(o->decay) && o->decay >= 0 && isfinite(o->impact_gain);
}

static bool valid_cell(const ArgandFoamCell *c)
{
    return c && isfinite(c->density) && isfinite(c->generated) && isfinite(c->decayed) && isfinite(c->saturated);
}

ArgandResult argand_foam_add(ArgandFoamCell *cell, double amount)
{
    if (!valid_cell(cell) || !isfinite(amount)) return ARGAND_RESULT_INVALID_ARGUMENT;
    cell->generated += amount;
    cell->density += amount;
    if (cell->density > 1) {
        cell->saturated += cell->density-1;
        cell->density = 1;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_foam_impact(const ArgandFoamOptions *options, ArgandFoamCell *cell, double size, double normal_speed)
{
    if (!valid_foam(options) || !valid_cell(cell) || !isfinite(size) || !isfinite(normal_speed))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_foam_add(cell,options->impact_gain*size*size*fabs(normal_speed));
}

ArgandResult argand_foam_step(const ArgandFoamOptions *options, ArgandFoamCell *cell, double curvature,
                              double steps_per_second)
{
    if (!valid_foam(options) || !valid_cell(cell) || !isfinite(curvature) || !valid_rate(steps_per_second))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const double rate = step_rate(steps_per_second);
    if (options->source_rate > 0) {
        const double excess = fabs(curvature)-options->curvature_threshold;
        if (excess > 0) argand_foam_add(cell,options->source_rate*excess/(1+excess)/rate);
    }
    const double density = cell->density/(1+options->decay/rate);
    cell->decayed += cell->density-density;
    cell->density = density;
    return ARGAND_RESULT_OK;
}

static uint8_t mix_channel(uint8_t from, uint8_t to, double t)
{
    const double x = from, y = to;
    return (uint8_t)(x+(y-x)*t+.5);
}

static ArgandRgba mix(ArgandRgba a, ArgandRgba b, double t)
{
    t = clamp(t,0,1);
    return (ArgandRgba){mix_channel(a.red,b.red,t),mix_channel(a.green,b.green,t),mix_channel(a.blue,b.blue,t),a.alpha};
}

ArgandResult argand_surface_response_shade(const ArgandSurfaceResponseShade *shade, ArgandRgba base, ArgandRgba *out)
{
    if (!shade || !out || !isfinite(shade->wetness) || !isfinite(shade->darkening) || !isfinite(shade->heat) ||
        !isfinite(shade->heat_strength) || !isfinite(shade->foam))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandRgba c = mix(base,shade->wet_color,shade->wetness*shade->darkening);
    c = mix(c,shade->heat_color,shade->heat*shade->heat_strength);
    *out = mix(c,shade->foam_color,shade->foam);
    return ARGAND_RESULT_OK;
}

static bool valid_water(const ArgandWaterCellOptions *o, const ArgandWaterCell *c)
{
    return o && c && (o->method == ARGAND_FLOW_UNIFORMIZED || o->method == ARGAND_FLOW_STEP_EXPONENTIAL) &&
        isfinite(o->capacity) && o->capacity >= 0 && isfinite(c->received) && isfinite(c->stored) &&
        c->stored >= 0;
}

ArgandResult argand_water_cell_sample(const ArgandWaterCellOptions *options, const ArgandWaterCell *cell, ArgandTimeUs now,
                                      ArgandWaterCellSample *out)
{
    if (!valid_water(options,cell) || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (now < cell->at_us) return ARGAND_RESULT_WRONG_PHASE;
    double stored = cell->stored;
    if (options->evaporation_us) {
        const double tau = options->evaporation_us/1000000.0, elapsed = (now-cell->at_us)/1000000.0;
        double rate = elapsed > 0 ? clamp(-argand_expm1(-elapsed/tau),0,1) : 0;
        if (options->method == ARGAND_FLOW_STEP_EXPONENTIAL) {
            const ArgandFlow flow = {.method=ARGAND_FLOW_STEP_EXPONENTIAL};
            argand_flow_step_response(&flow,&tau,1,elapsed,&rate);
        }
        stored *= 1-rate;
    }
    const double capacity = options->capacity == 0 ? 1 : options->capacity;
    *out = (ArgandWaterCellSample){.received=cell->received,.stored=stored,.wetness=clamp(stored/capacity,0,1)};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_water_cell_receive(const ArgandWaterCellOptions *options, ArgandWaterCell *cell, double volume, ArgandTimeUs now)
{
    if (!isfinite(volume) || volume < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandWaterCellSample at;
    const ArgandResult status = argand_water_cell_sample(options,cell,now,&at);
    if (status != ARGAND_RESULT_OK) return status;
    *cell = (ArgandWaterCell){.received=at.received+volume,.stored=at.stored+volume,.at_us=now};
    return ARGAND_RESULT_OK;
}

static bool same_point(ArgandVec3 a, ArgandVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

/* The other triangle sharing edge k of triangle i: -1 none, -2 several. */
static long foam_neighbour(const ArgandWaterTriangle *t, size_t count, size_t i, int k)
{
    const ArgandVec3 a = t[i].vertices[k], b = t[i].vertices[(k+1)%3];
    long result = -1;
    for (size_t o = 0; o < count; ++o) {
        if (o == i) continue;
        for (int e = 0; e < 3; ++e) {
            const ArgandVec3 c = t[o].vertices[e], d = t[o].vertices[(e+1)%3];
            if ((same_point(a,c) && same_point(b,d)) || (same_point(a,d) && same_point(b,c))) {
                if (result >= 0) return -2;
                result = (long)o;
            }
        }
    }
    return result;
}

static double projected_area(const ArgandWaterTriangle *t)
{
    return fabs(cross(sub(t->vertices[1],t->vertices[0]),sub(t->vertices[2],t->vertices[0])).y)/2;
}

ArgandResult argand_foam_transport(const ArgandWaterTriangle *triangles, size_t count, ArgandPoint velocity, ArgandFoamCell *cells,
                                   ArgandFoamTransfer *transfers, double steps_per_second)
{
    if ((count && (!triangles || !cells)) || !isfinite(velocity.x) || !isfinite(velocity.y) ||
        !valid_rate(steps_per_second)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > ARGAND_FLOW_PRISM_MAX_SOURCES) return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        if (!valid_cell(&cells[i]) || !finite3(triangles[i].vertices[0]) || !finite3(triangles[i].vertices[1]) ||
            !finite3(triangles[i].vertices[2])) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (velocity.x == 0 && velocity.y == 0) continue;
        if (projected_area(&triangles[i]) < 1e-12) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (int k = 0; k < 3; ++k)
            if (foam_neighbour(triangles,count,i,k) == -2) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (velocity.x == 0 && velocity.y == 0) return ARGAND_RESULT_OK;
    bool active = false;
    for (size_t i = 0; i < count && !active; ++i) active = cells[i].density != 0;
    if (!active) return ARGAND_RESULT_OK;
    const double rate_scale = step_rate(steps_per_second);
    double delta[ARGAND_FLOW_PRISM_MAX_SOURCES] = {0};
    for (size_t i = 0; i < count; ++i) {
        if (!cells[i].density) continue;
        const ArgandWaterTriangle *t = &triangles[i];
        const double area = projected_area(t);
        const double third = 1.0/3;
        const ArgandVec3 sum = {t->vertices[0].x+t->vertices[1].x+t->vertices[2].x,0,
                                t->vertices[0].z+t->vertices[1].z+t->vertices[2].z};
        const ArgandVec3 middle = {sum.x*third,0,sum.z*third};
        double amounts[3] = {0}, total = 0;
        long targets[3];
        for (int k = 0; k < 3; ++k) {
            const long to = foam_neighbour(triangles,count,i,k);
            targets[k] = to;
            if (to < 0) continue;
            const ArgandVec3 a = t->vertices[k], b = t->vertices[(k+1)%3];
            double nx = -(b.z-a.z), nz = b.x-a.x;
            const ArgandWaterTriangle *o = &triangles[to];
            const double nextx = (o->vertices[0].x+o->vertices[1].x+o->vertices[2].x)*third;
            const double nextz = (o->vertices[0].z+o->vertices[1].z+o->vertices[2].z)*third;
            if (nx*(nextx-middle.x)+nz*(nextz-middle.z) < 0) { nx = -nx; nz = -nz; }
            const double rate = (velocity.x*nx+velocity.y*nz)/area;
            if (rate > 0) { amounts[k] = rate/rate_scale; total += amounts[k]; }
        }
        const double scale = cells[i].density/(total > 1 ? total : 1);
        for (int k = 0; k < 3; ++k) {
            if (!(amounts[k] > 0)) continue;
            const double amount = amounts[k]*scale;
            const size_t to = (size_t)targets[k];
            delta[i] -= amount;
            delta[to] += amount;
            if (transfers) { transfers[i].outgoing += amount; transfers[to].incoming += amount; }
        }
    }
    for (size_t i = 0; i < count; ++i) {
        ArgandFoamCell *f = &cells[i];
        f->density += delta[i];
        if (f->density < 0) f->density = 0;
        if (f->density > 1) { f->saturated += f->density-1; f->density = 1; }
    }
    return ARGAND_RESULT_OK;
}
