#include "simulation_internal.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#include <string.h>
#include "argand_math.h"
#include "simulation_flow_internal.h"

enum { FLOW_STATES = ARGAND_FLOW_MAX_STAGES + 1, FLOW_SERIES_TERMS = 18 };

typedef struct FlowTransition {
    double column[FLOW_STATES][FLOW_STATES];
    double arrival[FLOW_STATES];
} FlowTransition;

/* State k retains water in reservoir k. The final state absorbs outflow.
 * Normalize each column before squaring again so roundoff cannot create
 * or destroy volume as the sampling interval grows. */
static void normalize(double *values, size_t first, size_t last)
{
    double total = 0;
    for (size_t k = first; k <= last; ++k) total += values[k];
    for (size_t k = first; k <= last; ++k) values[k] /= total;
}

static void square_transition(FlowTransition *transition, size_t last)
{
    FlowTransition next = {0};
    for (size_t from = 0; from <= last; ++from) {
        for (size_t via = from; via <= last; ++via) {
            const double probability = transition->column[from][via];
            for (size_t to = via; to <= last; ++to)
                next.column[from][to] += probability*transition->column[via][to];
        }
        normalize(next.column[from],from,last);
    }
    for (size_t to = 0; to <= last; ++to) {
        next.arrival[to] = transition->arrival[to];
        for (size_t from = 0; from <= to; ++from)
            next.arrival[to] += transition->arrival[from]*transition->column[from][to];
        next.arrival[to] *= .5;
    }
    normalize(next.arrival,0,last);
    *transition = next;
}

/* Uniformize each small interval with nonnegative Poisson weights.
 * Average the first column over injection time to handle a constant inlet. */
static void flow_transition(const double *tau, size_t count, double elapsed, FlowTransition *out)
{
    *out = (FlowTransition){0};
    double shortest = tau[0];
    for (size_t i = 1; i < count; ++i) shortest = fmin(shortest,tau[i]);
    double lambda = elapsed/shortest;
    unsigned squares = 0;
    while (lambda > .5) {
        lambda *= .5;
        ++squares;
    }
    double jump[FLOW_STATES] = {0};
    for (size_t i = 0; i < count; ++i) jump[i] = shortest/tau[i];
    for (size_t from = 0; from <= count; ++from) {
        double states[FLOW_STATES] = {0};
        states[from] = 1;
        double poisson = argand_exp(-lambda);
        for (unsigned term = 0; term < FLOW_SERIES_TERMS; ++term) {
            double average = 0;
            if (from == 0) {
                double piece = poisson/(term+1);
                average = piece;
                for (unsigned j = term+2; j <= FLOW_SERIES_TERMS+1; ++j) {
                    piece *= lambda/j;
                    average += piece;
                }
            }
            for (size_t to = from; to <= count; ++to) {
                out->column[from][to] += poisson*states[to];
                if (!from) out->arrival[to] += average*states[to];
            }
            for (size_t to = count; to > from; --to)
                states[to] = states[to]*(1.0-jump[to]) + states[to-1]*jump[to-1];
            states[from] *= 1.0-jump[from];
            poisson *= lambda/(term+1);
        }
        normalize(out->column[from],from,count);
    }
    normalize(out->arrival,0,count);
    for (unsigned i = 0; i < squares; ++i) square_transition(out,count);
}

static double seconds(ArgandTimeUs time)
{
    return (double)(time/UINT64_C(1000000)) + (double)(time%UINT64_C(1000000))/1000000.0;
}

static ArgandFlowPort flow_port(const ArgandFlow *flow, ArgandTimeUs time, const double *tau, size_t count)
{
    ArgandFlowPort result = {0};
    for (size_t i = 0; i < flow->input_count; ++i) {
        const ArgandFlowInput input = flow->inputs[i];
        if (time < input.begin_us) break;
        if (!input.rate) continue;
        const bool feeding = time < input.end_us;
        const double duration = seconds((feeding ? time : input.end_us)-input.begin_us);
        if (!count) {
            result.volume += duration*input.rate;
            if (feeding) result.rate = input.rate;
            continue;
        }

        FlowTransition injection;
        flow_transition(tau,count,duration,&injection);
        double fraction = injection.arrival[count];
        if (feeding) {
            result.rate += input.rate*injection.column[0][count];
        } else {
            FlowTransition drain;
            flow_transition(tau,count,seconds(time-input.end_us),&drain);
            double retained = 0;
            for (size_t j = 0; j < count; ++j) {
                fraction += injection.arrival[j]*drain.column[j][count];
                retained += injection.arrival[j]*drain.column[j][count-1];
            }
            result.rate += input.rate*((duration*retained)/tau[count-1]);
        }
        result.volume += (duration*input.rate)*fmin(fraction,1.0);
    }
    result.rate = fmin(result.rate,ARGAND_SIMULATION_COORDINATE_LIMIT);
    return result;
}

/* The unit-step response of a chain of count linear reservoirs at elapsed
 * seconds, and the outlet rate per unit inlet rate. */
enum { STEP_STATES = ARGAND_FLOW_MAX_STAGES + 2 };
typedef double StepMatrix[STEP_STATES][STEP_STATES];

static void step_multiply(StepMatrix a, StepMatrix b, StepMatrix out, size_t n)
{
    StepMatrix r = {{0}};
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j)
            for (size_t k = 0; k < n; ++k) r[i][j] += a[i][k]*b[k][j];
    memcpy(out,r,sizeof(r));
}

static double clamp_range(double value, double low, double high)
{
    return value < low ? low : value > high ? high : value;
}

double argand_flow_step_response(const ArgandFlow *flow, const double *tau, size_t count, double time, double *rate)
{
    *rate = 0;
    if (time < 0) return 0;
    if (!count) {
        *rate = 1;
        return time;
    }
    if (time == 0) return 0;
    const size_t n = count+2;
    const unsigned terms = flow->series_terms ? flow->series_terms : 24;
    const double threshold = flow->scaling_norm != 0 ? flow->scaling_norm : .25;
    StepMatrix a = {{0}}, e = {{0}}, term = {{0}};
    double norm = time;
    for (size_t i = 0; i < count; ++i) {
        a[i][i] = -time/tau[i];
        if (i) a[i][i-1] = time/tau[i-1];
        else a[0][n-1] = time;
        if (time/tau[i] > norm) norm = time/tau[i];
    }
    a[count][count-1] = time/tau[count-1];
    unsigned squares = 0;
    while (norm > threshold) {
        norm *= .5;
        ++squares;
    }
    double scale = 1;
    for (unsigned k = 0; k < squares; ++k) scale *= .5;
    for (size_t i = 0; i < n; ++i) {
        e[i][i] = term[i][i] = 1;
        for (size_t j = 0; j < n; ++j) a[i][j] *= scale;
    }
    for (unsigned k = 1; k <= terms; ++k) {
        step_multiply(term,a,term,n);
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j) {
                term[i][j] /= k;
                e[i][j] += term[i][j];
            }
    }
    for (unsigned k = 0; k < squares; ++k) step_multiply(e,e,e,n);
    *rate = clamp_range(e[count-1][n-1]/tau[count-1],0,1);
    return clamp_range(e[count][n-1],0,time);
}

static ArgandFlowPort step_port(const ArgandFlow *flow, ArgandTimeUs time, ArgandTimeUs delay, const double *tau, size_t count)
{
    ArgandFlowPort result = {0};
    double rate = 0;
    for (size_t i = 0; i < flow->input_count; ++i) {
        const ArgandFlowInput input = flow->inputs[i];
        const bool ended = time >= input.end_us && input.end_us <= UINT64_MAX-delay && time >= input.end_us+delay;
        const double elapsed = time >= input.begin_us+delay ? (double)(time-input.begin_us-delay)/1000000.0 : -1;
        const double after = ended ? (double)(time-input.end_us-delay)/1000000.0 : -1;
        double first, last;
        result.volume += input.rate*(argand_flow_step_response(flow,tau,count,elapsed,&first)-
                                     argand_flow_step_response(flow,tau,count,after,&last));
        rate += input.rate*(first-last);
    }
    result.rate = clamp_range(rate,0,ARGAND_SIMULATION_COORDINATE_LIMIT);
    return result;
}

static bool valid_flow(const ArgandFlow *flow)
{
    if ((flow->method != ARGAND_FLOW_UNIFORMIZED && flow->method != ARGAND_FLOW_STEP_EXPONENTIAL) ||
        flow->series_terms > 64 || !isfinite(flow->scaling_norm) || flow->scaling_norm < 0) return false;
    for (size_t i = 0; i < flow->stage_count; ++i) {
        if (flow->stages[i].transit_us > ARGAND_FLOW_STAGE_TIME_LIMIT ||
            flow->stages[i].residence_us > ARGAND_FLOW_STAGE_TIME_LIMIT) return false;
    }
    for (size_t i = 0; i < flow->input_count; ++i) {
        const ArgandFlowInput input = flow->inputs[i];
        if (!argand_simulation_bounded(input.rate) || input.rate < 0 || input.end_us <= input.begin_us ||
            (i && input.begin_us < flow->inputs[i-1].end_us)) return false;
    }
    return true;
}

ArgandResult argand_flow_sample_fixed_(const ArgandFlow *flow, ArgandTimeUs time, FlowSampleFixed *out)
{
    if (!flow || !out || (flow->stage_count && !flow->stages) ||
        (flow->input_count && !flow->inputs)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (flow->stage_count > ARGAND_FLOW_MAX_STAGES || flow->input_count > ARGAND_FLOW_MAX_INPUTS)
        return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!valid_flow(flow)) return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    FlowSampleFixed result = {.stage_count=flow->stage_count};
    const bool step = flow->method == ARGAND_FLOW_STEP_EXPONENTIAL;
    result.ports[0] = step ? step_port(flow,time,0,NULL,0) : flow_port(flow,time,NULL,0);
    double tau[ARGAND_FLOW_MAX_STAGES];
    size_t reservoirs = 0;
    ArgandTimeUs delay = 0;
    for (size_t i = 0; i < flow->stage_count; ++i) {
        const ArgandFlowStage stage = flow->stages[i];
        delay += stage.transit_us;
        if (stage.residence_us) tau[reservoirs++] = seconds(stage.residence_us);
        if (step) {
            result.ports[i+1] = step_port(flow,time,delay,tau,reservoirs);
            result.ports[i+1].volume = clamp_range(result.ports[i+1].volume,0,result.ports[i].volume);
        } else {
            if (time >= delay) result.ports[i+1] = flow_port(flow,time-delay,tau,reservoirs);
            result.ports[i+1].volume = fmin(result.ports[i].volume,result.ports[i+1].volume);
        }
        result.retained[i] = result.ports[i].volume-result.ports[i+1].volume;
    }
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}

bool argand_flow_sample_storage_valid_(const ArgandFlowSample *out)
{
    return out && out->ports && (!out->capacity || out->retained);
}

ArgandResult argand_flow_sample_copy_(const FlowSampleFixed *from, ArgandFlowSample *out)
{
    if (from->stage_count > out->capacity) return ARGAND_RESULT_OUT_OF_RANGE;
    memcpy(out->ports,from->ports,(from->stage_count+1)*sizeof *out->ports);
    if (from->stage_count) memcpy(out->retained,from->retained,from->stage_count*sizeof *out->retained);
    out->stage_count = from->stage_count;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flow_sample(const ArgandFlow *flow, ArgandTimeUs time, ArgandFlowSample *out)
{
    if (!argand_flow_sample_storage_valid_(out)) return ARGAND_RESULT_INVALID_ARGUMENT;
    FlowSampleFixed sample;
    const ArgandResult status = argand_flow_sample_fixed_(flow,time,&sample);
    return status == ARGAND_RESULT_OK ? argand_flow_sample_copy_(&sample,out) : status;
}

ArgandResult argand_flow_section_sample(const ArgandFlowSection *section, double rate, ArgandFlowSectionSample *out)
{
    if (!section || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!argand_simulation_bounded(section->width) || section->width < 1e-6 ||
        !argand_simulation_bounded(section->speed) || section->speed < 1e-6 ||
        !argand_simulation_bounded(section->maximum_depth) || section->maximum_depth < 0 ||
        !argand_simulation_bounded(rate) || rate < 0 ||
        (section->arithmetic != ARGAND_FLOW_SECTION_EXACT && section->arithmetic != ARGAND_FLOW_SECTION_BINARY64))
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    if (section->arithmetic == ARGAND_FLOW_SECTION_BINARY64) {
        const double per_depth = section->width*section->speed, capacity = per_depth*section->maximum_depth;
        ArgandFlowSectionSample rounded = {.depth=clamp_range(rate/per_depth,0,section->maximum_depth),.carried_rate=rate,.excess_rate=0};
        if (rate > capacity) rounded = (ArgandFlowSectionSample){.depth=section->maximum_depth,.carried_rate=capacity,.excess_rate=rate-capacity};
        const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
        if (status == ARGAND_RESULT_OK) *out = rounded;
        return status;
    }
    ArgandSpatialExact per_depth, cap, capacity, offered, one;
    argand_simulation_product(&per_depth,section->width,section->speed);
    argand_spatial_exact_number(&cap,section->maximum_depth,0);
    argand_spatial_exact_multiply(&capacity,&per_depth,&cap);
    argand_spatial_exact_number(&offered,rate,0);
    ArgandFlowSectionSample result = {0};
    if (argand_spatial_exact_compare(&offered,&capacity) > 0) {
        ArgandSpatialExact excess;
        argand_spatial_exact_number(&one,1,0);
        argand_spatial_exact_subtract(&excess,&offered,&capacity);
        result.depth = section->maximum_depth;
        result.carried_rate = argand_spatial_exact_quotient(&capacity,&one);
        result.excess_rate = argand_spatial_exact_quotient(&excess,&one);
    } else {
        result.depth = argand_spatial_exact_quotient(&offered,&per_depth);
        result.carried_rate = rate;
    }
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}

static bool section_direction_is_unit(ArgandVec3 direction)
{
    ArgandSpatialExact xx, yy, zz, xy, square, scale, scaled, lower, upper;
    argand_simulation_product(&xx,direction.x,direction.x);
    argand_simulation_product(&yy,direction.y,direction.y);
    argand_simulation_product(&zz,direction.z,direction.z);
    argand_spatial_exact_add(&xy,&xx,&yy);
    argand_spatial_exact_add(&square,&xy,&zz);
    /* Squared bounds on the exact length times 10^12. */
    argand_simulation_product(&scale,1e12,1e12);
    argand_spatial_exact_multiply(&scaled,&square,&scale);
    argand_simulation_product(&lower,1e12-1,1e12-1);
    argand_simulation_product(&upper,1e12+1,1e12+1);
    return argand_spatial_exact_compare(&scaled,&lower) >= 0 && argand_spatial_exact_compare(&scaled,&upper) <= 0;
}

static double displaced(double dry, double component, const ArgandSpatialExact *offset)
{
    ArgandSpatialExact point, direction, delta, result, one;
    argand_spatial_exact_number(&point,dry,0);
    argand_spatial_exact_number(&direction,component,0);
    argand_spatial_exact_multiply(&delta,&direction,offset);
    argand_spatial_exact_add(&result,&point,&delta);
    argand_spatial_exact_number(&one,1,0);
    return argand_spatial_exact_quotient(&result,&one);
}

ArgandResult argand_flow_section_point(ArgandVec3 dry, ArgandVec3 direction, double depth, double weight, ArgandVec3 *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!argand_simulation_vector(dry) || !argand_simulation_vector(direction) ||
        !argand_simulation_bounded(depth) || depth < 0 || !isfinite(weight) || weight < 0 || weight > 1)
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    if (!section_direction_is_unit(direction))
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSpatialExact offset;
    argand_simulation_product(&offset,depth,weight);
    const ArgandVec3 result = {
        displaced(dry.x,direction.x,&offset),displaced(dry.y,direction.y,&offset),
        displaced(dry.z,direction.z,&offset)
    };
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}

static ArgandVec3 prism_add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static ArgandVec3 prism_sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static ArgandVec3 prism_scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static double prism_dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static ArgandVec3 prism_cross(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static bool prism_same(ArgandVec3 a, ArgandVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

static void prism_reverse(ArgandFlowPrismFace *face)
{
    const ArgandVec3 p = face->vertices[1];
    face->vertices[1] = face->vertices[2];
    face->vertices[2] = p;
    const uint8_t w = face->weights[1];
    face->weights[1] = face->weights[2];
    face->weights[2] = w;
}

ArgandResult argand_flow_prism(const ArgandWaterTriangle *triangles, size_t count, ArgandVec3 direction, double maximum_depth,
                               ArgandFlowPrismFace *faces, size_t capacity, size_t *face_count)
{
    if (!face_count || (count && !triangles)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > ARGAND_FLOW_PRISM_MAX_SOURCES) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const double length = prism_dot(direction,direction);
    if (!count || !argand_simulation_vector(direction) || !(length >= .999999 && length <= 1.000001) ||
        !argand_simulation_bounded(maximum_depth) || !(maximum_depth > 0))
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    uint8_t boundary[ARGAND_FLOW_PRISM_MAX_SOURCES][3] = {{0}};
    size_t edges = 0;
    for (size_t i = 0; i < count; ++i) {
        const ArgandVec3 *t = triangles[i].vertices;
        if (!argand_simulation_vector(t[0]) || !argand_simulation_vector(t[1]) || !argand_simulation_vector(t[2]))
            return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
        const ArgandVec3 normal = prism_cross(prism_sub(t[1],t[0]),prism_sub(t[2],t[0]));
        const double area = sqrt(prism_dot(normal,normal));
        if (!(area > 0) || fabs(prism_dot(normal,direction)) <= 1e-12*area)
            return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
        for (int e = 0; e < 3; ++e) {
            const ArgandVec3 a = t[e], b = t[(e+1)%3];
            unsigned matches = 0;
            for (size_t o = 0; o < count; ++o) {
                if (o == i) continue;
                for (int k = 0; k < 3; ++k) {
                    const ArgandVec3 u = triangles[o].vertices[k], v = triangles[o].vertices[(k+1)%3];
                    if ((prism_same(a,u) && prism_same(b,v)) || (prism_same(a,v) && prism_same(b,u))) ++matches;
                }
            }
            if (matches > 1) return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
            if (!matches) { boundary[i][e] = 1; ++edges; }
        }
    }
    if (!edges) return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    const size_t needed = 2*count+2*edges;
    *face_count = needed;
    if (!faces || capacity < needed) return argand_simulation_finish(&saved,ARGAND_RESULT_INSUFFICIENT_BUFFER);
    const ArgandVec3 offset = prism_scale(direction,maximum_depth);
    size_t next = count;
    for (size_t i = 0; i < count; ++i) {
        const ArgandVec3 *t = triangles[i].vertices;
        const ArgandVec3 normal = prism_cross(prism_sub(t[1],t[0]),prism_sub(t[2],t[0]));
        const bool positive = prism_dot(normal,direction) > 0;
        ArgandFlowPrismFace bottom = {.vertices={t[0],t[1],t[2]},.weights={0,0,0},.role=ARGAND_FLOW_PRISM_BOTTOM,.source=i};
        if (positive) prism_reverse(&bottom);
        faces[i] = bottom;
        ArgandFlowPrismFace top = {.vertices={prism_add(t[0],offset),prism_add(t[1],offset),prism_add(t[2],offset)},.weights={1,1,1},
                                   .role=ARGAND_FLOW_PRISM_TOP,.source=i};
        if (!positive) prism_reverse(&top);
        faces[next++] = top;
        for (int e = 0; e < 3; ++e) {
            if (!boundary[i][e]) continue;
            const ArgandVec3 a = t[e], b = t[(e+1)%3], A = prism_add(a,offset), B = prism_add(b,offset);
            ArgandFlowPrismFace walls[2] = {{.vertices={a,b,A},.weights={0,0,1},.role=ARGAND_FLOW_PRISM_WALL,.source=i},{.vertices={b,B,A},.weights={0,1,1},.role=ARGAND_FLOW_PRISM_WALL,.source=i}};
            const ArgandVec3 inward = prism_sub(prism_scale(prism_add(prism_add(t[0],t[1]),t[2]),1.0/3),a);
            if (prism_dot(prism_cross(prism_sub(b,a),offset),inward) > 0) {
                prism_reverse(&walls[0]);
                prism_reverse(&walls[1]);
            }
            faces[next++] = walls[0];
            faces[next++] = walls[1];
        }
    }
    return argand_simulation_finish(&saved,ARGAND_RESULT_OK);
}

ArgandResult argand_flow_prism_place(const ArgandFlowPrismFace *face, ArgandVec3 direction, double depth, double maximum_depth,
                                     ArgandVec3 out[3])
{
    if (!face || !out || !argand_simulation_vector(direction) || !argand_simulation_bounded(depth) ||
        !argand_simulation_bounded(maximum_depth)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandVec3 result[3];
    for (int k = 0; k < 3; ++k) {
        result[k] = face->vertices[k];
        if (face->weights[k] > 1) return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
        if (face->weights[k]) result[k] = prism_add(result[k],prism_scale(direction,depth-maximum_depth));
    }
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) memcpy(out,result,sizeof(result));
    return status;
}
