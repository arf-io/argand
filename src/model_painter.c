/* Models drawn with the processor: triangles, lines and points into pixels, with a depth for each. The model view uses
 * it where there is no graphics processor. argand_spatial_rasterize is the exact one; this is the one for moving pictures. */
#include "model_shapes_internal.h"

#include "allocator.h"
#include "color_internal.h"

#include <math.h>
#include <string.h>

enum { LIGHT_STEPS = 4096 };        /* Enough that every byte comes back from linear light as it was. */

typedef struct Corner { float position[3], normal[3], light[3]; } Corner;
typedef struct Model {
    ArgandAllocator allocator;
    ArgandPaintedKind kind;
    Corner *corners;
    size_t count;
    float *depth;
    size_t depth_capacity;
    uint8_t encoded[LIGHT_STEPS];
    const ModelMirror *mirror;      /* argand_model_painter_mirror's; NULL without one. */
} Model;
ARGAND_DECLARE_ALIGNMENT(Model);
ARGAND_DECLARE_ALIGNMENT(Corner);
ARGAND_DECLARE_ALIGNMENT(float);

/* By way of double, which gives the same as the functions for float: tools/use_bundled_math.py knows those for double. */
static float ceil_of(float v) { return (float)ceil((double)v); }
static float floor_of(float v) { return (float)floor((double)v); }
static float round_of(float v) { return (float)round((double)v); }
static float root_of(float v) { return (float)sqrt((double)v); }
static float size_of(float v) { return (float)fabs((double)v); }
static float least(float a, float b) { return (float)fmin((double)a, (double)b); }
static float most(float a, float b) { return (float)fmax((double)a, (double)b); }

static void release(void *context, void *model)
{
    Model *m = model;
    (void)context;
    if (!m) return;
    const ArgandAllocator allocator = m->allocator;
    argand_release(&allocator, m->corners, m->count * sizeof *m->corners, ARGAND_ALIGNMENT(Corner));
    argand_release(&allocator, m->depth, m->depth_capacity * sizeof *m->depth, ARGAND_ALIGNMENT(float));
    argand_release(&allocator, m, sizeof *m, ARGAND_ALIGNMENT(Model));
}

static ArgandResult load(void *context, ArgandPaintedKind kind, const ArgandPaintedVertex *vertices, size_t count, void **out)
{
    ArgandAllocator allocator;
    if (!out || (count && !vertices) || kind < ARGAND_PAINTED_TRIANGLES || kind > ARGAND_PAINTED_POINTS || !argand_allocator_get(context, &allocator))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(Corner)) return ARGAND_RESULT_OUT_OF_RANGE;
    Model *m = argand_allocate(&allocator, sizeof *m, ARGAND_ALIGNMENT(Model));
    if (!m) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(m, 0, sizeof *m);
    m->allocator = allocator;
    m->kind = kind;
    m->count = count;
    if (count && !(m->corners = argand_allocate(&allocator, count * sizeof *m->corners, ARGAND_ALIGNMENT(Corner)))) {
        m->count = 0;
        release(context, m);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < count; ++i) {
        const ArgandPaintedVertex *v = &vertices[i];
        Corner *c = &m->corners[i];
        memcpy(c->position, v->position, sizeof c->position);
        memcpy(c->normal, v->normal, sizeof c->normal);
        c->light[0] = (float)argand_srgb_decode_byte(v->color.red);
        c->light[1] = (float)argand_srgb_decode_byte(v->color.green);
        c->light[2] = (float)argand_srgb_decode_byte(v->color.blue);
    }
    for (int i = 0; i < LIGHT_STEPS; ++i) m->encoded[i] = argand_srgb_encode_byte(i / (double)(LIGHT_STEPS - 1));
    *out = m;
    return ARGAND_RESULT_OK;
}

/* A corner on its way to the pixels: in clip space, and what goes over the surface with it. */
typedef struct Seen { float clip[4], eye[3], normal[3], light[3]; } Seen;

typedef struct Job {
    Model *model;
    const ArgandPaintedView *view;
    ArgandRgba *pixels;
    float tint[3];
    bool lit;
    const ModelMirror *mirror;
} Job;

static void by(const float m[16], const float v[3], float out[4])
{
    for (int k = 0; k < 4; ++k) out[k] = m[k] * v[0] + m[4 + k] * v[1] + m[8 + k] * v[2] + m[12 + k];
}

static Seen see(const Job *job, const Corner *c)
{
    Seen s;
    const float *m = job->view->view;
    float eye[4];
    by(m, c->position, eye);
    by(job->view->project, eye, s.clip);
    memcpy(s.eye, eye, sizeof s.eye);
    for (int k = 0; k < 3; ++k) {
        s.normal[k] = m[k] * c->normal[0] + m[4 + k] * c->normal[1] + m[8 + k] * c->normal[2];
        s.light[k] = c->light[k] * job->tint[k];
    }
    return s;
}

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static ArgandRgba ink(const Job *job, const float light[3], float level)
{
    uint8_t out[3];
    for (int k = 0; k < 3; ++k) {
        const float v = light[k] * level * (LIGHT_STEPS - 1) + 0.5f;
        out[k] = job->model->encoded[v < 0 ? 0 : v > LIGHT_STEPS - 1 ? LIGHT_STEPS - 1 : (int)v];
    }
    return (ArgandRgba){out[0], out[1], out[2], 255};
}

static float level_of(const Job *job, const float normal[3])
{
    const float cosine = dot(normal, job->view->light);
    return job->view->ambient + (1 - job->view->ambient) * (cosine > 0 ? cosine : 0);
}

/* Across and down in pixels, the depth, and one over the distance. */
typedef struct Spot { float x, y, z, w; } Spot;

static Spot spot(const Job *job, const Seen *s)
{
    const float w = 1 / s->clip[3];
    return (Spot){(s->clip[0] * w + 1) * 0.5f * (float)job->view->columns, (1 - s->clip[1] * w) * 0.5f * (float)job->view->rows, s->clip[2] * w, w};
}

/* The whole pixels whose middles lie from one place to another, kept to the picture. */
static int first(float from, int limit) { const float at = ceil_of(from - 0.5f); return !(at > 0) ? 0 : at > (float)limit ? limit : (int)at; }
static int last(float to, int limit) { const float at = floor_of(to - 0.5f); return !(at >= 0) ? -1 : at >= (float)limit ? limit - 1 : (int)at; }

static void triangle(const Job *job, const Seen *a, const Seen *b, const Seen *c)
{
    const Seen *s[3] = {a, b, c};
    const Spot p[3] = {spot(job, a), spot(job, b), spot(job, c)};
    const int columns = (int)job->view->columns, rows = (int)job->view->rows;
    const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
    if (!(size_of(area) > 1e-9f) || !isfinite(area)) return;
    const float top = least(p[0].y, least(p[1].y, p[2].y)), bottom = most(p[0].y, most(p[1].y, p[2].y));
    const int y0 = first(top, rows), y1 = last(bottom, rows);
    if (y0 > y1) return;
    /* The side that is seen is the lit one: the plane of the triangle turned to the eye says which way the normals go. */
    float turned[3][3] = {{0}};
    bool flat = true;
    if (job->lit || job->mirror) {
        const float u[3] = {b->eye[0] - a->eye[0], b->eye[1] - a->eye[1], b->eye[2] - a->eye[2]};
        const float v[3] = {c->eye[0] - a->eye[0], c->eye[1] - a->eye[1], c->eye[2] - a->eye[2]};
        float side[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        /* The eye is at the middle of everything, or, where distance makes nothing smaller, far back along z. */
        if (job->view->project[15] > 0 ? side[2] < 0 : dot(side, a->eye) > 0) for (int k = 0; k < 3; ++k) side[k] = -side[k];
        for (int i = 0; i < 3; ++i) {
            const float way = dot(s[i]->normal, side) < 0 ? -1.0f : 1.0f;
            for (int k = 0; k < 3; ++k) turned[i][k] = s[i]->normal[k] * way;
        }
        flat = !memcmp(turned[0], turned[1], sizeof turned[0]) && !memcmp(turned[0], turned[2], sizeof turned[0]);
    }
    const float same = !job->lit ? 1 : flat ? level_of(job, turned[0]) : 1;
    const bool plain = !memcmp(a->light, b->light, sizeof a->light) && !memcmp(a->light, c->light, sizeof a->light);
    const ArgandRgba whole = ink(job, a->light, same);
    /* The share of each corner at a pixel, a step to the right, and a row down. */
    const float over = 1 / area;
    float right[3], down[3], start[3];
    for (int i = 0; i < 3; ++i) {
        const Spot *from = &p[(i + 1) % 3], *to = &p[(i + 2) % 3];
        right[i] = (from->y - to->y) * over;
        down[i] = (to->x - from->x) * over;
        start[i] = ((from->x - 0.5f) * (to->y - 0.5f) - (to->x - 0.5f) * (from->y - 0.5f)) * over;
    }
    const float z_right = right[0] * p[0].z + right[1] * p[1].z + right[2] * p[2].z;
    for (int y = y0; y <= y1; ++y) {
        /* Where the row goes into the triangle and out of it. */
        float from = 0, to = (float)(columns - 1), share[3];
        for (int i = 0; i < 3; ++i) {
            share[i] = start[i] + down[i] * (float)y;
            if (right[i] > 0) from = most(from, -share[i] / right[i]);
            else if (right[i] < 0) to = least(to, -share[i] / right[i]);
            else if (share[i] < 0) to = -1;
        }
        if (!(from <= to)) continue;
        const int x0 = (int)ceil_of(from), x1 = (int)floor_of(to);
        float *depth = job->model->depth + (size_t)y * (size_t)columns;
        ArgandRgba *pixels = job->pixels + (size_t)y * (size_t)columns;
        const float z0 = share[0] * p[0].z + share[1] * p[1].z + share[2] * p[2].z;
        for (int x = x0; x <= x1; ++x) {
            const float z = z0 + z_right * (float)x;
            if (!(z < depth[x])) continue;
            depth[x] = z;
            if (plain && flat && !job->mirror) { pixels[x] = whole; continue; }
            float w[3], sum = 0;
            for (int i = 0; i < 3; ++i) { w[i] = (share[i] + right[i] * (float)x) * p[i].w; sum += w[i]; }
            sum = 1 / sum;
            float light[3], level = same;
            for (int k = 0; k < 3; ++k) light[k] = (a->light[k] * w[0] + b->light[k] * w[1] + c->light[k] * w[2]) * sum;
            float n[3] = {turned[0][0], turned[0][1], turned[0][2]};
            if (!flat) {
                for (int k = 0; k < 3; ++k) n[k] = turned[0][k] * w[0] + turned[1][k] * w[1] + turned[2][k] * w[2];
                const float length = root_of(dot(n, n));
                if (length > 0) for (int k = 0; k < 3; ++k) n[k] /= length;
                if (job->lit) level = level_of(job, n);
            }
            if (job->mirror) {
                float at[3], shown[3];
                for (int k = 0; k < 3; ++k) {
                    at[k] = (a->eye[k] * w[0] + b->eye[k] * w[1] + c->eye[k] * w[2]) * sum;
                    shown[k] = light[k] * level;
                }
                argand_model_mirror_shine(job->mirror, at, n, light, shown);
                pixels[x] = ink(job, shown, 1);
                continue;
            }
            pixels[x] = ink(job, light, level);
        }
    }
}

/* Where the way from a, in front of the nearest plane, to b, behind it, goes through. */
static Seen cut(const Seen *a, const Seen *b)
{
    const float da = a->clip[2] + a->clip[3], db = b->clip[2] + b->clip[3], t = da / (da - db);
    Seen out;
    const float *from = (const float *)a, *to = (const float *)b;
    float *at = (float *)&out;
    for (size_t k = 0; k < sizeof out / sizeof *at; ++k) at[k] = from[k] + (to[k] - from[k]) * t;
    return out;
}

static bool before(const Seen *s) { return s->clip[2] + s->clip[3] > 0 && s->clip[3] > 0; }

static void triangle_before(const Job *job, const Seen corners[3])
{
    Seen kept[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const Seen *a = &corners[i], *b = &corners[(i + 1) % 3];
        if (before(a)) kept[count++] = *a;
        if (before(a) != before(b)) kept[count++] = before(a) ? cut(a, b) : cut(b, a);
    }
    for (int i = 2; i < count; ++i) triangle(job, &kept[0], &kept[i - 1], &kept[i]);
}

static void dot_at(const Job *job, int x, int y, float z, ArgandRgba color)
{
    if (x < 0 || y < 0 || x >= (int)job->view->columns || y >= (int)job->view->rows) return;
    const size_t at = (size_t)y * job->view->columns + (size_t)x;
    if (!(z <= job->model->depth[at])) return;
    job->model->depth[at] = z;
    job->pixels[at] = color;
}

static void line(const Job *job, Seen a, Seen b)
{
    if (!before(&a) && !before(&b)) return;
    if (!before(&a)) a = cut(&b, &a);
    else if (!before(&b)) b = cut(&a, &b);
    const Spot p = spot(job, &a), q = spot(job, &b);
    /* Only what is in the picture is walked, however far the line goes past it. */
    const float dx = q.x - p.x, dy = q.y - p.y, width = (float)job->view->columns, height = (float)job->view->rows;
    float from = 0, to = 1;
    const float edges[4][2] = {{-dx, p.x}, {dx, width - p.x}, {-dy, p.y}, {dy, height - p.y}};
    for (int i = 0; i < 4; ++i) {
        if (!isfinite(edges[i][0]) || !isfinite(edges[i][1])) return;
        if (edges[i][0] < 0) from = most(from, edges[i][1] / edges[i][0]);
        else if (edges[i][0] > 0) to = least(to, edges[i][1] / edges[i][0]);
        else if (edges[i][1] < 0) return;
    }
    if (from > to) return;
    const int steps = (int)ceil_of(most(size_of(dx), size_of(dy)) * (to - from));
    for (int i = 0; i <= steps; ++i) {
        const float t = steps ? from + (to - from) * (float)i / (float)steps : from, wa = (1 - t) * p.w, wb = t * q.w, sum = 1 / (wa + wb);
        float light[3];
        for (int k = 0; k < 3; ++k) light[k] = (a.light[k] * wa + b.light[k] * wb) * sum;
        if (job->mirror) {          /* Its normal is that of one face from end to end. */
            float at[3], own[3];
            for (int k = 0; k < 3; ++k) at[k] = (a.eye[k] * wa + b.eye[k] * wb) * sum;
            memcpy(own, light, sizeof own);
            argand_model_mirror_shine(job->mirror, at, a.normal, own, light);
        }
        dot_at(job, (int)floor_of(p.x + dx * t), (int)floor_of(p.y + dy * t), p.z + (q.z - p.z) * t, ink(job, light, 1));
    }
}

static void point(const Job *job, const Seen *s)
{
    if (!before(s)) return;
    const Spot p = spot(job, s);
    const uint32_t wide = job->view->point ? job->view->point : 1;
    const float left = round_of(p.x - (float)wide / 2), top = round_of(p.y - (float)wide / 2);
    if (!(left > -65536 && left < 65536 && top > -65536 && top < 65536)) return;
    float light[3] = {s->light[0], s->light[1], s->light[2]};
    if (job->mirror) argand_model_mirror_shine(job->mirror, s->eye, s->normal, s->light, light);
    const ArgandRgba color = ink(job, light, 1);
    for (uint32_t y = 0; y < wide; ++y)
        for (uint32_t x = 0; x < wide; ++x) dot_at(job, (int)left + (int)x, (int)top + (int)y, p.z, color);
}

static ArgandResult draw(void *context, void *model, const ArgandPaintedView *view, ArgandRgba *pixels)
{
    Model *m = model;
    (void)context;
    if (!m || !view || !pixels || !view->columns || !view->rows || view->columns > 16384 || view->rows > 16384 || view->point > 256)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = (size_t)view->columns * view->rows;
    if (count > m->depth_capacity) {
        argand_release(&m->allocator, m->depth, m->depth_capacity * sizeof *m->depth, ARGAND_ALIGNMENT(float));
        m->depth = argand_allocate(&m->allocator, count * sizeof *m->depth, ARGAND_ALIGNMENT(float));
        m->depth_capacity = m->depth ? count : 0;
        if (!m->depth) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < count; ++i) { pixels[i] = view->background; m->depth[i] = 1; }       /* The furthest plane. */
    Job job = {.model = m, .view = view, .pixels = pixels, .lit = view->light[0] != 0 || view->light[1] != 0 || view->light[2] != 0, .mirror = m->mirror};
    job.tint[0] = (float)argand_srgb_decode_byte(view->tint.red);
    job.tint[1] = (float)argand_srgb_decode_byte(view->tint.green);
    job.tint[2] = (float)argand_srgb_decode_byte(view->tint.blue);
    const size_t each = m->kind == ARGAND_PAINTED_TRIANGLES ? 3 : m->kind == ARGAND_PAINTED_LINES ? 2 : 1;
    for (size_t i = 0; i + each <= m->count; i += each) {
        Seen seen[3];
        for (size_t k = 0; k < each; ++k) seen[k] = see(&job, &m->corners[i + k]);
        if (each == 3) triangle_before(&job, seen);
        else if (each == 2) line(&job, seen[0], seen[1]);
        else point(&job, seen);
    }
    return ARGAND_RESULT_OK;
}

void argand_model_painter_mirror(void *model, const ModelMirror *mirror) { ((Model *)model)->mirror = mirror; }

ArgandShaderPainter argand_model_painter(const ArgandAllocator *allocator)
{
    /* The context is never written through. */
    return (ArgandShaderPainter){.context = (void *)(uintptr_t)allocator, .load_model = load, .draw_model = draw, .release_model = release};
}
