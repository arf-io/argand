#include <argand/canvas.h>
#include <argand/surface.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); exit(1); } } while (0)
#define POINT(x,y) ((ArgandCellPoint){x,y})
#define RECT(x,y,w,h) ((ArgandCellRect){{x,y},{w,h}})

static const ArgandRgba white = {255,255,255,255};
static const ArgandRgba black = {0,0,0,255};
static const ArgandCanvasInk ink = {.color={255,255,255,255},.owner=22,.composite=NULL};

static ArgandCanvas *canvas_new(uint32_t columns, uint32_t rows)
{
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){columns,rows},&canvas) == ARGAND_RESULT_OK);
    return canvas;
}

static ArgandCanvasPixel pixel(ArgandCanvas *canvas,int x,int y)
{
    ArgandCanvasPixel result;
    CHECK(argand_canvas_pixel(canvas,POINT(x,y),&result) == ARGAND_RESULT_OK);
    return result;
}

static unsigned glyph(ArgandSampledCell cell)
{
    const unsigned char *b = (const unsigned char *)cell.glyph;
    return cell.glyph_size == 1 ? b[0] : ((b[0]&15u)<<12) | ((b[1]&63u)<<6) | (b[2]&63u);
}

static void reducers(void)
{
    const char *names[] = {"cell","half-block","braille","hybrid"};
    const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_CELL,ARGAND_GLYPHS_HALF_BLOCK,ARGAND_GLYPHS_BRAILLE,ARGAND_GLYPHS_HYBRID};
    ArgandGlyphStyle mode = ARGAND_GLYPHS_CELL;
    for (unsigned i = 0; i < 4; ++i)
        CHECK(argand_glyph_style_parse(names[i],&mode) == ARGAND_RESULT_OK && mode == styles[i]);
    CHECK(argand_glyph_style_parse("halves",&mode) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY &&
          mode == ARGAND_GLYPHS_HYBRID);

    const unsigned dots[] = {1,8,2,16,4,32,64,128};
    ArgandCellSamples samples = {0};
    for (unsigned i = 0; i < 8; ++i) {
        samples.pixels[i].color = white;
        samples.pixels[i].owner = 34+i;
        samples.background[i] = black;
    }
    ArgandSampledCell out;
    for (unsigned mask = 1; mask <= 255; ++mask) {
        unsigned scalar = 0x2800;
        for (unsigned i = 0; i < 8; ++i) {
            samples.pixels[i].covered = (mask & (1u<<i)) != 0;
            if (samples.pixels[i].covered) scalar |= dots[i];
        }
        CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_BRAILLE,&out) == ARGAND_RESULT_OK && glyph(out) == scalar);
        CHECK(out.style.foreground.red == 255 && out.style.background.red == 0);
        CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_HYBRID,&out) == ARGAND_RESULT_OK && glyph(out) == scalar);
    }
    CHECK(out.owner == 34 && glyph(out) == 0x28ff);
    for (unsigned i = 0; i < 8; ++i) {
        samples.pixels[i].covered = false;
        samples.pixels[i].color = i < 4 ? white : black;
    }
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_CELL,&out) == ARGAND_RESULT_OK &&
          glyph(out) == ' ' && out.style.background.red == 188 && out.owner == 0);
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_HALF_BLOCK,&out) == ARGAND_RESULT_OK &&
          glyph(out) == 0x2580 && out.style.foreground.red == 255 && out.style.background.red == 0);
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_BRAILLE,&out) == ARGAND_RESULT_OK && glyph(out) == 0x281b);
    for (unsigned i = 0; i < 8; ++i) samples.pixels[i].color = black;
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_BRAILLE,&out) == ARGAND_RESULT_OK && glyph(out) == ' ');
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_HYBRID,&out) == ARGAND_RESULT_OK && glyph(out) == 0x2580);
    for (unsigned i = 0; i < 8; ++i) samples.pixels[i].color.red = i % 2 ? 9 : 2;
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_CELL,&out) == ARGAND_RESULT_OK && out.style.background.red == 6);
}

/* A cell that is clear in places is never the color of the rest alone: with no ink its character is not drawn, and the
 * background would be all of it. */
static void clear_samples(void)
{
    const ArgandRgba white = {255,255,255,255};
    for (int mode = ARGAND_GLYPHS_HALF_BLOCK; mode <= ARGAND_GLYPHS_HYBRID; ++mode)   /* every one but CELL */
        for (unsigned mask = 0; mask < 256; ++mask) {
            ArgandCellSamples samples = {0};
            ArgandSampledCell out;
            for (unsigned i = 0; i < 8; ++i) if (mask & (1u<<i)) samples.pixels[i].color = white;
            CHECK(argand_cell_sample(&samples,(ArgandGlyphStyle)mode,&out) == ARGAND_RESULT_OK);
            CHECK(mask == 255 || out.style.foreground.alpha || out.style.background.alpha < 255);
            if (mode == ARGAND_GLYPHS_HALF_BLOCK && mask == 0xf0)
                CHECK(glyph(out) == 0x2584 && out.style.foreground.alpha == 255 && !out.style.background.alpha);
            if (mode == ARGAND_GLYPHS_HALF_BLOCK && mask == 0x0f)
                CHECK(glyph(out) == 0x2580 && out.style.foreground.alpha == 255 && !out.style.background.alpha);
        }
}

static void shapes(void)
{
    ArgandCanvas *canvas = canvas_new(5,5);
    CHECK(argand_canvas_point(canvas,POINT(-1,0),ink) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_point(canvas,POINT(0,0),ink) == ARGAND_RESULT_OK && pixel(canvas,0,0).owner == 22);
    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_line(canvas,POINT(INT32_MIN,INT32_MIN),POINT(INT32_MAX,INT32_MAX),ink) ==
          ARGAND_RESULT_OK);
    for (int y=0;y<5;++y)
        for (int x=0;x<5;++x) CHECK(pixel(canvas,x,y).covered == (x==y));
    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_line(canvas,POINT(4,2),POINT(0,0),ink) == ARGAND_RESULT_OK);
    CHECK(pixel(canvas,1,1).covered && pixel(canvas,3,2).covered && !pixel(canvas,1,0).covered);
    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_triangle(canvas,POINT(INT32_MIN,INT32_MIN),POINT(INT32_MAX,INT32_MIN),
                                 POINT(INT32_MAX,INT32_MAX),ink) == ARGAND_RESULT_OK);
    for (int y=0;y<5;++y)
        for (int x=0;x<5;++x) CHECK(pixel(canvas,x,y).covered == (x>=y));
    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    const ArgandCanvasInk half = {.color={5,5,5,128},.owner=17,.composite=NULL};
    CHECK(argand_canvas_triangle(canvas,POINT(0,0),POINT(2,2),POINT(4,4),half) == ARGAND_RESULT_OK);
    for (int i=0;i<5;++i) CHECK(pixel(canvas,i,i).color.alpha == 128);

    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_border(canvas,RECT(-1,-1,5,5),half) == ARGAND_RESULT_OK);
    CHECK(!pixel(canvas,0,0).covered && pixel(canvas,3,3).color.alpha == 128);
    CHECK(argand_canvas_border(canvas,RECT(4,0,1,5),half) == ARGAND_RESULT_OK &&
          pixel(canvas,4,4).color.alpha == 128);
    CHECK(argand_canvas_fill(canvas,RECT(-1,-1,3,3),ink) == ARGAND_RESULT_OK);
    CHECK(pixel(canvas,1,1).owner == 22 && !pixel(canvas,2,2).covered);
    const ArgandCompositeOptions remove = {.operation=ARGAND_COMPOSITE_CLEAR,.space=ARGAND_COLOR_SRGB};
    CHECK(argand_canvas_point(canvas,POINT(1,1),(ArgandCanvasInk){.color=white,.owner=24,.composite=&remove}) == ARGAND_RESULT_OK &&
          !pixel(canvas,1,1).covered && pixel(canvas,1,1).owner == 0);
    ArgandCanvasPixel unchanged = {.owner=99};
    CHECK(argand_canvas_pixel(canvas,POINT(-1,0),&unchanged) == ARGAND_RESULT_OUT_OF_RANGE &&
          unchanged.owner == 99);
    argand_canvas_destroy(canvas);
}

static void render_and_dissolve(void)
{
    ArgandCanvas *canvas = canvas_new(3,5);
    CHECK(argand_canvas_fill(canvas,RECT(0,0,2,4),ink) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_point(canvas,POINT(2,4),ink) == ARGAND_RESULT_OK);
    ArgandFrame *frame = NULL;
    CHECK(argand_canvas_render(canvas,ARGAND_GLYPHS_HYBRID,NULL,&frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_size(frame).columns == 2 && argand_frame_size(frame).rows == 2);
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame,POINT(0,0),&cell) == ARGAND_RESULT_OK &&
          cell.glyph.count == 3 && !memcmp(cell.glyph.data,"\xe2\xa3\xbf",3) && cell.owner == 22);
    CHECK(argand_frame_cell(frame,POINT(1,1),&cell) == ARGAND_RESULT_OK &&
          cell.glyph.count == 3 && !memcmp(cell.glyph.data,"\xe2\xa0\x81",3) && cell.owner == 22);
    argand_frame_destroy(frame);
    argand_canvas_destroy(canvas);

    canvas = canvas_new(0,200);
    CHECK(argand_canvas_line(canvas,POINT(0,INT32_MIN),POINT(0,INT32_MAX),ink) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_render(canvas,ARGAND_GLYPHS_BRAILLE,NULL,&frame) == ARGAND_RESULT_OK &&
          argand_frame_size(frame).columns == 0 && argand_frame_size(frame).rows == 50);
    argand_frame_destroy(frame);
    argand_canvas_destroy(canvas);

    canvas = canvas_new(8,8);
    ArgandCanvas *points = canvas_new(8,8);
    const ArgandCompositeOptions dissolve = {.blend=ARGAND_BLEND_DISSOLVE,.space=ARGAND_COLOR_SRGB,
                                             .seed=8765,.sample_index=12};
    const ArgandCanvasInk spray = {.color={40,50,60,175},.owner=7,.composite=&dissolve};
    CHECK(argand_canvas_fill(canvas,RECT(0,0,8,8),spray) == ARGAND_RESULT_OK);
    unsigned covered = 0;
    for (int y=0;y<8;++y) for (int x=0;x<8;++x) {
        CHECK(argand_canvas_point(points,POINT(x,y),spray) == ARGAND_RESULT_OK);
        const ArgandCanvasPixel q=pixel(canvas,x,y), p=pixel(points,x,y);
        CHECK(q.covered==p.covered && q.owner==p.owner && q.color.alpha==p.color.alpha);
        covered += q.covered;
    }
    CHECK(covered > 0 && covered < 64);
    argand_canvas_destroy(points);
    argand_canvas_destroy(canvas);
}

typedef struct FailureProbe { unsigned seen, fail, live; } FailureProbe;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    (void)alignment;
    FailureProbe *probe = context;
    if (++probe->seen == probe->fail) return NULL;
    void *data = malloc(bytes);
    if (data) ++probe->live;
    return data;
}

static void release(void *context, void *data, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    --((FailureProbe *)context)->live;
    free(data);
}

static void rollback(void)
{
    FailureProbe probe = {0};
    const ArgandAllocator allocator = {.context=&probe,.allocate=allocate,.release=release};
    ArgandCanvas *canvas = NULL;
    for (unsigned fail = 1; fail <= 2; ++fail) {
        probe = (FailureProbe){.fail=fail};
        CHECK(argand_canvas_create(&allocator,(ArgandCellSize){4,4},&canvas) ==
              ARGAND_RESULT_ALLOCATION_FAILED && canvas == NULL && !probe.live);
    }
    canvas = canvas_new(4,4);
    CHECK(argand_canvas_point(canvas,POINT(1,0),(ArgandCanvasInk){.color={255,0,0,255},.owner=23,.composite=NULL}) ==
          ARGAND_RESULT_OK);
    const ArgandCompositeOptions reject = {.space=ARGAND_COLOR_OKLCH,.gamut=ARGAND_GAMUT_REJECT,
                                        .hue=ARGAND_HUE_LONGER};
    const ArgandCanvasInk paint = {.color={255,0,0,128},.owner=99,.composite=&reject};
    CHECK(argand_canvas_fill(canvas,RECT(0,0,2,1),paint) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!pixel(canvas,0,0).covered && pixel(canvas,1,0).owner == 23);

    CHECK(argand_canvas_fill(canvas,RECT(0,0,4,4),ink) == ARGAND_RESULT_OK);
    /* A render allocates the frame and its cells and nothing for each glyph: a braille glyph is held in its
     * cell. Each of those allocations failing leaves nothing behind. */
    probe = (FailureProbe){0};
    ArgandFrame *rendered = NULL;
    CHECK(argand_canvas_render(canvas,ARGAND_GLYPHS_BRAILLE,&allocator,&rendered) == ARGAND_RESULT_OK && probe.seen == 2);
    argand_frame_destroy(rendered);
    CHECK(!probe.live);
    for (unsigned fail = 1; fail <= 2; ++fail) {
        probe = (FailureProbe){.fail=fail};
        ArgandFrame *frame = NULL;
        CHECK(argand_canvas_render(canvas,ARGAND_GLYPHS_BRAILLE,&allocator,&frame) ==
              ARGAND_RESULT_ALLOCATION_FAILED && frame == NULL && !probe.live);
    }
    argand_canvas_destroy(canvas);
}

int main(void)
{
    reducers();
    clear_samples();
    shapes();
    render_and_dissolve();
    rollback();
    puts("256 masks, contrast fallback, clipped primitives, semantic owners and rasterization passed.");
    return EXIT_SUCCESS;
}
