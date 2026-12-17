/* Graph 3D: graphs laid out and drawn in world space with the stock SDK.
 *
 *   graph_3d frame TIME_US [SCENE...] [--dump PATH] [--hits PATH]
 *       the atlas `graph` component (the work-graph recipe) at a scene
 *       time, over the screen: environment stars, header bar,
 *       compact prompt and status line. Scene flags:
 *         --source           the packed (LayoutJob) layout and compact cards
 *         --overlap          five more edges on 3 -> 4, one per remaining kind
 *         --select ID@US     select a node at a scene time, as a command
 *         --click X,Y@US     press the primary button on a cell at a time
 *         --detail ID        give a node 50 lines of detail
 *         --scroll ROWS@US   scroll the inspector (up to four times)
 *       --hits writes the hit under every graph cell.
 *   graph_3d layout < SPEC
 *       lay out a graph read from SPEC and print every node position with
 *       full precision. SPEC lines: "kind packed|grid|callback", "mode
 *       layered|force|radial", "axis down|across", "flat 0|1", "math
 *       stock|old|libm", "<control> <value>" for every packed and grid
 *       control, "origin x y z", "cards rows fov depth", "node id pinned x
 *       y z width height", "node id pinned x y z card W H", "edge source
 *       target weight".
 *
 * The look lives here as data and formulas: the work-graph
 * records, card rows and colours, the kind hue, the depth fade, the star
 * field's placement, brightness and twinkle, and the numeric
 * kernels, chosen from <argand/numeric.h>. Everything is drawn by stock
 * components.
 */
#include "graph3d_art.h"

#include <argand/backdrop.h>
#include <argand/color.h>
#include <argand/editor.h>
#include <argand/graph_spatial.h>
#include <argand/layout.h>
#include <argand/notification.h>
#include <argand/numeric.h>
#include <argand/paint_mix.h>
#include <argand/present.h>
#include <argand/prompt.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
#define TEXT(s) ((ArgandByteView){(s), strlen(s)})

enum { MAX_NODES = ARGAND_GRAPH_SPATIAL_MAX_NODES, MAX_EDGES = ARGAND_GRAPH_SPATIAL_MAX_EDGES };

/* ---- The kernels, from <argand/numeric.h> ---- */

static double libm_sin(void *user, double angle) { return user ? sin(angle * (3.14159265358979323846 / 180)) : sin(angle); }
static double libm_cos(void *user, double angle) { return user ? cos(angle * (3.14159265358979323846 / 180)) : cos(angle); }
static double libm_sqrt(void *user, double value) { (void)user; return sqrt(value); }
static double libm_hypot(void *user, double x, double y, double z) { (void)user; return sqrt(x * x + y * y + z * z); }

/* ---- graph_3d layout ---- */

static int named(const char *value, const char *const *names, int count)
{
    for (int i = 0; i < count; ++i) if (!strcmp(value, names[i])) return i;
    return -1;
}

static int layout_command(void)
{
    double card_scale = 1;
    static ArgandGraphSpatialNode nodes[MAX_NODES];
    static ArgandGraphSpatialEdge edges[MAX_EDGES];
    static ArgandGraphSpatialPlacement out[MAX_NODES];
    ArgandGraphSpatialData data = {.nodes = nodes, .node_count = 0, .edges = edges, .edge_count = 0};
    ArgandGraphSpatialLayoutOptions options = {0};
    int kernels = 0;
    char line[512], key[64], word[64];
    static const char *const kinds[] = {"packed", "grid", "callback"};
    static const char *const modes[] = {"layered", "force", "radial"};
    static const char *const axes[] = {"down", "across"};
    static const char *const maths[] = {"stock", "old", "libm"};
    while (fgets(line, sizeof line, stdin)) {
        double v[8] = {0};
        if (sscanf(line, "%63s", key) != 1) continue;
        const char *rest = line + strlen(key);
        if (!strcmp(key, "kind") || !strcmp(key, "mode") || !strcmp(key, "axis") || !strcmp(key, "math")) {
            if (sscanf(rest, "%63s", word) != 1) return 2;
            const int k = !strcmp(key, "kind") ? named(word, kinds, 3) : !strcmp(key, "mode") ? named(word, modes, 3) :
                          !strcmp(key, "axis") ? named(word, axes, 2) : named(word, maths, 3);
            if (k < 0) return 2;
            if (!strcmp(key, "kind")) options.kind = (ArgandGraphSpatialKind)k;
            else if (!strcmp(key, "mode")) options.mode = (ArgandGraphSpatialMode)k;
            else if (!strcmp(key, "axis")) options.axis = (ArgandGraphSpatialAxis)k;
            else kernels = k;
            continue;
        }
        const int count = sscanf(rest, "%lf %lf %lf %lf %lf %lf %lf %lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
        ArgandGraphSpatialPacked *p = &options.packed;
        ArgandGraphSpatialGrid *g = &options.grid;
        if (!strcmp(key, "node") && count >= 5 && data.node_count < MAX_NODES && strstr(rest, "card")) {
            /* A card of W x H cells, as world extents at the card depth. */
            int id, pinned, w, h;
            double x, y, z;
            if (sscanf(rest, "%d %d %lf %lf %lf card %d %d", &id, &pinned, &x, &y, &z, &w, &h) != 7) return 2;
            nodes[data.node_count++] = (ArgandGraphSpatialNode){.id = (uint64_t)id, .pinned = pinned != 0, .position = {x, y, z},
                                                                .width = (w + 4) * 2 / card_scale, .height = (h + 2) * 4 / card_scale};
        } else if (!strcmp(key, "cards") && count == 3)
            card_scale = graph3d_focal(v[0], v[1]) / v[2];
        else if (!strcmp(key, "node") && count == 7 && data.node_count < MAX_NODES)
            nodes[data.node_count++] = (ArgandGraphSpatialNode){.id = (uint64_t)v[0], .pinned = v[1] != 0, .position = {v[2], v[3], v[4]}, .width = v[5], .height = v[6]};
        else if (!strcmp(key, "edge") && count == 3 && data.edge_count < MAX_EDGES)
            edges[data.edge_count++] = (ArgandGraphSpatialEdge){.source = (uint64_t)v[0], .target = (uint64_t)v[1], .weight = v[2]};
        else if (!strcmp(key, "flat")) options.flat = v[0] != 0;
        else if (!strcmp(key, "exact")) p->exact = g->exact = v[0] != 0;
        else if (!strcmp(key, "seed")) p->seed = g->seed = (uint32_t)v[0];
        else if (!strcmp(key, "iterations")) p->iterations = g->iterations = (uint32_t)v[0];
        else if (!strcmp(key, "sweeps")) p->sweeps = (uint32_t)v[0];
        else if (!strcmp(key, "node_gap")) p->node_gap = v[0];
        else if (!strcmp(key, "layer_gap")) p->layer_gap = v[0];
        else if (!strcmp(key, "depth_gap")) p->depth_gap = v[0];
        else if (!strcmp(key, "repulsion")) p->repulsion = v[0];
        else if (!strcmp(key, "spring")) p->spring = v[0];
        else if (!strcmp(key, "link_length")) p->link_length = v[0];
        else if (!strcmp(key, "damping")) p->damping = v[0];
        else if (!strcmp(key, "time_step")) p->time_step = v[0];
        else if (!strcmp(key, "collision")) p->collision = v[0];
        else if (!strcmp(key, "spacing")) g->spacing = v[0];
        else if (!strcmp(key, "pitch_x")) g->pitch_x = v[0];
        else if (!strcmp(key, "pitch_y")) g->pitch_y = v[0];
        else if (!strcmp(key, "stagger")) g->stagger = v[0];
        else if (!strcmp(key, "origin") && count == 3) g->origin = (ArgandVec3){v[0], v[1], v[2]};
        else return 2;
    }
    /* The packed layout's kernels are the SDK's stock ones. Its
     * grid layout used the table sine (degrees) and the Newton root. libm
     * swaps every kernel for the C library's, to measure how far it drifts. */
    const bool grid = options.kind == ARGAND_GRAPH_SPATIAL_GRID;
    if (kernels == 1 && grid) options.math = (ArgandMath){.sine = graph3d_table_sin, .cosine = graph3d_table_cos, .square_root = graph3d_newton_sqrt};
    if (kernels == 2)
        options.math = (ArgandMath){.unit = grid ? ARGAND_ANGLE_DEGREES : ARGAND_ANGLE_RADIANS, .sine = libm_sin, .cosine = libm_cos,
                                 .square_root = libm_sqrt, .length = libm_hypot, .user = grid ? &options : NULL};
    ArgandGraphSpatialSummary summary;
    const ArgandResult result = argand_graph_spatial_layout(NULL, &data, &options, out, &summary);
    if (result != ARGAND_RESULT_OK) {
        printf("error %d\n", (int)result);
        return 1;
    }
    printf("summary %u %u %u %u\n", summary.ranks, summary.components, summary.groups, summary.cycle_nodes);
    for (size_t i = 0; i < data.node_count; ++i)
        printf("node %llu %.17g %.17g %.17g %u %u %u\n", (unsigned long long)out[i].id, out[i].position.x,
               out[i].position.y, out[i].position.z, out[i].rank, out[i].component, out[i].group);
    return 0;
}

/* ---- The work graph, as the atlas shows it ---- */

typedef struct WorkNode { uint64_t id; const char *kind, *label, *status, *sha; } WorkNode;
static const WorkNode work[] = {
    {1, "Project", "Project / Human-centered operations", "ready",
     "1b07bf8b234eeafd6ce21970a6d1d48570608f057d449cd553a53fc2180e65d0"},
    {2, "Session", "Session: provenance reconciliation", "ready",
     "eafa40ca91cbfb7fdcd2b5a6542a42b06175ec2556a51cd086af27595a3b49a2"},
    {3, "Turn", "Turn: inspect the pending requests", "ready",
     "63a73ec068795df217078f0d9a7c254e064b5ca9cc76c12af1289feb8bbf42d0"},
    {4, "Request", "Request: validate the supplied source records", "waiting",
     "daa4daf91882ef8a43fb9962f01d049b128a98708ff7bcf2a77c889be2c3861c"},
    {5, "Request", "Request: reconcile conflicting evidence", "ready",
     "d1c9888ca65ad656374141076394dec159df37a45c036b4761e29c7b72d27a0f"},
    {6, "Action", "Action: read explicit evidence", "ready",
     "dacd757bf3bc450f5881609c05b85f4c17aee255bd3d68f86d0095f5a4f29e50"},
    {7, "Action", "Action: calculate manifest hashes", "ready",
     "9bd50fa056ee28c0aa710dcdb8f07c260e096bd3b2b612a5d9f7e58a8b93f9a9"},
    {8, "Action", "Action: report unverified claims", "ready",
     "a1166ce615092faff73c491f38a1ebb0b26b551011efc85ad93fbe89122b7f96"},
};
enum { WORK_NODES = sizeof(work) / sizeof(*work) };

/* Edge kinds and their colours, as the command names them. */
typedef struct WorkEdge { uint64_t from, to; int kind; } WorkEdge;
static const char *const edge_kinds[] = {"contains", "depends", "parent", "reference", "produces", "related"};
static const WorkEdge work_edges[] = {{1, 2, 0}, {2, 3, 0}, {3, 4, 0}, {3, 5, 0}, {4, 6, 0}, {4, 7, 0}, {5, 7, 0}, {5, 8, 0},
                                      {3, 4, 1}, {3, 4, 2}, {3, 4, 3}, {3, 4, 4}, {3, 4, 5}};
enum { BASE_EDGES = 8, ALL_EDGES = sizeof(work_edges) / sizeof(*work_edges) };
static uint32_t edge_hue(int kind) { return kind == 0 ? 0x5c8f91u : kind == 2 ? 0x9d829cu : 0x92784eu; }

/* The screen: 160 x 52 cells, a 48-row scene view under the header, the
 * camera at (0, 8, 162) with a 64 degree field. A selection narrows the
 * scene by the 38-column inspector. */
enum { COLUMNS = 160, ROWS = 52, VIEW_ROWS = 48, PROMPT_TOP = 49, INSPECTOR = 38 };
static const ArgandVec3 eye = {0, 8, 162};
static const double field_degrees = 64;

static char digests[WORK_NODES][80];
static char details[WORK_NODES][512];
static ArgandGraphSceneRow work_rows[WORK_NODES][5];   /* The view borrows each card's rows. */
static ArgandGraphSceneCard work_card(size_t i, ArgandRgba hue)
{
    ArgandGraphSceneRow *rows = work_rows[i];
    ArgandGraphSceneCard card = {.rows = rows, .padding = {.left = 1, .top = 1, .right = 1, .bottom = 1}, .min_columns = 22, .max_columns = 44,
                                 .bordered = true, .border_color = hue, .fill = RGB(0x14202au)};
    snprintf(digests[i], sizeof digests[i], "SHA %s", work[i].sha);
    rows[card.row_count++] = (ArgandGraphSceneRow){.text = TEXT(work[i].kind), .color = hue};
    rows[card.row_count++] = (ArgandGraphSceneRow){.text = TEXT(work[i].label), .color = RGB(0xe4dfd2u)};
    rows[card.row_count++] = (ArgandGraphSceneRow){.text = TEXT(work[i].status), .color = RGB(0xa2c7b5u)};
    rows[card.row_count++] = (ArgandGraphSceneRow){.text = TEXT(digests[i]), .color = RGB(0xa8a0b4u)};
    if (details[i][0]) rows[card.row_count++] = (ArgandGraphSceneRow){.text = TEXT(details[i]), .color = RGB(0xa8b8bfu)};
    return card;
}

typedef struct Scene {
    bool source;
    bool overlap;
    uint64_t select;
    ArgandTimeUs select_at;
    bool click;
    ArgandCellPoint click_cell;
    ArgandTimeUs click_at;
    uint64_t selected;           /* As the view reports it. */
    uint64_t detail;             /* A node given a long detail. */
    int scrolls;
    int32_t scroll_rows[4];
    ArgandTimeUs scroll_at[4];
} Scene;

/* ---- Stars: the environment's lattice, drawn by <argand/backdrop.h> ---- */

/* ---- The inspector of a selected node ---- */

static ArgandGraphSceneCard inspector;
/* Six rows about the node, two headings, and a kind and a name for each edge it is on. */
static ArgandGraphSceneRow inspector_rows[8 + 2 * (sizeof work_edges / sizeof *work_edges)];

static uint32_t lines_of(const char *text, uint32_t width)
{
    const uint32_t n = (uint32_t)strlen(text);
    return n ? (n + width - 1) / width : 1;
}

static int64_t inspector_scroll, inspector_max;

static const ArgandGraphSceneCard *inspector_card(uint64_t selected, size_t edges)
{
    size_t index = 0;
    while (work[index].id != selected) ++index;
    const WorkNode *n = &work[index];
    ArgandGraphSceneCard *c = &inspector;
    *c = (ArgandGraphSceneCard){.padding = {.left = 1, .top = 0, .right = 1, .bottom = 0}, .min_columns = 36, .max_columns = 36, .min_rows = PROMPT_TOP - 3,
                                .max_rows = PROMPT_TOP - 3,
                                .bordered = true, .border_color = RGB(0x8faeb1u), .fill = RGB(0x15212cu),
                                .fill_opacity = .96, .placed = true, .origin = {COLUMNS - 37, 2}};
    c->rows = inspector_rows;
    ArgandGraphSceneRow *row = inspector_rows;
#define ROW(text_, color_, gap_, indent_, width_, link_) \
    (*row++ = (ArgandGraphSceneRow){.text = TEXT(text_), .color = RGB(color_), .indent = indent_, .width = width_, .gap = gap_, .link = link_})
    ROW("NODE / PgUp PgDn / scroll", 0xc6aecfu, 1, 0, 0, 0);
    ROW(n->label, 0xe4dfd2u, 1, 0, 0, 0);
    if (n->status[0]) ROW(n->status, 0xa3cabau, 0, 0, 0, 0);
    ROW("SHA / supplied record", 0xabb5c6u, 0, 0, 0, 0);
    /* The digest advances length / 32 + 1 rows whatever it wraps to. */
    const uint32_t sha = (uint32_t)strlen(n->sha);
    ROW(n->sha, 0xa7a7bcu, sha / 32 + 1 - lines_of(n->sha, 32), 0, 0, 0);
    if (details[index][0]) ROW(details[index], 0xabb5c6u, 1, 0, 0, 0);
    for (int relation = 0; relation < 2; ++relation) {
        ROW(relation ? "CHILDREN" : "PARENTS", 0xc5b18cu, 0, 0, 0, 0);
        for (size_t e = 0; e < edges; ++e) {
            const WorkEdge *w = &work_edges[e];
            const uint64_t other = !relation && w->to == selected ? w->from : relation && w->from == selected ? w->to : 0;
            if (!other) continue;
            size_t k = 0;
            while (work[k].id != other) ++k;
            ROW(edge_kinds[w->kind], 0xc5b18cu, 0, 0, 0, 0);
            ROW(work[k].label, 0x9bc5c5u, 1, 1, 30, other);
        }
    }
#undef ROW
    c->row_count = (uint32_t)(row - inspector_rows);
    /* PgUp, PgDn and scroll commands move the content under the title, at
     * most as far as it overflows the panel's PROMPT_TOP - 7 visible rows. */
    c->fixed_rows = 1;
    ArgandGraphSceneCard measure = *c;
    measure.min_rows = measure.max_rows = 0;
    ArgandCellSize size = {0, 0};
    argand_graph_scene_card_size(&measure, &size);
    const int64_t content = (int64_t)size.rows - 4, room = PROMPT_TOP - 7;
    inspector_max = content > room ? content - room : 0;
    c->scroll = (uint32_t)(inspector_scroll < 0 ? 0 : inspector_scroll > inspector_max ? inspector_max : inspector_scroll);
    return c;
}

/* ---- Scene chrome from stock components ---- */

static ArgandResult place(ArgandTree *tree, ArgandNodeId root, int32_t x, int32_t y, uint32_t w, uint32_t h, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = (uint32_t)x, .top = (uint32_t)y, .right = 0, .bottom = 0},
                                    .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = h, .max = h, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    return argand_box_layout_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &layout, out);
}

static ArgandEditor *editor;

static ArgandResult chrome(ArgandTree *tree, ArgandNodeId root, ArgandNodeId *prompt)
{
    static const ArgandPaintHook fill = {.before = graph3d_header_fill};
    const ArgandLabelOptions title = {.text = TEXT("ARGAND | F1 Help | F6 Reader"),
                                      .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4,
                                   .ellipsis = false, .color = {.foreground = RGB(0xbcc3bbu), .background = {0}}}};
    const ArgandBoxLayout inset = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 1, .top = 0, .right = 1, .bottom = 0},
                                   .fallback = {.columns = {.min = 0, .max = COLUMNS - 2, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = true, .grow_rows = false}};
    ArgandNodeId band, inner, label, slot, area;
    ArgandResult r = place(tree, root, 0, 0, COLUMNS, 1, &band);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(tree, band, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &inset, &inner);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(tree, inner, &fill);
    if (r == ARGAND_RESULT_OK) r = argand_label_mount(tree, inner, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &title, &label);
    /* The compact prompt on the row above the gap over the status line. */
    ArgandPromptOptions o = argand_prompt_options_default();
    o.editor = editor;
    o.flow = ARGAND_PROMPT_MARQUEE;
    o.insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = 1, .bottom = 0};
    o.fill = (ArgandTint){.color = RGB(0x0b121bu), .alpha = .22};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.text = (ArgandTint){.color = RGB(0xe4dacc), .alpha = 1};
    o.selection = (ArgandTint){.color = RGB(0x43637fu), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = RGB(0xaaa0a2u), .style = graph3d_breathe};
    o.min_rows = o.max_rows = 1;
    static ArgandPromptLabel chevron;   /* The prompt copies it; set_prompt may read it again. */
    chevron = (ArgandPromptLabel){.text = TEXT(">"), .anchor = ARGAND_PROMPT_TOP_LEFT, .max_columns = 1,
                                  .ink = {.color = RGB(0xbbd7c5u), .alpha = 1}, .above = true};
    o.labels = &chevron;
    o.label_count = 1;
    o.repaint_us = ARGAND_FRAME_US;
    static ArgandPromptOptions prompt_options;
    prompt_options = o;
    if (r == ARGAND_RESULT_OK) r = place(tree, root, 0, PROMPT_TOP, COLUMNS, 1, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_prompt_mount(tree, slot, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &prompt_options, prompt);
    /* The status line: the fallback area, row 51 from column 1. */
    ArgandStatusAreaOptions s = {0};
    s.text = (ArgandTint){.color = RGB(0x71c2bcu), .alpha = 1};
    s.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    s.layout = ARGAND_STATUS_ORDERED;
    s.speed_x = 8;
    s.speed_y = 1;
    s.fade_us = 500000;
    s.gap_us = 300000;
    if (r == ARGAND_RESULT_OK) r = place(tree, root, 1, ROWS - 1, COLUMNS - 2, 1, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_status_area_mount(tree, slot, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &s, &area);
    const ArgandStatusMessage message = {.text = TEXT("CONTEXT GRAPH / click any visible card while the inspector is open. "
                                                      "Shared actions keep one identity"),
                                         .mode = ARGAND_STATUS_HORIZONTAL};
    if (r == ARGAND_RESULT_OK) r = argand_status_post(tree, area, &message, NULL);
    return r;
}

/* ---- One frame ---- */

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static uint32_t first_scalar(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static int dump(const ArgandFrame *frame, ArgandCellSize screen, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    for (int32_t y = 0; ok && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)screen.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, first_scalar(cell.glyph),
                            ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                            ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

/* Each graph cell and what a pointer there would select. */
static int dump_hits(const ArgandTree *tree, ArgandNodeId graph, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    for (int32_t y = 1; ok && y < PROMPT_TOP; ++y)
        for (int32_t x = 0; ok && x < COLUMNS; ++x) {
            ArgandGraphSceneHit hit;
            ok = argand_graph_scene_hit(tree, graph, (ArgandCellPoint){x, y}, &hit) == ARGAND_RESULT_OK;
            if (ok) fprintf(out, "%d\t%d\t%d\t%llu\n", x, y, (int)hit.kind, (unsigned long long)hit.id);
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

static ArgandGraphSceneNode nodes[WORK_NODES];
static ArgandGraphSceneEdge edges[ALL_EDGES];

/* Options for a scene in a selection state: the view narrows and the
 * inspector appears while a node is selected. */
static ArgandGraphSceneOptions scene_options(Scene *scene, uint64_t selected)
{
    const double focal = graph3d_focal(VIEW_ROWS, field_degrees);
    const uint32_t width = selected ? COLUMNS - INSPECTOR : COLUMNS;
    const size_t edge_count = scene->overlap ? ALL_EDGES : BASE_EDGES;
    ArgandGraphSceneOptions o = {
        .nodes = nodes, .node_count = WORK_NODES, .edges = edges, .edge_count = edge_count,
        .layout = {.kind = ARGAND_GRAPH_SPATIAL_GRID, .mode = ARGAND_GRAPH_SPATIAL_LAYERED,
                   .grid = {.spacing = 30, .origin = {0, 12, 0}, .seed = 2030},
                   .math = {.sine = graph3d_table_sin, .cosine = graph3d_table_cos, .square_root = graph3d_newton_sqrt}},
        .transition_start = 0, .transition_us = 800000, .easing = ARGAND_SMOOTHER,
        .view = {.position = eye, .right = {1, 0, 0}, .up = {0, 1, 0}, .forward = {0, 0, -1}, .center = {width, VIEW_ROWS * 2}, .focal = focal, .scale = 1, .near_plane = .15, .far_plane = 500, .orthographic = false},
        .raster = {.sampling = ARGAND_GLYPHS_HYBRID}, .background = RGB(0x111018u),
        .edge_tag = {.owner = 0x40000000u, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_GLYPHS_BRAILLE}, .tip_size = .1,
        .underlay = graph3d_draw_sky,
        .card_clip = {{0, 1}, {width, PROMPT_TOP - 1}},
        .selected = selected,
        .focus = {.enabled = true, .duration_us = 900000, .easing = ARGAND_SMOOTHER, .anchor = {0, 8, 0},
                  .min_depth = 35, .max_depth = 10000, .min_card = {22, 3}, .gap = {4, 2},
                  .rows = VIEW_ROWS, .top = .36},
        .card = graph3d_fade_card, .user = scene};
    if (scene->source)
        o.layout = (ArgandGraphSpatialLayoutOptions){.kind = ARGAND_GRAPH_SPATIAL_PACKED, .mode = ARGAND_GRAPH_SPATIAL_LAYERED,
                                                     .axis = ARGAND_GRAPH_SPATIAL_ACROSS, .packed = {.seed = 2030}};
    if (selected) {
        o.overlays = inspector_card(selected, edge_count);
        o.overlay_count = 1;
    }
    return o;
}

static ArgandResult publish(ArgandTree *tree, ArgandTimeUs now)
{
    const ArgandResult r = argand_tree_tick(tree, now, ARGAND_MOTION_FULL);
    return r == ARGAND_RESULT_OK ? argand_tree_publish(tree, (ArgandCellSize){COLUMNS, ROWS}) : r;
}

static int frame_command(ArgandTimeUs now, Scene *scene, const char *dump_path, const char *hits_path)
{
    /* The grid pitch grows to the widest and tallest card, in world units
     * at the depth of the graph's centre (0, 12, 0). */
    const double scale = graph3d_focal(VIEW_ROWS, field_degrees) / (eye.z - 0);
    for (size_t i = 0; i < WORK_NODES; ++i) {
        details[i][0] = 0;
        if (work[i].id == scene->detail)
            for (int line = 1; line <= 50; ++line) {
                const size_t used = strlen(details[i]);
                snprintf(details[i] + used, sizeof details[i] - used, "%sLine %02d", line > 1 ? "\n" : "", line);
            }
        ArgandGraphSceneCard card = work_card(i, graph3d_kind_hue(work[i].kind));
        ArgandCellSize size;
        if (argand_graph_scene_card_size(&card, &size) != ARGAND_RESULT_OK) return 1;
        nodes[i] = (ArgandGraphSceneNode){
            .node = {.id = work[i].id, .pinned = false, .position = {0, 0, 0}, .width = scene->source ? 0 : (size.columns + 4) * 2 / scale,
                     .height = scene->source ? 0 : (size.rows + 2) * 4 / scale},
            .from = {(double)((int)i % 3 - 1) * 38, 18 - (double)((int)i / 3) * 20, 0}, .card = card};
    }
    for (size_t e = 0; e < ALL_EDGES; ++e)
        edges[e] = (ArgandGraphSceneEdge){.edge = {.source = work_edges[e].from, .target = work_edges[e].to, .weight = 0}, .color = RGB(edge_hue(work_edges[e].kind)),
                                          .opacity = .5, .selected_opacity = .85, .tip = .6};
    ArgandTree *tree = NULL;
    ArgandNodeId root, graph, prompt;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK || argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor) != ARGAND_RESULT_OK)
        return 1;
    const ArgandBoxItem whole = {.columns = {.min = COLUMNS, .max = COLUMNS, .bounded = true}, .rows = {.min = ROWS, .max = ROWS, .bounded = true}, .grow_columns = false, .grow_rows = false};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = whole};
    ArgandGraphSceneOptions options = scene_options(scene, 0);
    ArgandResult r = argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &stack, &root);
    if (r == ARGAND_RESULT_OK) r = argand_graph_scene_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = true}, &options, &graph);
    if (r == ARGAND_RESULT_OK) r = chrome(tree, root, &prompt);
    if (r == ARGAND_RESULT_OK) r = publish(tree, 0);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_focus(tree, prompt);
    /* A selection by command: the view narrows and the inspector opens. */
    if (r == ARGAND_RESULT_OK && scene->select && scene->select_at <= now) {
        r = publish(tree, scene->select_at);
        if (r == ARGAND_RESULT_OK) r = argand_graph_scene_select(tree, graph, scene->select, 0);
        inspector_scroll = 0;
        options = scene_options(scene, scene->select);
        if (r == ARGAND_RESULT_OK) r = argand_graph_scene_set(tree, graph, &options);
        scene->selected = scene->select;
    }
    /* A selection by pointer: the press reaches the view, which selects;
     * the application then narrows the view and opens the inspector. */
    if (r == ARGAND_RESULT_OK && scene->click && scene->click_at <= now) {
        r = publish(tree, scene->click_at);
        ArgandEvent press = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = scene->click_at,
                             .data.pointer = {.id = 1, .position = scene->click_cell, .button = ARGAND_BUTTON_PRIMARY,
                                              .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
        ArgandDispatchResult dispatched;
        if (r == ARGAND_RESULT_OK) r = argand_tree_dispatch(tree, &press, (ArgandByteView){0}, NULL, &dispatched);
        ArgandEvent release = press;
        release.kind = ARGAND_EVENT_POINTER_UP;
        release.data.pointer.pressed = 0;
        if (r == ARGAND_RESULT_OK) r = argand_tree_dispatch(tree, &release, (ArgandByteView){0}, NULL, &dispatched);
        if (r == ARGAND_RESULT_OK) r = argand_graph_scene_selection(tree, graph, &scene->selected);
        if (r == ARGAND_RESULT_OK && scene->selected) {
            inspector_scroll = 0;
            options = scene_options(scene, scene->selected);
            r = argand_graph_scene_set(tree, graph, &options);
        }
    }
    /* Inspector scrolling, clamped to its overflow. */
    for (int i = 0; r == ARGAND_RESULT_OK && i < scene->scrolls && scene->selected; ++i) {
        if (scene->scroll_at[i] > now) continue;
        r = publish(tree, scene->scroll_at[i]);
        inspector_scroll += scene->scroll_rows[i];
        options = scene_options(scene, scene->selected);
        inspector_scroll = (int64_t)options.overlays->scroll;
        if (r == ARGAND_RESULT_OK) r = argand_graph_scene_set(tree, graph, &options);
    }
    if (r == ARGAND_RESULT_OK) r = publish(tree, now);
    int ok = r == ARGAND_RESULT_OK;
    if (!ok) fprintf(stderr, "graph_3d: frame failed (%d)\n", (int)r);
    if (ok && hits_path) ok = dump_hits(tree, graph, hits_path);
    if (ok && dump_path) ok = dump(argand_tree_frame(tree), (ArgandCellSize){COLUMNS, ROWS}, dump_path);
    else if (ok && !hits_path) {
        ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false, .utf8 = true,
                                                          .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                          .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                         .matte = RGB(0x111018u), .write = file_write, .write_context = stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        ok = argand_frame_present(&sink, argand_tree_frame(tree), NULL, 0) == ARGAND_RESULT_OK;
    }
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "layout")) return layout_command();
    if (argc >= 3 && !strcmp(argv[1], "frame")) {
        Scene scene = {0};
        const char *dump_path = NULL, *hits_path = NULL;
        for (int i = 3; i < argc; ++i) {
            unsigned long long id, at;
            int x, y;
            if (!strcmp(argv[i], "--source")) scene.source = true;
            else if (!strcmp(argv[i], "--overlap")) scene.overlap = true;
            else if (!strcmp(argv[i], "--select") && i + 1 < argc && sscanf(argv[++i], "%llu@%llu", &id, &at) == 2) {
                scene.select = id;
                scene.select_at = at;
            } else if (!strcmp(argv[i], "--click") && i + 1 < argc && sscanf(argv[++i], "%d,%d@%llu", &x, &y, &at) == 3) {
                scene.click = true;
                scene.click_cell = (ArgandCellPoint){x, y};
                scene.click_at = at;
            } else if (!strcmp(argv[i], "--detail") && i + 1 < argc && sscanf(argv[++i], "%llu", &id) == 1) {
                scene.detail = id;
            } else if (!strcmp(argv[i], "--scroll") && i + 1 < argc && scene.scrolls < 4 &&
                       sscanf(argv[++i], "%d@%llu", &x, &at) == 2) {
                scene.scroll_rows[scene.scrolls] = x;
                scene.scroll_at[scene.scrolls++] = at;
            } else if (!strcmp(argv[i], "--dump") && i + 1 < argc) dump_path = argv[++i];
            else if (!strcmp(argv[i], "--hits") && i + 1 < argc) hits_path = argv[++i];
            else return 2;
        }
        return frame_command((ArgandTimeUs)strtoull(argv[2], NULL, 10), &scene, dump_path, hits_path);
    }
    fputs("usage: graph_3d frame TIME_US [--source] [--overlap] [--select ID@US] [--click X,Y@US] [--detail ID]"
          " [--scroll ROWS@US] [--dump PATH]"
          " [--hits PATH]\n       graph_3d layout < SPEC\n", stderr);
    return 2;
}
