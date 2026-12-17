#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/notification.h>
#include <argand/plot.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"stage consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandNodeId root;
static const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandRgba backdrop = {10,20,30,255};

static ArgandCellView cell(ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static void glyph(ArgandTree *tree, int32_t x, int32_t y, const char *expected)
{
    const ArgandByteView actual = cell(tree,x,y).glyph;
    const size_t count = strlen(expected);
    if (actual.count != count || (count && memcmp(actual.data,expected,count))) {
        fprintf(stderr,"cell (%d,%d): expected '%s', got '%.*s'\n",
                x,y,expected,(int)actual.count,actual.data ? actual.data : "");
        exit(EXIT_FAILURE);
    }
}

static bool same(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

/* A fixed-size placement at x, y inside a stack. */
static ArgandNodeId place(ArgandTree *tree, ArgandNodeId parent, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    const ArgandBoxLayout layout = {.kind=ARGAND_BOX_LAYOUT_STACK,.padding={.left=x,.top=y,.right=0,.bottom=0},
                                    .fallback={.columns={.min=w,.max=w,.bounded=true},.rows={.min=h,.max=h,.bounded=true},.grow_columns=false,.grow_rows=false}};
    ArgandNodeId node;
    CHECK(argand_box_layout_mount(tree,parent,display,&layout,&node) == ARGAND_RESULT_OK);
    return node;
}

static ArgandNodeId screen(ArgandTree *tree, uint32_t w, uint32_t h)
{
    ArgandNodeId panel;
    CHECK(argand_panel_mount(tree,root,display,&(ArgandPanelOptions){.fill=backdrop},&panel) == ARGAND_RESULT_OK);
    return place(tree,panel,0,0,w,h);
}

static ArgandNodeId text(ArgandTree *tree, ArgandNodeId parent, const char *bytes, ArgandRgba ink)
{
    const ArgandLabelOptions options = {.text={bytes,strlen(bytes)},.style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_ONE},.wrap=ARGAND_WRAP_CLUSTER,
        .align=ARGAND_ALIGN_START,.direction=ARGAND_DIRECTION_LTR,.tab_stop=4,.ellipsis=false,.color={.foreground=ink,.background={0}}}};
    ArgandNodeId node;
    CHECK(argand_label_mount(tree,parent,display,&options,&node) == ARGAND_RESULT_OK);
    return node;
}

typedef struct Blend {
    unsigned glyphs, fills, sequences[8];
    ArgandPaintBlend seen[8];
    char under[8];
} Blend;

static ArgandResult note_sequence(void *user, ArgandPaintCell *cell, bool *keep)
{
    Blend *b = user;
    (void)keep;
    if (b->glyphs < 8) b->sequences[b->glyphs] = cell->sequence;
    return ARGAND_RESULT_OK;
}

/* Record each offered cell, then decide it: 'a' becomes 'X', a fill clears
 * the cell at column 0 and recolors the rest, and colors are stored as given. */
static ArgandResult decide(void *user, ArgandPaintBlend *cell)
{
    Blend *b = user;
    const unsigned at = b->glyphs + b->fills;
    if (at < 8) {
        b->seen[at] = *cell;
        b->under[at] = cell->beneath_glyph.count ? cell->beneath_glyph.data[0] : 0;
    }
    if (cell->fill) {
        ++b->fills;
        if (cell->lead.x == 0) cell->glyph = (ArgandByteView){0};
        cell->style.foreground = (ArgandRgba){7,7,7,99};
        return ARGAND_RESULT_OK;
    }
    ++b->glyphs;
    if (cell->glyph.count == 1 && cell->glyph.data[0] == 'a') cell->glyph = (ArgandByteView){"X",1};
    cell->style.foreground.red = (uint8_t)(cell->beneath.background.red + 1);
    cell->style.foreground.alpha = 128;
    cell->style.background = (ArgandRgba){1,2,3,255};
    return ARGAND_RESULT_OK;
}

static void compositor(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,4,2);
    const ArgandNodeId label = text(tree,place(tree,stage,0,0,4,2),"ab\nc",(ArgandRgba){200,200,200,255});
    Blend b = {0};
    ArgandPaintHook hook = {.glyph=note_sequence,.blend=decide,.user=&b};
    CHECK(argand_tree_set_paint_hook(tree,label,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    /* Every glyph is offered with the cell beneath, in order, and stored exactly. */
    CHECK(b.glyphs == 3 && !b.fills);
    CHECK(b.sequences[0] == 0 && b.sequences[1] == 1 && b.sequences[2] == 2);
    CHECK(!b.seen[0].fill && !b.seen[0].beneath_glyph.count && same(b.seen[0].beneath.background,backdrop));
    CHECK(b.seen[2].lead.x == 0 && b.seen[2].lead.y == 1);
    glyph(tree,0,0,"X");
    glyph(tree,1,0,"b");
    glyph(tree,0,1,"c");
    CHECK(same(cell(tree,0,0).style.foreground,(ArgandRgba){11,200,200,128}));
    CHECK(same(cell(tree,1,0).style.background,(ArgandRgba){1,2,3,255}));
    CHECK(same(cell(tree,3,0).style.background,backdrop));

    /* A fill over the label is offered per cell with the glyph beneath. */
    ArgandNodeId cover;
    CHECK(argand_panel_mount(tree,place(tree,stage,0,0,2,1),display,&(ArgandPanelOptions){.fill={90,0,0,255}},&cover) ==
          ARGAND_RESULT_OK);
    Blend f = {0};
    const ArgandPaintHook fills = {.blend=decide,.user=&f};
    CHECK(argand_tree_set_paint_hook(tree,label,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_paint_hook(tree,cover,&fills) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    CHECK(f.fills == 2 && !f.glyphs);
    CHECK(f.seen[0].fill && f.under[0] == 'a' && f.under[1] == 'b');
    CHECK(f.seen[1].glyph.count == 1 && same(f.seen[1].style.background,(ArgandRgba){90,0,0,255}));
    CHECK(same(f.seen[1].style.foreground,(ArgandRgba){200,200,200,255}));
    glyph(tree,0,0,"");
    glyph(tree,1,0,"b");
    CHECK(same(cell(tree,1,0).style.foreground,(ArgandRgba){7,7,7,99}));
    CHECK(same(cell(tree,0,0).style.background,(ArgandRgba){90,0,0,255}));

    /* A transparent fill offers nothing. */
    CHECK(argand_panel_set(tree,cover,&(ArgandPanelOptions){.fill={90,0,0,0}}) == ARGAND_RESULT_OK);
    f = (Blend){0};
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    CHECK(!f.fills && !f.glyphs);
    glyph(tree,0,0,"a");
    argand_tree_destroy(tree);
    puts("compositor: cells beneath, glyph order, exact storage, per-cell fills, transparent fills");
}

static void newest_average(void)
{
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){2,4},&canvas) == ARGAND_RESULT_OK);
    const ArgandRgba red = {255,0,0,255}, green = {0,255,0,255}, blue = {0,0,255,255};
    CHECK(argand_canvas_point(canvas,(ArgandCellPoint){0,0},(ArgandCanvasInk){.color=red}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_point(canvas,(ArgandCellPoint){1,3},(ArgandCanvasInk){.color=green}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_point(canvas,(ArgandCellPoint){0,0},(ArgandCanvasInk){.color=blue}) == ARGAND_RESULT_OK);
    ArgandCanvasPixel pixel;
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){0,0},&pixel) == ARGAND_RESULT_OK && pixel.stamp == 3);
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){1,3},&pixel) == ARGAND_RESULT_OK && pixel.stamp == 2);
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){1,0},&pixel) == ARGAND_RESULT_OK && !pixel.stamp);
    ArgandSampledCell newest, last;
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){0,0},(ArgandCanvasRender){.sample={.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_NEWEST}},
                             &newest) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_cell(canvas,(ArgandCellPoint){0,0},(ArgandCanvasRender){.sample={.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_LAST}},
                             &last) == ARGAND_RESULT_OK);
    CHECK(same(newest.style.foreground,blue) && same(last.style.foreground,green));
    CHECK(!strcmp(newest.glyph,"⢁"));
    CHECK(argand_canvas_clear(canvas,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){0,0},&pixel) == ARGAND_RESULT_OK && !pixel.stamp);
    CHECK(argand_canvas_point(canvas,(ArgandCellPoint){1,1},(ArgandCanvasInk){.color=red}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){1,1},&pixel) == ARGAND_RESULT_OK && pixel.stamp == 1);
    const ArgandCellSamples unstamped = {.pixels={{.color=red,.covered=true},{.color=green,.covered=true}}};
    CHECK(argand_cell_sample_with(&unstamped,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_NEWEST},&newest) ==
          ARGAND_RESULT_OK && same(newest.style.foreground,green));
    CHECK(argand_cell_sample_with(&unstamped,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=(ArgandSampleAverage)8},&newest) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    argand_canvas_destroy(canvas);
    puts("newest average: write stamps, the latest stroke wins, clear resets, unstamped falls back");
}

static bool lit(const ArgandCanvas *canvas, int32_t x, int32_t y)
{
    ArgandCanvasPixel pixel;
    CHECK(argand_canvas_pixel(canvas,(ArgandCellPoint){x,y},&pixel) == ARGAND_RESULT_OK);
    return pixel.covered;
}

static void line_rules(void)
{
    const ArgandCanvasInk ink = {.color={255,255,255,255}};
    ArgandCanvas *rounded, *stepped, *cut;
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){4,4},&rounded) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){4,4},&stepped) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_create(NULL,(ArgandCellSize){4,4},&cut) == ARGAND_RESULT_OK);
    /* A tie traversed right to left: rounding works from the lower end, stepping from the start. */
    CHECK(argand_canvas_line_with(rounded,(ArgandCellPoint){2,0},(ArgandCellPoint){0,1},ink,ARGAND_LINE_ROUNDED) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_line_with(stepped,(ArgandCellPoint){2,0},(ArgandCellPoint){0,1},ink,ARGAND_LINE_BRESENHAM) == ARGAND_RESULT_OK);
    CHECK(lit(rounded,1,0) && !lit(rounded,1,1) && lit(rounded,0,1) && lit(rounded,2,0));
    CHECK(lit(stepped,1,1) && !lit(stepped,1,0) && lit(stepped,0,1) && lit(stepped,2,0));
    /* Cut at x = 0 to (0, 6/7 -> 0) and at x = 3 to (3, 9/5 -> 1), then stepped. */
    CHECK(argand_canvas_line_with(cut,(ArgandCellPoint){-2,0},(ArgandCellPoint){5,3},ink,ARGAND_LINE_CUT_BRESENHAM) == ARGAND_RESULT_OK);
    CHECK(lit(cut,0,0) && lit(cut,1,0) && lit(cut,2,1) && lit(cut,3,1) && !lit(cut,0,1) && !lit(cut,3,2));
    CHECK(argand_canvas_clear(stepped,(ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_line_with(stepped,(ArgandCellPoint){-2,0},(ArgandCellPoint){5,3},ink,ARGAND_LINE_BRESENHAM) == ARGAND_RESULT_OK);
    CHECK(lit(stepped,0,1) && !lit(stepped,0,0));
    CHECK(argand_canvas_line_with(cut,(ArgandCellPoint){-4,-4},(ArgandCellPoint){-1,-1},ink,ARGAND_LINE_CUT_BRESENHAM) == ARGAND_RESULT_OK);
    CHECK(argand_canvas_line_with(cut,(ArgandCellPoint){0,0},(ArgandCellPoint){1,1},ink,(ArgandLineRule)9) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    argand_canvas_destroy(rounded);
    argand_canvas_destroy(stepped);
    argand_canvas_destroy(cut);
    puts("line rules: rounded, Bresenham from the first endpoint, cut to the canvas before stepping");
}

typedef struct Turn { double value; unsigned calls; bool fractional; } Turn;

static ArgandResult fixed_turn(void *user, ArgandPoint offset, double *turn)
{
    Turn *t = user;
    ++t->calls;
    if (offset.x != (double)(int64_t)offset.x || offset.y != (double)(int64_t)offset.y) t->fractional = true;
    *turn = t->value;
    return ARGAND_RESULT_OK;
}

static void placed_pie(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,3,3);
    const ArgandRgba a = {200,10,10,255}, b = {10,200,10,255};
    const ArgandPlotDatum data[] = {{.point={0,1},.color=a},{.point={1,1},.color=b}};
    Turn turn = {.25,0,false};
    ArgandPlotOptions options = {.kind=ARGAND_PLOT_PIE,.data=data,.count=2,.sample_colors=true,.sampling=ARGAND_GLYPHS_BRAILLE,
                                 .average=ARGAND_AVERAGE_LAST,.radius=1.2,.center={1.25,1.125},
                                 .turn=fixed_turn,.turn_user=&turn};
    ArgandNodeId pie;
    CHECK(argand_plot_mount(tree,place(tree,stage,0,0,3,3),display,&options,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,3}) == ARGAND_RESULT_OK);
    /* Five samples within 1.2 of sample (2, 4): the center, left, right, above and below. */
    glyph(tree,1,1,"⠋");
    glyph(tree,0,1,"⠈");
    glyph(tree,1,0,"⡀");
    glyph(tree,0,0,"");
    glyph(tree,2,1,"");
    CHECK(turn.calls == 5 && !turn.fractional);
    CHECK(same(cell(tree,1,1).style.foreground,a));
    turn = (Turn){.75,0,false};
    CHECK(argand_plot_set(tree,pie,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,3}) == ARGAND_RESULT_OK);
    CHECK(same(cell(tree,1,1).style.foreground,b));
    /* An inset of 0.3 sample columns on a radius of 1.2 leaves 0.9: only the center. */
    options.rim_inset = .3;
    CHECK(argand_plot_set(tree,pie,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,3}) == ARGAND_RESULT_OK);
    glyph(tree,1,1,"⠁");
    glyph(tree,0,1,"");
    glyph(tree,1,0,"");
    options.rim_inset = .1;
    CHECK(argand_plot_set(tree,pie,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,3}) == ARGAND_RESULT_OK);
    glyph(tree,1,1,"⠋");
    options.rim_inset = 0;
    /* A turn outside [0, 1) fails the frame and keeps the last one. */
    turn = (Turn){1,0,false};
    CHECK(argand_plot_set(tree,pie,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,3}) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(same(cell(tree,1,1).style.foreground,b));
    options.radius = -1;
    CHECK(argand_plot_set(tree,pie,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.radius = 1.2;
    options.line_rule = (ArgandLineRule)7;
    CHECK(argand_plot_set(tree,pie,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("placed pie: center and radius in samples, an angle rule, failing rules, invalid options");
}

typedef struct Segments { unsigned calls, mask; uint32_t slots; } Segments;

static ArgandResult note_segment(void *user, ArgandDigitsSegment segment, ArgandRgba *color)
{
    Segments *s = user;
    ++s->calls;
    s->mask |= 1u << segment.segment;
    s->slots |= 1u << segment.slot;
    color->blue = (uint8_t)(segment.segment * 10);
    return ARGAND_RESULT_OK;
}

/* A two by three face: a '1' is a column of bars, '7' adds a cap, and the
 * cap's segment is the top. Segment 9 is out of range. */
static ArgandResult tall_face(void *user, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out)
{
    unsigned *calls = user;
    ++*calls;
    *out = (ArgandDigitsCell){.glyph={.utf8={0},.length=0},.segment=0};
    if (character == '!') { *out = (ArgandDigitsCell){.glyph=argand_glyph_text("x"),.segment=9}; return ARGAND_RESULT_OK; }
    if (character == '?') return ARGAND_RESULT_OUT_OF_RANGE;
    if (x == 1 && (character == '1' || character == '7')) *out = (ArgandDigitsCell){.glyph=argand_glyph_text("|"),.segment=y < 1 ? 1 : 2};
    if (y == 0 && x == 0 && character == '7') *out = (ArgandDigitsCell){.glyph=argand_glyph_text("="),.segment=0};
    return ARGAND_RESULT_OK;
}

static void cell_face(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,12,6);
    unsigned calls = 0;
    Segments seen = {0};
    ArgandDigitsOptions options = {.foreground={250,250,250,255},.face=ARGAND_DIGITS_CELLS,.text={"71",2},
                                   .ink={.color=note_segment,.user=&seen,.repaint_us=0},.cells={.columns=2,.rows=3,.gap=2,.cell=tall_face,.user=&calls}};
    ArgandNodeId digits;
    /* Its natural size is two slots of two columns, one gap of two between. */
    const ArgandBoxLayout natural = {.kind=ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId holder;
    CHECK(argand_box_layout_mount(tree,stage,display,&natural,&holder) == ARGAND_RESULT_OK);
    CHECK(argand_digits_mount(tree,holder,display,&options,&digits) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){12,6}) == ARGAND_RESULT_OK);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,digits,&geometry) == ARGAND_RESULT_OK);
    CHECK(geometry.bounds.size.columns == 6 && geometry.bounds.size.rows == 3);
    glyph(tree,0,0,"=");
    glyph(tree,1,0,"|");
    glyph(tree,1,2,"|");
    glyph(tree,2,0,"");
    glyph(tree,4,0,"");
    glyph(tree,5,1,"|");
    CHECK(calls == 12 && seen.calls == 5 && seen.mask == 7 && seen.slots == 3);
    CHECK(cell(tree,0,0).style.foreground.blue == 0 && cell(tree,1,2).style.foreground.blue == 20);
    /* Scaled, each face cell covers a square. */
    options.scale = 2;
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){12,6}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_geometry(tree,digits,&geometry) == ARGAND_RESULT_OK && geometry.bounds.size.columns == 12 &&
          geometry.bounds.size.rows == 6);
    glyph(tree,0,1,"=");
    glyph(tree,1,1,"=");
    glyph(tree,3,5,"|");
    glyph(tree,9,0,"");
    glyph(tree,11,5,"|");
    /* A face that names no segment for a glyph, or fails, fails the frame. */
    options.text = (ArgandByteView){"!",1};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){12,6}) == ARGAND_RESULT_CALLBACK_FAILED);
    options.text = (ArgandByteView){"?",1};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){12,6}) == ARGAND_RESULT_CALLBACK_FAILED);
    options.cells.cell = NULL;
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.cells = (ArgandDigitsCellFace){.columns=0,.rows=3,.gap=0,.cell=tall_face,.user=&calls};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("cell face: any slot size and gap, glyph and segment per face cell, scale, failing faces");
}

static void block_digits(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,20,10);
    Segments seen = {0};
    ArgandDigitsOptions options = {.foreground={250,250,250,255},.face=ARGAND_DIGITS_BLOCKS,.text={"8",1},
                                   .ink={.color=note_segment,.user=&seen,.repaint_us=0}};
    ArgandNodeId digits;
    CHECK(argand_digits_mount(tree,place(tree,stage,0,0,20,10),display,&options,&digits) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){20,10}) == ARGAND_RESULT_OK);
    const char *const eight[5][4] = {{"","▄","▄",""},{"█","","","█"},{"","▄","▄",""},{"█","","","█"},{"","▀","▀",""}};
    for (int32_t y = 0; y < 5; ++y)
        for (int32_t x = 0; x < 4; ++x) glyph(tree,x,y,eight[y][x]);
    CHECK(seen.calls == 7 && seen.mask == 127 && seen.slots == 1);
    CHECK(cell(tree,1,4).style.foreground.blue == 30 && cell(tree,0,1).style.foreground.blue == 50);

    /* Scale two, a blank slot for an unknown byte, and replaced stroke glyphs. */
    seen = (Segments){0};
    options.text = (ArgandByteView){"x-",2};
    options.scale = 2;
    options.low_glyph = argand_glyph_text("_");
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){20,10}) == ARGAND_RESULT_OK);
    CHECK(seen.calls == 1 && seen.mask == 64 && seen.slots == 2);
    for (int32_t x = 12; x < 16; ++x) { glyph(tree,x,4,"_"); glyph(tree,x,5,"_"); }
    glyph(tree,11,4,"");
    glyph(tree,16,4,"");
    glyph(tree,12,3,"");
    glyph(tree,12,6,"");

    /* The text is copied, and too much text or a bad glyph is refused. */
    char changing[] = "1";
    options.text = (ArgandByteView){changing,1};
    options.scale = 1;
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OK);
    changing[0] = '7';
    seen = (Segments){0};
    CHECK(argand_tree_publish(tree,(ArgandCellSize){20,10}) == ARGAND_RESULT_OK);
    CHECK(seen.mask == 6);
    options.text = (ArgandByteView){"0123456789012345678901234567890123456789x",41};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OUT_OF_RANGE);
    options.text = (ArgandByteView){NULL,1};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.text = (ArgandByteView){"1",1};
    options.high_glyph = (ArgandGlyph){.utf8="ab",.length=2};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.high_glyph = (ArgandGlyph){0};
    options.face = (ArgandDigitsFace)4;
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_INVALID_ARGUMENT);

    /* The strokes face scales too. */
    options = (ArgandDigitsOptions){.foreground={250,250,250,255},.face=ARGAND_DIGITS_STROKES,.value=1,.scale=2};
    CHECK(argand_digits_set(tree,digits,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){20,10}) == ARGAND_RESULT_OK);
    /* A one in the strokes face is its two right-hand strokes. */
    glyph(tree,4,2,"█");
    glyph(tree,5,7,"█");
    glyph(tree,4,0,"");
    glyph(tree,3,2,"");
    argand_tree_destroy(tree);
    puts("block digits: half-block segments, ink per segment, scale, text slots, copied text, limits");
}

/* The segments face gives ':' a whole slot, so its natural width counts it as a
 * digit: five slots of four columns less the last gap, with 3-cell digits. */
static void natural_segments(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,40,6);
    const ArgandBoxLayout natural = {.kind=ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId holder, digits;
    CHECK(argand_box_layout_mount(tree,stage,display,&natural,&holder) == ARGAND_RESULT_OK);
    const ArgandDigitsOptions options = {.foreground={250,250,250,255},.face=ARGAND_DIGITS_SEGMENTS,.text={"12:34",5},
                                         .sampling=ARGAND_GLYPHS_BRAILLE,.stroke=1};
    CHECK(argand_digits_mount(tree,holder,display,&options,&digits) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,6}) == ARGAND_RESULT_OK);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,digits,&geometry) == ARGAND_RESULT_OK);
    CHECK(geometry.bounds.size.columns == 19 && geometry.bounds.size.rows == 5);
    unsigned runs = 0;
    bool previous = false;
    for (int32_t x = 0; x < 19; ++x) {
        bool now = false;
        for (int32_t y = 0; y < 5; ++y) now = now || cell(tree,x,y).style.foreground.alpha;
        runs += now && !previous;
        previous = now;
    }
    CHECK(runs == 5);
    argand_tree_destroy(tree);
    puts("segments digits: natural size counts ':' as a slot, five runs of ink");
}

static void backward_pattern(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandGlyph abc[3];
    ArgandGlyphPattern pattern;
    CHECK(argand_glyph_pattern("abc",100,abc,3,&pattern) == ARGAND_RESULT_OK);
    pattern.backward = true;
    ArgandNodeId rule;
    const ArgandCellStyle ink = {.foreground={255,255,255,255},.background={0}};
    CHECK(argand_rule_mount(tree,root,display,(ArgandRuleOptions){.color=ink,.pattern=pattern},&rule) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,100,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,1}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"c");
    glyph(tree,1,0,"a");
    pattern.backward = false;
    CHECK(argand_rule_set(tree,rule,(ArgandRuleOptions){.color=ink,.pattern=pattern}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,100,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,1}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"b");
    argand_tree_destroy(tree);
    puts("backward pattern: travels toward the start");
}

static void wrapping_item(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,3,2);
    ArgandControlStyle style = argand_control_style_default();
    style.custom_marks = true;
    style.marks = (ArgandControlMarks){0};
    style.wrap = ARGAND_WRAP_CLUSTER;
    ArgandNodeId item;
    CHECK(argand_item_mount(tree,place(tree,stage,0,0,3,2),display,(ArgandByteView){"abcdef",6},&style,false,&item) ==
          ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"a");
    glyph(tree,0,1,"d");
    glyph(tree,2,1,"f");
    style.wrap = (ArgandWrapMode)9;
    CHECK(argand_item_mount(tree,stage,display,(ArgandByteView){"a",1},&style,false,&item) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandTree *single;
    CHECK(argand_tree_create(NULL,&single) == ARGAND_RESULT_OK);
    style.wrap = ARGAND_WRAP_NONE;
    CHECK(argand_item_mount(single,place(single,screen(single,3,2),0,0,3,2),display,(ArgandByteView){"abcdef",6},&style,
                            false,&item) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(single,(ArgandCellSize){3,2}) == ARGAND_RESULT_OK);
    glyph(single,0,0,"a");
    glyph(single,0,1,"");
    argand_tree_destroy(single);
    argand_tree_destroy(tree);
    puts("wrapping item: a press label over its rows, one row by default");
}

static void offset_layout(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,4,2);
    const ArgandBoxLayout layout = {.kind=ARGAND_BOX_LAYOUT_STACK,.fallback={.columns={.min=4,.max=4,.bounded=true},.rows={.min=3,.max=3,.bounded=true},.grow_columns=false,.grow_rows=false},
                                    .offset={-2,-1}};
    ArgandNodeId shifted;
    CHECK(argand_box_layout_mount(tree,stage,display,&layout,&shifted) == ARGAND_RESULT_OK);
    text(tree,shifted,"abcd\nefgh",(ArgandRgba){200,200,200,255});
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"g");
    glyph(tree,1,0,"h");
    glyph(tree,2,0,"");
    const ArgandBoxLayout away = {.kind=ARGAND_BOX_LAYOUT_STACK,.fallback={.columns={.min=4,.max=4,.bounded=true},.rows={.min=3,.max=3,.bounded=true},.grow_columns=false,.grow_rows=false},
                                  .offset={-9,0}};
    CHECK(argand_box_layout_set(tree,shifted,&away) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"");
    argand_tree_destroy(tree);
    puts("offset layout: a child placed before the content box is clipped to it");
}

/* A host that sleeps until the next update and publishes only pending
 * changes must still see a posted message fade, expire and leave. */
static void status_wakes(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId stage = screen(tree,20,3);
    ArgandStatusAreaOptions options = {.text = {.color={200,200,200,255},.alpha=1},.fade_us = 400000};
    ArgandNodeId area;
    CHECK(argand_status_area_mount(tree,place(tree,stage,0,0,20,3),display,&options,&area) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){20,3}) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    const ArgandStatusMessage message = {.text={"leaving",7},.mode=ARGAND_STATUS_FADE,.duration_us=1000000};
    uint64_t id;
    CHECK(argand_status_post(tree,area,&message,&id) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){20,3}) == ARGAND_RESULT_OK);
    ArgandTimeUs now = 0;
    unsigned wakes = 0;
    while (argand_tree_next_update(tree).scheduled && wakes < 200) {
        now = argand_tree_next_update(tree).at;
        CHECK(argand_tree_tick(tree,now,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        if (argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE) CHECK(argand_tree_publish(tree,(ArgandCellSize){20,3}) == ARGAND_RESULT_OK);
        ++wakes;
        if (now >= 500000 && now < 520000) glyph(tree,0,0,"l");
    }
    ArgandStatusRecord record;
    CHECK(argand_status_record(tree,area,id,&record) == ARGAND_RESULT_OK && record.state == ARGAND_STATUS_EXPIRED);
    CHECK(wakes > 10 && now >= 1000000);
    glyph(tree,0,0,"");
    argand_tree_destroy(tree);
    puts("status wakes: a posted message schedules its own updates until it expires");
}

int main(void)
{
    compositor();
    newest_average();
    line_rules();
    placed_pie();
    block_digits();
    cell_face();
    natural_segments();
    backward_pattern();
    wrapping_item();
    offset_layout();
    status_wakes();
    return 0;
}
