/* Charts drawn over what is beneath them: the block cell rule, glyph
 * flattening, the beneath ground and ink alpha, per-datum ink, horizontal
 * bars and the digits wipe. */
#include <argand/plot.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"plot_ground line %d: %s\n",__LINE__,#e); exit(EXIT_FAILURE); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)

static const ArgandRgba red = {255,0,0,255}, green = {0,255,0,255}, blue = {0,0,255,255};
static const ArgandRgba white = {255,255,255,255}, black = {0,0,0,255};
static const ArgandMountOptions enabled = {.enabled=true};

static bool rgb(ArgandRgba c, int r, int g, int b) { return c.red == r && c.green == g && c.blue == b; }

static bool glyph(ArgandCellView view, const char *utf8)
{
    return view.glyph.count == strlen(utf8) && !memcmp(view.glyph.data,utf8,view.glyph.count);
}

static void block_rule(void)
{
    ArgandCellSamples samples = {0};
    for (unsigned i = 0; i < 8; ++i) samples.pixels[i].color = samples.background[i] = blue;
    samples.pixels[0] = (ArgandCanvasPixel){.color=red,.covered=true};
    samples.pixels[3] = (ArgandCanvasPixel){.color=green,.covered=true};
    ArgandSampledCell cell;
    const ArgandSampleOptions options = {.mode=ARGAND_GLYPHS_CELL,.average=ARGAND_AVERAGE_SRGB};
    OK(argand_cell_sample_rule(&samples,options,ARGAND_CELL_RULE_MEAN,&cell));
    CHECK(!strcmp(cell.glyph," ") && rgb(cell.style.background,32,32,191));
    OK(argand_cell_sample_with(&samples,options,&cell));
    CHECK(!strcmp(cell.glyph," "));
    OK(argand_cell_sample_rule(&samples,options,ARGAND_CELL_RULE_BLOCK,&cell));
    CHECK(!strcmp(cell.glyph,"\xe2\x96\x88") && rgb(cell.style.foreground,128,128,0) &&
          rgb(cell.style.background,0,0,255));
    /* The rule is for cell sampling of covered tiles only. */
    OK(argand_cell_sample_rule(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_SRGB},ARGAND_CELL_RULE_BLOCK,&cell));
    CHECK(!strcmp(cell.glyph,"\xe2\xa0\x91"));
    samples.pixels[0].covered = samples.pixels[3].covered = false;
    OK(argand_cell_sample_rule(&samples,options,ARGAND_CELL_RULE_BLOCK,&cell));
    CHECK(!strcmp(cell.glyph," "));
    CHECK(argand_cell_sample_rule(&samples,options,(ArgandCellRule)2,&cell) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static ArgandGlyphInk everything(void *user, ArgandByteView glyph)
{
    (void)user; (void)glyph;
    return (ArgandGlyphInk){.coverage=1,.tint=false,.decorative=false};
}

static void flatten(void)
{
    const ArgandCellStyle style = {.foreground=white,.background=black};
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){"\xe2\xa1\x87",3},style,NULL),128,128,128));  /* four of eight dots */
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){"\xe2\x96\x80",3},style,NULL),128,128,128));
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){"\xe2\x96\x88",3},style,NULL),255,255,255));
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){"A",1},style,NULL),0,0,0));
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){0},style,NULL),0,0,0));
    const ArgandMixRules all = {.classify=everything};
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){"A",1},style,&all),255,255,255));
    const ArgandMixRules permille = {.rounding=ARGAND_MIX_TRUNCATE_PERMILLE};
    CHECK(rgb(argand_glyph_flatten((ArgandByteView){"\xe2\x96\x80",3},(ArgandCellStyle){.foreground={3,3,3,255},.background={0,0,0,255}},&permille),1,1,1));
}

/* A screen of upper half blocks, white over black, beneath one child. */
static ArgandResult measure_under(const void *value, ArgandMeasureContext *ctx, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    ArgandNodeId child;
    ArgandResult result = argand_measure_child_at(ctx,0,&child);
    if (result == ARGAND_RESULT_OK) result = argand_measure_child(ctx,child,bounds,out);
    return result;
}

static ArgandResult layout_under(const void *value, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    (void)value;
    ArgandNodeId child;
    const ArgandResult result = argand_layout_child_at(ctx,0,&child);
    return result != ARGAND_RESULT_OK ? result : argand_layout_place(ctx,child,(ArgandCellRect){{0,0},size},0,NULL);
}

static ArgandResult paint_under(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)value;
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandResult result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                                           (ArgandByteView){"\xe2\x96\x80",3},1,(ArgandCellStyle){.foreground=white,.background=black});
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

static ArgandCellView cell(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view));
    return view;
}

static ArgandTree *under(ArgandNodeId *root)
{
    static const ArgandComponentOps ops = {.measure=measure_under,.layout=layout_under,.paint=paint_under};
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,NULL,enabled,root));
    return tree;
}

/* Horizontal bars over the half-block screen; a zero second bar leaves
 * the lower row to the screen. */
static ArgandPlotOptions meter(const ArgandPlotDatum *data)
{
    return (ArgandPlotOptions){.kind=ARGAND_PLOT_BARS,.data=data,.count=2,.domain={.x={.min=0,.max=1},.y={.min=0,.max=1}},.foreground=red,
                               .background=blue,.sampling=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_SRGB,
                               .bar_fill=1,.bar_snap=true,.bar_horizontal=true,
                               .ground={.kind=ARGAND_PLOT_GROUND_BENEATH}};
}

static void beneath(void)
{
    ArgandNodeId root, chart;
    ArgandTree *tree = under(&root);
    const ArgandPlotDatum data[] = {{.point={0,.375},.color={0}},{.point={1,0},.color={0}}};
    ArgandPlotOptions spec = meter(data);
    OK(argand_plot_mount(tree,root,enabled,&spec,&chart));
    const ArgandCellSize size = {4,2};
    OK(argand_tree_publish(tree,size));
    /* Three of eight sample columns: one full cell and a left column, on the
     * top row only. Lit braille sits on the flattened half block. */
    CHECK(glyph(cell(tree,0,0),"\xe2\xa3\xbf") && rgb(cell(tree,0,0).style.foreground,255,0,0) &&
          rgb(cell(tree,0,0).style.background,128,128,128));
    CHECK(glyph(cell(tree,1,0),"\xe2\xa1\x87") && rgb(cell(tree,1,0).style.background,128,128,128));
    /* Unlit cells keep what is beneath: nothing is filled. */
    CHECK(glyph(cell(tree,2,0),"\xe2\x96\x80") && rgb(cell(tree,2,0).style.foreground,255,255,255) &&
          rgb(cell(tree,2,0).style.background,0,0,0));
    CHECK(glyph(cell(tree,0,1),"\xe2\x96\x80"));
    /* Half blocks average the ground into uncovered samples. */
    spec.sampling = ARGAND_GLYPHS_HALF_BLOCK;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(glyph(cell(tree,0,0),"\xe2\x96\x80") && rgb(cell(tree,0,0).style.foreground,255,0,0) &&
          rgb(cell(tree,0,0).style.background,255,0,0));
    CHECK(rgb(cell(tree,1,0).style.foreground,192,64,64) && rgb(cell(tree,1,0).style.background,192,64,64));
    /* Cell sampling with the block rule: a partly lit cell is a full block of its ink. */
    spec.sampling = ARGAND_GLYPHS_CELL;
    spec.cell_rule = ARGAND_CELL_RULE_BLOCK;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(glyph(cell(tree,1,0),"\xe2\x96\x88") && rgb(cell(tree,1,0).style.foreground,255,0,0) &&
          rgb(cell(tree,1,0).style.background,128,128,128));
    /* Ink alpha mixes the ink over the ground. */
    spec.sampling = ARGAND_GLYPHS_BRAILLE;
    spec.ground.ink_alpha = .5;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(rgb(cell(tree,0,0).style.foreground,192,64,64));
    /* The stock ground fills the box and uses inks as given. */
    spec.ground = (ArgandPlotGround){0};
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(rgb(cell(tree,0,0).style.foreground,255,0,0) && rgb(cell(tree,0,0).style.background,0,0,255));
    CHECK(rgb(cell(tree,2,0).style.background,0,0,255));
    spec.ground.ink_alpha = 2;
    CHECK(argand_plot_set(tree,chart,&spec) == ARGAND_RESULT_INVALID_ARGUMENT);
    spec.ground = (ArgandPlotGround){.kind=(ArgandPlotGroundKind)2};
    CHECK(argand_plot_set(tree,chart,&spec) == ARGAND_RESULT_INVALID_ARGUMENT);
    spec.ground = (ArgandPlotGround){0};
    spec.cell_rule = (ArgandCellRule)5;
    CHECK(argand_plot_set(tree,chart,&spec) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

typedef struct Seen { double value[4]; double progress; size_t calls; } Seen;

static ArgandResult brighten(void *user, const ArgandPlotInkAt *at, ArgandRgba *color)
{
    Seen *seen = user;
    seen->value[at->index] = at->point.y;
    seen->progress = at->progress;
    ++seen->calls;
    color->green = (uint8_t)(at->point.y * 200);
    return ARGAND_RESULT_OK;
}

static ArgandResult refuse(void *user, const ArgandPlotInkAt *at, ArgandRgba *color)
{
    (void)user; (void)at; (void)color;
    return ARGAND_RESULT_CALLBACK_FAILED;
}

static void ink(void)
{
    ArgandTree *tree;
    ArgandNodeId chart;
    OK(argand_tree_create(NULL,&tree));
    const ArgandPlotDatum data[] = {{.point={0,1},.color={0}},{.point={1,.5},.color={0}}};
    Seen seen = {0};
    ArgandPlotOptions spec = {.kind=ARGAND_PLOT_BARS,.data=data,.count=2,.domain={.x={.min=0,.max=1},.y={.min=0,.max=1}},.foreground=red,
                              .sampling=ARGAND_GLYPHS_BRAILLE,.reveal={.start_us=0,.duration_us=1000,.easing=ARGAND_LINEAR,.style=ARGAND_PLOT_REVEAL_GROW},
                              .ink={.color=brighten,.user=&seen,.repaint_us=0}};
    OK(argand_plot_mount(tree,(ArgandNodeId){0},enabled,&spec,&chart));
    OK(argand_tree_tick(tree,500,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,2}));
    /* Bars are asked for at their revealed height. */
    CHECK(seen.calls == 2 && seen.value[0] == .5 && seen.value[1] == .25 && seen.progress == .5);
    CHECK(cell(tree,0,1).style.foreground.green == 100);
    OK(argand_tree_tick(tree,1000,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,2}));
    CHECK(seen.value[0] == 1 && cell(tree,0,0).style.foreground.green == 200);
    /* A cadence keeps the chart repainting after its reveal. */
    CHECK(!argand_tree_next_update(tree).scheduled);
    spec.ink.repaint_us = 40000;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_tick(tree,2000,ARGAND_MOTION_FULL));
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 42000);
    spec.ink.color = refuse;
    OK(argand_plot_set(tree,chart,&spec));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_CALLBACK_FAILED);
    argand_tree_destroy(tree);
}

static void horizontal(void)
{
    ArgandTree *tree;
    ArgandNodeId chart;
    OK(argand_tree_create(NULL,&tree));
    const ArgandPlotDatum data[] = {{.point={0,1},.color={0}},{.point={1,.5},.color={0}}};
    ArgandPlotOptions spec = {.kind=ARGAND_PLOT_BARS,.data=data,.count=2,.domain={.x={.min=0,.max=1},.y={.min=0,.max=1}},.foreground=red,
                              .sampling=ARGAND_GLYPHS_BRAILLE,.bar_fill=1,.bar_snap=true,.bar_horizontal=true,
                              .reveal={.start_us=0,.duration_us=1000,.easing=ARGAND_LINEAR,.style=ARGAND_PLOT_REVEAL_GROW}};
    OK(argand_plot_mount(tree,(ArgandNodeId){0},enabled,&spec,&chart));
    /* Two slots of four sample rows, growing from the left. */
    OK(argand_tree_tick(tree,500,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,2}));
    CHECK(glyph(cell(tree,1,0),"\xe2\xa3\xbf") && !cell(tree,2,0).glyph.count && glyph(cell(tree,0,1),"\xe2\xa3\xbf") &&
          !cell(tree,1,1).glyph.count);
    /* Settled: the first bar spans the row, the second half of it. */
    OK(argand_tree_tick(tree,1000,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,2}));
    CHECK(glyph(cell(tree,3,0),"\xe2\xa3\xbf") && glyph(cell(tree,1,1),"\xe2\xa3\xbf") && !cell(tree,2,1).glyph.count);
    /* A gap trims the slot's trailing sample rows. */
    spec.bar_gap = 2;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_tick(tree,1000,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,(ArgandCellSize){4,2}));
    CHECK(glyph(cell(tree,0,0),"\xe2\xa0\x9b"));
    argand_tree_destroy(tree);
}

/* A paint whose red follows x and green follows y, in cells. */
static ArgandResult gradient(void *user, ArgandPaintSample at, double index, ArgandColor *out)
{
    (void)user;
    if (index != 3) return ARGAND_RESULT_CALLBACK_FAILED;
    *out = argand_color_from_rgba((ArgandRgba){(uint8_t)(int)(at.x * 100),(uint8_t)(int)(at.y * 200),0,255});
    return ARGAND_RESULT_OK;
}

static void sample_paint(void)
{
    ArgandTree *tree;
    ArgandNodeId chart;
    OK(argand_tree_create(NULL,&tree));
    const ArgandPaint paint = {.kind=ARGAND_PAINT_SAMPLER,.content.sampler={.sample=gradient,.user=NULL},.opacity=1};
    const ArgandPlotDatum data[] = {{.point={0,.25},.color={0}}};
    ArgandPlotOptions spec = {.kind=ARGAND_PLOT_BARS,.data=data,.count=1,.domain={.x={.min=0,.max=1},.y={.min=0,.max=1}},.foreground=red,
                              .sampling=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_SRGB,.bar_fill=1,.bar_snap=true,
                              .bar_horizontal=true,.sample_paint={.paint=&paint,.origin={0,0},.index=3,.conversion={0},.repaint_us=0}};
    OK(argand_plot_mount(tree,(ArgandNodeId){0},enabled,&spec,&chart));
    OK(argand_tree_publish(tree,(ArgandCellSize){2,1}));
    /* The left sample column: centers at x 0.25 and y 0.125, 0.375, 0.625, 0.875. */
    CHECK(glyph(cell(tree,0,0),"\xe2\xa1\x87") && rgb(cell(tree,0,0).style.foreground,25,100,0));
    /* The origin places the node in the paint's space. */
    spec.sample_paint.origin = (ArgandPoint){1,0};
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,(ArgandCellSize){2,1}));
    CHECK(rgb(cell(tree,0,0).style.foreground,125,100,0));
    /* An animated paint repaints on its cadence. */
    spec.sample_paint.repaint_us = 30000;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_tick(tree,1000,ARGAND_MOTION_FULL));
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 31000);
    spec.sample_paint.index = 1;
    OK(argand_plot_set(tree,chart,&spec));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_CALLBACK_FAILED);
    argand_tree_destroy(tree);
    /* Digits take the same paint. */
    OK(argand_tree_create(NULL,&tree));
    ArgandNodeId node;
    const ArgandDigitsOptions digits = {.value=88,.foreground=red,.face=ARGAND_DIGITS_SEGMENTS,.sampling=ARGAND_GLYPHS_BRAILLE,
                                        .average=ARGAND_AVERAGE_SRGB,.sample_paint={.paint=&paint,.origin={0,0},.index=3,.conversion={0},.repaint_us=0}};
    OK(argand_digits_mount(tree,(ArgandNodeId){0},enabled,&digits,&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){8,4}));
    /* The top stroke of the left digit, cell (1, 0): samples at x 1.25 and 1.75, y 0.125 and 0.375. */
    CHECK(rgb(cell(tree,1,0).style.foreground,150,50,0));
    argand_tree_destroy(tree);
}

static void digits_wipe(void)
{
    ArgandNodeId root, node;
    ArgandTree *tree = under(&root);
    ArgandDigitsOptions spec = {.value=88,.foreground=red,.background=blue,.face=ARGAND_DIGITS_SEGMENTS,
                                .sampling=ARGAND_GLYPHS_BRAILLE,.reveal={.start_us=100,.duration_us=1000,.easing=ARGAND_LINEAR,.style=ARGAND_PLOT_REVEAL_WIPE},
                                .ground={.kind=ARGAND_PLOT_GROUND_BENEATH}};
    OK(argand_digits_mount(tree,root,enabled,&spec,&node));
    const ArgandCellSize size = {8,4};
    OK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    /* Before the reveal nothing is drawn and nothing is filled. */
    for (int32_t x = 0; x < 8; ++x) CHECK(glyph(cell(tree,x,0),"\xe2\x96\x80"));
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 100);
    OK(argand_tree_tick(tree,600,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    /* Half revealed: the first digit's top stroke is lit, the second's is not. */
    CHECK(cell(tree,1,0).glyph.count == 3 && !glyph(cell(tree,1,0),"\xe2\x96\x80") &&
          rgb(cell(tree,1,0).style.background,128,128,128));
    CHECK(glyph(cell(tree,5,0),"\xe2\x96\x80"));
    CHECK(argand_tree_next_update(tree).scheduled);
    OK(argand_tree_tick(tree,1100,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    CHECK(!glyph(cell(tree,5,0),"\xe2\x96\x80"));
    /* Ink alpha and the block rule apply to digits too. */
    spec.ground.ink_alpha = .5;
    spec.sampling = ARGAND_GLYPHS_CELL;
    spec.cell_rule = ARGAND_CELL_RULE_BLOCK;
    OK(argand_digits_set(tree,node,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(glyph(cell(tree,1,0),"\xe2\x96\x88") && rgb(cell(tree,1,0).style.foreground,192,64,64));
    spec.reveal.easing = (ArgandEasing)999;
    CHECK(argand_digits_set(tree,node,&spec) == ARGAND_RESULT_INVALID_ARGUMENT);
    spec.reveal.easing = ARGAND_LINEAR;
    spec.reveal.start_us = UINT64_MAX;
    CHECK(argand_digits_set(tree,node,&spec) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

int main(void)
{
    block_rule();
    flatten();
    beneath();
    ink();
    horizontal();
    digits_wipe();
    sample_paint();
    return EXIT_SUCCESS;
}
