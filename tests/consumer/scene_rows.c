/* Rows in a scene: held by the document and written a few at a time, or the application's own by name. What of a table is
 * drawn again, what an event and a snapshot say, and what is refused. */
#include <argand/rows.h>
#include <argand/scene.h>
#include <argand/table.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene rows line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {30, 8};
static ArgandScene *scene;
static ArgandTimeUs now;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static void dispatch(ArgandEvent event)
{
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &event, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
}
static void key(uint32_t which, uint32_t modifiers)
{
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = which, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}});
}


/* A row of a frame as text, an empty cell as a space. */
static const char *row(const ArgandFrame *frame, int32_t y)
{
    static char text[512];
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        CHECK(at + view.glyph.count < sizeof text);
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    text[at] = 0;
    return text;
}

static const ArgandFrame *render(void)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_advance(scene, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    return frame;
}

/* What the scene says of itself, or one of its snapshots, as text. */
static const char *told(bool snapshot)
{
    static char text[1 << 16];
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK);
    CHECK((snapshot ? argand_scene_snapshot(scene, w) : argand_scene_info(scene, w)) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    CHECK(view.count < sizeof text);
    memcpy(text, view.data, view.count);
    text[view.count] = 0;
    argand_json_writer_destroy(w);
    return text;
}

static ArgandDamageView drawn(void)
{
    ArgandDamageView damage;
    CHECK(argand_tree_damage(argand_scene_tree(scene), &damage) == ARGAND_RESULT_OK);
    return damage;
}

static bool one_part(int32_t x, int32_t y, uint32_t columns, uint32_t rows)
{
    const ArgandDamageView damage = drawn();
    if (damage.reason != ARGAND_DAMAGE_PARTIAL || damage.count != 1) {
        fprintf(stderr, "%s, %zu\n", argand_damage_reason_name(damage.reason), damage.count);
        return false;
    }
    const ArgandCellRect r = damage.rects[0];
    if (r.origin.x == x && r.origin.y == y && r.size.columns == columns && r.size.rows == rows) return true;
    fprintf(stderr, "%d,%d %ux%u\n", (int)r.origin.x, (int)r.origin.y, (unsigned)r.size.columns, (unsigned)r.size.rows);
    return false;
}

/* A command that is refused says so, and changes nothing. */
static void refused(const char *json, const char *why)
{
    char *before = strdup(told(true));
    CHECK(before && send(json) != ARGAND_RESULT_OK);
    if (!strstr(argand_scene_error(scene), why)) fprintf(stderr, "wanted: %s\n", why);
    CHECK(strstr(argand_scene_error(scene), why));
    CHECK(!strcmp(before, told(true)));
    free(before);
}

static const char document[] =
    "[{\"op\":\"rows\",\"id\":\"log\",\"rows\":["
    "{\"cells\":[\"ada\",\"9\"]},{\"cells\":[\"ben\",\"10\"],\"inks\":[\"#ff0000\",\"#00000000\"],\"links\":[\"https://a.example\",\"\"]},{\"cells\":[\"cyd\",\"2\"]}]},"
    "{\"op\":\"table\",\"id\":\"t\",\"source\":\"log\",\"follow\":true,\"preferredRows\":2,\"columns\":[{\"title\":\"Who\",\"width\":10},{\"title\":\"Score\",\"width\":8,\"numeric\":true}]},"
    "{\"op\":\"focus\",\"id\":\"t\"}]";

static void from_the_document(void)
{
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    CHECK(strstr(row(frame, 0), "Who") && strstr(row(frame, 1), "ada") && strstr(row(frame, 3), "cyd"));
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){1, 2}, &cell) == ARGAND_RESULT_OK && cell.style.foreground.red == 255 && !cell.style.foreground.green);

    /* One cell that differs is one cell drawn, though the command gives the whole row. */
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"log\",\"first\":0,\"rows\":[{\"cells\":[\"ada\",\"11\"]}]}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 1), "11") && one_part(11, 1, 8, 1));
    /* More rows than there is room for: the table follows them. */
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"dee\",\"4\"]}]}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 4), "dee") && drawn().reason == ARGAND_DAMAGE_PARTIAL);
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"eve\",\"5\"]},{\"cells\":[\"flo\",\"6\"]},{\"cells\":[\"gus\",\"7\"]},{\"cells\":[\"hal\",\"8\"]}]}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 1), "ben") && strstr(row(frame, 7), "hal"));
    /* As a log does: the first go. */
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"ivy\",\"3\"]}],\"keep\":4}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 1), "flo") && strstr(row(frame, 4), "ivy") && !strstr(row(frame, 5), "i"));

    /* Sorted by number, the second row on the screen is another one of the rows, and the event tells which. */
    CHECK(send("{\"op\":\"table\",\"id\":\"t\",\"sort\":{\"order\":\"ascending\",\"column\":1}}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 1), "ivy") && strstr(row(frame, 2), "flo"));
    key(ARGAND_KEY_HOME, 0);
    CHECK(strstr(told(false), "\"event\":\"/element/t/row-selected\",\"value\":0,") && strstr(told(false), "\"payload\":{\"row\":3}"));

    /* The column a person went to stays while the document speaks of something else. */
    ArgandTableView stands;
    CHECK(send("{\"op\":\"table\",\"id\":\"t\",\"selectCells\":true,\"selectedColumn\":0}") == ARGAND_RESULT_OK);
    key(ARGAND_KEY_RIGHT, 0);
    CHECK(send("{\"op\":\"table\",\"id\":\"t\",\"position\":true}") == ARGAND_RESULT_OK);
    CHECK(argand_table_view(argand_scene_tree(scene), argand_tree_focus(argand_scene_tree(scene)), &stands) == ARGAND_RESULT_OK && stands.state.column == 1);
    CHECK(send("{\"op\":\"table\",\"id\":\"t\",\"selectedColumn\":0,\"position\":false}") == ARGAND_RESULT_OK);
    CHECK(argand_table_view(argand_scene_tree(scene), argand_tree_focus(argand_scene_tree(scene)), &stands) == ARGAND_RESULT_OK && stands.state.column == 1);

    /* A snapshot has the rows as they are now. */
    char *kept = strdup(told(true));
    CHECK(kept && strstr(kept, "ivy") && !strstr(kept, "ada"));
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_restore(scene, (ArgandByteView){kept, strlen(kept)}) == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 1), "ivy") && strstr(row(frame, 4), "hal") && !strcmp(kept, told(true)));
    free(kept);

    refused("{\"op\":\"rows-write\",\"id\":\"log\",\"first\":9,\"rows\":[{\"cells\":[\"x\",\"1\"]}]}", "at most the count");
    refused("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"x\"]}]}", "one cell per column");
    refused("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"x\",\"1\"],\"inks\":[\"#ffffff\"]}]}", "one per column each");
    refused("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"x\",\"1\"],\"links\":[\"a b\",\"\"]}]}", "printable ASCII");
    refused("{\"op\":\"rows-write\",\"id\":\"nobody\",\"rows\":[]}", "No rows resource");
    refused("{\"op\":\"remove-resource\",\"id\":\"log\"}", "Elements use it");
    refused("{\"op\":\"rows\",\"id\":\"none\"}", "how many cells");
    refused("{\"op\":\"rows\",\"id\":\"long\",\"maxCellBytes\":2,\"rows\":[{\"cells\":[\"abc\"]}]}", "maxCellBytes");
    refused("{\"op\":\"rows\",\"id\":\"hers\",\"source\":\"nobody\"}", "allback");
    refused("{\"op\":\"table\",\"id\":\"t\",\"rowCount\":5}", "It has the rows");
    refused("{\"op\":\"table\",\"id\":\"t\",\"columns\":[{\"title\":\"a\"},{\"title\":\"b\"},{\"title\":\"c\"}]}", "fewer cells");
    refused("{\"op\":\"table\",\"id\":\"u\",\"columns\":[{\"title\":\"a\"}],\"follow\":true}", "Only a source grows");
    /* No row left, and the width is still known. */
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[],\"keep\":0}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 0), "Who") && !strstr(row(frame, 1), "ivy"));
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"log\",\"rows\":[{\"cells\":[\"new\",\"1\"]}]}") == ARGAND_RESULT_OK);
    CHECK(strstr(row(render(), 1), "new"));
}

/* ---------------------------------------------------------------- the application's own */

enum { ROWS = 70000 };
static uint32_t extra;       /* What one row's number is more than it was. */

static ArgandResult read_rows(void *user, const ArgandRowRead *read)
{
    static char texts[4096][2][16];
    (void)user;
    CHECK(read->rows <= 4096);
    for (uint32_t r = 0; r < read->rows; ++r)
        for (uint32_t c = 0; c < read->columns; ++c) {
            const uint32_t n = (uint32_t)(read->first + r);
            char *to = texts[r][c];
            if (read->first_column + c == 0) (void)snprintf(to, 16, "r%u", (unsigned)n);
            else (void)snprintf(to, 16, "%u", (unsigned)(ROWS - n + (n == 1 ? extra : 0)));
            read->cells[r * read->columns + c].text = (ArgandByteView){to, strlen(to)};
        }
    return ARGAND_RESULT_OK;
}

static ArgandRowSource *rows_of(void *user) { return user; }

static void from_the_application(void)
{
    ArgandRowSource *source;
    CHECK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns = 2, .rows = ROWS, .read = read_rows}, &source) == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_callback(scene, &(ArgandSceneCallback){.name = "orders", .kind = ARGAND_SCENE_CALLBACK_FUNCTION,
        .function = (void (*)(void))rows_of, .user = source, .signature = "row-source"}) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"rows\",\"id\":\"orders\",\"source\":\"orders\"},"
               "{\"op\":\"table\",\"id\":\"t\",\"source\":\"orders\",\"columns\":[{\"title\":\"Row\",\"width\":10},{\"title\":\"Left\",\"width\":8,\"numeric\":true}]}]") == ARGAND_RESULT_OK);
    CHECK(strstr(row(render(), 1), "r0"));
    refused("{\"op\":\"rows-write\",\"id\":\"orders\",\"rows\":[]}", "The application holds");
    refused("{\"op\":\"rows\",\"id\":\"both\",\"source\":\"orders\",\"columns\":2}", "leave those out");
    /* The source tells the scene, which has no other way to know; and nothing told is nothing drawn. */
    (void)render();
    const uint64_t before = drawn().generation;
    (void)render();
    CHECK(drawn().generation == before);
    extra = 5;
    CHECK(argand_row_source_changed(source, 1, 1, 1, 1) == ARGAND_RESULT_OK);
    CHECK(strstr(row(render(), 2), "70004") && one_part(11, 2, 8, 1));
    /* So many rows are put in order while the scene goes on. */
    CHECK(send("{\"op\":\"table\",\"id\":\"t\",\"sort\":{\"order\":\"ascending\",\"column\":1}}") == ARGAND_RESULT_OK);
    ArgandDeadline next = argand_tree_next_update(argand_scene_tree(scene));
    CHECK(next.scheduled && next.at <= now);
    uint32_t steps = 0;
    for (; (next = argand_tree_next_update(argand_scene_tree(scene))).scheduled && next.at <= now; ++steps) {
        CHECK(steps < 100);
        (void)render();
    }
    CHECK(steps > 2 && strstr(row(render(), 1), "r69999"));
    CHECK(send("{\"op\":\"remove\",\"id\":\"t\"}") == ARGAND_RESULT_OK);
    CHECK(argand_row_source_resize(source, 3) == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    argand_row_source_destroy(source);
}

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    from_the_document();
    from_the_application();
    return EXIT_SUCCESS;
}
