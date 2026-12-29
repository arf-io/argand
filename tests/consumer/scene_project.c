/* A program of several screens played from one document (docs/PROJECTS.md): the shared data, the events, the moves and
 * what a source sent. Documents are written with ' for ". */
#include <argand/clipboard.h>
#include <argand/component.h>
#include <argand/frame.h>
#include <argand/json.h>
#include <argand/scene_project.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ArgandSceneProject *project;
static char why[512];

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene project consumer line %d: %s (%s) (%s)\n", __LINE__, #condition, project ? argand_scene_project_error(project) : "", why); \
    exit(EXIT_FAILURE); \
} } while (0)

/* ---- an allocator that counts, and can say no ---- */

static size_t living, asked_for, refuse_at;
static void *take_memory(void *context, size_t bytes, size_t alignment)
{
    (void)context;
    (void)alignment;
    if (++asked_for == refuse_at) return NULL;
    void *address = malloc(bytes);
    if (address) living++;
    return address;
}
static void give_memory(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)context;
    (void)bytes;
    (void)alignment;
    if (address) living--;
    free(address);
}
static const ArgandAllocator counted = {NULL, take_memory, give_memory};
static const ArgandAllocator *memory_from;  /* NULL, the stock one, or the one that counts. */

/* ---- short words for the calls ---- */

static ArgandByteView quoted(const char *text)
{
    static char out[4][65536];
    static int turn;
    char *to = out[turn = (turn + 1) % 4];
    size_t n = strlen(text);
    if (n >= sizeof out[0]) exit(EXIT_FAILURE);
    for (size_t i = 0; i <= n; i++) to[i] = text[i];
    for (size_t i = 0; i < n; i++) if (to[i] == '\'') to[i] = '"';
    return (ArgandByteView){to, n};
}

static ArgandTimeUs now;
static ArgandMotionPolicy motion = ARGAND_MOTION_FULL;
static const ArgandFrame *frame;
static uint64_t generation;

static ArgandResult create(const char *document)
{
    argand_scene_project_destroy(project);
    project = NULL;
    now = 0;
    motion = ARGAND_MOTION_FULL;
    return argand_scene_project_create(memory_from, quoted(document), NULL, &project, why, sizeof why);
}
static bool opened(const char *document) { return create(document) == ARGAND_RESULT_OK; }
static char noted[256];     /* What the last frame's advance said; drawing it empties the player's own. */
static bool advance(double seconds)
{
    now += (ArgandTimeUs)(seconds * 1e6 + 0.5);
    const bool done = argand_scene_project_advance(project, now, motion) == ARGAND_RESULT_OK;
    (void)snprintf(noted, sizeof noted, "%s", argand_scene_project_error(project));
    return done;
}
static bool drawn(void) { return argand_scene_project_render(project, &frame, &generation) == ARGAND_RESULT_OK; }
/* One frame of a program: a sixtieth of a second. */
static bool turn(void) { return advance(1.0 / 60) && drawn(); }
static bool set(const char *field, const char *json) { return argand_scene_project_set(project, field, quoted(json)) == ARGAND_RESULT_OK; }
static bool raise_(const char *event) { return argand_scene_project_raise(project, event, 0, (ArgandByteView){0}) == ARGAND_RESULT_OK; }
static bool go(const char *name) { return argand_scene_project_go(project, name) == ARGAND_RESULT_OK; }
static bool deliver(const char *connection, const char *bytes) { return argand_scene_project_deliver(project, connection, (ArgandByteView){bytes, strlen(bytes)}) == ARGAND_RESULT_OK; }
static bool at(const char *screen) { return !strcmp(argand_scene_project_screen(project), screen); }
static bool said(const char *text) { return strstr(argand_scene_project_error(project), text) || strstr(noted, text); }

static const char *row_of(const ArgandFrame *of, int32_t y)
{
    static char text[1024];
    size_t n = 0;
    for (int32_t x = 0; x < (int32_t)argand_frame_size(of).columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(of, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[n++] = ' '; continue; }
        memcpy(text + n, view.glyph.data, view.glyph.count);
        n += view.glyph.count;
    }
    while (n && text[n - 1] == ' ') n--;
    text[n] = 0;
    return text;
}
static bool is(int32_t y, const char *text)
{
    const bool same = !strcmp(row_of(frame, y), text);
    if (!same) fprintf(stderr, "row %d is \"%s\"\n", (int)y, row_of(frame, y));
    return same;
}

/* Every cell: letters, colors and marks. */
static uint64_t sum_of(const ArgandFrame *of)
{
    uint64_t h = 1469598103934665603u;
    const ArgandCellSize size = argand_frame_size(of);
#define MIX(value) do { h ^= (uint64_t)(value); h *= 1099511628211u; } while (0)
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView v;
            CHECK(argand_frame_cell(of, (ArgandCellPoint){x, y}, &v) == ARGAND_RESULT_OK);
            for (size_t i = 0; i < v.glyph.count; ++i) MIX((unsigned char)((const char *)v.glyph.data)[i]);
            MIX(v.glyph.count);
            const ArgandRgba colors[2] = {v.style.foreground, v.style.background};
            for (int i = 0; i < 2; ++i) { MIX(colors[i].red); MIX(colors[i].green); MIX(colors[i].blue); MIX(colors[i].alpha); }
        }
#undef MIX
    return h;
}
static uint64_t sum(void) { return sum_of(frame); }

static ArgandSceneProjectEvent event;
static bool next(void)
{
    bool present = false;
    CHECK(argand_scene_project_next_event(project, &event, &present) == ARGAND_RESULT_OK);
    return present;
}
static bool view_is(ArgandByteView view, const char *text)
{
    const ArgandByteView wanted = quoted(text);
    return view.count == wanted.count && !memcmp(view.count ? view.data : "", wanted.data, wanted.count);
}
static bool heard(const char *name, const char *screen, const char *payload)
{
    if (!next()) return false;
    const bool same = view_is(event.name, name) && view_is(event.screen, screen) && view_is(event.payload, payload);
    if (!same) fprintf(stderr, "heard %.*s from \"%.*s\" with %.*s\n", (int)event.name.count, (const char *)event.name.data, (int)event.screen.count, (const char *)event.screen.data, (int)event.payload.count, (const char *)event.payload.data);
    return same;
}
static void hush(void) { while (next()) {} }

static ArgandDispatchResult routed;
static bool press(uint32_t key, uint32_t modifiers, const char *text)
{
    const ArgandEvent e = {.kind = ARGAND_EVENT_KEY, .at = now, .data.key = {.key = key, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}};
    return argand_scene_project_dispatch(project, &e, (ArgandByteView){text, text ? strlen(text) : 0}, NULL, &routed) == ARGAND_RESULT_OK;
}
static bool drag(int32_t x, int32_t y, uint32_t held)
{
    const ArgandEvent e = {.kind = ARGAND_EVENT_POINTER_MOVE, .at = now, .data.pointer = {.id = 1, .position = {x, y}, .pressed = held, .has_position = true}};
    return argand_scene_project_dispatch(project, &e, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK;
}
static bool pointer(ArgandEventKind kind, int32_t x, int32_t y)
{
    const bool down = kind == ARGAND_EVENT_POINTER_DOWN;
    const ArgandEvent e = {.kind = kind, .at = now, .data.pointer = {.id = 1, .position = {x, y}, .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY, .pressed = down ? ARGAND_BUTTON_PRIMARY : 0, .has_position = true}};
    return argand_scene_project_dispatch(project, &e, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK;
}

/* The JSON of a value of a screen, or for NULL of the shared data. */
static const char *value(const char *screen, const char *path)
{
    static char text[8192];
    ArgandJsonWriter *w;
    ArgandJson *j;
    ArgandScene *scene = argand_scene_project_scene(project, screen);
    CHECK(scene && argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_info(scene, w) == ARGAND_RESULT_OK);
    CHECK(argand_json_parse(NULL, argand_json_writer_view(w), NULL, &j, NULL) == ARGAND_RESULT_OK);
    text[0] = 0;
    const uint32_t values = argand_json_field(j, 0, "values"), found = values == ARGAND_JSON_NONE ? values : argand_json_field(j, values, path);
    if (found != ARGAND_JSON_NONE) {
        const ArgandByteView span = argand_json_span(j, found);
        CHECK(span.count < sizeof text);
        memcpy(text, span.data, span.count);
        text[span.count] = 0;
    }
    argand_json_destroy(j);
    argand_json_writer_destroy(w);
    return text;
}
static bool has(const char *screen, const char *path, const char *json)
{
    const char *found = value(screen, path);
    const ArgandByteView wanted = quoted(json);
    const bool same = strlen(found) == wanted.count && !memcmp(found, wanted.data, wanted.count);
    if (!same) fprintf(stderr, "%s has %s\n", path, found);
    return same;
}

/* ---- documents ---- */

#define HEAD "{'schema':'argand.screens.v1','size':{'columns':24,'rows':6},"
#define COLUMN "{'op':'box','id':'col','kind':'column'}"
#define LINE(id, text) "{'op':'label','id':'" id "','parent':'col','text':{'expression':" text "}}"
#define WORD(id) "{'op':'label','id':'" id "','parent':'col','text':'?'}"
#define ON(id, event, commands) "{'op':'trigger','id':" id ",'event':'" event "','whenExpression':true,'commands':[" commands "]}"
#define GO(to) "{'op':'emit-intent','event':'/project/go','payload':'" to "'}"
#define PUT(path, value) "{'op':'set','path':'" path "','value':" value "}"
#define WORK(path, how) "{'op':'set','path':'" path "','expression':" how "}"

/* Three screens, each a word on a color of its own, and moves of every kind between them. */
#define PLAIN(id, word, color) "{'id':'" id "','commands':[{'op':'panel','id':'back','fill':'" color "'}," \
    "{'op':'label','id':'word','parent':'back','text':'" word "'}," ON("1", "/key/n", GO("next")) "," ON("2", "/key/b", GO("back")) "]}"
static const char three[] =
    HEAD "'opens':'one','screens':[" PLAIN("one", "first", "#203040") "," PLAIN("two", "second", "#402030") "," PLAIN("three", "third", "#304020") "],"
    "'moves':[{'id':'next','from':'one','to':'two','transition':{'name':'circular-iris','durationUs':400000}},"
    "{'id':'on','from':'two','to':'three','transition':{'name':'scroll-down','durationUs':400000},'back':{'transition':{'name':'origami','durationUs':200000}}},"
    "{'id':'jump','from':'any','to':'three','back':{'transition':null}},{'id':'home','from':'any','to':'one'},{'id':'anew','from':'any','to':'one','onReturn':'from-the-start'}]}";

static void refused_documents(void)
{
    static const struct { const char *document, *why; } cases[] = {
        {"[1", "at byte"},
        {"{'schema':'argand.screens.v2','size':{'columns':2,'rows':2},'screens':[]}", "$.schema"},
        {HEAD "'screens':[]}", "$.screens: At least one screen"},
        {HEAD "'screens':[{'id':'a','commands':[]}],'extra':1}", "no member extra"},
        {"{'schema':'argand.screens.v1','size':{'columns':0,'rows':2},'screens':[{'id':'a','commands':[]}]}", "$.size"},
        {"{'schema':'argand.screens.v1','size':{'columns':2000,'rows':2000},'screens':[{'id':'a','commands':[]}]}", "1048576"},
        {HEAD "'screens':[{'id':'a','commands':[]},{'id':'a','commands':[]}]}", "$.screens[1].id: Two screens"},
        {HEAD "'screens':[{'id':'back','commands':[]}]}", "words of the moves"},
        {HEAD "'screens':[{'id':'a b','commands':[]}]}", "An id is required"},
        {HEAD "'screens':[{'id':'a'}]}", "The commands of the screen"},
        {HEAD "'screens':[{'id':'a','commands':[{'op':'nonsense'}]}]}", "a: $[0]"},
        {HEAD "'opens':'b','screens':[{'id':'a','commands':[]}]}", "$.opens"},
        /* A screen cannot read what nobody shares. */
        {HEAD "'screens':[{'id':'a','commands':[{'op':'label','id':'l','text':{'expression':{'path':'/shared/wind'}}}]}]}", "a: $[0]"},
        {HEAD "'shared':[{'id':'t','kind':'table','by':'program','columns':[{'id':'c'}]}],'screens':[{'id':'a','commands':[{'op':'label','id':'l','text':{'expression':{'path':'/shared/t'}}}]}]}", "name the part that shows it"},
        {HEAD "'shared':[{'id':'t','kind':'table','by':'program','columns':[{'id':'c'}]}],'screens':[{'id':'a','commands':[],'tables':[{'table':'t','part':'p','field':'rows'}]}]}", "No part p"},
        {HEAD "'shared':[{'id':'t','kind':'table','by':'screens','columns':[{'id':'c'}]}],'screens':[{'id':'a','commands':[]}]}", "comes from a connection or the program"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'program','low':3,'high':2}],'screens':[{'id':'a','commands':[]}]}", "below the lowest"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'program','high':2,'first':3}],'screens':[{'id':'a','commands':[]}]}", "$.shared[0].first: the number is beyond"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'nobody'}],'screens':[{'id':'a','commands':[]}]}", "connection screens program worked-out"},
        {HEAD "'shared':[{'id':'w','kind':'one-of','by':'program'}],'screens':[{'id':'a','commands':[]}]}", "at least one choice"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'worked-out'}],'screens':[{'id':'a','commands':[]}]}", "says from what"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'worked-out','is':{'path':'/shared/v'}},{'id':'v','kind':'number','by':'worked-out','is':{'path':'/shared/w'}}],'screens':[{'id':'a','commands':[]}]}", "worked out from itself"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'worked-out','is':{'path':'/shared/none'}}],'screens':[{'id':'a','commands':[]}]}", "w: What it is worked out from"},
        {HEAD "'connections':[{'id':'c','take':[{'from':'/a','to':'none'}]}],'screens':[{'id':'a','commands':[]}]}", "No shared field"},
        {HEAD "'shared':[{'id':'w','kind':'number','by':'program'}],'connections':[{'id':'c','take':[{'from':'/a','to':'w'}]}],'screens':[{'id':'a','commands':[]}]}", "not set by a connection"},
        {HEAD "'connections':[{'id':'c','address':'https://weather.example'}],'screens':[{'id':'a','commands':[]}]}", "no member address"},
        {HEAD "'rules':[{'op':'label','id':'l','text':'x'}],'screens':[{'id':'a','commands':[]}]}", "have no parts"},
        {HEAD "'screens':[{'id':'a','commands':[]}],'moves':[{'id':'m','from':'a','to':'b'}]}", "$.moves[0].to"},
        {HEAD "'screens':[{'id':'a','commands':[]}],'moves':[{'id':'a','from':'a','to':'a'}]}", "A screen has this id"},
        {HEAD "'screens':[{'id':'a','commands':[]}],'moves':[{'id':'m','from':'a','to':'a','transition':{'name':'teleport'}}]}", "$.moves[0].transition"},
        {HEAD "'screens':[{'id':'a','commands':[]}],'moves':[{'id':'m','from':'a','to':'a','transition':{'name':'origami','durationUs':1}}]}", "$.moves[0].transition"},
        {HEAD "'screens':[{'id':'a','commands':[]}],'moves':[{'id':'m','from':'a','to':'back','back':{'transition':'reversed'}}]}", "has no way back"},
        {HEAD "'screens':[{'id':'a','commands':[" PUT("/shared/w", "1") "]}],'shared':[{'id':'w','kind':'number','by':'program'}]}", "a: $[0]"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const ArgandResult r = create(cases[i].document);
        if (r == ARGAND_RESULT_OK || project || !strstr(why, cases[i].why)) {
            fprintf(stderr, "document %zu: %s, not %s\n", i, why, cases[i].why);
            exit(EXIT_FAILURE);
        }
        CHECK(!living);
    }
    CHECK(argand_scene_project_create(NULL, (ArgandByteView){0}, NULL, NULL, NULL, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Half an allocator is none. */
    ArgandSceneProject *half = NULL;
    CHECK(argand_scene_project_create(&(ArgandAllocator){.allocate = take_memory}, quoted("{}"), NULL, &half, NULL, 0) == ARGAND_RESULT_INVALID_ARGUMENT && !half);
    argand_scene_project_destroy(NULL);
}

/* ---- shared data ---- */

static const char desk[] =
    HEAD "'shared':[{'id':'wind','kind':'number','low':0,'high':60,'first':12,'by':'program'},"
    "{'id':'boat','kind':'text','longest':8,'by':'screens'},{'id':'gusts','kind':'number','low':0,'high':10,'by':'screens'},"
    "{'id':'storm','kind':'yes-no','by':'worked-out','is':{'greaterThan':[{'path':'/shared/wind'},30]}},"
    "{'id':'alarm','kind':'text','by':'worked-out','is':{'if':{'condition':{'path':'/shared/storm'},'then':'storm','else':'calm'}}},"
    "{'id':'sky','kind':'one-of','choices':['blue','grey'],'by':'program'}],"
    "'rules':[" ON("1", "/app/call", "{'op':'emit-intent','event':'/out/called'}") ","
    "{'op':'trigger','id':2,'whenExpression':{'path':'/shared/storm'},'commands':[{'op':'emit-intent','event':'/out/storm'}]}],"
    "'screens':[{'id':'one','commands':[" COLUMN "," LINE("w", "{'concat':['wind ',{'text':{'path':'/shared/wind'}}]}") ","
    LINE("a", "{'path':'/shared/alarm'}") "," LINE("k", "{'if':{'condition':{'path':'/known/wind'},'then':'known','else':'missing'}}") ","
    ON("1", "/app/choose", PUT("/shared/boat", "'Tern'")) "," ON("2", "/app/gust", PUT("/shared/gusts", "99")) ","
    ON("3", "/app/see", "{'op':'emit-intent','event':'/out/seen','expression':{'path':'/shared/wind'}}") ","
    "{'op':'trigger','id':4,'whenExpression':{'greaterThan':[{'path':'/shared/wind'},30]},'commands':[{'op':'emit-intent','event':'/out/up'}]}," GO("two") "]},"
    "{'id':'two','commands':[" COLUMN "," LINE("b", "{'path':'/shared/boat'}") "," LINE("g", "{'text':{'path':'/shared/gusts'}}") ","
    "{'op':'trigger','id':4,'whenExpression':{'greaterThan':[{'path':'/shared/wind'},30]},'commands':[{'op':'emit-intent','event':'/out/up'}]}]}]}";

static void shared(void)
{
    CHECK(opened(desk) && at("one") && drawn() && is(0, "wind 12") && is(1, "calm") && is(2, "missing"));
    /* It was asked for in the document of the screen: the first frame does it. */
    CHECK(turn() && at("two") && heard("/project/moved", "", "{'from':'one','to':'two'}") && !next());
    CHECK(go("one") && turn() && at("one"));
    hush();

    /* Set by the program: a frame later it stands everywhere, and what follows from it too. */
    CHECK(set("wind", "31.5") && drawn() && is(0, "wind 12"));
    CHECK(turn() && is(0, "wind 31.5") && is(1, "storm") && is(2, "known"));
    CHECK(has(NULL, "/shared/storm", "true") && has(NULL, "/known/storm", "true"));
    CHECK(heard("/out/up", "one", "") && heard("/out/storm", "", "") && !next());
    /* The screen that did not see it does not fire for it when it comes. */
    CHECK(go("two") && turn() && turn() && heard("/project/moved", "", "{'from':'one','to':'two'}") && !next());
    CHECK(set("wind", "3") && turn() && set("wind", "33") && turn() && heard("/out/up", "two", "") && heard("/out/storm", "", "") && !next());
    CHECK(go("one") && turn());
    hush();

    /* No value now: the last one stays. */
    CHECK(set("wind", "null") && turn() && is(0, "wind 33") && is(2, "missing") && has(NULL, "/known/alarm", "false") && is(1, "storm"));
    CHECK(set("wind", "0.1") && turn() && is(0, "wind 0.1") && is(2, "known"));

    /* What a screen writes comes to the others, within the limits of the field. */
    CHECK(has(NULL, "/known/boat", "false") && raise_("/app/choose") && raise_("/app/gust") && turn());
    CHECK(has(NULL, "/shared/boat", "'Tern'") && has(NULL, "/known/boat", "true") && has(NULL, "/shared/gusts", "10"));
    CHECK(turn() && has("one", "/shared/gusts", "10"));
    CHECK(go("two") && turn() && is(0, "Tern") && is(1, "10") && go("one") && turn());
    hush();

    /* The values come before the events of the same frame, and an event reaches the screen and then the rules for any. */
    CHECK(raise_("/app/see") && raise_("/app/call") && set("wind", "44") && turn());
    CHECK(heard("/out/up", "one", "") && heard("/out/seen", "one", "44") && heard("/out/storm", "", "") && heard("/out/called", "", "") && !next());

    /* Who may set what, and to what. */
    CHECK(!set("boat", "'x'") && said("does not set this field") && !set("none", "1") && !set("wind", "61") && said("beyond the limits"));
    CHECK(!set("wind", "'fast'") && said("no number") && !set("sky", "'green'") && said("none of the choices") && !set("wind", "{") && set("sky", "'grey'"));
    CHECK(argand_scene_project_raise(project, "/app/x", 0, quoted("{")) != ARGAND_RESULT_OK && !raise_("no path") && !raise_("/project/go"));
    CHECK(turn() && is(0, "wind 44") && has(NULL, "/shared/sky", "'grey'"));
    /* The time goes on only. */
    CHECK(argand_scene_project_advance(project, now - 1, motion) == ARGAND_RESULT_OUT_OF_RANGE && turn());
}

/* A screen that writes what a program for any screen writes too, and a rule that is refused. */
static void rules(void)
{
    CHECK(opened(HEAD "'shared':[{'id':'n','kind':'number','by':'screens'},{'id':'twice','kind':'number','by':'worked-out','is':{'multiply':[{'path':'/shared/n'},2]}}],"
        "'rules':[" ON("1", "/app/more", WORK("/shared/n", "{'add':[{'path':'/shared/n'},1]}")) "," ON("2", "/out/told", PUT("/shared/n", "50")) ","
        "{'op':'timer','id':'tick','afterUs':1000000,'restart':'every'}," ON("3", "/timer/tick", "{'op':'emit-intent','event':'/out/tick'}") "],"
        "'screens':[{'id':'a','commands':[" COLUMN "," LINE("n", "{'text':{'path':'/shared/twice'}}") "," ON("1", "/app/tell", "{'op':'emit-intent','event':'/out/told'}") ","
        ON("2", "/app/bad", GO("b") ",{'op':'label','id':'n','text':7}") "]},{'id':'b','commands':[]}]}"));
    CHECK(turn() && is(0, "0") && raise_("/app/more") && raise_("/app/more") && turn() && turn() && is(0, "4"));
    /* What a screen tells, the rules for any screen hear. */
    CHECK(raise_("/app/tell") && turn() && turn() && is(0, "100") && heard("/out/told", "a", "") && !next());
    /* A move asked for by commands that were refused is not made. */
    CHECK(raise_("/app/bad") && raise_("/app/more") && turn() && said("/app/bad") && at("a") && !next() && turn() && is(0, "102"));
    /* The time of the rules for any screen goes on over all screens. */
    CHECK(go("b") && advance(0.5) && at("b"));
    hush();
    CHECK(advance(1) && heard("/timer/tick", "", "") && heard("/out/tick", "", "") && !next());
}

/* A line of keys on a screen: a press on one is that key, for the program that shows the project as for the screen, and
 * whichever screen has come meanwhile. */
static void hints(void)
{
    ArgandKeyInput key = {0};
    ArgandByteView text = {0};
    CHECK(opened(HEAD "'rules':[" ON("1", "/key/n", GO("b")) "],'screens':[{'id':'a','commands':[" COLUMN ","
        "{'op':'label','id':'keys','parent':'col','text':'n next  ctrl+q quit','keys':true}," ON("1", "/element/keys/clicked", GO("b")) "]},{'id':'b','commands':[" COLUMN "," WORD("w") "]}]}"));
    CHECK(turn() && is(0, "n next  ctrl+q quit") && !argand_scene_project_take_pressed_key(project, &key, &text));
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 1, 0) && routed.consumed && pointer(ARGAND_EVENT_POINTER_UP, 1, 0) && at("a"));
    CHECK(argand_scene_project_take_pressed_key(project, &key, &text) && key.key == 'n' && !key.modifiers && key.state == ARGAND_KEY_PRESS && view_is(text, "n"));
    CHECK(!argand_scene_project_take_pressed_key(project, &key, &text));
    CHECK(press(key.key, key.modifiers, "n") && turn() && at("b") && go("a") && turn() && at("a"));
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 10, 0) && pointer(ARGAND_EVENT_POINTER_UP, 10, 0) && go("b") && turn() && at("b"));
    CHECK(argand_scene_project_take_pressed_key(project, &key, NULL) && key.key == 'q' && key.modifiers == ARGAND_MOD_CONTROL);
    CHECK(!argand_scene_project_take_pressed_key(project, &key, NULL) && !argand_scene_project_take_pressed_key(NULL, &key, &text) &&
          !argand_scene_project_take_pressed_key(project, NULL, NULL));
    /* A finger reaches a hint from the row beside it, as large as it is; a mouse does not. */
    CHECK(argand_scene_project_set_finger_size(project, (ArgandCellSize){4, 3}) == ARGAND_RESULT_OK && go("a") && turn() && at("a"));
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && pointer(ARGAND_EVENT_POINTER_UP, 1, 1) && argand_scene_project_take_pressed_key(project, &key, NULL) && key.key == 'n');
    CHECK(argand_scene_project_set_finger_size(project, (ArgandCellSize){0, 0}) == ARGAND_RESULT_OK);
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && pointer(ARGAND_EVENT_POINTER_UP, 1, 1) && !argand_scene_project_take_pressed_key(project, &key, NULL));
    /* A file of events presses them too. */
    CHECK(argand_scene_project_script(project, quoted("at 5000 click 1 0\n")) == ARGAND_RESULT_OK && advance(5) && drawn() && turn() && at("b"));
    CHECK(argand_scene_project_script(project, (ArgandByteView){0}) == ARGAND_RESULT_OK);
    CHECK(argand_scene_project_set_finger_size(NULL, (ArgandCellSize){1, 1}) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* ---- moves ---- */

static uint64_t alone(const char *screen)
{
    const ArgandFrame *own;
    CHECK(argand_scene_render(argand_scene_project_scene(project, screen), argand_scene_project_size(project), &own) == ARGAND_RESULT_OK);
    return sum_of(own);
}

static void moves(void)
{
    enum { FRAMES = 8 };
    uint64_t out[FRAMES + 1], one, two;
    CHECK(opened(three) && turn() && is(0, "first"));
    one = sum();
    CHECK(go("next") && advance(0) && at("two") && argand_scene_project_moving(project) && drawn());
    /* 400 ms in frames of 50. At the start it is the screen that is left, and at the end the one that came. */
    for (int i = 0; i <= FRAMES; ++i) {
        if (i) CHECK(advance(0.05) && drawn());
        out[i] = sum();
        CHECK(argand_scene_project_moving(project) == (i < FRAMES));
    }
    two = alone("two");
    CHECK(out[0] == one && out[FRAMES] == two && is(0, "second"));
    /* (An eighth of the way the hole is still smaller than a cell.) */
    for (int i = 2; i < FRAMES; ++i) CHECK(out[i] != one && out[i] != two && out[i] != out[i - 1]);
    /* Back: the same frames in the other order. */
    CHECK(go("back") && advance(0) && at("one") && drawn());
    for (int i = FRAMES; i >= 0; --i) {
        if (i < FRAMES) CHECK(advance(0.05) && drawn());
        CHECK(sum() == out[i]);
    }
    CHECK(!argand_scene_project_moving(project) && is(0, "first"));

    /* Asked back on the way out: from where it is. */
    CHECK(go("next") && advance(0) && advance(0.15) && drawn() && sum() == out[3] && go("back") && advance(0) && at("one") && drawn() && sum() == out[3]);
    CHECK(advance(0.05) && drawn() && sum() == out[2] && advance(0.05) && drawn() && sum() == out[1] && advance(0.05) && drawn() && sum() == one && !argand_scene_project_moving(project));

    /* Any other move ends the first one at once. */
    CHECK(go("next") && advance(0) && advance(0.1) && go("on") && advance(0) && at("three") && drawn() && sum() == two);
    CHECK(advance(0.4) && drawn() && is(0, "third"));
    /* This one goes back in a way of its own, and the one before it reversed. */
    CHECK(go("back") && advance(0) && at("two") && drawn() && sum() == alone("three") && advance(0.1) && argand_scene_project_moving(project) && advance(0.1) && !argand_scene_project_moving(project));
    CHECK(go("back") && advance(0) && at("one") && drawn() && sum() == two && advance(0.4));
    CHECK(go("back") && turn() && at("one") && said("no screen to go back to"));

    /* A press ends it and is given to nobody; what comes next is. */
    CHECK(go("next") && advance(0) && advance(0.1) && pointer(ARGAND_EVENT_POINTER_MOVE, 1, 1) && routed.consumed && argand_scene_project_moving(project));
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && routed.consumed && !argand_scene_project_moving(project) && drawn() && sum() == two && pointer(ARGAND_EVENT_POINTER_UP, 1, 1));
    CHECK(routed.consumed && pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && pointer(ARGAND_EVENT_POINTER_UP, 1, 1));
    /* A button that is held while its screen leaves is let go of there; the one that comes never hears of it. */
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && go("home") && turn() && at("one") && drag(2, 1, ARGAND_BUTTON_PRIMARY) && pointer(ARGAND_EVENT_POINTER_UP, 2, 1) && routed.consumed);
    CHECK(pointer(ARGAND_EVENT_POINTER_MOVE, 1, 1) && pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && drag(2, 1, ARGAND_BUTTON_PRIMARY) && pointer(ARGAND_EVENT_POINTER_UP, 2, 1));
    /* Nor is it held against the next press that its release got lost. */
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && go("two") && turn() && at("two") && pointer(ARGAND_EVENT_POINTER_DOWN, 1, 1) && pointer(ARGAND_EVENT_POINTER_UP, 1, 1) && go("home") && turn() && at("one"));
    /* A release that nobody pressed for is refused, as in a scene by itself. */
    CHECK(!pointer(ARGAND_EVENT_POINTER_UP, 2, 1));
    /* Keys go to the screen that comes, at once. */
    hush();
    CHECK(press('n', 0, "n") && routed.consumed && turn() && at("two") && press('b', 0, "b") && turn() && at("one"));
    CHECK(heard("/key/n", "one", "") && heard("/project/moved", "", "{'from':'one','to':'two'}") && heard("/key/b", "two", "") && heard("/project/moved", "", "{'from':'two','to':'one'}") && !next());

    /* With reduced motion it is there at once, also when that is said on the way. */
    CHECK(advance(1) && go("next") && advance(0) && advance(0.1) && argand_scene_project_moving(project));
    motion = ARGAND_MOTION_REDUCED;
    CHECK(turn() && !argand_scene_project_moving(project) && go("back") && turn() && at("one") && !argand_scene_project_moving(project));
    motion = ARGAND_MOTION_FULL;
}

static void ways(void)
{
    /* Round in circles the list does not grow, and the opening screen empties it. */
    CHECK(opened(three) && turn());
    CHECK(go("two") && turn() && go("three") && turn() && go("two") && turn() && go("three") && turn() && go("two") && turn());
    CHECK(go("back") && turn() && at("one") && go("back") && turn() && at("one") && said("no screen to go back to"));
    CHECK(go("two") && turn() && go("home") && turn() && at("one") && go("back") && turn() && at("one"));
    hush();
    /* What cannot be made is said, and nothing changes. */
    CHECK(go("on") && turn() && at("one") && heard("/project/refused", "", "{'asked':'on','why':'It starts from another screen'}") && !next());
    CHECK(go("one") && turn() && heard("/project/refused", "", "{'asked':'one','why':'It is the screen in view'}") && !go("nowhere") && said("No move and no screen"));
    /* The first that was asked for is made, those of the screen before the host's. */
    CHECK(go("three") && press('n', 0, "n") && turn() && at("two"));
    hush();
    CHECK(go("home") && go("three") && turn() && at("one"));
    CHECK(heard("/project/refused", "", "{'asked':'three','why':'Another move came first'}") && heard("/project/moved", "", "{'from':'two','to':'one'}"));
}

/* A field, a count that goes with the clock, and what a screen keeps while it is left. */
static void kept(void)
{
    CHECK(opened(HEAD "'screens':[{'id':'a','commands':[" COLUMN ",{'op':'prompt','id':'name','parent':'col'},{'op':'define','path':'/n','value':0}," LINE("n", "{'text':{'path':'/n'}}") ","
        "{'op':'timer','id':'t','afterUs':1000000,'restart':'every'}," ON("1", "/timer/t", WORK("/n", "{'add':[{'path':'/n'},1]}")) "," ON("2", "/key/f3", GO("b")) ",{'op':'focus','id':'name'}]},"
        "{'id':'b','commands':[]},{'id':'c','onReturn':'from-the-start','commands':[" COLUMN ",{'op':'prompt','id':'name','parent':'col'},{'op':'focus','id':'name'}]}],"
        "'rules':[" ON("1", "/key/q", GO("b")) ",{'op':'trigger','id':2,'event':'/key/ctrl+g','whileTyping':true,'whenExpression':true,'commands':[" GO("c") "]}],"
        "'moves':[{'id':'again','from':'any','to':'a','onReturn':'from-the-start'}]}"));
    CHECK(turn() && press('q', 0, "q") && turn() && at("a") && strstr(row_of(frame, 0), "q"));
    CHECK(advance(2.5) && drawn() && is(1, "2"));
    /* The screen's own key, then ten seconds elsewhere: the clock stood still. */
    CHECK(press(ARGAND_KEY_F3, 0, NULL) && turn() && at("b") && advance(10) && go("a") && turn() && at("a") && strstr(row_of(frame, 0), "q") && is(1, "2"));
    CHECK(advance(0.6) && drawn() && is(1, "3"));
    /* A key that a field does not take goes to the rules for any screen, once there is no field too. */
    CHECK(go("b") && turn() && go("back") && turn() && at("a") && go("b") && turn() && press('q', 0, "q") && turn() && at("b") && said("It is the screen in view"));
    CHECK(go("again") && turn() && at("a") && !strstr(row_of(frame, 0), "q") && is(1, "0"));
    /* While typing, for a rule that says so. */
    CHECK(press('g', ARGAND_MOD_CONTROL, NULL) && turn() && at("c") && press('x', 0, "x") && turn() && strstr(row_of(frame, 0), "x"));
    CHECK(go("a") && turn() && go("c") && turn() && at("c") && !strstr(row_of(frame, 0), "x"));
    /* From the start, on the screen itself. */
    CHECK(go("a") && turn() && press('z', 0, "z") && turn() && strstr(row_of(frame, 0), "z") && go("again") && turn() && at("a") && !strstr(row_of(frame, 0), "z"));
}

/* Each visit is told to the screen, so "after two seconds here" counts from the last time it came. */
static void arriving(void)
{
    CHECK(opened(HEAD "'screens':[{'id':'a','commands':[" COLUMN ",{'op':'define','path':'/from','value':'?'}," LINE("f", "{'path':'/from'}") ","
        "{'op':'trigger','id':1,'event':'/project/arrived','whenExpression':true,'commands':[{'op':'set','path':'/from','expression':{'intentPath':''}},{'op':'timer','id':'stay','afterUs':2000000}]},"
        ON("2", "/timer/stay", GO("b")) "]},{'id':'b','commands':[]}]}"));
    CHECK(advance(1.5) && turn() && at("a") && advance(0.6) && turn() && at("b"));
    CHECK(go("a") && turn() && at("a") && drawn() && is(0, "b") && advance(1.5) && turn() && at("a") && advance(0.6) && turn() && at("b"));
    CHECK(!raise_("/project/arrived"));
}

/* ---- live data ---- */

#define LIVE(id, source, rest) "{'op':'label','id':'" id "','field':'text','source':'" source "'," rest "}"
#define CLOCK LIVE("at", "clock", "'intervalUs':60000000")
#define WORDS LIVE("word", "cycle", "'intervalUs':1000000,'lines':['one','two','three']")
#define SHOWN "'commands':[" COLUMN "," WORD("at") "," WORD("word") "]"
static const char lively[] =
    HEAD "'screens':[{'id':'a'," SHOWN ",'live':[" CLOCK "," WORDS "]},{'id':'b'," SHOWN ",'live':[" CLOCK "]},"
    "{'id':'c','onReturn':'from-the-start'," SHOWN ",'live':[" WORDS "," CLOCK "]}],'moves':[{'id':'slow','from':'a','to':'b','transition':{'name':'scroll-down','durationUs':1000000}}]}";
static void live(void)
{
    CHECK(opened(lively) && advance(0) && drawn() && is(0, "00:00:00") && is(1, "one"));
    /* What the clock shows is right from the next frame on, however seldom it is written. */
    CHECK(argand_scene_project_set_clock(project, 17 * 3600 + 59, 3600) == ARGAND_RESULT_OK && turn() && is(0, "18:00:59") && is(1, "one"));
    CHECK(advance(1) && drawn() && is(0, "18:00:59") && is(1, "two"));
    /* The screen that comes is whole in its first frame, and the one that is away stands still, but for the time. */
    CHECK(go("b") && turn() && at("b") && is(0, "18:01:00") && is(1, "?") && advance(10) && drawn() && is(0, "18:01:00"));
    CHECK(go("a") && turn() && at("a") && is(0, "18:01:10") && is(1, "two") && advance(0.9) && drawn() && is(1, "two") && advance(0.1) && drawn() && is(1, "three"));
    /* One that starts anew starts its live data anew. */
    CHECK(go("c") && turn() && is(1, "one") && advance(1) && drawn() && is(1, "two") && go("a") && turn() && go("c") && turn() && is(1, "one") && is(0, "18:01:12"));
    /* On the way both are there with what they have. */
    CHECK(go("a") && turn() && go("slow") && turn() && argand_scene_project_moving(project) && advance(0.5) && drawn() && argand_scene_project_moving(project));
    /* A time that is none. */
    CHECK(argand_scene_project_set_clock(project, 300000000000, 0) == ARGAND_RESULT_OUT_OF_RANGE && said("years"));
    CHECK(argand_scene_project_set_clock(project, 0, 86401) == ARGAND_RESULT_OUT_OF_RANGE && argand_scene_project_set_clock(project, 0, -86401) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_scene_project_set_clock(NULL, 0, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* What a part refuses is said, and the rest is written. */
    CHECK(opened(HEAD "'screens':[{'id':'a'," SHOWN ",'live':[{'op':'label','id':'at','field':'colour','source':'clock'}," WORDS "]}]}"));
    CHECK(!advance(0) && said("at.colour") && drawn() && is(1, "one"));
    CHECK(create(HEAD "'screens':[{'id':'a','commands':[],'live':{}}]}") == ARGAND_RESULT_INVALID_ARGUMENT && strstr(why, "$.screens[0].live"));
    CHECK(create(HEAD "'screens':[{'id':'a'," SHOWN ",'live':[" WORDS "," LIVE("at", "weather", "'min':1") "]}]}") == ARGAND_RESULT_INVALID_ARGUMENT && strstr(why, "a.live[1]"));
}

/* What a program does with its scene, done for every screen: who gets the keys, what was copied, how big a cell is. */
static void hosted(void)
{
    CHECK(opened(HEAD "'screens':[{'id':'a','commands':[" COLUMN ",{'op':'prompt','id':'name','parent':'col'},{'op':'prompt','id':'port','parent':'col'},{'op':'focus','id':'name'}]},"
        "{'id':'b','onReturn':'from-the-start','commands':[]}]}"));
    CHECK(turn() && press('x', 0, "x") && turn() && strstr(row_of(frame, 0), "x") && !argand_scene_project_copied(project).count);
    CHECK(pointer(ARGAND_EVENT_POINTER_DOWN, 4, 1) && pointer(ARGAND_EVENT_POINTER_UP, 4, 1) && press('y', 0, "y") && turn() && strstr(row_of(frame, 1), "y") && !strstr(row_of(frame, 0), "y"));
    const ArgandDispatchPolicy policy = {.clipboard = true};
    for (int i = 0; i < 2; ++i) {
        const ArgandEvent e = {.kind = ARGAND_EVENT_KEY, .at = now, .data.key = {.key = i ? 'c' : 'a', .modifiers = ARGAND_MOD_CONTROL, .state = ARGAND_KEY_PRESS}};
        CHECK(argand_scene_project_dispatch(project, &e, (ArgandByteView){0}, &policy, &routed) == ARGAND_RESULT_OK && routed.copied == (i == 1));
    }
    CHECK(view_is(argand_scene_project_copied(project), "y") && !argand_scene_project_copied(NULL).count);
    CHECK(argand_scene_project_set_cell_pixels(project, (ArgandCellSize){9, 20}) == ARGAND_RESULT_OK && go("b") && turn() && go("a") && turn() && go("b") && turn());
    for (size_t i = 0; i < 2; ++i) {
        const ArgandCellSize cell = argand_tree_cell_pixels(argand_scene_tree(argand_scene_project_scene(project, argand_scene_project_screen_id(project, i))));
        CHECK(cell.columns == 9 && cell.rows == 20);
    }
    CHECK(argand_scene_project_set_cell_pixels(project, (ArgandCellSize){9, 0}) == ARGAND_RESULT_INVALID_ARGUMENT && said("cell"));
}

/* ---- the events file ---- */

static bool script(const char *lines) { return argand_scene_project_script(project, quoted(lines)) == ARGAND_RESULT_OK; }
static bool dumps(const char *path)
{
    ArgandByteView view;
    bool present = true;
    CHECK(argand_scene_project_script_dump(project, &view, &present) == ARGAND_RESULT_OK);
    return path ? present && view_is(view, path) : !present && !view.count;
}
static const char scripted[] =
    HEAD "'shared':[{'id':'n','kind':'number','by':'program'},{'id':'got','kind':'text','by':'connection'},{'id':'last','kind':'text','by':'connection'}],"
    "'connections':[{'id':'bell','take':[{'from':'/berth','to':'got'}]},{'id':'log','reads':'lines','take':[{'from':'/-1','to':'last'}]}],"
    "'screens':[{'id':'a','commands':[" COLUMN ",{'op':'prompt','id':'name','parent':'col'},{'op':'prompt','id':'port','parent':'col'},"
    LINE("got", "{'path':'/shared/got'}") "," LINE("last", "{'path':'/shared/last'}") "," LINE("n", "{'text':{'path':'/shared/n'}}") "," LINE("why", "{'path':'/source/bell/why'}") ",{'op':'focus','id':'name'},"
    ON("1", "/app/in", "{'op':'emit-intent','event':'/out/in','expression':{'intentPath':'/boats'},'value':{'expression':{'intentField':'value'}}}") "," ON("2", "/key/f12", "{'op':'emit-intent','event':'/out/key'}") "]},"
    "{'id':'b','commands':[{'op':'label','id':'there','text':'there'}]}],'moves':[{'id':'over','from':'a','to':'b','transition':{'name':'circular-iris','durationUs':400000}}]}";

/* Others call: the fields have what came before the rules hear of it. A connection that this one asks is never "called". */
static void webhook(void)
{
#define CALLED(HOOK) HEAD "'shared':[{'id':'got','kind':'text','first':'none','by':'connection'}],'connections':[{'id':'bell'," HOOK "'take':[{'from':'/berth','to':'got'}]},{'id':'door','webhook':true}]," \
    "'screens':[{'id':'a','commands':[" ON("1", "/webhook/bell", "{'op':'emit-intent','event':'/out/rang','expression':{'path':'/shared/got'}}") "," ON("2", "/webhook/door", "{'op':'emit-intent','event':'/out/knock'}") "]}]}"
    CHECK(opened(CALLED("'webhook':true,")) && turn() && script("at 0 webhook bell {'berth':'four'}\nat 0 webhook door {}") && turn() && turn());
    CHECK(heard("/out/rang", "a", "'four'") && heard("/out/knock", "a", "") && !next());
    /* A call without what it should have, and one that is no JSON, are none. */
    CHECK(script("at 0 webhook bell {'boat':1}\nat 0 webhook bell '{'") && turn() && turn() && !next());
    CHECK(opened(CALLED("'webhook':false,")) && turn() && script("at 0 webhook bell {'berth':'four'}") && turn() && turn() && !next());
    CHECK(!opened(CALLED("'webhook':1,")) && strstr(why, "webhook"));
}

/* What happens at which time, and the frame of a time. */
static void events_file(void)
{
    /* Nothing before the first frame, then each line before the first frame that has reached its time, in the order it stands. */
    CHECK(opened(scripted) && !argand_scene_project_script_left(project) && dumps(NULL));
    CHECK(script("# The boats come in.\r\n\nat 0 text h\303\251 y\r\n  at 50 paste  or so\n at 100 click 3 1\nat 100 key A shift\nat 100 key space held\nat 100.5 key b ctrl"));
    CHECK(argand_scene_project_script_left(project) == 6 && advance(0) && drawn() && argand_scene_project_script_left(project) == 6);
    CHECK(advance(0) && drawn() && argand_scene_project_script_left(project) == 5 && strstr(row_of(frame, 0), "h\303\251 y"));
    CHECK(advance(0.1) && drawn() && argand_scene_project_script_left(project) == 1 && strstr(row_of(frame, 0), "h\303\251 yor so") && strstr(row_of(frame, 1), "A"));
    CHECK(turn() && !argand_scene_project_script_left(project) && !strstr(row_of(frame, 1), "b"));
    /* Typing arrives on a screen that nobody drew yet: a program can draw the frames it wants, and leave out the others. */
    CHECK(opened(scripted) && script("at 0 text ahoy\nat 100 key x\n") && advance(0) && advance(0.05) && advance(0.1) && drawn() && strstr(row_of(frame, 0), "ahoy"));
    CHECK(opened(scripted) && advance(0) && drawn() && advance(0.2) && drawn());
    /* What the program and the sources do. Another script takes the place of this one. */
    CHECK(script("at 0 raise /app/in 3 {'boats':[1,2]}\nat 0 raise /app/in -1.5e1 {'boats':'none'}\nat 0 raise /app/in {'boats':7}\nat 0 raise /app/in\nat 0 set n 14.5\n"
                 "at 0 webhook bell {'berth':'four'}\nat 0 answer log 'one\\ntwo'\nat 1 key f12\n"));
    hush();
    CHECK(turn() && !argand_scene_project_script_left(project) && is(2, "four") && is(3, "two") && is(4, "14.5"));
    CHECK(heard("/key/f12", "a", "") && heard("/out/key", "a", ""));
    CHECK(heard("/out/in", "a", "[1,2]") && event.value == 3 && heard("/out/in", "a", "'none'") && event.value == -15 && heard("/out/in", "a", "7") && !event.value && !next());
    /* The last one had no boats to read: that rule is refused, and it alone. */
    CHECK(said("/app/in: "));
    CHECK(script("at 0 fault bell It is asleep.\nat 0 answer log three\nat 0 set n null") && turn() && is(5, "It is asleep.") && is(3, "three"));
    /* A dump is the first frame that has reached its time, and what stands after it waits until somebody took it. */
    CHECK(script("at 0 dump before.cells\nat 0 go over\nat 1500 dump in the move.cells\nat 1500 dump again.cells\nat 1500 key x\nat 1500 go back\nat 60000 dump late.cells\n"));
    CHECK(turn() && at("a") && argand_scene_project_script_left(project) == 7 && dumps("before.cells") && dumps(NULL) && turn() && at("b") && dumps(NULL));
    while (now < 1500000) CHECK(turn());
    CHECK(at("b") && dumps("in the move.cells") && dumps("again.cells") && dumps(NULL) && argand_scene_project_script_left(project) == 3 && turn() && at("a") && dumps(NULL));
    CHECK(script("") && !argand_scene_project_script_left(project));

    /* Two runs draw the same cells, halfway through a transition too. */
    uint64_t seen[2];
    for (int i = 0; i < 2; ++i) {
        CHECK(opened(scripted) && advance(0) && drawn() && script("at 100 text boats\nat 200 go over\nat 400 dump x\n"));
        while (!dumps("x")) CHECK(turn());
        CHECK(argand_scene_project_moving(project));
        seen[i] = sum();
    }
    CHECK(seen[0] == seen[1]);

    /* A line that is refused when its time comes makes that frame say so, is finished, and is not tried again. */
    CHECK(script("at 0 set n 'x'\nat 0 text z\n") && !turn() && said("line 1") && said("n: ") && argand_scene_project_script_left(project) == 1 && turn() && !argand_scene_project_script_left(project));

    /* One that cannot be read says which, and the script that was there stays. */
    CHECK(script("at 5000 dump kept"));
    static const struct { const char *text, *why; } bad[] = {
        {"at 1 key b\n\nkey b", "line 3: "}, {"at", "line 1: at"}, {"at x key b", "at: "}, {"at -1 key b", "at: "}, {"at 1. key b", "at: "}, {"at 1.2345 key b", "at: "}, {"at 1.2.3 key b", "at: "},
        {"at 3600001 key b", "at: "}, {"at 99999999999999999999999 key b", "at: "}, {"at 2 key b\nat 1 key b", "line 2: at"}, {"at 1", "The words are"}, {"at 1 wait 5", "wait: "}, {"at 1 Key b", "Key: "},
        {"at 1 key", "key: "}, {"at 1 key bb", "key: "}, {"at 1 key b control", "key: "}, {"at 1 key b right", "key: "}, {"at 1 text", "text: "}, {"at 1 dump", "dump: "}, {"at 1 paste ", "paste: "},
        {"at 1 click 3", "click: "}, {"at 1 click 3 x", "click: "}, {"at 1 click 3 1 held", "click: "}, {"at 1 wheel 3 1", "wheel: "}, {"at 1 wheel 3 1 1 right", "wheel: "}, {"at 1 down 10000000 1", "down: "},
        {"at 1 raise app", "raise: "}, {"at 1 raise /project/go", "raise: "}, {"at 1 raise /app/in 1x", "raise: "}, {"at 1 set m 1", "No shared field"}, {"at 1 set n", "missing"}, {"at 1 go nowhere", "No move"},
        {"at 1 webhook n {}", "No connection"}, {"at 1 answer log 'x", "answer: "}, {"at 1 answer log 'x' y", "answer: "}, {"at 1 fault x", "No connection"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        if (!script(bad[i].text) && said("line ") && said(bad[i].why) && argand_scene_project_script_left(project) == 1) continue;
        fprintf(stderr, "for %s\n", bad[i].text);
        CHECK(false);
    }
    CHECK(argand_scene_project_script(project, (ArgandByteView){"at 1\0", 5}) == ARGAND_RESULT_INVALID_ARGUMENT && said("UTF-8"));
    CHECK(argand_scene_project_script(project, (ArgandByteView){"\377", 1}) == ARGAND_RESULT_INVALID_ARGUMENT && said("UTF-8"));
    CHECK(argand_scene_project_script(NULL, (ArgandByteView){0}) == ARGAND_RESULT_INVALID_ARGUMENT && !argand_scene_project_script_left(NULL));
}

/* ---- sources ---- */

static const char station[] =
    HEAD "'shared':[{'id':'wind','kind':'number','low':0,'high':60,'beyond':'limit','first':12,'by':'connection'},{'id':'name','kind':'text','longest':9,'by':'connection'},"
    "{'id':'rain','kind':'yes-no','by':'connection'},{'id':'last','kind':'number','by':'connection'},{'id':'tides','kind':'numbers','longest':3,'by':'connection'},"
    "{'id':'boats','kind':'table','longest':3,'by':'connection','columns':[{'id':'name'},{'id':'knots','kind':'number'},{'id':'home','kind':'yes-no'}]},"
    "{'id':'line','kind':'text','by':'connection'},{'id':'cell','kind':'number','by':'connection'},{'id':'fleet','kind':'table','by':'connection','columns':[{'id':'name'},{'id':'knots','kind':'number'}]}],"
    "'connections':[{'id':'w','everyMs':1000,'take':[{'from':'/now/wind','to':'wind'},{'from':'/now/name','to':'name'},{'from':'/rain','to':'rain'},{'from':'/list/-1','to':'last'},"
    "{'from':'/tides','to':'tides','each':['/h']},{'from':'/a~1b/~0','to':'boats','each':['/n','/k','/home']}]},"
    "{'id':'log','reads':'lines','take':[{'from':'/-1','to':'line'}]},{'id':'csv','reads':'csv','header':true,'take':[{'from':'','to':'fleet'},{'from':'/1/knots','to':'cell'}]}],"
    "'screens':[{'id':'a','commands':[" COLUMN "," LINE("s", "{'path':'/source/w/state'}") "," LINE("y", "{'path':'/source/w/why'}") ","
    "{'op':'table','id':'t','parent':'col','columns':[{'title':'Name'},{'title':'Kn'},{'title':'In'}]},"
    ON("1", "/data/w/arrived", "{'op':'emit-intent','event':'/out/new','expression':{'path':'/shared/wind'}}") "," ON("2", "/data/w/failed", "{'op':'emit-intent','event':'/out/bad','expression':{'path':'/source/w/why'}}") "],"
    "'tables':[{'table':'boats','part':'t','field':'rows'}]}]}";

static void sources(void)
{
    CHECK(opened(station) && turn() && is(0, "waiting") && has(NULL, "/known/wind", "false"));
    CHECK(deliver("w", "{\"now\":{\"wind\":31,\"name\":\"Har\\u001bbour\\nWest\"},\"rain\":\"yes\",\"list\":[1,2,\"7.5\"],\"tides\":[{\"h\":1},{\"h\":2.5},{\"x\":0},{\"h\":4},{\"h\":5}],"
                       "\"a/b\":{\"~\":[{\"n\":\"Tern\",\"k\":4,\"home\":true},{\"n\":\"Gull\",\"k\":null},{\"n\":\"\\u001b[2J\",\"k\":\"9\",\"home\":0},{\"n\":\"cut\"}]}}"));
    CHECK(is(0, "waiting") && turn() && is(0, "live") && is(1, "") && heard("/out/new", "a", "31") && !next());
    /* Nothing in a text can speak to the terminal, and it is cut at a letter. */
    CHECK(has(NULL, "/shared/name", "'Har bour\\n'") && has(NULL, "/shared/rain", "true") && has(NULL, "/shared/last", "7.5") && has(NULL, "/shared/tides", "[1,2.5]"));
    CHECK(strstr(row_of(frame, 3), "Tern") && strstr(row_of(frame, 3), "4") && strstr(row_of(frame, 3), "yes") && strstr(row_of(frame, 4), "Gull"));
    CHECK(strstr(row_of(frame, 5), "[2J") && !strchr(row_of(frame, 5), 27) && strstr(row_of(frame, 5), "9"));

    /* One that is missing does not stop the others, and what is beyond the limits is brought to them. */
    CHECK(deliver("w", "{\"now\":{\"wind\":900},\"rain\":null,\"list\":[],\"tides\":[],\"a/b\":{}}") && turn() && has(NULL, "/shared/wind", "60") && has(NULL, "/known/wind", "true"));
    CHECK(has(NULL, "/known/name", "false") && has(NULL, "/shared/name", "'Har bour\\n'") && is(0, "live") && is(1, "/now/name: it is not in"));
    hush();
    /* An answer that is not what was expected changes nothing but the state. */
    CHECK(deliver("w", "<html>") && turn() && is(0, "failed") && has(NULL, "/known/wind", "true") && has(NULL, "/shared/wind", "60") && heard("/out/bad", "a", "'the answer is no JSON that can be read'"));
    CHECK(deliver("w", "{\"other\":1}") && turn() && is(0, "failed") && is(1, "/now/wind: it is not in") && has(NULL, "/known/wind", "true"));
    CHECK(argand_scene_project_fault(project, "w", "no answer in 10 s") == ARGAND_RESULT_OK && turn() && is(1, "no answer in 10 s"));
    CHECK(!deliver("none", "{}") && said("No connection"));

    /* Late after twice its time, and its age in whole seconds. */
    CHECK(deliver("w", "{\"now\":{\"wind\":5}}") && turn() && is(0, "live") && has(NULL, "/source/w/age", "0") && advance(1.5) && drawn() && is(0, "live") && has(NULL, "/source/w/age", "1"));
    CHECK(advance(1) && drawn() && is(0, "late") && has(NULL, "/source/w/age", "2"));

    CHECK(deliver("log", "one\r\ntwo\nthr\xff\xc3\xa9\n") && deliver("csv", "\xef\xbb\xbfknots,name\r\n4,\"Tern, \"\"old\"\"\"\r\n\r\n6,\"Gu\nll\"\r\n") && turn());
    CHECK(has(NULL, "/shared/line", "'thr\xef\xbf\xbd\xc3\xa9'") && has(NULL, "/shared/cell", "6"));

    /* Bytes of any kind do no harm. */
    uint32_t seed = 7;
    static const char *const names[] = {"w", "log", "csv"};
    static const char letters[] = "{}[]\",:0123-e\\u\n\r\x00\xff\xc3\xa9truenl";
    for (int i = 0; i < 3000; ++i) {
        char bytes[64];
        const size_t n = (seed = seed * 1664525 + 1013904223) >> 26;
        for (size_t k = 0; k < n; ++k) bytes[k] = letters[((seed = seed * 1664525 + 1013904223) >> 16) % (sizeof letters - 1)];
        CHECK(argand_scene_project_deliver(project, names[i % 3], (ArgandByteView){bytes, n}) == ARGAND_RESULT_OK);
        if (i % 7 == 0) CHECK(turn());
    }
}

/* One column of a table, and a long list, for the parts that take them. */
static void tables(void)
{
    CHECK(opened(HEAD "'shared':[{'id':'t','kind':'table','by':'program','columns':[{'id':'name'},{'id':'v','kind':'number'}],'first':[['ant',1],['bee',2]]},"
        "{'id':'long','kind':'numbers','longest':4096,'by':'program'}],'screens':[{'id':'a','commands':[" COLUMN ",{'op':'table','id':'t','parent':'col','columns':[{'title':'Name'},{'title':'V'}]}],"
        "'tables':[{'table':'t','part':'t','field':'rows'}]},{'id':'b','commands':[{'op':'table','id':'t','columns':[{'title':'Name'},{'title':'V'}]}],'tables':[{'table':'t','part':'t','field':'rows'}]}]}"));
    CHECK(turn() && strstr(row_of(frame, 1), "ant") && strstr(row_of(frame, 2), "bee"));
    CHECK(set("t", "[{'v':3,'name':'cow'}]") && turn() && strstr(row_of(frame, 1), "cow") && strstr(row_of(frame, 1), "3") && !strstr(row_of(frame, 2), "bee"));
    CHECK(!set("t", "[['x']]") && said("for every column") && !set("t", "[['x','y']]") && said("no number") && turn() && strstr(row_of(frame, 1), "cow"));
    CHECK(go("b") && turn() && strstr(row_of(frame, 1), "cow"));
    static char numbers[4096 * 4];
    size_t n = 0;
    numbers[n++] = '[';
    for (int i = 0; i < 4096; ++i) n += (size_t)snprintf(numbers + n, sizeof numbers - n, "%s%d", i ? "," : "", i % 10);
    (void)snprintf(numbers + n, sizeof numbers - n, "]");
    CHECK(set("long", numbers) && turn());
}

/* ---- how much, and how little ---- */

static void many(void)
{
    CHECK(opened(three) && turn());
    hush();
    uint64_t dropped = 0, seen = 0;
    for (int i = 0; i < 100000; ++i) {
        CHECK(raise_(i % 2 ? "/app/nobody-waits" : "/app/for-this"));
        if (i % 1000 == 999) CHECK(turn());
    }
    CHECK(!next());
    for (int i = 0; i < 1000; ++i) CHECK(press(i % 2 ? 'b' : 'n', 0, i % 2 ? "b" : "n") && advance(0.01));
    while (next()) { dropped += event.dropped; seen++; }
    CHECK(seen == 256 && dropped > 0 && at("one"));
    /* At most 4096 wait for a frame, and the next frame has room again. */
    for (int i = 0; i < 4096; ++i) CHECK(raise_("/app/x"));
    CHECK(argand_scene_project_raise(project, "/app/x", 0, (ArgandByteView){0}) == ARGAND_RESULT_WRONG_PHASE && turn() && raise_("/app/x"));

    /* A screen has room for as many rules as a scene of its own has, and the shared data for its own beside them. */
    char wide[24000];
    for (int rules = 160; rules <= 161; ++rules) {
        int n = snprintf(wide, sizeof wide, HEAD "'screens':[{'id':'one','commands':[{'op':'define','path':'/n','value':0}");
        for (int i = 1; i <= rules; ++i)
            n += snprintf(wide + n, sizeof wide - (size_t)n, ",{'op':'trigger','id':%d,'event':'/app/r%d','whenExpression':true,'target':'/n','expression':%d}", i, i, i);
        snprintf(wide + n, sizeof wide - (size_t)n, "]}]}");
        if (rules == 160) CHECK(opened(wide) && turn() && raise_("/app/r160") && turn() && has("one", "/n", "160"));
        else CHECK(create(wide) != ARGAND_RESULT_OK);
    }
}

static void rest(void)
{
    CHECK(opened(desk));
    for (int i = 0; i < 10; ++i) CHECK(turn());
    hush();
    const uint64_t before = generation;
    const size_t memory = asked_for;
    const ArgandFrame *same = frame;
    for (int i = 0; i < 1000; ++i) CHECK(turn() && generation == before && frame == same);
    CHECK(asked_for == memory);
    /* And one value that changes is one frame that differs. */
    CHECK(set("wind", "40") && turn() && turn() && turn());
    CHECK(go("one") && turn() && generation > before);
    const uint64_t stands = generation;
    CHECK(turn() && generation == stands && set("wind", "41") && turn() && generation == stands + 1 && turn() && generation == stands + 1 && set("wind", "41") && turn() && generation == stands + 1);
}

/* Memory that runs out at any place: said, nothing lost, and what was there still is. */
static void memory(void)
{
    static const char small[] = HEAD "'shared':[{'id':'n','kind':'number','by':'program'},{'id':'m','kind':'number','by':'worked-out','is':{'add':[{'path':'/shared/n'},1]}}],"
        "'connections':[{'id':'c','reads':'csv'}],'rules':[" ON("1", "/app/x", GO("b")) "],"
        "'screens':[{'id':'a','commands':[{'op':'label','id':'l','text':{'expression':{'text':{'path':'/shared/m'}}}}]},{'id':'b','commands':[{'op':'label','id':'at'}],'live':[" CLOCK "]}],'moves':[{'id':'m1','from':'a','to':'b','transition':{'name':'origami'}}]}";
    argand_scene_project_destroy(project);
    project = NULL;
    CHECK(!living);
    asked_for = 0;
    CHECK(opened(small));
    const size_t needed = asked_for;
    for (size_t i = 1; i <= needed; i++) {
        argand_scene_project_destroy(project);
        project = NULL;
        CHECK(!living);
        asked_for = 0;
        refuse_at = i;
        const ArgandResult r = create(small);
        refuse_at = 0;
        CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED || r == ARGAND_RESULT_OK || why[0]);
        CHECK((r == ARGAND_RESULT_OK) == (project != NULL));
    }
    for (size_t i = 1; i < 400; i += 3) {
        CHECK(opened(small));
        asked_for = 0;
        refuse_at = i;
        (void)set("n", "5");
        (void)deliver("c", "a,b\n1,2\n");
        (void)raise_("/app/x");
        (void)go("m1");
        (void)script("at 0 answer c 'a,b\\n1,2'\nat 0 go b\n");
        (void)turn();
        (void)script("");
        refuse_at = 0;
        CHECK(turn() && turn() && set("n", "6") && turn() && turn() && has(NULL, "/shared/m", "7"));
    }
}

static void all(void)
{
    refused_documents();
    shared();
    rules();
    hints();
    moves();
    ways();
    kept();
    arriving();
    live();
    hosted();
    webhook();
    events_file();
    sources();
    tables();
    many();
    rest();
}

int main(void)
{
    all();      /* With no allocator named, as most programs do. */
    argand_scene_project_destroy(project);
    project = NULL;
    memory_from = &counted;
    all();
    memory();
    argand_scene_project_destroy(project);
    project = NULL;
    CHECK(!living);
    return EXIT_SUCCESS;
}
