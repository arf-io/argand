/* argand_kit_scene_render counts the scenes that kept their frame. A bar that moves is painted into the frame the scene
 * already shows, so the same frame comes back: that scene was painted, not kept. */
#include "kit.h"

#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); \
} } while (0)

static void command(ArgandScene *scene, const char *text)
{
    CHECK(argand_scene_command(scene, (ArgandByteView){text, strlen(text)}) == ARGAND_RESULT_OK);
}

int main(void)
{
    const ArgandCellSize size = {20, 3};
    const ArgandFrame *first, *second, *third;
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    command(scene, "[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\",\"item\":{\"growColumns\":true}},"
                   "{\"op\":\"progress\",\"id\":\"bar\",\"parent\":\"root\",\"maximum\":10,\"value\":2}]");
    CHECK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_kit_scene_render(scene, size, &first) == ARGAND_RESULT_OK);
    CHECK(argand_kit_scene_renders(false) == 1 && argand_kit_scene_renders(true) == 0);

    CHECK(argand_kit_scene_render(scene, size, &second) == ARGAND_RESULT_OK);
    CHECK(second == first && argand_kit_scene_renders(false) == 2 && argand_kit_scene_renders(true) == 1);

    command(scene, "{\"op\":\"progress\",\"id\":\"bar\",\"value\":9}");
    CHECK(argand_kit_scene_render(scene, size, &third) == ARGAND_RESULT_OK);
    CHECK(third == second);     /* Painted in place: what makes the frame alone no answer. */
    CHECK(argand_kit_scene_renders(false) == 3 && argand_kit_scene_renders(true) == 1);
    argand_scene_destroy(scene);
    puts("A scene painted in place is counted as painted.");
    return 0;
}
