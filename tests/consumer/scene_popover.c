/* Popovers in a scene document: a popover element on a modal stack beside the element it names, dismiss raised on
 * Escape and on a press outside it, and what is refused. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene popover line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {30, 6};
static ArgandScene *scene;
static const ArgandFrame *frame;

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

static void render(void) { CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK); }

static void dispatch(ArgandEvent e)
{
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &e, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
    render();
}

static void press(int32_t x, int32_t y)
{
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .position = {x, y},
        .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}});
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_POINTER_UP, .data.pointer = {.id = 1, .position = {x, y},
        .button = ARGAND_BUTTON_PRIMARY, .has_position = true}});
}

static char glyph(int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
    return view.glyph.count == 1 ? view.glyph.data[0] : view.glyph.count ? '?' : ' ';
}

static const char document[] =
    "[{\"op\":\"modal-stack\",\"id\":\"stack\"},"
    "{\"op\":\"box\",\"id\":\"col\",\"parent\":\"stack\",\"kind\":\"column\"},"
    "{\"op\":\"button\",\"id\":\"save\",\"parent\":\"col\",\"label\":\"Save\"},"
    "{\"op\":\"popover\",\"id\":\"pop\",\"parent\":\"stack\",\"anchor\":\"save\"},"
    "{\"op\":\"button\",\"id\":\"yes\",\"parent\":\"pop\",\"label\":\"Yes\"},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/seen\",\"value\":-1},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/pop/dismiss\",\"target\":\"/seen\","
    "\"valueFrom\":\"intentValue\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 1, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    render();
    /* Below Save, lined up with its start. */
    CHECK(glyph(1, 0) == 'S' && glyph(1, 1) == 'Y');

    /* Escape raises dismiss; so does a press outside it. */
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_ESCAPE, .state = ARGAND_KEY_PRESS}});
    CHECK(value_of("/seen") != -1);
    CHECK(send("{\"op\":\"set\",\"path\":\"/seen\",\"value\":-1}") == ARGAND_RESULT_OK);
    press(25, 4);
    CHECK(value_of("/seen") != -1);
    CHECK(send("{\"op\":\"set\",\"path\":\"/seen\",\"value\":-1}") == ARGAND_RESULT_OK);
    /* With stay a press outside raises nothing. To the right of Save, as wide as asked. */
    CHECK(send("{\"op\":\"popover\",\"id\":\"pop\",\"anchor\":\"save\",\"stay\":true,\"side\":\"right\",\"columns\":8}") == ARGAND_RESULT_OK);
    render();
    press(25, 4);
    CHECK(value_of("/seen") == -1);
    CHECK(glyph(1, 1) != 'Y');
    /* Beside a point, with no anchor. */
    CHECK(send("{\"op\":\"popover\",\"id\":\"pop\",\"anchor\":null,\"at\":{\"x\":20,\"y\":3}}") == ARGAND_RESULT_OK);
    render();
    CHECK(glyph(21, 3) == 'Y');
    /* The host closes it by removing it. */
    CHECK(send("{\"op\":\"remove\",\"id\":\"pop\"}") == ARGAND_RESULT_OK);
    render();
    CHECK(glyph(21, 3) != 'Y');

    /* Refused: an anchor not yet realized, one in content after the popover, a popover off a stack, an unknown side. */
    CHECK(send("{\"op\":\"popover\",\"id\":\"p2\",\"parent\":\"stack\",\"anchor\":\"nothing\"}") != ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"popover\",\"id\":\"p3\",\"parent\":\"stack\",\"anchor\":\"save\"},"
               "{\"op\":\"box\",\"id\":\"late\",\"parent\":\"stack\",\"kind\":\"column\"},"
               "{\"op\":\"button\",\"id\":\"later\",\"parent\":\"late\",\"label\":\"Later\"}]") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"popover\",\"id\":\"p3\",\"anchor\":\"later\"}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"popover\",\"id\":\"p4\",\"parent\":\"col\",\"anchor\":\"save\"}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"popover\",\"id\":\"p5\",\"parent\":\"stack\",\"anchor\":\"save\",\"side\":\"inside\"}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene popover: ok\n");
    return 0;
}
