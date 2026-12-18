#include <argand/backdrop.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "backdrop line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static uint32_t scalar_at(const ArgandFrame *frame, int32_t x, int32_t y, ArgandCellStyle *style)
{
    ArgandCellView v;
    if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &v) != ARGAND_RESULT_OK) return 0;
    if (style) *style = v.style;
    const unsigned char *b = (const unsigned char *)v.glyph.data;
    if (!v.glyph.count) return ' ';
    if (v.glyph.count == 1) return b[0];
    if (v.glyph.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
}
static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

static const ArgandRgba red = {200, 0, 0, 255}, blue = {0, 0, 200, 255}, black = {0, 0, 0, 255};

static ArgandResult column_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    (void)user; (void)view;
    *out = at.x + at.width / 2;  /* Sample center, in cells. */
    return ARGAND_RESULT_OK;
}
static ArgandResult split_color(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out)
{
    (void)user; (void)view;
    *out = fmod(scalar, 1) < .5 ? red : blue;  /* Left half of each cell red. */
    return ARGAND_RESULT_OK;
}
static ArgandResult half_threshold(void *user, int32_t x, int32_t y, unsigned dot, double *out)
{
    (void)user; (void)x; (void)y; (void)dot;
    *out = .5;
    return ARGAND_RESULT_OK;
}
static ArgandResult left_dots(void *user, const ArgandRgba pixels[8], unsigned *dots)
{
    (void)user;
    *dots = 0;
    for (unsigned k = 0; k < 8; ++k) if (pixels[k].red) *dots |= 1u << k;
    return ARGAND_RESULT_OK;
}

static ArgandBackdropView view_of(ArgandCellSize size)
{
    ArgandBackdropView v = {0};
    v.size = size;
    v.background = black;
    v.camera = (ArgandCameraPose){.position = {0, 0, 0}, .yaw = 0, .pitch = 0, .roll = 0};
    v.fov_degrees = 90;
    v.near_depth = .1;
    v.far_depth = 100;
    return v;
}

static int fields(void)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){4, 2}, &frame));
    const ArgandBackdropView view = view_of((ArgandCellSize){4, 2});
    ArgandBackdropLayer layer = {0};
    layer.kind = ARGAND_BACKDROP_LAYER_FIELD;
    layer.field = (ArgandBackdropField){.scalar = column_scalar, .color = split_color, .threshold = half_threshold,
                                        .grid = ARGAND_GLYPHS_SAMPLES, .sampling = ARGAND_GLYPHS_HALF_BLOCK,
                                        .average = ARGAND_AVERAGE_SRGB, .background = black};
    ArgandCellStyle style;
    /* Samples, half-block reduction: each half averages one red and one blue column. */
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 2, 1, &style) == 0x2580 && same(style.foreground, (ArgandRgba){100, 0, 100, 255}));
    /* A contrast rule splits the cell into braille over the remaining samples. */
    layer.field.sampling = ARGAND_GLYPHS_BRAILLE;
    layer.field.contrast = left_dots;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 0, 0, &style) == 0x2800 + 1 + 2 + 4 + 64 && same(style.foreground, red) &&
          same(style.background, blue));
    layer.field.contrast = NULL;
    /* Direct encodings. */
    layer.field.grid = ARGAND_GLYPHS_HALF_COLUMNS;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 1, 0, &style) == 0x258c && same(style.foreground, red) && same(style.background, blue));
    layer.field.grid = ARGAND_GLYPHS_HALF_BLOCK;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 3, 1, &style) == 0x2580 && same(style.foreground, blue) && same(style.background, blue));
    layer.field.grid = ARGAND_GLYPHS_CELL;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 0, 0, &style) == ' ' && same(style.background, blue));
    /* Dither: the right samples' scalars have fraction .75 > .5, the left .25. */
    layer.field.grid = ARGAND_GLYPHS_DITHER;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 2, 0, &style) == 0x2800 + 8 + 16 + 32 + 128 && same(style.background, black));
    layer.field.threshold = NULL;
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    return 0;
}

typedef struct Count { unsigned calls; double depth; } Count;

static ArgandResult ahead(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t i, ArgandStar *out)
{
    (void)view; (void)cx; (void)cy; (void)cz;
    Count *c = user;
    ++c->calls;
    *out = (ArgandStar){.position = {0, 0, -(i ? c->depth * 2 : c->depth)}, .luminance = 1, .seed = i};
    return ARGAND_RESULT_OK;
}
static ArgandResult bright(void *user, const ArgandBackdropView *view, const ArgandStar *star, double d, double z, ArgandStarLook *out,
                           ArgandStarMark *marks, size_t capacity)
{
    (void)user; (void)view; (void)d; (void)z; (void)capacity;
    *out = (ArgandStarLook){.color = star->seed ? blue : red, .mark_count = 1, .trail_alpha = 1};
    marks[0] = (ArgandStarMark){.alpha = 1, .scalar = '+'};
    return ARGAND_RESULT_OK;
}
static ArgandResult lattice_star(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t i, ArgandStar *out)
{
    ++((Count *)user)->calls;
    return argand_star_hash(NULL, view, cx, cy, cz, i, out);
}
static ArgandResult failing(void *user, const ArgandBackdropView *view, ArgandCellLayer *cells)
{
    (void)user; (void)view; (void)cells;
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

/* A row of n marks from one star straight ahead; the capacity the draw
 * handed the look is kept. */
typedef struct Row { size_t n, capacity; } Row;
static ArgandResult straight(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t i, ArgandStar *out)
{
    (void)user; (void)view; (void)cx; (void)cy; (void)cz; (void)i;
    *out = (ArgandStar){.position = {0, 0, -10}, .luminance = 1};
    return ARGAND_RESULT_OK;
}
static ArgandResult row_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double d, double z, ArgandStarLook *out,
                             ArgandStarMark *marks, size_t capacity)
{
    (void)view; (void)star; (void)d; (void)z;
    Row *row = user;
    row->capacity = capacity;
    *out = (ArgandStarLook){.color = {255, 255, 255, 255}, .mark_count = row->n};
    for (size_t i = 0; i < row->n && i < capacity; ++i) marks[i] = (ArgandStarMark){.dx = (int32_t)i, .alpha = 1, .scalar = 'a' + (uint32_t)i};
    return ARGAND_RESULT_OK;
}

static void *refuse_bytes(void *context, size_t bytes, size_t alignment)
{
    (void)context; (void)bytes; (void)alignment;
    return NULL;
}
static void release_bytes(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)context; (void)address; (void)bytes; (void)alignment;
}

static int mark_storage(void)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){20, 10}, &frame));
    ArgandBackdropView view = view_of((ArgandCellSize){20, 10});
    Row row = {4, 0};
    ArgandBackdropLayer layer = {0};
    layer.kind = ARGAND_BACKDROP_LAYER_STARS;
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LIST, .count = 1, .star = straight, .look = row_look, .user = &row};
    /* A zero capacity is four marks. */
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(row.capacity == 4 && scalar_at(frame, 10, 5, NULL) == 'a' && scalar_at(frame, 13, 5, NULL) == 'd');
    /* More marks than the capacity fail the draw. */
    row.n = 5;
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_CALLBACK_FAILED);
    /* Eight marks with a capacity of eight, more than the four once fixed. */
    row.n = 8;
    layer.stars.mark_capacity = 8;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(row.capacity == 8 && scalar_at(frame, 10, 5, NULL) == 'a' && scalar_at(frame, 17, 5, NULL) == 'h');
    /* One mark with a capacity of one. */
    row.n = 1;
    layer.stars.mark_capacity = 1;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(row.capacity == 1);
    /* A capacity no memory holds is refused before any look runs, as is one
     * the view's allocator refuses, and an allocator with no release. */
    row.capacity = 0;
    layer.stars.mark_capacity = SIZE_MAX;
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_ALLOCATION_FAILED && row.capacity == 0);
    layer.stars.mark_capacity = 8;
    const ArgandAllocator refusing = {.allocate = refuse_bytes, .release = release_bytes, .context = NULL};
    view.allocator = &refusing;
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_ALLOCATION_FAILED && row.capacity == 0);
    const ArgandAllocator half = {.allocate = refuse_bytes, .release = NULL, .context = NULL};
    view.allocator = &half;
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT && row.capacity == 0);
    argand_frame_destroy(frame);
    return 0;
}

static int stars(void)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){20, 10}, &frame));
    ArgandBackdropView view = view_of((ArgandCellSize){20, 10});
    ArgandBackdropLayer layer = {0};
    Count count = {0, 10};
    layer.kind = ARGAND_BACKDROP_LAYER_STARS;
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LIST, .count = 1, .star = ahead, .look = bright, .user = &count};
    /* The stock projection puts a star straight ahead at the center cell. */
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    ArgandCellStyle style;
    CHECK(scalar_at(frame, 10, 5, &style) == '+' && same(style.foreground, red) && count.calls == 1);
    /* Two dots on one sample: the nearer, opaque red covers the farther blue. */
    layer.stars.count = 2;
    layer.stars.output = ARGAND_STARS_DOTS;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 10, 5, &style) == 0x2800 + 1 && same(style.foreground, red) && same(style.background, black));
    /* A trail from the previous camera reaches across cells before the mark. */
    layer.stars.count = 1;
    layer.stars.output = ARGAND_STARS_GLYPHS;
    view.previous = (ArgandCameraPose){.position = {-4, 0, 0}, .yaw = 0, .pitch = 0, .roll = 0};
    view.has_previous = true;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 10, 5, NULL) == '+' && scalar_at(frame, 13, 5, NULL) >= 0x2800);
    layer.stars.trail_limit = 2;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(scalar_at(frame, 13, 5, NULL) == 0x2580 || scalar_at(frame, 13, 5, NULL) == ' ');
    view.has_previous = false;

    /* Lattice culling: a sphere visits only cells meeting it; a cube is capped. */
    Count visits = {0, 0};
    layer.stars = (ArgandStarfield){.cell_size = 10, .radius = 4, .per_cell = 1, .star = lattice_star, .user = &visits};
    view.camera.position = (ArgandVec3){5, 5, 5};
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(visits.calls == 1);
    visits.calls = 0;
    layer.stars.cull = ARGAND_STARS_CUBE;
    layer.stars.radius = 100;
    layer.stars.max_extent = 2;
    OK(argand_backdrop_render(&layer, 1, &view, frame));
    CHECK(visits.calls == 125);

    /* Stock stars are deterministic and inside their unit cell. */
    ArgandStar a, b;
    const ArgandStarHash seed = {.seed=7};
    OK(argand_star_hash((void *)&seed, &view, 3, -2, 9, 4, &a));
    OK(argand_star_hash((void *)&seed, &view, 3, -2, 9, 4, &b));
    CHECK(a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z);
    CHECK(a.previous.x == b.previous.x && a.previous.y == b.previous.y && a.previous.z == b.previous.z);
    CHECK(a.has_previous == b.has_previous && a.luminance == b.luminance && a.hue == b.hue &&
          a.phase == b.phase && a.seed == b.seed);
    CHECK(a.position.x >= 0 && a.position.x < 1 && a.hue >= 0 && a.hue < 1);

    /* Order and failure rules. */
    ArgandBackdropLayer two[2] = {{0}, {0}};
    two[0].kind = ARGAND_BACKDROP_LAYER_PAINT;
    two[0].paint.paint = failing;
    two[1] = layer;
    two[1].stars.output = ARGAND_STARS_DOTS;
    CHECK(argand_backdrop_render(two, 2, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_backdrop_render(two, 1, &view, frame) == ARGAND_RESULT_CALLBACK_FAILED);
    view.near_depth = 5;
    view.far_depth = 1;
    CHECK(argand_backdrop_render(&layer, 1, &view, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    return 0;
}

/* Zero records are stock: a zero view, a zero field and zero starfields render. */
static int zero(void)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){40, 12}, &frame));
    ArgandBackdropLayer layers[3] = {{0}, {0}, {0}};
    layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
    layers[1].stars.output = ARGAND_STARS_DOTS;
    layers[2].kind = ARGAND_BACKDROP_LAYER_STARS;
    layers[2].stars.mirror_z = true;  /* A different lattice, so glyphs do not cover every dot. */
    ArgandBackdropView view = {0};
    OK(argand_backdrop_render(layers, 3, &view, frame));
    unsigned dots = 0, glyphs = 0;
    for (int32_t y = 0; y < 12; ++y) for (int32_t x = 0; x < 40; ++x) {
        const uint32_t s = scalar_at(frame, x, y, NULL);
        dots += s > 0x2800 && s <= 0x28ff;
        glyphs += s == 0xb7;
    }
    CHECK(dots > 0 && glyphs > 0);
    argand_frame_destroy(frame);
    return 0;
}

/* Over a scene: stars pass a depth test against the scene's plane, and cells
 * no star owns encode exactly as the scene canvas encodes them. */
typedef struct Over { Count count; ArgandCanvas *scene; } Over;

static ArgandResult behind_wall(void *user, const ArgandBackdropView *view, ArgandCellPoint sample, double depth, bool *out)
{
    (void)view;
    double stored;
    const ArgandResult r = argand_canvas_depth(((Over *)user)->scene, sample, &stored);
    *out = r == ARGAND_RESULT_OK && depth < stored;
    return r;
}

static bool same_cell(const ArgandFrame *frame, const ArgandCanvas *scene, ArgandCanvasRender encode, int32_t x, int32_t y)
{
    ArgandSampledCell expected;
    ArgandCellStyle style;
    if (argand_canvas_cell(scene, (ArgandCellPoint){x, y}, encode, &expected) != ARGAND_RESULT_OK) return false;
    const uint32_t s = scalar_at(frame, x, y, &style);
    char bytes[4] = {0};
    if (s < 0x80) bytes[0] = (char)s;
    else { bytes[0] = (char)(0xe0 | (s >> 12)); bytes[1] = (char)(0x80 | ((s >> 6) & 63)); bytes[2] = (char)(0x80 | (s & 63)); }
    return !memcmp(bytes, expected.glyph, expected.glyph_size) && same(style.background, expected.style.background) &&
           (s == ' ' || same(style.foreground, expected.style.foreground));
}

static int over(void)
{
    Over user = {{0, 10}, NULL};
    OK(argand_canvas_create(NULL, (ArgandCellSize){40, 40}, &user.scene));
    OK(argand_canvas_clear(user.scene, black));
    OK(argand_canvas_depth_clear(user.scene, 1e9));
    for (int32_t y = 0; y < 40; ++y) for (int32_t x = 0; x < 20; ++x)  /* A wall at depth 5, left half. */
        OK(argand_canvas_fragment(user.scene, NULL, (ArgandCanvasFragment){.sample = {x, y}, .depth = 5, .ink = {.color = blue}, .opacity = 0}, NULL));
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){20, 10}, &frame));
    ArgandBackdropView view = view_of((ArgandCellSize){20, 10});
    ArgandBackdropLayer layer = {0};
    layer.kind = ARGAND_BACKDROP_LAYER_STARS;
    layer.stars = (ArgandStarfield){.source = ARGAND_STARS_LIST, .count = 1, .output = ARGAND_STARS_DOTS, .star = ahead,
                                    .look = bright, .visible = behind_wall, .user = &user};
    const ArgandCanvasRender encode = {.sample = {.mode = ARGAND_GLYPHS_BRAILLE, .average = ARGAND_AVERAGE_SRGB_FLOOR}, .coverage = ARGAND_COVERAGE_CONTRAST};
    ArgandCellStyle style;
    /* Straight ahead, right of the wall: the star owns its cell. */
    OK(argand_backdrop_render_over(&layer, 1, &view, user.scene, encode, frame));
    CHECK(scalar_at(frame, 10, 5, &style) == 0x2801 && same(style.foreground, red));
    for (int32_t y = 0; y < 10; ++y) for (int32_t x = 0; x < 20; ++x)
        if (x != 10 || y != 5) CHECK(same_cell(frame, user.scene, encode, x, y));
    /* Seen from x = 4 the star falls behind the wall and every cell is the scene's. */
    view.camera.position.x = 4;
    OK(argand_backdrop_render_over(&layer, 1, &view, user.scene, encode, frame));
    for (int32_t y = 0; y < 10; ++y) for (int32_t x = 0; x < 20; ++x) CHECK(same_cell(frame, user.scene, encode, x, y));
    CHECK(scalar_at(frame, 6, 5, NULL) == 0x28ff);
    CHECK(argand_backdrop_render_over(&layer, 1, &view, NULL, encode, frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    argand_canvas_destroy(user.scene);
    return 0;
}

static ArgandResult plain_color(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out)
{
    (void)user; (void)view; (void)scalar;
    *out = (ArgandRgba){20, 30, 40, 255};
    return ARGAND_RESULT_OK;
}

static ArgandResult one_star(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t i, ArgandStar *out)
{
    (void)user; (void)view; (void)x; (void)y; (void)z; (void)i;
    *out = (ArgandStar){.position = {0, 0, -5}};
    return ARGAND_RESULT_OK;
}

static ArgandResult star_at(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                            bool *visible, double *x, double *y, double *depth)
{
    (void)user; (void)view; (void)camera; (void)world;
    *visible = true; *x = 3; *y = 5; *depth = 5;
    return ARGAND_RESULT_OK;
}

static ArgandResult first_fragment(void *user, const ArgandLayerResolveCell *cell, ArgandSampledCell *out)
{
    const ArgandLayerSampleView *s = &cell->samples[3];  /* Sample (3, 5) of cell (1, 1). */
    *(uint32_t *)user = s->count ? s->fragments[0].tag.owner : 0;
    *out = (ArgandSampledCell){.glyph = " ", .glyph_size = 1, .style = {.foreground = s->background, .background = s->background}, .owner = 0};
    return ARGAND_RESULT_OK;
}

/* The sample stage drawn into a layer raster: field backgrounds and star
 * fragments with the view's tag, left for the caller to resolve. */
static int raster(void)
{
    ArgandLayerRaster *r = NULL;
    CHECK(argand_layer_raster_create(NULL, &(ArgandLayerRasterOptions){.cells = {3, 2}, .sampling = ARGAND_GLYPHS_HYBRID}, &r) == ARGAND_RESULT_OK);
    ArgandBackdropLayer layers[2] = {{0}, {0}};
    layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    layers[0].field = (ArgandBackdropField){.color = plain_color, .grid = ARGAND_GLYPHS_SAMPLES, .sampling = ARGAND_GLYPHS_HYBRID};
    layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
    layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LIST, .count = 1, .output = ARGAND_STARS_DOTS, .star = one_star,
                                        .project = star_at};
    ArgandBackdropView view = {.size = {3, 2}, .target = r,
                               .star_tag = {.owner = 77, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_GLYPHS_BRAILLE}};
    CHECK(argand_backdrop_render(layers, 2, &view, NULL) == ARGAND_RESULT_OK);
    uint32_t owner = 0;
    ArgandSampledCell cell;
    CHECK(argand_layer_raster_cell_with(r, (ArgandCellPoint){1, 1}, first_fragment, &owner, &cell) == ARGAND_RESULT_OK);
    CHECK(owner == 77 && cell.style.background.red == 20 && cell.style.background.blue == 40);
    ArgandBackdropLayer cells = {0};
    cells.kind = ARGAND_BACKDROP_LAYER_CELLS;
    cells.cells.cell = NULL;
    CHECK(argand_backdrop_render(&cells, 1, &view, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_layer_raster_destroy(r);
    return 0;
}

/* ---- A sky as one picture ----------------------------------------------- */

typedef struct Dusk { unsigned asked; bool refuse; } Dusk;
static ArgandResult dusk(void *user, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    Dusk *d = user;
    ++d->asked;
    *out = (at.x + at.width / 2) / view->size.columns;
    return d->refuse ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
}
static ArgandResult dusk_color(void *user, const ArgandBackdropView *view, double scalar, ArgandRgba *out)
{
    (void)user; (void)view;
    *out = (ArgandRgba){(uint8_t)(scalar * 120), 0, 0, 255};
    return ARGAND_RESULT_OK;
}
/* Straight ahead of a camera in the middle of its view: star i stands at column i of the rows, at the middle of a cell. */
static ArgandResult in_rows(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world, bool *visible,
                            double *x, double *y, double *depth)
{
    (void)user; (void)view; (void)camera;
    *visible = true;
    *x = world.x; *y = world.y; *depth = 1;
    return ARGAND_RESULT_OK;
}
static ArgandResult each_cell(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t i, ArgandStar *out)
{
    (void)user; (void)x; (void)y; (void)z;
    *out = (ArgandStar){.position = {i % view->size.columns + .5, i / view->size.columns + .5, 0}, .previous = {0, 0, 0},
                        .has_previous = false, .luminance = 1, .hue = 0, .phase = 0, .seed = 0};
    return ARGAND_RESULT_OK;
}
static ArgandResult white_mark(void *user, const ArgandBackdropView *view, const ArgandStar *star, double d, double z, ArgandStarLook *out,
                               ArgandStarMark *marks, size_t capacity)
{
    (void)view; (void)star; (void)d; (void)z; (void)capacity;
    memset(out, 0, sizeof *out);
    out->color = (ArgandRgba){255, 255, 255, 255};
    out->mark_count = 1;
    marks[0] = (ArgandStarMark){.alpha = user ? *(const double *)user : 1, .scalar = '*'};
    return ARGAND_RESULT_OK;
}

static int pictures(void)
{
    const ArgandCellSize size = {24, 16};
    ArgandBackdropView view = view_of(size);
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, size, &frame));
    Dusk asked = {0};
    ArgandBackdropLayer layers[2] = {{.kind = ARGAND_BACKDROP_LAYER_FIELD}, {.kind = ARGAND_BACKDROP_LAYER_STARS}};
    layers[0].field = (ArgandBackdropField){.scalar = dusk, .color = dusk_color, .user = &asked, .grid = ARGAND_GLYPHS_HALF_BLOCK, .sampling = ARGAND_GLYPHS_SHAPES};
    layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LIST, .count = 1, .output = ARGAND_STARS_GLYPHS, .star = each_cell, .look = white_mark,
                                        .project = in_rows, .tag = {.sampling = ARGAND_GLYPHS_SHAPES}};

    /* The field is asked for half cells alone, and the star is one part of an octant on the field's own color. */
    OK(argand_backdrop_render(layers, 2, &view, frame));
    CHECK(asked.asked == size.columns * size.rows * 2);
    ArgandCellStyle star, sky;
    uint32_t drawn = scalar_at(frame, 0, 0, &star);
    CHECK(drawn < 0x2800 || drawn > 0x28ff);
    CHECK(star.foreground.green > 200 && star.background.green == 0 && star.background.red < 10);
    int last = -1;
    for (int32_t x = 1; x < (int32_t)size.columns; ++x) {
        CHECK(scalar_at(frame, x, 5, &sky) != '*');
        CHECK(sky.background.red >= last && sky.background.green == 0);
        last = sky.background.red;
    }
    CHECK(last > 100);

    /* A style of the view asks for the same picture, whatever the layers do. */
    ArgandFrame *styled;
    OK(argand_frame_create(NULL, size, &styled));
    layers[0].field.sampling = ARGAND_GLYPHS_CELL;
    layers[1].stars.tag.sampling = ARGAND_GLYPHS_CELL;
    view.raster.glyphs = ARGAND_GLYPHS_SHAPES;
    OK(argand_backdrop_render(layers, 2, &view, styled));
    for (int32_t y = 0; y < (int32_t)size.rows; ++y) for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        ArgandCellStyle a, b;
        CHECK(scalar_at(frame, x, y, &a) == scalar_at(styled, x, y, &b) && same(a.foreground, b.foreground) && same(a.background, b.background));
    }
    argand_frame_destroy(styled);

    /* One layer alone does not change the others, and another style is stronger than what the layers ask for. */
    view.raster.glyphs = ARGAND_GLYPHS_AS_DRAWN;
    layers[0].field.sampling = ARGAND_GLYPHS_SHAPES;
    OK(argand_backdrop_render(layers, 2, &view, frame));
    CHECK(scalar_at(frame, 0, 0, NULL) == '*' && scalar_at(frame, 3, 3, NULL) == 0x2580);
    layers[1].stars.tag.sampling = ARGAND_GLYPHS_SHAPES;
    view.raster.glyphs = ARGAND_GLYPHS_HALF_BLOCK;
    OK(argand_backdrop_render(layers, 2, &view, frame));
    CHECK(scalar_at(frame, 0, 0, NULL) == '*');
    view.raster.glyphs = ARGAND_GLYPHS_AS_DRAWN;

    /* A star in every cell, and no star where there is no light. */
    layers[1].stars.count = (size_t)size.columns * size.rows;
    OK(argand_backdrop_render(layers, 2, &view, frame));
    for (int32_t y = 0; y < (int32_t)size.rows; ++y) for (int32_t x = 0; x < (int32_t)size.columns; ++x)
        CHECK((drawn = scalar_at(frame, x, y, NULL)) != 32 && drawn != 0x2580 && (drawn < 0x2800 || drawn > 0x28ff));
    double light = 0;
    layers[1].stars.user = &light;
    OK(argand_backdrop_render(layers, 2, &view, frame));
    CHECK(scalar_at(frame, 4, 4, NULL) < 0x2800 || scalar_at(frame, 4, 4, NULL) >= 0x2900);

    /* What a formula refuses is refused, and a look without a number. */
    asked.refuse = true;
    CHECK(argand_backdrop_render(layers, 2, &view, frame) == ARGAND_RESULT_CALLBACK_FAILED);
    asked.refuse = false;
    light = NAN;
    CHECK(argand_backdrop_render(layers, 2, &view, frame) == ARGAND_RESULT_CALLBACK_FAILED);
    argand_frame_destroy(frame);
    return 0;
}

int main(void)
{
    if (fields() || stars() || mark_storage() || zero() || over() || raster() || pictures()) return 1;
    puts("backdrop: ok");
    return 0;
}
