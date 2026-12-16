#include <argand/component.h>
#include <argand/frame.h>
#include <argand/layer_raster.h>

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c); ++failures; } } while (0)

static ArgandLayerFragment at(int x, int y, double depth, ArgandRgba color, double alpha, uint32_t owner, ArgandSamplingMode mode)
{
    return (ArgandLayerFragment){.sample={x,y},.depth=depth,.color=color,.alpha=alpha,.tag={.owner=owner,.role=ARGAND_LAYER_FILL,.priority=0,.sampling=mode}};
}

static ArgandResult put(ArgandLayerRaster *r, ArgandLayerFragment f) { return argand_layer_raster_fragment(r,&f); }

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red<<16 | (uint32_t)c.green<<8 | c.blue; }

static void ordering(void)
{
    ArgandLayerRaster *r = NULL;
    const ArgandLayerRasterOptions o = {.cells={1,1},.sampling=ARGAND_SAMPLE_HALF_BLOCK};
    CHECK(argand_layer_raster_create(NULL,&o,&r) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_clear(r,(ArgandRgba){0,0,0,255}) == ARGAND_RESULT_OK);
    /* Arrival order does not matter: nearer red at half alpha over farther white. */
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x) {
            CHECK(put(r,at(x,y,1,(ArgandRgba){200,0,0,255},.5,7,ARGAND_SAMPLE_HALF_BLOCK)) == ARGAND_RESULT_OK);
            CHECK(put(r,at(x,y,9,(ArgandRgba){255,255,255,255},1,8,ARGAND_SAMPLE_HALF_BLOCK)) == ARGAND_RESULT_OK);
            /* A duplicate of the same owner and color does not blend twice. */
            CHECK(put(r,at(x,y,1.001,(ArgandRgba){200,0,0,255},.25,7,ARGAND_SAMPLE_HALF_BLOCK)) == ARGAND_RESULT_OK);
        }
    ArgandSampledCell cell;
    CHECK(argand_layer_raster_cell(r,(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK);
    CHECK(!strcmp(cell.glyph,"\xe2\x96\x80"));
    /* Alpha is stored in 65535ths: .5 becomes 32768 / 65535, so the
     * halfway mix 227.5 lands just below the rounding point at 227. */
    CHECK(rgb(cell.style.foreground) == 0xe37f7f);
    CHECK(rgb(cell.style.background) == 0);
    CHECK(cell.owner == 7);
    ArgandFrame *frame = NULL;
    CHECK(argand_layer_raster_frame(r,NULL,&frame) == ARGAND_RESULT_OK && frame);
    argand_frame_destroy(frame);
    argand_layer_raster_destroy(r);
}

static void ownership(void)
{
    ArgandLayerRaster *r = NULL;
    const ArgandLayerRasterOptions o = {.cells={1,1},.sampling=ARGAND_SAMPLE_BRAILLE};
    CHECK(argand_layer_raster_create(NULL,&o,&r) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_clear(r,(ArgandRgba){10,10,10,255}) == ARGAND_RESULT_OK);
    /* A far body fills the cell; a nearer object covers the left column only. */
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 2; ++x)
            put(r,at(x,y,5,(ArgandRgba){0,0,250,255},1,2,ARGAND_SAMPLE_BRAILLE));
        put(r,at(0,y,2,(ArgandRgba){250,0,0,255},1,3,ARGAND_SAMPLE_BRAILLE));
    }
    ArgandSampledCell cell;
    CHECK(argand_layer_raster_cell(r,(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK);
    CHECK(cell.owner == 3);
    CHECK(!strcmp(cell.glyph,"\xe2\xa1\x87"));          /* Dots 1, 2, 3 and 7: U+2847. */
    CHECK(rgb(cell.style.foreground) == 0xfa0000);
    CHECK(rgb(cell.style.background) == 0x0000fa);       /* Blue behind the owner and in its gaps. */
    /* A higher priority wins over a nearer owner. */
    ArgandLayerFragment top = at(1,0,3,(ArgandRgba){0,250,0,255},1,4,ARGAND_SAMPLE_BRAILLE);
    top.tag.priority = 1;
    CHECK(argand_layer_raster_fragment(r,&top) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_cell(r,(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK && cell.owner == 4);
    argand_layer_raster_destroy(r);
}

static void geometry(void)
{
    ArgandLayerRaster *r = NULL;
    const ArgandLayerRasterOptions o = {.cells={4,2},.sampling=ARGAND_SAMPLE_BRAILLE};
    CHECK(argand_layer_raster_create(NULL,&o,&r) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_clear(r,(ArgandRgba){0,0,0,255}) == ARGAND_RESULT_OK);
    const ArgandLayerCamera view = {.position={0,0,10},.right={1,0,0},.up={0,1,0},.forward={0,0,-1},
                              .center={4,4},.scale=1,.near_plane=.15,.far_plane=500,.orthographic=true};
    const ArgandVec3 tri[3] = {{-4,4,0},{4,4,0},{-4,-4,0}};
    const ArgandLayerInk ink = {.color={255,255,255,255},.alpha=1,.tag={.owner=1,.role=ARGAND_LAYER_FILL,.priority=0,.sampling=ARGAND_SAMPLE_BRAILLE}};
    CHECK(argand_layer_raster_triangle(r,&view,tri,ink) == ARGAND_RESULT_OK);
    ArgandSampledCell cell;
    CHECK(argand_layer_raster_cell(r,(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK && !strcmp(cell.glyph,"\xe2\xa3\xbf"));
    CHECK(argand_layer_raster_cell(r,(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK && cell.owner == 0);
    const ArgandVec3 behind[3] = {{-4,4,20},{4,4,20},{-4,-4,20}};
    CHECK(argand_layer_raster_triangle(r,&view,behind,ink) == ARGAND_RESULT_OK);  /* Behind the camera: clipped away. */
    CHECK(argand_layer_raster_line(r,&view,(ArgandVec3){-4,-3,1},(ArgandVec3){4,-3,1},ink) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_cell(r,(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK && cell.owner == 1);
    CHECK(argand_layer_raster_triangle(r,NULL,tri,ink) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandLayerRasterOptions bad = {.cells={1,1},.layers=65};
    ArgandLayerRaster *none = NULL;
    CHECK(argand_layer_raster_create(NULL,&bad,&none) == ARGAND_RESULT_OUT_OF_RANGE && !none);
    argand_layer_raster_destroy(r);
}

/* Picking reads the nearest stored fragment, quantized by depth_scale. */
static void nearest(void)
{
    ArgandLayerRaster *r = NULL;
    const ArgandLayerRasterOptions o = {.cells={2,1}};
    CHECK(argand_layer_raster_create(NULL,&o,&r) == ARGAND_RESULT_OK);
    bool found = true;
    double depth = -1;
    ArgandLayerTag tag = {0};
    CHECK(argand_layer_raster_nearest(r,(ArgandCellPoint){1,1},&found,&depth,&tag) == ARGAND_RESULT_OK && !found && depth == -1);
    CHECK(put(r,at(1,1,7.25,(ArgandRgba){9,9,9,255},.5,4,ARGAND_SAMPLE_BRAILLE)) == ARGAND_RESULT_OK);
    CHECK(put(r,at(1,1,3.0004,(ArgandRgba){9,9,9,255},.5,5,ARGAND_SAMPLE_HALF_BLOCK)) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_nearest(r,(ArgandCellPoint){1,1},&found,&depth,&tag) == ARGAND_RESULT_OK && found);
    CHECK(depth == 3072/1024.0 && tag.owner == 5 && tag.sampling == ARGAND_SAMPLE_HALF_BLOCK);
    CHECK(argand_layer_raster_nearest(r,(ArgandCellPoint){4,0},&found,&depth,NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_layer_raster_nearest(r,(ArgandCellPoint){0,0},NULL,&depth,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_layer_raster_destroy(r);
}

/* A replacement cell rule sees every kept fragment and the background. */
static ArgandResult count_rule(void *user, const ArgandLayerResolveCell *cell, ArgandSampledCell *out)
{
    size_t *seen = user;
    for (int k = 0; k < 8; ++k) seen[k] = cell->samples[k].count;
    const ArgandLayerSampleView *s = &cell->samples[0];
    *out = (ArgandSampledCell){.glyph={'0'+(char)s->count,0},.glyph_size=1,.style={.foreground=s->count ? s->fragments[0].color : s->background,.background=s->background},
                               .owner=s->count ? s->fragments[0].tag.owner : 0};
    return ARGAND_RESULT_OK;
}

static ArgandResult failing_rule(void *user, const ArgandLayerResolveCell *cell, ArgandSampledCell *out)
{
    (void)user; (void)cell; (void)out;
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static void custom_resolve(void)
{
    ArgandLayerRaster *r = NULL;
    const ArgandLayerRasterOptions o = {.cells={1,1},.layers=4,.kept_layers=2,.sampling=ARGAND_SAMPLE_BRAILLE};
    CHECK(argand_layer_raster_create(NULL,&o,&r) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_clear(r,(ArgandRgba){9,9,9,255}) == ARGAND_RESULT_OK);
    for (uint32_t k = 0; k < 3; ++k) {
        const ArgandLayerFragment f = at(0,0,1+k,(ArgandRgba){(uint8_t)(10*k),0,0,255},.5,7+k,ARGAND_SAMPLE_BRAILLE);
        CHECK(argand_layer_raster_fragment(r,&f) == ARGAND_RESULT_OK);
    }
    ArgandRgba under;
    CHECK(argand_layer_raster_background(r,(ArgandCellPoint){1,2},(ArgandRgba){1,2,3,255}) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_background_at(r,(ArgandCellPoint){1,2},&under) == ARGAND_RESULT_OK && under.red == 1 && under.blue == 3);
    CHECK(argand_layer_raster_background_at(r,(ArgandCellPoint){2,0},&under) == ARGAND_RESULT_OUT_OF_RANGE);
    size_t seen[8] = {0};
    ArgandSampledCell cell;
    CHECK(argand_layer_raster_cell_with(r,(ArgandCellPoint){0,0},count_rule,seen,&cell) == ARGAND_RESULT_OK);
    CHECK(seen[0] == 2 && seen[1] == 0 && !strcmp(cell.glyph,"2") && cell.owner == 7);
    CHECK(cell.style.background.red == 9 && cell.style.foreground.red == 0);
    ArgandFrame *frame = NULL;
    CHECK(argand_layer_raster_frame_with(r,failing_rule,NULL,NULL,&frame) == ARGAND_RESULT_CALLBACK_FAILED && !frame);
    CHECK(argand_layer_raster_frame_with(r,count_rule,seen,NULL,&frame) == ARGAND_RESULT_OK && frame);
    argand_frame_destroy(frame);
    argand_layer_raster_destroy(r);
}

/* A raster painted by a component lands at its origin, clipped to the
 * component, cell for cell as the raster's own frame. */
static ArgandResult leaf_measure(const void *state, ArgandMeasureContext *m, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state; (void)m;
    *out = (ArgandCellSize){bounds.columns.max,bounds.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult leaf_layout(const void *state, ArgandLayoutContext *l, ArgandCellSize area)
{
    (void)state; (void)l; (void)area;
    return ARGAND_RESULT_OK;
}
static ArgandResult leaf_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)size;
    return argand_layer_raster_paint(state,paint,(ArgandCellPoint){2,1},NULL,NULL);
}

static void painted(void)
{
    ArgandLayerRaster *r = NULL;
    const ArgandLayerRasterOptions o = {.cells={4,2},.sampling=ARGAND_SAMPLE_BRAILLE};
    CHECK(argand_layer_raster_create(NULL,&o,&r) == ARGAND_RESULT_OK);
    CHECK(argand_layer_raster_clear(r,(ArgandRgba){10,20,30,255}) == ARGAND_RESULT_OK);
    for (int k = 0; k < 8*8; k += 3)
        CHECK(put(r,at(k%8,k/8,1+k%5,(ArgandRgba){200,(uint8_t)(k*3),90,255},.75,1+k%3,
                       k%2 ? ARGAND_SAMPLE_BRAILLE : ARGAND_SAMPLE_HALF_BLOCK)) == ARGAND_RESULT_OK);
    ArgandFrame *expected = NULL;
    CHECK(argand_layer_raster_frame(r,NULL,&expected) == ARGAND_RESULT_OK);
    ArgandTree *tree = NULL;
    static const ArgandComponentOps ops = {.measure=leaf_measure,.layout=leaf_layout,.update=NULL,.paint=leaf_paint,.event=NULL,.dispose=NULL};
    ArgandNodeId leaf;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,r,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&leaf) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,3}) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = argand_tree_frame(tree);
    /* Columns 2 to 4 of rows 1 to 2 hold raster cells 0 to 2 of row 0 to 1;
     * raster column 3 falls outside the component. */
    for (int32_t y = 1; y < 3; ++y)
        for (int32_t x = 2; x < 5; ++x) {
            ArgandCellView a, b;
            CHECK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&a) == ARGAND_RESULT_OK);
            CHECK(argand_frame_cell(expected,(ArgandCellPoint){x-2,y-1},&b) == ARGAND_RESULT_OK);
            CHECK(a.glyph.count == b.glyph.count && !memcmp(a.glyph.data,b.glyph.data,a.glyph.count));
            CHECK(rgb(a.style.foreground) == rgb(b.style.foreground) && rgb(a.style.background) == rgb(b.style.background));
        }
    ArgandCellView outside;
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){1,1},&outside) == ARGAND_RESULT_OK && rgb(outside.style.background) != 0x0a141e);
    CHECK(argand_layer_raster_paint(NULL,NULL,(ArgandCellPoint){0,0},NULL,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    argand_frame_destroy(expected);
    argand_layer_raster_destroy(r);
}

static void projection(void)
{
    const ArgandLayerCamera view = {.position={0,0,10},.right={1,0,0},.up={0,1,0},.forward={0,0,-1},.center={8,4},
                              .focal=2,.scale=3,.near_plane=.5,.far_plane=20};
    bool visible = false;
    ArgandPoint p;
    double z;
    CHECK(argand_layer_camera_project(&view,(ArgandVec3){1,2,6},&visible,&p,&z) == ARGAND_RESULT_OK);
    CHECK(visible && p.x == 8.5 && p.y == 3 && z == 4);
    ArgandLayerCamera flat = view;
    flat.orthographic = true;
    CHECK(argand_layer_camera_project(&flat,(ArgandVec3){1,2,6},&visible,&p,&z) == ARGAND_RESULT_OK && p.x == 11 && p.y == -2);
    CHECK(argand_layer_camera_project(&view,(ArgandVec3){0,0,11},&visible,&p,&z) == ARGAND_RESULT_OK && !visible);
}

int main(void)
{
    projection();
    painted();
    custom_resolve();
    ordering();
    ownership();
    geometry();
    nearest();
    if (failures) fprintf(stderr,"%d failures\n",failures);
    return failures != 0;
}
