/* A scene that is played by a project (scene_project.c): the changes it is given in one transaction, the events it tells
 * of, and what lets a scene with nothing to do take no work. */
#include "scene_internal.h"

#include "component_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- what it tells ---- */

enum { TOLD = 4096 };              /* Of one transaction. */

static void told_free(const ArgandScene *s, Told *t)
{
    if (!t) return;
    argand_heap_free(&s->allocator, t->event);
    argand_heap_free(&s->allocator, t->payload);
    argand_heap_free(&s->allocator, t);
}

void scene_told_drop(const ArgandScene *s, ToldList *list)
{
    for (Told *next; list->first; list->first = next) { next = list->first->next; told_free(s, list->first); }
    *list = (ToldList){0};
}

/* A transaction that raises more than anybody can want keeps the last of them, and the first move that was asked for. */
ArgandResult scene_tell(const ArgandScene *s, Model *m, const Intent *q)
{
    if (!s->played || s->giving) return ARGAND_RESULT_OK;
    Told *t = (Told *)argand_heap_zalloc(&s->allocator, sizeof *t);
    if (!t) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandByteView payload = q->payload ? argand_json_text(q->payload) : (ArgandByteView){0};
    t->event = argand_heap_strndup(&s->allocator, q->event, strlen(q->event));
    t->payload = payload.count ? argand_heap_strndup(&s->allocator, payload.data, payload.count) : NULL;
    if (!t->event || (payload.count && !t->payload)) { told_free(s, t); return ARGAND_RESULT_ALLOCATION_FAILED; }
    t->value = q->value;
    t->at_us = q->at_us;
    ToldList *list = &m->told;
    if (list->count == TOLD) {
        Told **oldest = strcmp(list->first->event, SCENE_GO) ? &list->first : &list->first->next, *gone = *oldest;
        *oldest = gone->next;
        if (list->last == gone) list->last = list->first;
        told_free(s, gone);
        list->count--;
        list->dropped++;
    }
    if (list->last) list->last->next = t;
    else list->first = t;
    list->last = t;
    list->count++;
    return ARGAND_RESULT_OK;
}

void scene_committed(ArgandScene *s)
{
    s->commits++;
    s->rests_until = 0;
    ToldList *from = &s->model->told, *to = &s->told;
    if (from->first) {
        if (to->last) to->last->next = from->first;
        else to->first = from->first;
        to->last = from->last;
        to->count += from->count;
        to->dropped += from->dropped;
        *from = (ToldList){0};
    }
}

Told *scene_told_take(ArgandScene *s)
{
    Told *t = s->told.first;
    if (!t) return NULL;
    s->told.first = t->next;
    if (!t->next) s->told.last = NULL;
    s->told.count--;
    t->next = NULL;
    return t;
}
void scene_told_free(const ArgandScene *s, Told *t) { told_free(s, t); }

/* ---- what it is given ---- */

bool scene_project_path(const char *path) { return !strncmp(path, "/shared/", 8) || !strncmp(path, "/known/", 7) || !strncmp(path, "/source/", 8); }

static bool waits(const Trigger *t, const Intent *q) { return t->used && t->event && (!q->taken || t->typing) && t->last_intent < q->id && !strcmp(t->event, q->event); }

/* In a played scene an event is over once every rule that waits for it was asked, but for a rule that holds it back. */
void scene_intents_retire(ArgandScene *s, Model *m, uint64_t before)
{
    if (!s->played) return;
    for (uint32_t i = 0; i < s->options.intents; i++) {
        Intent *q = &m->intents[i];
        if (!q->used || q->id >= before) continue;
        bool wanted = false;
        for (uint32_t k = 0; k < s->options.triggers && !wanted; k++) wanted = waits(&m->triggers[k], q);
        if (wanted) continue;
        argand_json_destroy(q->payload);
        free(q->event);
        memset(q, 0, sizeof *q);
    }
}

bool scene_listens(const ArgandScene *s, const char *event)
{
    for (uint32_t i = 0; i < s->options.triggers; i++) {
        const Trigger *t = &s->model->triggers[i];
        if (t->used && t->event && !strcmp(t->event, event)) return true;
    }
    return false;
}

static ArgandResult give(ArgandScene *s, Model *m, const SceneGiven *e)
{
    ArgandJson *payload = NULL;
    ArgandResult r = e->payload.count ? argand_json_parse(argand_allocator_arg(&s->allocator), e->payload, NULL, &payload, NULL) : ARGAND_RESULT_OK;
    if (r) return r;
    s->giving = s->deferred = true;
    r = scene_intent_emit(s, m, e->event, e->value, payload, 0);
    s->giving = s->deferred = false;
    argand_json_destroy(payload);
    return r ? r : scene_values_tick(s, m);
}

ArgandResult scene_change(ArgandScene *s, bool arriving, SceneWrite write, void *user, const SceneGiven *events, size_t count)
{
    Model *m;
    ArgandResult r = scene_begin(s, &m);
    if (r) return r;
    s->arriving = arriving;
    if (write) {
        s->deferred = s->in_trigger = true;
        r = write(user, s, m);
        s->deferred = s->in_trigger = false;
        if (!r) r = scene_values_tick(s, m);
    }
    for (size_t i = 0; i < count && !r; i++) if (scene_listens(s, events[i].event)) r = give(s, m, &events[i]);
    r = scene_finish(s, m, r);
    s->arriving = false;
    return r;
}

ArgandResult scene_put(ArgandScene *s, Model *m, const char *path, const ArgandJson *json, uint32_t token)
{
    const uint32_t slot = argand_store_find(m->store, path);
    return slot == ARGAND_JSON_NONE ? ARGAND_RESULT_OK : scene_value_write(s, m, slot, json, token);
}

ArgandResult scene_hear(ArgandScene *s, const char *key, bool taken, bool input, bool *used)
{
    bool wanted = false;
    for (uint32_t i = 0; key && i < s->options.triggers && !wanted; i++) {
        const Trigger *t = &s->model->triggers[i];
        wanted = t->used && t->event && (!taken || t->typing) && !strcmp(t->event, key);
    }
    if (!wanted && !(input && scene_timers_wait_for_input(s->model))) return ARGAND_RESULT_OK;
    Model *m;
    ArgandResult r = scene_begin(s, &m);
    if (r) return r;
    if (wanted) r = scene_key_raise(s, m, key, taken, used);
    if (input) scene_timers_input(m);
    if (!r) r = scene_values_tick(s, m);
    return scene_finish(s, m, r);
}

/* ---- rest ---- */

/* After an advance: how long time alone changes nothing. A part that reads what another part shows, or the clock, or a
 * scene with rules of appearance, is asked every time. */
void scene_settle_rest(ArgandScene *s)
{
    const Model *m = s->model;
    s->rests_until = 0;
    if (scene_styles_any(s, m)) return;
    uint64_t next = s->next_change;
    const uint64_t timer = scene_timers_next(m), shown = scene_shown_next(m);
    if (timer < next) next = timer;
    if (shown < next) next = shown;
    for (uint32_t i = 0; i < s->options.schedules; i++)
        if (m->pending[i].used && m->pending[i].at_us < next) next = m->pending[i].at_us;
    for (uint32_t i = 0; i < s->options.triggers; i++)
        if (m->triggers[i].used && argand_expression_live(m->triggers[i].guard)) return;
    for (size_t i = 0; i < m->element_count; i++) {
        const Element *e = m->elements[i];
        if (e->dirty || e->fresh || e->collects || (e->dynamic && e->moves) || argand_expression_live(e->shown_when)) return;
    }
    s->rests_until = next;
}

bool scene_rests(const ArgandScene *s, ArgandTimeUs now)
{
    if (now >= s->rests_until) return false;
    for (size_t i = 0; i < s->model->element_count; i++) if (!argand_node_live(s->tree, s->model->elements[i]->node)) return false;
    return true;
}
