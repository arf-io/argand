/* Showing and hiding a part by a condition or a command: it is not removed,
 * so it comes back as it was (docs/SCENE.md, "Showing and hiding"). */
#include <argand/component.h>
#include <argand/damage.h>
#include <argand/frame.h>
#include <argand/json.h>
#include <argand/scene.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene shown consumer line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;
static const ArgandFrame *frame;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }
static bool ok(const char *json) { return send(json) == ARGAND_RESULT_OK; }
static bool advance(double seconds) { return argand_scene_advance(scene, (ArgandTimeUs)(seconds * 1e6 + 0.5), ARGAND_MOTION_FULL) == ARGAND_RESULT_OK; }
static bool refused(const char *json, const char *why) { return send(json) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), why); }
static bool drawn(void) { return argand_scene_render(scene, (ArgandCellSize){24, 8}, &frame) == ARGAND_RESULT_OK; }

/* What stands in a row, without the spaces after it. */
static const char *row(int32_t y)
{
    static char text[256];
    size_t at = 0;
    for (int32_t x = 0; x < 24; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    while (at && text[at - 1] == ' ') at--;
    text[at] = 0;
    return text;
}
static bool is(int32_t y, const char *text) { return !strcmp(row(y), text); }
static bool has(int32_t y, const char *text) { return strstr(row(y), text) != NULL; }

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
static const char *focused(void)
{
    static char id[64];
    char *live = text_of(argand_scene_snapshot), *at = strstr(live, "\"focus\":\"");
    id[0] = 0;
    if (at) (void)sscanf(at + 9, "%63[^\"]", id);
    free(live);
    return id;
}
static void back(void)
{
    char *snapshot = text_of(argand_scene_snapshot);
    CHECK(argand_scene_restore(scene, (ArgandByteView){snapshot, strlen(snapshot)}) == ARGAND_RESULT_OK);
    char *again = text_of(argand_scene_snapshot);
    CHECK(!strcmp(snapshot, again));
    free(again);
    free(snapshot);
}
static void fresh(void)
{
    argand_scene_destroy(scene);
    scene = NULL;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
}
static bool key(const char *name, const char *text)
{
    char json[128];
    (void)snprintf(json, sizeof json, "{\"op\":\"key\",\"key\":\"%s\"%s%s%s}", name, text ? ",\"text\":\"" : "", text ? text : "", text ? "\"" : "");
    return ok(json);
}
static bool set(const char *path, const char *value)
{
    char json[128];
    (void)snprintf(json, sizeof json, "{\"op\":\"set\",\"path\":\"%s\",\"value\":%s}", path, value);
    return ok(json);
}

/* Three lines in a column; the second one stands while /wind is over 30. */
#define WINDY "\"shownWhen\":{\"expression\":{\"greaterThan\":[{\"path\":\"/wind\"},30]}}"
static const char lines[] =
    "[{\"op\":\"define\",\"path\":\"/wind\"},{\"op\":\"box\",\"id\":\"col\",\"kind\":\"column\"},"
    "{\"op\":\"label\",\"id\":\"a\",\"parent\":\"col\",\"text\":\"one\"},"
    "{\"op\":\"label\",\"id\":\"b\",\"parent\":\"col\",\"text\":\"two\"," WINDY "},"
    "{\"op\":\"label\",\"id\":\"c\",\"parent\":\"col\",\"text\":\"three\"}]";

static void places(void)
{
    /* Its place stays empty. */
    fresh();
    CHECK(ok(lines) && drawn() && is(0, "one") && is(1, "") && is(2, "three"));
    CHECK(set("/wind", "31") && drawn() && is(1, "two") && is(2, "three"));
    CHECK(set("/wind", "30") && drawn() && is(1, "") && is(2, "three"));
    CHECK(written(argand_scene_info, "\"shown\":false"));
    /* Or the others move up, and the gap goes with it. */
    CHECK(ok("[{\"op\":\"box\",\"id\":\"col\",\"gap\":1},{\"op\":\"label\",\"id\":\"b\",\"hiddenSpace\":\"close\"}]"));
    CHECK(drawn() && is(0, "one") && is(1, "") && is(2, "three") && is(4, ""));
    CHECK(set("/wind", "40") && drawn() && is(0, "one") && is(2, "two") && is(4, "three"));
    CHECK(set("/wind", "0") && drawn() && is(2, "three"));
    CHECK(ok("{\"op\":\"label\",\"id\":\"b\",\"hiddenSpace\":\"keep\"}") && drawn() && is(2, "") && is(4, "three"));

    /* In a row, each place keeps the size that was said for it, by its number. */
    fresh();
    CHECK(ok("[{\"op\":\"box\",\"id\":\"r\",\"kind\":\"row\",\"items\":[{\"columns\":{\"min\":4}},{\"columns\":{\"min\":6}},{\"columns\":{\"min\":8}}]},"
             "{\"op\":\"label\",\"id\":\"a\",\"parent\":\"r\",\"text\":\"A\"},{\"op\":\"label\",\"id\":\"b\",\"parent\":\"r\",\"text\":\"B\",\"shownWhen\":false,\"hiddenSpace\":\"close\"},"
             "{\"op\":\"label\",\"id\":\"c\",\"parent\":\"r\",\"text\":\"C\"},{\"op\":\"label\",\"id\":\"d\",\"parent\":\"r\",\"text\":\"D\"}]"));
    CHECK(drawn() && is(0, "A   C       D"));
    CHECK(ok("{\"op\":\"label\",\"id\":\"b\",\"shownWhen\":true}") && drawn() && is(0, "A   B     C       D"));
    /* All of them gone. */
    CHECK(ok("[{\"op\":\"hide\",\"id\":\"a\"},{\"op\":\"hide\",\"id\":\"b\"},{\"op\":\"hide\",\"id\":\"c\"},{\"op\":\"hide\",\"id\":\"d\"},"
             "{\"op\":\"label\",\"id\":\"a\",\"hiddenSpace\":\"close\"},{\"op\":\"label\",\"id\":\"c\",\"hiddenSpace\":\"close\"},{\"op\":\"label\",\"id\":\"d\",\"hiddenSpace\":\"close\"}]"));
    CHECK(drawn() && is(0, ""));

    /* With everything inside it, the root too. */
    fresh();
    CHECK(ok(lines) && ok("{\"op\":\"hide\",\"id\":\"col\"}") && drawn() && is(0, "") && is(2, ""));
    CHECK(ok("{\"op\":\"label\",\"id\":\"a\",\"text\":\"uno\"}") && drawn() && is(0, ""));
    CHECK(ok("{\"op\":\"show\",\"id\":\"col\"}") && drawn() && is(0, "uno") && is(1, "") && is(2, "three"));
}

/* A field, two buttons and a line that is no control. */
static const char desk[] =
    "[{\"op\":\"box\",\"id\":\"col\",\"kind\":\"column\"},{\"op\":\"button\",\"id\":\"one\",\"parent\":\"col\",\"label\":\"One\"},"
    "{\"op\":\"prompt\",\"id\":\"name\",\"parent\":\"col\"},{\"op\":\"label\",\"id\":\"l\",\"parent\":\"col\",\"text\":\"line\"},"
    "{\"op\":\"button\",\"id\":\"two\",\"parent\":\"col\",\"label\":\"Two\"}]";

static void as_it_was(void)
{
    /* What was typed is there again, and typing goes on where it was. */
    fresh();
    CHECK(ok(desk) && drawn() && ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && !strcmp(focused(), "name"));
    CHECK(key("h", "h") && key("i", "i") && drawn() && has(1, "hi"));
    CHECK(ok("{\"op\":\"hide\",\"id\":\"name\"}") && drawn() && !has(1, "hi"));
    /* Focus goes to the next that takes it, and does not jump back. */
    CHECK(!strcmp(focused(), "two") && key("z", "z"));
    CHECK(ok("{\"op\":\"show\",\"id\":\"name\"}") && drawn() && has(1, "hi") && !has(1, "z") && !strcmp(focused(), "two"));
    CHECK(ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && key("o", "o") && drawn() && has(1, "hio"));
    /* Without a next, the one before; without any, none. */
    CHECK(ok("{\"op\":\"focus\",\"id\":\"two\"}") && drawn() && ok("{\"op\":\"hide\",\"id\":\"two\"}") && drawn() && !strcmp(focused(), "name"));
    CHECK(ok("[{\"op\":\"hide\",\"id\":\"one\"},{\"op\":\"hide\",\"id\":\"name\"}]") && drawn() && !focused()[0]);
    /* One that comes as the other goes is a next one too: a page that turns. */
    fresh();
    CHECK(ok(desk) && ok("{\"op\":\"hide\",\"id\":\"two\"}") && drawn() && ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn());
    CHECK(ok("[{\"op\":\"hide\",\"id\":\"name\"},{\"op\":\"show\",\"id\":\"two\"}]") && drawn() && !strcmp(focused(), "two"));

    /* Not reached by Tab or by the pointer, nor by a focus command. */
    fresh();
    CHECK(ok(desk) && ok("{\"op\":\"hide\",\"id\":\"name\"}") && drawn() && ok("{\"op\":\"focus\",\"id\":\"one\"}") && drawn());
    ArgandTree *tree = argand_scene_tree(scene);
    CHECK(argand_tree_focus_advance(tree, false) == ARGAND_RESULT_OK && !strcmp(focused(), "two"));
    CHECK(argand_tree_focus_advance(tree, false) == ARGAND_RESULT_OK && !strcmp(focused(), "one"));
    CHECK(ok("{\"op\":\"pointer\",\"kind\":\"down\",\"x\":2,\"y\":1}") && ok("{\"op\":\"pointer\",\"kind\":\"up\",\"x\":2,\"y\":1}") && strcmp(focused(), "name"));
    CHECK(ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && strcmp(focused(), "name"));

    /* A press on it is let go. */
    CHECK(ok("{\"op\":\"pointer\",\"kind\":\"down\",\"x\":2,\"y\":0}") && argand_tree_capture(argand_scene_tree(scene), 1).tree);
    CHECK(ok("{\"op\":\"hide\",\"id\":\"one\"}") && drawn() && !argand_tree_capture(argand_scene_tree(scene), 1).tree);
    CHECK(ok("{\"op\":\"show\",\"id\":\"one\"}") && drawn() && ok("{\"op\":\"pointer\",\"kind\":\"up\",\"x\":2,\"y\":0}"));
    CHECK(!written(argand_scene_info, "/element/one/activated"));

    /* From the start: what was typed is gone, its place among the others is not. */
    fresh();
    CHECK(ok(desk) && drawn() && ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && key("h", "h") && drawn() && has(1, "h"));
    CHECK(ok("{\"op\":\"hide\",\"id\":\"name\"}") && drawn() && ok("{\"op\":\"show\",\"id\":\"name\",\"fromStart\":true}") && drawn());
    CHECK(!has(1, "h") && is(2, "line") && has(0, "One") && has(3, "Two"));
    /* With what is in it, and the root as well; what is refused with it changes nothing. */
    fresh();
    CHECK(ok(desk) && advance(2) && drawn() && ok("{\"op\":\"focus\",\"id\":\"name\"}") && drawn() && key("h", "h") && drawn() && has(1, "h"));
    CHECK(send("[{\"op\":\"show\",\"id\":\"col\",\"fromStart\":true},{\"op\":\"label\",\"id\":\"l\",\"text\":7}]") != ARGAND_RESULT_OK && drawn() && has(1, "h"));
    CHECK(send("[{\"op\":\"show\",\"id\":\"name\",\"fromStart\":true},{\"op\":\"label\",\"id\":\"l\",\"text\":7}]") != ARGAND_RESULT_OK && drawn() && has(1, "h"));
    CHECK(ok("{\"op\":\"show\",\"id\":\"col\",\"fromStart\":true}") && drawn() && !has(1, "h") && is(2, "line") && has(3, "Two") && advance(2.5) && drawn());
}

static void both(void)
{
    /* There only when the condition and the rule both allow it. */
    fresh();
    CHECK(ok(lines) && set("/wind", "50") && drawn() && is(1, "two"));
    CHECK(ok("{\"op\":\"hide\",\"id\":\"b\"}") && drawn() && is(1, "") && set("/wind", "0") && ok("{\"op\":\"show\",\"id\":\"b\"}") && drawn() && is(1, ""));
    CHECK(set("/wind", "50") && drawn() && is(1, "two"));
    /* From a rule, and hiding what is hidden is no mistake. */
    CHECK(ok("{\"op\":\"trigger\",\"id\":1,\"event\":\"/key/h\",\"whenExpression\":true,\"commands\":[{\"op\":\"hide\",\"id\":\"b\"}]}"));
    CHECK(key("h", "h") && drawn() && is(1, "") && key("h", "h") && drawn() && is(1, ""));
    /* A command that fails leaves it as it was, whichever way it was. */
    CHECK(send("[{\"op\":\"show\",\"id\":\"b\"},{\"op\":\"label\",\"id\":\"a\",\"text\":7}]") != ARGAND_RESULT_OK && drawn() && is(1, ""));
    CHECK(ok("{\"op\":\"show\",\"id\":\"b\"}") && drawn() && is(1, "two"));
    CHECK(send("[{\"op\":\"hide\",\"id\":\"b\"},{\"op\":\"label\",\"id\":\"b\",\"material\":\"none\"}]") != ARGAND_RESULT_OK && drawn() && is(1, "two"));
    /* An answer that is no yes or no undoes the change that asked for it, and the tree is as it was. */
    CHECK(ok("{\"op\":\"define\",\"path\":\"/says\",\"type\":\"json\",\"value\":true}"));
    CHECK(ok("{\"op\":\"label\",\"id\":\"c\",\"shownWhen\":{\"expression\":{\"path\":\"/says\"}}}") && drawn() && is(2, "three"));
    CHECK(refused("[{\"op\":\"hide\",\"id\":\"a\"},{\"op\":\"set\",\"path\":\"/says\",\"value\":3}]", "shownWhen") && drawn() && is(0, "one") && is(2, "three"));
    CHECK(ok("{\"op\":\"set\",\"path\":\"/says\",\"value\":false}") && drawn() && is(2, ""));
    /* A part it reads: another one of the same screen. */
    CHECK(ok("{\"op\":\"label\",\"id\":\"c\",\"shownWhen\":{\"expression\":{\"equal\":[{\"element\":\"a\",\"field\":\"text\"},\"yes\"]}}}") && drawn() && is(2, ""));
    CHECK(ok("{\"op\":\"label\",\"id\":\"a\",\"text\":\"yes\"}") && drawn() && is(2, "three"));
    CHECK(refused("{\"op\":\"remove\",\"id\":\"a\"}", "not there") && drawn() && is(0, "yes") && is(2, "three"));

    CHECK(refused("{\"op\":\"hide\",\"id\":\"nobody\"}", "id"));
    CHECK(refused("{\"op\":\"label\",\"id\":\"a\",\"shownWhen\":\"often\"}", "shownWhen"));
    CHECK(refused("{\"op\":\"label\",\"id\":\"a\",\"hiddenSpace\":\"shrink\"}", "hiddenSpace"));
    CHECK(refused("{\"op\":\"label\",\"id\":\"a\",\"shownAfterUs\":-1}", "shownAfterUs"));
    CHECK(refused("{\"op\":\"label\",\"id\":\"a\",\"shownWhen\":{\"expression\":{\"path\":\"/nowhere\"}}}", "shownWhen"));
    CHECK(refused("{\"op\":\"remove-value\",\"path\":\"/wind\"}", ""));
}

/* At least so long: the answer has to hold before the part follows it. */
static void held(void)
{
    for (int way = 0; way < 2; way++) {
        fresh();
        CHECK(ok(lines) && ok("{\"op\":\"label\",\"id\":\"b\",\"shownAfterUs\":2000000}") && advance(1));
        CHECK(set("/wind", "31") && drawn() && is(1, "") && advance(2.5) && drawn() && is(1, ""));
        /* A dip of a moment starts it again. */
        CHECK(set("/wind", "29") && set("/wind", "31"));
        CHECK(advance(4.4) && drawn() && is(1, "") && advance(4.6) && drawn() && is(1, "two"));
        CHECK(set("/wind", "29") && advance(4.7) && set("/wind", "31") && advance(4.8) && set("/wind", "29"));
        if (way) back();
        CHECK(advance(6.7) && drawn() && is(1, "two") && advance(6.9) && drawn() && is(1, ""));
    }
    /* By the clock, on the same step whether the time comes in one piece or in many. */
    for (int way = 0; way < 2; way++) {
        fresh();
        CHECK(ok(lines) && ok("{\"op\":\"label\",\"id\":\"b\",\"shownAfterUs\":500000,\"shownWhen\":{\"expression\":{\"greaterThan\":[{\"time\":\"s\"},1]}}}"));
        if (way) CHECK(advance(1.52));
        else for (int f = 1; f <= 91; f++) CHECK(advance(f / 60.0));
        CHECK(advance(1.52) && drawn() && is(1, "two"));
        fresh();
        CHECK(ok(lines) && ok("{\"op\":\"label\",\"id\":\"b\",\"shownAfterUs\":500000,\"shownWhen\":{\"expression\":{\"greaterThan\":[{\"time\":\"s\"},1]}}}"));
        if (way) CHECK(advance(1.49));
        else for (int f = 1; f <= 89; f++) CHECK(advance(f / 60.0));
        CHECK(advance(1.49) && drawn() && is(1, ""));
    }
}

/* Its own time goes on, and it asks for no frames. (One that keeps its place is measured when its text changes: the
 * place may be another one then.) */
static void quiet(void)
{
    fresh();
    CHECK(ok("[{\"op\":\"box\",\"id\":\"col\",\"kind\":\"column\",\"items\":[{},{},{\"rows\":{\"max\":1,\"bounded\":true}}]},{\"op\":\"label\",\"id\":\"a\",\"parent\":\"col\",\"text\":\"one\"},"
             "{\"op\":\"label\",\"id\":\"t\",\"parent\":\"col\",\"hiddenSpace\":\"close\",\"text\":{\"expression\":{\"text\":{\"floor\":{\"time\":\"s\"}}}}},"
             "{\"op\":\"text-effect\",\"id\":\"s\",\"parent\":\"col\",\"text\":\"moving\",\"transition\":\"direct-ink\",\"doneUs\":60000000,\"frameUs\":50000}]"));
    CHECK(advance(1) && drawn() && is(1, "1") && advance(2) && drawn() && is(1, "2"));
    ArgandTree *tree = argand_scene_tree(scene);
    CHECK(argand_tree_next_update(tree).scheduled);
    CHECK(ok("[{\"op\":\"hide\",\"id\":\"t\"},{\"op\":\"hide\",\"id\":\"s\"}]") && drawn() && is(1, "") && !argand_tree_next_update(tree).scheduled);
    ArgandDamageView before, after;
    CHECK(argand_tree_damage(tree, &before) == ARGAND_RESULT_OK);
    for (int f = 0; f < 60; f++) CHECK(advance(3 + f / 20.0) && drawn());
    CHECK(argand_tree_damage(tree, &after) == ARGAND_RESULT_OK && after.generation == before.generation);
    CHECK(ok("[{\"op\":\"show\",\"id\":\"t\"},{\"op\":\"show\",\"id\":\"s\"}]") && drawn() && is(1, "5") && argand_tree_next_update(tree).scheduled);
    CHECK(advance(7) && drawn() && is(1, "7"));
}

static void kept_in_a_snapshot(void)
{
    fresh();
    CHECK(ok(lines) && set("/wind", "50") && ok("{\"op\":\"hide\",\"id\":\"b\"}") && drawn() && is(1, ""));
    back();
    CHECK(drawn() && is(1, "") && is(2, "three") && ok("{\"op\":\"show\",\"id\":\"b\"}") && drawn() && is(1, "two"));
    /* A scene that hides nothing says nothing of it. */
    fresh();
    CHECK(ok("{\"op\":\"label\",\"id\":\"a\",\"text\":\"one\"}") && !written(argand_scene_snapshot, "shown") && !written(argand_scene_info, "shown"));
    back();
    /* The operation is made again as a whole: hidden parts of a scene that is reset are not remembered. */
    CHECK(ok("{\"op\":\"hide\",\"id\":\"a\"}") && ok("{\"op\":\"reset\"}") && ok("{\"op\":\"label\",\"id\":\"a\",\"text\":\"one\"}") && drawn() && is(0, "one"));
}

int main(void)
{
    places();
    as_it_was();
    both();
    held();
    quiet();
    kept_in_a_snapshot();
    argand_scene_destroy(scene);
    return 0;
}
