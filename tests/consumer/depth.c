#include <argand/canvas.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"depth consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandRgba night = {10,20,30,255}, red = {200,0,0,255}, blue = {0,0,200,255};

static ArgandCanvasPixel pixel(const ArgandCanvas *canvas, int32_t x, int32_t y)
{
    ArgandCanvasPixel value;
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){x,y},&value) == ARGAND_RESULT_OK);
    return value;
}

static bool same(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static ArgandResult halfway(void *user, const ArgandFragmentBlend *fragment, ArgandRgba *out)
{
    ++*(int *)user;
    *out = (ArgandRgba){(uint8_t)((fragment->backdrop.red+fragment->source.red)/2),7,7,255};
    return ARGAND_RESULT_OK;
}

static void depth_plane(void)
{
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){4,4},&canvas) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_clear(canvas,night) == ARGAND_RESULT_OK);
    double depth;
    bool drawn = true;
    const ArgandCanvasFragment near = {.sample={1,1},.depth=2,.ink={.color=red,.owner=7},.opacity=0};
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){0,0},&depth) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_canvas_fragment(canvas,NULL,near,&drawn) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_canvas_depth_clear(canvas,100) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){1,1},&depth) == ARGAND_RESULT_OK && depth == 100);
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){4,0},&depth) == ARGAND_RESULT_OUT_OF_RANGE);

    /* The zero rule: nearer is smaller, opaque, depth always written. */
    CHECK(argand_canvas_fragment(canvas,NULL,near,&drawn) == ARGAND_RESULT_OK && drawn);
    CHECK(same(pixel(canvas,1,1).color,red) && pixel(canvas,1,1).covered && pixel(canvas,1,1).owner == 7);
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){1,1},&depth) == ARGAND_RESULT_OK && depth == 2);
    const ArgandCanvasFragment far = {.sample={1,1},.depth=5,.ink={.color=blue},.opacity=0};
    CHECK(argand_canvas_fragment(canvas,NULL,far,&drawn) == ARGAND_RESULT_OK && !drawn);
    CHECK(same(pixel(canvas,1,1).color,red));
    const ArgandCanvasFragment tie = {.sample={1,1},.depth=2,.ink={.color=blue},.opacity=0};
    CHECK(argand_canvas_fragment(canvas,NULL,tie,&drawn) == ARGAND_RESULT_OK && !drawn);
    const ArgandDepthRule or_equal = {.compare=ARGAND_DEPTH_LESS_EQUAL};
    CHECK(argand_canvas_fragment(canvas,&or_equal,tie,&drawn) == ARGAND_RESULT_OK && drawn);
    CHECK(same(pixel(canvas,1,1).color,blue));
    const ArgandCanvasFragment outside = {.sample={9,9},.depth=1,.ink={.color=red},.opacity=0};
    CHECK(argand_canvas_fragment(canvas,NULL,outside,&drawn) == ARGAND_RESULT_OK && !drawn);

    /* Larger is nearer, integer mix, depth kept under a translucent layer. */
    CHECK(argand_canvas_clear(canvas,night) == ARGAND_RESULT_OK && argand_canvas_depth_clear(canvas,0) == ARGAND_RESULT_OK);
    const ArgandDepthRule glass = {.compare=ARGAND_DEPTH_GREATER_EQUAL,.mix=ARGAND_MIX_RATIO_FLOOR,
        .opacity_scale=1000,.write_threshold=900};
    const ArgandCanvasFragment wall = {.sample={2,2},.depth=10,.ink={.color=red},.opacity=1000};
    CHECK(argand_canvas_fragment(canvas,&glass,wall,&drawn) == ARGAND_RESULT_OK && drawn);
    const ArgandCanvasFragment pane = {.sample={2,2},.depth=20,.ink={.color=blue},.opacity=333};
    CHECK(argand_canvas_fragment(canvas,&glass,pane,&drawn) == ARGAND_RESULT_OK && drawn);
    /* 200*667/1000 = 133.4 and 200*333/1000 = 66.6, both rounded down. */
    CHECK(same(pixel(canvas,2,2).color,(ArgandRgba){133,0,66,255}));
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){2,2},&depth) == ARGAND_RESULT_OK && depth == 10);
    const ArgandCanvasFragment between = {.sample={2,2},.depth=15,.ink={.color=red},.opacity=1000};
    CHECK(argand_canvas_fragment(canvas,&glass,between,&drawn) == ARGAND_RESULT_OK && drawn);
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){2,2},&depth) == ARGAND_RESULT_OK && depth == 15);
    const ArgandCanvasFragment nothing = {.sample={2,2},.depth=30,.ink={.color=blue},.opacity=0};
    CHECK(argand_canvas_fragment(canvas,&glass,nothing,&drawn) == ARGAND_RESULT_OK && !drawn);
    ArgandDepthRule nearest = glass;
    nearest.mix = ARGAND_MIX_RATIO_NEAREST;
    CHECK(argand_canvas_clear(canvas,night) == ARGAND_RESULT_OK && argand_canvas_depth_clear(canvas,0) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_fragment(canvas,&nearest,wall,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_fragment(canvas,&nearest,pane,NULL) == ARGAND_RESULT_OK);
    CHECK(same(pixel(canvas,2,2).color,(ArgandRgba){133,0,67,255}));

    /* Stock compositing scales the ink alpha by the opacity ratio. */
    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0,0,0,255}) == ARGAND_RESULT_OK && argand_canvas_depth_clear(canvas,9) == ARGAND_RESULT_OK);
    const ArgandCompositeOptions encoded = {.space=ARGAND_COLOR_SRGB};
    const ArgandDepthRule half = {.opacity_scale=2};
    const ArgandCanvasFragment veil = {.sample={0,0},.depth=1,.ink={.color={255,255,255,255},.composite=&encoded},.opacity=1};
    CHECK(argand_canvas_fragment(canvas,&half,veil,&drawn) == ARGAND_RESULT_OK && drawn);
    const ArgandRgba mixed = pixel(canvas,0,0).color;
    CHECK(mixed.red >= 127 && mixed.red <= 129 && mixed.alpha == 255);

    /* A blend callback replaces the mix. */
    int calls = 0;
    const ArgandDepthRule custom = {.compare=ARGAND_DEPTH_ALWAYS,.blend=halfway,.user=&calls};
    const ArgandCanvasFragment any = {.sample={3,3},.depth=-4,.ink={.color={100,0,0,255}},.opacity=0};
    CHECK(argand_canvas_fragment(canvas,&custom,any,&drawn) == ARGAND_RESULT_OK && drawn && calls == 1);
    CHECK(same(pixel(canvas,3,3).color,(ArgandRgba){50,7,7,255}));

    const ArgandDepthRule bad = {.compare=(ArgandDepthCompare)9};
    CHECK(argand_canvas_fragment(canvas,&bad,any,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandCanvasFragment over = {.sample={0,0},.depth=1,.ink={.color=red},.opacity=3};
    CHECK(argand_canvas_fragment(canvas,&half,over,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_canvas_destroy(canvas);
}

static void coverage_and_average(void)
{
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){4,4},&canvas) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_clear(canvas,night) == ARGAND_RESULT_OK && argand_canvas_depth_clear(canvas,0) == ARGAND_RESULT_OK);
    const ArgandDepthRule rule = {.compare=ARGAND_DEPTH_ALWAYS};
    /* Cell 0: one red and one background-colored sample. Cell 1: 10 and 13 red. */
    CHECK(argand_canvas_fragment(canvas,&rule,(ArgandCanvasFragment){.sample={0,0},.depth=1,.ink={.color=red},.opacity=0},NULL) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_fragment(canvas,&rule,(ArgandCanvasFragment){.sample={1,0},.depth=1,.ink={.color=night},.opacity=0},NULL) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_fragment(canvas,&rule,(ArgandCanvasFragment){.sample={2,0},.depth=1,.ink={.color={10,0,0,255}},.opacity=0},NULL) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_fragment(canvas,&rule,(ArgandCanvasFragment){.sample={3,0},.depth=1,.ink={.color={13,0,0,255}},.opacity=0},NULL) == ARGAND_RESULT_OK);
    ArgandSampledCell cell;
    const ArgandCanvasRender geometric = {.sample={.mode=ARGAND_SAMPLE_BRAILLE,.average=ARGAND_AVERAGE_SRGB_FLOOR},.coverage=ARGAND_COVERAGE_GEOMETRIC};
    const ArgandCanvasRender contrast = {.sample={.mode=ARGAND_SAMPLE_BRAILLE,.average=ARGAND_AVERAGE_SRGB_FLOOR},.coverage=ARGAND_COVERAGE_CONTRAST};
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){0,0},geometric,&cell) == ARGAND_RESULT_OK);
    CHECK(!memcmp(cell.glyph,"\xe2\xa0\x89",3));                       /* dots 1 and 4 */
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){0,0},contrast,&cell) == ARGAND_RESULT_OK);
    CHECK(!memcmp(cell.glyph,"\xe2\xa0\x81",3) && same(cell.style.foreground,red));
    CHECK(same(cell.style.background,night));
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){1,0},contrast,&cell) == ARGAND_RESULT_OK);
    CHECK(cell.style.foreground.red == 11);                            /* (10+13)/2 rounded down */
    ArgandCanvasRender rounded = contrast;
    rounded.sample.average = ARGAND_AVERAGE_SRGB;
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){1,0},rounded,&cell) == ARGAND_RESULT_OK);
    CHECK(cell.style.foreground.red == 12);
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){2,0},contrast,&cell) == ARGAND_RESULT_OUT_OF_RANGE);
    ArgandCanvasRender bad = contrast;
    bad.coverage = (ArgandCanvasCoverage)5;
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){0,0},bad,&cell) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandFrame *frame = NULL;
    CHECK(argand_canvas_render_with(canvas,contrast,NULL,&frame) == ARGAND_RESULT_OK);
    ArgandCellView view;
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){0,0},&view) == ARGAND_RESULT_OK);
    CHECK(view.glyph.count == 3 && !memcmp(view.glyph.data,"\xe2\xa0\x81",3));
    argand_frame_destroy(frame);
    argand_canvas_destroy(canvas);
}

/* An empty canvas has a depth plane once it is cleared, and skips every fragment. */
static void empty_canvas(void)
{
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){0,4},&canvas) == ARGAND_RESULT_OK);
    bool drawn = true;
    const ArgandCanvasFragment fragment = {.sample={0,0},.depth=1,.ink={.color=red},.opacity=0};
    CHECK(argand_canvas_fragment(canvas,NULL,fragment,&drawn) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_canvas_depth_clear(canvas,5) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_fragment(canvas,NULL,fragment,&drawn) == ARGAND_RESULT_OK && !drawn);
    double depth;
    CHECK(argand_canvas_depth(canvas,(ArgandCellPoint){0,0},&depth) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_canvas_destroy(canvas);
}

int main(void)
{
    empty_canvas();
    depth_plane();
    coverage_and_average();
    return 0;
}
