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

int main(void)
{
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
