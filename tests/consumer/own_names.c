/* A program may call its functions what it likes. The library keeps names of its own between its files (src/inner_names.h);
 * a program that has functions of those names is not called by the library in place of them. */
#include <argand/component.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int taken;
/* A few of the library's, one of each kind of file. The program's own say that they were called. */
#define OWN(name) int name(void); int name(void) { ++taken; fprintf(stderr, "the library called the program's " #name "\n"); return 0; }
OWN(scene_words)
#ifndef OWN_NAMES_ONE
OWN(scene_element)
OWN(scene_begin)
OWN(scene_place)
OWN(scene_backdrop_layers)
OWN(style_of)
OWN(mount_of)
OWN(spatial_obj_decode)
char rect_fields[4];
#endif

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "own names consumer line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;
static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"choice\",\"id\":\"boats\",\"kind\":\"list\",\"entries\":[{\"label\":\"Wren\"},{\"label\":\"Tern\"}],\"selected\":0}") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"define\",\"path\":\"/boat\",\"value\":\"\"}") == ARGAND_RESULT_OK);
    /* What was chosen is asked for in words: the call that a program's scene_words took. */
    CHECK(send("{\"op\":\"trigger\",\"id\":1,\"event\":\"/element/boats/choice-changed\",\"whenExpression\":true,\"commands\":[{\"op\":\"set\",\"path\":\"/boat\",\"expression\":{\"intentPath\":\"/text\"}}]}") == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, (ArgandCellSize){12, 2}, &frame) == ARGAND_RESULT_OK);
    ArgandDispatchResult result;
    const ArgandEvent down = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = 1000,
                              .data.pointer = {.id = 1, .position = {2, 1}, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
    CHECK(argand_scene_dispatch(scene, &down, (ArgandByteView){0}, NULL, &result) == ARGAND_RESULT_OK);
    ArgandEvent up = down;
    up.kind = ARGAND_EVENT_POINTER_UP;
    up.at = 2000;
    up.data.pointer.pressed = 0;
    CHECK(argand_scene_dispatch(scene, &up, (ArgandByteView){0}, NULL, &result) == ARGAND_RESULT_OK);
    CHECK(argand_scene_advance(scene, 100000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_info(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    char *text = malloc(view.count + 1);
    CHECK(text);
    memcpy(text, view.data, view.count);
    text[view.count] = 0;
    if (!strstr(text, "\"/boat\":\"Tern\"")) { fprintf(stderr, "own names consumer: the boat is not Tern: %s\n", text); return EXIT_FAILURE; }
    free(text);
    argand_json_writer_destroy(w);
    argand_scene_destroy(scene);
    CHECK(!taken);
    puts("own names consumer: a program's own functions are its own");
    return EXIT_SUCCESS;
}
