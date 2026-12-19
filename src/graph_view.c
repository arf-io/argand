#include "component_internal.h"
#include "graph_internal.h"
#include "line_raster.h"
#include "surface_internal.h"

#include <string.h>

typedef struct GraphView {
    ArgandAllocator allocator;
    ArgandNodeId mount;
    ArgandGraphLayout *layout;
    ArgandTextLayout **labels;         /* Node-ID order. */
    ArgandGraphViewOptions options;
    ArgandGraphHit selection;
} GraphView;

/* tag: 0 nothing, 1 to the node count a node, and past them an edge. */
typedef struct GraphCell {
    uint32_t tag, cluster;
    char glyph;                       /* Zero for label leads and continuations. */
} GraphCell;

typedef struct GraphPaint {
    ArgandAllocator allocator;
    ArgandGraphLayout *layout;
    ArgandCellRect clip;
    ArgandCellSize size;
    GraphCell *cells;
    size_t bytes;
} GraphPaint;

ARGAND_DECLARE_ALIGNMENT(GraphView);
ARGAND_DECLARE_ALIGNMENT(GraphPaint);
ARGAND_DECLARE_ALIGNMENT(GraphCell);
typedef ArgandTextLayout *GraphLabelLayout;
ARGAND_DECLARE_ALIGNMENT(GraphLabelLayout);

#define CONTINUATION UINT32_MAX

ArgandGraphViewOptions argand_graph_view_options_default(void)
{
    return (ArgandGraphViewOptions){
        .layout={.kind=ARGAND_GRAPH_LAYERED,.force_iterations=0}, .width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}, .preferred={32,9},
        .node={205,222,242,255}, .pinned={126,204,200,255}, .edge={120,143,177,255},
        .selected={255,211,127,255}
    };
}

static ArgandGraphHit decode_tag(const GraphPaint *map, uint32_t tag)
{
    const size_t nodes = map->layout->node_count;
    if (!tag) return (ArgandGraphHit){0};
    if (tag <= nodes) return (ArgandGraphHit){.kind = ARGAND_GRAPH_HIT_NODE, .id = map->layout->nodes[tag-1].id};
    return (ArgandGraphHit){.kind = ARGAND_GRAPH_HIT_EDGE, .id = map->layout->edges[tag-nodes-1].id};
}

static bool same_hit(ArgandGraphHit left, ArgandGraphHit right)
{
    return left.kind == right.kind && left.id == right.id;
}

static bool valid_selection(const ArgandGraphLayout *layout, ArgandGraphHit value)
{
    switch (value.kind) {
    case ARGAND_GRAPH_HIT_NONE: return !value.id;
    case ARGAND_GRAPH_HIT_NODE: return argand_graph_find_node(layout, value.id) != SIZE_MAX;
    case ARGAND_GRAPH_HIT_EDGE: return argand_graph_find_edge(layout, value.id) != SIZE_MAX;
    case ARGAND_GRAPH_HIT_OVERLAY: return false;   /* a graph view has no overlays */
    }
    return false;
}

static void release_graph(GraphView *view)
{
    if (!view->layout) return;
    if (view->labels) {
        const size_t count = view->layout->node_count;
        for (size_t i = 0; i < count; ++i) argand_text_layout_destroy(view->labels[i]);
        argand_release(&view->allocator, view->labels, count * sizeof(*view->labels), ARGAND_ALIGNMENT(GraphLabelLayout));
    }
    argand_graph_layout_destroy(view->layout);
}

static void dispose_view(void *value)
{
    GraphView *view = value;
    const ArgandAllocator allocator = view->allocator;
    release_graph(view);
    argand_release(&allocator, view, sizeof(*view), ARGAND_ALIGNMENT(GraphView));
}

static ArgandResult build_view(GraphView *view, const ArgandGraphViewOptions *options)
{
    if (!options || (options->label_count && !options->labels) ||
        (options->width.ambiguous != ARGAND_WIDTH_ONE && options->width.ambiguous != ARGAND_WIDTH_TWO) ||
        (options->width.emoji != ARGAND_WIDTH_ONE && options->width.emoji != ARGAND_WIDTH_TWO))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t max_nodes = options->layout.max_nodes ? options->layout.max_nodes : ARGAND_GRAPH_MAX_NODES;
    const uint32_t max_bytes = options->max_label_bytes ? options->max_label_bytes : ARGAND_GRAPH_MAX_LABEL_BYTES;
    const uint32_t max_columns = options->max_label_columns ? options->max_label_columns : ARGAND_GRAPH_MAX_LABEL_COLUMNS;
    if (options->label_count > max_nodes) return ARGAND_RESULT_OUT_OF_RANGE;
    /* Every node and edge is tagged in the cells, after zero, in 32 bits. */
    if (options->data.node_count > UINT32_MAX - 1 || options->data.edge_count > UINT32_MAX - 1 - options->data.node_count)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandAllocator *allocator = view->allocator.allocate ? &view->allocator : NULL;
    ArgandResult result = argand_graph_layout_create(allocator, options->data, options->layout, &view->layout);
    if (result != ARGAND_RESULT_OK) return result;
    view->options = *options;
    view->options.data = (ArgandGraphData){0};
    view->options.labels = NULL;
    view->options.label_count = 0;
    if (!options->label_count) return ARGAND_RESULT_OK;
    const size_t count = view->layout->node_count;
    if (options->label_count > count) return ARGAND_RESULT_INVALID_ARGUMENT;
    view->labels = argand_allocate(&view->allocator, count * sizeof(*view->labels), ARGAND_ALIGNMENT(GraphLabelLayout));
    if (!view->labels) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(view->labels, 0, count * sizeof(*view->labels));
    const ArgandTextLayoutOptions layout = {
        .width=options->width, .bounds={.columns={.min=0,.max=max_columns,.bounded=true}, .rows={.min=0,.max=1,.bounded=true}},
        .align=ARGAND_ALIGN_START, .wrap=ARGAND_WRAP_NONE, .base_direction=ARGAND_DIRECTION_AUTO,
        .tab_stop=4, .ellipsis=true
    };
    for (size_t i = 0; i < options->label_count; ++i) {
        const ArgandGraphLabel label = options->labels[i];
        if (label.text.count > max_bytes) return ARGAND_RESULT_OUT_OF_RANGE;
        const size_t index = argand_graph_find_node(view->layout, label.node);
        if (index == SIZE_MAX || view->labels[index]) return ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandText *text = NULL;
        result = argand_text_create(allocator, label.text, &text);
        if (result == ARGAND_RESULT_OK)
            result = argand_text_layout_create(allocator, text, &layout, &view->labels[index]);
        argand_text_destroy(text);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static uint32_t fit_axis(uint32_t size, ArgandExtentRange bounds)
{
    if (size < bounds.min) return bounds.min;
    return bounds.bounded && size > bounds.max ? bounds.max : size;
}

static ArgandResult measure_view(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const GraphView *view = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){fit_axis(view->options.preferred.columns, bounds.columns),
                            fit_axis(view->options.preferred.rows, bounds.rows)};
    return ARGAND_RESULT_OK;
}

static void dispose_map(void *value)
{
    GraphPaint *map = value;
    const ArgandAllocator allocator = map->allocator;
    argand_graph_layout_destroy(map->layout);
    argand_release(&allocator, map->cells, map->bytes, ARGAND_ALIGNMENT(GraphCell));
    argand_release(&allocator, map, sizeof(*map), ARGAND_ALIGNMENT(GraphPaint));
}

static ArgandResult begin_map(const GraphView *view, ArgandPaintContext *paint, ArgandCellSize size, GraphPaint **out)
{
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (clip.size.columns > SIZE_MAX / sizeof(GraphCell) / clip.size.rows)
        return ARGAND_RESULT_OUT_OF_RANGE;
    GraphPaint *map = argand_allocate(&view->allocator, sizeof(*map), ARGAND_ALIGNMENT(GraphPaint));
    if (!map) return ARGAND_RESULT_ALLOCATION_FAILED;
    *map = (GraphPaint){.allocator=view->allocator,.layout=view->layout,.clip=clip,.size=size};
    map->bytes = (size_t)clip.size.columns * clip.size.rows * sizeof(GraphCell);
    argand_graph_layout_retain(map->layout);
    argand_component_attach_paint_data(paint, map, dispose_map);
    map->cells = argand_allocate(&view->allocator, map->bytes, ARGAND_ALIGNMENT(GraphCell));
    if (!map->cells) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(map->cells, 0, map->bytes);
    *out = map;
    return ARGAND_RESULT_OK;
}

static GraphCell *map_cell(const GraphPaint *map, int64_t x, int64_t y)
{
    x -= map->clip.origin.x;
    y -= map->clip.origin.y;
    if (x < 0 || y < 0 || x >= map->clip.size.columns || y >= map->clip.size.rows) return NULL;
    return &map->cells[(size_t)y * map->clip.size.columns + (size_t)x];
}

static int32_t project_axis(double coordinate, uint32_t size)
{
    const uint32_t last = size - 1;
    return (int32_t)(coordinate * last + .5);
}

static ArgandCellPoint marker(const GraphPaint *map, size_t node)
{
    const ArgandPoint p = map->layout->nodes[node].position;
    return (ArgandCellPoint){project_axis(p.x, map->size.columns),project_axis(p.y, map->size.rows)};
}

typedef struct EdgeStroke {
    GraphPaint *map;
    uint32_t tag;
    char glyph, arrow;
    bool vertical;
    int64_t arrow_at;
} EdgeStroke;

static ArgandResult edge_cell(const void *context, int64_t x, int64_t y)
{
    const EdgeStroke *stroke = context;
    GraphCell *cell = map_cell(stroke->map, x, y);
    const bool at_arrow = stroke->arrow && (stroke->vertical ? y : x) == stroke->arrow_at;
    if (cell) *cell = (GraphCell){.tag=stroke->tag,.glyph=at_arrow ? stroke->arrow : stroke->glyph};
    return ARGAND_RESULT_OK;
}

static void stroke_edge(EdgeStroke *stroke, ArgandCellPoint a, ArgandCellPoint b, bool directed)
{
    const int64_t dx = (int64_t)b.x - a.x, dy = (int64_t)b.y - a.y;
    const uint64_t width = argand_line_magnitude(dx), height = argand_line_magnitude(dy);
    stroke->glyph = dx == 0 ? '|' : dy == 0 ? '-' : ((dx < 0) == (dy < 0) ? '\\' : '/');
    stroke->vertical = height > width;
    stroke->arrow = 0;
    if (directed && (width >= 2 || height >= 2)) {
        if (stroke->vertical) {
            stroke->arrow = dy < 0 ? '^' : 'v';
            stroke->arrow_at = (int64_t)b.y + (dy < 0 ? 1 : -1);
        } else {
            stroke->arrow = dx < 0 ? '<' : '>';
            stroke->arrow_at = (int64_t)b.x + (dx < 0 ? 1 : -1);
        }
    }
    (void)argand_line_raster(a, b, stroke->map->clip, edge_cell, stroke);
}

static void stroke_loop(EdgeStroke *stroke, ArgandCellPoint node, bool directed)
{
    const ArgandCellSize size = stroke->map->size;
    const int32_t x = size.columns < 2 ? node.x : node.x == 0 ? 1 : node.x - 1;
    const int32_t y = size.rows < 2 ? node.y : node.y == 0 ? 1 : node.y - 1;
    const ArgandCellPoint along_x = {x,node.y}, corner = {x,y}, along_y = {node.x,y};
    stroke_edge(stroke, node, along_x, false);
    stroke_edge(stroke, along_x, corner, false);
    stroke_edge(stroke, corner, along_y, false);
    stroke_edge(stroke, along_y, node, false);
    if (!directed) return;

    /* A loop's final leg has one cell before its destination. In a single
     * row, the return leg is horizontal instead. */
    if (y != node.y) {
        stroke->glyph = y < node.y ? 'v' : '^';
        (void)edge_cell(stroke, along_y.x, along_y.y);
    } else if (x != node.x) {
        stroke->glyph = x < node.x ? '>' : '<';
        (void)edge_cell(stroke, along_x.x, along_x.y);
    }
}

static void draw_edges(GraphPaint *map)
{
    for (size_t i = 0; i < map->layout->edge_count; ++i) {
        const GraphArc arc = map->layout->arcs[i];
        const ArgandCellPoint a = marker(map, arc.source), b = marker(map, arc.target);
        EdgeStroke stroke = {.map=map,.tag=(uint32_t)(map->layout->node_count+1+i)};
        const bool directed = map->layout->edges[i].directed;
        if (arc.source == arc.target) stroke_loop(&stroke,a,directed);
        else stroke_edge(&stroke,a,b,directed);
    }
}

static void draw_markers(GraphPaint *map)
{
    for (size_t i = 0; i < map->layout->node_count; ++i) {
        const ArgandCellPoint p = marker(map, i);
        GraphCell *cell = map_cell(map,p.x,p.y);
        if (cell) *cell = (GraphCell){.tag=(uint32_t)(i+1),
                                     .glyph=map->layout->nodes[i].pinned ? '@' : 'o'};
    }
}

static bool label_room(const GraphPaint *map, const ArgandSurfaceView *surface,
                        int64_t x, int64_t y, uint32_t columns)
{
    for (uint32_t i = 0; i < columns; ++i) {
        const GraphCell *cell = map_cell(map, x+i, y);
        double coverage;
        if (!cell || (cell->tag && cell->tag <= map->layout->node_count) ||
            argand_surface_coverage(surface,(ArgandCellPoint){(int32_t)(x+i),(int32_t)y},&coverage) != ARGAND_RESULT_OK ||
            coverage <= 0) return false;
    }
    return true;
}

static void draw_labels(const GraphView *view, GraphPaint *map, const ArgandSurfaceView *surface)
{
    if (!view->labels) return;
    for (size_t i = 0; i < map->layout->node_count; ++i) {
        const ArgandCellPoint p = marker(map, i);
        const ArgandTextLayout *layout = view->labels[i];
        const size_t clusters = argand_text_layout_cluster_count(layout);
        const uint32_t tag = (uint32_t)(i+1);
        for (size_t j = 0; j < clusters; ++j) {
            ArgandClusterView glyph;
            if (argand_text_layout_cluster(layout, j, &glyph) != ARGAND_RESULT_OK) continue;
            const int64_t x = (int64_t)p.x + 2 + glyph.position.x, y = p.y;
            if (!label_room(map,surface,x,y,glyph.columns)) continue;
            for (uint32_t k = 0; k < glyph.columns; ++k)
                *map_cell(map,x+k,y) = (GraphCell){tag,(uint32_t)(k ? CONTINUATION : j),0};
        }
    }
}

static ArgandResult paint_cell(const GraphView *view, ArgandPaintContext *paint, const GraphPaint *map,
                            ArgandCellPoint point, GraphCell tile)
{
    if (!tile.tag || tile.cluster == CONTINUATION) return ARGAND_RESULT_OK;
    const ArgandGraphHit item = decode_tag(map,tile.tag);
    ArgandRgba color = view->options.edge;
    if (item.kind == ARGAND_GRAPH_HIT_NODE)
        color = map->layout->nodes[tile.tag-1].pinned ? view->options.pinned : view->options.node;
    if (same_hit(item,view->selection)) color = view->options.selected;
    if (tile.glyph)
        return argand_paint_glyph(paint,point,(ArgandByteView){&tile.glyph,1},1,(ArgandCellStyle){.foreground=color});
    ArgandClusterView glyph;
    ArgandResult result = argand_text_layout_cluster(view->labels[tile.tag-1],tile.cluster,&glyph);
    if (result != ARGAND_RESULT_OK) return result;
    if (glyph.glyph.count == 1 && glyph.glyph.data[0] == ' ') {
        for (uint32_t i = 0; i < glyph.columns; ++i) {
            const ArgandCellPoint p = {(int32_t)((int64_t)point.x+i),point.y};
            result = argand_paint_glyph(paint,p,glyph.glyph,1,(ArgandCellStyle){.foreground=color});
            if (result != ARGAND_RESULT_OK) return result;
        }
        return ARGAND_RESULT_OK;
    }
    return argand_paint_glyph(paint,point,glyph.glyph,(uint8_t)glyph.columns,(ArgandCellStyle){.foreground=color});
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const GraphView *view = value;
    if (size.columns > (uint32_t)INT32_MAX + 1 || size.rows > (uint32_t)INT32_MAX + 1)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},view->options.background);
    if (result != ARGAND_RESULT_OK || !view->layout->node_count) return result;
    GraphPaint *map;
    result = begin_map(view,paint,size,&map);
    if (result != ARGAND_RESULT_OK) return result;
    draw_edges(map);
    draw_markers(map);
    draw_labels(view,map,paint->surface);
    for (uint32_t y = 0; y < clip.size.rows; ++y) {
        for (uint32_t x = 0; x < clip.size.columns; ++x) {
            const ArgandCellPoint point = {(int32_t)((int64_t)clip.origin.x+x),(int32_t)((int64_t)clip.origin.y+y)};
            result = paint_cell(view,paint,map,point,map->cells[(size_t)y*clip.size.columns+x]);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandGraphHit local_hit(const ArgandPlacement *place, ArgandCellPoint local, ArgandOwnerToken owner)
{
    const GraphPaint *map = place->paint_data;
    if (!map) return (ArgandGraphHit){0};
    const GraphCell *tile = map_cell(map,local.x,local.y);
    if (!tile || !tile->tag) return (ArgandGraphHit){0};
    const ArgandCellPoint frame = {(int32_t)((int64_t)local.x+place->surface.bounds.origin.x),
                                   (int32_t)((int64_t)local.y+place->surface.bounds.origin.y)};
    ArgandCellView cell;
    if (argand_frame_cell(place->surface.frame,frame,&cell) != ARGAND_RESULT_OK || !cell.glyph_columns ||
        cell.owner != owner || !argand_surface_contains_frame(&place->surface,frame)) return (ArgandGraphHit){0};
    return decode_tag(map,tile->tag);
}

static ArgandGraphHit nearby_node(const GraphView *view, const ArgandPlacement *place, bool backwards)
{
    const GraphPaint *map = place->paint_data;
    if (!map) return (ArgandGraphHit){0};
    ArgandGraphHit wrap = {0};
    const ArgandGraphId current = view->selection.kind == ARGAND_GRAPH_HIT_NODE ? view->selection.id : 0;
    for (size_t step = 0; step < map->layout->node_count; ++step) {
        const size_t i = backwards ? map->layout->node_count-1-step : step;
        const ArgandGraphId id = map->layout->nodes[i].id;
        const ArgandGraphHit hit = local_hit(place,marker(map,i),argand_node_owner(view->mount));
        if (hit.kind != ARGAND_GRAPH_HIT_NODE || hit.id != id || !valid_selection(view->layout,hit)) continue;
        if (!wrap.id) wrap = hit;
        if (!current || (backwards ? id < current : id > current)) return hit;
    }
    return wrap;
}

static ArgandResult graph_event(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    GraphView *view = value;
    const ArgandPlacement *place = argand_tree_placement(view->mount.tree,view->mount);
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET || !place) return ARGAND_RESULT_OK;
    ArgandGraphHit selected = {0};
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && event->data.pointer.button == ARGAND_BUTTON_PRIMARY) {
        ArgandCellPoint local;
        if (!argand_event_local_position(context,&local)) return ARGAND_RESULT_OK;
        selected = local_hit(place,local,argand_node_owner(view->mount));
    } else if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE &&
               !event->data.key.modifiers) {
        const uint32_t key = event->data.key.key;
        if (key == ARGAND_KEY_LEFT || key == ARGAND_KEY_UP) selected = nearby_node(view,place,true);
        else if (key == ARGAND_KEY_RIGHT || key == ARGAND_KEY_DOWN) selected = nearby_node(view,place,false);
    }
    if (!selected.id || !valid_selection(view->layout,selected)) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN)
        reply->focus = view->mount.tree->nodes[view->mount.slot].options.focusable;
    reply->consume = true;
    if (same_hit(view->selection,selected)) return ARGAND_RESULT_OK;
    const ArgandIntentField fields[] = {{.id=1,.value={.kind=ARGAND_VALUE_U64,.as.u64=selected.kind}},
                                        {.id=2,.value={.kind=ARGAND_VALUE_U64,.as.u64=selected.id}}};
    const ArgandResult result = argand_event_emit_fields(context,ARGAND_INTENT_GRAPH_SELECTION,fields,2);
    if (result == ARGAND_RESULT_OK) {
        view->selection = selected;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return result;
}

static ArgandResult layout_view(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps graph_ops = {.measure=measure_view,.layout=layout_view,.update=NULL,.paint=paint_view,.event=graph_event,.dispose=dispose_view};

static ArgandResult validate_mount(const ArgandTree *tree, ArgandNodeId node)
{
    const ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    return tree->nodes[node.slot].ops.paint == paint_view ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_graph_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                              const ArgandGraphViewOptions *options, ArgandNodeId *out)
{
    if (!tree || !out || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (argand_node_null(parent)) {
        if (tree->root != ARGAND_NO_SLOT) return ARGAND_RESULT_INVALID_ARGUMENT;
    } else {
        const ArgandResult result = argand_node_validate(tree,parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    GraphView *view = argand_allocate(&tree->allocator,sizeof(*view),ARGAND_ALIGNMENT(GraphView));
    ArgandResult result = ARGAND_RESULT_ALLOCATION_FAILED;
    if (view) {
        *view = (GraphView){.allocator=tree->allocator};
        result = build_view(view,options);
    }
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,parent,&graph_ops,view,mount,out);
    if (result == ARGAND_RESULT_OK) view->mount = *out;
    else if (view) {
        tree->busy = true;
        dispose_view(view);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_graph_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandGraphViewOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = validate_mount(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    GraphView *view = tree->nodes[node.slot].state;
    GraphView replacement = {.allocator=view->allocator,.mount=node,.selection=view->selection};
    tree->busy = true;
    result = build_view(&replacement,options);
    if (result == ARGAND_RESULT_OK) {
        if (!valid_selection(replacement.layout,replacement.selection)) replacement.selection = (ArgandGraphHit){0};
        release_graph(view);
        *view = replacement;
        argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    } else release_graph(&replacement);
    tree->busy = false;
    return result;
}

ArgandResult argand_graph_view_selection(const ArgandTree *tree, ArgandNodeId node, ArgandGraphHit *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = validate_mount(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    const GraphView *view = tree->nodes[node.slot].state;
    *out = view->selection;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_view_select(ArgandTree *tree, ArgandNodeId node, ArgandGraphHit selection)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = validate_mount(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    GraphView *view = tree->nodes[node.slot].state;
    if (!valid_selection(view->layout,selection)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!same_hit(view->selection,selection)) {
        view->selection = selection;
        argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_view_hit(const ArgandTree *tree, ArgandNodeId node, ArgandCellPoint frame, ArgandGraphHit *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = validate_mount(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandPlacement *place = argand_tree_placement(tree,node);
    *out = (ArgandGraphHit){0};
    if (place && place->enabled && argand_surface_contains_frame(&place->surface,frame)) {
        const int64_t x = (int64_t)frame.x - place->surface.bounds.origin.x;
        const int64_t y = (int64_t)frame.y - place->surface.bounds.origin.y;
        if (x >= 0 && y >= 0 && x <= INT32_MAX && y <= INT32_MAX)
            *out = local_hit(place,(ArgandCellPoint){(int32_t)x,(int32_t)y},argand_node_owner(node));
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_graph_event_decode(ArgandEventIntentView intent, ArgandGraphHit *out)
{
    const ArgandIntentField *fields = intent.fields;
    if (!out || intent.intent.kind != ARGAND_INTENT_GRAPH_SELECTION ||
        intent.payload_kind != ARGAND_INTENT_FIELDS || intent.field_count != 2 || !fields ||
        fields[0].id != 1 || fields[0].value.kind != ARGAND_VALUE_U64 ||
        fields[1].id != 2 || fields[1].value.kind != ARGAND_VALUE_U64 || !fields[1].value.as.u64 ||
        fields[0].value.as.u64 < ARGAND_GRAPH_HIT_NODE || fields[0].value.as.u64 > ARGAND_GRAPH_HIT_EDGE)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandGraphHit){.kind=(ArgandGraphHitKind)fields[0].value.as.u64,.id=fields[1].value.as.u64};
    return ARGAND_RESULT_OK;
}
