/* A scene with thousands of elements: a small change costs in proportion to how many there are and not to the square of
 * it, and elements taken out and put in again leave the scene that was never otherwise. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene many line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandScene *made(void)
{
    ArgandScene *out = NULL;
    CHECK(argand_scene_create(NULL, NULL, &out) == ARGAND_RESULT_OK && argand_scene_register_stock(out) == ARGAND_RESULT_OK);
    return out;
}

/* A box of labels, all in one batch. Every nth is left out; zero leaves out none. */
static void labels(int count, int left_out)
{
    char *batch = malloc((size_t)count * 80 + 100), *at = batch;
    CHECK(batch);
    at += snprintf(at, 100, "[{\"op\":\"box\",\"id\":\"all\",\"kind\":\"column\"}");
    for (int i = 0; i < count; ++i)
        if (!left_out || i % left_out) at += snprintf(at, 80, ",{\"op\":\"label\",\"id\":\"l%d\",\"parent\":\"all\",\"text\":\"%d\"}", i, i);
    memcpy(at, "]", 2);
    CHECK(send(batch) == ARGAND_RESULT_OK);
    free(batch);
}

/* The processor's time for a hundred changes of one label, and for as many that are refused. */
static double changes(int count, bool refused)
{
    char json[120];
    scene = made();
    labels(count, 0);
    const clock_t begin = clock();
    for (int i = 0; i < 100; ++i) {
        snprintf(json, sizeof json, "{\"op\":\"label\",\"id\":\"l%d\",\"text\":\"%d\"%s}", count - 1 - i, i, refused ? ",\"nonsense\":1" : "");
        CHECK((send(json) == ARGAND_RESULT_OK) == !refused);
    }
    const double took = (double)(clock() - begin) / CLOCKS_PER_SEC;
    argand_scene_destroy(scene);
    scene = NULL;
    return took;
}

static void a_change_costs_in_proportion(void)
{
    for (int refused = 0; refused < 2; ++refused) {
        /* Eight times as many: about eight times the work, and sixty-four times if each is looked for among all. */
        const double few = changes(500, refused), many = changes(4000, refused);
        if (many <= 20 * few + 0.02) continue;
        fprintf(stderr, "100 %s: %.3f s among 500 elements, %.3f s among 4000\n", refused ? "refusals" : "changes", few, many);
        exit(EXIT_FAILURE);
    }
}

static void same_frames(ArgandScene *a, ArgandScene *b)
{
    const ArgandCellSize size = {8, 40};
    const ArgandFrame *x, *y;
    CHECK(argand_scene_render(a, size, &x) == ARGAND_RESULT_OK && argand_scene_render(b, size, &y) == ARGAND_RESULT_OK);
    for (int32_t row = 0; row < 40; ++row)
        for (int32_t column = 0; column < 8; ++column) {
            ArgandCellView p, q;
            CHECK(argand_frame_cell(x, (ArgandCellPoint){column, row}, &p) == ARGAND_RESULT_OK);
            CHECK(argand_frame_cell(y, (ArgandCellPoint){column, row}, &q) == ARGAND_RESULT_OK);
            CHECK(p.glyph.count == q.glyph.count && (!p.glyph.count || !memcmp(p.glyph.data, q.glyph.data, p.glyph.count)));
        }
}

/* The order shifts under those that stay: some go from the middle, one goes and comes back at the end, and the box goes
 * with all that is in it. */
static void taking_out_and_putting_in(void)
{
    char json[8000], *at = json;
    ArgandScene *taken = scene = made();
    labels(60, 0);
    for (int i = 0; i < 60; i += 3) at += snprintf(at, 60, "%c{\"op\":\"remove\",\"id\":\"l%d\"}", i ? ',' : '[', i);
    memcpy(at, "]", 2);
    CHECK(send(json) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"remove\",\"id\":\"l1\"},{\"op\":\"label\",\"id\":\"l1\",\"parent\":\"all\",\"text\":\"back\"}]") == ARGAND_RESULT_OK);
    ArgandScene *fresh = scene = made();
    labels(60, 3);
    CHECK(send("{\"op\":\"remove\",\"id\":\"l1\"}") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"label\",\"id\":\"l1\",\"parent\":\"all\",\"text\":\"back\"}") == ARGAND_RESULT_OK);
    same_frames(taken, fresh);
    /* A batch that fails at its end puts everything back. */
    scene = taken;
    CHECK(send("[{\"op\":\"remove\",\"id\":\"l2\"},{\"op\":\"label\",\"id\":\"l4\",\"text\":\"other\"},{\"op\":\"label\",\"id\":\"new\",\"parent\":\"nobody\",\"text\":\"x\"}]") != ARGAND_RESULT_OK);
    same_frames(taken, fresh);
    CHECK(send("{\"op\":\"remove\",\"id\":\"all\"}") == ARGAND_RESULT_OK && send("{\"op\":\"label\",\"id\":\"l2\",\"text\":\"alone\"}") == ARGAND_RESULT_OK);
    argand_scene_destroy(fresh);
    fresh = scene = made();
    CHECK(send("{\"op\":\"label\",\"id\":\"l2\",\"text\":\"alone\"}") == ARGAND_RESULT_OK);
    same_frames(taken, fresh);
    argand_scene_destroy(taken);
    argand_scene_destroy(fresh);
    scene = NULL;
}

int main(void)
{
    taking_out_and_putting_in();
    a_change_costs_in_proportion();
    puts("scene many: taking out, putting in and putting back, and four thousand elements");
    return 0;
}
