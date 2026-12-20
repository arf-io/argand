/* Tabs in a scene document: drawn as the C calls draw them, the selected child shown, tab-selected with the page's
 * index, and what is refused. */
#include <argand/scene.h>
#include <argand/tabs.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene tabs line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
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

static bool glyph(const ArgandFrame *frame, int32_t x, int32_t y, char want)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
    if (view.glyph.count == 1 && view.glyph.data[0] == want) return true;
    fprintf(stderr, "cell %d,%d is '%.*s', not '%c'\n", x, y, (int)view.glyph.count, view.glyph.data, want);
    return false;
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
    "[{\"op\":\"tabs\",\"id\":\"t\",\"names\":[\"One\",\"Two\",\"Three\"],\"selected\":1},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/page\",\"value\":-1},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/t/tab-selected\",\"target\":\"/page\",\"valueFrom\":\"intentValue\"}]";

static const char pages[] =
    "[{\"op\":\"label\",\"id\":\"p0\",\"parent\":\"t\",\"text\":\"first\",\"foreground\":\"#ffffff\"},"
    "{\"op\":\"label\",\"id\":\"p1\",\"parent\":\"t\",\"text\":\"second\",\"foreground\":\"#ffffff\"},"
    "{\"op\":\"label\",\"id\":\"p2\",\"parent\":\"t\",\"text\":\"third\",\"foreground\":\"#ffffff\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 1, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);

    /* The same names through the C calls. */
    const ArgandByteView names[] = {{"One", 3}, {"Two", 3}, {"Three", 5}};
    const ArgandTabsOptions options = {.names = names, .count = 3, .selected = 1};
    ArgandTree *tree;
    ArgandNodeId tabs;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tabs_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true},
                            &options, &tabs) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    CHECK(same_cells(frame, argand_tree_frame(tree)));
    argand_tree_destroy(tree);

    /* The children are the pages: the selected one is shown below the names. */
    CHECK(send(pages) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 0, 1, 's') && glyph(frame, 6, 0, 'T'));

    /* A press on a name raises tab-selected with its index and shows its page. */
    press(1, 0);
    CHECK(value_of("/page") == 0);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 0, 1, 'f'));
    press(12, 0);
    CHECK(value_of("/page") == 2);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 0, 1, 't'));

    /* A selection past the names, and a field tabs do not have, are refused. */
    CHECK(send("{\"op\":\"tabs\",\"id\":\"t\",\"names\":[\"A\"],\"selected\":3}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"tabs\",\"id\":\"t\",\"names\":[\"A\"],\"colour\":1}") != ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene tabs: ok\n");
    return 0;
}
