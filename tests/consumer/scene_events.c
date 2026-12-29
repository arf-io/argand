/* What can start a change besides a control: timers, keys and clicks, each an
 * event a rule waits for (docs/SCENE.md, "Events"). */
#include <argand/component.h>
#include <argand/json.h>
#include <argand/scene.h>
#include <argand/table.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene events consumer line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }
static bool ok(const char *json) { return send(json) == ARGAND_RESULT_OK; }
static bool advance(double seconds) { return argand_scene_advance(scene, (ArgandTimeUs)(seconds * 1e6 + 0.5), ARGAND_MOTION_FULL) == ARGAND_RESULT_OK; }
static bool says(const char *text) { return strstr(argand_scene_error(scene), text) != NULL; }
/* Refused, for a reason that names this, and nothing of it is kept. */
static bool refused(const char *json, const char *why) { return send(json) != ARGAND_RESULT_OK && says(why); }

static char *text_of(ArgandResult (*write)(ArgandScene *, ArgandJsonWriter *))
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && write(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    char *text = malloc(view.count + 1);
    CHECK(text);
    memcpy(text, view.data, view.count);
    text[view.count] = 0;
    argand_json_writer_destroy(w);
    return text;
}
static bool written(ArgandResult (*write)(ArgandScene *, ArgandJsonWriter *), const char *part)
{
    char *text = text_of(write);
    const bool found = strstr(text, part) != NULL;
    free(text);
    return found;
}

/* A number of the store. */
static double number(const char *path)
{
    char *text = text_of(argand_scene_info), wanted[64];
    ArgandJson *json;
    CHECK(argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, NULL, &json, NULL) == ARGAND_RESULT_OK);
    (void)snprintf(wanted, sizeof wanted, "%s", path);
    const ArgandJsonToken *t = argand_json_token(json, argand_json_field(json, argand_json_field(json, 0, "values"), wanted));
    CHECK(t && t->type == ARGAND_JSON_NUMBER);
    const double value = t->number;
    argand_json_destroy(json);
    free(text);
    return value;
}

static void fresh(void)
{
    argand_scene_destroy(scene);
    scene = NULL;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
}

/* A rule that counts an event in a number of its own. */
static void count(int id, const char *event, const char *path, const char *more)
{
    char text[512];
    (void)snprintf(text, sizeof text,
                   "[{\"op\":\"define\",\"path\":\"%s\"},{\"op\":\"trigger\",\"id\":%d,\"event\":\"%s\",\"whenExpression\":true,"
                   "\"target\":\"%s\",\"action\":\"increment\",\"value\":1%s}]", path, id, event, path, more);
    CHECK(ok(text));
}

/* ---- timers ---- */

static void timers(void)
{
    /* Once: after its time, and never again. */
    fresh();
    count(1, "/timer/late", "/late", "");
    CHECK(ok("{\"op\":\"timer\",\"id\":\"late\",\"afterUs\":2000000}"));
    CHECK(advance(1.9) && number("/late") == 0);
    CHECK(advance(2.1) && number("/late") == 1);
    CHECK(advance(60) && number("/late") == 1);
    /* Sending it again starts it again, from now. */
    CHECK(ok("{\"op\":\"timer\",\"id\":\"late\",\"afterUs\":2000000}") && advance(61.5));
    CHECK(ok("{\"op\":\"timer\",\"id\":\"late\",\"afterUs\":2000000}") && advance(63) && number("/late") == 1);
    CHECK(advance(63.6) && number("/late") == 2);
    /* Stopped, it says nothing; stopping one that is not there is no mistake. */
    CHECK(ok("{\"op\":\"timer\",\"id\":\"late\",\"afterUs\":1000000}") && ok("{\"op\":\"stop-timer\",\"id\":\"late\"}"));
    CHECK(ok("{\"op\":\"stop-timer\",\"id\":\"late\"}") && ok("{\"op\":\"stop-timer\",\"id\":\"never\"}"));
    CHECK(advance(70) && number("/late") == 2);
    /* The event waits for the program too. */
    CHECK(written(argand_scene_info, "\"event\":\"/timer/late\""));

    /* Every: one beat after another, on the same beat however the time comes. */
    double beats[2];
    for (int way = 0; way < 2; way++) {
        fresh();
        count(1, "/timer/beat", "/beats", "");
        CHECK(ok("{\"op\":\"timer\",\"id\":\"beat\",\"afterUs\":500000,\"restart\":\"every\"}"));
        if (way) CHECK(advance(10.2));
        else for (int frame = 1; frame <= 612; frame++) CHECK(advance(frame / 60.0));
        beats[way] = number("/beats");
    }
    CHECK(beats[0] == 20 && beats[1] == 20);
    /* A beat shorter than a step is one event a step, and does not fall behind. */
    fresh();
    count(1, "/timer/fast", "/beats", "");
    CHECK(ok("{\"op\":\"timer\",\"id\":\"fast\",\"afterUs\":1,\"restart\":\"every\"}") && advance(1));
    CHECK(number("/beats") >= 119 && number("/beats") <= 121);

    /* No input for a while: any input starts it again, and it can come round again after it has fired. */
    fresh();
    count(1, "/timer/idle", "/idle", "");
    CHECK(ok("{\"op\":\"label\",\"id\":\"l\",\"text\":\"hello\"}"));
    CHECK(ok("{\"op\":\"timer\",\"id\":\"idle\",\"afterUs\":3000000,\"restart\":\"input\"}"));
    CHECK(advance(2) && ok("{\"op\":\"key\",\"key\":\"up\"}") && advance(4.9) && number("/idle") == 0);
    CHECK(advance(5.1) && number("/idle") == 1 && advance(30) && number("/idle") == 1);
    CHECK(ok("{\"op\":\"wheel\",\"x\":0,\"y\":0,\"dy\":1}") && advance(33.1) && number("/idle") == 2);
    /* A command of the program is no input of a person. */
    CHECK(ok("{\"op\":\"text\",\"text\":\"a\"}") && advance(35) && ok("{\"op\":\"label\",\"id\":\"l\",\"text\":\"again\"}"));
    CHECK(advance(36.2) && number("/idle") == 3);

    /* From a rule, which a schedule cannot: a timer that starts the next. */
    fresh();
    count(1, "/timer/two", "/two", "");
    CHECK(ok("{\"op\":\"trigger\",\"id\":2,\"event\":\"/timer/one\",\"whenExpression\":true,\"commands\":["
             "{\"op\":\"timer\",\"id\":\"two\",\"afterUs\":1000000}]}"));
    CHECK(ok("{\"op\":\"batch\",\"commands\":[{\"op\":\"timer\",\"id\":\"one\",\"afterUs\":1000000}]}"));
    CHECK(advance(1.9) && number("/two") == 0 && advance(2.1) && number("/two") == 1);

    /* A long sleep costs what happens in it, and comes out the same. */
    CHECK(ok("{\"op\":\"timer\",\"id\":\"one\",\"afterUs\":86400000000}") && advance(86400 * 40.0) && number("/two") == 2);

    /* Kept by a snapshot, with the time it still has. */
    fresh();
    count(1, "/timer/late", "/late", "");
    count(2, "/timer/idle", "/idle", "");
    CHECK(!written(argand_scene_snapshot, "\"timers\"") && !written(argand_scene_info, "\"timers\""));
    CHECK(ok("[{\"op\":\"timer\",\"id\":\"late\",\"afterUs\":2000000},{\"op\":\"timer\",\"id\":\"idle\",\"afterUs\":500000,\"restart\":\"input\"}]"));
    CHECK(advance(1) && number("/idle") == 1 && written(argand_scene_info, "\"timers\""));
    char *snapshot = text_of(argand_scene_snapshot);
    CHECK(advance(2.5) && number("/late") == 1);
    CHECK(argand_scene_restore(scene, (ArgandByteView){snapshot, strlen(snapshot)}) == ARGAND_RESULT_OK && number("/late") == 0);
    char *again = text_of(argand_scene_snapshot);
    CHECK(!strcmp(snapshot, again));
    CHECK(advance(1.9) && number("/late") == 0 && advance(2.1) && number("/late") == 1 && number("/idle") == 1);
    CHECK(ok("{\"op\":\"key\",\"key\":\"up\"}") && advance(2.7) && number("/idle") == 2);
    /* A record that was tampered with is refused, and the scene stays. */
    char *at = strstr(snapshot, "\"afterUs\":2000000");
    CHECK(at);
    memcpy(at + 10, "      0", 7); /* a timer of no length */
    CHECK(argand_scene_restore(scene, (ArgandByteView){snapshot, strlen(snapshot)}) != ARGAND_RESULT_OK && says("timer") && number("/late") == 1);
    free(snapshot);
    free(again);

    /* Refused. */
    fresh();
    CHECK(refused("{\"op\":\"timer\",\"id\":\"t\"}", "afterUs") && refused("{\"op\":\"timer\",\"afterUs\":1}", "id"));
    CHECK(refused("{\"op\":\"timer\",\"id\":\"t\",\"afterUs\":0}", "afterUs"));
    CHECK(refused("{\"op\":\"timer\",\"id\":\"a/b\",\"afterUs\":1}", "id") && refused("{\"op\":\"timer\",\"id\":\"..\",\"afterUs\":1}", "id"));
    CHECK(refused("{\"op\":\"timer\",\"id\":\"\",\"afterUs\":1}", "id") && refused("{\"op\":\"timer\",\"id\":\"a b\",\"afterUs\":1}", "id"));
    CHECK(refused("{\"op\":\"timer\",\"id\":\"t\",\"afterUs\":1,\"restart\":\"often\"}", "restart"));
    /* As many as a scene has schedules. */
    int made = 0;
    for (; made < 1000; made++) {
        char text[96];
        (void)snprintf(text, sizeof text, "{\"op\":\"timer\",\"id\":\"t%d\",\"afterUs\":1000}", made);
        if (!ok(text)) break;
    }
    CHECK(made > 0 && made < 1000 && says("capacity"));
    CHECK(ok("{\"op\":\"timer\",\"id\":\"t0\",\"afterUs\":2000}") && ok("{\"op\":\"stop-timer\",\"id\":\"t0\"}") && ok("{\"op\":\"timer\",\"id\":\"new\",\"afterUs\":1000}"));
    CHECK(ok("{\"op\":\"reset\"}") && !written(argand_scene_info, "\"timers\""));
}

/* ---- keys ---- */

static bool key(const char *name, const char *modifiers, const char *text)
{
    char json[256];
    (void)snprintf(json, sizeof json, "{\"op\":\"key\",\"key\":\"%s\",\"modifiers\":[%s]%s%s%s}", name, modifiers,
                   text ? ",\"text\":\"" : "", text ? text : "", text ? "\"" : "");
    return ok(json);
}
static bool typed(const char *text)
{
    char json[128];
    (void)snprintf(json, sizeof json, "{\"op\":\"text\",\"text\":\"%s\"}", text);
    return ok(json);
}
static bool drawn(void)
{
    const ArgandFrame *frame;
    return argand_scene_render(scene, (ArgandCellSize){24, 6}, &frame) == ARGAND_RESULT_OK;
}

/* A key the host sends, and whether somebody took it. */
static bool taken(uint32_t code, uint32_t modifiers, const char *text, const ArgandDispatchPolicy *policy)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = argand_scene_time(scene), .data.key = {.key = code, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}};
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &event, (ArgandByteView){text, text ? strlen(text) : 0}, policy, &routed) == ARGAND_RESULT_OK);
    return routed.consumed;
}

static void keys(void)
{
    /* The names of keys, in the one way each is written. */
    static const struct { const char *event, *key, *modifiers, *text; } named[] = {
        {"/key/b", "b", "", "b"}, {"/key/B", "b", "\"shift\"", "B"}, {"/key/B", "b", "\"shift\"", NULL}, {"/key/B", "b", "\"caps-lock\"", NULL},
        {"/key/b", "b", "\"shift\",\"caps-lock\"", NULL}, {"/key/?", "?", "", "?"}, {"/key/?", "/", "\"shift\"", "?"}, {"/key/+", "+", "", "+"},
        {"/key/slash", "/", "", "/"}, {"/key/space", " ", "", " "}, {"/key/ctrl+s", "s", "\"control\"", NULL}, {"/key/ctrl+shift+s", "s", "\"shift\",\"control\"", NULL},
        {"/key/ctrl++", "+", "\"control\"", NULL}, {"/key/ctrl+alt+x", "x", "\"alt\",\"control\"", NULL}, {"/key/alt+space", " ", "\"alt\"", NULL},
        {"/key/f3", "f3", "", NULL}, {"/key/shift+f3", "f3", "\"shift\"", NULL}, {"/key/f3", "f3", "\"num-lock\"", NULL}, {"/key/page-up", "page-up", "", NULL},
        {"/key/super+hyper+meta+left", "left", "\"meta\",\"hyper\",\"super\"", NULL}, {"/key/\u00e4", "\u00e4", "", "\u00e4"}, {"/key/escape", "escape", "", NULL},
    };
    for (size_t i = 0; i < sizeof named / sizeof *named; i++) {
        fresh();
        count(1, named[i].event, "/n", "");
        CHECK(key(named[i].key, named[i].modifiers, named[i].text));
        if (number("/n") != 1) { fprintf(stderr, "scene events consumer: %s was not raised by %s [%s]\n", named[i].event, named[i].key, named[i].modifiers); exit(EXIT_FAILURE); }
    }
    /* A key with more held is another key, and only the press counts. */
    fresh();
    count(1, "/key/s", "/s", "");
    count(2, "/key/f3", "/f3", "");
    CHECK(key("s", "\"control\"", NULL) && key("s", "\"shift\"", "S") && key("f3", "\"alt\"", NULL) && number("/s") == 0 && number("/f3") == 0);
    CHECK(ok("{\"op\":\"key\",\"key\":\"f3\",\"state\":\"repeat\"}") && ok("{\"op\":\"key\",\"key\":\"f3\",\"state\":\"release\"}") && number("/f3") == 0);

    /* Only a key that a rule names is an event: the list of events does not fill with the others. */
    CHECK(key("q", "", "q") && key("f4", "", NULL) && !written(argand_scene_info, "/key/q") && !written(argand_scene_info, "/key/f4"));
    CHECK(key("s", "", "s") && written(argand_scene_info, "\"event\":\"/key/s\""));

    /* Hosts tell a typed key in three ways, and each is one press: with its text, as the key and then the text, as the
     * text alone. */
    fresh();
    count(1, "/key/b", "/b", "");
    count(2, "/key/!", "/bang", "");
    CHECK(key("b", "", "b") && number("/b") == 1);
    CHECK(key("b", "", NULL) && typed("b") && number("/b") == 2);
    CHECK(typed("b") && number("/b") == 3);
    CHECK(key("b", "", NULL) && key("b", "", NULL) && number("/b") == 5);
    CHECK(key("1", "\"shift\"", NULL) && number("/bang") == 0 && typed("!") && number("/bang") == 1);
    CHECK(typed("bb") && number("/b") == 5);
    /* A held key comes as repeats, with their text. */
    CHECK(ok("{\"op\":\"key\",\"key\":\"b\",\"state\":\"repeat\"}") && typed("b") && number("/b") == 5);

    /* The part with the focus has the first say. */
    static const char field[] = "[{\"op\":\"panel\",\"id\":\"root\"},{\"op\":\"prompt\",\"id\":\"p\",\"parent\":\"root\"},{\"op\":\"focus\",\"id\":\"p\"}]";
    fresh();
    count(1, "/key/b", "/b", "");
    count(2, "/key/left", "/left", "");
    count(3, "/key/ctrl+s", "/save", "");
    CHECK(ok(field) && drawn());
    CHECK(key("b", "", "b") && number("/b") == 0);
    CHECK(key("b", "", NULL) && typed("b") && number("/b") == 0 && typed("b") && number("/b") == 0);
    CHECK(key("left", "", NULL) && number("/left") == 0);
    CHECK(key("s", "\"control\"", NULL) && number("/save") == 1);
    CHECK(argand_tree_set_focus(argand_scene_tree(scene), (ArgandNodeId){0}) == ARGAND_RESULT_OK);
    CHECK(key("b", "", "b") && key("b", "", NULL) && typed("b") && number("/b") == 2 && key("left", "", NULL) && number("/left") == 1);

    /* A rule that wants its key also while a part takes it. */
    fresh();
    count(1, "/key/ctrl+home", "/also", ",\"whileTyping\":true");
    count(2, "/key/ctrl+home", "/not", "");
    CHECK(ok(field) && drawn() && taken(ARGAND_KEY_HOME, ARGAND_MOD_CONTROL, NULL, NULL) && number("/also") == 1 && number("/not") == 0);
    CHECK(written(argand_scene_snapshot, "\"whileTyping\":true"));
    char *snapshot = text_of(argand_scene_snapshot);
    CHECK(argand_scene_restore(scene, (ArgandByteView){snapshot, strlen(snapshot)}) == ARGAND_RESULT_OK);
    char *again = text_of(argand_scene_snapshot);
    CHECK(!strcmp(snapshot, again));
    free(snapshot);
    free(again);
    CHECK(argand_tree_set_focus(argand_scene_tree(scene), (ArgandNodeId){0}) == ARGAND_RESULT_OK && taken(ARGAND_KEY_HOME, ARGAND_MOD_CONTROL, NULL, NULL));
    CHECK(number("/also") == 2 && number("/not") == 1);

    /* The host learns that a rule took the key; a key the program keeps for itself reaches no rule. */
    fresh();
    count(1, "/key/q", "/q", "");
    count(2, "/key/ctrl+q", "/quit", ",\"whileTyping\":true");
    CHECK(taken('q', 0, "q", NULL) && !taken('w', 0, "w", NULL) && number("/q") == 1);
    const ArgandKeyChord own = {.key = 'q', .modifiers = ARGAND_MOD_CONTROL};
    const ArgandDispatchPolicy policy = {.reserved = &own, .reserved_count = 1};
    CHECK(!taken('q', ARGAND_MOD_CONTROL, NULL, &policy) && number("/quit") == 0 && taken('q', ARGAND_MOD_CONTROL, NULL, NULL) && number("/quit") == 1);

    /* A program can send the same event. */
    CHECK(ok("{\"op\":\"emit-intent\",\"event\":\"/key/ctrl+q\"}") && number("/quit") == 2);

    /* Refused, with the way it is written. */
    static const struct { const char *event, *why; } wrong[] = {
        {"/key/control+s", "/key/ctrl+s"}, {"/key/shift+ctrl+s", "/key/ctrl+shift+s"}, {"/key/ctrl+S", "/key/ctrl+s"}, {"/key/shift+b", "/key/B"},
        {"/key/ctrl+", "key"}, {"/key/+b", "key"}, {"/key/ctrl+nokey", "key"}, {"/key/ctrl+ctrl+s", "/key/ctrl+s"}, {"/key/shift+space", "/key/space"},
        {"/key/ ", "/key/space"}, {"/key/ctrl+/", "/key/ctrl+slash"}, {"/key/shift+1", "key"}, {"/app/a+b", "path"}, {"/key/F3+", "key"},
    };
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        char json[256];
        (void)snprintf(json, sizeof json, "{\"op\":\"trigger\",\"id\":9,\"event\":\"%s\",\"whenExpression\":true,\"commands\":[]}", wrong[i].event);
        if (send(json) == ARGAND_RESULT_OK || !says(wrong[i].why)) {
            fprintf(stderr, "scene events consumer: %s: %s\n", wrong[i].event, argand_scene_error(scene));
            exit(EXIT_FAILURE);
        }
    }
    CHECK(refused("{\"op\":\"emit-intent\",\"event\":\"/key/shift+b\"}", "event"));
    /* While typing: only keys that type nothing. */
    CHECK(refused("{\"op\":\"trigger\",\"id\":9,\"event\":\"/key/b\",\"whenExpression\":true,\"commands\":[],\"whileTyping\":true}", "whileTyping"));
    CHECK(refused("{\"op\":\"trigger\",\"id\":9,\"event\":\"/key/left\",\"whenExpression\":true,\"commands\":[],\"whileTyping\":true}", "whileTyping"));
    CHECK(refused("{\"op\":\"trigger\",\"id\":9,\"event\":\"/app/x\",\"whenExpression\":true,\"commands\":[],\"whileTyping\":true}", "whileTyping"));
    CHECK(ok("{\"op\":\"trigger\",\"id\":9,\"event\":\"/key/f5\",\"whenExpression\":true,\"commands\":[],\"whileTyping\":true}"));
    /* Paths that were allowed before still are, whatever they mean to their program. */
    CHECK(ok("{\"op\":\"trigger\",\"id\":9,\"event\":\"/key/my-own.thing\",\"whenExpression\":true,\"commands\":[]}") && ok("{\"op\":\"emit-intent\",\"event\":\"/key/my-own.thing\"}"));
}

/* ---- clicks ---- */

static bool pointer(const char *kind, int x, int y, const char *more)
{
    char json[192];
    (void)snprintf(json, sizeof json, "{\"op\":\"pointer\",\"kind\":\"%s\",\"x\":%d,\"y\":%d%s}", kind, x, y, more);
    return ok(json);
}
/* A key as a host gives it that has Tab go round. */
static bool tab(uint32_t code)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = code}};
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    ArgandDispatchResult out;
    return argand_scene_dispatch(scene, &event, (ArgandByteView){0}, &policy, &out) == ARGAND_RESULT_OK && out.consumed && drawn();
}
static bool click(int x, int y) { return pointer("down", x, y, "") && pointer("up", x, y, ""); }
static const char *focused(void)
{
    static char id[64];
    char *live = text_of(argand_scene_snapshot), *at = strstr(live, "\"focus\":\"");
    id[0] = 0;
    if (at) (void)sscanf(at + 9, "%63[^\"]", id);
    free(live);
    return id;
}

/* A label on row 0, a button on row 1, and only the panel below. */
static const char page[] =
    "[{\"op\":\"panel\",\"id\":\"card\"},{\"op\":\"box\",\"id\":\"col\",\"parent\":\"card\",\"kind\":\"column\"},"
    "{\"op\":\"label\",\"id\":\"boat\",\"parent\":\"col\",\"text\":\"Tern\"},{\"op\":\"button\",\"id\":\"go\",\"parent\":\"col\",\"label\":\"Go\"}]";

static void clicks(void)
{
    /* On the part itself, with the cell. */
    fresh();
    CHECK(ok(page));
    count(1, "/element/boat/clicked", "/boat", "");
    CHECK(drawn() && click(3, 0) && number("/boat") == 1 && !strcmp(focused(), "boat"));
    CHECK(written(argand_scene_info, "\"event\":\"/element/boat/clicked\"") && written(argand_scene_info, "\"column\":3") && written(argand_scene_info, "\"row\":0"));
    /* Press here and release there is no click; nor is another button, or a press that was cancelled. */
    CHECK(pointer("down", 3, 0, "") && pointer("up", 3, 3, "") && number("/boat") == 1);
    CHECK(pointer("down", 3, 3, "") && pointer("up", 3, 0, "") && number("/boat") == 1);
    CHECK(pointer("down", 3, 0, ",\"button\":\"secondary\"") && pointer("up", 3, 0, ",\"button\":\"secondary\"") && number("/boat") == 1);
    CHECK(pointer("down", 3, 0, "") && ok("{\"op\":\"pointer\",\"kind\":\"cancel\"}") && number("/boat") == 1);
    CHECK(click(3, 0) && number("/boat") == 2);
    /* Two pointers are two presses. */
    CHECK(pointer("down", 3, 0, ",\"id\":7") && pointer("down", 3, 3, ",\"id\":8") && pointer("up", 3, 0, ",\"id\":8") && number("/boat") == 2);
    CHECK(pointer("up", 3, 0, ",\"id\":7") && number("/boat") == 3);
    /* The part and the values can change between press and release. */
    CHECK(pointer("down", 3, 0, "") && ok("{\"op\":\"label\",\"id\":\"boat\",\"text\":\"Kite\"}") && drawn());
    const double before = number("/boat");
    CHECK(pointer("up", 3, 0, "") && number("/boat") == before + 1);

    /* Enter on it is the same, and is not also the key. */
    count(2, "/key/enter", "/enter", "");
    CHECK(key("enter", "", NULL) && number("/boat") == before + 2 && number("/enter") == 0);
    CHECK(ok("{\"op\":\"key\",\"key\":\"enter\",\"state\":\"repeat\"}") && number("/boat") == before + 2);
    CHECK(argand_tree_set_focus(argand_scene_tree(scene), (ArgandNodeId){0}) == ARGAND_RESULT_OK && key("enter", "", NULL) && number("/enter") == 1);

    /* So is Space, which types nothing on it. */
    count(3, "/key/space", "/space", "");
    CHECK(click(3, 0) && number("/boat") == before + 3 && key(" ", "", NULL) && number("/boat") == before + 4 && number("/space") == 0);

    /* And so they are where Tab came to it, a program that lets the tree have Tab says: once each, for the part or the one around it. */
    fresh();
    CHECK(ok(page));
    count(1, "/element/boat/clicked", "/boat", "");
    count(2, "/element/go/activated", "/go", "");
    CHECK(drawn() && tab(ARGAND_KEY_TAB) && !strcmp(focused(), "boat"));
    CHECK(tab(ARGAND_KEY_ENTER) && number("/boat") == 1 && tab(' ') && number("/boat") == 2);
    CHECK(tab(ARGAND_KEY_TAB) && !strcmp(focused(), "go") && tab(ARGAND_KEY_ENTER) && number("/go") == 1 && tab(' ') && number("/go") == 2 && number("/boat") == 2);

    /* The nearest part outward that has a rule; a control keeps its own. */
    fresh();
    CHECK(ok(page));
    count(1, "/element/card/clicked", "/card", "");
    count(2, "/element/go/activated", "/go", "");
    CHECK(drawn() && click(3, 0) && number("/card") == 1 && click(3, 3) && number("/card") == 2 && !strcmp(focused(), "card"));
    CHECK(click(3, 1) && number("/go") == 1 && number("/card") == 2);
    count(3, "/element/boat/clicked", "/boat", "");
    CHECK(drawn() && click(3, 0) && number("/boat") == 1 && number("/card") == 2);

    /* Without the rule there is no event, no focus, and the part is as it was. */
    fresh();
    CHECK(ok(page) && drawn() && click(3, 0) && !written(argand_scene_info, "clicked") && !focused()[0]);
    count(1, "/element/boat/clicked", "/boat", "");
    CHECK(drawn() && click(3, 0) && number("/boat") == 1 && !strcmp(focused(), "boat"));
    CHECK(ok("{\"op\":\"remove-trigger\",\"id\":1}") && drawn() && !focused()[0] && click(3, 0) && !focused()[0]);

    /* What the document says of the part comes before. */
    fresh();
    CHECK(ok(page) && ok("{\"op\":\"label\",\"id\":\"boat\",\"focusable\":false}"));
    count(1, "/element/boat/clicked", "/boat", "");
    CHECK(drawn() && click(3, 0) && number("/boat") == 1 && !focused()[0]);
    CHECK(ok("{\"op\":\"label\",\"id\":\"boat\",\"hitTestable\":false}") && drawn() && click(3, 0) && number("/boat") == 1);

    /* A part made after its rule, made again, and put back from a snapshot. */
    fresh();
    count(1, "/element/boat/clicked", "/boat", "");
    CHECK(ok(page) && drawn() && click(3, 0) && number("/boat") == 1);
    CHECK(ok("{\"op\":\"remove\",\"id\":\"boat\"}") && ok("{\"op\":\"label\",\"id\":\"boat\",\"parent\":\"col\",\"text\":\"Tern\"}") && drawn());
    CHECK(click(3, 1) && number("/boat") == 2);
    char *snapshot = text_of(argand_scene_snapshot);
    CHECK(argand_scene_restore(scene, (ArgandByteView){snapshot, strlen(snapshot)}) == ARGAND_RESULT_OK);
    free(snapshot);
    CHECK(drawn() && click(3, 1) && number("/boat") == 3 && !strcmp(focused(), "boat"));
}

/* ---- words ---- */

static ArgandResult read_harbour(void *user, uint32_t row, ArgandTableSort sort, ArgandByteView *cells, uint32_t count)
{
    static const char *const boats[] = {"Heron", "Tern", "Wren"};
    (void)user;
    (void)sort;
    if (row > 1 || count != 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    cells[0] = (ArgandByteView){boats[row], strlen(boats[row])};
    cells[1] = (ArgandByteView){"40", 2};
    return ARGAND_RESULT_OK;
}

/* A rule that keeps what an event says in /said. */
static void keep(const char *event, const char *from)
{
    char text[512];
    (void)snprintf(text, sizeof text,
                   "[{\"op\":\"define\",\"path\":\"/said\",\"type\":\"string\",\"value\":\"nothing\"},{\"op\":\"trigger\",\"id\":1,\"event\":\"%s\","
                   "\"whenExpression\":true,\"target\":\"/said\",\"expression\":{\"intentPath\":\"%s\"}}]", event, from);
    CHECK(ok(text));
}
static bool said(const char *text)
{
    char part[256];
    (void)snprintf(part, sizeof part, "\"/said\":\"%s\"", text);
    return written(argand_scene_info, part);
}

/* What a rule's commands work out may read the event that fired the rule. */
static void passed_on(void)
{
    fresh();
    CHECK(ok("[{\"op\":\"define\",\"path\":\"/said\",\"type\":\"string\",\"value\":\"nothing\"},{\"op\":\"define\",\"path\":\"/n\"},"
             "{\"op\":\"trigger\",\"id\":1,\"event\":\"/app/in\",\"whenExpression\":true,\"commands\":["
             "{\"op\":\"set\",\"path\":\"/said\",\"expression\":{\"intentPath\":\"/name\"}},"
             "{\"op\":\"emit-intent\",\"event\":\"/app/out\",\"value\":{\"expression\":{\"add\":[{\"intentField\":\"value\"},1]}},"
             "\"expression\":{\"object\":{\"boat\":{\"intentPath\":\"/name\"}}}}]},"
             "{\"op\":\"trigger\",\"id\":2,\"event\":\"/app/out\",\"whenExpression\":true,\"target\":\"/n\",\"expression\":{\"intentField\":\"value\"}}]"));
    CHECK(ok("{\"op\":\"emit-intent\",\"event\":\"/app/in\",\"value\":4,\"payload\":{\"name\":\"Tern\"}}"));
    CHECK(said("Tern") && number("/n") == 5 && written(argand_scene_info, "\"payload\":{\"boat\":\"Tern\"}"));
    /* The second event gives its own words, not the first one's. */
    CHECK(ok("{\"op\":\"emit-intent\",\"event\":\"/app/in\",\"value\":-1,\"payload\":{\"name\":\"Wren\"}}"));
    CHECK(said("Wren") && number("/n") == 0 && written(argand_scene_info, "\"payload\":{\"boat\":\"Wren\"}"));
    /* An event that does not say what the rule reads is refused whole. */
    CHECK(!ok("{\"op\":\"emit-intent\",\"event\":\"/app/in\",\"value\":7}") && said("Wren") && number("/n") == 0);

    /* Outside a rule there is no event to read; a value can be. */
    CHECK(ok("{\"op\":\"emit-intent\",\"event\":\"/app/plain\",\"expression\":{\"path\":\"/said\"}}") && written(argand_scene_info, "\"payload\":\"Wren\""));
    CHECK(refused("{\"op\":\"emit-intent\",\"event\":\"/app/plain\",\"expression\":{\"intentPath\":\"/name\"}}", "expression"));
    CHECK(refused("{\"op\":\"emit-intent\",\"event\":\"/app/plain\",\"payload\":1,\"expression\":2}", "payload OR expression"));
    CHECK(refused("{\"op\":\"emit-intent\",\"event\":\"/app/plain\",\"expression\":{\"nonsense\":1}}", "expression"));
    CHECK(refused("{\"op\":\"emit-intent\",\"event\":\"/app/plain\",\"value\":{\"expression\":2000000}}", "value"));
    /* A payload is still taken as it is written. */
    CHECK(ok("{\"op\":\"emit-intent\",\"event\":\"/app/plain\",\"payload\":{\"path\":\"/said\"}}") && written(argand_scene_info, "\"payload\":{\"path\":\"/said\"}"));
}

static void words(void)
{
    static const char list[] = "{\"op\":\"choice\",\"id\":\"boats\",\"entries\":[{\"label\":\"Heron\"},{\"label\":\"T\\u00e9rn \\\"II\\\"\"},{\"label\":\"Wren\"}]}";
    /* The row of a list, the event that was there before otherwise unchanged. */
    fresh();
    CHECK(ok(list));
    keep("/element/boats/choice-changed", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"boats\"}") && drawn() && key("down", "", NULL) && said("T\u00e9rn \\\"II\\\""));
    CHECK(key("down", "", NULL) && said("Wren") && written(argand_scene_info, "\"payload\":{\"text\":\"Wren\"}"));
    /* After its rows changed it is the row that is there now. */
    CHECK(ok("{\"op\":\"choice\",\"id\":\"boats\",\"entries\":[{\"label\":\"Swift\"},{\"label\":\"Gull\"},{\"label\":\"Auk\"}]}") && drawn());
    CHECK(key("up", "", NULL) && said("Gull"));

    /* Nobody asks: the event has its number and nothing else, also for a rule that waits for it. */
    fresh();
    CHECK(ok(list));
    count(1, "/element/boats/choice-changed", "/chosen", "");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"boats\"}") && drawn() && key("down", "", NULL) && number("/chosen") == 1);
    CHECK(written(argand_scene_info, "boats/choice-changed") && !written(argand_scene_info, "\"payload\":{\"text\""));

    /* A tab, a button, an item of a menu two lists down. */
    fresh();
    CHECK(ok("[{\"op\":\"tabs\",\"id\":\"pages\",\"names\":[\"Fleet\",\"Tides\"]},{\"op\":\"label\",\"id\":\"a\",\"parent\":\"pages\",\"text\":\"a\"},"
             "{\"op\":\"label\",\"id\":\"b\",\"parent\":\"pages\",\"text\":\"b\"}]"));
    keep("/element/pages/tab-selected", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"pages\"}") && drawn() && key("right", "", NULL) && said("Tides"));
    fresh();
    CHECK(ok("{\"op\":\"button\",\"id\":\"go\",\"label\":\"Cast off\"}"));
    keep("/element/go/activated", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"go\"}") && drawn() && key("enter", "", NULL) && said("Cast off"));
    fresh();
    CHECK(ok("{\"op\":\"menu\",\"id\":\"menu\",\"items\":[{\"label\":\"File\",\"items\":[{\"label\":\"Open\",\"id\":3},{\"label\":\"Quit\",\"id\":7}]}]}"));
    keep("/element/menu/menu-chosen", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"menu\"}") && drawn() && key("f10", "", NULL) && key("down", "", NULL) && drawn() && key("down", "", NULL) && key("enter", "", NULL));
    CHECK(said("Quit"));

    /* A table: the row as it stands on display, whatever the order, and each of its cells. */
    static const char table[] =
        "{\"op\":\"table\",\"id\":\"fleet\",\"selected\":0,\"sort\":{\"order\":\"descending\",\"column\":0},\"columns\":[{\"title\":\"Boat\",\"width\":8},{\"title\":\"In\",\"width\":4}],"
        "\"rows\":[{\"cells\":[\"Heron\",\"5\"]},{\"cells\":[\"Tern\",\"40\"]},{\"cells\":[\"Wren\",\"90\"]}]}";
    fresh();
    CHECK(ok(table));
    keep("/element/fleet/row-selected", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"fleet\"}") && drawn() && key("down", "", NULL) && said("Tern") && key("down", "", NULL) && said("Heron"));
    fresh();
    CHECK(ok(table));
    keep("/element/fleet/row-selected", "/cells/1");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"fleet\"}") && drawn() && key("down", "", NULL) && said("40"));
    /* Rows that a program reads out, and one that it has no answer for. */
    fresh();
    const ArgandSceneCallback harbour = {.name = "harbour", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))read_harbour, .signature = "table-row"};
    CHECK(argand_scene_register_callback(scene, &harbour) == ARGAND_RESULT_OK);
    CHECK(ok("{\"op\":\"table\",\"id\":\"fleet\",\"selected\":0,\"rowCount\":2,\"readRow\":\"harbour\",\"columns\":[{\"title\":\"Boat\",\"width\":8},{\"title\":\"In\",\"width\":4}]}"));
    keep("/element/fleet/row-selected", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"fleet\"}") && drawn() && key("down", "", NULL) && said("Tern"));
    /* Rows with a name of their own, whatever the order: the words, and beside them which of those rows it is. */
    fresh();
    CHECK(ok("[{\"op\":\"rows\",\"id\":\"log\",\"rows\":[{\"cells\":[\"Heron\",\"5\"]},{\"cells\":[\"Tern\",\"40\"]},{\"cells\":[\"Wren\",\"90\"]}]},"
             "{\"op\":\"table\",\"id\":\"fleet\",\"source\":\"log\",\"selected\":0,\"sort\":{\"order\":\"descending\",\"column\":0},"
             "\"columns\":[{\"title\":\"Boat\",\"width\":8},{\"title\":\"In\",\"width\":4}]}]"));
    keep("/element/fleet/row-selected", "/cells/1");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"fleet\"}") && drawn() && key("down", "", NULL) && said("40"));
    CHECK(written(argand_scene_info, "\"payload\":{\"row\":1,\"text\":\"Tern\",\"cells\":[\"Tern\",\"40\"]}") && key("down", "", NULL) && said("5"));
    /* A row that is not loaded says nothing, and the event is still one. */
    fresh();
    CHECK(ok("{\"op\":\"table\",\"id\":\"fleet\",\"selected\":0,\"rowCount\":9,\"columns\":[{\"title\":\"Boat\",\"width\":8}],\"rows\":[{\"cells\":[\"Heron\"]}]}"));
    keep("/element/fleet/row-selected", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"fleet\"}") && drawn() && key("down", "", NULL) && said(""));

    /* What was typed, line by line and sent; what is private stays so. */
    for (int private = 0; private < 2; private++) {
        fresh();
        CHECK(ok(private ? "{\"op\":\"editor\",\"id\":\"name\",\"lines\":\"single-line\",\"submitOnEnter\":true,\"private\":true}"
                         : "{\"op\":\"editor\",\"id\":\"name\",\"lines\":\"single-line\",\"submitOnEnter\":true}"));
        keep("/element/name/editor-submitted", "/text");
        CHECK(ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && typed("Tern") && said("nothing") && key("enter", "", NULL));
        CHECK(private ? said("") && !written(argand_scene_info, "Tern") : said("Tern"));
    }
    /* Longer than a value may be: its beginning, up to a whole letter, and nothing fails. */
    fresh();
    CHECK(ok("{\"op\":\"editor\",\"id\":\"name\",\"lines\":\"single-line\"}"));
    keep("/element/name/editor-changed", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && typed("ab"));
    for (int i = 0; i < 40; i++)
        CHECK(typed("\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9"
                    "\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9"));
    for (int i = 0; i < 1300; i++) CHECK(typed("\\\""));
    char *info = text_of(argand_scene_info), *at = strstr(info, "\"/said\":\"ab");
    CHECK(at);
    size_t length = 0;
    for (at += 9; at[length] != '"' || at[length - 1] == '\\'; length++) CHECK(at[length]);
    CHECK(length >= 3990 && length <= 4000);
    free(info);

    /* What an event cannot say is refused as it was. */
    fresh();
    CHECK(ok("{\"op\":\"slider\",\"id\":\"wind\",\"maximum\":10}"));
    keep("/element/wind/slider-changed", "/text");
    CHECK(ok("{\"op\":\"focus\",\"id\":\"wind\"}") && drawn() && !key("right", "", NULL) && said("nothing"));
}

int main(void)
{
    timers();
    keys();
    clicks();
    passed_on();
    words();
    argand_scene_destroy(scene);
    return 0;
}
