/* A difference in a scene: two texts, texts that come out of rows and a patch, what a person did stays when the document
 * says something else, what the events say, and what is refused. */
#include <argand/diff_view.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene diff line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {40, 12};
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

static ArgandDiffShown view(void)
{
    ArgandDiffShown out;
    const ArgandNodeId node = argand_tree_focus(argand_scene_tree(scene));
    CHECK(node.tree && argand_diff_view_shown(argand_scene_tree(scene), node, &out) == ARGAND_RESULT_OK);
    return out;
}
static bool heard(const char *what) { const bool is = strstr(told(false), what) != NULL; if (!is) fprintf(stderr, "%s\n", told(false)); return is; }


/* Eleven lines, of which the second changes and the last goes. */
#define BEFORE "one\\ntwo\\nthree\\nfour\\nfive\\nsix\\nseven\\neight\\nnine\\nten\\neleven\\n"
#define AFTER "one\\n2\\nthree\\nfour\\nfive\\nsix\\nseven\\neight\\nnine\\nten\\n"
#define VIEW "{\"op\":\"diff-view\",\"id\":\"d\","
static bool starts(const ArgandFrame *frame, int32_t y, const char *with)
{
    const char *has = row(frame, y);
    if (!strncmp(has, with, strlen(with))) return true;
    fprintf(stderr, "row %d is \"%s\"\n", (int)y, has);
    return false;
}

static void two_texts(void)
{
    CHECK(send("[" VIEW "\"before\":\"" BEFORE "\",\"after\":\"" AFTER "\",\"context\":1},{\"op\":\"focus\",\"id\":\"d\"}]") == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    CHECK(starts(frame, 0, " 1  1   one") && starts(frame, 1, " 2    - two") && starts(frame, 2, "    2 + 2") && starts(frame, 4, "\xe2\x96\xb8 6 unchanged lines"));
    CHECK(starts(frame, 6, "11    - eleven"));
    pointer(ARGAND_EVENT_POINTER_DOWN, 10, 1);
    pointer(ARGAND_EVENT_POINTER_UP, 10, 1);
    CHECK(heard("/element/d/diff-selected\",\"value\":1,") && heard("/element/d/diff-activated\",\"value\":1,") && heard("\"payload\":{\"kind\":\"removed\",\"before\":2}"));
    pointer(ARGAND_EVENT_POINTER_DOWN, 10, 4);
    pointer(ARGAND_EVENT_POINTER_UP, 10, 4);
    CHECK(heard("/element/d/diff-unfolded\",\"value\":1,") && heard("\"payload\":{\"kind\":\"unchanged\",\"before\":4,\"after\":4}"));
    CHECK(view().rows == 7 + 6);
    /* The document says something else: what was opened and selected stays. */
    CHECK(send(VIEW "\"numbers\":false}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(starts(frame, 1, "- two") && starts(frame, 5, "  four") && view().state.section == 1 && view().rows == 13);
    CHECK(send(VIEW "\"numbers\":true,\"offset\":1,\"selected\":1}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(starts(frame, 0, " 2    - two") && view().state.line == 1 && view().state.first_row == 1);
    /* Another text with the same line somewhere: it stays selected, though the document names a number. */
    CHECK(send(VIEW "\"after\":\"one\\nthree\\nfour\\nfive\\nsix\\nseven\\neight\\nnine\\nten\\n\"}") == ARGAND_RESULT_OK);
    CHECK(view().state.line == 1);
    CHECK(send(VIEW "\"after\":\"" BEFORE "\"}") == ARGAND_RESULT_OK);
    CHECK(view().state.line == ARGAND_DIFF_NONE);
    CHECK(send(VIEW "\"after\":\"" AFTER "\",\"open\":false,\"headings\":true,\"offset\":0}") == ARGAND_RESULT_OK && view().rows == 3);
    CHECK(send(VIEW "\"open\":true}") == ARGAND_RESULT_OK && view().rows == 3 + 12);
    (void)render();
    key(ARGAND_KEY_HOME, 0);
    key(ARGAND_KEY_LEFT, 0);
    CHECK(heard("/element/d/diff-folded\",\"value\":0,") && view().rows < 15);
    const uint32_t folded = view().rows;
    CHECK(send(VIEW "\"ascii\":true}") == ARGAND_RESULT_OK && view().rows == folded);
    CHECK(send(VIEW "\"layout\":\"side-by-side\",\"open\":null}") == ARGAND_RESULT_OK);
    (void)render();
    CHECK(view().side_by_side);
    /* A snapshot brings it back. */
    char *was = strdup(told(true));
    CHECK(was && argand_scene_restore(scene, (ArgandByteView){was, strlen(was)}) == ARGAND_RESULT_OK);
    free(was);
    frame = render();
    CHECK(strstr(row(frame, 0), "-1 +1"));
}

static void rows_and_patches(void)
{
    CHECK(send("{\"op\":\"remove\",\"id\":\"d\"}") == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"rows\",\"id\":\"r\",\"rows\":[{\"cells\":[\"one\"]},{\"cells\":[\"two\"]}]},"
               VIEW "\"beforeSource\":\"r\",\"after\":\"one\\n2\\n\"},{\"op\":\"focus\",\"id\":\"d\"}]") == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    CHECK(starts(frame, 1, "2   - two") && starts(frame, 2, "  2 + 2"));
    CHECK(send("{\"op\":\"rows\",\"id\":\"r\",\"rows\":[{\"cells\":[\"one\"]},{\"cells\":[\"2\"]}]}") == ARGAND_RESULT_OK);
    now += 16000;
    frame = render();
    CHECK(view().info.removed == 0 && view().info.added == 0);
    CHECK(send(VIEW "\"beforeSource\":null,\"after\":\"\",\"patch\":\"--- a/x.c\\n+++ b/x.c\\n@@ -7 +7 @@\\n-old\\n+new\\n\"}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 0), " x.c") && starts(frame, 2, "7   - old") && starts(frame, 3, "  7 + new"));
    pointer(ARGAND_EVENT_POINTER_DOWN, 10, 3);
    pointer(ARGAND_EVENT_POINTER_UP, 10, 3);
    CHECK(heard("\"payload\":{\"kind\":\"added\",\"after\":7,\"file\":\"x.c\"}"));
}

static void what_is_refused(void)
{
    refused(VIEW "\"before\":\"x\"}", "patch");
    refused(VIEW "\"patch\":\"--- a\\n+++ b\\n@@ -1 +1 @@\\n-x\\n\"}", "cannot be read as a patch");
    refused(VIEW "\"selected\":9}", "There is no such line");
    refused(VIEW "\"context\":0}", "context");
    refused(VIEW "\"layout\":\"diagonal\"}", "layout");
    refused(VIEW "\"patch\":\"\",\"before\":\"a\",\"beforeSource\":\"r\"}", "leave out the other");
    CHECK(starts(render(), 3, "  7 + new"));
}

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    two_texts();
    rows_and_patches();
    what_is_refused();
    argand_scene_destroy(scene);
    return EXIT_SUCCESS;
}
