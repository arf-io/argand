/* A program of several screens (docs/PROJECTS.md): one frame in its order, the events, and how one screen
 * goes to another. scene_project_read.c reads the document, scene_project_data.c keeps what the screens share,
 * scene_project_source.c takes what a source sent, scene_project_mock.c makes that up when it is asked to, and
 * scene_project_script.c plays an events file. */
#include "scene_project_internal.h"

#include "component_internal.h"

#include <argand/clipboard.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { ASKED_SCREEN, ASKED_RULES, ASKED_HOST };
static const ArgandByteView nothing = {0};

/* ---- small ---- */

ArgandResult scene_project_fail(ArgandSceneProject *p, ArgandResult r, const char *where, const char *why)
{
    snprintf(p->error, sizeof p->error, "%s: %s", where, why && *why ? why : "It could not be done");
    return r;
}
void scene_project_note(ArgandSceneProject *p, const char *where, const char *why) { if (!p->error[0]) (void)scene_project_fail(p, ARGAND_RESULT_OK, where, why); }

char *scene_project_copy(const ArgandSceneProject *p, ArgandByteView text) { return argand_heap_strndup(&p->allocator, text.data ? text.data : "", text.count); }

int scene_project_find_screen(const ArgandSceneProject *p, const char *id)
{
    for (size_t i = 0; i < p->screen_count; i++) if (!strcmp(p->screens[i].id, id)) return (int)i;
    return -1;
}
int scene_project_find_field(const ArgandSceneProject *p, const char *id)
{
    for (size_t i = 0; i < p->field_count; i++) if (!strcmp(p->fields[i].id, id)) return (int)i;
    return -1;
}
int scene_project_find_source(const ArgandSceneProject *p, const char *id)
{
    for (size_t i = 0; i < p->source_count; i++) if (!strcmp(p->sources[i].id, id)) return (int)i;
    return -1;
}

/* ---- the scenes ---- */

static ArgandResult make_scene(ArgandSceneProject *p, const char *screen, ArgandScene **out)
{
    ArgandSceneOptions options = p->options.scene;
    if (!options.values) options.values = 1024;
    /* A screen's own rules, and room beside them for those of the shared data. */
    if (!options.triggers) options.triggers = PROJECT_RULES + 32;
    ArgandScene *s = NULL;
    const char *where = screen ? screen : "$.shared";
    ArgandResult r = argand_scene_create(argand_allocator_arg(&p->allocator), &options, &s);
    if (r) return scene_project_fail(p, r, where, "Its scene cannot be made with these options");
    s->played = true;
    r = argand_scene_register_stock(s);
    if (r) (void)scene_project_fail(p, r, where, s->error);
    else if (p->options.prepare && (r = p->options.prepare(p->options.context, s, screen))) (void)scene_project_fail(p, r, where, s->error[0] ? s->error : "The program could not prepare it");
    if (r) argand_scene_destroy(s);
    else *out = s;
    return r;
}

/* The live data of a screen, fresh: a screen that starts anew has its walks start anew. */
static ArgandResult make_feeds(ArgandSceneProject *p, const Screen *screen, ArgandSceneFeeds **out)
{
    if (!screen->live) return ARGAND_RESULT_OK;
    size_t bad;
    const ArgandResult r = scene_feeds_read(argand_allocator_arg(&p->allocator), (ArgandByteView){screen->live, strlen(screen->live)}, &p->wall, out, &bad);
    char where[PROJECT_ID + 32];
    if (bad == SIZE_MAX) snprintf(where, sizeof where, "%s", screen->id);
    else snprintf(where, sizeof where, "%s.live[%zu]", screen->id, bad);
    if (r) (void)scene_project_fail(p, r, where, r == ARGAND_RESULT_ALLOCATION_FAILED ? "There is no memory for its live data" : "It is no entry of live data");
    return r;
}

ArgandResult scene_project_store_make(ArgandSceneProject *p) { return make_scene(p, NULL, &p->store); }

static ArgandResult define(ArgandSceneProject *p, const Screen *screen, ArgandScene *scene, const char *where)
{
    ArgandJsonWriter *w = NULL;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&p->allocator), 0, &w);
    if (!r) r = scene_project_define(p, screen, w);
    if (r) (void)scene_project_fail(p, r, where, "There is no memory for its values");
    else if (argand_json_writer_view(w).count > 2 && (r = argand_scene_command(scene, argand_json_writer_view(w)))) (void)scene_project_fail(p, r, where, scene->error);
    argand_json_writer_destroy(w);
    return r;
}

ArgandResult scene_project_store_begin(ArgandSceneProject *p)
{
    ArgandResult r = define(p, NULL, p->store, "$.shared");
    for (size_t i = 0; i < p->source_count; i++) p->sources[i].changed = false;
    if (!r) r = scene_project_work_out(p);
    p->starting = p->waits = true;
    return r ? r : scene_project_store_put(p);
}
ArgandResult scene_project_store_start(ArgandSceneProject *p)
{
    p->starting = p->waits = true;
    const ArgandResult r = scene_project_store_put(p);
    p->starting = false;
    return r;
}

ArgandResult scene_project_build(ArgandSceneProject *p, Screen *screen)
{
    ArgandScene *scene = NULL;
    ArgandResult r = make_scene(p, screen->id, &scene);
    if (r) return r;
    r = define(p, screen, scene, screen->id);
    if (!r && strcmp(screen->commands, "[]") && (r = argand_scene_command(scene, (ArgandByteView){screen->commands, strlen(screen->commands)}))) (void)scene_project_fail(p, r, screen->id, scene->error);
    for (size_t i = 0; i < screen->show_count && !r; i++) {
        if (scene_element(scene->model, screen->shows[i].part)) continue;
        char why[320];
        snprintf(why, sizeof why, "No part %s is there to show %s", screen->shows[i].part, p->fields[screen->shows[i].field].id);
        r = scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, screen->id, why);
    }
    ArgandSceneFeeds *feeds = NULL;
    if (!r) r = make_feeds(p, screen, &feeds);
    if (!r && (p->cell.columns || p->cell.rows)) r = argand_tree_set_cell_pixels(scene->tree, p->cell);
    if (r) { argand_scene_feeds_destroy(feeds); argand_scene_destroy(scene); return r; }
    argand_scene_feeds_destroy(screen->feeds);
    screen->feeds = feeds;
    if (p->shown_screen == screen - p->screens) p->shown_screen = PROJECT_ANY;
    argand_scene_destroy(screen->scene);
    screen->scene = scene;
    screen->clock = 0;
    screen->commits = 0;
    screen->visited = false;
    for (size_t i = 0; i < screen->use_count; i++) {
        argand_heap_free(&p->allocator, screen->uses[i].had);
        screen->uses[i].had = NULL;
        screen->uses[i].turn = 0;
    }
    for (size_t i = 0; i < screen->show_count; i++) screen->shows[i].turn = 0;
    return ARGAND_RESULT_OK;
}

/* ---- what is said to the host ---- */

static void said_free(ArgandSceneProject *p, Said *s)
{
    argand_heap_free(&p->allocator, s->name);
    argand_heap_free(&p->allocator, s->payload);
    memset(s, 0, sizeof *s);
}

static ArgandResult say(ArgandSceneProject *p, int screen, const char *name, double value, ArgandByteView payload)
{
    Said s = {.name = scene_project_copy(p, (ArgandByteView){name, strlen(name)}), .payload = payload.count ? scene_project_copy(p, payload) : NULL, .screen = screen, .value = value, .at = p->now};
    if (!s.name || (payload.count && !s.payload)) { said_free(p, &s); return ARGAND_RESULT_ALLOCATION_FAILED; }
    if (p->said_count == p->options.events) {
        said_free(p, &p->said[p->said_first]);
        p->said_first = (p->said_first + 1) % p->options.events;
        p->said_count--;
        p->dropped++;
    }
    p->said[(p->said_first + p->said_count++) % p->options.events] = s;
    return ARGAND_RESULT_OK;
}

/* {"one": a, "two": b} */
static ArgandResult say_two(ArgandSceneProject *p, const char *name, const char *one, const char *a, const char *two, const char *b)
{
    ArgandJsonWriter *w = p->out;
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, one);
    argand_json_write_text(w, a);
    argand_json_write_key(w, two);
    argand_json_write_text(w, b);
    argand_json_write_end(w);
    const ArgandResult r = argand_json_writer_status(w);
    return r ? r : say(p, PROJECT_NONE, name, 0, argand_json_writer_view(w));
}

static ArgandResult refuse(ArgandSceneProject *p, const char *asked, const char *why)
{
    scene_project_note(p, asked, why);
    return say_two(p, "/project/refused", "asked", asked, "why", why);
}

/* ---- events ---- */

ArgandResult scene_project_give(ArgandSceneProject *p, const char *name, double value, ArgandByteView payload)
{
    if (p->given_count == PROJECT_GIVEN) return scene_project_fail(p, ARGAND_RESULT_WRONG_PHASE, name, "4096 events wait already");
    if (p->given_count == p->given_capacity) {
        const size_t room = p->given_capacity ? p->given_capacity * 2 : 16;
        Given *more = argand_heap_resize(&p->allocator, p->given, room * sizeof *more);
        if (!more) return ARGAND_RESULT_ALLOCATION_FAILED;
        p->given = more;
        p->given_capacity = room;
    }
    Given g = {scene_project_copy(p, (ArgandByteView){name, strlen(name)}), payload.count ? scene_project_copy(p, payload) : NULL, value};
    if (!g.name || (payload.count && !g.payload)) {
        argand_heap_free(&p->allocator, g.name);
        argand_heap_free(&p->allocator, g.payload);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    p->given[p->given_count++] = g;
    return ARGAND_RESULT_OK;
}

static void given_clear(ArgandSceneProject *p)
{
    for (size_t i = 0; i < p->given_count; i++) {
        argand_heap_free(&p->allocator, p->given[i].name);
        argand_heap_free(&p->allocator, p->given[i].payload);
    }
    p->given_count = 0;
}

/* The first one asked for by each is kept, and the others hear why not. */
static ArgandResult ask(ArgandSceneProject *p, int who, const char *name)
{
    if (p->asked[who][0]) return refuse(p, name, "Another move came first");
    snprintf(p->asked[who], sizeof p->asked[who], "%s", name);
    return ARGAND_RESULT_OK;
}

static ArgandResult ask_from(ArgandSceneProject *p, int who, const Told *t)
{
    char name[PROJECT_ID];
    ArgandJson *j = NULL;
    ArgandResult r = argand_json_parse(argand_allocator_arg(&p->allocator), (ArgandByteView){t->payload ? t->payload : "null", t->payload ? strlen(t->payload) : 4}, NULL, &j, NULL);
    const bool named = !r && argand_json_token(j, 0)->type == ARGAND_JSON_STRING && !argand_json_string(j, 0, name, sizeof name, NULL) && name[0];
    argand_json_destroy(j);
    if (r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
    return named ? ask(p, who, name) : refuse(p, "", "The payload is the id of a move or a screen, or back");
}

/* What a scene told goes to the host; a move it asks for is noted, and what a screen told goes on to the rules for any
 * screen, but for keys, which they get from the player, and timers, of which they have their own. */
static ArgandResult collect(ArgandSceneProject *p, int screen, const char *but)
{
    ArgandScene *scene = screen < 0 ? p->store : p->screens[screen].scene;
    ArgandResult r = ARGAND_RESULT_OK;
    p->dropped += scene->told.dropped;
    scene->told.dropped = 0;
    for (Told *t; !r && (t = scene_told_take(scene)); scene_told_free(scene, t)) {
        const ArgandByteView payload = t->payload ? (ArgandByteView){t->payload, strlen(t->payload)} : nothing;
        if (!strcmp(t->event, SCENE_GO)) { r = ask_from(p, screen < 0 ? ASKED_RULES : ASKED_SCREEN, t); continue; }
        if (!but || strcmp(but, t->event)) r = say(p, screen, t->event, t->value, payload);
        const SceneGiven given = {t->event, t->value, payload};
        if (!r && screen >= 0 && strncmp(t->event, "/key/", 5) && strncmp(t->event, "/timer/", 7)) r = scene_project_events(p, p->store, &given, 1);
    }
    return r;
}

/* ---- the way from one screen to another ---- */

static void settle(ArgandSceneProject *p)
{
    argand_frame_destroy(p->held);
    argand_frame_destroy(p->canvas);
    p->held = p->canvas = NULL;
    p->moving = p->falling = false;
    p->drawn = -1;
    if (p->shown_screen == PROJECT_NONE) p->shown_screen = PROJECT_ANY;
}

/* How far it is, from 0 to 1; one that falls goes from 1 to 0. */
static double share(const ArgandSceneProject *p)
{
    const double gone = (double)(p->now - p->since) / (double)p->look.length, at = p->falling ? p->from - gone : p->from + gone;
    return at < 0 ? 0 : at > 1 ? 1 : at;
}
static bool arrived(const ArgandSceneProject *p) { return p->falling ? share(p) <= 0 : share(p) >= 1; }

static ArgandResult hold(ArgandSceneProject *p, ArgandFrame **out)
{
    const ArgandFrame *frame;
    const ArgandResult r = argand_scene_render(p->screens[p->screen].scene, p->size, &frame);
    return r ? r : argand_frame_copy(argand_allocator_arg(&p->allocator), frame, out);
}

/* A button that is still held on the screen that is left is let go of there. */
static void let_go(ArgandSceneProject *p)
{
    if (!p->pressed) return;
    p->astray |= p->pressed;
    p->pressed = 0;
    Screen *screen = &p->screens[p->screen];
    const ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_CANCEL, .at = screen->clock, .data.pointer_cancel = {p->pointer, ARGAND_CANCEL_HOST}};
    ArgandDispatchResult out;
    (void)argand_scene_dispatch(screen->scene, &event, nothing, NULL, &out);
}

/* The screen comes into view: it hears from where, so that a rule can begin something for each visit. */
static ArgandResult arrive(ArgandSceneProject *p, Screen *screen, const char *from)
{
    char payload[PROJECT_ID + 2];
    const int n = snprintf(payload, sizeof payload, "\"%s\"", from ? from : "");
    const SceneGiven here = {"/project/arrived", 0, {payload, (size_t)n}};
    return scene_project_screen_put(p, screen, true, &here, 1);
}

typedef struct Going { int to, move; bool back, falling, anew; ArgandMoveLook look; double from; } Going;

/* What was asked for, or why it cannot be. */
static const char *find_way(const ArgandSceneProject *p, const char *name, Going *g)
{
    *g = (Going){.to = scene_project_find_screen(p, name), .move = PROJECT_NONE};
    int anew = -1;
    const Move *m = NULL;
    g->back = !strcmp(name, "back");
    for (size_t i = 0; i < p->move_count && g->to < 0 && !g->back; i++) {
        if (strcmp(p->moves[i].id, name)) continue;
        m = &p->moves[i];
        if (m->from != PROJECT_ANY && m->from != p->screen) return "It starts from another screen";
        g->move = (int)i;
        g->to = m->to;
        g->look = m->look;
        g->back = m->to == PROJECT_NONE;
        anew = m->anew;
    }
    if (g->back) {
        if (!p->back_count) return "There is no screen to go back to";
        const Step *last = &p->back[p->back_count - 1];
        g->to = last->screen;
        g->move = last->move;
        const Way *way = last->move < 0 ? NULL : &p->moves[last->move].back;
        if (!g->look.length && way) {
            g->falling = way->reversed;
            g->look = way->reversed ? p->moves[last->move].look : way->look;
        }
    } else if (g->to < 0) return "No move and no screen has this id";
    g->anew = anew < 0 ? p->screens[g->to].anew : anew;
    return g->to == p->screen && !g->anew ? "It is the screen in view" : NULL;
}

/* What is remembered of the way here. */
static void remember(ArgandSceneProject *p, const Going *g, int from)
{
    if (g->back) { p->back_count--; return; }
    if (g->to == from) return;
    for (size_t i = 0; i < p->back_count; i++) if (p->back[i].screen == g->to) { p->back_count = i; return; }
    if (g->to == p->opens) { p->back_count = 0; return; }
    if (p->back_count == PROJECT_BACK) memmove(p->back, p->back + 1, --p->back_count * sizeof *p->back);
    p->back[p->back_count++] = (Step){from, g->move};
}

static ArgandResult go(ArgandSceneProject *p, const char *name)
{
    Going g;
    const char *why = find_way(p, name, &g);
    if (why) return refuse(p, name, why);
    const int from = p->screen;
    Screen *to = &p->screens[g.to];
    /* Asked back on the way out: from where it is. */
    g.from = g.falling ? 1 : 0;
    if (p->moving && !p->falling && g.falling && p->by == g.move) g.from = share(p);
    const bool slowly = g.look.length && p->motion == ARGAND_MOTION_FULL && (!g.falling || g.from > 0);
    ArgandFrame *held = NULL;
    let_go(p);
    ArgandResult r = slowly ? hold(p, &held) : ARGAND_RESULT_OK;
    if (!r && g.anew && to->visited) r = scene_project_build(p, to);
    if (!r) r = arrive(p, to, p->screens[from].id);
    if (!r) r = argand_scene_advance(to->scene, to->clock, p->motion);
    if (r) {
        argand_frame_destroy(held);
        if (r == ARGAND_RESULT_ALLOCATION_FAILED) return r;
        char reason[SCENE_ERROR_BYTES];
        snprintf(reason, sizeof reason, "%s", p->error[0] ? p->error : to->scene->error[0] ? to->scene->error : "The screen could not be shown");
        return refuse(p, name, reason);
    }
    settle(p);
    remember(p, &g, from);
    p->screen = g.to;
    to->visited = true;
    p->held = held;
    p->moving = slowly;
    p->falling = g.falling;
    p->by = g.back && !g.falling ? PROJECT_NONE : g.move;
    p->look = g.look;
    p->from = g.from;
    p->since = p->now;
    return say_two(p, "/project/moved", "from", p->screens[from].id, "to", to->id);
}

/* The screen's own comes first, then that of the rules for any screen, then the host's. */
static ArgandResult go_where_asked(ArgandSceneProject *p)
{
    char asked[3][PROJECT_ID];
    memcpy(asked, p->asked, sizeof asked);
    memset(p->asked, 0, sizeof p->asked);
    bool made = false;
    ArgandResult r = ARGAND_RESULT_OK;
    for (int who = 0; who < 3 && !r; who++) {
        if (!asked[who][0]) continue;
        r = made ? refuse(p, asked[who], "Another move came first") : go(p, asked[who]);
        made = true;
    }
    return r;
}

/* ---- the calls ---- */

ArgandResult argand_scene_project_create(const ArgandAllocator *allocator, ArgandByteView document, const ArgandSceneProjectOptions *options,
                                         ArgandSceneProject **out, char *why, size_t capacity)
{
    if (why && capacity) why[0] = 0;
    ArgandAllocator own;
    if (!out || (!document.data && document.count) || !argand_allocator_get(allocator, &own)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSceneProject *p = argand_heap_zalloc(&own, sizeof *p);
    if (!p) return ARGAND_RESULT_ALLOCATION_FAILED;
    p->allocator = own;
    if (options) p->options = *options;
    if (!p->options.events) p->options.events = 256;
    p->shown_screen = PROJECT_ANY;
    p->drawn = -1;
    ArgandResult r = p->options.events > 1u << 20 ? scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "options", "At most 1048576 events can wait") : ARGAND_RESULT_OK;
    if (!r) {
        p->fields = argand_heap_zalloc(&own, PROJECT_FIELDS * sizeof *p->fields);
        p->moves = argand_heap_zalloc(&own, PROJECT_MOVES * sizeof *p->moves);
        p->said = argand_heap_zalloc(&own, p->options.events * sizeof *p->said);
        r = p->fields && p->moves && p->said ? argand_json_writer_create(allocator, 0, &p->out) : ARGAND_RESULT_ALLOCATION_FAILED;
        if (!r) r = argand_json_writer_create(allocator, 0, &p->value);
        if (r) (void)scene_project_fail(p, r, "$", "There is no memory for it");
    }
    if (!r) r = scene_project_read(p, document);
    if (!r) {
        p->screen = p->opens;
        p->screens[p->opens].visited = true;
        if ((r = arrive(p, &p->screens[p->opens], NULL)) && !p->error[0]) (void)scene_project_fail(p, r, p->screens[p->opens].id, p->screens[p->opens].scene->error);
    }
    if (!r) { p->error[0] = 0; *out = p; return ARGAND_RESULT_OK; }
    if (why && capacity) snprintf(why, capacity, "%s", p->error);
    argand_scene_project_destroy(p);
    return r;
}

void argand_scene_project_destroy(ArgandSceneProject *p)
{
    if (!p) return;
    settle(p);
    given_clear(p);
    scene_project_script_clear(p);
    argand_heap_free(&p->allocator, p->given);
    for (size_t i = 0; i < p->said_count; i++) said_free(p, &p->said[(p->said_first + i) % p->options.events]);
    argand_heap_free(&p->allocator, p->said);
    said_free(p, &p->told);
    for (size_t i = 0; i < p->screen_count; i++) {
        Screen *s = &p->screens[i];
        argand_scene_feeds_destroy(s->feeds);
        argand_scene_destroy(s->scene);
        argand_heap_free(&p->allocator, s->commands);
        argand_heap_free(&p->allocator, s->live);
        for (size_t k = 0; k < s->use_count; k++) argand_heap_free(&p->allocator, s->uses[k].had);
        argand_heap_free(&p->allocator, s->uses);
        for (size_t k = 0; k < s->show_count; k++) { argand_heap_free(&p->allocator, s->shows[k].part); argand_heap_free(&p->allocator, s->shows[k].into); }
        argand_heap_free(&p->allocator, s->shows);
    }
    argand_scene_destroy(p->store);
    for (size_t i = 0; i < p->field_count; i++) scene_project_field_clear(p, &p->fields[i]);
    argand_heap_free(&p->allocator, p->fields);
    argand_heap_free(&p->allocator, p->moves);
    for (size_t i = 0; i < p->source_count; i++) scene_project_source_clear(p, &p->sources[i]);
    argand_json_writer_destroy(p->out);
    argand_json_writer_destroy(p->value);
    const ArgandAllocator allocator = p->allocator;
    argand_heap_free(&allocator, p);
}

const char *argand_scene_project_error(const ArgandSceneProject *p) { return p ? p->error : ""; }

ArgandResult argand_scene_project_set(ArgandSceneProject *p, const char *name, ArgandByteView json)
{
    if (!p || !name || (!json.data && json.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    const int at = scene_project_find_field(p, name);
    if (at < 0) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, name, "No shared field has this id");
    Field *f = &p->fields[at];
    if (f->by != BY_PROGRAM) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, name, "The program does not set this field");
    const ArgandJsonLimits limits = {.bytes = PROJECT_TABLE * 2, .tokens = 65536};
    ArgandJson *j = NULL;
    ArgandJsonError error = {0};
    ArgandResult r = argand_json_parse(argand_allocator_arg(&p->allocator), json, &limits, &j, &error);
    if (r) return scene_project_fail(p, r, name, error.message);
    char *next = NULL;
    const char *why = NULL;
    const bool missing = argand_json_token(j, 0)->type == ARGAND_JSON_NULL;
    if (!missing) r = scene_project_value(p, f, j, 0, false, &next, &why);
    argand_json_destroy(j);
    if (r) return scene_project_fail(p, r, name, why);
    if (p->mock_on && f->mock.covers) {
        /* Mock data has the word now; a value that is missing leaves the last one. */
        if (next) { argand_heap_free(&p->allocator, f->mock.under); f->mock.under = next; }
        f->mock.under_known = !missing;
        return ARGAND_RESULT_OK;
    }
    argand_heap_free(&p->allocator, f->next);
    f->next = next;
    f->next_known = !missing;
    p->waits = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_project_raise(ArgandSceneProject *p, const char *event, double value, ArgandByteView payload)
{
    if (!p || !event || (!payload.data && payload.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    if (!scene_event_path(event)) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "event", "It is no path of an event, such as /app/order-in");
    if (!strncmp(event, "/project/", 9)) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, event, "These are the player's own; a move is asked for with argand_scene_project_go");
    if (!isfinite(value) || fabs(value) > ARGAND_DATA_NUMBER_LIMIT) return scene_project_fail(p, ARGAND_RESULT_OUT_OF_RANGE, event, "The number is beyond 1e12");
    if (payload.count) {
        const ArgandJsonLimits limits = {.bytes = ARGAND_DATA_PAYLOAD_BYTES, .tokens = ARGAND_DATA_PAYLOAD_TOKENS, .depth = ARGAND_DATA_PAYLOAD_DEPTH};
        ArgandJson *j = NULL;
        ArgandJsonError error = {0};
        const ArgandResult r = argand_json_parse(argand_allocator_arg(&p->allocator), payload, &limits, &j, &error);
        argand_json_destroy(j);
        if (r) return scene_project_fail(p, r, event, error.message);
    }
    return scene_project_give(p, event, value, payload);
}

ArgandResult argand_scene_project_go(ArgandSceneProject *p, const char *name)
{
    if (!p || !name) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    bool known = !strcmp(name, "back") || scene_project_find_screen(p, name) >= 0;
    for (size_t i = 0; i < p->move_count && !known; i++) known = !strcmp(p->moves[i].id, name);
    return known ? ask(p, ASKED_HOST, name) : scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, name, "No move and no screen has this id");
}

ArgandResult argand_scene_project_dispatch(ArgandSceneProject *p, const ArgandEvent *event, ArgandByteView key_text, const ArgandDispatchPolicy *policy, ArgandDispatchResult *out)
{
    if (!p || !event || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    const bool buttons = event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_MOVE || event->kind == ARGAND_EVENT_POINTER_UP;
    ArgandEvent own;
    if (buttons || (p->moving && event->kind == ARGAND_EVENT_WHEEL)) {
        const ArgandResult valid = argand_event_validate(event);
        if (valid) return scene_project_fail(p, valid, "input", "It is no valid event");
        bool swallowed = p->moving;     /* What is under the pointer is not where it seems. */
        if (p->moving && event->kind == ARGAND_EVENT_POINTER_DOWN) {
            settle(p);
            p->pointer = event->data.pointer.id;
            p->astray = event->data.pointer.pressed;
        } else if (buttons && p->astray && event->data.pointer.id == p->pointer) {
            /* The screen hears nothing of a button whose press it did not get. */
            if (event->kind == ARGAND_EVENT_POINTER_UP && event->data.pointer.button & p->astray) swallowed = true;
            /* (A second press of it says that its release got lost.) */
            p->astray &= event->data.pointer.pressed & ~(event->kind == ARGAND_EVENT_POINTER_DOWN ? event->data.pointer.button : 0);
            own = *event;
            own.data.pointer.pressed &= ~p->astray;
            event = &own;
        }
        if (swallowed) {
            *out = (ArgandDispatchResult){.consumed = true};
            return ARGAND_RESULT_OK;
        }
    }
    ArgandScene *scene = p->screens[p->screen].scene;
    ArgandDispatchResult routed = {0};
    scene->key_path[0] = 0;
    ArgandResult r = argand_scene_dispatch(scene, event, key_text, policy, &routed);
    if ((event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_UP) && !r) { p->pressed = event->data.pointer.pressed; p->pointer = event->data.pointer.id; }
    else if (event->kind == ARGAND_EVENT_POINTER_CANCEL || event->kind == ARGAND_EVENT_HOST_CANCEL) p->pressed = p->astray = 0;
    if (r) (void)scene_project_fail(p, r, p->screens[p->screen].id, scene->error[0] ? scene->error : "The input was refused");
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && !r) {
        /* Of what is there, what can take the keys has them from now on. */
        ArgandNodeId hit = {0};
        if (!argand_tree_hit(scene->tree, event->data.pointer.position, &hit) && hit.tree) (void)argand_tree_set_focus(scene->tree, hit);
    }
    char key[sizeof scene->key_path];
    memcpy(key, scene->key_path, sizeof key);
    const bool listened = key[0] && scene_listens(scene, key), taken = scene->key_taken;
    const bool input = event->kind != ARGAND_EVENT_RESIZE && event->kind != ARGAND_EVENT_HOST_CANCEL && event->kind != ARGAND_EVENT_POINTER_CANCEL;
    const ArgandResult told = collect(p, p->screen, NULL);
    if (r || told) return r ? r : told;
    bool used = false;
    r = scene_hear(p->store, key[0] ? key : NULL, taken, input, &used);
    if (r && r != ARGAND_RESULT_ALLOCATION_FAILED) {
        /* A rule for any screen that is refused takes nothing from the screen. */
        scene_project_note(p, "$.rules", p->store->error);
        r = ARGAND_RESULT_OK;
    }
    routed.consumed |= used;
    *out = routed;
    return r ? r : collect(p, PROJECT_NONE, listened ? key : NULL);
}

bool argand_scene_project_take_pressed_key(ArgandSceneProject *p, ArgandKeyInput *key, ArgandByteView *text)
{
    /* (The press may have brought another screen, so it is not always the one in view.) */
    for (size_t i = 0; p && key && i < p->screen_count; i++)
        if (argand_tree_take_pressed_key(p->screens[i].scene->tree, key, text)) return true;
    return false;
}

ArgandResult argand_scene_project_set_finger_size(ArgandSceneProject *p, ArgandCellSize cells)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < p->screen_count; i++) {
        const ArgandResult r = argand_tree_set_finger_size(p->screens[i].scene->tree, cells);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}

/* A scene that fails keeps what it had; the others go on, and the call says so at the end. */
static ArgandResult step(ArgandSceneProject *p, ArgandScene *scene, const char *where, ArgandTimeUs to)
{
    const ArgandResult r = argand_scene_advance(scene, to, p->motion);
    if (scene->error[0]) scene_project_note(p, where, scene->error);
    return r;
}

/* The live data that is due on a screen. What it shows of the time is the project's, however long the screen was away. */
static ArgandResult run_live(ArgandSceneProject *p, Screen *screen)
{
    if (!screen->feeds) return ARGAND_RESULT_OK;
    scene_feeds_clock(screen->feeds, &p->wall, p->now - screen->clock);
    const ArgandResult r = argand_scene_feeds_run(screen->feeds, screen->scene, screen->clock);
    if (r) scene_project_note(p, screen->id, argand_scene_feeds_error(screen->feeds));
    return r;
}

ArgandResult argand_scene_project_advance(ArgandSceneProject *p, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    if (!p || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED)) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    if (now < p->now) return scene_project_fail(p, ARGAND_RESULT_OUT_OF_RANGE, "time", "It does not go back");
    if (now > SCENE_LAST_US) return scene_project_fail(p, ARGAND_RESULT_OUT_OF_RANGE, "time", "It ends after 285 years");
    /* Before the first frame there is nothing a key or a press could go to. */
    ArgandResult failed = p->begun ? scene_project_script_run(p, now) : ARGAND_RESULT_OK;
    if (failed == ARGAND_RESULT_ALLOCATION_FAILED) return failed;
    p->begun = true;
    Screen *screen = &p->screens[p->screen];
    screen->clock += now - p->now;
    p->now = now;
    p->motion = motion;
    if (p->moving && (motion == ARGAND_MOTION_REDUCED || arrived(p))) settle(p);

    /* What the host handed over, and what input changed since. */
    ArgandResult r = scene_project_mock_run(p);
    if (!r) r = scene_project_sources_age(p);
    if (!r) r = scene_project_screen_take(p, screen);
    if (!r) r = scene_project_store_read(p);
    if (!r) r = scene_project_store_put(p);
    if (!r && p->given_count) {
        SceneGiven *given = argand_heap_alloc(&p->allocator, p->given_count * sizeof *given);
        if (!given) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < p->given_count; i++) given[i] = (SceneGiven){p->given[i].name, p->given[i].value, p->given[i].payload ? (ArgandByteView){p->given[i].payload, strlen(p->given[i].payload)} : nothing};
        r = scene_project_screen_put(p, screen, false, given, p->given_count);
        if (!r) r = scene_project_events(p, p->store, given, p->given_count);
        argand_heap_free(&p->allocator, given);
        if (!r) given_clear(p);
    } else if (!r) r = scene_project_screen_put(p, screen, false, NULL, 0);
    if (r) return p->error[0] ? r : scene_project_fail(p, r, screen->id, "There is no memory for it");

    r = run_live(p, screen);
    if (!failed) failed = r;
    r = step(p, screen->scene, screen->id, screen->clock);
    if (!failed) failed = r;
    if ((r = collect(p, p->screen, NULL))) return r;
    r = step(p, p->store, "$.rules", now);
    if (!failed) failed = r;
    r = scene_project_screen_take(p, screen);
    if (!r) r = scene_project_store_read(p);
    if (!r) r = scene_project_store_put(p);
    if (!r) r = collect(p, PROJECT_NONE, NULL);
    if (!r) r = go_where_asked(p);
    if (!r && &p->screens[p->screen] != screen) {
        /* The screen that came is whole in the frame it comes in. */
        const ArgandResult live = run_live(p, &p->screens[p->screen]);
        if (!failed) failed = live;
    }
    return r ? r : failed;
}

ArgandResult argand_scene_project_set_clock(ArgandSceneProject *p, int64_t wall_seconds, int32_t utc_offset_seconds)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    /* The years 0 to 9999, and a day to either side. */
    if (wall_seconds < -62167219200 || wall_seconds > 253402300799 || utc_offset_seconds < -86400 || utc_offset_seconds > 86400)
        return scene_project_fail(p, ARGAND_RESULT_OUT_OF_RANGE, "clock", "It is a time of the years 0 to 9999, at most a day from UTC");
    p->wall = (ArgandSceneFeedOptions){wall_seconds, utc_offset_seconds};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_project_set_cell_pixels(ArgandSceneProject *p, ArgandCellSize pixels)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    for (size_t i = 0; i < p->screen_count; i++) {
        const ArgandResult r = argand_tree_set_cell_pixels(p->screens[i].scene->tree, pixels);
        if (r) return scene_project_fail(p, r, "cell", "A cell cannot have this many pixels");
    }
    p->cell = pixels;
    return ARGAND_RESULT_OK;
}

ArgandByteView argand_scene_project_copied(const ArgandSceneProject *p) { return p ? argand_tree_copied(p->screens[p->screen].scene->tree) : nothing; }

ArgandTimeUs argand_scene_project_time(const ArgandSceneProject *p) { return p ? p->now : 0; }

/* The screen that came lies on the one that left, or that one on it. */
static ArgandResult draw_way(ArgandSceneProject *p, const ArgandFrame *live, double at)
{
    const ArgandAllocator *allocator = argand_allocator_arg(&p->allocator);
    ArgandFrame *canvas;
    const bool whole = p->falling && at >= 1;
    ArgandResult r = argand_frame_copy(allocator, p->falling && !whole ? live : p->held, &canvas);
    if (r) return r;
    ArgandSurfaceView view;
    r = argand_surface_root(canvas, &view);
    const double eased = at * at * (3 - 2 * at);
    if (!r && !whole && at > 0) r = argand_move_draw(&p->allocator, &p->look, eased, p->falling ? p->held : live, (ArgandCellRect){{0, 0}, p->size}, &view, (ArgandOwnerToken){0});
    if (r) { argand_frame_destroy(canvas); return r; }
    argand_frame_destroy(p->canvas);
    p->canvas = canvas;
    p->drawn = at;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_project_render(ArgandSceneProject *p, const ArgandFrame **out, uint64_t *generation)
{
    if (!p || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    Screen *screen = &p->screens[p->screen];
    const ArgandFrame *live;
    ArgandDamageView damage;
    ArgandResult r = argand_scene_render(screen->scene, p->size, &live);
    if (!r) r = argand_tree_damage(screen->scene->tree, &damage);
    if (r) return scene_project_fail(p, r, screen->id, screen->scene->error);
    const bool nothing_new = damage.generation == p->shown_damage || (damage.generation == p->shown_damage + 1 && damage.reason == ARGAND_DAMAGE_PARTIAL && !damage.count);
    const bool on_way = p->moving && !arrived(p);
    bool changed = !nothing_new || p->shown_screen != (on_way ? PROJECT_NONE : p->screen);
    if (on_way && (changed || share(p) != p->drawn)) {
        if ((r = draw_way(p, live, share(p)))) return scene_project_fail(p, r, screen->id, "The transition could not be drawn");
        changed = true;
    }
    p->shown_screen = on_way ? PROJECT_NONE : p->screen;
    p->shown_damage = damage.generation;
    if (changed) p->generation++;
    *out = on_way ? p->canvas : live;
    if (generation) *generation = p->generation;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_project_next_event(ArgandSceneProject *p, ArgandSceneProjectEvent *out, bool *present)
{
    if (!p || !out || !present) return ARGAND_RESULT_INVALID_ARGUMENT;
    memset(out, 0, sizeof *out);
    said_free(p, &p->told);
    if (!(*present = p->said_count > 0)) return ARGAND_RESULT_OK;
    p->told = p->said[p->said_first];
    memset(&p->said[p->said_first], 0, sizeof p->told);
    p->said_first = (p->said_first + 1) % p->options.events;
    p->said_count--;
    const Said *s = &p->told;
    const char *id = s->screen < 0 ? "" : p->screens[s->screen].id;
    *out = (ArgandSceneProjectEvent){.name = {s->name, strlen(s->name)}, .screen = {id, strlen(id)}, .payload = s->payload ? (ArgandByteView){s->payload, strlen(s->payload)} : nothing,
                                     .value = s->value, .at = s->at, .dropped = p->dropped};
    p->dropped = 0;
    return ARGAND_RESULT_OK;
}

ArgandCellSize argand_scene_project_size(const ArgandSceneProject *p) { return p ? p->size : (ArgandCellSize){0, 0}; }
const char *argand_scene_project_screen(const ArgandSceneProject *p) { return p ? p->screens[p->screen].id : ""; }
bool argand_scene_project_moving(const ArgandSceneProject *p) { return p && p->moving && !arrived(p); }
size_t argand_scene_project_screen_count(const ArgandSceneProject *p) { return p ? p->screen_count : 0; }
const char *argand_scene_project_screen_id(const ArgandSceneProject *p, size_t index) { return p && index < p->screen_count ? p->screens[index].id : NULL; }
ArgandScene *argand_scene_project_scene(ArgandSceneProject *p, const char *screen)
{
    if (!p || !screen) return p ? p->store : NULL;
    const int at = scene_project_find_screen(p, screen);
    return at < 0 ? NULL : p->screens[at].scene;
}
