#include "scene_internal.h"

#include <stdio.h>

/* The value layer of the command contract: values, bindings, triggers,
 * schedules, events and the batch transaction, with their conditions and
 * transaction semantics. */

#define LIMIT_EXACT ((double)SCENE_LAST_US)

static ArgandResult fail(ArgandSceneContext *c, const char *at, const char *message) { return argand_scene_context_fail(c, at, message); }

static Model *model_of(ArgandSceneContext *c) { return c->model; }

/* A path among the arguments, as the bytes the scene holds: as long as the store allows, with no copy. */
static ArgandByteView path_of(const ArgandSceneArgs *a, const char *name)
{
    return argand_scene_present(argand_scene_get(a, name)) ? argand_scene_text(argand_scene_get(a, name)) : (ArgandByteView){0};
}
static bool absolute(ArgandByteView path) { return path.count && path.data && path.data[0] == '/'; }

static bool text_of(const ArgandSceneArgs *a, const char *name, char *out, size_t cap)
{
    uint32_t token;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, name), &token);
    return j && argand_json_string(j, token, out, cap, NULL) == ARGAND_RESULT_OK;
}

static const ArgandJsonToken *token_of(const ArgandSceneArgs *a, const char *name, const ArgandJson **json, uint32_t *at)
{
    uint32_t token;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, name), &token);
    if (!j) return NULL;
    if (json) *json = j;
    if (at) *at = token;
    return argand_json_token(j, token);
}

static ArgandResult meta_reserve(ArgandScene *s, Model *m, uint32_t slot)
{
    if (slot < m->meta_count) return ARGAND_RESULT_OK;
    ValueMeta *grown = (ValueMeta *)argand_heap_resize(&s->allocator, m->meta, (slot + 1) * sizeof *grown);
    if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(grown + m->meta_count, 0, (slot + 1 - m->meta_count) * sizeof *grown);
    m->meta = grown;
    m->meta_count = slot + 1;
    return ARGAND_RESULT_OK;
}

static uint32_t value_count(const Model *m)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < argand_store_slots(m->store); i++) n += argand_store_used(m->store, i);
    return n;
}

static ArgandResult intent_view(const Intent *q, ArgandExpressionIntent *out)
{
    *out = (ArgandExpressionIntent){.id = q->id, .message_sequence = q->message_sequence, .at_us = q->at_us, .value = q->value, .message_id = q->message_id, .action_id = q->action_id, .payload = q->payload};
    return ARGAND_RESULT_OK;
}

static const Intent *intent_by_id(const ArgandScene *s, const Model *m, uint64_t id)
{
    for (uint32_t i = 0; i < s->options.intents; i++) if (m->intents[i].used && m->intents[i].id == id) return &m->intents[i];
    return NULL;
}

const ArgandExpressionIntent *scene_fired(const ArgandScene *s, const Model *m, ArgandExpressionIntent *view)
{
    const Intent *q = s->fired ? intent_by_id(s, m, s->fired) : NULL;
    if (!q) return NULL;
    intent_view(q, view);
    return view;
}

/* Bounded event payloads: 4095 bytes, 128 tokens, 8 levels, decodable strings. */
static int payload_depth(const ArgandJson *j, uint32_t at, int depth)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t || depth > ARGAND_DATA_PAYLOAD_DEPTH) return 0;
    if (t->type == ARGAND_JSON_ARRAY || t->type == ARGAND_JSON_OBJECT)
        for (uint32_t child = at + 1; child < t->next; child = argand_json_token(j, child)->next)
            if (!payload_depth(j, child, depth + 1)) return 0;
    return 1;
}

static bool payload_ok(const ArgandJson *j, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t || t->end - t->start > ARGAND_DATA_PAYLOAD_BYTES || t->next - at > ARGAND_DATA_PAYLOAD_TOKENS || !payload_depth(j, at, 1)) return false;
    for (uint32_t i = at; i < t->next; i++) {
        size_t count;
        if (argand_json_token(j, i)->type == ARGAND_JSON_STRING &&
            (argand_json_scalars(j, i, NULL, 0, &count) == ARGAND_RESULT_INVALID_ARGUMENT || count > 4096)) return false;
    }
    return true;
}

/* ---- writes through bindings ---- */

/* clock: the value came from a formula that reads a clock, and may pass +-1e12. */
static ArgandResult write_number(ArgandScene *s, Model *m, uint32_t slot, double value, bool clock)
{
    const double old = argand_store_number(m->store, slot);
    ArgandResult r = clock ? argand_store_set_clock(m->store, slot, value) : argand_store_set_number(m->store, slot, value);
    if (!r && (r = scene_bind_write(s, m, slot))) argand_store_set_clock(m->store, slot, old);
    return r;
}

static ArgandResult write_typed(ArgandScene *s, Model *m, uint32_t slot, const ArgandJson *j, uint32_t token)
{
    const ArgandJson *old = argand_store_json(m->store, slot);
    ArgandJson *saved = NULL;
    if (old && argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_text(old), NULL, &saved, NULL)) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult r = argand_store_set_json(m->store, slot, j, token);
    if (!r && (r = scene_bind_write(s, m, slot)) && saved) argand_store_set_json(m->store, slot, saved, 0);
    argand_json_destroy(saved);
    return r;
}

static ArgandResult write_result(ArgandScene *s, Model *m, uint32_t slot, ArgandJsonWriter *w)
{
    ArgandJson *json;
    if (argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), NULL, &json, NULL)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult r = write_typed(s, m, slot, json, 0);
    argand_json_destroy(json);
    return r;
}

ArgandResult scene_value_write(ArgandScene *s, Model *m, uint32_t slot, const ArgandJson *j, uint32_t token)
{
    if (argand_store_kind(m->store, slot) != ARGAND_DATA_NUMBER) return write_typed(s, m, slot, j, token);
    const ArgandJsonToken *t = argand_json_token(j, token);
    return t && t->type == ARGAND_JSON_NUMBER ? write_number(s, m, slot, t->number, false) : ARGAND_RESULT_INVALID_ARGUMENT;
}

/* ---- ticks ---- */

ArgandResult scene_evaluate_values(ArgandScene *s, Model *m)
{
    if (s->deferred) { s->dirty_values = true; return ARGAND_RESULT_OK; }
    return scene_values_tick(s, m);
}

static ArgandResult run_commands(ArgandScene *s, Model *m, const ArgandJson *list, const char *at)
{
    if (!list) return ARGAND_RESULT_OK;
    const bool deferred = s->deferred, dirty = s->dirty_values, in_trigger = s->in_trigger;
    s->deferred = s->in_trigger = true;
    ArgandResult r = ARGAND_RESULT_OK;
    uint32_t k = 0;
    for (uint32_t item = argand_json_first(list, 0); item != ARGAND_JSON_NONE && !r; item = argand_json_after(list, 0, item), k++) {
        char where[96];
        snprintf(where, sizeof where, "%s.commands[%u]", at, k);
        r = scene_run(s, m, list, item, where, true);
    }
    s->deferred = deferred;
    s->dirty_values = dirty;
    s->in_trigger = in_trigger;
    return r;
}

/* Every rule reads the same pre-tick values, in stable slot order. Actions
 * write the live values; there are no cascades within a tick. The copy of
 * the values is taken when the first rule fires: until then the live ones
 * are the pre-tick ones. */
ArgandResult scene_values_tick(ArgandScene *s, Model *m)
{
    const ArgandStore *before = m->store;
    ArgandStore *copy = NULL;
    ArgandJsonWriter *w = NULL;
    ArgandResult r = ARGAND_RESULT_OK;
    bool changed = false;
    uint64_t next = UINT64_MAX;
    const uint64_t raised = m->next_intent;
    Model *saved = s->eval;
    s->eval = m;
    for (uint32_t i = 0; i < s->options.triggers && !r; i++) {
        Trigger *t = &m->triggers[i];
        if (!t->used) continue;
        char at[48];
        const Intent *candidate = NULL;
        uint64_t event = 0;
        if (t->event)
            for (uint32_t k = 0; k < s->options.intents; k++) {
                const Intent *q = &m->intents[k];
                if (q->used && q->event && q->id > t->last_intent && (!q->taken || t->typing) && !strcmp(q->event, t->event) && (!event || q->id < event)) {
                    event = q->id;
                    candidate = q;
                }
            }
        ArgandExpressionIntent view, *intent = NULL;
        if (candidate) { intent_view(candidate, &view); intent = &view; }
        const bool last_truth = t->last_truth, pending = t->pending;
        const uint64_t pending_intent = t->pending_intent;
        bool truth;
        if (t->guard) {
            if (t->event && !candidate) truth = false;
            else {
                if (!w && (r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) break;
                argand_json_writer_reset(w);
                snprintf(at, sizeof at, "trigger %d", t->id);
                if (argand_expression_evaluate(t->guard, before, intent, scene_host(s), w)) { r = scene_fail(s, at, "Guard expression failed"); break; }
                const ArgandByteView v = argand_json_writer_view(w);
                if (v.count == 4 && !memcmp(v.data, "true", 4)) truth = true;
                else if (v.count == 5 && !memcmp(v.data, "false", 5)) truth = false;
                else { r = scene_fail(s, at, "Guard expression must be boolean"); break; }
                if (argand_expression_moves(t->guard)) changed = true;
            }
        } else truth = argand_condition_evaluate(t->condition, before, intent);
        if (t->event) {
            truth = truth && event != 0;
            if (truth && (!t->pending || t->pending_intent != event)) {
                t->pending = true;
                t->pending_us = m->time;
                t->pending_intent = event;
                t->pending_truth = true;
            }
            if (!truth) {
                t->pending = false;
                t->pending_intent = 0;
                /* In a played scene the rule does not come back to an event it passed over. */
                if (candidate && s->played) { t->last_intent = event; changed = true; }
            }
        } else if (s->arriving) {
            if (t->pending || truth != t->last_truth) changed = true;
            t->pending = false;
            t->last_truth = truth;
            continue;
        } else {
            const bool edge = t->edge == 0 ? truth && !t->last_truth : t->edge == 1 ? !truth && t->last_truth :
                              t->edge == 2 ? truth != t->last_truth : truth && !t->pending;
            if (edge) { t->pending = true; t->pending_us = m->time; t->pending_truth = truth; changed = true; }
            if (t->pending && truth != t->pending_truth) t->pending = false;
        }
        t->last_truth = truth;
        if (truth != last_truth || t->pending != pending || t->pending_intent != pending_intent) changed = true;
        if (!(t->pending && m->time - t->pending_us >= t->debounce_us &&
              (!t->has_fired || m->time - t->last_fire_us >= t->cooldown_us))) {
            if (t->pending) {
                const uint64_t held = t->pending_us + t->debounce_us, rested = t->has_fired ? t->last_fire_us + t->cooldown_us : 0;
                const uint64_t due = held > rested ? held : rested;
                if (due < next) next = due;
            }
            continue;
        }
        changed = true;
        snprintf(at, sizeof at, "trigger %d", t->id);
        if (!copy && (t->target >= 0 || t->commands)) {
            if ((r = argand_store_clone(m->store, &copy))) break;
            before = copy;
        }
        if (t->from_intent && (!candidate || candidate->id != t->pending_intent)) { r = scene_fail(s, at, "Intent value unavailable"); break; }
        if (t->target >= 0) {
            const uint32_t target = (uint32_t)t->target;
            if (t->data && argand_store_kind(m->store, target) != ARGAND_DATA_NUMBER) {
                if (!w && (r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) break;
                argand_json_writer_reset(w);
                if (argand_expression_evaluate(t->data, before, intent, scene_host(s), w) || write_result(s, m, target, w)) {
                    r = scene_fail(s, at, "Trigger target rejected; transaction rolled back");
                    break;
                }
            } else {
                const ArgandExpression *formula = t->data ? t->data : t->formula;
                double operand = t->from_intent ? candidate->value : t->value;
                if (formula && argand_expression_number(formula, before, intent, scene_host(s), &operand)) {
                    r = scene_fail(s, at, "Trigger target rejected; transaction rolled back");
                    break;
                }
                const double old = argand_store_number(m->store, target), value = t->action ? old + operand : operand;
                const bool clock = argand_expression_wide(formula, before) || (t->action && (old > ARGAND_DATA_NUMBER_LIMIT || old < -ARGAND_DATA_NUMBER_LIMIT));
                if ((r = write_number(s, m, target, value, clock))) {
                    scene_fail(s, at, "Trigger target rejected; transaction rolled back");
                    break;
                }
            }
        }
        t->has_fired = true;
        t->fire_count++;
        t->last_fire_us = m->time;
        t->pending = false;
        if (t->event) { t->last_intent = t->pending_intent; t->pending_intent = 0; }
        if (t->commands) {
            const uint64_t outer = s->fired;
            s->fired = t->event ? t->last_intent : 0;
            r = run_commands(s, m, t->commands, at);
            s->fired = outer;
            if (r) break;
        }
    }
    s->next_change = changed ? m->time : next;
    s->eval = saved;
    if (!r) scene_intents_retire(s, m, raised);
    argand_json_writer_destroy(w);
    argand_store_destroy(copy);
    return r;
}

/* ---- schedules ---- */

static bool schedulable(ArgandScene *s, const ArgandJson *j, uint32_t token)
{
    char name[96];
    const uint32_t op = argand_json_field(j, token, "op");
    if (op == ARGAND_JSON_NONE || argand_json_string(j, op, name, sizeof name, NULL)) return false;
    const ArgandSceneOp *found = argand_scene_find_op(s, name);
    return found && !(found->flags & ARGAND_SCENE_OP_TOP_LEVEL);
}

/* Try a due command on a copy of the model. One that is refused is noted
 * and dropped, so that the time can pass it. */
static ArgandResult try_scheduled(ArgandScene *s, Model *m, const ArgandJson *j, const char *at, bool *dropped)
{
    ArgandResult r = ARGAND_RESULT_OK;
    if (!j || !schedulable(s, j, 0)) r = scene_fail(s, at, "Scheduled transaction rejected");
    else r = scene_probe(s, m, j, 0, at);
    if (!r || r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
    if (!s->error[0]) scene_fail(s, at, "Transaction failed");
    char message[SCENE_ERROR_BYTES] = "";
    if (strncmp(s->error, at, strlen(at))) snprintf(message, sizeof message, "%s: ", at);
    const size_t used = strlen(message);
    snprintf(message + used, sizeof message - used, "%s", s->error);
    scene_note(s->refused, message);
    s->error[0] = 0;
    *dropped = true;
    return ARGAND_RESULT_OK;
}

/* Run the commands that are due. One that fails fails the transaction, which
 * argand_scene_advance then runs again with s->careful set. */
ArgandResult scene_run_scheduled(ArgandScene *s, Model *m)
{
    for (uint32_t count = 0; count < s->options.schedules; count++) {
        int selected = -1;
        for (uint32_t i = 0; i < s->options.schedules; i++) {
            const Pending *p = &m->pending[i];
            if (!p->used || p->at_us > m->time) continue;
            if (selected < 0 || p->at_us < m->pending[selected].at_us ||
                (p->at_us == m->pending[selected].at_us && p->sequence < m->pending[selected].sequence)) selected = (int)i;
        }
        if (selected < 0) return ARGAND_RESULT_OK;
        Pending *p = &m->pending[selected];
        ArgandJson *j;
        char at[48];
        snprintf(at, sizeof at, "schedule %d", p->id);
        s->due_ran = true;
        ArgandResult r = argand_json_parse(argand_allocator_arg(&s->allocator), (ArgandByteView){p->command, p->length}, NULL, &j, NULL);
        if (r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
        if (r) j = NULL;
        const uint64_t previous = s->executing_pending;
        bool dropped = false;
        s->executing_pending = (uint64_t)p->id;
        r = s->careful ? try_scheduled(s, m, j, at, &dropped) : ARGAND_RESULT_OK;
        if (!r && !dropped)
            r = j && schedulable(s, j, 0) ? scene_run(s, m, j, 0, at, true) : scene_fail(s, at, "Scheduled transaction rejected");
        s->executing_pending = previous;
        argand_json_destroy(j);
        if (r) return r;
        argand_heap_free(&s->allocator, p->command);
        memset(p, 0, sizeof *p);
    }
    return ARGAND_RESULT_OK;
}

/* ---- events ---- */

ArgandResult scene_intent_raise(ArgandScene *s, Model *m, const char *event, double value, const ArgandJson *payload, uint32_t token)
{
    int slot = -1;
    for (uint32_t i = 0; i < s->options.intents; i++) if (!m->intents[i].used) { slot = (int)i; break; }
    /* Nobody acknowledges the events of a played scene: the oldest makes room. */
    if (slot < 0 && s->played) {
        slot = 0;
        for (uint32_t i = 1; i < s->options.intents; i++) if (m->intents[i].id < m->intents[slot].id) slot = (int)i;
        argand_json_destroy(m->intents[slot].payload);
        free(m->intents[slot].event);
    }
    if (slot < 0 || m->next_intent > (uint64_t)LIMIT_EXACT)
        return scene_fail(s, event, "Intent capacity reached; acknowledge consumed intentions");
    Intent *q = &m->intents[slot];
    memset(q, 0, sizeof *q);
    if (!(q->event = scene_event_dup(event))) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (payload && argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_span(payload, token), NULL, &q->payload, NULL)) {
        free(q->event);
        q->event = NULL;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    q->used = true;
    q->id = m->next_intent++;
    q->at_us = m->time;
    q->value = value;
    const ArgandResult told = scene_tell(s, m, q);
    return told ? told : scene_evaluate_values(s, m);
}

/* An event a component produced. The host may not be acknowledging events
 * at all (a viewer, a recording), and that must never stop input: when the
 * queue is full the oldest event gives up its place. */
ArgandResult scene_intent_emit(ArgandScene *s, Model *m, const char *event, double value, const ArgandJson *payload, uint32_t token)
{
    int oldest = -1;
    bool room = false;
    for (uint32_t i = 0; i < s->options.intents && !room; i++) {
        if (!m->intents[i].used) room = true;
        else if (oldest < 0 || m->intents[i].id < m->intents[oldest].id) oldest = (int)i;
    }
    if (!room && oldest >= 0) {
        argand_json_destroy(m->intents[oldest].payload);
        free(m->intents[oldest].event);
        memset(&m->intents[oldest], 0, sizeof m->intents[oldest]);
    }
    return scene_intent_raise(s, m, event, value, payload, token);
}

/* ---- usage ---- */

static bool field_equals(const ArgandJson *j, uint32_t at, const char *field, const char *path)
{
    const uint32_t value = argand_json_field(j, at, field);
    return value != ARGAND_JSON_NONE && argand_json_string_equal(j, value, path);
}

static bool expression_uses_path(const ArgandJson *j, uint32_t at, const char *path, int depth)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t) return false;
    if (depth > 128) return true;
    if (t->type == ARGAND_JSON_ARRAY) {
        for (uint32_t child = at + 1; child < t->next; child = argand_json_token(j, child)->next)
            if (expression_uses_path(j, child, path, depth + 1)) return true;
        return false;
    }
    if (t->type != ARGAND_JSON_OBJECT) return false;
    if (argand_json_field(j, at, "literal") != ARGAND_JSON_NONE) return false;
    if (field_equals(j, at, "path", path)) return true;
    const uint32_t object = argand_json_field(j, at, "object");
    if (object != ARGAND_JSON_NONE && argand_json_token(j, object)->type == ARGAND_JSON_OBJECT) {
        for (uint32_t key = object + 1; key < argand_json_token(j, object)->next; key = argand_json_token(j, key + 1)->next)
            if (expression_uses_path(j, key + 1, path, depth + 1)) return true;
        return false;
    }
    for (uint32_t key = at + 1; key < t->next; key = argand_json_token(j, key + 1)->next)
        if (expression_uses_path(j, key + 1, path, depth + 1)) return true;
    return false;
}

static bool subtree_uses(const ArgandJson *j, uint32_t at, const char *path)
{
    return at != ARGAND_JSON_NONE && expression_uses_path(j, at, path, 0);
}

static bool command_uses_path(const ArgandJson *j, uint32_t at, const char *path)
{
    const uint32_t op = argand_json_field(j, at, "op");
    if (argand_json_string_equal(j, op, "batch")) {
        const uint32_t commands = argand_json_field(j, at, "commands");
        if (commands == ARGAND_JSON_NONE || argand_json_token(j, commands)->type != ARGAND_JSON_ARRAY) return true;
        for (uint32_t child = argand_json_first(j, commands); child != ARGAND_JSON_NONE; child = argand_json_after(j, commands, child))
            if (command_uses_path(j, child, path)) return true;
        return false;
    }
    if (argand_json_string_equal(j, op, "set"))
        return field_equals(j, at, "path", path) || subtree_uses(j, argand_json_field(j, at, "expression"), path);
    if (argand_json_string_equal(j, op, "bind") || argand_json_string_equal(j, op, "remove-value")) return field_equals(j, at, "path", path);
    if (argand_json_string_equal(j, op, "trigger"))
        return field_equals(j, at, "source", path) || field_equals(j, at, "target", path) ||
               subtree_uses(j, argand_json_field(j, at, "when"), path) || subtree_uses(j, argand_json_field(j, at, "whenExpression"), path) ||
               subtree_uses(j, argand_json_field(j, at, "expression"), path);
    /* Element commands: expressions in their fields. */
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        const uint32_t value = key + 1;
        const ArgandJsonToken *t = argand_json_token(j, value);
        if (t->type == ARGAND_JSON_OBJECT && t->count == 1 && subtree_uses(j, argand_json_field(j, value, "expression"), path)) return true;
    }
    return false;
}

bool scene_value_in_use(ArgandScene *s, const Model *m, uint32_t slot)
{
    const char *path = argand_store_path(m->store, slot);
    for (uint32_t i = 0; i < s->options.triggers; i++) {
        const Trigger *t = &m->triggers[i];
        if (!t->used) continue;
        if (t->target == (int)slot || argand_condition_uses_slot(t->condition, slot) || argand_expression_uses_slot(t->formula, slot) ||
            argand_expression_uses_slot(t->data, slot) || argand_expression_uses_slot(t->guard, slot)) return true;
        if (t->commands)
            for (uint32_t c = argand_json_first(t->commands, 0); c != ARGAND_JSON_NONE; c = argand_json_after(t->commands, 0, c))
                if (command_uses_path(t->commands, c, path)) return true;
    }
    for (size_t i = 0; i < m->element_count; i++) {
        const ArgandJson *args = m->elements[i]->args;
        if (command_uses_path(args, 0, path)) return true;
    }
    for (uint32_t i = 0; i < s->options.schedules; i++) {
        const Pending *p = &m->pending[i];
        if (!p->used || (uint64_t)p->id == s->executing_pending) continue;
        ArgandJson *j;
        if (argand_json_parse(argand_allocator_arg(&s->allocator), (ArgandByteView){p->command, p->length}, NULL, &j, NULL)) return true;
        const bool used = command_uses_path(j, 0, path);
        argand_json_destroy(j);
        if (used) return true;
    }
    return false;
}

/* ---- ops ---- */

/* *element is the id of the element the binding names, which the model holds. */
static ArgandResult parse_binding(ArgandSceneContext *c, const ArgandJson *j, uint32_t token, const char **element, char *field)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    const uint32_t e = argand_json_field(j, token, "element"), f = argand_json_field(j, token, "field");
    const Element *found = t && t->type == ARGAND_JSON_OBJECT && t->count == 2 && e != ARGAND_JSON_NONE ? scene_element_at(model_of(c), j, e) : NULL;
    if (!found || f == ARGAND_JSON_NONE || argand_json_string(j, f, field, 96, NULL)) return fail(c, "binding", "Invalid value binding");
    *element = found->id;
    return ARGAND_RESULT_OK;
}

static ArgandResult define_value(ArgandSceneContext *c, ArgandScene *s, Model *m, const ArgandSceneArgs *a, const char *path);

static ArgandResult op_define(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandByteView given = path_of(a, "path");
    if (!absolute(given) || given.count >= argand_store_path_bytes(m->store) || memchr(given.data, 0, given.count))
        return fail(c, "path", "Absolute value path required, as long as the scene's store allows");
    if (argand_store_find_bytes(m->store, given) != ARGAND_JSON_NONE) return fail(c, "path", "Duplicate value path");
    char *path = (char *)argand_heap_alloc(&s->allocator, given.count + 1);
    if (!path) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(path, given.data, given.count);
    path[given.count] = 0;
    const ArgandResult defined = define_value(c, s, m, a, path);
    argand_heap_free(&s->allocator, path);
    return defined;
}

/* define, with the path checked and in memory of its own. */
static ArgandResult define_value(ArgandSceneContext *c, ArgandScene *s, Model *m, const ArgandSceneArgs *a, const char *path)
{
    if (value_count(m) >= s->options.values) return fail(c, NULL, "Value capacity");
    const ArgandJson *vj = NULL;
    uint32_t vt = 0;
    const ArgandJsonToken *value = token_of(a, "value", &vj, &vt);
    ArgandDataKind kind = ARGAND_DATA_NUMBER;
    if (argand_scene_present(argand_scene_get(a, "type"))) kind = (ArgandDataKind)argand_scene_choice(argand_scene_get(a, "type"));
    else if (value) kind = value->type == ARGAND_JSON_NUMBER ? ARGAND_DATA_NUMBER : (value->type == ARGAND_JSON_TRUE || value->type == ARGAND_JSON_FALSE) ?
                       ARGAND_DATA_BOOLEAN : value->type == ARGAND_JSON_STRING ? ARGAND_DATA_STRING : ARGAND_DATA_JSON;
    uint32_t slot;
    if (kind == ARGAND_DATA_NUMBER) {
        if (value && (value->type != ARGAND_JSON_NUMBER || !(value->number >= -1e12 && value->number <= 1e12)))
            return fail(c, "value", "Invalid numeric parameter: value");
        if (argand_store_define(m->store, path, kind, value ? argand_json_span(vj, vt) : (ArgandByteView){0}, &slot))
            return fail(c, "value", "Invalid numeric parameter: value");
    } else {
        if (!value || argand_store_define(m->store, path, kind, argand_json_span(vj, vt), &slot))
            return fail(c, "value", "Typed value or binding rejected");
    }
    ArgandResult r = meta_reserve(s, m, slot);
    if (r) return r;
    m->meta[slot].readonly = argand_scene_bool(argand_scene_get(a, "readonly"));
    const ArgandJson *bj;
    uint32_t bt;
    if (token_of(a, "binding", &bj, &bt)) {
        const char *element = NULL;
        char field[96];
        if ((r = parse_binding(c, bj, bt, &element, field)) ||
            (r = scene_validate_binding(s, m, element, field, slot, "$.binding"))) return r;
        m->meta[slot].bind_element = argand_heap_strndup(&s->allocator, element, strlen(element));
        m->meta[slot].bind_field = argand_heap_strndup(&s->allocator, field, strlen(field));
        if (!m->meta[slot].bind_element || !m->meta[slot].bind_field) return ARGAND_RESULT_ALLOCATION_FAILED;
        if ((r = scene_bind_write(s, m, slot))) return r;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult op_bind(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandByteView path = path_of(a, "path");
    if (!absolute(path)) return fail(c, "path", "Absolute value path required");
    const uint32_t slot = argand_store_find_bytes(m->store, path);
    if (slot == ARGAND_JSON_NONE) return fail(c, "path", "Missing value path");
    ArgandResult r = meta_reserve(s, m, slot);
    if (r) return r;
    const ArgandJson *bj;
    uint32_t bt;
    const ArgandJsonToken *binding = token_of(a, "binding", &bj, &bt);
    if (!binding) return fail(c, "binding", "Explicit binding or null required");
    ValueMeta *meta = &m->meta[slot];
    argand_heap_free(&s->allocator, meta->bind_element);
    argand_heap_free(&s->allocator, meta->bind_field);
    meta->bind_element = meta->bind_field = NULL;
    if (binding->type == ARGAND_JSON_NULL) return ARGAND_RESULT_OK;
    const char *element = NULL;
    char field[96];
    if ((r = parse_binding(c, bj, bt, &element, field)) || (r = scene_validate_binding(s, m, element, field, slot, "$.binding")))
        return r;
    meta->bind_element = argand_heap_strndup(&s->allocator, element, strlen(element));
    meta->bind_field = argand_heap_strndup(&s->allocator, field, strlen(field));
    if (!meta->bind_element || !meta->bind_field) return ARGAND_RESULT_ALLOCATION_FAILED;
    return scene_bind_write(s, m, slot);
}

static ArgandResult op_set(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandByteView path = path_of(a, "path");
    const uint32_t slot = argand_store_find_bytes(m->store, path);
    if (slot == ARGAND_JSON_NONE || (slot < m->meta_count && m->meta[slot].readonly)) return fail(c, "path", "Missing or readonly value");
    const ArgandJson *ej = NULL, *vj = NULL;
    uint32_t et = 0, vt = 0;
    const ArgandJsonToken *expression = token_of(a, "expression", &ej, &et), *value = token_of(a, "value", &vj, &vt);
    const bool has_intent = argand_scene_present(argand_scene_get(a, "intentId"));
    if (expression && value) return fail(c, NULL, "Choose value OR expression");
    if (!expression && has_intent) return fail(c, "intentId", "intentId requires an expression");
    ArgandExpressionIntent view;
    const ArgandExpressionIntent *intent = scene_fired(s, m, &view);
    if (has_intent) {
        const double id = argand_scene_number(argand_scene_get(a, "intentId"));
        const Intent *q = id >= 1 && id <= LIMIT_EXACT && id == (double)(uint64_t)id ? intent_by_id(s, m, (uint64_t)id) : NULL;
        if (!q) return fail(c, "intentId", "Invalid numeric expression or retained intention");
        intent_view(q, &view);
        intent = &view;
    }
    const ArgandAllocator *alloc = argand_allocator_arg(&s->allocator);
    ArgandResult r = ARGAND_RESULT_OK;
    Model *saved = s->eval;
    s->eval = m;
    if (argand_store_kind(m->store, slot) != ARGAND_DATA_NUMBER) {
        if (expression) {
            ArgandExpression *e = NULL;
            ArgandJsonWriter *w = NULL;
            r = scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, ej, et, &e);
            if (!r) r = argand_json_writer_create(alloc, 0, &w);
            if (!r) r = argand_expression_evaluate(e, m->store, intent, scene_host(s), w);
            if (!r) r = write_result(s, m, slot, w);
            argand_expression_destroy(e);
            argand_json_writer_destroy(w);
        } else r = value ? write_typed(s, m, slot, vj, vt) : ARGAND_RESULT_INVALID_ARGUMENT;
        s->eval = saved;
        if (r) return fail(c, expression ? "expression" : "value", "Typed value, expression or binding rejected");
    } else {
        double v = argand_store_number(m->store, slot);
        if (expression) {
            ArgandExpression *e = NULL;
            bool ok = false;
            if (!scene_expression_compile(s, m->store, ARGAND_EXPRESSION_NUMERIC, ej, et, &e))
                ok = !argand_expression_number(e, m->store, intent, scene_host(s), &v);
            argand_expression_destroy(e);
            e = NULL;
            if (!ok && !scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, ej, et, &e))
                ok = !argand_expression_number(e, m->store, intent, scene_host(s), &v);
            argand_expression_destroy(e);
            if (!ok) { s->eval = saved; return fail(c, "expression", "Invalid numeric expression or retained intention"); }
        } else if (value) {
            if (value->type != ARGAND_JSON_NUMBER || !(value->number >= -1e12 && value->number <= 1e12)) {
                s->eval = saved;
                return fail(c, "value", "Invalid numeric parameter: value");
            }
            v = value->number;
        }
        s->eval = saved;
        if (write_number(s, m, slot, v, !value)) return fail(c, "value", "Bound value rejected");
    }
    if ((r = scene_evaluate_values(s, m))) return fail(c, NULL, "Trigger target rejected; transaction rolled back");
    return ARGAND_RESULT_OK;
}

static ArgandResult op_remove_value(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandByteView path = path_of(a, "path");
    if (!absolute(path)) return fail(c, "path", "Absolute value path required");
    const uint32_t slot = argand_store_find_bytes(m->store, path);
    if (slot == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    if (s->played && scene_project_path(argand_store_path(m->store, slot))) return fail(c, "path", "The project keeps this value");
    if (scene_value_in_use(s, m, slot)) return fail(c, "path", "Value still referenced by trigger, element or scheduled command");
    if (slot < m->meta_count) {
        argand_heap_free(&s->allocator, m->meta[slot].bind_element);
        argand_heap_free(&s->allocator, m->meta[slot].bind_field);
        memset(&m->meta[slot], 0, sizeof m->meta[slot]);
    }
    return argand_store_remove(m->store, slot);
}

void scene_trigger_clear(Trigger *t)
{
    argand_json_destroy(t->command);
    argand_json_destroy(t->commands);
    argand_condition_destroy(t->condition);
    argand_expression_destroy(t->guard);
    argand_expression_destroy(t->formula);
    argand_expression_destroy(t->data);
    free(t->event);
    memset(t, 0, sizeof *t);
}

ArgandResult scene_trigger_clone(const Trigger *src, Trigger *out)
{
    *out = *src;
    out->event = NULL;
    if (src->event && !(out->event = scene_event_dup(src->event))) { memset(out, 0, sizeof *out); return ARGAND_RESULT_ALLOCATION_FAILED; }
    out->command = out->commands = NULL;
    out->condition = NULL;
    out->guard = out->formula = out->data = NULL;
    ArgandResult r = ARGAND_RESULT_OK;
    if (src->command) r = argand_json_parse(NULL, argand_json_text(src->command), NULL, &out->command, NULL);
    if (!r && src->commands) r = argand_json_parse(NULL, argand_json_text(src->commands), NULL, &out->commands, NULL);
    if (!r && src->condition) r = argand_condition_clone(src->condition, &out->condition);
    if (!r && src->guard) r = argand_expression_clone(src->guard, &out->guard);
    if (!r && src->formula) r = argand_expression_clone(src->formula, &out->formula);
    if (!r && src->data) r = argand_expression_clone(src->data, &out->data);
    if (r) scene_trigger_clear(out);
    return r;
}

static ArgandResult duration_us(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, uint64_t *out)
{
    const ArgandSceneArg arg = argand_scene_get(a, name);
    if (!argand_scene_present(arg)) { *out = 0; return ARGAND_RESULT_OK; }
    const double ms = argand_scene_number(arg), us = ms * 1000;
    if (!(ms >= 0 && ms <= 86400000.0) || us != (double)(uint64_t)us) return fail(c, name, "Invalid duration");
    *out = (uint64_t)us;
    return ARGAND_RESULT_OK;
}

/* Register or reauthor a trigger in slot index (or its id's slot). */
static ArgandResult register_trigger(ArgandSceneContext *c, const ArgandSceneArgs *a, int forced_slot)
{
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandAllocator *alloc = argand_allocator_arg(&s->allocator);
    const int id = (int)argand_scene_integer(argand_scene_get(a, "id"));
    int slot = -1;
    if (forced_slot >= 0) slot = forced_slot;
    else {
        for (uint32_t i = 0; i < s->options.triggers; i++) if (m->triggers[i].used && m->triggers[i].id == id) { slot = (int)i; break; }
        if (slot < 0) for (uint32_t i = 0; i < s->options.triggers; i++) if (!m->triggers[i].used) { slot = (int)i; break; }
    }
    if (slot < 0) return fail(c, NULL, "Rule capacity reached: the scene holds ArgandSceneOptions.triggers rules (stock 32)");
    const ArgandJson *xj = NULL, *wj = NULL, *gj = NULL;
    uint32_t xt = 0, wt = 0, gt = 0;
    const ArgandJsonToken *expression = token_of(a, "expression", &xj, &xt), *when = token_of(a, "when", &wj, &wt),
                      *guard = token_of(a, "whenExpression", &gj, &gt);
    const bool has_value = argand_scene_present(argand_scene_get(a, "value")), from = argand_scene_present(argand_scene_get(a, "valueFrom"));
    if (expression && (has_value || from)) return fail(c, NULL, "Choose expression OR value OR valueFrom");
    if (from && has_value) return fail(c, NULL, "valueFrom must be intentValue and cannot be combined with value");
    Trigger *old = &m->triggers[slot];
    Trigger t;
    memset(&t, 0, sizeof t);
    t.used = true;
    t.id = id;
    t.source = t.target = -1;
    const ArgandByteView target = path_of(a, "target");
    ArgandByteView source = {0};
    const bool has_commands = argand_scene_present(argand_scene_get(a, "commands"));
    if (!target.count && !has_commands) return fail(c, "target", "Trigger target required");
    const bool scalar_fields = argand_scene_present(argand_scene_get(a, "source")) || argand_scene_present(argand_scene_get(a, "comparison")) ||
                               argand_scene_present(argand_scene_get(a, "threshold")) || argand_scene_present(argand_scene_get(a, "hysteresis"));
    if (when && guard) return fail(c, NULL, "Choose condition tree OR typed guard expression");
    ArgandResult r = ARGAND_RESULT_OK;
    if (guard) {
        if (scalar_fields) return fail(c, NULL, "Choose guard expression OR scalar source");
        if (scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, gj, gt, &t.guard))
            return fail(c, "whenExpression", "Invalid retained guard expression");
    } else if (when) {
        if (scalar_fields) { scene_trigger_clear(&t); return fail(c, NULL, "Choose a condition tree OR scalar source configuration"); }
        if (argand_condition_compile(alloc, m->store, wj, wt, &t.condition)) {
            scene_trigger_clear(&t);
            return fail(c, "when", "Invalid condition tree, references, or capacity");
        }
    } else if (!(source = path_of(a, "source")).count) {
        scene_trigger_clear(&t);
        return fail(c, "source", "Trigger source or condition tree required");
    }
    if (source.count) { const uint32_t k = argand_store_find_bytes(m->store, source); t.source = k == ARGAND_JSON_NONE ? -1 : (int)k; }
    if (target.count) { const uint32_t k = argand_store_find_bytes(m->store, target); t.target = k == ARGAND_JSON_NONE ? -1 : (int)k; }
    if ((!when && !guard && t.source < 0) || (target.count && t.target < 0) ||
        (t.target >= 0 && (uint32_t)t.target < m->meta_count && m->meta[t.target].readonly) ||
        (!when && !guard && argand_store_kind(m->store, (uint32_t)t.source) != ARGAND_DATA_NUMBER)) {
        scene_trigger_clear(&t);
        return fail(c, NULL, "Trigger references");
    }
    const int comparison = (int)argand_scene_choice(argand_scene_get(a, "comparison"));
    t.action = (int)argand_scene_choice(argand_scene_get(a, "action"));
    const double threshold = argand_scene_number(argand_scene_get(a, "threshold")), hysteresis = argand_scene_number(argand_scene_get(a, "hysteresis"));
    t.value = argand_scene_number(argand_scene_get(a, "value"));
    if ((r = duration_us(c, a, "debounceMs", &t.debounce_us)) || (r = duration_us(c, a, "cooldownMs", &t.cooldown_us))) {
        scene_trigger_clear(&t);
        return r;
    }
    t.edge = (int)argand_scene_choice(argand_scene_get(a, "edge"));
    if (argand_scene_present(argand_scene_get(a, "event"))) {
        const ArgandByteView event = argand_scene_text(argand_scene_get(a, "event"));
        if (!event.data || memchr(event.data, 0, event.count)) { scene_trigger_clear(&t); return fail(c, "event", "Event path required"); }
        if (!(t.event = (char *)malloc(event.count + 1))) { scene_trigger_clear(&t); return ARGAND_RESULT_ALLOCATION_FAILED; }
        memcpy(t.event, event.data, event.count);
        t.event[event.count] = 0;
    }
    if (t.event && !strncmp(t.event, "/key/", 5) && !scene_event_path(t.event)) {
        char why[SCENE_ERROR_BYTES];
        scene_key_path_help(t.event, why, sizeof why);
        scene_trigger_clear(&t);
        return fail(c, "event", why);
    }
    t.typing = argand_scene_bool(argand_scene_get(a, "whileTyping"));
    if (t.typing && (!t.event || !scene_key_silent(t.event))) {
        scene_trigger_clear(&t);
        return fail(c, "whileTyping", "Only a key that types nothing: f1 to f12, or one held with ctrl, alt, super, hyper or meta");
    }
    if (t.event && (!scene_event_path(t.event) || t.edge != 0)) {
        scene_trigger_clear(&t);
        return fail(c, "event", "Event filters require a valid path and rising semantics");
    }
    if (from && !t.event) { scene_trigger_clear(&t); return fail(c, "valueFrom", "valueFrom intentValue requires an event path"); }
    /* Reauthoring with the same event keeps the accepted notifications. */
    if (old->used && forced_slot < 0 && t.event && old->event && !strcmp(old->event, t.event)) {
        t.last_intent = old->last_intent;
        t.last_fire_us = old->last_fire_us;
        t.fire_count = old->fire_count;
        t.has_fired = old->has_fired;
    }
    if (!when && !guard && comparison == ARGAND_COMPARE_EQUAL && hysteresis != 0) {
        scene_trigger_clear(&t);
        return fail(c, "hysteresis", "Equality comparisons take no hysteresis");
    }
    if (!when && !guard &&
        argand_condition_scalar(alloc, m->store, (uint32_t)t.source, (ArgandComparison)comparison, threshold, hysteresis, &t.condition)) {
        scene_trigger_clear(&t);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    t.from_intent = from;
    if (t.guard && argand_expression_uses_intent(t.guard) && !t.event) {
        scene_trigger_clear(&t);
        return fail(c, "whenExpression", "Intention guard requires an event path");
    }
    if (t.target >= 0 && argand_store_kind(m->store, (uint32_t)t.target) != ARGAND_DATA_NUMBER) {
        if (!expression || t.action) { scene_trigger_clear(&t); return fail(c, NULL, "Typed trigger requires an expression and set action"); }
        if (scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, xj, xt, &t.data)) {
            scene_trigger_clear(&t);
            return fail(c, "expression", "Invalid retained typed expression");
        }
        if (argand_expression_uses_intent(t.data) && !t.event) { scene_trigger_clear(&t); return fail(c, "expression", "Intention formula requires an event path"); }
    } else if (expression) {
        if (scene_expression_compile(s, m->store, ARGAND_EXPRESSION_NUMERIC, xj, xt, &t.formula)) {
            t.formula = NULL;
            if (scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, xj, xt, &t.data)) {
                scene_trigger_clear(&t);
                return fail(c, "expression", "Invalid retained numeric or conditional expression");
            }
        }
        if ((argand_expression_uses_intent(t.formula) || argand_expression_uses_intent(t.data)) && !t.event) {
            scene_trigger_clear(&t);
            return fail(c, "expression", "Intention formula requires an event path");
        }
    }
    const ArgandJson *cj;
    uint32_t ct;
    if (token_of(a, "commands", &cj, &ct) && argand_json_parse(alloc, argand_json_span(cj, ct), NULL, &t.commands, NULL)) {
        scene_trigger_clear(&t);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    /* Keep the command as written for snapshots: the normalized arguments. */
    ArgandJsonWriter *w;
    if ((r = argand_json_writer_create(alloc, 0, &w))) { scene_trigger_clear(&t); return r; }
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op");
    argand_json_write_text(w, "trigger");
    for (uint32_t key = argand_json_first(a->json, a->object); key != ARGAND_JSON_NONE; key = argand_json_after(a->json, a->object, key)) {
        char name[96];
        argand_json_string(a->json, key, name, sizeof name, NULL);
        if (!strcmp(name, "op")) continue;
        argand_json_write_key(w, name);
        argand_json_write_raw(w, argand_json_span(a->json, key + 1));
    }
    argand_json_write_end(w);
    r = argand_json_parse(alloc, argand_json_writer_view(w), NULL, &t.command, NULL);
    argand_json_writer_destroy(w);
    if (r) { scene_trigger_clear(&t); return r; }
    scene_trigger_clear(old);
    *old = t;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_trigger(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    return register_trigger(c, a, c->scene->restore_slot);
}

static ArgandResult op_remove_trigger(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const int id = (int)argand_scene_integer(argand_scene_get(a, "id"));
    for (uint32_t i = 0; i < c->scene->options.triggers; i++)
        if (c->model->triggers[i].used && c->model->triggers[i].id == id) { scene_trigger_clear(&c->model->triggers[i]); break; }
    return ARGAND_RESULT_OK;
}

static ArgandResult op_schedule(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const int64_t id = argand_scene_integer(argand_scene_get(a, "id")), at = argand_scene_integer(argand_scene_get(a, "atUs"));
    if (!id || (uint64_t)at < m->time) return fail(c, NULL, "Invalid scheduled transaction identity/time");
    int slot = -1;
    for (uint32_t i = 0; i < s->options.schedules; i++) {
        if (m->pending[i].used && m->pending[i].id == (int)id) return fail(c, "id", "Scheduled transaction id already exists");
        if (!m->pending[i].used && slot < 0) slot = (int)i;
    }
    if (slot < 0) return fail(c, NULL, "Scheduled transaction capacity reached");
    const ArgandJson *j;
    uint32_t token;
    const ArgandJsonToken *command = token_of(a, "command", &j, &token);
    if (!command || command->type != ARGAND_JSON_OBJECT) return fail(c, "command", "Scheduled command object required");
    const ArgandByteView text = argand_json_span(j, token);
    if (text.count >= 4096) return fail(c, "command", "Scheduled command exceeds 4095 bytes");
    if (!schedulable(s, j, token)) return fail(c, "command", "Operation is not schedulable");
    /* Validate against the current state, without the earlier queued owners. */
    Model *probe;
    ArgandResult r = scene_model_clone(s, m, &probe);
    if (r) return r;
    for (uint32_t i = 0; i < s->options.schedules; i++) {
        Pending *p = &probe->pending[i];
        if (p->used && (p->at_us < (uint64_t)at || (p->at_us == (uint64_t)at && p->sequence < m->next_sequence + 1))) {
            argand_heap_free(&s->allocator, p->command);
            memset(p, 0, sizeof *p);
        }
    }
    r = scene_probe(s, probe, j, token, "$.command");
    scene_model_destroy(s, probe);
    if (r) {
        s->error[0] = 0;
        return fail(c, "command", "Scheduled command fails validation against current state");
    }
    Pending *p = &m->pending[slot];
    p->command = argand_heap_strndup(&s->allocator, text.data, text.count);
    if (!p->command) return ARGAND_RESULT_ALLOCATION_FAILED;
    p->used = true;
    p->id = (int)id;
    p->at_us = (uint64_t)at;
    p->sequence = ++m->next_sequence;
    p->length = text.count;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_cancel(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const int id = (int)argand_scene_integer(argand_scene_get(a, "id"));
    for (uint32_t i = 0; i < c->scene->options.schedules; i++) {
        Pending *p = &c->model->pending[i];
        if (p->used && p->id == id) {
            argand_heap_free(&c->scene->allocator, p->command);
            memset(p, 0, sizeof *p);
            return ARGAND_RESULT_OK;
        }
    }
    return fail(c, "id", "Scheduled transaction not found");
}

static ArgandResult op_batch(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandJson *j;
    uint32_t token;
    const ArgandJsonToken *list = token_of(a, "commands", &j, &token);
    if (!list || list->type != ARGAND_JSON_ARRAY || list->count > 64) return fail(c, "commands", "Batch requires at most 64 commands");
    if (argand_scene_present(argand_scene_get(a, "unless"))) {
        uint32_t at;
        const ArgandJson *uj = argand_scene_json(argand_scene_get(a, "unless"), &at);
        char *unless = NULL;
        const ArgandResult read = uj ? scene_text_copy(s, uj, at, &unless) : ARGAND_RESULT_INVALID_ARGUMENT;
        if (read == ARGAND_RESULT_ALLOCATION_FAILED) return read;
        const bool there = !read && (scene_element(m, unless) || (s->in_trigger && scene_awaits(m, unless)));
        scene_text_free(s, unless);
        if (there) return ARGAND_RESULT_OK;
    }
    const bool deferred = s->deferred, dirty = s->dirty_values;
    s->deferred = true;
    s->dirty_values = false;
    ArgandResult r = ARGAND_RESULT_OK;
    uint32_t k = 0;
    for (uint32_t item = argand_json_first(j, token); item != ARGAND_JSON_NONE && !r; item = argand_json_after(j, token, item), k++) {
        char at[96];
        snprintf(at, sizeof at, "%s.commands[%u]", c->at, k);
        if (argand_json_token(j, item)->type != ARGAND_JSON_OBJECT) { r = scene_fail(s, at, "Batch entries must be objects"); break; }
        if (!schedulable(s, j, item) || argand_json_string_equal(j, argand_json_field(j, item, "op"), "batch")) {
            r = scene_fail(s, at, "Batch cannot contain clock, routing, reset or nested transactions");
            break;
        }
        r = scene_run(s, m, j, item, at, true);
    }
    const bool fire = s->dirty_values;
    s->deferred = deferred;
    s->dirty_values = dirty;
    if (!r && fire) {
        if (deferred) s->dirty_values = true;
        else if ((r = scene_values_tick(s, m))) scene_fail(s, c->at, "Batch trigger target rejected; transaction rolled back");
    }
    return r;
}

static ArgandResult emit_event(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *event);

static ArgandResult op_emit(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandByteView given = argand_scene_text(argand_scene_get(a, "event"));
    if (!given.data || !given.count || memchr(given.data, 0, given.count)) return fail(c, "event", "Host event path required");
    char *event = (char *)argand_heap_alloc(&c->scene->allocator, given.count + 1);
    if (!event) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(event, given.data, given.count);
    event[given.count] = 0;
    const ArgandResult raised = scene_event_path(event) ? emit_event(c, a, event) : fail(c, "event", "Host event path required");
    argand_heap_free(&c->scene->allocator, event);
    return raised;
}

/* The payload that an expression gives now. */
static ArgandResult payload_worked_out(ArgandSceneContext *c, const ArgandJson *j, uint32_t token, ArgandJson **out)
{
    ArgandScene *s = c->scene;
    Model *m = model_of(c), *saved = s->eval;
    const ArgandAllocator *alloc = argand_allocator_arg(&s->allocator);
    ArgandExpressionIntent view;
    ArgandExpression *e = NULL;
    ArgandJsonWriter *w = NULL;
    ArgandResult r = scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, j, token, &e);
    if (!r) r = argand_json_writer_create(alloc, 0, &w);
    s->eval = m;
    if (!r) r = argand_expression_evaluate(e, m->store, scene_fired(s, m, &view), scene_host(s), w);
    s->eval = saved;
    if (!r) r = argand_json_parse(alloc, argand_json_writer_view(w), NULL, out, NULL);
    argand_json_writer_destroy(w);
    argand_expression_destroy(e);
    return r;
}

static ArgandResult emit_event(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *event)
{
    const double value = argand_scene_number(argand_scene_get(a, "value"));
    const ArgandJson *pj = NULL, *ej = NULL;
    uint32_t pt = 0, et = 0;
    const ArgandJsonToken *payload = token_of(a, "payload", &pj, &pt), *expression = token_of(a, "expression", &ej, &et);
    if (payload && expression) return fail(c, NULL, "Choose payload OR expression");
    ArgandJson *made = NULL;
    if (expression) {
        const ArgandResult worked = payload_worked_out(c, ej, et, &made);
        if (worked) return worked == ARGAND_RESULT_ALLOCATION_FAILED ? worked : fail(c, "expression", "Invalid payload expression");
        pj = made;
        pt = 0;
    }
    ArgandResult r = pj && !payload_ok(pj, pt) ? fail(c, expression ? "expression" : "payload", "Host payload byte/node/depth/Unicode bounds") : ARGAND_RESULT_OK;
    if (!r && scene_intent_raise(c->scene, model_of(c), event, value, pj, pt)) r = fail(c, NULL, "Host event trigger rejected; transaction rolled back");
    argand_json_destroy(made);
    return r;
}

static ArgandResult op_ack(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const double id = argand_scene_number(argand_scene_get(a, "id"));
    if (!(id >= 1 && id == (double)(uint64_t)id)) return fail(c, "id", "Intent id required");
    for (uint32_t i = 0; i < c->scene->options.intents; i++) {
        Intent *q = &c->model->intents[i];
        if (q->used && q->id == (uint64_t)id) { argand_json_destroy(q->payload); free(q->event); memset(q, 0, sizeof *q); }
    }
    return ARGAND_RESULT_OK;
}

/* Focus is tree state: it takes effect at the next render, once the
 * element has published geometry, and survives in snapshots as live state.
 * The request is held by the trial model, so a failed transaction drops it. */
static ArgandResult op_focus(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t at;
    const ArgandJson *ij = argand_scene_json(argand_scene_get(a, "id"), &at);
    const Element *e = ij ? scene_element_at(c->model, ij, at) : NULL;
    if (!e) return fail(c, "id", "Unknown element");
    return scene_text_set(c->scene, &c->model->focus, e->id) ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

/* ---- how the whole scene is shown ---- */

bool scene_named_palette(const char *name, ArgandPagePalette *out)
{
    size_t index;
    ArgandNamedPalette named;
    if (!argand_page_palette_find(name, &index)) return !argand_page_palette_get(index, out);
    return !argand_shipped_palette_find((ArgandByteView){name, strlen(name)}, &index) && !argand_shipped_palette_get(index, &named) &&
           !argand_page_palette_make(named.colors, named.background, named.ink, out);
}

/* Like focus, it is held by the trial model and reaches the tree at commit. */
static ArgandResult op_look(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    SceneLook look = {.said = true, .glyphs = ARGAND_GLYPHS_AS_DRAWN, .colors = "", .made = ""};
    ArgandPagePalette page;
    char glyphs[24];
    if (text_of(a, "glyphs", glyphs, sizeof glyphs) && argand_glyph_style_parse(glyphs, &look.glyphs)) return fail(c, "glyphs", "Unknown glyph style");
    const bool colors = argand_scene_present(argand_scene_get(a, "colors")), made = argand_scene_present(argand_scene_get(a, "made"));
    if (colors != made) return fail(c, colors ? "made" : "colors", "colors and made are given together");
    if (colors && (!text_of(a, "colors", look.colors, sizeof look.colors) || !scene_named_palette(look.colors, &page))) return fail(c, "colors", "Unknown palette");
    if (made && (!text_of(a, "made", look.made, sizeof look.made) || !scene_named_palette(look.made, &page))) return fail(c, "made", "Unknown palette");
    /* Parts that name no color have one of the palette the scene is made in. */
    if (strcmp(c->model->look.made, look.made))
        for (size_t i = 0; i < c->model->element_count; i++) c->model->elements[i]->dirty = true;
    c->model->look = look;
    return ARGAND_RESULT_OK;
}

/* ---- input and time as commands ---- */

#define IN_MODIFIERS "shift alt control super hyper meta caps-lock num-lock"
#define IN_FLD(n, t, fl, lo, hi, ch, help_) {.name = n, .type = t, .flags = fl, .minimum = lo, .maximum = hi, .choices = ch, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define IN_MODS {.name = "modifiers", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = IN_MODIFIERS, .fallback = NULL, .help = "The modifier keys held with it; absent is none.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 8, .property = 0}
static const ArgandSceneField pointer_fields[] = {
    IN_FLD("kind", ARGAND_SCENE_CHOICE, ARGAND_SCENE_REQUIRED, 0, 0, "down move up cancel", "A press, a move (a drag while a button is held), a release, or a cancelled gesture."),
    IN_FLD("x", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, -65536, 65536, NULL, "Column, in cells of the last rendered frame."),
    IN_FLD("y", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, -65536, 65536, NULL, "Row."),
    IN_FLD("button", ARGAND_SCENE_CHOICE, 0, 0, 0, "primary middle secondary", "The button pressed or released, and the one held during a drag; absent is primary."),
    IN_FLD("held", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "A move with the button held is a drag; a down holds it and an up releases it."),
    IN_FLD("id", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 0, 4294967295.0, NULL, "Pointer identity; zero is one pointer."),
    IN_MODS,
};
static const ArgandSceneField wheel_fields[] = {
    IN_FLD("x", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, -65536, 65536, NULL, "Column the pointer is over, in cells of the last rendered frame."),
    IN_FLD("y", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, -65536, 65536, NULL, "Row the pointer is over."),
    IN_FLD("dx", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, -65536, 65536, NULL, "Steps turned sideways; positive is right."),
    IN_FLD("dy", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, -65536, 65536, NULL, "Steps turned vertically; positive is down."),
    IN_MODS,
};
static const ArgandSceneField key_input_fields[] = {
    IN_FLD("key", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED | ARGAND_SCENE_BOUNDED, 1, 16, NULL, "escape enter tab backspace insert delete home end page-up page-down up down left right f1..f12, or one character."),
    IN_MODS, IN_FLD("state", ARGAND_SCENE_CHOICE, 0, 0, 0, "press repeat release", "Whether the key went down, repeats while held, or came up; absent is press."),
    IN_FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, "The text the key produces, when it produces any."),
};
static const ArgandSceneField text_input_fields[] = {
    IN_FLD("text", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED, 0, 0, NULL, "UTF-8, at most 512 bytes a command."),
};
static const ArgandSceneField time_fields[] = {
    IN_FLD("us", ARGAND_SCENE_INTEGER, ARGAND_SCENE_REQUIRED | ARGAND_SCENE_BOUNDED, 0, LIMIT_EXACT, NULL, "The scene time to advance to, in microseconds; never earlier than now."),
    IN_FLD("motion", ARGAND_SCENE_CHOICE, 0, 0, 0, "full reduced", "Whether animations play or show their settled state, for a person who asked for less motion; absent is full."),
};

static ArgandResult input_slot(ArgandSceneContext *c, SceneInput **out)
{
    *out = NULL;
    ArgandScene *s = c->scene;
    if (!s->inputs && !(s->inputs = argand_heap_alloc(&s->allocator, SCENE_INPUTS * sizeof *s->inputs))) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (s->input_count == SCENE_INPUTS) return fail(c, NULL, "Too many input commands in one transaction");
    *out = &s->inputs[s->input_count++];
    memset(*out, 0, sizeof **out);
    return ARGAND_RESULT_OK;
}

static uint32_t input_modifiers(const ArgandSceneArgs *a)
{
    const ArgandSceneArg list = argand_scene_get(a, "modifiers");
    uint32_t m = 0;
    for (size_t i = 0; i < argand_scene_items(list); i++) m |= 1u << argand_scene_choice(argand_scene_item(list, i));
    return m;
}

static ArgandResult input_text(ArgandSceneContext *c, const ArgandSceneArgs *a, SceneInput *in)
{
    const ArgandByteView text = argand_scene_text(argand_scene_get(a, "text"));
    if (text.count > SCENE_INPUT_TEXT) return fail(c, "text", "Longer than 512 bytes; send it in several commands");
    if (text.count) memcpy(in->text, text.data, text.count);
    in->text_bytes = text.count;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_pointer(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    SceneInput *in;
    ArgandResult r = input_slot(c, &in);
    if (r) return r;
    static const ArgandEventKind kinds[] = {ARGAND_EVENT_POINTER_DOWN, ARGAND_EVENT_POINTER_MOVE, ARGAND_EVENT_POINTER_UP, ARGAND_EVENT_POINTER_CANCEL};
    static const uint32_t buttons[] = {ARGAND_BUTTON_PRIMARY, ARGAND_BUTTON_MIDDLE, ARGAND_BUTTON_SECONDARY};
    const ArgandEventKind kind = kinds[argand_scene_choice(argand_scene_get(a, "kind"))];
    const uint32_t button = buttons[argand_scene_choice(argand_scene_get(a, "button"))], id = (uint32_t)argand_scene_integer(argand_scene_get(a, "id"));
    in->event.kind = kind;
    if (kind == ARGAND_EVENT_POINTER_CANCEL) {
        in->event.data.pointer_cancel = (ArgandPointerCancel){.id = id ? id : 1, .reason = ARGAND_CANCEL_HOST};
        return ARGAND_RESULT_OK;
    }
    const bool held = kind == ARGAND_EVENT_POINTER_DOWN || (kind == ARGAND_EVENT_POINTER_MOVE && argand_scene_bool(argand_scene_get(a, "held")));
    in->event.data.pointer = (ArgandPointerInput){.id = id ? id : 1,
        .position = {(int32_t)argand_scene_integer(argand_scene_get(a, "x")), (int32_t)argand_scene_integer(argand_scene_get(a, "y"))}, .has_position = true,
        .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : button, .pressed = held ? button : 0, .modifiers = input_modifiers(a)};
    return ARGAND_RESULT_OK;
}

static ArgandResult op_wheel(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    SceneInput *in;
    ArgandResult r = input_slot(c, &in);
    if (r) return r;
    in->event.kind = ARGAND_EVENT_WHEEL;
    in->event.data.wheel = (ArgandWheelInput){.position = {(int32_t)argand_scene_integer(argand_scene_get(a, "x")), (int32_t)argand_scene_integer(argand_scene_get(a, "y"))},
                                              .dx = (int32_t)argand_scene_integer(argand_scene_get(a, "dx")), .dy = (int32_t)argand_scene_integer(argand_scene_get(a, "dy")),
                                              .modifiers = input_modifiers(a)};
    return ARGAND_RESULT_OK;
}

static ArgandResult op_key(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    SceneInput *in;
    ArgandResult r = input_slot(c, &in);
    if (r) return r;
    const uint32_t code = scene_key_of(argand_scene_text(argand_scene_get(a, "key")));
    if (!code) return fail(c, "key", "Not a key name or one character");
    in->event.kind = ARGAND_EVENT_KEY;
    in->event.data.key = (ArgandKeyInput){.key = code, .modifiers = input_modifiers(a), .state = (ArgandKeyState)argand_scene_choice(argand_scene_get(a, "state"))};
    return input_text(c, a, in);
}

static ArgandResult op_text(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    SceneInput *in;
    ArgandResult r = input_slot(c, &in);
    if (r) return r;
    in->event.kind = user ? ARGAND_EVENT_PASTE : ARGAND_EVENT_TEXT;
    return input_text(c, a, in);
}

static ArgandResult op_time(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    SceneInput *in;
    ArgandResult r = input_slot(c, &in);
    if (r) return r;
    in->time = true;
    in->now = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "us"));
    in->motion = argand_scene_choice(argand_scene_get(a, "motion")) ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_remove(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t at;
    const ArgandJson *ij = argand_scene_json(argand_scene_get(a, "id"), &at);
    Element *e = ij ? scene_element_at(c->model, ij, at) : NULL;
    if (!e) return fail(c, "id", "Unknown element");
    char *id = NULL;
    if (!scene_text_set(c->scene, &id, e->id)) return ARGAND_RESULT_ALLOCATION_FAILED;   /* removing it frees e->id */
    const ArgandResult r = scene_element_remove(c->scene, c->model, id);
    scene_text_free(c->scene, id);
    return r;
}

/* A full initial scene: every element, value,
 * rule, schedule, event and resource goes, the clock returns to zero and
 * the scene realizes into a new tree at commit. */
static ArgandResult op_reset(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a;
    (void)user;
    if (c->scene->played) return fail(c, NULL, "A screen of a project starts anew by a move that says so");
    scene_model_reset(c->scene, model_of(c));
    return model_of(c)->fresh_tree ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult op_remove_resource(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t at;
    const ArgandJson *ij = argand_scene_json(argand_scene_get(a, "id"), &at);
    char *id = NULL;
    const ArgandResult read = ij ? scene_text_copy(c->scene, ij, at, &id) : ARGAND_RESULT_INVALID_ARGUMENT;
    if (read == ARGAND_RESULT_ALLOCATION_FAILED) return read;
    if (read) return fail(c, "id", "Resource id required");
    const ArgandResult r = scene_resource_remove(c->scene, c->model, id, c->at);
    scene_text_free(c->scene, id);
    return r;
}

/* ---- style rules ---- */

void scene_style_clear(StyleRule *r)
{
    argand_json_destroy(r->command);
    argand_json_destroy(r->style);
    argand_condition_destroy(r->when);
    argand_expression_destroy(r->guard);
    free(r->element);
    memset(r, 0, sizeof *r);
}

ArgandResult scene_style_clone(const StyleRule *src, StyleRule *out)
{
    *out = *src;
    out->command = out->style = NULL;
    out->when = NULL;
    out->guard = NULL;
    out->element = NULL;
    if (src->element && !(out->element = (char *)malloc(strlen(src->element) + 1))) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (src->element) memcpy(out->element, src->element, strlen(src->element) + 1);
    ArgandResult r = argand_json_parse(NULL, argand_json_text(src->command), NULL, &out->command, NULL);
    if (!r) r = argand_json_parse(NULL, argand_json_text(src->style), NULL, &out->style, NULL);
    if (!r && src->when) r = argand_condition_clone(src->when, &out->when);
    if (!r && src->guard) r = argand_expression_clone(src->guard, &out->guard);
    if (r) scene_style_clear(out);
    return r;
}

bool scene_styles_any(const ArgandScene *s, const Model *m)
{
    for (uint32_t i = 0; i < s->options.style_rules; i++) if (m->styles[i].used) return true;
    return false;
}

/* Guards read the settled values; they carry no event. */
ArgandResult scene_styles_tick(ArgandScene *s, Model *m)
{
    ArgandJsonWriter *w = NULL;
    ArgandResult r = ARGAND_RESULT_OK;
    Model *saved = s->eval;
    s->eval = m;
    for (uint32_t i = 0; i < s->options.style_rules && !r; i++) {
        StyleRule *rule = &m->styles[i];
        if (!rule->used) continue;
        if (rule->guard) {
            if (!w && (r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) break;
            argand_json_writer_reset(w);
            const ArgandByteView v = argand_expression_evaluate(rule->guard, m->store, NULL, scene_host(s), w) ? (ArgandByteView){0} :
                                 argand_json_writer_view(w);
            if (v.count == 4 && !memcmp(v.data, "true", 4)) rule->truth = true;
            else if (v.count == 5 && !memcmp(v.data, "false", 5)) rule->truth = false;
            else r = scene_fail(s, "style rule", "Appearance guard rejected");
        } else rule->truth = rule->when ? argand_condition_evaluate(rule->when, m->store, NULL) : true;
    }
    s->eval = saved;
    argand_json_writer_destroy(w);
    return r;
}

static int tristate(const ArgandSceneArg states, const char *name)
{
    const ArgandSceneArg a = argand_scene_member(states, name);
    return argand_scene_present(a) ? argand_scene_bool(a) : -1;
}

static ArgandResult op_style_rule(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    Model *m = model_of(c);
    const ArgandAllocator *alloc = argand_allocator_arg(&s->allocator);
    const int id = (int)argand_scene_integer(argand_scene_get(a, "id"));
    int slot = s->restore_slot;
    if (slot < 0) {
        for (uint32_t i = 0; i < s->options.style_rules; i++) if (m->styles[i].used && m->styles[i].id == id) { slot = (int)i; break; }
        if (slot < 0) for (uint32_t i = 0; i < s->options.style_rules; i++) if (!m->styles[i].used) { slot = (int)i; break; }
    }
    if (slot < 0) return fail(c, NULL, "Style rule capacity reached");
    StyleRule r;
    memset(&r, 0, sizeof r);
    r.used = true;
    r.id = id;
    r.priority = (int)argand_scene_integer(argand_scene_get(a, "priority"));
    r.enabled = !argand_scene_present(argand_scene_get(a, "enabled")) || argand_scene_bool(argand_scene_get(a, "enabled"));
    const ArgandSceneArg selector = argand_scene_get(a, "selector");
    const ArgandByteView op = argand_scene_text(argand_scene_member(selector, "op")), element = argand_scene_text(argand_scene_member(selector, "id")),
                     role = argand_scene_text(argand_scene_member(selector, "role"));
    if (!op.count || op.count >= sizeof r.op || element.count >= c->scene->options.id_bytes || role.count >= sizeof r.role)
        return fail(c, "selector", "Invalid selector op, identity or role");
    memcpy(r.op, op.data, op.count);
    memcpy(r.role, role.data, role.count);
    const ArgandSceneArg states = argand_scene_member(selector, "states");
    r.selected = tristate(states, "selected");
    r.checked = tristate(states, "checked");
    r.focused = tristate(states, "focused");
    r.hovered = tristate(states, "hovered");
    r.pressed = tristate(states, "pressed");
    const ArgandJson *sj;
    uint32_t st;
    const ArgandJsonToken *style = token_of(a, "style", &sj, &st);
    if (!style || style->type != ARGAND_JSON_OBJECT || !style->count) return fail(c, "style", "Nonempty supported appearance object required");
    for (uint32_t key = argand_json_first(sj, st); key != ARGAND_JSON_NONE; key = argand_json_after(sj, st, key)) {
        char name[96], where[160];
        argand_json_string(sj, key, name, sizeof name, NULL);
        snprintf(where, sizeof where, "%s.style.%s", c->at, name);
        bool numeric;
        if (scene_check_field(s, m, r.op, name, NULL, 0, where, &numeric)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const uint32_t value = key + 1, path = argand_json_field(sj, value, "path");
        if (argand_json_token(sj, value)->type == ARGAND_JSON_OBJECT && path != ARGAND_JSON_NONE) {
            static const char *const keys[] = {"inputMin", "inputMax", "outputMin", "outputMax"};
            double v[4];
            const uint32_t found = scene_store_find_token(m->store, sj, path);
            if (!numeric || argand_json_token(sj, value)->count != 5 || found == ARGAND_JSON_NONE || argand_store_kind(m->store, found) != ARGAND_DATA_NUMBER)
                return scene_fail(s, where, "Mapped style needs a number field and a number value");
            for (int k = 0; k < 4; k++) {
                const ArgandJsonToken *t = argand_json_token(sj, argand_json_field(sj, value, keys[k]));
                if (!t || t->type != ARGAND_JSON_NUMBER || !(t->number >= -1e6 && t->number <= 1e6)) return scene_fail(s, where, "Invalid mapping");
                v[k] = t->number;
            }
            if (v[0] >= v[1]) return scene_fail(s, where, "inputMin must be below inputMax");
        } else if (scene_check_field(s, m, r.op, name, sj, value, where, NULL)) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const ArgandJson *wj = NULL, *gj = NULL;
    uint32_t wt = 0, gt = 0;
    const bool when = token_of(a, "when", &wj, &wt) != NULL, guard = token_of(a, "whenExpression", &gj, &gt) != NULL;
    if (when && guard) return fail(c, NULL, "Choose condition tree OR typed appearance guard");
    if (when && argand_condition_compile(alloc, m->store, wj, wt, &r.when)) return fail(c, "when", "Invalid appearance condition tree");
    if (guard && (scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, gj, gt, &r.guard) ||
                  argand_expression_uses_intent(r.guard))) {
        scene_style_clear(&r);
        return fail(c, "whenExpression", "Invalid typed appearance guard; event payloads require trigger routing");
    }
    r.truth = !when && !guard;
    ArgandJsonWriter *w;
    ArgandResult result = argand_json_writer_create(alloc, 0, &w);
    if (!result) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op");
        argand_json_write_text(w, "style-rule");
        for (uint32_t key = argand_json_first(a->json, a->object); key != ARGAND_JSON_NONE; key = argand_json_after(a->json, a->object, key)) {
            char name[96];
            argand_json_string(a->json, key, name, sizeof name, NULL);
            argand_json_write_key(w, name);
            argand_json_write_raw(w, argand_json_span(a->json, key + 1));
        }
        argand_json_write_end(w);
        result = argand_json_parse(alloc, argand_json_writer_view(w), NULL, &r.command, NULL);
        argand_json_writer_destroy(w);
    }
    if (!result) result = argand_json_parse(alloc, argand_json_span(sj, st), NULL, &r.style, NULL);
    /* A style rule's members are the C library's, as its documents are (scene_style_clear). */
    if (!result && element.count) {
        if (!(r.element = (char *)malloc(element.count + 1))) result = ARGAND_RESULT_ALLOCATION_FAILED;
        else { memcpy(r.element, element.data, element.count); r.element[element.count] = 0; }
    }
    if (result) { scene_style_clear(&r); return result; }
    scene_style_clear(&m->styles[slot]);
    m->styles[slot] = r;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_remove_style(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const int id = (int)argand_scene_integer(argand_scene_get(a, "id"));
    for (uint32_t i = 0; i < c->scene->options.style_rules; i++)
        if (c->model->styles[i].used && c->model->styles[i].id == id) { scene_style_clear(&c->model->styles[i]); return ARGAND_RESULT_OK; }
    return fail(c, "id", "Style rule not found or invalid removal");
}

void scene_write_styles(ArgandScene *s, const Model *m, ArgandJsonWriter *w, bool snapshot)
{
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < s->options.style_rules; i++) {
        const StyleRule *r = &m->styles[i];
        if (!r->used) continue;
        argand_json_write_begin(w, '{');
        if (snapshot) {
            argand_json_write_key(w, "slot"); argand_json_write_integer(w, i);
            argand_json_write_key(w, "command"); argand_json_write_raw(w, argand_json_text(r->command));
            argand_json_write_key(w, "truth"); argand_json_write_bool(w, r->truth);
        } else {
            argand_json_write_key(w, "id"); argand_json_write_integer(w, r->id);
            argand_json_write_key(w, "priority"); argand_json_write_integer(w, r->priority);
            argand_json_write_key(w, "enabled"); argand_json_write_bool(w, r->enabled);
            argand_json_write_key(w, "guard"); argand_json_write_bool(w, r->truth);
            argand_json_write_key(w, "conditionNodes"); argand_json_write_integer(w, r->guard ? 1 : (int64_t)argand_condition_nodes(r->when));
            if (r->guard) { argand_json_write_key(w, "guardExpressionNodes"); argand_json_write_integer(w, (int64_t)argand_expression_nodes(r->guard)); }
        }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
}

/* ---- trigger snapshots ---- */

void scene_trigger_snapshot(const Trigger *t, ArgandJsonWriter *w)
{
    argand_json_write_key(w, "command");
    argand_json_write_raw(w, argand_json_text(t->command));
    argand_json_write_key(w, "lastTruth"); argand_json_write_bool(w, t->last_truth);
    argand_json_write_key(w, "pending"); argand_json_write_bool(w, t->pending);
    argand_json_write_key(w, "pendingTruth"); argand_json_write_bool(w, t->pending_truth);
    argand_json_write_key(w, "hasFired"); argand_json_write_bool(w, t->has_fired);
    argand_json_write_key(w, "pendingUs"); argand_json_write_integer(w, (int64_t)t->pending_us);
    argand_json_write_key(w, "lastFireUs"); argand_json_write_integer(w, (int64_t)t->last_fire_us);
    argand_json_write_key(w, "pendingIntent"); argand_json_write_integer(w, (int64_t)t->pending_intent);
    argand_json_write_key(w, "lastIntent"); argand_json_write_integer(w, (int64_t)t->last_intent);
    argand_json_write_key(w, "fireCount"); argand_json_write_integer(w, (int64_t)t->fire_count);
    argand_json_write_key(w, "conditions");
    argand_json_write_begin(w, '[');
    bool states[ARGAND_CONDITION_NODES];
    const size_t n = argand_condition_state(t->condition, states, ARGAND_CONDITION_NODES);
    for (size_t i = 0; i < n && i < ARGAND_CONDITION_NODES; i++) argand_json_write_bool(w, states[i]);
    argand_json_write_end(w);
}

static bool flag(const ArgandJson *j, uint32_t at, const char *name, bool *out)
{
    const ArgandJsonToken *t = argand_json_token(j, argand_json_field(j, at, name));
    if (!t || (t->type != ARGAND_JSON_TRUE && t->type != ARGAND_JSON_FALSE)) return false;
    *out = t->type == ARGAND_JSON_TRUE;
    return true;
}

static bool count(const ArgandJson *j, uint32_t at, const char *name, double max, uint64_t *out)
{
    const ArgandJsonToken *t = argand_json_token(j, argand_json_field(j, at, name));
    if (!t || t->type != ARGAND_JSON_NUMBER || t->number < 0 || t->number > max || t->number != (double)(uint64_t)t->number) return false;
    *out = (uint64_t)t->number;
    return true;
}

ArgandResult scene_trigger_restore(ArgandScene *s, Model *m, const ArgandJson *j, uint32_t record)
{
    uint64_t slot, pending_us, last_fire, pending_intent, last_intent, fires;
    bool last, pending, pending_truth, fired;
    const uint32_t command = argand_json_field(j, record, "command"), conditions = argand_json_field(j, record, "conditions");
    if (!count(j, record, "slot", s->options.triggers - 1, &slot) || m->triggers[slot].used || command == ARGAND_JSON_NONE ||
        !argand_json_string_equal(j, argand_json_field(j, command, "op"), "trigger") ||
        !flag(j, record, "lastTruth", &last) || !flag(j, record, "pending", &pending) ||
        !flag(j, record, "pendingTruth", &pending_truth) || !flag(j, record, "hasFired", &fired) ||
        !count(j, record, "pendingUs", (double)m->time, &pending_us) || !count(j, record, "lastFireUs", (double)m->time, &last_fire) ||
        !count(j, record, "pendingIntent", LIMIT_EXACT, &pending_intent) || !count(j, record, "lastIntent", LIMIT_EXACT, &last_intent) ||
        !count(j, record, "fireCount", LIMIT_EXACT, &fires) || conditions == ARGAND_JSON_NONE ||
        argand_json_token(j, conditions)->type != ARGAND_JSON_ARRAY)
        return scene_fail(s, "$.triggers", "Invalid trigger record");
    for (uint32_t i = 0; i < s->options.triggers; i++) {
        const uint32_t id_at = argand_json_field(j, command, "id");
        if (m->triggers[i].used && id_at != ARGAND_JSON_NONE && (double)m->triggers[i].id == argand_json_token(j, id_at)->number)
            return scene_fail(s, "$.triggers", "Duplicate trigger id");
    }
    /* Re-register from the authored command into its slot, through the op. */
    s->restore_slot = (int)slot;
    const ArgandResult r = scene_run(s, m, j, command, "$.triggers", true);
    s->restore_slot = -1;
    if (r) return r;
    if (!m->triggers[slot].used) return scene_fail(s, "$.triggers", "Trigger op did not restore the rule");
    Trigger *t = &m->triggers[slot];
    bool states[ARGAND_CONDITION_NODES];
    size_t n = 0;
    for (uint32_t item = argand_json_first(j, conditions); item != ARGAND_JSON_NONE; item = argand_json_after(j, conditions, item)) {
        const ArgandJsonToken *b = argand_json_token(j, item);
        if (n >= ARGAND_CONDITION_NODES || (b->type != ARGAND_JSON_TRUE && b->type != ARGAND_JSON_FALSE)) return scene_fail(s, "$.triggers", "Invalid trigger record");
        states[n++] = b->type == ARGAND_JSON_TRUE;
    }
    if (argand_condition_restore(t->condition, states, n) && (t->condition || n)) return scene_fail(s, "$.triggers", "Invalid trigger record");
    t->last_truth = last;
    t->pending = pending;
    t->pending_truth = pending_truth;
    t->has_fired = fired;
    t->pending_us = pending_us;
    t->last_fire_us = last_fire;
    t->pending_intent = pending_intent;
    t->last_intent = last_intent;
    t->fire_count = fires;
    return ARGAND_RESULT_OK;
}

void scene_write_triggers(ArgandScene *s, const Model *m, ArgandJsonWriter *w)
{
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < s->options.triggers; i++) {
        const Trigger *t = &m->triggers[i];
        if (!t->used) continue;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "id"); argand_json_write_integer(w, t->id);
        argand_json_write_key(w, "conditionNodes"); argand_json_write_integer(w, t->guard ? 1 : (int64_t)argand_condition_nodes(t->condition));
        argand_json_write_key(w, "truth"); argand_json_write_bool(w, t->last_truth);
        argand_json_write_key(w, "pending"); argand_json_write_bool(w, t->pending);
        argand_json_write_key(w, "fireCount"); argand_json_write_integer(w, (int64_t)t->fire_count);
        argand_json_write_key(w, "lastFireUs"); argand_json_write_integer(w, (int64_t)t->last_fire_us);
        argand_json_write_key(w, "event"); argand_json_write_text(w, t->event ? t->event : "");
        argand_json_write_key(w, "lastIntent"); argand_json_write_integer(w, (int64_t)t->last_intent);
        argand_json_write_key(w, "pendingIntent"); argand_json_write_integer(w, (int64_t)t->pending_intent);
        argand_json_write_key(w, "valueSource");
        argand_json_write_text(w, t->formula || t->data ? "expression" : t->from_intent ? "intentValue" : "constant");
        argand_json_write_key(w, "expressionNodes");
        argand_json_write_integer(w, (int64_t)(argand_expression_nodes(t->formula) + argand_expression_nodes(t->data)));
        if (t->guard) { argand_json_write_key(w, "guardExpressionNodes"); argand_json_write_integer(w, (int64_t)argand_expression_nodes(t->guard)); }
        argand_json_write_key(w, "commands"); argand_json_write_integer(w, t->commands ? (int64_t)argand_json_token(t->commands, 0)->count : 0);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
}

/* ---- vocabulary ---- */

#define F(name_, type_, flags_, lo, hi, choices_, help_) {.name = name_, .type = type_, .flags = flags_, .minimum = lo, .maximum = hi, .choices = choices_, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
enum { R = ARGAND_SCENE_REQUIRED, B = ARGAND_SCENE_BOUNDED };

static const ArgandSceneField define_fields[] = {
    F("path", ARGAND_SCENE_PATH, R, 0, 0, NULL, "Absolute value identity beginning with /, as long as the scene's store allows (1023 bytes when it says nothing); unique."),
    F("value", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Initial value. A number within +-1e12 (0 when absent); other kinds require one of their type."),
    F("type", ARGAND_SCENE_CHOICE, 0, 0, 0, "number boolean string json", "Value kind; inferred from value when absent, number without one."),
    F("readonly", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Reject set and trigger writes."),
    F("binding", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "{\"element\":id,\"field\":name}: writes of the value set that element field."),
};
static const ArgandSceneField set_fields[] = {
    F("path", ARGAND_SCENE_PATH, R, 0, 0, NULL, "An existing, writable value."),
    F("value", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "A literal of the value's kind."),
    F("expression", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Numeric formula, or data expression, evaluated once now. In a rule's commands it may read the event."),
    F("intentId", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, "A retained event the expression may read."),
};
static const ArgandSceneField bind_fields[] = {
    F("path", ARGAND_SCENE_PATH, R, 0, 0, NULL, "An existing value."),
    F("binding", ARGAND_SCENE_JSON, R, 0, 0, NULL, "{\"element\":id,\"field\":name} or null to unbind."),
};
static const ArgandSceneField path_fields[] = {
    F("path", ARGAND_SCENE_PATH, R, 0, 0, NULL, "The value to remove; refused while referenced."),
};
static const ArgandSceneField trigger_fields[] = {
    F("id", ARGAND_SCENE_INTEGER, R | B, 1, 65535, NULL, "Stable rule identity; reauthoring replaces the rule in its slot."),
    F("source", ARGAND_SCENE_PATH, 0, 0, 0, NULL, "Scalar form: the number value compared with threshold."),
    F("target", ARGAND_SCENE_PATH, 0, 0, 0, NULL, "The value written when the rule fires. Required unless commands are given."),
    F("comparison", ARGAND_SCENE_CHOICE, 0, 0, 0, "above below equal", "Scalar form comparison (above when absent)."),
    F("threshold", ARGAND_SCENE_NUMBER, B, -1000000, 1000000, NULL, "Scalar form threshold."),
    F("hysteresis", ARGAND_SCENE_NUMBER, B, 0, 1000000, NULL, "Scalar form Schmitt band while true."),
    F("value", ARGAND_SCENE_NUMBER, B, -1000000, 1000000, NULL, "Constant operand of the action (0 when absent)."),
    F("valueFrom", ARGAND_SCENE_CHOICE, 0, 0, 0, "intentValue", "Take the operand from the triggering event's value."),
    F("expression", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Operand formula (numeric, else data); required for typed targets."),
    F("action", ARGAND_SCENE_CHOICE, 0, 0, 0, "set increment", "Write the operand, or add it (set when absent)."),
    F("debounceMs", ARGAND_SCENE_NUMBER, B, 0, 86400000, NULL, "Truth must hold this long before firing."),
    F("cooldownMs", ARGAND_SCENE_NUMBER, B, 0, 86400000, NULL, "Minimum time between firings."),
    F("when", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Condition tree instead of the scalar form."),
    F("whenExpression", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Boolean data expression instead of the scalar form."),
    F("edge", ARGAND_SCENE_CHOICE, 0, 0, 0, "rising falling change level", "When truth arms the rule (rising when absent)."),
    F("event", ARGAND_SCENE_STRING, 0, 0, 0, NULL, "Fire once per matching event path; requires rising. A key is /key/b, /key/B, /key/f3, /key/ctrl+s, /key/space."),
    F("whileTyping", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Fire also when the focused part takes the key itself. For a function key, or one held with ctrl, alt, super, hyper or meta."),
    {.name = "commands", .type = ARGAND_SCENE_COMMAND, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Commands run when the rule fires, after its write, without a nested tick.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 16, .property = 0},
};
static const ArgandSceneField id_fields[] = {
    F("id", ARGAND_SCENE_INTEGER, R | B, 1, 65535, NULL, "The rule identity."),
};
static const ArgandSceneField schedule_fields[] = {
    F("id", ARGAND_SCENE_INTEGER, R | B, 0, 65535, NULL, "Nonzero schedule identity, unique among pending ones."),
    F("atUs", ARGAND_SCENE_INTEGER, R | B, 0, LIMIT_EXACT, NULL, "Absolute scene time, not before now; runs at the first step at or after it."),
    F("command", ARGAND_SCENE_JSON, R, 0, 0, NULL, "One command object (batch allowed), validated against the current state now."),
};
static const ArgandSceneField cancel_fields[] = {
    F("id", ARGAND_SCENE_INTEGER, R | B, 0, 65535, NULL, "A pending schedule."),
};
static const ArgandSceneField batch_fields[] = {
    F("commands", ARGAND_SCENE_JSON, R, 0, 0, NULL, "At most 64 command objects, run with one value tick at the end."),
    F("unless", ARGAND_SCENE_STRING, 0, 0, 0, NULL, "An element id: nothing runs while the scene has that element."),
};
static const ArgandSceneField emit_fields[] = {
    F("event", ARGAND_SCENE_STRING, R, 0, 0, NULL, "Event path: /segment/... of A-Z a-z 0-9 _ - . , or a key as a rule names it (/key/ctrl+s)."),
    F("value", ARGAND_SCENE_NUMBER, B | ARGAND_SCENE_DYNAMIC, -1000000, 1000000, NULL, "Numeric value (0 when absent)."),
    F("payload", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Bounded JSON payload: 4095 bytes, 128 tokens, 8 levels."),
    F("expression", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "The payload worked out now, in place of payload. In a rule's commands it may read the event."),
};
static const ArgandSceneField ack_fields[] = {
    F("id", ARGAND_SCENE_NUMBER, R | B, 1, LIMIT_EXACT, NULL, "Delivered event to retire."),
};
static const ArgandSceneField state_fields[] = {
    F("selected", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Match the node's selected property."),
    F("checked", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Match the node's checked property."),
    F("focused", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Match tree focus."),
    F("hovered", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Match the element under the latest positioned pointer event."),
    F("pressed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Match the element a held pointer press went down on."),
};
static const ArgandSceneField selector_fields[] = {
    F("op", ARGAND_SCENE_STRING, R | B, 1, 95, NULL, "The element op the rule styles."),
    F("id", ARGAND_SCENE_STRING, 0, 0, 0, NULL, "One element."),
    F("role", ARGAND_SCENE_STRING, B, 0, 63, NULL, "Elements with this role."),
    {.name = "states", .type = ARGAND_SCENE_OBJECT, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Required states; absent ones match either.", .fields = state_fields, .field_count = 5, .min_items = 0, .max_items = 0, .property = 0},
};
static const ArgandSceneField style_rule_fields[] = {
    F("id", ARGAND_SCENE_INTEGER, R | B, 1, 65535, NULL, "Stable rule identity; reauthoring replaces it in its slot."),
    {.name = "selector", .type = ARGAND_SCENE_OBJECT, .flags = R, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Which elements the rule styles.", .fields = selector_fields, .field_count = 4, .min_items = 0, .max_items = 0, .property = 0},
    F("style", ARGAND_SCENE_JSON, R, 0, 0, NULL,
      "Field values: a literal of the field's type, or {path,inputMin,inputMax,outputMin,outputMax} mapping a number value."),
    F("priority", ARGAND_SCENE_INTEGER, B, -32768, 32767, NULL, "Higher wins per field; later slots win ties."),
    F("enabled", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "Active (true when absent)."),
    F("when", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Condition tree guard."),
    F("whenExpression", ARGAND_SCENE_JSON, 0, 0, 0, NULL, "Boolean data expression guard."),
};
static const ArgandSceneField remove_fields[] = {
    F("id", ARGAND_SCENE_ELEMENT, R, 0, 0, NULL, "Element to remove with its descendants. In a rule's commands, one that is gone already changes nothing."),
};
static const ArgandSceneField focus_fields[] = {
    F("id", ARGAND_SCENE_ELEMENT, R, 0, 0, NULL, "Element to focus at the next render. In a rule's commands, one that is gone changes nothing."),
};
static const ArgandSceneField look_fields[] = {
    F("glyphs", ARGAND_SCENE_CHOICE, 0, 0, 0, "as-drawn cell half-block quadrant sextant octant wedge braille finest shapes glow shades shapes-sextants",
      "What every picture is drawn with: 3D views, simulations, plots, big digits, layers, skies and shades. Text and borders stay. Absent is as-drawn."),
    F("colors", ARGAND_SCENE_STRING, 0, 0, 0, NULL, "The palette to show the scene in: a page palette by name, or a shipped palette by id. Absent is the colors it was made in."),
    F("made", ARGAND_SCENE_STRING, 0, 0, 0, NULL, "The palette the scene was made in, whose roles take the colors of the same roles in `colors`."),
};
static const ArgandSceneField remove_resource_fields[] = {
    F("id", ARGAND_SCENE_STRING, R, 0, 0, NULL, "Resource to remove; no element or resource may still name it."),
};

ArgandResult scene_register_values(ArgandScene *s)
{
    const ArgandSceneOp ops[] = {
        {.name = "define", .help = "Create a typed value.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = define_fields, .field_count = 5, .check = NULL, .apply = op_define, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "set", .help = "Write a value and run one value tick.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = set_fields, .field_count = 4, .check = NULL, .apply = op_set, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "bind", .help = "Bind a value to an element field, or unbind.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = bind_fields, .field_count = 2, .check = NULL, .apply = op_bind, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "remove-value", .help = "Remove an unreferenced value.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = path_fields, .field_count = 1, .check = NULL, .apply = op_remove_value, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "trigger", .help = "Register a rule that writes a value or runs commands when its condition holds.", .kind = ARGAND_SCENE_OP_COMMAND,
         .fields = trigger_fields, .field_count = sizeof trigger_fields / sizeof *trigger_fields, .check = NULL, .apply = op_trigger, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "remove-trigger", .help = "Remove a rule.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = id_fields, .field_count = 1, .check = NULL, .apply = op_remove_trigger, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "schedule", .help = "Run one command at a future time.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = schedule_fields, .field_count = 3, .check = NULL, .apply = op_schedule, .user = NULL,
         .flags = ARGAND_SCENE_OP_TOP_LEVEL, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "cancel-schedule", .help = "Cancel a pending command.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = cancel_fields, .field_count = 1, .check = NULL, .apply = op_cancel, .user = NULL,
         .flags = ARGAND_SCENE_OP_TOP_LEVEL, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "batch", .help = "Run commands with one deferred value tick.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = batch_fields, .field_count = 2, .check = NULL, .apply = op_batch, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "emit-intent", .help = "Deliver a host event to event rules, then run one value tick.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = emit_fields, .field_count = 4,
         .check = NULL, .apply = op_emit, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "ack-intent", .help = "Retire a delivered event.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = ack_fields, .field_count = 1, .check = NULL, .apply = op_ack, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "style-rule", .help = "Override element fields while a guard holds, by selector and priority.", .kind = ARGAND_SCENE_OP_COMMAND,
         .fields = style_rule_fields, .field_count = 7, .check = NULL, .apply = op_style_rule, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "remove-style-rule", .help = "Remove a style rule.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = id_fields, .field_count = 1, .check = NULL, .apply = op_remove_style, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "remove", .help = "Remove an element and its descendants.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = remove_fields, .field_count = 1, .check = NULL, .apply = op_remove, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "focus", .help = "Move focus to an element at the next render.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = focus_fields, .field_count = 1, .check = NULL, .apply = op_focus, .user = NULL, .flags = 0,
         .realizes = "argand_tree_set_focus", .save = NULL, .load = NULL, .collect = NULL},
        {.name = "look", .help = "Show the whole scene in one glyph style and in the colors of another palette. Each look replaces the one before.", .kind = ARGAND_SCENE_OP_COMMAND,
         .fields = look_fields, .field_count = sizeof look_fields / sizeof *look_fields, .check = NULL, .apply = op_look, .user = NULL, .flags = 0,
         .realizes = "argand_tree_set_glyph_style", .save = NULL, .load = NULL, .collect = NULL},
#define INPUT_OP(name_, help_, fields_, apply_, user_) {.name = name_, .help = help_, .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields_, .field_count = sizeof fields_ / sizeof *fields_, .check = NULL, .apply = apply_, .user = user_, .flags = ARGAND_SCENE_OP_TOP_LEVEL, .realizes = "argand_scene_dispatch", .save = NULL, .load = NULL, .collect = NULL}
        INPUT_OP("pointer", "Pointer input, routed through the last rendered frame once the transaction commits.", pointer_fields, op_pointer, NULL),
        INPUT_OP("wheel", "Wheel input at a cell.", wheel_fields, op_wheel, NULL),
        INPUT_OP("key", "A key press, repeat or release, with the text it produces.", key_input_fields, op_key, NULL),
        INPUT_OP("text", "Typed text for the focused element.", text_input_fields, op_text, NULL),
        INPUT_OP("paste", "Pasted text for the focused element.", text_input_fields, op_text, (void *)1),
        INPUT_OP("time", "Advance the scene clock to a time, as argand_scene_advance does.", time_fields, op_time, NULL),
        {.name = "remove-resource", .help = "Remove a resource no element or resource names.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = remove_resource_fields, .field_count = 1,
         .check = NULL, .apply = op_remove_resource, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "reset", .help = "Return to a full initial scene: no elements, values, rules, schedules, events or resources, time zero, a new tree.",
         .kind = ARGAND_SCENE_OP_COMMAND, .fields = NULL, .field_count = 0, .check = NULL, .apply = op_reset, .user = NULL, .flags = ARGAND_SCENE_OP_TOP_LEVEL, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
    };
    for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
        const ArgandResult r = argand_scene_register(s, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
