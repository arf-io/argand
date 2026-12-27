/* Lanes in a scene: marks that name their lane, what a person did stays when the document says something else, what the
 * events and a snapshot say, and what is refused. */
#include <argand/lanes.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene lanes line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {40, 5};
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

static void pointer(ArgandEventKind kind, int32_t x, int32_t y)
{
    const bool move = kind == ARGAND_EVENT_POINTER_MOVE;
    dispatch((ArgandEvent){.kind = kind, .data.pointer = {.id = 1, .position = {x, y}, .has_position = true, .button = move ? 0 : ARGAND_BUTTON_PRIMARY,
                                                          .pressed = kind == ARGAND_EVENT_POINTER_DOWN ? ARGAND_BUTTON_PRIMARY : 0}});
}

static ArgandLanesView view(void)
{
    ArgandLanesView out;
    const ArgandNodeId node = argand_tree_focus(argand_scene_tree(scene));
    CHECK(node.tree && argand_lanes_view(argand_scene_tree(scene), node, &out) == ARGAND_RESULT_OK);
    return out;
}
static ArgandCellRect place(uint32_t mark)
{
    bool visible;
    ArgandCellRect out;
    const ArgandNodeId node = argand_tree_focus(argand_scene_tree(scene));
    CHECK(node.tree && argand_lanes_place(argand_scene_tree(scene), node, mark, &visible, &out) == ARGAND_RESULT_OK && visible);
    return out;
}
static bool heard(const char *what) { const bool is = strstr(told(false), what) != NULL; if (!is) fprintf(stderr, "%s\n", told(false)); return is; }

static const char document[] =
    "[{\"op\":\"lane-view\",\"id\":\"l\",\"names\":6,\"lanes\":[{\"name\":\"build\",\"ink\":\"#c80000\"},{\"name\":\"test\"}],\"marks\":["
    "{\"id\":\"cc\",\"lane\":\"build\",\"start\":0,\"end\":10,\"label\":\"compile\",\"action\":\"open-log\"},"
    "{\"lane\":\"test\",\"start\":10,\"open\":true,\"label\":\"units\"},"
    "{\"id\":\"tag\",\"lane\":\"build\",\"start\":15,\"label\":\"tag\",\"ground\":\"#0000ff\"},"
    "{\"lane\":\"test\",\"start\":20,\"end\":20}]},"
    "{\"op\":\"focus\",\"id\":\"l\"}]";

static void from_the_document(void)
{
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    CHECK(strstr(row(frame, 1), "build") && strstr(row(frame, 1), "compile") && strstr(row(frame, 1), "tag") && strstr(row(frame, 2), "units"));
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, place(0).origin, &cell) == ARGAND_RESULT_OK && cell.style.background.red == 200);

    /* A click tells which one, and what the document gave it. */
    const ArgandCellPoint at = place(0).origin;
    pointer(ARGAND_EVENT_POINTER_MOVE, at.x + 1, at.y);
    CHECK(heard("/element/l/mark-pointed\",\"value\":0,") && heard("\"payload\":{\"id\":\"cc\",\"lane\":\"build\",\"action\":\"open-log\"}"));
    pointer(ARGAND_EVENT_POINTER_DOWN, at.x + 1, at.y);
    pointer(ARGAND_EVENT_POINTER_UP, at.x + 1, at.y);
    CHECK(heard("/element/l/mark-selected\",\"value\":0,") && heard("/element/l/mark-activated\",\"value\":0,"));
    CHECK(view().state.selected == 0);
    /* To nothing: no mark, and nothing to say of it. */
    pointer(ARGAND_EVENT_POINTER_MOVE, 39, 0);
    CHECK(heard("/element/l/mark-pointed\",\"value\":-1,"));
    /* Zoomed in, and the document says something else: selection and view stay. */
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_TEXT, .data.text = {"+", 1}});
    const ArgandLanesView zoomed = view();
    CHECK(zoomed.end - zoomed.start < 20 && heard("/element/l/lanes-viewed\""));
    CHECK(send("{\"op\":\"lane-view\",\"id\":\"l\",\"detail\":true}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 4), "compile") && view().start == zoomed.start && view().end == zoomed.end && view().state.selected == 0);

    /* What it does say goes: a cursor, a view, and everything again when it takes them back. */
    CHECK(send("{\"op\":\"lane-view\",\"id\":\"l\",\"start\":5,\"end\":15,\"cursor\":7}") == ARGAND_RESULT_OK);
    (void)render();
    CHECK(view().start == 5 && view().end == 15 && view().state.has_cursor && view().state.cursor == 7 && view().state.selected == 0);
    key(ARGAND_KEY_PAGE_DOWN, 0);
    CHECK(view().start > 5 && send("{\"op\":\"lane-view\",\"id\":\"l\",\"stack\":2}") == ARGAND_RESULT_OK && view().start > 5);
    CHECK(send("{\"op\":\"lane-view\",\"id\":\"l\",\"start\":null,\"end\":null,\"cursor\":null}") == ARGAND_RESULT_OK);
    (void)render();
    CHECK(view().start == 0 && view().end >= 20 && !view().state.has_cursor);

    /* A chosen mark that the document takes away is chosen no more. */
    key(ARGAND_KEY_END, 0);
    CHECK(view().state.selected != 0 && view().state.selected != ARGAND_LANES_NONE);
    CHECK(send("{\"op\":\"lane-view\",\"id\":\"l\",\"marks\":[{\"lane\":\"test\",\"start\":1,\"end\":2}]}") == ARGAND_RESULT_OK);
    CHECK(view().state.selected == ARGAND_LANES_NONE && view().marks == 1);
    CHECK(send("{\"op\":\"lane-view\",\"id\":\"l\",\"selected\":0}") == ARGAND_RESULT_OK && view().state.selected == 0);

    char *kept = strdup(told(true));
    CHECK(kept && strstr(kept, "lane-view") && send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_restore(scene, (ArgandByteView){kept, strlen(kept)}) == ARGAND_RESULT_OK);
    (void)render();
    CHECK(view().state.selected == 0 && !strcmp(kept, told(true)));
    free(kept);
}

static void from_rows(void)
{
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"rows\",\"id\":\"spans\",\"rows\":[{\"cells\":[\"get\",\"0\",\"4\",\"200\"]},{\"cells\":[\"put\",\"2\",\"+\",\"\"]}]},"
               "{\"op\":\"lane-view\",\"id\":\"l\",\"source\":\"spans\",\"follow\":true,\"time\":true},{\"op\":\"focus\",\"id\":\"l\"}]") == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    CHECK(strstr(row(frame, 1), "get") && strstr(row(frame, 1), "200") && strstr(row(frame, 2), "put") && view().lanes == 2);
    CHECK(send("{\"op\":\"rows-write\",\"id\":\"spans\",\"rows\":[{\"cells\":[\"head\",\"6\",\"9\",\"304\"]}]}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 3), "head") && view().lanes == 3 && view().end >= 9);
    key(ARGAND_KEY_END, 0);
    CHECK(view().state.selected != ARGAND_LANES_NONE && heard("mark-selected"));
    /* Fewer rows, and the document speaks at the same time: the choice is gone, and that is no fault of the document. */
    CHECK(send("[{\"op\":\"rows\",\"id\":\"spans\",\"columns\":4,\"rows\":[]},{\"op\":\"lane-view\",\"id\":\"l\",\"cursor\":3}]") == ARGAND_RESULT_OK);
    (void)render();
    CHECK(view().state.selected == ARGAND_LANES_NONE && view().state.has_cursor && !view().marks);
}

static void nothing_wrong_passes(void)
{
#define LANES "\"lanes\":[{\"name\":\"a\"}]"
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"start\":3}", "a start and an end after it");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"start\":3,\"end\":3}", "a start and an end after it");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"last\":3}", "a first and a last");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"marks\":[{\"lane\":\"a\",\"start\":0}]}", "leave out marks");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"selected\":0}", "no such mark");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"stack\":17}", "stack");
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    refused("{\"op\":\"lane-view\",\"id\":\"l\"," LANES ",\"marks\":[{\"lane\":\"b\",\"start\":0}]}", "names a lane that is not there");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"marks\":[{\"lane\":\"b\",\"start\":0}]}", "names a lane that is not there");
    refused("{\"op\":\"lane-view\",\"id\":\"l\"," LANES ",\"marks\":[{\"lane\":\"a\",\"start\":4,\"end\":3}]}", "ends before it starts");
    refused("{\"op\":\"lane-view\",\"id\":\"l\"," LANES ",\"marks\":[{\"lane\":\"a\",\"start\":4,\"end\":5,\"open\":true}]}", "has no end yet");
    refused("{\"op\":\"lane-view\",\"id\":\"l\",\"lanes\":[{\"name\":\"a\"},{\"name\":\"a\"}]}", "Two lanes have the same name");
    refused("[{\"op\":\"rows\",\"id\":\"r\",\"rows\":[{\"cells\":[\"a\",\"1\"]}]},{\"op\":\"lane-view\",\"id\":\"l\",\"source\":\"r\"}]", "a lane, a start and an end");
}

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    from_the_document();
    from_rows();
    nothing_wrong_passes();
    argand_scene_destroy(scene);
    return EXIT_SUCCESS;
}
