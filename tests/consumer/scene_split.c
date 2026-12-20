/* A split in a scene document: drawn as the C calls draw it, split-moved with the cell the edge stands on, kept out
 * of the Tab order unless made focusable, and what is refused. */
#include <argand/scene.h>
#include <argand/split.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene split line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {21, 2};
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

static void pointer(ArgandEventKind kind, int32_t x)
{
    const uint32_t pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY;
    const uint32_t button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY;
    const ArgandEvent e = {.kind = kind, .data.pointer = {.id = 1, .position = {x, 0}, .button = button, .pressed = pressed, .has_position = true}};
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &e, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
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
    "[{\"op\":\"split\",\"id\":\"s\",\"shares\":[1,2],\"least\":[3]},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/at\",\"value\":-1},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/s/split-moved\",\"target\":\"/at\",\"valueFrom\":\"intentValue\"}]";
static const char parts[] =
    "[{\"op\":\"label\",\"id\":\"a\",\"parent\":\"s\",\"text\":\"left\",\"focusable\":true},"
    "{\"op\":\"label\",\"id\":\"b\",\"parent\":\"s\",\"text\":\"right\",\"focusable\":true}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 1, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);

    /* With no parts there is nothing to draw, as with the C calls. */
    const double shares[] = {1, 2};
    const uint32_t least[] = {3};
    const ArgandSplitOptions options = {.shares = shares, .least = least, .count = 1};
    ArgandTree *tree;
    ArgandNodeId split;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_split_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &options, &split) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    CHECK(same_cells(frame, argand_tree_frame(tree)));
    argand_tree_destroy(tree);

    /* Two parts: 20 cells shared 1:2 are 6.67 and 13.33, and the cell over goes to the larger fraction, so the edge
     * stands on cell 7. A drag raises split-moved with the cell under it. */
    CHECK(send(parts) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){7, 1}, &cell) == ARGAND_RESULT_OK && cell.glyph.count == 3);
    pointer(ARGAND_EVENT_POINTER_DOWN, 7);
    pointer(ARGAND_EVENT_POINTER_MOVE, 12);
    CHECK(value_of("/at") == 12);
    pointer(ARGAND_EVENT_POINTER_MOVE, 1);
    CHECK(value_of("/at") == 3);
    pointer(ARGAND_EVENT_POINTER_UP, 1);
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){3, 0}, &cell) == ARGAND_RESULT_OK && cell.glyph.count == 3);

    /* The split is not in the Tab order: Tab goes from part to part, and Right never reaches it as its target. */
    const ArgandEvent right = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_RIGHT, .state = ARGAND_KEY_PRESS}};
    const ArgandEvent tab = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_TAB, .state = ARGAND_KEY_PRESS}};
    const ArgandDispatchPolicy traverse = {.traverse_focus = true};
    ArgandDispatchResult routed;
    for (int i = 0; i < 3; ++i) {
        CHECK(argand_scene_dispatch(scene, &tab, (ArgandByteView){0}, &traverse, &routed) == ARGAND_RESULT_OK);
        CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
        CHECK(argand_scene_dispatch(scene, &right, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
        CHECK(value_of("/at") == 3);
    }

    /* Made focusable, its keys move the edge, from where the configured shares put it again. */
    CHECK(send("{\"op\":\"split\",\"id\":\"s\",\"shares\":[1,2],\"focusable\":true,\"ascii\":true}") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"focus\",\"id\":\"s\"}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(argand_scene_dispatch(scene, &right, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
    CHECK(value_of("/at") == 8);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){8, 0}, &cell) == ARGAND_RESULT_OK && cell.glyph.count == 1 && cell.glyph.data[0] == '|');

    /* A share that is not above zero, and a field splits do not have, are refused. */
    CHECK(send("{\"op\":\"split\",\"id\":\"s\",\"shares\":[1,0]}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"split\",\"id\":\"s\",\"least\":[-1]}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"split\",\"id\":\"s\",\"colour\":1}") != ARGAND_RESULT_OK);

    /* More parts than the op keeps on its stack, in a split that is the third part. */
    char many[4096];
    size_t at = (size_t)snprintf(many, sizeof many, "[{\"op\":\"split\",\"id\":\"m\",\"parent\":\"s\",\"shares\":[");
    for (int i = 0; i < 40; ++i) at += (size_t)snprintf(many + at, sizeof many - at, i ? ",1" : "1");
    at += (size_t)snprintf(many + at, sizeof many - at, "],\"least\":[");
    for (int i = 0; i < 40; ++i) at += (size_t)snprintf(many + at, sizeof many - at, i ? ",1" : "1");
    snprintf(many + at, sizeof many - at, "]}]");
    CHECK(send(many) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene split: ok\n");
    return 0;
}
