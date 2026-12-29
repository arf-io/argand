/* Tooltips in a scene document: a tooltip element over a part of a screen, and a tip on any element inside it,
 * shown when the pointer rests there; a tip with no tooltip around it is refused. */
#include <argand/scene.h>
#include <argand/tooltip.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene tooltip line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {30, 4};
static ArgandScene *scene;
static const ArgandFrame *frame;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static void at(ArgandTimeUs now)
{
    CHECK(argand_scene_advance(scene, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
}

static void move(int32_t x, int32_t y, ArgandTimeUs when)
{
    const ArgandEvent e = {.kind = ARGAND_EVENT_POINTER_MOVE, .at = when, .data.pointer = {.id = 1, .position = {x, y}, .has_position = true}};
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &e, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
}

static char glyph(int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
    return view.glyph.count == 1 ? view.glyph.data[0] : view.glyph.count ? '?' : ' ';
}

static const char document[] =
    "[{\"op\":\"tooltip\",\"id\":\"tips\",\"delay\":200},"
    "{\"op\":\"box\",\"id\":\"col\",\"parent\":\"tips\",\"kind\":\"column\",\"gap\":1},"
    "{\"op\":\"label\",\"id\":\"top\",\"parent\":\"col\",\"text\":\"top\",\"hitTestable\":true},"
    "{\"op\":\"button\",\"id\":\"save\",\"parent\":\"col\",\"label\":\"Save\",\"tip\":\"Save the file\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    at(0);
    CHECK(glyph(1, 1) != 'S');

    /* Resting on the button for the delay shows its tip above it, on the row between. */
    move(2, 2, 1000000);
    at(1000000);
    at(1199000);
    CHECK(glyph(1, 1) != 'S');
    at(1200000);
    CHECK(glyph(1, 1) == 'S' && glyph(13, 1) == 'e');
    move(25, 0, 1300000);
    at(1300000);
    CHECK(glyph(1, 1) != 'S');

    /* A tip changed with the element; an empty one takes it away. */
    CHECK(send("{\"op\":\"button\",\"id\":\"save\",\"label\":\"Save\",\"tip\":\"Keep it\"}") == ARGAND_RESULT_OK);
    move(2, 2, 2000000);
    at(2000000);
    at(2200000);
    CHECK(glyph(1, 1) == 'K');
    move(25, 0, 2300000);
    CHECK(send("{\"op\":\"button\",\"id\":\"save\",\"label\":\"Save\",\"tip\":\"\"}") == ARGAND_RESULT_OK);
    move(2, 2, 3000000);
    at(3000000);
    at(3500000);
    CHECK(glyph(1, 1) != 'K');

    /* The host's own fields, and what is refused: a tip outside a tooltip, a field tooltips do not have. */
    CHECK(send("{\"op\":\"tooltip\",\"id\":\"tips\",\"delay\":100,\"width\":20,\"below\":true}") == ARGAND_RESULT_OK);
    at(4000000);
    CHECK(send("{\"op\":\"tooltip\",\"id\":\"tips\",\"colour\":1}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"button\",\"id\":\"lone\",\"label\":\"Lone\",\"tip\":\"nowhere to show\"}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"button\",\"id\":\"lone\",\"label\":\"Lone\"}") == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene tooltip: ok\n");
    return 0;
}
