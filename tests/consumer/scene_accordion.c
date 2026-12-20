/* Accordions in a scene document: drawn as the C calls draw them, a section's body below its title, section-opened
 * and section-closed with the section's index, and what is refused. */
#include <argand/accordion.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene accordion line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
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
    "[{\"op\":\"accordion\",\"id\":\"a\",\"titles\":[\"One\",\"Two\",\"Three\"],\"open\":[1]},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/opened\",\"value\":-1},"
    "{\"op\":\"define\",\"path\":\"/closed\",\"value\":-1},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/a/section-opened\",\"target\":\"/opened\",\"valueFrom\":\"intentValue\"},"
    "{\"op\":\"trigger\",\"id\":2,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/a/section-closed\",\"target\":\"/closed\",\"valueFrom\":\"intentValue\"}]";

static const char bodies[] =
    "[{\"op\":\"label\",\"id\":\"b0\",\"parent\":\"a\",\"text\":\"first\",\"foreground\":\"#ffffff\"},"
    "{\"op\":\"label\",\"id\":\"b1\",\"parent\":\"a\",\"text\":\"second\",\"foreground\":\"#ffffff\"},"
    "{\"op\":\"label\",\"id\":\"b2\",\"parent\":\"a\",\"text\":\"third\",\"foreground\":\"#ffffff\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 1, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);

    /* The same titles through the C calls. */
    const ArgandByteView titles[] = {{"One", 3}, {"Two", 3}, {"Three", 5}};
    const bool open[] = {false, true, false};
    const ArgandAccordionOptions options = {.titles = titles, .count = 3, .open = open};
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_accordion_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true},
                                 &options, &node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    CHECK(same_cells(frame, argand_tree_frame(tree)));
    argand_tree_destroy(tree);

    /* The children are the bodies: Two's below its title, and Three's title below that. */
    CHECK(send(bodies) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 3, 0, 'O') && glyph(frame, 3, 1, 'T') && glyph(frame, 0, 2, 's') && glyph(frame, 3, 3, 'T'));

    /* A press on a title raises section-opened or section-closed with its index. */
    press(3, 0);
    CHECK(value_of("/opened") == 0);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 0, 1, 'f') && glyph(frame, 3, 2, 'T') && glyph(frame, 0, 3, 's'));
    press(3, 2);
    CHECK(value_of("/closed") == 1);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 3, 2, 'T') && glyph(frame, 3, 3, 'T') && glyph(frame, 7, 3, 'e'));

    /* An open section past the titles, two open with single, and a field accordions do not have, are refused. */
    CHECK(send("{\"op\":\"accordion\",\"id\":\"a\",\"titles\":[\"A\"],\"open\":[3]}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "one of the titles"));
    CHECK(send("{\"op\":\"accordion\",\"id\":\"a\",\"open\":[0,1],\"single\":true}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "one section at most"));
    CHECK(send("{\"op\":\"accordion\",\"id\":\"a\",\"titles\":[\"A\"],\"colour\":1}") != ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    /* Many titles: more than the stack holds. */
    char many[2048] = "{\"op\":\"accordion\",\"id\":\"a\",\"open\":[39],\"titles\":[";
    for (int i = 0; i < 40; ++i) snprintf(many + strlen(many), sizeof many - strlen(many), "%s\"T%d\"", i ? "," : "", i);
    strcat(many, "]}");
    CHECK(send(many) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    CHECK(glyph(frame, 3, 0, 'T') && glyph(frame, 4, 0, '0'));
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene accordion: ok\n");
    return 0;
}
