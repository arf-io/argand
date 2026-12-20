/* Breadcrumbs in a scene document: drawn as the C calls draw them, the content below the path, crumb-chosen with the
 * part's index, and what is refused. */
#include <argand/breadcrumb.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene breadcrumb line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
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
    "[{\"op\":\"breadcrumb\",\"id\":\"b\",\"parts\":[\"Home\",\"Projects\",\"Argand\"]},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/part\",\"value\":-1},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/b/crumb-chosen\",\"target\":\"/part\",\"valueFrom\":\"intentValue\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 1, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);

    /* The same path through the C calls. */
    const ArgandByteView parts[] = {{"Home", 4}, {"Projects", 8}, {"Argand", 6}};
    const ArgandBreadcrumbOptions options = {.parts = parts, .count = 3};
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_breadcrumb_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true},
                                  &options, &node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    CHECK(same_cells(frame, argand_tree_frame(tree)));
    argand_tree_destroy(tree);

    /* The children are the content, below the path. */
    CHECK(send("{\"op\":\"label\",\"id\":\"page\",\"parent\":\"b\",\"text\":\"inside\",\"foreground\":\"#ffffff\"}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 1, 0, 'H') && glyph(frame, 8, 0, 'P') && glyph(frame, 0, 1, 'i'));

    /* A press on a part raises crumb-chosen with its index. */
    press(9, 0);
    CHECK(value_of("/part") == 1);
    press(2, 0);
    CHECK(value_of("/part") == 0);

    /* A shorter path, many parts, and a field breadcrumbs do not have. */
    CHECK(send("{\"op\":\"breadcrumb\",\"id\":\"b\",\"parts\":[\"Home\"]}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    ArgandCellView view;
    CHECK(glyph(frame, 1, 0, 'H') && argand_frame_cell(frame, (ArgandCellPoint){8, 0}, &view) == ARGAND_RESULT_OK);
    CHECK(!view.glyph.count || view.glyph.data[0] == ' ');
    char many[2048] = "{\"op\":\"breadcrumb\",\"id\":\"b\",\"parts\":[";
    for (int i = 0; i < 40; ++i) snprintf(many + strlen(many), sizeof many - strlen(many), "%s\"P%d\"", i ? "," : "", i);
    strcat(many, "]}");
    CHECK(send(many) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 1, 0, 'P') && glyph(frame, 2, 0, '0'));
    CHECK(send("{\"op\":\"breadcrumb\",\"id\":\"b\",\"parts\":[\"A\"],\"colour\":1}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene breadcrumb: ok\n");
    return 0;
}
