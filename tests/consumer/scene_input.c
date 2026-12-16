/* Input and time as scene commands, for a host that speaks only JSON:
 * pointer, wheel, key, text, paste and time run through the tree once
 * their transaction commits, exactly as argand_scene_dispatch and
 * argand_scene_advance would. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene input consumer line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize SIZE = {24, 4};
static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

/* Whether a row of the rendered frame reads needle (ASCII glyphs). */
static int shows(const char *needle)
{
    const ArgandFrame *frame;
    if (argand_scene_render(scene, SIZE, &frame) != ARGAND_RESULT_OK) return 0;
    for (int32_t y = 0; y < (int32_t)SIZE.rows; y++) {
        char line[64] = "";
        for (int32_t x = 0; x < (int32_t)SIZE.columns; x++) {
            ArgandCellView c;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) != ARGAND_RESULT_OK) return 0;
            line[x] = c.glyph.count == 1 ? c.glyph.data[0] : ' ';
        }
        if (strstr(line, needle)) return 1;
    }
    return 0;
}

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"abc\",\"textInk\":{\"color\":\"#ffffff\",\"alpha\":1}},{\"op\":\"focus\",\"id\":\"p\"}]") == ARGAND_RESULT_OK);
    CHECK(shows("abc"));

    /* Typed text, a key by name with modifiers, and a paste. */
    CHECK(send("{\"op\":\"key\",\"key\":\"end\",\"modifiers\":[\"control\"]}") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"text\",\"text\":\"de\"}") == ARGAND_RESULT_OK && shows("abcde"));
    CHECK(send("{\"op\":\"key\",\"key\":\"backspace\"}") == ARGAND_RESULT_OK && shows("abcd") && !shows("abcde"));
    CHECK(send("{\"op\":\"paste\",\"text\":\"XY\"}") == ARGAND_RESULT_OK && shows("abcdXY"));
    /* A key that carries its text types it. */
    CHECK(send("{\"op\":\"key\",\"key\":\"z\",\"text\":\"z\"}") == ARGAND_RESULT_OK && shows("abcdXYz"));
    /* Several inputs in one transaction run in order. */
    CHECK(send("[{\"op\":\"key\",\"key\":\"backspace\"},{\"op\":\"key\",\"key\":\"backspace\"},{\"op\":\"text\",\"text\":\"!\"}]") == ARGAND_RESULT_OK);
    CHECK(shows("abcdX!") && !shows("abcdXY"));

    /* The pointer places the caret: a press on column 1, then typed text lands there. */
    CHECK(send("[{\"op\":\"pointer\",\"kind\":\"down\",\"x\":1,\"y\":0},{\"op\":\"pointer\",\"kind\":\"up\",\"x\":1,\"y\":0}]") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"text\",\"text\":\"_\"}") == ARGAND_RESULT_OK && shows("a_bcdX!"));
    /* A drag selects, and typing replaces the selection. */
    CHECK(send("[{\"op\":\"pointer\",\"kind\":\"down\",\"x\":0,\"y\":0},{\"op\":\"pointer\",\"kind\":\"move\",\"x\":3,\"y\":0,\"held\":true},"
               "{\"op\":\"pointer\",\"kind\":\"up\",\"x\":3,\"y\":0}]") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"text\",\"text\":\"Q\"}") == ARGAND_RESULT_OK && shows("QcdX!") && !shows("a_b"));
    CHECK(send("{\"op\":\"wheel\",\"x\":2,\"y\":0,\"dy\":1}") == ARGAND_RESULT_OK);

    /* Time advances the clock as argand_scene_advance does, and never backward. */
    CHECK(argand_scene_time(scene) == 0);
    CHECK(send("{\"op\":\"time\",\"us\":1500000}") == ARGAND_RESULT_OK && argand_scene_time(scene) == 1500000);
    CHECK(send("{\"op\":\"time\",\"us\":1000000}") != ARGAND_RESULT_OK && argand_scene_time(scene) == 1500000);

    /* Refused by name; a failed transaction runs none of its inputs. */
    CHECK(send("{\"op\":\"key\",\"key\":\"not-a-key\"}") != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "key"));
    CHECK(send("{\"op\":\"pointer\",\"x\":1,\"y\":0}") != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "kind"));
    CHECK(send("[{\"op\":\"text\",\"text\":\"never\"},{\"op\":\"no-such-op\"}]") != ARGAND_RESULT_OK);
    CHECK(!shows("never") && shows("QcdX!"));
    /* Input is top-level: not inside a batch. */
    CHECK(send("{\"op\":\"batch\",\"commands\":[{\"op\":\"text\",\"text\":\"x\"}]}") != ARGAND_RESULT_OK);

    /* A host that never acknowledges events can still type: when the event
     * queue is full the oldest event gives up its place. */
    for (int i = 0; i < 100; i++) CHECK(send("{\"op\":\"text\",\"text\":\"k\"}") == ARGAND_RESULT_OK);
    CHECK(shows("kkkkkkkkkk"));

    /* The vocabulary lists them. */
    ArgandJsonWriter *writer = NULL;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_help(scene, writer) == ARGAND_RESULT_OK);
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    CHECK(strstr(text, "\"pointer\"") && strstr(text, "\"wheel\"") && strstr(text, "\"paste\"") && strstr(text, "\"time\""));
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    puts("scene input: pointer, wheel, key, text, paste and time as commands");
    return 0;
}
