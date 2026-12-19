/* Scheduled commands that are refused when they fall due. Time goes on:
 * removing what is gone does nothing, and any other refusal leaves the scene
 * as if the command had not been there and is reported once. */
#include <argand/json.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene schedule consumer line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }
static ArgandResult advance(double seconds) { return argand_scene_advance(scene, (ArgandTimeUs)(seconds * 1e6), ARGAND_MOTION_FULL); }
static bool error_is(const char *text) { return !strcmp(argand_scene_error(scene), text); }

/* The first row as text. */
static const char *drawn(void)
{
    static char text[256];
    const ArgandFrame *frame;
    size_t n = 0;
    CHECK(argand_scene_render(scene, (ArgandCellSize){24, 3}, &frame) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < 3; y++) for (int32_t x = 0; x < 24; x++) {
        ArgandCellView c;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
        if (c.lead.x == x) { memcpy(text + n, c.glyph.count ? c.glyph.data : " ", c.glyph.count ? c.glyph.count : 1); n += c.glyph.count ? c.glyph.count : 1; }
    }
    text[n] = 0;
    return text;
}
static bool shows(const char *word) { return strstr(drawn(), word) != NULL; }

/* Whether the model still holds a command waiting for its time. */
static bool waiting(void)
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView text = argand_json_writer_view(w);
    static const char none[] = "\"pending\":[]";
    bool some = true;
    for (size_t i = 0; i + sizeof none - 1 <= text.count; i++) if (!memcmp(text.data + i, none, sizeof none - 1)) some = false;
    argand_json_writer_destroy(w);
    return some;
}

#define LABEL(id, words) "{\"op\":\"label\",\"id\":\"" id "\",\"parent\":\"root\",\"text\":\"" words "\",\"foreground\":\"#ffffff\"}"
#define AT(id, us, command) "{\"op\":\"schedule\",\"id\":" id ",\"atUs\":" us ",\"command\":" command "}"

static void start(uint32_t chunk)
{
    const ArgandSceneOptions options = {.advance_chunk_steps = chunk};
    CHECK(argand_scene_create(NULL, &options, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"define\",\"path\":\"/n\",\"value\":0},"
               "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}," LABEL("one", "first") "," LABEL("two", "second") "]") == ARGAND_RESULT_OK);
}
static void stop(void) { argand_scene_destroy(scene); scene = NULL; }

/* Removing what is gone, alone or in a batch, does nothing. */
static void gone(uint32_t chunk)
{
    start(chunk);
    CHECK(send("[" AT("1", "500000", "{\"op\":\"remove\",\"id\":\"one\"}") ","
               AT("2", "1500000", "{\"op\":\"remove\",\"id\":\"one\"}") ","
               AT("3", "1600000", "{\"op\":\"batch\",\"commands\":[{\"op\":\"remove\",\"id\":\"one\"},{\"op\":\"label\",\"id\":\"two\",\"text\":\"later\"}]}")
               "]") == ARGAND_RESULT_OK);
    CHECK(advance(1) == ARGAND_RESULT_OK && error_is("") && !shows("first") && shows("second"));
    CHECK(advance(2) == ARGAND_RESULT_OK && error_is("") && shows("later") && !waiting());
    CHECK(argand_scene_time(scene) == 2000000);
    /* A program that names a part that is gone is still told. */
    CHECK(send("{\"op\":\"remove\",\"id\":\"one\"}") != ARGAND_RESULT_OK);
    CHECK(send(AT("4", "2500000", "{\"op\":\"remove\",\"id\":\"one\"}")) != ARGAND_RESULT_OK);
    stop();
}

/* Any other refusal is told once, after the advance that passed it. */
static void refused(uint32_t chunk)
{
    start(chunk);
    CHECK(send("[" AT("1", "500000", "{\"op\":\"remove\",\"id\":\"one\"}") ","
               AT("2", "600000", "{\"op\":\"batch\",\"commands\":[{\"op\":\"label\",\"id\":\"two\",\"text\":\"half\"},{\"op\":\"focus\",\"id\":\"one\"}]}") ","
               AT("3", "2600000", "{\"op\":\"set\",\"path\":\"/n\",\"value\":7}") "]") == ARGAND_RESULT_OK);
    CHECK(advance(1) == ARGAND_RESULT_OK && argand_scene_time(scene) == 1000000);
    CHECK(error_is("schedule 2.commands[1].id: Unknown element"));
    /* Nothing of the refused command stays; what was due with it happened. */
    CHECK(shows("second") && !shows("half") && !shows("first") && waiting());
    CHECK(advance(2) == ARGAND_RESULT_OK && argand_scene_time(scene) == 2000000 && error_is(""));
    CHECK(advance(3) == ARGAND_RESULT_OK && error_is("") && !waiting());
    stop();
}

/* A refusal that shows only when the parts are built, in one long advance
 * with commands before and after it. */
static void late(uint32_t chunk)
{
    start(chunk);
    CHECK(send("[" AT("1", "500000", "{\"op\":\"remove\",\"id\":\"one\"}") ","
               AT("2", "600000", "{\"op\":\"label\",\"id\":\"one\",\"text\":\"back\"}") ","
               AT("3", "700000", "{\"op\":\"focus\",\"id\":\"one\"}") ","
               AT("4", "60000000", "{\"op\":\"label\",\"id\":\"two\",\"text\":\"later\"}") "]") == ARGAND_RESULT_OK);
    CHECK(advance(90) == ARGAND_RESULT_OK && argand_scene_time(scene) == 90000000);
    CHECK(error_is("schedule 2: element one: The tree's root holds one element already; give this one a parent; schedule 3.id: Unknown element"));
    CHECK(shows("later") && !shows("back") && !shows("first") && !waiting());
    CHECK(advance(91) == ARGAND_RESULT_OK && error_is(""));
    stop();
}

/* A command that moves the time tells what that time passed. */
static void commanded(void)
{
    start(0);
    CHECK(send("[" AT("1", "500000", "{\"op\":\"remove\",\"id\":\"one\"}") "," AT("2", "600000", "{\"op\":\"focus\",\"id\":\"one\"}") "]") == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"time\",\"us\":1000000},{\"op\":\"time\",\"us\":2000000}]") == ARGAND_RESULT_OK);
    CHECK(argand_scene_time(scene) == 2000000 && error_is("schedule 2.id: Unknown element"));
    CHECK(send("{\"op\":\"set\",\"path\":\"/n\",\"value\":1}") == ARGAND_RESULT_OK && error_is(""));
    stop();
}

/* A rule that fails on its own still holds the time. Nothing is dropped
 * then: the refusal is told by the advance that does pass it. */
static void rule(uint32_t chunk)
{
    start(chunk);
    CHECK(send("[{\"op\":\"trigger\",\"id\":1,\"source\":\"/n\",\"threshold\":5,\"debounceMs\":800,"
               "\"commands\":[{\"op\":\"label\",\"id\":\"one\",\"text\":\"rule\",\"parent\":\"two\"}]},"
               AT("1", "500000", "{\"op\":\"remove\",\"id\":\"two\"}") "," AT("2", "600000", "{\"op\":\"focus\",\"id\":\"two\"}") ","
               "{\"op\":\"set\",\"path\":\"/n\",\"value\":7}]") == ARGAND_RESULT_OK);
    const ArgandResult r = advance(1);
    CHECK(r != ARGAND_RESULT_OK && !strncmp(argand_scene_error(scene), "trigger 1.", 10));
    if (chunk) {
        /* The steps before the failure stand, and so does what they tell. */
        CHECK(argand_scene_time(scene) > 600000 && !waiting());
        CHECK(strstr(argand_scene_error(scene), "; schedule 2.id: Unknown element"));
    } else CHECK(argand_scene_time(scene) == 0 && waiting() && !strstr(argand_scene_error(scene), "schedule"));
    CHECK(send("{\"op\":\"remove-trigger\",\"id\":1}") == ARGAND_RESULT_OK);
    CHECK(advance(1) == ARGAND_RESULT_OK && error_is(chunk ? "" : "schedule 2.id: Unknown element") && !waiting());
    stop();
}

/* A snapshot may carry a command that cannot be scheduled. */
static void restored(void)
{
    start(0);
    CHECK(send(AT("1", "500000", "{\"op\":\"remove\",\"id\":\"two\"}")) == ARGAND_RESULT_OK);
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView text = argand_json_writer_view(w);
    char *copy = malloc(text.count + 1);
    CHECK(copy);
    memcpy(copy, text.data, text.count);
    copy[text.count] = 0;
    char *op = strstr(copy, "\"remove\"");
    CHECK(op);
    memcpy(op, "\"reset\" ", 8);
    CHECK(argand_scene_restore(scene, (ArgandByteView){copy, text.count}) == ARGAND_RESULT_OK);
    free(copy);
    argand_json_writer_destroy(w);
    CHECK(advance(1) == ARGAND_RESULT_OK && error_is("schedule 1: Scheduled transaction rejected") && shows("second"));
    CHECK(advance(2) == ARGAND_RESULT_OK && error_is("") && !waiting());
    stop();
}

int main(void)
{
    static const uint32_t chunks[] = {0, 1, 7, 120};
    for (size_t i = 0; i < sizeof chunks / sizeof *chunks; i++) { gone(chunks[i]); refused(chunks[i]); late(chunks[i]); }
    commanded();
    rule(0);
    rule(1);
    restored();
    puts("scene schedule consumer: ok");
    return 0;
}
