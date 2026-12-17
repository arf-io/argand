/* The landscapes through the SDK's own 3D raster.
 *
 * The art emits world-space triangles, lines and points. Here they are
 * collected into one mesh with a color per face, one line set and one point
 * set per radius, and drawn by argand_spatial_rasterize with the art's
 * camera. Nothing of the projection is used on this route. */
#include "sdk_raster.h"

#include <argand/spatial_mesh.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct Dot { ArgandVec3 position; ArgandRgba color; int32_t radius; } Dot;
typedef struct Collect {
    ArgandSpatialVertex *vertices;
    ArgandSpatialFace *faces;
    ArgandRgba *face_colors;
    size_t triangles, triangle_room;
    ArgandVec3 *line_points;
    ArgandRgba *line_colors;
    size_t lines, line_room;
    Dot *dots;
    size_t dot_count, dot_room;
    int failed;
} Collect;

static ArgandVec3 world(int32_t x, int32_t y, int32_t z)
{
    /* Q8 units, and the left-handed z turned to face the viewer. */
    return (ArgandVec3){x / 256.0, y / 256.0, -z / 256.0};
}

static ArgandRgba ink(uint32_t rgb, int32_t alpha)
{
    if (alpha > 1000) alpha = 1000;
    if (alpha < 0) alpha = 0;
    return (ArgandRgba){(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, (uint8_t)((alpha * 255 + 500) / 1000)};
}

static int grow(void **items, size_t *room, size_t needed, size_t size)
{
    if (needed <= *room) return 1;
    size_t next = *room ? *room * 2 : 1024;
    while (next < needed) next *= 2;
    void *moved = realloc(*items, next * size);
    if (!moved) return 0;
    *items = moved;
    *room = next;
    return 1;
}

static void triangle(void *user, int32_t ax, int32_t ay, int32_t az, int32_t bx, int32_t by, int32_t bz,
                     int32_t cx, int32_t cy, int32_t cz, uint32_t rgb, int32_t alpha)
{
    Collect *c = user;
    size_t vertex_room = c->triangle_room * 3, face_room = c->triangle_room, color_room = c->triangle_room;
    if (c->failed || !grow((void **)&c->vertices, &vertex_room, (c->triangles + 1) * 3, sizeof(*c->vertices)) ||
        !grow((void **)&c->faces, &face_room, c->triangles + 1, sizeof(*c->faces)) ||
        !grow((void **)&c->face_colors, &color_room, c->triangles + 1, sizeof(*c->face_colors))) {
        c->failed = 1;
        return;
    }
    c->triangle_room = face_room < color_room ? face_room : color_room;
    if (vertex_room / 3 < c->triangle_room) c->triangle_room = vertex_room / 3;
    const uint32_t base = (uint32_t)(c->triangles * 3);
    c->vertices[base] = (ArgandSpatialVertex){.position = world(ax, ay, az), .uv = {0, 0}};
    c->vertices[base + 1] = (ArgandSpatialVertex){.position = world(bx, by, bz), .uv = {0, 0}};
    c->vertices[base + 2] = (ArgandSpatialVertex){.position = world(cx, cy, cz), .uv = {0, 0}};
    c->faces[c->triangles] = (ArgandSpatialFace){.indices = {base, base + 1, base + 2}, .primitive_id = c->triangles};
    c->face_colors[c->triangles++] = ink(rgb, alpha);
}

static void line(void *user, int32_t ax, int32_t ay, int32_t az, int32_t bx, int32_t by, int32_t bz,
                 uint32_t rgb, int32_t alpha)
{
    Collect *c = user;
    size_t point_room = c->line_room * 2, color_room = c->line_room * 2;
    if (c->failed || !grow((void **)&c->line_points, &point_room, (c->lines + 1) * 2, sizeof(*c->line_points)) ||
        !grow((void **)&c->line_colors, &color_room, (c->lines + 1) * 2, sizeof(*c->line_colors))) {
        c->failed = 1;
        return;
    }
    c->line_room = (point_room < color_room ? point_room : color_room) / 2;
    c->line_points[c->lines * 2] = world(ax, ay, az);
    c->line_points[c->lines * 2 + 1] = world(bx, by, bz);
    c->line_colors[c->lines * 2] = c->line_colors[c->lines * 2 + 1] = ink(rgb, alpha);
    ++c->lines;
}

static void point(void *user, int32_t x, int32_t y, int32_t z, uint32_t rgb, int32_t alpha, int32_t radius)
{
    Collect *c = user;
    if (c->failed || !grow((void **)&c->dots, &c->dot_room, c->dot_count + 1, sizeof(*c->dots))) {
        c->failed = 1;
        return;
    }
    c->dots[c->dot_count++] = (Dot){world(x, y, z), ink(rgb, alpha), radius};
}

static int by_radius(const void *a, const void *b)
{
    const Dot *p = a, *q = b;
    return (p->radius > q->radius) - (p->radius < q->radius);
}

static ArgandSpatialCamera camera_of(const int32_t *v)
{
    const double degree = 3.14159265358979323846 / 180 / 256;
    const double sy = sin(v[NR_WORLD_YAW] * degree), cy = cos(v[NR_WORLD_YAW] * degree);
    const double sp = sin(v[NR_WORLD_PITCH] * degree), cp = cos(v[NR_WORLD_PITCH] * degree);
    const double sr = sin(v[NR_WORLD_ROLL] * degree), cr = cos(v[NR_WORLD_ROLL] * degree);
    /* The rows of the yaw, pitch, roll matrix, with z negated. */
    const ArgandVec3 side = {cy, 0, -sy}, lift = {-sp * sy, cp, -sp * cy}, ahead = {cp * sy, sp, cp * cy};
    return (ArgandSpatialCamera){
        .position = world(v[NR_WORLD_CAMERA_X], v[NR_WORLD_CAMERA_Y], v[NR_WORLD_CAMERA_Z]),
        .right = {cr * side.x + sr * lift.x, cr * side.y + sr * lift.y, -(cr * side.z + sr * lift.z)},
        .up = {cr * lift.x - sr * side.x, cr * lift.y - sr * side.y, -(cr * lift.z - sr * side.z)},
        .backward = {-ahead.x, -ahead.y, ahead.z}};
}

int scenic_sdk_render(const NrScenicArtConfig *config, uint64_t time_ms, ArgandSampleAverage average,
                      ArgandFrame **frame)
{
    Collect c = {0};
    const NrScenicArtSink sink = {&c, triangle, line, point};
    const int32_t *v = config->world;
    if (!nrScenicArtDraw(config, time_ms, &sink) || c.failed) return 0;
    qsort(c.dots, c.dot_count, sizeof(*c.dots), by_radius);

    enum { SETS = 32 };
    ArgandSpatialPoints sets[SETS];
    ArgandVec3 *positions = malloc((c.dot_count ? c.dot_count : 1) * sizeof(*positions));
    ArgandRgba *colors = malloc((c.dot_count ? c.dot_count : 1) * sizeof(*colors));
    size_t set_count = 0;
    int ok = positions && colors;
    for (size_t i = 0; ok && i < c.dot_count; ++i) {
        positions[i] = c.dots[i].position;
        colors[i] = c.dots[i].color;
        if (!i || c.dots[i].radius != c.dots[i - 1].radius) {
            if (set_count == SETS) { ok = 0; break; }
            sets[set_count++] = (ArgandSpatialPoints){.points = positions + i, .colors = colors + i,
                                                      .radius = c.dots[i].radius};
        }
        ++sets[set_count - 1].count;
    }

    const double columns = v[NR_WORLD_WIDTH] * 2.0, rows = v[NR_WORLD_HEIGHT] * 4.0;
    const ArgandSpatialCamera camera = camera_of(v);
    const bool flat = v[NR_WORLD_PROJECTION] != 0;
    const double half = flat ? v[NR_WORLD_SPAN] / 512.0
                             : tan(v[NR_WORLD_FOV] * 3.14159265358979323846 / 180 / 256 / 2);
    const uint32_t background = (uint32_t)v[NR_WORLD_BACKGROUND];
    const ArgandSpatialLines lines = {.points = c.line_points, .count = c.lines * 2, .colors = c.line_colors};
    const ArgandCompositeOptions encoded = {.space = ARGAND_COLOR_SRGB};
    const ArgandSpatialRasterOptions options = {
        .projection = {.kind = flat ? ARGAND_SPATIAL_ORTHOGRAPHIC : ARGAND_SPATIAL_PERSPECTIVE, .half_width = half, .half_height = half * rows / columns, .near_depth = 1.5, .far_depth = 1e7},
        .camera = &camera, .samples = {(uint32_t)columns, (uint32_t)rows},
        .background = {(uint8_t)(background >> 16), (uint8_t)(background >> 8), (uint8_t)background, 255},
        .lines = &lines, .line_count = c.lines ? 1 : 0, .points = sets, .point_count = set_count,
        .layers = 8, .composite = &encoded};
    ArgandSpatialMesh *mesh = NULL;
    ArgandSpatialRaster *raster = NULL;
    const ArgandSpatialMeshData data = {.vertices = c.vertices, .vertex_count = c.triangles * 3, .faces = c.faces, .face_count = c.triangles, .vertex_colors = NULL, .face_colors = c.face_colors};
    ok = ok && argand_spatial_mesh_create(NULL, &data, &mesh) == ARGAND_RESULT_OK;
    const ArgandSpatialMeshInstance instance = {.mesh = mesh, .tint = {255, 255, 255, 255}};
    ok = ok && argand_spatial_rasterize(NULL, &options, &instance, 1, &raster) == ARGAND_RESULT_OK;
    argand_frame_destroy(*frame);
    *frame = NULL;
    ok = ok && argand_spatial_raster_frame_with(raster, (ArgandSampleOptions){.mode = ARGAND_GLYPHS_BRAILLE, .average = average}, NULL, frame) == ARGAND_RESULT_OK;
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);
    free(positions);
    free(colors);
    free(c.vertices);
    free(c.faces);
    free(c.face_colors);
    free(c.line_points);
    free(c.line_colors);
    free(c.dots);
    return ok;
}
