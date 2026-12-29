#include <argand/shade.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"shade consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

static ArgandCellView at(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static bool same(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static ArgandFrame *letters(void)
{
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){10,4},&frame) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < 4; ++y)
        for (int32_t x = 0; x < 10; ++x) {
            const char g = (char)('a'+x);
            CHECK(argand_frame_set_glyph(frame,(ArgandCellPoint){x,y},(ArgandByteView){&g,1},1,
                                         (ArgandCellStyle){.foreground=RGB(0xc0c0c0u),.background=RGB(0x204060u)},0) == ARGAND_RESULT_OK);
        }
    return frame;
}

/* Halve the background beneath, keep the glyph, and record what was seen. */
typedef struct Dim { int calls; ArgandCellPoint last; ArgandCellSize size; ArgandTimeUs now; } Dim;
static ArgandResult dim(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    Dim *d = context;
    d->calls++;
    d->last = sample->position;
    d->size = sample->size;
    d->now = sample->now;
    /* The view-local cell and the paint mix's stock rules. */
    CHECK(sample->cell.x == sample->position.x+1 && sample->cell.y == sample->position.y && sample->rules &&
          !sample->rules->rounding && !sample->rules->flatten);
    if (sample->position.x == 0 && sample->position.y == 0) { *keep = false; return ARGAND_RESULT_OK; }
    CHECK(sample->below.glyph.count == 1 && same(out->style.background,sample->below.style.background));
    const ArgandRgba b = sample->below.style.background;
    out->style.background = (ArgandRgba){(uint8_t)(b.red/2),(uint8_t)(b.green/2),(uint8_t)(b.blue/2),255};
    return ARGAND_RESULT_OK;
}

static void region(void)
{
    ArgandFrame *frame = letters();
    ArgandSurfaceView root, child;
    CHECK(argand_surface_root(frame,&root) == ARGAND_RESULT_OK);
    CHECK(argand_surface_child(&root,(ArgandCellRect){{2,1},{8,3}},NULL,&child) == ARGAND_RESULT_OK);
    Dim d = {0};
    CHECK(argand_surface_shade(&child,(ArgandCellRect){{1,0},{3,2}},42,ARGAND_MOTION_FULL,dim,&d,5) == ARGAND_RESULT_OK);
    CHECK(d.calls == 6 && d.last.x == 2 && d.last.y == 1 && d.size.columns == 3 && d.size.rows == 2 && d.now == 42);
    CHECK(same(at(frame,3,1).style.background,RGB(0x204060u)));     /* keep cleared at (0,0) */
    CHECK(same(at(frame,4,1).style.background,RGB(0x102030u)) && at(frame,4,1).glyph.data[0] == 'e');
    CHECK(same(at(frame,5,2).style.background,RGB(0x102030u)));
    CHECK(same(at(frame,6,1).style.background,RGB(0x204060u)));     /* outside the region */
    CHECK(same(at(frame,5,3).style.background,RGB(0x204060u)));
    CHECK(at(frame,4,1).owner == 5);
    argand_frame_destroy(frame);
}

/* Replace with a wide glyph; at the right edge only the background lands. */
static ArgandResult wide(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)keep;
    if (sample->position.x % 2) return ARGAND_RESULT_OK;
    *out = (ArgandShadeCell){.glyph={"\xe6\xbc\xa2",3},.columns=2,.style={.foreground=RGB(0xffffffu),.background=RGB(0x000000u)}};
    return ARGAND_RESULT_OK;
}

static ArgandResult failing(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)keep;
    out->style.background = RGB(0xff0000u);
    return sample->position.x == 2 ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static void glyphs_and_atomicity(void)
{
    ArgandFrame *frame = letters();
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame,&root) == ARGAND_RESULT_OK);
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{0,0},{3,1}},0,ARGAND_MOTION_FULL,wide,NULL,0) == ARGAND_RESULT_OK);
    ArgandCellView lead = at(frame,0,0);
    CHECK(lead.glyph.count == 3 && lead.glyph_columns == 2);
    CHECK(at(frame,2,0).glyph.count == 0 && same(at(frame,2,0).style.background,RGB(0x000000u)));
    CHECK(at(frame,3,0).glyph.data[0] == 'd');

    CHECK(argand_surface_shade(&root,(ArgandCellRect){{0,2},{5,1}},0,ARGAND_MOTION_FULL,failing,NULL,0) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(same(at(frame,0,2).style.background,RGB(0x204060u)));
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{0,2},{5,1}},0,ARGAND_MOTION_FULL,NULL,NULL,0) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
}

/* A panel background sees what is beneath the panel and draws under the frame. */
static ArgandResult tint(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    int *calls = context;
    (void)keep;
    ++*calls;
    const ArgandRgba b = sample->below.style.background;
    out->style.background = (ArgandRgba){b.red,(uint8_t)(b.green+0x10),b.blue,255};
    return ARGAND_RESULT_OK;
}

/* Colors only the cells that have a glyph of their own. */
static ArgandResult letters_only(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context;
    *keep = sample->below.glyph.count != 0;
    out->style.background = RGB(0x700000u);
    return ARGAND_RESULT_OK;
}

static ArgandResult letters_only_kept(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)keep;
    if (sample->below.glyph.count) out->style.background = RGB(0x700000u);
    return ARGAND_RESULT_OK;
}

/* Both halves of a wide glyph are shaded once, each from the ground it had, and the second keeps what the first gave it where it is left alone. */
static void wide_grounds(void)
{
    for (int kind = 0; kind < 4; ++kind) {
        int calls = 0;
        ArgandFrame *frame = letters();
        ArgandSurfaceView root;
        CHECK(argand_surface_root(frame,&root) == ARGAND_RESULT_OK);
        CHECK(argand_surface_glyph(&root,(ArgandCellPoint){2,1},(ArgandByteView){"\xe6\xbc\xa2",3},2,(ArgandCellStyle){.foreground=RGB(0xffffffu),.background=RGB(0x204060u)},7) == ARGAND_RESULT_OK);
        if (kind == 1) CHECK(argand_surface_shade(&root,(ArgandCellRect){{3,1},{1,1}},0,ARGAND_MOTION_FULL,tint,&calls,5) == ARGAND_RESULT_OK);   /* A ground of its own. */
        CHECK(argand_surface_shade(&root,(ArgandCellRect){{0,1},{6,1}},0,ARGAND_MOTION_FULL,
                                   kind < 2 ? tint : kind == 2 ? letters_only : letters_only_kept,&calls,5) == ARGAND_RESULT_OK);
        CHECK(at(frame,2,1).glyph_columns == 2 && at(frame,3,1).lead.x == 2);
        ArgandCellBackground first, second;
        CHECK(argand_frame_background(frame,(ArgandCellPoint){2,1},&first) == ARGAND_RESULT_OK && argand_frame_background(frame,(ArgandCellPoint){3,1},&second) == ARGAND_RESULT_OK);
        CHECK(same(first.color,kind < 2 ? RGB(0x205060u) : RGB(0x700000u)));
        CHECK(same(second.color,kind == 0 ? RGB(0x205060u) : kind == 1 ? RGB(0x206060u) : RGB(0x700000u)));
        argand_frame_destroy(frame);
    }
}

static void panel_background(void)
{
    int calls = 0;
    ArgandTree *tree;
    ArgandNodeId back, glass;
    const ArgandPanelOptions under = {.fill=RGB(0x300000u)};
    ArgandPanelOptions over = {.framed=true,.border={.foreground=RGB(0xffffffu),.background=RGB(0x000000u)},
                               .background={.shade=tint,.context=&calls},.title_inset=2,
                               .title={.text={"AB",2},.style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,
                                                              .color={.foreground=RGB(0xffffffu),.background={0}}}}};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&under,&back) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,back,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&over,&glass) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = argand_tree_frame(tree);
    CHECK(calls == 24);
    CHECK(same(at(frame,2,2).style.background,RGB(0x301000u)));
    CHECK(at(frame,0,0).glyph.count == 3);                           /* The frame is drawn on top. */
    CHECK(at(frame,1,0).glyph.count == 3 && at(frame,2,0).glyph.data[0] == 'A');   /* Title inset. */
    argand_tree_destroy(tree);
}

/* Color encodes the sample position; level is the fractional x. */
static ArgandResult field(void *context, const ArgandSubcellQuery *q, ArgandRgba *color, double *level)
{
    (void)context;
    CHECK(q->size.columns == 4 && q->size.rows == 2);
    *color = (ArgandRgba){(uint8_t)(int)(q->position.x*100),(uint8_t)(int)(q->position.y*100),0,255};
    *level = q->position.x-(int)q->position.x;
    return ARGAND_RESULT_OK;
}

static void subcells(void)
{
    ArgandFrame *frame = letters();
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame,&root) == ARGAND_RESULT_OK);
    ArgandSubcellPaint paint = {.layout=ARGAND_GLYPHS_HALF_BLOCK,.sample=field,.ink=RGB(0x111111u),.paper=RGB(0x222222u)};
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{2,1},{4,2}},0,ARGAND_MOTION_FULL,argand_shade_subcells,&paint,0) == ARGAND_RESULT_OK);
    ArgandCellView c = at(frame,3,2);                               /* Region cell (1,1). */
    CHECK(c.glyph.count == 3 && !memcmp(c.glyph.data,"\xe2\x96\x80",3));
    CHECK(same(c.style.foreground,((ArgandRgba){150,125,0,255})) && same(c.style.background,((ArgandRgba){150,175,0,255})));
    paint.layout = ARGAND_GLYPHS_HALF_COLUMNS;
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{2,1},{4,2}},0,ARGAND_MOTION_FULL,argand_shade_subcells,&paint,0) == ARGAND_RESULT_OK);
    c = at(frame,3,2);
    CHECK(!memcmp(c.glyph.data,"\xe2\x96\x8c",3) && c.style.foreground.red == 125 && c.style.background.red == 175);
    paint.layout = ARGAND_GLYPHS_CELL;
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{2,1},{4,2}},0,ARGAND_MOTION_FULL,argand_shade_subcells,&paint,0) == ARGAND_RESULT_OK);
    c = at(frame,3,2);
    CHECK(c.glyph.data[0] == ' ' && same(c.style.background,((ArgandRgba){150,150,0,255})));
    /* Braille: the right-hand dots sit at level .75 and rise over .5. */
    paint.layout = ARGAND_GLYPHS_BRAILLE;
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{2,1},{4,2}},0,ARGAND_MOTION_FULL,argand_shade_subcells,&paint,0) == ARGAND_RESULT_OK);
    c = at(frame,3,2);
    CHECK(c.glyph.count == 3 && !memcmp(c.glyph.data,"\xe2\xa2\xb8",3));  /* U+28B8: dots 4,5,6,8. */
    CHECK(same(c.style.background,RGB(0x222222u)) && same(c.style.foreground,((ArgandRgba){150,150,0,255})));
    paint.sample = NULL;
    CHECK(argand_surface_shade(&root,(ArgandCellRect){{2,1},{4,2}},0,ARGAND_MOTION_FULL,argand_shade_subcells,&paint,0) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
}

int main(void)
{
    subcells();
    region();
    glyphs_and_atomicity();
    wide_grounds();
    panel_background();
    puts("shade consumer ok");
    return 0;
}
