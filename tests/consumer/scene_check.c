/* The scene runner's tests of screens (examples/scene-json/check.h): what holds, what does not, and what is no test.
 * scene_check FOLDER writes its files there. */
#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene check line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const char *folder;

static const char *at(const char *name)
{
    static char path[4][2048];
    static int next;
    char *out = path[next++ % 4];
    snprintf(out, sizeof path[0], "%s/scene-check-%s", folder, name);
    return out;
}

static void put(const char *name, const char *text)
{
    FILE *f = fopen(at(name), "wb");
    CHECK(f && fwrite(text, 1, strlen(text), f) == strlen(text) && !fclose(f));
}

/* A field to type in, a box to tick and a button. The button says so, and counts. */
static const char form[] =
    "{\"size\": [40, 10], \"steps\": [\n"
    " {\"op\": \"define\", \"path\": \"/pressed\", \"value\": 0},\n"
    " {\"op\": \"define\", \"path\": \"/share\", \"value\": 0.1},\n"
    " [{\"op\": \"box\", \"id\": \"page\", \"kind\": \"column\", \"item\": {\"growColumns\": true}},\n"
    "  {\"op\": \"label\", \"id\": \"title\", \"parent\": \"page\", \"text\": \"Settings\", \"foreground\": \"#ffcc00\", \"background\": \"#102030\", \"bold\": true},\n"
    "  {\"op\": \"editor\", \"id\": \"name\", \"parent\": \"page\", \"lines\": \"single-line\"},\n"
    "  {\"op\": \"checkbox\", \"id\": \"loud\", \"parent\": \"page\", \"label\": \"Loud\"},\n"
    "  {\"op\": \"button\", \"id\": \"save\", \"parent\": \"page\", \"label\": \"Save\"},\n"
    "  {\"op\": \"label\", \"id\": \"status\", \"parent\": \"page\", \"text\": \"not saved\", \"foreground\": \"#ffffff\"}],\n"
    " {\"op\": \"trigger\", \"id\": 1, \"event\": \"/element/save/activated\", \"source\": \"/pressed\", \"threshold\": -1,\n"
    "   \"target\": \"/pressed\", \"value\": 1, \"commands\": [{\"op\": \"label\", \"id\": \"status\", \"text\": \"Saved \xe4\xbd\xa0\"}]},\n"
    " {\"advance\": 2000000},\n"
    " {\"op\": \"label\", \"id\": \"title\", \"text\": \"Later\"}]}\n";

static SceneCheck quiet;

static int run(const char *steps, SceneChecked *out)
{
    char text[4096];
    snprintf(text, sizeof text, "{\"scene\": \"scene-check-form.json\", \"steps\": [\n%s]}", steps);
    put("one.test.json", text);
    return scene_check(&quiet, at("one.test.json"), out);
}

static void holds(void)
{
    static const struct { const char *steps; int held; } good[] = {
        {"{\"see\": \"Settings\"}", 1}, {"{\"see\": \"not saved\", \"in\": \"status\"}, {\"unseen\": \"Saved\"}, {\"unseen\": \"Settings\", \"in\": \"status\"}", 3},
        {"{\"click\": \"save\"}, {\"see\": \"Saved \xe4\xbd\xa0\", \"in\": \"status\"}, {\"value\": \"/pressed\", \"is\": 1}", 2},
        {"{\"op\": \"focus\", \"id\": \"name\"}, {\"text\": \"Ada\"}, {\"focus\": \"name\"}, {\"see\": \"Ada\", \"in\": \"name\"}, {\"key\": \"backspace\"}, {\"unseen\": \"Ada\"}, {\"see\": \"Ad\"}", 4},
        {"{\"focus\": null}, {\"click\": \"loud\"}, {\"focus\": \"loud\"}", 2}, {"{\"press\": \"save\"}, {\"move\": \"title\"}, {\"release\": \"title\"}, {\"value\": \"/pressed\", \"is\": 0}", 1},
        {"{\"shown\": \"save\"}, {\"op\": \"remove\", \"id\": \"save\"}, {\"gone\": \"save\"}, {\"gone\": \"never\"}", 3},
        {"{\"cell\": [0, 0], \"glyph\": \"S\", \"foreground\": \"#ffcc00\", \"background\": \"#102030\"}, {\"cell\": [39, 9], \"glyph\": \" \"}", 2},
        {"{\"cell\": [7, 0], \"bold\": true, \"italic\": false, \"strike\": false}, {\"cell\": [0, 4], \"bold\": false, \"underline\": false}", 2},
        {"{\"op\": \"time\", \"us\": 1999999}, {\"see\": \"Settings\"}, {\"wait\": 1}, {\"see\": \"Later\"}", 2},      /* and a wait counts from there */
        {"{\"value\": \"/share\", \"is\": 0.1}, {\"value\": \"/share\", \"is\": 0.11, \"within\": 0.02}", 2},
        {"{\"see\": \"Settings\"}, {\"wait\": 1999999}, {\"see\": \"Settings\"}, {\"wait\": 1}, {\"see\": \"Later\"}, {\"advance\": 3000000}, {\"see\": \"Later\"}", 4}};
    for (size_t i = 0; i < sizeof good / sizeof *good; i++) {
        SceneChecked out;
        const int code = run(good[i].steps, &out);
        if (code) fprintf(stderr, "%s\n  %s\n", good[i].steps, out.why);
        CHECK(!code && out.held == good[i].held && !out.why[0]);
    }
}

/* A part that the document has and nobody sees. */
#define GHOST "{\"op\": \"label\", \"id\": \"ghost\", \"parent\": \"page\", \"text\": \"boo\", \"foreground\": \"#00000000\"}"

/* Each does not hold, and the reason names the line of the test. */
static void does_not_hold(void)
{
    static const struct { const char *steps, *why; } bad[] = {
        {"{\"see\": \"Saved\"}", ":2:1: expected to see \"Saved\""}, {"{\"see\": \"Settings\"},\n  {\"see\": \"Settings\", \"in\": \"status\"}", ":3:3: expected to see \"Settings\" in status"},
        {"{\"unseen\": \"Settings\"}", "expected no \"Settings\", and it stands at [0, 0]"}, {"{\"see\": \"x\", \"in\": \"nobody\"}", "no element \"nobody\""},
        {"{\"unseen\": \"x\", \"in\": \"nobody\"}", "no element \"nobody\""}, {"{\"see\": \"a\\nb\"}", "along one row"},
        {"{\"value\": \"/pressed\", \"is\": 1}", "expected /pressed to be 1, and it is 0"}, {"{\"value\": \"/pressed\", \"is\": \"0\"}", "to be \"0\", and it is 0"},
        {"{\"value\": \"/none\", \"is\": 1}", "no value /none"}, {"{\"value\": \"/pressed\"}", "needs \"is\""}, {"{\"value\": \"/share\", \"is\": 0.2, \"within\": 0.05}", "to be 0.2"},
        {"{\"value\": \"/share\", \"is\": 0.2, \"within\": -1}", "within is a number"}, {"{\"focus\": \"name\"}", "expected the focus on \"name\", and it is on nothing"},
        {"{\"click\": \"loud\"}, {\"focus\": \"name\"}", "and it is on \"loud\""}, {"{\"click\": \"loud\"}, {\"focus\": null}", "expected the focus on nothing"},
        {"{\"cell\": [0, 0], \"glyph\": \"T\"}", "expected \"T\" at [0, 0], and it is \"S\""}, {"{\"cell\": [0, 0], \"foreground\": \"#ffcc01\"}", "expected the foreground #ffcc01 at [0, 0], and it is #ffcc00"},
        {"{\"cell\": [0, 0], \"background\": \"#000000\"}", "and it is #102030"}, {"{\"cell\": [40, 0], \"glyph\": \"S\"}", "on a screen of 40x10"}, {"{\"cell\": [0, 0]}", "a cell needs"},
        {"{\"cell\": [0, 0], \"bold\": false}", "expected [0, 0] not to be bold, and it is"}, {"{\"cell\": [0, 4], \"underline\": true}", "expected [0, 4] to be underlined, and it is not"},
        {"{\"cell\": [0, 0], \"bold\": 1}", "bold is true or false"}, {"{\"cell\": [0, 0], \"thick\": true}", "\"thick\" is no field of cell"},
        {"{\"cell\": [0, 0], \"foreground\": \"yellow\"}", "is a color such as"}, {"{\"shown\": \"never\"}", "expected \"never\" on the screen"}, {"{\"gone\": \"title\"}", "expected \"title\" to be gone"},
        /* What cannot be done is no pass either. */
        {"{\"click\": \"status\"}, {\"see\": \"Settings\"}", "\"status\" does not get the press"}, {"{\"click\": \"nobody\"}, {\"see\": \"Settings\"}", "no element \"nobody\""},
        {"{\"click\": [1]}, {\"see\": \"Settings\"}", "click is [column, row]"}, {"{\"op\": \"nope\"}, {\"see\": \"Settings\"}", "$"}, {"{\"wait\": -1}, {\"see\": \"Settings\"}", "wait is a number"},
        {"{\"wait\": 5, \"for\": \"it\"}, {\"see\": \"Settings\"}", "\"for\" is no field of wait"}, {"{\"advance\": 5}, {\"advance\": 4}, {\"see\": \"Settings\"}", "does not go back"},
        {"{\"see\": \"Settings\", \"inn\": \"status\"}", "\"inn\" is no field of see"}, {"{\"see\": 5}", "see is a text"}, {"{\"see\": \"\"}", "see is a text"}, {"{\"see\": \"Settings\", \"unseen\": \"x\"}", "\"unseen\" is no field of see"},
        {"{\"op\": \"schedule\", \"id\": 9, \"atUs\": 50000, \"command\": {\"op\": \"label\", \"id\": \"status\", \"text\": \"x\"}}, {\"op\": \"remove\", \"id\": \"status\"}, {\"op\": \"editor\", \"id\": \"status\", \"parent\": \"page\"}, {\"wait\": 100000}, {\"see\": \"Settings\"}", "schedule 9"},
        {GHOST ", {\"see\": \"Settings\"}", ":2:93: \"ghost\" (label) draws nothing at ["}, {GHOST ", {\"unseen\": \"boo\"}", "\"ghost\" (label) draws nothing"},
        {"{\"picture\": \"never-kept\"}", "keep it with --keep"}, {"{\"picture\": \"../x\"}", "the name of a picture"}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        SceneChecked out;
        const int code = run(bad[i].steps, &out);
        if (code != 1 || !strstr(out.why, bad[i].why)) fprintf(stderr, "%s\n  %d %s\n", bad[i].steps, code, out.why);
        CHECK(code == 1 && strstr(out.why, bad[i].why) && strstr(out.why, "scene-check-one.test.json:"));
    }
}

static void is_no_test(void)
{
    static const struct { const char *text, *why; } none[] = {
        {"", ":1:1: "}, {"{\"scene\": \"scene-check-form.json\",\n \"steps\": [}", ":2:12: "}, {"{\"scene\": \"scene-check-form.json\"}", "needs steps"},
        {"{\"scene\": \"scene-check-form.json\", \"steps\": []}", "expects nothing"}, {"{\"scene\": \"scene-check-form.json\", \"steps\": [{\"click\": \"save\"}, {\"wait\": 5}]}", "expects nothing"},
        {"{\"scene\": \"no-such.json\", \"steps\": [{\"see\": \"x\"}]}", "cannot read the scene no-such.json"}, {"{\"scene\": 5, \"steps\": [{\"see\": \"x\"}]}", "scene is the name of a file"},
        {"{\"scen\": \"scene-check-form.json\", \"steps\": [{\"see\": \"x\"}]}", ":1:2: a test has a scene, a size, steps"}, {"{\"size\": [0, 0], \"steps\": [{\"see\": \"x\"}]}", "size is [columns, rows]"},
        {"{\"scene\": \"scene-check-broken.json\", \"steps\": [{\"see\": \"x\"}]}", "scene-check-broken.json:2:"}};
    put("broken.json", "[\n {}{}]");
    for (size_t i = 0; i < sizeof none / sizeof *none; i++) {
        SceneChecked out;
        put("one.test.json", none[i].text);
        const int code = scene_check(&quiet, at("one.test.json"), &out);
        if (code != 2 || !strstr(out.why, none[i].why)) fprintf(stderr, "%s\n  %d %s\n", none[i].text, code, out.why);
        CHECK(code == 2 && !out.held && strstr(out.why, none[i].why));
    }
    SceneChecked out;
    CHECK(scene_check(&quiet, "no-such-folder/x.test.json", &out) == 2 && strstr(out.why, "cannot read it"));
    /* A step of the scene that the scene refuses is a failure in the scene's own file. */
    put("refusing.json", "[{\"op\": \"label\", \"id\": \"a\", \"text\": \"there\"},\n {\"op\": \"label\", \"id\": \"a\", \"text\": 5}]");
    put("one.test.json", "{\"scene\": \"scene-check-refusing.json\", \"steps\": [{\"see\": \"there\"}]}");
    CHECK(scene_check(&quiet, at("one.test.json"), &out) == 1 && strstr(out.why, "scene-check-refusing.json:2:2: "));
    /* A scene that sets its own clock is ahead of the test, and time goes on from there. */
    put("ahead.json", "[{\"op\": \"label\", \"id\": \"a\", \"text\": \"there\", \"foreground\": \"#ffffff\"}, {\"op\": \"time\", \"us\": 1500000}]");
    put("one.test.json", "{\"scene\": \"scene-check-ahead.json\", \"steps\": [{\"see\": \"there\"}, {\"wait\": 5}, {\"advance\": 1500005}]}");
    CHECK(scene_check(&quiet, at("one.test.json"), &out) == 0);
    put("one.test.json", "{\"scene\": \"scene-check-ahead.json\", \"steps\": [{\"see\": \"there\"}, {\"advance\": 1499999}]}");
    CHECK(scene_check(&quiet, at("one.test.json"), &out) == 1 && strstr(out.why, "does not go back"));
    /* One that is meant to be blank is named, and no other. */
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"blank\": [\"other\", \"ghost\"], \"steps\": [" GHOST ", {\"see\": \"Settings\"}]}");
    if (scene_check(&quiet, at("one.test.json"), &out)) fprintf(stderr, "%s\n", out.why);
    CHECK(!out.why[0] && out.held == 1);
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"blank\": [\"other\"], \"steps\": [" GHOST ", {\"see\": \"Settings\"}]}");
    CHECK(scene_check(&quiet, at("one.test.json"), &out) == 1);
    static const char *const lists[] = {"\"ghost\"", "[5]", "{}", "null"};
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
        char text[256];
        snprintf(text, sizeof text, "{\"blank\": %s, \"steps\": [{\"see\": \"x\"}]}", lists[i]);
        put("one.test.json", text);
        CHECK(scene_check(&quiet, at("one.test.json"), &out) == 2 && strstr(out.why, "blank is a list of ids"));
    }
    /* Without a scene the test's own steps make one, and a list alone is a test too. */
    put("one.test.json", "[{\"op\": \"label\", \"id\": \"a\", \"text\": \"there\", \"foreground\": \"#ffffff\"}, {\"see\": \"there\"}, {\"cell\": [79, 23], \"glyph\": \" \"}]");
    CHECK(scene_check(&quiet, at("one.test.json"), &out) == 0 && out.held == 2);
}

static char *said(FILE *f)
{
    static char text[1 << 16];
    CHECK(!fseek(f, 0, SEEK_SET));
    text[fread(text, 1, sizeof text - 1, f)] = 0;
    CHECK(!fseek(f, 0, SEEK_SET));
    return text;
}

/* Kept, compared, different in letters, different in colors alone, of another size, and broken. */
static void pictures(void)
{
    SceneCheck keep = quiet, look = quiet;
    SceneChecked out;
    char now[2048];
    snprintf(now, sizeof now, "%s", folder);
    keep.keep = true;
    CHECK((look.out = tmpfile()) != NULL);
    look.now = now;
    remove(at("settings.cells"));
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"steps\": [{\"picture\": \"scene-check-settings\"}]}");
    CHECK(scene_check(&quiet, at("one.test.json"), &out) == 1);
    CHECK(scene_check(&keep, at("one.test.json"), &out) == 0 && out.held == 1);
    CHECK(scene_check(&look, at("one.test.json"), &out) == 0 && out.held == 1);
    CHECK(strstr(said(look.out), "1 expectation holds"));
    look.now = NULL;    /* the next ones lie beside the kept one */
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"steps\": [{\"op\": \"label\", \"id\": \"status\", \"text\": \"not sound\"}, {\"picture\": \"scene-check-settings\"}]}");
    CHECK(scene_check(&look, at("one.test.json"), &out) == 1 && strstr(out.why, "not the kept picture"));
    char *text = said(look.out);
    CHECK(strstr(text, "kept |not saved") && strstr(text, "now  |not sound") && strstr(text, "row 4, columns 5 to 7") && strstr(text, "the screen at 0.000 s, 40x10"));
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"steps\": [{\"click\": \"save\"}, {\"picture\": \"scene-check-settings\"}]}");
    CHECK(scene_check(&look, at("one.test.json"), &out) == 1);
    CHECK(strstr(said(look.out), "now  |Saved \xe4\xbd\xa0                                |"));     /* a wide glyph is said once */
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"steps\": [{\"op\": \"label\", \"id\": \"title\", \"foreground\": \"#ffcc01\"}, {\"picture\": \"scene-check-settings\"}]}");
    CHECK(scene_check(&look, at("one.test.json"), &out) == 1);
    CHECK(strstr(said(look.out), "row 0, columns 0 to 7: only the colors"));
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"steps\": [{\"op\": \"label\", \"id\": \"title\", \"bold\": false}, {\"picture\": \"scene-check-settings\"}]}");
    CHECK(scene_check(&look, at("one.test.json"), &out) == 1);
    CHECK(strstr(said(look.out), "row 0, columns 0 to 7: only how the letters look"));
    put("one.test.json", "{\"scene\": \"scene-check-form.json\", \"size\": [41, 10], \"steps\": [{\"picture\": \"scene-check-settings\"}]}");
    CHECK(scene_check(&look, at("one.test.json"), &out) == 1 && strstr(out.why, "is 40x10, and the screen 41x10"));
    static const char *const broken[] = {"", "0\t0\t32\t0\t0", "0\t0\t32\t0\t0\n0\t0\t32\t0\t0\n", "1\t0\t32\t0\t0\n", "a picture\n", "0\t0\t32\t0\t0\n1\t0\t32\t0\t0\n0\t1\t32\t0\t0\n", "0\t0\t32\t0\t0\t1\n", "0\t0\t32\t0\t0\t1\tx\n"};
    for (size_t i = 0; i < sizeof broken / sizeof *broken; i++) {
        put("settings.cells", broken[i]);
        CHECK(scene_check(&quiet, at("one.test.json"), &out) == 1 && strstr(out.why, "is no picture of cells"));
    }
    fclose(look.out);
}

/* Asking where an element is changes nothing in the scene: the same steps with and without questions end the same. */
static void asks_only(void)
{
    static const char *const ways[] = {"{\"click\": [1, 3]}, {\"op\": \"focus\", \"id\": \"name\"}, {\"text\": \"Ada\"}, {\"wait\": 500000}, {\"picture\": \"scene-check-asked\"}",
        "{\"shown\": \"save\"}, {\"click\": \"save\"}, {\"see\": \"Saved\", \"in\": \"status\"}, {\"op\": \"focus\", \"id\": \"name\"}, {\"focus\": \"name\"}, {\"text\": \"Ada\"}, {\"see\": \"Ada\", \"in\": \"name\"},"
        " {\"wait\": 500000}, {\"value\": \"/pressed\", \"is\": 1}, {\"picture\": \"scene-check-asked\"}"};
    SceneChecked out;
    quiet.keep = true;
    CHECK(run(ways[0], &out) == 0);
    quiet.keep = false;
    CHECK(run(ways[0], &out) == 0);
    if (run(ways[1], &out)) fprintf(stderr, "%s\n", out.why);
    CHECK(run(ways[1], &out) == 0 && out.held == 6);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    folder = argv[1];
    put("form.json", form);
    holds();
    does_not_hold();
    is_no_test();
    pictures();
    asks_only();
    return 0;
}
