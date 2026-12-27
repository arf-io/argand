/* The scene runner's documents (examples/scene-json/document.h): read, played up to a moment, and played on from there. */
#include "document.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene document line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize screen = {30, 8};
static const SceneSetup stock = {0};

static SceneDocument read_document(const char *text)
{
    SceneDocument document;
    SceneFault fault;
    CHECK(scene_document_parse((ArgandByteView){text, strlen(text)}, &document, &fault));
    return document;
}

static ArgandScene *open_scene(void)
{
    ArgandScene *scene;
    char why[256];
    CHECK(scene_open(&stock, &scene, why, sizeof why));
    return scene;
}

typedef struct Seen { int steps, refused; char last[256]; } Seen;
static void seen(void *user, uint32_t step, ArgandResult result, const char *why)
{
    Seen *s = user;
    CHECK(step != ARGAND_JSON_NONE && (!result || why[0]));
    s->steps++;
    if (result) s->refused++;
    if (why[0]) snprintf(s->last, sizeof s->last, "%s", why);
}

/* What the scene is, its live state and its last frame included. */
static char *state(ArgandScene *scene)
{
    ArgandJsonWriter *w;
    const ArgandFrame *frame;
    CHECK(!argand_json_writer_create(NULL, 0, &w));
    CHECK(!argand_scene_render(scene, screen, &frame));
    CHECK(!argand_scene_snapshot(scene, w));
    const ArgandByteView view = argand_json_writer_view(w);
    char *out = malloc(view.count + 1 + (size_t)screen.columns * screen.rows * 8);
    CHECK(out);
    memcpy(out, view.data, view.count);
    size_t n = view.count;
    for (uint32_t y = 0; y < screen.rows; y++)
        for (uint32_t x = 0; x < screen.columns; x++) {
            ArgandCellView cell;
            CHECK(!argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell));
            if (cell.lead.x != (int32_t)x || !cell.glyph.count || cell.glyph.count > 7) continue;
            memcpy(out + n, cell.glyph.data, cell.glyph.count);
            n += cell.glyph.count;
        }
    out[n] = 0;
    argand_json_writer_destroy(w);
    return out;
}

static const char script[] =
    "{\"size\": [30, 8], \"timeUs\": 2000000, \"steps\": ["
    " {\"op\": \"define\", \"path\": \"/count\", \"type\": \"number\", \"value\": 0},"
    " [{\"op\": \"box\", \"id\": \"page\", \"kind\": \"column\"},"
    "  {\"op\": \"label\", \"id\": \"title\", \"parent\": \"page\", \"text\": \"at rest\"},"
    "  {\"op\": \"button\", \"id\": \"go\", \"parent\": \"page\", \"label\": \"Go\"}],"
    " {\"advance\": 500000},"
    " {\"op\": \"label\", \"id\": \"title\", \"text\": \"half a second\"},"
    " {\"render\": true},"
    " {\"click\": [2, 1]},"
    " {\"advance\": 1500000},"
    " {\"op\": \"set\", \"path\": \"/count\", \"value\": 7},"
    " {\"op\": \"label\", \"id\": \"title\", \"text\": \"one and a half\"}]}";

static void what_it_names(void)
{
    SceneDocument document = read_document(script);
    CHECK(document.size.columns == 30 && document.size.rows == 8 && document.time_us == 2000000);
    scene_document_free(&document);
    document = read_document("[{\"advance\": 5}]");
    CHECK(!document.size.columns && !document.size.rows && document.time_us < 0);
    scene_document_free(&document);
    CHECK(!document.json);
}

/* Up to any moment and on from there is the same as all of it at once. */
static void in_pieces(void)
{
    SceneDocument document = read_document(script);
    char *whole = NULL;
    for (int step = 0; step < 4; ++step) {
        static const double paces[] = {2000000, 500000, 333333, 16667};
        ArgandScene *scene = open_scene();
        ScenePlay play;
        Seen s = {0};
        scene_play_begin(&play, &document, scene, screen);
        for (double at = 0; at < 2000000; at += paces[step]) scene_play_until(&play, at, seen, &s);
        scene_play_until(&play, 2000000, seen, &s);
        CHECK(!argand_scene_advance(scene, 2000000, ARGAND_MOTION_FULL));
        CHECK(play.step == ARGAND_JSON_NONE && s.steps == 9 && !s.refused);
        char *now = state(scene);
        CHECK(strstr(now, "one and a half"));
        if (whole) CHECK(!strcmp(whole, now));
        else whole = now;
        if (whole != now) free(now);
        argand_scene_destroy(scene);
    }
    free(whole);
    scene_document_free(&document);
}

static void up_to_a_moment(void)
{
    SceneDocument document = read_document(script);
    ArgandScene *scene = open_scene();
    ScenePlay play;
    Seen s = {0};
    scene_play_begin(&play, &document, scene, screen);
    scene_play_until(&play, 499999, seen, &s);
    CHECK(s.steps == 2 && argand_scene_time(scene) == 0);
    scene_play_until(&play, 499999, seen, &s);
    CHECK(s.steps == 2);
    scene_play_until(&play, 500000, seen, &s);
    CHECK(s.steps == 6 && argand_scene_time(scene) == 500000);
    char *half = state(scene);
    CHECK(strstr(half, "half a second") && !strstr(half, "one and a half"));
    free(half);
    scene_play_until(&play, -1, seen, &s);
    CHECK(s.steps == 9 && argand_scene_time(scene) == 1500000 && play.step == ARGAND_JSON_NONE);
    argand_scene_destroy(scene);
    scene_document_free(&document);
}

/* A refused step is told of and changes nothing; the next ones run. */
static void refused_steps(void)
{
    SceneDocument document = read_document("[{\"op\": \"label\", \"id\": \"a\", \"text\": \"kept\"}, {\"op\": \"label\", \"id\": \"a\", \"text\": 5},"
                                           " {\"op\": \"nope\"}, {\"op\": \"define\", \"path\": \"/x\", \"type\": \"number\", \"value\": 1}]");
    ArgandScene *scene = open_scene();
    ScenePlay play;
    Seen s = {0};
    scene_play_begin(&play, &document, scene, screen);
    scene_play_until(&play, -1, seen, &s);
    CHECK(s.steps == 4 && s.refused == 2 && strstr(s.last, "op"));
    char *now = state(scene);
    CHECK(strstr(now, "kept") && strstr(now, "/x"));
    free(now);
    argand_scene_destroy(scene);
    scene_document_free(&document);
}

#define FIRST "[{\"op\": \"box\", \"id\": \"page\"}, {\"op\": \"label\", \"id\": \"a\", \"parent\": \"page\", \"text\": \"first\"}]"
#define LAST "{\"op\": \"label\", \"id\": \"b\", \"parent\": \"page\", \"text\": \"last\"}"

/* Steps that are none: each is refused by name, the scene stays as it was, and the document plays on. */
static void no_steps(void)
{
    static const struct { const char *step, *why; } none[] = {
        {"{}", "an empty step"}, {"{\"clock\": 5}", "\"clock\" is no field of a step"}, {"{\"advance\": 5, \"clock\": 1}", "\"clock\""},
        {"{\"advance\": 5, \"text\": \"a\"}", "advance and text are two steps"}, {"{\"advance\": \"soon\"}", "advance is a moment"},
        {"{\"advance\": -5}", "advance is a moment"}, {"{\"advance\": 1e60}", "advance is a moment"}, {"{\"render\": false}", "render is true"},
        {"{\"click\": [1]}", "click is [column, row]"}, {"{\"click\": 5}", "click is [column, row]"}, {"{\"click\": [1, 1.5]}", "click is"},
        {"{\"move\": [1, \"x\"]}", "move is [column, row]"}, {"{\"press\": [1, 2, 3]}", "press is"}, {"{\"release\": [1, 1e30]}", "release is"},
        {"{\"text\": 5}", "text is a text"}, {"{\"paste\": [\"a\"]}", "paste is a text"}, {"{\"click\": [1, 1], \"modifiers\": []}", "only a key"},
        {"{\"key\": -1}", "key is a name or a code"}, {"{\"key\": []}", "key is a name or a code"}, {"{\"key\": \"no-such-key\"}", "key"},
        {"{\"key\": \"enter\", \"modifiers\": 1}", "modifiers is a list of names"}, {"{\"key\": 13, \"modifiers\": [\"shift\"]}", "modifiers is"},
        {"{\"key\": \"enter\", \"modifiers\": [\"left\"]}", "modifiers"}, {"{\"key\": \"tab\", \"modifiers\": [\"left\"]}", "modifiers"}, {"5", "Command object"}, {"\"advance\"", "Command object"}};
    for (size_t i = 0; i < sizeof none / sizeof *none; i++) {
        char text[512];
        snprintf(text, sizeof text, "[" FIRST ", %s, " LAST "]", none[i].step);
        SceneDocument document = read_document(text), without = read_document("[" FIRST ", " LAST "]");
        ArgandScene *scene = open_scene(), *other = open_scene();
        ScenePlay play;
        Seen s = {0}, t = {0};
        scene_play_begin(&play, &document, scene, screen);
        scene_play_until(&play, -1, seen, &s);
        scene_play_begin(&play, &without, other, screen);
        scene_play_until(&play, -1, seen, &t);
        if (!strstr(s.last, none[i].why)) fprintf(stderr, "%s: %s\n", none[i].step, s.last);
        CHECK(s.steps == 3 && s.refused == 1 && !t.refused && strstr(s.last, none[i].why));
        char *a = state(scene), *b = state(other);
        CHECK(!strcmp(a, b));
        free(a);
        free(b);
        argand_scene_destroy(scene);
        argand_scene_destroy(other);
        scene_document_free(&document);
        scene_document_free(&without);
    }
}

/* A key by its name does what its code does, and a command that has a field of the name of a step stays a command. */
static void keys(void)
{
    static const char *const ways[] = {"{\"key\": \"backspace\"}", "{\"key\": \"backspace\", \"modifiers\": []}", "{\"op\": \"key\", \"key\": \"backspace\"}"};
    for (size_t i = 0; i < sizeof ways / sizeof *ways; i++) {
        char text[512];
        snprintf(text, sizeof text, "[{\"op\": \"editor\", \"id\": \"e\", \"lines\": \"single-line\"}, {\"render\": true}, {\"op\": \"focus\", \"id\": \"e\"}, {\"text\": \"abcd\"}, %s, {\"paste\": \"!\"}]", ways[i]);
        SceneDocument document = read_document(text);
        ArgandScene *scene = open_scene();
        ScenePlay play;
        Seen s = {0};
        scene_play_begin(&play, &document, scene, screen);
        scene_play_until(&play, -1, seen, &s);
        if (s.refused) fprintf(stderr, "%s\n", s.last);
        CHECK(s.steps == 6 && !s.refused);
        char *now = state(scene);
        CHECK(strstr(now, "abc!") && !strstr(now, "abcd"));
        free(now);
        argand_scene_destroy(scene);
        scene_document_free(&document);
    }
}

/* Tab goes from part to part, and back with Shift, as it does in front of a person. */
static void tabs(void)
{
    static const struct { const char *steps, *focus; } ways[] = {
        {"{\"key\": \"tab\"}", "\"focus\":\"a\""}, {"{\"key\": \"tab\"}, {\"key\": \"tab\", \"modifiers\": []}", "\"focus\":\"b\""}, {"{\"key\": 1114114}, {\"key\": 1114114}", "\"focus\":\"b\""},
        {"{\"key\": \"tab\"}, {\"key\": \"tab\"}, {\"key\": \"tab\", \"modifiers\": [\"shift\"]}", "\"focus\":\"a\""}, {"{\"render\": true}", "\"focus\":null"}};
    for (size_t i = 0; i < sizeof ways / sizeof *ways; i++) {
        char text[512];
        snprintf(text, sizeof text, "[[{\"op\": \"box\", \"id\": \"page\", \"kind\": \"column\"}, {\"op\": \"button\", \"id\": \"a\", \"parent\": \"page\", \"label\": \"A\"},"
                                    " {\"op\": \"button\", \"id\": \"b\", \"parent\": \"page\", \"label\": \"B\"}], %s]", ways[i].steps);
        SceneDocument document = read_document(text);
        ArgandScene *scene = open_scene();
        ScenePlay play;
        Seen s = {0};
        scene_play_begin(&play, &document, scene, screen);
        scene_play_until(&play, -1, seen, &s);
        char *now = state(scene);
        CHECK(!s.refused && strstr(now, ways[i].focus));
        free(now);
        argand_scene_destroy(scene);
        scene_document_free(&document);
    }
}

/* A scheduled command that the scene drops is no refusal of the step, and is told all the same. */
static void dropped(void)
{
    SceneDocument document = read_document("[{\"op\": \"label\", \"id\": \"a\", \"text\": \"first\"}, {\"op\": \"schedule\", \"id\": 1, \"atUs\": 1000000,"
                                           " \"command\": {\"op\": \"label\", \"id\": \"a\", \"text\": \"later\"}}, {\"op\": \"remove\", \"id\": \"a\"},"
                                           " {\"op\": \"editor\", \"id\": \"a\"}, {\"advance\": 2000000}]");
    ArgandScene *scene = open_scene();
    ScenePlay play;
    Seen s = {0};
    scene_play_begin(&play, &document, scene, screen);
    scene_play_until(&play, -1, seen, &s);
    if (s.refused || !strstr(s.last, "schedule 1")) fprintf(stderr, "%s\n", s.last);
    CHECK(s.steps == 5 && !s.refused && strstr(s.last, "schedule 1"));
    argand_scene_destroy(scene);
    scene_document_free(&document);
}

static void no_document(void)
{
    static const struct { const char *text; size_t offset; } none[] = {
        {"", 0}, {"{\"steps\": [", 11}, {"[1, 2,]", 6}, {"{\"size\": [4, 4]}", 0}, {"5", 0}, {"\"steps\"", 0}, {"  {}", 2},
        {"{\"steps\": {\"op\": \"label\"}}", 10}, {"{\"size\": [0, 4], \"steps\": []}", 9}, {"{\"size\": [-5, 4], \"steps\": []}", 9},
        {"{\"size\": [4, 4097], \"steps\": []}", 9}, {"{\"size\": [4, 4, 4], \"steps\": []}", 9}, {"{\"size\": [4.5, 4], \"steps\": []}", 9},
        {"{\"size\": \"80x24\", \"steps\": []}", 9}, {"{\"steps\": [], \"timeUs\": \"1\"}", 24}, {"{\"steps\": [], \"timeUs\": -1}", 24}};
    for (size_t i = 0; i < sizeof none / sizeof *none; i++) {
        SceneDocument document;
        SceneFault fault = {0};
        CHECK(!scene_document_parse((ArgandByteView){none[i].text, strlen(none[i].text)}, &document, &fault));
        CHECK(fault.text[0] && fault.offset == none[i].offset && !document.json);
    }
}

static void no_scene(void)
{
    ArgandScene *scene = NULL;
    char why[256];
    const ScenePack packs[] = {{"broken.json", "{}", 2}};
    CHECK(!scene_open(&(SceneSetup){.packs = packs, .pack_count = 1}, &scene, why, sizeof why));
    CHECK(!scene && strstr(why, "pack broken.json: "));
    CHECK(!scene_open(&(SceneSetup){.restore = "no-such-folder/snap.json"}, &scene, why, sizeof why));
    CHECK(!scene && strstr(why, "restore failed"));
    size_t length;
    CHECK(!scene_file_read("no-such-folder/file", &length));
}

int main(void)
{
    what_it_names();
    in_pieces();
    up_to_a_moment();
    refused_steps();
    no_steps();
    keys();
    tabs();
    dropped();
    no_document();
    no_scene();
    return 0;
}
