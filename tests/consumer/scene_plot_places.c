/* Where the points of a plot stand when a document does not say it: along the list, on axes that fit the data. */
#include <argand/component.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *about = "";
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene plot places line %d %s: %s\n", __LINE__, about, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize sizes[] = {{40, 10}, {80, 24}, {120, 36}, {200, 56}};

static ArgandScene *fresh(void)
{
    ArgandScene *scene;
    CHECK(!argand_scene_create(NULL, NULL, &scene) && !argand_scene_register_stock(scene));
    return scene;
}

/* What a plot with these fields draws: the color of the ground of each cell, which is all it draws with. */
static unsigned char *drawn(const char *fields, ArgandCellSize size, int *seen)
{
    char json[8192];
    ArgandScene *scene = fresh();
    const ArgandFrame *frame;
    unsigned char *out = malloc((size_t)size.columns * size.rows);
    CHECK(out && snprintf(json, sizeof json, "{\"op\": \"plot\", \"id\": \"x\", \"foreground\": \"#ffffff\", %s}", fields) < (int)sizeof json);
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)})) fprintf(stderr, "%s: %s\n", fields, argand_scene_error(scene));
    CHECK(!argand_scene_error(scene)[0] && !argand_scene_render(scene, size, &frame));
    *seen = 0;
    for (uint32_t i = 0; i < size.columns * size.rows; i++) {
        ArgandCellView cell;
        CHECK(!argand_frame_cell(frame, (ArgandCellPoint){(int32_t)(i % size.columns), (int32_t)(i / size.columns)}, &cell));
        out[i] = cell.style.background.red;
        *seen += out[i] != 0;
    }
    argand_scene_destroy(scene);
    return out;
}

static void same(const char *a, const char *b)
{
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        int seen[2];
        unsigned char *x = drawn(a, sizes[i], &seen[0]), *y = drawn(b, sizes[i], &seen[1]);
        if (!seen[0] || seen[0] != seen[1]) fprintf(stderr, "%ux%u: %d cells of %s\n  %d of %s\n", (unsigned)sizes[i].columns, (unsigned)sizes[i].rows, seen[0], a, seen[1], b);
        CHECK(seen[0] > 0 && seen[0] == seen[1] && !memcmp(x, y, (size_t)sizes[i].columns * sizes[i].rows));
        free(x);
        free(y);
    }
}

#define BARE "\"data\": [{\"y\": 1}, {\"y\": 3}, {\"y\": 2}, {\"y\": 5}, {\"y\": 4}]"
#define PLACED "\"data\": [{\"x\": 0, \"y\": 1}, {\"x\": 1, \"y\": 3}, {\"x\": 2, \"y\": 2}, {\"x\": 3, \"y\": 5}, {\"x\": 4, \"y\": 4}]"

static void along_the_list(void)
{
    about = "line";
    same("\"kind\": \"line\", \"autoY\": true, " BARE, "\"kind\": \"line\", \"autoX\": true, \"autoY\": true, " PLACED);
    same("\"kind\": \"line\", " BARE, "\"kind\": \"line\", " PLACED);
    same("\"kind\": \"line\", \"domain\": {\"x\": {\"min\": 1, \"max\": 9}}, " BARE, "\"kind\": \"line\", \"domain\": {\"x\": {\"min\": 1, \"max\": 9}}, \"autoY\": true, " PLACED);
    about = "scatter";
    same("\"kind\": \"scatter\", " BARE, "\"kind\": \"scatter\", \"autoX\": true, \"autoY\": true, " PLACED);
    /* It runs across: something is seen near both ends. */
    int seen;
    unsigned char *line = drawn("\"kind\": \"line\", \"autoY\": true, " BARE, sizes[0], &seen);
    bool left = false, right = false;
    for (int y = 0; y < 10; y++) { left |= line[y * 40] || line[y * 40 + 1]; right |= line[y * 40 + 39] || line[y * 40 + 38]; }
    CHECK(left && right);
    free(line);
    /* More points than fit on the stack, and one alone. */
    about = "many";
    static char bare[4096], placed[8192];
    size_t n = (size_t)snprintf(bare, sizeof bare, "\"kind\": \"line\", \"data\": ["), m = (size_t)snprintf(placed, sizeof placed, "\"kind\": \"line\", \"data\": [");
    for (int i = 0; i < 100; i++) {
        n += (size_t)snprintf(bare + n, sizeof bare - n, "%s{\"y\": %d}", i ? ", " : "", i * i % 37);
        m += (size_t)snprintf(placed + m, sizeof placed - m, "%s{\"x\": %d, \"y\": %d}", i ? ", " : "", i, i * i % 37);
    }
    strcat(bare, "]");
    strcat(placed, "]");
    same(bare, placed);
    same("\"kind\": \"scatter\", \"data\": [{\"y\": 2}]", "\"kind\": \"scatter\", \"data\": [{\"x\": 0, \"y\": 2}]");
}

static void what_is_said_counts(void)
{
    about = "said";
    /* An axis that is not to be fitted stands as it is, from 0 to 0: only the first point is on it. */
    same("\"kind\": \"line\", \"autoX\": false, \"autoY\": true, " BARE, "\"kind\": \"line\", \"domain\": {\"x\": {\"min\": 0, \"max\": 0}}, \"autoY\": true, " PLACED);
    /* Bars and pies never read an x. Bars without a word on y are seen now, fitted as with autoY. */
    same("\"kind\": \"bars\", " BARE, "\"kind\": \"bars\", \"autoY\": true, " PLACED);
    same("\"kind\": \"pie\", " BARE, "\"kind\": \"pie\", " PLACED);
    /* The ends of an edge are in no row: without an x they are at zero, as they were. */
    same("\"kind\": \"edges\", \"autoX\": true, \"autoY\": true, \"data\": [{\"y\": 1}, {\"x\": 3, \"y\": 4}]", "\"kind\": \"edges\", \"autoX\": true, \"autoY\": true, \"data\": [{\"x\": 0, \"y\": 1}, {\"x\": 3, \"y\": 4}]");
}

static void one_or_the_other(void)
{
    static const struct { const char *fields, *why; } mixed[] = {
        {"\"kind\": \"line\", \"data\": [{\"y\": 1}, {\"y\": 2}, {\"x\": 5, \"y\": 3}]", "Point 2 has an x, and the ones before it have none"},
        {"\"kind\": \"line\", \"data\": [{\"x\": 1, \"y\": 1}, {\"y\": 2}]", "Point 1 has no x, and the ones before it have one"},
        {"\"kind\": \"scatter\", \"data\": [{\"y\": 1}, {\"x\": 0, \"y\": 2}]", "Point 1 has an x"}};
    for (size_t i = 0; i < sizeof mixed / sizeof *mixed; i++) {
        char json[512];
        about = mixed[i].fields;
        ArgandScene *scene = fresh();
        snprintf(json, sizeof json, "{\"op\": \"plot\", \"id\": \"x\", %s}", mixed[i].fields);
        CHECK(argand_scene_command(scene, (ArgandByteView){json, strlen(json)}) && strstr(argand_scene_error(scene), mixed[i].why) && strstr(argand_scene_error(scene), "data"));
        argand_scene_destroy(scene);
    }
}

int main(void)
{
    along_the_list();
    what_is_said_counts();
    one_or_the_other();
    return 0;
}
