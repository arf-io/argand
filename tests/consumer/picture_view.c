/* A picture on the screen: the characters it becomes, what stays where it is clear, how a moving one plays, and the size
 * it asks for. */
#include <argand/canvas.h>
#include <argand/color_map.h>
#include <argand/color_reduction.h>
#include <argand/layout.h>
#include <argand/panel_transform.h>
#include <argand/picture_view.h>
#include <argand/shade.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "picture view line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

#include "picture_files.inc"

static const ArgandMountOptions shown = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandRgba red = {255, 0, 0, 255}, blue = {0, 0, 255, 255}, green = {0, 255, 0, 255}, white = {255, 255, 255, 255}, clear = {0};

static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }
static ArgandCellView cell(const ArgandFrame *frame, int x, int y)
{
    ArgandCellView view;
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view));
    return view;
}
static bool glyph(const ArgandFrame *frame, int x, int y, const char *want)
{
    const ArgandByteView is = cell(frame, x, y).glyph;
    return is.count == strlen(want) && !memcmp(is.data, want, is.count);
}
static bool same_cell(const ArgandFrame *a, int ax, int ay, const ArgandFrame *b, int bx, int by)
{
    const ArgandCellView p = cell(a, ax, ay), q = cell(b, bx, by);
    return p.glyph.count == q.glyph.count && (!p.glyph.count || !memcmp(p.glyph.data, q.glyph.data, p.glyph.count)) &&
           same(p.style.foreground, q.style.foreground) && same(p.style.background, q.style.background);
}

static const File *named(const char *name)
{
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) if (!strcmp(files[i].name, name)) return &files[i];
    abort();
}

static ArgandPicture *of_file(const char *name)
{
    const File *file = named(name);
    ArgandPicture *picture;
    OK(argand_picture_decode((ArgandByteView){(const char *)file->bytes, file->count}, NULL, NULL, &picture, NULL));
    return picture;
}

static ArgandPicture *of_pixels(uint32_t columns, uint32_t rows, const ArgandRgba *pixels)
{
    ArgandPicture *picture;
    OK(argand_picture_from_pixels(&(ArgandImageView){pixels, {columns, rows}, columns, (size_t)columns * rows}, NULL, &picture));
    return picture;
}

static ArgandFrame *screen(uint32_t columns, uint32_t rows, ArgandRgba ground, ArgandSurfaceView *root)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){columns, rows}, &frame));
    OK(argand_surface_root(frame, root));
    if (ground.alpha) OK(argand_surface_fill(root, (ArgandCellRect){{0, 0}, {columns, rows}}, ground, 0));
    return frame;
}

/* Characters and colors. */
static void check_cells(void)
{
    /* Two cells wide: the left one red over blue, the right one red and blue with a white corner. */
    const ArgandRgba pixels[8] = {red, red, red, white, blue, blue, red, blue};
    ArgandPicture *picture = of_pixels(4, 2, pixels);
    ArgandSurfaceView root;
    ArgandFrame *frame = screen(4, 3, green, &root);
    ArgandPicturePaint paint = {.look.fit = ARGAND_PICTURE_STRETCH};
    const ArgandCellRect box = {{1, 1}, {2, 1}};
    OK(argand_surface_picture(&root, box, picture, &paint, 9));
    CHECK(glyph(frame, 1, 1, "\xe2\x96\x80") && same(cell(frame, 1, 1).style.foreground, red) && same(cell(frame, 1, 1).style.background, blue));
    CHECK(cell(frame, 2, 1).glyph.count == 3 && cell(frame, 1, 1).owner == 9 && same(cell(frame, 0, 1).style.background, green));
    CHECK(!cell(frame, 3, 1).glyph.count && !cell(frame, 1, 0).glyph.count);

    /* One color to a cell is the mean of its light; half blocks know no corners. */
    paint.sampling = ARGAND_GLYPHS_CELL;
    OK(argand_surface_picture(&root, box, picture, &paint, 9));
    CHECK(glyph(frame, 1, 1, " ") && same(cell(frame, 1, 1).style.background, ((ArgandRgba){188, 0, 188, 255})));
    paint.sampling = ARGAND_GLYPHS_HALF_BLOCK;
    OK(argand_surface_picture(&root, box, picture, &paint, 9));
    CHECK(glyph(frame, 2, 1, "\xe2\x96\x80") && same(cell(frame, 2, 1).style.background, ((ArgandRgba){188, 0, 188, 255})));

    /* What is refused, and that nothing is drawn then. */
    paint.sampling = ARGAND_GLYPHS_SAMPLES;
    OK(argand_surface_fill(&root, (ArgandCellRect){{0, 0}, {4, 3}}, green, 0));
    CHECK(argand_surface_picture(&root, box, picture, &paint, 9) == ARGAND_RESULT_INVALID_ARGUMENT);
    paint = (ArgandPicturePaint){.frame = 1};
    CHECK(argand_surface_picture(&root, box, picture, &paint, 9) == ARGAND_RESULT_OUT_OF_RANGE);
    paint = (ArgandPicturePaint){.look.transparency = 1.5};
    CHECK(argand_surface_picture(&root, box, picture, &paint, 9) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_surface_picture(&root, box, NULL, NULL, 9) == ARGAND_RESULT_INVALID_ARGUMENT && argand_surface_picture(NULL, box, picture, NULL, 9) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_paint_picture(NULL, box, picture, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_surface_picture(&root, (ArgandCellRect){{1, 1}, {0, 5}}, picture, NULL, 9));
    OK(argand_surface_picture(&root, (ArgandCellRect){{-9, 1}, {5, 5}}, picture, NULL, 9));
    OK(argand_surface_picture(&root, (ArgandCellRect){{INT32_MAX, INT32_MAX}, {9, 9}}, picture, NULL, 9));
    for (int i = 0; i < 12; ++i) CHECK(same(cell(frame, i % 4, i / 4).style.background, green));
    argand_frame_destroy(frame);
    argand_picture_release(picture);

    /* Six parts: the middle row of a cell can stand alone. */
    const ArgandRgba bars[6] = {red, red, blue, blue, red, red};
    picture = of_pixels(2, 3, bars);
    frame = screen(1, 1, clear, &root);
    paint = (ArgandPicturePaint){.look.fit = ARGAND_PICTURE_STRETCH, .sampling = ARGAND_GLYPHS_SEXTANT};
    OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, {1, 1}}, picture, &paint, 1));
    const ArgandCellStyle bar = cell(frame, 0, 0).style;
    CHECK(cell(frame, 0, 0).glyph.count == 4 && (same(bar.foreground, red) ? same(bar.background, blue) : same(bar.foreground, blue) && same(bar.background, red)));
    argand_frame_destroy(frame);
    argand_picture_release(picture);
}

/* Every style draws every cell that the picture reaches, and none beyond it. */
static void check_styles(void)
{
    ArgandPicture *picture = of_file("jpeg_420");
    for (int style = ARGAND_GLYPHS_AS_DRAWN; style <= ARGAND_GLYPHS_DITHER; ++style) {
        ArgandSurfaceView root;
        ArgandFrame *frame = screen(12, 6, clear, &root);
        const ArgandPicturePaint paint = {.look.fit = ARGAND_PICTURE_STRETCH, .sampling = (ArgandGlyphStyle)style};
        const ArgandResult result = argand_surface_picture(&root, (ArgandCellRect){{1, 1}, {10, 4}}, picture, &paint, 1);
        if (result != (style <= ARGAND_GLYPHS_HYBRID ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT)) {
            fprintf(stderr, "style %s: result %d\n", argand_glyph_style_name((ArgandGlyphStyle)style), (int)result);
            exit(EXIT_FAILURE);
        }
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 12; ++x) {
                const ArgandCellView view = cell(frame, x, y);
                const bool inside = result == ARGAND_RESULT_OK && x >= 1 && x < 11 && y >= 1 && y < 5;
                if ((view.glyph.count != 0) == inside && (!inside || (view.style.background.alpha == 255 && view.style.foreground.alpha == 255))) continue;
                fprintf(stderr, "style %s: cell %d, %d\n", argand_glyph_style_name((ArgandGlyphStyle)style), x, y);
                exit(EXIT_FAILURE);
            }
        argand_frame_destroy(frame);
    }
    argand_picture_release(picture);
}

/* Clear and translucent parts. */
static void check_ground(void)
{
    const ArgandRgba half[2] = {red, clear};
    ArgandPicture *picture = of_pixels(2, 1, half);
    ArgandSurfaceView root;
    ArgandFrame *frame = screen(8, 1, blue, &root);
    const ArgandCellRect all = {{0, 0}, {8, 1}};
    OK(argand_surface_glyph(&root, (ArgandCellPoint){1, 0}, TEXT("o"), 1, (ArgandCellStyle){.foreground = white}, 0));
    OK(argand_surface_glyph(&root, (ArgandCellPoint){6, 0}, TEXT("x"), 1, (ArgandCellStyle){.foreground = white}, 0));
    ArgandPicturePaint paint = {.look = {.fit = ARGAND_PICTURE_STRETCH, .nearest = true}};
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    CHECK(glyph(frame, 1, 0, " ") && same(cell(frame, 1, 0).style.background, red));
    CHECK(glyph(frame, 6, 0, "x") && same(cell(frame, 6, 0).style.foreground, white) && same(cell(frame, 6, 0).style.background, blue));
    CHECK(!cell(frame, 7, 0).glyph.count && same(cell(frame, 7, 0).style.background, blue));
    argand_frame_destroy(frame);

    /* Half see-through, it mixes with the color beneath, not with the letter. */
    frame = screen(8, 1, blue, &root);
    OK(argand_surface_glyph(&root, (ArgandCellPoint){1, 0}, TEXT("o"), 1, (ArgandCellStyle){.foreground = white}, 0));
    paint.look.transparency = .5;
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    const ArgandRgba mixed = cell(frame, 0, 0).style.background;
    CHECK(mixed.red > 100 && mixed.red < 200 && mixed.blue > 100 && mixed.blue < 200 && mixed.alpha == 255 && glyph(frame, 1, 0, " "));
    argand_frame_destroy(frame);
    argand_picture_release(picture);

    /* What is seen through a cell is known by all its pixels, not by the few points the characters look at: a clear one
     * between them, or a picture that ends a pixel inside the cell. */
    const ArgandRgba stripes[5] = {red, clear, red, red, red};
    ArgandPicturePlace place;
    picture = of_pixels(5, 1, stripes);
    frame = screen(3, 1, blue, &root);
    paint.look.transparency = 0;
    OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, {3, 1}}, picture, &paint, 1));
    CHECK(same(cell(frame, 1, 0).style.background, red) && argand_frame_picture(frame, (ArgandCellPoint){1, 0}, &place) && same(place.ground, blue));
    CHECK(argand_frame_picture(frame, (ArgandCellPoint){2, 0}, &place) && !place.ground.alpha);
    argand_frame_destroy(frame);
    argand_picture_release(picture);
    picture = of_pixels(1, 1, &red);
    frame = screen(3, 1, blue, &root);
    paint.look = (ArgandPictureLook){.nearest = true, .align_x = -.75};
    OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, {3, 1}}, picture, &paint, 1));
    CHECK(same(cell(frame, 0, 0).style.background, red) && argand_frame_picture(frame, (ArgandCellPoint){0, 0}, &place) && same(place.ground, blue));
    CHECK(argand_frame_picture(frame, (ArgandCellPoint){1, 0}, &place) && !place.ground.alpha);
    argand_frame_destroy(frame);
    argand_picture_release(picture);

    /* A cell that is half clear: the picture is the ink, whichever half it is, and what is beneath is the paper. */
    for (int down = 0; down < 2; ++down) {
        const ArgandRgba edge[2] = {down ? clear : red, down ? red : clear};
        picture = of_pixels(1, 2, edge);
        for (int style = ARGAND_GLYPHS_HALF_BLOCK; style <= ARGAND_GLYPHS_SHAPES; ++style) {
            if (style == ARGAND_GLYPHS_BRAILLE) continue;
            frame = screen(1, 1, blue, &root);
            paint = (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .nearest = true}, .sampling = (ArgandGlyphStyle)style};
            OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, {1, 1}}, picture, &paint, 1));
            /* A third of a cell is no half: there only the colors are sure. */
            const bool halves = style != ARGAND_GLYPHS_SEXTANT;
            if ((halves && !glyph(frame, 0, 0, down ? "\xe2\x96\x84" : "\xe2\x96\x80")) || !same(cell(frame, 0, 0).style.foreground, red) || !same(cell(frame, 0, 0).style.background, blue)) {
                fprintf(stderr, "half clear, %s, %s\n", down ? "below" : "above", argand_glyph_style_name((ArgandGlyphStyle)style));
                exit(EXIT_FAILURE);
            }
            argand_frame_destroy(frame);
        }
        argand_picture_release(picture);
    }
}

/* What is seen of a box does not depend on how much of it is, also of a box far larger than any screen. */
static void check_window(void)
{
    ArgandPicture *picture = of_file("jpeg_420");
    const ArgandCellSize boxes[] = {{60, 30}, {700, 500}};
    for (int i = 0; i < 2; ++i)
        for (int style = 0; style < 2; ++style) {
            const ArgandPicturePaint paint = {.look.fit = ARGAND_PICTURE_COVER, .sampling = style ? ARGAND_GLYPHS_FINEST : ARGAND_GLYPHS_AS_DRAWN};
            ArgandSurfaceView root, part;
            ArgandFrame *whole = screen(boxes[i].columns, boxes[i].rows, clear, &root), *small;
            OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, boxes[i]}, picture, &paint, 1));
            small = screen(20, 10, clear, &part);
            OK(argand_surface_picture(&part, (ArgandCellRect){{-31, -12}, boxes[i]}, picture, &paint, 1));
            for (int y = 0; y < 10; ++y) for (int x = 0; x < 20; ++x) CHECK(same_cell(small, x, y, whole, x + 31, y + 12));
            argand_frame_destroy(small);
            argand_frame_destroy(whole);
        }
    ArgandSurfaceView root;
    ArgandFrame *frame = screen(3, 3, clear, &root);
    OK(argand_surface_picture(&root, (ArgandCellRect){{-100000, -50000}, {200000, 100000}}, picture, NULL, 1));
    CHECK(cell(frame, 0, 0).glyph.count);
    argand_frame_destroy(frame);
    argand_picture_release(picture);
}

/* A heap that fails once, at a call of one's choice. */
typedef struct Heap { size_t calls, fail_at; long live; } Heap;
static void *take(void *context, size_t size, size_t alignment)
{
    Heap *heap = context;
    (void)alignment;
    if (++heap->calls == heap->fail_at) return NULL;
    ++heap->live;
    return malloc(size);
}
static void give(void *context, void *memory, size_t size, size_t alignment)
{
    Heap *heap = context;
    (void)size;
    (void)alignment;
    if (memory) --heap->live;
    free(memory);
}

static void check_memory(void)
{
    const File *file = named("png_rgba");
    for (int style = 0; style < 2; ++style) {
        size_t failures = 0;
        for (size_t n = 1;; ++n) {
            Heap heap = {0};
            const ArgandAllocator allocator = {.context = &heap, .allocate = take, .release = give};
            ArgandPicture *picture;
            OK(argand_picture_decode((ArgandByteView){(const char *)file->bytes, file->count}, NULL, &allocator, &picture, NULL));
            ArgandSurfaceView root;
            ArgandFrame *frame = screen(9, 4, clear, &root);
            const ArgandPicturePaint paint = {.sampling = style ? ARGAND_GLYPHS_GLOW : ARGAND_GLYPHS_AS_DRAWN};
            const ArgandCellRect box = {{0, 0}, {9, 4}};
            heap.fail_at = heap.calls + n;
            const ArgandResult result = argand_surface_picture(&root, box, picture, &paint, 1);
            if (result != ARGAND_RESULT_OK) {
                CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED);
                ++failures;
                OK(argand_surface_picture(&root, box, picture, &paint, 1));
            }
            /* Drawn again it takes no memory. */
            const size_t calls = heap.calls;
            OK(argand_surface_picture(&root, box, picture, &paint, 1));
            CHECK(heap.calls == calls);
            argand_frame_destroy(frame);
            argand_picture_release(picture);
            CHECK(!heap.live);
            if (result == ARGAND_RESULT_OK) break;
        }
        CHECK(failures >= 2);
    }
}

/* Whether the tree shows this frame of the picture, over all of it. */
static bool shows(const ArgandTree *tree, ArgandPicture *picture, uint32_t frame)
{
    const ArgandFrame *is = argand_tree_frame(tree);
    const ArgandCellSize size = argand_frame_size(is);
    ArgandSurfaceView root;
    ArgandFrame *want = screen(size.columns, size.rows, clear, &root);
    OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, size}, picture, &(ArgandPicturePaint){.frame = frame}, 1));
    bool equal = true;
    for (int y = 0; y < (int)size.rows; ++y) for (int x = 0; x < (int)size.columns; ++x) equal = equal && same_cell(is, x, y, want, x, y);
    argand_frame_destroy(want);
    return equal;
}

static bool part(const ArgandFrame *frame, int x, int y, ArgandPicturePlace *out)
{
    ArgandPicturePlace unused;
    return argand_frame_picture(frame, (ArgandCellPoint){x, y}, out ? out : &unused);
}

static ArgandResult nothing(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context;
    (void)sample;
    (void)out;
    *keep = true;
    return ARGAND_RESULT_OK;
}
static ArgandResult darker(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context;
    (void)keep;
    out->style.background.red = (uint8_t)(sample->below.style.background.red / 2);
    return ARGAND_RESULT_OK;
}
static ArgandResult no_blue(void *user, const ArgandFrameColor *is, ArgandRgba *out)
{
    (void)user;
    *out = is->color;
    out->blue = 0;
    return ARGAND_RESULT_OK;
}

static ArgandResult same_color(void *user, const ArgandFrameColor *is, ArgandRgba *out)
{
    (void)user;
    *out = is->color;
    return ARGAND_RESULT_OK;
}

/* What the cells say about the picture, and everything that ends it. */
static void check_parts(void)
{
    const ArgandRgba half[2] = {red, clear};
    ArgandPicture *picture = of_pixels(2, 1, half), *photo = of_file("jpeg_420");
    const ArgandCellRect all = {{0, 0}, {8, 2}};
    ArgandSurfaceView root;
    ArgandFrame *frame = screen(8, 2, blue, &root);
    const ArgandPicturePaint paint = {.look = {.fit = ARGAND_PICTURE_STRETCH, .align_x = .5}};
    OK(argand_surface_picture(&root, (ArgandCellRect){{1, 0}, {6, 1}}, photo, &paint, 1));
    ArgandPicturePlace place;
    CHECK(part(frame, 3, 0, &place) && place.picture == photo && !place.frame && place.box.columns == 6 && place.box.rows == 1 && place.cell.columns == 8 &&
          place.cell.rows == 16 && place.tile.x == 2 && place.tile.y == 0 && place.look.align_x == .5 && !place.ground.alpha);
    CHECK(!part(frame, 0, 0, NULL) && !part(frame, 7, 0, NULL) && !part(frame, 3, 1, NULL) && !part(frame, -1, 0, NULL) && !part(frame, 8, 0, NULL) && !part(frame, 0, 2, NULL));
    CHECK(!argand_frame_picture(NULL, (ArgandCellPoint){0, 0}, &place) && !argand_frame_picture(frame, (ArgandCellPoint){3, 0}, NULL));
    CHECK(argand_picture_info(photo).holders == 2);

    /* Writing to a cell ends it there and nowhere else, whatever is written. */
    OK(argand_surface_fill(&root, (ArgandCellRect){{1, 0}, {1, 1}}, red, 0));
    OK(argand_surface_glyph(&root, (ArgandCellPoint){2, 0}, TEXT("y"), 1, (ArgandCellStyle){.foreground = white}, 1));
    ArgandCellView is = cell(frame, 3, 0);
    char copy[8];
    memcpy(copy, is.glyph.data, is.glyph.count);
    OK(argand_surface_glyph(&root, (ArgandCellPoint){3, 0}, (ArgandByteView){copy, is.glyph.count}, 1, (ArgandCellStyle){.foreground = green}, 1));
    OK(argand_surface_erase_glyph(&root, (ArgandCellPoint){4, 0}));
    OK(argand_surface_fill(&root, (ArgandCellRect){{5, 0}, {1, 1}}, (ArgandRgba){0, 255, 0, 90}, 1));
    for (int x = 1; x <= 5; ++x) CHECK(!part(frame, x, 0, NULL));
    CHECK(part(frame, 6, 0, NULL));
    OK(argand_frame_clear_glyph(frame, (ArgandCellPoint){6, 0}));
    CHECK(!part(frame, 6, 0, NULL));

    /* A shade that leaves a cell as it is leaves the picture; one that changes it does not. */
    OK(argand_surface_picture(&root, all, photo, &paint, 1));
    OK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {8, 1}}, 0, ARGAND_MOTION_FULL, nothing, NULL, 1));
    CHECK(part(frame, 2, 0, &place) && place.tile.x == 2 && place.box.rows == 2);
    OK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {8, 1}}, 0, ARGAND_MOTION_FULL, darker, NULL, 1));
    CHECK(!part(frame, 2, 0, NULL) && part(frame, 2, 1, NULL));
    /* Colors taken away from the screen are taken away from the picture. */
    OK(argand_frame_map_colors(frame, no_blue, NULL));
    CHECK(!part(frame, 2, 1, NULL));
    OK(argand_surface_picture(&root, all, photo, &paint, 1));
    OK(argand_frame_map_colors(frame, same_color, NULL));
    CHECK(!part(frame, 2, 1, NULL));

    /* Clear parts are nobody's, translucent ones know what is beneath. */
    OK(argand_surface_fill(&root, all, blue, 9));
    ArgandPicturePaint veil = {.look = {.fit = ARGAND_PICTURE_STRETCH, .nearest = true, .transparency = .5}};
    OK(argand_surface_picture(&root, all, picture, &veil, 1));
    CHECK(part(frame, 0, 0, &place) && same(place.ground, blue) && !part(frame, 7, 0, NULL));
    /* Characters alone are asked for. */
    OK(argand_surface_fill(&root, all, blue, 9));
    veil = (ArgandPicturePaint){.characters = true};
    OK(argand_surface_picture(&root, all, photo, &veil, 1));
    CHECK(cell(frame, 4, 0).glyph.count && !part(frame, 4, 0, NULL));

    /* A layer laid down whole keeps it, by a table of its own; a translucent one, or one that is moved, is characters. */
    ArgandSurfaceView sheet;
    ArgandFrame *layer = screen(8, 2, clear, &sheet);
    OK(argand_surface_picture(&sheet, all, photo, &paint, 1));
    ArgandSurfaceLayer laid = {.source = layer, .region = {{3, 0}, {2, 1}}, .position = {5, 1}, .opacity = 1};
    OK(argand_surface_compose(&root, &laid, 1));
    CHECK(part(frame, 5, 1, &place) && place.tile.x == 3 && place.tile.y == 0 && place.picture == photo && !part(frame, 7, 1, NULL));
    laid = (ArgandSurfaceLayer){.source = layer, .region = all, .opacity = .5};
    OK(argand_surface_fill(&root, all, green, 9));
    OK(argand_surface_compose(&root, &laid, 1));
    CHECK(cell(frame, 0, 0).glyph.count && !part(frame, 0, 0, NULL));
    for (int turned = 0; turned < 2; ++turned) {
        const ArgandPanelLayer panel = {.source = layer, .region = all, .viewport = all, .pose = {.scale = {1, 1}, .opacity = 1, .offset = {turned, 0}}};
        OK(argand_surface_fill(&root, all, green, 9));
        OK(argand_surface_project_panels(&root, &panel, 1));
        CHECK(cell(frame, 4, 0).glyph.count && part(frame, 4, 0, NULL) == !turned);
    }
    argand_frame_destroy(layer);

    /* So does one with clear parts, at their edge as well. What is seen through it is the layer's own color there, or what
     * the layer lies on; where nothing can be seen through, it says nothing of it. */
    for (int way = 0; way < 6; ++way) {
        const bool filled = way % 3 == 0, tinted = way % 3 == 1;
        const ArgandRgba stripe[4] = {red, red, red, clear}, tint = {255, 0, 0, 128};
        ArgandPicture *cut = of_pixels(4, 1, stripe);
        layer = screen(2, 1, filled ? blue : tinted ? tint : clear, &sheet);
        const ArgandCellRect two = {{0, 0}, {2, 1}};
        const ArgandPicturePaint sharp = {.look = {.fit = ARGAND_PICTURE_STRETCH, .nearest = true}};
        OK(argand_surface_picture(&sheet, two, cut, &sharp, 1));
        CHECK(part(layer, 1, 0, &place) && place.ground.alpha == (filled ? 255 : tinted ? 128 : 0));
        OK(argand_surface_fill(&root, all, green, 9));
        if (way < 3) OK(argand_surface_compose(&root, &(ArgandSurfaceLayer){.source = layer, .region = two, .opacity = 1}, 1));
        else OK(argand_surface_project_panels(&root, &(ArgandPanelLayer){.source = layer, .region = two, .viewport = two, .pose = {.scale = {1, 1}, .opacity = 1}}, 1));
        CHECK(part(frame, 0, 0, &place) && !place.ground.alpha);
        CHECK(part(frame, 1, 0, &place) && place.tile.x == 1 && place.ground.alpha == 255);
        CHECK(filled ? same(place.ground, blue) : tinted ? place.ground.red > 100 && place.ground.green > 100 : same(place.ground, green));
        argand_frame_destroy(layer);
        argand_picture_release(cut);
    }

    /* A mask that hides a part of a cell mixes it. */
    ArgandSurfaceView masked;
    uint8_t alpha[16];
    memset(alpha, 255, sizeof alpha);
    alpha[1] = 128;
    const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = all, .alpha = alpha, .count = sizeof alpha, .stride = 8};
    OK(argand_surface_child(&root, all, &mask, &masked));
    OK(argand_surface_picture(&masked, all, photo, &paint, 1));
    CHECK(part(frame, 0, 0, NULL) && !part(frame, 1, 0, NULL) && part(frame, 2, 0, NULL));

    /* What the frame no longer shows it lets go of, a while later. */
    OK(argand_frame_resize(frame, (ArgandCellSize){4, 1}));
    CHECK(part(frame, 3, 0, &place) && place.tile.x == 3);
    OK(argand_surface_root(frame, &root));
    OK(argand_surface_fill(&root, (ArgandCellRect){{0, 0}, {4, 1}}, blue, 9));
    for (uint32_t i = 0; i < 300; ++i) {
        const ArgandPicturePaint one = {.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = i / 1000.0}};
        OK(argand_surface_picture(&root, (ArgandCellRect){{0, 0}, {4, 1}}, picture, &one, 1));
    }
    CHECK(argand_picture_info(photo).holders == 1 && argand_picture_info(picture).holders < 20);
    argand_frame_destroy(frame);
    CHECK(argand_picture_info(picture).holders == 1);
    argand_picture_release(picture);
    argand_picture_release(photo);
}

/* A cell with too little of a picture for a character is a part of it all the same, for a terminal with pixels, and gives
 * way to whatever is written there. */
static void check_faint_parts(void)
{
    /* Eight pixels in nine cells: the first is red and ends an eighth into the second cell, the others are clear. */
    ArgandRgba edge[9] = {red}, other[8];
    for (int i = 0; i < 8; ++i) other[i] = white;
    ArgandPicture *picture = of_pixels(8, 1, edge), *under = of_pixels(8, 1, other);
    const ArgandCellRect all = {{0, 0}, {9, 1}};
    ArgandPicturePlace place;
    ArgandSurfaceView root, sheet;
    ArgandFrame *frame = screen(9, 1, blue, &root), *layer;
    /* A picture that is smoothed is there with a pale character. */
    ArgandPicturePaint paint = {.look.fit = ARGAND_PICTURE_STRETCH};
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    CHECK(part(frame, 1, 0, &place) && place.tile.x == 1 && same(place.ground, blue) && !glyph(frame, 1, 0, " "));
    paint.look.nearest = true;
    OK(argand_surface_fill(&root, all, blue, 9));
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    CHECK(part(frame, 1, 0, &place) && place.picture == picture && place.tile.x == 1 && same(place.ground, blue));
    CHECK(same(cell(frame, 1, 0).style.background, blue) && glyph(frame, 1, 0, " "));

    /* A letter stays, and so does another picture; the same place in a later look of this one does not. */
    OK(argand_surface_fill(&root, all, blue, 9));
    OK(argand_surface_glyph(&root, (ArgandCellPoint){1, 0}, TEXT("x"), 1, (ArgandCellStyle){.foreground = white}, 9));
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    CHECK(part(frame, 0, 0, NULL) && !part(frame, 1, 0, NULL) && glyph(frame, 1, 0, "x") && same(cell(frame, 1, 0).style.foreground, white));
    OK(argand_surface_picture(&root, all, under, &paint, 1));
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    CHECK(part(frame, 0, 0, &place) && place.picture == picture && part(frame, 1, 0, &place) && place.picture == under);
    OK(argand_surface_fill(&root, all, blue, 9));
    OK(argand_surface_picture(&root, all, picture, &paint, 1));
    ArgandPicturePaint later = paint;
    later.look.align_y = .5;
    OK(argand_surface_picture(&root, all, picture, &later, 1));
    CHECK(part(frame, 1, 0, &place) && place.look.align_y == .5);
    /* Characters alone: nothing of it is there. */
    later.characters = true;
    OK(argand_surface_fill(&root, all, blue, 9));
    OK(argand_surface_picture(&root, all, picture, &later, 1));
    CHECK(glyph(frame, 0, 0, " ") && !cell(frame, 1, 0).glyph.count);

    /* So it is with a layer: over nothing, over a letter, over another picture, and with one that is not whole. */
    layer = screen(9, 1, clear, &sheet);
    OK(argand_surface_picture(&sheet, all, picture, &paint, 1));
    for (int way = 0; way < 8; ++way) {
        const int beneath = way / 2;
        OK(argand_surface_fill(&root, all, green, 9));
        if (beneath == 1) OK(argand_surface_glyph(&root, (ArgandCellPoint){1, 0}, TEXT("x"), 1, (ArgandCellStyle){.foreground = white}, 9));
        if (beneath == 2) OK(argand_surface_picture(&root, all, under, &paint, 1));
        const double opacity = beneath == 3 ? .5 : 1;
        if (way % 2) OK(argand_surface_compose(&root, &(ArgandSurfaceLayer){.source = layer, .region = all, .opacity = opacity}, 1));
        else OK(argand_surface_project_panels(&root, &(ArgandPanelLayer){.source = layer, .region = all, .viewport = all, .pose = {.scale = {1, 1}, .opacity = opacity}}, 1));
        const bool is = part(frame, 1, 0, &place);
        CHECK(part(frame, 0, 0, NULL) == (beneath < 3));
        if (beneath == 0) CHECK(is && place.picture == picture && place.tile.x == 1 && same(place.ground, green));
        else if (beneath == 1) CHECK(!is && glyph(frame, 1, 0, "x"));
        else if (beneath == 2) CHECK(is && place.picture == under);
        else CHECK(!is && !cell(frame, 1, 0).glyph.count);
    }
    argand_frame_destroy(layer);

    /* Clear all over, there is nothing of it anywhere; nor where it ends right at the cell's edge. */
    ArgandPicturePaint none = {.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = 1}};
    OK(argand_surface_fill(&root, all, blue, 9));
    OK(argand_surface_picture(&root, all, picture, &none, 1));
    CHECK(!part(frame, 0, 0, NULL) && !part(frame, 1, 0, NULL));
    argand_picture_release(picture);
    picture = of_pixels(9, 1, edge);
    none.look = (ArgandPictureLook){.fit = ARGAND_PICTURE_STRETCH, .nearest = true};
    OK(argand_surface_picture(&root, all, picture, &none, 1));
    CHECK(part(frame, 0, 0, NULL) && !part(frame, 1, 0, NULL) && !cell(frame, 1, 0).glyph.count);
    argand_frame_destroy(frame);
    argand_picture_release(picture);
    argand_picture_release(under);
}

static ArgandResult seen_glyph(void *user, ArgandPaintCell *cell_, bool *keep)
{
    (void)cell_;
    *keep = true;
    ++*(unsigned *)user;
    return ARGAND_RESULT_OK;
}

/* In a tree: it lets go of a picture with the publish that no longer shows it, and a color map or a hook that has a say
 * in the cells makes it characters. */
static void check_tree_parts(void)
{
    ArgandPicture *photo = of_file("jpeg_420");
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_picture_view_mount(tree, (ArgandNodeId){0}, shown, &(ArgandPictureViewOptions){.picture = photo, .paint.look.fit = ARGAND_PICTURE_STRETCH}, &node));
    const ArgandCellSize size = {6, 3};
    OK(argand_tree_publish(tree, size));
    CHECK(part(argand_tree_frame(tree), 2, 1, NULL) && argand_picture_info(photo).holders == 3);
    for (int i = 0; i < 5; ++i) {
        OK(argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT));
        OK(argand_tree_publish(tree, size));
        CHECK(part(argand_tree_frame(tree), 2, 1, NULL) && argand_picture_info(photo).holders == 3);
    }
    ArgandColorMap *map;
    const ArgandColorPair pair = {white, red};
    OK(argand_color_map_create(NULL, &pair, 1, &map));
    OK(argand_tree_set_color_map(tree, map));
    OK(argand_tree_publish(tree, size));
    CHECK(cell(argand_tree_frame(tree), 2, 1).glyph.count && !part(argand_tree_frame(tree), 2, 1, NULL));
    OK(argand_tree_set_own_colors(tree, node, true));
    OK(argand_tree_publish(tree, size));
    CHECK(part(argand_tree_frame(tree), 2, 1, NULL));
    OK(argand_tree_set_color_map(tree, NULL));
    argand_color_map_destroy(map);

    unsigned glyphs = 0;
    OK(argand_tree_set_paint_hook(tree, node, &(ArgandPaintHook){.user = &glyphs, .glyph = seen_glyph}));
    OK(argand_tree_publish(tree, size));
    CHECK(glyphs == 18 && !part(argand_tree_frame(tree), 2, 1, NULL));
    OK(argand_tree_set_paint_hook(tree, node, NULL));
    OK(argand_tree_publish(tree, size));
    CHECK(part(argand_tree_frame(tree), 2, 1, NULL));
    OK(argand_tree_remove(tree, node));
    CHECK(argand_picture_info(photo).holders == 2);
    OK(argand_tree_publish(tree, size));
    CHECK(argand_picture_info(photo).holders == 1);
    argand_tree_destroy(tree);
    argand_picture_release(photo);
}

typedef struct Case { ArgandPicturePlay play; double speed; ArgandTimeUs at; uint32_t frame; ArgandTimeUs left; } Case;

/* The GIF shows its frames for 100, 20, 40 and 250 ms, three times over. */
static void check_play(void)
{
    ArgandPicture *picture = of_file("gif_kept");
    const Case cases[] = {
        {ARGAND_PICTURE_PLAY_AS_FILE, 0, 0, 0, 100000}, {ARGAND_PICTURE_PLAY_AS_FILE, 0, 1230000, 3, 0}, {ARGAND_PICTURE_PLAY_AS_FILE, 2, 50000, 1, 10000},
        {ARGAND_PICTURE_PLAY_AS_FILE, 0.5, 0, 0, 200000}, {ARGAND_PICTURE_PLAY_ONCE, 0, 170000, 3, 0}, {ARGAND_PICTURE_PLAY_ONCE, 0, 500000, 3, 0},
        {ARGAND_PICTURE_PLAY_FOREVER, 0, 410000 * 50 + 10000, 0, 90000}, {ARGAND_PICTURE_PLAY_FOREVER, 0, 400000, 3, 10000}, {ARGAND_PICTURE_PLAY_STILL, 0, 400000, 0, 0},
        {ARGAND_PICTURE_PLAY_ONCE, 1e6, UINT64_MAX, 3, 0},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        uint32_t frame = 99;
        ArgandTimeUs left = 99;
        OK(argand_picture_play(picture, cases[i].play, cases[i].speed, cases[i].at, &frame, &left));
        if (frame != cases[i].frame || left != cases[i].left) {
            fprintf(stderr, "play %d: frame %lu for %llu us\n", (int)i, (unsigned long)frame, (unsigned long long)left);
            exit(EXIT_FAILURE);
        }
    }
    CHECK(argand_picture_play(picture, ARGAND_PICTURE_PLAY_ONCE, -1, 0, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_picture_play(NULL, ARGAND_PICTURE_PLAY_ONCE, 1, 0, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    ArgandPictureViewOptions options = {.picture = picture, .play = ARGAND_PICTURE_PLAY_STILL};
    OK(argand_picture_view_mount(tree, (ArgandNodeId){0}, shown, &options, &node));
    CHECK(argand_picture_info(picture).holders == 2);
    const ArgandCellSize size = {5, 2};
#define STEP(at, motion) do { OK(argand_tree_tick(tree, at, motion)); OK(argand_tree_publish(tree, size)); } while (0)
    STEP(900000, ARGAND_MOTION_FULL);
    CHECK(shows(tree, picture, 0) && !shows(tree, picture, 1) && !argand_tree_next_update(tree).scheduled);
    /* A still one that is told to play starts, although it asked for no more time. */
    options.play = ARGAND_PICTURE_PLAY_FOREVER;
    options.start_us = 1000000;
    OK(argand_picture_view_set(tree, node, &options));
    STEP(950000, ARGAND_MOTION_FULL);
    CHECK(shows(tree, picture, 0) && argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 1100000);
    STEP(1100000, ARGAND_MOTION_FULL);
    CHECK(shows(tree, picture, 1) && argand_tree_next_update(tree).at == 1120000);
    /* Nobody asked for motion: the first frame, and no more waking. With motion back it goes on. */
    STEP(1130000, ARGAND_MOTION_REDUCED);
    CHECK(shows(tree, picture, 0) && !argand_tree_next_update(tree).scheduled);
    STEP(1140000, ARGAND_MOTION_FULL);
    CHECK(shows(tree, picture, 2) && argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 1160000);
#undef STEP
    options.play = ARGAND_PICTURE_PLAY_STILL;
    options.paint.frame = 3;
    OK(argand_picture_view_set(tree, node, &options));
    OK(argand_tree_publish(tree, size));
    CHECK(shows(tree, picture, 3));

    ArgandNodeId other = node;
    options.paint.frame = 4;
    CHECK(argand_picture_view_set(tree, node, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_picture_view_mount(tree, node, shown, &options, &other) != ARGAND_RESULT_OK && other.slot == node.slot);
    options.paint.frame = 0;
    options.speed = -1;
    CHECK(argand_picture_view_set(tree, node, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.speed = 0;
    options.paint.sampling = ARGAND_GLYPHS_DITHER;
    CHECK(argand_picture_view_set(tree, node, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_picture_view_set(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_picture_info(picture).holders == 3);
    /* Without a picture it is its background, and lets go of the one it had. */
    OK(argand_picture_view_set(tree, node, &(ArgandPictureViewOptions){.background = blue}));
    OK(argand_tree_publish(tree, size));
    CHECK(same(cell(argand_tree_frame(tree), 0, 0).style.background, blue) && argand_picture_info(picture).holders == 1);
    options = (ArgandPictureViewOptions){.picture = picture};
    OK(argand_picture_view_set(tree, node, &options));
    argand_tree_destroy(tree);
    CHECK(argand_picture_info(picture).holders == 1);
    argand_picture_release(picture);
}

/* The tree's own style comes before the picture's. */
static void check_tree_style(void)
{
    const ArgandRgba pixels[4] = {red, blue, blue, blue};
    ArgandPicture *picture = of_pixels(2, 2, pixels);
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    const ArgandPictureViewOptions options = {.picture = picture, .paint = {.look.fit = ARGAND_PICTURE_STRETCH, .sampling = ARGAND_GLYPHS_CELL}};
    OK(argand_picture_view_mount(tree, (ArgandNodeId){0}, shown, &options, &node));
    OK(argand_tree_publish(tree, (ArgandCellSize){1, 1}));
    CHECK(glyph(argand_tree_frame(tree), 0, 0, " "));
    OK(argand_tree_set_glyph_style(tree, ARGAND_GLYPHS_QUADRANT));
    OK(argand_tree_publish(tree, (ArgandCellSize){1, 1}));
    CHECK(cell(argand_tree_frame(tree), 0, 0).glyph.count == 3);
    argand_tree_destroy(tree);
    argand_picture_release(picture);
}

/* The size it asks for: 160 by 64 pixels are twenty columns by four rows, or eight where a cell is as high as it is wide. */
static void check_size(void)
{
    static ArgandRgba pixels[160 * 64];
    for (size_t i = 0; i < sizeof pixels / sizeof *pixels; ++i) pixels[i] = red;
    ArgandPicture *picture = of_pixels(160, 64, pixels);
    const struct { ArgandCellSize preferred, screen, want, cell; ArgandPictureCrop crop; } sizes[] = {
        {{0, 0}, {40, 20}, {20, 4}, {0, 0}, {0, 0, 0, 0}}, {{0, 0}, {10, 20}, {10, 2}, {0, 0}, {0, 0, 0, 0}}, {{0, 0}, {40, 2}, {10, 2}, {0, 0}, {0, 0, 0, 0}},
        {{10, 0}, {40, 20}, {10, 2}, {0, 0}, {0, 0, 0, 0}}, {{0, 8}, {60, 20}, {40, 8}, {0, 0}, {0, 0, 0, 0}}, {{7, 7}, {40, 20}, {7, 7}, {0, 0}, {0, 0, 0, 0}},
        {{0, 0}, {40, 20}, {10, 4}, {0, 0}, {0.5, 0, 0, 0}}, {{0, 0}, {40, 20}, {20, 8}, {10, 10}, {0, 0, 0, 0}}, {{0, 8}, {60, 20}, {20, 8}, {9, 9}, {0, 0, 0, 0}},
    };
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
        ArgandTree *tree;
        ArgandNodeId box, node;
        OK(argand_tree_create(NULL, &tree));
        OK(argand_tree_set_cell_pixels(tree, sizes[i].cell));
        CHECK(argand_tree_cell_pixels(tree).columns == sizes[i].cell.columns);
        /* A column that keeps its child at the size it measures. */
        OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, shown, &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_COLUMN}, &box));
        const ArgandPictureViewOptions options = {.picture = picture, .preferred = sizes[i].preferred, .paint.look = {.crop = sizes[i].crop, .fit = ARGAND_PICTURE_STRETCH}};
        OK(argand_picture_view_mount(tree, box, shown, &options, &node));
        OK(argand_tree_publish(tree, sizes[i].screen));
        const ArgandFrame *frame = argand_tree_frame(tree);
        ArgandCellSize is = {0, 0};
        while (is.columns < sizes[i].screen.columns && cell(frame, (int)is.columns, 0).glyph.count) ++is.columns;
        while (is.rows < sizes[i].screen.rows && cell(frame, 0, (int)is.rows).glyph.count) ++is.rows;
        if (is.columns != sizes[i].want.columns || is.rows != sizes[i].want.rows) {
            fprintf(stderr, "size %d: %lu by %lu\n", (int)i, (unsigned long)is.columns, (unsigned long)is.rows);
            exit(EXIT_FAILURE);
        }
        if (!i) {
            /* A picture that fits whole leaves the sides or the ends free, by the shape of a cell. */
            OK(argand_picture_view_set(tree, node, &(ArgandPictureViewOptions){.picture = picture, .preferred = {20, 8}}));
            OK(argand_tree_publish(tree, sizes[i].screen));
            CHECK(!cell(argand_tree_frame(tree), 0, 0).glyph.count && cell(argand_tree_frame(tree), 0, 2).glyph.count);
            OK(argand_tree_set_cell_pixels(tree, (ArgandCellSize){12, 12}));
            OK(argand_tree_publish(tree, sizes[i].screen));
            CHECK(cell(argand_tree_frame(tree), 0, 0).glyph.count);
            CHECK(argand_tree_set_cell_pixels(tree, (ArgandCellSize){0, 8}) == ARGAND_RESULT_INVALID_ARGUMENT);
            CHECK(argand_tree_set_cell_pixels(tree, (ArgandCellSize){8, 5000}) == ARGAND_RESULT_OUT_OF_RANGE);
            CHECK(argand_tree_set_cell_pixels(NULL, (ArgandCellSize){8, 16}) == ARGAND_RESULT_INVALID_ARGUMENT);
            CHECK(argand_tree_cell_pixels(tree).rows == 12 && !argand_tree_cell_pixels(NULL).rows);
        }
        argand_tree_destroy(tree);
    }
    argand_picture_release(picture);
}

int main(void)
{
    check_cells();
    check_styles();
    check_ground();
    check_window();
    check_memory();
    check_parts();
    check_faint_parts();
    check_tree_parts();
    check_play();
    check_tree_style();
    check_size();
    return 0;
}
