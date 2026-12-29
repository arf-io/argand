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
#include <dirent.h>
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

/* Counts every new index of the packs: what is worked out from them is worked out again. */
static int generation;
int pack_generation(void) { return generation; }

static void index_packs(void)
{
    item_count = 0;
    ++generation;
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

static void given_forget(void);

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
    given_forget();      /* what a placed piece's component gives may have changed */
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

/* A pack that could not be taken is named: on the packs sheet, and where Argand Stage was started. */
static void pack_missed(const char *which)
{
    char why[sizeof load_error];
    ++left_out;
    snprintf(why, sizeof why, "%s", load_error);
    snprintf(load_error, sizeof load_error, "%.100s: %.120s", which, why);
    fprintf(stderr, "argand-stage: %s\n", load_error);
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
            pack_missed(which[0] ? which : "a pack of Argand Stage");
        }
    char path[700];
    user_pack_path(path, sizeof path);
    char *mine = read_file(path);
    if (mine && !add_pack(mine, true)) {
        pack_missed("your own pack, my-components.json");
        fprintf(stderr, "argand-stage: it is %s\n", path);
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

/* What registry expands a request to; malloc'd, or NULL with why. */
static char *expanded_from(const char *request, char *why, size_t capacity)
{
    ArgandJsonWriter *writer = NULL;
    char *out = NULL;
    if (request && argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK) {
        if (argand_scene_expand(registry, (ArgandByteView){request, strlen(request)}, writer) == ARGAND_RESULT_OK) {
            const ArgandByteView view = argand_json_writer_view(writer);
            out = malloc(view.count + 1);
            if (out) { memcpy(out, view.data, view.count); out[view.count] = 0; }
        } else snprintf(why, capacity, "%s", argand_scene_error(registry));
    }
    argand_json_writer_destroy(writer);
    return out;
}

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
    char *out = expanded_from(text, why, capacity);
    free(text);
    return out;
}

/* A rule as Argand Stage keeps it: its value as text, as the rule editor writes it. */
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
    pack_tie(piece, item->pack, item->name);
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
                       placing.beneath ? " beneath the other pieces," : "", item->pack_title, argand_kit_story(studio->project.story)->name);
    return true;
}

/* ---- placed components that follow their component --------------------- */

/* The component of that name, as the document of a pack Argand Stage holds has it; malloc'd, or NULL. */
static char *component_text(const char *pack, const char *component)
{
    const char *doc = pack_document(pack);
    for (int k = 0; doc; ++k) {
        char path[32], name[64];
        snprintf(path, sizeof path, "components.%d", k);
        char *one = sj_get(doc, path);
        if (!one) break;
        text_at(one, "name", name, sizeof name);
        if (!strcmp(name, component)) return one;
        free(one);
    }
    return NULL;
}

/* The chain of a component as it is now: its entry, then the entries of the person's own components it is made from,
 * nearest first (a shipped base ends it: those change only with Argand). At most count; how many were found. */
enum { CHAIN_MOST = 16 };
static int chain_now(const char *pack, const char *component, char **levels, int count)
{
    int n = 0;
    char at_pack[64], at[64];
    snprintf(at_pack, sizeof at_pack, "%s", pack);
    snprintf(at, sizeof at, "%s", component);
    while (n < count) {
        char *entry = component_text(at_pack, at);
        if (!entry) break;
        levels[n++] = entry;
        char *base = sj_get(entry, "base");
        char base_pack[64] = "";
        if (base) {
            text_at(base, "pack", base_pack, sizeof base_pack);
            text_at(base, "component", at, sizeof at);
            free(base);
        }
        if (!base || !at[0]) break;
        if (base_pack[0]) snprintf(at_pack, sizeof at_pack, "%s", base_pack);
        if (strcmp(at_pack, USER_PACK)) break;
    }
    return n;
}

bool pack_chain_end(int index, char *pack, size_t pack_capacity, char *component, size_t component_capacity)
{
    const PackItem *item = pack_item(index);
    if (!item) return false;
    char at_pack[64], at[64];
    snprintf(at_pack, sizeof at_pack, "%s", item->pack);
    snprintf(at, sizeof at, "%s", item->name);
    for (int n = 0; n < CHAIN_MOST; ++n) {
        if (strcmp(at_pack, USER_PACK)) {
            snprintf(pack, pack_capacity, "%s", at_pack);
            snprintf(component, component_capacity, "%s", at);
            return n > 0;
        }
        char *entry = component_text(at_pack, at), *base = entry ? sj_get(entry, "base") : NULL;
        free(entry);
        if (!base) return false;
        char base_pack[64] = "";
        text_at(base, "pack", base_pack, sizeof base_pack);
        text_at(base, "component", at, sizeof at);
        free(base);
        if (!at[0]) return false;
        if (base_pack[0]) snprintf(at_pack, sizeof at_pack, "%s", base_pack);
    }
    return false;
}

void pack_tie(Piece *piece, const char *pack, const char *component)
{
    char *levels[CHAIN_MOST];
    const int n = chain_now(pack, component, levels, CHAIN_MOST);
    if (!n) return;
    SjBuffer tied = {0};
    sj_puts(&tied, "{\"pack\":");
    sj_put_string(&tied, pack);
    sj_puts(&tied, ",\"component\":");
    sj_put_string(&tied, component);
    sj_puts(&tied, ",\"was\":");
    sj_puts(&tied, levels[0]);
    /* The person's own components it is made from, as they were: a change to one reaches it too. */
    if (n > 1) {
        sj_puts(&tied, ",\"bases\":[");
        for (int k = 1; k < n; ++k) { if (k > 1) sj_puts(&tied, ","); sj_puts(&tied, levels[k]); }
        sj_puts(&tied, "]");
    }
    sj_puts(&tied, "}");
    for (int k = 0; k < n; ++k) free(levels[k]);
    free(piece->placed);
    piece->placed = sj_take(&tied);
}

/* Whether a tied piece's component, or one of the person's own it is made from, has changed since the piece took it;
 * missing: its component is not in the packs. A screen saved before bases were kept compares its component alone. */
static bool chain_changed(const Piece *piece, bool *missing)
{
    char pack[64], component[64];
    *missing = false;
    if (!pack_tied(piece, pack, sizeof pack, component, sizeof component)) return false;
    char *levels[CHAIN_MOST];
    const int n = chain_now(pack, component, levels, CHAIN_MOST);
    if (!n) { *missing = true; return false; }
    char *was = sj_get(piece->placed, "was"), *bases = sj_get(piece->placed, "bases");
    bool changed = !was || strcmp(levels[0], was);
    for (int k = 1; !changed && bases && k <= CHAIN_MOST; ++k) {
        char path[16];
        snprintf(path, sizeof path, "%d", k - 1);
        char *then = sj_get(bases, path);
        changed = (k < n) != (then != NULL) || (then && strcmp(then, levels[k]));
        const bool end = !then;
        free(then);
        if (end) break;
    }
    free(was);
    free(bases);
    for (int k = 0; k < n; ++k) free(levels[k]);
    return changed;
}

bool pack_tied(const Piece *piece, char *pack, size_t pack_capacity, char *component, size_t component_capacity)
{
    if (!piece->placed) return false;
    text_at(piece->placed, "pack", pack, pack_capacity);
    text_at(piece->placed, "component", component, component_capacity);
    return pack[0] && component[0];
}

/* What a scene's make_component writes for a request; malloc'd, or NULL with why. */
static char *made_from(ArgandScene *scene, const char *request, char *why, size_t capacity)
{
    ArgandJsonWriter *writer = NULL;
    char *out = NULL;
    if (request && argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK) {
        if (argand_scene_make_component(scene, (ArgandByteView){request, strlen(request)}, writer) == ARGAND_RESULT_OK) {
            const ArgandByteView view = argand_json_writer_view(writer);
            out = malloc(view.count + 1);
            if (out) { memcpy(out, view.data, view.count); out[view.count] = 0; }
        } else snprintf(why, capacity, "%s", argand_scene_error(scene));
    }
    argand_json_writer_destroy(writer);
    return out;
}

/* Packs that live only while a piece follows its component: the component as it was, in the stage's scene, and the
 * piece's own changes made from the component as it is, in the registry. */
#define FOLLOW_WAS "argand-stage-was"
#define FOLLOW_OWN "argand-stage-own"

/* The chain a piece took, as it was, into the stage's scene as the pack FOLLOW_WAS: its component under its own name,
 * made from the person's own bases as they were (named "level-1", "level-2"...), the last of them from its base as it
 * is now. A component's base without a pack is in the pack of the component. */
static bool put_was(ArgandScene *scene, const Piece *piece, const char *pack, const char *component, char *why, size_t capacity)
{
    char *levels[CHAIN_MOST], *bases = sj_get(piece->placed, "bases");
    int n = 0;
    levels[n++] = sj_get(piece->placed, "was");
    for (; bases && n < CHAIN_MOST; ++n) {
        char path[16];
        snprintf(path, sizeof path, "%d", n - 1);
        if (!(levels[n] = sj_get(bases, path))) break;
    }
    free(bases);
    (void)argand_scene_unregister_pack(scene, FOLLOW_WAS);
    bool ok = levels[0] != NULL;
    /* The deepest first, so that each is put with its base there (one put earlier waits for its base anyway). */
    for (int k = n - 1; ok && k >= 0; --k) {
        char name[32], base[200], *renamed = NULL, *rebased = NULL;
        snprintf(name, sizeof name, "level-%d", k);
        char *quoted = sj_quote(k ? name : component);
        renamed = quoted ? sj_set(levels[k], "name", quoted) : NULL;
        free(quoted);
        char base_pack[64] = "", base_name[64] = "";
        char *had = renamed ? sj_get(renamed, "base") : NULL;
        if (had) {
            text_at(had, "pack", base_pack, sizeof base_pack);
            text_at(had, "component", base_name, sizeof base_name);
            free(had);
            if (k + 1 < n) snprintf(base, sizeof base, "{\"pack\":\"" FOLLOW_WAS "\",\"component\":\"level-%d\"}", k + 1);
            else {
                SjBuffer b = {0};
                sj_puts(&b, "{\"pack\":");
                sj_put_string(&b, base_pack[0] ? base_pack : k ? USER_PACK : pack);
                sj_puts(&b, ",\"component\":");
                sj_put_string(&b, base_name);
                sj_puts(&b, "}");
                char *made = sj_take(&b);
                snprintf(base, sizeof base, "%s", made ? made : "null");
                free(made);
            }
            rebased = sj_set(renamed, "base", base);
        }
        const char *entry = rebased ? rebased : renamed;
        ok = entry && argand_scene_pack_put(scene, FOLLOW_WAS, (ArgandByteView){entry, strlen(entry)}) == ARGAND_RESULT_OK;
        if (!ok) snprintf(why, capacity, "%s: %s", piece->id, entry ? argand_scene_error(scene) : "out of memory");
        free(renamed);
        free(rebased);
    }
    for (int k = 0; k < n; ++k) free(levels[k]);
    if (!ok) (void)argand_scene_unregister_pack(scene, FOLLOW_WAS);
    return ok;
}

/* Take a piece's component again with the changes the person made to the piece: true when the piece changed. */
static bool follow(Studio *studio, Piece *piece, char *why, size_t capacity)
{
    char pack[64], component[64];
    if (!pack_tied(piece, pack, sizeof pack, component, sizeof component) || !studio->scene) return false;
    bool missing = false;
    const bool due = chain_changed(piece, &missing);
    char *now = NULL, *was = NULL, *own = NULL, *expanded = NULL;
    bool changed = false;
    if (missing) snprintf(why, capacity, "%s keeps what it has: %s/%s is not in the packs", piece->id, pack, component);
    if (!due) goto done;   /* nothing to take */
    now = component_text(pack, component);
    was = sj_get(piece->placed, "was");
    if (!now || !was) goto done;
    const char *palette = pack_palette(studio->project.story);
    /* The piece's own changes: a component made from it, with what the component was as its base. */
    SjBuffer request = {0};
    sj_puts(&request, "{\"element\":");
    sj_put_string(&request, piece->id);
    sj_puts(&request, ",\"name\":");
    sj_put_string(&request, component);
    sj_puts(&request, ",\"palette\":");
    sj_put_string(&request, palette);
    sj_printf(&request, ",\"size\":[%d,%d],\"base\":{\"pack\":\"" FOLLOW_WAS "\",\"component\":", piece->w > 0 ? piece->w : 1, piece->h > 0 ? piece->h : 1);
    sj_put_string(&request, component);
    sj_puts(&request, "}}");
    char *text = sj_take(&request);
    if (put_was(studio->scene, piece, pack, component, why, capacity)) {
        own = made_from(studio->scene, text, why, capacity);
        (void)argand_scene_unregister_pack(studio->scene, FOLLOW_WAS);
    }
    free(text);
    if (!own) goto done;
    /* The same changes over the component as it is now, expanded under the piece's id. */
    char base[200];
    snprintf(base, sizeof base, "{\"pack\":\"%s\",\"component\":\"%s\"}", pack, component);
    char *rebased = sj_set(own, "base", base);
    if (rebased && argand_scene_pack_put(registry, FOLLOW_OWN, (ArgandByteView){rebased, strlen(rebased)}) == ARGAND_RESULT_OK) {
        SjBuffer place = {0};
        sj_puts(&place, "{\"pack\":\"" FOLLOW_OWN "\",\"component\":");
        sj_put_string(&place, component);
        sj_puts(&place, ",\"palette\":");
        sj_put_string(&place, palette);
        sj_puts(&place, ",\"id\":");
        sj_put_string(&place, piece->id);
        sj_puts(&place, "}");
        char *asked = sj_take(&place);
        expanded = expanded_from(asked, why, capacity);
        free(asked);
        (void)argand_scene_pack_remove(registry, FOLLOW_OWN, component);
    } else if (rebased) snprintf(why, capacity, "%s: %s", piece->id, argand_scene_error(registry));
    free(rebased);
    if (!expanded) goto done;
    /* Its rules, its hidden parts and its live data are the person's: they stay as they are. */
    char *data = piece->data;
    piece->data = NULL;
    changed = pack_fill_piece(piece, expanded);
    free(piece->data);
    piece->data = data;
    if (changed) pack_tie(piece, pack, component);
    else snprintf(why, capacity, "%s: %s/%s has more parts than a piece holds", piece->id, pack, component);
done:
    free(now); free(was); free(own); free(expanded);
    return changed;
}

/* ---- who set each value of a placed component --------------------------- */

/* What the component a piece follows gives it at its defaults, expanded with the origins of each value, for one piece
 * at a time: worked out again for another piece, a new tie (a new record) or another palette. Titles of the levels of
 * its chain are kept as they are asked for. */
enum { GIVEN_TITLES = 8 };
static struct {
    const char *placed;
    uint64_t hash;              /* of the record: one freed and another made at the same place is told apart */
    char id[48], palette[40], pack[64], component[64];
    ArgandJson *json;
    uint32_t commands, origins;
    char title[96], base[96];
    char label[GIVEN_TITLES][130], named[GIVEN_TITLES][96];
    int titles;
} given;

static void given_forget(void)
{
    argand_json_destroy(given.json);
    memset(&given, 0, sizeof given);
}

static uint64_t text_hash(const char *text)
{
    uint64_t h = 1469598103934665603ull;
    for (; *text; ++text) h = (h ^ (unsigned char)*text) * 1099511628211ull;
    return h;
}

/* The title of a component, or its name where it has none; "" where no pack holds it. */
static void component_title(const char *pack, const char *component, char *out, size_t capacity)
{
    out[0] = 0;
    char *text = component_text(pack, component);
    if (!text) return;
    text_at(text, "title", out, capacity);
    if (!out[0]) snprintf(out, capacity, "%s", component);
    free(text);
}

static bool given_for(const Studio *studio, const Piece *piece)
{
    char pack[64], component[64];
    if (!pack_tied(piece, pack, sizeof pack, component, sizeof component) || !registry) return false;
    const char *palette = pack_palette(studio->project.story);
    const uint64_t hash = text_hash(piece->placed);
    if (given.json && given.placed == piece->placed && given.hash == hash && !strcmp(given.id, piece->id) &&
        !strcmp(given.palette, palette) && !strcmp(given.pack, pack) && !strcmp(given.component, component)) return true;
    given_forget();
    SjBuffer request = {0};
    sj_puts(&request, "{\"pack\":");
    sj_put_string(&request, pack);
    sj_puts(&request, ",\"component\":");
    sj_put_string(&request, component);
    sj_puts(&request, ",\"palette\":");
    sj_put_string(&request, palette);
    sj_puts(&request, ",\"id\":");
    sj_put_string(&request, piece->id);
    sj_puts(&request, ",\"origins\":true}");
    char *text = sj_take(&request), why[300];
    char *expanded = text ? expanded_from(text, why, sizeof why) : NULL;
    free(text);
    if (!expanded || argand_json_parse(NULL, (ArgandByteView){expanded, strlen(expanded)}, &sj_limits, &given.json, NULL) != ARGAND_RESULT_OK) {
        free(expanded);
        given_forget();
        return false;
    }
    free(expanded);
    given.placed = piece->placed;
    given.hash = hash;
    snprintf(given.id, sizeof given.id, "%s", piece->id);
    snprintf(given.palette, sizeof given.palette, "%s", palette);
    snprintf(given.pack, sizeof given.pack, "%s", pack);
    snprintf(given.component, sizeof given.component, "%s", component);
    given.commands = argand_json_field(given.json, 0, "commands");
    given.origins = argand_json_field(given.json, 0, "origins");
    component_title(pack, component, given.title, sizeof given.title);
    char *was = component_text(pack, component), *base = was ? sj_get(was, "base") : NULL;
    if (base) {
        char base_pack[64], base_name[64];
        text_at(base, "pack", base_pack, sizeof base_pack);
        text_at(base, "component", base_name, sizeof base_name);
        component_title(base_pack[0] ? base_pack : pack, base_name, given.base, sizeof given.base);
    }
    free(was);
    free(base);
    return true;
}

/* The title of a level of the chain, "pack/component" as origins name it. */
static const char *given_title(const char *label)
{
    for (int k = 0; k < given.titles; ++k)
        if (!strcmp(given.label[k], label)) return given.named[k];
    const int k = given.titles < GIVEN_TITLES ? given.titles++ : GIVEN_TITLES - 1;
    snprintf(given.label[k], sizeof given.label[k], "%s", label);
    char pack[64];
    const size_t n = strcspn(label, "/");
    snprintf(pack, sizeof pack, "%.*s", (int)(n < sizeof pack ? n : sizeof pack - 1), label);
    component_title(pack, label[n] ? label + n + 1 : "", given.named[k], sizeof given.named[k]);
    if (!given.named[k][0]) snprintf(given.named[k], sizeof given.named[k], "%s", label);
    return given.named[k];
}

/* The node at a dotted path (members, and list items by number) under node, or ARGAND_JSON_NONE. */
static uint32_t node_at(const ArgandJson *json, uint32_t node, const char *path)
{
    char name[112];
    while (node != ARGAND_JSON_NONE && *path) {
        const size_t n = strcspn(path, ".");
        if (n >= sizeof name) return ARGAND_JSON_NONE;
        memcpy(name, path, n);
        name[n] = 0;
        path += n + (path[n] == '.');
        const ArgandJsonToken *token = argand_json_token(json, node);
        if (token && token->type == ARGAND_JSON_OBJECT) { node = argand_json_field(json, node, name); continue; }
        char *end = NULL;
        const long k = strtol(name, &end, 10);
        if (!token || token->type != ARGAND_JSON_ARRAY || !name[0] || *end || k < 0) return ARGAND_JSON_NONE;
        const uint32_t list = node;
        node = argand_json_first(json, list);
        for (long i = 0; i < k && node != ARGAND_JSON_NONE; ++i) node = argand_json_after(json, list, node);
    }
    return node;
}

/* The command of the expansion with that id, or ARGAND_JSON_NONE. */
static uint32_t given_command(const char *id)
{
    for (uint32_t c = argand_json_first(given.json, given.commands); c != ARGAND_JSON_NONE; c = argand_json_after(given.json, given.commands, c))
        if (argand_json_string_equal(given.json, argand_json_field(given.json, c, "id"), id)) return c;
    return ARGAND_JSON_NONE;
}

/* Who in the chain set a field of a part: its leaf, or for a group the first leaf inside it; NULL for nobody. */
static const char *given_origin(const char *part, const char *path)
{
    const uint32_t of = argand_json_field(given.json, given.origins, part);
    const uint32_t leaf = argand_json_field(given.json, of, path);
    char label[130];
    if (leaf != ARGAND_JSON_NONE) return argand_json_string(given.json, leaf, label, sizeof label, NULL) ? NULL : given_title(label);
    const size_t n = strlen(path);
    for (uint32_t key = argand_json_first(given.json, of); key != ARGAND_JSON_NONE; key = argand_json_after(given.json, of, key)) {
        const ArgandByteView span = argand_json_span(given.json, key);
        /* The key's text between its quotes: a field path is of the alphabet of names, so it holds no escape. */
        if (span.count >= n + 3 && !memcmp(span.data + 1, path, n) && span.data[n + 1] == '.')
            return argand_json_string(given.json, key + 1, label, sizeof label, NULL) ? NULL : given_title(label);
    }
    return NULL;
}

PackOrigin pack_origin(const Studio *studio, const Piece *piece, const char *part, const char *path, const char *value,
                       char *who, size_t capacity, char **given_value)
{
    if (who && capacity) who[0] = 0;
    if (given_value) *given_value = NULL;
    if (!piece->placed || !given_for(studio, piece)) return PACK_ORIGIN_NONE;
    const uint32_t command = given_command(part);
    const uint32_t node = command != ARGAND_JSON_NONE ? node_at(given.json, command, path) : ARGAND_JSON_NONE;
    const char *from = node != ARGAND_JSON_NONE ? given_origin(part, path) : NULL;
    if (from && who) snprintf(who, capacity, "%s", from);
    if (node != ARGAND_JSON_NONE && given_value) {
        const ArgandByteView span = argand_json_span(given.json, node);
        *given_value = malloc(span.count + 1);
        if (*given_value) { memcpy(*given_value, span.data, span.count); (*given_value)[span.count] = 0; }
    }
    bool same = !value && node == ARGAND_JSON_NONE;
    if (value && node != ARGAND_JSON_NONE) {
        ArgandJson *mine = NULL;
        if (argand_json_parse(NULL, (ArgandByteView){value, strlen(value)}, &sj_limits, &mine, NULL) == ARGAND_RESULT_OK)
            same = argand_json_equal(mine, 0, given.json, node);
        argand_json_destroy(mine);
    }
    return !same ? PACK_ORIGIN_HERE : from ? PACK_ORIGIN_BASE : PACK_ORIGIN_STOCK;
}

bool pack_made_from(const Studio *studio, const Piece *piece, char *title, size_t title_capacity, char *base, size_t base_capacity)
{
    title[0] = base[0] = 0;
    if (!piece->placed || !given_for(studio, piece)) return false;
    snprintf(title, title_capacity, "%s", given.title);
    snprintf(base, base_capacity, "%s", given.base);
    return true;
}

typedef struct Following { int followed, kept; char why[300]; } Following;

static void apply_follow(Studio *studio, void *context)
{
    Following *following = context;
    for (int i = 0; i < studio->project.count; ++i) {
        Piece *piece = &studio->project.pieces[i];
        if (!piece->placed) continue;
        char why[300] = "";
        if (follow(studio, piece, why, sizeof why)) ++following->followed;
        else if (why[0]) { ++following->kept; if (!following->why[0]) snprintf(following->why, sizeof following->why, "%s", why); }
    }
}

int pack_follow(Studio *studio)
{
    /* Only a component that is here and has changed changes the screen; one whose pack is gone is said, and the
     * piece keeps what it has. */
    int changed = 0, missing = 0;
    char gone[200] = "";
    for (int i = 0; i < studio->project.count; ++i) {
        char pack[64], component[64];
        if (!pack_tied(&studio->project.pieces[i], pack, sizeof pack, component, sizeof component)) continue;
        bool gone_here = false;
        if (chain_changed(&studio->project.pieces[i], &gone_here)) ++changed;
        else if (gone_here && !missing++) snprintf(gone, sizeof gone, "%s/%s", pack, component);
    }
    if (missing && !changed)
        studio_status(studio, true, "%d placed component%s keep%s what %s: %s is not in the packs", missing, missing == 1 ? "" : "s",
                      missing == 1 ? "s" : "", missing == 1 ? "it has" : "they have", gone);
    if (!changed) return 0;
    /* What a piece changed is worked out in the stage's scene, against the bases of its chain. */
    if (studio->scene) packs_register(studio->scene);
    Following following = {0};
    if (!stage_try(studio, apply_follow, &following, "following the components")) return 0;
    if (following.followed && following.kept)
        studio_status(studio, true, "%d placed component%s took their components' changes; %s", following.followed, following.followed == 1 ? "" : "s", following.why);
    else if (following.followed)
        studio_status(studio, false, "%d placed component%s took their components' changes, with what you changed on them.", following.followed,
                      following.followed == 1 ? "" : "s");
    else if (following.kept) studio_status(studio, true, "%s", following.why);
    return following.followed;
}

bool pack_take_apart(Studio *studio, char *message, size_t capacity)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) { snprintf(message, capacity, "Select a placed component to take it apart."); return false; }
    Piece *piece = &studio->project.pieces[studio->selected];
    char pack[64], component[64];
    if (!pack_tied(piece, pack, sizeof pack, component, sizeof component)) {
        snprintf(message, capacity, "%s is ordinary pieces already: it follows no component.", piece->id);
        return false;
    }
    free(piece->placed);
    piece->placed = NULL;
    edit_record(studio);
    snprintf(message, capacity, "%s is ordinary pieces now: it no longer follows %s/%s. Ctrl+Z ties it again.", piece->id, pack, component);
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

/* The name a component saved from a piece is given: its id in the alphabet of names. */
static void name_of_piece(const Piece *piece, char *name, size_t capacity)
{
    snprintf(name, capacity, "%s", piece->id);
    for (char *p = name; *p; ++p) {
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
        else if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))) *p = '-';
    }
}

/* The person's pack, written to the library. */
static bool store_user_pack(const char *text, char *path, size_t capacity)
{
    char directory[700];
    snprintf(directory, sizeof directory, "%s/packs", library_path());
    user_pack_path(path, capacity);
    bool made = true;
    for (char *p = directory + 1; made && *p; ++p)
        if (*p == '/') {
            *p = 0;
            made = !mkdir(directory, 0777) || errno == EEXIST;
            *p = '/';
        }
    made = made && (!mkdir(directory, 0777) || errno == EEXIST);
    return made && write_file(path, text);
}

static bool save_as(Studio *studio, const char *name, int *followed, char *message, size_t capacity);

bool pack_save_selection(Studio *studio, char *message, size_t capacity)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) { snprintf(message, capacity, "Select a piece to save it as a component."); return false; }
    packs_load();
    char name[64];
    name_of_piece(&studio->project.pieces[studio->selected], name, sizeof name);
    return save_as(studio, name, NULL, message, capacity);
}

/* The selected piece saved as the component of that name in the person's pack, in place of one of that name. */
static bool save_as(Studio *studio, const char *name, int *followed_out, char *message, size_t capacity)
{
    const Piece *piece = &studio->project.pieces[studio->selected];
    /* The library makes it from the stage, where the piece is an element with its parts inside it. */
    SjBuffer q = {0};
    sj_puts(&q, "{\"element\":");
    sj_put_string(&q, piece->id);
    sj_puts(&q, ",\"name\":");
    sj_put_string(&q, name);
    /* Saved in place of one of that name, it keeps that one's title and description. */
    char title[160] = "", description[200] = "";
    char *existing = component_text(USER_PACK, name);
    if (existing) {
        text_at(existing, "title", title, sizeof title);
        text_at(existing, "description", description, sizeof description);
        free(existing);
    }
    if (!title[0]) snprintf(title, sizeof title, "%s from %s", piece->id, studio->project.name);
    sj_puts(&q, ",\"title\":");
    sj_put_string(&q, title);
    if (!description[0]) snprintf(description, sizeof description, "A %s saved from Argand Stage, with its parts and rules.", piece->op);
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
    /* Placed from a component, it is made from that one and says only what differs. Saved as the very component it
     * follows, it keeps that one's own base, if it has one. */
    char tied_pack[64], tied[64];
    bool based = false;
    if (pack_tied(piece, tied_pack, sizeof tied_pack, tied, sizeof tied)) {
        char *base = NULL;
        if (strcmp(tied_pack, USER_PACK) || strcmp(tied, name)) {
            SjBuffer b = {0};
            sj_puts(&b, "{\"pack\":");
            sj_put_string(&b, tied_pack);
            sj_puts(&b, ",\"component\":");
            sj_put_string(&b, tied);
            sj_puts(&b, "}");
            base = sj_take(&b);
        } else {
            char *itself = component_text(USER_PACK, name);
            base = itself ? sj_get(itself, "base") : NULL;
            free(itself);
        }
        if (base) { sj_puts(&q, ",\"base\":"); sj_puts(&q, base); based = true; }
        free(base);
    }
    sj_puts(&q, "}");
    /* The base is worked out in the stage's scene, which places nothing from packs and so holds none: register them
     * there first (a pack of the same name is replaced). */
    if (based && studio->scene) packs_register(studio->scene);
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
    /* Format 2, since a component made from another says only what differs; format 1's components read the same. */
    sj_printf(&doc, "{\"format\":\"argand.pack.v2\",\"name\":\"%s\",\"title\":\"My components\",\"version\":\"1\","
                    "\"description\":\"Components saved from Argand Stage.\",\"components\":[\n", USER_PACK);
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
    char path[700];
    const bool ok = store_user_pack(text, path, sizeof path);
    free(text);
    if (!ok) { snprintf(message, capacity, "%s is a component for now, but %s could not be written.", piece->id, path); return false; }
    /* The piece is that component now, and every other piece placed from it takes the change. */
    pack_tie(&studio->project.pieces[studio->selected], USER_PACK, name);
    edit_record(studio);
    const int followed = pack_follow(studio);
    if (followed_out) *followed_out = followed;
    /* What happened first and where it was written last, so a long path is what a narrow line cuts. */
    char also[120] = "";
    if (followed) snprintf(also, sizeof also, " %d placed from it took the change.", followed);
    snprintf(message, capacity, "%s saved as %s/%s.%s It is in %s.", studio->project.pieces[studio->selected].id, USER_PACK, name, also, path);
    return true;
}

/* ---- the desk's buttons of a placed component -------------------------- */

bool pack_own(const Piece *piece)
{
    char pack[64], component[64];
    return pack_tied(piece, pack, sizeof pack, component, sizeof component) && !strcmp(pack, USER_PACK);
}

bool pack_keep_selection(Studio *studio, char *message, size_t capacity)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) { snprintf(message, capacity, "Select a piece to keep it as a component."); return false; }
    packs_load();
    /* A new one: named after the piece, and never in place of one the person has. */
    char name[64], tried[80];
    name_of_piece(&studio->project.pieces[studio->selected], name, sizeof name);
    snprintf(tried, sizeof tried, "%s", name);
    for (int k = 2; k < 1000; ++k) {
        char *taken = component_text(USER_PACK, tried);
        if (!taken) break;
        free(taken);
        snprintf(tried, sizeof tried, "%.56s-%d", name, k);
    }
    return save_as(studio, tried, NULL, message, capacity);
}

/* How many screens of the library other than this one hold a piece placed from that component. */
static int screens_placed_from(const char *pack, const char *component, const char *here)
{
    DIR *dir = opendir(library_path());
    if (!dir) return 0;
    int screens = 0;
    for (struct dirent *entry; (entry = readdir(dir));) {
        const size_t n = strlen(entry->d_name), suffix = strlen(".argand.json");
        if (n <= suffix || strcmp(entry->d_name + n - suffix, ".argand.json") || !strcmp(entry->d_name, here)) continue;
        char path[900];
        snprintf(path, sizeof path, "%s/%s", library_path(), entry->d_name);
        char *text = read_file(path);
        ArgandJson *json = NULL;
        if (text && argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, &sj_limits, &json, NULL) == ARGAND_RESULT_OK) {
            const uint32_t elements = argand_json_field(json, 0, "elements");
            for (uint32_t e = argand_json_first(json, elements); e != ARGAND_JSON_NONE; e = argand_json_after(json, elements, e)) {
                const uint32_t placed = argand_json_field(json, e, "placed"), bases = argand_json_field(json, placed, "bases");
                bool from = argand_json_string_equal(json, argand_json_field(json, placed, "pack"), pack) &&
                            argand_json_string_equal(json, argand_json_field(json, placed, "component"), component);
                /* Or made from it: the person's own bases are kept with the piece. */
                for (uint32_t b = argand_json_first(json, bases); !from && b != ARGAND_JSON_NONE; b = argand_json_after(json, bases, b))
                    from = !strcmp(pack, USER_PACK) && argand_json_string_equal(json, argand_json_field(json, b, "name"), component);
                if (from) { ++screens; break; }
            }
        }
        argand_json_destroy(json);
        free(text);
    }
    closedir(dir);
    return screens;
}

/* Components changed from the desk, for undo: the person's pack before and after, with the state of the screen the
 * change left (history keeps states as text). Undoing from that state writes before back; redoing to it, after. */
enum { BASE_STEPS = 8 };
static struct { char *state, *before, *after; } base_steps[BASE_STEPS];
static int base_step_count;

static void base_step_add(const char *state, const char *before, const char *after)
{
    if (!state || !after) return;
    if (base_step_count == BASE_STEPS) {
        free(base_steps[0].state); free(base_steps[0].before); free(base_steps[0].after);
        memmove(&base_steps[0], &base_steps[1], (BASE_STEPS - 1) * sizeof base_steps[0]);
        --base_step_count;
    }
    base_steps[base_step_count].state = sj_dup(state);
    base_steps[base_step_count].before = before ? sj_dup(before) : NULL;
    base_steps[base_step_count].after = sj_dup(after);
    ++base_step_count;
}

bool pack_change_base(Studio *studio, char *message, size_t capacity)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) { snprintf(message, capacity, "Select a placed component to change the one it follows."); return false; }
    packs_load();
    const Piece *piece = &studio->project.pieces[studio->selected];
    char pack[64], component[64], title[96];
    if (!pack_tied(piece, pack, sizeof pack, component, sizeof component)) {
        snprintf(message, capacity, "%s follows no component: keep as a component makes it one.", piece->id);
        return false;
    }
    component_title(pack, component, title, sizeof title);
    if (strcmp(pack, USER_PACK)) {
        snprintf(message, capacity, "%s ships with Argand and stays as it is: keep as a component makes one of your own from it, "
                                    "with what is set here.", title[0] ? title : component);
        return false;
    }
    const char *doc = pack_document(USER_PACK);
    char *before = doc ? sj_dup(doc) : NULL;
    /* The component, the piece tied to it again and the others taking the change: one step of undo. */
    edits_hold(studio);
    int here = 0;
    const bool ok = save_as(studio, component, &here, message, capacity);
    edits_release(studio);
    char *state = ok ? history_text(&studio->history, 0) : NULL;
    if (ok) base_step_add(state, before, pack_document(USER_PACK));
    free(state);
    free(before);
    if (!ok) return false;
    const int screens = screens_placed_from(pack, component, studio->library_file);
    char others[160] = "";
    if (screens) snprintf(others, sizeof others, "; %d other screen%s of your library take%s it when opened", screens, screens == 1 ? "" : "s", screens == 1 ? "s" : "");
    snprintf(message, capacity, "%s changed: %d more placed here took it%s. Undo puts it back.", title[0] ? title : component, here, others);
    return true;
}

void packs_history(Studio *studio, const char *state, bool redo)
{
    (void)studio;
    for (int k = base_step_count - 1; state && k >= 0; --k) {
        if (strcmp(base_steps[k].state, state)) continue;
        const char *text = redo ? base_steps[k].after : base_steps[k].before;
        char path[700];
        if (text) {
            load_error[0] = 0;
            if (add_pack(text, true)) index_packs();
            (void)store_user_pack(text, path, sizeof path);
        }
        given_forget();
        return;
    }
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
        const ArgandKitStory *s = argand_kit_story(story);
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
    if (argand_scene_advance(preview, at, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) != ARGAND_RESULT_OK) {
        snprintf(why, capacity, "%s", argand_scene_error(preview));
        return NULL;
    }
    const ArgandFrame *frame = NULL;
    if (argand_kit_scene_render(preview, (ArgandCellSize){(uint32_t)item->pw, (uint32_t)item->ph}, &frame) != ARGAND_RESULT_OK) {
        snprintf(why, capacity, "the preview could not be drawn");
        return NULL;
    }
    return frame;
}

void packs_free(void)
{
    preview_drop();
    given_forget();
    for (int k = 0; k < base_step_count; ++k) { free(base_steps[k].state); free(base_steps[k].before); free(base_steps[k].after); }
    base_step_count = 0;
    for (int k = 0; k < pack_count; ++k) free(held[k].text);
    free(held);
    free(items);
    held = NULL;
    items = NULL;
    pack_count = pack_capacity = item_count = item_capacity = left_out = 0;
    if (registry) argand_scene_destroy(registry);
    registry = NULL;
}
