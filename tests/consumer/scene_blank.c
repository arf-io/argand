/* What a scene has and nobody sees is named (argand_scene_blank), and nothing else is. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *about = "";
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene blank line %d %s: %s\n", __LINE__, about, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *made(const char *json)
{
    ArgandScene *scene;
    CHECK(!argand_scene_create(NULL, NULL, &scene) && !argand_scene_register_stock(scene));
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)})) fprintf(stderr, "%s\n", argand_scene_error(scene));
    CHECK(!argand_scene_error(scene)[0]);
    return scene;
}

/* What is told of the picture at this moment and size. */
static const char *told(ArgandScene *scene, ArgandTimeUs at, ArgandCellSize size)
{
    static char out[4096];
    ArgandJsonWriter *w;
    const ArgandFrame *frame;
    CHECK(!argand_json_writer_create(NULL, 0, &w));
    CHECK(!argand_scene_advance(scene, at, ARGAND_MOTION_FULL) && !argand_scene_render(scene, size, &frame) && !argand_scene_blank(scene, w));
    const ArgandByteView view = argand_json_writer_view(w);
    CHECK(view.count < sizeof out);
    memcpy(out, view.data, view.count);
    out[view.count] = 0;
    argand_json_writer_destroy(w);
    return out;
}

static const ArgandCellSize screen = {40, 10};
#define PAGE "{\"op\": \"box\", \"id\": \"page\", \"kind\": \"column\"}, "
#define INK "\"foreground\": \"#ffffff\""
#define ROW(id) ", {\"op\": \"label\", \"id\": \"" id "\", \"parent\": \"page\", \"text\": \"row\", " INK "}"

static void named(void)
{
    static const struct { const char *json, *list; } bad[] = {
        /* Drawn in transparent. */
        {"[" PAGE "{\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", \"foreground\": \"#00000000\"}]",
         "[{\"id\":\"a\",\"op\":\"label\",\"why\":\"nothing-drawn\",\"bounds\":[0,0,5,1]}]"},
        {"[" PAGE "{\"op\": \"digits\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"4\", \"foreground\": \"#00000000\"}, {\"op\": \"label\", \"id\": \"b\", \"parent\": \"page\", \"text\": \"seen\", " INK "}]", "\"id\":\"a\",\"op\":\"digits\",\"why\":\"nothing-drawn\""},
        {"[" PAGE "{\"op\": \"plot\", \"id\": \"a\", \"parent\": \"page\", \"kind\": \"pie\", \"data\": [{\"y\": 1}], \"foreground\": \"#00000000\", \"preferred\": {\"columns\": 8, \"rows\": 4}}]", "\"id\":\"a\",\"op\":\"plot\",\"why\":\"nothing-drawn\",\"bounds\":[0,0,8,4]"},
        {"[" PAGE "{\"op\": \"panel\", \"id\": \"a\", \"parent\": \"page\", \"framed\": true, \"border\": {\"foreground\": \"#00000000\"}}, {\"op\": \"label\", \"id\": \"b\", \"parent\": \"a\", \"text\": \"in it\", " INK "}]", "\"id\":\"a\",\"op\":\"panel\""},
        /* What a panel holds does not hide its frame, and a panel around it is not the one meant. */
        {"[" PAGE "{\"op\": \"panel\", \"id\": \"c\", \"parent\": \"page\", \"framed\": true, \"border\": {" INK "}}, {\"op\": \"panel\", \"id\": \"a\", \"parent\": \"c\", \"framed\": true, \"border\": {\"foreground\": \"#00000000\"}},"
         " {\"op\": \"label\", \"id\": \"d\", \"parent\": \"a\", \"text\": \"in it\", " INK "}]", "\"id\":\"a\",\"op\":\"panel\""},
        /* On a ground of its parent, too: that is not the label's. */
        {"[{\"op\": \"panel\", \"id\": \"page\", \"fill\": \"#102030\"}, {\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", \"foreground\": \"#00000000\"}]", "\"id\":\"a\""},
        /* And over something painted before. */
        {"[{\"op\": \"box\", \"id\": \"page\", \"kind\": \"stack\"}, {\"op\": \"label\", \"id\": \"under\", \"parent\": \"page\", \"text\": \"WORDS\", " INK "},"
         " {\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", \"foreground\": \"#00000000\"}]", "\"id\":\"a\""},
        /* No room: eleven parts of a row each, and ten rows. */
        {"[" PAGE "{\"op\": \"button\", \"id\": \"a\", \"parent\": \"page\", \"label\": \"Go\"}" ROW("c") ROW("d") ROW("e") ROW("f") ROW("g") ROW("h") ROW("i") ROW("j") ROW("k") ROW("l") "]",
         "\"id\":\"a\",\"op\":\"button\",\"why\":\"no-room\""}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        ArgandScene *scene = made(bad[i].json);
        const char *list = told(scene, 0, screen);
        const bool alone = strstr(list, bad[i].list) && !strstr(list, "\"b\"") && !strstr(list, "},{");
        if (!alone) fprintf(stderr, "%s\n  %s\n", bad[i].json, list);
        CHECK(alone);
        argand_scene_destroy(scene);
    }
}

static void not_named(void)
{
    static const struct { const char *json; ArgandTimeUs at; } good[] = {
        {"[]", 0}, {"[" PAGE "{\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", " INK "}]", 0},
        /* Nothing to show. */
        {"[" PAGE "{\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"\", " INK "}]", 0}, {"[" PAGE "{\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \" \\n \", " INK "}]", 0},
        {"[" PAGE "{\"op\": \"plot\", \"id\": \"a\", \"parent\": \"page\", \"kind\": \"line\", " INK "}]", 0}, {"[" PAGE "{\"op\": \"panel\", \"id\": \"a\", \"parent\": \"page\"}]", 0},
        {"[" PAGE "{\"op\": \"box\", \"id\": \"a\", \"parent\": \"page\"}]", 0}, {"[" PAGE "{\"op\": \"editor\", \"id\": \"a\", \"parent\": \"page\"}]", 0},
        /* A cursor in its dark half, and words that are on their way. */
        {"[" PAGE "{\"op\": \"cursor\", \"id\": \"a\", \"parent\": \"page\", \"phaseUs\": 500000, \"visible\": true, " INK "}]", 700000},
        {"[" PAGE "{\"op\": \"text-effect\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", " INK ", \"transition\": \"glyph-rain\"}]", 0},
        /* Scrolled out of a viewport. */
        {"[" PAGE "{\"op\": \"viewport\", \"id\": \"view\", \"parent\": \"page\", \"scrollRows\": true}, {\"op\": \"box\", \"id\": \"long\", \"parent\": \"view\", \"kind\": \"column\", \"item\": {\"rows\": {\"min\": 9, \"max\": 9, \"bounded\": true}}},"
         " {\"op\": \"label\", \"id\": \"a\", \"parent\": \"long\", \"text\": \"one\", " INK "}, {\"op\": \"label\", \"id\": \"b\", \"parent\": \"long\", \"text\": \"two\", " INK "}, {\"op\": \"label\", \"id\": \"c\", \"parent\": \"long\", \"text\": \"three\", " INK "}]", 0},
        /* A panel that what it holds fills. */
        {"[" PAGE "{\"op\": \"panel\", \"id\": \"a\", \"parent\": \"page\", \"fill\": \"#405060\"}, {\"op\": \"panel\", \"id\": \"b\", \"parent\": \"a\", \"fill\": \"#102030\"},"
         " {\"op\": \"label\", \"id\": \"c\", \"parent\": \"b\", \"text\": \"in it\", " INK "}]", 0},
        /* Under another part. */
        {"[{\"op\": \"box\", \"id\": \"page\", \"kind\": \"stack\"}, {\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", " INK "}, {\"op\": \"label\", \"id\": \"over\", \"parent\": \"page\", \"text\": \"WORDS\", " INK "}]", 0}};
    for (size_t i = 0; i < sizeof good / sizeof *good; i++) {
        ArgandScene *scene = made(good[i].json);
        const char *list = told(scene, good[i].at, screen);
        if (strcmp(list, "[]")) fprintf(stderr, "%s\n  %s\n", good[i].json, list);
        CHECK(!strcmp(list, "[]"));
        argand_scene_destroy(scene);
    }
}

/* It speaks of the last picture, changes nothing, and is refused where there is nothing to speak of. */
static void only_looks(void)
{
    ArgandScene *scene = made("[" PAGE "{\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"words\", \"foreground\": \"#00000000\"}]");
    ArgandJsonWriter *w, *before, *after;
    CHECK(!argand_json_writer_create(NULL, 0, &w) && !argand_json_writer_create(NULL, 0, &before) && !argand_json_writer_create(NULL, 0, &after));
    CHECK(argand_scene_blank(NULL, w) == ARGAND_RESULT_INVALID_ARGUMENT && argand_scene_blank(scene, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!argand_scene_blank(scene, w) && argand_json_writer_view(w).count == 2);      /* no picture yet */
    CHECK(strstr(told(scene, 0, screen), "\"a\""));
    CHECK(!argand_scene_snapshot(scene, before) && !argand_scene_blank(scene, w) && !argand_scene_snapshot(scene, after));
    CHECK(argand_json_writer_view(before).count == argand_json_writer_view(after).count &&
          !memcmp(argand_json_writer_view(before).data, argand_json_writer_view(after).data, argand_json_writer_view(after).count));
    static const char color[] = "{\"op\": \"label\", \"id\": \"a\", \"foreground\": \"#ffffff\"}";
    CHECK(!argand_scene_command(scene, (ArgandByteView){color, strlen(color)}) && !strcmp(told(scene, 0, screen), "[]"));
    CHECK(!strcmp(told(scene, 0, (ArgandCellSize){1, 1}), "[]"));
    argand_json_writer_destroy(w);
    argand_json_writer_destroy(before);
    argand_json_writer_destroy(after);
    argand_scene_destroy(scene);
}

int main(void)
{
    named();
    not_named();
    only_looks();
    return 0;
}
