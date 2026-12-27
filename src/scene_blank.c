/* What a scene has and nobody sees: parts that got no room, and parts of which no cell shows anything. It speaks only of
 * parts that are there to be seen, and only where nothing else explains it: a document that comes out as it was meant
 * gives an empty list. */
#include "component_internal.h"
#include "scene_internal.h"
#include "text_effect_internal.h"

#include <string.h>

/* The stock parts that show something of their own, and the fields of which one has to say what: a text, a number, a
 * list. room: only a lack of room is told, for what they show can rightly be nothing. */
static const struct Shows { const char *op, *fields; bool room; } shows[] = {
    {"label", "text", false}, {"text-effect", "text", false}, {"gradient-text", "text", false}, {"gradient-fill", NULL, false}, {"markdown", "text", false}, {"code", "text", false}, {"rule", NULL, false}, {"panel", "framed fill", false}, {"glass-panel", "framed tint frost refraction fill", false},
    {"progress", NULL, false}, {"scrollbar", NULL, false}, {"plot", "data", false}, {"digits", NULL, false}, {"button", NULL, false}, {"checkbox", NULL, false}, {"item", NULL, false},
    {"choice", "entries", false}, {"slider", NULL, false}, {"tabs", "names", false}, {"breadcrumb", "parts", false}, {"pages", "count", false}, {"table", "columns rows rowCount source", false},
    {"lane-view", "lanes marks source", false}, {"terminal-view", NULL, true}, {"diff-view", "before after beforeSource afterSource patch", false},
    {"graph", "nodes", false}, {"cell-art", NULL, false}, {"image-view", NULL, false}, {"model-view", NULL, false}, {"menu", NULL, true}, {"editor", NULL, true}, {"prompt", NULL, true},
    {"accordion", NULL, true}, {"color-picker", NULL, true}, {"color-field", NULL, true}, {"color-wheel", NULL, true}, {"color-track", NULL, true}, {"color-swatches", NULL, true},
    {"graph-scene", NULL, true}, {"backdrop", NULL, true}, {"layer-view", NULL, true}, {"shade", NULL, true}, {"content", NULL, true}};

static const struct Shows *shown_by(const char *op)
{
    for (size_t i = 0; i < sizeof shows / sizeof *shows; i++) if (!strcmp(shows[i].op, op)) return &shows[i];
    return NULL;
}

/* Something to show: a text with a letter in it, a number that is not zero, a list with an entry, true. */
static bool says_something(const ArgandJson *j, uint32_t token)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t) return false;
    if (t->type == ARGAND_JSON_ARRAY || t->type == ARGAND_JSON_OBJECT) return t->count > 0;
    if (t->type != ARGAND_JSON_STRING) return t->type == ARGAND_JSON_TRUE || (t->type == ARGAND_JSON_NUMBER && t->number != 0);
    const ArgandByteView text = argand_json_span(j, token);
    for (size_t i = 1; i + 1 < text.count; i++) {
        if (text.data[i] == '\\' && i + 2 < text.count) { if (strchr("nrt", text.data[++i])) continue; return true; }
        if (text.data[i] != ' ') return true;
    }
    return false;
}

/* Whether an element has something to show now, by its fields as they were resolved. */
static bool has_content(ArgandScene *s, const Element *e, const struct Shows *what)
{
    ArgandJson *j;
    if (!e->realized || argand_json_parse(argand_allocator_arg(&s->allocator), (ArgandByteView){e->realized, strlen(e->realized)}, &s->options.json, &j, NULL)) return false;
    bool found = !what->fields;
    for (const char *p = what->fields; p && *p && !found;) {
        char name[32];
        const size_t n = strcspn(p, " ");
        memcpy(name, p, n);
        name[n] = 0;
        found = says_something(j, argand_json_field(j, 0, name));
        p += n + (p[n] == ' ');
    }
    if (found && !strcmp(e->op, "text-effect")) {
        /* Words that are on their way, or that go. */
        ArgandTimeUs ends;
        found = !argand_text_effect_view_ends_(s->tree, e->node, &ends) && ends <= s->model->time &&
                !argand_json_string_equal(j, argand_json_field(j, argand_json_field(j, 0, "effect"), "visibility"), "hide") &&
                !argand_json_string_equal(j, argand_json_field(j, argand_json_field(j, 0, "transitionOptions"), "phase"), "hide");
    }
    argand_json_destroy(j);
    return found;
}

typedef struct Blank {
    ArgandScene *scene;
    const ArgandSnapshot *shown;    /* the last picture and where its parts are */
    const Element **element;        /* of a node: the one it is, or NULL for an inner one */
    uint32_t *rank;                 /* of a node: when it was painted, from 1; 0 for one that is not in the picture */
    bool *seen;                     /* of a node: some cell shows it or an inner node of it */
} Blank;

static uint32_t above(const Blank *b, uint32_t slot) { return b->scene->tree->nodes[slot].parent; }

/* The node a cell shows, or ARGAND_NO_SLOT: the glyph's where there is one to see, else the ground's. */
static uint32_t shown_at(const Blank *b, int32_t x, int32_t y)
{
    ArgandCellView view;
    ArgandCellBackground ground;
    if (argand_frame_cell(b->shown->frame, (ArgandCellPoint){x, y}, &view) || argand_frame_background(b->shown->frame, (ArgandCellPoint){x, y}, &ground)) return ARGAND_NO_SLOT;
    const bool glyph = view.glyph.count && !(view.glyph.count == 1 && view.glyph.data[0] == ' ') && view.style.foreground.alpha;
    if (!glyph && !ground.color.alpha) return ARGAND_NO_SLOT;
    const ArgandOwnerToken owner = glyph ? view.owner : ground.owner;
    const uint32_t slot = (uint32_t)owner;
    return argand_node_live(b->scene->tree, (ArgandNodeId){.tree = b->scene->tree, .slot = slot, .generation = (uint32_t)(owner >> 32)}) ? slot : ARGAND_NO_SLOT;
}

static bool inside(const Blank *b, uint32_t at, uint32_t slot)
{
    while (at != ARGAND_NO_SLOT && at != slot) at = above(b, at);
    return at == slot;
}

/* Something that was painted later stands in this area: it may well be what hides the part. What the part holds hides
 * it only where that fills all of it, as a chart fills its panel: a frame without a color is not hidden by a label in it. */
static bool covered(const Blank *b, uint32_t slot, ArgandCellRect area)
{
    bool filled = true;
    for (uint32_t y = 0; y < area.size.rows; y++)
        for (uint32_t x = 0; x < area.size.columns; x++) {
            const uint32_t other = shown_at(b, area.origin.x + (int32_t)x, area.origin.y + (int32_t)y);
            if (other == ARGAND_NO_SLOT || b->rank[other] <= b->rank[slot]) filled = false;
            else if (!inside(b, other, slot)) return true;
        }
    return filled;
}

/* Whether only boxes, panels, panes of glass and windows are around a part. Anything else may keep it out of sight on purpose: a closed
 * popover, a viewport that is scrolled, a folded section. */
static bool plainly_placed(const Blank *b, uint32_t slot)
{
    for (uint32_t at = above(b, slot); at != ARGAND_NO_SLOT; at = above(b, at)) {
        const Element *e = b->element[at];
        if (e && strcmp(e->op, "box") && strcmp(e->op, "panel") && strcmp(e->op, "glass-panel") && strcmp(e->op, "window")) return false;
        if (!e) continue;
        const ArgandPlacement *p = at < b->shown->slots ? &b->shown->placements[at] : NULL;
        if (!p || !p->placed) return false;     /* that one is told of, or has its own reason */
    }
    return true;
}

static void tell(ArgandJsonWriter *w, const Element *e, const char *why, ArgandCellRect bounds)
{
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "id"); argand_json_write_text(w, e->id);
    argand_json_write_key(w, "op"); argand_json_write_text(w, e->op);
    argand_json_write_key(w, "why"); argand_json_write_text(w, why);
    argand_json_write_key(w, "bounds");
    argand_json_write_begin(w, '[');
    argand_json_write_integer(w, bounds.origin.x);
    argand_json_write_integer(w, bounds.origin.y);
    argand_json_write_integer(w, bounds.size.columns);
    argand_json_write_integer(w, bounds.size.rows);
    argand_json_write_end(w);
    argand_json_write_end(w);
}

static void look_at(Blank *b, const Element *e, ArgandJsonWriter *w)
{
    const struct Shows *what = shown_by(e->op);
    const uint32_t slot = e->node.slot;
    ArgandNodeGeometry g;
    if (!what || !argand_node_live(b->scene->tree, e->node) || !b->rank[slot] || b->seen[slot]) return;
    if (argand_tree_geometry(b->scene->tree, e->node, &g) || !has_content(b->scene, e, what)) return;
    const int64_t left = g.bounds.origin.x > g.clip.origin.x ? g.bounds.origin.x : g.clip.origin.x, top = g.bounds.origin.y > g.clip.origin.y ? g.bounds.origin.y : g.clip.origin.y;
    int64_t right = (int64_t)g.bounds.origin.x + g.bounds.size.columns, bottom = (int64_t)g.bounds.origin.y + g.bounds.size.rows;
    if (right > (int64_t)g.clip.origin.x + g.clip.size.columns) right = (int64_t)g.clip.origin.x + g.clip.size.columns;
    if (bottom > (int64_t)g.clip.origin.y + g.clip.size.rows) bottom = (int64_t)g.clip.origin.y + g.clip.size.rows;
    if (!g.placed || right <= left || bottom <= top) {
        if (plainly_placed(b, slot)) tell(w, e, "no-room", g.placed ? g.bounds : (ArgandCellRect){{0, 0}, {0, 0}});
        return;
    }
    if (!what->room && !covered(b, slot, (ArgandCellRect){{(int32_t)left, (int32_t)top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}})) tell(w, e, "nothing-drawn", g.bounds);
}

ArgandResult argand_scene_blank(ArgandScene *scene, ArgandJsonWriter *w)
{
    if (!scene || !w) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandTree *tree = scene->tree;
    const size_t slots = tree->slots;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '[');
    Blank b = {.scene = scene, .shown = &tree->committed};
    if (b.shown->frame && b.shown->count && slots) {
        b.element = argand_heap_zalloc(&scene->allocator, slots * sizeof *b.element);
        b.rank = argand_heap_zalloc(&scene->allocator, slots * sizeof *b.rank);
        b.seen = argand_heap_zalloc(&scene->allocator, slots * sizeof *b.seen);
        const bool room = b.element && b.rank && b.seen;
        for (size_t i = 0; room && i < scene->model->element_count; i++) {
            const Element *e = scene->model->elements[i];
            if (argand_node_live(tree, e->node)) b.element[e->node.slot] = e;
        }
        for (size_t i = 0; room && i < b.shown->count; i++) {
            const uint32_t slot = b.shown->order[i].slot;
            if (argand_node_live(tree, b.shown->placements[slot].id)) b.rank[slot] = (uint32_t)i + 1;
        }
        const ArgandCellSize size = argand_frame_size(b.shown->frame);
        for (uint32_t y = 0; room && y < size.rows; y++)
            for (uint32_t x = 0; x < size.columns; x++) {
                /* A cell shows the nearest part around the node that painted it, not the parts around that one. */
                for (uint32_t at = shown_at(&b, (int32_t)x, (int32_t)y); at != ARGAND_NO_SLOT && !b.seen[at]; at = above(&b, at)) {
                    b.seen[at] = true;
                    if (b.element[at]) break;
                }
            }
        for (size_t i = 0; room && i < scene->model->element_count; i++) look_at(&b, scene->model->elements[i], w);
        argand_heap_free(&scene->allocator, b.element);
        argand_heap_free(&scene->allocator, b.rank);
        argand_heap_free(&scene->allocator, b.seen);
        if (!room) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    argand_json_write_end(w);
    return argand_json_writer_status(w);
}
