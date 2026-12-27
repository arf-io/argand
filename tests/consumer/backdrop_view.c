#include <argand/backdrop.h>
#include <argand/layout.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"backdrop view consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};

/* A field whose color follows x and the time, and a digit of the time in tenths per cell. */
static ArgandResult scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample sample, double *out)
{
    (void)user;
    *out = sample.x * 10 + (double)(view->time / 100000);
    return ARGAND_RESULT_OK;
}

static ArgandResult color(void *user, const ArgandBackdropView *view, double value, ArgandRgba *out)
{
    (void)user;
    (void)view;
    *out = (ArgandRgba){(uint8_t)value,40,90,255};
    return ARGAND_RESULT_OK;
}

static ArgandResult digit(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, bool *visible,
                          uint32_t *glyph, ArgandRgba *ink, double *alpha)
{
    unsigned *calls = user;
    ++*calls;
    *visible = x == 1 && y == 0;
    *glyph = '0' + (uint32_t)(view->time / 100000 % 10);
    *ink = (ArgandRgba){250,250,250,255};
    *alpha = 1;
    return ARGAND_RESULT_OK;
}

static bool same_cell(const ArgandFrame *a, ArgandCellPoint pa, const ArgandFrame *b, ArgandCellPoint pb)
{
    ArgandCellView x, y;
    if (argand_frame_cell(a,pa,&x) != ARGAND_RESULT_OK || argand_frame_cell(b,pb,&y) != ARGAND_RESULT_OK) return false;
    return x.glyph.count == y.glyph.count && (!x.glyph.count || !memcmp(x.glyph.data,y.glyph.data,x.glyph.count)) &&
           !memcmp(&x.style.background,&y.style.background,sizeof(ArgandRgba)) &&
           (!x.glyph.count || !memcmp(&x.style.foreground,&y.style.foreground,sizeof(ArgandRgba)));
}

/* The mounted backdrop equals a direct render at the node's size and time. */
static void matches_render(ArgandTree *tree, const ArgandBackdropLayer *layers, size_t count, ArgandTimeUs time)
{
    ArgandFrame *direct;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){4,2},&direct) == ARGAND_RESULT_OK);
    const ArgandBackdropView view = {.size = {4,2}, .time = time, .background = {0,0,0,255}};
    CHECK(argand_backdrop_render(layers,count,&view,direct) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < 2; ++y)
        for (int32_t x = 0; x < 4; ++x)
            CHECK(same_cell(argand_tree_frame(tree),(ArgandCellPoint){x + 2,y + 1},direct,(ArgandCellPoint){x,y}));
    argand_frame_destroy(direct);
}

/* A program's own node over the sky: one letter, the rest of it lets what is beneath through. */
typedef struct Mark { const char *letter; unsigned paints; } Mark;

static ArgandResult mark_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){8,4};
    return ARGAND_RESULT_OK;
}

static ArgandResult mark_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult mark_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Mark *mark = (Mark *)state;
    (void)assigned;
    ++mark->paints;
    return argand_paint_glyph(paint,(ArgandCellPoint){0,0},(ArgandByteView){mark->letter,1},1,
                              (ArgandCellStyle){.foreground={255,255,255,255},.background={0}});
}

/* What an application with a sky does each frame: set the backdrop, and name only its own node. The frame is the one
 * every node painted again gives, so the sky is not left as it was. */
static void set_beneath_a_named_node(ArgandTree *tree, ArgandNodeId parent, ArgandNodeId sky, ArgandBackdropOptions options)
{
    static const ArgandComponentOps ops = {.measure=mark_measure,.layout=mark_layout,.paint=mark_paint};
    const ArgandCellSize size = {8,4};
    Mark mark = {.letter = "a"};
    ArgandNodeId node;
    CHECK(argand_tree_mount(tree,parent,&ops,&mark,display,&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,size) == ARGAND_RESULT_OK);
    static const char *const letters[] = {"b", "c", "d", "e"};
    for (size_t frame = 0; frame < 4; ++frame) {
        const unsigned paints = mark.paints;
        mark.letter = letters[frame];
        options.count = 1 + (frame + 1) % 2;     /* With and without the digits. */
        CHECK(argand_backdrop_set(tree,sky,&options) == ARGAND_RESULT_OK);
        CHECK(argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,size) == ARGAND_RESULT_OK && mark.paints == paints + 1);
        char text[32][4] = {{0}};
        ArgandCellStyle style[32];
        for (int32_t i = 0; i < 32; ++i) {
            ArgandCellView cell;
            CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){i % 8,i / 8},&cell) == ARGAND_RESULT_OK && cell.glyph.count <= 4);
            if (cell.glyph.count) memcpy(text[i],cell.glyph.data,cell.glyph.count);
            style[i] = cell.style;
        }
        CHECK(text[0][0] == letters[frame][0] && (text[8 + 3][0] == '0') == (options.count == 2));
        CHECK(argand_tree_publish(tree,size) == ARGAND_RESULT_OK && mark.paints == paints + 2);
        for (int32_t i = 0; i < 32; ++i) {
            ArgandCellView cell;
            char whole[4] = {0};
            CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){i % 8,i / 8},&cell) == ARGAND_RESULT_OK && cell.glyph.count <= 4);
            if (cell.glyph.count) memcpy(whole,cell.glyph.data,cell.glyph.count);
            CHECK(!memcmp(whole,text[i],4) && !memcmp(&cell.style,&style[i],sizeof style[i]));
        }
    }
    CHECK(argand_tree_remove(tree,node) == ARGAND_RESULT_OK);
}

/* Reduced motion begins between two of the view's own frames: it stands at that moment, not at the start of time, and it
 * is the same picture when the next frame would have been due. */
static void held_between_two_frames(void)
{
    unsigned calls = 0;
    ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_CELLS};
    layer.cells = (ArgandBackdropCells){.cell = digit, .user = &calls};
    const ArgandBackdropOptions options = {.layers=&layer,.count=1,.view={.background = {0,0,0,255}},.repaint_us=400000};
    ArgandTree *tree;
    ArgandNodeId sky;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_backdrop_mount(tree,(ArgandNodeId){0},display,&options,&sky) == ARGAND_RESULT_OK);
    const struct { ArgandTimeUs at; ArgandMotionPolicy motion; char shows; } steps[] = {
        {300000,ARGAND_MOTION_FULL,'3'}, {500000,ARGAND_MOTION_REDUCED,'5'}, {700000,ARGAND_MOTION_REDUCED,'5'},
        {900000,ARGAND_MOTION_REDUCED,'5'}, {900000,ARGAND_MOTION_FULL,'9'}};
    for (size_t i = 0; i < sizeof steps/sizeof *steps; ++i) {
        ArgandCellView cell;
        CHECK(argand_tree_tick(tree,steps[i].at,steps[i].motion) == ARGAND_RESULT_OK);
        CHECK(argand_tree_invalidate(tree,sky,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
        CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){1,0},&cell) == ARGAND_RESULT_OK && cell.glyph.count == 1);
        CHECK(cell.glyph.data[0] == steps[i].shows);
    }
    argand_tree_destroy(tree);
}

int main(void)
{
    held_between_two_frames();
    unsigned calls = 0;
    ArgandBackdropLayer layers[2] = {{0}};
    layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    layers[0].field = (ArgandBackdropField){.scalar = scalar, .color = color, .grid = ARGAND_GLYPHS_CELL};
    layers[1].kind = ARGAND_BACKDROP_LAYER_CELLS;
    layers[1].cells = (ArgandBackdropCells){.cell = digit, .user = &calls};

    ArgandTree *tree;
    ArgandNodeId panel, root, place, sky, cover;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},display,&(ArgandPanelOptions){.fill={9,9,9,255}},&panel) == ARGAND_RESULT_OK);
    const ArgandBoxLayout layers_stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = {.columns={.min=8,.max=8,.bounded=true},.rows={.min=4,.max=4,.bounded=true},.grow_columns=false,.grow_rows=false}};
    CHECK(argand_box_layout_mount(tree,panel,display,&layers_stack,&root) == ARGAND_RESULT_OK);
    const ArgandBoxLayout at = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left=2,.top=1,.right=0,.bottom=0}, .fallback = {.columns={.min=4,.max=4,.bounded=true},.rows={.min=2,.max=2,.bounded=true},.grow_columns=false,.grow_rows=false}};
    CHECK(argand_box_layout_mount(tree,root,display,&at,&place) == ARGAND_RESULT_OK);
    ArgandBackdropOptions options = {.layers=layers,.count=2,.view={.background = {0,0,0,255}},.repaint_us=100000};
    CHECK(argand_backdrop_mount(tree,place,display,&options,&sky) == ARGAND_RESULT_OK);

    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    matches_render(tree,layers,2,0);
    CHECK(calls == 16);              /* Eight cells by the tree, eight by the direct render. */
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK && cell.glyph.data[0] == '0');
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK && cell.style.background.red == 9);

    /* The cadence wakes the host, and each frame follows the tree clock. */
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 100000);
    CHECK(argand_tree_tick(tree,300000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    matches_render(tree,layers,2,300000);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK && cell.glyph.data[0] == '3');

    /* Reduced motion holds the time at which it began. */
    CHECK(argand_tree_tick(tree,700000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    matches_render(tree,layers,2,700000);
    CHECK(argand_tree_tick(tree,900000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK && cell.glyph.data[0] == '7');

    /* A later sibling paints over it; set replaces the layers. */
    const ArgandBoxLayout corner = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left=2,.top=1,.right=0,.bottom=0}, .fallback = {.columns={.min=1,.max=1,.bounded=true},.rows={.min=1,.max=1,.bounded=true},.grow_columns=false,.grow_rows=false}};
    ArgandNodeId slot;
    CHECK(argand_box_layout_mount(tree,root,display,&corner,&slot) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,slot,display,&(ArgandPanelOptions){.fill={200,0,0,255}},&cover) == ARGAND_RESULT_OK);
    options.count = 1;
    CHECK(argand_backdrop_set(tree,sky,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,1000000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK &&
          (!cell.glyph.count || cell.glyph.data[0] == ' '));
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){2,1},&cell) == ARGAND_RESULT_OK && cell.style.background.red == 200);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){4,1},&cell) == ARGAND_RESULT_OK && cell.style.background.red == 20 + 10);

    set_beneath_a_named_node(tree,root,sky,options);

    options.layers = NULL;
    CHECK(argand_backdrop_set(tree,sky,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_backdrop_set(tree,cover,&(ArgandBackdropOptions){.layers=layers,.count=1,.view={.time=0},.repaint_us=0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_backdrop_mount(tree,root,display,NULL,&sky) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("backdrop view: renders as argand_backdrop_render does, on the tree clock and cadence, held under reduced motion");
    return 0;
}
