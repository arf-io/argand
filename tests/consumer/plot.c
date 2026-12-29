#include <argand/plot.h>
#include <argand/property.h>

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"plot line %d: %s\n",__LINE__,#e); exit(EXIT_FAILURE); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)

static const ArgandRgba red = {255,0,0,255}, green = {0,255,0,255};
static const ArgandMountOptions enabled = {.enabled=true};

static void same(ArgandPoint actual, double x, double y)
{
    CHECK(fabs(actual.x-x) < 1e-12 && fabs(actual.y-y) < 1e-12);
}

static void geometry(void)
{
    ArgandPlotViewport view = {.domain={.x={.min=-2,.max=6},.y={.min=1,.max=5}},.cells={{-3,7},{20,8}}};
    ArgandPoint out;
    OK(argand_plot_project(&view,(ArgandPoint){-2,1},&out)); same(out,-3,15);
    OK(argand_plot_project(&view,(ArgandPoint){6,5},&out)); same(out,17,7);
    OK(argand_plot_project(&view,(ArgandPoint){0,4},&out)); same(out,2,9);
    view.equal_units = true;
    OK(argand_plot_project(&view,(ArgandPoint){-2,1},&out)); same(out,-3,13.5);
    OK(argand_plot_project(&view,(ArgandPoint){6,5},&out)); same(out,17,8.5);
    view.cell_aspect = 1;
    OK(argand_plot_project(&view,(ArgandPoint){-2,1},&out)); same(out,-1,15);
    OK(argand_plot_project(&view,(ArgandPoint){6,5},&out)); same(out,15,7);
    view.domain.x = (ArgandPlotDomain){.min=4,.max=4};
    OK(argand_plot_project(&view,(ArgandPoint){4,4},&out)); same(out,7,9);
    CHECK(argand_plot_project(&view,(ArgandPoint){5,4},&out) == ARGAND_RESULT_OUT_OF_RANGE); same(out,7,9);
    view.domain = (ArgandPlotBounds){.x={.min=-DBL_MAX,.max=DBL_MAX},.y={.min=-DBL_MAX,.max=DBL_MAX}};
    OK(argand_plot_project(&view,(ArgandPoint){0,0},&out)); same(out,7,11);
    view.domain = (ArgandPlotBounds){.x={.min=0,.max=0x1p-1073},.y={.min=0,.max=0x1p-1073}};
    view.equal_units = false;
    OK(argand_plot_project(&view,(ArgandPoint){0x1p-1074,0x1p-1074},&out)); same(out,7,11);
    view.cell_aspect = NAN;
    CHECK(argand_plot_project(&view,(ArgandPoint){0,0},&out) == ARGAND_RESULT_INVALID_ARGUMENT); same(out,7,11);

    bool visible = false;
    ArgandPoint a, b;
    const ArgandPlotBounds domain = {.x={.min=-1,.max=1},.y={.min=-2,.max=2}};
    OK(argand_plot_clip_segment(domain,(ArgandPoint){-4,-3},(ArgandPoint){4,1},&visible,&a,&b));
    CHECK(visible); same(a,-1,-1.5); same(b,1,-.5);
    OK(argand_plot_clip_segment(domain,(ArgandPoint){4,1},(ArgandPoint){-4,-3},&visible,&a,&b));
    CHECK(visible); same(a,1,-.5); same(b,-1,-1.5);
    OK(argand_plot_clip_segment(domain,(ArgandPoint){-DBL_MAX,-DBL_MAX},(ArgandPoint){DBL_MAX,DBL_MAX},&visible,&a,&b));
    CHECK(visible); same(a,-1,-1); same(b,1,1);
    OK(argand_plot_clip_segment(domain,(ArgandPoint){-7,3},(ArgandPoint){9,3},&visible,&a,&b));
    CHECK(!visible); same(a,-1,-1); same(b,1,1);
    OK(argand_plot_clip_segment(domain,(ArgandPoint){1,2},(ArgandPoint){4,9},&visible,&a,&b));
    CHECK(visible); same(a,1,2); same(b,1,2);
    const ArgandPlotBounds constant = {.x={.min=1,.max=1},.y={.min=-2,.max=2}};
    OK(argand_plot_clip_segment(constant,(ArgandPoint){-7,0},(ArgandPoint){9,0},&visible,&a,&b));
    CHECK(visible); same(a,1,0); same(b,1,0);
    const ArgandPlotBounds corner = {.x={.min=0,.max=4},.y={.min=0,.max=4}};
    OK(argand_plot_clip_segment(corner,(ArgandPoint){2,-10},(ArgandPoint){-1,5},&visible,&a,&b));
    CHECK(visible && a.x == 0 && a.y == 0 && b.x == 0 && b.y == 0);
    OK(argand_plot_clip_segment(corner,(ArgandPoint){-1,5},(ArgandPoint){2,-10},&visible,&a,&b));
    CHECK(visible && a.x == 0 && a.y == 0 && b.x == 0 && b.y == 0);
    OK(argand_plot_clip_segment(corner,(ArgandPoint){2,nextafter(-10,-INFINITY)},(ArgandPoint){-1,5},&visible,&a,&b));
    CHECK(!visible);
}

static ArgandCellView cell(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView result;
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&result));
    return result;
}

static bool marked(const ArgandTree *tree, int32_t x, int32_t y)
{
    const ArgandCellView view = cell(tree,x,y);
    return view.glyph.count == 1 && view.glyph.data[0] == '#';
}

static ArgandPlotOptions options(ArgandPlotKind kind, const ArgandPlotDatum *data, size_t count)
{
    return (ArgandPlotOptions){.kind=kind,.data=data,.count=count,.auto_x=true,.auto_y=true,
                               .ascii=true,.foreground=red,.sampling=ARGAND_GLYPHS_BRAILLE};
}

static void bars_and_reveal(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    ArgandPlotDatum data[] = {{.point={0,-2},.color={0}},{.point={0,2},.color={0}}};
    ArgandPlotOptions spec = options(ARGAND_PLOT_BARS,data,2);
    spec.reveal = (ArgandPlotReveal){.start_us=10,.duration_us=600,.easing=ARGAND_LINEAR};
    OK(argand_plot_mount(tree,(ArgandNodeId){0},enabled,&spec,&node));
    data[0].point.y = 7;
    const ArgandCellSize size = {8,4};
    OK(argand_tree_publish(tree,size));
    CHECK(!marked(tree,1,3) && !marked(tree,6,0));
    OK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL));
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 10);
    OK(argand_tree_tick(tree,310,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,size));
    CHECK(marked(tree,1,3) && !marked(tree,6,0));
    CHECK(cell(tree,1,3).owner == argand_node_owner(node));
    OK(argand_tree_tick(tree,320,ARGAND_MOTION_REDUCED));
    OK(argand_tree_publish(tree,size));
    CHECK(marked(tree,6,0) && !marked(tree,6,3) && !marked(tree,1,0));
    CHECK(!argand_tree_next_update(tree).scheduled);
    const ArgandFrame *frame = argand_tree_frame(tree);
    spec.data_limit = 1;
    CHECK(argand_plot_set(tree,node,&spec) == ARGAND_RESULT_OUT_OF_RANGE && argand_tree_frame(tree) == frame);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    spec.data_limit = 0;
    spec.reveal.duration_us = 0;
    spec.count = 0;
    OK(argand_plot_set(tree,node,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(!marked(tree,1,3) && !marked(tree,6,0));
    argand_tree_destroy(tree);
}

static void sectors(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    const ArgandPlotDatum data[] = {{.point={0,DBL_MAX},.color={255,0,0,255}},{.point={0,DBL_MAX},.color={0,255,0,255}}};
    ArgandPlotOptions spec = options(ARGAND_PLOT_PIE,data,2);
    spec.sample_colors = true;
    const ArgandCellSize size = {12,6};
    OK(argand_plot_mount(tree,(ArgandNodeId){0},enabled,&spec,&node));
    OK(argand_tree_publish(tree,size));
    CHECK(cell(tree,3,2).style.foreground.green == 255);
    CHECK(cell(tree,8,2).style.foreground.red == 255);
    CHECK(!marked(tree,0,0) && marked(tree,5,2));
    spec.kind = ARGAND_PLOT_DONUT;
    OK(argand_plot_set(tree,node,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(!marked(tree,5,2) && !marked(tree,6,3));
    CHECK(marked(tree,8,2) && marked(tree,2,2));
    spec.kind = ARGAND_PLOT_PIE;
    spec.cell_aspect = 1;
    OK(argand_plot_set(tree,node,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(!marked(tree,2,2) && marked(tree,8,2));
    const ArgandPlotDatum zero[] = {{.point={0,0},.color={0}},{.point={0,0},.color={0}}};
    spec.data = zero;
    OK(argand_plot_set(tree,node,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(!marked(tree,8,2));
    argand_tree_destroy(tree);
}

typedef struct Container { bool clipped; } Container;

static ArgandResult measure_parent(const void *value, ArgandMeasureContext *ctx, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    ArgandNodeId child;
    ArgandResult result = argand_measure_child_at(ctx,0,&child);
    if (result == ARGAND_RESULT_OK) result = argand_measure_child(ctx,child,bounds,out);
    return result;
}

static ArgandResult layout_parent(const void *value, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    const Container *state = value;
    ArgandNodeId child;
    const ArgandResult result = argand_layout_child_at(ctx,0,&child);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect bounds = {{0,0},size};
    return state->clipped ? argand_layout_place_clipped(ctx,child,bounds,0,(ArgandCellRect){{3,1},{5,3}}) :
                            argand_layout_place(ctx,child,bounds,0,NULL);
}

static ArgandResult paint_parent(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)value;
    (void)paint;
    (void)size;
    return ARGAND_RESULT_OK;
}

static void clipped_plot(void)
{
    ArgandTree *tree;
    ArgandNodeId root, chart;
    Container state = {0};
    const ArgandComponentOps ops = {.measure=measure_parent,.layout=layout_parent,.paint=paint_parent};
    OK(argand_tree_create(NULL,&tree));
    OK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,&state,enabled,&root));
    const ArgandPlotDatum data[] = {{.point={-4,-1},.color={0}},{.point={4,1},.color={0}}};
    ArgandPlotOptions spec = options(ARGAND_PLOT_LINE,data,2);
    spec.auto_x = false;
    spec.auto_y = false;
    spec.domain = (ArgandPlotBounds){.x={.min=-2,.max=2},.y={.min=-.5,.max=.5}};
    spec.ascii = false;
    OK(argand_plot_mount(tree,root,enabled,&spec,&chart));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    char baseline[5][10][3] = {0};
    size_t visible = 0;
    for (int32_t y = 0; y < 5; ++y) for (int32_t x = 0; x < 10; ++x) {
        const ArgandCellView view = cell(tree,x,y);
        if (view.glyph.count) {
            CHECK(view.owner == argand_node_owner(chart) && view.glyph.count == 3);
            memcpy(baseline[y][x],view.glyph.data,3);
            ++visible;
        }
    }
    CHECK(visible >= 10);
    state.clipped = true;
    OK(argand_tree_invalidate(tree,root,ARGAND_INVALIDATE_LAYOUT));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    for (int32_t y = 0; y < 5; ++y) for (int32_t x = 0; x < 10; ++x) {
        const ArgandCellView view = cell(tree,x,y);
        if (x >= 3 && x < 8 && y >= 1 && y < 4 && baseline[y][x][0])
            CHECK(view.glyph.count == 3 && !memcmp(view.glyph.data,baseline[y][x],3));
        else CHECK(view.glyph.count == 0);
    }
    state.clipped = false;
    spec.kind = ARGAND_PLOT_EDGES;
    const ArgandPlotDatum pair[] = {{.point={-2,-.5},.color={0}},{.point={-2,.5},.color={0}},{.point={2,-.5},.color={0}},{.point={2,.5},.color={0}}};
    spec.ascii = true;
    spec.data = pair;
    spec.count = 4;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_invalidate(tree,root,ARGAND_INVALIDATE_LAYOUT));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    CHECK(marked(tree,0,2) && marked(tree,9,2) && !marked(tree,5,2));
    const ArgandPlotDatum dots[] = {{.point={0,0},.color={0}},{.point={1,0},.color={0}},{.point={2,0},.color={0}},{.point={3,0},.color={0}}};
    spec = options(ARGAND_PLOT_SCATTER,dots,4);
    spec.sample_stride = SIZE_MAX;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    CHECK(marked(tree,0,2) && marked(tree,9,2) && !marked(tree,3,2) && !marked(tree,6,2));
    ArgandValue ink = {.kind=ARGAND_VALUE_RGBA,.as.rgba=green};
    OK(argand_tree_property_set(tree,(ArgandPropertyRef){.node=chart,.id=ARGAND_PROPERTY_FOREGROUND},ink));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    CHECK(cell(tree,0,2).style.foreground.green == 255);
    argand_tree_destroy(tree);
}

static void digits(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    ArgandDigitsOptions spec = {.value=-12,.fractional_digits=1,.ascii=true,.foreground=green};
    OK(argand_digits_mount(tree,(ArgandNodeId){0},enabled,&spec,&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){14,5}));
    CHECK(marked(tree,1,2) && !marked(tree,1,1));
    CHECK(marked(tree,6,1) && !marked(tree,4,1));
    CHECK(marked(tree,8,4) && !marked(tree,8,3));
    CHECK(marked(tree,10,0) && marked(tree,10,3));
    OK(argand_tree_property_set(tree,(ArgandPropertyRef){.node=node,.id=ARGAND_PROPERTY_VALUE},(ArgandValue){.kind=ARGAND_VALUE_I64,.as.i64=INT64_MIN}));
    OK(argand_tree_publish(tree,(ArgandCellSize){88,5}));
    CHECK(marked(tree,1,2) && marked(tree,4,0) && marked(tree,6,1));
    ArgandValue actual;
    OK(argand_tree_property_get(tree,(ArgandPropertyRef){.node=node,.id=ARGAND_PROPERTY_VALUE},&actual));
    CHECK(actual.kind == ARGAND_VALUE_I64 && actual.as.i64 == INT64_MIN);
    spec.fractional_digits = 19;
    CHECK(argand_digits_set(tree,node,&spec) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
}

/* A cell carries ink if anything was written to it with a visible color. */
static bool inked(const ArgandTree *tree, int32_t x, int32_t y)
{
    const ArgandCellView view = cell(tree,x,y);
    return view.style.foreground.alpha || view.style.background.alpha;
}

/* The columns of a box with ink in them, counted as runs of neighbours. */
static unsigned runs(const ArgandTree *tree, uint32_t columns, uint32_t rows, bool *column_inked)
{
    unsigned count = 0;
    bool previous = false;
    for (uint32_t x = 0; x < columns; ++x) {
        bool now = false;
        for (uint32_t y = 0; y < rows; ++y) now = now || inked(tree,(int32_t)x,(int32_t)y);
        if (column_inked) column_inked[x] = now;
        if (now && !previous) ++count;
        previous = now;
    }
    return count;
}

static unsigned digit_runs(ArgandDigitsOptions spec, uint32_t columns, uint32_t rows)
{
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    spec.foreground = green;
    OK(argand_digits_mount(tree,(ArgandNodeId){0},enabled,&spec,&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){columns,rows}));
    const unsigned count = runs(tree,columns,rows,NULL);
    argand_tree_destroy(tree);
    return count;
}

/* Neighbouring digits sit in their own slots with a clear cell between them,
 * in every sampling mode, and ':' and '.' are drawn in every face. */
static void digit_slots(void)
{
    const ArgandGlyphStyle modes[] = {ARGAND_GLYPHS_BRAILLE,ARGAND_GLYPHS_CELL,ARGAND_GLYPHS_HALF_BLOCK,ARGAND_GLYPHS_HYBRID};
    for (size_t i = 0; i < sizeof modes/sizeof *modes; ++i) {
        for (uint32_t stroke = 1; stroke <= 2; ++stroke) {
            ArgandDigitsOptions spec = {.value=806,.face=ARGAND_DIGITS_SEGMENTS,.sampling=modes[i],.stroke=stroke};
            CHECK(digit_runs(spec,34,5) == 3);
            CHECK(digit_runs(spec,60,9) == 3);
            spec.text = (ArgandByteView){"12:34",5};
            CHECK(digit_runs(spec,40,5) == 5);
            spec.text = (ArgandByteView){"3.14",4};
            CHECK(digit_runs(spec,40,5) == 4);
            spec.text = (ArgandByteView){"-42",3};
            CHECK(digit_runs(spec,30,5) == 3);
        }
    }
    /* Sizes where the digits only just fit: two cells each and a clear cell
     * between them. Below that they are written, one beside the other; filling
     * the box draws nothing there, as it did for a slot under two cells. */
    ArgandDigitsOptions tight = {.value=806,.face=ARGAND_DIGITS_SEGMENTS,.sampling=ARGAND_GLYPHS_BRAILLE,.stroke=1};
    CHECK(digit_runs(tight,8,5) == 3);
    CHECK(digit_runs(tight,7,5) == 1);
    tight.fit = ARGAND_DIGITS_FIT_FILL;
    CHECK(digit_runs(tight,8,5) == 3 && digit_runs(tight,7,5) == 0);
    /* One digit keeps its shape in the middle, and fills its box to the edge when asked. */
    ArgandDigitsOptions single = {.value=7,.face=ARGAND_DIGITS_SEGMENTS,.sampling=ARGAND_GLYPHS_BRAILLE,.stroke=1};
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    single.foreground = green;
    OK(argand_digits_mount(tree,(ArgandNodeId){0},enabled,&single,&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    bool column[10];
    CHECK(runs(tree,10,5,column) == 1 && !column[0] && column[1] && column[8] && !column[9]);
    single.fit = ARGAND_DIGITS_FIT_FILL;
    OK(argand_digits_set(tree,node,&single));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    CHECK(runs(tree,10,5,column) == 1 && column[0] && column[9]);
    argand_tree_destroy(tree);

    /* The strokes face: ':' is two cells in a column of its own, '.' one on the
     * bottom row. */
    ArgandDigitsOptions strokes = {.text={"1:.",3},.ascii=true,.foreground=green};
    OK(argand_tree_create(NULL,&tree));
    OK(argand_digits_mount(tree,(ArgandNodeId){0},enabled,&strokes,&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){12,5}));
    CHECK(marked(tree,2,1) && !marked(tree,2,2) && marked(tree,2,3) && !marked(tree,0,2));
    CHECK(marked(tree,4,1) && !marked(tree,4,2) && marked(tree,4,3) && !marked(tree,4,0) && !marked(tree,4,4));
    CHECK(marked(tree,6,4) && !marked(tree,6,3) && !marked(tree,6,1));
    argand_tree_destroy(tree);

    /* The blocks face: ':' is two half blocks and '.' one, in the second column of a slot. */
    ArgandDigitsOptions blocks = {.text={":.",2},.face=ARGAND_DIGITS_BLOCKS,.foreground=green};
    OK(argand_tree_create(NULL,&tree));
    OK(argand_digits_mount(tree,(ArgandNodeId){0},enabled,&blocks,&node));
    OK(argand_tree_publish(tree,(ArgandCellSize){10,5}));
    CHECK(inked(tree,1,1) && inked(tree,1,3) && !inked(tree,1,0) && !inked(tree,1,2) && !inked(tree,1,4));
    CHECK(inked(tree,6,4) && !inked(tree,6,3) && !inked(tree,6,1));
    argand_tree_destroy(tree);
}

static void line_ink(void)
{
    ArgandTree *tree;
    ArgandNodeId chart;
    OK(argand_tree_create(NULL,&tree));
    ArgandPlotDatum data[] = {{.point={0,0},.color={0,0,255,255}},{.point={1,0},.color={0,255,0,0}}};
    ArgandPlotOptions spec = options(ARGAND_PLOT_LINE,data,2);
    spec.sample_colors = true;
    const ArgandCellSize size = {4,2};
    OK(argand_plot_mount(tree,(ArgandNodeId){0},enabled,&spec,&chart));
    OK(argand_tree_publish(tree,size));
    CHECK(!marked(tree,0,1) && !marked(tree,3,1));
    data[1].color.alpha = 128;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,size));
    const ArgandRgba first = cell(tree,0,1).style.foreground;
    const ArgandRgba last = cell(tree,3,1).style.foreground;
    CHECK(first.green == 255 && first.blue == 0 && first.alpha == 128);
    CHECK(last.green == 255 && last.blue == 0 && last.alpha == 128);
    spec.count = 1;
    OK(argand_plot_set(tree,chart,&spec));
    OK(argand_tree_publish(tree,size));
    CHECK(marked(tree,2,1) && cell(tree,2,1).style.foreground.blue == 255);
    argand_tree_destroy(tree);
}

int main(void)
{
    geometry();
    bars_and_reveal();
    sectors();
    clipped_plot();
    line_ink();
    digits();
    digit_slots();
    return EXIT_SUCCESS;
}
