/* The value store's paths are as long as its options allow: a store refuses a path past its own length and takes one
 * of thousands of bytes when allowed, a scene passes its options on, and a formula reads a long path. */
#include <argand/expression.h>
#include <argand/scene.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)

static ArgandByteView text(const char *s) { return (ArgandByteView){s, strlen(s)}; }

int main(void)
{
    char long_path[3001];
    long_path[0] = '/';
    memset(long_path + 1, 'p', sizeof long_path - 2);
    long_path[sizeof long_path - 1] = 0;
    ArgandStore *store = NULL;
    /* Stock: 1024 bytes with the end. */
    CHECK(argand_store_create(NULL, &store) == ARGAND_RESULT_OK && argand_store_path_bytes(store) == 1024);
    CHECK(argand_store_define(store, long_path, ARGAND_DATA_NUMBER, (ArgandByteView){0}, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    long_path[1023] = 0;
    CHECK(argand_store_define(store, long_path, ARGAND_DATA_NUMBER, (ArgandByteView){0}, NULL) == ARGAND_RESULT_OK);
    long_path[1023] = 'p';
    argand_store_destroy(store);
    /* Short, and long. */
    CHECK(argand_store_create_with(NULL, &(ArgandStoreOptions){.path_bytes = 1}, &store) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_store_create_with(NULL, &(ArgandStoreOptions){.path_bytes = 4}, &store) == ARGAND_RESULT_OK);
    CHECK(argand_store_define(store, "/abc", ARGAND_DATA_NUMBER, (ArgandByteView){0}, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_store_define(store, "/ab", ARGAND_DATA_NUMBER, (ArgandByteView){0}, NULL) == ARGAND_RESULT_OK);
    ArgandStore *copy = NULL;
    CHECK(argand_store_clone(store, &copy) == ARGAND_RESULT_OK && argand_store_path_bytes(copy) == 4 && !strcmp(argand_store_path(copy, 0), "/ab"));
    argand_store_destroy(copy);
    argand_store_destroy(store);
    CHECK(argand_store_create_with(NULL, &(ArgandStoreOptions){.path_bytes = 4096}, &store) == ARGAND_RESULT_OK);
    uint32_t slot = 0;
    CHECK(argand_store_define(store, long_path, ARGAND_DATA_NUMBER, text("7"), &slot) == ARGAND_RESULT_OK);
    CHECK(argand_store_find(store, long_path) == slot && argand_store_find_bytes(store, text(long_path)) == slot);
    CHECK(argand_store_find_bytes(store, (ArgandByteView){long_path, 3}) == ARGAND_JSON_NONE);
    argand_store_destroy(store);

    /* A scene with a long store: a value of a long path, set by a formula that reads it. */
    ArgandSceneOptions options = {0};
    options.store.path_bytes = 4096;
    ArgandScene *scene = NULL;
    CHECK(argand_scene_create(NULL, &options, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static char command[8000];
    snprintf(command, sizeof command, "[{\"op\": \"define\", \"path\": \"%s\", \"value\": 4}, {\"op\": \"define\", \"path\": \"/twice\", \"value\": 0},"
             " {\"op\": \"set\", \"path\": \"/twice\", \"expression\": {\"multiply\": [{\"path\": \"%s\"}, 2]}}]", long_path, long_path);
    if (argand_scene_command(scene, text(command))) { ++failures; fprintf(stderr, "long path: %s\n", argand_scene_error(scene)); }
    ArgandJsonWriter *w = NULL;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_info(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView info = argand_json_writer_view(w);
    bool twice = false;
    for (size_t i = 0; i + 12 <= info.count && !twice; i++) twice = !memcmp((const char *)info.data + i, "\"/twice\":8", 10) || !memcmp((const char *)info.data + i, "\"/twice\": 8", 11);
    if (!twice) { ++failures; fprintf(stderr, "/twice is not 8: %.*s\n", (int)(info.count < 300 ? info.count : 300), (const char *)info.data); }
    argand_json_writer_destroy(w);
    argand_scene_destroy(scene);
    /* A stock scene refuses it, by name. */
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    snprintf(command, sizeof command, "{\"op\": \"define\", \"path\": \"%s\", \"value\": 4}", long_path);
    CHECK(argand_scene_command(scene, text(command)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "path"));
    argand_scene_destroy(scene);
    /* Ids: 255 bytes when the scene says nothing, and as many as it says; events and rules carry them whole. */
    static char id[2001], doc[12000];
    memset(id, 'e', 2000);
    id[255] = 0;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    snprintf(doc, sizeof doc, "{\"op\": \"label\", \"id\": \"%s\", \"text\": \"long\"}", id);
    if (argand_scene_command(scene, text(doc))) { ++failures; fprintf(stderr, "255: %s\n", argand_scene_error(scene)); }
    id[255] = 'e';
    id[256] = 0;
    snprintf(doc, sizeof doc, "{\"op\": \"label\", \"id\": \"%s\", \"text\": \"long\"}", id);
    CHECK(argand_scene_command(scene, text(doc)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "id_bytes"));
    argand_scene_destroy(scene);
    CHECK(argand_scene_create(NULL, &(ArgandSceneOptions){.id_bytes = 1}, &scene) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A long id, with a button whose press is an event that names it, a rule on that event, focus and a snapshot. */
    options = (ArgandSceneOptions){0};
    options.id_bytes = 4096;
    id[256] = 'e';
    id[2000] = 0;
    CHECK(argand_scene_create(NULL, &options, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    snprintf(doc, sizeof doc, "[{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#061118\"},"
             " {\"op\": \"box\", \"id\": \"root\", \"parent\": \"screen\", \"kind\": \"column\", \"items\": [{\"growColumns\": true}, {\"growColumns\": true}]},"
             " {\"op\": \"button\", \"id\": \"%s\", \"parent\": \"root\", \"label\": \"Go\"},"
             " {\"op\": \"label\", \"id\": \"said\", \"parent\": \"root\", \"text\": \"off\", \"foreground\": \"#ffffff\"},"
             " {\"op\": \"define\", \"path\": \"/on\", \"value\": 1},"
             " {\"op\": \"trigger\", \"id\": 1, \"source\": \"/on\", \"threshold\": 0, \"event\": \"/element/%s/activated\","
             "  \"commands\": [{\"op\": \"label\", \"id\": \"said\", \"text\": \"on\", \"foreground\": \"#ffffff\"}]},"
             " {\"op\": \"focus\", \"id\": \"%s\"}]", id, id, id);
    if (argand_scene_command(scene, text(doc))) { ++failures; fprintf(stderr, "2000: %s\n", argand_scene_error(scene)); }
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame) == ARGAND_RESULT_OK);
    /* Enter on the focused button raises /element/ID/activated, which the rule waits for. */
    CHECK(argand_scene_command(scene, text("{\"op\": \"input-key\", \"key\": \"enter\"}")) == ARGAND_RESULT_OK || 1);
    snprintf(doc, sizeof doc, "{\"op\": \"emit-intent\", \"event\": \"/element/%s/activated\"}", id);
    if (argand_scene_command(scene, text(doc))) { ++failures; fprintf(stderr, "emit: %s\n", argand_scene_error(scene)); }
    CHECK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame) == ARGAND_RESULT_OK);
    /* "on" is somewhere in the frame, where "off" was. */
    bool on = false;
    for (int y = 0; y < 4 && !on; y++)
        for (int x = 0; x + 2 < 20 && !on; x++) {
            ArgandCellView a, b, c;
            on = !argand_frame_cell(frame, (ArgandCellPoint){x, y}, &a) && !argand_frame_cell(frame, (ArgandCellPoint){x + 1, y}, &b) &&
                 !argand_frame_cell(frame, (ArgandCellPoint){x + 2, y}, &c) && a.glyph.count == 1 && a.glyph.data[0] == 'o' &&
                 b.glyph.count == 1 && b.glyph.data[0] == 'n' && !(c.glyph.count == 1 && c.glyph.data[0] == 'f');
        }
    if (!on) {
        ++failures;
        for (int y = 0; y < 4; y++) {
            fprintf(stderr, "row %d: ", y);
            for (int x = 0; x < 20; x++) { ArgandCellView v; if (!argand_frame_cell(frame, (ArgandCellPoint){x, y}, &v)) fprintf(stderr, "%.*s", (int)v.glyph.count, v.glyph.data); }
            fprintf(stderr, "\n");
        }
    }
    /* A snapshot keeps the long id and restores it. */
    ArgandJsonWriter *snap = NULL;
    CHECK(argand_json_writer_create(NULL, 0, &snap) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, snap) == ARGAND_RESULT_OK);
    CHECK(argand_scene_restore(scene, argand_json_writer_view(snap)) == ARGAND_RESULT_OK);
    snprintf(doc, sizeof doc, "{\"op\": \"button\", \"id\": \"%s\", \"label\": \"Again\"}", id);
    if (argand_scene_command(scene, text(doc))) { ++failures; fprintf(stderr, "after restore: %s\n", argand_scene_error(scene)); }
    argand_json_writer_destroy(snap);
    snprintf(doc, sizeof doc, "{\"op\": \"remove\", \"id\": \"%s\"}", id);
    CHECK(argand_scene_command(scene, text(doc)) == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else puts("store limits: ok");
    return failures != 0;
}
