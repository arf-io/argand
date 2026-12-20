/* The menu in a scene document: nested items drawn as the C calls draw them, menu-chosen with the item's number, and
 * what is refused. */
#include <argand/menu.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene menu line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {40, 12};
static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static double number;
static ArgandResult probe(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    (void)user;
    const ArgandStore *store = argand_scene_context_store(context);
    const ArgandByteView path = argand_scene_text(argand_scene_get(args, "path"));
    char name[64] = "";
    if (path.count >= sizeof name) return ARGAND_RESULT_INVALID_ARGUMENT;
    memcpy(name, path.data, path.count);
    const uint32_t slot = argand_store_find(store, name);
    if (slot == ARGAND_JSON_NONE || argand_store_kind(store, slot) != ARGAND_DATA_NUMBER) return ARGAND_RESULT_INVALID_ARGUMENT;
    number = argand_store_number(store, slot);
    return ARGAND_RESULT_OK;
}

static double value_of(const char *path)
{
    char json[128];
    snprintf(json, sizeof json, "{\"op\":\"probe\",\"path\":\"%s\"}", path);
    CHECK(send(json) == ARGAND_RESULT_OK);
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

static bool same_cells(const ArgandFrame *a, const ArgandFrame *b)
{
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView p, q;
            CHECK(argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) == ARGAND_RESULT_OK);
            CHECK(argand_frame_cell(b, (ArgandCellPoint){x, y}, &q) == ARGAND_RESULT_OK);
            if (p.glyph.count != q.glyph.count || (p.glyph.count && memcmp(p.glyph.data, q.glyph.data, p.glyph.count)) ||
                memcmp(&p.style, &q.style, sizeof p.style)) {
                fprintf(stderr, "cell %d,%d differs\n", x, y);
                return false;
            }
        }
    return true;
}

static const char document[] =
    "[{\"op\":\"menu\",\"id\":\"m\",\"items\":["
    "{\"label\":\"File\",\"id\":1,\"items\":[{\"label\":\"New\",\"shortcut\":\"^N\",\"id\":10},{\"separator\":true},"
    "{\"label\":\"Recent\",\"id\":12,\"items\":[{\"label\":\"a.txt\",\"id\":30,\"checked\":true}]}]},"
    "{\"label\":\"Help\",\"id\":3}]},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/chosen\",\"value\":0},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/m/menu-chosen\",\"target\":\"/chosen\",\"valueFrom\":\"intentValue\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 1, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    press(2, 0);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);

    /* The same items through the C calls, opened the same way. */
    const ArgandMenuItem items[] = {
        {.label = {"File", 4}, .id = 1}, {.label = {"New", 3}, .shortcut = {"^N", 2}, .depth = 1, .id = 10},
        {.depth = 1, .flags = ARGAND_MENU_SEPARATOR}, {.label = {"Recent", 6}, .depth = 1, .id = 12},
        {.label = {"a.txt", 5}, .depth = 2, .id = 30, .flags = ARGAND_MENU_CHECKED}, {.label = {"Help", 4}, .id = 3}};
    const ArgandMenuOptions options = {.items = items, .count = sizeof items / sizeof items[0]};
    ArgandTree *tree;
    ArgandNodeId menu;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_menu_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true},
                            &options, &menu) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    const ArgandEvent down = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .position = {2, 0}, .button = ARGAND_BUTTON_PRIMARY,
                                                                                .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
    ArgandDispatchResult routed;
    CHECK(argand_tree_dispatch(tree, &down, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    CHECK(same_cells(frame, argand_tree_frame(tree)));
    argand_tree_destroy(tree);

    /* Choosing New raises menu-chosen with its number. */
    press(3, 2);
    CHECK(value_of("/chosen") == 10);
    press(8, 0);
    CHECK(value_of("/chosen") == 3);

    /* A separator on the bar, and a field the item does not have, are refused. */
    CHECK(send("{\"op\":\"menu\",\"id\":\"m\",\"items\":[{\"separator\":true}]}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"menu\",\"id\":\"m\",\"items\":[{\"label\":\"A\",\"colour\":1}]}") != ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene menu: ok\n");
    return 0;
}
