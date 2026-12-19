#include <argand/graph_spatial.h>
#include <argand/numeric.h>

#include "allocator.h"
#include "math_source_internal.h"

#include <math.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

/* Packed is the retained LayoutJob: ranks of strongly connected groups,
 * barycentre sweeps per component, seeded relaxation, component packing.
 * It works in a z-negated frame and negates once on the way in and out. */

typedef struct Point {
    size_t input;                /* Index in the caller's node array. */
    int rank, component, scc, pinned;
    char id[24];
    double width, height;
    ArgandVec3 p, v, pin;
} Point;
typedef struct Link { int a, b; double weight; } Link;

typedef struct Job {
    ArgandAllocator allocator;
    const ArgandMath *math;
    Point *p;
    Link *links;
    int *low, *disc, *stack, *on, *layers, *sizes, *positions, *order, *minimum, *remap, *incoming, *ranks, *done, *queue;
    unsigned char *edges;
    ArgandVec3 *forces;
    int n, m, serial, top, groups;
} Job;

ARGAND_DECLARE_ALIGNMENT(Point);
ARGAND_DECLARE_ALIGNMENT(Link);
ARGAND_DECLARE_ALIGNMENT(int);
ARGAND_DECLARE_ALIGNMENT(ArgandVec3);

static double max2(double a, double b) { return a > b ? a : b; }
static double min2(double a, double b) { return a < b ? a : b; }
static double clamp(double v, double l, double h) { return v < l ? l : v > h ? h : v; }

/* Stock kernels: the bundled fdlibm sine and cosine, which give the same
 * bits on every platform, and a scaled, compensated three-term hypot. */
static double compensated_hypot(double x, double y, double z)
{
    const double values[3] = {fabs(x),fabs(y),fabs(z)};
    double maximum = values[0];
    if (values[1] > maximum) maximum = values[1];
    if (values[2] > maximum) maximum = values[2];
    if (!maximum) return 0;
    double sum = 0, compensation = 0;
    for (int i = 0; i < 3; i++) {
        const double n = values[i]/maximum, summand = n*n-compensation, preliminary = sum+summand;
        compensation = (preliminary-sum)-summand;
        sum = preliminary;
    }
    return sqrt(sum)*maximum;
}
static double kernel_sin(const ArgandMath *m, double x)
{
    double v;
    if (m->sine) return m->sine(m->user,argand_math_in(m,x,ARGAND_ANGLE_RADIANS));
    return argand_math_source_sin(m,x,ARGAND_ANGLE_RADIANS,&v) ? v : argand_sin(x);
}
static double kernel_cos(const ArgandMath *m, double x)
{
    double v;
    if (m->cosine) return m->cosine(m->user,argand_math_in(m,x,ARGAND_ANGLE_RADIANS));
    return argand_math_source_cos(m,x,ARGAND_ANGLE_RADIANS,&v) ? v : argand_cos(x);
}
/* Grid angles are degrees; the stock kernels convert. */
static double degrees_sin(const ArgandMath *m, double x)
{
    double v;
    if (m->sine) return m->sine(m->user,argand_math_in(m,x,ARGAND_ANGLE_DEGREES));
    return argand_math_source_sin(m,x,ARGAND_ANGLE_DEGREES,&v) ? v : argand_sin(x*(3.14159265358979323846/180));
}
static double degrees_cos(const ArgandMath *m, double x)
{
    double v;
    if (m->cosine) return m->cosine(m->user,argand_math_in(m,x,ARGAND_ANGLE_DEGREES));
    return argand_math_source_cos(m,x,ARGAND_ANGLE_DEGREES,&v) ? v : argand_cos(x*(3.14159265358979323846/180));
}
static double kernel_sqrt(const ArgandMath *m, double x) { return m->square_root ? m->square_root(m->user,x) : sqrt(x); }
static double kernel_hypot(const ArgandMath *m, double x, double y, double z)
{
    return m->length ? m->length(m->user,x,y,z) : compensated_hypot(x,y,z);
}

static uint32_t mix_bits(uint32_t x)
{
    x = (x^(x>>16))*0x7feb352du;
    x = (x^(x>>15))*0x846ca68bu;
    return x^(x>>16);
}
static uint32_t id_hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h^(uint8_t)*s)*16777619u;
    return mix_bits(h);
}
static double random_at(uint32_t seed, uint32_t index) { return mix_bits(seed^((index+1)*0x9e3779b9u))/4294967296.0; }

static void decimal(char *out, uint64_t id)
{
    char tmp[24];
    int n = 0;
    do { tmp[n++] = (char)('0'+id%10); id /= 10; } while (id);
    for (int i = 0; i < n; i++) out[i] = tmp[n-i-1];
    out[n] = 0;
}

static void visit(Job *j, int a)
{
    j->disc[a] = j->low[a] = j->serial++;
    j->stack[j->top++] = a;
    j->on[a] = 1;
    for (int e = 0; e < j->m; e++) if (j->links[e].a == a) {
        const int b = j->links[e].b;
        if (j->disc[b] < 0) {
            visit(j,b);
            j->low[a] = (int)min2(j->low[a],j->low[b]);
        } else if (j->on[b]) j->low[a] = (int)min2(j->low[a],j->disc[b]);
    }
    if (j->low[a] == j->disc[a]) {
        int b;
        do {
            b = j->stack[--j->top];
            j->on[b] = 0;
            j->p[b].scc = j->groups;
        } while (a != b);
        j->groups++;
    }
}

static void analyze(Job *j)
{
    const int n = j->n;
    for (int i = 0; i < n; i++) j->disc[i] = -1;
    for (int i = 0; i < n; i++) if (j->disc[i] < 0) visit(j,i);
    int *order = j->order, *minimum = j->minimum, *remap = j->remap;
    for (int g = 0; g < j->groups; g++) {
        order[g] = g;
        minimum[g] = n;
        for (int i = 0; i < n; i++) if (j->p[i].scc == g && i < minimum[g]) minimum[g] = i;
    }
    for (int i = 1; i < j->groups; i++) {
        const int g = order[i];
        int k = i;
        while (k && minimum[order[k-1]] > minimum[g]) { order[k] = order[k-1]; k--; }
        order[k] = g;
    }
    for (int i = 0; i < j->groups; i++) remap[order[i]] = i;
    for (int i = 0; i < n; i++) j->p[i].scc = remap[j->p[i].scc];
    const int groups = j->groups;
    memset(j->edges,0,(size_t)groups*(size_t)groups);
    for (int g = 0; g < groups; g++) j->incoming[g] = j->ranks[g] = j->done[g] = 0;
    for (int e = 0; e < j->m; e++) {
        const int a = j->p[j->links[e].a].scc, b = j->p[j->links[e].b].scc;
        if (a != b && !j->edges[(size_t)a*groups+b]) { j->edges[(size_t)a*groups+b] = 1; j->incoming[b]++; }
    }
    for (int g = 0; g < groups; g++) {
        int a = -1;
        for (int k = 0; k < groups; k++) if (!j->done[k] && !j->incoming[k]) { a = k; break; }
        if (a < 0) break;
        j->done[a] = 1;
        for (int b = 0; b < groups; b++) if (j->edges[(size_t)a*groups+b]) {
            j->ranks[b] = (int)max2(j->ranks[b],j->ranks[a]+1);
            j->incoming[b]--;
        }
    }
    for (int i = 0; i < n; i++) { j->p[i].rank = j->ranks[j->p[i].scc]; j->p[i].component = -1; }
    int component = 0;
    for (int i = 0; i < n; i++) if (j->p[i].component < 0) {
        int *q = j->queue, h = 0, t = 0;
        q[t++] = i;
        j->p[i].component = component;
        while (h < t) {
            const int a = q[h++];
            for (int e = 0; e < j->m; e++) {
                const int b = j->links[e].a == a ? j->links[e].b : j->links[e].b == a ? j->links[e].a : -1;
                if (b >= 0 && j->p[b].component < 0) { j->p[b].component = component; q[t++] = b; }
            }
        }
        component++;
    }
}

static double score(const Job *j, int i, int forward, const int *positions)
{
    double sum = 0;
    int n = 0;
    for (int e = 0; e < j->m; e++) {
        const Link *l = &j->links[e];
        if ((forward ? l->b : l->a) == i) { sum += positions[forward ? l->a : l->b]; n++; }
    }
    return n ? sum/n : positions[i];
}

static void pins(Job *j, bool flat)
{
    for (int i = 0; i < j->n; i++) if (j->p[i].pinned) {
        j->p[i].p = j->p[i].pin;
        if (flat) j->p[i].p.z = 0;
        j->p[i].v = (ArgandVec3){0,0,0};
    }
}

static void initialize(Job *j, const ArgandGraphSpatialPacked *o, ArgandGraphSpatialMode mode, bool flat)
{
    const int n = j->n;
    if (mode == ARGAND_GRAPH_SPATIAL_FORCE) {
        double cube = 1;
        for (int i = 0; i < 24; i++) cube = (2*cube+n/(cube*cube))/3;
        const double radius = o->link_length*max2(1,cube*.7);
        for (int i = 0; i < n; i++) {
            const uint32_t seed = o->seed^id_hash(j->p[i].id);
            j->p[i].p = (ArgandVec3){(random_at(seed,0)-.5)*radius*2,(random_at(seed,1)-.5)*radius*2,
                                     !flat ? (random_at(seed,2)-.5)*radius*2 : 0};
        }
    } else for (int component = 0; component < n; component++) {
        int count = 0, max_rank = 0;
        double max_height = 0;
        for (int i = 0; i < n; i++) if (j->p[i].component == component) {
            count++;
            max_rank = (int)max2(max_rank,j->p[i].rank);
            max_height = max2(max_height,j->p[i].height);
        }
        if (!count) continue;
        int *layers = j->layers, *sizes = j->sizes, *positions = j->positions;
        for (int r = 0; r <= max_rank; r++) sizes[r] = 0;
        for (int i = 0; i < n; i++) positions[i] = 0;
        for (int i = 0; i < n; i++) if (j->p[i].component == component) {
            const int r = j->p[i].rank;
            layers[(size_t)r*n+sizes[r]++] = i;
        }
        for (uint32_t pass = 0; pass < o->sweeps; pass++) {
            const int forward = pass%2 == 0;
            for (int r = 0; r <= max_rank; r++) for (int k = 0; k < sizes[r]; k++) positions[layers[(size_t)r*n+k]] = k;
            for (int rr = 0; rr <= max_rank; rr++) {
                const int r = forward ? rr : max_rank-rr;
                int *layer = &layers[(size_t)r*n];
                for (int k = 1; k < sizes[r]; k++) {
                    const int a = layer[k];
                    int h = k;
                    const double sa = score(j,a,forward,positions);
                    while (h) {
                        const int b = layer[h-1];
                        const double sb = score(j,b,forward,positions);
                        if (sb < sa || (sb == sa && strcmp(j->p[b].id,j->p[a].id) <= 0)) break;
                        layer[h] = b;
                        h--;
                    }
                    layer[h] = a;
                }
            }
        }
        for (int r = 0; r <= max_rank; r++) {
            const int *layer = &layers[(size_t)r*n];
            double total = -o->node_gap, max_width = 0;
            for (int k = 0; k < sizes[r]; k++) {
                const Point *p = &j->p[layer[k]];
                total += p->width+o->node_gap;
                max_width = max2(max_width,p->width);
            }
            double x = -total/2;
            for (int k = 0; k < sizes[r]; k++) {
                Point *p = &j->p[layer[k]];
                if (mode == ARGAND_GRAPH_SPATIAL_RADIAL) {
                    const double angle = (k/(double)sizes[r]+r*.11)*3.14159265358979323846*2;
                    const double radius = (r+1)*(o->layer_gap+max_width/2);
                    p->p = (ArgandVec3){kernel_cos(j->math,angle)*radius,kernel_sin(j->math,angle)*radius,
                                        !flat ? (r-max_rank/2.0)*o->depth_gap : 0};
                } else {
                    p->p = (ArgandVec3){x+p->width/2,(max_rank/2.0-r)*(o->layer_gap+max_height),
                                        !flat ? (r-max_rank/2.0)*o->depth_gap+(k%2-.5)*o->depth_gap*.7 : 0};
                    x += p->width+o->node_gap;
                }
            }
        }
    }
    pins(j,flat);
}

static void solve(Job *j, const ArgandGraphSpatialPacked *o, bool flat)
{
    const int n = j->n;
    for (uint32_t step = 0; step < o->iterations; step++) {
        ArgandVec3 *forces = j->forces;
        for (int i = 0; i < n; i++) forces[i] = (ArgandVec3){0,0,0};
        for (int i = 0; i < n; i++) for (int k = i+1; k < n; k++) {
            const Point *a = &j->p[i], *b = &j->p[k];
            ArgandVec3 d = {a->p.x-b->p.x,a->p.y-b->p.y,a->p.z-b->p.z};
            if (flat) d.z = 0;
            double distance = kernel_hypot(j->math,d.x,d.y,d.z);
            if (distance < 1e-6) {
                const uint32_t index = (uint32_t)(i*701+k);
                d = (ArgandVec3){random_at(o->seed,index)-.5,random_at(o->seed^177u,index)-.5,
                                 !flat ? random_at(o->seed^921u,index)-.5 : 0};
                if (!d.x) d.x = .01;
                if (!d.y) d.y = .01;
                distance = kernel_hypot(j->math,d.x,d.y,d.z);
            }
            const double separation = (max2(a->width,a->height)+max2(b->width,b->height))/2+o->node_gap*.35;
            const double f = o->repulsion/(distance*distance+.5)+max2(0,separation-distance)*o->collision*.8;
            const ArgandVec3 force = {d.x/distance*f,d.y/distance*f,d.z/distance*f};
            forces[i] = (ArgandVec3){forces[i].x+force.x,forces[i].y+force.y,forces[i].z+force.z};
            forces[k] = (ArgandVec3){forces[k].x-force.x,forces[k].y-force.y,forces[k].z-force.z};
        }
        for (int e = 0; e < j->m; e++) {
            const Link *l = &j->links[e];
            if (l->a == l->b) continue;
            const ArgandVec3 pa = j->p[l->a].p, pb = j->p[l->b].p;
            ArgandVec3 d = {pb.x-pa.x,pb.y-pa.y,pb.z-pa.z};
            if (flat) d.z = 0;
            const double distance = max2(.001,kernel_hypot(j->math,d.x,d.y,d.z));
            const double f = (distance-o->link_length)*o->spring*kernel_sqrt(j->math,l->weight);
            const ArgandVec3 force = {d.x/distance*f,d.y/distance*f,d.z/distance*f};
            forces[l->a] = (ArgandVec3){forces[l->a].x+force.x,forces[l->a].y+force.y,forces[l->a].z+force.z};
            forces[l->b] = (ArgandVec3){forces[l->b].x-force.x,forces[l->b].y-force.y,forces[l->b].z-force.z};
        }
        const double cooling = .12+.88*(1-step/(double)(o->iterations ? o->iterations : 1));
        for (int i = 0; i < n; i++) if (!j->p[i].pinned) {
            double *p = &j->p[i].p.x, *v = &j->p[i].v.x;
            const double f[3] = {forces[i].x,forces[i].y,forces[i].z};
            for (int a = 0; a < 3; a++) {
                if (a == 2 && flat) { p[a] = 0; continue; }
                const double force = f[a]-p[a]*.004;
                v[a] = (v[a]+force*o->time_step)*o->damping;
                p[a] += clamp(v[a],-2,2)*cooling;
            }
        }
        pins(j,flat);
    }
}

static double round_micro(double v) { return floor(v*1e6+.5)/1e6; }

static void finish(Job *j, const ArgandGraphSpatialPacked *o, bool across)
{
    const int n = j->n;
    int any_pin = 0;
    for (int i = 0; i < n; i++) any_pin |= j->p[i].pinned;
    if (!any_pin) {
        double offset = 0;
        int groups = 0;
        for (int component = 0; component < n; component++) {
            int count = 0;
            double min_x = 1e300, max_x = -1e300, min_y = 1e300, max_y = -1e300, min_z = 1e300, max_z = -1e300;
            for (int i = 0; i < n; i++) if (j->p[i].component == component) {
                const Point *p = &j->p[i];
                count++;
                min_x = min2(min_x,p->p.x-p->width/2);
                max_x = max2(max_x,p->p.x+p->width/2);
                min_y = min2(min_y,p->p.y);
                max_y = max2(max_y,p->p.y);
                min_z = min2(min_z,p->p.z);
                max_z = max2(max_z,p->p.z);
            }
            if (!count) continue;
            groups++;
            for (int i = 0; i < n; i++) if (j->p[i].component == component) {
                j->p[i].p.x += offset-min_x;
                j->p[i].p.y -= (min_y+max_y)/2;
                j->p[i].p.z -= (min_z+max_z)/2;
            }
            offset += max_x-min_x+o->node_gap*3;
        }
        const double center = (offset-(groups ? o->node_gap*3 : 0))/2;
        for (int i = 0; i < n; i++) j->p[i].p.x -= center;
    }
    for (int i = 0; i < n; i++) {
        Point *p = &j->p[i];
        if (across && !p->pinned) {
            const double x = p->p.x;
            p->p.x = -p->p.y;
            p->p.y = x;
        }
        p->p.x = round_micro(p->p.x);
        p->p.y = round_micro(p->p.y);
        p->p.z = round_micro(p->p.z);
    }
}

static bool within(double v, double low, double high) { return v >= low && v <= high; }

static ArgandResult packed_controls(const ArgandGraphSpatialPacked *given, ArgandGraphSpatialPacked *out)
{
    ArgandGraphSpatialPacked o = *given;
    if (!o.exact) {
        if (!o.iterations) o.iterations = 180;
        if (!o.sweeps) o.sweeps = 8;
        if (!o.node_gap) o.node_gap = 14;
        if (!o.layer_gap) o.layer_gap = 17;
        if (!o.depth_gap) o.depth_gap = 4;
        if (!o.repulsion) o.repulsion = 65;
        if (!o.spring) o.spring = .04;
        if (!o.link_length) o.link_length = 13;
        if (!o.damping) o.damping = .76;
        if (!o.time_step) o.time_step = .3;
        if (!o.collision) o.collision = 1;
    }
    if (o.iterations > 800 || o.sweeps > 24 || !within(o.node_gap,.5,80) || !within(o.layer_gap,1,80) ||
        !within(o.depth_gap,0,80) || !within(o.repulsion,0,500) || !within(o.spring,0,1) ||
        !within(o.link_length,1,100) || !within(o.damping,0,.99) || !within(o.time_step,.01,1) ||
        !within(o.collision,0,1)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = o;
    return ARGAND_RESULT_OK;
}

static void release_job(Job *j, size_t n, size_t m)
{
    const ArgandAllocator *a = &j->allocator;
    int **ints[] = {&j->low,&j->disc,&j->stack,&j->on,&j->sizes,&j->positions,&j->order,&j->minimum,
                    &j->remap,&j->incoming,&j->ranks,&j->done,&j->queue};
    for (size_t i = 0; i < sizeof(ints)/sizeof(*ints); i++) argand_release(a,*ints[i],n*sizeof(int),ARGAND_ALIGNMENT(int));
    argand_release(a,j->layers,n*n*sizeof(int),ARGAND_ALIGNMENT(int));
    argand_release(a,j->edges,n*n,1);
    argand_release(a,j->forces,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(a,j->links,m*sizeof(Link),ARGAND_ALIGNMENT(Link));
    argand_release(a,j->p,n*sizeof(Point),ARGAND_ALIGNMENT(Point));
}

static ArgandResult allocate_job(Job *j, size_t n, size_t m)
{
    const ArgandAllocator *a = &j->allocator;
    int **ints[] = {&j->low,&j->disc,&j->stack,&j->on,&j->sizes,&j->positions,&j->order,&j->minimum,
                    &j->remap,&j->incoming,&j->ranks,&j->done,&j->queue};
    bool ok = true;
    for (size_t i = 0; i < sizeof(ints)/sizeof(*ints); i++) ok &= (*ints[i] = argand_allocate(a,n*sizeof(int),ARGAND_ALIGNMENT(int))) != NULL;
    ok &= (j->layers = argand_allocate(a,n*n*sizeof(int),ARGAND_ALIGNMENT(int))) != NULL;
    ok &= (j->edges = argand_allocate(a,n*n,1)) != NULL;
    ok &= (j->forces = argand_allocate(a,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3))) != NULL;
    ok &= (j->p = argand_allocate(a,n*sizeof(Point),ARGAND_ALIGNMENT(Point))) != NULL;
    if (m) ok &= (j->links = argand_allocate(a,m*sizeof(Link),ARGAND_ALIGNMENT(Link))) != NULL;
    return ok ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static int find_point(const Job *j, uint64_t id, const ArgandGraphSpatialData *data)
{
    for (int i = 0; i < j->n; i++) if (data->nodes[j->p[i].input].id == id) return i;
    return -1;
}

static ArgandResult packed(const ArgandAllocator *allocator, const ArgandGraphSpatialData *data,
                           const ArgandGraphSpatialLayoutOptions *options, ArgandGraphSpatialPlacement *out,
                           ArgandGraphSpatialSummary *summary)
{
    ArgandGraphSpatialPacked o;
    ArgandResult status = packed_controls(&options->packed,&o);
    if (status != ARGAND_RESULT_OK) return status;
    for (size_t e = 0; e < data->edge_count; e++) {
        const double w = data->edges[e].weight;
        if (w && !within(w,.01,100)) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    const size_t n = data->node_count, m = data->edge_count;
    Job job = {.allocator = *allocator, .math = &options->math, .n = (int)n, .m = (int)m};
    status = allocate_job(&job,n,m);
    if (status != ARGAND_RESULT_OK) { release_job(&job,n,m); return status; }
    Job *g = &job;
    for (size_t i = 0; i < n; i++) {
        const ArgandGraphSpatialNode *node = &data->nodes[i];
        Point *p = &g->p[i];
        *p = (Point){.input = i, .pinned = node->pinned,
                     .width = node->width ? node->width : 5, .height = node->height ? node->height : 3,
                     .pin = {node->position.x,node->position.y,-node->position.z}};
        decimal(p->id,node->id);
    }
    for (int i = 1; i < g->n; i++) {
        const Point p = g->p[i];
        int k = i;
        while (k && strcmp(g->p[k-1].id,p.id) > 0) { g->p[k] = g->p[k-1]; k--; }
        g->p[k] = p;
    }
    for (size_t e = 0; e < m; e++) {
        const ArgandGraphSpatialEdge *edge = &data->edges[e];
        g->links[e] = (Link){find_point(g,edge->source,data),find_point(g,edge->target,data),
                             edge->weight ? edge->weight : 1};
    }
    for (int i = 1; i < g->m; i++) {
        const Link l = g->links[i];
        int k = i;
        while (k && (g->links[k-1].a > l.a || (g->links[k-1].a == l.a && (g->links[k-1].b > l.b ||
                     (g->links[k-1].b == l.b && g->links[k-1].weight > l.weight))))) {
            g->links[k] = g->links[k-1];
            k--;
        }
        g->links[k] = l;
    }
    const bool flat = options->flat;
    analyze(g);
    initialize(g,&o,options->mode,flat);
    if (options->mode == ARGAND_GRAPH_SPATIAL_FORCE) solve(g,&o,flat);
    finish(g,&o,options->axis == ARGAND_GRAPH_SPATIAL_ACROSS);
    uint32_t cycles = 0, ranks = 0, components = 0;
    for (int group = 0; group < g->groups; group++) {
        int count = 0, self = 0;
        for (int i = 0; i < g->n; i++) if (g->p[i].scc == group) count++;
        for (int e = 0; e < g->m; e++) if (g->links[e].a == g->links[e].b && g->p[g->links[e].a].scc == group) self = 1;
        if (count > 1 || self) cycles += (uint32_t)count;
    }
    for (int i = 0; i < g->n; i++) {
        const Point *p = &g->p[i];
        out[p->input] = (ArgandGraphSpatialPlacement){.id=data->nodes[p->input].id,.position={p->p.x,p->p.y,-p->p.z},
                                                      .rank=(uint32_t)p->rank,.component=(uint32_t)p->component,.group=(uint32_t)p->scc};
        if ((uint32_t)p->rank+1 > ranks) ranks = (uint32_t)p->rank+1;
        if ((uint32_t)p->component+1 > components) components = (uint32_t)p->component+1;
    }
    if (summary) *summary = (ArgandGraphSpatialSummary){.ranks=ranks,.components=components,.groups=(uint32_t)g->groups,.cycle_nodes=cycles};
    release_job(&job,n,m);
    return ARGAND_RESULT_OK;
}

/* Grid: the measured layout. Ranks come from repeatedly removing sources. */
static uint32_t hash_word(uint32_t x)
{
    x ^= x>>16; x *= 0x7feb352du; x ^= x>>15; x *= 0x846ca68bu;
    return x^(x>>16);
}
static double grid_random(uint32_t seed, uint32_t id, uint32_t salt)
{
    return (hash_word(seed^(id*0x9e3779b9u)^(salt*0x85ebca6bu))>>8)/16777216.0;
}

static size_t index_of(const ArgandGraphSpatialData *data, uint64_t id)
{
    for (size_t i = 0; i < data->node_count; i++) if (data->nodes[i].id == id) return i;
    return SIZE_MAX;
}

static ArgandResult grid(const ArgandAllocator *allocator, const ArgandGraphSpatialData *data,
                         const ArgandGraphSpatialLayoutOptions *options, ArgandGraphSpatialPlacement *out,
                         ArgandGraphSpatialSummary *summary)
{
    ArgandGraphSpatialGrid o = options->grid;
    if (!o.exact) {
        if (!o.spacing) o.spacing = 30;
        if (!o.iterations) o.iterations = 80;
    }
    if (!within(o.spacing,5,120) || o.iterations < 1 || o.iterations > 512) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!o.exact) {
        if (!o.pitch_x) o.pitch_x = o.spacing*1.5;
        if (!o.pitch_y) o.pitch_y = o.spacing*.65;
        if (!o.stagger) o.stagger = o.spacing*.2;
    }
    if (!isfinite(o.pitch_x) || !isfinite(o.pitch_y) || !isfinite(o.stagger) || !isfinite(o.origin.x) ||
        !isfinite(o.origin.y) || !isfinite(o.origin.z)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t n = data->node_count, m = data->edge_count;
    const ArgandAllocator *a = allocator;
    const size_t stride = n+2;         /* A lone node in a cycle still takes rank 1. */
    int *rank = argand_allocate(a,stride*sizeof(int)*6,ARGAND_ALIGNMENT(int));
    size_t *ends = m ? argand_allocate(a,m*2*sizeof(size_t),ARGAND_ALIGNMENT(int)) : NULL;
    ArgandVec3 *to = argand_allocate(a,n*2*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    if (!rank || (m && !ends) || !to) {
        argand_release(a,rank,stride*sizeof(int)*6,ARGAND_ALIGNMENT(int));
        argand_release(a,ends,m*2*sizeof(size_t),ARGAND_ALIGNMENT(int));
        argand_release(a,to,n*2*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    int *indeg = rank+stride, *queue = rank+2*stride, *totals = rank+3*stride, *current = rank+4*stride,
        *component = rank+5*stride;
    ArgandVec3 *delta = to+n;
    for (size_t i = 0; i < stride; i++) rank[i] = indeg[i] = totals[i] = current[i] = 0;
    for (size_t e = 0; e < m; e++) {
        ends[2*e] = index_of(data,data->edges[e].source);
        ends[2*e+1] = index_of(data,data->edges[e].target);
        indeg[ends[2*e+1]]++;
    }
    int head = 0, tail = 0;
    for (size_t k = 0; k < n; k++) if (!indeg[k]) queue[tail++] = (int)k;
    while (head < tail) {
        const int i = queue[head++];
        for (size_t e = 0; e < m; e++) if (ends[2*e] == (size_t)i) {
            const size_t t = ends[2*e+1];
            if (rank[t] < rank[i]+1) rank[t] = rank[i]+1;
            if (--indeg[t] == 0) queue[tail++] = (int)t;
        }
    }
    int max_rank = 0;
    for (size_t k = 0; k < n; k++) {
        if (indeg[k]) rank[k] = 1;
        if (rank[k] > max_rank) max_rank = rank[k];
    }
    double measured_x = o.pitch_x, measured_y = o.pitch_y;
    for (size_t k = 0; k < n; k++) {
        if (data->nodes[k].width > measured_x) measured_x = data->nodes[k].width;
        if (data->nodes[k].height > measured_y) measured_y = data->nodes[k].height;
    }
    for (size_t k = 0; k < n; k++) totals[rank[k]]++;
    const bool flat = options->flat;
    const double spacing = o.spacing;
    const int count = (int)n;
    for (size_t k = 0; k < n; k++) {
        const ArgandGraphSpatialNode *node = &data->nodes[k];
        ArgandVec3 target;
        if (options->mode == ARGAND_GRAPH_SPATIAL_RADIAL) {
            const double angle = k*360.0/count, r = spacing*(1+rank[k]*.7);
            const ArgandMath *math = &options->math;
            target = (ArgandVec3){o.origin.x+degrees_cos(math,angle)*r,o.origin.y+degrees_sin(math,angle)*r*.65,
                                  o.origin.z+(!flat ? (rank[k]-max_rank*.5)*spacing*.4 : 0)};
        } else if (options->mode == ARGAND_GRAPH_SPATIAL_FORCE) {
            const uint32_t id = (uint32_t)node->id, seed = o.seed;
            target = (ArgandVec3){o.origin.x+(grid_random(seed,id,1)-.5)*spacing*count*.4,
                                  o.origin.y+(grid_random(seed,id,2)-.5)*spacing*count*.3,
                                  o.origin.z+(!flat ? (grid_random(seed,id,3)-.5)*spacing*count*.2 : 0)};
        } else {
            const int r = rank[k], col = current[r]++;
            target = (ArgandVec3){o.origin.x+(col-(totals[r]-1)*.5)*measured_x,o.origin.y+(max_rank*.5-r)*measured_y,
                                  o.origin.z+(!flat ? (r%2)*o.stagger : 0)};
        }
        to[k] = node->pinned ? node->position : target;
    }
    if (options->mode == ARGAND_GRAPH_SPATIAL_FORCE) for (uint32_t step = 0; step < o.iterations; step++) {
        for (size_t k = 0; k < n; k++) delta[k] = (ArgandVec3){0,0,0};
        for (size_t i = 0; i < n; i++) for (size_t k = i+1; k < n; k++) {
            const ArgandVec3 d = {to[i].x-to[k].x,to[i].y-to[k].y,to[i].z-to[k].z};
            const double dist = kernel_sqrt(&options->math,d.x*d.x+d.y*d.y+d.z*d.z)+.5;
            const double s = spacing*spacing/(dist*dist*dist)*.3;
            const ArgandVec3 f = {d.x*s,d.y*s,d.z*s};
            delta[i] = (ArgandVec3){delta[i].x+f.x,delta[i].y+f.y,delta[i].z+f.z};
            delta[k] = (ArgandVec3){delta[k].x-f.x,delta[k].y-f.y,delta[k].z-f.z};
        }
        for (size_t e = 0; e < m; e++) {
            const size_t i = ends[2*e], k = ends[2*e+1];
            const ArgandVec3 d = {to[k].x-to[i].x,to[k].y-to[i].y,to[k].z-to[i].z};
            const double dist = kernel_sqrt(&options->math,d.x*d.x+d.y*d.y+d.z*d.z)+.1;
            const double s = (dist-spacing)*.015/dist;
            const ArgandVec3 f = {d.x*s,d.y*s,d.z*s};
            delta[i] = (ArgandVec3){delta[i].x+f.x,delta[i].y+f.y,delta[i].z+f.z};
            delta[k] = (ArgandVec3){delta[k].x-f.x,delta[k].y-f.y,delta[k].z-f.z};
        }
        for (size_t k = 0; k < n; k++) if (!data->nodes[k].pinned)
            to[k] = (ArgandVec3){to[k].x+delta[k].x,to[k].y+delta[k].y,to[k].z+delta[k].z};
    }
    int components = 0;
    for (size_t k = 0; k < n; k++) component[k] = -1;
    for (size_t i = 0; i < n; i++) if (component[i] < 0) {
        int h = 0, t = 0;
        queue[t++] = (int)i;
        component[i] = components;
        while (h < t) {
            const size_t at = (size_t)queue[h++];
            for (size_t e = 0; e < m; e++) {
                const size_t b = ends[2*e] == at ? ends[2*e+1] : ends[2*e+1] == at ? ends[2*e] : SIZE_MAX;
                if (b != SIZE_MAX && component[b] < 0) { component[b] = components; queue[t++] = (int)b; }
            }
        }
        components++;
    }
    for (size_t k = 0; k < n; k++)
        out[k] = (ArgandGraphSpatialPlacement){.id=data->nodes[k].id,.position=to[k],.rank=(uint32_t)rank[k],.component=(uint32_t)component[k],
                                               .group=(uint32_t)rank[k]};
    if (summary) *summary = (ArgandGraphSpatialSummary){.ranks=n ? (uint32_t)max_rank+1 : 0,.components=(uint32_t)components,
                                                        .groups=n ? (uint32_t)max_rank+1 : 0,.cycle_nodes=(uint32_t)(n-(size_t)tail)};
    argand_release(a,rank,stride*sizeof(int)*6,ARGAND_ALIGNMENT(int));
    argand_release(a,ends,m*2*sizeof(size_t),ARGAND_ALIGNMENT(int));
    argand_release(a,to,n*2*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    return ARGAND_RESULT_OK;
}

static bool finite_vec(ArgandVec3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

ArgandResult argand_graph_spatial_layout(const ArgandAllocator *provided, const ArgandGraphSpatialData *data,
                                         const ArgandGraphSpatialLayoutOptions *options, ArgandGraphSpatialPlacement *out,
                                         ArgandGraphSpatialSummary *summary)
{
    ArgandAllocator allocator;
    if (!data || !options || (data->node_count && (!out || !data->nodes)) || (data->edge_count && !data->edges) ||
        !argand_allocator_get(provided,&allocator) || options->kind < ARGAND_GRAPH_SPATIAL_PACKED ||
        options->kind > ARGAND_GRAPH_SPATIAL_CALLBACK || options->mode < ARGAND_GRAPH_SPATIAL_LAYERED ||
        options->mode > ARGAND_GRAPH_SPATIAL_RADIAL || options->axis < ARGAND_GRAPH_SPATIAL_DOWN ||
        options->axis > ARGAND_GRAPH_SPATIAL_ACROSS || (options->kind == ARGAND_GRAPH_SPATIAL_CALLBACK && !options->place) ||
        !argand_math_valid(&options->math))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (data->node_count > (options->max_nodes ? options->max_nodes : ARGAND_GRAPH_SPATIAL_MAX_NODES) ||
        data->edge_count > (options->max_edges ? options->max_edges : ARGAND_GRAPH_SPATIAL_MAX_EDGES))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < data->node_count; i++) {
        const ArgandGraphSpatialNode *node = &data->nodes[i];
        if (!node->id || !finite_vec(node->position) || !(node->width >= 0) || !(node->height >= 0) ||
            !isfinite(node->width) || !isfinite(node->height)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t k = 0; k < i; k++) if (data->nodes[k].id == node->id) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t e = 0; e < data->edge_count; e++)
        if (index_of(data,data->edges[e].source) == SIZE_MAX || index_of(data,data->edges[e].target) == SIZE_MAX ||
            !isfinite(data->edges[e].weight)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!data->node_count) {
        if (summary) *summary = (ArgandGraphSpatialSummary){0};
        return ARGAND_RESULT_OK;
    }
    switch (options->kind) {
    case ARGAND_GRAPH_SPATIAL_PACKED: return packed(&allocator,data,options,out,summary);
    case ARGAND_GRAPH_SPATIAL_GRID: return grid(&allocator,data,options,out,summary);
    case ARGAND_GRAPH_SPATIAL_CALLBACK: break;
    }
    const ArgandResult status = options->place(options->place_user,data,out);
    if (status == ARGAND_RESULT_OK && summary) *summary = (ArgandGraphSpatialSummary){0};
    return status;
}
