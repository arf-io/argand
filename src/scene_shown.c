/* Parts that are shown and hidden without being removed: by a condition
 * (shownWhen) and by the commands hide and show (docs/SCENE.md, "Showing and
 * hiding"). A part stands only where both allow it. It comes and goes at once or
 * by one of the stock window transitions (enter and leave), which the tree draws. */
#include "scene_fields.h"
#include "scene_internal.h"

#include "component_internal.h"
#include "expression_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t arg_at(const Element *e, const char *name) { return argand_json_field(e->args, 0, name); }

/* ---- coming and going ---- */

/* The fields were checked: what is there is right. */
void scene_look_read(const ArgandJson *j, uint32_t object, ArgandMoveLook *look)
{
    memset(look, 0, sizeof *look);
    const ArgandJsonToken *o = argand_json_token(j, object), *t;
    if (!o || o->type != ARGAND_JSON_OBJECT) return;
    char name[64];
    size_t index = 0;
    if (!argand_json_string(j, argand_json_field(j, object, "transition"), name, sizeof name, NULL)) (void)argand_window_transition_find(name, &index);
    look->transition = (uint32_t)index;
#define NUMBER(field, otherwise) ((t = argand_json_token(j, argand_json_field(j, object, field))) ? t->number : (otherwise))
#define SETS(field, member, bit) do { look->member = NUMBER(field, 0); if (t) look->set |= bit; } while (0)
    look->length = (ArgandTimeUs)NUMBER("durationUs", 400000);
    look->seed = (uint32_t)NUMBER("seed", 2030);
    look->folds = (uint32_t)NUMBER("folds", 0);
    SETS("overshoot", overshoot, ARGAND_WINDOW_TRANSITION_SET_OVERSHOOT);
    SETS("bend", bend, ARGAND_WINDOW_TRANSITION_SET_BEND);
    SETS("scatter", scatter, ARGAND_WINDOW_TRANSITION_SET_SCATTER);
    SETS("anchorX", anchor_x, ARGAND_WINDOW_TRANSITION_SET_ANCHOR_X);
    SETS("anchorY", anchor_y, ARGAND_WINDOW_TRANSITION_SET_ANCHOR_Y);
#undef SETS
#undef NUMBER
    if (argand_json_string_equal(j, argand_json_field(j, object, "geometry"), "source")) look->geometry = ARGAND_WINDOW_GEOMETRY_SOURCE;
    static const char *const shapes[] = {"rectangle", "rounded", "ellipse", "hexagon", "diamond", "capsule", "ticket", "squircle", "petal", "wave"};
    for (uint8_t i = 1; i < sizeof shapes / sizeof *shapes; i++)
        if (argand_json_string_equal(j, argand_json_field(j, object, "shape"), shapes[i])) look->shape = i;
}

static const ArgandMoveLook *look_of(const Element *e) { return e->by_leave && !e->leave_reversed ? &e->leave : &e->enter; }
static ArgandNodeMove move_of(const Element *e)
{
    return (ArgandNodeMove){.look = *look_of(e), .since = e->move_since, .from = e->move_from, .coming = e->stands};
}
/* When it has arrived. */
static uint64_t arrives(const Element *e)
{
    const double left = e->stands ? 1 - e->move_from : e->move_from;
    return e->move_since + (uint64_t)ceil(left * (double)look_of(e)->length);
}

/* The part goes where it is allowed to be: from the first on it stands where it stands, and afterwards it comes and goes. One
 * that is told otherwise on the way turns round and goes back from where it is. */
static void turn(const ArgandScene *s, const Model *m, Element *e)
{
    if (e->shown_when && !e->answered) return;
    const bool there = e->answer && !e->told_hidden;
    if (!e->stood || (s->arriving && there != e->stands)) {
        e->stood = true;
        e->stands = there;
        e->moving = false;
    }
    if (there != e->stands) {
        if (e->moving) {
            const ArgandNodeMove move = move_of(e);
            e->move_from = argand_move_way(&move, m->time);
        } else {
            e->by_leave = !there;
            e->move_from = there ? 0 : 1;
            e->moving = true;
        }
        e->move_since = m->time;
        e->stands = there;
    }
    if (e->moving && (s->motion == ARGAND_MOTION_REDUCED || !look_of(e)->length || m->time >= arrives(e))) e->moving = false;
}

/* ---- the condition ---- */

ArgandResult scene_shown_read(ArgandScene *s, const Model *m, Element *e, const char *at)
{
    argand_expression_destroy(e->shown_when);
    e->shown_when = NULL;
    char where[SCENE_ERROR_BYTES];
    const uint32_t when = arg_at(e, "shownWhen"), after = arg_at(e, "shownAfterUs"), space = arg_at(e, "hiddenSpace");
    const ArgandJsonToken *w = argand_json_token(e->args, when), *a = argand_json_token(e->args, after), *h = argand_json_token(e->args, space);
    if ((a && a->type != ARGAND_JSON_NUMBER) || (h && h->type != ARGAND_JSON_STRING)) {
        snprintf(where, sizeof where, "%s.%s", at, a && a->type != ARGAND_JSON_NUMBER ? "shownAfterUs" : "hiddenSpace");
        return scene_fail(s, where, "This is said once, not by an expression");
    }
    e->shown_after = a ? (uint64_t)a->number : 0;
    e->hidden_closes = h && argand_json_string_equal(e->args, space, "close");
    const uint32_t leave = arg_at(e, "leave");
    e->leave_reversed = argand_json_token(e->args, leave) && argand_json_string_equal(e->args, leave, "reversed");
    scene_look_read(e->args, arg_at(e, "enter"), &e->enter);
    scene_look_read(e->args, leave, &e->leave);
    if (e->leave_reversed && !e->enter.length) {
        snprintf(where, sizeof where, "%s.leave", at);
        return scene_fail(s, where, "Reversed needs an enter to go back on");
    }
    if (w && w->type == ARGAND_JSON_OBJECT) {
        const ArgandResult r = scene_expression_compile(s, m->store, ARGAND_EXPRESSION_DATA, e->args, argand_json_field(e->args, when, "expression"), &e->shown_when);
        if (!r) return ARGAND_RESULT_OK;
        snprintf(where, sizeof where, "%s.shownWhen", at);
        return r == ARGAND_RESULT_ALLOCATION_FAILED ? r : scene_fail(s, where, "Invalid expression");
    }
    /* A plain yes or no holds at once. */
    e->answer = !w || w->type != ARGAND_JSON_FALSE;
    e->answered = true;
    e->waits = false;
    return ARGAND_RESULT_OK;
}

/* What the condition says now: 1 or 0, -1 when that is neither, -2 when it cannot be worked out. s->eval is the model. */
static int asked(ArgandScene *s, const Model *m, const Element *e, ArgandJsonWriter *w)
{
    argand_json_writer_reset(w);
    if (argand_expression_evaluate(e->shown_when, m->store, NULL, scene_host(s), w)) return -2;
    const ArgandByteView v = argand_json_writer_view(w);
    if (v.count == 4 && !memcmp(v.data, "true", 4)) return 1;
    return v.count == 5 && !memcmp(v.data, "false", 5) ? 0 : -1;
}

/* The answer has to hold for so long before the part follows it; one that comes and goes meanwhile starts again. */
static void follow(const Model *m, Element *e, bool said)
{
    if (said == e->answer) { e->waits = false; return; }
    if (!e->waits) { e->waits = true; e->waits_since = m->time; }
    if (m->time - e->waits_since < e->shown_after) return;
    e->answer = said;
    e->waits = false;
}

/* The first answer holds at once, and so does what a scene starts from. */
static void hear(const ArgandScene *s, const Model *m, Element *e, bool said)
{
    if (e->answered && !s->arriving) { follow(m, e, said); return; }
    e->answer = said;
    e->answered = true;
    e->waits = false;
}

uint64_t scene_shown_next(const Model *m)
{
    uint64_t next = UINT64_MAX;
    for (size_t i = 0; i < m->element_count; i++) {
        const Element *e = m->elements[i];
        if (argand_expression_moves(e->shown_when)) return m->time;
        if (e->waits && e->waits_since + e->shown_after < next) next = e->waits_since + e->shown_after;
        if (e->moving && arrives(e) < next) next = arrives(e);
    }
    return next;
}

/* The conditions of the parts, a step at a time, so that a part comes at the same step however the time is cut. What one
 * of them says that is no answer is told when the steps are done. */
ArgandResult scene_shown_step(ArgandScene *s, Model *m)
{
    ArgandJsonWriter *w = NULL;
    Model *saved = s->eval;
    s->eval = m;
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < m->element_count; i++) {
        Element *e = m->elements[i];
        if (e->shown_when) {
            if (!w && (r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) break;
            const int said = asked(s, m, e, w);
            if (said >= 0) hear(s, m, e, said);
        }
        turn(s, m, e);
    }
    const uint64_t next = scene_shown_next(m);
    if (next < s->next_change) s->next_change = next;
    s->eval = saved;
    argand_json_writer_destroy(w);
    return r;
}

ArgandResult scene_shown_apply(ArgandScene *s, const Model *m)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < m->element_count; i++) {
        const Element *e = m->elements[i];
        if (!argand_node_live(s->tree, e->node)) continue;
        /* One that goes keeps its place until it is gone. */
        (void)argand_tree_set_shown(s->tree, e->node, e->stands || e->moving || !e->stood, e->hidden_closes);
        const ArgandNodeMove move = e->moving ? move_of(e) : (ArgandNodeMove){0};
        const ArgandResult moved = argand_tree_set_move(s->tree, e->node, e->moving ? &move : NULL);
        if (!r) r = moved;
    }
    return r;
}

ArgandResult scene_shown_settle(ArgandScene *s, Model *m)
{
    ArgandJsonWriter *w = NULL;
    Model *saved = s->eval;
    s->eval = m;
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < m->element_count && !r; i++) {
        Element *e = m->elements[i];
        if (!e->shown_when) { turn(s, m, e); continue; }
        if (!w && (r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) break;
        const int said = asked(s, m, e, w);
        if (said < 0) {
            char where[SCENE_ERROR_BYTES];
            snprintf(where, sizeof where, "element %s.shownWhen", e->id);
            r = scene_fail(s, where, said == -1 ? "The answer has to be yes or no (true or false)" :
                                              "The condition cannot be worked out: a part, a field or a property it names is not there");
            break;
        }
        if (!e->answered || !s->by_steps) hear(s, m, e, said);
        turn(s, m, e);
    }
    s->eval = saved;
    argand_json_writer_destroy(w);
    return r ? r : scene_shown_apply(s, m);
}

bool scene_shown_asks(const Element *e) { return e->shown_when || e->moving; }

/* ---- in a report and in a snapshot ---- */

void scene_shown_write(const Element *e, bool snapshot, ArgandJsonWriter *w)
{
    if (!snapshot) {
        if (!e->shown_when && e->answer && !e->told_hidden) return;
        argand_json_write_key(w, "shown");
        argand_json_write_bool(w, e->answer && !e->told_hidden);
        return;
    }
    if (e->told_hidden) { argand_json_write_key(w, "toldHidden"); argand_json_write_bool(w, true); }
    if (e->moving) {
        argand_json_write_key(w, "moveBy");
        argand_json_write_text(w, e->by_leave ? "leave" : "enter");
        argand_json_write_key(w, "moveSinceUs");
        argand_json_write_integer(w, (int64_t)e->move_since);
        argand_json_write_key(w, "moveFrom");
        argand_json_write_number(w, e->move_from);
    }
    if (!e->shown_when) return;
    argand_json_write_key(w, "answer");
    argand_json_write_bool(w, e->answer);
    if (!e->waits) return;
    argand_json_write_key(w, "waitsSinceUs");
    argand_json_write_integer(w, (int64_t)e->waits_since);
}

static void stand(Element *e)
{
    e->stands = e->answer && !e->told_hidden;
    e->stood = true;
}

ArgandResult scene_shown_restore(const Model *m, Element *e, const ArgandJson *j, uint32_t record)
{
    const ArgandJsonToken *told = argand_json_token(j, argand_json_field(j, record, "toldHidden")),
                          *answer = argand_json_token(j, argand_json_field(j, record, "answer")),
                          *since = argand_json_token(j, argand_json_field(j, record, "waitsSinceUs"));
    if (told && told->type != ARGAND_JSON_TRUE) return ARGAND_RESULT_INVALID_ARGUMENT;
    e->told_hidden = told != NULL;
    if (!e->shown_when) stand(e);
    const uint32_t by_at = argand_json_field(j, record, "moveBy");
    const ArgandJsonToken *by = argand_json_token(j, by_at), *moved = argand_json_token(j, argand_json_field(j, record, "moveSinceUs")),
                          *from = argand_json_token(j, argand_json_field(j, record, "moveFrom"));
    if (by || moved || from) {
        if (!by || !moved || !from || moved->type != ARGAND_JSON_NUMBER || from->type != ARGAND_JSON_NUMBER ||
            !(moved->number >= 0 && moved->number <= (double)m->time) || !(from->number >= 0 && from->number <= 1) ||
            (!argand_json_string_equal(j, by_at, "enter") && !argand_json_string_equal(j, by_at, "leave")) || (e->shown_when && !answer))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        e->by_leave = argand_json_string_equal(j, by_at, "leave");
        e->move_since = (uint64_t)moved->number;
        e->move_from = from->number;
        e->moving = true;
        if (!look_of(e)->length) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (!answer) return since ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
    if (!e->shown_when || (answer->type != ARGAND_JSON_TRUE && answer->type != ARGAND_JSON_FALSE)) return ARGAND_RESULT_INVALID_ARGUMENT;
    e->answer = answer->type == ARGAND_JSON_TRUE;
    e->answered = true;
    stand(e);
    if (!since) return ARGAND_RESULT_OK;
    if (since->type != ARGAND_JSON_NUMBER || !(since->number >= 0 && since->number <= (double)m->time)) return ARGAND_RESULT_INVALID_ARGUMENT;
    e->waits = true;
    e->waits_since = (uint64_t)since->number;
    return ARGAND_RESULT_OK;
}

/* ---- commands ---- */

static Element *named(ArgandSceneContext *c, const ArgandSceneArgs *a)
{
    uint32_t at;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, "id"), &at);
    return j ? scene_element_at(c->model, j, at) : NULL;
}

static ArgandResult op_hide(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    Element *e = named(c, a);
    if (!e) return argand_scene_context_fail(c, "id", "Unknown element");
    e->told_hidden = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_show(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    Element *e = named(c, a);
    if (!e) return argand_scene_context_fail(c, "id", "Unknown element");
    e->told_hidden = false;
    if (!argand_scene_bool(argand_scene_get(a, "fromStart"))) return ARGAND_RESULT_OK;
    /* It comes again, also when it was there. */
    e->stands = e->moving = false;
    for (size_t i = 0; i < c->model->element_count; i++) {
        Element *in = c->model->elements[i];
        const Element *around = in;
        while (around && around != e) around = around->parent ? scene_element(c->model, around->parent) : NULL;
        if (!around) continue;
        in->fresh = true;
        in->authored_us = c->model->time;
        scene_memory_drop(c->scene, in);
    }
    /* A tree holds one root, and the old one stays until the change is accepted: everything in it is made in a new tree. */
    if (!e->parent) c->model->fresh_tree = c->model->restarted = true;
    return ARGAND_RESULT_OK;
}

bool scene_shown_command(const ArgandSceneOp *op) { return op->apply == op_hide || op->apply == op_show; }

#define F(name_, type_, flags_, help_) {.name = name_, .type = type_, .flags = flags_, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
static const ArgandSceneField hide_fields[] = {
    F("id", ARGAND_SCENE_ELEMENT, ARGAND_SCENE_REQUIRED, "Element to hide, with what is in it. In a rule's commands, one that is gone changes nothing."),
};
static const ArgandSceneField show_fields[] = {
    F("id", ARGAND_SCENE_ELEMENT, ARGAND_SCENE_REQUIRED, "Element to show again. In a rule's commands, one that is gone changes nothing."),
    F("fromStart", ARGAND_SCENE_BOOLEAN, 0, "Make it anew: what was typed, scrolled or chosen in it is gone and its motion begins now. Absent: it is as it was."),
};
#undef F

ArgandResult scene_register_shown(ArgandScene *s)
{
    const ArgandSceneOp ops[] = {
        {.name = "hide", .help = "Hide an element without removing it: it keeps its state, takes no input and asks for no frames, until show.",
         .kind = ARGAND_SCENE_OP_COMMAND, .fields = hide_fields, .field_count = 1, .check = NULL, .apply = op_hide, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
        {.name = "show", .help = "Undo hide. An element with shownWhen is shown when that allows it too.",
         .kind = ARGAND_SCENE_OP_COMMAND, .fields = show_fields, .field_count = 2, .check = NULL, .apply = op_show, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL},
    };
    for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
        const ArgandResult r = argand_scene_register(s, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
