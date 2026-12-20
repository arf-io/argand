/* Toasts in a scene document: notification children stacked in the corner, the newest nearest it, the number shown,
 * the content below them, and what is refused. */
#include <argand/scene.h>
#include <argand/toasts.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene toasts line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {60, 16};
static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

/* Where a word is drawn; false when it is not. */
static bool find(const ArgandFrame *frame, const char *word, int32_t *at_x, int32_t *at_y)
{
    const size_t n = strlen(word);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y) {
        char row[64] = "";
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView view;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
            row[x] = view.glyph.count == 1 ? view.glyph.data[0] : '?';
        }
        const char *hit = strstr(row, word);
        if (hit && (size_t)(hit - row) + n <= size.columns) {
            *at_x = (int32_t)(hit - row);
            *at_y = y;
            return true;
        }
    }
    return false;
}

static const ArgandFrame *render(void)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    return frame;
}

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"toasts\",\"id\":\"t\",\"corner\":\"top-end\",\"shown\":2,\"gap\":1,\"margin\":1},"
               "{\"op\":\"label\",\"id\":\"under\",\"parent\":\"t\",\"text\":\"Under\",\"foreground\":\"#ffffff\"},"
               "{\"op\":\"notification\",\"id\":\"a\",\"parent\":\"t\",\"notification\":1,\"title\":\"Alpha\",\"columns\":20},"
               "{\"op\":\"notification\",\"id\":\"b\",\"parent\":\"t\",\"notification\":2,\"title\":\"Beta\",\"columns\":20},"
               "{\"op\":\"notification\",\"id\":\"g\",\"parent\":\"t\",\"notification\":3,\"title\":\"Gamma\",\"columns\":20}]") == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    int32_t ux, uy, ax, ay, bx, by, gx, gy;
    /* The content under the cards, the two newest at the top end, the newest nearest the corner; the oldest waits. */
    CHECK(find(frame, "Under", &ux, &uy) && ux == 0 && uy == 0);
    CHECK(find(frame, "Gamma", &gx, &gy) && find(frame, "Beta", &bx, &by) && !find(frame, "Alpha", &ax, &ay));
    CHECK(gy < by && gx >= 39 && bx == gx && gy >= 1);

    /* Three shown: the oldest farthest from the corner. */
    CHECK(send("{\"op\":\"toasts\",\"id\":\"t\",\"corner\":\"top-end\",\"shown\":3,\"gap\":1,\"margin\":1}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(find(frame, "Alpha", &ax, &ay) && find(frame, "Beta", &bx, &by) && find(frame, "Gamma", &gx, &gy));
    CHECK(gy < by && by < ay);

    /* The bottom start corner turns the stack over. */
    CHECK(send("{\"op\":\"toasts\",\"id\":\"t\",\"corner\":\"bottom-start\"}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(find(frame, "Alpha", &ax, &ay) && find(frame, "Beta", &bx, &by) && find(frame, "Gamma", &gx, &gy));
    CHECK(gy > by && by > ay && gx < 20);

    /* A card that lasts half a second from when it is given, at one second: drawn at 1.4 s, gone at 1.6 s, and
     * the oldest card is back in its place. */
    CHECK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"notification\",\"id\":\"d\",\"parent\":\"t\",\"notification\":4,\"title\":\"Delta\","
               "\"columns\":20,\"lasts\":500000}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_advance(scene, 1400000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    frame = render();
    int32_t dx, dy;
    CHECK(find(frame, "Delta", &dx, &dy) && !find(frame, "Alpha", &ax, &ay));
    CHECK(argand_scene_advance(scene, 1600000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    frame = render();
    CHECK(!find(frame, "Delta", &dx, &dy) && find(frame, "Alpha", &ax, &ay));

    /* What is refused. */
    CHECK(send("{\"op\":\"toasts\",\"id\":\"t\",\"corner\":\"middle\"}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"toasts\",\"id\":\"t\",\"shown\":-1}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"toasts\",\"id\":\"t\",\"colour\":1}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"notification\",\"id\":\"d\",\"lasts\":-1}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene toasts: ok\n");
    return 0;
}
