#include "scene_fields.h"

#include <argand/animation.h>
#include <argand/form.h>
#include <argand/diff_view.h>
#include <argand/lanes.h>
#include <argand/menu.h>
#include <argand/slider.h>
#include <argand/modal.h>
#include <argand/split.h>
#include <argand/tabs.h>
#include <argand/accordion.h>
#include <argand/breadcrumb.h>
#include <argand/pages.h>
#include <argand/reading.h>
#include <argand/tooltip.h>
#include <argand/table.h>

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include "argand_math.h"
#include "component_internal.h"
#include "text_effect_internal.h"

enum { STOCK_STEPS = 120, STOCK_VALUES = 64, STOCK_TRIGGERS = 32, STOCK_SCHEDULES = 32, STOCK_INTENTS = 64,
       STOCK_ELEMENTS = 4096, STOCK_ITEMS = 4096 };

/* How an element comes and goes, read by scene_shown.c. The limits are those of the stock window transition, and the times
 * those of a move between screens. */
static const ArgandSceneField move_fields[] = {
    {.name = "transition", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = WINDOW_TRANSITIONS, .fallback = NULL,
     .help = "One of the stock window transitions.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    FLD("durationUs", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 50000, 5000000, NULL, "400000", "How long it takes, in microseconds."),
    FLD("seed", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 0, 4294967295.0, NULL, "2030", "For a transition that scatters: another number, another scatter."),
    FLD("geometry", ARGAND_SCENE_CHOICE, 0, 0, 0, "native source", NULL, "ArgandWindowGeometry: the family of formulas."),
    FLD("shape", ARGAND_SCENE_CHOICE, 0, 0, 0, "rectangle rounded ellipse hexagon diamond capsule ticket squircle petal wave", NULL, "The outline it has on the way."),
    FLD("overshoot", ARGAND_SCENE_NUMBER, ARGAND_SCENE_BOUNDED, 0, 3, NULL, NULL, "Absent: 0.18."),
    FLD("bend", ARGAND_SCENE_NUMBER, ARGAND_SCENE_BOUNDED, -100, 100, NULL, NULL, "Absent: 9."),
    FLD("scatter", ARGAND_SCENE_NUMBER, ARGAND_SCENE_BOUNDED, 0, 500, NULL, NULL, "Absent: 32."),
    FLD("anchorX", ARGAND_SCENE_NUMBER, ARGAND_SCENE_BOUNDED, -10, 10, NULL, NULL, "Absent: 0.5."),
    FLD("anchorY", ARGAND_SCENE_NUMBER, ARGAND_SCENE_BOUNDED, -10, 10, NULL, NULL, "Absent: 1.15."),
    FLD("folds", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 0, 64, NULL, NULL, "Absent or zero: 6."),
};

static const ArgandSceneField common_fields[] = {
    {.name = "id", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Element identity: A-Z a-z 0-9 _ - ., as long as the scene allows (255 bytes when it says nothing). Later commands with the same id update it.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "parent", .type = ARGAND_SCENE_ELEMENT, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The element to mount inside. Absent mounts at the tree root, which holds one element.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "role", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_BOUNDED, .minimum = 0, .maximum = 63, .choices = NULL, .fallback = NULL, .help = "A free name style rules and hosts can select by.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "enabled", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = "true", .help = "Mount option: the node takes part in input.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "focusable", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Mount option. Absent selects the op's own default.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "hitTestable", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Mount option. Absent selects the op's own default.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "ownColors", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Keep the element's colors, and those of what is in it, when the scene is shown through a color map: for a swatch, whose color is what it shows. Absent selects the op's own default: true for a color picker.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "paintHook", .type = ARGAND_SCENE_CALLBACK, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = "paint-hook", .fallback = NULL,
     .help = "A registered paint hook installed on the element's node.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "tip", .type = ARGAND_SCENE_STRING, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "A tip shown beside the element when the pointer rests on it, by the nearest tooltip element it is inside.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "says", .type = ARGAND_SCENE_STRING, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "What the element is called when the screen is read as text: for a drawing, or in place of its own words. Nothing is drawn differently.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "material", .type = ARGAND_SCENE_RESOURCE, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = "material", .fallback = NULL,
     .help = "A material resource coloring the node (its paint hook); not with paintHook.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    /* Of whether the element is there: scene_shown.c reads these, and they are no part of what the element is made from. */
    {.name = "shownWhen", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Whether the element is there, mostly an expression on values. Hidden, it keeps its state, takes no input and asks for no frames. Absent: always.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "shownAfterUs", .type = ARGAND_SCENE_INTEGER, .flags = ARGAND_SCENE_BOUNDED, .minimum = 0, .maximum = (double)SCENE_LAST_US, .choices = NULL, .fallback = NULL,
     .help = "How long shownWhen has to give the same answer before the element comes or goes, in microseconds; shorter changes do nothing. Absent: at once.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "hiddenSpace", .type = ARGAND_SCENE_CHOICE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "keep close", .fallback = NULL,
     .help = "The place of a hidden element in a box: keep leaves it empty, close moves the others together. Absent: keep, as in every other container.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "enter", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The transition the element comes by when shownWhen or show brings it. An element that is there when it is made does not move. Absent: at once.",
     .fields = move_fields, .field_count = sizeof move_fields / sizeof *move_fields, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "leave", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The transition it goes by: the fields of enter, or \"reversed\" for enter backwards. It takes no input on the way. Absent: at once.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
};
enum { COMMON_COUNT = sizeof common_fields / sizeof *common_fields, SHOWN_COUNT = 5, REALIZED_COUNT = COMMON_COUNT - SHOWN_COUNT };
static const ArgandSceneField resource_fields[] = {
    {.name = "id", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Resource identity: A-Z a-z 0-9 _ - ., as long as the scene allows (255 bytes when it says nothing). The same id again replaces the object.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
};
enum { RESOURCE_COUNT = 1, STOCK_RESOURCES = 256 };

/* ---- errors and small helpers ---- */

ArgandResult scene_fail(ArgandScene *scene, const char *at, const char *message)
{
    /* A message longer than the error is cut; one that cannot be written leaves the error empty. */
    if (!scene->error[0] && snprintf(scene->error, sizeof scene->error, "%s: %s", at && at[0] ? at : "$", message) < 0) scene->error[0] = '\0';
    /* (gcc's optimiser asks that the count snprintf returns be read.) */
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

void scene_note(char list[SCENE_ERROR_BYTES], const char *message)
{
    const size_t used = strlen(list);
    /* A note past the list's end is cut, as an error is. */
    if (message[0] && snprintf(list + used, SCENE_ERROR_BYTES - used, "%s%s", used ? "; " : "", message) < 0) list[used] = '\0';
}

const char *argand_scene_error(const ArgandScene *scene) { return scene ? scene->error : ""; }

uint32_t scene_store_find_token(const ArgandStore *store, const ArgandJson *j, uint32_t token)
{
    if (token == ARGAND_JSON_NONE || argand_json_token(j, token)->type != ARGAND_JSON_STRING) return ARGAND_JSON_NONE;
    const uint32_t slots = argand_store_slots(store);
    for (uint32_t i = 0; i < slots; i++)
        if (argand_store_used(store, i) && argand_json_string_equal(j, token, argand_store_path(store, i))) return i;
    return ARGAND_JSON_NONE;
}

bool scene_json_text_absolute(const ArgandJson *j, uint32_t token)
{
    /* A / is written as it is, as \/ or as \u002f: the text is not read further, so a path of any length is checked. */
    const ArgandByteView raw = argand_json_span(j, token);
    const char *p = (const char *)raw.data;
    return (raw.count >= 2 && p[1] == '/') || (raw.count >= 3 && p[1] == '\\' && p[2] == '/') ||
           (raw.count >= 7 && p[1] == '\\' && p[2] == 'u' && !memcmp(p + 3, "002", 3) && (p[6] == 'f' || p[6] == 'F'));
}

ArgandResult scene_text_copy(ArgandScene *s, const ArgandJson *j, uint32_t token, char **out)
{
    *out = NULL;
    if (token == ARGAND_JSON_NONE || argand_json_token(j, token)->type != ARGAND_JSON_STRING) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView span = argand_json_span(j, token);
    char *text = (char *)argand_heap_alloc(&s->allocator, span.count + 1);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (argand_json_string(j, token, text, span.count + 1, NULL)) { argand_heap_free(&s->allocator, text); return ARGAND_RESULT_INVALID_ARGUMENT; }
    *out = text;
    return ARGAND_RESULT_OK;
}

void scene_text_free(ArgandScene *s, char *text) { argand_heap_free(&s->allocator, text); }

bool scene_text_set(ArgandScene *s, char **slot, const char *text)
{
    char *kept = NULL;
    if (text && !(kept = argand_heap_strndup(&s->allocator, text, strlen(text)))) return false;
    argand_heap_free(&s->allocator, *slot);
    *slot = kept;
    return true;
}

Element *scene_element_at(const Model *m, const ArgandJson *j, uint32_t token)
{
    if (token == ARGAND_JSON_NONE || argand_json_token(j, token)->type != ARGAND_JSON_STRING) return NULL;
    for (size_t i = 0; i < m->element_count; i++) if (argand_json_string_equal(j, token, m->elements[i]->id)) return m->elements[i];
    return NULL;
}

bool scene_text_valid_id(const ArgandScene *s, const char *id)
{
    const size_t n = strlen(id);
    if (!n || n >= s->options.id_bytes) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return false;
    }
    return strcmp(id, ".") && strcmp(id, "..");
}

char *scene_built(ArgandScene *s, const char *format, ...)
{
    va_list list, again;
    va_start(list, format);
    va_copy(again, list);
    const int n = vsnprintf(NULL, 0, format, list);
    va_end(list);
    char *out = n < 0 ? NULL : (char *)argand_heap_alloc(&s->allocator, (size_t)n + 1);
    if (out) vsnprintf(out, (size_t)n + 1, format, again);
    va_end(again);
    return out;
}

char *scene_event_dup(const char *text)
{
    const size_t n = strlen(text);
    char *out = (char *)malloc(n + 1);
    if (out) memcpy(out, text, n + 1);
    return out;
}

static bool plain_path(const char *path)
{
    if (!path || path[0] != '/' || !path[1]) return false;
    size_t start = 1;
    for (size_t i = 1;; i++) {
        const char ch = path[i];
        if (!ch || ch == '/') {
            if (i == start || (i - start == 1 && path[start] == '.') ||
                (i - start == 2 && path[start] == '.' && path[start + 1] == '.')) return false;
            if (!ch) return true;
            start = i + 1;
        } else if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' ||
                     ch == '-' || ch == '.')) return false;
    }
}

bool scene_event_path(const char *path) { return plain_path(path) || scene_key_path(path); }

static char *dup(ArgandScene *s, const char *text) { return text ? argand_heap_strndup(&s->allocator, text, strlen(text)) : NULL; }

static ArgandResult parse(ArgandScene *s, ArgandByteView text, ArgandJson **out)
{
    return argand_json_parse(argand_allocator_arg(&s->allocator), text, &s->options.json, out, NULL);
}

static ArgandResult reparse(ArgandScene *s, const ArgandJson *json, uint32_t token, ArgandJson **out)
{
    return parse(s, argand_json_span(json, token), out);
}

static bool node_alive(ArgandScene *s, ArgandNodeId node)
{
    size_t count;
    return node.tree && argand_tree_property_count(s->tree, node, &count) == ARGAND_RESULT_OK;
}

static bool same_node(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

/* ---- shared objects ---- */

static Shared *shared_new(ArgandScene *s, void *data, void (*destroy)(void *), void (*release)(void *, void *), void *user)
{
    Shared *o = (Shared *)argand_heap_zalloc(&s->allocator, sizeof *o);
    if (o) *o = (Shared){data, 1, destroy, release, user};
    return o;
}

static void shared_drop(ArgandScene *s, Shared *o)
{
    if (!o || --o->refs) return;
    if (o->destroy) o->destroy(o->data);
    if (o->release) o->release(o->user, o->data);
    argand_heap_free(&s->allocator, o);
}

void scene_instances_drop(ArgandScene *s, Instances *list)
{
    for (size_t i = 0; i < list->count; i++) shared_drop(s, list->items[i]);
    argand_heap_free(&s->allocator, list->items);
    *list = (Instances){NULL, 0};
}

static ArgandResult instances_share(ArgandScene *s, const Instances *from, Instances *to)
{
    *to = (Instances){NULL, 0};
    if (!from->count) return ARGAND_RESULT_OK;
    to->items = (Shared **)argand_heap_alloc(&s->allocator, from->count * sizeof *to->items);
    if (!to->items) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < from->count; i++) (to->items[i] = from->items[i])->refs++;
    to->count = from->count;
    return ARGAND_RESULT_OK;
}

static void resource_clear(ArgandScene *s, Resource *r)
{
    argand_heap_free(&s->allocator, r->id);
    argand_heap_free(&s->allocator, r->op);
    argand_json_destroy(r->args);
    shared_drop(s, r->object);
    scene_instances_drop(s, &r->instances);
    memset(r, 0, sizeof *r);
}

/* ---- model ---- */

Model *scene_model_new(ArgandScene *s)
{
    Model *m = (Model *)argand_heap_zalloc(&s->allocator, sizeof *m);
    if (!m) return NULL;
    m->triggers = (Trigger *)argand_heap_zalloc(&s->allocator, s->options.triggers * sizeof *m->triggers);
    m->pending = (Pending *)argand_heap_zalloc(&s->allocator, s->options.schedules * sizeof *m->pending);
    m->intents = (Intent *)argand_heap_zalloc(&s->allocator, s->options.intents * sizeof *m->intents);
    m->styles = (StyleRule *)argand_heap_zalloc(&s->allocator, s->options.style_rules * sizeof *m->styles);
    if (!m->triggers || !m->pending || !m->intents || !m->styles || argand_store_create_with(argand_allocator_arg(&s->allocator), &s->options.store, &m->store)) {
        scene_model_destroy(s, m);
        return NULL;
    }
    m->next_intent = 1;
    return m;
}

void scene_memory_drop(ArgandScene *s, Element *e)
{
    if (e->memory && --e->memory->refs == 0) {
        if (e->memory->release) e->memory->release(e->memory->data);
        argand_heap_free(&s->allocator, e->memory->data);
        argand_heap_free(&s->allocator, e->memory);
    }
    e->memory = NULL;
}

static void element_destroy(ArgandScene *s, Element *e)
{
    if (!e) return;
    argand_heap_free(&s->allocator, e->id);
    argand_heap_free(&s->allocator, e->op);
    argand_heap_free(&s->allocator, e->parent);
    argand_heap_free(&s->allocator, e->role);
    argand_heap_free(&s->allocator, e->hook);
    argand_heap_free(&s->allocator, e->realized);
    argand_heap_free(&s->allocator, e->live_before);
    argand_json_destroy(e->args);
    argand_expression_destroy(e->shown_when);
    scene_instances_drop(s, &e->instances);
    scene_memory_drop(s, e);
    argand_heap_free(&s->allocator, e);
}

static void kept_clear(ArgandScene *s, Kept *k)
{
    argand_heap_free(&s->allocator, k->id);
    argand_heap_free(&s->allocator, k->parent);
    argand_heap_free(&s->allocator, k->command);
    *k = (Kept){NULL, NULL, NULL, false};
}

/* What is kept for an element: the values set on it or, shown, the command
 * that makes it. */
static Kept *kept_find(const Model *m, const char *id, bool shown)
{
    for (size_t i = 0; i < m->kept_count; i++) if (!m->kept[i].parent == !shown && !strcmp(m->kept[i].id, id)) return &m->kept[i];
    return NULL;
}

bool scene_awaits(const Model *m, const char *id) { return kept_find(m, id, true) != NULL; }

/* Put a record in the place of the one it follows, or at the end. Takes the
 * command, which it frees when it fails. */
static ArgandResult kept_put(ArgandScene *s, Model *m, const char *id, const char *parent, char *command)
{
    Kept next = {dup(s, id), dup(s, parent), command, false}, *at = kept_find(m, id, parent != NULL);
    if (next.id && next.command && (!parent || next.parent)) {
        if (at) kept_clear(s, at);
        else {
            Kept *grown = (Kept *)argand_heap_resize(&s->allocator, m->kept, (m->kept_count + 1) * sizeof *grown);
            if (grown) {
                m->kept = grown;
                at = &m->kept[m->kept_count++];
            }
        }
        if (at) {
            *at = next;
            return ARGAND_RESULT_OK;
        }
    }
    kept_clear(s, &next);
    return ARGAND_RESULT_ALLOCATION_FAILED;
}

/* Take a record out of the model; the caller clears it. */
static Kept kept_take(Model *m, Kept *k)
{
    const Kept taken = *k;
    const size_t at = (size_t)(k - m->kept);
    memmove(k, k + 1, (m->kept_count - at - 1) * sizeof *k);
    m->kept_count--;
    return taken;
}

/* A rule hides a part that waits for its page: it waits no longer, and
 * neither do the parts inside it. */
static void kept_hide(ArgandScene *s, Model *m, const char *id)
{
    Kept *k = kept_find(m, id, true);
    if (!k) return;
    Kept gone = kept_take(m, k);
    for (size_t i = 0; i < m->kept_count;) {
        if (!m->kept[i].parent || strcmp(m->kept[i].parent, gone.id)) { i++; continue; }
        kept_hide(s, m, m->kept[i].id);
        i = 0;
    }
    kept_clear(s, &gone);
}

void scene_model_destroy(ArgandScene *s, Model *m)
{
    if (!m) return;
    scene_terminal_forget(s, m);
    argand_store_destroy(m->store);
    for (uint32_t i = 0; i < m->meta_count; i++) {
        argand_heap_free(&s->allocator, m->meta[i].bind_element);
        argand_heap_free(&s->allocator, m->meta[i].bind_field);
    }
    argand_heap_free(&s->allocator, m->meta);
    if (m->triggers) for (uint32_t i = 0; i < s->options.triggers; i++) scene_trigger_clear(&m->triggers[i]);
    if (m->pending) for (uint32_t i = 0; i < s->options.schedules; i++) argand_heap_free(&s->allocator, m->pending[i].command);
    if (m->intents) for (uint32_t i = 0; i < s->options.intents; i++) { argand_json_destroy(m->intents[i].payload); free(m->intents[i].event); }
    if (m->styles) for (uint32_t i = 0; i < s->options.style_rules; i++) scene_style_clear(&m->styles[i]);
    for (size_t i = 0; i < m->kept_count; i++) kept_clear(s, &m->kept[i]);
    argand_heap_free(&s->allocator, m->kept);
    argand_heap_free(&s->allocator, m->styles);
    argand_heap_free(&s->allocator, m->triggers);
    argand_heap_free(&s->allocator, m->pending);
    argand_heap_free(&s->allocator, m->intents);
    scene_timers_free(s, m);
    argand_heap_free(&s->allocator, m->focus);
    scene_told_drop(s, &m->told);
    for (size_t i = 0; i < m->element_count; i++) element_destroy(s, m->elements[i]);
    argand_heap_free(&s->allocator, m->elements);
    for (size_t i = 0; i < m->resource_count; i++) resource_clear(s, &m->resources[i]);
    argand_heap_free(&s->allocator, m->resources);
    argand_heap_free(&s->allocator, m);
}

void scene_model_reset(ArgandScene *s, Model *m)
{
    Model *fresh = scene_model_new(s);
    if (!fresh) return;
    const Model old = *m;
    *m = *fresh;
    *fresh = old;
    scene_model_destroy(s, fresh);
    m->fresh_tree = true;
}

static ArgandResult element_clone(ArgandScene *s, const Element *e, Element **out)
{
    Element *c = (Element *)argand_heap_zalloc(&s->allocator, sizeof *c);
    if (!c) return ARGAND_RESULT_ALLOCATION_FAILED;
    *c = *e;
    c->id = dup(s, e->id);
    c->op = dup(s, e->op);
    c->parent = dup(s, e->parent);
    c->role = dup(s, e->role);
    c->hook = dup(s, e->hook);
    c->realized = dup(s, e->realized);
    c->args = NULL;
    c->live_before = NULL;
    c->shown_when = NULL;
    c->attempted = false;
    if (c->memory) c->memory->refs++;
    if (instances_share(s, &e->instances, &c->instances)) c->instances = (Instances){NULL, 0};
    if ((e->instances.count && !c->instances.count) || !c->id || !c->op || (e->parent && !c->parent) || (e->role && !c->role) || (e->hook && !c->hook) ||
        (e->realized && !c->realized) || reparse(s, e->args, 0, &c->args) ||
        (e->shown_when && argand_expression_clone(e->shown_when, &c->shown_when))) {
        element_destroy(s, c);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *out = c;
    return ARGAND_RESULT_OK;
}

ArgandResult scene_model_clone(ArgandScene *s, const Model *src, Model **out)
{
    Model *m = (Model *)argand_heap_zalloc(&s->allocator, sizeof *m);
    if (!m) return ARGAND_RESULT_ALLOCATION_FAILED;
    *m = *src;
    m->writes = NULL;
    m->focus = NULL;
    m->told = (ToldList){0};
    m->store = NULL;
    m->kept = NULL;
    m->kept_count = 0;
    m->meta = NULL;
    m->meta_count = 0;
    m->triggers = (Trigger *)argand_heap_zalloc(&s->allocator, s->options.triggers * sizeof *m->triggers);
    m->pending = (Pending *)argand_heap_zalloc(&s->allocator, s->options.schedules * sizeof *m->pending);
    m->intents = (Intent *)argand_heap_zalloc(&s->allocator, s->options.intents * sizeof *m->intents);
    m->styles = (StyleRule *)argand_heap_zalloc(&s->allocator, s->options.style_rules * sizeof *m->styles);
    m->elements = NULL;
    m->element_count = m->element_capacity = 0;
    m->resources = NULL;
    m->resource_count = 0;
    ArgandResult r = !m->triggers || !m->pending || !m->intents || !m->styles ? ARGAND_RESULT_ALLOCATION_FAILED :
                 argand_store_clone(src->store, &m->store);
    const ArgandResult timers = scene_timers_clone(s, src, m);
    if (!r) r = timers;
    if (!r && src->focus && !scene_text_set(s, &m->focus, src->focus)) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t i = 0; i < s->options.style_rules && !r; i++)
        if (src->styles[i].used) r = scene_style_clone(&src->styles[i], &m->styles[i]);
    if (!r && src->meta_count) {
        m->meta = (ValueMeta *)argand_heap_zalloc(&s->allocator, src->meta_count * sizeof *m->meta);
        if (!m->meta) r = ARGAND_RESULT_ALLOCATION_FAILED;
        else {
            m->meta_count = src->meta_count;
            for (uint32_t i = 0; i < src->meta_count && !r; i++) {
                m->meta[i].readonly = src->meta[i].readonly;
                m->meta[i].bind_element = dup(s, src->meta[i].bind_element);
                m->meta[i].bind_field = dup(s, src->meta[i].bind_field);
                if ((src->meta[i].bind_element && !m->meta[i].bind_element) || (src->meta[i].bind_field && !m->meta[i].bind_field))
                    r = ARGAND_RESULT_ALLOCATION_FAILED;
            }
        }
    }
    for (uint32_t i = 0; i < s->options.triggers && !r; i++)
        if (src->triggers[i].used) r = scene_trigger_clone(&src->triggers[i], &m->triggers[i]);
    for (uint32_t i = 0; i < s->options.schedules && !r; i++)
        if (src->pending[i].used) {
            m->pending[i] = src->pending[i];
            m->pending[i].command = argand_heap_strndup(&s->allocator, src->pending[i].command, src->pending[i].length);
            if (!m->pending[i].command) { m->pending[i].used = false; r = ARGAND_RESULT_ALLOCATION_FAILED; }
        }
    for (uint32_t i = 0; i < s->options.intents && !r; i++)
        if (src->intents[i].used) {
            m->intents[i] = src->intents[i];
            m->intents[i].payload = NULL;
            m->intents[i].event = src->intents[i].event ? scene_event_dup(src->intents[i].event) : NULL;
            if (src->intents[i].event && !m->intents[i].event) r = ARGAND_RESULT_ALLOCATION_FAILED;
            if (!r && src->intents[i].payload) r = reparse(s, src->intents[i].payload, 0, &m->intents[i].payload);
        }
    if (!r && src->element_count) {
        m->elements = (Element **)argand_heap_zalloc(&s->allocator, src->element_count * sizeof *m->elements);
        if (!m->elements) r = ARGAND_RESULT_ALLOCATION_FAILED;
        else m->element_capacity = src->element_count;
        for (size_t i = 0; i < src->element_count && !r; i++) {
            r = element_clone(s, src->elements[i], &m->elements[i]);
            if (!r) m->element_count = i + 1;
        }
    }
    if (!r && src->resource_count) {
        m->resources = (Resource *)argand_heap_zalloc(&s->allocator, s->options.resources * sizeof *m->resources);
        if (!m->resources) r = ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < src->resource_count && !r; i++) {
            const Resource *from = &src->resources[i];
            Resource *to = &m->resources[i];
            to->id = dup(s, from->id);
            to->op = dup(s, from->op);
            to->order = from->order;
            if (!to->id || !to->op || reparse(s, from->args, 0, &to->args)) r = ARGAND_RESULT_ALLOCATION_FAILED;
            (to->object = from->object)->refs++;
            if (instances_share(s, &from->instances, &to->instances)) r = ARGAND_RESULT_ALLOCATION_FAILED;
            m->resource_count = i + 1;
        }
    }
    for (size_t i = 0; i < src->kept_count && !r; i++) {
        const Kept *k = &src->kept[i];
        if (!(r = kept_put(s, m, k->id, k->parent, dup(s, k->command)))) m->kept[i].refused = k->refused;
    }
    if (r) { scene_model_destroy(s, m); return r; }
    *out = m;
    return ARGAND_RESULT_OK;
}

static Resource *find_resource(const Model *m, const char *id)
{
    for (size_t i = 0; id && i < m->resource_count; i++) if (!strcmp(m->resources[i].id, id)) return &m->resources[i];
    return NULL;
}

/* The same for a JSON string token, read in place. */
static Resource *find_resource_at(const Model *m, const ArgandJson *j, uint32_t token)
{
    for (size_t i = 0; i < m->resource_count; i++) if (argand_json_string_equal(j, token, m->resources[i].id)) return &m->resources[i];
    return NULL;
}

Element *scene_element(const Model *m, const char *id)
{
    if (!id) return NULL;
    for (size_t i = 0; i < m->element_count; i++) if (!strcmp(m->elements[i]->id, id)) return m->elements[i];
    return NULL;
}

/* Remove an element and its descendants from a model. */
ArgandResult scene_element_remove(ArgandScene *s, Model *m, const char *id)
{
    Element *e = scene_element(m, id);
    if (!e) return ARGAND_RESULT_INVALID_ARGUMENT;
    char *name = dup(s, id);
    if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < m->element_count;) {
        if (m->elements[i]->parent && !strcmp(m->elements[i]->parent, name)) {
            const ArgandResult r = scene_element_remove(s, m, m->elements[i]->id);
            if (r) { argand_heap_free(&s->allocator, name); return r; }
            i = 0;
            continue;
        }
        i++;
    }
    for (size_t i = 0; i < m->element_count; i++)
        if (!strcmp(m->elements[i]->id, name)) {
            element_destroy(s, m->elements[i]);
            memmove(&m->elements[i], &m->elements[i + 1], (m->element_count - i - 1) * sizeof *m->elements);
            m->element_count--;
            break;
        }
    for (uint32_t i = 0; i < m->meta_count; i++)
        if (m->meta[i].bind_element && !strcmp(m->meta[i].bind_element, name)) {
            argand_heap_free(&s->allocator, m->meta[i].bind_element);
            argand_heap_free(&s->allocator, m->meta[i].bind_field);
            m->meta[i].bind_element = m->meta[i].bind_field = NULL;
        }
    argand_heap_free(&s->allocator, name);
    return ARGAND_RESULT_OK;
}

/* ---- registry ---- */

static OpEntry *find_op(const ArgandScene *s, const char *name)
{
    for (size_t i = 0; i < s->op_count; i++) if (!strcmp(s->ops[i].name, name)) return &s->ops[i];
    return NULL;
}

const ArgandSceneOp *argand_scene_find_op(const ArgandScene *scene, const char *name)
{
    const OpEntry *e = scene && name ? find_op(scene, name) : NULL;
    return e ? &e->op : NULL;
}

static bool table_valid(const ArgandSceneField *fields, size_t count, int depth)
{
    if ((count && !fields) || depth > 8) return false;
    for (size_t i = 0; i < count; i++) {
        const ArgandSceneField *f = &fields[i];
        if (!f->name || !f->name[0] || f->type > ARGAND_SCENE_RESOURCE) return false;
        if (f->type == ARGAND_SCENE_MAP && (f->field_count != 1 || !table_valid(f->fields, 1, depth + 1))) return false;
        if (f->type == ARGAND_SCENE_TUPLE && (!f->field_count || !table_valid(f->fields, f->field_count, depth + 1))) return false;
        for (size_t k = 0; k < i; k++) if (!strcmp(fields[k].name, f->name)) return false;
        if ((f->type == ARGAND_SCENE_CHOICE || f->type == ARGAND_SCENE_CALLBACK || f->type == ARGAND_SCENE_RESOURCE) && (!f->choices || !f->choices[0]))
            return false;
        if (f->type == ARGAND_SCENE_OBJECT && !table_valid(f->fields, f->field_count, depth + 1)) return false;
        if ((f->flags & ARGAND_SCENE_BOUNDED) && !(f->minimum <= f->maximum)) return false;
        if (f->max_items && f->min_items > f->max_items) return false;
    }
    return true;
}

ArgandResult argand_scene_register(ArgandScene *scene, const ArgandSceneOp *op)
{
    if (!scene || !op || !op->name || !op->name[0] || !op->apply || op->kind > ARGAND_SCENE_OP_RESOURCE ||
        !table_valid(op->fields, op->field_count, 0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < op->field_count; i++) {
        if (!strcmp(op->fields[i].name, "op")) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (op->kind == ARGAND_SCENE_OP_ELEMENT)
            for (size_t k = 0; k < COMMON_COUNT; k++)
                if (!strcmp(op->fields[i].name, common_fields[k].name)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (op->kind == ARGAND_SCENE_OP_RESOURCE && !strcmp(op->fields[i].name, "id")) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    OpEntry *existing = find_op(scene, op->name);
    if (existing) {
        existing->op = *op;
        existing->op.name = existing->name;
        for (size_t i = 0; i < scene->model->element_count; i++) {
            Element *e = scene->model->elements[i];
            if (!strcmp(e->op, op->name)) e->collects = op->collect != NULL;
        }
        return ARGAND_RESULT_OK;
    }
    if (scene->op_count == scene->op_capacity) {
        const size_t next = scene->op_capacity ? scene->op_capacity * 2 : 32;
        OpEntry *grown = (OpEntry *)argand_heap_resize(&scene->allocator, scene->ops, next * sizeof *grown);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        scene->ops = grown;
        scene->op_capacity = next;
    }
    OpEntry *e = &scene->ops[scene->op_count];
    e->name = dup(scene, op->name);
    if (!e->name) return ARGAND_RESULT_ALLOCATION_FAILED;
    e->op = *op;
    e->op.name = e->name;
    e->stock = scene->own_registration > 0;
    scene->op_count++;
    return ARGAND_RESULT_OK;
}

static bool find_op_resource_in_use(const ArgandScene *s, const char *op)
{
    for (size_t i = 0; i < s->model->resource_count; i++) if (!strcmp(s->model->resources[i].op, op)) return true;
    return false;
}

ArgandResult argand_scene_unregister(ArgandScene *scene, const char *name)
{
    if (!scene || !name) return ARGAND_RESULT_INVALID_ARGUMENT;
    OpEntry *e = find_op(scene, name);
    if (!e) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < scene->model->element_count; i++)
        if (!strcmp(scene->model->elements[i]->op, name)) return ARGAND_RESULT_WRONG_PHASE;
    if (find_op_resource_in_use(scene, name)) return ARGAND_RESULT_WRONG_PHASE;
    argand_heap_free(&scene->allocator, e->name);
    const size_t index = (size_t)(e - scene->ops);
    memmove(e, e + 1, (scene->op_count - index - 1) * sizeof *e);
    scene->op_count--;
    return ARGAND_RESULT_OK;
}

static CallbackEntry *find_callback(const ArgandScene *s, const char *name)
{
    for (size_t i = 0; i < s->callback_count; i++) if (!strcmp(s->callbacks[i].name, name)) return &s->callbacks[i];
    return NULL;
}

const ArgandSceneCallback *argand_scene_find_callback(const ArgandScene *scene, const char *name)
{
    const CallbackEntry *e = scene && name ? find_callback(scene, name) : NULL;
    return e ? &e->callback : NULL;
}

/* A callback an element is about to use. One outside the stock set may draw from what the scene cannot see, so from
 * then on every render paints, as every render did before a scene kept its unchanged frame. */
static const ArgandSceneCallback *use_callback(ArgandScene *s, const char *name)
{
    const CallbackEntry *e = find_callback(s, name);
    if (e && !e->stock) s->foreign = true;
    return e ? &e->callback : NULL;
}

/* The same for an operation about to run: the stock set's own is known to invalidate what it changes. */
static void use_op(ArgandScene *s, const OpEntry *op)
{
    if (!op->stock) s->foreign = true;
}

/* Around the scene's own work on its tree: the nodes mounted and paint hooks set inside are the scene's. Any other
 * (an application working on argand_scene_tree itself) shows as a difference at the next render. */
static void own_begin(ArgandScene *s)
{
    if (!s->own_depth++) s->own_from = s->tree->parts;
}

static void own_end(ArgandScene *s)
{
    if (!--s->own_depth) s->own_parts += s->tree->parts - s->own_from;
}

/* The scene goes on in another tree, whose parts are counted from nothing. Returns the count for the one before, for a
 * scene that has to go back to it. */
static uint64_t take_tree(ArgandScene *s, ArgandTree *tree, uint64_t own_parts)
{
    const uint64_t before = s->own_parts;
    s->tree = tree;
    s->own_parts = own_parts;
    return before;
}

/* A callback field: a name, or {"callback": name, "params": JSON}. */
static bool callback_name(const ArgandJson *j, uint32_t token, char *name, size_t size, uint32_t *params)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (params) *params = ARGAND_JSON_NONE;
    if (t && t->type == ARGAND_JSON_OBJECT) {
        const uint32_t at = argand_json_field(j, token, "callback"), p = argand_json_field(j, token, "params");
        if (at == ARGAND_JSON_NONE || t->count != 1u + (p != ARGAND_JSON_NONE)) return false;
        if (params) *params = p;
        token = at;
    }
    return argand_json_string(j, token, name, size, NULL) == ARGAND_RESULT_OK;
}

static const char *callback_kind_name(ArgandSceneCallbackKind kind, const char *signature)
{
    return kind == ARGAND_SCENE_CALLBACK_PAINT_HOOK ? "paint-hook" : kind == ARGAND_SCENE_CALLBACK_DIGITS_INK ? "digits-ink" :
           signature;
}

ArgandResult argand_scene_register_callback(ArgandScene *scene, const ArgandSceneCallback *callback)
{
    if (!scene || !callback || !callback->name || !callback->name[0] || callback->kind > ARGAND_SCENE_CALLBACK_FUNCTION ||
        (callback->kind == ARGAND_SCENE_CALLBACK_DIGITS_INK && !callback->ink.color) ||
        (callback->kind == ARGAND_SCENE_CALLBACK_FUNCTION && (!callback->function || !callback->signature || !callback->signature[0])))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    CallbackEntry *e = find_callback(scene, callback->name);
    if (!e) {
        if (scene->callback_count == scene->callback_capacity) {
            const size_t next = scene->callback_capacity ? scene->callback_capacity * 2 : 16;
            CallbackEntry *grown = (CallbackEntry *)argand_heap_resize(&scene->allocator, scene->callbacks, next * sizeof *grown);
            if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
            scene->callbacks = grown;
            scene->callback_capacity = next;
        }
        e = &scene->callbacks[scene->callback_count];
        e->name = dup(scene, callback->name);
        if (!e->name) return ARGAND_RESULT_ALLOCATION_FAILED;
        scene->callback_count++;
    }
    e->callback = *callback;
    e->callback.name = e->name;
    e->stock = false;
    return ARGAND_RESULT_OK;
}

ArgandResult scene_register_stock_callback(ArgandScene *scene, const ArgandSceneCallback *callback)
{
    const ArgandResult r = argand_scene_register_callback(scene, callback);
    if (!r) find_callback(scene, callback->name)->stock = true;
    return r;
}

ArgandResult argand_scene_unregister_callback(ArgandScene *scene, const char *name)
{
    if (!scene || !name) return ARGAND_RESULT_INVALID_ARGUMENT;
    CallbackEntry *e = find_callback(scene, name);
    if (!e) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < scene->model->element_count; i++)
        if (scene->model->elements[i]->hook && !strcmp(scene->model->elements[i]->hook, name)) return ARGAND_RESULT_WRONG_PHASE;
    argand_heap_free(&scene->allocator, e->name);
    const size_t index = (size_t)(e - scene->callbacks);
    memmove(e, e + 1, (scene->callback_count - index - 1) * sizeof *e);
    scene->callback_count--;
    return ARGAND_RESULT_OK;
}

/* ---- values of fields ---- */

static bool choice_index(const char *choices, const ArgandJson *j, uint32_t token, size_t *out)
{
    char name[96];
    if (argand_json_string(j, token, name, sizeof name, NULL)) return false;
    const size_t n = strlen(name);
    size_t index = 0;
    for (const char *p = choices; *p; index++) {
        const char *q = p;
        while (*q && *q != ' ') q++;
        if ((size_t)(q - p) == n && !memcmp(p, name, n)) { *out = index; return true; }
        p = *q ? q + 1 : q;
    }
    return false;
}

static int hexval(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static bool color_of(const ArgandJson *j, uint32_t token, ArgandRgba *out)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t) return false;
    if (t->type == ARGAND_JSON_NUMBER) {
        if (!(t->number >= 0 && t->number <= 0xffffff) || t->number != (double)(uint32_t)t->number) return false;
        const uint32_t v = (uint32_t)t->number;
        *out = (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255};
        return true;
    }
    if (t->type == ARGAND_JSON_STRING) {
        char text[16];
        size_t n;
        if (argand_json_string(j, token, text, sizeof text, &n) || (n != 7 && n != 9) || text[0] != '#') return false;
        uint8_t c[4] = {0, 0, 0, 255};
        for (size_t k = 0; k < (n - 1) / 2; k++) {
            const int hi = hexval(text[1 + 2 * k]), lo = hexval(text[2 + 2 * k]);
            if (hi < 0 || lo < 0) return false;
            c[k] = (uint8_t)(hi * 16 + lo);
        }
        *out = (ArgandRgba){c[0], c[1], c[2], c[3]};
        return true;
    }
    if (t->type != ARGAND_JSON_OBJECT) return false;
    const uint32_t space = argand_json_field(j, token, "space"), channels = argand_json_field(j, token, "channels"),
                   alpha = argand_json_field(j, token, "alpha"), gamut = argand_json_field(j, token, "gamut");
    if (space == ARGAND_JSON_NONE || channels == ARGAND_JSON_NONE || t->count != 2u + (alpha != ARGAND_JSON_NONE) + (gamut != ARGAND_JSON_NONE))
        return false;
    size_t which, policy = 0;
    if (!choice_index("srgb linear-srgb hsl hsv oklab oklch cmyk", j, space, &which)) return false;
    if (gamut != ARGAND_JSON_NONE && !choice_index("clip reduce-chroma reject", j, gamut, &policy)) return false;
    const ArgandJsonToken *list = argand_json_token(j, channels);
    const uint32_t need = which == ARGAND_COLOR_CMYK ? 4 : 3;
    if (list->type != ARGAND_JSON_ARRAY || list->count != need) return false;
    ArgandColor color = {.space = (ArgandColorSpace)which, .channel = {0}, .alpha = 1};
    uint32_t item = channels + 1;
    for (uint32_t k = 0; k < need; k++, item = argand_json_token(j, item)->next) {
        if (argand_json_token(j, item)->type != ARGAND_JSON_NUMBER) return false;
        color.channel[k] = argand_json_token(j, item)->number;
    }
    if (alpha != ARGAND_JSON_NONE) {
        if (argand_json_token(j, alpha)->type != ARGAND_JSON_NUMBER) return false;
        color.alpha = argand_json_token(j, alpha)->number;
    }
    return argand_color_to_rgba(color, (ArgandGamutPolicy)policy, out) == ARGAND_RESULT_OK;
}

static bool glyph_of(const ArgandJson *j, uint32_t token, ArgandGlyph *out)
{
    char text[64];
    size_t n;
    if (argand_json_string(j, token, text, sizeof text, &n)) return false;
    *out = n ? argand_glyph_utf8((ArgandByteView){text, n}) : (ArgandGlyph){.utf8 = {0}, .length = 0};
    return !n || out->length;
}

/* ---- validation ---- */

typedef struct Validate {
    ArgandScene *scene;
    Model *model;
    bool dynamic;   /* The value may be an expression; set when one was found. */
    bool found;
} Validate;

static bool word_in(const char *words, const char *word)
{
    const size_t n = strlen(word);
    for (const char *p = words; p && *p;) {
        const char *q = p;
        while (*q && *q != ' ') q++;
        if ((size_t)(q - p) == n && !memcmp(p, word, n)) return true;
        p = *q ? q + 1 : q;
    }
    return false;
}

static bool is_expression(const ArgandJson *j, uint32_t token)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    return t && t->type == ARGAND_JSON_OBJECT && t->count == 1 && argand_json_field(j, token, "expression") != ARGAND_JSON_NONE;
}

/* A color object whose channels or alpha are expressions, such as
 * {"space":"oklch","channels":[{"expression":{"track":...}},0.12,250]}:
 * an element field's color moves channel by channel, each channel an
 * expression of its own. */
static bool color_moves(const ArgandJson *j, uint32_t token)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t || t->type != ARGAND_JSON_OBJECT) return false;
    const uint32_t channels = argand_json_field(j, token, "channels"), alpha = argand_json_field(j, token, "alpha");
    if (alpha != ARGAND_JSON_NONE && is_expression(j, alpha)) return true;
    if (channels == ARGAND_JSON_NONE || argand_json_token(j, channels)->type != ARGAND_JSON_ARRAY) return false;
    for (uint32_t at = argand_json_first(j, channels); at != ARGAND_JSON_NONE; at = argand_json_after(j, channels, at))
        if (is_expression(j, at)) return true;
    return false;
}

static ArgandResult validate_object(Validate *v, const ArgandSceneField *fields, size_t count, const ArgandSceneField *extra,
                                    size_t extra_count, const ArgandJson *j, uint32_t token, const char *at, bool skip_op,
                                    bool check_required);

static ArgandResult validate_field(Validate *v, const ArgandSceneField *f, const ArgandJson *j, uint32_t token, const char *at);

/* An element field's moving color: the shape of a color object, each
 * channel and the alpha a number or an expression that compiles. */
static ArgandResult validate_moving_color(Validate *v, const ArgandJson *j, uint32_t token, const char *at)
{
    ArgandScene *s = v->scene;
    const uint32_t space = argand_json_field(j, token, "space"), channels = argand_json_field(j, token, "channels"),
                   alpha = argand_json_field(j, token, "alpha"), gamut = argand_json_field(j, token, "gamut");
    size_t which, policy;
    if (space == ARGAND_JSON_NONE || channels == ARGAND_JSON_NONE ||
        argand_json_token(j, token)->count != 2u + (alpha != ARGAND_JSON_NONE) + (gamut != ARGAND_JSON_NONE) ||
        !choice_index("srgb linear-srgb hsl hsv oklab oklch cmyk", j, space, &which) ||
        (gamut != ARGAND_JSON_NONE && !choice_index("clip reduce-chroma reject", j, gamut, &policy)))
        return scene_fail(s, at, "Invalid color");
    const ArgandJsonToken *list = argand_json_token(j, channels);
    if (list->type != ARGAND_JSON_ARRAY || list->count != (which == ARGAND_COLOR_CMYK ? 4u : 3u)) return scene_fail(s, at, "Invalid color");
    for (uint32_t item = argand_json_first(j, channels); ; item = argand_json_after(j, channels, item)) {
        const uint32_t value = item != ARGAND_JSON_NONE ? item : alpha;
        if (value != ARGAND_JSON_NONE && is_expression(j, value)) {
            ArgandExpression *e;
            if (scene_expression_compile(s, v->model->store, ARGAND_EXPRESSION_DATA, j,
                                      argand_json_field(j, value, "expression"), &e))
                return scene_fail(s, at, "Invalid expression");
            argand_expression_destroy(e);
        } else if (value != ARGAND_JSON_NONE && argand_json_token(j, value)->type != ARGAND_JSON_NUMBER)
            return scene_fail(s, at, "Invalid color");
        if (item == ARGAND_JSON_NONE) break;
    }
    v->found = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult validate_scalar(Validate *v, const ArgandSceneField *f, const ArgandJson *j, uint32_t token, const char *at)
{
    ArgandScene *s = v->scene;
    const ArgandJsonToken *t = argand_json_token(j, token);
    char text[ARGAND_DATA_PATH_BYTES];
    switch (f->type) {
    case ARGAND_SCENE_NUMBER:
    case ARGAND_SCENE_INTEGER:
        if (t->type != ARGAND_JSON_NUMBER) return scene_fail(s, at, "Number required");
        if (f->type == ARGAND_SCENE_INTEGER && (t->number != (double)(int64_t)t->number || !(t->number > -9.2e18 && t->number < 9.2e18)))
            return scene_fail(s, at, "Integer required");
        if ((f->flags & ARGAND_SCENE_BOUNDED) && !(t->number >= f->minimum && t->number <= f->maximum))
            return scene_fail(s, at, "Number out of range");
        return ARGAND_RESULT_OK;
    case ARGAND_SCENE_BOOLEAN:
        return t->type == ARGAND_JSON_TRUE || t->type == ARGAND_JSON_FALSE ? ARGAND_RESULT_OK : scene_fail(s, at, "Boolean required");
    case ARGAND_SCENE_STRING: {
        if (t->type != ARGAND_JSON_STRING) return scene_fail(s, at, "String required");
        const size_t cap = t->end - t->start + 1;
        char *buffer = (char *)argand_heap_alloc(&s->allocator, cap);
        size_t n = 0;
        const ArgandResult r = buffer ? argand_json_string(j, token, buffer, cap, &n) : ARGAND_RESULT_ALLOCATION_FAILED;
        argand_heap_free(&s->allocator, buffer);
        if (r) return scene_fail(s, at, "Invalid string");
        if ((f->flags & ARGAND_SCENE_BOUNDED) && !((double)n >= f->minimum && (double)n <= f->maximum))
            return scene_fail(s, at, "String length out of range");
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_CHOICE: {
        size_t index;
        if (t->type != ARGAND_JSON_STRING || !choice_index(f->choices, j, token, &index))
            return scene_fail(s, at, "Unknown choice");
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_COLOR: {
        ArgandRgba c;
        if (v->dynamic && color_moves(j, token)) return validate_moving_color(v, j, token, at);
        return color_of(j, token, &c) ? ARGAND_RESULT_OK : scene_fail(s, at, "Invalid color");
    }
    case ARGAND_SCENE_GLYPH: {
        ArgandGlyph g;
        return t->type == ARGAND_JSON_STRING && glyph_of(j, token, &g) ? ARGAND_RESULT_OK : scene_fail(s, at, "Invalid glyph");
    }
    case ARGAND_SCENE_ELEMENT:
        if (t->type != ARGAND_JSON_STRING ||
            (!scene_element_at(v->model, j, token) && !(s->awaited && argand_json_string_equal(j, token, s->awaited)))) return scene_fail(s, at, "Unknown element");
        return ARGAND_RESULT_OK;
    case ARGAND_SCENE_PATH:
        if (t->type != ARGAND_JSON_STRING || !scene_json_text_absolute(j, token)) return scene_fail(s, at, "Absolute value path required");
        return ARGAND_RESULT_OK;
    case ARGAND_SCENE_JSON:
        return ARGAND_RESULT_OK;
    case ARGAND_SCENE_OBJECT:
        return validate_object(v, f->fields, f->field_count, NULL, 0, j, token, at, false, true);
    case ARGAND_SCENE_EXPRESSION: {
        ArgandExpression *e;
        if (scene_expression_compile(s, v->model->store, ARGAND_EXPRESSION_DATA, j, token, &e)) return scene_fail(s, at, "Invalid expression");
        argand_expression_destroy(e);
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_CONDITION: {
        ArgandCondition *c;
        if (argand_condition_compile(argand_allocator_arg(&s->allocator), v->model->store, j, token, &c))
            return scene_fail(s, at, "Invalid condition");
        argand_condition_destroy(c);
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_COMMAND: {
        const uint32_t op = argand_json_field(j, token, "op");
        if (t->type != ARGAND_JSON_OBJECT || op == ARGAND_JSON_NONE || argand_json_string(j, op, text, sizeof text, NULL) || !find_op(s, text))
            return scene_fail(s, at, "Command object with a registered op required");
        if (find_op(s, text)->op.flags & ARGAND_SCENE_OP_TOP_LEVEL) return scene_fail(s, at, "Operation cannot be nested");
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_MAP: {
        if (t->type != ARGAND_JSON_OBJECT) return scene_fail(s, at, "Object required");
        const size_t max = f->max_items ? f->max_items : STOCK_ITEMS;
        if (t->count < f->min_items || t->count > max) return scene_fail(s, at, "Member count out of range");
        for (uint32_t key = token + 1; key < t->next; key = argand_json_token(j, key + 1)->next) {
            char name[96], where[SCENE_ERROR_BYTES];
            if (argand_json_string(j, key, name, sizeof name, NULL)) return scene_fail(s, at, "Invalid key");
            snprintf(where, sizeof where, "%s.%s", at, name);
            const ArgandResult r = validate_field(v, &f->fields[0], j, key + 1, where);
            if (r) return r;
        }
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_CALLBACK: {
        char name[96];
        uint32_t params;
        if (!callback_name(j, token, name, sizeof name, &params)) return scene_fail(s, at, "Callback name or {callback, params} required");
        const CallbackEntry *c = find_callback(s, name);
        if (!c || strcmp(callback_kind_name(c->callback.kind, c->callback.signature), f->choices))
            return scene_fail(s, at, "No registered callback of this kind");
        if (params != ARGAND_JSON_NONE && !c->callback.make) return scene_fail(s, at, "Callback takes no parameters");
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_TUPLE: {
        if (t->type != ARGAND_JSON_ARRAY || t->count != f->field_count) return scene_fail(s, at, "Tuple of the declared length required");
        uint32_t item = token + 1;
        for (uint32_t k = 0; k < t->count; k++, item = argand_json_token(j, item)->next) {
            char where[SCENE_ERROR_BYTES];
            snprintf(where, sizeof where, "%s[%u]", at, k);
            const ArgandResult r = validate_field(v, &f->fields[k], j, item, where);
            if (r) return r;
        }
        return ARGAND_RESULT_OK;
    }
    case ARGAND_SCENE_RESOURCE: {
        const Resource *res = argand_json_string(j, token, text, sizeof text, NULL) ? NULL : find_resource(v->model, text);
        if (!res) return scene_fail(s, at, "Unknown resource: create dependencies before consumers");
        if (!word_in(f->choices, res->op)) return scene_fail(s, at, "Resource of another kind");
        return ARGAND_RESULT_OK;
    }
    }
    return scene_fail(s, at, "Unsupported field type");
}

static ArgandResult validate_field(Validate *v, const ArgandSceneField *f, const ArgandJson *j, uint32_t token, const char *at)
{
    ArgandScene *s = v->scene;
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (t->type == ARGAND_JSON_NULL && (f->flags & ARGAND_SCENE_NULLABLE)) return ARGAND_RESULT_OK;
    if (is_expression(j, token) && (v->dynamic || (f->flags & ARGAND_SCENE_DYNAMIC))) {
        ArgandExpression *e;
        if (scene_expression_compile(s, v->model->store, ARGAND_EXPRESSION_DATA, j,
                                  argand_json_field(j, token, "expression"), &e))
            return scene_fail(s, at, "Invalid expression");
        argand_expression_destroy(e);
        v->found = true;
        return ARGAND_RESULT_OK;
    }
    if (f->flags & ARGAND_SCENE_LIST) {
        if (t->type != ARGAND_JSON_ARRAY) return scene_fail(s, at, "Array required");
        const size_t max = f->max_items ? f->max_items : STOCK_ITEMS;
        if (t->count < f->min_items || t->count > max) return scene_fail(s, at, "Array length out of range");
        uint32_t item = token + 1;
        for (uint32_t k = 0; k < t->count; k++, item = argand_json_token(j, item)->next) {
            char where[SCENE_ERROR_BYTES];
            snprintf(where, sizeof where, "%s[%u]", at, k);
            const ArgandResult r = validate_scalar(v, f, j, item, where);
            if (r) return r;
        }
        return ARGAND_RESULT_OK;
    }
    return validate_scalar(v, f, j, token, at);
}

static const ArgandSceneField *table_find(const ArgandSceneField *fields, size_t count, const char *name)
{
    for (size_t i = 0; i < count; i++) if (!strcmp(fields[i].name, name)) return &fields[i];
    return NULL;
}

static void field_location(char where[SCENE_ERROR_BYTES], const char *at, const char *field)
{
    const size_t capacity = SCENE_ERROR_BYTES - 1;
    size_t length = 0;
    while (length < capacity && *at) where[length++] = *at++;
    if (length < capacity) where[length++] = '.';
    while (length < capacity && *field) where[length++] = *field++;
    where[length] = '\0';
}

/* enter, and leave, which has its fields unless it says to go back on enter. */
static ArgandResult validate_move(Validate *v, const ArgandSceneField *f, const ArgandJson *j, uint32_t token, const char *at)
{
    ArgandScene *s = v->scene;
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (t->type == ARGAND_JSON_NULL) return ARGAND_RESULT_OK;
    if (f->type == ARGAND_SCENE_JSON) {
        if (argand_json_string_equal(j, token, "reversed")) return ARGAND_RESULT_OK;
        if (t->type != ARGAND_JSON_OBJECT) return scene_fail(s, at, "Object or reversed required");
    }
    v->found = is_expression(j, token);
    const ArgandResult r = v->found ? ARGAND_RESULT_OK : validate_object(v, move_fields, sizeof move_fields / sizeof *move_fields, NULL, 0, j, token, at, false, true);
    return !r && v->found ? scene_fail(s, at, "This is said once, not by an expression") : r;
}

ArgandResult scene_look_check(ArgandScene *s, const ArgandJson *j, uint32_t token, const char *at)
{
    Validate v = {.scene = s};
    const ArgandSceneField enter = {.name = "enter", .type = ARGAND_SCENE_OBJECT};
    const ArgandJsonToken *t = argand_json_token(j, token);
    return t && t->type == ARGAND_JSON_OBJECT ? validate_move(&v, &enter, j, token, at) : scene_fail(s, at, "Object required");
}

static ArgandResult validate_object(Validate *v, const ArgandSceneField *fields, size_t count, const ArgandSceneField *extra,
                                    size_t extra_count, const ArgandJson *j, uint32_t token, const char *at, bool skip_op,
                                    bool check_required)
{
    ArgandScene *s = v->scene;
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t || t->type != ARGAND_JSON_OBJECT) return scene_fail(s, at, "Object required");
    for (uint32_t key = token + 1; key < t->next; key = argand_json_token(j, key + 1)->next) {
        char name[96], where[SCENE_ERROR_BYTES];
        if (argand_json_string(j, key, name, sizeof name, NULL)) return scene_fail(s, at, "Unknown field");
        if (skip_op && !strcmp(name, "op")) continue;
        const ArgandSceneField *f = table_find(fields, count, name);
        if (!f) f = table_find(extra, extra_count, name);
        field_location(where, at, name);
        if (!f) return scene_fail(s, where, "Unknown field");
        const bool found = v->found;
        const bool there = f == table_find(common_fields + REALIZED_COUNT, SHOWN_COUNT, name);
        const bool moves = there && (f->type == ARGAND_SCENE_OBJECT || f->type == ARGAND_SCENE_JSON);
        const ArgandResult r = moves ? validate_move(v, f, j, key + 1, where) : validate_field(v, f, j, key + 1, where);
        if (r) return r;
        /* Whether an element is there changes nothing of what it is made from. */
        if (there) v->found = found;
    }
    if (check_required) {
        for (int pass = 0; pass < 2; pass++) {
            const ArgandSceneField *table = pass ? extra : fields;
            const size_t n = pass ? extra_count : count;
            for (size_t i = 0; i < n; i++)
                if ((table[i].flags & ARGAND_SCENE_REQUIRED) && argand_json_field(j, token, table[i].name) == ARGAND_JSON_NONE) {
                    char where[SCENE_ERROR_BYTES];
                    field_location(where, at, table[i].name);
                    return scene_fail(s, where, "Required field missing");
                }
        }
    }
    return ARGAND_RESULT_OK;
}

/* ---- resolution: fallbacks and expressions into a normalized object ---- */

typedef struct Resolve {
    ArgandScene *scene;
    Model *model;
    ArgandJsonWriter *out;
    const char *at;
    bool element;   /* Element fields accept expressions everywhere. */
    bool drawn;     /* A material, a hook or a formula draws the element: it needs no ink of ours. */
    bool stock;     /* What is resolved is a field's own ink, which may name roles. */
    bool beyond;    /* A spring took one of its numbers past the keys of its track. */
    bool moves;     /* An expression read the time, or what a part shows. */
} Resolve;

/* An ink that a field takes when the document names none is written in roles of the scene's palette ("$text"), as a
 * pack's colors are. */
static bool names_role(const ArgandSceneField *f)
{
    return f->fallback && (f->type == ARGAND_SCENE_COLOR || (f->type == ARGAND_SCENE_OBJECT && f->fields == style_fields)) && strstr(f->fallback, "\"$");
}

/* The palette a scene is made in: the one its look names, else the first, as for a placed component. */
static ArgandResult write_role(Resolve *r, const ArgandJson *j, uint32_t token)
{
    ArgandPagePalette page;
    const char *const made = r->model->look.made;
    if (!scene_named_palette(made[0] ? made : "velvet", &page)) return scene_fail(r->scene, r->at, "The scene's palette is unknown");
    for (int i = 0; i < ARGAND_PAGE_ROLES; i++) {
        char name[16], color[8];
        snprintf(name, sizeof name, "$%s", argand_page_role_name((ArgandPageRole)i));
        if (!argand_json_string_equal(j, token, name)) continue;
        snprintf(color, sizeof color, "#%02x%02x%02x", page.roles[i].red, page.roles[i].green, page.roles[i].blue);
        return argand_json_write_text(r->out, color);
    }
    return scene_fail(r->scene, r->at, "Invalid field fallback");
}

static ArgandResult resolve_object(Resolve *r, const ArgandSceneField *fields, size_t count, const ArgandSceneField *extra,
                                   size_t extra_count, const ArgandJson *j, uint32_t token);

/* One channel of a moving color: its expression evaluated to a number. */
static ArgandResult resolve_channel(Resolve *r, const ArgandJson *j, uint32_t token)
{
    ArgandScene *s = r->scene;
    if (!is_expression(j, token)) return argand_json_write_raw(r->out, argand_json_span(j, token));
    ArgandExpression *e;
    if (scene_expression_compile(s, r->model->store, ARGAND_EXPRESSION_DATA, j,
                              argand_json_field(j, token, "expression"), &e))
        return scene_fail(s, r->at, "Expression no longer compiles");
    r->moves |= argand_expression_moves(e) || argand_expression_live(e);
    ArgandJsonWriter *w;
    ArgandResult result = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    Model *saved = s->eval;
    s->eval = r->model;
    s->hold = true;
    if (!result) result = argand_expression_evaluate(e, r->model->store, NULL, scene_host(s), w);
    s->hold = false;
    s->eval = saved;
    argand_expression_destroy(e);
    ArgandJson *value = NULL;
    if (!result) result = parse(s, argand_json_writer_view(w), &value);
    argand_json_writer_destroy(w);
    if (!result && argand_json_token(value, 0)->type != ARGAND_JSON_NUMBER) result = ARGAND_RESULT_INVALID_ARGUMENT;
    if (!result) result = argand_json_write_number(r->out, argand_json_token(value, 0)->number);
    argand_json_destroy(value);
    return result ? scene_fail(s, r->at, "Color channel evaluation failed") : ARGAND_RESULT_OK;
}

/* A moving color as a plain one: every channel and the alpha a number. */
static ArgandResult resolve_color(Resolve *r, const ArgandJson *j, uint32_t token)
{
    if (r->stock) return write_role(r, j, token);
    if (!color_moves(j, token)) return argand_json_write_raw(r->out, argand_json_span(j, token));
    argand_json_write_begin(r->out, '{');
    for (uint32_t key = argand_json_first(j, token); key != ARGAND_JSON_NONE; key = argand_json_after(j, token, key)) {
        char name[16];
        if (argand_json_string(j, key, name, sizeof name, NULL)) name[0] = 0;
        argand_json_write_key(r->out, name);
        ArgandResult result = ARGAND_RESULT_OK;
        if (!strcmp(name, "channels")) {
            argand_json_write_begin(r->out, '[');
            for (uint32_t item = argand_json_first(j, key + 1); !result && item != ARGAND_JSON_NONE; item = argand_json_after(j, key + 1, item))
                result = resolve_channel(r, j, item);
            if (!result) result = argand_json_write_end(r->out);
        } else result = resolve_channel(r, j, key + 1);
        if (result) return result;
    }
    return argand_json_write_end(r->out);
}

/* What a spring took past a field's least or greatest value stands there; what nobody moved is refused as ever. */
static ArgandResult bring_inside(ArgandScene *s, const ArgandSceneField *f, ArgandJsonWriter *w, ArgandJson **value)
{
    const ArgandJsonToken *t = argand_json_token(*value, 0);
    if ((f->type != ARGAND_SCENE_NUMBER && f->type != ARGAND_SCENE_INTEGER) || !(f->flags & ARGAND_SCENE_BOUNDED) ||
        t->type != ARGAND_JSON_NUMBER || (t->number >= f->minimum && t->number <= f->maximum)) return ARGAND_RESULT_OK;
    const double inside = t->number < f->minimum ? f->minimum : f->maximum;
    argand_json_destroy(*value);
    *value = NULL;
    argand_json_writer_reset(w);
    const ArgandResult result = argand_json_write_number(w, inside);
    return result ? result : parse(s, argand_json_writer_view(w), value);
}

static ArgandResult resolve_value(Resolve *r, const ArgandSceneField *f, const ArgandJson *j, uint32_t token)
{
    ArgandScene *s = r->scene;
    if (is_expression(j, token) && (r->element || (f->flags & ARGAND_SCENE_DYNAMIC))) {
        ArgandExpression *e;
        if (scene_expression_compile(s, r->model->store, ARGAND_EXPRESSION_DATA, j,
                                  argand_json_field(j, token, "expression"), &e))
            return scene_fail(s, r->at, "Expression no longer compiles");
        r->moves |= argand_expression_moves(e) || argand_expression_live(e);
        ArgandJsonWriter *w = NULL;
        ArgandResult result = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
        Model *saved = s->eval;
        s->eval = r->model;
        s->beyond = false;
        ArgandExpressionIntent view;
        /* What an element is told is worked out again later, when the event is gone. */
        if (!result) result = argand_expression_evaluate(e, r->model->store, r->element ? NULL : scene_fired(s, r->model, &view), scene_host(s), w);
        s->eval = saved;
        argand_expression_destroy(e);
        ArgandJson *value = NULL;
        if (!result) result = parse(s, argand_json_writer_view(w), &value);
        if (!result && s->beyond) {
            r->beyond = true;
            result = bring_inside(s, f, w, &value);
        }
        argand_json_writer_destroy(w);
        if (result) return scene_fail(s, r->at, "Expression evaluation failed");
        Validate v = {s, r->model, false, false};
        ArgandSceneField plain = *f;
        plain.flags &= ~(uint32_t)ARGAND_SCENE_DYNAMIC;
        char where[SCENE_ERROR_BYTES];
        snprintf(where, sizeof where, "%s.%s", r->at, f->name);
        result = validate_field(&v, &plain, value, 0, where);
        const bool element = r->element;
        r->element = false;
        if (!result) result = resolve_value(r, &plain, value, 0);
        r->element = element;
        argand_json_destroy(value);
        return result;
    }
    const ArgandJsonToken *t = argand_json_token(j, token);
    if ((f->flags & ARGAND_SCENE_LIST) && t->type == ARGAND_JSON_ARRAY && (f->type == ARGAND_SCENE_TUPLE || f->type == ARGAND_SCENE_OBJECT)) {
        ArgandSceneField item = *f;
        item.flags &= ~(uint32_t)(ARGAND_SCENE_LIST | ARGAND_SCENE_DYNAMIC);
        argand_json_write_begin(r->out, '[');
        for (uint32_t at = argand_json_first(j, token); at != ARGAND_JSON_NONE; at = argand_json_after(j, token, at)) {
            const ArgandResult result = resolve_value(r, &item, j, at);
            if (result) return result;
        }
        return argand_json_write_end(r->out);
    }
    if (f->type == ARGAND_SCENE_TUPLE && t->type == ARGAND_JSON_ARRAY) {
        argand_json_write_begin(r->out, '[');
        uint32_t at = argand_json_first(j, token);
        for (size_t k = 0; k < f->field_count && at != ARGAND_JSON_NONE; k++, at = argand_json_after(j, token, at)) {
            const ArgandResult result = resolve_value(r, &f->fields[k], j, at);
            if (result) return result;
        }
        return argand_json_write_end(r->out);
    }
    if (f->type == ARGAND_SCENE_OBJECT && t->type == ARGAND_JSON_OBJECT && !(f->flags & ARGAND_SCENE_LIST))
        return resolve_object(r, f->fields, f->field_count, NULL, 0, j, token);
    if (f->type == ARGAND_SCENE_MAP && t->type == ARGAND_JSON_OBJECT) {
        argand_json_write_begin(r->out, '{');
        for (uint32_t key = argand_json_first(j, token); key != ARGAND_JSON_NONE; key = argand_json_after(j, token, key)) {
            char name[96];
            argand_json_string(j, key, name, sizeof name, NULL);
            argand_json_write_key(r->out, name);
            const ArgandResult result = resolve_value(r, &f->fields[0], j, key + 1);
            if (result) return result;
        }
        return argand_json_write_end(r->out);
    }
    if (f->type == ARGAND_SCENE_OBJECT && t->type == ARGAND_JSON_ARRAY) {
        argand_json_write_begin(r->out, '[');
        for (uint32_t item = argand_json_first(j, token); item != ARGAND_JSON_NONE; item = argand_json_after(j, token, item)) {
            const ArgandResult result = resolve_object(r, f->fields, f->field_count, NULL, 0, j, item);
            if (result) return result;
        }
        return argand_json_write_end(r->out);
    }
    if (f->type == ARGAND_SCENE_COLOR && r->element) {
        if ((f->flags & ARGAND_SCENE_LIST) && t->type == ARGAND_JSON_ARRAY) {
            argand_json_write_begin(r->out, '[');
            for (uint32_t item = argand_json_first(j, token); item != ARGAND_JSON_NONE; item = argand_json_after(j, token, item)) {
                const ArgandResult result = resolve_color(r, j, item);
                if (result) return result;
            }
            return argand_json_write_end(r->out);
        }
        return resolve_color(r, j, token);
    }
    return argand_json_write_raw(r->out, argand_json_span(j, token));
}

/* A part with two inks (a bar and what is left of it) gets both or none: one that names the first has said how it
 * looks. */
static bool inks_named(const ArgandSceneField *table, size_t count, const ArgandSceneField *field, const ArgandJson *j, uint32_t token)
{
    for (size_t i = 0; field->type == ARGAND_SCENE_OBJECT && i < count; i++)
        if (table[i].type == ARGAND_SCENE_OBJECT && names_role(&table[i]) && argand_json_field(j, token, table[i].name) != ARGAND_JSON_NONE) return true;
    return false;
}

static ArgandResult resolve_object(Resolve *r, const ArgandSceneField *fields, size_t count, const ArgandSceneField *extra,
                                   size_t extra_count, const ArgandJson *j, uint32_t token)
{
    argand_json_write_begin(r->out, '{');
    for (int pass = 0; pass < 2; pass++) {
        const ArgandSceneField *table = pass ? extra : fields;
        const size_t n = pass ? extra_count : count;
        for (size_t i = 0; i < n; i++) {
            const ArgandSceneField *f = &table[i];
            const uint32_t at = argand_json_field(j, token, f->name);
            if (at != ARGAND_JSON_NONE && argand_json_token(j, at)->type == ARGAND_JSON_NULL && (f->flags & ARGAND_SCENE_NULLABLE)) continue;
            if (at != ARGAND_JSON_NONE) {
                argand_json_write_key(r->out, f->name);
                const ArgandResult result = resolve_value(r, f, j, at);
                if (result) return result;
            } else if (f->fallback && !(names_role(f) && (r->drawn || inks_named(table, n, f, j, token)))) {
                ArgandJson *fallback;
                if (parse(r->scene, (ArgandByteView){f->fallback, strlen(f->fallback)}, &fallback))
                    return scene_fail(r->scene, r->at, "Invalid field fallback");
                argand_json_write_key(r->out, f->name);
                const bool stock = r->stock;
                r->stock = names_role(f);
                const ArgandResult result = resolve_value(r, f, fallback, 0);
                r->stock = stock;
                argand_json_destroy(fallback);
                if (result) return result;
            }
        }
    }
    argand_json_write_end(r->out);
    return argand_json_writer_status(r->out);
}

/* ---- argument views ---- */

/* An op reads its texts without a result to look at, so one that could not be read is asked about afterwards. */
static ArgandResult args_read(ArgandScene *s, const ArgandSceneArgs *a, const char *at)
{
    return a->text_refused ? scene_fail(s, at, "Out of memory for a text") : ARGAND_RESULT_OK;
}

static void args_release(ArgandSceneArgs *a)
{
    for (size_t i = 0; i < a->text_count; i++) argand_heap_free(&a->scene->allocator, a->texts[i]);
    argand_heap_free(&a->scene->allocator, a->texts);
    a->texts = NULL;
    a->text_count = a->text_capacity = 0;
}

static const ArgandSceneField *arg_field(const ArgandSceneArgs *a, const ArgandSceneField *fields, size_t count, const char *name)
{
    const ArgandSceneField *f = table_find(fields, count, name);
    return f ? f : (fields == a->fields ? table_find(common_fields, COMMON_COUNT, name) : NULL);
}

ArgandSceneArg argand_scene_get(const ArgandSceneArgs *args, const char *name)
{
    ArgandSceneArg arg = {.args = args, .field = NULL, .token = ARGAND_JSON_NONE, .item = false};
    if (!args || !name) return arg;
    arg.field = arg_field(args, args->fields, args->field_count, name);
    if (arg.field) arg.token = argand_json_field(args->json, args->object, name);
    return arg;
}

bool argand_scene_present(ArgandSceneArg arg) { return arg.args && arg.token != ARGAND_JSON_NONE; }

static const ArgandJsonToken *arg_token(ArgandSceneArg arg)
{
    return argand_scene_present(arg) ? argand_json_token(arg.args->json, arg.token) : NULL;
}

ArgandSceneArg argand_scene_member(ArgandSceneArg object, const char *name)
{
    ArgandSceneArg arg = {.args = object.args, .field = NULL, .token = ARGAND_JSON_NONE, .item = false};
    const ArgandJsonToken *t = arg_token(object);
    if (!t || t->type != ARGAND_JSON_OBJECT || !object.field || object.field->type != ARGAND_SCENE_OBJECT || !name) return arg;
    arg.field = table_find(object.field->fields, object.field->field_count, name);
    if (arg.field) arg.token = argand_json_field(object.args->json, object.token, name);
    return arg;
}

size_t argand_scene_items(ArgandSceneArg list)
{
    const ArgandJsonToken *t = arg_token(list);
    return t && t->type == ARGAND_JSON_ARRAY ? t->count : 0;
}

ArgandSceneArg argand_scene_item(ArgandSceneArg list, size_t index)
{
    const bool tuple = list.field && list.field->type == ARGAND_SCENE_TUPLE && (list.item || !(list.field->flags & ARGAND_SCENE_LIST));
    ArgandSceneArg arg = {.args = list.args, .field = list.field, .token = ARGAND_JSON_NONE, .item = !tuple};
    if (tuple) {
        arg.field = index < list.field->field_count ? &list.field->fields[index] : NULL;
        arg.item = false;
    }
    if (index >= argand_scene_items(list) || !arg.field) return arg;
    uint32_t item = list.token + 1;
    for (size_t k = 0; k < index; k++) item = argand_json_token(list.args->json, item)->next;
    arg.token = item;
    return arg;
}

double argand_scene_number(ArgandSceneArg arg)
{
    const ArgandJsonToken *t = arg_token(arg);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : 0;
}

int64_t argand_scene_integer(ArgandSceneArg arg) { return (int64_t)argand_scene_number(arg); }

bool argand_scene_bool(ArgandSceneArg arg)
{
    const ArgandJsonToken *t = arg_token(arg);
    return t && t->type == ARGAND_JSON_TRUE;
}

ArgandByteView argand_scene_text(ArgandSceneArg arg)
{
    const ArgandJsonToken *t = arg_token(arg);
    if (!t || t->type != ARGAND_JSON_STRING) return (ArgandByteView){"", 0};
    ArgandSceneArgs *a = (ArgandSceneArgs *)arg.args;
    if (a->text_count == a->text_capacity) {
        const size_t next = a->text_capacity ? a->text_capacity * 2 : 8;
        void **grown = (void **)argand_heap_resize(&a->scene->allocator, a->texts, next * sizeof *grown);
        if (!grown) {
            a->text_refused = true;
            return (ArgandByteView){"", 0};
        }
        a->texts = grown;
        a->text_capacity = next;
    }
    const size_t cap = t->end - t->start + 1;
    char *buffer = (char *)argand_heap_alloc(&a->scene->allocator, cap);
    size_t n;
    if (!buffer) a->text_refused = true;
    if (!buffer || argand_json_string(a->json, arg.token, buffer, cap, &n)) {
        argand_heap_free(&a->scene->allocator, buffer);
        return (ArgandByteView){"", 0};
    }
    a->texts[a->text_count++] = buffer;
    return (ArgandByteView){buffer, n};
}

ArgandGlyphStyle argand_scene_glyph_style(ArgandSceneArg arg)
{
    const ArgandByteView name = argand_scene_text(arg);
    char text[32];
    ArgandGlyphStyle style = ARGAND_GLYPHS_AS_DRAWN;
    if (name.data && name.count < sizeof text) {
        memcpy(text, name.data, name.count);
        text[name.count] = 0;
        if (argand_glyph_style_parse(text, &style)) style = ARGAND_GLYPHS_AS_DRAWN;
    }
    return style;
}

size_t argand_scene_choice(ArgandSceneArg arg)
{
    size_t index = 0;
    if (arg_token(arg) && arg.field && arg.field->choices) choice_index(arg.field->choices, arg.args->json, arg.token, &index);
    return index;
}

ArgandRgba argand_scene_color(ArgandSceneArg arg)
{
    ArgandRgba c = {0, 0, 0, 0};
    if (arg_token(arg)) color_of(arg.args->json, arg.token, &c);
    return c;
}

ArgandGlyph argand_scene_glyph(ArgandSceneArg arg)
{
    ArgandGlyph g = {.utf8 = {0}, .length = 0};
    if (arg_token(arg)) glyph_of(arg.args->json, arg.token, &g);
    return g;
}

const ArgandJson *argand_scene_json(ArgandSceneArg arg, uint32_t *token)
{
    if (!arg_token(arg)) return NULL;
    if (token) *token = arg.token;
    return arg.args->json;
}

/* ---- context ---- */

ArgandScene *argand_scene_context_scene(ArgandSceneContext *c) { return c ? c->scene : NULL; }
ArgandTree *argand_scene_context_tree(ArgandSceneContext *c) { return c ? c->scene->tree : NULL; }
ArgandTimeUs argand_scene_context_time(const ArgandSceneContext *c) { return c ? c->model->time : 0; }
ArgandTimeUs argand_scene_context_authored_time(const ArgandSceneContext *c) { return c && c->element ? c->element->authored_us : 0; }
const ArgandStore *argand_scene_context_store(const ArgandSceneContext *c) { return c ? c->model->store : NULL; }
const char *argand_scene_context_element(const ArgandSceneContext *c) { return c && c->element ? c->element->id : NULL; }
ArgandNodeId argand_scene_context_parent(const ArgandSceneContext *c) { return c ? c->parent : (ArgandNodeId){0}; }

ArgandResult argand_scene_context_fail(ArgandSceneContext *c, const char *at, const char *message)
{
    if (!c) return ARGAND_RESULT_INVALID_ARGUMENT;
    char where[SCENE_ERROR_BYTES];
    snprintf(where, sizeof where, "%s%s%s", c->at ? c->at : "$", at ? "." : "", at ? at : "");
    c->failed = true;
    return scene_fail(c->scene, where, message ? message : "Operation failed");
}

ArgandResult argand_scene_context_command(ArgandSceneContext *c, ArgandByteView json)
{
    if (!c || c->element) return ARGAND_RESULT_WRONG_PHASE;
    return scene_run_text(c->scene, c->model, json, c->at);
}

ArgandNodeId argand_scene_context_node(const ArgandSceneContext *c)
{
    if (!c || !c->element || c->element->fresh || !node_alive(c->scene, c->element->node)) return (ArgandNodeId){0};
    return c->element->node;
}

/* A node mounted again lands after its siblings. Siblings the scene created
 * later go back after it, through a temporary container, so the sibling
 * order of scene elements stays their creation order. */
static ArgandResult keep_order(ArgandSceneContext *c)
{
    ArgandScene *s = c->scene;
    Model *m = c->model;
    const Element *e = c->element;
    if (!c->parent.tree) return ARGAND_RESULT_OK;
    bool later = false;
    for (size_t i = 0; i < m->element_count && !later; i++) {
        const Element *o = m->elements[i];
        later = o != e && o->order > e->order && o->parent && e->parent && !strcmp(o->parent, e->parent) &&
                !o->fresh && node_alive(s, o->node);
    }
    if (!later) return ARGAND_RESULT_OK;
    ArgandNodeId hold;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK};
    ArgandResult r = argand_box_layout_mount(s->tree, c->parent, (ArgandMountOptions){.enabled = false, .focusable = false, .hit_testable = false}, &box, &hold);
    if (r) return scene_fail(s, e->id, "Siblings cannot be reordered under this parent");
    for (int pass = 0; pass < 2 && !r; pass++)
        for (size_t i = 0; i < m->element_count && !r; i++) {
            const Element *o = m->elements[i];
            if (o != e && o->order > e->order && o->parent && e->parent && !strcmp(o->parent, e->parent) && !o->fresh &&
                node_alive(s, o->node))
                r = argand_tree_move(s->tree, o->node, pass ? c->parent : hold);
        }
    const ArgandResult removed = argand_tree_remove(s->tree, hold);
    return r ? r : removed;
}

ArgandResult argand_scene_context_bind(ArgandSceneContext *c, ArgandNodeId node)
{
    if (!c || !c->element || !node_alive(c->scene, node)) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* First mounts run in creation order. Only replacing a previous node
     * can displace existing descendants or put it after later siblings. */
    const bool replaced = c->element->bound_before && !same_node(c->element->node, node);
    if (replaced) {
        Model *m = c->model;
        for (size_t i = 0; i < m->element_count; i++) {
            for (Element *p = m->elements[i]; p && p->parent; p = scene_element(m, p->parent))
                if (!strcmp(p->parent, c->element->id)) { m->elements[i]->fresh = true; break; }
        }
    }
    c->element->node = node;
    c->element->fresh = false;
    c->element->bound_before = true;
    return replaced ? keep_order(c) : ARGAND_RESULT_OK;
}

ArgandMountOptions argand_scene_context_mount(const ArgandSceneContext *c)
{
    ArgandMountOptions o = {.enabled = true, .focusable = false, .hit_testable = false};
    if (!c || !c->args) return o;
    o.enabled = argand_scene_bool(argand_scene_get(c->args, "enabled"));
    o.focusable = argand_scene_bool(argand_scene_get(c->args, "focusable"));
    o.hit_testable = argand_scene_bool(argand_scene_get(c->args, "hitTestable"));
    return o;
}

ArgandResult argand_scene_context_memory(ArgandSceneContext *c, size_t bytes, void (*release)(void *), void **out)
{
    if (!c || !c->element || !out || !bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandScene *s = c->scene;
    Memory *m = c->element->memory;
    if (m && m->size >= bytes) { *out = m->data; return ARGAND_RESULT_OK; }
    if (m) return ARGAND_RESULT_WRONG_PHASE;
    m = (Memory *)argand_heap_zalloc(&s->allocator, sizeof *m);
    if (!m || !(m->data = argand_heap_zalloc(&s->allocator, bytes))) {
        argand_heap_free(&s->allocator, m);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    m->size = bytes;
    m->refs = 1;
    m->release = release;
    c->element->memory = m;
    *out = m->data;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_context_lookup(const ArgandSceneContext *c, const char *id, ArgandNodeId *out)
{
    const Element *e = c && id && out ? scene_element(c->model, id) : NULL;
    if (!e) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (e->fresh || !node_alive(c->scene, e->node)) return ARGAND_RESULT_WRONG_PHASE;
    *out = e->node;
    return ARGAND_RESULT_OK;
}

size_t argand_scene_context_element_count(const ArgandSceneContext *c)
{
    return c && c->model ? c->model->element_count : 0;
}

const char *argand_scene_context_element_at(const ArgandSceneContext *c, size_t index, const char **op)
{
    if (!c || !c->model || index >= c->model->element_count) return NULL;
    if (op) *op = c->model->elements[index]->op;
    return c->model->elements[index]->id;
}

ArgandResult argand_scene_context_authored(const ArgandSceneContext *c, const char *id, const ArgandJson **json, const char **op)
{
    const Element *e = c && id && json ? scene_element(c->model, id) : NULL;
    if (!e) return ARGAND_RESULT_INVALID_ARGUMENT;
    *json = e->args;
    if (op) *op = e->op;
    return ARGAND_RESULT_OK;
}

const ArgandSceneCallback *argand_scene_context_callback(ArgandSceneContext *c, ArgandSceneArg arg)
{
    char name[96];
    if (!c || !arg_token(arg) || !callback_name(arg.args->json, arg.token, name, sizeof name, NULL)) return NULL;
    return use_callback(c->scene, name);
}

const ArgandSceneCallback *scene_known_callback(ArgandSceneContext *c, ArgandSceneArg arg)
{
    char name[96];
    if (!c || !arg_token(arg) || !callback_name(arg.args->json, arg.token, name, sizeof name, NULL)) return NULL;
    return argand_scene_find_callback(c->scene, name);
}

const Resource *scene_resource_at(const Model *m, const ArgandJson *j, uint32_t token) { return find_resource_at(m, j, token); }

static ArgandResult instantiate(ArgandScene *s, Instances *into, const ArgandSceneArgs *element, const ArgandSceneCallback *cb,
                                const ArgandJson *j, uint32_t params, void **out)
{
    if (!cb->make) { *out = cb->user; return ARGAND_RESULT_OK; }
    void *instance = NULL;
    if (cb->make(cb->user, element, params == ARGAND_JSON_NONE ? NULL : j, params, &instance)) return ARGAND_RESULT_CALLBACK_FAILED;
    Shared *o = shared_new(s, instance, NULL, cb->release, cb->user);
    Shared **grown = o && into ? (Shared **)argand_heap_resize(&s->allocator, into->items, (into->count + 1) * sizeof *grown) : NULL;
    if (!grown) {
        if (o) shared_drop(s, o);
        else if (cb->release) cb->release(cb->user, instance);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    into->items = grown;
    into->items[into->count++] = o;
    *out = instance;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_context_instance(ArgandSceneContext *c, ArgandSceneArg arg, const ArgandSceneCallback **callback, void **instance)
{
    char name[96];
    uint32_t params;
    if (!c || !instance || !arg_token(arg) || !callback_name(arg.args->json, arg.token, name, sizeof name, &params))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSceneCallback *cb = use_callback(c->scene, name);
    if (!cb) return argand_scene_context_fail(c, arg.field ? arg.field->name : NULL, "Unknown callback");
    if (callback) *callback = cb;
    const ArgandResult r = instantiate(c->scene, c->instances, c->args, cb, arg.args->json, params, instance);
    return r ? argand_scene_context_fail(c, arg.field ? arg.field->name : NULL, "Callback rejected its parameters") : r;
}

static void heap_release(void *user, void *data) { argand_heap_free((const ArgandAllocator *)user, data); }

ArgandResult argand_scene_context_keep(ArgandSceneContext *c, size_t bytes, void **out)
{
    if (!c || !out || !c->instances) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandScene *s = c->scene;
    void *data = argand_heap_zalloc(&s->allocator, bytes ? bytes : 1);
    Shared *o = data ? shared_new(s, data, NULL, heap_release, &s->allocator) : NULL;
    Shared **grown = o ? (Shared **)argand_heap_resize(&s->allocator, c->instances->items, (c->instances->count + 1) * sizeof *grown) : NULL;
    if (!grown) {
        if (o) shared_drop(s, o);
        else argand_heap_free(&s->allocator, data);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    c->instances->items = grown;
    c->instances->items[c->instances->count++] = o;
    *out = data;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_context_resource(ArgandSceneContext *c, ArgandSceneArg arg, void **object, const char **op)
{
    if (!c || !object || !arg_token(arg) || argand_json_token(arg.args->json, arg.token)->type != ARGAND_JSON_STRING)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const Resource *r = find_resource_at(c->model, arg.args->json, arg.token);
    if (!r) return argand_scene_context_fail(c, arg.field ? arg.field->name : NULL, "Unknown resource");
    *object = r->object->data;
    if (op) *op = r->op;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_context_provide(ArgandSceneContext *c, void *object, void (*destroy)(void *))
{
    if (!c || !c->resource || c->provided) return ARGAND_RESULT_WRONG_PHASE;
    if (!(c->provided = shared_new(c->scene, object, destroy, NULL, NULL))) {
        if (destroy) destroy(object);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_name_node(ArgandScene *scene, ArgandNodeId node, const char *name)
{
    if (!scene || !node.tree || (name && name[0] && !scene_text_valid_id(scene, name))) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t i = 0;
    while (i < scene->host_name_count && !same_node(scene->host_names[i].node, node)) i++;
    if (!name || !name[0]) {
        if (i < scene->host_name_count) {
            argand_heap_free(&scene->allocator, scene->host_names[i].name);
            scene->host_names[i] = scene->host_names[--scene->host_name_count];
        }
        return ARGAND_RESULT_OK;
    }
    for (size_t k = 0; k < scene->host_name_count; k++)
        if (k != i && !strcmp(scene->host_names[k].name, name)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!node_alive(scene, node)) return ARGAND_RESULT_INVALID_ARGUMENT;
    char *kept = argand_heap_strndup(&scene->allocator, name, strlen(name));
    if (!kept) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (i == scene->host_name_count) {
        struct HostName *grown = (struct HostName *)argand_heap_resize(&scene->allocator, scene->host_names, (i + 1) * sizeof *grown);
        if (!grown) { argand_heap_free(&scene->allocator, kept); return ARGAND_RESULT_ALLOCATION_FAILED; }
        scene->host_names = grown;
        scene->host_names[i].name = NULL;
        scene->host_name_count++;
    }
    argand_heap_free(&scene->allocator, scene->host_names[i].name);
    scene->host_names[i].node = node;
    scene->host_names[i].name = kept;
    return ARGAND_RESULT_OK;
}

/* ---- running commands ---- */

/* Whether a field of a command names an element the scene does not have. */
static bool lacks(ArgandScene *s, const Model *m, const ArgandJson *j, uint32_t token, const char *field)
{
    const uint32_t at = argand_json_field(j, token, field);
    char *id = NULL;
    if (at == ARGAND_JSON_NONE || scene_text_copy(s, j, at, &id)) return false;
    const bool lacking = scene_text_valid_id(s, id) && !scene_element(m, id);
    scene_text_free(s, id);
    return lacking;
}

static bool rooted(const Model *m)
{
    for (size_t i = 0; i < m->element_count; i++) if (!m->elements[i]->parent) return true;
    return false;
}

/* Keep what a rule says of an element that is not there, the last value of
 * each field: values for a hidden part or, with a parent, a part shown
 * inside a page that is hidden. */
static ArgandResult keep(ArgandScene *s, Model *m, const char *id, const char *parent, const ArgandJson *j, uint32_t token, const char *at)
{
    const Kept *k = kept_find(m, id, parent != NULL);
    if (!k && m->kept_count / 2 >= s->options.elements) return scene_fail(s, at, "Element capacity reached");
    ArgandJson *old = NULL;
    const ArgandResult r = k ? parse(s, (ArgandByteView){k->command, strlen(k->command)}, &old) : ARGAND_RESULT_OK;
    if (r) return r;
    char op[96], was[96] = "";
    argand_json_string(j, argand_json_field(j, token, "op"), op, sizeof op, NULL);
    if (old) argand_json_string(old, argand_json_field(old, 0, "op"), was, sizeof was, NULL);
    ArgandJsonWriter *w = s->scratch;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    for (int pass = strcmp(op, was) ? 1 : 0; pass < 2; pass++) {
        const ArgandJson *from = pass ? j : old;
        const uint32_t top = pass ? token : 0;
        for (uint32_t key = argand_json_first(from, top); key != ARGAND_JSON_NONE; key = argand_json_after(from, top, key)) {
            char name[96];
            argand_json_string(from, key, name, sizeof name, NULL);
            if (!pass && argand_json_field(j, token, name) != ARGAND_JSON_NONE) continue;
            argand_json_write_key(w, name);
            argand_json_write_raw(w, argand_json_span(from, key + 1));
        }
    }
    argand_json_write_end(w);
    argand_json_destroy(old);
    if (argand_json_writer_status(w)) return scene_fail(s, at, "Element arguments too large");
    const ArgandByteView text = argand_json_writer_view(w);
    return kept_put(s, m, id, parent, argand_heap_strndup(&s->allocator, text.data, text.count));
}

static ArgandResult run_element(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at);

/* Run what was kept for an element, unless the element refused it before,
 * or e, the element as made, is another one under the same id. */
static ArgandResult kept_run(ArgandScene *s, Model *m, const Kept *k, const Element *e)
{
    if (k->refused) return ARGAND_RESULT_OK;
    ArgandJson *j;
    ArgandResult r = parse(s, (ArgandByteView){k->command, strlen(k->command)}, &j);
    if (r) return r;
    char name[96];
    const size_t room = strlen(k->id) + 9;
    char *at = (char *)argand_heap_alloc(&s->allocator, room);
    if (!at) { argand_json_destroy(j); return ARGAND_RESULT_ALLOCATION_FAILED; }
    snprintf(at, room, "element %s", k->id);
    const OpEntry *op = argand_json_string(j, argand_json_field(j, 0, "op"), name, sizeof name, NULL) ? NULL : find_op(s, name);
    if (op && (!e || !strcmp(e->op, op->name))) r = run_element(s, m, op, j, 0, at);
    argand_heap_free(&s->allocator, at);
    argand_json_destroy(j);
    return r;
}

/* Make the parts that were shown while their page was hidden, once the
 * commands that show the page have all run. */
static ArgandResult kept_settle(ArgandScene *s, Model *m)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < m->kept_count && !r;) {
        if (!m->kept[i].parent || !scene_element(m, m->kept[i].parent)) { i++; continue; }
        if (m->kept[i].refused) kept_hide(s, m, m->kept[i].id);
        else {
            Kept k = kept_take(m, &m->kept[i]);
            r = kept_run(s, m, &k, NULL);
            kept_clear(s, &k);
        }
        i = 0;
    }
    return r;
}

/* Whether a command colors a panel anew by a material that fills, and says
 * nothing of the panel's own fill: an earlier fill would lie over it. */
static bool fills_anew(const Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token)
{
    const uint32_t at = argand_json_field(j, token, "material");
    if (strcmp(op->name, "panel") || at == ARGAND_JSON_NONE || argand_json_token(j, at)->type != ARGAND_JSON_STRING)
        return false;
    const Resource *r = find_resource_at(m, j, at);
    return r && r->args && !strcmp(r->op, "material") && argand_json_field(r->args, 0, "fill") != ARGAND_JSON_NONE;
}

static ArgandResult run_element_as(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at,
                                   char *id, char *parent);

/* The element's id and parent are read into text as long as they are, and the element made or changed with them. */
static ArgandResult run_element(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at)
{
    const uint32_t id_at = argand_json_field(j, token, "id"), parent_at = argand_json_field(j, token, "parent");
    const size_t id_room = id_at == ARGAND_JSON_NONE ? 1 : argand_json_span(j, id_at).count + 1;
    const size_t parent_room = parent_at == ARGAND_JSON_NONE ? 1 : argand_json_span(j, parent_at).count + 1;
    char *id = (char *)argand_heap_zalloc(&s->allocator, id_room), *parent = (char *)argand_heap_zalloc(&s->allocator, parent_room);
    ArgandResult r = id && parent ? run_element_as(s, m, op, j, token, at, id, parent) : ARGAND_RESULT_ALLOCATION_FAILED;
    argand_heap_free(&s->allocator, id);
    argand_heap_free(&s->allocator, parent);
    return r;
}

static ArgandResult run_element_as(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at,
                                   char *id, char *parent)
{
    const size_t id_room = argand_json_field(j, token, "id") == ARGAND_JSON_NONE ? 1 : argand_json_span(j, argand_json_field(j, token, "id")).count + 1;
    const size_t parent_room = argand_json_field(j, token, "parent") == ARGAND_JSON_NONE ? 1 : argand_json_span(j, argand_json_field(j, token, "parent")).count + 1;
    /* A rule shows a part inside a page that is hidden: it waits for the page. */
    const bool waits = s->in_trigger && lacks(s, m, j, token, "parent") && lacks(s, m, j, token, "id");
    if (waits) argand_json_string(j, argand_json_field(j, token, "parent"), parent, parent_room, NULL);
    s->awaited = waits ? parent : NULL;
    Validate v = {s, m, true, false};
    ArgandResult r = validate_object(&v, op->op.fields, op->op.field_count, common_fields, COMMON_COUNT, j, token, at, true, false);
    s->awaited = NULL;
    if (r) return r;
    char where[SCENE_ERROR_BYTES];
    snprintf(where, sizeof where, "%s.id", at);
    if (argand_json_field(j, token, "id") == ARGAND_JSON_NONE) return scene_fail(s, where, "Required field missing");
    const uint32_t parent_token = argand_json_field(j, token, "parent");
    if (argand_json_token(j, argand_json_field(j, token, "id"))->type != ARGAND_JSON_STRING ||
        (parent_token != ARGAND_JSON_NONE && argand_json_token(j, parent_token)->type != ARGAND_JSON_STRING))
        return scene_fail(s, at, "id and parent are literal strings");
    if (argand_json_string(j, argand_json_field(j, token, "id"), id, id_room, NULL) || !scene_text_valid_id(s, id))
        return scene_fail(s, where, "Invalid element id: 1 or more of A-Z a-z 0-9 _ - ., as long as the scene allows (id_bytes)");
    const uint32_t parent_at = argand_json_field(j, token, "parent");
    if (parent_at != ARGAND_JSON_NONE) argand_json_string(j, parent_at, parent, parent_room, NULL);
    Element *e = scene_element(m, id);
    /* A scene has one root. Where it is there, an element without a parent
     * that the scene does not have is a hidden part: a rule that sets a value
     * of it sets it for when it is shown. */
    if (!e && s->in_trigger && parent_at == ARGAND_JSON_NONE && rooted(m)) return keep(s, m, id, NULL, j, token, at);
    if (waits && strcmp(parent, id)) return keep(s, m, id, parent, j, token, at);
    const bool made = !e;
    /* Merge the command's members over the authored ones. */
    ArgandJsonWriter *w = s->scratch;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    if (e) {
        if (strcmp(e->op, op->name)) return scene_fail(s, where, "Element exists with another op");
        if (parent_at != ARGAND_JSON_NONE && strcmp(parent, e->parent ? e->parent : ""))
            return scene_fail(s, at, "An element's parent cannot change");
        const bool anew = fills_anew(m, op, j, token);
        for (uint32_t key = argand_json_first(e->args, 0); key != ARGAND_JSON_NONE; key = argand_json_after(e->args, 0, key)) {
            char name[96];
            argand_json_string(e->args, key, name, sizeof name, NULL);
            if (argand_json_field(j, token, name) != ARGAND_JSON_NONE || (anew && !strcmp(name, "fill"))) continue;
            argand_json_write_key(w, name);
            argand_json_write_raw(w, argand_json_span(e->args, key + 1));
        }
    } else {
        if (m->element_count >= s->options.elements) return scene_fail(s, at, "Element capacity reached");
        if (parent_at != ARGAND_JSON_NONE && !strcmp(parent, id)) return scene_fail(s, at, "An element cannot contain itself");
    }
    for (uint32_t key = argand_json_first(j, token); key != ARGAND_JSON_NONE; key = argand_json_after(j, token, key)) {
        char name[96];
        argand_json_string(j, key, name, sizeof name, NULL);
        if (!strcmp(name, "op")) continue;
        const uint32_t value = key + 1;
        const ArgandSceneField *f = table_find(op->op.fields, op->op.field_count, name);
        if (!f) f = table_find(common_fields, COMMON_COUNT, name);
        if (argand_json_token(j, value)->type == ARGAND_JSON_NULL && f && (f->flags & ARGAND_SCENE_NULLABLE)) continue;
        argand_json_write_key(w, name);
        argand_json_write_raw(w, argand_json_span(j, value));
    }
    argand_json_write_end(w);
    if (argand_json_writer_status(w)) return scene_fail(s, at, "Element arguments too large");
    ArgandJson *merged;
    if ((r = parse(s, argand_json_writer_view(w), &merged))) return scene_fail(s, at, "Element arguments too large");
    v = (Validate){s, m, true, false};
    r = validate_object(&v, op->op.fields, op->op.field_count, common_fields, COMMON_COUNT, merged, 0, at, false, true);
    if (r) { argand_json_destroy(merged); return r; }
    if (!e) {
        if (m->element_count == m->element_capacity) {
            const size_t next = m->element_capacity ? m->element_capacity * 2 : 16;
            Element **grown = (Element **)argand_heap_resize(&s->allocator, m->elements, next * sizeof *grown);
            if (!grown) { argand_json_destroy(merged); return ARGAND_RESULT_ALLOCATION_FAILED; }
            m->elements = grown;
            m->element_capacity = next;
        }
        e = (Element *)argand_heap_zalloc(&s->allocator, sizeof *e);
        if (!e || !(e->id = dup(s, id)) || !(e->op = dup(s, op->name)) || (parent[0] && !(e->parent = dup(s, parent)))) {
            element_destroy(s, e);
            argand_json_destroy(merged);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        e->order = m->next_order++;
        e->fresh = true;
        m->elements[m->element_count++] = e;
    }
    argand_json_destroy(e->args);
    e->args = merged;
    e->collects = op->op.collect != NULL;
    e->dynamic = v.found;
    e->dirty = true;
    e->authored_us = m->time;
    char role[64] = "";
    const uint32_t role_at = argand_json_field(merged, 0, "role");
    if (role_at != ARGAND_JSON_NONE && argand_json_token(merged, role_at)->type == ARGAND_JSON_STRING) argand_json_string(merged, role_at, role, sizeof role, NULL);
    argand_heap_free(&s->allocator, e->role);
    e->role = role[0] ? dup(s, role) : NULL;
    if ((r = scene_shown_read(s, m, e, at))) return r;
    for (int shown = 1; made && shown >= 0; shown--) {
        Kept *kept = kept_find(m, id, shown);
        if (!kept) continue;
        Kept k = kept_take(m, kept);
        /* The part is there: only the values set on it are still to come. */
        if (!shown) r = kept_run(s, m, &k, e);
        kept_clear(s, &k);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}

/* ---- resources ---- */

/* Whether a value of a field table names resource id, at any depth. */
static bool names_resource(const ArgandSceneField *f, const ArgandJson *j, uint32_t token, const char *id);

static bool object_names(const ArgandSceneField *fields, size_t count, const ArgandJson *j, uint32_t token, const char *id)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t || t->type != ARGAND_JSON_OBJECT) return false;
    for (uint32_t key = argand_json_first(j, token); key != ARGAND_JSON_NONE; key = argand_json_after(j, token, key)) {
        char name[96];
        if (argand_json_string(j, key, name, sizeof name, NULL)) continue;
        const ArgandSceneField *f = table_find(fields, count, name);
        if (f && names_resource(f, j, key + 1, id)) return true;
    }
    return false;
}

static bool names_resource(const ArgandSceneField *f, const ArgandJson *j, uint32_t token, const char *id)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t) return false;
    if ((f->flags & ARGAND_SCENE_LIST) && t->type == ARGAND_JSON_ARRAY) {
        ArgandSceneField item = *f;
        item.flags &= ~(uint32_t)ARGAND_SCENE_LIST;
        for (uint32_t at = argand_json_first(j, token); at != ARGAND_JSON_NONE; at = argand_json_after(j, token, at))
            if (names_resource(&item, j, at, id)) return true;
        return false;
    }
    switch (f->type) {
    case ARGAND_SCENE_RESOURCE: return t->type == ARGAND_JSON_STRING && argand_json_string_equal(j, token, id);
    case ARGAND_SCENE_OBJECT: return object_names(f->fields, f->field_count, j, token, id);
    case ARGAND_SCENE_TUPLE: {
        uint32_t at = argand_json_first(j, token);
        for (size_t k = 0; t->type == ARGAND_JSON_ARRAY && k < f->field_count && at != ARGAND_JSON_NONE; k++, at = argand_json_after(j, token, at))
            if (names_resource(&f->fields[k], j, at, id)) return true;
        return false;
    }
    case ARGAND_SCENE_MAP:
        for (uint32_t key = t->type == ARGAND_JSON_OBJECT ? argand_json_first(j, token) : ARGAND_JSON_NONE; key != ARGAND_JSON_NONE;
             key = argand_json_after(j, token, key))
            if (names_resource(&f->fields[0], j, key + 1, id)) return true;
        return false;
    default: return false;
    }
}

/* An element's own fields and those that all have: a material is one of the second kind. */
static bool fields_name(const OpEntry *op, const ArgandJson *j, const char *id)
{
    return object_names(op->op.fields, op->op.field_count, j, 0, id) || object_names(common_fields, COMMON_COUNT, j, 0, id);
}

static bool element_names(ArgandScene *s, const Element *e, const char *id)
{
    const OpEntry *op = find_op(s, e->op);
    if (!op) return false;
    if (fields_name(op, e->args, id)) return true;
    if (!e->realized) return false;
    ArgandJson *resolved;
    if (parse(s, (ArgandByteView){e->realized, strlen(e->realized)}, &resolved)) return false;
    const bool named = fields_name(op, resolved, id);
    argand_json_destroy(resolved);
    return named;
}

static bool resource_dependents(ArgandScene *s, const Model *m, const char *id)
{
    for (size_t i = 0; i < m->resource_count; i++) {
        const OpEntry *op = find_op(s, m->resources[i].op);
        if (op && strcmp(m->resources[i].id, id) && object_names(op->op.fields, op->op.field_count, m->resources[i].args, 0, id))
            return true;
    }
    return false;
}

static ArgandResult run_resource_as(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at,
                                    const char *id, const char *where);

static ArgandResult run_resource(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at)
{
    Validate v = {s, m, false, false};
    ArgandResult r = validate_object(&v, op->op.fields, op->op.field_count, resource_fields, RESOURCE_COUNT, j, token, at, true, true);
    if (r) return r;
    char *id = NULL, where[SCENE_ERROR_BYTES];
    snprintf(where, sizeof where, "%s.id", at);
    if ((r = scene_text_copy(s, j, argand_json_field(j, token, "id"), &id)) == ARGAND_RESULT_ALLOCATION_FAILED) return r;
    if (r || !scene_text_valid_id(s, id)) { scene_text_free(s, id); return scene_fail(s, where, "Invalid resource id"); }
    r = run_resource_as(s, m, op, j, token, at, id, where);
    scene_text_free(s, id);
    return r;
}

static ArgandResult run_resource_as(ArgandScene *s, Model *m, const OpEntry *op, const ArgandJson *j, uint32_t token, const char *at,
                                    const char *id, const char *where)
{
    ArgandResult r = ARGAND_RESULT_OK;
    Resource *existing = find_resource(m, id);
    if (existing && strcmp(existing->op, op->name)) return scene_fail(s, where, "Resource exists with another op");
    if (existing && resource_dependents(s, m, id)) return scene_fail(s, where, "Resources depend on it: remove them first");
    if (!existing && m->resource_count >= s->options.resources) return scene_fail(s, at, "Resource capacity reached");
    ArgandJsonWriter *w;
    if ((r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) return r;
    Resolve resolve = {.scene = s, .model = m, .out = w, .at = at};
    ArgandJson *normal = NULL;
    r = resolve_object(&resolve, op->op.fields, op->op.field_count, resource_fields, RESOURCE_COUNT, j, token);
    if (!r) r = parse(s, argand_json_writer_view(w), &normal);
    argand_json_writer_destroy(w);
    if (r) return r;
    ArgandSceneArgs args = {s, normal, 0, op->op.fields, op->op.field_count, NULL, 0, 0, false};
    Instances made = {NULL, 0};
    ArgandSceneContext context = {s, m, at, NULL, {0}, &args, false, &made, NULL, true, 0};
    use_op(s, op);
    own_begin(s);
    if (op->op.check) r = op->op.check(&context, &args, op->op.user);
    if (!r) r = op->op.apply(&context, &args, op->op.user);
    if (!r) r = args_read(s, &args, at);
    own_end(s);
    args_release(&args);
    if (!r && !context.provided) r = scene_fail(s, at, "Resource op provided no object");
    if (r) {
        shared_drop(s, context.provided);
        scene_instances_drop(s, &made);
        argand_json_destroy(normal);
        return r;
    }
    if (existing) {
        shared_drop(s, existing->object);
        scene_instances_drop(s, &existing->instances);
        existing->instances = made;
        existing->object = context.provided;
        argand_json_destroy(existing->args);
        existing->args = normal;
        /* Consumers realize again with the new object. */
        for (size_t i = 0; i < m->element_count; i++) {
            Element *e = m->elements[i];
            if (!element_names(s, e, id)) continue;
            e->dirty = e->renew = true;
        }
        return ARGAND_RESULT_OK;
    }
    if (!m->resources && !(m->resources = (Resource *)argand_heap_zalloc(&s->allocator, s->options.resources * sizeof *m->resources))) {
        shared_drop(s, context.provided);
        scene_instances_drop(s, &made);
        argand_json_destroy(normal);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    Resource *added = &m->resources[m->resource_count];
    *added = (Resource){dup(s, id), dup(s, op->name), normal, context.provided, m->next_order++, made};
    if (!added->id || !added->op) { resource_clear(s, added); return ARGAND_RESULT_ALLOCATION_FAILED; }
    m->resource_count++;
    return ARGAND_RESULT_OK;
}

ArgandResult scene_resource_remove(ArgandScene *s, Model *m, const char *id, const char *at)
{
    Resource *r = find_resource(m, id);
    if (!r) return scene_fail(s, at, "Unknown resource");
    if (resource_dependents(s, m, id)) return scene_fail(s, at, "Resources depend on it: remove them first");
    for (size_t i = 0; i < m->element_count; i++)
        if (element_names(s, m->elements[i], id)) return scene_fail(s, at, "Elements use it: remove consumers before resources");
    const size_t index = (size_t)(r - m->resources);
    resource_clear(s, r);
    memmove(r, r + 1, (m->resource_count - index - 1) * sizeof *r);
    m->resource_count--;
    memset(&m->resources[m->resource_count], 0, sizeof *r);
    return ARGAND_RESULT_OK;
}

ArgandResult scene_run(ArgandScene *s, Model *m, const ArgandJson *j, uint32_t token, const char *at, bool nested)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (!t || t->type != ARGAND_JSON_OBJECT) return scene_fail(s, at, "Command object required");
    if (s->depth > 16) return scene_fail(s, at, "Commands nest too deeply");
    char name[96], where[SCENE_ERROR_BYTES];
    snprintf(where, sizeof where, "%s.op", at);
    const uint32_t op_at = argand_json_field(j, token, "op");
    if (op_at == ARGAND_JSON_NONE || argand_json_string(j, op_at, name, sizeof name, NULL)) return scene_fail(s, where, "Operation name required");
    const OpEntry *op = find_op(s, name);
    if (!op) return scene_fail(s, where, "Unknown operation");
    if (nested && (op->op.flags & ARGAND_SCENE_OP_TOP_LEVEL)) return scene_fail(s, where, "Operation cannot be nested");
    /* A rule that hides a part which is hidden already changes nothing, and
     * neither does a scheduled command whose part is gone when it falls due. */
    if ((s->in_trigger || s->executing_pending) && !strcmp(name, "remove") && lacks(s, m, j, token, "id") &&
        argand_json_token(j, token)->count == 2) {
        char *id = NULL;
        if (s->in_trigger) {
            if (scene_text_copy(s, j, argand_json_field(j, token, "id"), &id) == ARGAND_RESULT_ALLOCATION_FAILED) return ARGAND_RESULT_ALLOCATION_FAILED;
            if (id) kept_hide(s, m, id);
            scene_text_free(s, id);
        }
        return ARGAND_RESULT_OK;
    }
    /* A hidden part takes no focus. */
    if (s->in_trigger && !strcmp(name, "focus") && lacks(s, m, j, token, "id") && argand_json_token(j, token)->count == 2) return ARGAND_RESULT_OK;
    /* Nor is there anything to hide of one that is gone. */
    if (s->in_trigger && scene_shown_command(&op->op) && lacks(s, m, j, token, "id") &&
        argand_json_token(j, token)->count == 2u + (argand_json_field(j, token, "fromStart") != ARGAND_JSON_NONE)) return ARGAND_RESULT_OK;
    s->depth++;
    ArgandResult r;
    if (op->op.kind == ARGAND_SCENE_OP_ELEMENT) r = run_element(s, m, op, j, token, at);
    else if (op->op.kind == ARGAND_SCENE_OP_RESOURCE) r = run_resource(s, m, op, j, token, at);
    else {
        Validate v = {s, m, false, false};
        r = validate_object(&v, op->op.fields, op->op.field_count, NULL, 0, j, token, at, true, true);
        ArgandJsonWriter *w = NULL;
        ArgandJson *normal = NULL;
        if (!r) r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
        if (!r) {
            Resolve resolve = {.scene = s, .model = m, .out = w, .at = at};
            r = resolve_object(&resolve, op->op.fields, op->op.field_count, NULL, 0, j, token);
        }
        if (!r) r = parse(s, argand_json_writer_view(w), &normal);
        argand_json_writer_destroy(w);
        if (!r) {
            ArgandSceneArgs args = {s, normal, 0, op->op.fields, op->op.field_count, NULL, 0, 0, false};
            /* Ops also see the command as written: fallbacks are additions. */
            args.json = normal;
            ArgandSceneContext context = {s, m, at, NULL, {0}, &args, false, NULL, NULL, false, 0};
            use_op(s, op);
            own_begin(s);
            if (op->op.check) r = op->op.check(&context, &args, op->op.user);
            if (!r) r = op->op.apply(&context, &args, op->op.user);
            if (!r) r = args_read(s, &args, at);
            own_end(s);
            args_release(&args);
        }
        argand_json_destroy(normal);
    }
    s->depth--;
    if (r && !s->error[0]) scene_fail(s, at, "Operation failed");
    return r;
}

ArgandResult scene_run_text(ArgandScene *s, Model *m, ArgandByteView text, const char *at)
{
    ArgandJson *j;
    ArgandJsonError error;
    if (argand_json_parse(argand_allocator_arg(&s->allocator), text, &s->options.json, &j, &error)) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        return scene_fail(s, at, message);
    }
    const ArgandResult r = scene_run(s, m, j, 0, at, true);
    argand_json_destroy(j);
    return r;
}

/* ---- reconciliation ---- */

/* ---- style rules ---- */

/* The element a pointer node belongs to: the node's own element, or the
 * nearest ancestor that is one (components draw with internal nodes). */
Element *scene_element_of_node(ArgandScene *s, const Model *m, ArgandNodeId node)
{
    for (int depth = 0; node.tree && depth < 256; depth++) {
        for (size_t i = 0; i < m->element_count; i++) if (same_node(m->elements[i]->node, node)) return m->elements[i];
        ArgandNodeGeometry g;
        if (argand_tree_geometry(s->tree, node, &g)) return NULL;
        node = g.parent;
    }
    return NULL;
}

static const Element *pointer_element(ArgandScene *s, ArgandNodeId node)
{
    return scene_element_of_node(s, s->eval ? s->eval : s->trial ? s->trial : s->model, node);
}

static bool rule_targets(ArgandScene *s, const StyleRule *rule, const Element *e)
{
    if (!rule->used || !rule->enabled || !rule->truth || strcmp(rule->op, e->op)) return false;
    if (rule->element && strcmp(rule->element, e->id)) return false;
    if (rule->role[0] && (!e->role || strcmp(rule->role, e->role))) return false;
    const int wanted[] = {rule->selected, rule->checked};
    const ArgandPropertyId ids[] = {ARGAND_PROPERTY_SELECTED, ARGAND_PROPERTY_CHECKED};
    for (int k = 0; k < 2; k++) {
        if (wanted[k] < 0) continue;
        ArgandValue v;
        bool state = false;
        if (node_alive(s, e->node) && !argand_tree_property_get(s->tree, (ArgandPropertyRef){.node = e->node, .id = ids[k]}, &v))
            state = v.kind == ARGAND_VALUE_BOOL ? v.as.flag : v.kind == ARGAND_VALUE_U64 ? v.as.u64 != (uint64_t)-1 : false;
        if (state != (wanted[k] == 1)) return false;
    }
    if (rule->focused >= 0 && same_node(argand_tree_focus(s->tree), e->node) != (rule->focused == 1)) return false;
    if (rule->hovered >= 0 && (pointer_element(s, argand_tree_hover(s->tree)) == e) != (rule->hovered == 1)) return false;
    if (rule->pressed >= 0 && (pointer_element(s, argand_tree_pressed(s->tree)) == e) != (rule->pressed == 1)) return false;
    return true;
}

/* Effective fields: each styled field takes the highest-priority matching
 * rule (later slots win ties), over the authored and resolved value. */
static ArgandResult apply_styles(ArgandScene *s, Model *m, const Element *e, const OpEntry *op, ArgandJsonWriter *w, const char *at)
{
    const StyleRule *best[64] = {0};
    const char *names[64];
    size_t count = 0;
    for (uint32_t i = 0; i < s->options.style_rules; i++) {
        const StyleRule *rule = &m->styles[i];
        if (!rule_targets(s, rule, e)) continue;
        for (uint32_t key = argand_json_first(rule->style, 0); key != ARGAND_JSON_NONE; key = argand_json_after(rule->style, 0, key)) {
            const ArgandSceneField *f = NULL;
            char name[96];
            if (argand_json_string(rule->style, key, name, sizeof name, NULL) ||
                !(f = table_find(op->op.fields, op->op.field_count, name))) continue;
            size_t k = 0;
            while (k < count && strcmp(names[k], f->name)) k++;
            if (k == count) { if (count == 64) continue; names[count++] = f->name; best[k] = NULL; }
            if (!best[k] || rule->priority >= best[k]->priority) best[k] = rule;
        }
    }
    if (!count) return ARGAND_RESULT_OK;
    ArgandJson *resolved;
    ArgandResult r = parse(s, argand_json_writer_view(w), &resolved);
    if (r) return r;
    ArgandJsonWriter *out;
    if ((r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &out))) { argand_json_destroy(resolved); return r; }
    argand_json_write_begin(out, '{');
    for (uint32_t key = argand_json_first(resolved, 0); key != ARGAND_JSON_NONE; key = argand_json_after(resolved, 0, key)) {
        char name[96];
        argand_json_string(resolved, key, name, sizeof name, NULL);
        bool styled = false;
        for (size_t k = 0; k < count; k++) styled |= !strcmp(names[k], name);
        if (styled) continue;
        argand_json_write_key(out, name);
        argand_json_write_raw(out, argand_json_span(resolved, key + 1));
    }
    for (size_t k = 0; k < count && !r; k++) {
        const ArgandJson *style = best[k]->style;
        const uint32_t value = argand_json_field(style, 0, names[k]);
        argand_json_write_key(out, names[k]);
        const uint32_t path = argand_json_field(style, value, "path");
        if (path == ARGAND_JSON_NONE || argand_json_token(style, value)->type != ARGAND_JSON_OBJECT) {
            argand_json_write_raw(out, argand_json_span(style, value));
            continue;
        }
        const uint32_t slot = scene_store_find_token(m->store, style, path);
        const double in0 = argand_json_token(style, argand_json_field(style, value, "inputMin"))->number,
                     in1 = argand_json_token(style, argand_json_field(style, value, "inputMax"))->number,
                     out0 = argand_json_token(style, argand_json_field(style, value, "outputMin"))->number,
                     out1 = argand_json_token(style, argand_json_field(style, value, "outputMax"))->number;
        if (slot == ARGAND_JSON_NONE || argand_store_kind(m->store, slot) != ARGAND_DATA_NUMBER) { r = scene_fail(s, at, "Style source value missing"); break; }
        double t = (argand_store_number(m->store, slot) - in0) / (in1 - in0);
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        double x = out0 + (out1 - out0) * t;
        if (table_find(op->op.fields, op->op.field_count, names[k])->type == ARGAND_SCENE_INTEGER) x = (double)(int64_t)(x + (x < 0 ? -.5 : .5));
        argand_json_write_number(out, x);
    }
    argand_json_write_end(out);
    if (!r) r = argand_json_writer_status(out);
    if (!r) {
        /* Styled values are field values: the field's own rules apply. */
        ArgandJson *styled;
        r = parse(s, argand_json_writer_view(out), &styled);
        if (!r) {
            Validate v = {s, m, false, false};
            r = validate_object(&v, op->op.fields, op->op.field_count, common_fields, COMMON_COUNT, styled, 0, at, false, true);
            argand_json_destroy(styled);
        }
        if (!r) { argand_json_writer_reset(w); argand_json_write_raw(w, argand_json_writer_view(out)); }
    }
    argand_json_writer_destroy(out);
    argand_json_destroy(resolved);
    return r;
}

/* Check one value against an op's field, for style rules. */
ArgandResult scene_check_field(ArgandScene *s, Model *m, const char *opname, const char *field, const ArgandJson *j, uint32_t token,
                               const char *at, bool *numeric)
{
    const OpEntry *op = find_op(s, opname);
    const ArgandSceneField *f = op ? table_find(op->op.fields, op->op.field_count, field) : NULL;
    if (!f || op->op.kind != ARGAND_SCENE_OP_ELEMENT) return scene_fail(s, at, "Style names no field of the selected op");
    if (numeric) *numeric = (f->type == ARGAND_SCENE_NUMBER || f->type == ARGAND_SCENE_INTEGER) && !(f->flags & ARGAND_SCENE_LIST);
    if (!j) return ARGAND_RESULT_OK;
    Validate v = {s, m, false, false};
    ArgandSceneField plain = *f;
    plain.flags &= ~(uint32_t)ARGAND_SCENE_DYNAMIC;
    return validate_field(&v, &plain, j, token, at);
}

static bool drawn_by_other(const Element *e)
{
    static const char *const by[] = {"material", "paintHook", "ink", "samplePaint"};
    for (size_t i = 0; i < sizeof by / sizeof *by; i++) {
        const ArgandJsonToken *t = argand_json_token(e->args, argand_json_field(e->args, 0, by[i]));
        if (t && t->type != ARGAND_JSON_NULL) return true;
    }
    return false;
}

/* A bar cannot be fuller than full: the value a spring took past the element's own maximum stands at it. */
static ArgandResult keep_to_maximum(ArgandScene *s, ArgandJsonWriter *w)
{
    ArgandJson *j;
    ArgandResult r = parse(s, argand_json_writer_view(w), &j);
    if (r) return r;
    const uint32_t value = argand_json_field(j, 0, "value"), most = argand_json_field(j, 0, "maximum");
    if (value != ARGAND_JSON_NONE && most != ARGAND_JSON_NONE && argand_json_token(j, value)->type == ARGAND_JSON_NUMBER &&
        argand_json_token(j, most)->type == ARGAND_JSON_NUMBER && argand_json_token(j, value)->number > argand_json_token(j, most)->number) {
        argand_json_writer_reset(w);
        argand_json_write_begin(w, '{');
        for (uint32_t key = argand_json_first(j, 0); key != ARGAND_JSON_NONE; key = argand_json_after(j, 0, key)) {
            char name[96];
            argand_json_string(j, key, name, sizeof name, NULL);
            argand_json_write_key(w, name);
            argand_json_write_raw(w, argand_json_span(j, key + 1 == value ? most : key + 1));
        }
        argand_json_write_end(w);
        r = argand_json_writer_status(w);
    }
    argand_json_destroy(j);
    return r;
}

static ArgandResult element_resolve(ArgandScene *s, Model *m, Element *e, char **out)
{
    const OpEntry *op = find_op(s, e->op);
    if (!op) return scene_fail(s, e->id, "Element op is no longer registered");
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (r) return r;
    char at[SCENE_ERROR_BYTES];
    snprintf(at, sizeof at, "element %s", e->id);
    Resolve resolve = {.scene = s, .model = m, .out = w, .at = at, .element = true, .drawn = drawn_by_other(e)};
    r = resolve_object(&resolve, op->op.fields, op->op.field_count, common_fields, REALIZED_COUNT, e->args, 0);
    if (!r && resolve.beyond) r = keep_to_maximum(s, w);
    if (!r && scene_styles_any(s, m)) r = apply_styles(s, m, e, op, w, at);
    if (!r) {
        const ArgandByteView v = argand_json_writer_view(w);
        *out = argand_heap_strndup(&s->allocator, v.data, v.count);
        if (!*out) r = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    argand_json_writer_destroy(w);
    e->moves = resolve.moves;
    return r;
}

static ArgandNodeId parent_node(ArgandScene *s, Model *m, const Element *e)
{
    (void)s;
    const Element *p = scene_element(m, e->parent);
    return p ? p->node : (ArgandNodeId){0};
}

/* An element's tip goes to the nearest tooltip element it is inside; a tip with none around it is refused. */
static ArgandResult apply_tip(ArgandScene *s, Model *m, const Element *e, const ArgandSceneArgs *args, const char *at)
{
    const ArgandSceneArg tip = argand_scene_get(args, "tip");
    const Element *host = scene_element(m, e->parent);
    while (host && strcmp(host->op, "tooltip")) host = scene_element(m, host->parent);
    if (!host || !node_alive(s, host->node))
        return argand_scene_present(tip) ? scene_fail(s, at, "A tip shows only inside a tooltip element") : ARGAND_RESULT_OK;
    const ArgandByteView text = argand_scene_present(tip) ? argand_scene_text(tip) : (ArgandByteView){0};
    return argand_tooltip_set(s->tree, host->node, e->node, text) ? scene_fail(s, at, "Tip rejected") : ARGAND_RESULT_OK;
}

/* The name an element gives itself; one that the program gave its node stays while the scene says none. */
static ArgandResult apply_name(ArgandScene *s, Element *e, const ArgandSceneArgs *args, const char *at)
{
    const ArgandSceneArg says = argand_scene_get(args, "says");
    if (!e->says && !argand_scene_present(says)) return ARGAND_RESULT_OK;
    if (argand_tree_set_name(s->tree, e->node, argand_scene_present(says) ? argand_scene_text(says) : (ArgandByteView){0}))
        return scene_fail(s, at, "Name rejected");
    e->says = argand_scene_present(says);
    return ARGAND_RESULT_OK;
}

static ArgandResult property_value(ArgandScene *s, ArgandNodeId node, const ArgandSceneField *f, const ArgandJson *j, uint32_t token,
                                   ArgandPropertyAssignment *out, char **owned)
{
    size_t count;
    if (argand_tree_property_count(s->tree, node, &count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPropertyInfo info = {0};
    bool found = false;
    for (size_t i = 0; i < count && !found; i++)
        if (!argand_tree_property_at(s->tree, node, i, &info) && info.id == f->property && info.writable) found = true;
    if (!found) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandJsonToken *t = argand_json_token(j, token);
    ArgandValue v = {.kind = info.kind, .as = {0}};
    switch (info.kind) {
    case ARGAND_VALUE_BOOL:
        if (t->type != ARGAND_JSON_TRUE && t->type != ARGAND_JSON_FALSE) return ARGAND_RESULT_INVALID_ARGUMENT;
        v.as.flag = t->type == ARGAND_JSON_TRUE;
        break;
    case ARGAND_VALUE_I64:
        if (t->type != ARGAND_JSON_NUMBER || t->number != (double)(int64_t)t->number) return ARGAND_RESULT_INVALID_ARGUMENT;
        v.as.i64 = (int64_t)t->number;
        break;
    case ARGAND_VALUE_U64:
        /* write_value writes "none", the largest number, as -1; older snapshots hold it as 2 to the 64th. */
        if (t->type == ARGAND_JSON_NUMBER && (t->number == -1.0 || t->number == 18446744073709551616.0)) {
            v.as.u64 = UINT64_MAX;
            break;
        }
        if (t->type != ARGAND_JSON_NUMBER || t->number < 0 || t->number >= 18446744073709551616.0 ||
            t->number != (double)(uint64_t)t->number) return ARGAND_RESULT_INVALID_ARGUMENT;
        v.as.u64 = (uint64_t)t->number;
        break;
    case ARGAND_VALUE_REAL:
        if (t->type != ARGAND_JSON_NUMBER) return ARGAND_RESULT_INVALID_ARGUMENT;
        v.as.real = t->number;
        break;
    case ARGAND_VALUE_RGBA:
        if (!color_of(j, token, &v.as.rgba)) return ARGAND_RESULT_INVALID_ARGUMENT;
        break;
    case ARGAND_VALUE_TEXT: {
        const size_t cap = t->end - t->start + 1;
        char *text = (char *)argand_heap_alloc(&s->allocator, cap);
        size_t n;
        if (!text || argand_json_string(j, token, text, cap, &n)) { argand_heap_free(&s->allocator, text); return ARGAND_RESULT_INVALID_ARGUMENT; }
        *owned = text;
        v.as.text = (ArgandByteView){text, n};
        break;
    }
    }
    *out = (ArgandPropertyAssignment){.property = {.node = node, .id = f->property}, .value = v};
    return ARGAND_RESULT_OK;
}

/* When only property-backed fields changed, collect their writes. */
static bool property_only(ArgandScene *s, const OpEntry *op, Element *e, const char *resolved,
                          ArgandPropertyAssignment **list, size_t *count, char ***texts)
{
    if (!e->realized || e->fresh || !node_alive(s, e->node)) return false;
    ArgandJson *before, *after;
    if (parse(s, (ArgandByteView){e->realized, strlen(e->realized)}, &before)) return false;
    if (parse(s, (ArgandByteView){resolved, strlen(resolved)}, &after)) { argand_json_destroy(before); return false; }
    bool ok = argand_json_token(before, 0)->count == argand_json_token(after, 0)->count;
    size_t added = 0;
    for (uint32_t key = argand_json_first(after, 0); ok && key != ARGAND_JSON_NONE; key = argand_json_after(after, 0, key)) {
        char name[96];
        argand_json_string(after, key, name, sizeof name, NULL);
        const uint32_t old = argand_json_field(before, 0, name);
        if (old == ARGAND_JSON_NONE) { ok = false; break; }
        const ArgandByteView a = argand_json_span(before, old), b = argand_json_span(after, key + 1);
        if (a.count == b.count && !memcmp(a.data, b.data, a.count)) continue;
        const ArgandSceneField *f = table_find(op->op.fields, op->op.field_count, name);
        if (!f || !f->property) { ok = false; break; }
        ArgandPropertyAssignment *grown = (ArgandPropertyAssignment *)argand_heap_resize(&s->allocator, *list, (*count + 1) * sizeof **list);
        char **text_grown = (char **)argand_heap_resize(&s->allocator, *texts, (*count + 1) * sizeof **texts);
        if (grown) *list = grown;
        if (text_grown) *texts = text_grown;
        if (!grown || !text_grown) { ok = false; break; }
        (*texts)[*count] = NULL;
        if (property_value(s, e->node, f, after, key + 1, &(*list)[*count], &(*texts)[*count])) { ok = false; break; }
        (*count)++;
        added++;
    }
    argand_json_destroy(before);
    argand_json_destroy(after);
    if (!ok) {
        for (size_t i = *count - added; i < *count; i++) argand_heap_free(&s->allocator, (*texts)[i]);
        *count -= added;
    }
    return ok;
}

static void write_value(ArgandJsonWriter *w, ArgandValue v)
{
    char text[16];
    switch (v.kind) {
    case ARGAND_VALUE_BOOL: argand_json_write_bool(w, v.as.flag); break;
    case ARGAND_VALUE_I64: argand_json_write_number(w, (double)v.as.i64); break;
    case ARGAND_VALUE_U64: argand_json_write_number(w, v.as.u64 == UINT64_MAX ? -1.0 : (double)v.as.u64); break;
    case ARGAND_VALUE_REAL: argand_json_write_number(w, v.as.real); break;
    case ARGAND_VALUE_TEXT: argand_json_write_string(w, v.as.text); break;
    case ARGAND_VALUE_RGBA:
        snprintf(text, sizeof text, "#%02x%02x%02x%02x", v.as.rgba.red, v.as.rgba.green, v.as.rgba.blue, v.as.rgba.alpha);
        argand_json_write_text(w, text);
        break;
    }
}

/* A property-backed field writes only when its resolved value changes:
 * otherwise the node keeps what input made of it, and the op is handed the
 * live value, so updating other fields keeps the state. Those that input changed are marked in moved. */
static char *keep_live(ArgandScene *s, const OpEntry *op, const Element *e, const char *resolved, uint32_t *moved)
{
    if (e->fresh || !e->realized || !node_alive(s, e->node)) return NULL;
    bool any = false;
    for (size_t i = 0; i < op->op.field_count && !any; i++) any = op->op.fields[i].property != 0;
    ArgandJson *before, *after;
    if (!any || parse(s, (ArgandByteView){e->realized, strlen(e->realized)}, &before)) return NULL;
    if (parse(s, (ArgandByteView){resolved, strlen(resolved)}, &after)) { argand_json_destroy(before); return NULL; }
    ArgandJsonWriter *w = NULL;
    char *out = NULL;
    bool changed = false;
    if (!argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w)) {
        argand_json_write_begin(w, '{');
        for (size_t i = 0; i < op->op.field_count; i++) {
            const ArgandSceneField *f = &op->op.fields[i];
            const uint32_t a = argand_json_field(before, 0, f->name), b = argand_json_field(after, 0, f->name);
            ArgandValue v;
            if (!f->property || (a == ARGAND_JSON_NONE) != (b == ARGAND_JSON_NONE)) continue;
            if (a != ARGAND_JSON_NONE) {
                const ArgandByteView x = argand_json_span(before, a), y = argand_json_span(after, b);
                if (x.count != y.count || memcmp(x.data, y.data, x.count)) continue;
            }
            if (argand_tree_property_get(s->tree, (ArgandPropertyRef){.node = e->node, .id = f->property}, &v)) continue;
            argand_json_write_key(w, f->name);
            const size_t from = argand_json_writer_view(w).count;
            write_value(w, v);
            const ArgandByteView now = argand_json_writer_view(w);
            const ArgandByteView said = a == ARGAND_JSON_NONE ? (ArgandByteView){0} : argand_json_span(before, a);
            if (now.count - from != said.count || memcmp(now.data + from, said.data, said.count)) *moved |= 1u << f->property;
            changed = true;
        }
        for (uint32_t key = argand_json_first(after, 0); key != ARGAND_JSON_NONE; key = argand_json_after(after, 0, key)) {
            char name[96];
            argand_json_string(after, key, name, sizeof name, NULL);
            const ArgandSceneField *f = table_find(op->op.fields, op->op.field_count, name);
            const uint32_t a = argand_json_field(before, 0, name);
            if (f && f->property && a != ARGAND_JSON_NONE) {
                const ArgandByteView x = argand_json_span(before, a), y = argand_json_span(after, key + 1);
                ArgandValue v;
                if (x.count == y.count && !memcmp(x.data, y.data, x.count) &&
                    !argand_tree_property_get(s->tree, (ArgandPropertyRef){.node = e->node, .id = f->property}, &v)) continue;
            }
            argand_json_write_key(w, name);
            argand_json_write_raw(w, argand_json_span(after, key + 1));
        }
        argand_json_write_end(w);
        const ArgandByteView v = argand_json_writer_view(w);
        if (changed && !argand_json_writer_status(w)) out = argand_heap_strndup(&s->allocator, v.data, v.count);
        argand_json_writer_destroy(w);
    }
    argand_json_destroy(before);
    argand_json_destroy(after);
    return out;
}

uint32_t scene_said_anew(const ArgandSceneContext *c, const char *const *names, unsigned count)
{
    const Element *e = c->element;
    const uint32_t all = (1u << count) - 1;
    ArgandJson *before;
    if (e->fresh || !e->realized || !node_alive(c->scene, e->node)) return all;
    if (parse(c->scene, (ArgandByteView){e->realized, strlen(e->realized)}, &before)) return all;
    uint32_t bits = 0;
    for (unsigned i = 0; i < count; i++) {
        const uint32_t a = argand_json_field(before, 0, names[i]), b = argand_json_field(c->args->json, c->args->object, names[i]);
        const bool none = a == ARGAND_JSON_NONE || b == ARGAND_JSON_NONE;
        if (none ? a != b : !argand_json_equal(before, a, c->args->json, b)) bits |= 1u << i;
    }
    argand_json_destroy(before);
    return bits;
}

static ArgandResult realize_parts(ArgandScene *s, Model *m, Element *e, const char *resolved);

/* Whether the tree's root is the node of an element other than e. */
static bool root_of_another(ArgandScene *s, const Model *m, const Element *e)
{
    const uint32_t root = s->tree->root;
    if (root == ARGAND_NO_SLOT) return false;
    for (size_t i = 0; i < m->element_count; i++) {
        const Element *o = m->elements[i];
        if (o && o != e && !argand_node_null(o->node) && node_alive(s, o->node) && o->node.slot == root) return true;
    }
    return false;
}

static ArgandResult realize(ArgandScene *s, Model *m, Element *e, const char *resolved)
{
    own_begin(s);
    const ArgandResult r = realize_parts(s, m, e, resolved);
    own_end(s);
    return r;
}

static ArgandResult realize_parts(ArgandScene *s, Model *m, Element *e, const char *resolved)
{
    const OpEntry *op = find_op(s, e->op);
    ArgandJson *json;
    uint32_t moved = 0;
    char *kept = keep_live(s, op, e, resolved, &moved);
    ArgandResult r = parse(s, kept ? (ArgandByteView){kept, strlen(kept)} : (ArgandByteView){resolved, strlen(resolved)}, &json);
    argand_heap_free(&s->allocator, kept);
    if (r) return r;
    char at[SCENE_ERROR_BYTES];
    snprintf(at, sizeof at, "element %s", e->id);
    ArgandSceneArgs args = {s, json, 0, op->op.fields, op->op.field_count, NULL, 0, 0, false};
    Instances made = {NULL, 0};
    ArgandSceneContext context = {s, m, at, e, parent_node(s, m, e), &args, false, &made, NULL, false, moved};
    if (e->fresh) e->node = (ArgandNodeId){0};
    const ArgandNodeId before = e->node;
    use_op(s, op);
    r = op->op.apply(&context, &args, op->op.user);
    if (!r && (e->fresh || !node_alive(s, e->node))) r = scene_fail(s, at, "Element op did not bind a node");
    ArgandMountOptions mount;
    if (!r && same_node(before, e->node) && !argand_tree_mount_options(s->tree, e->node, &mount)) {
        /* An updated node takes changed mount fields in place; absent ones keep the op's default. */
        mount.enabled = argand_scene_bool(argand_scene_get(&args, "enabled"));
        if (argand_scene_present(argand_scene_get(&args, "focusable"))) mount.focusable = argand_scene_bool(argand_scene_get(&args, "focusable"));
        if (argand_scene_present(argand_scene_get(&args, "hitTestable"))) mount.hit_testable = argand_scene_bool(argand_scene_get(&args, "hitTestable"));
        if (argand_tree_set_mount_options(s->tree, e->node, mount)) r = scene_fail(s, at, "Mount options rejected");
    }
    const ArgandSceneArg own_colors = argand_scene_get(&args, "ownColors");
    if (!r && argand_scene_present(own_colors)) r = argand_tree_set_own_colors(s->tree, e->node, argand_scene_bool(own_colors));
    if (!r) {
        /* The paint hook follows the node. */
        char hook[96] = "";
        uint32_t params = ARGAND_JSON_NONE;
        const ArgandSceneArg h = argand_scene_get(&args, "paintHook");
        if (argand_scene_present(h)) callback_name(json, h.token, hook, sizeof hook, &params);
        const ArgandSceneCallback *cb = hook[0] ? use_callback(s, hook) : NULL;
        ArgandPaintHook installed = cb ? cb->paint : (ArgandPaintHook){0};
        const ArgandSceneArg material = argand_scene_get(&args, "material");
        if (hook[0] && !cb) r = scene_fail(s, at, "Paint hook is no longer registered");
        else if (hook[0] && argand_scene_present(material)) r = scene_fail(s, at, "An element has a paint hook or a material, not both");
        else if (cb && cb->make && instantiate(s, &made, &args, cb, json, params, &installed.user))
            r = scene_fail(s, at, "Paint hook rejected its parameters");
        else if (argand_scene_present(material)) {
            if (!(r = scene_material_hook(&context, material, &installed))) r = argand_tree_set_paint_hook(s->tree, e->node, &installed);
        } else if (cb || s->tree->nodes[e->node.slot].hooked || !s->tree->nodes[e->node.slot].closed) {
            /* Setting a hook, or none, paints every node. A closed node's setter has named what it changed, so one
             * without a hook to take off is left at that. */
            r = argand_tree_set_paint_hook(s->tree, e->node, cb ? &installed : NULL);
        }
        if (r) scene_fail(s, at, "Paint hook rejected");
        else {
            argand_heap_free(&s->allocator, e->hook);
            e->hook = hook[0] ? dup(s, hook) : NULL;
        }
    }
    if (!r) r = apply_tip(s, m, e, &args, at);
    if (!r) r = apply_name(s, e, &args, at);
    if (!r) r = args_read(s, &args, at);
    if (!r) {
        scene_instances_drop(s, &e->instances);
        e->instances = made;
    } else scene_instances_drop(s, &made);
    /* The tree's root holds one element: a second with no parent is refused by the tree with nothing said. Said
     * only when the root is another element's, so an element that fails while it replaces its own root node is
     * told what it was. */
    if (r && argand_node_null(parent_node(s, m, e)) && root_of_another(s, m, e))
        scene_fail(s, at, "The tree's root holds one element already; give this one a parent");
    if (r) scene_fail(s, at, "Element rejected its options");
    args_release(&args);
    argand_json_destroy(json);
    return r;
}

/* The live values of an element's property-backed fields, as an object. */
static char *live_props(ArgandScene *s, const OpEntry *op, ArgandNodeId node)
{
    ArgandJsonWriter *w;
    if (!op || argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w)) return NULL;
    argand_json_write_begin(w, '{');
    for (size_t i = 0; i < op->op.field_count; i++) {
        ArgandValue v;
        const ArgandSceneField *f = &op->op.fields[i];
        if (!f->property || argand_tree_property_get(s->tree, (ArgandPropertyRef){.node = node, .id = f->property}, &v)) continue;
        argand_json_write_key(w, f->name);
        write_value(w, v);
    }
    argand_json_write_end(w);
    const ArgandByteView v = argand_json_writer_view(w);
    char *out = argand_json_writer_status(w) ? NULL : argand_heap_strndup(&s->allocator, v.data, v.count);
    argand_json_writer_destroy(w);
    return out;
}

static void put_props(ArgandScene *s, const OpEntry *op, ArgandNodeId node, const char *props)
{
    ArgandJson *j;
    if (!op || !props || parse(s, (ArgandByteView){props, strlen(props)}, &j)) return;
    for (uint32_t key = argand_json_first(j, 0); key != ARGAND_JSON_NONE; key = argand_json_after(j, 0, key)) {
        char name[96];
        argand_json_string(j, key, name, sizeof name, NULL);
        const ArgandSceneField *f = table_find(op->op.fields, op->op.field_count, name);
        ArgandPropertyAssignment a;
        char *owned = NULL;
        if (f && f->property && !property_value(s, node, f, j, key + 1, &a, &owned)) argand_tree_properties_apply(s->tree, &a, 1);
        argand_heap_free(&s->allocator, owned);
    }
    argand_json_destroy(j);
}

/* Bring the tree in line with a trial model. On failure the caller restores
 * the committed model with restore(). */
static ArgandResult sync(ArgandScene *s, Model *m)
{
    ArgandPropertyAssignment *list = NULL;
    char **texts = NULL;
    size_t count = 0;
    ArgandResult r = ARGAND_RESULT_OK;
    const bool styled = scene_styles_any(s, m);
    bool realized = false;
    for (size_t i = 0; i < m->element_count && !r; i++) {
        Element *e = m->elements[i];
        if (!e->fresh && !node_alive(s, e->node)) e->fresh = true;
        if (!e->dirty && !e->dynamic && !e->fresh && !styled) continue;
        char *resolved = NULL;
        if ((r = element_resolve(s, m, e, &resolved))) break;
        const bool same = e->realized && !strcmp(e->realized, resolved) && !e->fresh && !e->renew;
        if (!same) {
            e->attempted = true;
            realized = true;
            const OpEntry *op = find_op(s, e->op);
            if (!e->live_before && !e->fresh && node_alive(s, e->node)) e->live_before = live_props(s, op, e->node);
            if (e->renew || !property_only(s, op, e, resolved, &list, &count, &texts)) r = realize(s, m, e, resolved);
        }
        if (!r) {
            argand_heap_free(&s->allocator, e->realized);
            e->realized = resolved;
            e->dirty = e->renew = false;
        } else argand_heap_free(&s->allocator, resolved);
    }
    if (!r && count && argand_tree_properties_apply(s->tree, list, count)) r = scene_fail(s, "$", "Element property write rejected");
    for (size_t i = 0; i < count; i++) argand_heap_free(&s->allocator, texts[i]);
    argand_heap_free(&s->allocator, texts);
    argand_heap_free(&s->allocator, list);
    /* Style selectors read node state: settle once more after property writes. */
    if (!r && styled && (count || realized) && !s->resettling) {
        s->resettling = true;
        r = sync(s, m);
        s->resettling = false;
    }
    if (!r && !s->resettling) r = scene_shown_settle(s, m);
    return r;
}

/* Remove nodes of committed elements the trial no longer has. */
/* The element of this name, where a walk through another model's elements finds it: both have them in the same order, but
 * for those that came or went. at is where the walk is in this one. */
static Element *element_beside(const Model *m, const char *id, size_t *at)
{
    for (size_t tried = 0; tried < m->element_count; tried++) {
        const size_t i = (*at + tried) % m->element_count;
        if (strcmp(m->elements[i]->id, id)) continue;
        *at = i + 1;
        return m->elements[i];
    }
    return NULL;
}

static void remove_missing(ArgandScene *s, const Model *committed, const Model *trial)
{
    size_t at = 0;
    for (size_t i = 0; i < committed->element_count; i++) {
        const Element *e = committed->elements[i];
        const Element *kept = element_beside(trial, e->id, &at);
        if (kept && same_node(kept->node, e->node)) continue;
        if (!kept && e->parent && !scene_element(trial, e->parent) && scene_element(committed, e->parent)) continue;
        if (node_alive(s, e->node)) argand_tree_remove(s->tree, e->node);
    }
}

/* Put the tree back to the committed model after a failed sync. */
static void restore_tree(ArgandScene *s, Model *committed, Model *trial)
{
    size_t at = 0;
    /* Nodes only the trial created go first. */
    for (size_t i = 0; i < trial->element_count; i++) {
        const Element *e = trial->elements[i];
        const Element *was = element_beside(committed, e->id, &at);
        if ((!was || !same_node(was->node, e->node)) && node_alive(s, e->node)) argand_tree_remove(s->tree, e->node);
    }
    s->restoring = true;
    at = 0;
    for (size_t i = 0; i < committed->element_count; i++) {
        Element *e = committed->elements[i];
        const Element *t = element_beside(trial, e->id, &at);
        const bool touched = !t || t->attempted || !same_node(t->node, e->node);
        if (!node_alive(s, e->node)) e->fresh = true;
        /* Input-made state the trial overwrote comes back first. */
        if (t && t->live_before && !e->fresh) put_props(s, find_op(s, e->op), e->node, t->live_before);
        if ((touched || e->fresh) && e->realized) {
            char *copy = dup(s, e->realized);
            if (copy) {
                if (realize(s, committed, e, copy)) e->fresh = true;
                argand_heap_free(&s->allocator, copy);
            }
        }
    }
    s->restoring = false;
    (void)scene_shown_apply(s, committed);
}

/* A reset trial realizes into a new tree, which replaces the old one only
 * on success, so the scene comes back exactly as a fresh one. */
static void commit_focus(ArgandScene *s, Model *trial)
{
    if (!trial->focus) return;
    argand_heap_free(&s->allocator, s->focus);
    s->focus = trial->focus;
    trial->focus = NULL;
}

/* What pictures are drawn with and the colors they are shown in are the
 * host's choices, as the motion policy is, unless the scene says them with
 * look: a tree that takes the place of another has them too. */
static void scene_keep_look(ArgandTree *tree, const ArgandTree *from)
{
    tree->glyphs = from->glyphs;
    tree->map = from->map;
    tree->map_identity = from->map_identity;
}

static bool look_recolors(const SceneLook *a, const SceneLook *b) { return strcmp(a->colors, b->colors) || strcmp(a->made, b->made); }

/* The map of a look to commit, made while the transaction can still fail. */
static ArgandResult look_make(ArgandScene *s, const SceneLook *look, ArgandColorMap **out)
{
    ArgandPagePalette made, colors;
    *out = NULL;
    if (!look->colors[0] || !look_recolors(look, &s->model->look) || !strcmp(look->colors, look->made)) return ARGAND_RESULT_OK;
    if (!scene_named_palette(look->made, &made) || !scene_named_palette(look->colors, &colors)) return scene_fail(s, "$.look", "Unknown palette");
    if (argand_color_map_story(argand_allocator_arg(&s->allocator), &made, &colors, out)) return scene_fail(s, "$.look", "Allocation failed");
    return ARGAND_RESULT_OK;
}

/* Only a look that differs from the one before touches the tree: what the
 * host set after it stays through every other change. */
static void look_commit(ArgandScene *s, const SceneLook *look, ArgandColorMap *map)
{
    const SceneLook *before = &s->model->look;
    if (look->glyphs != before->glyphs || look->said != before->said) (void)argand_tree_set_glyph_style(s->tree, look->glyphs);
    if (!look_recolors(look, before)) return;
    (void)argand_tree_set_color_map(s->tree, map);
    argand_color_map_destroy(s->look_map);
    s->look_map = map;
}

static ArgandResult finish_fresh(ArgandScene *s, Model *trial)
{
    ArgandTree *old = s->tree, *tree = NULL;
    uint64_t old_parts = s->own_parts;
    ArgandColorMap *map = NULL;
    ArgandResult r = argand_tree_create(argand_allocator_arg(&s->allocator), &tree);
    if (!r) {
        old_parts = take_tree(s, tree, 0);
        scene_keep_look(tree, old);
        for (size_t i = 0; i < trial->element_count; i++) trial->elements[i]->fresh = true;
        r = scene_styles_tick(s, trial);
        if (!r) r = sync(s, trial);
        if (!r) r = look_make(s, &trial->look, &map);
        if (!r && trial->restarted && argand_tree_tick(tree, trial->time, s->motion)) r = scene_fail(s, "$", "Tree tick failed");
    }
    if (r) {
        take_tree(s, old, old_parts);
        argand_tree_destroy(tree);
        if (!s->error[0]) scene_fail(s, "$", "Transaction failed");
        scene_model_destroy(s, trial);
        s->trial = NULL;
        return r;
    }
    trial->fresh_tree = trial->restarted = false;
    argand_tree_destroy(old);
    for (size_t i = 0; i < s->host_name_count; i++) argand_heap_free(&s->allocator, s->host_names[i].name);
    s->host_name_count = 0;
    scene_text_set(s, &s->focus, NULL);
    scene_clicks_settle(s, trial);
    commit_focus(s, trial);
    look_commit(s, &trial->look, map);
    scene_model_destroy(s, s->model);
    s->model = trial;
    s->trial = NULL;
    scene_committed(s);
    return scene_terminal_writes(s, trial);
}

/* What is kept for a hidden part can be something the part refuses once it
 * is made. The change that shows the part then fails, with the reason, and
 * the next one that shows it leaves that out. */
static void kept_refused(ArgandScene *s)
{
    for (size_t i = 0; i < s->model->kept_count; i++) {
        const char *id = s->model->kept[i].id;
        const size_t n = strlen(id);
        if (!strncmp(s->error, "element ", 8) && !strncmp(s->error + 8, id, n) && (s->error[8 + n] == ':' || s->error[8 + n] == '.'))
            s->model->kept[i].refused = true;
    }
}

/* Commit or roll back a trial. */
ArgandResult scene_finish(ArgandScene *s, Model *trial, ArgandResult r)
{
    ArgandColorMap *map = NULL;
    if (!r) r = kept_settle(s, trial);
    if (!r && trial->fresh_tree) return finish_fresh(s, trial);
    if (!r) r = look_make(s, &trial->look, &map);
    char saved[SCENE_ERROR_BYTES];
    if (!r) r = scene_styles_tick(s, trial);
    const bool commands = r == ARGAND_RESULT_OK;
    if (!r) r = sync(s, trial);
    if (r) {
        argand_color_map_destroy(map);
        memcpy(saved, s->error, sizeof saved);
        if (commands) restore_tree(s, s->model, trial);
        memcpy(s->error, saved, sizeof saved);
        if (!s->error[0]) scene_fail(s, "$", "Transaction failed");
        kept_refused(s);
        scene_model_destroy(s, trial);
        s->trial = NULL;
        return r;
    }
    remove_missing(s, s->model, trial);
    scene_clicks_settle(s, trial);
    commit_focus(s, trial);
    look_commit(s, &trial->look, map);
    scene_model_destroy(s, s->model);
    s->model = trial;
    s->trial = NULL;
    scene_committed(s);
    return scene_terminal_writes(s, trial);
}

ArgandResult scene_begin(ArgandScene *s, Model **trial)
{
    s->error[0] = 0;
    if (s->trial) return ARGAND_RESULT_WRONG_PHASE;
    s->rests_until = 0;
    const ArgandResult r = scene_model_clone(s, s->model, trial);
    if (r) return scene_fail(s, "$", "Allocation failed"), r;
    s->trial = *trial;
    s->deferred = false;
    s->dirty_values = false;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_command(ArgandScene *scene, ArgandByteView text)
{
    if (!scene || (!text.data && text.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Model *t;
    ArgandResult r = scene_begin(scene, &t);
    if (r) return r;
    ArgandJson *j;
    ArgandJsonError error;
    if ((r = argand_json_parse(argand_allocator_arg(&scene->allocator), text, &scene->options.json, &j, &error))) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        scene_fail(scene, "$", message);
        return scene_finish(scene, t, r);
    }
    if (argand_json_token(j, 0)->type == ARGAND_JSON_ARRAY) {
        uint32_t k = 0;
        for (uint32_t item = argand_json_first(j, 0); item != ARGAND_JSON_NONE && !r; item = argand_json_after(j, 0, item), k++) {
            char at[32];
            snprintf(at, sizeof at, "$[%u]", k);
            r = scene_run(scene, t, j, item, at, false);
        }
    } else r = scene_run(scene, t, j, 0, "$", false);
    argand_json_destroy(j);
    r = scene_finish(scene, t, r);
    /* Input and time commands run once their transaction has committed. */
    const size_t pending = scene->input_count;
    char refused[SCENE_ERROR_BYTES] = "";
    scene->input_count = 0;
    for (size_t i = 0; !r && i < pending; i++) {
        SceneInput *in = &scene->inputs[i];
        if (in->time) {
            r = argand_scene_advance(scene, in->now, in->motion);
            if (!r) scene_note(refused, scene->error);
            continue;
        }
        ArgandDispatchResult routed;
        ArgandByteView text = {in->text, in->text_bytes};
        in->event.at = scene->model->time;
        if (in->event.kind == ARGAND_EVENT_TEXT || in->event.kind == ARGAND_EVENT_PASTE) {
            in->event.data.text = text;
            text = (ArgandByteView){0};
        }
        r = argand_scene_dispatch(scene, &in->event, text, NULL, &routed);
        if (r && !scene->error[0]) scene_fail(scene, "$", "The input was refused");
    }
    if (refused[0]) {
        if (!r) scene->error[0] = 0;
        scene_note(scene->error, refused);
    }
    return r;
}

/* ---- clock, input ---- */

/* floor(((us + 1) * hz - 1) / 1e6), by whole seconds so that no product
 * outgrows 64 bits: the step the time us falls in. */
static uint64_t step_at(const ArgandScene *s, uint64_t us)
{
    const uint64_t hz = s->options.steps_per_second, seconds = (us + 1) / 1000000, rest = (us + 1) % 1000000;
    return rest ? seconds * hz + (rest * hz - 1) / 1000000 : seconds * hz - 1;
}

/* floor(step * 1e6 / hz): the time step runs at. */
static uint64_t step_time(const ArgandScene *s, uint64_t step)
{
    const uint64_t hz = s->options.steps_per_second;
    return step / hz * 1000000 + step % hz * 1000000 / hz;
}

/* How many of the steps after this one, up to desired, would find nothing to
 * do: no command is due and no rule can change before the last of them. */
static uint64_t quiet_steps(const ArgandScene *s, const Model *m, uint64_t desired)
{
    const uint64_t timer = scene_timers_next(m);
    uint64_t next = s->next_change < timer ? s->next_change : timer;
    for (uint32_t i = 0; i < s->options.schedules; i++)
        if (m->pending[i].used && m->pending[i].at_us < next) next = m->pending[i].at_us;
    if (next <= m->time) return 0;
    if (next > SCENE_LAST_US) return desired - m->step;
    const uint64_t last = step_at(s, next - 1);
    return (last < desired ? last : desired) - m->step;
}

/* An advance made of chunks commits after each of them. The commits in a
 * quiet stretch can be one, when no element or style guard follows the time. */
static bool still(const ArgandScene *s, const Model *m)
{
    for (size_t i = 0; i < m->element_count; i++) if (m->elements[i]->dynamic || m->elements[i]->dirty) return false;
    for (uint32_t i = 0; i < s->options.style_rules; i++) if (m->styles[i].used && argand_expression_moves(m->styles[i].guard)) return false;
    return true;
}

/* Component output becomes events of the same transaction. */
static ArgandResult collect(ArgandScene *scene, Model *t)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < t->element_count; i++) {
        Element *e = t->elements[i];
        if (!e->collects) continue;
        const OpEntry *op = find_op(scene, e->op);
        if (!op || !op->op.collect || e->fresh || !node_alive(scene, e->node)) continue;
        char at[SCENE_ERROR_BYTES];
        snprintf(at, sizeof at, "element %s", e->id);
        ArgandSceneContext context = {scene, t, at, e, parent_node(scene, t, e), NULL, false, NULL, NULL, false, 0};
        scene->deferred = true;
        r = op->op.collect(&context, NULL, op->op.user);
        scene->deferred = false;
    }
    return r;
}

/* With no value or component work to commit, advancing changes just the
 * clock. A node removed directly from the borrowed tree still needs sync. */
static bool clock_only(ArgandScene *scene)
{
    Model *model = scene->model;
    if (scene_styles_any(scene, model)) return false;
    for (uint32_t i = 0; i < scene->options.triggers; ++i)
        if (model->triggers[i].used) return false;
    for (uint32_t i = 0; i < scene->options.schedules; ++i)
        if (model->pending[i].used) return false;
    if (scene_timers_next(model) != UINT64_MAX) return false;
    for (size_t i = 0; i < model->element_count; ++i) {
        const Element *element = model->elements[i];
        if (element->dynamic || element->dirty || element->fresh || element->collects || scene_shown_asks(element) || !node_alive(scene, element->node))
            return false;
    }
    return true;
}

/* The result of an advance, with the due commands it dropped on the way. */
static ArgandResult told(ArgandScene *s, const char *refused, ArgandResult r)
{
    scene_note(s->error, refused);
    return r;
}

ArgandResult argand_scene_advance(ArgandScene *scene, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    if (!scene || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (now < scene->model->time) {
        scene->error[0] = 0;
        scene_fail(scene, "$", "Time must be monotonic; restore a snapshot to seek backward");
        return ARGAND_RESULT_OUT_OF_RANGE;
    }
    if (now > SCENE_LAST_US) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint64_t desired = step_at(scene, now);
    if (!scene->trial && (clock_only(scene) || (motion == scene->motion && scene_rests(scene, now)))) {
        scene->error[0] = 0;
        scene->motion = motion;
        scene->model->time = now;
        scene->model->step = desired;
        if (argand_tree_tick(scene->tree, now, motion))
            return scene_fail(scene, "$", "Tree tick failed"), ARGAND_RESULT_CALLBACK_FAILED;
        return ARGAND_RESULT_OK;
    }
    const uint32_t chunk = scene->options.advance_chunk_steps;
    bool committed = false;
    char refused[SCENE_ERROR_BYTES] = "";
    scene->careful = false;
    for (;;) {
        Model *t;
        scene->due_ran = false;
        scene->refused[0] = 0;
        ArgandResult r = scene_begin(scene, &t);
        if (r) scene_note(scene->error, refused);
        if (r) return r;
        uint64_t budget = chunk ? chunk : UINT64_MAX;
        while (!r && t->step < desired && budget) {
            t->step++;
            budget--;
            t->time = step_time(scene, t->step);
            r = scene_run_scheduled(scene, t);
            if (!r) r = scene_timers_run(scene, t);
            if (!r) r = scene_values_tick(scene, t);
            if (!r) r = scene_shown_step(scene, t);
            if (r) break;
            uint64_t quiet = quiet_steps(scene, t, desired);
            if (quiet > budget) {
                quiet = committed && still(scene, t) ? budget + (quiet - budget) / chunk * chunk : budget;
                budget = 0;
            } else budget -= quiet;
            t->step += quiet;
            t->time = step_time(scene, t->step);
        }
        const bool done = t->step >= desired;
        if (!r && done) {
            t->time = now;
            r = collect(scene, t);
            if (!r) r = scene_values_tick(scene, t);
        }
        scene->motion = motion;
        scene->by_steps = true;
        r = scene_finish(scene, t, r);
        scene->by_steps = false;
        if (r && scene->due_ran && !scene->careful && r != ARGAND_RESULT_ALLOCATION_FAILED) {
            /* A due command may be what failed: run these steps again and
             * drop the ones that are refused. */
            scene->careful = true;
            continue;
        }
        if (r) {
            /* Chunks committed before the failure stand. */
            if (committed) {
                char saved[SCENE_ERROR_BYTES];
                memcpy(saved, scene->error, sizeof saved);
                argand_tree_tick(scene->tree, scene->model->time, motion);
                memcpy(scene->error, saved, sizeof saved);
            }
            return told(scene, refused, r);
        }
        scene_note(refused, scene->refused);
        scene->careful = false;
        committed = true;
        if (done) break;
    }
    if (argand_tree_tick(scene->tree, now, motion)) return scene_fail(scene, "$", "Tree tick failed"), told(scene, refused, ARGAND_RESULT_CALLBACK_FAILED);
    scene_settle_rest(scene);
    return told(scene, refused, ARGAND_RESULT_OK);
}

ArgandTimeUs argand_scene_time(const ArgandScene *scene) { return scene ? scene->model->time : 0; }

ArgandDeadline argand_scene_next_update(const ArgandScene *scene)
{
    if (!scene) return (ArgandDeadline){0};
    const Model *m = scene->model;
    ArgandDeadline next = argand_tree_next_update(scene->tree);
    if (scene->tree->published_read_time && (!next.scheduled || next.at > m->time + ARGAND_FRAME_US))
        next = (ArgandDeadline){true, m->time + ARGAND_FRAME_US};
    for (uint32_t i = 0; i < scene->options.schedules; i++)
        if (m->pending[i].used && (!next.scheduled || m->pending[i].at_us < next.at)) next = (ArgandDeadline){true, m->pending[i].at_us};
    return next;
}

/* Focus an element: its node, or, when that node takes no focus, the first
 * node inside it that does (the input row of a prompt with a look). */
static ArgandResult focus_element(ArgandTree *tree, ArgandNodeId node)
{
    if (!argand_tree_set_focus(tree, node)) return ARGAND_RESULT_OK;
    if (!node.tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (uint32_t slot = argand_tree_preorder(tree, node.slot, node.slot, true); slot != ARGAND_NO_SLOT;
         slot = argand_tree_preorder(tree, node.slot, slot, true))
        if (!argand_tree_set_focus(tree, argand_node_ref(tree, slot))) return ARGAND_RESULT_OK;
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_scene_render(ArgandScene *scene, ArgandCellSize size, const ArgandFrame **out)
{
    if (!scene || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* Nothing changed since the last frame: it is still the scene's frame, so it is not painted again. A scene with
     * operation or callback from outside the stock set in use is painted every time, as it always was. */
    if (scene->tree->parts != scene->own_parts) scene->foreign = true;
    if (!scene->focus && !scene->foreign && argand_tree_current(scene->tree, size)) {
        *out = argand_tree_frame(scene->tree);
        return ARGAND_RESULT_OK;
    }
    /* Painted whole: an invalidation that names one node says nothing about the others such a scene may have changed. */
    if (scene->foreign) argand_tree_dirty(scene->tree, ARGAND_INVALIDATE_PAINT);
    ArgandResult r = argand_tree_publish(scene->tree, size);
    if (!r && scene->focus) {
        /* A restored focus needs published geometry, then a repaint. */
        const Element *e = scene_element(scene->model, scene->focus);
        scene_text_set(scene, &scene->focus, NULL);
        if (e && !focus_element(scene->tree, e->node)) r = argand_tree_publish(scene->tree, size);
    }
    if (!r) *out = argand_tree_frame(scene->tree);
    return r;
}

static const char *control_name(ArgandControlEventKind kind)
{
    static const char *const names[] = {"activated", "item-changed", "checkbox-changed", "choice-changed",
                                        "scroll-changed", "editor-changed", "editor-submitted"};
    return (size_t)kind < sizeof names / sizeof *names ? names[kind] : "control";
}

/* What the document says of the mark, or what is in view now. The marks of a source are rows, and the host has those. */
static ArgandResult lanes_payload(ArgandScene *scene, const Element *owner, ArgandLanesEvent event, ArgandJson **out)
{
    static const char *const said[] = {"id", "lane", "action"};
    const bool viewed = event.kind == ARGAND_LANES_VIEWED, marked = event.kind <= ARGAND_LANES_POINTED && event.mark != ARGAND_LANES_NONE;
    *out = NULL;
    if ((!viewed && !marked) || !owner->realized) return ARGAND_RESULT_OK;
    ArgandJson *has = NULL;
    uint32_t mark = ARGAND_JSON_NONE;
    if (marked) {
        const ArgandResult r = parse(scene, (ArgandByteView){owner->realized, strlen(owner->realized)}, &has);
        if (r) return r;
        const uint32_t marks = argand_json_field(has, 0, "marks");
        if (marks != ARGAND_JSON_NONE) mark = argand_json_first(has, marks);
        for (uint32_t i = 0; i < event.mark && mark != ARGAND_JSON_NONE; i++) mark = argand_json_after(has, marks, mark);
        if (mark == ARGAND_JSON_NONE) { argand_json_destroy(has); return ARGAND_RESULT_OK; }
    }
    ArgandJsonWriter *w = NULL;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&scene->allocator), 0, &w);
    if (!r) {
        argand_json_write_begin(w, '{');
        if (viewed) {
            argand_json_write_key(w, "start");
            argand_json_write_number(w, event.start);
            argand_json_write_key(w, "end");
            argand_json_write_number(w, event.end);
        }
        for (size_t i = 0; marked && i < COUNT(said); i++) {
            const uint32_t field = argand_json_field(has, mark, said[i]);
            if (field == ARGAND_JSON_NONE) continue;
            argand_json_write_key(w, said[i]);
            argand_json_write_raw(w, argand_json_span(has, field));
        }
        r = argand_json_write_end(w);
    }
    if (!r) r = parse(scene, argand_json_writer_view(w), out);
    argand_json_writer_destroy(w);
    argand_json_destroy(has);
    return r;
}

/* Which line or heading it is: where it was and is, and of which file. The texts are the document's. */
static ArgandResult diff_payload(ArgandScene *scene, const Element *owner, ArgandDiffEvent event, ArgandJson **out)
{
    static const char *const kinds[] = {"same", "removed", "added"}, *const parts[] = {"changed", "unchanged", "file"};
    const ArgandDiff *diff;
    ArgandDiffSection section, file = {0};
    ArgandDiffLine line = {0};
    *out = NULL;
    /* It may be over by the time this is told. */
    if (argand_diff_view_diff(scene->tree, owner->node, &diff) || argand_diff_section(diff, event.section, &section)) return ARGAND_RESULT_OK;
    const bool one = event.line != ARGAND_DIFF_NONE;
    if (one && argand_diff_line(diff, event.line, &line)) return ARGAND_RESULT_OK;
    for (uint32_t i = event.section + 1; i-- > 0;)
        if (!argand_diff_section(diff, i, &file) && file.kind == ARGAND_DIFF_FILE) break; else file.title.count = 0;
    ArgandJsonWriter *w = NULL;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&scene->allocator), 0, &w);
    if (!r) {
        const uint32_t before = one ? line.before : section.before, after = one ? line.after : section.after;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "kind");
        argand_json_write_text(w, one ? kinds[line.kind] : parts[section.kind]);
        if (before) { argand_json_write_key(w, "before"); argand_json_write_number(w, before); }
        if (after) { argand_json_write_key(w, "after"); argand_json_write_number(w, after); }
        if (file.title.count) { argand_json_write_key(w, "file"); argand_json_write_string(w, file.title); }
        r = argand_json_write_end(w);
    }
    if (!r) r = parse(scene, argand_json_writer_view(w), out);
    argand_json_writer_destroy(w);
    return r;
}

/* What a form's event says besides its number: the field by its name with what it holds, every field of a form that
 * was sent, the field that was wrong with why. */
static ArgandResult form_payload(ArgandScene *scene, ArgandNodeId form, ArgandFormEvent event, ArgandJson **out)
{
    ArgandFormState state;
    ArgandFormValue held;
    ArgandJsonWriter *w = NULL;
    *out = NULL;
    if (event.kind == ARGAND_FORM_CANCELLED || event.kind == ARGAND_FORM_STEPPED) return ARGAND_RESULT_OK;
    ArgandResult r = argand_form_state(scene->tree, form, &state);
    if (!r) r = argand_json_writer_create(argand_allocator_arg(&scene->allocator), 0, &w);
    if (r) return r;
    argand_json_write_begin(w, '{');
    if (event.kind == ARGAND_FORM_SUBMITTED) {
        argand_json_write_key(w, "values");
        argand_json_write_begin(w, '{');
        for (uint32_t i = 0; i < state.fields && !r; i++) {
            r = argand_form_get(scene->tree, form, i, &held);
            if (r) break;
            char name[65];
            memcpy(name, held.name.data, held.name.count);
            name[held.name.count] = 0;
            argand_json_write_key(w, name);
            if (held.kind == ARGAND_FORM_TOGGLE) argand_json_write_bool(w, held.on);
            else argand_json_write_string(w, held.text);
        }
        argand_json_write_end(w);
    } else if (event.field < state.fields && !(r = argand_form_get(scene->tree, form, event.field, &held))) {
        argand_json_write_key(w, "field");
        argand_json_write_string(w, held.name);
        if (event.kind == ARGAND_FORM_REFUSED) {
            argand_json_write_key(w, "error");
            argand_json_write_string(w, held.error);
        } else if (held.kind == ARGAND_FORM_TOGGLE) {
            argand_json_write_key(w, "on");
            argand_json_write_bool(w, held.on);
        } else if (held.kind != ARGAND_FORM_SECRET) {
            argand_json_write_key(w, "text");
            argand_json_write_string(w, held.text);
        }
    }
    if (!r) r = argand_json_write_end(w);
    if (!r) r = parse(scene, argand_json_writer_view(w), out);
    argand_json_writer_destroy(w);
    return r;
}

ArgandResult argand_scene_dispatch(ArgandScene *scene, const ArgandEvent *event, ArgandByteView key_text,
                                   const ArgandDispatchPolicy *policy, ArgandDispatchResult *out)
{
    if (!scene || !event) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = argand_tree_dispatch(scene->tree, event, key_text, policy, out);
    if (r) return r;
    if (!scene->trial) scene_click_press(scene, event, out);
    Model *t;
    if ((r = scene_begin(scene, &t))) return r;
    ArgandEventIntentView view;
    while (!r && argand_tree_peek_event_intent(scene->tree, &view)) {
        const Element *owner = NULL;
        for (size_t i = 0; i < t->element_count; i++)
            if (same_node(t->elements[i]->node, view.intent.source)) owner = t->elements[i];
        const char *host = NULL;
        for (size_t i = 0; !owner && i < scene->host_name_count; i++)
            if (same_node(scene->host_names[i].node, view.intent.source)) host = scene->host_names[i].name;
        char what[48], payload[96], *path;
        double value = 0;
        bool has_payload = false;
        ArgandControlEvent control;
        ArgandColorPickerEvent picked;
        ArgandTableEvent table;
        if (view.intent.kind == ARGAND_INTENT_COLOR && !argand_color_picker_event_decode(view.intent, &picked)) {
            path = owner ? scene_built(scene, "/element/%s", owner->id) : host ? scene_built(scene, "/host/%s", host) : scene_built(scene, "/host/node");
            scene->deferred = true;
            r = path ? scene_color_events(scene, t, owner, path, &picked) : ARGAND_RESULT_ALLOCATION_FAILED;
            scene->deferred = false;
            scene_text_free(scene, path);
            argand_tree_pop_intent(scene->tree);
            continue;
        }
        ArgandMenuChosen chosen;
        size_t page;
        ArgandSliderChange slid;
        ArgandSplitMove moved;
        ArgandAccordionToggled toggled;
        size_t crumb, turned;
        ArgandFormEvent formed;
        ArgandLanesEvent went;
        ArgandDiffEvent differs;
        ArgandTerminalViewEvent shown;
        const char *said;
        ArgandJson *node = NULL;
        if (view.intent.kind == ARGAND_INTENT_CONTROL && !argand_control_event_decode(view.intent, &control)) {
            snprintf(what, sizeof what, "%s", control_name(control.kind));
            value = (double)control.value;
        } else if (view.intent.kind == ARGAND_INTENT_MENU && !argand_menu_chosen_decode(view.intent, &chosen)) {
            snprintf(what, sizeof what, "menu-chosen");
            value = (double)chosen.id;
        } else if (view.intent.kind == ARGAND_INTENT_TABS && !argand_tabs_selected_decode(view.intent, &page)) {
            snprintf(what, sizeof what, "tab-selected");
            value = (double)page;
        } else if (view.intent.kind == ARGAND_INTENT_SLIDER && !argand_slider_change_decode(view.intent, &slid)) {
            snprintf(what, sizeof what, slid.thumb ? "slider-high-changed" : "slider-changed");
            value = slid.thumb ? slid.high : slid.value;
        } else if (view.intent.kind == ARGAND_INTENT_SPLIT && !argand_split_move_decode(view.intent, &moved)) {
            snprintf(what, sizeof what, "split-moved");
            value = (double)moved.at;
        } else if (view.intent.kind == ARGAND_INTENT_ACCORDION && !argand_accordion_toggled_decode(view.intent, &toggled)) {
            snprintf(what, sizeof what, toggled.open ? "section-opened" : "section-closed");
            value = (double)toggled.index;
        } else if (view.intent.kind == ARGAND_INTENT_BREADCRUMB && !argand_breadcrumb_chosen_decode(view.intent, &crumb)) {
            snprintf(what, sizeof what, "crumb-chosen");
            value = (double)crumb;
        } else if (view.intent.kind == ARGAND_INTENT_PAGES && !argand_pages_chosen_decode(view.intent, &turned)) {
            snprintf(what, sizeof what, "page-chosen");
            value = (double)turned;
        } else if (view.intent.kind == ARGAND_INTENT_FORM && owner && !argand_form_event_decode(view.intent, &formed)) {
            static const char *const names[] = {"form-changed", "form-submitted", "form-refused", "form-cancelled", "form-stepped"};
            snprintf(what, sizeof what, "%s", names[formed.kind]);
            value = formed.field == ARGAND_FORM_NONE ? -1 : (double)formed.field;
            r = form_payload(scene, owner->node, formed, &node);
        } else if (view.intent.kind == ARGAND_INTENT_MODAL_DISMISS) {
            snprintf(what, sizeof what, "dismiss");
        } else if (view.intent.kind == ARGAND_INTENT_TABLE && !argand_table_event_decode(view, &table)) {
            static const char *const names[] = {"row-selected", "scroll-changed", "sort-changed", "column-resized", "columns-scrolled"};
            snprintf(what, sizeof what, "%s", names[table.kind]);
            value = (double)table.index;
            if (table.kind == ARGAND_TABLE_SORTED) {
                snprintf(payload, sizeof payload, "{\"order\":\"%s\"}",
                         table.order == ARGAND_TABLE_ASCENDING ? "ascending" : "descending");
                has_payload = true;
            } else if (table.kind == ARGAND_TABLE_RESIZED) {
                snprintf(payload, sizeof payload, "{\"width\":%u}", (unsigned)table.width);
                has_payload = true;
            } else if (table.kind == ARGAND_TABLE_SELECTED && owner) {
                uint32_t row;
                const bool from = argand_json_field(owner->args, 0, "source") != ARGAND_JSON_NONE &&
                                  !argand_table_row(scene->tree, owner->node, table.index, &row);
                const bool cell = view.field_count == 4;
                if (from && cell) snprintf(payload, sizeof payload, "{\"row\":%u,\"column\":%u}", (unsigned)row, (unsigned)table.column);
                else if (from) snprintf(payload, sizeof payload, "{\"row\":%u}", (unsigned)row);
                else if (cell) snprintf(payload, sizeof payload, "{\"column\":%u}", (unsigned)table.column);
                has_payload = from || cell;
            }
        } else if (view.intent.kind == ARGAND_INTENT_LANES && !argand_lanes_event_decode(view, &went)) {
            static const char *const names[] = {"mark-selected", "mark-activated", "mark-pointed", "lanes-viewed", "lanes-cursor", "lanes-scrolled"};
            snprintf(what, sizeof what, "%s", names[went.kind]);
            value = went.kind == ARGAND_LANES_SCROLLED ? (double)went.line : went.kind > ARGAND_LANES_POINTED ? went.start :
                    went.mark == ARGAND_LANES_NONE ? -1 : (double)went.mark;
            if (owner) r = lanes_payload(scene, owner, went, &node);
        } else if (view.intent.kind == ARGAND_INTENT_DIFF && !argand_diff_event_decode(view, &differs)) {
            static const char *const names[] = {"diff-selected", "diff-activated", "diff-folded", "diff-unfolded", "diff-scrolled"};
            snprintf(what, sizeof what, "%s", names[differs.kind]);
            value = differs.kind == ARGAND_DIFF_SCROLLED ? differs.row : differs.kind > ARGAND_DIFF_ACTIVATED ? differs.section :
                    differs.line == ARGAND_DIFF_NONE ? -1 : (double)differs.line;
            if (owner && differs.kind != ARGAND_DIFF_SCROLLED) r = diff_payload(scene, owner, differs, &node);
        } else if (view.intent.kind == ARGAND_INTENT_TERMINAL && !argand_terminal_view_event_decode(view, &shown)) {
            if (!scene_terminal_event(scene, owner, view.intent.source, shown, &said, &value)) {
                argand_tree_pop_intent(scene->tree);
                continue;
            }
            snprintf(what, sizeof what, "%s", said);
        } else snprintf(what, sizeof what, "intent-%08x", (unsigned)view.intent.kind);
        path = owner ? scene_built(scene, "/element/%s/%s", owner->id, what) : host ? scene_built(scene, "/host/%s/%s", host, what) :
                       scene_built(scene, "/host/node/%s", what);
        if (!path && !r) r = ARGAND_RESULT_ALLOCATION_FAILED;
        if (!owner && !host) {
            snprintf(payload, sizeof payload, "{\"slot\":%u,\"generation\":%u}", (unsigned)view.intent.source.slot,
                     (unsigned)view.intent.source.generation);
            has_payload = true;
        }
        if (!r && has_payload) r = parse(scene, (ArgandByteView){payload, strlen(payload)}, &node);
        if (!r && owner && (!node || view.intent.kind == ARGAND_INTENT_TABLE)) r = scene_words(scene, t, owner, path, what, value, &node);
        scene->deferred = true;
        if (!r) r = scene_intent_emit(scene, t, path, value, node, 0);
        scene->deferred = false;
        argand_json_destroy(node);
        scene_text_free(scene, path);
        argand_tree_pop_intent(scene->tree);
    }
    if (!r) r = collect(scene, t);
    if (!r) r = scene_click_input(scene, t, event, out);
    if (!r) r = scene_key_input(scene, t, event, key_text, out);
    if (!r && event->kind != ARGAND_EVENT_RESIZE && event->kind != ARGAND_EVENT_HOST_CANCEL && event->kind != ARGAND_EVENT_POINTER_CANCEL) scene_timers_input(t);
    if (!r) r = scene_values_tick(scene, t);
    return scene_finish(scene, t, r);
}

ArgandResult argand_scene_context_emit(ArgandSceneContext *c, const char *what, double value, ArgandByteView payload)
{
    if (!c || !c->element || !what || !what[0] || (!payload.data && payload.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandJson *json = NULL;
    if (payload.count && parse(c->scene, payload, &json)) return argand_scene_context_fail(c, NULL, "Event payload is not JSON");
    char *path = scene_built(c->scene, "/element/%s/%s", c->element->id, what);
    const ArgandResult r = path ? scene_intent_emit(c->scene, c->model, path, value, json, 0) : ARGAND_RESULT_ALLOCATION_FAILED;
    scene_text_free(c->scene, path);
    argand_json_destroy(json);
    return r;
}

/* Run one command on a throwaway copy, realizing it, then put the tree back. */
ArgandResult scene_probe(ArgandScene *s, Model *m, const ArgandJson *j, uint32_t token, const char *at)
{
    Model *p;
    ArgandResult r = scene_model_clone(s, m, &p);
    if (r) return r;
    const bool deferred = s->deferred, dirty = s->dirty_values;
    s->deferred = false;
    r = scene_run(s, p, j, token, at, true);
    s->deferred = deferred;
    s->dirty_values = dirty;
    if (!r) {
        r = sync(s, p);
        restore_tree(s, s->model, p);
    }
    scene_model_destroy(s, p);
    return r;
}

/* A value bound to an element field must be a valid value of that field. */
ArgandResult scene_validate_binding(ArgandScene *s, Model *m, const char *element, const char *field, uint32_t slot,
                                    const char *at)
{
    const Element *e = scene_element(m, element);
    const OpEntry *op = e ? find_op(s, e->op) : NULL;
    const ArgandSceneField *f = op ? table_find(op->op.fields, op->op.field_count, field) : NULL;
    if (!f) return scene_fail(s, at, "Binding names no element field");
    ArgandJsonWriter *w = s->scratch;
    argand_json_writer_reset(w);
    argand_store_write(m->store, slot, w);
    ArgandJson *value;
    if (parse(s, argand_json_writer_view(w), &value)) return scene_fail(s, at, "Bound value rejected");
    Validate v = {s, m, false, false};
    ArgandSceneField plain = *f;
    plain.flags &= ~(uint32_t)ARGAND_SCENE_DYNAMIC;
    const ArgandResult r = validate_field(&v, &plain, value, 0, at);
    argand_json_destroy(value);
    return r;
}

/* Write a bound value into its element's authored field. */
ArgandResult scene_bind_write(ArgandScene *s, Model *m, uint32_t slot)
{
    if (slot >= m->meta_count || !m->meta[slot].bind_element) return ARGAND_RESULT_OK;
    const ValueMeta *meta = &m->meta[slot];
    ArgandResult r = scene_validate_binding(s, m, meta->bind_element, meta->bind_field, slot, argand_store_path(m->store, slot));
    if (r) return r;
    Element *e = scene_element(m, meta->bind_element);
    ArgandJsonWriter *w;
    if ((r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) return r;
    argand_json_write_begin(w, '{');
    for (uint32_t key = argand_json_first(e->args, 0); key != ARGAND_JSON_NONE; key = argand_json_after(e->args, 0, key)) {
        if (argand_json_string_equal(e->args, key, meta->bind_field)) continue;
        char name[96];
        argand_json_string(e->args, key, name, sizeof name, NULL);
        argand_json_write_key(w, name);
        argand_json_write_raw(w, argand_json_span(e->args, key + 1));
    }
    argand_json_write_key(w, meta->bind_field);
    argand_store_write(m->store, slot, w);
    argand_json_write_end(w);
    ArgandJson *merged = NULL;
    r = argand_json_writer_status(w);
    if (!r) r = parse(s, argand_json_writer_view(w), &merged);
    argand_json_writer_destroy(w);
    if (r) return scene_fail(s, argand_store_path(m->store, slot), "Bound value rejected");
    argand_json_destroy(e->args);
    e->args = merged;
    e->dirty = true;
    e->authored_us = m->time;
    return ARGAND_RESULT_OK;
}

static Model *current(ArgandScene *s) { return s->eval ? s->eval : s->trial ? s->trial : s->model; }

static const char *const property_names[] = {"", "text", "value", "checked", "selected", "offset", "foreground", "background"};

/* ---- motion leaves ----
 * {"track": {"keys": [{"atUs", "value", "easing"}...], "repeat", "startUs"}}
 * is a keyframe track over scene time: 1 to 64 keys in strictly ascending
 * atUs, each easing shaping the segment that starts at its key. Before the
 * first key the track holds its value; "repeat" (once, loop, ping-pong)
 * says what follows the last. startUs is the scene time the keys count from.
 * {"wave": {"shape", "periodUs", "min", "max", "phase", "startUs"}} is an
 * oscillator between min and max, starting at min for phase zero (phase is
 * in turns): sine, triangle, saw (rising) or square. Both are numeric
 * leaves, so any number a document holds can move without a callback. */
enum { TRACK_KEYS = 64 };

static bool member_bounded(const ArgandJson *j, uint32_t object, const char *name, double fallback, double limit, double *out)
{
    const uint32_t at = argand_json_field(j, object, name);
    if (at == ARGAND_JSON_NONE) { *out = fallback; return true; }
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (t->type != ARGAND_JSON_NUMBER || !(t->number >= -limit && t->number <= limit)) return false;
    *out = t->number;
    return true;
}

static bool member_number(const ArgandJson *j, uint32_t object, const char *name, double fallback, double *out)
{
    return member_bounded(j, object, name, fallback, ARGAND_DATA_NUMBER_LIMIT, out);
}

static bool member_time(const ArgandJson *j, uint32_t object, const char *name, uint64_t *out)
{
    double value;
    if (!member_bounded(j, object, name, 0, (double)SCENE_LAST_US, &value) || value < 0 || value != (double)(uint64_t)value) return false;
    *out = (uint64_t)value;
    return true;
}

#define MOTION_EASINGS "linear ease-in ease-out ease-in-out smooth smoother sine step-start step-end cubic-in-out bounce-out spring"

static ArgandResult track_sample(ArgandScene *s, const ArgandJson *j, uint32_t track, ArgandTimeUs now, double *out)
{
    if (argand_json_token(j, track)->type != ARGAND_JSON_OBJECT) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t list = argand_json_field(j, track, "keys"), repeat_at = argand_json_field(j, track, "repeat");
    if (list == ARGAND_JSON_NONE || argand_json_token(j, list)->type != ARGAND_JSON_ARRAY) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t n = argand_json_token(j, list)->count;
    const size_t members = 1u + (repeat_at != ARGAND_JSON_NONE) + (argand_json_field(j, track, "startUs") != ARGAND_JSON_NONE);
    if (!n || n > TRACK_KEYS || argand_json_token(j, track)->count != members) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandKeyframe keys[TRACK_KEYS];
    uint64_t first = 0, start = 0;
    uint32_t at = argand_json_first(j, list);
    for (uint32_t i = 0; i < n; ++i, at = argand_json_after(j, list, at)) {
        if (at == ARGAND_JSON_NONE || argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) return ARGAND_RESULT_INVALID_ARGUMENT;
        const uint32_t easing = argand_json_field(j, at, "easing");
        size_t ease = 0;
        uint64_t when;
        if (argand_json_field(j, at, "value") == ARGAND_JSON_NONE || !member_number(j, at, "value", 0, &keys[i].value) ||
            !member_time(j, at, "atUs", &when) || (easing != ARGAND_JSON_NONE && !choice_index(MOTION_EASINGS, j, easing, &ease)) ||
            argand_json_token(j, at)->count != 1u + (argand_json_field(j, at, "atUs") != ARGAND_JSON_NONE) + (easing != ARGAND_JSON_NONE))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        if (!i) first = when;
        else if (when <= first + keys[i - 1].at_us) return ARGAND_RESULT_INVALID_ARGUMENT;
        keys[i].at_us = when - first;
        keys[i].easing = (ArgandEasing)ease;
    }
    size_t repeat = 0;
    if (repeat_at != ARGAND_JSON_NONE && !choice_index("once loop ping-pong", j, repeat_at, &repeat)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!member_time(j, track, "startUs", &start)) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* A single key cannot repeat; it is a constant. */
    const ArgandKeyframeTrack sampled = {keys, n, first, n > 1 ? (ArgandRepeat)repeat : ARGAND_ONCE};
    ArgandAnimationSample sample;
    if (argand_keyframes_sample(&sampled, now > start ? now - start : 0, &sample) != ARGAND_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    double least = keys[0].value, most = keys[0].value;
    for (uint32_t i = 1; i < n; ++i) { least = fmin(least, keys[i].value); most = fmax(most, keys[i].value); }
    const double held = fmin(fmax(sample.value, least), most);
    s->beyond |= held != sample.value;
    *out = s->hold ? held : sample.value;
    return ARGAND_RESULT_OK;
}

static ArgandResult wave_sample(const ArgandJson *j, uint32_t wave, ArgandTimeUs now, double *out)
{
    if (argand_json_token(j, wave)->type != ARGAND_JSON_OBJECT) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const char *const names[] = {"shape", "periodUs", "min", "max", "phase", "startUs"};
    size_t known = 0;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) known += argand_json_field(j, wave, names[i]) != ARGAND_JSON_NONE;
    const uint32_t shape_at = argand_json_field(j, wave, "shape");
    size_t shape = 0;
    uint64_t period, start;
    double low, high, phase;
    if (known != argand_json_token(j, wave)->count || (shape_at != ARGAND_JSON_NONE && !choice_index("sine triangle saw square", j, shape_at, &shape)) ||
        !member_time(j, wave, "periodUs", &period) || !period || !member_time(j, wave, "startUs", &start) ||
        !member_number(j, wave, "min", 0, &low) || !member_number(j, wave, "max", 1, &high) ||
        !member_number(j, wave, "phase", 0, &phase))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t elapsed = now > start ? now - start : 0;
    double turn = phase + (double)(elapsed % period) / (double)period;
    turn -= floor(turn);
    double level;
    switch (shape) {
    case 0: level = 0.5 - 0.5 * argand_cos(turn * 6.283185307179586); break;
    case 1: level = turn < 0.5 ? turn * 2 : 2 - turn * 2; break;
    case 2: level = turn; break;
    default: level = turn < 0.5 ? 0 : 1; break;
    }
    *out = low + (high - low) * level;
    return ARGAND_RESULT_OK;
}

/* Extension leaves: {"time":"us"|"ms"|"s"}, {"element":id,"property":name}
 * reading a live node property, {"element":id,"field":name} reading the
 * element's resolved field, and the motion leaves above. */
static ArgandResult host_compile(void *context, const ArgandJson *j, uint32_t token, bool *claimed, bool *numeric, uint64_t *ref)
{
    ArgandScene *s = (ArgandScene *)context;
    const uint32_t time = argand_json_field(j, token, "time"), element = argand_json_field(j, token, "element");
    if (time != ARGAND_JSON_NONE) {
        size_t unit;
        if (argand_json_token(j, token)->count != 1 || !choice_index("us ms s", j, time, &unit)) return ARGAND_RESULT_INVALID_ARGUMENT;
        *claimed = *numeric = true;
        *ref = unit;
        s->reads |= ARGAND_EXPRESSION_CLOCK;
        return ARGAND_RESULT_OK;
    }
    const uint32_t track = argand_json_field(j, token, "track"), wave = argand_json_field(j, token, "wave");
    if (track != ARGAND_JSON_NONE || wave != ARGAND_JSON_NONE) {
        /* Motion as data: validated here, sampled at the scene's time. */
        if (argand_json_token(j, token)->count != 1) return ARGAND_RESULT_INVALID_ARGUMENT;
        double ignored;
        const ArgandResult r = track != ARGAND_JSON_NONE ? track_sample(s, j, track, 0, &ignored) : wave_sample(j, wave, 0, &ignored);
        if (r != ARGAND_RESULT_OK) return r;
        *claimed = *numeric = true;
        *ref = track != ARGAND_JSON_NONE ? 128 : 129;
        s->reads |= ARGAND_EXPRESSION_MOTION;
        return ARGAND_RESULT_OK;
    }
    if (element == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    const uint32_t property = argand_json_field(j, token, "property"), field = argand_json_field(j, token, "field");
    if (argand_json_token(j, token)->count != 2 || (property == ARGAND_JSON_NONE) == (field == ARGAND_JSON_NONE) ||
        !scene_element_at(current(s), j, element)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t which = 0;
    if (property != ARGAND_JSON_NONE && !choice_index("text value checked selected offset foreground background", j, property, &which))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (field != ARGAND_JSON_NONE && argand_json_token(j, field)->type != ARGAND_JSON_STRING) return ARGAND_RESULT_INVALID_ARGUMENT;
    *claimed = true;
    *numeric = property != ARGAND_JSON_NONE && (which == 1 || which == 4);
    if (property != ARGAND_JSON_NONE) s->reads |= ARGAND_EXPRESSION_LIVE;
    *ref = property != ARGAND_JSON_NONE ? 16 + which : 64;
    return ARGAND_RESULT_OK;
}

/* The leaves that follow the clock, as numbers. */
static bool host_sample(void *context, const ArgandJson *j, uint32_t token, uint64_t ref, double *out)
{
    ArgandScene *s = (ArgandScene *)context;
    const ArgandTimeUs now = current(s)->time;
    static const double scale[] = {1, 1000, 1000000};
    if (ref < 3) { *out = ref ? (double)now / scale[ref] : (double)now; return true; }
    if (ref == 128) return track_sample(s, j, argand_json_field(j, token, "track"), now, out) == ARGAND_RESULT_OK;
    return ref == 129 && wave_sample(j, argand_json_field(j, token, "wave"), now, out) == ARGAND_RESULT_OK;
}

static ArgandResult host_evaluate(void *context, const ArgandJson *j, uint32_t token, uint64_t ref, ArgandJsonWriter *out)
{
    ArgandScene *s = (ArgandScene *)context;
    Model *m = current(s);
    double number;
    if (ref < 3 || ref == 128 || ref == 129)
        return host_sample(context, j, token, ref, &number) ? argand_json_write_number(out, number) : ARGAND_RESULT_INVALID_ARGUMENT;
    char name[96];
    const Element *e = scene_element_at(m, j, argand_json_field(j, token, "element"));
    if (!e) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (ref == 64) {
        if (argand_json_string(j, argand_json_field(j, token, "field"), name, sizeof name, NULL) || !e->realized) return ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandJson *resolved;
        if (parse(s, (ArgandByteView){e->realized, strlen(e->realized)}, &resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const uint32_t at = argand_json_field(resolved, 0, name);
        const ArgandResult r = at == ARGAND_JSON_NONE ? ARGAND_RESULT_INVALID_ARGUMENT : argand_json_write_raw(out, argand_json_span(resolved, at));
        argand_json_destroy(resolved);
        return r;
    }
    ArgandValue value;
    if (!node_alive(s, e->node) || argand_tree_property_get(s->tree, (ArgandPropertyRef){.node = e->node, .id = (ArgandPropertyId)(ref - 16)}, &value))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    switch (value.kind) {
    case ARGAND_VALUE_BOOL: return argand_json_write_bool(out, value.as.flag);
    case ARGAND_VALUE_I64: return argand_json_write_number(out, (double)value.as.i64);
    case ARGAND_VALUE_U64: return argand_json_write_number(out, (double)value.as.u64);
    case ARGAND_VALUE_REAL: return argand_json_write_number(out, value.as.real);
    case ARGAND_VALUE_TEXT: return argand_json_write_string(out, value.as.text);
    case ARGAND_VALUE_RGBA: {
        char text[16];
        snprintf(text, sizeof text, "#%02x%02x%02x%02x", value.as.rgba.red, value.as.rgba.green, value.as.rgba.blue,
                 value.as.rgba.alpha);
        return argand_json_write_text(out, text);
    }
    }
    (void)property_names;
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

const ArgandExpressionHost *scene_host(ArgandScene *s) { return &s->host; }

ArgandResult scene_expression_compile(ArgandScene *s, const ArgandStore *store, ArgandExpressionLanguage language, const ArgandJson *json,
                                      uint32_t token, ArgandExpression **out)
{
    s->reads = 0;
    const ArgandResult r = argand_expression_compile(argand_allocator_arg(&s->allocator), store, language, json, token, &s->host, out);
    if (!r) argand_expression_mark(*out, s->reads, host_sample);
    return r;
}

/* ---- lifecycle ---- */

ArgandResult argand_scene_create(const ArgandAllocator *allocator, const ArgandSceneOptions *options, ArgandScene **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSceneOptions o = options ? *options : (ArgandSceneOptions){0};
    if (o.steps_per_second > 1000000) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!o.steps_per_second) o.steps_per_second = STOCK_STEPS;
    if (!o.values) o.values = STOCK_VALUES;
    if (!o.triggers) o.triggers = STOCK_TRIGGERS;
    if (!o.schedules) o.schedules = STOCK_SCHEDULES;
    if (!o.intents) o.intents = STOCK_INTENTS;
    if (!o.elements) o.elements = STOCK_ELEMENTS;
    if (!o.style_rules) o.style_rules = 32;
    if (!o.resources) o.resources = STOCK_RESOURCES;
    scene_pack_limits_stock(&o.packs);
    if (!o.id_bytes) o.id_bytes = 256;
    if (o.id_bytes < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandScene *s = (ArgandScene *)argand_heap_zalloc(&a, sizeof *s);
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    s->allocator = a;
    s->options = o;
    s->host = (ArgandExpressionHost){.context = s, .compile = host_compile, .evaluate = host_evaluate};
    s->restore_slot = -1;
    ArgandResult r = argand_tree_create(allocator, &s->tree);
    if (!r && !(s->model = scene_model_new(s))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) r = argand_json_writer_create(allocator, 0, &s->scratch);
    if (r) { argand_scene_destroy(s); return r; }
    *out = s;
    return ARGAND_RESULT_OK;
}

void argand_scene_destroy(ArgandScene *scene)
{
    if (!scene) return;
    ArgandAllocator a = scene->allocator;
    /* Mounted components can still use model-owned callback instances while
     * their disposers run. */
    argand_tree_destroy(scene->tree);
    scene->tree = NULL;
    argand_color_map_destroy(scene->look_map);
    scene_model_destroy(scene, scene->trial);
    scene_model_destroy(scene, scene->model);
    argand_heap_free(&a, scene->inputs);
    for (size_t i = 0; i < scene->op_count; i++) argand_heap_free(&a, scene->ops[i].name);
    for (size_t i = 0; i < scene->callback_count; i++) argand_heap_free(&a, scene->callbacks[i].name);
    argand_heap_free(&a, scene->ops);
    argand_heap_free(&a, scene->callbacks);
    for (size_t i = 0; i < scene->host_name_count; i++) argand_heap_free(&a, scene->host_names[i].name);
    argand_heap_free(&a, scene->host_names);
    argand_heap_free(&a, scene->focus);
    scene_told_drop(scene, &scene->told);
    argand_heap_free(&a, scene->click);
    scene_packs_free(scene);
    argand_json_writer_destroy(scene->scratch);
    argand_heap_free(&a, scene);
}

ArgandTree *argand_scene_tree(ArgandScene *scene) { return scene ? scene->tree : NULL; }

ArgandResult argand_scene_register_stock(ArgandScene *scene)
{
    if (!scene) return ARGAND_RESULT_INVALID_ARGUMENT;
    ++scene->own_registration;
    ArgandResult r = scene_register_values(scene);
    if (!r) r = scene_register_events(scene);
    if (!r) r = scene_register_shown(scene);
    if (!r) r = scene_register_place(scene);
    if (!r) r = scene_register_components(scene);
    if (!r) r = scene_register_assets(scene);
    if (!r) r = scene_register_rows(scene);
    if (!r) r = scene_register_terminal(scene);
    if (!r) r = scene_register_gradients(scene);
    if (!r) r = scene_register_views(scene);
    if (!r) r = scene_register_pickers(scene);
    if (!r) r = scene_register_formulas(scene);
    --scene->own_registration;
    return r;
}

/* ---- descriptions ---- */

static const char *const kind_names[] = {"number", "boolean", "string", "json"};

static void write_binding(const ValueMeta *meta, ArgandJsonWriter *w)
{
    if (!meta || !meta->bind_element) { argand_json_write_null(w); return; }
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "element");
    argand_json_write_text(w, meta->bind_element);
    argand_json_write_key(w, "field");
    argand_json_write_text(w, meta->bind_field);
    argand_json_write_end(w);
}

/* tree: the tree of a realized model, for what its nodes say of themselves; NULL writes the model alone. */
static void write_elements(const Model *m, const ArgandTree *tree, ArgandJsonWriter *w)
{
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < m->element_count; i++) {
        const Element *e = m->elements[i];
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id");
        argand_json_write_text(w, e->id);
        argand_json_write_key(w, "op");
        argand_json_write_text(w, e->op);
        argand_json_write_key(w, "args");
        argand_json_write_raw(w, argand_json_text(e->args));
        if (tree) {
            argand_json_write_key(w, "resolved");
            if (e->realized) argand_json_write_raw(w, (ArgandByteView){e->realized, strlen(e->realized)});
            else argand_json_write_null(w);
            argand_json_write_key(w, "dynamic");
            argand_json_write_bool(w, e->dynamic);
            scene_shown_write(e, false, w);
            ArgandTimeUs ends;
            if (e->realized && !strcmp(e->op, "text-effect") && !argand_text_effect_view_ends_(tree, e->node, &ends) &&
                ends <= SCENE_LAST_US) {
                argand_json_write_key(w, "endsUs");
                argand_json_write_integer(w, (int64_t)ends);
            }
        } else {
            argand_json_write_key(w, "order");
            argand_json_write_integer(w, (int64_t)e->order);
            scene_shown_write(e, true, w);
        }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
}

ArgandResult argand_scene_info(ArgandScene *scene, ArgandJsonWriter *w)
{
    if (!scene || !w) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Model *m = scene->model;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "timeUs");
    argand_json_write_integer(w, (int64_t)m->time);
    argand_json_write_key(w, "step");
    argand_json_write_integer(w, (int64_t)m->step);
    argand_json_write_key(w, "elements");
    write_elements(m, scene->tree, w);
    argand_json_write_key(w, "resources");
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < m->resource_count; i++) {
        const Resource *res = &m->resources[i];
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id"); argand_json_write_text(w, res->id);
        argand_json_write_key(w, "op"); argand_json_write_text(w, res->op);
        argand_json_write_key(w, "dependencies");
        argand_json_write_begin(w, '[');
        const OpEntry *op = find_op(scene, res->op);
        for (size_t k = 0; op && k < m->resource_count; k++)
            if (k != i && object_names(op->op.fields, op->op.field_count, res->args, 0, m->resources[k].id))
                argand_json_write_text(w, m->resources[k].id);
        argand_json_write_end(w);
        argand_json_write_key(w, "consumers");
        argand_json_write_begin(w, '[');
        for (size_t k = 0; k < m->resource_count; k++) {
            const OpEntry *other = find_op(scene, m->resources[k].op);
            if (k != i && other && object_names(other->op.fields, other->op.field_count, m->resources[k].args, 0, res->id))
                argand_json_write_text(w, m->resources[k].id);
        }
        for (size_t k = 0; k < m->element_count; k++)
            if (element_names(scene, m->elements[k], res->id)) argand_json_write_text(w, m->elements[k]->id);
        argand_json_write_end(w);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "values");
    argand_json_write_begin(w, '{');
    bool typed = false;
    for (uint32_t i = 0; i < argand_store_slots(m->store); i++) {
        if (!argand_store_used(m->store, i)) continue;
        argand_json_write_key(w, argand_store_path(m->store, i));
        argand_store_write(m->store, i, w);
        typed |= argand_store_kind(m->store, i) != ARGAND_DATA_NUMBER;
    }
    argand_json_write_end(w);
    if (typed) {
        argand_json_write_key(w, "valueTypes");
        argand_json_write_begin(w, '{');
        for (uint32_t i = 0; i < argand_store_slots(m->store); i++)
            if (argand_store_used(m->store, i) && argand_store_kind(m->store, i) != ARGAND_DATA_NUMBER) {
                argand_json_write_key(w, argand_store_path(m->store, i));
                argand_json_write_text(w, kind_names[argand_store_kind(m->store, i)]);
            }
        argand_json_write_end(w);
    }
    argand_json_write_key(w, "valueDescriptors");
    argand_json_write_begin(w, '{');
    for (uint32_t i = 0; i < argand_store_slots(m->store); i++) {
        if (!argand_store_used(m->store, i)) continue;
        argand_json_write_key(w, argand_store_path(m->store, i));
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "type");
        argand_json_write_text(w, kind_names[argand_store_kind(m->store, i)]);
        argand_json_write_key(w, "readonly");
        argand_json_write_bool(w, i < m->meta_count && m->meta[i].readonly);
        argand_json_write_key(w, "binding");
        write_binding(i < m->meta_count ? &m->meta[i] : NULL, w);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "triggers");
    scene_write_triggers(scene, m, w);
    argand_json_write_key(w, "styleRules");
    scene_write_styles(scene, m, w, false);
    argand_json_write_key(w, "intents");
    argand_json_write_begin(w, '[');
    uint64_t previous = 0;
    for (uint32_t n = 0; n < scene->options.intents; n++) {
        const Intent *chosen = NULL;
        for (uint32_t i = 0; i < scene->options.intents; i++)
            if (m->intents[i].used && m->intents[i].id > previous && (!chosen || m->intents[i].id < chosen->id)) chosen = &m->intents[i];
        if (!chosen) break;
        previous = chosen->id;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id"); argand_json_write_integer(w, (int64_t)chosen->id);
        argand_json_write_key(w, "messageId"); argand_json_write_number(w, chosen->message_id);
        argand_json_write_key(w, "actionId"); argand_json_write_number(w, chosen->action_id);
        argand_json_write_key(w, "messageSequence"); argand_json_write_integer(w, (int64_t)chosen->message_sequence);
        argand_json_write_key(w, "event"); argand_json_write_text(w, chosen->event);
        argand_json_write_key(w, "value"); argand_json_write_number(w, chosen->value);
        argand_json_write_key(w, "atUs"); argand_json_write_integer(w, (int64_t)chosen->at_us);
        if (chosen->payload) { argand_json_write_key(w, "payload"); argand_json_write_raw(w, argand_json_text(chosen->payload)); }
        if (chosen->taken) { argand_json_write_key(w, "taken"); argand_json_write_bool(w, true); }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "pending");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < scene->options.schedules; i++) {
        const Pending *p = &m->pending[i];
        if (!p->used) continue;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id"); argand_json_write_integer(w, p->id);
        argand_json_write_key(w, "atUs"); argand_json_write_integer(w, (int64_t)p->at_us);
        argand_json_write_key(w, "sequence"); argand_json_write_integer(w, (int64_t)p->sequence);
        argand_json_write_key(w, "command"); argand_json_write_raw(w, (ArgandByteView){p->command, p->length});
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    if (m->timer_count) scene_timers_write(m, w);
    argand_json_write_end(w);
    return argand_json_writer_status(w);
}

static const char *const type_names[] = {"number", "integer", "boolean", "string", "choice", "color", "glyph",
                                         "element", "path", "json", "object", "expression", "condition", "command",
                                         "callback", "map", "tuple", "resource"};

/* op is the op the fields belong to ("" for the common ones), path the
 * dotted path of the object they are members of, parent its field name: a
 * field without help of its own takes the help the help table gives it. */
static void write_fields(const ArgandSceneField *fields, size_t count, ArgandJsonWriter *w, const char *op, const char *path, const char *parent)
{
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < count; i++) {
        const ArgandSceneField *f = &fields[i];
        char here[SCENE_HELP_PATH];
        snprintf(here, sizeof here, "%s%s%s", path, path[0] ? "." : "", f->name);
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "name"); argand_json_write_text(w, f->name);
        argand_json_write_key(w, "type"); argand_json_write_text(w, type_names[f->type]);
        argand_json_write_key(w, "required"); argand_json_write_bool(w, (f->flags & ARGAND_SCENE_REQUIRED) != 0);
        argand_json_write_key(w, "list"); argand_json_write_bool(w, (f->flags & ARGAND_SCENE_LIST) != 0);
        argand_json_write_key(w, "dynamic"); argand_json_write_bool(w, (f->flags & ARGAND_SCENE_DYNAMIC) != 0);
        argand_json_write_key(w, "nullable"); argand_json_write_bool(w, (f->flags & ARGAND_SCENE_NULLABLE) != 0);
        if (f->flags & ARGAND_SCENE_BOUNDED) {
            argand_json_write_key(w, "minimum"); argand_json_write_number(w, f->minimum);
            argand_json_write_key(w, "maximum"); argand_json_write_number(w, f->maximum);
        }
        if (f->flags & ARGAND_SCENE_LIST) {
            argand_json_write_key(w, "minItems"); argand_json_write_integer(w, (int64_t)f->min_items);
            argand_json_write_key(w, "maxItems"); argand_json_write_integer(w, (int64_t)(f->max_items ? f->max_items : STOCK_ITEMS));
        }
        if (f->type == ARGAND_SCENE_CHOICE) {
            argand_json_write_key(w, "choices");
            argand_json_write_begin(w, '[');
            for (const char *p = f->choices; *p;) {
                const char *q = p;
                while (*q && *q != ' ') q++;
                argand_json_write_string(w, (ArgandByteView){p, (size_t)(q - p)});
                p = *q ? q + 1 : q;
            }
            argand_json_write_end(w);
        }
        if (f->type == ARGAND_SCENE_CALLBACK) { argand_json_write_key(w, "callbackKind"); argand_json_write_text(w, f->choices); }
        if (f->type == ARGAND_SCENE_RESOURCE) {
            argand_json_write_key(w, "resourceOps");
            argand_json_write_begin(w, '[');
            for (const char *p = f->choices; *p;) {
                const char *q = p;
                while (*q && *q != ' ') q++;
                argand_json_write_string(w, (ArgandByteView){p, (size_t)(q - p)});
                p = *q ? q + 1 : q;
            }
            argand_json_write_end(w);
        }
        if (names_role(f)) { argand_json_write_key(w, "ink"); argand_json_write_raw(w, (ArgandByteView){f->fallback, strlen(f->fallback)}); }
        else if (f->fallback) { argand_json_write_key(w, "default"); argand_json_write_raw(w, (ArgandByteView){f->fallback, strlen(f->fallback)}); }
        if (f->property) { argand_json_write_key(w, "property"); argand_json_write_integer(w, f->property); }
        const char *help = f->help ? f->help : scene_help_text(op, here, parent, f->name);
        if (help) { argand_json_write_key(w, "help"); argand_json_write_text(w, help); }
        if (f->type == ARGAND_SCENE_OBJECT || f->type == ARGAND_SCENE_MAP || f->type == ARGAND_SCENE_TUPLE) {
            argand_json_write_key(w, f->type == ARGAND_SCENE_MAP ? "values" : f->type == ARGAND_SCENE_TUPLE ? "items" : "fields");
            write_fields(f->fields, f->field_count, w, op, here, f->name);
        }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
}

ArgandResult argand_scene_help(const ArgandScene *scene, ArgandJsonWriter *w)
{
    if (!scene || !w) return ARGAND_RESULT_INVALID_ARGUMENT;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "format"); argand_json_write_text(w, "argand-scene-help");
    argand_json_write_key(w, "version"); argand_json_write_integer(w, 1);
    argand_json_write_key(w, "commonElementFields");
    write_fields(common_fields, COMMON_COUNT, w, "", "", "");
    argand_json_write_key(w, "commonResourceFields");
    write_fields(resource_fields, RESOURCE_COUNT, w, "", "", "");
    argand_json_write_key(w, "elementStates");
    argand_json_write_begin(w, '[');
    static const char *const states[] = {"selected", "checked", "focused", "hovered", "pressed"};
    for (size_t i = 0; i < sizeof states / sizeof *states; i++) argand_json_write_text(w, states[i]);
    argand_json_write_end(w);
    argand_json_write_key(w, "operations");
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < scene->op_count; i++) {
        const ArgandSceneOp *op = &scene->ops[i].op;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op"); argand_json_write_text(w, op->name);
        argand_json_write_key(w, "kind");
        argand_json_write_text(w, op->kind == ARGAND_SCENE_OP_ELEMENT ? "element" : op->kind == ARGAND_SCENE_OP_RESOURCE ? "resource" : "command");
        argand_json_write_key(w, "topLevel"); argand_json_write_bool(w, (op->flags & ARGAND_SCENE_OP_TOP_LEVEL) != 0);
        if (op->help) { argand_json_write_key(w, "help"); argand_json_write_text(w, op->help); }
        argand_json_write_key(w, "realizes");
        argand_json_write_begin(w, '[');
        for (const char *p = op->realizes ? op->realizes : ""; *p;) {
            const char *q = p;
            while (*q && *q != ' ') q++;
            argand_json_write_string(w, (ArgandByteView){p, (size_t)(q - p)});
            p = *q ? q + 1 : q;
        }
        argand_json_write_end(w);
        argand_json_write_key(w, "liveState"); argand_json_write_bool(w, op->save != NULL);
        argand_json_write_key(w, "fields");
        write_fields(op->fields, op->field_count, w, op->name, "", "");
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "callbacks");
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < scene->callback_count; i++) {
        const ArgandSceneCallback *c = &scene->callbacks[i].callback;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "name"); argand_json_write_text(w, c->name);
        argand_json_write_key(w, "kind"); argand_json_write_text(w, callback_kind_name(c->kind, c->signature));
        argand_json_write_key(w, "parameters"); argand_json_write_bool(w, c->make != NULL);
        if (c->help) { argand_json_write_key(w, "help"); argand_json_write_text(w, c->help); }
        if (scene->callbacks[i].stock) { argand_json_write_key(w, "stock"); argand_json_write_bool(w, true); }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    scene_write_packs(scene, w);
    argand_json_write_end(w);
    return argand_json_writer_status(w);
}

/* ---- live component state ---- */

/* Component state that input changed lives in node properties: capture the
 * property-backed fields of every element and the focused element. */
static void capture_live(ArgandScene *s, const Model *m, ArgandJsonWriter *w)
{
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "elements");
    argand_json_write_begin(w, '{');
    const ArgandNodeId focus = argand_tree_focus(s->tree);
    const char *focused = NULL;
    for (size_t i = 0; i < m->element_count; i++) {
        const Element *e = m->elements[i];
        const OpEntry *op = find_op(s, e->op);
        if (!op || !node_alive(s, e->node)) continue;
        if (same_node(e->node, focus)) focused = e->id;
        bool open = false;
        for (size_t k = 0; k < op->op.field_count; k++) {
            const ArgandSceneField *f = &op->op.fields[k];
            ArgandValue v;
            if (!f->property || argand_tree_property_get(s->tree, (ArgandPropertyRef){.node = e->node, .id = f->property}, &v)) continue;
            if (!open) { argand_json_write_key(w, e->id); argand_json_write_begin(w, '{'); open = true; }
            argand_json_write_key(w, f->name);
            write_value(w, v);
        }
        if (open) argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "saved");
    argand_json_write_begin(w, '{');
    for (size_t i = 0; i < m->element_count; i++) {
        Element *e = m->elements[i];
        const OpEntry *op = find_op(s, e->op);
        if (!op || !op->op.save || !node_alive(s, e->node)) continue;
        char at[SCENE_ERROR_BYTES];
        snprintf(at, sizeof at, "element %s", e->id);
        ArgandSceneContext context = {s, (Model *)m, at, e, parent_node(s, (Model *)m, e), NULL, false, NULL, NULL, false, 0};
        argand_json_write_key(w, e->id);
        if (op->op.save(&context, w, op->op.user)) argand_json_write_null(w);
    }
    argand_json_write_end(w);
    if (s->focus && scene_element(m, s->focus)) focused = s->focus;
    argand_json_write_key(w, "focus");
    if (focused) argand_json_write_text(w, focused); else argand_json_write_null(w);
    argand_json_write_end(w);
}

static ArgandResult apply_live(ArgandScene *s, Model *m, const ArgandJson *j, uint32_t live)
{
    if (live == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    const uint32_t elements = argand_json_field(j, live, "elements"), focus = argand_json_field(j, live, "focus");
    if (!argand_json_token(j, elements) || argand_json_token(j, elements)->type != ARGAND_JSON_OBJECT) return scene_fail(s, "$.live", "Invalid live state");
    ArgandPropertyAssignment *list = NULL;
    char **texts = NULL;
    size_t count = 0;
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t key = argand_json_first(j, elements); key != ARGAND_JSON_NONE && !r; key = argand_json_after(j, elements, key)) {
        const Element *e = scene_element_at(m, j, key);
        const OpEntry *op = e ? find_op(s, e->op) : NULL;
        if (!op || argand_json_token(j, key + 1)->type != ARGAND_JSON_OBJECT) { r = scene_fail(s, "$.live", "Invalid live state"); break; }
        for (uint32_t field = argand_json_first(j, key + 1); field != ARGAND_JSON_NONE; field = argand_json_after(j, key + 1, field)) {
            char name[96];
            const ArgandSceneField *f = argand_json_string(j, field, name, sizeof name, NULL) ? NULL :
                                    table_find(op->op.fields, op->op.field_count, name);
            ArgandPropertyAssignment *grown = (ArgandPropertyAssignment *)argand_heap_resize(&s->allocator, list, (count + 1) * sizeof *list);
            char **text_grown = (char **)argand_heap_resize(&s->allocator, texts, (count + 1) * sizeof *texts);
            if (grown) list = grown;
            if (text_grown) texts = text_grown;
            if (!grown || !text_grown) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
            texts[count] = NULL;
            if (!f || !f->property || property_value(s, e->node, f, j, field + 1, &list[count], &texts[count])) {
                r = scene_fail(s, "$.live", "Invalid live property");
                break;
            }
            count++;
        }
    }
    if (!r && count && argand_tree_properties_apply(s->tree, list, count)) r = scene_fail(s, "$.live", "Live property rejected");
    for (size_t i = 0; i < count; i++) argand_heap_free(&s->allocator, texts[i]);
    argand_heap_free(&s->allocator, texts);
    argand_heap_free(&s->allocator, list);
    const uint32_t saved = argand_json_field(j, live, "saved");
    if (!r && saved != ARGAND_JSON_NONE) {
        if (argand_json_token(j, saved)->type != ARGAND_JSON_OBJECT) return scene_fail(s, "$.live.saved", "Invalid saved state");
        for (uint32_t key = argand_json_first(j, saved); key != ARGAND_JSON_NONE && !r; key = argand_json_after(j, saved, key)) {
            char at[SCENE_ERROR_BYTES];
            Element *e = scene_element_at(m, j, key);
            const OpEntry *op = e ? find_op(s, e->op) : NULL;
            if (!op || !op->op.load) { r = scene_fail(s, "$.live.saved", "No element loads this state"); break; }
            if (argand_json_token(j, key + 1)->type == ARGAND_JSON_NULL) continue;
            snprintf(at, sizeof at, "$.live.saved.%.300s", e->id);
            ArgandSceneContext context = {s, m, at, e, parent_node(s, m, e), NULL, false, NULL, NULL, false, 0};
            if (op->op.load(&context, j, key + 1, op->op.user)) r = scene_fail(s, at, "Saved state rejected");
        }
    }
    if (!r && focus != ARGAND_JSON_NONE && argand_json_token(j, focus)->type == ARGAND_JSON_STRING) {
        const Element *e = scene_element_at(m, j, focus);
        if (!e) r = scene_fail(s, "$.live.focus", "Focus target unavailable");
        else if (!scene_text_set(s, &s->focus, e->id)) r = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    return r;
}

/* ---- snapshots ---- */

ArgandResult argand_scene_snapshot(ArgandScene *scene, ArgandJsonWriter *w)
{
    if (!scene || !w) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Model *m = scene->model;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "format"); argand_json_write_text(w, "argand-scene-snapshot");
    argand_json_write_key(w, "version"); argand_json_write_integer(w, 1);
    argand_json_write_key(w, "timeUs"); argand_json_write_integer(w, (int64_t)m->time);
    argand_json_write_key(w, "step"); argand_json_write_integer(w, (int64_t)m->step);
    argand_json_write_key(w, "nextIntent"); argand_json_write_integer(w, (int64_t)m->next_intent);
    argand_json_write_key(w, "nextSequence"); argand_json_write_integer(w, (int64_t)m->next_sequence);
    argand_json_write_key(w, "nextOrder"); argand_json_write_integer(w, (int64_t)m->next_order);
    if (m->look.said) {
        argand_json_write_key(w, "look");
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "glyphs"); argand_json_write_text(w, argand_glyph_style_name(m->look.glyphs));
        argand_json_write_key(w, "colors"); argand_json_write_text(w, m->look.colors);
        argand_json_write_key(w, "made"); argand_json_write_text(w, m->look.made);
        argand_json_write_end(w);
    }
    argand_json_write_key(w, "values");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < argand_store_slots(m->store); i++) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "used"); argand_json_write_bool(w, argand_store_used(m->store, i));
        if (argand_store_used(m->store, i)) {
            argand_json_write_key(w, "path"); argand_json_write_text(w, argand_store_path(m->store, i));
            argand_json_write_key(w, "type"); argand_json_write_text(w, kind_names[argand_store_kind(m->store, i)]);
            argand_json_write_key(w, "value"); argand_store_write(m->store, i, w);
            argand_json_write_key(w, "readonly"); argand_json_write_bool(w, i < m->meta_count && m->meta[i].readonly);
            argand_json_write_key(w, "binding"); write_binding(i < m->meta_count ? &m->meta[i] : NULL, w);
        }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "triggers");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < scene->options.triggers; i++) {
        if (!m->triggers[i].used) continue;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "slot"); argand_json_write_integer(w, i);
        scene_trigger_snapshot(&m->triggers[i], w);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "pending");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < scene->options.schedules; i++) {
        const Pending *p = &m->pending[i];
        if (!p->used) continue;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "slot"); argand_json_write_integer(w, i);
        argand_json_write_key(w, "id"); argand_json_write_integer(w, p->id);
        argand_json_write_key(w, "atUs"); argand_json_write_integer(w, (int64_t)p->at_us);
        argand_json_write_key(w, "sequence"); argand_json_write_integer(w, (int64_t)p->sequence);
        argand_json_write_key(w, "command"); argand_json_write_raw(w, (ArgandByteView){p->command, p->length});
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    if (m->timer_count) scene_timers_write(m, w);
    if (m->kept_count) {
        argand_json_write_key(w, "hidden");
        argand_json_write_begin(w, '[');
        for (size_t i = 0; i < m->kept_count; i++)
            argand_json_write_raw(w, (ArgandByteView){m->kept[i].command, strlen(m->kept[i].command)});
        argand_json_write_end(w);
    }
    argand_json_write_key(w, "intents");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < scene->options.intents; i++) {
        const Intent *q = &m->intents[i];
        if (!q->used) continue;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "slot"); argand_json_write_integer(w, i);
        argand_json_write_key(w, "id"); argand_json_write_integer(w, (int64_t)q->id);
        argand_json_write_key(w, "atUs"); argand_json_write_integer(w, (int64_t)q->at_us);
        argand_json_write_key(w, "messageSequence"); argand_json_write_integer(w, (int64_t)q->message_sequence);
        argand_json_write_key(w, "value"); argand_json_write_number(w, q->value);
        argand_json_write_key(w, "messageId"); argand_json_write_number(w, q->message_id);
        argand_json_write_key(w, "actionId"); argand_json_write_number(w, q->action_id);
        argand_json_write_key(w, "event"); argand_json_write_text(w, q->event);
        if (q->payload) { argand_json_write_key(w, "payload"); argand_json_write_raw(w, argand_json_text(q->payload)); }
        if (q->taken) { argand_json_write_key(w, "taken"); argand_json_write_bool(w, true); }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "resources");
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < m->resource_count; i++) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id"); argand_json_write_text(w, m->resources[i].id);
        argand_json_write_key(w, "op"); argand_json_write_text(w, m->resources[i].op);
        argand_json_write_key(w, "args"); argand_json_write_raw(w, argand_json_text(m->resources[i].args));
        argand_json_write_key(w, "order"); argand_json_write_integer(w, (int64_t)m->resources[i].order);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "elements");
    write_elements(m, NULL, w);
    argand_json_write_key(w, "styleRules");
    scene_write_styles(scene, m, w, true);
    argand_json_write_key(w, "live");
    capture_live(scene, m, w);
    argand_json_write_end(w);
    return argand_json_writer_status(w);
}

static bool uint_of(const ArgandJson *j, uint32_t at, const char *name, uint64_t max, uint64_t *out)
{
    const ArgandJsonToken *t = argand_json_token(j, argand_json_field(j, at, name));
    if (!t || t->type != ARGAND_JSON_NUMBER || t->number < 0 || t->number > (double)max || t->number != (double)(uint64_t)t->number)
        return false;
    *out = (uint64_t)t->number;
    return true;
}

static ArgandResult restore_model(ArgandScene *s, const ArgandJson *j, Model *m)
{
    const uint32_t root = 0;
    if (!argand_json_string_equal(j, argand_json_field(j, root, "format"), "argand-scene-snapshot")) return scene_fail(s, "$.format", "Not a scene snapshot");
    uint64_t version, time, step, next_intent, next_sequence, next_order;
    if (!uint_of(j, root, "version", 1, &version) || version != 1) return scene_fail(s, "$.version", "Unsupported snapshot version");
    if (!uint_of(j, root, "timeUs", SCENE_LAST_US, &time) || !uint_of(j, root, "step", SCENE_LAST_US, &step) ||
        !uint_of(j, root, "nextIntent", 9007199254740991ull, &next_intent) ||
        !uint_of(j, root, "nextSequence", 9007199254740991ull, &next_sequence) ||
        !uint_of(j, root, "nextOrder", 9007199254740991ull, &next_order))
        return scene_fail(s, "$", "Invalid snapshot clock or counters");
    if (step > step_at(s, time)) return scene_fail(s, "$.step", "Step does not match time");
    m->time = time;
    m->step = step;
    m->next_intent = next_intent ? next_intent : 1;
    m->next_sequence = next_sequence;
    m->next_order = next_order;
    const uint32_t look = argand_json_field(j, root, "look");
    if (look != ARGAND_JSON_NONE) {
        char glyphs[24];
        ArgandPagePalette page;
        if (argand_json_token(j, look)->type != ARGAND_JSON_OBJECT || argand_json_string(j, argand_json_field(j, look, "glyphs"), glyphs, sizeof glyphs, NULL) ||
            argand_glyph_style_parse(glyphs, &m->look.glyphs) || argand_json_string(j, argand_json_field(j, look, "colors"), m->look.colors, sizeof m->look.colors, NULL) ||
            argand_json_string(j, argand_json_field(j, look, "made"), m->look.made, sizeof m->look.made, NULL) || !m->look.colors[0] != !m->look.made[0] ||
            (m->look.colors[0] && (!scene_named_palette(m->look.colors, &page) || !scene_named_palette(m->look.made, &page))))
            return scene_fail(s, "$.look", "Invalid look");
        m->look.said = true;
    }
    /* Values in their slots: placeholders hold the holes until all are defined. */
    const uint32_t values = argand_json_field(j, root, "values");
    if (argand_json_token(j, values) == NULL || argand_json_token(j, values)->type != ARGAND_JSON_ARRAY ||
        argand_json_token(j, values)->count > s->options.values) return scene_fail(s, "$.values", "Invalid values");
    uint32_t slot = 0;
    for (uint32_t item = argand_json_first(j, values); item != ARGAND_JSON_NONE; item = argand_json_after(j, values, item), slot++) {
        char where[48];
        snprintf(where, sizeof where, "$.values[%u]", slot);
        const ArgandJsonToken *used = argand_json_token(j, argand_json_field(j, item, "used"));
        if (!used || (used->type != ARGAND_JSON_TRUE && used->type != ARGAND_JSON_FALSE)) return scene_fail(s, where, "Invalid value record");
        char path[ARGAND_DATA_PATH_BYTES];
        uint32_t index;
        if (used->type == ARGAND_JSON_FALSE) {
            snprintf(path, sizeof path, "/\x01hole%u", slot);
            if (argand_store_define(m->store, path, ARGAND_DATA_NUMBER, (ArgandByteView){0}, &index) || index != slot)
                return scene_fail(s, where, "Invalid value record");
            continue;
        }
        size_t kind;
        const uint32_t type = argand_json_field(j, item, "type"), value = argand_json_field(j, item, "value");
        if (argand_json_string(j, argand_json_field(j, item, "path"), path, sizeof path, NULL) || type == ARGAND_JSON_NONE ||
            !choice_index("number boolean string json", j, type, &kind) || value == ARGAND_JSON_NONE)
            return scene_fail(s, where, "Invalid value record");
        /* A number a clock's formula wrote may be beyond what define takes. */
        const bool number = kind == ARGAND_DATA_NUMBER && argand_json_token(j, value)->type == ARGAND_JSON_NUMBER;
        if (argand_store_define(m->store, path, (ArgandDataKind)kind, number ? (ArgandByteView){0} : argand_json_span(j, value), &index) ||
            index != slot || (number && argand_store_set_clock(m->store, slot, argand_json_token(j, value)->number)))
            return scene_fail(s, where, "Invalid value record");
        if (slot >= m->meta_count) {
            ValueMeta *grown = (ValueMeta *)argand_heap_resize(&s->allocator, m->meta, (slot + 1) * sizeof *grown);
            if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
            memset(grown + m->meta_count, 0, (slot + 1 - m->meta_count) * sizeof *grown);
            m->meta = grown;
            m->meta_count = slot + 1;
        }
        const ArgandJsonToken *readonly = argand_json_token(j, argand_json_field(j, item, "readonly"));
        m->meta[slot].readonly = readonly && readonly->type == ARGAND_JSON_TRUE;
        const uint32_t binding = argand_json_field(j, item, "binding");
        if (binding != ARGAND_JSON_NONE && argand_json_token(j, binding)->type == ARGAND_JSON_OBJECT) {
            char *element = NULL, name[96];
            const ArgandResult read = scene_text_copy(s, j, argand_json_field(j, binding, "element"), &element);
            if (read == ARGAND_RESULT_ALLOCATION_FAILED) return read;
            if (read || argand_json_string(j, argand_json_field(j, binding, "field"), name, sizeof name, NULL)) {
                scene_text_free(s, element);
                return scene_fail(s, where, "Invalid binding");
            }
            m->meta[slot].bind_element = element;
            m->meta[slot].bind_field = dup(s, name);
        }
    }
    for (uint32_t i = 0; i < argand_store_slots(m->store); i++) {
        const char *path = argand_store_path(m->store, i);
        if (path && path[1] == '\x01') argand_store_remove(m->store, i);
    }
    /* Resources, in creation order, before the elements that use them. */
    const uint32_t resources = argand_json_field(j, root, "resources");
    if (resources != ARGAND_JSON_NONE) {
        if (argand_json_token(j, resources)->type != ARGAND_JSON_ARRAY || argand_json_token(j, resources)->count > s->options.resources)
            return scene_fail(s, "$.resources", "Invalid resources");
        uint32_t n = 0;
        for (uint32_t item = argand_json_first(j, resources); item != ARGAND_JSON_NONE; item = argand_json_after(j, resources, item), n++) {
            char where[48], op[96];
            snprintf(where, sizeof where, "$.resources[%u]", n);
            const uint32_t args = argand_json_field(j, item, "args");
            uint64_t order;
            if (argand_json_string(j, argand_json_field(j, item, "op"), op, sizeof op, NULL) || !find_op(s, op) ||
                find_op(s, op)->op.kind != ARGAND_SCENE_OP_RESOURCE || !argand_json_token(j, args) ||
                argand_json_token(j, args)->type != ARGAND_JSON_OBJECT || !uint_of(j, item, "order", next_order, &order) ||
                order >= next_order || argand_json_field(j, args, "op") != ARGAND_JSON_NONE)
                return scene_fail(s, where, "Invalid resource record");
            ArgandJsonWriter *w = s->scratch;
            argand_json_writer_reset(w);
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "op");
            argand_json_write_text(w, op);
            for (uint32_t key = argand_json_first(j, args); key != ARGAND_JSON_NONE; key = argand_json_after(j, args, key)) {
                char name[96];
                if (argand_json_string(j, key, name, sizeof name, NULL)) return scene_fail(s, where, "Invalid resource record");
                argand_json_write_key(w, name);
                argand_json_write_raw(w, argand_json_span(j, key + 1));
            }
            argand_json_write_end(w);
            ArgandJson *command;
            if (argand_json_writer_status(w) || parse(s, argand_json_writer_view(w), &command)) return scene_fail(s, where, "Invalid resource record");
            const size_t before = m->resource_count;
            const ArgandResult r = run_resource(s, m, find_op(s, op), command, 0, where);
            argand_json_destroy(command);
            if (r) return r;
            if (m->resource_count != before + 1) return scene_fail(s, where, "Duplicate resource");
            m->resources[m->resource_count - 1].order = order;
        }
    }
    /* Elements, in creation order. */
    const uint32_t elements = argand_json_field(j, root, "elements");
    if (!argand_json_token(j, elements) || argand_json_token(j, elements)->type != ARGAND_JSON_ARRAY ||
        argand_json_token(j, elements)->count > s->options.elements) return scene_fail(s, "$.elements", "Invalid elements");
    uint32_t k = 0;
    for (uint32_t item = argand_json_first(j, elements); item != ARGAND_JSON_NONE; item = argand_json_after(j, elements, item), k++) {
        char where[48], op[96];
        snprintf(where, sizeof where, "$.elements[%u]", k);
        const uint32_t args = argand_json_field(j, item, "args");
        uint64_t order;
        if (argand_json_string(j, argand_json_field(j, item, "op"), op, sizeof op, NULL) || !find_op(s, op) ||
            find_op(s, op)->op.kind != ARGAND_SCENE_OP_ELEMENT || !argand_json_token(j, args) ||
            argand_json_token(j, args)->type != ARGAND_JSON_OBJECT || !uint_of(j, item, "order", next_order, &order) ||
            (k && order <= m->elements[m->element_count - 1]->order) || order >= next_order)
            return scene_fail(s, where, "Invalid element record");
        /* Replay the element's authored fields through its op's validation. */
        ArgandJsonWriter *w = s->scratch;
        argand_json_writer_reset(w);
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op");
        argand_json_write_text(w, op);
        for (uint32_t key = argand_json_first(j, args); key != ARGAND_JSON_NONE; key = argand_json_after(j, args, key)) {
            char name[96];
            if (argand_json_string(j, key, name, sizeof name, NULL) || !strcmp(name, "op")) return scene_fail(s, where, "Invalid element record");
            argand_json_write_key(w, name);
            argand_json_write_raw(w, argand_json_span(j, key + 1));
        }
        argand_json_write_end(w);
        const uint32_t id_at = argand_json_field(j, args, "id");
        if (argand_json_writer_status(w) || id_at == ARGAND_JSON_NONE || argand_json_token(j, id_at)->type != ARGAND_JSON_STRING ||
            scene_element_at(m, j, id_at))
            return scene_fail(s, where, "Invalid element record");
        ArgandJson *command;
        if (parse(s, argand_json_writer_view(w), &command)) return scene_fail(s, where, "Invalid element record");
        const ArgandResult r = run_element(s, m, find_op(s, op), command, 0, where);
        argand_json_destroy(command);
        if (r) return r;
        m->elements[m->element_count - 1]->order = order;
        if (scene_shown_restore(m, m->elements[m->element_count - 1], j, item)) return scene_fail(s, where, "Invalid element record");
    }
    m->next_order = next_order;
    /* Style rules, in slot order, with their guard truth. */
    const uint32_t styles = argand_json_field(j, root, "styleRules");
    if (styles != ARGAND_JSON_NONE) {
        if (argand_json_token(j, styles)->type != ARGAND_JSON_ARRAY) return scene_fail(s, "$.styleRules", "Invalid style rules");
        for (uint32_t item = argand_json_first(j, styles); item != ARGAND_JSON_NONE; item = argand_json_after(j, styles, item)) {
            uint64_t slot;
            const uint32_t command = argand_json_field(j, item, "command");
            bool truth;
            const ArgandJsonToken *t = argand_json_token(j, argand_json_field(j, item, "truth"));
            if (!uint_of(j, item, "slot", s->options.style_rules - 1, &slot) || m->styles[slot].used || command == ARGAND_JSON_NONE ||
                !argand_json_string_equal(j, argand_json_field(j, command, "op"), "style-rule") || !t ||
                (t->type != ARGAND_JSON_TRUE && t->type != ARGAND_JSON_FALSE)) return scene_fail(s, "$.styleRules", "Invalid style rule");
            truth = t->type == ARGAND_JSON_TRUE;
            s->restore_slot = (int)slot;
            const ArgandResult r = scene_run(s, m, j, command, "$.styleRules", true);
            s->restore_slot = -1;
            if (r) return r;
            if (!m->styles[slot].used) return scene_fail(s, "$.styleRules", "Style op did not restore the rule");
            m->styles[slot].truth = truth;
        }
    }
    /* Triggers compile against the restored values and elements. */
    const uint32_t triggers = argand_json_field(j, root, "triggers");
    if (!argand_json_token(j, triggers) || argand_json_token(j, triggers)->type != ARGAND_JSON_ARRAY) return scene_fail(s, "$.triggers", "Invalid triggers");
    for (uint32_t item = argand_json_first(j, triggers); item != ARGAND_JSON_NONE; item = argand_json_after(j, triggers, item)) {
        const ArgandResult r = scene_trigger_restore(s, m, j, item);
        if (r) return r;
    }
    const uint32_t pending = argand_json_field(j, root, "pending");
    if (!argand_json_token(j, pending) || argand_json_token(j, pending)->type != ARGAND_JSON_ARRAY) return scene_fail(s, "$.pending", "Invalid pending");
    for (uint32_t item = argand_json_first(j, pending); item != ARGAND_JSON_NONE; item = argand_json_after(j, pending, item)) {
        uint64_t index, id, at, sequence;
        const uint32_t command = argand_json_field(j, item, "command");
        if (!uint_of(j, item, "slot", s->options.schedules - 1, &index) || m->pending[index].used ||
            !uint_of(j, item, "id", 65535, &id) || !id || !uint_of(j, item, "atUs", SCENE_LAST_US, &at) ||
            !uint_of(j, item, "sequence", next_sequence, &sequence) || !argand_json_token(j, command) ||
            argand_json_token(j, command)->type != ARGAND_JSON_OBJECT) return scene_fail(s, "$.pending", "Invalid scheduled command");
        for (uint32_t i = 0; i < s->options.schedules; i++)
            if (m->pending[i].used && m->pending[i].id == (int)id) return scene_fail(s, "$.pending", "Duplicate schedule id");
        const ArgandByteView text = argand_json_span(j, command);
        Pending *p = &m->pending[index];
        p->command = argand_heap_strndup(&s->allocator, text.data, text.count);
        if (!p->command) return ARGAND_RESULT_ALLOCATION_FAILED;
        p->used = true;
        p->id = (int)id;
        p->at_us = at;
        p->sequence = sequence;
        p->length = text.count;
    }
    const ArgandResult timers = scene_timers_restore(s, m, j, argand_json_field(j, root, "timers"));
    if (timers) return timers;
    /* Values for hidden parts; a snapshot without any does not name them. */
    const uint32_t hidden = argand_json_field(j, root, "hidden");
    if (hidden != ARGAND_JSON_NONE && argand_json_token(j, hidden)->type != ARGAND_JSON_ARRAY) return scene_fail(s, "$.hidden", "Invalid hidden values");
    for (uint32_t item = hidden == ARGAND_JSON_NONE ? hidden : argand_json_first(j, hidden); item != ARGAND_JSON_NONE; item = argand_json_after(j, hidden, item)) {
        char name[96], *id = NULL, *parent = NULL;
        const bool object = argand_json_token(j, item)->type == ARGAND_JSON_OBJECT;
        const uint32_t op_at = object ? argand_json_field(j, item, "op") : ARGAND_JSON_NONE;
        const OpEntry *op = op_at == ARGAND_JSON_NONE || argand_json_string(j, op_at, name, sizeof name, NULL) ? NULL : find_op(s, name);
        if (!op || op->op.kind != ARGAND_SCENE_OP_ELEMENT || !lacks(s, m, j, item, "id") ||
            (argand_json_field(j, item, "parent") != ARGAND_JSON_NONE && !lacks(s, m, j, item, "parent"))) return scene_fail(s, "$.hidden", "Invalid hidden values");
        ArgandResult r = scene_text_copy(s, j, argand_json_field(j, item, "id"), &id);
        if (!r && argand_json_field(j, item, "parent") != ARGAND_JSON_NONE) r = scene_text_copy(s, j, argand_json_field(j, item, "parent"), &parent);
        if (!r) r = keep(s, m, id, parent, j, item, "$.hidden");
        scene_text_free(s, id);
        scene_text_free(s, parent);
        if (r) return r;
    }
    const uint32_t intents = argand_json_field(j, root, "intents");
    if (!argand_json_token(j, intents) || argand_json_token(j, intents)->type != ARGAND_JSON_ARRAY) return scene_fail(s, "$.intents", "Invalid intents");
    for (uint32_t item = argand_json_first(j, intents); item != ARGAND_JSON_NONE; item = argand_json_after(j, intents, item)) {
        uint64_t index, id, at, sequence;
        const uint32_t event_at = argand_json_field(j, item, "event");
        char *event = event_at != ARGAND_JSON_NONE && argand_json_token(j, event_at)->type == ARGAND_JSON_STRING ?
                      (char *)malloc(argand_json_span(j, event_at).count + 1) : NULL;
        const ArgandJsonToken *value = argand_json_token(j, argand_json_field(j, item, "value")),
                          *message = argand_json_token(j, argand_json_field(j, item, "messageId")),
                          *action = argand_json_token(j, argand_json_field(j, item, "actionId"));
        if (!uint_of(j, item, "slot", s->options.intents - 1, &index) || m->intents[index].used ||
            !uint_of(j, item, "id", next_intent ? next_intent - 1 : 0, &id) || !id ||
            !uint_of(j, item, "atUs", time, &at) || !uint_of(j, item, "messageSequence", SCENE_LAST_US, &sequence) ||
            !value || value->type != ARGAND_JSON_NUMBER || !message || message->type != ARGAND_JSON_NUMBER || !action ||
            action->type != ARGAND_JSON_NUMBER || !event || argand_json_string(j, event_at, event, argand_json_span(j, event_at).count + 1, NULL) ||
            !scene_event_path(event)) {
            free(event);
            return scene_fail(s, "$.intents", "Invalid intent");
        }
        Intent *q = &m->intents[index];
        const ArgandJsonToken *taken = argand_json_token(j, argand_json_field(j, item, "taken"));
        *q = (Intent){true, id, at, sequence, value->number, message->number, action->number, event, NULL, taken && taken->type == ARGAND_JSON_TRUE};
        const uint32_t payload = argand_json_field(j, item, "payload");
        if (payload != ARGAND_JSON_NONE && reparse(s, j, payload, &q->payload)) return scene_fail(s, "$.intents", "Invalid intent payload");
    }
    m->started = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_restore(ArgandScene *scene, ArgandByteView snapshot)
{
    if (!scene || (!snapshot.data && snapshot.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    scene->error[0] = 0;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    ArgandJson *j;
    ArgandJsonError error;
    if (argand_json_parse(argand_allocator_arg(&scene->allocator), snapshot, &scene->options.json, &j, &error)) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        return scene_fail(scene, "$", message);
    }
    Model *m = scene_model_new(scene);
    if (!m) { argand_json_destroy(j); return ARGAND_RESULT_ALLOCATION_FAILED; }
    scene->trial = m;
    ArgandResult r = argand_json_token(j, 0)->type == ARGAND_JSON_OBJECT ? restore_model(scene, j, m) : scene_fail(scene, "$", "Object required");
    /* The snapshot is realized in a fresh tree, which replaces the old one
     * only on success: the old tree's clock may be ahead of the snapshot. */
    Model *old = scene->model;
    ArgandTree *old_tree = scene->tree, *tree = NULL;
    uint64_t old_parts = scene->own_parts;
    char *old_focus = scene->focus;
    scene->focus = NULL;
    ArgandColorMap *map = NULL;
    if (!r) r = look_make(scene, &m->look, &map);
    if (!r && !(r = argand_tree_create(argand_allocator_arg(&scene->allocator), &tree))) {
        old_parts = take_tree(scene, tree, 0);
        scene_keep_look(tree, old_tree);
        for (size_t i = 0; i < m->element_count; i++) m->elements[i]->fresh = true;
        scene->by_steps = true;
        r = sync(scene, m);
        scene->by_steps = false;
        if (!r) r = apply_live(scene, m, j, argand_json_field(j, 0, "live"));
        if (!r && argand_tree_tick(tree, m->time, scene->motion)) r = scene_fail(scene, "$", "Tree tick failed");
    }
    argand_json_destroy(j);
    scene->trial = NULL;
    if (r) {
        argand_color_map_destroy(map);
        take_tree(scene, old_tree, old_parts);
        argand_tree_destroy(tree);
        argand_heap_free(&scene->allocator, scene->focus);
        scene->focus = old_focus;
        scene_model_destroy(scene, m);
        return r;
    }
    argand_heap_free(&scene->allocator, old_focus);
    scene_clicks_settle(scene, m);
    scene_text_set(scene, &scene->click, NULL);
    look_commit(scene, &m->look, map);
    argand_tree_destroy(old_tree);
    for (size_t i = 0; i < scene->host_name_count; i++) argand_heap_free(&scene->allocator, scene->host_names[i].name);
    scene->host_name_count = 0;
    scene_model_destroy(scene, old);
    scene->model = m;
    scene_committed(scene);
    return ARGAND_RESULT_OK;
}
