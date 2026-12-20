/* A command palette in a scene document: the commands as a menu's items, the query, the best match first, a press
 * that is menu-chosen with the command's id, and what is refused. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene palette command line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {40, 8};
static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static double number;

static ArgandResult probe(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    (void)user;
    const ArgandStore *store = argand_scene_context_store(context);
    const uint32_t slot = argand_store_find(store, "/chosen");
    if (slot == ARGAND_JSON_NONE || argand_store_kind(store, slot) != ARGAND_DATA_NUMBER) return ARGAND_RESULT_INVALID_ARGUMENT;
    (void)args;
    number = argand_store_number(store, slot);
    return ARGAND_RESULT_OK;
}

static double chosen(void)
{
    CHECK(send("{\"op\":\"probe\"}") == ARGAND_RESULT_OK);
    return number;
}

static void press(int32_t x, int32_t y)
{
    for (int up = 0; up < 2; ++up) {
        const ArgandEvent e = {.kind = up ? ARGAND_EVENT_POINTER_UP : ARGAND_EVENT_POINTER_DOWN,
                               .data.pointer = {.id = 1, .position = {x, y}, .button = ARGAND_BUTTON_PRIMARY,
                                                .pressed = up ? 0 : ARGAND_BUTTON_PRIMARY, .has_position = true}};
        ArgandDispatchResult routed;
        CHECK(argand_scene_dispatch(scene, &e, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
    }
}

/* A row of a frame as text, an empty cell as a space. */
static const char *row(const ArgandFrame *frame, int32_t y)
{
    static char text[256];
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        CHECK(at + view.glyph.count < sizeof text);
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    text[at] = 0;
    return text;
}

static const ArgandFrame *render(void)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    return frame;
}

static const char document[] =
    "[{\"op\":\"palette-command\",\"id\":\"pc\",\"ascii\":true,\"placeholder\":\"Find a command\",\"items\":["
    "{\"label\":\"File\",\"items\":[{\"label\":\"New\",\"id\":1,\"shortcut\":\"Ctrl+N\"},{\"label\":\"Save\",\"id\":2},"
    "{\"separator\":true},{\"label\":\"Save As\",\"id\":3}]},"
    "{\"label\":\"View\",\"items\":[{\"label\":\"Wrap\",\"id\":4,\"checked\":true}]},{\"label\":\"Help\",\"id\":5}]},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/chosen\",\"value\":-1},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/pc/menu-chosen\",\"target\":\"/chosen\","
    "\"valueFrom\":\"intentValue\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    const ArgandSceneOp op = {.name = "probe", .help = "Reads /chosen.", .kind = ARGAND_SCENE_OP_COMMAND, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    /* Every command in the given order under the query and the divider. */
    CHECK(strstr(row(frame, 0), "Find a command") && row(frame, 1)[0] == '-');
    CHECK(strstr(row(frame, 2), "File > New") && strstr(row(frame, 2), "Ctrl+N") && strstr(row(frame, 6), "Help"));

    /* A query from the document: the best match first; a press on it is menu-chosen with its id. */
    CHECK(send("{\"op\":\"palette-command\",\"id\":\"pc\",\"ascii\":true,\"query\":\"wr\",\"items\":["
               "{\"label\":\"File\",\"items\":[{\"label\":\"New\",\"id\":1},{\"label\":\"Save\",\"id\":2}]},"
               "{\"label\":\"View\",\"items\":[{\"label\":\"Wrap\",\"id\":4}]}]}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 0), "wr") && strstr(row(frame, 2), "View > Wrap") && !strstr(row(frame, 3), ">"));
    press(4, 2);
    render();
    CHECK(chosen() == 4.0);
    /* Without a query the document keeps what was typed. */
    CHECK(send("{\"op\":\"palette-command\",\"id\":\"pc\",\"items\":[{\"label\":\"Wrap\",\"id\":4},{\"label\":\"Write\",\"id\":6}]}")
          == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 0), "wr") && strstr(row(frame, 2), "Wrap") && strstr(row(frame, 3), "Write"));

    /* What is refused. */
    CHECK(send("{\"op\":\"palette-command\",\"id\":\"pc\",\"query\":\"two\\nlines\"}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"palette-command\",\"id\":\"pc\",\"items\":[{\"label\":\"A\",\"separator\":true}]}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"palette-command\",\"id\":\"pc\",\"placeholder\":7}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"palette-command\",\"id\":\"pc\",\"colour\":1}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene palette command: ok\n");
    return 0;
}
