/* The component packs (docs/PACKS.md): browsed in a sheet, previewed live,
 * placed as a piece with its parts and rules, applied to the selected piece
 * (camera flights), and the selection saved as a component of a pack of the
 * person's own. The packs that ship in packs/ are embedded; the person's own
 * are in the library, under packs/.
 *
 * Placing goes through the SDK: argand_scene_expand writes the component's
 * commands in the project's palette, and those become the piece (the root
 * command), its parts (the rest) and its data (rules, hidden parts), so
 * every part is edited on the desk like any other. A preview places the
 * component with the scene's own place op. */
#include "studio.h"

#include <argand/scene_graph.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <argand/page_palette.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Every pack of packs/, then NULL: written by CMakeLists.txt from the directory. */
extern const char *const embedded_packs[];

/* A pack held: its document, its name, and whether it is the person's own. */
typedef struct PackHeld { char *text, name[64]; bool own; } PackHeld;

static ArgandScene *registry;             /* a scene holding every pack, for expand and help */
static PackHeld *held;                    /* by registration order */
static int pack_count, pack_capacity;
static PackItem *items;
static int item_count, item_capacity;
static int left_out;                      /* packs and entries that could not be taken */
static char load_error[240];

static const char USER_PACK[] = "my-components";

/* The page palette a project's story is ("velvet" ... "frost"). */
const char *pack_palette(int story)
{
    ArgandPagePalette p;
    if (argand_page_palette_get((size_t)(story >= 0 ? story : 0), &p) != ARGAND_RESULT_OK && argand_page_palette_get(0, &p) != ARGAND_RESULT_OK) return "velvet";
    return p.name;
}

/* ---- files of the person's own pack ---------------------------------- */

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    SjBuffer out = {0};
    char chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) sj_put(&out, chunk, n);
    fclose(f);
    return sj_take(&out);
}

static bool write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const size_t n = strlen(text);
    const bool ok = fwrite(text, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

static void user_pack_path(char *out, size_t capacity)
{
    snprintf(out, capacity, "%s/packs/%s.json", library_path(), USER_PACK);
}

/* ---- the index --------------------------------------------------------- */

static void text_at(const char *json, const char *path, char *out, size_t capacity)
{
    char *value = sj_get(json, path);
    if (!value || !sj_string(value, out, capacity)) out[0] = 0;
    free(value);
}

static double number_at(const char *json, const char *path, double fallback)
{
    char *value = sj_get(json, path);
    double v = fallback;
    if (value) sj_number(value, &v);
    free(value);
    return v;
}

static PackItem *item_add(void)
{
    if (item_count == item_capacity) {
        const int capacity = item_capacity ? item_capacity * 2 : 512;
        PackItem *grown = realloc(items, (size_t)capacity * sizeof *grown);
        if (!grown) { ++left_out; return NULL; }
        items = grown;
        item_capacity = capacity;
    }
    PackItem *item = &items[item_count++];
    memset(item, 0, sizeof *item);
    return item;
}

static void index_packs(void)
{
    item_count = 0;
    ArgandJsonWriter *writer;
    if (argand_json_writer_create(NULL, 0, &writer) != ARGAND_RESULT_OK) return;
    if (argand_scene_help(registry, writer) == ARGAND_RESULT_OK) {
        const ArgandByteView view = argand_json_writer_view(writer);
        char *help = malloc(view.count + 1);
        if (help) {
            memcpy(help, view.data, view.count);
            help[view.count] = 0;
            char *packs = sj_get(help, "packs");
            for (int p = 0; packs && p < pack_count; ++p) {
                char path[32];
                snprintf(path, sizeof path, "%d", p);
                char *pack = sj_get(packs, path);
                if (!pack) break;
                char pack_name[64], pack_title[96];
                text_at(pack, "name", pack_name, sizeof pack_name);
                text_at(pack, "title", pack_title, sizeof pack_title);
                bool mine = false;
                for (int k = 0; k < pack_count; ++k)
                    if (!strcmp(held[k].name, pack_name)) mine = held[k].own;
                for (int c = 0;; ++c) {
                    snprintf(path, sizeof path, "components.%d", c);
                    char *component = sj_get(pack, path);
                    if (!component) break;
                    PackItem *item = item_add();
                    if (!item) { free(component); continue; }
                    snprintf(item->pack, sizeof item->pack, "%s", pack_name);
                    snprintf(item->pack_title, sizeof item->pack_title, "%s", pack_title);
                    text_at(component, "name", item->name, sizeof item->name);
                    text_at(component, "title", item->title, sizeof item->title);
                    text_at(component, "description", item->description, sizeof item->description);
                    item->w = (int)number_at(component, "size.0", 20);
                    item->h = (int)number_at(component, "size.1", 4);
                    item->pw = (int)number_at(component, "preview.size.0", item->w);
                    item->ph = (int)number_at(component, "preview.size.1", item->h);
                    item->at = number_at(component, "preview.atUs", 1500000) / 1e6;
                    item->rules = (int)number_at(component, "rules", 0);
                    item->own = mine;
                    char *standalone = sj_get(component, "standalone");
                    item->standalone = standalone && !strcmp(standalone, "true");
                    free(standalone);
                    for (int t = 0; t < 8; ++t) {
                        char target[48];
                        snprintf(path, sizeof path, "targets.%d", t);
                        text_at(component, path, target, sizeof target);
                        if (!target[0]) break;
                        const size_t used = strlen(item->targets);
                        snprintf(item->targets + used, sizeof item->targets - used, "%s%s", used ? " " : "", target);
                    }
                    free(component);
                }
                free(pack);
            }
            free(packs);
            free(help);
        }
    }
    argand_json_writer_destroy(writer);
}

static bool add_pack(const char *text, bool mine)
{
    if (pack_count == pack_capacity) {
        const int capacity = pack_capacity ? pack_capacity * 2 : 32;
        PackHeld *grown = realloc(held, (size_t)capacity * sizeof *grown);
        if (!grown) { snprintf(load_error, sizeof load_error, "there is no memory for another pack"); return false; }
        held = grown;
        pack_capacity = capacity;
    }
    if (argand_scene_register_pack(registry, (ArgandByteView){text, strlen(text)}) != ARGAND_RESULT_OK) {
        snprintf(load_error, sizeof load_error, "%s", argand_scene_error(registry));
        return false;
    }
    char *name = sj_get(text, "name");
    char plain[64] = "";
    if (!name || !sj_string(name, plain, sizeof plain)) plain[0] = 0;
    free(name);
    for (int k = 0; k < pack_count; ++k)
        if (!strcmp(held[k].name, plain)) {
            free(held[k].text);
            held[k].text = sj_dup(text);
            held[k].own = mine;
            return held[k].text != NULL;
        }
    PackHeld *pack = &held[pack_count++];
    pack->text = sj_dup(text);
    snprintf(pack->name, sizeof pack->name, "%s", plain);
    pack->own = mine;
    return pack->text != NULL;
}

/* A pack that could not be taken is named: on the packs sheet, and where the Studio was started. */
static void pack_missed(const char *which)
{
    char why[sizeof load_error];
    ++left_out;
    snprintf(why, sizeof why, "%s", load_error);
    snprintf(load_error, sizeof load_error, "%.100s: %.120s", which, why);
    fprintf(stderr, "argand-studio: %s\n", load_error);
}

const char *packs_trouble(void)
{
    static char said[320];
    if (!left_out) return NULL;
    snprintf(said, sizeof said, "%d left out. %s", left_out, load_error);
    return said;
}

bool packs_load(void)
{
    if (registry) return item_count > 0;
    if (argand_scene_create(NULL, NULL, &registry) != ARGAND_RESULT_OK) return false;
    for (int i = 0; embedded_packs[i]; ++i)
        if (!add_pack(embedded_packs[i], false)) {
            char which[64];
            text_at(embedded_packs[i], "title", which, sizeof which);
            pack_missed(which[0] ? which : "a pack of the Studio");
        }
    char path[700];
    user_pack_path(path, sizeof path);
    char *mine = read_file(path);
    if (mine && !add_pack(mine, true)) {
        pack_missed("your own pack, my-components.json");
        fprintf(stderr, "argand-studio: it is %s\n", path);
    }
    free(mine);
    index_packs();
    return item_count > 0;
}

void packs_register(ArgandScene *scene)
{
    packs_load();
    for (int k = 0; k < pack_count; ++k) argand_scene_register_pack(scene, (ArgandByteView){held[k].text, strlen(held[k].text)});
}

int pack_item_count(void) { packs_load(); return item_count; }
const PackItem *pack_item(int index) { packs_load(); return index >= 0 && index < item_count ? &items[index] : NULL; }

/* The packs in order, each with how many components it has. */
int pack_group_count(void)
{
    packs_load();
    int n = 0;
    for (int i = 0; i < item_count; ++i) n += i == 0 || strcmp(items[i].pack, items[i - 1].pack);
    return n;
}

const PackItem *pack_group(int group, int *components)
{
    packs_load();
    int n = -1;
    const PackItem *first = NULL;
    *components = 0;
    for (int i = 0; i < item_count; ++i) {
        if (i == 0 || strcmp(items[i].pack, items[i - 1].pack)) ++n;
        if (n == group) { if (!first) first = &items[i]; ++*components; }
    }
    return first;
}

int pack_find(const char *pack, const char *component)
{
    packs_load();
    for (int i = 0; i < item_count; ++i)
        if (!strcmp(items[i].pack, pack) && !strcmp(items[i].name, component)) return i;
    return -1;
}

const char *pack_document(const char *pack)
{
    for (int k = 0; k < pack_count; ++k)
        if (!strcmp(held[k].name, pack)) return held[k].text;
    return NULL;
}

/* ---- expanding into the project --------------------------------------- */

char *pack_expand(const PackItem *item, const char *id, const char *palette, const char *target_op, char *why, size_t capacity)
{
    packs_load();
    SjBuffer request = {0};
    sj_puts(&request, "{\"pack\":");
    sj_put_string(&request, item->pack);
    sj_puts(&request, ",\"component\":");
    sj_put_string(&request, item->name);
    sj_puts(&request, ",\"palette\":");
    sj_put_string(&request, palette);
    if (id) { sj_puts(&request, ",\"id\":"); sj_put_string(&request, id); }
    if (target_op) { sj_puts(&request, ",\"targetOp\":"); sj_put_string(&request, target_op); }
    sj_puts(&request, "}");
    char *text = sj_take(&request);
    ArgandJsonWriter *writer = NULL;
    char *out = NULL;
    if (text && argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK) {
        if (argand_scene_expand(registry, (ArgandByteView){text, strlen(text)}, writer) == ARGAND_RESULT_OK) {
            const ArgandByteView view = argand_json_writer_view(writer);
            out = malloc(view.count + 1);
            if (out) { memcpy(out, view.data, view.count); out[view.count] = 0; }
        } else snprintf(why, capacity, "%s", argand_scene_error(registry));
    }
    argand_json_writer_destroy(writer);
    free(text);
    return out;
}

/* A rule as the Studio keeps it: its value as text, as the rule editor writes it. */
static char *studio_rule(const char *rule)
{
    char *value = sj_get(rule, "value");
    if (!value || value[0] == '"') { free(value); return sj_dup(rule); }
    char *quoted = sj_quote(value), *out = quoted ? sj_set(rule, "value", quoted) : NULL;
    free(quoted);
    free(value);
    return out;
}

/* The piece an expansion makes: the root's fields, the other commands as parts, the rules and hidden parts as data. */
bool pack_fill_piece(Piece *piece, const char *expanded)
{
    char root[64];
    text_at(expanded, "root", root, sizeof root);
    /* A piece holds PIECE_PARTS parts: a component with more is refused, not cut short. */
    char last[32];
    snprintf(last, sizeof last, "commands.%d", PIECE_PARTS + 1);
    char *beyond = sj_get(expanded, last);
    const bool too_many = beyond != NULL;
    free(beyond);
    if (too_many) return false;
    SjBuffer parts = {0};
    sj_puts(&parts, "[");
    bool comma = false, found = false;
    for (int k = 0;; ++k) {
        char path[32], id[64];
        snprintf(path, sizeof path, "commands.%d", k);
        char *command = sj_get(expanded, path);
        if (!command) break;
        text_at(command, "id", id, sizeof id);
        if (!strcmp(id, root)) {
            char *a = sj_set(command, "op", NULL), *b = a ? sj_set(a, "id", NULL) : NULL, *c = b ? sj_set(b, "parent", NULL) : NULL;
            if (c) { piece_set_fields(piece, c); found = true; }
            free(a); free(b); free(c);
        } else {
            if (comma) sj_puts(&parts, ",");
            sj_puts(&parts, command);
            comma = true;
        }
        free(command);
    }
    sj_puts(&parts, "]");
    char *array = sj_take(&parts);
    if (array) piece_set_parts(piece, array);
    free(array);
    char *hidden = sj_get(expanded, "hidden");
    SjBuffer data = {0};
    sj_puts(&data, "{\"rules\":[");
    for (int k = 0;; ++k) {
        char path[32];
        snprintf(path, sizeof path, "rules.%d", k);
        char *rule = sj_get(expanded, path);
        if (!rule) break;
        char *kept = studio_rule(rule);
        if (k) sj_puts(&data, ",");
        sj_puts(&data, kept ? kept : rule);
        free(kept);
        free(rule);
    }
    sj_puts(&data, "],\"hidden\":");
    sj_puts(&data, hidden ? hidden : "[]");
    sj_puts(&data, "}");
    free(hidden);
    free(piece->data);
    piece->data = sj_take(&data);
    char *rules = piece->data ? sj_get(piece->data, "rules.0") : NULL, *hid = piece->data ? sj_get(piece->data, "hidden.0") : NULL;
    if (!rules && !hid) { free(piece->data); piece->data = NULL; }
    free(rules);
    free(hid);
    return found;
}

/* Objects merged member by member, the rest replaced; malloc'd. */
static char *merged(const char *base, const char *over)
{
    if (!base || base[0] != '{' || !over || over[0] != '{') return sj_dup(over);
    /* An expression is a value: it replaces, and is replaced, whole. */
    char *a = sj_get(base, "expression"), *b = sj_get(over, "expression");
    const bool value = a || b;
    free(a);
    free(b);
    if (value) return sj_dup(over);
    char *out = sj_dup(base);
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = 8u << 20, .tokens = 1u << 20, .depth = 40};
    if (argand_json_parse(NULL, (ArgandByteView){over, strlen(over)}, &limits, &json, NULL) != ARGAND_RESULT_OK) return out;
    for (uint32_t key = argand_json_first(json, 0); out && key != ARGAND_JSON_NONE; key = argand_json_after(json, 0, key)) {
        char name[128];
        if (argand_json_string(json, key, name, sizeof name, NULL) != ARGAND_RESULT_OK) continue;
        const ArgandByteView span = argand_json_span(json, key + 1);
        char *value = malloc(span.count + 1);
        if (!value) continue;
        memcpy(value, span.data, span.count);
        value[span.count] = 0;
        char *had = sj_get(out, name);
        char *inner = merged(had, value);
        char *next = inner ? sj_set(out, name, inner) : NULL;
        if (next) { free(out); out = next; }
        free(had); free(inner); free(value);
    }
    argand_json_destroy(json);
    return out;
}

bool pack_applies(const PackItem *item, const char *op)
{
    char words[160];
    snprintf(words, sizeof words, " %s ", item->targets);
    char want[48];
    snprintf(want, sizeof want, " %s ", op);
    return strstr(words, want) != NULL;
}

char *pack_apply_fields(const char *fields, const char *expanded)
{
    char *over = sj_get(expanded, "fields");
    char *out = over ? merged(fields ? fields : "{}", over) : NULL;
    free(over);
    return out;
}

/* ---- placing ------------------------------------------------------------ */

typedef struct Placing { const PackItem *item; int x, y; bool apply; char why[240]; bool done, beneath; } Placing;

bool pack_root_op(const char *expanded, const char *root, char *op, size_t capacity)
{
    op[0] = 0;
    for (int k = 0; !op[0]; ++k) {
        char path[32], id[64];
        snprintf(path, sizeof path, "commands.%d", k);
        char *command = sj_get(expanded, path);
        if (!command) break;
        text_at(command, "id", id, sizeof id);
        if (!strcmp(id, root)) text_at(command, "op", op, capacity);
        free(command);
    }
    return op[0] != 0;
}

static void apply_pack(Studio *studio, void *context)
{
    Placing *placing = context;
    const PackItem *item = placing->item;
    const char *palette = pack_palette(studio->project.story);
    if (placing->apply) {
        Piece *piece = &studio->project.pieces[studio->selected];
        char *expanded = pack_expand(item, NULL, palette, piece->op, placing->why, sizeof placing->why);
        char *fields = expanded ? pack_apply_fields(piece->fields, expanded) : NULL;
        if (fields) { piece_set_fields(piece, fields); placing->done = true; }
        free(fields);
        free(expanded);
        return;
    }
    const int w = item->w < studio->project.columns ? item->w : studio->project.columns;
    const int h = item->h < studio->project.rows ? item->h : studio->project.rows;
    char op[32] = "";
    /* The root's op names the piece; find it from an expansion under a scratch id first. */
    char *probe = pack_expand(item, "pack-probe", palette, NULL, placing->why, sizeof placing->why);
    if (!probe) return;
    (void)pack_root_op(probe, "pack-probe", op, sizeof op);
    free(probe);
    Piece *piece = op[0] ? project_add(&studio->project, op, "{}", placing->x - w / 2, placing->y - h / 2, w, h) : NULL;
    if (!piece) { snprintf(placing->why, sizeof placing->why, "the screen holds no more pieces"); return; }
    if (piece->x + piece->w > studio->project.columns) piece->x = studio->project.columns - piece->w;
    if (piece->y + piece->h > studio->project.rows) piece->y = studio->project.rows - piece->h;
    if (piece->x < 0) piece->x = 0;
    if (piece->y < 0) piece->y = 0;
    piece_call(piece, item->title);
    char *expanded = pack_expand(item, piece->id, palette, NULL, placing->why, sizeof placing->why);
    placing->done = expanded && pack_fill_piece(piece, expanded);
    if (expanded && !placing->done && !placing->why[0])
        snprintf(placing->why, sizeof placing->why, "it has more than %d parts, more than a piece holds", PIECE_PARTS);
    free(expanded);
    if (!placing->done) { project_remove(&studio->project, studio->project.count - 1); return; }
    studio->selected = studio->project.count - 1;
    placing->beneath = studio_settle_background(studio, false);
}

bool pack_place(Studio *studio, int index, bool apply)
{
    const PackItem *item = pack_item(index);
    if (!item) return false;
    const bool chosen = studio->selected >= 0 && studio->selected < studio->project.count;
    if (apply && (!chosen || !pack_applies(item, studio->project.pieces[studio->selected].op))) {
        studio_status(studio, true, "%s applies to a selected %s.", item->title, item->targets[0] ? item->targets : "piece of another kind");
        return false;
    }
    if (!apply && !item->standalone) {
        if (chosen && pack_applies(item, studio->project.pieces[studio->selected].op)) apply = true;
        else {
            studio_status(studio, true, "%s is applied to a piece: select a %s first.", item->title, item->targets);
            return false;
        }
    }
    const int view_cols = studio->view_cols > 0 ? studio->view_cols : studio->project.columns;
    const int view_rows = studio->view_rows > 0 ? studio->view_rows : studio->project.rows;
    Placing placing = {item, studio->pan_x + view_cols / 2, studio->pan_y + view_rows / 2, apply, "", false, false};
    char refused[128];
    snprintf(refused, sizeof refused, "%.96s was not placed", item->title);
    if (!apply && studio_full(studio, refused)) return false;
    const int before = studio->selected, scroll = studio->desk.scroll;
    const bool shelf = studio->bar_shelf;
    char what[160];
    snprintf(what, sizeof what, "%s", item->title);
    if (!stage_try(studio, apply_pack, &placing, what)) { studio->selected = before; return false; }
    if (!placing.done) {
        studio_status(studio, true, "%s: %s", item->title, placing.why[0] ? placing.why : "it could not be placed");
        return false;
    }
    studio_placed(studio, before, scroll, shelf);
    if (apply) studio_status(studio, false, "%s applied to %s.", item->title, studio->project.pieces[studio->selected].id);
    else studio_status(studio, false, "%s placed%s from the %s pack, in %s. Change it on the desk.", item->title,
                       placing.beneath ? " beneath the other pieces," : "", item->pack_title, ak_story(studio->project.story)->name);
    return true;
}

/* ---- the selection as a component of the person's own pack ------------- */

/* A rule as a pack keeps it: its value a number or a boolean when it reads as one, and an event to wait for. */
static char *rule_for_pack(const char *rule)
{
    char *value = sj_get(rule, "value");
    char text[400];
    double number;
    char *out = sj_dup(rule);
    if (out && value && sj_string(value, text, sizeof text) && (sj_number(text, &number) || !strcmp(text, "true") || !strcmp(text, "false"))) {
        char *next = sj_set(out, "value", text);
        if (next) { free(out); out = next; }
    }
    char *when = out ? sj_get(out, "when") : NULL;
    if (out && !when) {
        char *next = sj_set(out, "when", "\"activated\"");
        if (next) { free(out); out = next; }
    }
    free(when);
    free(value);
    return out;
}

bool pack_save_selection(Studio *studio, char *message, size_t capacity)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) { snprintf(message, capacity, "Select a piece to save it as a component."); return false; }
    packs_load();
    const Piece *piece = &studio->project.pieces[studio->selected];
    char name[64];
    snprintf(name, sizeof name, "%s", piece->id);
    for (char *p = name; *p; ++p) {
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
        else if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))) *p = '-';
    }
    /* The library makes it from the stage, where the piece is an element with its parts inside it. */
    SjBuffer q = {0};
    sj_puts(&q, "{\"element\":");
    sj_put_string(&q, piece->id);
    sj_puts(&q, ",\"name\":");
    sj_put_string(&q, name);
    char title[160];
    snprintf(title, sizeof title, "%s from %s", piece->id, studio->project.name);
    sj_puts(&q, ",\"title\":");
    sj_put_string(&q, title);
    char description[200];
    snprintf(description, sizeof description, "A %s saved from the Studio, with its parts and rules.", piece->op);
    sj_puts(&q, ",\"description\":");
    sj_put_string(&q, description);
    sj_puts(&q, ",\"palette\":");
    sj_put_string(&q, pack_palette(studio->project.story));
    sj_printf(&q, ",\"size\":[%d,%d]", piece->w > 0 ? piece->w : 1, piece->h > 0 ? piece->h : 1);
    char *rules = piece->data ? sj_get(piece->data, "rules") : NULL;
    if (rules && strcmp(rules, "[]")) {
        sj_puts(&q, ",\"rules\":[");
        for (int k = 0;; ++k) {
            char path[16];
            snprintf(path, sizeof path, "%d", k);
            char *rule = sj_get(rules, path);
            if (!rule) break;
            char *kept = rule_for_pack(rule);
            if (k) sj_puts(&q, ",");
            sj_puts(&q, kept ? kept : rule);
            free(kept);
            free(rule);
        }
        sj_puts(&q, "]");
    }
    free(rules);
    char *hidden = piece->data ? sj_get(piece->data, "hidden") : NULL;
    if (hidden && strcmp(hidden, "[]")) { sj_puts(&q, ",\"hidden\":"); sj_puts(&q, hidden); }
    free(hidden);
    sj_puts(&q, "}");
    char *request = sj_take(&q);
    ArgandJsonWriter *writer = NULL;
    char *component = NULL;
    if (request && studio->scene && argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK &&
        argand_scene_make_component(studio->scene, (ArgandByteView){request, strlen(request)}, writer) == ARGAND_RESULT_OK) {
        const ArgandByteView view = argand_json_writer_view(writer);
        component = malloc(view.count + 1);
        if (component) { memcpy(component, view.data, view.count); component[view.count] = 0; }
    } else snprintf(message, capacity, "%s could not be made into a component: %s", piece->id, studio->scene ? argand_scene_error(studio->scene) : "there is no stage");
    argand_json_writer_destroy(writer);
    free(request);
    if (!component) return false;
    /* Into the pack of the person's own: replace a component of that name, or add it. */
    const char *current = pack_document(USER_PACK);
    SjBuffer doc = {0};
    sj_printf(&doc, "{\"format\":\"argand.pack.v1\",\"name\":\"%s\",\"title\":\"My components\",\"version\":\"1\","
                    "\"description\":\"Components saved from the Studio.\",\"components\":[\n", USER_PACK);
    int kept = 0;
    for (int k = 0; current; ++k) {
        char path[32], other[64];
        snprintf(path, sizeof path, "components.%d", k);
        char *existing = sj_get(current, path);
        if (!existing) break;
        text_at(existing, "name", other, sizeof other);
        if (strcmp(other, name)) { if (kept++) sj_puts(&doc, ",\n"); sj_puts(&doc, existing); }
        free(existing);
    }
    if (kept) sj_puts(&doc, ",\n");
    sj_puts(&doc, component);
    sj_puts(&doc, "\n]}\n");
    free(component);
    char *text = sj_take(&doc);
    if (!text) return false;
    load_error[0] = 0;
    if (!add_pack(text, true)) {
        snprintf(message, capacity, "%s could not be saved as a component: %s", piece->id, load_error);
        free(text);
        return false;
    }
    index_packs();
    char directory[700], path[700];
    snprintf(directory, sizeof directory, "%s/packs", library_path());
    user_pack_path(path, sizeof path);
    bool made = true;
    for (char *p = directory + 1; made && *p; ++p)
        if (*p == '/') {
            *p = 0;
            made = !mkdir(directory, 0777) || errno == EEXIST;
            *p = '/';
        }
    made = made && (!mkdir(directory, 0777) || errno == EEXIST);
    const bool ok = made && write_file(path, text);
    free(text);
    if (!ok) { snprintf(message, capacity, "%s is a component for now, but %s could not be written.", piece->id, path); return false; }
    snprintf(message, capacity, "%s saved as %s/%s in %s.", piece->id, USER_PACK, name, path);
    return true;
}

/* ---- the live preview --------------------------------------------------- */

static ArgandScene *preview;
static int preview_item = -1, preview_story = -1;
static ArgandTimeUs preview_from;
static char preview_error[200];

static void preview_drop(void)
{
    if (preview) argand_scene_destroy(preview);
    preview = NULL;
    preview_item = -1;
}

/* The focused component placed by the scene's own place op, in a scene of its own, at the time since it was shown. */
const ArgandFrame *pack_preview(int index, int story, ArgandTimeUs now, char *why, size_t capacity)
{
    const PackItem *item = pack_item(index);
    if (!item) return NULL;
    const double loop = item->at * 2 > 6.0 ? item->at * 2 : 6.0;
    if (preview && (preview_item != index || preview_story != story || (double)(now - preview_from) / 1e6 > loop)) preview_drop();
    if (!preview) {
        preview_error[0] = 0;
        preview_item = index;
        preview_story = story;
        preview_from = now;
        if (argand_scene_create(NULL, NULL, &preview) != ARGAND_RESULT_OK) return NULL;
        argand_scene_register_stock(preview);
        argand_scene_register_graph(preview);
        argand_scene_register_spatial(preview);
        argand_scene_register_simulation(preview);
        const char *text = pack_document(item->pack);
        const AkStory *s = ak_story(story);
        char command[400];
        snprintf(command, sizeof command,
                 "[{\"op\":\"panel\",\"id\":\"screen\",\"fill\":\"#%02x%02x%02x\"},"
                 "{\"op\":\"place\",\"pack\":\"%s\",\"component\":\"%s\",\"id\":\"preview\",\"parent\":\"screen\",\"palette\":\"%s\"}]",
                 s->ink.red, s->ink.green, s->ink.blue, item->pack, item->name, pack_palette(story));
        if (!text || argand_scene_register_pack(preview, (ArgandByteView){text, strlen(text)}) != ARGAND_RESULT_OK ||
            argand_scene_command(preview, (ArgandByteView){command, strlen(command)}) != ARGAND_RESULT_OK)
            snprintf(preview_error, sizeof preview_error, "%s", argand_scene_error(preview));
    }
    if (preview_error[0]) { snprintf(why, capacity, "%s", preview_error); return NULL; }
    const ArgandTimeUs at = now > preview_from ? now - preview_from : 0;
    if (argand_scene_advance(preview, at, ak_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) != ARGAND_RESULT_OK) {
        snprintf(why, capacity, "%s", argand_scene_error(preview));
        return NULL;
    }
    const ArgandFrame *frame = NULL;
    if (ak_scene_render(preview, (ArgandCellSize){(uint32_t)item->pw, (uint32_t)item->ph}, &frame) != ARGAND_RESULT_OK) {
        snprintf(why, capacity, "the preview could not be drawn");
        return NULL;
    }
    return frame;
}

void packs_free(void)
{
    preview_drop();
    for (int k = 0; k < pack_count; ++k) free(held[k].text);
    free(held);
    free(items);
    held = NULL;
    items = NULL;
    pack_count = pack_capacity = item_count = item_capacity = left_out = 0;
    if (registry) argand_scene_destroy(registry);
    registry = NULL;
}
