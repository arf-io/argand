/* What can start a change besides a control: timers, keys and clicks
 * (docs/SCENE.md, "Events"). Each becomes an event of the scene, which rules
 * and the program read as they read a control's. */
#include "scene_internal.h"

#include "component_internal.h"
#include "focus_internal.h"
#include "input_internal.h"

#include <argand/text.h>

#include <stdio.h>
#include <string.h>

/* ---- timers ---- */

enum { TIMER_ONCE, TIMER_INPUT, TIMER_EVERY };
static const char *const restarts[] = {"once", "input", "every"};

static Timer *timer_find(const Model *m, const char *id)
{
    for (size_t i = 0; i < m->timer_count; i++) if (!strcmp(m->timers[i].id, id)) return &m->timers[i];
    return NULL;
}

/* Take the text; the model keeps it. NULL when the scene holds as many as it can, or without memory. */
static Timer *timer_add(ArgandScene *s, Model *m, char *id)
{
    Timer *grown = (Timer *)argand_heap_resize(&s->allocator, m->timers, (m->timer_count + 1) * sizeof *grown);
    if (!grown) return NULL;
    m->timers = grown;
    Timer *t = &grown[m->timer_count++];
    *t = (Timer){.id = id};
    return t;
}

static void timer_drop(ArgandScene *s, Model *m, Timer *t)
{
    argand_heap_free(&s->allocator, t->id);
    const size_t at = (size_t)(t - m->timers);
    memmove(t, t + 1, (m->timer_count - at - 1) * sizeof *t);
    m->timer_count--;
}

void scene_timers_free(ArgandScene *s, Model *m)
{
    for (size_t i = 0; i < m->timer_count; i++) argand_heap_free(&s->allocator, m->timers[i].id);
    argand_heap_free(&s->allocator, m->timers);
    m->timers = NULL;
    m->timer_count = 0;
}

ArgandResult scene_timers_clone(ArgandScene *s, const Model *source, Model *m)
{
    m->timers = NULL;
    m->timer_count = 0;
    if (!source->timer_count) return ARGAND_RESULT_OK;
    m->timers = (Timer *)argand_heap_zalloc(&s->allocator, source->timer_count * sizeof *m->timers);
    if (!m->timers) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (; m->timer_count < source->timer_count; m->timer_count++) {
        Timer *t = &m->timers[m->timer_count];
        *t = source->timers[m->timer_count];
        t->id = argand_heap_strndup(&s->allocator, t->id, strlen(t->id));
        if (!t->id) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    return ARGAND_RESULT_OK;
}

uint64_t scene_timers_next(const Model *m)
{
    uint64_t next = UINT64_MAX;
    for (size_t i = 0; i < m->timer_count; i++) if (m->timers[i].armed && m->timers[i].due_us < next) next = m->timers[i].due_us;
    return next;
}

/* The timers that are due, in the order of their times. Each is one event; the tick after them lets the rules see it. */
ArgandResult scene_timers_run(ArgandScene *s, Model *m)
{
    for (;;) {
        Timer *due = NULL;
        for (size_t i = 0; i < m->timer_count; i++) {
            Timer *t = &m->timers[i];
            if (t->armed && t->due_us <= m->time && (!due || t->due_us < due->due_us)) due = t;
        }
        if (!due) return ARGAND_RESULT_OK;
        char *event = scene_built(s, "/timer/%s", due->id);
        if (!event) return ARGAND_RESULT_ALLOCATION_FAILED;
        /* A beat that is shorter than a step, or that slept, goes on with the next one after now. */
        if (due->restart == TIMER_EVERY) due->due_us += ((m->time - due->due_us) / due->after_us + 1) * due->after_us;
        else if (due->restart == TIMER_INPUT) due->armed = false;
        else timer_drop(s, m, due);
        const bool deferred = s->deferred;
        s->deferred = true;
        const ArgandResult r = scene_intent_emit(s, m, event, 0, NULL, 0);
        s->deferred = deferred;
        scene_text_free(s, event);
        if (r) return r;
    }
}

/* A person did something: the timers that wait for quiet begin again. */
void scene_timers_input(Model *m)
{
    for (size_t i = 0; i < m->timer_count; i++)
        if (m->timers[i].restart == TIMER_INPUT) {
            m->timers[i].armed = true;
            m->timers[i].due_us = m->time + m->timers[i].after_us;
        }
}

bool scene_timers_wait_for_input(const Model *m)
{
    for (size_t i = 0; i < m->timer_count; i++) if (m->timers[i].restart == TIMER_INPUT) return true;
    return false;
}

/* The timers as a list of objects: what is left of them in info, all of them in a snapshot. */
void scene_timers_write(const Model *m, ArgandJsonWriter *w)
{
    argand_json_write_key(w, "timers");
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < m->timer_count; i++) {
        const Timer *t = &m->timers[i];
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id"); argand_json_write_text(w, t->id);
        argand_json_write_key(w, "afterUs"); argand_json_write_integer(w, (int64_t)t->after_us);
        argand_json_write_key(w, "dueUs"); argand_json_write_integer(w, (int64_t)t->due_us);
        argand_json_write_key(w, "restart"); argand_json_write_text(w, restarts[t->restart]);
        argand_json_write_key(w, "armed"); argand_json_write_bool(w, t->armed);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
}

static bool time_of(const ArgandJson *j, uint32_t record, const char *name, uint64_t least, uint64_t most, uint64_t *out)
{
    const ArgandJsonToken *t = argand_json_token(j, argand_json_field(j, record, name));
    if (!t || t->type != ARGAND_JSON_NUMBER || t->number < (double)least || t->number > (double)most || t->number != (double)(uint64_t)t->number) return false;
    *out = (uint64_t)t->number;
    return true;
}

/* An id is one part of a path, so that /timer/<id> is a path. */
static bool timer_id(ArgandScene *s, const char *id)
{
    char *event = scene_built(s, "/timer/%s", id);
    const bool valid = event && !strchr(id, '/') && scene_event_path(event);
    scene_text_free(s, event);
    return valid;
}

ArgandResult scene_timers_restore(ArgandScene *s, Model *m, const ArgandJson *j, uint32_t list)
{
    if (list == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    if (argand_json_token(j, list)->type != ARGAND_JSON_ARRAY || argand_json_token(j, list)->count > s->options.schedules)
        return scene_fail(s, "$.timers", "Invalid timers");
    for (uint32_t item = argand_json_first(j, list); item != ARGAND_JSON_NONE; item = argand_json_after(j, list, item)) {
        uint64_t after, due;
        size_t restart = 0;
        const uint32_t restart_at = argand_json_field(j, item, "restart");
        const ArgandJsonToken *armed = argand_json_token(j, argand_json_field(j, item, "armed"));
        char *id = NULL;
        const ArgandResult read = scene_text_copy(s, j, argand_json_field(j, item, "id"), &id);
        if (read == ARGAND_RESULT_ALLOCATION_FAILED) return read;
        while (restart < 3 && (restart_at == ARGAND_JSON_NONE || !argand_json_string_equal(j, restart_at, restarts[restart]))) restart++;
        if (read || !timer_id(s, id) || timer_find(m, id) || restart == 3 || !armed || (armed->type != ARGAND_JSON_TRUE && armed->type != ARGAND_JSON_FALSE) ||
            !time_of(j, item, "afterUs", 1, SCENE_LAST_US, &after) || !time_of(j, item, "dueUs", 0, 2 * SCENE_LAST_US, &due)) {
            scene_text_free(s, id);
            return scene_fail(s, "$.timers", "Invalid timer record");
        }
        Timer *t = timer_add(s, m, id);
        if (!t) { scene_text_free(s, id); return ARGAND_RESULT_ALLOCATION_FAILED; }
        t->after_us = after;
        t->due_us = due;
        t->restart = (int)restart;
        t->armed = armed->type == ARGAND_JSON_TRUE;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult op_timer(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = c->model;
    const ArgandByteView given = argand_scene_text(argand_scene_get(a, "id"));
    char *id = given.count && !memchr(given.data, 0, given.count) ? argand_heap_strndup(&s->allocator, given.data, given.count) : NULL;
    if (!id || !timer_id(s, id)) {
        scene_text_free(s, id);
        return argand_scene_context_fail(c, "id", "A timer's id is one part of an event path: A-Z a-z 0-9 _ - .");
    }
    Timer *t = timer_find(m, id);
    if (t) scene_text_free(s, id);
    else if (m->timer_count >= s->options.schedules) {
        scene_text_free(s, id);
        return argand_scene_context_fail(c, NULL, "Timer capacity reached: the scene holds ArgandSceneOptions.schedules timers (stock 32)");
    } else if (!(t = timer_add(s, m, id))) {
        scene_text_free(s, id);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    const ArgandSceneArg restart = argand_scene_get(a, "restart");
    t->after_us = (uint64_t)argand_scene_integer(argand_scene_get(a, "afterUs"));
    t->due_us = m->time + t->after_us;
    t->restart = argand_scene_present(restart) ? TIMER_INPUT + (int)argand_scene_choice(restart) : TIMER_ONCE;
    t->armed = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_stop_timer(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandByteView id = argand_scene_text(argand_scene_get(a, "id"));
    for (size_t i = 0; i < c->model->timer_count; i++) {
        Timer *t = &c->model->timers[i];
        if (strlen(t->id) == id.count && !memcmp(t->id, id.data, id.count)) { timer_drop(c->scene, c->model, t); break; }
    }
    return ARGAND_RESULT_OK;
}

/* ---- keys ---- */

/* The keys held with another, in the order they are written. */
static const struct { const char *name; uint32_t bit; } held[] = {
    {"ctrl", ARGAND_MOD_CONTROL}, {"alt", ARGAND_MOD_ALT}, {"shift", ARGAND_MOD_SHIFT},
    {"super", ARGAND_MOD_SUPER}, {"hyper", ARGAND_MOD_HYPER}, {"meta", ARGAND_MOD_META},
};
enum {
    HELD = sizeof held / sizeof *held, KEY_PATH = 64,
    SILENT = ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META  /* With one of these a key types nothing. */
};

static bool small(uint32_t scalar) { return scalar >= 'a' && scalar <= 'z'; }
static bool capital(uint32_t scalar) { return scalar >= 'A' && scalar <= 'Z'; }

static void put(char out[KEY_PATH], const char *text, size_t n)
{
    const size_t used = strlen(out);
    if (used + n < KEY_PATH) { memcpy(out + used, text, n); out[used + n] = 0; }
}

static void put_scalar(char out[KEY_PATH], uint32_t c)
{
    char b[4];
    size_t n = 1;
    if (c < 0x80) b[0] = (char)c;
    else {
        n = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        for (size_t i = n - 1; i; i--, c >>= 6) b[i] = (char)(0x80 | (c & 0x3f));
        b[0] = (char)((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | c);
    }
    put(out, b, n);
}

/* The one way a key is written. A character that is typed stands for itself, with what is held to type it left out;
 * false for one that cannot be known: shift and a sign, whose character is the keyboard's own. */
static bool key_written(uint32_t key, uint32_t mods, char out[KEY_PATH])
{
    const bool printable = argand_input_printable(key);
    const char *name = printable ? key == ' ' ? "space" : key == '/' ? "slash" : NULL : scene_key_name(key);
    if (!printable && !name) return false;
    if (printable && !(mods & SILENT)) {
        if (small(key) && !(mods & ARGAND_MOD_SHIFT) != !(mods & ARGAND_MOD_CAPS_LOCK)) key -= 'a' - 'A';
        else if ((mods & ARGAND_MOD_SHIFT) && !small(key) && !capital(key) && key != ' ') return false;
        mods = 0;
    } else if (printable && capital(key)) key += 'a' - 'A';
    out[0] = 0;
    put(out, "/key/", 5);
    for (size_t i = 0; i < HELD; i++)
        if (mods & held[i].bit) { put(out, held[i].name, strlen(held[i].name)); put(out, "+", 1); }
    if (name) put(out, name, strlen(name));
    else put_scalar(out, key);
    return true;
}

/* A character, when the text is just one that can be seen; else 0. */
static uint32_t one_character(ArgandByteView text)
{
    size_t offset = 0;
    uint32_t scalar;
    return text.count && !argand_utf8_decode(text, &offset, &scalar) && offset == text.count && argand_input_printable(scalar) ? scalar : 0;
}

/* The key a path names, however its parts are ordered. */
static bool key_read(const char *path, uint32_t *key, uint32_t *mods)
{
    if (!path || strncmp(path, "/key/", 5)) return false;
    *mods = 0;
    path += 5;
    for (const char *plus; path[0] && (plus = strchr(path + 1, '+')) != NULL && plus[1]; path = plus + 1) {
        const size_t n = (size_t)(plus - path);
        uint32_t bit = n == 7 && !memcmp(path, "control", 7) ? (uint32_t)ARGAND_MOD_CONTROL : 0;
        for (size_t i = 0; i < HELD; i++) if (strlen(held[i].name) == n && !memcmp(held[i].name, path, n)) bit = held[i].bit;
        if (!bit) return false;
        *mods |= bit;
    }
    const ArgandByteView name = {path, strlen(path)};
    if (!strcmp(path, "space")) *key = ' ';
    else if (!strcmp(path, "slash")) *key = '/';
    else if (!(*key = one_character(name))) {
        *key = name.count > 1 ? scene_key_of(name) : 0;
        const char *known = scene_key_name(*key);
        if (!known || strcmp(known, path)) return false;
    }
    return true;
}

bool scene_key_path(const char *path)
{
    uint32_t key, mods;
    char out[KEY_PATH];
    return key_read(path, &key, &mods) && key_written(key, mods, out) && !strcmp(out, path);
}

void scene_key_path_help(const char *path, char *out, size_t cap)
{
    uint32_t key, mods;
    char right[KEY_PATH];
    if (key_read(path, &key, &mods) && key_written(key, mods, right)) snprintf(out, cap, "This key is written %s", right);
    else snprintf(out, cap, "Not a key: after /key/ comes the character it types, slash, space, or a name as the key command has it, "
                  "with ctrl+ alt+ shift+ super+ hyper+ meta+ before it in this order");
}

bool scene_key_silent(const char *path)
{
    uint32_t key, mods;
    return scene_key_path(path) && key_read(path, &key, &mods) && ((mods & SILENT) || (key >= ARGAND_KEY_F1 && key <= ARGAND_KEY_F12));
}

ArgandResult scene_key_raise(ArgandScene *s, Model *m, const char *path, bool taken, bool *used)
{
    bool wanted = false;
    for (uint32_t i = 0; i < s->options.triggers && !wanted; i++) {
        const Trigger *t = &m->triggers[i];
        wanted = t->used && t->event && (!taken || t->typing) && !strcmp(t->event, path);
    }
    if (!wanted) return ARGAND_RESULT_OK;
    const bool deferred = s->deferred;
    s->deferred = true;
    const ArgandResult r = scene_intent_emit(s, m, path, 0, NULL, 0);
    s->deferred = deferred;
    if (r) return r;
    for (uint32_t i = 0; i < s->options.intents; i++)
        if (m->intents[i].used && m->intents[i].id == m->next_intent - 1) m->intents[i].taken = taken;
    *used = true;
    return ARGAND_RESULT_OK;
}

/* Whether a part with the focus, or one around it, could use what is typed. */
static bool typed_into(const ArgandTree *tree)
{
    ArgandNodeGeometry g;
    for (ArgandNodeId at = tree->focus; !argand_node_null(at); at = g.parent) {
        if (tree->nodes[at.slot].ops.event) return true;
        if (argand_tree_geometry(tree, at, &g)) return false;
    }
    return false;
}

/* A key that types comes in one of three ways: with its text; then as the key and, if nobody took that, the text by
 * itself (a scene inside another tree); or as the text alone (an input method). Each is one press. */
ArgandResult scene_key_input(ArgandScene *s, Model *m, const ArgandEvent *event, ArgandByteView key_text, ArgandDispatchResult *out)
{
    const uint32_t told = s->key_told;
    s->key_told = 0;
    s->key_path[0] = 0;
    s->key_taken = false;
    char path[KEY_PATH];
    if (event->kind == ARGAND_EVENT_TEXT) {
        const uint32_t typed = one_character(event->data.text);
        if (out->consumed || !typed || typed == told || !key_written(typed, 0, path)) return ARGAND_RESULT_OK;
        memcpy(s->key_path, path, sizeof s->key_path);
        return scene_key_raise(s, m, path, false, &out->consumed);
    }
    if (event->kind != ARGAND_EVENT_KEY || out->reserved || event->data.key.state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    const ArgandKeyInput key = event->data.key;
    const bool types = argand_input_printable(key.key) && !(key.modifiers & SILENT);
    uint32_t character = key.key, mods = key.modifiers;
    if (types && key_text.count) {
        character = one_character(key_text);
        mods = 0;
    }
    if (!character || !key_written(character, mods, path)) return ARGAND_RESULT_OK;
    if (types && !key_text.count) {
        const bool waits = event->data.key.state == ARGAND_KEY_PRESS && typed_into(s->tree);
        /* The part may use the text, which comes next and is then the press. */
        if (waits && !out->consumed) return ARGAND_RESULT_OK;
        uint32_t mask;
        (void)key_read(path, &s->key_told, &mask);
    }
    if (key.state != ARGAND_KEY_PRESS) return ARGAND_RESULT_OK;
    memcpy(s->key_path, path, sizeof s->key_path);
    s->key_taken = out->consumed || s->tree->text_used;
    return scene_key_raise(s, m, path, s->key_taken, &out->consumed);
}

/* ---- clicks ---- */

static bool same_part(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

static bool click_wanted(const ArgandScene *s, const Model *m, const char *id)
{
    const size_t n = strlen(id);
    for (uint32_t i = 0; i < s->options.triggers; i++) {
        const char *event = m->triggers[i].used ? m->triggers[i].event : NULL;
        if (event && !strncmp(event, "/element/", 9) && !strncmp(event + 9, id, n) && !strcmp(event + 9 + n, "/clicked")) return true;
    }
    return false;
}

/* The nearest part outward that has a rule for clicks. */
static Element *click_part(ArgandScene *s, const Model *m, ArgandNodeId node)
{
    ArgandNodeGeometry g;
    for (Element *e; (e = scene_element_of_node(s, m, node)) != NULL; node = g.parent) {
        if (click_wanted(s, m, e->id)) return e;
        if (argand_tree_geometry(s->tree, e->node, &g)) return NULL;
    }
    return NULL;
}

void scene_click_press(ArgandScene *s, const ArgandEvent *event, ArgandDispatchResult *out)
{
    if (event->kind != ARGAND_EVENT_POINTER_DOWN) return;
    const ArgandPointerInput *p = &event->data.pointer;
    if (s->click && s->click_pointer == p->id) scene_text_set(s, &s->click, NULL);
    if (p->button != ARGAND_BUTTON_PRIMARY || (p->pressed & ~p->button) || !p->has_position || out->consumed ||
        !argand_node_null(argand_tree_capture(s->tree, p->id))) return;
    const Element *e = click_part(s, s->model, out->target);
    if (!e || !scene_text_set(s, &s->click, e->id)) return;
    s->click_pointer = p->id;
    out->consumed = true;
    ArgandMountOptions mount;
    if (!argand_tree_mount_options(s->tree, e->node, &mount) && mount.focusable) (void)argand_tree_set_focus(s->tree, e->node);
}

static ArgandResult click_raise(ArgandScene *s, Model *m, const Element *e, ArgandCellPoint cell)
{
    char at[64];
    snprintf(at, sizeof at, "{\"column\":%d,\"row\":%d}", (int)cell.x, (int)cell.y);
    ArgandJson *where = NULL;
    ArgandResult r = argand_json_parse(argand_allocator_arg(&s->allocator), (ArgandByteView){at, strlen(at)}, NULL, &where, NULL);
    char *path = r ? NULL : scene_built(s, "/element/%s/clicked", e->id);
    if (!r && !path) r = ARGAND_RESULT_ALLOCATION_FAILED;
    const bool deferred = s->deferred;
    s->deferred = true;
    if (!r) r = scene_intent_emit(s, m, path, 0, where, 0);
    s->deferred = deferred;
    scene_text_free(s, path);
    argand_json_destroy(where);
    return r;
}

ArgandResult scene_click_input(ArgandScene *s, Model *m, const ArgandEvent *event, ArgandDispatchResult *out)
{
    ArgandNodeGeometry g;
    if (event->kind == ARGAND_EVENT_HOST_CANCEL ||
        (event->kind == ARGAND_EVENT_POINTER_CANCEL && s->click && event->data.pointer_cancel.id == s->click_pointer)) {
        scene_text_set(s, &s->click, NULL);
        return ARGAND_RESULT_OK;
    }
    if (event->kind == ARGAND_EVENT_KEY) {
        const ArgandKeyInput key = event->data.key;
        if (out->reserved || (key.key != ARGAND_KEY_ENTER && key.key != ' ') || key.state != ARGAND_KEY_PRESS || (key.modifiers & (SILENT | ARGAND_MOD_SHIFT)))
            return ARGAND_RESULT_OK;
        /* Where Tab is, the tree has made a click of the key. If no component wanted that, it is for the rules, as one of a pointer. */
        const ArgandNodeId clicked = argand_focus_untaken(s->tree), focus = argand_tree_focus(s->tree);
        const Element *e = !argand_node_null(clicked) ? click_part(s, m, clicked) : out->consumed ? NULL : scene_element_of_node(s, m, focus);
        if (!e || (argand_node_null(clicked) && (!same_part(e->node, focus) || !click_wanted(s, m, e->id))) || argand_tree_geometry(s->tree, e->node, &g))
            return ARGAND_RESULT_OK;
        out->consumed = true;
        return click_raise(s, m, e, (ArgandCellPoint){(int32_t)(g.bounds.size.columns / 2), (int32_t)(g.bounds.size.rows / 2)});
    }
    if (event->kind != ARGAND_EVENT_POINTER_UP || !s->click || event->data.pointer.id != s->click_pointer || event->data.pointer.button != ARGAND_BUTTON_PRIMARY)
        return ARGAND_RESULT_OK;
    const Element *e = out->consumed || !event->data.pointer.has_position ? NULL : click_part(s, m, out->target);
    const bool same = e && !strcmp(e->id, s->click);
    scene_text_set(s, &s->click, NULL);
    if (!same || argand_tree_geometry(s->tree, e->node, &g)) return ARGAND_RESULT_OK;
    out->consumed = true;
    const ArgandCellPoint at = event->data.pointer.position;
    return click_raise(s, m, e, (ArgandCellPoint){at.x - g.bounds.origin.x, at.y - g.bounds.origin.y});
}

static bool authored(const Element *e, const char *field)
{
    return e->args && argand_json_field(e->args, 0, field) != ARGAND_JSON_NONE;
}

void scene_clicks_settle(ArgandScene *s, Model *m)
{
    for (size_t i = 0; i < m->element_count; i++) {
        Element *e = m->elements[i];
        ArgandMountOptions o;
        if (argand_node_null(e->node)) continue;
        if (!same_part(e->click_node, e->node)) e->click_focus = e->click_hit = false;
        const bool wanted = click_wanted(s, m, e->id);
        if ((!wanted && !e->click_focus && !e->click_hit) || argand_tree_mount_options(s->tree, e->node, &o)) continue;
        e->click_node = e->node;
        const ArgandMountOptions before = o;
        if (authored(e, "focusable")) e->click_focus = false;
        else if (wanted && !o.focusable) o.focusable = e->click_focus = true;
        else if (!wanted && e->click_focus) o.focusable = e->click_focus = false;
        if (authored(e, "hitTestable")) e->click_hit = false;
        else if (wanted && !o.hit_testable) o.hit_testable = e->click_hit = true;
        else if (!wanted && e->click_hit) o.hit_testable = e->click_hit = false;
        if (o.focusable != before.focusable || o.hit_testable != before.hit_testable) (void)argand_tree_set_mount_options(s->tree, e->node, o);
    }
}

/* ---- vocabulary ---- */

#define F(name_, type_, flags_, lo, hi, choices_, help_) {.name = name_, .type = type_, .flags = flags_, .minimum = lo, .maximum = hi, .choices = choices_, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
enum { R = ARGAND_SCENE_REQUIRED, B = ARGAND_SCENE_BOUNDED };

static const ArgandSceneField timer_fields[] = {
    F("id", ARGAND_SCENE_STRING, R, 0, 0, NULL, "The timer's name, of A-Z a-z 0-9 _ - . ; its event is /timer/<id>. A timer of this name that runs starts again."),
    F("afterUs", ARGAND_SCENE_INTEGER, R | B, 1, (double)SCENE_LAST_US, NULL, "How long from now, in microseconds. It is due at the first step at or after that."),
    F("restart", ARGAND_SCENE_CHOICE, 0, 0, 0, "input every",
      "input: every key, text, paste, wheel and pointer event starts it again, so it says that nothing was done for so long. every: it goes on, once each time. Absent: once."),
};
static const ArgandSceneField stop_fields[] = {
    F("id", ARGAND_SCENE_STRING, R, 0, 0, NULL, "The timer to stop. One that is not running changes nothing."),
};

ArgandResult scene_register_events(ArgandScene *s)
{
    const ArgandSceneOp ops[] = {
        {.name = "timer", .help = "Raise the event /timer/<id> after a time, once, again and again, or when there was no input for so long. A rule's commands may send it.",
         .kind = ARGAND_SCENE_OP_COMMAND, .fields = timer_fields, .field_count = 3, .check = NULL, .apply = op_timer, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "stop-timer", .help = "Stop a timer.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = stop_fields, .field_count = 1, .check = NULL,
         .apply = op_stop_timer, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
    };
    for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
        const ArgandResult r = argand_scene_register(s, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
