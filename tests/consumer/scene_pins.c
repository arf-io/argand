/* The pins of a scene: labels tied to points of a model and of a graph in space, and what the scene says where they
 * cannot be. With them the width, label and light of the graph's edges, which are fields of the same view. */
#include <argand/scene.h>
#include <argand/scene_spatial.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene pins line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandByteView bytes(const char *text) { return (ArgandByteView){text, strlen(text)}; }

static ArgandScene *started(void)
{
    ArgandScene *scene = NULL;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_spatial(scene) == ARGAND_RESULT_OK);
    return scene;
}

static void say(ArgandScene *scene, const char *command)
{
    if (argand_scene_command(scene, bytes(command)) == ARGAND_RESULT_OK) return;
    fprintf(stderr, "scene pins: %s\n", argand_scene_error(scene));
    exit(EXIT_FAILURE);
}

static void refuses(ArgandScene *scene, const char *command, const char *word)
{
    CHECK(argand_scene_command(scene, bytes(command)) != ARGAND_RESULT_OK);
    if (!strstr(argand_scene_error(scene), word)) fprintf(stderr, "scene pins: %s\n", argand_scene_error(scene));
    CHECK(strstr(argand_scene_error(scene), word) != NULL);
}

/* Where some words are, or x -1. */
static ArgandCellPoint seen(ArgandScene *scene, const char *words)
{
    const ArgandFrame *frame = argand_tree_frame(argand_scene_tree(scene));
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            size_t n = 0;
            ArgandCellView cell;
            while (words[n] && argand_frame_cell(frame, (ArgandCellPoint){x + (int32_t)n, y}, &cell) == ARGAND_RESULT_OK &&
                   cell.glyph.count == 1 && cell.glyph.data[0] == words[n]) ++n;
            if (!words[n]) return (ArgandCellPoint){x, y};
        }
    return (ArgandCellPoint){-1, -1};
}

static void draw(ArgandScene *scene, ArgandTimeUs now)
{
    const ArgandFrame *frame;
    if (argand_scene_advance(scene, now, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
        argand_scene_render(scene, (ArgandCellSize){60, 24}, &frame) != ARGAND_RESULT_OK) {
        fprintf(stderr, "scene pins: %s\n", argand_scene_error(scene));
        exit(EXIT_FAILURE);
    }
}

static const char cube[] =
    "{\"op\":\"mesh\",\"id\":\"cube\",\"obj\":\"v -1 -1 1\\nv 1 -1 1\\nv 1 1 1\\nv -1 1 1\\nv -1 -1 -1\\nv 1 -1 -1\\nv 1 1 -1\\nv -1 1 -1\\n"
    "f 1 2 3\\nf 1 3 4\\nf 6 5 8\\nf 6 8 7\\nf 5 1 4\\nf 5 4 8\\nf 2 6 7\\nf 2 7 3\\nf 4 3 7\\nf 4 7 8\\nf 5 6 2\\nf 5 2 1\\n\"}";

static void on_a_model(void)
{
    ArgandScene *scene = started();
    say(scene, cube);
    say(scene, "{\"op\":\"pins\",\"id\":\"p\"}");
    say(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"parent\":\"p\",\"mesh\":\"cube\",\"distance\":6,\"azimuth\":0}");
    say(scene, "{\"op\":\"pin\",\"id\":\"a\",\"parent\":\"p\",\"point\":[0,0,1],\"side\":\"right\"}");
    say(scene, "{\"op\":\"label\",\"id\":\"a-words\",\"parent\":\"a\",\"text\":\"door\"}");
    say(scene, "{\"op\":\"pin\",\"id\":\"b\",\"parent\":\"p\",\"point\":[0,0,1],\"side\":\"right\",\"rank\":-1}");
    say(scene, "{\"op\":\"label\",\"id\":\"b-words\",\"parent\":\"b\",\"text\":\"lamp\"}");
    draw(scene, 0);
    const ArgandCellPoint door = seen(scene, "door"), lamp = seen(scene, "lamp");
    CHECK(door.x == 31 && door.y == 12 && lamp.x >= 0 && lamp.x < 30);
    /* Its rank changed, the other has the place. */
    say(scene, "{\"op\":\"pin\",\"id\":\"b\",\"rank\":4}");
    draw(scene, 0);
    CHECK(seen(scene, "lamp").x == 31 && seen(scene, "door").x < 30);
    /* The camera goes round: the points are behind the body, and one shows through. */
    say(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"azimuth\":3.14159}");
    say(scene, "{\"op\":\"pin\",\"id\":\"b\",\"through\":true,\"over\":true}");
    draw(scene, 0);
    CHECK(seen(scene, "door").x < 0 && seen(scene, "lamp").x == 28);
    say(scene, "{\"op\":\"pins\",\"id\":\"p\",\"gap\":2,\"crowd\":true}");
    draw(scene, 0);
    refuses(scene, "{\"op\":\"pin\",\"id\":\"c\",\"parent\":\"p\",\"side\":\"beside\"}", "side");
    refuses(scene, "{\"op\":\"pin\",\"id\":\"c\",\"parent\":\"p\",\"point\":[1,2]}", "point");
    argand_scene_destroy(scene);
    /* A pin has its place in a pins element, and nowhere else. */
    scene = started();
    say(scene, "{\"op\":\"box\",\"id\":\"b\",\"kind\":\"column\"}");
    refuses(scene, "{\"op\":\"batch\",\"commands\":[{\"op\":\"pin\",\"id\":\"a\",\"parent\":\"b\"}]}", "pins");
    argand_scene_destroy(scene);
}

static void on_a_graph(void)
{
    ArgandScene *scene = started();
    say(scene, "{\"op\":\"pins\",\"id\":\"p\"}");
    say(scene, "{\"op\":\"graph-scene\",\"id\":\"g\",\"parent\":\"p\",\"fixed\":true,\"edgeTag\":{\"sampling\":\"braille\"},\"nodes\":["
               "{\"id\":1,\"position\":[-20,0,0],\"card\":{\"rows\":[{\"text\":\"one\",\"color\":\"#ffffff\"}]}},"
               "{\"id\":2,\"position\":[20,0,0],\"card\":{\"rows\":[{\"text\":\"two\",\"color\":\"#ffffff\"}]}}],"
               "\"edges\":[{\"source\":1,\"target\":2,\"color\":\"#406080\",\"width\":3,\"label\":\"calls\",\"labelColor\":\"#10e020\","
               "\"pulseUs\":1000000,\"pulsePhase\":0.25,\"pulseColor\":\"#f0e010\"}]}");
    say(scene, "{\"op\":\"pin\",\"id\":\"a\",\"parent\":\"p\",\"node\":2}");
    say(scene, "{\"op\":\"label\",\"id\":\"a-words\",\"parent\":\"a\",\"text\":\"late\"}");
    draw(scene, 0);
    const ArgandCellPoint two = seen(scene, "two"), late = seen(scene, "late"), calls = seen(scene, "calls");
    CHECK(two.x > 30 && late.x == two.x && late.y == two.y + 1);
    CHECK(calls.x == 28 && calls.y == two.y);
    const ArgandFrame *frame = argand_tree_frame(argand_scene_tree(scene));
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, calls, &cell) == ARGAND_RESULT_OK && cell.style.foreground.green == 0xe0);
    unsigned lit = 0;
    for (int32_t x = 0; x < 60; ++x)
        lit += argand_frame_cell(frame, (ArgandCellPoint){x, two.y}, &cell) == ARGAND_RESULT_OK && cell.style.foreground.red == 0xf0 &&
               cell.style.foreground.blue == 0x10;
    CHECK(lit > 0 && lit < 12);
    refuses(scene, "{\"op\":\"graph-scene\",\"id\":\"g\",\"edges\":[{\"source\":1,\"target\":2,\"pulseUs\":-4}]}", "pulseUs");
    argand_scene_destroy(scene);
}

int main(void)
{
    on_a_model();
    on_a_graph();
    puts("scene pins: ok");
    return EXIT_SUCCESS;
}
