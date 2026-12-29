/* A program opened as a project: the scene commands argand_scene_import reads
 * from its source, checked by a scene of their own, made into pieces. A
 * program Argand Stage exported carries its project in comments, and opens as
 * that project when its scene is the one the project compiles to. The file
 * is text from a stranger: it is read, never compiled or run. */
#include "studio.h"

#include <errno.h>
#include <argand/scene_feed.h>
#include <argand/scene_graph.h>
#include <argand/scene_project.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static ArgandScene *full_scene(void)
{
    ArgandScene *scene = NULL;
    if (argand_scene_create(NULL, NULL, &scene) != ARGAND_RESULT_OK) return NULL;
    argand_scene_register_stock(scene);
    argand_scene_register_graph(scene);
    argand_scene_register_spatial(scene);
    argand_scene_register_simulation(scene);
    packs_register(scene);
    return scene;
}

static void say(SjBuffer *report, const char *format, ...)
{
    char line[1200];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    sj_puts(report, line);
    sj_puts(report, "\n");
}

static char *span_text(const ArgandJson *j, uint32_t at)
{
    const ArgandByteView v = argand_json_span(j, at);
    char *out = malloc(v.count + 1);
    if (!out) return NULL;
    memcpy(out, v.data, v.count);
    out[v.count] = 0;
    return out;
}

static bool member_text(const char *json, const char *name, char *out, size_t capacity)
{
    char *value = sj_get(json, name);
    const bool ok = value && sj_string(value, out, capacity);
    free(value);
    if (!ok) out[0] = 0;
    return ok;
}

/* Whether two JSON texts are the same value, read as JSON: spacing and line breaks, which one Argand Stage may write
 * otherwise than another, do not count; a member, an item, a number or a character does. */
static bool same_json(const char *a, const char *b)
{
    ArgandJson *x = NULL, *y = NULL;
    const bool read = a && b && argand_json_parse(NULL, (ArgandByteView){a, strlen(a)}, &sj_limits, &x, NULL) == ARGAND_RESULT_OK &&
                      argand_json_parse(NULL, (ArgandByteView){b, strlen(b)}, &sj_limits, &y, NULL) == ARGAND_RESULT_OK;
    const bool same = read && argand_json_equal(x, 0, y, 0);
    argand_json_destroy(x);
    argand_json_destroy(y);
    return same;
}

static bool valid_id(const char *id, size_t capacity)
{
    const size_t n = strlen(id);
    if (!n || n >= capacity) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    }
    return strcmp(id, ".") && strcmp(id, "..");
}

/* Text from a file, made fit for a terminal: each code point that can move the cursor, end a line, reorder text or
 * hide in it (project_code_unsafe, ESC among them) becomes ?, except the line breaks between report lines. */
static void printable(char *text)
{
    if (!text) return;
    char *out = text;
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        const unsigned char c = *p;
        int n = c < 0x80 ? 1 : c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 1;
        for (int k = 1; k < n; ++k) if ((p[k] & 0xc0) != 0x80) n = 1;
        uint32_t code = n == 1 ? c : (uint32_t)(c & (0x7f >> n));
        for (int k = 1; k < n; ++k) code = code << 6 | (p[k] & 0x3f);
        if (code != '\n' && (project_code_unsafe(code) || (n == 1 && c >= 0x80))) *out++ = '?';
        else { memmove(out, p, (size_t)n); out += n; }
        p += n;
    }
    *out = 0;
}

static bool valid_color(const char *text)
{
    if (strlen(text) != 7 || text[0] != '#') return false;
    for (int i = 1; i < 7; ++i)
        if (!((text[i] >= '0' && text[i] <= '9') || (text[i] >= 'a' && text[i] <= 'f') || (text[i] >= 'A' && text[i] <= 'F'))) return false;
    return true;
}


/* ---- what a carried project may decide ---- */

/* Text for the report: one line, at most 60 bytes, quoted. */
static void shown(const char *text, char *out, size_t capacity)
{
    size_t k = 0;
    if (capacity < 8) { out[0] = 0; return; }
    out[k++] = '"';
    for (const char *p = text; *p && k + 5 < capacity && k < 61; ++p) out[k++] = *p == '\n' || *p == '\r' || *p == '\t' ? ' ' : *p;
    if (k >= 61) { memcpy(out + k, "...", 3); k += 3; }
    out[k++] = '"';
    out[k] = 0;
}

/* A program's carried project matched its scene, and the scene shows its pieces. Of what else it holds, the note,
 * the colour story and the timeline length are taken: Argand Stage shows each, and none runs. Each is named in the
 * report with its value. A Gallery feed is code that runs with the screen: never taken from a program; nor is the
 * list of where its files came from. The name stays: Argand Stage shows it. Data Argand Stage does not read never gets
 * this far: project_load refuses it. */
static void keep_proven(Project *project, SjBuffer *report, int line)
{
    char value[80];
    if (project->feed[0]) {
        say(report, "line %d: the carried project names the Gallery feed `%s`, code that runs with the screen and is not in its scene; left out",
            line, project->feed);
        project->feed[0] = 0;
    }
    if (project->sources) {
        say(report, "line %d: the carried project's list of where its files came from is not in its scene; left out", line);
        free(project->sources);
        project->sources = NULL;
    }
    if (project->note) {
        shown(project->note, value, sizeof value);
        say(report, "line %d: the carried project's note, %zu bytes, %s, taken", line, strlen(project->note), value);
    }
    say(report, "line %d: the carried project's colour story, %s, taken", line, argand_kit_story(project->story)->name);
    if (project->seconds_chosen) say(report, "line %d: the carried project's timeline length, %g s, taken", line, project->seconds);
    else say(report, "line %d: the carried project chose no timeline length; the screen's own is used", line);
}

/* The same of every screen of a project of several: what is not in its document is left out, screen by screen. */
static bool keep_proven_wide(Project *project, SjBuffer *report, int line)
{
    const int view = project->screen_at;
    bool ok = true;
    for (int i = 0; ok && i < project->screen_count; ++i) {
        ok = project_screen_show(project, i);
        if (!ok) break;
        const char *id = project->screens[i].id;
        if (project->feed[0]) {
            say(report, "line %d: screen `%s` names the Gallery feed `%s`, code that runs with a screen and is not in the document; left out", line, id, project->feed);
            project->feed[0] = 0;
        }
        if (project->sources) {
            say(report, "line %d: screen `%s` lists where its files came from, which is not in the document; left out", line, id);
            free(project->sources);
            project->sources = NULL;
        }
    }
    return ok && (!project->screen_count || project_screen_show(project, view));
}

/* ---- commands into pieces ---- */

typedef struct Item {
    char *command;          /* merged: later commands for the same id merge into it */
    uint32_t line;
    char op[32], id[64], parent[64];
    bool element, resource, gone, placed;
} Item;

/* The items, and an index from id to the latest item of that id (open addressing; -1 is empty). */
typedef struct Items { Item *at; int count, capacity; int *index; int index_capacity; } Items;

/* How deep elements may sit inside each other below a piece's root before the import is refused: the deepest
 * the stage draws inside Argand Stage's own frame (126 levels are refused by the render, measured). */
enum { NESTING_MAX = 125 };

static unsigned id_hash(const char *id)
{
    unsigned h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)id; *p; ++p) h = (h ^ *p) * 16777619u;
    return h;
}

static int *index_slot(const Items *items, const char *id)
{
    const int mask = items->index_capacity - 1;
    for (int at = (int)(id_hash(id) & (unsigned)mask);; at = (at + 1) & mask) {
        int *slot = &items->index[at];
        if (*slot < 0 || !strcmp(items->at[*slot].id, id)) return slot;
    }
}

static bool index_put(Items *items, int k)
{
    /* A focus command names an element, it is none: the element keeps its id in the index. */
    if (!items->at[k].id[0] || !strcmp(items->at[k].op, "focus")) return true;
    if ((items->count + 1) * 2 > items->index_capacity) {
        const int next = items->index_capacity ? items->index_capacity * 2 : 256;
        int *grown = malloc((size_t)next * sizeof *grown);
        if (!grown) return false;
        free(items->index);
        items->index = grown;
        items->index_capacity = next;
        for (int i = 0; i < next; ++i) grown[i] = -1;
        for (int i = 0; i < items->count; ++i)
            if (items->at[i].id[0] && strcmp(items->at[i].op, "focus")) *index_slot(items, items->at[i].id) = i;     /* the latest wins */
    }
    *index_slot(items, items->at[k].id) = k;
    return true;
}

static Item *item_find(Items *items, const char *id)
{
    if (!id[0] || !items->index_capacity) return NULL;
    const int k = *index_slot(items, id);
    return k >= 0 && !items->at[k].gone ? &items->at[k] : NULL;
}

static Item *item_add(Items *items, const char *command, uint32_t line)
{
    if (items->count == items->capacity) {
        const int next = items->capacity ? items->capacity * 2 : 64;
        Item *grown = realloc(items->at, (size_t)next * sizeof *grown);
        if (!grown) return NULL;
        items->at = grown;
        items->capacity = next;
    }
    Item *item = &items->at[items->count++];
    memset(item, 0, sizeof *item);
    item->command = sj_dup(command);
    item->line = line;
    command_op_id(command, item->op, sizeof item->op, item->id, sizeof item->id);
    member_text(command, "parent", item->parent, sizeof item->parent);
    const Op *op = vocab_op(item->op);
    item->element = op && op->element;
    item->resource = op && op->resource;
    if (!item->command || !index_put(items, items->count - 1)) return NULL;
    return &items->at[items->count - 1];
}

/* Members of a later command for the same id merged in, as the scene merges them. */
static void item_merge(Item *item, const char *command)
{
    ArgandJson *j = NULL;
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 22, .depth = 64};
    if (argand_json_parse(NULL, (ArgandByteView){command, strlen(command)}, &limits, &j, NULL) != ARGAND_RESULT_OK) return;
    for (uint32_t key = argand_json_first(j, 0); key != ARGAND_JSON_NONE; key = argand_json_after(j, 0, key)) {
        char name[96];
        if (argand_json_string(j, key, name, sizeof name, NULL) != ARGAND_RESULT_OK || !strcmp(name, "op") || !strcmp(name, "id")) continue;
        char *value = span_text(j, key + 1);
        char *next = value ? sj_set(item->command, name, value) : NULL;
        if (next) { free(item->command); item->command = next; }
        free(value);
    }
    argand_json_destroy(j);
    member_text(item->command, "parent", item->parent, sizeof item->parent);
}

/* Remove an element and everything inside it, as the scene does: a list of what is still to remove, not recursion. */
static void item_remove(Items *items, const char *id)
{
    Item *first = item_find(items, id);
    if (!first) return;
    int *pending = malloc((size_t)items->count * sizeof *pending), count = 0;
    if (!pending) return;
    first->gone = true;
    pending[count++] = (int)(first - items->at);
    while (count) {
        const char *gone = items->at[pending[--count]].id;
        for (int i = 0; i < items->count; ++i)
            if (!items->at[i].gone && !strcmp(items->at[i].parent, gone)) { items->at[i].gone = true; pending[count++] = i; }
    }
    free(pending);
}

/* A command's fields: without op, id and parent. */
static char *fields_of(const char *command)
{
    char *a = sj_set(command, "op", NULL), *b = a ? sj_set(a, "id", NULL) : NULL, *c = b ? sj_set(b, "parent", NULL) : NULL;
    free(a);
    free(b);
    return c;
}

static bool number_member(const char *json, const char *path, int *out)
{
    char *value = sj_get(json, path);
    double number;
    /* A number of cells within what a piece may be; another is taken as absent, never cast. */
    const bool ok = value && sj_number(value, &number) && number >= -PROJECT_PLACE_MAX && number <= PROJECT_PLACE_MAX;
    if (ok) *out = (int)number;
    free(value);
    return ok;
}

/* A slot's geometry, a fixed number or the track Argand Stage compiled it from. */
static void slot_geometry(const char *slot, const char *path, const char *name, int *fixed, SjBuffer *motion)
{
    if (number_member(slot, path, fixed)) return;
    char at[96];
    snprintf(at, sizeof at, "%s.expression.round", path);
    char *track = sj_get(slot, at);
    if (track) sj_printf(motion, "%s\"%s\":%s", motion->count > 1 ? "," : "", name, track);
    free(track);
}

typedef struct Built { int pieces, resources, left_out; } Built;

static bool piece_for(Project *project, const Item *root, int x, int y, int w, int h, char *why, size_t capacity)
{
    if (!valid_id(root->id, sizeof project->pieces[0].id)) {
        snprintf(why, capacity, "line %u: the id `%s` is longer than an Argand Stage piece's %zu characters", root->line, root->id, sizeof project->pieces[0].id - 1);
        return false;
    }
    char *fields = fields_of(root->command);
    Piece *piece = project_add(project, root->op, fields ? fields : "{}", x, y, w, h);
    free(fields);
    if (!piece) { snprintf(why, capacity, "line %u: more pieces than a project holds (%d)", root->line, PROJECT_PIECES); return false; }
    snprintf(piece->id, sizeof piece->id, "%s", root->id);
    return true;
}

/* Each element's piece, the root it sits under, and its depth: followed up its parents once and remembered for
 * every element on the way (owner: the piece's number, -1 none, -2 not yet known). Deeper than NESTING_MAX is
 * refused: a screen nested that deep is not one Argand Stage can draw or edit. */
static bool owners_of(Items *items, int *owner, char *why, size_t capacity)
{
    int *depth = malloc((size_t)(items->count ? items->count : 1) * sizeof *depth);
    if (!depth) { snprintf(why, capacity, "Out of memory."); return false; }
    for (int k = 0; k < items->count; ++k) depth[k] = owner[k] == -2 ? -1 : 0;
    int path[NESTING_MAX + 2];
    bool ok = true;
    for (int k = 0; k < items->count && ok; ++k) {
        if (depth[k] >= 0 || items->at[k].gone) continue;
        int length = 0, at = k, found = -1, base = 0;
        for (;;) {
            if (depth[at] >= 0) { found = owner[at]; base = depth[at]; break; }
            if (length > NESTING_MAX) break;
            path[length++] = at;
            const Item *parent = items->at[at].parent[0] ? item_find(items, items->at[at].parent) : NULL;
            if (!parent) { base = -1; break; }      /* the top of a tree that is no piece */
            at = (int)(parent - items->at);
        }
        for (int i = length - 1; i >= 0; --i) {
            owner[path[i]] = found;
            depth[path[i]] = base + (length - i);
        }
        if (length > NESTING_MAX || depth[k] > NESTING_MAX) {
            snprintf(why, capacity, "line %u: elements nested more than %d deep; Argand Stage holds screens up to that depth", items->at[k].line, NESTING_MAX);
            ok = false;
        }
    }
    free(depth);
    return ok;
}

/* Every piece's parts, in the file's order: the elements under its root, and the resources named after it. */
static bool parts_all(Project *project, Items *items, const int *roots, int first, int *owner, char *why, size_t capacity)
{
    const int count = project->count - first;
    if (!count) return true;
    for (int k = 0; k < items->count; ++k) owner[k] = -2;
    for (int i = 0; i < count; ++i) owner[roots[i]] = i;
    if (!owners_of(items, owner, why, capacity)) return false;
    /* Each part is added as it is, not put in one array and read back: an array of a few thousand parts is past
     * what one JSON read holds, and reading it back would lose them all. */
    for (int i = 0; i < count; ++i) piece_set_parts(&project->pieces[first + i], NULL);
    for (int k = 0; k < items->count; ++k) {
        Item *item = &items->at[k];
        if (item->gone || item->placed) continue;
        int piece = item->element ? owner[k] : -1;
        for (int i = 0; piece < 0 && item->resource && i < count; ++i) {
            char prefix[64];
            snprintf(prefix, sizeof prefix, "%s-", project->pieces[first + i].id);
            if (!strncmp(item->id, prefix, strlen(prefix))) piece = i;
        }
        if (piece < 0) continue;
        Piece *holder = &project->pieces[first + piece];
        if (!piece_add_part(holder, item->command)) {
            if (holder->part_count >= PIECE_PARTS)
                snprintf(why, capacity, "line %u: %s has more parts than a piece holds (%d)", item->line, holder->id, PIECE_PARTS);
            else
                snprintf(why, capacity, "Out of memory.");
            return false;
        }
        item->placed = true;
    }
    return true;
}

static bool look_taken(Project *project, const char *command)
{
    char glyphs[sizeof project->glyphs] = "", colors[sizeof project->colors] = "", made[40] = "";
    size_t story = 0;
    member_text(command, "glyphs", glyphs, sizeof glyphs);
    member_text(command, "colors", colors, sizeof colors);
    member_text(command, "made", made, sizeof made);
    if (!project_glyphs_valid(glyphs) || !project_colors_valid(colors)) return false;
    if (made[0] && (argand_page_palette_find(made, &story) != ARGAND_RESULT_OK || story >= ARGAND_KIT_STORY_COUNT)) return false;
    if (made[0]) project->story = (int)story;
    snprintf(project->glyphs, sizeof project->glyphs, "%s", glyphs);
    snprintf(project->colors, sizeof project->colors, "%s", colors);
    return true;
}

/* The project the commands make. An Argand Stage export's own frame (__screen, __layers and a slot per piece)
 * gives back the pieces where they were; otherwise each root element is a piece the size of the screen,
 * holding the elements inside it, as a Gallery screen opens. */
static bool build(Project *project, Items *items, SjBuffer *report, Built *built, char *why, size_t capacity)
{
    int roots[PROJECT_PIECES];
    const int first = project->count;
    int *owner = malloc((size_t)(items->count ? items->count : 1) * sizeof *owner);
    if (!owner) { snprintf(why, capacity, "Out of memory."); return false; }
    Item *screen = item_find(items, "__screen"), *layers = item_find(items, "__layers");
    if (screen && layers && !strcmp(screen->op, "panel") && !strcmp(layers->parent, "__screen")) {
        char fill[16];
        if (member_text(screen->command, "fill", fill, sizeof fill) && valid_color(fill)) snprintf(project->background, sizeof project->background, "%s", fill);
        number_member(layers->command, "item.columns.min", &project->columns);
        number_member(layers->command, "item.rows.min", &project->rows);
        screen->placed = layers->placed = true;
        for (int k = 0; k < items->count; ++k) {
            Item *slot = &items->at[k];
            const size_t n = strlen(slot->id);
            if (slot->gone || slot->placed || strcmp(slot->parent, "__layers") || n < 5 || strcmp(slot->id + n - 4, "__at")) continue;
            slot->placed = true;
            Item *root = NULL;
            for (int e = 0; e < items->count && !root; ++e)
                if (!items->at[e].gone && !items->at[e].placed && items->at[e].element && !strcmp(items->at[e].parent, slot->id)) root = &items->at[e];
            if (!root) continue;
            int x = 0, y = 0, w = 8, h = 1;
            SjBuffer motion = {0};
            sj_puts(&motion, "{");
            slot_geometry(slot->command, "padding.left", "x", &x, &motion);
            slot_geometry(slot->command, "padding.top", "y", &y, &motion);
            slot_geometry(slot->command, "item.columns.min", "width", &w, &motion);
            slot_geometry(slot->command, "item.rows.min", "height", &h, &motion);
            sj_puts(&motion, "}");
            char *moves = sj_take(&motion);
            root->placed = true;
            if (!piece_for(project, root, x, y, w, h, why, capacity)) { free(moves); free(owner); return false; }
            Piece *piece = &project->pieces[project->count - 1];
            roots[project->count - 1 - first] = (int)(root - items->at);
            if (moves && strcmp(moves, "{}")) piece_set_motion(piece, moves);
            free(moves);
            ++built->pieces;
        }
    } else {
        for (int k = 0; k < items->count; ++k) {
            Item *root = &items->at[k];
            if (root->gone || root->placed || !root->element || item_find(items, root->parent)) continue;
            root->placed = true;
            if (!piece_for(project, root, 0, 0, project->columns, project->rows, why, capacity)) { free(owner); return false; }
            roots[project->count - 1 - first] = k;
            ++built->pieces;
        }
    }
    const bool placed = parts_all(project, items, roots, first, owner, why, capacity);
    free(owner);
    if (!placed) return false;
    /* The screen's own resources, and what is left. */
    for (int k = 0; k < items->count; ++k) {
        Item *item = &items->at[k];
        if (item->gone || item->placed) continue;
        item->placed = true;
        if (item->resource || (!strcmp(item->op, "define") && project_screen_value(item->command))) {
            if (project_command_put(project, project->command_count, item->command)) ++built->resources;
            continue;
        }
        if (!strcmp(item->op, "focus")) {
            /* The piece of the element it focuses: that element's root, followed up its parents through the index. */
            const Item *at = item_find(items, item->id);
            int piece_at = -1;
            for (int depth = 0; at && piece_at < 0 && depth <= NESTING_MAX + 1; ++depth) {
                piece_at = project_find(project, at->id);
                at = at->parent[0] ? item_find(items, at->parent) : NULL;
            }
            if (piece_at >= 0) {
                Piece *piece = &project->pieces[piece_at];
                char *quoted = sj_quote(item->id), *data = quoted ? sj_set(piece->data ? piece->data : "{}", "focus", quoted) : NULL;
                if (data) { free(piece->data); piece->data = data; }
                free(quoted);
            }
            continue;
        }
        ++built->left_out;
        if (item->element) say(report, "line %u: %s `%s` is inside `%s`, which the file does not make; left out", item->line, item->op, item->id, item->parent);
        else if (!strcmp(item->op, "trigger") || (!strcmp(item->op, "define") && strstr(item->command, "\"/studio/")))
            say(report, "line %u: a %s command, which a project holds as a rule of a piece; rules are not read back from commands, so it is left out", item->line, item->op);
        else say(report, "line %u: a %s command, which a project holds no place for; left out", item->line, item->op);
    }
    return true;
}

/* ---- components placed from packs ---- */

/* A place command's expansion, by its root: the rules and hidden parts it brings. */
typedef struct Place { char root[64]; char *expanded; } Place;
typedef struct Placed { Place *at; int count, capacity; } Placed;

static bool placed_add(Placed *placed, const char *root, const char *expanded)
{
    if (placed->count == placed->capacity) {
        const int next = placed->capacity ? placed->capacity * 2 : 8;
        Place *grown = realloc(placed->at, (size_t)next * sizeof *grown);
        if (!grown) return false;
        placed->at = grown;
        placed->capacity = next;
    }
    Place *place = &placed->at[placed->count];
    snprintf(place->root, sizeof place->root, "%s", root);
    place->expanded = sj_dup(expanded);
    if (!place->expanded) return false;
    ++placed->count;
    return true;
}

/* Each component's rules and hidden parts, as the packs sheet gives them to a piece, on the piece that holds its root. */
static void placed_apply(Project *project, const Placed *placed, SjBuffer *report)
{
    for (int i = 0; i < placed->count; ++i) {
        const Place *place = &placed->at[i];
        int owner = project_find(project, place->root);
        for (int p = 0; owner < 0 && p < project->count; ++p)
            for (int k = 0; owner < 0 && k < project->pieces[p].part_count; ++k) {
                char op[32], id[64];
                command_op_id(project->pieces[p].parts[k], op, sizeof op, id, sizeof id);
                if (!strcmp(id, place->root)) owner = p;
            }
        if (owner < 0) continue;
        Piece scratch = {0};
        if (!pack_fill_piece(&scratch, place->expanded)) {
            say(report, "the component %s has more parts than a piece holds; its rules are left out", place->root);
            continue;
        }
        Piece *piece = &project->pieces[owner];
        for (int list = 0; list < 2 && scratch.data; ++list) {
            const char *name = list ? "hidden" : "rules";
            char *theirs = sj_get(scratch.data, name);
            if (!theirs || !strcmp(theirs, "[]")) { free(theirs); continue; }
            char *mine = sj_get(piece->data ? piece->data : "{}", name);
            SjBuffer joined = {0};
            if (mine && mine[0] == '[' && strcmp(mine, "[]")) { sj_put(&joined, mine, strlen(mine) - 1); sj_puts(&joined, ","); sj_puts(&joined, theirs + 1); }
            else sj_puts(&joined, theirs);
            char *array = sj_take(&joined), *data = array ? sj_set(piece->data ? piece->data : "{}", name, array) : NULL;
            if (data) { free(piece->data); piece->data = data; }
            free(array); free(mine); free(theirs);
        }
        free(scratch.fields);
        free(scratch.motion);
        free(scratch.data);
        for (int k = 0; k < scratch.part_count; ++k) free(scratch.parts[k]);
        free(scratch.parts);
    }
}

/* Whether no command's element sits more than NESTING_MAX deep, read from ids and parents alone (a table of
 * each id's depth); otherwise why, with the line. */
static bool nesting_within(const ArgandJson *j, uint32_t commands, char *why, size_t capacity)
{
    const size_t count = argand_json_token(j, commands)->count;
    size_t slots = 64;
    while (slots < count * 2) slots *= 2;
    typedef struct Depth { char id[64]; int depth; bool used; } Depth;
    Depth *table = calloc(slots, sizeof *table);
    if (!table) { snprintf(why, capacity, "Out of memory."); return false; }
    bool ok = true;
    for (uint32_t c = argand_json_first(j, commands); ok && c != ARGAND_JSON_NONE; c = argand_json_after(j, commands, c)) {
        const uint32_t command = argand_json_field(j, c, "command");
        char id[64] = "", parent[64] = "";
        const uint32_t id_at = argand_json_field(j, command, "id"), parent_at = argand_json_field(j, command, "parent");
        if (id_at == ARGAND_JSON_NONE || argand_json_token(j, id_at)->type != ARGAND_JSON_STRING || argand_json_string(j, id_at, id, sizeof id, NULL)) continue;
        if (parent_at != ARGAND_JSON_NONE && argand_json_token(j, parent_at)->type == ARGAND_JSON_STRING) argand_json_string(j, parent_at, parent, sizeof parent, NULL);
        int depth = 0;
        if (parent[0]) {
            for (size_t at = id_hash(parent) & (slots - 1); table[at].used; at = (at + 1) & (slots - 1))
                if (!strcmp(table[at].id, parent)) { depth = table[at].depth + 1; break; }
        }
        if (depth > NESTING_MAX) {
            snprintf(why, capacity, "line %d: elements nested more than %d deep; Argand Stage holds screens up to that depth",
                     (int)argand_json_token(j, argand_json_field(j, c, "line"))->number, NESTING_MAX);
            ok = false;
            break;
        }
        size_t at = id_hash(id) & (slots - 1);
        while (table[at].used && strcmp(table[at].id, id)) at = (at + 1) & (slots - 1);
        snprintf(table[at].id, sizeof table[at].id, "%s", id);
        table[at].depth = depth;
        table[at].used = true;
    }
    free(table);
    return ok;
}

/* ---- the import ---- */

static char *read_source(const char *path, size_t *count, char *why, size_t capacity)
{
    struct stat info;
    if (stat(path, &info) != 0) { file_unseen(path, strerror(errno), why, capacity); return NULL; }
    if (S_ISDIR(info.st_mode)) { snprintf(why, capacity, "%s is a folder, not a file.", path); return NULL; }
    if (!S_ISREG(info.st_mode)) { snprintf(why, capacity, "%s is not a regular file.", path); return NULL; }
    if (info.st_size > (off_t)ARGAND_SCENE_IMPORT_BYTES) {
        const char *slash = strrchr(path, '/');
        snprintf(why, capacity, "%s: %.1f MiB; the import reads files up to %d MiB", slash ? slash + 1 : path, (double)info.st_size / 1048576.0,
                 ARGAND_SCENE_IMPORT_BYTES >> 20);
        return NULL;
    }
    FILE *file = fopen(path, "rb");
    if (!file) { snprintf(why, capacity, "Cannot read %s.", path); return NULL; }
    char *data = malloc((size_t)info.st_size + 1);
    size_t n = data ? fread(data, 1, (size_t)info.st_size + 1, file) : 0;
    fclose(file);
    if (!data || n > (size_t)info.st_size) { free(data); snprintf(why, capacity, "Cannot read %s.", path); return NULL; }
    data[n] = 0;
    *count = n;
    return data;
}

bool import_source(const char *name, const char *source, size_t length, Project *out, char **report_out, char *why, size_t capacity)
{
    *report_out = NULL;
    ArgandScene *scene = full_scene();
    ArgandJsonWriter *writer = NULL;
    if (!scene || argand_json_writer_create(NULL, 0, &writer) != ARGAND_RESULT_OK) {
        if (scene) argand_scene_destroy(scene);
        snprintf(why, capacity, "Out of memory.");
        return false;
    }
    const char *slash = strrchr(name, '/');
    const char *base = slash ? slash + 1 : name;
    const ArgandResult imported = argand_scene_import(scene, name, (ArgandByteView){source, length}, writer);
    bool ok = imported == ARGAND_RESULT_OK;
    if (imported == ARGAND_RESULT_ALLOCATION_FAILED)
        snprintf(why, capacity, "%s: the import ran out of memory reading it (%zu bytes)", base, length);
    else if (!ok) snprintf(why, capacity, "%s%s%s", strncmp(argand_scene_error(scene), base, strlen(base)) ? base : "",
                           strncmp(argand_scene_error(scene), base, strlen(base)) ? ": " : "", argand_scene_error(scene));
    ArgandJson *j = NULL;
    const ArgandJsonLimits limits = {.bytes = 128u << 20, .tokens = 1u << 23, .depth = 80};
    if (ok) ok = argand_json_parse(NULL, argand_json_writer_view(writer), &limits, &j, NULL) == ARGAND_RESULT_OK;
    char language[16] = "";
    const uint32_t commands = ok ? argand_json_field(j, 0, "commands") : ARGAND_JSON_NONE, feeds = ok ? argand_json_field(j, 0, "feeds") : ARGAND_JSON_NONE;
    if (ok) argand_json_string(j, argand_json_field(j, 0, "language"), language, sizeof language, NULL);
    const int command_count = ok ? (int)argand_json_token(j, commands)->count : 0;
    const uint32_t calls_at = ok ? argand_json_field(j, 0, "calls") : ARGAND_JSON_NONE;  /* every argand_ call */
    const int calls = calls_at != ARGAND_JSON_NONE ? (int)argand_json_token(j, calls_at)->number : 0;
    const uint32_t typed = ok ? argand_json_field(j, 0, "typed") : ARGAND_JSON_NONE;
    const int typed_count = typed != ARGAND_JSON_NONE ? (int)argand_json_token(j, typed)->count : 0;
    /* A document of several screens: the program plays it, and it opens as the project the program carries. */
    const uint32_t several = ok ? argand_json_field(j, 0, "screens") : ARGAND_JSON_NONE;
    if (ok && !command_count && argand_json_field(j, 0, "project") == ARGAND_JSON_NONE) {
        if (several != ARGAND_JSON_NONE) {
            snprintf(why, capacity, "%s: it plays a project of several screens (line %d) and does not carry the project; open its project.json instead", base,
                     (int)argand_json_token(j, argand_json_field(j, argand_json_first(j, several), "line"))->number);
        } else if (typed_count) {
            /* Typed calls the scene stands for: named, not read. */
            const uint32_t first = argand_json_first(j, typed);
            char call[64] = "", op[32] = "";
            argand_json_string(j, argand_json_field(j, first, "call"), call, sizeof call, NULL);
            argand_json_string(j, argand_json_field(j, first, "op"), op, sizeof op, NULL);
            snprintf(why, capacity, "%s: no scene commands found; it makes its screen with %d typed call%s, which are not read (the first, line %d: %s, the %s op)",
                     base, typed_count, typed_count == 1 ? "" : "s", (int)argand_json_token(j, argand_json_field(j, first, "line"))->number, call, op);
        } else if (calls) snprintf(why, capacity, "%s: no scene commands found, and none of its %d Argand call%s makes an element", base, calls, calls == 1 ? "" : "s");
        else snprintf(why, capacity, "%s: no scene commands found", base);
        ok = false;
    }
    /* What was read, as the steps and the live data of a document. */
    SjBuffer steps = {0}, live = {0}, report = {0};
    sj_puts(&steps, "[");
    for (uint32_t c = ok ? argand_json_first(j, commands) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(j, commands, c)) {
        const ArgandByteView v = argand_json_span(j, argand_json_field(j, c, "command"));
        if (steps.count > 1) sj_puts(&steps, ",");
        sj_put(&steps, v.data, v.count);
    }
    sj_puts(&steps, "]");
    const uint32_t first_feed = ok && argand_json_token(j, feeds)->count ? argand_json_first(j, feeds) : ARGAND_JSON_NONE;
    if (first_feed != ARGAND_JSON_NONE) { const ArgandByteView v = argand_json_span(j, argand_json_field(j, first_feed, "entries")); sj_put(&live, v.data, v.count); }
    else sj_puts(&live, "[]");
    char *read_steps = sj_take(&steps), *read_live = sj_take(&live);
    const char *language_names[] = {"c", "C", "rust", "Rust", "go", "Go", "python", "Python", "typescript", "TypeScript"};
    const char *language_label = language;
    for (int i = 0; i < 10; i += 2) if (!strcmp(language, language_names[i])) language_label = language_names[i + 1];

    Project project;
    project_init(&project, "imported", 96, 28, ARGAND_KIT_STORY_VELVET);
    bool from_project = false;
    /* A project carried in the comments, when its scene is the file's. */
    const uint32_t carried = ok ? argand_json_field(j, 0, "project") : ARGAND_JSON_NONE;
    if (carried != ARGAND_JSON_NONE) {
        const uint32_t text_at = argand_json_field(j, carried, "text"), line_at = argand_json_field(j, carried, "line");
        const ArgandByteView span = argand_json_span(j, text_at);
        char *text = malloc(span.count + 1), error[160] = "";
        size_t n = 0;
        const bool decoded = text && argand_json_string(j, text_at, text, span.count + 1, &n) == ARGAND_RESULT_OK;
        Project loaded = {0};
        const bool read = decoded && project_load(&loaded, text, error, sizeof error);
        if (read && project_is_wide(&loaded)) {
            /* Its document holds less than the project does, so a changed one is not read back: it is said. */
            char *theirs = project_screens_document(&loaded);
            bool same = false;
            for (uint32_t d = several == ARGAND_JSON_NONE ? several : argand_json_first(j, several); theirs && d != ARGAND_JSON_NONE && !same; d = argand_json_after(j, several, d)) {
                char *document = span_text(j, argand_json_field(j, d, "document"));
                same = document && same_json(theirs, document);
                free(document);
            }
            free(theirs);
            project_clear(&project);
            project = loaded;
            memset(&loaded, 0, sizeof loaded);
            project.share[0] = project.share_date[0] = 0;
            from_project = true;
            say(&report, same ? "line %d: Argand Stage project this program carries matches its screens; opened as it was made" :
                                "line %d: opened as the Argand Stage project this program was made from; its screens' document was changed since, and those changes are not in it",
                (int)argand_json_token(j, line_at)->number);
            if (!keep_proven_wide(&project, &report, (int)argand_json_token(j, line_at)->number)) { ok = false; snprintf(why, capacity, "Out of memory."); }
        } else if (read) {
            char *their_steps = project_steps(&loaded), *earlier = project_steps_earlier(&loaded), *their_live = project_feeds(&loaded);
            const bool same = (same_json(their_steps, read_steps) || same_json(earlier, read_steps)) && same_json(their_live, read_live);
            free(their_steps); free(earlier); free(their_live);
            if (same) {
                project_clear(&project);
                project = loaded;
                memset(&loaded, 0, sizeof loaded);
                /* Whether the public Gallery may show it is for the person who opens it to answer, not the file. */
                project.share[0] = project.share_date[0] = 0;
                from_project = true;
                say(&report, "line %d: Argand Stage project this program carries matches its scene; opened as it was made", (int)argand_json_token(j, line_at)->number);
                keep_proven(&project, &report, (int)argand_json_token(j, line_at)->number);
            } else say(&report, "line %d: Argand Stage project this program carries does not match its scene, which was changed; read from the scene's commands",
                       (int)argand_json_token(j, line_at)->number);
        } else if (decoded) say(&report, "line %d: Argand Stage project this program carries is not valid (%s); read from the scene's commands",
                                (int)argand_json_token(j, line_at)->number, error[0] ? error : "it does not load");
        project_clear(&loaded);
        free(text);
    }
    Built built = {0};
    if (ok && !from_project) {
        /* The commands, checked one by one in a scene of their own: a refusal names its line. */
        ArgandScene *check = full_scene();
        if (!check) { ok = false; snprintf(why, capacity, "Out of memory."); }
        Items items = {0};
        Placed placed = {0};
        /* Packs the file holds, so its place commands can use them. */
        const uint32_t packs = ok ? argand_json_field(j, 0, "packs") : ARGAND_JSON_NONE;
        for (uint32_t c = packs == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, packs); ok && c != ARGAND_JSON_NONE; c = argand_json_after(j, packs, c)) {
            const ArgandByteView pack = argand_json_span(j, argand_json_field(j, c, "pack"));
            if (argand_scene_register_pack(check, pack) != ARGAND_RESULT_OK) {
                snprintf(why, capacity, "%s: line %d: the scene refuses this component pack: %s", base,
                         (int)argand_json_token(j, argand_json_field(j, c, "line"))->number, argand_scene_error(check));
                ok = false;
            }
        }
        /* The commands go to the scene in transactions of up to CHUNK: a scene takes many together far faster than
         * one by one, and a transaction holds only so much JSON. A chunk it refuses changes nothing, and its commands
         * are then sent one at a time, to find the line (and leave out what was computed). */
        enum { CHUNK = 200 };
        int position = 0;
        /* How deep the file nests its elements, from their parents, before any of it reaches a scene. */
        if (ok && !nesting_within(j, commands, why, capacity)) ok = false;
        bool chunk_taken = false;
        ArgandScene *expander = ok ? full_scene() : NULL;
        for (uint32_t c = expander && packs != ARGAND_JSON_NONE ? argand_json_first(j, packs) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(j, packs, c))
            argand_scene_register_pack(expander, argand_json_span(j, argand_json_field(j, c, "pack")));
        for (uint32_t c = ok ? argand_json_first(j, commands) : ARGAND_JSON_NONE; ok && c != ARGAND_JSON_NONE; c = argand_json_after(j, commands, c)) {
            if (position++ % CHUNK == 0) {
                SjBuffer chunk = {0};
                sj_puts(&chunk, "[");
                int taken = 0;
                for (uint32_t d = c; d != ARGAND_JSON_NONE && taken < CHUNK; d = argand_json_after(j, commands, d), ++taken) {
                    const ArgandByteView v = argand_json_span(j, argand_json_field(j, d, "command"));
                    if (taken) sj_puts(&chunk, ",");
                    sj_put(&chunk, v.data, v.count);
                }
                sj_puts(&chunk, "]");
                char *text = sj_take(&chunk);
                chunk_taken = text && argand_scene_command(check, (ArgandByteView){text, strlen(text)}) == ARGAND_RESULT_OK;
                free(text);
            }
            const uint32_t line = (uint32_t)argand_json_token(j, argand_json_field(j, c, "line"))->number;
            const bool computed = argand_json_field(j, c, "computed") != ARGAND_JSON_NONE;
            char *command = span_text(j, argand_json_field(j, c, "command"));
            if (!command) { ok = false; snprintf(why, capacity, "Out of memory."); break; }
            char op[32], id[64];
            command_op_id(command, op, sizeof op, id, sizeof id);
            /* A place command, expanded first: what it makes becomes commands like the others. */
            char *expanded = NULL;
            if (!strcmp(op, "place")) {
                ArgandJsonWriter *out = NULL;
                if (argand_json_writer_create(NULL, 0, &out) == ARGAND_RESULT_OK && expander &&
                    argand_scene_expand(expander, (ArgandByteView){command, strlen(command)}, out) == ARGAND_RESULT_OK) {
                    const ArgandByteView v = argand_json_writer_view(out);
                    expanded = malloc(v.count + 1);
                    if (expanded) { memcpy(expanded, v.data, v.count); expanded[v.count] = 0; }
                }
                argand_json_writer_destroy(out);
            }
            if (!chunk_taken && argand_scene_command(check, (ArgandByteView){command, strlen(command)}) != ARGAND_RESULT_OK) {
                if (computed) {
                    /* What the program computes was left out, and without it the scene does not take the command. */
                    say(&report, "line %u: the scene refuses this command with its computed parts left out (%s); left out", line, argand_scene_error(check));
                    free(command);
                    free(expanded);
                    continue;
                }
                snprintf(why, capacity, "%s: line %u: the scene refuses this command: %s", base, line, argand_scene_error(check));
                ok = false;
            }
            /* How the screen is shown is the project's, when it was made in one of Argand Stage's palettes; the last one counts. */
            if (ok && !strcmp(op, "look") && look_taken(&project, command)) { free(expanded); free(command); continue; }
            Item *same = ok && strcmp(op, "focus") ? item_find(&items, id) : NULL;
            if (!ok) {
            } else if (expanded) {
                /* Its commands, the root inside the place's parent; its rules and hidden parts go to the piece that holds it. */
                char parent[64] = "", root[64] = "";
                member_text(command, "parent", parent, sizeof parent);
                member_text(expanded, "root", root, sizeof root);
                for (int k = 0; ok; ++k) {
                    char path[32];
                    snprintf(path, sizeof path, "commands.%d", k);
                    char *made = sj_get(expanded, path);
                    if (!made) break;
                    char made_op[32], made_id[64];
                    command_op_id(made, made_op, sizeof made_op, made_id, sizeof made_id);
                    char *quoted = parent[0] && !strcmp(made_id, root) ? sj_quote(parent) : NULL;
                    char *with = quoted ? sj_set(made, "parent", quoted) : NULL;
                    if (!item_add(&items, with ? with : made, line)) ok = false;
                    free(quoted); free(with); free(made);
                }
                if (ok && !placed_add(&placed, root, expanded)) ok = false;
                if (!ok) snprintf(why, capacity, "Out of memory.");
            } else if (!strcmp(op, "remove")) item_remove(&items, id);
            else if (same && !strcmp(same->op, op)) item_merge(same, command);
            else {
                if (same) same->gone = true;
                if (!item_add(&items, command, line)) { ok = false; snprintf(why, capacity, "Out of memory."); }
            }
            free(expanded);
            free(command);
        }
        if (check) argand_scene_destroy(check);
        if (expander) argand_scene_destroy(expander);
        const uint32_t size = argand_json_field(j, 0, "size");
        if (ok && size != ARGAND_JSON_NONE) {
            /* As read; an int only once it is a size a screen may be. */
            const uint32_t a = argand_json_first(j, size), b = argand_json_after(j, size, a);
            const double columns = argand_json_token(j, a)->number, rows = argand_json_token(j, b)->number;
            char size_why[200];
            if (!project_size_valid(columns, rows, size_why, sizeof size_why)) {
                snprintf(why, capacity, "%s: %s", base, size_why);
                ok = false;
            } else {
                project.columns = (int)columns;
                project.rows = (int)rows;
            }
        }
        if (ok) {
            const char *dot = strrchr(base, '.');
            /* The name of the file, kept to what a name may hold. */
            char stem[sizeof project.name];
            snprintf(stem, sizeof stem, "%.*s", (int)(dot ? (size_t)(dot - base) : strlen(base)), base);
            project_name_from(stem, project.name, sizeof project.name);
            ok = build(&project, &items, &report, &built, why, capacity);
            if (ok) placed_apply(&project, &placed, &report);
        }
        if (ok && !item_find(&items, "__layers") && size == ARGAND_JSON_NONE)
            say(&report, "the file does not give the screen's size; shown at %d x %d", project.columns, project.rows);
        if (ok && strcmp(read_live, "[]")) {
            /* The live data, on the pieces of the elements it writes. */
            ArgandSceneFeeds *checked = NULL;
            if (argand_scene_feeds_create(NULL, (ArgandByteView){read_live, strlen(read_live)}, NULL, &checked) != ARGAND_RESULT_OK) {
                snprintf(why, capacity, "%s: line %d: the live data is not valid: every entry needs op, id, field and a known source", base,
                         (int)argand_json_token(j, argand_json_field(j, first_feed, "line"))->number);
                ok = false;
            }
            argand_scene_feeds_destroy(checked);
            for (int f = 0; ok; ++f) {
                char path[16], target[64] = "", op[32];
                snprintf(path, sizeof path, "%d", f);
                char *entry = sj_get(read_live, path);
                if (!entry) break;
                command_op_id(entry, op, sizeof op, target, sizeof target);
                int owner = project_find(&project, target);
                for (int i = 0; owner < 0 && i < project.count; ++i)
                    for (int p = 0; owner < 0 && p < project.pieces[i].part_count; ++p) {
                        char part_op[32], part_id[64];
                        command_op_id(project.pieces[i].parts[p], part_op, sizeof part_op, part_id, sizeof part_id);
                        if (!strcmp(part_id, target)) owner = i;
                    }
                if (owner < 0) { say(&report, "live data for `%s`, which the file does not make; left out", target); free(entry); continue; }
                Piece *piece = &project.pieces[owner];
                char *a = sj_set(entry, "op", NULL), *b = a ? sj_set(a, "id", NULL) : NULL, *quoted = sj_quote(target);
                char *c = b && quoted && strcmp(target, piece->id) ? sj_set(b, "target", quoted) : b ? sj_dup(b) : NULL;
                char *list = sj_get(piece->data ? piece->data : "{}", "feeds");
                SjBuffer grown = {0};
                if (list && list[0] == '[' && strcmp(list, "[]")) { sj_put(&grown, list, strlen(list) - 1); sj_puts(&grown, ","); }
                else sj_puts(&grown, "[");
                sj_puts(&grown, c ? c : "{}");
                sj_puts(&grown, "]");
                char *array = sj_take(&grown), *data = array ? sj_set(piece->data ? piece->data : "{}", "feeds", array) : NULL;
                if (data) { free(piece->data); piece->data = data; }
                free(a); free(b); free(c); free(quoted); free(list); free(array); free(entry);
            }
        }
        for (int i = 0; i < items.count; ++i) free(items.at[i].command);
        free(items.at);
        free(items.index);
        for (int i = 0; i < placed.count; ++i) free(placed.at[i].expanded);
        free(placed.at);
    }
    char size_why[200];
    if (ok && !project_size_valid(project.columns, project.rows, size_why, sizeof size_why)) {
        snprintf(why, capacity, "%s: %s", base, size_why);
        ok = false;
    }
    const bool wide = ok && project_is_wide(&project);
    if (ok && !project.count && !wide) { snprintf(why, capacity, "%s: its scene commands make no element to show", base); ok = false; }
    char refused[300] = "";
    if (wide) {
        char *document = project_screens_document(&project);
        ArgandSceneProject *player = document ? stage_player(document, refused, sizeof refused) : NULL;
        if (!player) { ok = false; snprintf(why, capacity, "%s: the player refuses its screens: %s", base, document ? refused : "out of memory"); }
        argand_scene_project_destroy(player);
        free(document);
    } else if (ok && !stage_accepts(&project, 0.5, refused, sizeof refused)) {
        snprintf(why, capacity, "%s: the scene refuses the screen it makes: %s", base, refused);
        ok = false;
    }
    /* What was read, first; then what was not, and what was assumed, line by line. */
    SjBuffer whole = {0};
    if (ok) {
        int pieces = project.count, unread = 0, assumed = 0;
        const uint32_t u = argand_json_field(j, 0, "unread"), s = argand_json_field(j, 0, "assumed");
        unread = (int)argand_json_token(j, u)->count;
        assumed = (int)argand_json_token(j, s)->count;
        const int lists = (int)argand_json_token(j, feeds)->count;
        char live_text[48] = "";
        if (lists) snprintf(live_text, sizeof live_text, " and %d list%s of live data", lists, lists == 1 ? "" : "s");
        if (wide) say(&whole, "%s (%s): a project of %d screen%s.", base, language_label, project.screen_count ? project.screen_count : 1, project.screen_count > 1 ? "s" : "");
        else say(&whole, "%s (%s): %d scene command%s%s read; %d piece%s.", base, language_label, command_count, command_count == 1 ? "" : "s", live_text,
            pieces, pieces == 1 ? "" : "s");
        if (report.count) sj_put(&whole, report.text, report.count);
        for (uint32_t c = argand_json_first(j, u); c != ARGAND_JSON_NONE; c = argand_json_after(j, u, c)) {
            char what[600] = "";
            argand_json_string(j, argand_json_field(j, c, "what"), what, sizeof what, NULL);
            say(&whole, "line %d: %s", (int)argand_json_token(j, argand_json_field(j, c, "line"))->number, what);
        }
        for (uint32_t c = argand_json_first(j, s); c != ARGAND_JSON_NONE; c = argand_json_after(j, s, c)) {
            char what[600] = "";
            argand_json_string(j, argand_json_field(j, c, "what"), what, sizeof what, NULL);
            say(&whole, "line %d: %s", (int)argand_json_token(j, argand_json_field(j, c, "line"))->number, what);
        }
        /* Typed calls, unless the file opened as the project it carries: then they are its runtime's, not the screen's. */
        for (uint32_t c = typed_count && !from_project ? argand_json_first(j, typed) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(j, typed, c)) {
            char call[64] = "", op[32] = "";
            argand_json_string(j, argand_json_field(j, c, "call"), call, sizeof call, NULL);
            argand_json_string(j, argand_json_field(j, c, "op"), op, sizeof op, NULL);
            say(&whole, "line %d: %s stands for the %s op; typed calls are not read", (int)argand_json_token(j, argand_json_field(j, c, "line"))->number, call, op);
        }
        (void)unread; (void)assumed; (void)built;
    }
    free(report.text);
    free(read_steps);
    free(read_live);
    if (j) argand_json_destroy(j);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    /* What the import made is a project Argand Stage can save and open again, or it is refused here, with why, rather
     * than after the person has worked on it. */
    if (ok) {
        char *saved = project_save(&project), error[200] = "";
        Project again = {0};
        if (!saved || !project_load(&again, saved, error, sizeof error)) {
            snprintf(why, capacity, "%s: the project it makes could not be saved and opened again (%s)", base, saved ? error : "Out of memory.");
            ok = false;
        }
        project_clear(&again);
        free(saved);
    }
    if (!ok) {
        /* Every refusal names the file, as the reader's own do. */
        if (strncmp(why, base, strlen(base))) {
            char *said = malloc(capacity);
            if (said) {
                snprintf(said, capacity, "%s", why);
                snprintf(why, capacity, "%s: %s", base, said);
                free(said);
            }
        }
        project_clear(&project);
        free(whole.text);
        return false;
    }
    *report_out = sj_take(&whole);
    printable(*report_out);
    project_clear(out);
    *out = project;
    return true;
}

bool studio_design_path(const char *path)
{
    const size_t n = strlen(path);
    return n > 5 && !strcmp(path + n - 5, ".json");
}

/* A design saved by Argand Stage, or its project.json beside an export: the screen as it was, and one line of report. */
static bool import_design(const char *path, const char *source, Project *made, char **report, char *why, size_t capacity)
{
    const char *slash = strrchr(path, '/'), *name = slash ? slash + 1 : path;
    char error[200] = "", line[500];
    if (!project_load(made, source, error, sizeof error)) { snprintf(why, capacity, "%s: %s", name, error); return false; }
    /* Whether the public Gallery may show it is asked again, as for any screen from outside the library. */
    made->share[0] = made->share_date[0] = 0;
    snprintf(line, sizeof line, "%s opened as a new screen, %s. The file itself stays as it is.\n", name, made->name);
    *report = sj_dup(line);
    return true;
}

bool studio_import(Studio *studio, const char *path)
{
    char why[600] = "";
    size_t n = 0;
    char *source = read_source(path, &n, why, sizeof why);
    Project made = {0};
    char *report = NULL;
    const bool ok = source && (studio_design_path(path) ? import_design(path, source, &made, &report, why, sizeof why)
                                                        : import_source(path, source, n, &made, &report, why, sizeof why));
    free(source);
    if (!ok) { printable(why); studio_status(studio, true, "%s", why); return false; }
    project_clear(&studio->project);
    studio->project = made;
    free(studio->import_report);
    studio->import_report = report;
    const char *slash = strrchr(path, '/');
    snprintf(studio->import_file, sizeof studio->import_file, "%s", slash ? slash + 1 : path);
    char slug[64];
    name_slug(studio->project.name, slug, sizeof slug);
    snprintf(studio->file, sizeof studio->file, "%s.argand.json", slug);
    studio->file_given = false;
    studio->library_file[0] = 0;
    studio_save_forget(studio);
    history_clear(&studio->history);
    history_push(&studio->history, &studio->project);
    several_forget(studio);
    studio_show_screen(studio);
    studio->rebuild = true;
    studio->code_stale = true;
    studio->unsaved = true;
    studio->edited = false;       /* nothing of the person's yet: the program can be read again */
    argand_kit_story_set(studio->project.story, studio->now);
    timeline_settle(studio);
    /* The first line of the report on the status line; the rest stays in the import sheet. */
    char first[220];
    snprintf(first, sizeof first, "%s", report ? report : "");
    char *end = strchr(first, '\n');
    if (end) *end = 0;
    studio_status(studio, false, "%s", first);
    return true;
}

bool looks_like_source_path(const char *text, size_t length)
{
    static const char *const endings[] = {".json", ".c", ".h", ".rs", ".go", ".py", ".ts", ".mts", ".tsx"};
    char path[1024], full[1024];
    const char *newline = length ? memchr(text, '\n', length) : NULL;
    if (!length || length >= sizeof path || (newline && newline != text + length - 1)) return false;
    memcpy(path, text, length);
    path[length] = 0;
    file_path_clean(path, full, sizeof full);
    const size_t n = strlen(full);
    /* Only a file that is there: "main.c" pasted into a text field stays text. */
    struct stat info;
    if (stat(full, &info) != 0 || !S_ISREG(info.st_mode)) return false;
    for (size_t i = 0; i < sizeof endings / sizeof endings[0]; ++i) {
        const size_t e = strlen(endings[i]);
        if (n > e && !strcmp(full + n - e, endings[i])) return true;
    }
    return false;
}
