/* A component's output becomes events after each dispatch and after each advance, also of a scene with nothing else to do
 * than to let time pass; in the transaction that brings it, so that rules hear it, and refused with it. */
#include <argand/layout.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene collect line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;
static int waits, asked;
static bool refuse;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandResult apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return ARGAND_RESULT_OK;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), argand_scene_context_mount(c), &(ArgandBoxLayout){0}, &node);
    return r ? r : argand_scene_context_bind(c, node);
}

static ArgandResult collect(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    CHECK(!a);
    ++asked;
    if (refuse) return argand_scene_context_fail(c, NULL, "Not now");
    if (!waits) return ARGAND_RESULT_OK;
    const ArgandResult r = argand_scene_context_emit(c, "deposit", waits, (ArgandByteView){0});
    if (!r) waits = 0;
    return r;
}

static bool told(const char *what)
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    char *text = calloc(1, view.count + 1);
    CHECK(text);
    memcpy(text, view.data, view.count);
    const bool found = strstr(text, what) != NULL;
    free(text);
    argand_json_writer_destroy(w);
    return found;
}

int main(void)
{
    const ArgandSceneOp op = {.name = "box", .help = "A box that says something", .kind = ARGAND_SCENE_OP_ELEMENT, .apply = apply, .collect = collect};
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"box\",\"id\":\"b\"}]") == ARGAND_RESULT_OK);

    /* Nothing but the clock moves, and it is asked all the same. */
    waits = 3;
    CHECK(argand_scene_advance(scene, 20000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(asked == 1 && !waits && told("/element/b/deposit"));

    /* After a dispatch too, and a rule hears what was said in that same step: the first of it first. */
    CHECK(send("[{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/heard\"},"
               "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/b/deposit\",\"target\":\"/heard\",\"valueFrom\":\"intentValue\"}]") == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, (ArgandCellSize){4, 2}, &frame) == ARGAND_RESULT_OK);
    ArgandDispatchResult routed;
    const ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'a'}};
    waits = 1;
    asked = 0;
    CHECK(argand_scene_dispatch(scene, &key, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
    CHECK(asked == 1 && !waits && told("\"path\":\"/heard\",\"type\":\"number\",\"value\":3"));

    /* With rules there is more to do in an advance; it is asked once for all steps of it. */
    waits = 2;
    asked = 0;
    CHECK(argand_scene_advance(scene, 900000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(asked == 1 && !waits && argand_scene_time(scene) == 900000);

    /* What it cannot say yet holds the advance up, and nothing is lost. */
    refuse = true;
    waits = 5;
    CHECK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "Not now"));
    CHECK(argand_scene_time(scene) == 900000 && waits == 5);
    refuse = false;
    CHECK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && !waits);
    argand_scene_destroy(scene);
    return EXIT_SUCCESS;
}
