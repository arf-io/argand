#ifndef ARGAND_GRAPH_SPATIAL_H
#define ARGAND_GRAPH_SPATIAL_H

#include <argand/numeric.h>
#include <argand/component.h>
#include <argand/event_rules.h>
#include <argand/skin.h>
#include <argand/layer_raster.h>
#include <argand/layout.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Graphs placed in world space. Node IDs are nonzero and unique. World
 * axes are those of <argand/spatial.h>: +y up, +z toward a camera at
 * zero yaw. */
/* The stock limits of a graph laid out in space, which a zero max_nodes and max_edges in its layout options select. */
enum { ARGAND_GRAPH_SPATIAL_MAX_NODES = 512, ARGAND_GRAPH_SPATIAL_MAX_EDGES = 4096 };

typedef struct ArgandGraphSpatialNode {
    uint64_t id;
    bool pinned;
    ArgandVec3 position;         /* Where a pinned node stays. */
    double width, height;        /* World extent used for spacing. Zero selects the layout's stock extent. */
} ArgandGraphSpatialNode;

/* Directed. Self loops, cycles and parallel edges are valid. */
typedef struct ArgandGraphSpatialEdge {
    uint64_t source, target;
    double weight;               /* Spring strength factor, in [0.01,100]. Zero selects 1. */
} ArgandGraphSpatialEdge;

typedef struct ArgandGraphSpatialData {
    const ArgandGraphSpatialNode *nodes;
    size_t node_count;
    const ArgandGraphSpatialEdge *edges;
    size_t edge_count;
} ArgandGraphSpatialData;

/*   PACKED    nodes in one strongly connected group share a rank; ranks
 *             follow the condensed graph. Each weakly connected component
 *             is ordered by alternating barycentre sweeps, placed, and the
 *             components are packed side by side along x. Force mode
 *             starts from seeded positions and relaxes with repulsion,
 *             collision and weighted springs. Output is rounded to 1e-6.
 *   GRID      ranks by repeated removal of sources (nodes left in a cycle
 *             take rank 1), columns in input order on a fixed pitch. Force
 *             mode starts from seeded positions and relaxes with inverse
 *             square repulsion and springs.
 *   CALLBACK  the place callback writes every position. */
typedef enum ArgandGraphSpatialKind {
    ARGAND_GRAPH_SPATIAL_PACKED, ARGAND_GRAPH_SPATIAL_GRID, ARGAND_GRAPH_SPATIAL_CALLBACK
} ArgandGraphSpatialKind;
typedef enum ArgandGraphSpatialMode {
    ARGAND_GRAPH_SPATIAL_LAYERED, ARGAND_GRAPH_SPATIAL_FORCE, ARGAND_GRAPH_SPATIAL_RADIAL
} ArgandGraphSpatialMode;
/* DOWN stacks ranks downward along y. ACROSS turns the finished packed
 * layout a quarter turn so ranks run along +x (pinned nodes stay). */
typedef enum ArgandGraphSpatialAxis { ARGAND_GRAPH_SPATIAL_DOWN, ARGAND_GRAPH_SPATIAL_ACROSS } ArgandGraphSpatialAxis;

/* Numeric kernels come from an ArgandMath (<argand/numeric.h>). The stock
 * ones are the bundled fdlibm argand_sin and argand_cos (degrees converting as
 * x * (pi / 180)), the correctly rounded square root, and a scaled,
 * compensated length, so a layout gives the same bits on every platform.
 * Packed radial angles are radians and grid radial angles degrees: a
 * record's members see them converted to its unit. */

/* Packed controls. With exact false every zero field selects its stock
 * value (shown in brackets); with exact true every field is used as given.
 * Ranges are checked either way. */
typedef struct ArgandGraphSpatialPacked {
    uint32_t seed;               /* Any value; zero is a seed. */
    uint32_t iterations;         /* Force steps, 0..800 [180]. */
    uint32_t sweeps;             /* Barycentre passes, 0..24 [8]. */
    double node_gap;             /* Between neighbours in a rank, 0.5..80 [14]. */
    double layer_gap;            /* Between ranks, 1..80 [17]. */
    double depth_gap;            /* z step per rank in three dimensions, 0..80 [4]. */
    double repulsion;            /* 0..500 [65]. */
    double spring;               /* 0..1 [0.04]. */
    double link_length;          /* Spring rest length, 1..100 [13]. */
    double damping;              /* Velocity kept per step, 0..0.99 [0.76]. */
    double time_step;            /* 0.01..1 [0.3]. */
    double collision;            /* Overlap push, 0..1 [1]. */
    bool exact;
} ArgandGraphSpatialPacked;

/* Grid controls. Zero fields select stock values unless exact is set. */
typedef struct ArgandGraphSpatialGrid {
    double spacing;              /* 5..120 [30]. */
    double pitch_x, pitch_y;     /* Least column and rank pitch [1.5 and 0.65 spacing]. The
                                  * widest node width and tallest node height raise them. */
    double stagger;              /* z of odd ranks in three dimensions [0.2 spacing]. */
    ArgandVec3 origin;           /* Centre of the grid and of the radial rings. */
    uint32_t iterations;         /* Force steps, 1..512 [80]. */
    uint32_t seed;               /* Force start positions; zero is a seed. */
    bool exact;
} ArgandGraphSpatialGrid;

typedef struct ArgandGraphSpatialPlacement {
    uint64_t id;
    ArgandVec3 position;
    uint32_t rank, component, group; /* group: strongly connected group (packed), else the rank. */
} ArgandGraphSpatialPlacement;

/* The callback receives the graph and writes one placement per node, in
 * input order. Its result is returned unchanged. */
typedef ArgandResult (*ArgandGraphSpatialPlace)(void *user, const ArgandGraphSpatialData *data,
                                                ArgandGraphSpatialPlacement *out);

typedef struct ArgandGraphSpatialLayoutOptions {
    ArgandGraphSpatialKind kind;
    ArgandGraphSpatialMode mode;
    ArgandGraphSpatialAxis axis;
    bool flat;                   /* Two dimensions: z stays zero. */
    ArgandGraphSpatialPacked packed;
    ArgandGraphSpatialGrid grid;
    ArgandMath math;
    ArgandGraphSpatialPlace place;
    void *place_user;
    /* The most it takes, zero for the stock 512 nodes and 4096 edges; a graph past one is OUT_OF_RANGE. The graph
     * scene view takes its limits from its layout. */
    uint32_t max_nodes, max_edges;
} ArgandGraphSpatialLayoutOptions;

typedef struct ArgandGraphSpatialSummary {
    uint32_t ranks, components, groups;
    uint32_t cycle_nodes;        /* Nodes in a cycle (packed) or left unranked (grid). */
} ArgandGraphSpatialSummary;

/* Deterministic: the same data and options give the same bits. out holds
 * node_count records in input order. Packed ordering ties and seeds use
 * each ID's decimal string, compared bytewise. summary is optional.
 * Errors leave out untouched. */
ArgandResult argand_graph_spatial_layout(const ArgandAllocator *allocator, const ArgandGraphSpatialData *data,
                                         const ArgandGraphSpatialLayoutOptions *options, ArgandGraphSpatialPlacement *out,
                                         ArgandGraphSpatialSummary *summary);

/* ---- A mounted view of a graph in world space ----
 *
 * Edges are lines with an optional dot, drawn as layered fragments through
 * <argand/layer_raster.h>: each edge is one owner, its fragments merge,
 * and every cell resolves to its nearest owner over the others. Each node
 * carries a card: a bordered panel of text rows centred on the node's
 * projection, drawn far to near over the raster with the encoded-sRGB mix
 * of <argand/paint_mix.h> (a fill tints braille and half-block ink; a
 * glyph replaces a cell over the color it showed). Overlay cards (an
 * inspector, a legend) are drawn last. */

/* One text row, laid out by <argand/text_layout.h> with cluster wrap:
 * wide clusters take two columns and combining marks stay with their base.
 * indent shifts the row right and narrows it; width, when nonzero, narrows
 * it further. gap adds blank lines after it. A nonzero link makes the
 * row's cells hit as that node. An empty row takes one line. */
typedef struct ArgandGraphSceneRow {
    ArgandByteView text;
    ArgandRgba color;            /* Alpha scales the ink's coverage. */
    uint32_t indent, width, gap;
    uint64_t link;
} ArgandGraphSceneRow;

/* A zero card is a borderless, unfilled card with no text. Widths count
 * the border; padding is inside it. fill_opacity and ink_opacity scale
 * coverage in (0,1]; zero selects 1. A placed card uses origin (view
 * cells) instead of centring on its node. Text never leaves the card.
 * The rows after the first fixed_rows move up by scroll lines and are
 * clipped to start on the line after the fixed rows' text, so a heading
 * stays while the content scrolls under it. The rows are borrowed as the
 * options' arrays are; rows a card callback sets are read before its next
 * call. A count with no rows is refused. */
typedef struct ArgandGraphSceneCard {
    const ArgandGraphSceneRow *rows;
    uint32_t row_count;
    ArgandBoxInsets padding;
    uint32_t min_columns, max_columns; /* Zero max leaves the width open. */
    uint32_t min_rows, max_rows; /* Height bounds, the border counted; zero max is open. */
    bool bordered;
    ArgandBorderGlyphs border;   /* Empty strokes select the rounded ones. */
    ArgandRgba border_color;
    ArgandRgba fill;             /* Zero alpha draws no fill. */
    double fill_opacity, ink_opacity;
    bool hidden, placed;
    ArgandCellPoint origin;
    ArgandWidthPolicy width;     /* Zero members select one column. */
    uint32_t fixed_rows, scroll;
} ArgandGraphSceneCard;

/* Columns and rows a card occupies. */
ArgandResult argand_graph_scene_card_size(const ArgandGraphSceneCard *card, ArgandCellSize *out);

typedef struct ArgandGraphSceneNode {
    ArgandGraphSpatialNode node;  /* ID, pin and layout extents. Unless the view lays out, position is the target. */
    ArgandVec3 from;              /* Where a transition starts. */
    ArgandGraphSceneCard card;
} ArgandGraphSceneNode;

/* opacity scales coverage in (0,1], zero selecting 1; selected_opacity is
 * used when either end is selected and zero selects opacity. A nonzero
 * tip draws a dot that fraction of the way from source to target. The
 * members after it are as if they were not there while they are zero.
 *   width        how many samples the line is across, 0 to 32; up to 1 it is
 *                one. A cell has two columns and four rows of them.
 *   label        lies on the middle of the edge, or a third of the way from
 *                either end where a card or another label is, and nowhere when
 *                there is no such place. The wider edge has the first choice.
 *                Borrowed, as the edges are. A hit on it is one on its edge.
 *   label_color  alpha zero is the color of the edge. The opacities are the
 *                line's: a label is as opaque as its own color.
 *   pulse_us     a light goes from source to target in this time, over and
 *                over. Reduced motion shows none.
 *   pulse_phase  0 to 1, how far it is at time zero.
 *   pulse_color  alpha zero is white. */
typedef struct ArgandGraphSceneEdge {
    ArgandGraphSpatialEdge edge;
    ArgandRgba color;
    double opacity, selected_opacity, tip;
    double width;
    ArgandByteView label;
    ArgandRgba label_color;
    ArgandTimeUs pulse_us;
    double pulse_phase;
    ArgandRgba pulse_color;
} ArgandGraphSceneEdge;

/* What a card callback knows about the frame. sample is the node's
 * projection in sample coordinates of the view's raster (two columns
 * and four rows per cell). */
typedef struct ArgandGraphSceneCardState {
    uint64_t node;
    size_t index;                /* In the options' node array. */
    ArgandVec3 position;         /* Eased position this frame. */
    double depth;
    ArgandPoint sample;
    ArgandCellSize size;         /* The card's size before the callback. */
    bool selected, hovered;
    ArgandTimeUs now;
} ArgandGraphSceneCardState;

/* Card stacking. DEPTH draws far to near, ties by ascending node ID;
 * INPUT draws in the node array's order. */
typedef enum ArgandGraphSceneOrder { ARGAND_GRAPH_SCENE_DEPTH, ARGAND_GRAPH_SCENE_INPUT } ArgandGraphSceneOrder;

/* Selecting a node can rearrange the graph around it in the view plane:
 * its parents on rows above it, its children below, then its parents'
 * other children, then the rest, each row centred, at the view depth of
 * anchor (clamped to [min_depth, max_depth]; zero max is open). A slot is
 * the widest and tallest card, at least min_card, plus gap; columns_width
 * cells hold the slots of a row (zero: the card clip's width). The
 * selected row sits rows * (top - 0.5) cells from the view centre, rows
 * being the card clip's height unless given. Pinned nodes stay. Clearing
 * the selection returns every node to its layout position. Either way
 * nodes travel from where they are over duration_us (zero: 900 ms). */
typedef struct ArgandGraphSceneFocus {
    bool enabled;
    ArgandTimeUs duration_us;
    ArgandEasing easing;
    ArgandVec3 anchor;
    double min_depth, max_depth;
    ArgandCellSize min_card, gap;
    uint32_t columns_width;
    double rows, top;
} ArgandGraphSceneFocus;

/* Every member is optional. Arrays are borrowed until the node is
 * removed or set again.
 *   fixed          node positions are final; otherwise layout places them.
 *   transition_*   nodes travel from `from` to their targets over
 *                  transition_us from transition_start (tree time),
 *                  shaped by easing.
 *   view           the raster view; a zero view frames the graph from +z
 *                  with a 0.7 radian vertical field.
 *   raster         the layer raster's rules; cells are the view's size.
 *   edge_tag       edges' fragment tag. Edge i is owner edge_tag.owner
 *                  + i + 1. tip_size is the dot's world radius.
 *   underlay       draws into the raster before the edges (a sky).
 *   card_clip      cells cards may touch; zero size is the whole view.
 *   card           restyles, moves or hides any card every frame.
 *   overlays       cards drawn over everything, at their origins.
 *   selected       the selected node; a change starts the focus motion. */
typedef struct ArgandGraphSceneOptions {
    const ArgandGraphSceneNode *nodes;
    size_t node_count;
    const ArgandGraphSceneEdge *edges;
    size_t edge_count;
    bool fixed;
    ArgandGraphSpatialLayoutOptions layout;
    ArgandTimeUs transition_start, transition_us;
    ArgandEasing easing;
    ArgandLayerCamera view;
    ArgandLayerRasterOptions raster;
    ArgandRgba background;
    ArgandLayerTag edge_tag;
    double tip_size;
    ArgandResult (*underlay)(void *user, ArgandLayerRaster *raster, const ArgandLayerCamera *view, ArgandTimeUs now);
    ArgandCellRect card_clip;
    ArgandGraphSceneOrder order;
    uint64_t selected, hovered;
    ArgandGraphSceneFocus focus;
    ArgandResult (*card)(void *user, const ArgandGraphSceneCardState *state, ArgandGraphSceneCard *card);
    const ArgandGraphSceneCard *overlays;
    size_t overlay_count;
    void *user;
    ArgandCellSize preferred;    /* Zero selects 60 by 20 on an unbounded axis. */
} ArgandGraphSceneOptions;

typedef struct ArgandGraphSceneHit {
    ArgandGraphHitKind kind;
    uint64_t id;                 /* Node ID, the edge's index plus one, or the overlay's index plus one. */
} ArgandGraphSceneHit;

enum { ARGAND_INTENT_GRAPH_SCENE_SELECTION = 0x4e470002 };

ArgandResult argand_graph_scene_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                      const ArgandGraphSceneOptions *options, ArgandNodeId *out);
/* Replace the options. A changed selection starts the focus motion at the
 * tree's current time; an unchanged one keeps any motion under way. */
ArgandResult argand_graph_scene_set(ArgandTree *tree, ArgandNodeId node, const ArgandGraphSceneOptions *options);
/* Positions the view drew last, in node order. count is optional. */
ArgandResult argand_graph_scene_positions(const ArgandTree *tree, ArgandNodeId node, const ArgandVec3 **positions, size_t *count);
/* Select (zero clears) and hover a node, as set with only those changed. */
ArgandResult argand_graph_scene_select(ArgandTree *tree, ArgandNodeId node, uint64_t selected, uint64_t hovered);
ArgandResult argand_graph_scene_selection(const ArgandTree *tree, ArgandNodeId node, uint64_t *selected);
/* The topmost card or overlay under a component-local cell of the last
 * painted frame (a linked overlay row hits as its node), else the edge
 * owning the cell or named in it. A primary pointer press on a node or linked row selects
 * it and emits ARGAND_INTENT_GRAPH_SCENE_SELECTION with the node ID in field 1. */
ArgandResult argand_graph_scene_hit(const ArgandTree *tree, ArgandNodeId node, ArgandCellPoint cell, ArgandGraphSceneHit *out);
/* The node a ARGAND_INTENT_GRAPH_SCENE_SELECTION intent selected. */
ArgandResult argand_graph_scene_event_decode(ArgandEventIntentView intent, uint64_t *node);

#ifdef __cplusplus
}
#endif
#endif
