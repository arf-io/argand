#include <argand/scene_graph.h>

#include <stdio.h>
#include <stdlib.h>

#define FLD(n, t, fl, lo, hi, ch, fb, help_) {.name = n, .type = t, .flags = fl, .minimum = lo, .maximum = hi, .choices = ch, .fallback = fb, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define OBJ(n, sub, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = 0, .max_items = 0, .property = 0}
enum { R = ARGAND_SCENE_REQUIRED, B = ARGAND_SCENE_BOUNDED };

static const ArgandSceneField node_fields[] = {
    FLD("id", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, NULL),
    FLD("pinned", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Keep x and y."),
    FLD("x", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
    FLD("y", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Increasing down."),
};
static const ArgandSceneField edge_fields[] = {
    FLD("id", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, NULL),
    FLD("source", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, NULL),
    FLD("target", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, NULL),
    FLD("directed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Absent, the graph's edge color."),
    FLD("weight", ARGAND_SCENE_NUMBER, B, 0, 1e9, NULL, NULL, "From 2 on a heavy line; heavier edges lie on top. Zero or absent: 1."),
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "At most maxLabelBytes."),
    FLD("pulseUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "The time a light takes from source to target; zero or absent: none."),
    FLD("pulsePhase", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "How far the light is at time zero."),
    FLD("pulseColor", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Absent, the graph's selected color."),
};
static const ArgandSceneField layout_fields[] = {
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "layered radial force", NULL, NULL),
    FLD("forceIterations", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Zero selects 24, or maxIterations when fewer."),
    FLD("maxNodes", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most nodes it takes; zero or absent: 512."),
    FLD("maxEdges", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most edges it takes; zero or absent: 4096."),
    FLD("maxIterations", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most forceIterations it takes; zero or absent: 64."),
};
static const ArgandSceneField label_fields[] = {
    FLD("node", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, NULL),
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "At most maxLabelBytes."),
};
static const ArgandSceneField width_fields[] = {
    FLD("ambiguous", ARGAND_SCENE_INTEGER, B, 1, 2, NULL, "1", NULL), FLD("emoji", ARGAND_SCENE_INTEGER, B, 1, 2, NULL, "2", NULL),
};
static const ArgandSceneField size_fields[] = {
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
};
static const ArgandSceneField graph_fields[] = {
    {.name = "nodes", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = node_fields, .field_count = 4, .min_items = 0, .max_items = 4294967295u, .property = 0},
    {.name = "edges", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = edge_fields, .field_count = sizeof edge_fields / sizeof *edge_fields, .min_items = 0, .max_items = 4294967295u, .property = 0},
    OBJ("layout", layout_fields, NULL),
    {.name = "labels", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = label_fields, .field_count = 2, .min_items = 0, .max_items = 4294967295u, .property = 0},
    OBJ("width", width_fields, NULL),
    OBJ("preferred", size_fields, NULL),
    FLD("node", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, "\"$b\"", NULL), FLD("pinned", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, "\"$c\"", NULL),
    FLD("edge", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, "\"$dim\"", NULL), FLD("selected", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, "\"$bright\"", NULL),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("maxLabelBytes", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The longest label text in bytes; zero or absent: 256."),
    FLD("maxLabelColumns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The columns a label takes before it ends in an ellipsis; zero or absent: 24."),
};

/* A list past its limit is refused at the list, with the limit's name and value. */
static ArgandResult past(ArgandSceneContext *c, const char *at, size_t count, const char *what, uint32_t most, const char *limit)
{
    char message[160];
    snprintf(message, sizeof message, "%zu %s: at most %u (%s)", count, what, most, limit);
    return argand_scene_context_fail(c, at, message);
}

static ArgandResult apply_graph(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg nodes = argand_scene_get(a, "nodes"), edges = argand_scene_get(a, "edges"), labels = argand_scene_get(a, "labels");
    const size_t n = argand_scene_items(nodes), m = argand_scene_items(edges), l = argand_scene_items(labels);
    ArgandGraphNode *node = calloc(n ? n : 1, sizeof *node);
    ArgandGraphEdge *edge = calloc(m ? m : 1, sizeof *edge);
    ArgandGraphLabel *label = calloc(l ? l : 1, sizeof *label);
    ArgandGraphEdgeLook *look = calloc(m ? m : 1, sizeof *look);
    size_t looks = 0;
    ArgandResult r = node && edge && label && look ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandSceneArg limits = argand_scene_get(a, "layout");
    const uint32_t max_nodes = (uint32_t)argand_scene_integer(argand_scene_member(limits, "maxNodes"));
    const uint32_t max_edges = (uint32_t)argand_scene_integer(argand_scene_member(limits, "maxEdges"));
    const uint32_t max_bytes = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxLabelBytes"));
    if (!r && n > (max_nodes ? max_nodes : ARGAND_GRAPH_MAX_NODES))
        r = past(c, "nodes", n, "nodes", max_nodes ? max_nodes : ARGAND_GRAPH_MAX_NODES, "layout.maxNodes");
    if (!r && m > (max_edges ? max_edges : ARGAND_GRAPH_MAX_EDGES))
        r = past(c, "edges", m, "edges", max_edges ? max_edges : ARGAND_GRAPH_MAX_EDGES, "layout.maxEdges");
    const uint32_t max_iterations = (uint32_t)argand_scene_integer(argand_scene_member(limits, "maxIterations"));
    const uint32_t iterations = (uint32_t)argand_scene_integer(argand_scene_member(limits, "forceIterations"));
    if (!r && argand_scene_choice(argand_scene_member(limits, "kind")) == ARGAND_GRAPH_FORCE &&
        iterations > (max_iterations ? max_iterations : ARGAND_GRAPH_MAX_ITERATIONS))
        r = past(c, "layout.forceIterations", iterations, "force iterations", max_iterations ? max_iterations : ARGAND_GRAPH_MAX_ITERATIONS,
                 "layout.maxIterations");
    for (size_t i = 0; !r && i < n; i++) {
        const ArgandSceneArg d = argand_scene_item(nodes, i);
        node[i] = (ArgandGraphNode){.id = (ArgandGraphId)argand_scene_integer(argand_scene_member(d, "id")), .pinned = argand_scene_bool(argand_scene_member(d, "pinned")),
                                    .position = {argand_scene_number(argand_scene_member(d, "x")), argand_scene_number(argand_scene_member(d, "y"))}};
    }
    for (size_t i = 0; !r && i < m; i++) {
        const ArgandSceneArg d = argand_scene_item(edges, i);
        edge[i] = (ArgandGraphEdge){.id = (ArgandGraphId)argand_scene_integer(argand_scene_member(d, "id")),
                                    .source = (ArgandGraphId)argand_scene_integer(argand_scene_member(d, "source")),
                                    .target = (ArgandGraphId)argand_scene_integer(argand_scene_member(d, "target")), .directed = argand_scene_bool(argand_scene_member(d, "directed"))};
        const ArgandGraphEdgeLook own = {.edge = edge[i].id, .color = argand_scene_color(argand_scene_member(d, "color")),
                                         .weight = argand_scene_number(argand_scene_member(d, "weight")), .label = argand_scene_text(argand_scene_member(d, "label")),
                                         .pulse_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(d, "pulseUs")),
                                         .pulse_phase = argand_scene_number(argand_scene_member(d, "pulsePhase")),
                                         .pulse_color = argand_scene_color(argand_scene_member(d, "pulseColor"))};
        if (own.color.alpha || own.weight > 0 || own.label.count || own.pulse_us) look[looks++] = own;
        if (own.label.count > (max_bytes ? max_bytes : ARGAND_GRAPH_MAX_LABEL_BYTES))
            r = past(c, "edges", own.label.count, "bytes in a label", max_bytes ? max_bytes : ARGAND_GRAPH_MAX_LABEL_BYTES, "maxLabelBytes");
    }
    for (size_t i = 0; !r && i < l; i++) {
        const ArgandSceneArg d = argand_scene_item(labels, i);
        label[i] = (ArgandGraphLabel){.node = (ArgandGraphId)argand_scene_integer(argand_scene_member(d, "node")), .text = argand_scene_text(argand_scene_member(d, "text"))};
        if (label[i].text.count > (max_bytes ? max_bytes : ARGAND_GRAPH_MAX_LABEL_BYTES))
            r = past(c, "labels", label[i].text.count, "bytes in a label", max_bytes ? max_bytes : ARGAND_GRAPH_MAX_LABEL_BYTES, "maxLabelBytes");
    }
    const ArgandSceneArg layout = argand_scene_get(a, "layout"), width = argand_scene_get(a, "width"), preferred = argand_scene_get(a, "preferred");
    const ArgandGraphViewOptions o = {
        .data = {.nodes = n ? node : NULL, .node_count = n, .edges = m ? edge : NULL, .edge_count = m},
        .layout = {.kind = (ArgandGraphLayoutKind)argand_scene_choice(argand_scene_member(layout, "kind")), .force_iterations = (uint32_t)argand_scene_integer(argand_scene_member(layout, "forceIterations")),
                   .max_nodes = max_nodes, .max_edges = max_edges, .max_iterations = max_iterations},
        .labels = l ? label : NULL, .label_count = l,
        .width = {.ambiguous = (ArgandWidthChoice)argand_scene_integer(argand_scene_member(width, "ambiguous")), .emoji = (ArgandWidthChoice)argand_scene_integer(argand_scene_member(width, "emoji"))},
        .preferred = {(uint32_t)argand_scene_integer(argand_scene_member(preferred, "columns")), (uint32_t)argand_scene_integer(argand_scene_member(preferred, "rows"))},
        .node = argand_scene_color(argand_scene_get(a, "node")), .pinned = argand_scene_color(argand_scene_get(a, "pinned")), .edge = argand_scene_color(argand_scene_get(a, "edge")),
        .selected = argand_scene_color(argand_scene_get(a, "selected")), .background = argand_scene_color(argand_scene_get(a, "background")),
        .max_label_bytes = max_bytes, .max_label_columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxLabelColumns")),
        .edge_looks = looks ? look : NULL, .edge_look_count = looks};
    ArgandGraphViewOptions fixed = o;
    if (!argand_scene_present(width)) fixed.width = (ArgandWidthPolicy){.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO};
    const ArgandNodeId existing = argand_scene_context_node(c);
    if (!r) {
        if (existing.tree) r = argand_graph_view_set(argand_scene_context_tree(c), existing, &fixed);
        else {
            ArgandMountOptions mount = argand_scene_context_mount(c);
            mount.focusable = mount.hit_testable = true;
            ArgandNodeId out;
            r = argand_graph_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount, &fixed, &out);
            if (!r) r = argand_scene_context_bind(c, out);
        }
    }
    free(node);
    free(edge);
    free(label);
    free(look);
    return r;
}

ArgandResult argand_scene_register_graph(ArgandScene *scene)
{
    const ArgandSceneOp op = {.name = "graph", .help = "A laid-out node and edge graph view.", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = graph_fields,
                              .field_count = sizeof graph_fields / sizeof *graph_fields, .check = NULL, .apply = apply_graph, .user = NULL, .flags = 0,
                              .realizes = "argand_graph_view_mount argand_graph_view_set", .save = NULL, .load = NULL, .collect = NULL};
    return argand_scene_register(scene, &op);
}
