#include <argand/surface.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define POINT(x, y) ((ArgandCellPoint){x, y})
#define RECT(x, y, w, h) ((ArgandCellRect){{x, y}, {w, h}})
#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})
#define COUNT(a) (sizeof(a) / sizeof(*(a)))
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static const ArgandRgba black = {0, 0, 0, 255};
static const ArgandRgba white = {255, 255, 255, 255};
static const ArgandRgba red = {255, 0, 0, 255};
static const ArgandCellStyle ink = {.foreground = {255, 255, 255, 255}, .background = {0}};
static const ArgandCellStyle tile = {.foreground = {255, 255, 255, 255}, .background = {255, 0, 0, 255}};

static ArgandFrame *make_frame(const ArgandAllocator *allocator, uint32_t columns, uint32_t rows)
{
    ArgandFrame *frame;
    CHECK(argand_frame_create(allocator, (ArgandCellSize){columns, rows}, &frame) == ARGAND_RESULT_OK);
    return frame;
}

static ArgandCellView cell(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame, POINT(x, y), &view) == ARGAND_RESULT_OK);
    return view;
}

static ArgandCellBackground background(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellBackground value;
    CHECK(argand_frame_background(frame, POINT(x, y), &value) == ARGAND_RESULT_OK);
    return value;
}

static bool matches(ArgandCellView a, ArgandByteView glyph, uint8_t columns, ArgandOwnerToken owner)
{
    return a.owner == owner && a.glyph_columns == columns && a.glyph.count == glyph.count &&
           (!glyph.count || memcmp(a.glyph.data, glyph.data, glyph.count) == 0);
}

static ArgandSurfaceLayer layer(const ArgandFrame *source, ArgandCellRect region, ArgandCellPoint at)
{
    return (ArgandSurfaceLayer){.source = source, .region = region, .position = at,
                                .opacity = 1, .owners = ARGAND_SURFACE_OWNERS_SHARED};
}

static void nested_clip_preserves_cluster_footprint(void)
{
    static const char wide[] = "\xe7\x95\x8c";
    ArgandFrame *frame = make_frame(NULL, 8, 4);
    ArgandSurfaceView root, viewport, child;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    CHECK(argand_surface_child(&root, RECT(1, 1, 4, 2), NULL, &viewport) == ARGAND_RESULT_OK);
    CHECK(argand_surface_child(&viewport, RECT(-1, 0, 6, 2), NULL, &child) == ARGAND_RESULT_OK);
    ArgandCellRect clip;
    CHECK(argand_surface_clip(&child, &clip) == ARGAND_RESULT_OK && clip.origin.x == 1 &&
          clip.origin.y == 1 && clip.size.columns == 4 && clip.size.rows == 2);
    CHECK(argand_frame_set_glyph(frame, POINT(0, 1), BYTES("a"), 1, ink, 70) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, POINT(5, 1), BYTES("b"), 1, ink, 71) == ARGAND_RESULT_OK);

    CHECK(argand_surface_glyph(&child, POINT(0, 0), BYTES(wide), 2, tile, 11) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&child, POINT(4, 0), BYTES(wide), 2, tile, 13) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&child, POINT(2, 0), BYTES(wide), 2, tile, 19) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 0, 1), BYTES("a"), 1, 70));
    CHECK(matches(cell(frame, 1, 1), BYTES(""), 0, 11));
    CHECK(matches(cell(frame, 2, 1), BYTES(wide), 2, 19));
    CHECK(matches(cell(frame, 3, 1), BYTES(wide), 2, 19));
    CHECK(cell(frame, 3, 1).lead.x == 2);
    CHECK(matches(cell(frame, 4, 1), BYTES(""), 0, 13));
    CHECK(matches(cell(frame, 5, 1), BYTES("b"), 1, 71));

    ArgandFrame *source = make_frame(NULL, 6, 2);
    for (int x = 0; x < 6; x += 2)
        CHECK(argand_frame_set_glyph(source, POINT(x, 0), BYTES(wide), 2, tile,
                                     (ArgandOwnerToken)(30 + x)) == ARGAND_RESULT_OK);
    const uint8_t alpha[] = {255,255,255,0,255,255, 255,255,255,255,255,255};
    const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0,0},{6,2}}, .radius = 0, .alpha = alpha, .stride = 6, .count = COUNT(alpha)};
    ArgandSurfaceLayer paint = layer(source, RECT(0, 0, 6, 2), POINT(-1, 0));
    paint.mask = &mask;
    CHECK(argand_surface_compose(&viewport, &paint, 1) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 1, 1), BYTES(""), 0, 30));
    CHECK(background(frame, 2, 1).owner == 32 && background(frame, 3, 1).owner == 19);
    CHECK(matches(cell(frame, 2, 1), BYTES(wide), 2, 19));
    CHECK(matches(cell(frame, 3, 1), BYTES(wide), 2, 19));

    ArgandSurfaceView half;
    CHECK(argand_surface_child(&root, RECT(3, 1, 1, 1), NULL, &half) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&half, POINT(0, 0), BYTES("X"), 1,
                               (ArgandCellStyle){.foreground = white, .background = black}, 84) == ARGAND_RESULT_OK);
    CHECK(argand_surface_erase_glyph(&half, POINT(0, 0)) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 3, 1), BYTES(wide), 2, 19));
    CHECK(cell(frame, 3, 1).style.background.red == 0);
    CHECK(cell(frame, 2, 1).style.background.red == 255);
    CHECK(background(frame, 3, 1).owner == 84);
    CHECK(argand_surface_erase_glyph(&root, POINT(3, 1)) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 2, 1), BYTES(""), 0, 32));
    CHECK(matches(cell(frame, 3, 1), BYTES(""), 0, 84));

    /* A layer crop can supply a continuation's background alone. */
    paint = layer(source, RECT(1, 0, 1, 1), POINT(6, 1));
    CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 6, 1), BYTES(""), 0, 30));
    CHECK(cell(frame, 7, 1).style.background.alpha == 0);
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
}

static void shape_masks_and_resize(void)
{
    ArgandFrame *frame = make_frame(NULL, 5, 5);
    ArgandSurfaceView root, shape, inner;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ELLIPSE, .bounds = RECT(0, 0, 5, 5)};
    CHECK(argand_surface_child(&root, RECT(0, 0, 5, 5), &mask, &shape) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&shape, RECT(0, 0, 5, 5), red, 2) == ARGAND_RESULT_OK);
    CHECK(background(frame, 0, 0).color.alpha == 0 && background(frame, 2, 0).owner == 2);
    mask.kind = ARGAND_SHAPE_DIAMOND;
    mask.bounds = RECT(0, 0, 4, 4);
    CHECK(argand_surface_child(&root, RECT(0, 0, 5, 5), &mask, &shape) == ARGAND_RESULT_OK);
    double coverage;
    CHECK(argand_surface_coverage(&shape, POINT(1, 0), &coverage) == ARGAND_RESULT_OK && coverage == 1);
    CHECK(argand_surface_coverage(&shape, POINT(0, 0), &coverage) == ARGAND_RESULT_OK && coverage == 0);
    mask = (ArgandSurfaceMask){.kind = ARGAND_SHAPE_ROUNDED, .bounds = RECT(0, 0, 5, 5),
                               .radius = 2};
    CHECK(argand_surface_child(&root, RECT(0, 0, 5, 5), &mask, &shape) == ARGAND_RESULT_OK);
    CHECK(argand_surface_coverage(&shape, POINT(0, 0), &coverage) == ARGAND_RESULT_OK && coverage == 0);
    CHECK(argand_surface_coverage(&shape, POINT(1, 0), &coverage) == ARGAND_RESULT_OK && coverage == 1);

    const uint8_t samples[] = {128, 255, 0, 0, 128, 128};
    mask = (ArgandSurfaceMask){.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0,0},{2,2}}, .radius = 0, .alpha = samples, .stride = 4, .count = COUNT(samples)};
    CHECK(argand_surface_child(&root, RECT(1, 1, 2, 2), &mask, &shape) == ARGAND_RESULT_OK);
    CHECK(argand_surface_child(&shape, RECT(0, 0, 2, 2), &mask, &inner) == ARGAND_RESULT_OK);
    CHECK(argand_surface_coverage(&inner, POINT(0, 1), &coverage) == ARGAND_RESULT_OK &&
          fabs(coverage - (128.0/255.0)*(128.0/255.0)) < 1e-15);
    CHECK(argand_surface_glyph(&inner, POINT(0, 0), BYTES("W"), 2, ink, 44) == ARGAND_RESULT_OK);
    CHECK(cell(frame, 1, 1).style.foreground.alpha == 64 && cell(frame, 2, 1).owner == 44);
    CHECK(argand_surface_fill(&root, RECT(1, 1, 1, 1), white, 5) == ARGAND_RESULT_OK);
    CHECK(argand_frame_resize(frame, (ArgandCellSize){2, 5}) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 1, 1), BYTES(""), 0, 5));
    CHECK(argand_surface_coverage(&inner, POINT(1, 0), &coverage) == ARGAND_RESULT_OK && coverage == 0);
    CHECK(argand_frame_resize(frame, (ArgandCellSize){8, 5}) == ARGAND_RESULT_OK);
    CHECK(argand_surface_coverage(&inner, POINT(1, 0), &coverage) == ARGAND_RESULT_OK && coverage == 1);
    CHECK(argand_surface_coverage(&root, POINT(5, 0), &coverage) == ARGAND_RESULT_OK && coverage == 0);

    mask.count = 5;
    CHECK(argand_surface_child(&root, RECT(0, 0, 2, 2), &mask, &inner) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    /* A mask draws five of the shapes; the others are a window's, and one past the list is none. */
    static const ArgandShape not_masks[] = {ARGAND_SHAPE_HEXAGON, ARGAND_SHAPE_CAPSULE, ARGAND_SHAPE_POLYGON, (ArgandShape)(ARGAND_SHAPE_ALPHA + 1)};
    for (size_t i = 0; i < COUNT(not_masks); ++i) {
        const ArgandSurfaceMask other = {.kind = not_masks[i], .bounds = RECT(0, 0, 2, 2)};
        CHECK(argand_surface_child(&root, RECT(0, 0, 2, 2), &other, &inner) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    CHECK(argand_surface_child(&root, RECT(0, 0, 1, 1), NULL, &root) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_child(&root, RECT(INT32_MAX, 0, UINT32_MAX, 1), NULL, &shape) == ARGAND_RESULT_OK);
    CHECK(argand_surface_child(&shape, RECT(1, 0, 1, 1), NULL, &inner) == ARGAND_RESULT_OUT_OF_RANGE);
    coverage = -1;
    CHECK(argand_surface_coverage(&shape, POINT(1, 0), &coverage) == ARGAND_RESULT_OUT_OF_RANGE &&
          coverage == -1);
    CHECK(argand_frame_resize(frame, (ArgandCellSize){0, 5}) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 5, 5), white, 7) == ARGAND_RESULT_OK);
    CHECK(argand_surface_compose(&root, NULL, 0) == ARGAND_RESULT_OK);
    CHECK(argand_surface_coverage(&root, POINT(0, 0), &coverage) == ARGAND_RESULT_OK && coverage == 0);
    argand_frame_destroy(frame);
}

typedef struct MapContext {
    unsigned calls;
    ArgandOwnerToken reject;
} MapContext;

static ArgandResult mapped_owner(void *context, ArgandOwnerToken source, ArgandOwnerToken *out)
{
    MapContext *map = context;
    ++map->calls;
    if (source == map->reject) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = source + 100;
    return ARGAND_RESULT_OK;
}

static void ordered_layers_and_alias(void)
{
    ArgandFrame *frame = make_frame(NULL, 5, 1);
    ArgandFrame *source = make_frame(NULL, 2, 1);
    ArgandSurfaceView root, offscreen;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    CHECK(argand_surface_root(source, &offscreen) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 2, 1), black, 5) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&offscreen, RECT(0, 0, 1, 1), white, 12) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&offscreen, RECT(1, 0, 1, 1), black, 14) == ARGAND_RESULT_OK);

    ArgandSurfaceLayer layers[] = {layer(source, RECT(0, 0, 1, 1), POINT(0, 0)),
                                   layer(source, RECT(1, 0, 1, 1), POINT(0, 0))};
    layers[0].opacity = layers[1].opacity = .5;
    CHECK(argand_surface_compose(&root, layers, 2) == ARGAND_RESULT_OK);
    CHECK(background(frame, 0, 0).color.red == 137 && cell(frame, 0, 0).owner == 14);
    ArgandSurfaceLayer reverse[] = {layers[1], layers[0]};
    reverse[0].position.x = reverse[1].position.x = 1;
    CHECK(argand_surface_compose(&root, reverse, 2) == ARGAND_RESULT_OK);
    CHECK(background(frame, 1, 0).color.red == 188 && cell(frame, 1, 0).owner == 12);

    CHECK(argand_frame_set_glyph(frame, POINT(1, 0), BYTES("B"), 1, ink, 51) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&offscreen, POINT(0, 0), BYTES("X"), 1, ink, 13) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&offscreen, POINT(1, 0), BYTES(" "), 1, ink, 15) == ARGAND_RESULT_OK);
    layers[0] = layer(source, RECT(0, 0, 2, 1), POINT(1, 0));
    layers[1] = layer(frame, RECT(1, 0, 1, 1), POINT(3, 0));
    MapContext map = {0};
    layers[0].owners = ARGAND_SURFACE_OWNERS_MAP;
    layers[0].map_owner = mapped_owner;
    layers[0].owner_context = &map;
    CHECK(argand_surface_compose(&root, layers, 2) == ARGAND_RESULT_OK && map.calls == 4);
    CHECK(matches(cell(frame, 1, 0), BYTES("X"), 1, 113));
    CHECK(background(frame, 1, 0).owner == 112);
    CHECK(matches(cell(frame, 2, 0), BYTES(" "), 1, 115));
    CHECK(matches(cell(frame, 3, 0), BYTES("B"), 1, 51));

    layers[0].owners = ARGAND_SURFACE_OWNERS_CLEAR;
    CHECK(argand_surface_compose(&root, layers, 1) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 1, 0), BYTES("X"), 1, 0));
    CHECK(background(frame, 1, 0).owner == 0);
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
}

typedef struct AllocationProbe { size_t calls, fail_at, live; } AllocationProbe;

static void *allocate(void *opaque, size_t bytes, size_t alignment)
{
    AllocationProbe *probe = opaque;
    (void)alignment;
    if (++probe->calls == probe->fail_at) return NULL;
    void *address = malloc(bytes);
    if (address) ++probe->live;
    return address;
}

static void release(void *opaque, void *address, size_t bytes, size_t alignment)
{
    AllocationProbe *probe = opaque;
    (void)bytes;
    (void)alignment;
    --probe->live;
    free(address);
}

/* A letter with four combining accents: one cluster of nine bytes, longer than a cell holds itself. */
#define LONG(letter) letter "\xcc\x81\xcc\x81\xcc\x81\xcc\x81"

static void rollback_and_zero_alpha(void)
{
    AllocationProbe probe = {0};
    ArgandAllocator allocator = {.context = &probe, .allocate = allocate, .release = release};
    ArgandFrame *frame = make_frame(&allocator, 4, 1);
    ArgandFrame *source = make_frame(NULL, 2, 1);
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES(LONG("D")), 1, ink, 1) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(source, POINT(0, 0), BYTES(LONG("A")), 1, tile, 7) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(source, POINT(1, 0), BYTES(LONG("B")), 1, tile, 8) == ARGAND_RESULT_OK);
    const ArgandCellView old = cell(frame, 0, 0);
    const size_t live = probe.live;
    ArgandSurfaceLayer paint = layer(source, RECT(0, 0, 2, 1), POINT(0, 0));
    MapContext map = {0, 8};
    paint.owners = ARGAND_SURFACE_OWNERS_MAP;
    paint.map_owner = mapped_owner;
    paint.owner_context = &map;
    CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OUT_OF_RANGE && map.calls == 3);
    CHECK(cell(frame, 0, 0).glyph.data == old.glyph.data && probe.live == live);
    CHECK(background(frame, 0, 0).color.alpha == 0 && old.glyph.data[0] == 'D');

    paint.owners = ARGAND_SURFACE_OWNERS_SHARED;
    for (size_t i = 1; i <= 4; ++i) {
        probe.fail_at = probe.calls + i;
        CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(cell(frame, 0, 0).glyph.data == old.glyph.data && probe.live == live);
        CHECK(background(frame, 0, 0).color.alpha == 0 && cell(frame, 1, 0).glyph.count == 0);
    }
    probe.fail_at = probe.calls + 1;
    CHECK(argand_surface_glyph(&root, POINT(0, 0), BYTES(LONG("T")), 1, tile, 3) ==
          ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(background(frame, 0, 0).color.alpha == 0 && cell(frame, 0, 0).glyph.data == old.glyph.data);
    const size_t calls = probe.calls;
    paint.opacity = .001;
    CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OK && probe.calls == calls);
    CHECK(cell(frame, 0, 0).glyph.data == old.glyph.data);
    probe.fail_at = 0;
    paint.opacity = 1;
    CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 0, 0), BYTES(LONG("A")), 1, 7));
    CHECK(matches(cell(frame, 1, 0), BYTES(LONG("B")), 1, 8));
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
    CHECK(probe.live == 0);
}

/* A glyph of up to eight bytes is held in its cell: writing, rewriting, staging and resizing allocate nothing for
 * it, and a longer one is allocated and released as before. */
static void glyphs_held_in_their_cells(void)
{
    AllocationProbe probe = {0};
    ArgandAllocator allocator = {.context = &probe, .allocate = allocate, .release = release};
    ArgandFrame *frame = make_frame(&allocator, 6, 2);
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    static const char eight[] = "\xc3\xa9\xcc\x81\xcc\x81\xcc\x81", nine[] = LONG("e");
    CHECK(sizeof eight - 1 == 8 && sizeof nine - 1 == 9);
    size_t calls = probe.calls;
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("a"), 1, ink, 1) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, POINT(1, 0), BYTES(eight), 1, ink, 2) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, POINT(2, 0), BYTES("\xe7\x95\x8c"), 2, ink, 3) == ARGAND_RESULT_OK);
    CHECK(probe.calls == calls);
    CHECK(argand_frame_set_glyph(frame, POINT(4, 0), BYTES(nine), 1, ink, 4) == ARGAND_RESULT_OK);
    CHECK(probe.calls == calls + 1);
    CHECK(matches(cell(frame, 1, 0), BYTES(eight), 1, 2) && matches(cell(frame, 4, 0), BYTES(nine), 1, 4));

    /* The same glyph again: new colours and owner, nothing allocated, a wide glyph's footprint kept. */
    calls = probe.calls;
    CHECK(argand_surface_glyph(&root, POINT(1, 0), BYTES(eight), 1, tile, 5) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&root, POINT(2, 0), BYTES("\xe7\x95\x8c"), 2, tile, 6) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&root, POINT(4, 0), BYTES(nine), 1, tile, 7) == ARGAND_RESULT_OK);
    CHECK(probe.calls == calls);
    CHECK(matches(cell(frame, 1, 0), BYTES(eight), 1, 5) && background(frame, 1, 0).color.red == 255);
    CHECK(matches(cell(frame, 2, 0), BYTES("\xe7\x95\x8c"), 2, 6) && cell(frame, 3, 0).lead.x == 2);
    CHECK(matches(cell(frame, 4, 0), BYTES(nine), 1, 7));
    /* Another glyph in a held one's place, and a short one in a long one's. */
    CHECK(argand_surface_glyph(&root, POINT(1, 0), BYTES("b"), 1, ink, 8) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&root, POINT(4, 0), BYTES("c"), 1, ink, 9) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 1, 0), BYTES("b"), 1, 8) && matches(cell(frame, 4, 0), BYTES("c"), 1, 9));
    CHECK(probe.calls == calls);

    /* A composition stages the frame and paints a long and a held glyph into it. */
    ArgandFrame *source = make_frame(NULL, 2, 1);
    CHECK(argand_frame_set_glyph(source, POINT(0, 0), BYTES(nine), 1, tile, 10) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(source, POINT(1, 0), BYTES(eight), 1, tile, 11) == ARGAND_RESULT_OK);
    ArgandSurfaceLayer paint = layer(source, RECT(0, 0, 2, 1), POINT(0, 1));
    CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 0, 1), BYTES(nine), 1, 10) && matches(cell(frame, 1, 1), BYTES(eight), 1, 11));
    CHECK(matches(cell(frame, 0, 0), BYTES("a"), 1, 1) && matches(cell(frame, 1, 0), BYTES("b"), 1, 8));

    /* Resizing moves held and long glyphs alike. */
    CHECK(argand_frame_resize(frame, (ArgandCellSize){3, 2}) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 0, 0), BYTES("a"), 1, 1) && matches(cell(frame, 0, 1), BYTES(nine), 1, 10));
    CHECK(matches(cell(frame, 1, 1), BYTES(eight), 1, 11) && cell(frame, 2, 0).glyph.count == 0);
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
    CHECK(probe.live == 0);
}

static void exact_alpha_boundaries(void)
{
    const uint8_t outer_byte = 85, inner_byte = 5;
    const ArgandSurfaceMask outer = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0,0},{1,1}}, .radius = 0, .alpha = &outer_byte, .stride = 1, .count = 1};
    const ArgandSurfaceMask inner = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0,0},{1,1}}, .radius = 0, .alpha = &inner_byte, .stride = 1, .count = 1};
    const double opacities[] = {nextafter(.5, 0), .5, nextafter(.5, 1)};
    ArgandFrame *source = make_frame(NULL, 1, 1);
    const ArgandRgba sample = {70, 50, 30, 153};
    CHECK(argand_frame_set_glyph(source, POINT(0, 0), BYTES("X"), 1,
                                 (ArgandCellStyle){.foreground = sample, .background = sample}, 7) == ARGAND_RESULT_OK);
    for (unsigned i = 0; i < COUNT(opacities); ++i) {
        ArgandFrame *frame = make_frame(NULL, 1, 1);
        ArgandSurfaceView root, child;
        CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
        CHECK(argand_surface_child(&root, RECT(0, 0, 1, 1), &outer, &child) == ARGAND_RESULT_OK);
        ArgandSurfaceLayer paint = layer(source, RECT(0, 0, 1, 1), POINT(0, 0));
        paint.mask = &inner;
        paint.opacity = opacities[i];
        MapContext map = {0};
        paint.owners = ARGAND_SURFACE_OWNERS_MAP;
        paint.map_owner = mapped_owner;
        paint.owner_context = &map;
        CHECK(argand_surface_compose(&child, &paint, 1) == ARGAND_RESULT_OK);
        const ArgandCellView got = cell(frame, 0, 0);
        CHECK(got.style.foreground.alpha == (i != 0) && got.style.background.alpha == (i != 0));
        CHECK(got.owner == (i ? 107 : 0) && map.calls == (i ? 2 : 0));
        argand_frame_destroy(frame);
    }
    const uint8_t source_bytes[] = {51, 119}, mask_bytes[] = {155, 153};
    const uint8_t destination_bytes[] = {0, 30}, expected[] = {16, 62}, inks[] = {16, 36};
    for (unsigned i = 0; i < COUNT(expected); ++i) {
        ArgandFrame *frame = make_frame(NULL, 1, 1);
        ArgandSurfaceView root;
        const ArgandRgba old = {30, 50, 70, destination_bytes[i]};
        const ArgandRgba ink_color = {70, 50, 30, source_bytes[i]};
        CHECK(argand_frame_set_glyph(frame, POINT(0,0), BYTES("D"), 1, (ArgandCellStyle){.foreground = old, .background = old}, 8) ==
              ARGAND_RESULT_OK);
        CHECK(argand_frame_set_glyph(source, POINT(0,0), BYTES("X"), 1,
                                     (ArgandCellStyle){.foreground = ink_color, .background = ink_color}, 7) == ARGAND_RESULT_OK);
        CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
        ArgandSurfaceLayer paint = layer(source, RECT(0, 0, 1, 1), POINT(0, 0));
        const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0,0},{1,1}}, .radius = 0, .alpha = &mask_bytes[i], .stride = 1, .count = 1};
        paint.mask = &mask;
        paint.opacity = .5;
        CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OK);
        const ArgandCellView got = cell(frame, 0, 0);
        /* The character that goes leaves nothing to the ink of the one that comes. */
        CHECK(got.style.foreground.alpha == inks[i] && got.style.background.alpha == expected[i]);
        argand_frame_destroy(frame);
    }
    argand_frame_destroy(source);
}

static void positive_mask_underflow(void)
{
    ArgandFrame *frame = make_frame(NULL, 2, 1);
    ArgandSurfaceView chain[141];
    const uint8_t alpha[] = {255, 1};
    const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0,0},{2,1}}, .radius = 0, .alpha = alpha, .stride = 2, .count = 2};
    CHECK(argand_surface_root(frame, &chain[0]) == ARGAND_RESULT_OK);
    for (unsigned i = 1; i < COUNT(chain); ++i)
        CHECK(argand_surface_child(&chain[i-1], RECT(0, 0, 2, 1), &mask, &chain[i]) == ARGAND_RESULT_OK);
    ArgandSurfaceView *view = &chain[COUNT(chain)-1];
    double coverage;
    CHECK(argand_surface_coverage(view, POINT(1, 0), &coverage) == ARGAND_RESULT_OK);
    CHECK(coverage == nextafter(0, 1));
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("W"), 2, ink, 5) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(view, POINT(0, 0), BYTES("X"), 1, ink, 7) == ARGAND_RESULT_OK);
    CHECK(matches(cell(frame, 0, 0), BYTES("X"), 1, 7) && !cell(frame, 1, 0).glyph.count);
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("W"), 2, ink, 5) == ARGAND_RESULT_OK);
    CHECK(argand_surface_erase_glyph(view, POINT(1, 0)) == ARGAND_RESULT_OK);
    CHECK(!cell(frame, 0, 0).glyph.count && !cell(frame, 1, 0).glyph.count);
    argand_frame_destroy(frame);
}

static void linear_color_boundaries(void)
{
    ArgandFrame *frame = make_frame(NULL, 1, 1);
    ArgandFrame *source = make_frame(NULL, 1, 1);
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    ArgandSurfaceLayer paint = layer(source, RECT(0, 0, 1, 1), POINT(0, 0));
    paint.opacity = .5;
    for (uint8_t s = 0; s <= 10; ++s) {
        const ArgandRgba top = {s, s, s, 255};
        CHECK(argand_frame_set_glyph(source, POINT(0,0), BYTES("S"), 1,
                                     (ArgandCellStyle){.foreground = top, .background = top}, 7) == ARGAND_RESULT_OK);
        for (uint8_t d = 0; d <= 10; ++d) {
            const ArgandRgba base = {d, d, d, 255};
            /* The same character: its ink mixes with the ink that is there. */
            CHECK(argand_frame_set_glyph(frame, POINT(0,0), BYTES("S"), 1,
                                         (ArgandCellStyle){.foreground = base, .background = base}, 8) == ARGAND_RESULT_OK);
            CHECK(argand_surface_compose(&root, &paint, 1) == ARGAND_RESULT_OK);
            const ArgandCellView got = cell(frame, 0, 0);
            const unsigned expected = (s + d + 1u) / 2u;
            CHECK(got.style.foreground.red == expected && got.style.background.red == expected);
        }
    }
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
}

static bool near_gray(ArgandRgba color, int value) { return abs(color.red - value) < 3 && abs(color.green - value) < 3 && abs(color.blue - value) < 3 && color.alpha == 255; }

/* The two colors of a divided cell lie over what was there, neither over the other: half white and half white are one
 * gray, however the cell comes to be there. A letter's ink lies on its own background. */
/* A letter over a star takes its place; over a dotted picture it stands on the picture's light. */
static void letter_over_dots(void)
{
    ArgandFrame *frame = make_frame(NULL, 3, 1);
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK && argand_surface_fill(&root, RECT(0, 0, 3, 1), black, 1) == ARGAND_RESULT_OK);
    const ArgandCellStyle ink = {.foreground = white};
    const ArgandByteView dots[3] = {BYTES("\xe2\xa0\x82"), BYTES("\xe2\xa2\x80"), BYTES("\xe2\xa0\x87")};      /* One dot, one of the lowest row, three. */
    for (int i = 0; i < 3; ++i) CHECK(argand_surface_glyph(&root, POINT(i, 0), dots[i], 1, ink, 2) == ARGAND_RESULT_OK);
    for (int i = 0; i < 3; ++i) CHECK(argand_surface_glyph(&root, POINT(i, 0), BYTES("a"), 1, ink, 3) == ARGAND_RESULT_OK);
    CHECK(near_gray(background(frame, 0, 0).color, 0) && near_gray(background(frame, 1, 0).color, 0));
    CHECK(background(frame, 2, 0).color.red > 40);
    argand_frame_destroy(frame);
}

static void divided_cells(void)
{
    const ArgandRgba half = {255, 255, 255, 128};
    const ArgandCellStyle both = {.foreground = half, .background = half};
    const ArgandByteView marks[3] = {BYTES("\xe2\x96\x80"), BYTES("\xf0\x9f\xac\x80"), BYTES("\xf0\x9c\xb4\x80")};   /* A half block, a sextant and an octant. */
    ArgandFrame *frame = make_frame(NULL, 4, 1), *source = make_frame(NULL, 4, 1);
    ArgandSurfaceView root, own;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK && argand_surface_root(source, &own) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 4, 1), black, 1) == ARGAND_RESULT_OK);
    for (int i = 0; i < 3; ++i) CHECK(argand_surface_glyph(&root, POINT(i, 0), marks[i], 1, both, 2) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&root, POINT(3, 0), BYTES("a"), 1, both, 2) == ARGAND_RESULT_OK);
    const int gray = background(frame, 0, 0).color.red;
    CHECK(gray > 180 && gray < 192);
    for (int i = 0; i < 3; ++i) CHECK(near_gray(cell(frame, i, 0).style.foreground, gray) && near_gray(background(frame, i, 0).color, gray));
    CHECK(cell(frame, 3, 0).style.foreground.alpha == 128);
    /* A full block has no other half: its ink stays seen through, and lies on the ground it came with. */
    CHECK(argand_surface_glyph(&root, POINT(3, 0), BYTES("\xe2\x96\x88"), 1, (ArgandCellStyle){.foreground = half, .background = red}, 2) == ARGAND_RESULT_OK);
    CHECK(cell(frame, 3, 0).style.foreground.alpha == 128 && cell(frame, 3, 0).style.foreground.red == 255 && background(frame, 3, 0).color.green == 0);
    /* A layer of opaque halves, at half its opacity. */
    const ArgandCellStyle opaque = {.foreground = white, .background = white};
    CHECK(argand_surface_fill(&root, RECT(0, 0, 4, 1), black, 1) == ARGAND_RESULT_OK);
    for (int i = 0; i < 3; ++i) CHECK(argand_frame_set_glyph(source, POINT(i, 0), marks[i], 1, opaque, 7) == ARGAND_RESULT_OK);
    ArgandFrame *under = make_frame(NULL, 4, 1);
    ArgandSurfaceView below;
    CHECK(argand_surface_root(under, &below) == ARGAND_RESULT_OK && argand_surface_fill(&below, RECT(0, 0, 4, 1), black, 1) == ARGAND_RESULT_OK);
    ArgandSurfaceLayer faded = layer(source, RECT(0, 0, 4, 1), POINT(0, 0));
    faded.opacity = .5;
    CHECK(argand_surface_compose(&below, &faded, 1) == ARGAND_RESULT_OK);
    for (int i = 0; i < 3; ++i) CHECK(near_gray(cell(under, i, 0).style.foreground, gray) && near_gray(background(under, i, 0).color, gray));
    argand_frame_destroy(under);
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
}

/* Everything beneath a color that is seen through takes the color: text, shapes and ground alike. */
static void seen_through(void)
{
    ArgandFrame *frame = make_frame(NULL, 4, 1);
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame, &root) == ARGAND_RESULT_OK);
    const ArgandRgba veil = {0, 0, 255, 128};
    const ArgandCellStyle text = {.foreground = red, .background = black};
    const ArgandByteView marks[3] = {BYTES("t"), BYTES("\xe2\xa3\xbf"), BYTES("\xe2\x96\x80")};  /* A letter, braille and half a block. */
    for (int i = 0; i < 3; ++i) CHECK(argand_frame_set_glyph(frame, POINT(i, 0), marks[i], 1, text, 1) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 4, 1), veil, 2) == ARGAND_RESULT_OK);
    for (int i = 0; i < 3; ++i) {
        const ArgandCellView got = cell(frame, i, 0);
        CHECK(got.glyph.count == marks[i].count && got.owner == 1);
        CHECK(got.style.foreground.red > 180 && got.style.foreground.red < 192 && got.style.foreground.blue > 180 && got.style.foreground.blue < 192);
        CHECK(got.style.background.red == 0 && got.style.background.blue == got.style.foreground.blue);
    }
    /* Ink that is seen through itself stays so, and a wide character is covered once, where all of it is. */
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("t"), 1, (ArgandCellStyle){.foreground = {255, 0, 0, 100}, .background = black}, 1) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, POINT(2, 0), BYTES("\xe4\xb8\x96"), 2, text, 1) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 3, 1), veil, 2) == ARGAND_RESULT_OK);
    CHECK(cell(frame, 0, 0).style.foreground.alpha == 100 && cell(frame, 0, 0).style.foreground.blue > 180);
    CHECK(cell(frame, 2, 0).style.foreground.blue == 0);
    CHECK(argand_surface_fill(&root, RECT(2, 0, 2, 1), veil, 2) == ARGAND_RESULT_OK);
    CHECK(cell(frame, 2, 0).style.foreground.blue > 180 && cell(frame, 2, 0).style.foreground.blue < 192);
    /* An opaque color hides what is beneath; whoever fills after its own text gives that text a ground. */
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("t"), 1, text, 1) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 1, 1), white, 1) == ARGAND_RESULT_OK);
    CHECK(cell(frame, 0, 0).glyph.count == 1 && cell(frame, 0, 0).style.foreground.red == 255 && cell(frame, 0, 0).style.foreground.blue == 0);
    CHECK(argand_surface_fill(&root, RECT(0, 0, 1, 1), white, 2) == ARGAND_RESULT_OK);
    CHECK(!cell(frame, 0, 0).glyph.count && background(frame, 0, 0).color.green == 255);
    /* A letter takes the place of a shape, and stands on the color the two of that cell made; a letter leaves none. */
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("\xe2\x96\x80"), 1, text, 1) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&root, POINT(0, 0), BYTES("a"), 1, ink, 2) == ARGAND_RESULT_OK);
    CHECK(background(frame, 0, 0).color.red > 180 && background(frame, 0, 0).color.red < 192 && background(frame, 0, 0).color.alpha == 255);
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("t"), 1, text, 1) == ARGAND_RESULT_OK);
    CHECK(argand_surface_glyph(&root, POINT(0, 0), BYTES("a"), 1, ink, 2) == ARGAND_RESULT_OK);
    CHECK(background(frame, 0, 0).color.red == 0);
    /* A layer does the same to what is beneath it. */
    ArgandFrame *source = make_frame(NULL, 1, 1);
    ArgandSurfaceView own;
    CHECK(argand_surface_root(source, &own) == ARGAND_RESULT_OK && argand_surface_fill(&own, RECT(0, 0, 1, 1), veil, 7) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, POINT(0, 0), BYTES("t"), 1, text, 1) == ARGAND_RESULT_OK);
    const ArgandSurfaceLayer over = layer(source, RECT(0, 0, 1, 1), POINT(0, 0));
    CHECK(argand_surface_compose(&root, &over, 1) == ARGAND_RESULT_OK);
    CHECK(cell(frame, 0, 0).glyph.count == 1 && cell(frame, 0, 0).style.foreground.blue > 180);
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
}

int main(void)
{
    seen_through();
    divided_cells();
    letter_over_dots();
    nested_clip_preserves_cluster_footprint();
    shape_masks_and_resize();
    ordered_layers_and_alias();
    rollback_and_zero_alpha();
    glyphs_held_in_their_cells();
    exact_alpha_boundaries();
    positive_mask_underflow();
    linear_color_boundaries();
    puts("Nested clips, masks, layers, wide glyph footprints, physical backgrounds and rollback passed.");
    return EXIT_SUCCESS;
}
