#include <argand/backdrop.h>
#include <argand/graph_spatial.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"graph scene line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s),sizeof(s)-1})

static const ArgandRgba ground = {16,16,16,255};

static bool glyph_is(const ArgandFrame *frame, int32_t x, int32_t y, const char *utf8)
{
    ArgandCellView cell;
    OK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&cell));
    return cell.glyph.count == strlen(utf8) && !memcmp(cell.glyph.data,utf8,cell.glyph.count);
}

/* ---- card text and size ---- */

static void cards(void)
{
    ArgandGraphSceneRow row = {.text=TEXT("node"),.color={220,220,220,255},.indent=0,.width=0,.gap=0,.link=0};
    ArgandGraphSceneCard card = {.rows = &row, .row_count = 1, .bordered = true};
    ArgandCellSize size;
    OK(argand_graph_scene_card_size(&card,&size));
    CHECK(size.columns == 6 && size.rows == 3);
    /* A wide cluster takes two columns; a combining mark stays on its base. */
    row.text = TEXT("\xe6\xbc\xa2" "e\xcc\x81");
    OK(argand_graph_scene_card_size(&card,&size));
    CHECK(size.columns == 5);
    row.text = TEXT("abcdef");
    card.max_columns = 5;
    card.padding = (ArgandBoxInsets){.left=1,.top=0,.right=0,.bottom=0};
    row.gap = 2;
    card.min_rows = 9;
    OK(argand_graph_scene_card_size(&card,&size));
    CHECK(size.columns == 5 && size.rows == 9);
    card.min_rows = 0;
    OK(argand_graph_scene_card_size(&card,&size));
    CHECK(size.rows == 2+3+2);
    card.max_rows = 4;
    OK(argand_graph_scene_card_size(&card,&size));
    CHECK(size.rows == 4);
    card.min_rows = 5;
    CHECK(argand_graph_scene_card_size(&card,&size) == ARGAND_RESULT_INVALID_ARGUMENT);
    card.min_rows = card.max_rows = 0;
    card.rows = NULL;   /* A count with no rows. */
    CHECK(argand_graph_scene_card_size(&card,&size) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* 100 rows, more than the 48 the record once held: one line each. */
    ArgandGraphSceneRow hundred[100];
    for (int i = 0; i < 100; ++i) hundred[i] = (ArgandGraphSceneRow){.text=TEXT("r"),.color={220,220,220,255}};
    const ArgandGraphSceneCard tall = {.rows = hundred, .row_count = 100, .bordered = true};
    OK(argand_graph_scene_card_size(&tall,&size));
    CHECK(size.rows == 102 && size.columns == 3);
}

/* ---- stars drawn into the graph's layer raster (a backdrop target) ---- */

static ArgandResult one_star(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t index,
                             ArgandStar *out)
{
    (void)user; (void)view; (void)x; (void)y; (void)z; (void)index;
    *out = (ArgandStar){.position = {0,0,-10}};
    return ARGAND_RESULT_OK;
}

static ArgandResult one_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth,
                             ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    (void)user; (void)view; (void)star; (void)distance; (void)depth; (void)capacity;
    *out = (ArgandStarLook){.color = {200,100,50,255}, .mark_count = 2};
    marks[0] = (ArgandStarMark){.dx=0,.dy=0,.alpha=1,.scalar=0,.dot=false,.when=0};
    marks[1] = (ArgandStarMark){.dx=1,.dy=0,.alpha=.5,.scalar=0,.dot=false,.when=0};
    return ARGAND_RESULT_OK;
}

static ArgandResult at_sample(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                              bool *visible, double *x, double *y, double *depth)
{
    (void)user; (void)view; (void)camera; (void)world;
    *visible = true;
    *x = 2.7;
    *y = 1.2;
    *depth = 10;
    return ARGAND_RESULT_OK;
}

static void star_fragments(void)
{
    ArgandLayerRaster *raster;
    OK(argand_layer_raster_create(NULL,&(ArgandLayerRasterOptions){.cells = {2,1}, .sampling = ARGAND_GLYPHS_BRAILLE},&raster));
    OK(argand_layer_raster_clear(raster,ground));
    const ArgandStarfield stars = {.source = ARGAND_STARS_LIST, .count = 1, .output = ARGAND_STARS_DOTS, .star = one_star,
                                   .look = one_look, .project = at_sample};
    const ArgandBackdropView view = {.size = {2,1}, .camera = {.position={0,0,0},.yaw=0,.pitch=0,.roll=0}, .target = raster,
                                     .star_tag = {.owner=7,.role=ARGAND_LAYER_DETAIL,.priority=1,.sampling=ARGAND_GLYPHS_BRAILLE}};
    const ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = stars};
    OK(argand_backdrop_render(&layer,1,&view,NULL));
    ArgandSampledCell cell;
    OK(argand_layer_raster_cell(raster,(ArgandCellPoint){1,0},&cell));
    /* Samples (2,1) and (3,1): dots 2 and 5 of the second cell, owned by the star. */
    CHECK(cell.owner == 7 && cell.glyph_size == 3 && !memcmp(cell.glyph,"\xe2\xa0\x92",3));
    ArgandBackdropLayer glyphs = layer;
    glyphs.stars.output = ARGAND_STARS_GLYPHS;
    CHECK(argand_backdrop_render(&glyphs,1,&view,NULL) != ARGAND_RESULT_OK);
    argand_layer_raster_destroy(raster);
}

/* ---- the view ---- */

static int calls;
static ArgandResult restyle(void *user, const ArgandGraphSceneCardState *state, ArgandGraphSceneCard *card)
{
    CHECK(user == &calls);
    ++calls;
    if (state->selected) card->border = argand_border_glyphs(ARGAND_BORDER_DOUBLE);
    if (state->node == 3) card->hidden = true;
    return ARGAND_RESULT_OK;
}

/* A camera at the origin looking down -z, one world unit a sample at
 * depth 20 (focal 20), the view axis at sample (40, 40) of 80 x 80. */
static ArgandGraphSceneOptions scene_of_three(ArgandGraphSceneNode *nodes, ArgandGraphSceneEdge *edges)
{
    /* A brace initializer: a compound literal is not a constant to every compiler (MSVC refuses it). */
    static const ArgandGraphSceneRow row = {.text={"node",4},.color={220,220,220,255},.indent=0,.width=0,.gap=0,.link=0};
    const ArgandGraphSceneCard card = {.rows = &row, .row_count = 1,
                                       .bordered = true, .border_color = {120,200,200,255}, .fill = {20,32,42,255}};
    nodes[0] = (ArgandGraphSceneNode){.node={.id=1,.pinned=false,.position={-8,0,-20},.width=0,.height=0},.from={-8,0,-20},.card=card};
    nodes[1] = (ArgandGraphSceneNode){.node={.id=2,.pinned=false,.position={8,0,-20},.width=0,.height=0},.from={-8,0,-20},.card=card};
    nodes[2] = (ArgandGraphSceneNode){.node={.id=3,.pinned=false,.position={0,6,-20},.width=0,.height=0},.from={0,6,-20},.card=card};
    edges[0] = (ArgandGraphSceneEdge){.edge={.source=1,.target=2,.weight=0},.color={92,143,145,255},.opacity=.5,.selected_opacity=1,.tip=.5};
    return (ArgandGraphSceneOptions){.nodes = nodes, .node_count = 3, .edges = edges, .edge_count = 1, .fixed = true,
        .transition_start = 0, .transition_us = 1000000, .easing = ARGAND_LINEAR,
        .view = {.position={0,0,0},.right={1,0,0},.up={0,1,0},.forward={0,0,-1},.center={40,40},.focal=20,.scale=1,.near_plane=1,.far_plane=100,.orthographic=false},
        .raster = {.sampling = ARGAND_GLYPHS_HYBRID}, .background = ground,
        .edge_tag = {.owner=100,.role=ARGAND_LAYER_DETAIL,.priority=2,.sampling=ARGAND_GLYPHS_BRAILLE}, .tip_size = .1,
        .card = restyle, .user = &calls, .preferred = {40,20}};
}

static ArgandResult publish(ArgandTree *tree, ArgandTimeUs now)
{
    const ArgandResult r = argand_tree_tick(tree,now,ARGAND_MOTION_FULL);
    return r == ARGAND_RESULT_OK ? argand_tree_publish(tree,(ArgandCellSize){40,20}) : r;
}

static void view(void)
{
    ArgandGraphSceneNode nodes[3];
    ArgandGraphSceneEdge edges[1];
    ArgandGraphSceneOptions options = scene_of_three(nodes,edges);
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&options,&node));
    OK(publish(tree,500000));
    CHECK(calls == 3);
    const ArgandVec3 *positions;
    size_t count;
    OK(argand_graph_scene_positions(tree,node,&positions,&count));
    CHECK(count == 3 && positions[1].x == 0 && positions[0].x == -8);
    CHECK(argand_tree_next_update(tree).scheduled);
    OK(publish(tree,2000000));
    OK(argand_graph_scene_positions(tree,node,&positions,NULL));
    CHECK(positions[1].x == 8);
    /* Node 2 at (8,0,-20) projects to sample (48,40): its 6 x 3 card spans
     * cells 21..26 on rows 9..11. Node 3 is hidden. */
    const ArgandFrame *frame = argand_tree_frame(tree);
    CHECK(glyph_is(frame,21,9,"\xe2\x95\xad") && glyph_is(frame,22,10,"n"));
    ArgandGraphSceneHit hit;
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){23,10},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_NODE && hit.id == 2);
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){20,10},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_EDGE && hit.id == 1);
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){20,7},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_NONE);
    ArgandCellView cell;
    OK(argand_frame_cell(frame,(ArgandCellPoint){20,10},&cell));
    const ArgandRgba dim = cell.style.foreground;
    /* Selecting an end raises the edge to its selected opacity and restyles the card. */
    OK(argand_graph_scene_select(tree,node,2,0));
    OK(publish(tree,2100000));
    frame = argand_tree_frame(tree);
    OK(argand_frame_cell(frame,(ArgandCellPoint){20,10},&cell));
    CHECK(cell.style.foreground.green > dim.green);
    CHECK(glyph_is(frame,21,9,"\xe2\x95\x94"));
    CHECK(argand_graph_scene_select(tree,node,99,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A layout places the nodes when positions are not fixed. */
    options.fixed = false;
    options.view = (ArgandLayerCamera){0};
    options.transition_us = 0;
    OK(argand_graph_scene_set(tree,node,&options));
    OK(publish(tree,2200000));
    OK(argand_graph_scene_positions(tree,node,&positions,NULL));
    CHECK(positions[0].y > positions[1].y);
    /* Every easing the library has moves the graph and its focus. */
    for (int e = ARGAND_LINEAR; e <= ARGAND_SPRING; ++e) {
        options.easing = options.focus.easing = (ArgandEasing)e;
        OK(argand_graph_scene_set(tree,node,&options));
    }
    options.easing = (ArgandEasing)-1;
    CHECK(argand_graph_scene_set(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.easing = ARGAND_LINEAR;
    options.focus.easing = (ArgandEasing)1000;
    CHECK(argand_graph_scene_set(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.focus.easing = ARGAND_LINEAR;
    edges[0].edge.target = 42;
    CHECK(argand_graph_scene_set(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

/* A zero view means "fit the graph". The record has padding after its last
 * member, so whether it is zero must be decided by its members: a caller that
 * set every member to zero over bytes that were not zero asked for the fitted
 * view all the same. */
static size_t corners(const ArgandFrame *frame)
{
    size_t count = 0;
    for (int32_t y = 0; y < 20; ++y)
        for (int32_t x = 0; x < 40; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&cell));
            if (cell.glyph.count == 3 && !memcmp(cell.glyph.data,"\xe2\x95\xad",3)) ++count;  /* A card's corner. */
        }
    return count;
}

static size_t fitted_view(bool dirty_padding)
{
    ArgandGraphSceneNode nodes[3];
    ArgandGraphSceneEdge edges[1];
    ArgandGraphSceneOptions options = scene_of_three(nodes,edges);
    options.fixed = true;
    options.transition_us = 0;
    options.view = (ArgandLayerCamera){0};
    if (dirty_padding) {
        /* Every member is zero; the bytes after the last one are not. */
        const size_t end = offsetof(ArgandLayerCamera,orthographic) + sizeof options.view.orthographic;
        CHECK(end < sizeof options.view);
        memset((unsigned char *)&options.view + end,0xff,sizeof options.view - end);
    }
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&options,&node));
    OK(publish(tree,0));
    const size_t count = corners(argand_tree_frame(tree));
    argand_tree_destroy(tree);
    return count;
}

static void padding(void)
{
    const size_t clean = fitted_view(false);
    CHECK(clean > 0);
    CHECK(fitted_view(true) == clean);
}

/* A selection gathers the graph around the node in the view plane:
 * parents above, children below, over the focus duration; clearing it
 * returns the layout. A primary press on a card selects it. */
static void focus(void)
{
    ArgandGraphSceneNode nodes[3];
    ArgandGraphSceneEdge edges[1];
    ArgandGraphSceneOptions options = scene_of_three(nodes,edges);
    options.transition_us = 0;
    options.focus = (ArgandGraphSceneFocus){.enabled = true, .duration_us = 1000000, .easing = ARGAND_LINEAR,
                                            .anchor = {0,0,-20}, .min_card = {10,3}, .gap = {2,1}, .top = .5};
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&options,&node));
    OK(publish(tree,0));
    options.selected = 1;
    OK(argand_graph_scene_set(tree,node,&options));
    OK(publish(tree,1000000));
    const ArgandVec3 *p;
    OK(argand_graph_scene_positions(tree,node,&p,NULL));
    /* The selected node at the view centre at depth 20; its child one slot
     * (3 + 1 rows, 4 samples each) below; node 3, unrelated, below that. */
    CHECK(fabs(p[0].x) < 1e-9 && fabs(p[0].y) < 1e-9 && fabs(p[0].z+20) < 1e-9);
    CHECK(fabs(p[1].y+16) < 1e-9 && fabs(p[2].y+32) < 1e-9);
    /* Half way back after clearing. */
    options.selected = 0;
    OK(argand_graph_scene_set(tree,node,&options));
    OK(publish(tree,1500000));
    OK(argand_graph_scene_positions(tree,node,&p,NULL));
    CHECK(fabs(p[1].x-4) < 1e-9 && fabs(p[1].y+8) < 1e-9);
    OK(publish(tree,2500000));
    /* A press on node 2's card selects it and starts the motion. */
    ArgandEvent press = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = 2500000,
                         .data.pointer = {.id = 1, .position = {23,10}, .button = ARGAND_BUTTON_PRIMARY,
                                          .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
    ArgandDispatchResult result;
    OK(argand_tree_dispatch(tree,&press,(ArgandByteView){0},NULL,&result));
    uint64_t selected;
    OK(argand_graph_scene_selection(tree,node,&selected));
    CHECK(selected == 2 && result.consumed);
    ArgandEventIntentView intent;
    CHECK(argand_tree_peek_event_intent(tree,&intent));
    uint64_t decoded = 0;
    OK(argand_graph_scene_event_decode(intent,&decoded));
    CHECK(decoded == 2);
    argand_tree_pop_intent(tree);
    OK(publish(tree,3500000));
    OK(argand_graph_scene_positions(tree,node,&p,NULL));
    CHECK(fabs(p[1].x) < 1e-9 && fabs(p[1].y) < 1e-9);
    argand_tree_destroy(tree);
}

/* An overlay card draws over everything; a linked row hits as its node. */
static void overlays(void)
{
    ArgandGraphSceneNode nodes[3];
    ArgandGraphSceneEdge edges[1];
    ArgandGraphSceneOptions options = scene_of_three(nodes,edges);
    const ArgandGraphSceneRow panel_rows[2] = {{.text=TEXT("TITLE"),.color={200,200,200,255},.indent=0,.width=0,.gap=1,.link=0},
                                               {.text=TEXT("\xe6\xbc\xa2" "go"),.color={100,200,200,255},.indent=1,.width=0,.gap=0,.link=3}};
    const ArgandGraphSceneCard panel = {.rows = panel_rows,
                                        .row_count = 2, .padding = {.left=1,.top=0,.right=1,.bottom=0}, .bordered = true,
                                        .fill = {10,10,30,255}, .placed = true, .origin = {20,8}};
    options.overlays = &panel;
    options.overlay_count = 1;
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&options,&node));
    OK(publish(tree,2000000));
    const ArgandFrame *frame = argand_tree_frame(tree);
    /* Title on the first inner row; the linked row one gap below, indented
     * one cell, its wide glyph over two columns. */
    CHECK(glyph_is(frame,22,9,"T"));
    CHECK(glyph_is(frame,23,11,"\xe6\xbc\xa2") && glyph_is(frame,25,11,"g"));
    ArgandCellView wide;
    OK(argand_frame_cell(frame,(ArgandCellPoint){23,11},&wide));
    CHECK(wide.glyph_columns == 2);
    ArgandGraphSceneHit hit;
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){25,11},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_NODE && hit.id == 3);
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){22,9},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_OVERLAY && hit.id == 1);
    /* Scrolled two lines under a fixed title: the linked row moves up to
     * the clip's first line, its gap row is gone, and the title stays. */
    ArgandGraphSceneCard scrolled = panel;
    ArgandGraphSceneRow scrolled_rows[2] = {panel_rows[0], panel_rows[1]};
    scrolled_rows[0].gap = 2;
    scrolled.rows = scrolled_rows;
    scrolled.fixed_rows = 1;
    scrolled.scroll = 2;
    options.overlays = &scrolled;
    OK(argand_graph_scene_set(tree,node,&options));
    OK(publish(tree,2100000));
    frame = argand_tree_frame(tree);
    CHECK(glyph_is(frame,22,9,"T") && glyph_is(frame,25,10,"g"));
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){25,10},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_NODE && hit.id == 3);
    scrolled.scroll = 3;
    OK(argand_graph_scene_set(tree,node,&options));
    OK(publish(tree,2200000));
    frame = argand_tree_frame(tree);
    CHECK(!glyph_is(frame,25,9,"g") && glyph_is(frame,22,9,"T"));
    OK(argand_graph_scene_hit(tree,node,(ArgandCellPoint){25,9},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_OVERLAY);
    argand_tree_destroy(tree);
}

/* A scene document's overlay card with 60 rows, more than the 48 the record
 * once held: each row draws its own letter on its own line. */
static void scene_rows(void)
{
    enum { ROWS = 60 };
    char doc[8192];
    int at = snprintf(doc,sizeof doc,"{\"op\":\"graph-scene\",\"id\":\"v\",\"fixed\":true,\"overlays\":[{\"placed\":true,\"rows\":[");
    for (int i = 0; i < ROWS; ++i)
        at += snprintf(doc + at,sizeof doc - (size_t)at,"%s{\"text\":\"%c\",\"color\":\"#ffffff\"}",i ? "," : "",'a' + i % 26);
    snprintf(doc + at,sizeof doc - (size_t)at,"]}]}");
    ArgandScene *scene;
    OK(argand_scene_create(NULL,NULL,&scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    const ArgandResult accepted = argand_scene_command(scene,(ArgandByteView){doc,strlen(doc)});
    if (accepted != ARGAND_RESULT_OK) fprintf(stderr,"scene refused: %s\n",argand_scene_error(scene));
    CHECK(accepted == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    OK(argand_scene_advance(scene,0,ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene,(ArgandCellSize){8,ROWS + 4},&frame));
    for (int i = 0; i < ROWS; ++i) {
        const char want[2] = {(char)('a' + i % 26),0};
        CHECK(glyph_is(frame,0,i,want));
    }
    argand_scene_destroy(scene);
}

/* The limits are the layout's: a scene refuses a list past one by name, takes more when raised, and the focus
 * motion arranges more nodes than the stock limit. */
static void many_nodes(void)
{
    enum { MANY = 600 };
    static char doc[65536];
    size_t at = (size_t)snprintf(doc,sizeof doc,"{\"op\":\"graph-scene\",\"id\":\"v\",\"fixed\":true,\"nodes\":[");
    for (int i = 1; i <= MANY; ++i)
        at += (size_t)snprintf(doc + at,sizeof doc - at,"%s{\"id\":%d,\"position\":[%d,0,-20]}",i > 1 ? "," : "",i,i % 40);
    snprintf(doc + at,sizeof doc - at,"]}");
    ArgandScene *scene;
    OK(argand_scene_create(NULL,NULL,&scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    CHECK(argand_scene_command(scene,(ArgandByteView){doc,strlen(doc)}) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene),"600 nodes: at most 512 (layout.maxNodes)"));
    char *nodes = strstr(doc,"\"nodes\"");
    memmove(nodes + 26,nodes,strlen(nodes) + 1);
    memcpy(nodes,"\"layout\":{\"maxNodes\":600},",26);
    const ArgandResult raised = argand_scene_command(scene,(ArgandByteView){doc,strlen(doc)});
    if (raised != ARGAND_RESULT_OK) fprintf(stderr,"scene refused: %s\n",argand_scene_error(scene));
    CHECK(raised == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);

    static ArgandGraphSceneNode many[MANY];
    ArgandGraphSceneNode three[3];
    ArgandGraphSceneEdge edges[1];
    ArgandGraphSceneOptions options = scene_of_three(three,edges);
    for (size_t i = 0; i < MANY; ++i) {
        many[i] = three[i % 3];
        many[i].node.id = i + 1;
    }
    options.nodes = many;
    options.node_count = MANY;
    options.transition_us = 0;
    options.focus = (ArgandGraphSceneFocus){.enabled = true, .duration_us = 0, .easing = ARGAND_LINEAR,
                                            .anchor = {0,0,-20}, .min_card = {10,3}, .gap = {2,1}, .top = .5};
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL,&tree));
    CHECK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&options,&node) == ARGAND_RESULT_OUT_OF_RANGE);
    options.layout.max_nodes = MANY;
    OK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&options,&node));
    OK(publish(tree,0));
    options.selected = 1;
    OK(argand_graph_scene_set(tree,node,&options));
    OK(publish(tree,1000000));
    const ArgandVec3 *p;
    size_t count = 0;
    OK(argand_graph_scene_positions(tree,node,&p,&count));
    /* The selected node at the view centre, as with three. */
    CHECK(count == MANY && fabs(p[0].x) < 1e-9 && fabs(p[0].y) < 1e-9 && fabs(p[0].z+20) < 1e-9);
    argand_tree_destroy(tree);
    calls = 0; /* The cards restyled here are not the next test's. */
}

/* Two nodes far from each other on one height, with one edge of their own look. The camera is above the middle. */
typedef struct Looks { ArgandGraphSceneNode nodes[4]; ArgandGraphSceneEdge edges[3]; ArgandGraphSceneOptions options; } Looks;
static const ArgandCellSize looks_size = {60,24};

static void looks(Looks *l, size_t edges)
{
    static const ArgandGraphSceneRow row = {.text={"n",1},.color={200,200,200,255}};
    *l = (Looks){.nodes={{.node={.id=1,.position={-20,0,0}}},{.node={.id=2,.position={20,0,0}}},{.node={.id=3,.position={0,12,0}}},{.node={.id=4,.position={0,-12,0}}}}};
    for (size_t i = 0; i < 4; ++i) l->nodes[i].card = (ArgandGraphSceneCard){.rows=&row,.row_count=1};
    l->edges[0] = (ArgandGraphSceneEdge){.edge={.source=1,.target=2},.color={90,120,200,255}};
    l->edges[1] = (ArgandGraphSceneEdge){.edge={.source=3,.target=4},.color={200,90,90,255}};
    l->options = (ArgandGraphSceneOptions){.nodes=l->nodes,.node_count=4,.edges=l->edges,.edge_count=edges,.fixed=true,.background={0,0,0,255},
        .view={.position={0,0,60},.right={1,0,0},.up={0,1,0},.forward={0,0,-1},.center={60,48},.focal=120,.scale=1,.near_plane=1,.far_plane=500},
        .edge_tag={.owner=100,.role=ARGAND_LAYER_DETAIL,.priority=2,.sampling=ARGAND_GLYPHS_BRAILLE}};
}

static ArgandTree *shown(const Looks *l, ArgandTimeUs now, ArgandMotionPolicy motion, ArgandNodeId *view)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},&l->options,view));
    OK(argand_tree_tick(tree,now,motion));
    OK(argand_tree_publish(tree,looks_size));
    return tree;
}

/* The dots of the braille characters of one column of cells. */
static unsigned dots_down(const ArgandTree *tree, int32_t x)
{
    unsigned dots = 0;
    for (int32_t y = 0; y < (int32_t)looks_size.rows; ++y) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&cell));
        const unsigned char *g = (const unsigned char *)cell.glyph.data;
        if (cell.glyph.count != 3 || g[0] != 0xe2 || (g[1]&0xfc) != 0xa0) continue;
        for (unsigned bits = (g[1]&3u)<<6|(g[2]&0x3fu); bits; bits &= bits-1) ++dots;
    }
    return dots;
}

static int32_t find_text(const ArgandTree *tree, int32_t y, const char *words)
{
    for (int32_t x = 0; x < (int32_t)looks_size.columns; ++x) {
        size_t n = 0;
        ArgandCellView cell;
        while (words[n] && argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x+(int32_t)n,y},&cell) == ARGAND_RESULT_OK &&
               cell.glyph.count == 1 && cell.glyph.data[0] == words[n]) ++n;
        if (!words[n]) return x;
    }
    return -1;
}

static bool same_ink(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

/* The columns of the middle row in which a color is drawn: first and last, or -1. */
static void lit_columns(const ArgandTree *tree, ArgandRgba color, int32_t out[2])
{
    out[0] = out[1] = -1;
    for (int32_t x = 0; x < (int32_t)looks_size.columns; ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,12},&cell));
        if (!same_ink(cell.style.foreground,color)) continue;
        if (out[0] < 0) out[0] = x;
        out[1] = x;
    }
}

static void edge_width(void)
{
    ArgandNodeId view;
    Looks l;
    for (unsigned width = 0; width <= 5; ++width) {
        looks(&l,1);
        l.edges[0].width = width;
        ArgandTree *tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
        CHECK(dots_down(tree,20) == 2*(width ? width : 1));     /* Across a level line, in the two columns of a cell. */
        argand_tree_destroy(tree);
        /* As wide where the line stands upright: it is samples that count, so in the columns. */
        looks(&l,2);
        l.options.edges = &l.edges[1];
        l.options.edge_count = 1;
        l.edges[1].width = width;
        tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
        unsigned most = 0;
        for (int32_t x = 0; x < (int32_t)looks_size.columns; ++x) most += dots_down(tree,x);
        /* The cards at its ends are one cell wide, and hide two of the lines there. */
        CHECK(most >= 44*(width ? width : 1) && most <= 49*(width ? width : 1));
        argand_tree_destroy(tree);
    }
    /* A line toward the camera has no side; and one that goes through behind it is drawn as far as it is seen. */
    looks(&l,1);
    l.edges[0].width = 4;
    l.nodes[0].node.position = (ArgandVec3){0,0,-20};
    l.nodes[1].node.position = (ArgandVec3){0,0,20};
    argand_tree_destroy(shown(&l,0,ARGAND_MOTION_FULL,&view));
    l.nodes[1].node.position = (ArgandVec3){10,0,90};
    ArgandTree *tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    CHECK(dots_down(tree,45) == 8);
    argand_tree_destroy(tree);
}

static void edge_label(void)
{
    ArgandNodeId view;
    ArgandGraphSceneHit hit;
    Looks l;
    looks(&l,2);
    l.edges[0].label = (ArgandByteView){"across",6};
    l.edges[0].opacity = .3;
    l.edges[1].label = (ArgandByteView){"down",4};
    l.edges[1].label_color = (ArgandRgba){10,250,20,255};
    ArgandTree *tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    /* The first has the middle; the other, which crosses it there, goes a third of the way along its own. */
    const int32_t x = find_text(tree,12,"across");
    CHECK(x == 27);
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,12},&cell));
    CHECK(same_ink(cell.style.foreground,l.edges[0].color));    /* Not as faint as its line. */
    for (int32_t side = -1; side <= 6; side += 7) {             /* A cell of air on either side. */
        OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x+side,12},&cell));
        CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == ' ');
        OK(argand_graph_scene_hit(tree,view,(ArgandCellPoint){x+side,12},&hit));
        CHECK(hit.kind == ARGAND_GRAPH_HIT_EDGE && hit.id == 1);
    }
    int32_t row = 0;
    while (row < 12 && find_text(tree,row,"down") < 0) ++row;
    CHECK(row > 4 && row < 12);
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){find_text(tree,row,"down"),row},&cell));
    CHECK(same_ink(cell.style.foreground,l.edges[1].label_color));
    OK(argand_graph_scene_hit(tree,view,(ArgandCellPoint){find_text(tree,row,"down"),row},&hit));
    CHECK(hit.kind == ARGAND_GRAPH_HIT_EDGE && hit.id == 2);
    argand_tree_destroy(tree);
    /* The wider edge chooses first. */
    l.edges[1].width = 3;
    tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    CHECK(find_text(tree,12,"down") == 28 && find_text(tree,12,"across") > 0 && find_text(tree,12,"across") != 27);
    argand_tree_destroy(tree);
    /* A card in the middle: a third of the way. Cards everywhere, or no room for the words: nowhere. */
    looks(&l,1);
    l.edges[0].label = (ArgandByteView){"across",6};
    l.nodes[2].node.position = (ArgandVec3){0,0,0};
    tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    CHECK(find_text(tree,12,"across") >= 0 && find_text(tree,12,"across") < 24);
    argand_tree_destroy(tree);
    l.nodes[2].card.min_columns = 40;
    tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    CHECK(find_text(tree,12,"across") < 0);
    argand_tree_destroy(tree);
    looks(&l,1);
    l.edges[0].label = (ArgandByteView){"words that are longer than the whole of the view is wide, and so stay away",73};
    tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    CHECK(find_text(tree,12,"words") < 0);
    argand_tree_destroy(tree);
}

static void edge_light(void)
{
    const ArgandRgba yellow = {250,240,40,255};
    ArgandNodeId view;
    Looks l;
    looks(&l,1);
    l.edges[0].pulse_us = 1000000;
    l.edges[0].pulse_color = yellow;
    ArgandTree *tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    int32_t last[2] = {-1,-1};
    for (unsigned i = 1; i < 10; ++i) {
        CHECK(argand_tree_next_update(tree).scheduled);
        OK(argand_tree_tick(tree,i*100000,ARGAND_MOTION_FULL));
        CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
        OK(argand_tree_publish(tree,looks_size));
        int32_t at[2];
        lit_columns(tree,yellow,at);
        CHECK(at[0] >= 10 && at[1] >= at[0] && at[1]-at[0] <= 7 && at[1] <= 50);
        CHECK(at[0] > last[0] || i == 1 || at[1] > last[1]);
        last[0] = at[0];
        last[1] = at[1];
        CHECK(dots_down(tree,at[0]) == 2);                      /* The light is the line, not a second one on it. */
    }
    /* Reduced motion: one more picture without the light, and rest. */
    OK(argand_tree_tick(tree,950000,ARGAND_MOTION_REDUCED));
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT && !argand_tree_next_update(tree).scheduled);
    OK(argand_tree_publish(tree,looks_size));
    lit_columns(tree,yellow,last);
    CHECK(last[0] < 0);
    argand_tree_destroy(tree);
    /* Half a way ahead; and white where no color is given. */
    l.edges[0].pulse_phase = .5;
    l.edges[0].pulse_color = (ArgandRgba){0};
    tree = shown(&l,0,ARGAND_MOTION_FULL,&view);
    lit_columns(tree,(ArgandRgba){255,255,255,255},last);
    CHECK(last[0] > 24 && last[1] < 36);
    argand_tree_destroy(tree);
}

static void edge_refused(void)
{
    ArgandTree *tree;
    ArgandNodeId view = {0};
    OK(argand_tree_create(NULL,&tree));
    const ArgandGraphSceneEdge wrong[] = {{.width=-1},{.width=33},{.width=NAN},{.label={NULL,3}},{.pulse_phase=1.5},{.pulse_phase=-.1},{.pulse_phase=NAN}};
    for (size_t i = 0; i < sizeof(wrong)/sizeof(*wrong); ++i) {
        Looks l;
        looks(&l,1);
        const ArgandGraphSpatialEdge ends = l.edges[0].edge;
        l.edges[0] = wrong[i];
        l.edges[0].edge = ends;
        CHECK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},&l.options,&view) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(!view.tree);
    }
    argand_tree_destroy(tree);
}

/* The tick at which a motion is over asks for the picture of its end: a program that publishes only what is pending gets it. */
static void last_frame(void)
{
    const ArgandGraphSceneNode node = {.node={.id=1,.position={20,0,0}},.from={-20,0,0}};
    const ArgandGraphSceneOptions options = {.nodes=&node,.node_count=1,.fixed=true,.transition_us=1000000};
    for (int reduced = 0; reduced < 2; ++reduced) {
        ArgandTree *tree;
        ArgandNodeId view;
        CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
        CHECK(argand_graph_scene_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){0},&options,&view) == ARGAND_RESULT_OK);
        CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,10}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_tick(tree,500000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,10}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_tick(tree,reduced ? 600000 : 1500000,reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,10}) == ARGAND_RESULT_OK);
        const ArgandVec3 *positions;
        CHECK(argand_graph_scene_positions(tree,view,&positions,NULL) == ARGAND_RESULT_OK && positions[0].x == 20);
        /* And then it rests. */
        CHECK(!argand_tree_next_update(tree).scheduled);
        CHECK(argand_tree_tick(tree,2000000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
        CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
        argand_tree_destroy(tree);
    }
}

int main(void)
{
    edge_width();
    edge_label();
    edge_light();
    edge_refused();
    last_frame();
    cards();
    many_nodes();
    scene_rows();
    star_fragments();
    view();
    padding();
    focus();
    overlays();
    puts("graph scene ok");
    return 0;
}
