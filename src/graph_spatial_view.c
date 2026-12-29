#include <argand/graph_spatial.h>
#include <argand/event_rules.h>
#include <argand/paint_mix.h>
#include <argand/text_layout.h>

#include "animation_internal.h"
#include "component_internal.h"
#include "pins_internal.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"
#include "reading_internal.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

/* A graph drawn in world space: edges as layered fragments, cards over
 * them as terminal cells, nearest last, overlays on top. */

typedef struct LinkSpan { ArgandCellRect rect; uint64_t node; } LinkSpan;

typedef struct SceneView {
    ArgandAllocator allocator;
    ArgandGraphSceneOptions options;
    ArgandVec3 *targets, *current, *from;  /* Per node. */
    ArgandTimeUs start, duration;          /* The motion from `from` to the targets. */
    ArgandEasing easing;
    bool focusing;                      /* The motion is a selection's. */
    bool under_way;                     /* The last picture was one of a motion or had a light in it: another is due when
                                         * that is over. */
    size_t *ends;                       /* Two node indices per edge. */
    ArgandLayerRaster *raster;          /* Last frame, kept for hits. */
    ArgandLayerCamera drawn;              /* Its view. */
    ArgandCellRect *rects;              /* Cards and the labels of edges drawn last frame, in drawing order... */
    size_t *rect_nodes;                 /* ...and the node index, the node count + edge index, or SIZE_MAX - overlay. */
    size_t rect_count, rect_capacity;
    LinkSpan *links;
    size_t link_count, link_capacity;
    ArgandCellRect clip;
    ArgandNodeId mount;
} SceneView;

ARGAND_DECLARE_ALIGNMENT(SceneView);
ARGAND_DECLARE_ALIGNMENT(ArgandVec3);
ARGAND_DECLARE_ALIGNMENT(size_t);
ARGAND_DECLARE_ALIGNMENT(ArgandCellRect);
ARGAND_DECLARE_ALIGNMENT(LinkSpan);
ARGAND_DECLARE_ALIGNMENT(ArgandGraphSpatialNode);
ARGAND_DECLARE_ALIGNMENT(ArgandGraphSpatialEdge);
ARGAND_DECLARE_ALIGNMENT(ArgandGraphSpatialPlacement);

/* ---- card text, laid out by clusters ---- */

static ArgandWidthPolicy width_policy(const ArgandGraphSceneCard *card)
{
    return (ArgandWidthPolicy){.ambiguous=card->width.ambiguous ? card->width.ambiguous : ARGAND_WIDTH_ONE,
                               .emoji=card->width.emoji ? card->width.emoji : ARGAND_WIDTH_ONE};
}

static ArgandResult row_layout(const ArgandGraphSceneCard *card, ArgandByteView text, uint32_t width, ArgandTextLayout **out)
{
    const ArgandTextLayoutOptions options = {
        .width = width_policy(card), .bounds = {.columns={.min=0,.max=width ? width : UINT32_MAX,.bounded=width != 0},.rows={.min=0,.max=UINT32_MAX,.bounded=false}},
        .wrap = width ? ARGAND_WRAP_CLUSTER : ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
        .base_direction = ARGAND_DIRECTION_LTR, .tab_stop = 1};
    return argand_text_layout_create_borrowed(NULL,text,&options,out);
}

/* Natural width and wrapped line count of a row. */
static ArgandResult row_measure(const ArgandGraphSceneCard *card, ArgandByteView text, uint32_t width, uint32_t *columns,
                                uint32_t *lines)
{
    ArgandTextLayout *layout = NULL;
    ArgandResult status = row_layout(card,text,width,&layout);
    if (status != ARGAND_RESULT_OK) return status;
    const ArgandCellSize size = argand_text_layout_size(layout);
    argand_text_layout_destroy(layout);
    if (columns) *columns = size.columns;
    if (lines) *lines = size.rows ? size.rows : 1;
    return ARGAND_RESULT_OK;
}

static uint32_t sub_floor(uint32_t a, uint64_t b, uint32_t floor_value)
{
    return a > b && a-b >= floor_value ? (uint32_t)(a-b) : floor_value;
}

/* A row's wrap width inside an inner width. */
static uint32_t row_width(const ArgandGraphSceneRow *row, uint32_t inner)
{
    uint32_t width = sub_floor(inner,row->indent,1);
    if (row->width && row->width < width) width = row->width;
    return width;
}

typedef struct Frame { uint32_t left, top, right, bottom; } Frame;
static Frame frame_of(const ArgandGraphSceneCard *card)
{
    const uint32_t b = card->bordered ? 1 : 0;
    return (Frame){card->padding.left+b,card->padding.top+b,card->padding.right+b,card->padding.bottom+b};
}

static ArgandResult card_size(const ArgandGraphSceneCard *card, ArgandCellSize *out)
{
    const Frame f = frame_of(card);
    const uint64_t sides = (uint64_t)f.left+f.right;
    uint64_t width = sides;
    for (uint32_t i = 0; i < card->row_count; ++i) {
        uint32_t natural;
        const ArgandResult status = row_measure(card,card->rows[i].text,0,&natural,NULL);
        if (status != ARGAND_RESULT_OK) return status;
        const uint64_t measure = natural+(uint64_t)card->rows[i].indent+sides;
        if (measure > width) width = measure;
    }
    if (width < card->min_columns) width = card->min_columns;
    if (card->max_columns && width > card->max_columns) width = card->max_columns;
    if (width > UINT32_MAX) width = UINT32_MAX;
    const uint32_t inner = width > sides ? (uint32_t)(width-sides) : 1;
    uint64_t height = (uint64_t)f.top+f.bottom;
    for (uint32_t i = 0; i < card->row_count; ++i) {
        uint32_t lines;
        const ArgandResult status = row_measure(card,card->rows[i].text,row_width(&card->rows[i],inner),NULL,&lines);
        if (status != ARGAND_RESULT_OK) return status;
        height += lines+(uint64_t)card->rows[i].gap;
    }
    if (height < card->min_rows) height = card->min_rows;
    if (card->max_rows && height > card->max_rows) height = card->max_rows;
    *out = (ArgandCellSize){(uint32_t)width,height > UINT32_MAX ? UINT32_MAX : (uint32_t)height};
    return ARGAND_RESULT_OK;
}

static bool valid_unit(double v) { return v >= 0 && v <= 1; }

static bool valid_card(const ArgandGraphSceneCard *card)
{
    if ((card->row_count && !card->rows) || !valid_unit(card->fill_opacity) ||
        !valid_unit(card->ink_opacity) || (card->max_columns && card->max_columns < card->min_columns) ||
        (card->max_rows && card->max_rows < card->min_rows) ||
        (card->width.ambiguous && card->width.ambiguous != ARGAND_WIDTH_ONE && card->width.ambiguous != ARGAND_WIDTH_TWO) ||
        (card->width.emoji && card->width.emoji != ARGAND_WIDTH_ONE && card->width.emoji != ARGAND_WIDTH_TWO)) return false;
    for (uint32_t i = 0; i < card->row_count; ++i)
        if (card->rows[i].text.count && !card->rows[i].text.data) return false;
    return true;
}

ArgandResult argand_graph_scene_card_size(const ArgandGraphSceneCard *card, ArgandCellSize *out)
{
    if (!card || !out || !valid_card(card)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return card_size(card,out);
}

/* ---- drawing cards with the encoded-sRGB mix ---- */

typedef struct Ink {
    ArgandPaintContext *paint;
    ArgandCellRect clip;             /* Intersected with each card's own bounds. */
    ArgandMixOptions mix;            /* Tinted ink, the card's glyph widths. */
} Ink;

static bool within(ArgandCellRect r, int64_t x, int64_t y)
{
    return x >= r.origin.x && y >= r.origin.y && x < (int64_t)r.origin.x+r.size.columns &&
           y < (int64_t)r.origin.y+r.size.rows;
}

static ArgandCellRect intersect(ArgandCellRect a, ArgandCellRect b)
{
    const int64_t x0 = a.origin.x > b.origin.x ? a.origin.x : b.origin.x;
    const int64_t y0 = a.origin.y > b.origin.y ? a.origin.y : b.origin.y;
    const int64_t ax = (int64_t)a.origin.x+a.size.columns, bx = (int64_t)b.origin.x+b.size.columns;
    const int64_t ay = (int64_t)a.origin.y+a.size.rows, by = (int64_t)b.origin.y+b.size.rows;
    const int64_t x1 = ax < bx ? ax : bx, y1 = ay < by ? ay : by;
    if (x1 <= x0 || y1 <= y0) return (ArgandCellRect){{0,0},{0,0}};
    return (ArgandCellRect){{(int32_t)x0,(int32_t)y0},{(uint32_t)(x1-x0),(uint32_t)(y1-y0)}};
}

static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};

/* A glyph over the color its cell showed. */
static ArgandResult ink(const Ink *k, int64_t x, int64_t y, ArgandByteView glyph, uint32_t columns, ArgandRgba color,
                        double alpha)
{
    if (alpha <= 0 || !within(k->clip,x,y) || (columns > 1 && !within(k->clip,x+columns-1,y))) return ARGAND_RESULT_OK;
    return argand_paint_mix_cell(k->paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},glyph,(ArgandTint){.color=color,.alpha=alpha},
                                 (ArgandTint){.color={0,0,0,0},.alpha=0},&k->mix);
}

static ArgandResult panel(const Ink *k, ArgandCellRect r, ArgandRgba color, double alpha)
{
    const ArgandCellRect area = intersect(r,k->clip);
    if (!area.size.columns) return ARGAND_RESULT_OK;
    ArgandResult status = argand_paint_mix_fill(k->paint,area,color,alpha,&tinted);
    for (int64_t y = area.origin.y; status == ARGAND_RESULT_OK && y < (int64_t)area.origin.y+area.size.rows; ++y)
        for (int64_t x = area.origin.x; status == ARGAND_RESULT_OK && x < (int64_t)area.origin.x+area.size.columns; ++x) {
            ArgandCellView cell;
            if (!argand_paint_peek(k->paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell)) continue;
            status = ink(k,x,y,(ArgandByteView){" ",1},1,cell.style.background,1);
        }
    return status;
}

static ArgandByteView stroke(const ArgandGlyph *glyph, const char *stock)
{
    return glyph->length ? (ArgandByteView){glyph->utf8,glyph->length} : (ArgandByteView){stock,strlen(stock)};
}

static ArgandResult box(const Ink *k, ArgandCellRect r, const ArgandBorderGlyphs *g, ArgandRgba color, double t)
{
    if (!r.size.columns || !r.size.rows) return ARGAND_RESULT_OK;
    const ArgandByteView h = stroke(&g->horizontal,"\xe2\x94\x80"), v = stroke(&g->vertical,"\xe2\x94\x82");
    const int64_t x = r.origin.x, y = r.origin.y, right = x+r.size.columns-1, bottom = y+r.size.rows-1;
    ArgandResult status = ARGAND_RESULT_OK;
    for (int64_t xx = x+1; xx < right && status == ARGAND_RESULT_OK; ++xx) {
        status = ink(k,xx,y,h,1,color,t);
        if (status == ARGAND_RESULT_OK && r.size.rows > 1) status = ink(k,xx,bottom,h,1,color,t);
    }
    for (int64_t yy = y+1; yy < bottom && status == ARGAND_RESULT_OK; ++yy) {
        status = ink(k,x,yy,v,1,color,t);
        if (status == ARGAND_RESULT_OK && r.size.columns > 1) status = ink(k,right,yy,v,1,color,t);
    }
    if (status == ARGAND_RESULT_OK) status = ink(k,x,y,stroke(&g->top_left,"\xe2\x95\xad"),1,color,t);
    if (status == ARGAND_RESULT_OK && r.size.columns > 1)
        status = ink(k,right,y,stroke(&g->top_right,"\xe2\x95\xae"),1,color,t);
    if (status == ARGAND_RESULT_OK && r.size.rows > 1) {
        status = ink(k,x,bottom,stroke(&g->bottom_left,"\xe2\x95\xb0"),1,color,t);
        if (status == ARGAND_RESULT_OK && r.size.columns > 1)
            status = ink(k,right,bottom,stroke(&g->bottom_right,"\xe2\x95\xaf"),1,color,t);
    }
    return status;
}

static ArgandRgba opaque(ArgandRgba c) { return (ArgandRgba){c.red,c.green,c.blue,255}; }

static ArgandResult remember_link(SceneView *v, ArgandCellRect rect, uint64_t node)
{
    if (v->link_count == v->link_capacity) {
        const size_t capacity = v->link_capacity ? v->link_capacity*2 : 16;
        LinkSpan *grown = argand_allocate(&v->allocator,capacity*sizeof(LinkSpan),ARGAND_ALIGNMENT(LinkSpan));
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (v->link_count) memcpy(grown,v->links,v->link_count*sizeof(LinkSpan));
        argand_release(&v->allocator,v->links,v->link_capacity*sizeof(LinkSpan),ARGAND_ALIGNMENT(LinkSpan));
        v->links = grown;
        v->link_capacity = capacity;
    }
    v->links[v->link_count++] = (LinkSpan){rect,node};
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_card(SceneView *v, ArgandPaintContext *paint, ArgandCellRect clip, const ArgandGraphSceneCard *card,
                              ArgandCellRect r)
{
    const double fill = card->fill_opacity ? card->fill_opacity : 1, ink_t = card->ink_opacity ? card->ink_opacity : 1;
    Ink k = {paint,intersect(clip,r),tinted};
    k.mix.width = width_policy(card);
    ArgandResult status = ARGAND_RESULT_OK;
    if (card->fill.alpha) status = panel(&k,r,opaque(card->fill),card->fill.alpha/255.0*fill);
    if (status == ARGAND_RESULT_OK && card->bordered)
        status = box(&k,r,&card->border,opaque(card->border_color),card->border_color.alpha/255.0*ink_t);
    const Frame f = frame_of(card);
    const uint32_t inner = r.size.columns > (uint64_t)f.left+f.right ? r.size.columns-f.left-f.right : 1;
    /* Text stays inside the frame. */
    const ArgandCellRect interior = {{(int32_t)((int64_t)r.origin.x+(card->bordered ? 1 : 0)),
                                      (int32_t)((int64_t)r.origin.y+(card->bordered ? 1 : 0))},
                                     {sub_floor(r.size.columns,card->bordered ? 2 : 0,0),
                                      sub_floor(r.size.rows,card->bordered ? 2 : 0,0)}};
    k.clip = intersect(k.clip,interior);
    const ArgandCellRect inside = k.clip;
    int64_t row = (int64_t)r.origin.y+f.top;
    for (uint32_t i = 0; i < card->row_count && status == ARGAND_RESULT_OK; ++i) {
        const ArgandGraphSceneRow *line = &card->rows[i];
        if (i == card->fixed_rows && card->fixed_rows) {
            /* Scrolled content: clipped below the fixed rows' last line. */
            const int64_t top = row-(int64_t)card->rows[i-1].gap;
            const int64_t bottom = (int64_t)inside.origin.y+inside.size.rows;
            k.clip = top < bottom ? intersect(inside,(ArgandCellRect){{inside.origin.x,(int32_t)top},
                                                                 {inside.size.columns,(uint32_t)(bottom-top)}}) :
                                    (ArgandCellRect){{0,0},{0,0}};
        }
        if (i == card->fixed_rows) row -= card->scroll;
        const uint32_t width = row_width(line,inner);
        const int64_t x0 = (int64_t)r.origin.x+f.left+line->indent;
        ArgandTextLayout *layout = NULL;
        status = row_layout(card,line->text,width,&layout);
        const size_t clusters = layout ? argand_text_layout_cluster_count(layout) : 0;
        for (size_t c = 0; c < clusters && status == ARGAND_RESULT_OK; ++c) {
            ArgandClusterView cluster;
            status = argand_text_layout_cluster(layout,c,&cluster);
            if (status != ARGAND_RESULT_OK || !cluster.glyph.count) continue;
            status = ink(&k,x0+cluster.position.x,row+cluster.position.y,cluster.glyph,cluster.columns,
                         opaque(line->color),line->color.alpha/255.0*ink_t);
            if (status == ARGAND_RESULT_OK && line->link) {
                const ArgandCellRect span = intersect(k.clip,(ArgandCellRect){{(int32_t)(x0+cluster.position.x),
                    (int32_t)(row+cluster.position.y)},{cluster.columns,1}});
                if (span.size.columns) status = remember_link(v,span,line->link);
            }
        }
        const ArgandCellSize size = layout ? argand_text_layout_size(layout) : (ArgandCellSize){0,0};
        argand_text_layout_destroy(layout);
        row += (size.rows ? size.rows : 1)+(int64_t)line->gap;
    }
    return status;
}

/* ---- options and state ---- */

static size_t find(const ArgandGraphSceneOptions *o, uint64_t id)
{
    for (size_t i = 0; i < o->node_count; ++i) if (o->nodes[i].node.id == id) return i;
    return SIZE_MAX;
}

static bool finite3(ArgandVec3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

/* Zero means "fit the graph". Decided by the members: the record has padding
 * after its last one, and a caller's padding is whatever was on its stack. */
static bool zero_vec(ArgandVec3 v) { return v.x == 0 && v.y == 0 && v.z == 0; }

static bool zero_view(const ArgandLayerCamera *view)
{
    return zero_vec(view->position) && zero_vec(view->right) && zero_vec(view->up) && zero_vec(view->forward) &&
           view->center.x == 0 && view->center.y == 0 && view->focal == 0 && view->scale == 0 &&
           view->near_plane == 0 && view->far_plane == 0 && !view->orthographic;
}

static bool valid_options(const ArgandGraphSceneOptions *o)
{
    const ArgandGraphSceneFocus *f = &o->focus;
    if ((o->node_count && !o->nodes) || (o->edge_count && !o->edges) || (o->overlay_count && !o->overlays) ||
        o->order < ARGAND_GRAPH_SCENE_DEPTH || o->order > ARGAND_GRAPH_SCENE_INPUT || !argand_easing_valid(o->easing) || !argand_easing_valid(f->easing) || !finite3(f->anchor) ||
        !(f->min_depth >= 0) || !(f->max_depth >= 0) || !isfinite(f->rows) || !isfinite(f->top) ||
        !(o->tip_size >= 0 && isfinite(o->tip_size)) ||
        (o->selected && find(o,o->selected) == SIZE_MAX) || (o->hovered && find(o,o->hovered) == SIZE_MAX))
        return false;
    for (size_t i = 0; i < o->node_count; ++i) {
        const ArgandGraphSceneNode *n = &o->nodes[i];
        if (!n->node.id || !finite3(n->node.position) || !finite3(n->from) || !valid_card(&n->card)) return false;
        for (size_t k = 0; k < i; ++k) if (o->nodes[k].node.id == n->node.id) return false;
    }
    for (size_t i = 0; i < o->overlay_count; ++i) if (!valid_card(&o->overlays[i])) return false;
    for (size_t e = 0; e < o->edge_count; ++e) {
        const ArgandGraphSceneEdge *edge = &o->edges[e];
        if (find(o,edge->edge.source) == SIZE_MAX || find(o,edge->edge.target) == SIZE_MAX ||
            !valid_unit(edge->opacity) || !valid_unit(edge->selected_opacity) || !valid_unit(edge->tip) ||
            !(edge->width >= 0 && edge->width <= 32) || (edge->label.count && !edge->label.data) || !valid_unit(edge->pulse_phase))
            return false;
    }
    return true;
}

static void release_state(SceneView *v, size_t nodes, size_t edges)
{
    argand_release(&v->allocator,v->targets,nodes*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&v->allocator,v->current,nodes*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&v->allocator,v->from,nodes*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&v->allocator,v->ends,edges*2*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    argand_release(&v->allocator,v->rects,v->rect_capacity*sizeof(ArgandCellRect),ARGAND_ALIGNMENT(ArgandCellRect));
    argand_release(&v->allocator,v->rect_nodes,v->rect_capacity*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    v->targets = v->current = v->from = NULL;
    v->ends = v->rect_nodes = NULL;
    v->rects = NULL;
    v->rect_count = v->rect_capacity = 0;
}

static ArgandResult layout_targets(const SceneView *v, const ArgandGraphSceneOptions *o, ArgandVec3 *out)
{
    const size_t n = o->node_count, m = o->edge_count;
    if (o->fixed || !n) {
        for (size_t i = 0; i < n; ++i) out[i] = o->nodes[i].node.position;
        return ARGAND_RESULT_OK;
    }
    ArgandGraphSpatialNode *nodes = argand_allocate(&v->allocator,n*sizeof(*nodes),ARGAND_ALIGNMENT(ArgandGraphSpatialNode));
    ArgandGraphSpatialEdge *edges = m ? argand_allocate(&v->allocator,m*sizeof(*edges),ARGAND_ALIGNMENT(ArgandGraphSpatialEdge)) : NULL;
    ArgandGraphSpatialPlacement *placed = argand_allocate(&v->allocator,n*sizeof(*placed),ARGAND_ALIGNMENT(ArgandGraphSpatialPlacement));
    ArgandResult status = ARGAND_RESULT_ALLOCATION_FAILED;
    if (nodes && (!m || edges) && placed) {
        for (size_t i = 0; i < n; ++i) nodes[i] = o->nodes[i].node;
        for (size_t e = 0; e < m; ++e) edges[e] = o->edges[e].edge;
        const ArgandGraphSpatialData data = {.nodes=nodes,.node_count=n,.edges=edges,.edge_count=m};
        status = argand_graph_spatial_layout(v->allocator.allocate ? &v->allocator : NULL,&data,&o->layout,placed,NULL);
        for (size_t i = 0; status == ARGAND_RESULT_OK && i < n; ++i) out[i] = placed[i].position;
    }
    argand_release(&v->allocator,placed,n*sizeof(*placed),ARGAND_ALIGNMENT(ArgandGraphSpatialPlacement));
    argand_release(&v->allocator,edges,m*sizeof(*edges),ARGAND_ALIGNMENT(ArgandGraphSpatialEdge));
    argand_release(&v->allocator,nodes,n*sizeof(*nodes),ARGAND_ALIGNMENT(ArgandGraphSpatialNode));
    return status;
}

static ArgandVec3 add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x+b.x,a.y+b.y,a.z+b.z}; }
static ArgandVec3 scale3(ArgandVec3 a, double s) { return (ArgandVec3){a.x*s,a.y*s,a.z*s}; }
static double dot3(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }

static ArgandCellRect card_area(const ArgandGraphSceneOptions *o, ArgandCellSize view)
{
    const ArgandCellRect whole = {{0,0},view};
    return o->card_clip.size.columns && o->card_clip.size.rows ? o->card_clip : whole;
}

typedef uint8_t FocusClass;
ARGAND_DECLARE_ALIGNMENT(FocusClass);

/* The selection's arrangement in the view plane (see ArgandGraphSceneFocus), each node's place in it in classes:
 * 0 the rest, 1 a parent, 2 a child, 3 a sibling, 4 the selection. */
static ArgandResult focus_classes(const ArgandGraphSceneOptions *o, const ArgandLayerCamera *view, const SceneView *v,
                                  ArgandCellSize cells, uint64_t selected, FocusClass *classes, ArgandVec3 *out)
{
    const ArgandGraphSceneFocus *f = &o->focus;
    const size_t n = o->node_count;
    const size_t chosen = find(o,selected);
    size_t counts[5] = {0}, positions[5] = {0};
    for (size_t e = 0; e < o->edge_count; ++e) {
        if (o->edges[e].edge.target == selected) classes[v->ends[2*e]] = 1;
        if (o->edges[e].edge.source == selected) classes[v->ends[2*e+1]] = 2;
    }
    for (size_t i = 0; i < n; ++i) if (classes[i] == 1)
        for (size_t e = 0; e < o->edge_count; ++e)
            if (v->ends[2*e] == i && o->edges[e].edge.target != selected && !classes[v->ends[2*e+1]])
                classes[v->ends[2*e+1]] = 3;
    classes[chosen] = 4;
    for (size_t i = 0; i < n; ++i) counts[classes[i]]++;
    const ArgandVec3 toward = {f->anchor.x-view->position.x,f->anchor.y-view->position.y,f->anchor.z-view->position.z};
    double depth = dot3(toward,view->forward);
    if (depth < f->min_depth) depth = f->min_depth;
    if (f->max_depth && depth > f->max_depth) depth = f->max_depth;
    const double scale = view->orthographic ? view->scale : view->focal/depth;
    uint32_t card_w = f->min_card.columns, card_h = f->min_card.rows;
    for (size_t i = 0; i < n; ++i) {
        ArgandCellSize size;
        const ArgandResult status = card_size(&o->nodes[i].card,&size);
        if (status != ARGAND_RESULT_OK) return status;
        if (size.columns > card_w) card_w = size.columns;
        if (size.rows > card_h) card_h = size.rows;
    }
    const ArgandCellRect area = card_area(o,cells);
    const uint32_t across = f->columns_width ? f->columns_width : area.size.columns;
    const uint64_t pitch_x = (uint64_t)card_w+f->gap.columns, pitch_y = (uint64_t)card_h+f->gap.rows;
    const size_t columns = pitch_x && across/pitch_x ? (size_t)(across/pitch_x) : 1;
    const size_t parent_rows = (counts[1]+columns-1)/columns, child_rows = (counts[2]+columns-1)/columns;
    const size_t sibling_rows = (counts[3]+columns-1)/columns;
    const double rows = f->rows ? f->rows : area.size.rows, top = f->top ? f->top : .5;
    for (size_t i = 0; i < n; ++i) {
        const int type = classes[i];
        size_t k = positions[type]++, cols = counts[type] < columns ? counts[type] : columns;
        double row;
        if (type == 4) { row = 0; cols = 1; k = 0; }
        else if (type == 1) row = -(double)parent_rows+(double)(k/columns);
        else if (type == 2) row = 1+(double)(k/columns);
        else if (type == 3) row = 1+(double)child_rows+(double)(k/columns);
        else row = 1+(double)child_rows+(double)sibling_rows+(double)(k/columns);
        const double sx = ((double)(k%columns)-((double)cols-1)*.5)*(double)pitch_x;
        const double sy = (rows*top-rows*.5)+row*(double)pitch_y;
        out[i] = add(view->position,add(scale3(view->forward,depth),
                     add(scale3(view->right,sx*2/scale),scale3(view->up,-sy*4/scale))));
        if (o->nodes[i].node.pinned) out[i] = o->nodes[i].node.position;
    }
    return ARGAND_RESULT_OK;
}

/* The classes come from the view's allocator, one byte a node. */
static ArgandResult focus_targets(const SceneView *v, const ArgandGraphSceneOptions *o, const ArgandLayerCamera *view,
                                  ArgandCellSize cells, uint64_t selected, ArgandVec3 *out)
{
    const size_t n = o->node_count;
    if (!n) return ARGAND_RESULT_OK;
    FocusClass *classes = argand_allocate(&v->allocator, n, ARGAND_ALIGNMENT(FocusClass));
    if (!classes) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(classes, 0, n);
    const ArgandResult status = focus_classes(o, view, v, cells, selected, classes, out);
    argand_release(&v->allocator, classes, n, ARGAND_ALIGNMENT(FocusClass));
    return status;
}

static uint32_t fit_extent(uint32_t value, ArgandExtentRange range)
{
    if (range.bounded) return range.max;
    return value < range.min ? range.min : value;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize wanted = ((const SceneView *)value)->options.preferred;
    *out = (ArgandCellSize){fit_extent(wanted.columns ? wanted.columns : 60,bounds.columns),
                            fit_extent(wanted.rows ? wanted.rows : 20,bounds.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static bool moves(const SceneView *v, ArgandTimeUs now) { return v->duration && now < v->start+v->duration; }

static bool pulses(const ArgandGraphSceneOptions *o)
{
    for (size_t e = 0; e < o->edge_count; ++e) if (o->edges[e].pulse_us) return true;
    return false;
}

static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const SceneView *v = value;
    const bool lit = pulses(&v->options);
    if (info.motion != ARGAND_MOTION_FULL || (!lit && !moves(v,info.now))) {
        if (v->under_way) reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    }
    reply->next = (ArgandDeadline){.scheduled=true,.at=!lit && info.now < v->start ? v->start : info.now+ARGAND_FRAME_US};
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

/* Positions at a time along the current motion. */
static ArgandResult positions_at(const SceneView *v, ArgandTimeUs now, ArgandMotionPolicy motion, ArgandVec3 *out)
{
    double eased = 1;
    if (v->duration && motion == ARGAND_MOTION_FULL) {
        const double p = (double)(now >= v->start ? now-v->start : 0)/v->duration;
        if (argand_ease(v->easing,p < 0 ? 0 : p > 1 ? 1 : p,&eased) != ARGAND_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < v->options.node_count; ++i) {
        const ArgandVec3 a = v->from[i], b = v->targets[i];
        out[i] = !v->duration ? b : (ArgandVec3){a.x+(b.x-a.x)*eased,a.y+(b.y-a.y)*eased,a.z+(b.z-a.z)*eased};
    }
    return ARGAND_RESULT_OK;
}

/* Frame the targets from +z when no view is given. */
static ArgandLayerCamera fitted(const ArgandVec3 *points, size_t count, ArgandCellSize cells)
{
    ArgandVec3 low = {0,0,0}, high = {0,0,0};
    for (size_t i = 0; i < count; ++i) {
        if (!i) low = high = points[i];
        low = (ArgandVec3){fmin(low.x,points[i].x),fmin(low.y,points[i].y),fmin(low.z,points[i].z)};
        high = (ArgandVec3){fmax(high.x,points[i].x),fmax(high.y,points[i].y),fmax(high.z,points[i].z)};
    }
    const ArgandVec3 centre = {(low.x+high.x)/2,(low.y+high.y)/2,(low.z+high.z)/2};
    const double rows = cells.rows*4.0, columns = cells.columns*2.0, slope = argand_tan(.35);
    const double focal = rows/2/slope;
    const double rx = (high.x-low.x)/2+8, ry = (high.y-low.y)/2+8, rz = (high.z-low.z)/2;
    const double distance = fmax(ry*focal/(rows/2),rx*focal/(columns/2))+rz+1;
    return (ArgandLayerCamera){.position={centre.x,centre.y,centre.z+distance},.right={1,0,0},.up={0,1,0},.forward={0,0,-1},.center={columns/2,rows/2},.focal=focal,.scale=1,
                         .near_plane=distance*.01,.far_plane=distance*3+rz,.orthographic=false};
}

/* The view this frame: as given, or fitted to the targets. */
static ArgandLayerCamera frame_view(const SceneView *v, ArgandCellSize cells)
{
    return zero_view(&v->options.view) ? fitted(v->targets,v->options.node_count,cells) : v->options.view;
}

/* Targets, motion and storage for new options. */
static ArgandResult prepare(SceneView *v, const ArgandGraphSceneOptions *o, ArgandTimeUs now, ArgandCellSize cells,
                            bool mounted, SceneView *out)
{
    if (!valid_options(o)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->node_count > (o->layout.max_nodes ? o->layout.max_nodes : ARGAND_GRAPH_SPATIAL_MAX_NODES) ||
        o->edge_count > (o->layout.max_edges ? o->layout.max_edges : ARGAND_GRAPH_SPATIAL_MAX_EDGES))
        return ARGAND_RESULT_OUT_OF_RANGE;
    SceneView next = *v;
    next.options = *o;
    const size_t n = o->node_count, m = o->edge_count;
    next.targets = n ? argand_allocate(&v->allocator,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3)) : NULL;
    next.current = n ? argand_allocate(&v->allocator,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3)) : NULL;
    next.from = n ? argand_allocate(&v->allocator,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3)) : NULL;
    next.ends = m ? argand_allocate(&v->allocator,m*2*sizeof(size_t),ARGAND_ALIGNMENT(size_t)) : NULL;
    next.rects = NULL;
    next.rect_nodes = NULL;
    next.rect_count = next.rect_capacity = 0;
    ArgandResult status = (n && (!next.targets || !next.current || !next.from)) || (m && !next.ends) ?
                      ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK;
    for (size_t e = 0; status == ARGAND_RESULT_OK && e < m; ++e) {
        next.ends[2*e] = find(o,o->edges[e].edge.source);
        next.ends[2*e+1] = find(o,o->edges[e].edge.target);
    }
    if (status == ARGAND_RESULT_OK) status = layout_targets(v,o,next.targets);
    for (size_t i = 0; status == ARGAND_RESULT_OK && i < n; ++i)
        if (!finite3(next.targets[i])) status = ARGAND_RESULT_OUT_OF_RANGE;
    /* The same nodes in the same order may continue a motion. */
    bool same_nodes = mounted && v->options.node_count == n;
    for (size_t i = 0; same_nodes && i < n; ++i) same_nodes = v->options.nodes[i].node.id == o->nodes[i].node.id;
    const bool changed = mounted && v->options.selected != o->selected;
    if (status == ARGAND_RESULT_OK && o->focus.enabled && same_nodes && (changed || v->focusing)) {
        if (changed) {
            status = positions_at(v,now,ARGAND_MOTION_FULL,next.from);
            next.start = now;
            next.duration = o->focus.duration_us ? o->focus.duration_us : 900000;
            next.easing = o->focus.easing;
        } else memcpy(next.from,v->from,n*sizeof(ArgandVec3));
        next.focusing = true;
        if (status == ARGAND_RESULT_OK && o->selected) {
            ArgandLayerCamera view = zero_view(&o->view) ? fitted(next.targets,n,cells) : o->view;
            status = focus_targets(&next,o,&view,cells,o->selected,next.targets);
        }
    } else if (status == ARGAND_RESULT_OK) {
        for (size_t i = 0; i < n; ++i) next.from[i] = o->nodes[i].from;
        next.start = o->transition_start;
        next.duration = o->transition_us;
        next.easing = o->easing;
        next.focusing = false;
    }
    if (status != ARGAND_RESULT_OK) {
        release_state(&next,n,m);
        return status;
    }
    if (n) memcpy(next.current,next.targets,n*sizeof(ArgandVec3));   /* A graph of no nodes has no storage. */
    *out = next;
    return ARGAND_RESULT_OK;
}

typedef struct Order { size_t index; double depth; ArgandPoint sample; } Order;
ARGAND_DECLARE_ALIGNMENT(Order);

/* Where the raster puts a world point: sample coordinates and depth. */
static bool project(const ArgandLayerCamera *view, ArgandVec3 p, ArgandPoint *sample, double *depth)
{
    const ArgandVec3 d = {p.x-view->position.x,p.y-view->position.y,p.z-view->position.z};
    const double z = dot3(d,view->forward);
    if (z < view->near_plane || z > view->far_plane) return false;
    const double f = view->orthographic ? view->scale : view->focal/z;
    *sample = (ArgandPoint){view->center.x+dot3(d,view->right)*f,view->center.y-dot3(d,view->up)*f};
    *depth = z;
    return true;
}

static ArgandResult remember_rect(SceneView *v, ArgandCellRect rect, size_t node)
{
    if (v->rect_count == v->rect_capacity) {
        const size_t capacity = v->rect_capacity ? v->rect_capacity*2 : 16;
        ArgandCellRect *rects = argand_allocate(&v->allocator,capacity*sizeof(ArgandCellRect),ARGAND_ALIGNMENT(ArgandCellRect));
        size_t *nodes = argand_allocate(&v->allocator,capacity*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        if (!rects || !nodes) {
            argand_release(&v->allocator,rects,capacity*sizeof(ArgandCellRect),ARGAND_ALIGNMENT(ArgandCellRect));
            argand_release(&v->allocator,nodes,capacity*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        if (v->rect_count) {
            memcpy(rects,v->rects,v->rect_count*sizeof(ArgandCellRect));
            memcpy(nodes,v->rect_nodes,v->rect_count*sizeof(size_t));
        }
        argand_release(&v->allocator,v->rects,v->rect_capacity*sizeof(ArgandCellRect),ARGAND_ALIGNMENT(ArgandCellRect));
        argand_release(&v->allocator,v->rect_nodes,v->rect_capacity*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        v->rects = rects;
        v->rect_nodes = nodes;
        v->rect_capacity = capacity;
    }
    v->rects[v->rect_count] = rect;
    v->rect_nodes[v->rect_count++] = node;
    return ARGAND_RESULT_OK;
}

/* The nodes the camera sees, in the order their cards are drawn: how many. */
static size_t card_order(const SceneView *v, const ArgandLayerCamera *view, const ArgandVec3 *positions, Order *order)
{
    const ArgandGraphSceneOptions *o = &v->options;
    size_t count = 0;
    for (size_t i = 0; i < o->node_count; ++i) {
        ArgandPoint sample;
        double depth;
        if (project(view,positions[i],&sample,&depth)) order[count++] = (Order){i,depth,sample};
    }
    if (o->order == ARGAND_GRAPH_SCENE_DEPTH)
        for (size_t i = 1; i < count; ++i) {
            const Order item = order[i];
            size_t k = i;
            while (k && (order[k-1].depth < item.depth || (order[k-1].depth == item.depth &&
                   o->nodes[order[k-1].index].node.id > o->nodes[item.index].node.id))) {
                order[k] = order[k-1];
                k--;
            }
            order[k] = item;
        }
    return count;
}

/* One node's card this frame and its cells; shown is false for one that is hidden or too far away for a cell. Its rows
 * may be the callback's, and good until the next card is asked for. */
static ArgandResult card_at(const SceneView *v, const Order *item, ArgandVec3 position, ArgandTimeUs now,
                            ArgandGraphSceneCard *card, ArgandCellRect *rect, bool *shown)
{
    const ArgandGraphSceneOptions *o = &v->options;
    const ArgandGraphSceneNode *node = &o->nodes[item->index];
    ArgandCellSize size;
    *shown = false;
    *card = node->card;
    ArgandResult status = card_size(card,&size);
    if (status == ARGAND_RESULT_OK && o->card) {
        const ArgandGraphSceneCardState state = {.node=node->node.id,.index=item->index,.position=position,.depth=item->depth,.sample=item->sample,.size=size,
            .selected=o->selected && o->selected == node->node.id,.hovered=o->hovered && o->hovered == node->node.id,.now=now};
        status = o->card(o->user,&state,card);
        if (status == ARGAND_RESULT_OK && !valid_card(card)) status = ARGAND_RESULT_INVALID_ARGUMENT;
        if (status == ARGAND_RESULT_OK) status = card_size(card,&size);
    }
    if (status != ARGAND_RESULT_OK || card->hidden) return status;
    ArgandCellPoint origin = card->origin;
    if (!card->placed) {
        const double x = floor((item->sample.x+.5)/2-size.columns/2.0+.5);
        const double y = floor((item->sample.y+.5)/4-size.rows/2.0+.5);
        if (!(fabs(x) < INT32_MAX && fabs(y) < INT32_MAX)) return ARGAND_RESULT_OK;
        origin = (ArgandCellPoint){(int32_t)x,(int32_t)y};
    }
    *rect = (ArgandCellRect){origin,size};
    *shown = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_cards(SceneView *v, ArgandPaintContext *paint, const ArgandLayerCamera *view, ArgandTimeUs now)
{
    const size_t n = v->options.node_count;
    if (!n) return ARGAND_RESULT_OK;
    Order *order = argand_allocate(&v->allocator,n*sizeof(Order),ARGAND_ALIGNMENT(Order));
    if (!order) return ARGAND_RESULT_ALLOCATION_FAILED;
    const size_t count = card_order(v,view,v->current,order);
    ArgandResult status = ARGAND_RESULT_OK;
    for (size_t k = 0; k < count && status == ARGAND_RESULT_OK; ++k) {
        ArgandGraphSceneCard card;
        ArgandCellRect rect;
        bool shown;
        status = card_at(v,&order[k],v->current[order[k].index],now,&card,&rect,&shown);
        if (status != ARGAND_RESULT_OK || !shown) continue;
        status = draw_card(v,paint,v->clip,&card,rect);
        if (status == ARGAND_RESULT_OK) status = remember_rect(v,intersect(rect,v->clip),order[k].index);
    }
    argand_release(&v->allocator,order,n*sizeof(Order),ARGAND_ALIGNMENT(Order));
    return status;
}

/* The cells of one card, for the pins: the cards in front of a point hide it. */
typedef struct Stand { ArgandCellRect rect; double depth; size_t node; } Stand;
ARGAND_DECLARE_ALIGNMENT(Stand);

/* The cell a sample is in, as the raster draws a point there. */
static bool sample_cell(ArgandPoint sample, ArgandCellSize cells, ArgandCellRect *out)
{
    const double x = floor((sample.x+.5)/2), y = floor((sample.y+.5)/4);
    if (!(x >= 0 && y >= 0 && x < cells.columns && y < cells.rows)) return false;
    *out = (ArgandCellRect){{(int32_t)x,(int32_t)y},{1,1}};
    return true;
}

static void see(const SceneView *v, const ArgandLayerCamera *view, const ArgandVec3 *positions, const Stand *stands, size_t count,
                ArgandCellSize cells, const ArgandPin *pin, PinSpot *spot)
{
    const ArgandGraphSceneOptions *o = &v->options;
    const ArgandCellRect whole = {{0,0},cells};
    const size_t node = pin->node ? find(o,pin->node) : SIZE_MAX;
    if (pin->node && node == SIZE_MAX) return;
    ArgandVec3 point = node == SIZE_MAX ? pin->point : add(positions[node],pin->point);
    ArgandPoint sample;
    ArgandCellRect at;
    spot->state = PIN_SPOT_OUTSIDE;
    if (!project(view,point,&sample,&spot->depth)) return;
    size_t after = count;          /* From here on the cards lie over the one it goes beside. */
    if (node != SIZE_MAX && zero_vec(pin->point))
        for (after = 0; after < count && stands[after].node != node; ++after) {}
    if (after < count) {
        at = intersect(stands[after].rect,whole);
        if (!at.size.columns || !at.size.rows) return;
    } else {
        if (!sample_cell(sample,cells,&at)) return;
    }
    const int64_t x = at.origin.x+(int64_t)(at.size.columns/2), y = at.origin.y+(int64_t)(at.size.rows/2);
    bool behind = false;
    for (size_t k = 0; k < count && !behind; ++k)
        behind = (after < count ? k > after : stands[k].depth < spot->depth) && within(stands[k].rect,x,y);
    for (size_t i = 0; i < o->overlay_count && !behind; ++i) {
        ArgandCellSize size;
        behind = !o->overlays[i].hidden && card_size(&o->overlays[i],&size) == ARGAND_RESULT_OK &&
                 within((ArgandCellRect){o->overlays[i].origin,size},x,y);
    }
    spot->at = at;
    spot->state = behind ? PIN_SPOT_BEHIND : PIN_SPOT_SEEN;
}

/* Where the picture about to be painted shows the pins' points (PinSpots): the same positions, camera and cards. */
static ArgandResult spots(const void *value, ArgandCellSize assigned, ArgandTimeUs now, ArgandMotionPolicy motion,
                          const ArgandPin *const *pins, PinSpot *const *out, size_t count)
{
    const SceneView *v = value;
    const size_t n = v->options.node_count;
    for (size_t i = 0; i < count; ++i) out[i]->state = PIN_SPOT_NONE;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ArgandLayerCamera view = frame_view(v,assigned);
    const ArgandCellRect clip = card_area(&v->options,assigned);
    ArgandVec3 *positions = n ? argand_allocate(&v->allocator,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3)) : NULL;
    Order *order = n ? argand_allocate(&v->allocator,n*sizeof(Order),ARGAND_ALIGNMENT(Order)) : NULL;
    Stand *stands = n ? argand_allocate(&v->allocator,n*sizeof(Stand),ARGAND_ALIGNMENT(Stand)) : NULL;
    ArgandResult status = n && (!positions || !order || !stands) ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK;
    if (status == ARGAND_RESULT_OK && n) status = positions_at(v,now,motion,positions);
    size_t stood = 0;
    const size_t drawn = status == ARGAND_RESULT_OK && n ? card_order(v,&view,positions,order) : 0;
    for (size_t k = 0; k < drawn && status == ARGAND_RESULT_OK; ++k) {
        ArgandGraphSceneCard card;
        ArgandCellRect rect;
        bool shown;
        status = card_at(v,&order[k],positions[order[k].index],now,&card,&rect,&shown);
        rect = shown ? intersect(rect,clip) : (ArgandCellRect){{0,0},{0,0}};
        if (rect.size.columns && rect.size.rows) stands[stood++] = (Stand){rect,order[k].depth,order[k].index};
    }
    for (size_t i = 0; i < count && status == ARGAND_RESULT_OK; ++i)
        see(v,&view,positions,stands,stood,assigned,pins[i],out[i]);
    argand_release(&v->allocator,stands,n*sizeof(Stand),ARGAND_ALIGNMENT(Stand));
    argand_release(&v->allocator,order,n*sizeof(Order),ARGAND_ALIGNMENT(Order));
    argand_release(&v->allocator,positions,n*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    return status;
}

/* ---- edges ---- */

static ArgandVec3 between(ArgandVec3 a, ArgandVec3 b, double part)
{
    return add(a,scale3((ArgandVec3){b.x-a.x,b.y-a.y,b.z-a.z},part));
}

/* The unit step across a line on the screen, or none for a line seen end on. */
static ArgandPoint across(const ArgandLayerCamera *view, ArgandVec3 a, ArgandVec3 b)
{
    const double along = view->orthographic ? 0 : dot3((ArgandVec3){b.x-a.x,b.y-a.y,b.z-a.z},view->forward);
    const ArgandVec3 from = {a.x-view->position.x,a.y-view->position.y,a.z-view->position.z}, way = {b.x-a.x,b.y-a.y,b.z-a.z};
    /* The direction on the screen of a line through space, times depths that are positive wherever the line is seen. */
    const double depth = view->orthographic ? 1 : dot3(from,view->forward);
    const double x = dot3(way,view->right)*depth-dot3(from,view->right)*along, y = -dot3(way,view->up)*depth+dot3(from,view->up)*along;
    const double length = sqrt(x*x+y*y);
    return length > 0 ? (ArgandPoint){-y/length,x/length} : (ArgandPoint){0,0};
}

/* An edge as lines side by side, a stretch of it in the color of the light that is on its way. */
static ArgandResult draw_edge(ArgandLayerRaster *raster, const ArgandLayerCamera *view, ArgandVec3 a, ArgandVec3 b,
                              const ArgandGraphSceneEdge *edge, ArgandLayerInk ink, bool lit, ArgandTimeUs now)
{
    const double stretch = .15;    /* The length of the light, of the edge's. */
    const int lines = edge->width > 1 ? (int)(edge->width+.5) : 1;
    const ArgandPoint step = lines > 1 ? across(view,a,b) : (ArgandPoint){0,0};
    double head = 0, tail = 0;
    ArgandLayerInk light = {.color=edge->pulse_color.alpha ? opaque(edge->pulse_color) : (ArgandRgba){255,255,255,255},
                            .alpha=edge->pulse_color.alpha ? edge->pulse_color.alpha/255.0 : 1,.tag=ink.tag};
    if (lit) {
        double done = (double)(now%edge->pulse_us)/(double)edge->pulse_us+edge->pulse_phase;
        if (done >= 1) done -= 1;
        head = done*(1+stretch);   /* It comes out of the source, and goes into the target whole. */
        tail = fmax(head-stretch,0);
        head = fmin(head,1);
    }
    ArgandResult status = ARGAND_RESULT_OK;
    for (int i = 0; i < lines && status == ARGAND_RESULT_OK; ++i) {
        ArgandLayerCamera beside = *view;
        const double off = i-(lines-1)/2.0;
        beside.center.x += step.x*off;
        beside.center.y += step.y*off;
        if (head <= tail) {
            status = argand_layer_raster_line(raster,&beside,a,b,ink);
            continue;
        }
        if (tail > 0) status = argand_layer_raster_line(raster,&beside,a,between(a,b,tail),ink);
        if (status == ARGAND_RESULT_OK && head < 1) status = argand_layer_raster_line(raster,&beside,between(a,b,head),b,ink);
        if (status == ARGAND_RESULT_OK) status = argand_layer_raster_line(raster,&beside,between(a,b,tail),between(a,b,head),light);
    }
    return status;
}

/* The label of the widest edge that has not had its turn, SIZE_MAX when all had. Of edges as wide the first comes first. */
static size_t next_label(const ArgandGraphSceneOptions *o, size_t last)
{
    size_t best = SIZE_MAX;
    for (size_t e = 0; e < o->edge_count; ++e) {
        const ArgandGraphSceneEdge *edge = &o->edges[e];
        if (!edge->label.count) continue;
        if (last != SIZE_MAX && (edge->width > o->edges[last].width || (edge->width == o->edges[last].width && e <= last))) continue;
        if (best == SIZE_MAX || edge->width > o->edges[best].width) best = e;
    }
    return best;
}

/* The labels of the edges where the cards leave room, each whole and with a cell of air on either side. */
static ArgandResult paint_edge_labels(SceneView *v, ArgandPaintContext *paint, const ArgandLayerCamera *view)
{
    static const double places[] = {.5,1/3.0,2/3.0};
    static const ArgandGraphSceneCard plain = {0};
    const ArgandGraphSceneOptions *o = &v->options;
    ArgandResult status = ARGAND_RESULT_OK;
    for (size_t e = next_label(o,SIZE_MAX); e != SIZE_MAX && status == ARGAND_RESULT_OK; e = next_label(o,e)) {
        const ArgandGraphSceneEdge *edge = &o->edges[e];
        const ArgandVec3 a = v->current[v->ends[2*e]], b = v->current[v->ends[2*e+1]];
        const ArgandRgba color = edge->label_color.alpha ? edge->label_color : opaque(edge->color);
        ArgandTextLayout *layout = NULL;
        if ((status = row_layout(&plain,edge->label,0,&layout)) != ARGAND_RESULT_OK) break;
        const ArgandCellSize size = argand_text_layout_size(layout);
        for (unsigned place = 0; place < 3 && size.columns && size.columns < INT32_MAX/2 && size.rows && size.rows < INT32_MAX; ++place) {
            ArgandPoint sample;
            double depth;
            if (!project(view,between(a,b,places[place]),&sample,&depth)) continue;
            const double x = floor((sample.x+.5)/2-size.columns/2.0+.5)-1, y = floor((sample.y+.5)/4-size.rows/2.0+.5);
            if (!(fabs(x) < INT32_MAX/2 && fabs(y) < INT32_MAX/2)) continue;
            const ArgandCellRect rect = {{(int32_t)x,(int32_t)y},{size.columns+2,size.rows}}, seen = intersect(rect,v->clip);
            bool room = seen.size.columns == rect.size.columns && seen.size.rows == rect.size.rows;
            for (size_t k = 0; k < v->rect_count && room; ++k) room = !intersect(rect,v->rects[k]).size.columns;
            if (!room) continue;
            Ink k = {paint,rect,tinted};
            k.mix.width = width_policy(&plain);
            for (int64_t yy = 0; yy < size.rows && status == ARGAND_RESULT_OK; ++yy)
                for (int64_t xx = 0; xx < rect.size.columns && status == ARGAND_RESULT_OK; ++xx)
                    status = ink(&k,rect.origin.x+xx,rect.origin.y+yy,(ArgandByteView){" ",1},1,color,1);
            for (size_t c = 0; c < argand_text_layout_cluster_count(layout) && status == ARGAND_RESULT_OK; ++c) {
                ArgandClusterView cluster;
                status = argand_text_layout_cluster(layout,c,&cluster);
                if (status == ARGAND_RESULT_OK && cluster.glyph.count)
                    status = ink(&k,rect.origin.x+1+cluster.position.x,rect.origin.y+cluster.position.y,cluster.glyph,cluster.columns,
                                 opaque(color),color.alpha/255.0);
            }
            if (status == ARGAND_RESULT_OK) status = remember_rect(v,rect,o->node_count+e);
            break;
        }
        argand_text_layout_destroy(layout);
    }
    return status;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    /* The view is never defined const; paint refreshes its hit cache. */
    SceneView *v = (SceneView *)(uintptr_t)value;
    const ArgandGraphSceneOptions *o = &v->options;
    argand_layer_raster_destroy(v->raster);
    v->raster = NULL;
    v->rect_count = v->link_count = 0;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ArgandTimeUs now = argand_paint_time(context);
    ArgandResult status = positions_at(v,now,argand_paint_motion(context),v->current);
    if (status != ARGAND_RESULT_OK) return status;
    const bool moving = argand_paint_motion(context) == ARGAND_MOTION_FULL;
    v->under_way = moving && (moves(v,now) || pulses(o));
    const ArgandLayerCamera view = frame_view(v,assigned);
    v->drawn = view;
    ArgandLayerRasterOptions rules = o->raster;
    rules.cells = assigned;
    if (!rules.glyphs) rules.glyphs = argand_paint_glyph_style(context);
    status = argand_layer_raster_create(v->allocator.allocate ? &v->allocator : NULL,&rules,&v->raster);
    if (status == ARGAND_RESULT_OK) status = argand_layer_raster_clear(v->raster,opaque(o->background));
    if (status == ARGAND_RESULT_OK && o->underlay) status = o->underlay(o->user,v->raster,&view,now);
    for (size_t e = 0; status == ARGAND_RESULT_OK && e < o->edge_count; ++e) {
        const ArgandGraphSceneEdge *edge = &o->edges[e];
        const ArgandVec3 a = v->current[v->ends[2*e]], b = v->current[v->ends[2*e+1]];
        const bool chosen = o->selected && (edge->edge.source == o->selected || edge->edge.target == o->selected);
        const double base = edge->opacity ? edge->opacity : 1;
        ArgandLayerInk ink = {.color=opaque(edge->color),.alpha=chosen && edge->selected_opacity ? edge->selected_opacity : base,
                              .tag=o->edge_tag};
        ink.tag.owner = o->edge_tag.owner+(uint32_t)e+1;
        status = draw_edge(v->raster,&view,a,b,edge,ink,moving && edge->pulse_us,now);
        if (status == ARGAND_RESULT_OK && edge->tip > 0)
            status = argand_layer_raster_point(v->raster,&view,between(a,b,edge->tip),o->tip_size,ink);
    }
    for (uint32_t y = 0; status == ARGAND_RESULT_OK && y < assigned.rows; ++y)
        for (uint32_t x = 0; status == ARGAND_RESULT_OK && x < assigned.columns; ++x) {
            ArgandSampledCell cell;
            status = argand_layer_raster_cell(v->raster,(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell);
            if (status == ARGAND_RESULT_OK)
                status = argand_paint_glyph(context,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                            (ArgandByteView){cell.glyph,cell.glyph_size},1,cell.style);
        }
    v->clip = card_area(o,assigned);
    if (status == ARGAND_RESULT_OK) status = paint_cards(v,context,&view,now);
    if (status == ARGAND_RESULT_OK) status = paint_edge_labels(v,context,&view);
    const ArgandCellRect whole = {{0,0},assigned};
    for (size_t i = 0; status == ARGAND_RESULT_OK && i < o->overlay_count; ++i) {
        const ArgandGraphSceneCard *card = &o->overlays[i];
        ArgandCellSize size;
        status = card_size(card,&size);
        if (status != ARGAND_RESULT_OK || card->hidden) continue;
        const ArgandCellRect rect = {card->origin,size};
        status = draw_card(v,context,whole,card,rect);
        if (status == ARGAND_RESULT_OK) status = remember_rect(v,intersect(rect,whole),SIZE_MAX-i);
    }
    return status;
}

static uint64_t hit_link(const SceneView *v, ArgandCellPoint cell)
{
    for (size_t k = v->link_count; k-- > 0;)
        if (within(v->links[k].rect,cell.x,cell.y)) return v->links[k].node;
    return 0;
}

static ArgandGraphSceneHit hit_at(const SceneView *v, ArgandCellPoint cell)
{
    for (size_t k = v->rect_count; k-- > 0;) {
        if (!within(v->rects[k],cell.x,cell.y)) continue;
        const size_t index = v->rect_nodes[k];
        if (index < v->options.node_count)
            return (ArgandGraphSceneHit){.kind=ARGAND_GRAPH_HIT_NODE,.id=v->options.nodes[index].node.id};
        if (index-v->options.node_count < v->options.edge_count)
            return (ArgandGraphSceneHit){.kind=ARGAND_GRAPH_HIT_EDGE,.id=index-v->options.node_count+1};
        const uint64_t link = hit_link(v,cell);
        return link ? (ArgandGraphSceneHit){.kind=ARGAND_GRAPH_HIT_NODE,.id=link} :
                      (ArgandGraphSceneHit){.kind=ARGAND_GRAPH_HIT_OVERLAY,.id=(uint64_t)(SIZE_MAX-index)+1};
    }
    if (!v->raster) return (ArgandGraphSceneHit){0};
    ArgandSampledCell sampled;
    if (argand_layer_raster_cell(v->raster,cell,&sampled) != ARGAND_RESULT_OK) return (ArgandGraphSceneHit){0};
    const uint64_t base = v->options.edge_tag.owner;
    if (sampled.owner > base && sampled.owner-base <= v->options.edge_count)
        return (ArgandGraphSceneHit){.kind=ARGAND_GRAPH_HIT_EDGE,.id=sampled.owner-base};
    return (ArgandGraphSceneHit){0};
}

static ArgandResult select_node(SceneView *v, uint64_t selected, uint64_t hovered, ArgandTimeUs now)
{
    ArgandGraphSceneOptions next = v->options;
    next.selected = selected;
    next.hovered = hovered;
    const ArgandCellSize cells = v->raster ? (ArgandCellSize){argand_layer_raster_samples(v->raster).columns/2,
                                                              argand_layer_raster_samples(v->raster).rows/4} : next.preferred;
    SceneView prepared;
    const ArgandResult status = prepare(v,&next,now,cells,true,&prepared);
    if (status != ARGAND_RESULT_OK) return status;
    release_state(v,v->options.node_count,v->options.edge_count);
    *v = prepared;
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    SceneView *v = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET || event->kind != ARGAND_EVENT_POINTER_DOWN ||
        event->data.pointer.button != ARGAND_BUTTON_PRIMARY) return ARGAND_RESULT_OK;
    ArgandCellPoint local;
    if (!argand_event_local_position(context,&local)) return ARGAND_RESULT_OK;
    const ArgandGraphSceneHit hit = hit_at(v,local);
    if (hit.kind != ARGAND_GRAPH_HIT_NODE) return ARGAND_RESULT_OK;
    reply->consume = true;
    const ArgandResult status = select_node(v,hit.id,v->options.hovered,event->at);
    if (status != ARGAND_RESULT_OK) return status;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    const ArgandIntentField fields[] = {{.id=1,.value={.kind=ARGAND_VALUE_U64,.as.u64=hit.id}}};
    return argand_event_emit_fields(context,ARGAND_INTENT_GRAPH_SCENE_SELECTION,fields,1);
}

static void dispose(void *value)
{
    SceneView *v = value;
    const ArgandAllocator allocator = v->allocator;
    argand_layer_raster_destroy(v->raster);
    release_state(v,v->options.node_count,v->options.edge_count);
    argand_release(&allocator,v->links,v->link_capacity*sizeof(LinkSpan),ARGAND_ALIGNMENT(LinkSpan));
    argand_release(&allocator,v,sizeof(*v),ARGAND_ALIGNMENT(SceneView));
}

static ArgandResult tell_card(ReadingContext *context, const ArgandGraphSceneCard *card, ReadingPart part)
{
    uint32_t first = 0;
    while (first < card->row_count && !card->rows[first].text.count) ++first;
    if (first == card->row_count) return ARGAND_RESULT_OK;
    part.name = card->rows[first].text;
    ArgandResult result = argand_reading_say(context,&part);
    argand_reading_in(context);
    for (uint32_t i = first+1; i < card->row_count && result == ARGAND_RESULT_OK; ++i)
        if (card->rows[i].text.count)
            result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_TEXT,.name=card->rows[i].text,.bounds=part.bounds});
    argand_reading_out(context);
    return result;
}

/* What the last picture showed: the cards as the options have them, in the order of the nodes, the names of the edges, and
 * the cards in front of it all. */
static ArgandResult describe_scene(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const SceneView *v = value;
    const ArgandGraphSceneOptions *o = &v->options;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_IMAGE});
    argand_reading_in(context);
    for (size_t node = 0; node < o->node_count && result == ARGAND_RESULT_OK; ++node)
        for (size_t k = 0; k < v->rect_count; ++k)
            if (v->rect_nodes[k] == node) {
                result = tell_card(context,&o->nodes[node].card,(ReadingPart){.role=ARGAND_ROLE_LIST_ITEM,.bounds=v->rects[k],.place=node+1,.places=o->node_count,
                    .state=o->selected && o->selected == o->nodes[node].node.id ? ARGAND_READING_SELECTED : 0});
                break;
            }
    for (size_t k = 0; k < v->rect_count && result == ARGAND_RESULT_OK; ++k) {
        const size_t index = v->rect_nodes[k];
        if (index < o->node_count) continue;
        if (index-o->node_count < o->edge_count)
            result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_TEXT,.name=o->edges[index-o->node_count].label,.bounds=v->rects[k]});
        else if (SIZE_MAX-index < o->overlay_count)
            result = tell_card(context,&o->overlays[SIZE_MAX-index],(ReadingPart){.role=ARGAND_ROLE_GROUP,.bounds=v->rects[k]});
    }
    argand_reading_out(context);
    return result;
}

static const ArgandComponentOps scene_ops = {.measure=measure,.layout=layout,.update=update,.paint=paint,.event=event,.dispose=dispose};

ArgandResult argand_graph_scene_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                      const ArgandGraphSceneOptions *options, ArgandNodeId *out)
{
    if (!tree || !out || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!argand_node_null(parent)) {
        const ArgandResult result = argand_node_validate(tree,parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    SceneView *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(SceneView));
    ArgandResult result = state ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (state) {
        *state = (SceneView){.allocator = tree->allocator};
        result = prepare(state,options,tree->watermark,options->preferred,false,state);
        if (result != ARGAND_RESULT_OK) argand_release(&tree->allocator,state,sizeof(*state),ARGAND_ALIGNMENT(SceneView));
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&scene_ops,state,mount,&node);
    if (result == ARGAND_RESULT_OK) {
        state->mount = node;
        tree->nodes[node.slot].spots = spots;
        argand_tree_describes(tree,node,describe_scene);
        *out = node;
    } else {
        tree->busy = true;
        dispose(state);
        tree->busy = false;
    }
    return result;
}

static ArgandResult scene_node(const ArgandTree *tree, ArgandNodeId node, ArgandNode **out)
{
    const ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->ops.paint != paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = mount;
    return ARGAND_RESULT_OK;
}

static ArgandCellSize drawn_cells(const SceneView *v)
{
    if (!v->raster) return v->options.preferred;
    const ArgandCellSize samples = argand_layer_raster_samples(v->raster);
    return (ArgandCellSize){samples.columns/2,samples.rows/4};
}

ArgandResult argand_graph_scene_set(ArgandTree *tree, ArgandNodeId node, const ArgandGraphSceneOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandNode *mount;
    ArgandResult result = scene_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    SceneView *state = mount->state, next;
    tree->busy = true;
    result = prepare(state,options,tree->watermark,drawn_cells(state),true,&next);
    if (result == ARGAND_RESULT_OK) {
        release_state(state,state->options.node_count,state->options.edge_count);
        *state = next;
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    mount->updated = false;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_scene_positions(const ArgandTree *tree, ArgandNodeId node, const ArgandVec3 **positions, size_t *count)
{
    if (!tree || !positions) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandNode *mount;
    const ArgandResult result = scene_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    const SceneView *state = mount->state;
    *positions = state->current;
    if (count) *count = state->options.node_count;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_scene_select(ArgandTree *tree, ArgandNodeId node, uint64_t selected, uint64_t hovered)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandNode *mount;
    ArgandResult result = scene_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    SceneView *state = mount->state;
    if ((selected && find(&state->options,selected) == SIZE_MAX) ||
        (hovered && find(&state->options,hovered) == SIZE_MAX)) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    result = select_node(state,selected,hovered,tree->watermark);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    mount->updated = false;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_scene_selection(const ArgandTree *tree, ArgandNodeId node, uint64_t *selected)
{
    if (!tree || !selected) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandNode *mount;
    const ArgandResult result = scene_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    *selected = ((const SceneView *)mount->state)->options.selected;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_scene_hit(const ArgandTree *tree, ArgandNodeId node, ArgandCellPoint cell, ArgandGraphSceneHit *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandNode *mount;
    const ArgandResult result = scene_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    *out = hit_at(mount->state,cell);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_scene_event_decode(ArgandEventIntentView intent, uint64_t *node)
{
    const ArgandIntentField *fields = intent.fields;
    if (!node || intent.intent.kind != ARGAND_INTENT_GRAPH_SCENE_SELECTION || intent.payload_kind != ARGAND_INTENT_FIELDS ||
        intent.field_count != 1 || !fields || fields[0].id != 1 || fields[0].value.kind != ARGAND_VALUE_U64 ||
        !fields[0].value.as.u64) return ARGAND_RESULT_INVALID_ARGUMENT;
    *node = fields[0].value.as.u64;
    return ARGAND_RESULT_OK;
}
