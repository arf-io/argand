#include "model_shapes_internal.h"
#include "cell_fit_internal.h"
#include "component_internal.h"
#include "spatial_internal.h"
#include "surface_internal.h"
#include "spatial_mesh_internal.h"

#include <math.h>
#include <string.h>

enum { ACROSS = 4, DOWN = 8 };

typedef struct ShapedCell { ArgandByteView glyph; ArgandCellStyle style; } ShapedCell;

struct ModelShapes {
    ArgandAllocator allocator;
    ArgandShaderPainter painter;    /* The one that loaded the model. */
    bool processor;                 /* The painter that was given could not: the SDK's own from here on. */
    void *model;
    uint64_t loaded;                /* What it was loaded from. */
    ArgandRgba *pixels, *before;
    ShapedCell *cells;
    size_t capacity;                /* In cells. */
    ArgandCellSize size;
    bool drawn;                     /* pixels and cells are a picture of `size`. */
    ArgandGlyphStyle mode;        /* Which of ShadyTerm's ways the cells are in. */
    void *view_model;               /* Of this model, as seen so: the same again is the same picture. */
    ArgandPaintedView view;
    uint64_t reflection;            /* And with this in the mirror. */
};

ARGAND_DECLARE_ALIGNMENT(ModelShapes);
ARGAND_DECLARE_ALIGNMENT(ArgandPaintedVertex);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(ArgandVec3);
ARGAND_DECLARE_ALIGNMENT(ShapedCell);
ARGAND_DECLARE_ALIGNMENT(ArgandByteView);
ARGAND_DECLARE_ALIGNMENT(ArgandCellStyle);
ARGAND_DECLARE_ALIGNMENT(uint32_t);

static bool opaque(const ArgandRgba *colors, size_t count)
{
    for (size_t i = 0; colors && i < count; ++i) if (colors[i].alpha != 255) return false;
    return true;
}

bool argand_model_shapes_draws(const ArgandModelViewOptions *o)
{
    return o->draw != ARGAND_MODEL_FACES_AND_WIRE && !o->texture && !o->shade && !o->composite && !o->line_count && !o->point_count &&
           (!o->tint.alpha || o->tint.alpha == 255) && (!o->wire.alpha || o->wire.alpha == 255) && o->mesh->face_count < SIZE_MAX / 64 &&
           opaque(o->mesh->vertex_colors, o->mesh->vertex_count) && opaque(o->mesh->face_colors, o->mesh->face_count);
}

ArgandResult argand_model_shapes_create(const ArgandAllocator *allocator, ModelShapes **out)
{
    ModelShapes *m = argand_allocate(allocator, sizeof *m, ARGAND_ALIGNMENT(ModelShapes));
    if (!m) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(m, 0, sizeof *m);
    m->allocator = *allocator;
    *out = m;
    return ARGAND_RESULT_OK;
}

static void unload(ModelShapes *m)
{
    if (m->model) m->painter.release_model(m->painter.context, m->model);
    m->model = NULL;
    m->view_model = NULL;
}

void argand_model_shapes_forget(ModelShapes *m)
{
    if (!m) return;
    unload(m);
    m->processor = false;
}

static void release_cells(ModelShapes *m)
{
    const size_t points = m->capacity * ACROSS * DOWN;
    argand_release(&m->allocator, m->pixels, points * sizeof *m->pixels, ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&m->allocator, m->before, points * sizeof *m->before, ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&m->allocator, m->cells, m->capacity * sizeof *m->cells, ARGAND_ALIGNMENT(ShapedCell));
    m->pixels = m->before = NULL;
    m->cells = NULL;
    m->capacity = 0;
    m->drawn = false;
}

void argand_model_shapes_destroy(ModelShapes *m)
{
    if (!m) return;
    unload(m);
    release_cells(m);
    argand_release(&m->allocator, m, sizeof *m, ARGAND_ALIGNMENT(ModelShapes));
}

/* ---- what is loaded --------------------------------------------------- */

static uint64_t mixed(uint64_t hash, const void *bytes, size_t count)
{
    const unsigned char *at = bytes;
    while (count) {
        uint64_t word = 0;
        const size_t n = count < sizeof word ? count : sizeof word;
        memcpy(&word, at, n);
        hash = (hash ^ word) * UINT64_C(0x9e3779b97f4a7c15);
        hash ^= hash >> 32;
        at += n;
        count -= n;
    }
    return hash;
}

/* A mesh is told by what is in it: another one can come to lie where the last one was. */
static uint64_t told(const ArgandModelViewOptions *o, const ArgandSpatialTransform *pose, bool mirrored)
{
    const ArgandSpatialMesh *mesh = o->mesh;
    const uint64_t counts[4] = {mesh->vertex_count, mesh->face_count, (uint64_t)o->draw, (mesh->vertex_colors ? 1u : 0u) | (mesh->face_colors ? 2u : 0u) | (mirrored ? 4u : 0u)};
    uint64_t hash = mixed(1, counts, sizeof counts);
    hash = mixed(hash, pose, sizeof *pose);
    hash = mixed(hash, &o->wire, sizeof o->wire);
    for (size_t i = 0; i < mesh->vertex_count; ++i) hash = mixed(hash, &mesh->vertices[i].position, sizeof mesh->vertices[i].position);
    for (size_t i = 0; i < mesh->face_count; ++i) hash = mixed(hash, mesh->faces[i].indices, sizeof mesh->faces[i].indices);
    if (mesh->vertex_colors) hash = mixed(hash, mesh->vertex_colors, mesh->vertex_count * sizeof *mesh->vertex_colors);
    if (mesh->face_colors) hash = mixed(hash, mesh->face_colors, mesh->face_count * sizeof *mesh->face_colors);
    return hash;
}

static uint8_t times(uint8_t a, uint8_t b) { return (uint8_t)((a * b + 127) / 255); }

/* The light on a face is rounded over those that meet it at less than fifty degrees: a cell shows four by eight points
 * now, and at that size one would see every face of a smooth thing. */
static const double CREASE = 0x1.491b7523c161dp-1;      /* cos 50 degrees */

typedef struct Meeting { const ArgandVec3 *facing; const double *size; const uint32_t *start, *faces; } Meeting;

static double product(ArgandVec3 a, ArgandVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static ArgandVec3 rounded(const Meeting *m, uint32_t vertex, size_t face)
{
    ArgandVec3 sum = {0};
    for (uint32_t i = m->start[vertex]; i < m->start[vertex + 1]; ++i) {
        const uint32_t other = m->faces[i];
        if (product(m->facing[face], m->facing[other]) < CREASE) continue;
        sum.x += m->facing[other].x * m->size[other];
        sum.y += m->facing[other].y * m->size[other];
        sum.z += m->facing[other].z * m->size[other];
    }
    const double length = sqrt(product(sum, sum));
    return length > 0 ? (ArgandVec3){sum.x / length, sum.y / length, sum.z / length} : m->facing[face];
}

static ArgandResult triangles(ModelShapes *m, const ArgandSpatialMesh *mesh, const ArgandVec3 *at, ArgandPaintedVertex *out)
{
    const size_t vertices = mesh->vertex_count, faces = mesh->face_count;
    ArgandVec3 *facing = argand_allocate(&m->allocator, faces * sizeof *facing, ARGAND_ALIGNMENT(ArgandVec3));
    double *size = argand_allocate(&m->allocator, faces * sizeof *size, ARGAND_ALIGNMENT(ArgandVec3));
    uint32_t *start = argand_allocate(&m->allocator, (vertices + 1) * sizeof *start, ARGAND_ALIGNMENT(uint32_t));
    uint32_t *meet = argand_allocate(&m->allocator, faces * 3 * sizeof *meet, ARGAND_ALIGNMENT(uint32_t));
    const bool room = facing && size && start && meet;
    if (room) {
        memset(start, 0, (vertices + 1) * sizeof *start);
        for (size_t f = 0; f < faces; ++f) {
            const uint32_t *k = mesh->faces[f].indices;
            const ArgandVec3 a = at[k[0]], b = at[k[1]], c = at[k[2]];
            const ArgandVec3 u = {b.x - a.x, b.y - a.y, b.z - a.z}, v = {c.x - a.x, c.y - a.y, c.z - a.z};
            const ArgandVec3 n = {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
            size[f] = sqrt(product(n, n));
            facing[f] = size[f] > 0 ? (ArgandVec3){n.x / size[f], n.y / size[f], n.z / size[f]} : (ArgandVec3){0};
            for (int i = 0; i < 3; ++i) ++start[k[i]];
        }
        /* The faces at each vertex, one list after another. */
        uint32_t sum = 0;
        for (size_t i = 0; i <= vertices; ++i) { sum += start[i]; start[i] = sum; }
        for (size_t f = faces; f-- > 0;) for (int i = 0; i < 3; ++i) meet[--start[mesh->faces[f].indices[i]]] = (uint32_t)f;
        const Meeting meeting = {.facing = facing, .size = size, .start = start, .faces = meet};
        for (size_t f = 0; f < faces; ++f)
            for (int i = 0; i < 3; ++i) {
                const uint32_t k = mesh->faces[f].indices[i];
                const ArgandVec3 n = rounded(&meeting, k, f);
                ArgandRgba color = mesh->vertex_colors ? mesh->vertex_colors[k] : (ArgandRgba){255, 255, 255, 255};
                if (mesh->face_colors) {
                    const ArgandRgba face = mesh->face_colors[f];
                    color = (ArgandRgba){times(color.red, face.red), times(color.green, face.green), times(color.blue, face.blue), 255};
                }
                out[f * 3 + (size_t)i] = (ArgandPaintedVertex){.position = {(float)at[k].x, (float)at[k].y, (float)at[k].z},
                                                               .normal = {(float)n.x, (float)n.y, (float)n.z}, .color = color};
            }
    }
    argand_release(&m->allocator, facing, faces * sizeof *facing, ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&m->allocator, size, faces * sizeof *size, ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&m->allocator, start, (vertices + 1) * sizeof *start, ARGAND_ALIGNMENT(uint32_t));
    argand_release(&m->allocator, meet, faces * 3 * sizeof *meet, ARGAND_ALIGNMENT(uint32_t));
    return room ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandPaintedVertex bare(ArgandVec3 at, ArgandVec3 normal, ArgandRgba color)
{
    return (ArgandPaintedVertex){.position = {(float)at.x, (float)at.y, (float)at.z}, .normal = {(float)normal.x, (float)normal.y, (float)normal.z}, .color = color};
}

static ArgandResult load(ModelShapes *m, const ArgandModelViewOptions *o, const ArgandSpatialTransform *pose, bool mirrored)
{
    const ArgandSpatialMesh *mesh = o->mesh;
    const ArgandPaintedKind kind = o->draw == ARGAND_MODEL_FACES ? ARGAND_PAINTED_TRIANGLES : o->draw == ARGAND_MODEL_WIRE ? ARGAND_PAINTED_LINES : ARGAND_PAINTED_POINTS;
    const size_t count = kind == ARGAND_PAINTED_TRIANGLES ? mesh->face_count * 3 : kind == ARGAND_PAINTED_LINES ? mesh->face_count * 6 : mesh->vertex_count;
    ArgandPaintedVertex *corners = count ? argand_allocate(&m->allocator, count * sizeof *corners, ARGAND_ALIGNMENT(ArgandPaintedVertex)) : NULL;
    ArgandVec3 *at = mesh->vertex_count ? argand_allocate(&m->allocator, mesh->vertex_count * sizeof *at, ARGAND_ALIGNMENT(ArgandVec3)) : NULL;
    ArgandResult result = (count && !corners) || (mesh->vertex_count && !at) ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK;
    for (size_t i = 0; i < mesh->vertex_count && !result; ++i) result = argand_spatial_transform_point(pose, mesh->vertices[i].position, &at[i]);
    /* Edges and points need a side only in a mirror: that of their face, or between the faces that meet in the point. */
    const size_t normals = !mirrored || kind == ARGAND_PAINTED_TRIANGLES ? 0 : kind == ARGAND_PAINTED_POINTS ? mesh->vertex_count : mesh->face_count;
    ArgandVec3 *side = !result && normals ? argand_allocate(&m->allocator, normals * sizeof *side, ARGAND_ALIGNMENT(ArgandVec3)) : NULL;
    if (side) argand_model_normals(mesh, at, kind == ARGAND_PAINTED_POINTS ? NULL : side, kind == ARGAND_PAINTED_POINTS ? side : NULL);
    else if (!result && normals) result = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!result && count) {
        /* The edges and points: the wire's color, or their own. */
        const ArgandRgba *colors = o->wire.alpha ? NULL : mesh->vertex_colors;
        const ArgandRgba one = o->wire.alpha ? o->wire : (ArgandRgba){255, 255, 255, 255};
        if (kind == ARGAND_PAINTED_TRIANGLES) result = triangles(m, mesh, at, corners);
        else if (kind == ARGAND_PAINTED_POINTS) for (size_t i = 0; i < count; ++i) corners[i] = bare(at[i], side ? side[i] : (ArgandVec3){0}, colors ? colors[i] : one);
        else for (size_t i = 0; i < count; ++i) {
            const uint32_t k = mesh->faces[i / 6].indices[(i % 6 / 2 + i % 2) % 3];
            corners[i] = bare(at[k], side ? side[i / 6] : (ArgandVec3){0}, colors ? colors[k] : one);
        }
    }
    if (!result) result = m->painter.load_model(m->painter.context, kind, corners, count, &m->model);
    if (!result && !m->model) result = ARGAND_RESULT_CALLBACK_FAILED;
    if (result) m->model = NULL;
    argand_release(&m->allocator, side, normals * sizeof *side, ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&m->allocator, at, mesh->vertex_count * sizeof *at, ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&m->allocator, corners, count * sizeof *corners, ARGAND_ALIGNMENT(ArgandPaintedVertex));
    return result;
}

/* ---- how it is seen --------------------------------------------------- */

static void seen(const ArgandModelViewOptions *o, const ArgandSpatialCamera *c, const ArgandSpatialProjection *p, ArgandCellSize size, ArgandPaintedView *v)
{
    memset(v, 0, sizeof *v);
    v->columns = size.columns * ACROSS;
    v->rows = size.rows * DOWN;
    const ArgandVec3 to[3] = {c->right, c->up, c->backward};
    for (int k = 0; k < 3; ++k) {
        v->view[k] = (float)to[k].x;
        v->view[4 + k] = (float)to[k].y;
        v->view[8 + k] = (float)to[k].z;
        v->view[12 + k] = (float)-product(to[k], c->position);
    }
    v->view[15] = 1;
    const double near = p->near_depth, far = p->far_depth, deep = far - near;
    v->project[0] = (float)(1 / p->half_width);
    v->project[5] = (float)(1 / p->half_height);
    if (p->kind == ARGAND_SPATIAL_PERSPECTIVE) {
        v->project[10] = (float)(-(far + near) / deep);
        v->project[11] = -1;
        v->project[14] = (float)(-2 * far * near / deep);
    } else {
        v->project[10] = (float)(-2 / deep);
        v->project[14] = (float)(-(far + near) / deep);
        v->project[15] = 1;
    }
    ArgandVec3 light = o->light.direction;
    if (!o->light.view_space) light = (ArgandVec3){product(light, c->right), product(light, c->up), product(light, c->backward)};
    const double length = sqrt(product(light, light));
    if (length > 0 && o->draw == ARGAND_MODEL_FACES) {
        v->light[0] = (float)(-light.x / length);
        v->light[1] = (float)(-light.y / length);
        v->light[2] = (float)(-light.z / length);
    }
    v->ambient = (float)o->light.ambient;
    v->tint = o->tint.alpha && (o->draw == ARGAND_MODEL_FACES || !o->wire.alpha) && !(o->draw != ARGAND_MODEL_FACES && o->mesh->vertex_colors) ? o->tint :
                                                                                                                 (ArgandRgba){255, 255, 255, 255};
    v->background = o->background;
    /* A radius is in the samples of the other styles, which are twice as far apart. */
    const double wide = 2 * (2 * o->point_radius + 1);
    v->point = wide < 256 ? (uint32_t)wide : 256;
}

/* ---- the cells -------------------------------------------------------- */

static bool same_points(const ArgandRgba *a, const ArgandRgba *b, size_t columns)
{
    for (size_t y = 0; y < DOWN; ++y) if (memcmp(a + y * columns, b + y * columns, ACROSS * sizeof *a)) return false;
    return true;
}

static ArgandResult fit(ModelShapes *m, bool anew)
{
    if (m->mode == ARGAND_GLYPHS_GLOW) {
        /* The glow looks at the cells around each: all of them at once. */
        const size_t cells = (size_t)m->size.columns * m->size.rows;
        ArgandByteView *glyphs = argand_allocate(&m->allocator, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
        ArgandCellStyle *styles = argand_allocate(&m->allocator, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
        ArgandResult result = glyphs && styles ? argand_cells_glow(&m->allocator, m->pixels, m->size.columns, m->size.rows, glyphs, styles) : ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; result == ARGAND_RESULT_OK && i < cells; ++i) m->cells[i] = (ShapedCell){glyphs[i], styles[i]};
        if (glyphs) argand_release(&m->allocator, glyphs, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
        if (styles) argand_release(&m->allocator, styles, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
        return result;
    }
    const ArgandShapeSet set = m->mode == ARGAND_GLYPHS_SHADES ? ARGAND_SHAPE_SET_SHADES : m->mode == ARGAND_GLYPHS_SHAPES_SEXTANTS ? ARGAND_SHAPE_SET_SEXTANTS : ARGAND_SHAPE_SET_SHAPES;
    const size_t columns = (size_t)m->size.columns * ACROSS;
    for (size_t y = 0; y < m->size.rows; ++y)
        for (size_t x = 0; x < m->size.columns; ++x) {
            const size_t from = y * DOWN * columns + x * ACROSS;
            if (!anew && same_points(m->pixels + from, m->before + from, columns)) continue;
            ArgandRgba samples[ACROSS * DOWN];
            for (size_t k = 0; k < DOWN; ++k) memcpy(samples + k * ACROSS, m->pixels + from + k * columns, ACROSS * sizeof *samples);
            ShapedCell *cell = &m->cells[y * m->size.columns + x];
            const ArgandResult result = argand_cell_shapes_in(samples, set, &cell->glyph, &cell->style);
            if (result) return result;
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult room(ModelShapes *m, ArgandCellSize size)
{
    if (size.columns > 16384 / ACROSS || size.rows > 16384 / DOWN) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t cells = (size_t)size.columns * size.rows, points = cells * ACROSS * DOWN;
    if (cells > m->capacity) {
        release_cells(m);
        m->pixels = argand_allocate(&m->allocator, points * sizeof *m->pixels, ARGAND_ALIGNMENT(ArgandRgba));
        m->before = argand_allocate(&m->allocator, points * sizeof *m->before, ARGAND_ALIGNMENT(ArgandRgba));
        m->cells = argand_allocate(&m->allocator, cells * sizeof *m->cells, ARGAND_ALIGNMENT(ShapedCell));
        m->capacity = cells;
        if (!m->pixels || !m->before || !m->cells) { release_cells(m); return ARGAND_RESULT_ALLOCATION_FAILED; }
    }
    if (m->size.columns != size.columns || m->size.rows != size.rows) m->drawn = false;
    m->size = size;
    return ARGAND_RESULT_OK;
}

static ArgandResult picture(ModelShapes *m, const ArgandModelViewOptions *o, const ArgandSpatialTransform *pose, const ArgandPaintedView *view, const ModelMirror *mirror)
{
    const ArgandShaderPainter painter = o->painter.load_model && !m->processor && !mirror ? o->painter : argand_model_painter(m->allocator.allocate ? &m->allocator : NULL);
    if (m->model && (painter.context != m->painter.context || painter.load_model != m->painter.load_model)) unload(m);
    const uint64_t asked = told(o, pose, mirror != NULL);
    ArgandResult result = ARGAND_RESULT_OK;
    if (!m->model || asked != m->loaded) {
        unload(m);
        m->painter = painter;
        if ((result = load(m, o, pose, mirror != NULL))) return result;
        m->loaded = asked;
    }
    const uint64_t reflection = argand_model_mirror_stamp(mirror);
    if (m->drawn && m->view_model == m->model && m->reflection == reflection && !memcmp(view, &m->view, sizeof *view)) return ARGAND_RESULT_OK;
    ArgandRgba *const last = m->pixels;
    m->pixels = m->before;
    m->before = last;
    if (mirror) argand_model_painter_mirror(m->model, mirror);
    result = m->painter.draw_model(m->painter.context, m->model, view, m->pixels);
    if (!result) result = fit(m, !m->drawn);
    m->drawn = !result;
    m->view_model = m->model;
    m->view = *view;
    m->reflection = reflection;
    return result;
}

ArgandResult argand_model_shapes_paint(ModelShapes *m, const ArgandModelViewOptions *o, const ArgandSpatialTransform *pose,
                                       const ArgandSpatialCamera *camera, const ArgandSpatialProjection *projection, ArgandPaintContext *context, ArgandCellSize size,
                                       ArgandGlyphStyle mode, const ModelMirror *mirror)
{
    if (m->mode != mode) m->drawn = false;     /* The same picture in other characters. */
    m->mode = mode;
    ArgandPaintedView view;
    ArgandResult result = room(m, size);
    if (result) return result;
    seen(o, camera, projection, size, &view);
    result = picture(m, o, pose, &view, mirror);
    if (result && result != ARGAND_RESULT_ALLOCATION_FAILED && o->painter.load_model && !m->processor && !mirror) {
        /* A graphics processor can be lost at any time. The picture is not. */
        unload(m);
        m->processor = true;
        result = picture(m, o, pose, &view, NULL);
    }
    if (result) return result;
    const ArgandCellRect clip = argand_paint_clip(context);
    const int64_t left = clip.origin.x > 0 ? clip.origin.x : 0, top = clip.origin.y > 0 ? clip.origin.y : 0;
    const int64_t right = (int64_t)clip.origin.x + clip.size.columns, bottom = (int64_t)clip.origin.y + clip.size.rows;
    for (int64_t y = top; y < bottom && y < size.rows; ++y)
        for (int64_t x = left; x < right && x < size.columns; ++x) {
            const ShapedCell *cell = &m->cells[(size_t)y * size.columns + (size_t)x];
            if (!cell->style.foreground.alpha && !cell->style.background.alpha) continue;
            result = argand_surface_write_glyph(context->surface, (ArgandCellPoint){(int32_t)x, (int32_t)y}, cell->glyph, 1, cell->style, context->owner, true);
            if (result) return result;
        }
    return ARGAND_RESULT_OK;
}
