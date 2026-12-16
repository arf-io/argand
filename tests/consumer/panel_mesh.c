#include <argand/panel_mesh.h>
#include <argand/widgets.h>
#include <argand/window.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"panel mesh consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

static ArgandFrame *texture(void)
{
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){4,2},&frame) == ARGAND_RESULT_OK);
    const char *letters[] = {"A","B","C","D","E","F","G","H"};
    for (int32_t y = 0; y < 2; ++y)
        for (int32_t x = 0; x < 4; ++x)
            CHECK(argand_frame_set_glyph(frame,(ArgandCellPoint){x,y},(ArgandByteView){letters[y*4+x],1},1,
                                         (ArgandCellStyle){.foreground=RGB(0xd0c0b0u+x),.background=RGB(0x102030u+(uint32_t)(y*4+x))},0) ==
                  ARGAND_RESULT_OK);
    return frame;
}

static ArgandFrame *screen(ArgandCellSize size)
{
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL,size,&frame) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x)
            CHECK(argand_frame_set_glyph(frame,(ArgandCellPoint){x,y},(ArgandByteView){".",1},1,
                                         (ArgandCellStyle){.foreground=RGB(0x333333u),.background=RGB(0x000000u)},0) == ARGAND_RESULT_OK);
    return frame;
}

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

/* A flat placement: grid point (u,v) lands at origin + (u*w, v*h). */
typedef struct Flat { double x, y, w, h, near, far, opacity; bool hide_left; } Flat;

static ArgandResult flat(void *context, ArgandPoint uv, ArgandMeshVertex *out, bool *visible)
{
    const Flat *f = context;
    out->position = (ArgandPoint){f->x+uv.x*f->w,f->y+uv.y*f->h};
    out->depth = f->near+(f->far-f->near)*uv.x;
    out->opacity = f->opacity;
    if (f->hide_left && uv.x < .25) *visible = false;
    return ARGAND_RESULT_OK;
}

static ArgandPanelMesh mesh_for(const ArgandFrame *source, Flat *f, uint32_t columns, uint32_t rows)
{
    return (ArgandPanelMesh){.source=source,.region={{0,0},argand_frame_size(source)},
                             .viewport={{0,0},{40,20}},.columns=columns,.rows=rows,
                             .place=flat,.place_context=f,.owner=7};
}

static void identity_copy(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    Flat f = {10,5,4,2,1,1,1,false};
    const ArgandPanelMesh mesh = mesh_for(source,&f,2,1);
    CHECK(argand_surface_project_meshes(&view,&mesh,1,NULL) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < 2; ++y)
        for (int32_t x = 0; x < 4; ++x) {
            const ArgandCellView got = at(target,10+x,5+y), want = at(source,x,y);
            CHECK(got.glyph.count == 1 && got.glyph.data[0] == want.glyph.data[0]);
            CHECK(same(got.style.foreground,want.style.foreground));
            CHECK(same(got.style.background,want.style.background));
            CHECK(got.owner == 7);
        }
    CHECK(at(target,9,5).glyph.data[0] == '.' && at(target,14,5).glyph.data[0] == '.');
    CHECK(at(target,10,4).glyph.data[0] == '.' && at(target,10,7).glyph.data[0] == '.');
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

/* Texture coordinates follow 1/depth: with depths 1 and 3 across a quad,
 * the middle of the screen samples a quarter of the way across. */
typedef struct Seen { double u; int count; } Seen;
static ArgandResult record(void *context, const ArgandMeshFragment *fragment, ArgandShadeCell *out, bool *keep)
{
    Seen *seen = context;
    (void)out;
    if (fragment->position.x == 19 && fragment->position.y == 0) {
        seen->u = fragment->uv.x;
        seen->count++;
    }
    *keep = false;
    return ARGAND_RESULT_OK;
}

static void perspective(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    Flat f = {0,0,39,2,1,3,1,false};
    Seen seen = {0,0};
    ArgandPanelMesh mesh = mesh_for(source,&f,1,1);
    mesh.shade = record;
    mesh.shade_context = &seen;
    CHECK(argand_surface_project_meshes(&view,&mesh,1,NULL) == ARGAND_RESULT_OK);
    /* Center x = 19.5 is t = .5 of the edge; u = (.5/3)/(.5+.5/3) = .25. */
    CHECK(seen.count >= 1 && fabs(seen.u-.25) < 1e-12);
    CHECK(at(target,19,0).glyph.data[0] == '.');        /* Discarded fragments leave cells. */
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

static void depth_and_visibility(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    double values[40*20];
    for (size_t i = 0; i < 40*20; ++i) values[i] = INFINITY;
    ArgandMeshDepth depth = {.values=values,.count=40*20,.tolerance=.001};
    Flat near_panel = {0,0,4,2,1,1,1,false}, far_panel = {2,0,4,2,5,5,1,false};
    ArgandPanelMesh meshes[2] = {mesh_for(source,&near_panel,2,1),mesh_for(source,&far_panel,2,1)};
    CHECK(argand_surface_project_meshes(&view,meshes,2,&depth) == ARGAND_RESULT_OK);
    /* The far mesh draws second but stays behind the near one. */
    CHECK(at(target,2,0).glyph.data[0] == 'C' && at(target,3,0).glyph.data[0] == 'D');
    CHECK(at(target,4,0).glyph.data[0] == 'C' && at(target,5,0).glyph.data[0] == 'D');
    CHECK(values[2] == 1 && values[4] == 5 && values[6] == INFINITY);

    /* A hidden vertex drops each quad that uses it. */
    Flat partial = {20,10,4,2,1,1,1,true};
    const ArgandPanelMesh hidden = mesh_for(source,&partial,2,1);
    CHECK(argand_surface_project_meshes(&view,&hidden,1,NULL) == ARGAND_RESULT_OK);
    CHECK(at(target,20,10).glyph.data[0] == '.' && at(target,21,10).glyph.data[0] == '.');
    CHECK(at(target,22,10).glyph.data[0] == 'C');
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

/* The shade sees writes made earlier in the same call. */
typedef struct Over { int stacked; } Over;
static ArgandResult over(void *context, const ArgandMeshFragment *fragment, ArgandShadeCell *out, bool *keep)
{
    Over *o = context;
    (void)keep;
    if (fragment->destination.glyph.count == 1 && fragment->destination.glyph.data[0] >= 'A' &&
        fragment->destination.glyph.data[0] <= 'H') o->stacked++;
    out->style.background = RGB(0x400000u);
    return ARGAND_RESULT_OK;
}

static ArgandResult failing(void *context, const ArgandMeshFragment *fragment, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)out; (void)keep;
    return fragment->position.x == 3 ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static void shading_and_atomicity(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    Flat f = {0,0,4,2,1,1,1,false};
    Over o = {0};
    ArgandPanelMesh twice[2] = {mesh_for(source,&f,2,1),mesh_for(source,&f,2,1)};
    twice[0].shade = twice[1].shade = over;
    twice[0].shade_context = twice[1].shade_context = &o;
    CHECK(argand_surface_project_meshes(&view,twice,2,NULL) == ARGAND_RESULT_OK);
    CHECK(o.stacked >= 8);       /* Every cell of the second mesh, plus shared diagonals. */
    CHECK(same(at(target,1,1).style.background,RGB(0x400000u)));

    /* A failing shade publishes neither cells nor depth. */
    double values[40*20];
    for (size_t i = 0; i < 40*20; ++i) values[i] = INFINITY;
    ArgandMeshDepth depth = {.values=values,.count=40*20,.tolerance=0};
    Flat g = {0,4,4,2,1,1,1,false};
    ArgandPanelMesh broken = mesh_for(source,&g,2,1);
    broken.shade = failing;
    CHECK(argand_surface_project_meshes(&view,&broken,1,&depth) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(at(target,0,4).glyph.data[0] == '.' && values[4*40] == INFINITY);

    ArgandPanelMesh invalid = mesh_for(source,&g,0,1);
    CHECK(argand_surface_project_meshes(&view,&invalid,1,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    invalid = mesh_for(source,&g,2,1);
    invalid.seam = .25;
    CHECK(argand_surface_project_meshes(&view,&invalid,1,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    invalid.seam = 0;
    invalid.region = (ArgandCellRect){{1,0},{4,2}};
    CHECK(argand_surface_project_meshes(&view,&invalid,1,NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    ArgandMeshDepth short_depth = {.values=values,.count=10,.tolerance=0};
    CHECK(argand_surface_project_meshes(&view,&broken,1,&short_depth) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

/* Partial opacity blends with the stock shade; zero opacity writes nothing. */
static void stock_opacity(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    Flat half = {0,0,4,2,1,1,.5,false}, none = {10,0,4,2,1,1,0,false};
    ArgandPanelMesh meshes[2] = {mesh_for(source,&half,2,1),mesh_for(source,&none,2,1)};
    CHECK(argand_surface_project_meshes(&view,meshes,2,NULL) == ARGAND_RESULT_OK);
    const ArgandCellView blended = at(target,0,0);
    CHECK(blended.glyph.data[0] == 'A');
    CHECK(blended.style.background.blue > 0 && blended.style.background.blue < 0x30);
    CHECK(at(target,10,0).glyph.data[0] == '.');
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

/* Through a component, the node owns every write. */
typedef struct Mounted { ArgandFrame *source; Flat f; } Mounted;
static ArgandResult paint(const void *context, ArgandPaintContext *paint_context, ArgandCellSize assigned)
{
    const Mounted *m = context;
    (void)assigned;
    Flat f = m->f;
    ArgandPanelMesh mesh = mesh_for(m->source,&f,2,1);
    mesh.owner = 99;
    return argand_paint_project_meshes(paint_context,&mesh,1,NULL);
}

static void through_paint(void)
{
    Mounted m = {texture(),{1,1,4,2,1,1,1,false}};
    ArgandTree *tree;
    ArgandNodeId root, leaf;
    const ArgandPanelOptions panel = {.fill=RGB(0x000000u)};
    const ArgandPanelContentProvider provider = {.context=&m,.preferred={10,5},.paint=paint};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&panel,&root) == ARGAND_RESULT_OK);
    CHECK(argand_panel_content_mount(tree,root,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&provider,&leaf) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,5}) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandCellView cell = at(frame,1,1);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'A');
    CHECK(cell.owner != 0 && cell.owner != 99);
    argand_tree_destroy(tree);
    argand_frame_destroy(m.source);
}

/* Splats: texel (x, y) lands at origin + scale * (x + .5, y + .5). */
typedef struct Spread { double x, y, sx, sy; int neighbours; bool hide_first; ArgandResult fail; } Spread;

static ArgandResult spread(void *context, ArgandPoint texel, bool neighbour, ArgandSplatPoint *out, bool *visible)
{
    Spread *s = context;
    if (neighbour) s->neighbours++;
    if (!neighbour && s->hide_first && texel.x < 1 && texel.y < 1) *visible = false;
    out->position = (ArgandPoint){s->x+texel.x*s->sx,s->y+texel.y*s->sy};
    out->depth = 3;
    out->opacity = 1;
    return s->fail;
}

static ArgandResult splat_override(void *context, const ArgandSplatFragment *f, ArgandShadeCell *out, bool *keep)
{
    int *glyphs = context;
    (void)keep;
    if (f->pass == ARGAND_SPLAT_GLYPH) ++*glyphs;
    else out->style.background = RGB(0x123456u);
    return ARGAND_RESULT_OK;
}

static void splats(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    /* Scale one: each texel covers its own cell, a plain copy. */
    Spread one = {10,5,1,1,0,false,ARGAND_RESULT_OK};
    ArgandPanelSplat splat = {.source=source,.region={{0,0},{4,2}},.viewport={{0,0},{40,20}},.place=spread,
                              .place_context=&one,.max_extent={5,4},.owner=3};
    double values[40*20];
    for (size_t i = 0; i < 40*20; ++i) values[i] = INFINITY;
    ArgandMeshDepth depth = {.values=values,.count=40*20,.tolerance=0};
    CHECK(argand_surface_splat_panels(&view,&splat,1,&depth) == ARGAND_RESULT_OK);
    CHECK(one.neighbours == 8);
    for (int32_t y = 0; y < 2; ++y)
        for (int32_t x = 0; x < 4; ++x) {
            const ArgandCellView got = at(target,10+x,5+y), want = at(source,x,y);
            CHECK(got.glyph.data[0] == want.glyph.data[0] && same(got.style.background,want.style.background));
            CHECK(got.owner == 3 && values[(5+y)*40+10+x] == 3);
        }
    CHECK(at(target,14,5).glyph.data[0] == '.');

    /* Scale three across: backgrounds stretch toward the neighbour, capped at
     * two columns here; glyphs stay on their own cell. A hidden texel leaves
     * its cells; the shade can replace either pass. */
    Spread wide = {0,10,3,1,0,true,ARGAND_RESULT_OK};
    int glyphs = 0;
    splat.place_context = &wide;
    splat.max_extent = (ArgandCellSize){2,4};
    splat.shade = splat_override;
    splat.shade_context = &glyphs;
    CHECK(argand_surface_splat_panels(&view,&splat,1,NULL) == ARGAND_RESULT_OK);
    CHECK(glyphs == 7);
    /* Texel (1,0) lands at 4.5: its two-column splat covers columns 3 to 5,
     * floor(4.5 - 1) through ceil(4.5 + 1) - 1; the glyph keeps that background. */
    CHECK(same(at(target,3,10).style.background,RGB(0x123456u)) && same(at(target,4,10).style.background,RGB(0x123456u)));
    CHECK(same(at(target,5,10).style.background,RGB(0x123456u)));
    CHECK(at(target,4,10).glyph.data[0] == 'B' && at(target,3,10).glyph.data[0] != 'B');
    CHECK(at(target,1,10).glyph.data[0] == '.' && !same(at(target,1,10).style.background,RGB(0x123456u)));

    /* A failing placement publishes nothing. */
    Spread broken = {20,15,1,1,0,false,ARGAND_RESULT_INVALID_ARGUMENT};
    splat.place_context = &broken;
    CHECK(argand_surface_splat_panels(&view,&splat,1,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(at(target,20,15).glyph.data[0] == '.');
    splat.place = NULL;
    CHECK(argand_surface_splat_panels(&view,&splat,1,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

/* Splats through a component: the node owns every write, and the texels
 * land over what the node's panel painted beneath. */
typedef struct SplatMounted { ArgandFrame *source; Spread s; } SplatMounted;
static ArgandResult splat_paint(const void *context, ArgandPaintContext *paint_context, ArgandCellSize assigned)
{
    SplatMounted *m = (SplatMounted *)context;
    (void)assigned;
    const ArgandPanelSplat splat = {.source=m->source,.region={{0,0},{4,2}},.viewport={{0,0},{10,5}},.place=spread,
                                    .place_context=&m->s,.max_extent={5,4},.owner=99};
    return argand_paint_splat_panels(paint_context,&splat,1,NULL);
}

static void splats_through_paint(void)
{
    SplatMounted m = {texture(),{2,1,1,1,0,false,ARGAND_RESULT_OK}};
    ArgandTree *tree;
    ArgandNodeId root, leaf;
    const ArgandPanelOptions panel = {.fill=RGB(0x000000u)};
    const ArgandPanelContentProvider provider = {.context=&m,.preferred={10,5},.paint=splat_paint};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&panel,&root) == ARGAND_RESULT_OK);
    CHECK(argand_panel_content_mount(tree,root,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&provider,&leaf) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,5}) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = argand_tree_frame(tree);
    for (int32_t y = 0; y < 2; ++y)
        for (int32_t x = 0; x < 4; ++x) {
            const ArgandCellView got = at(frame,2+x,1+y), want = at(m.source,x,y);
            CHECK(got.glyph.count == 1 && got.glyph.data[0] == want.glyph.data[0]);
            CHECK(same(got.style.background,want.style.background));
            CHECK(got.owner != 0 && got.owner != 99);
        }
    CHECK(same(at(frame,0,0).style.background,RGB(0x000000u)) && same(at(frame,6,1).style.background,RGB(0x000000u)));
    CHECK(argand_paint_splat_panels(NULL,NULL,0,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    argand_frame_destroy(m.source);
}

/* A wide glyph is drawn whole, with each cell's own background, or not at all. */
static bool wide_at(const ArgandFrame *frame, int32_t x, int32_t y)
{
    const ArgandCellView lead = at(frame,x,y);
    return lead.glyph.count == 3 && lead.glyph_columns == 2 && at(frame,x+1,y).lead.x == x;
}

static void wide_glyphs(void)
{
    ArgandFrame *source = texture(), *target = screen((ArgandCellSize){40,20});
    ArgandSurfaceView view;
    CHECK(argand_surface_root(target,&view) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(source,(ArgandCellPoint){1,0},(ArgandByteView){"\xe6\xbc\xa2",3},2,
                                 (ArgandCellStyle){.foreground=RGB(0xffffffu),.background=RGB(0x402010u)},0) == ARGAND_RESULT_OK);
    Flat whole = {0,0,4,2,1,1,1,false}, cut = {10,0,2,1,1,1,1,false}, narrow = {20,0,2,2,1,1,1,false};
    ArgandPanelMesh meshes[3] = {mesh_for(source,&whole,2,1),mesh_for(source,&cut,2,1),mesh_for(source,&narrow,2,1)};
    meshes[1].region = (ArgandCellRect){{0,0},{2,1}};               /* The region ends inside the glyph. */
    CHECK(argand_surface_project_meshes(&view,meshes,3,NULL) == ARGAND_RESULT_OK);
    CHECK(wide_at(target,1,0) && at(target,0,0).glyph.data[0] == 'A' && at(target,3,0).glyph.data[0] == 'D');
    CHECK(same(at(target,1,0).style.background,RGB(0x402010u)) && same(at(target,2,0).style.background,RGB(0x402010u)));
    CHECK(at(target,10,0).glyph.data[0] == 'A' && at(target,11,0).glyph.data[0] == '.');   /* The cell beneath shows through. */
    CHECK(at(target,12,0).glyph.data[0] == '.');                    /* Nothing beyond the mesh is written. */
    /* At half the width the cell beside shows another texel. */
    CHECK(at(target,20,0).glyph_columns < 2 && at(target,21,0).glyph_columns < 2);

    /* Splats: side by side, cut by the region, and squeezed into one column. */
    Spread one = {0,10,1,1,0,false,ARGAND_RESULT_OK}, part = {10,10,1,1,0,false,ARGAND_RESULT_OK},
           tight = {20,10,.5,1,0,false,ARGAND_RESULT_OK};
    ArgandPanelSplat splats3[3];
    Spread *const spreads[3] = {&one,&part,&tight};
    for (int i = 0; i < 3; ++i)
        splats3[i] = (ArgandPanelSplat){.source=source,.region={{0,0},{i == 1 ? 2 : 4,1}},.viewport={{0,0},{40,20}},
                                        .place=spread,.place_context=spreads[i],.max_extent={5,4},.owner=3};
    CHECK(argand_surface_splat_panels(&view,splats3,3,NULL) == ARGAND_RESULT_OK);
    CHECK(wide_at(target,1,10) && at(target,3,10).glyph.data[0] == 'D');
    CHECK(at(target,11,10).glyph_columns < 2 && at(target,12,10).glyph.data[0] == '.');
    for (int32_t x = 20; x < 23; ++x) CHECK(at(target,x,10).glyph_columns < 2);
    argand_frame_destroy(source);
    argand_frame_destroy(target);
}

int main(void)
{
    splats();
    splats_through_paint();
    identity_copy();
    perspective();
    depth_and_visibility();
    shading_and_atomicity();
    stock_opacity();
    wide_glyphs();
    through_paint();
    puts("panel mesh consumer ok");
    return 0;
}
