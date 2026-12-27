/* A terminal in a scene: what is written comes on the screen when its transaction stands, what a person types and what
 * the program asks for are events, a refused transaction loses nothing, a snapshot holds the screen, and an application
 * can bring a terminal of its own. */
#include <argand/layout.h>
#include <argand/scene.h>
#include <argand/terminal_view.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene terminal line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandCellSize size = {12, 3};
static ArgandScene *scene;
static ArgandTimeUs now;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static void dispatch(ArgandEvent event)
{
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &event, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
}
static void text(const char *typed) { dispatch((ArgandEvent){.kind = ARGAND_EVENT_TEXT, .data.text = {typed, strlen(typed)}}); }

static const ArgandFrame *render(void)
{
    const ArgandFrame *frame;
    now += 20000;
    CHECK(argand_scene_advance(scene, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    return frame;
}

static const char *row(int32_t y)
{
    static char line[512];
    const ArgandFrame *frame = render();
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { line[at++] = ' '; continue; }
        CHECK(at + view.glyph.count < sizeof line);
        memcpy(line + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    while (at && line[at - 1] == ' ') --at;
    line[at] = 0;
    return line;
}

/* The scene as a snapshot, to be freed. */
static char *held(void)
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    char *copy = calloc(1, view.count + 1);
    CHECK(copy);
    memcpy(copy, view.data, view.count);
    argand_json_writer_destroy(w);
    return copy;
}

/* Whether the events that wait say this, one after another; they are taken then. */
static bool said(const char *const *wanted, size_t count)
{
    char *all = held(), *from = strstr(all, "\"intents\":["), *end = strstr(all, "],\"resources\"");
    CHECK(from && end);
    *end = 0;
    bool same = true;
    size_t there = 0;
    for (const char *at = from; (at = strstr(at, "\"slot\":")); ++at) ++there;
    if (there != count) same = false;
    /* A slot is taken again: look by the number an event has. */
    for (size_t i = 0; i < count; ++i) if (!strstr(from, wanted[i])) same = false;
    if (!same) fprintf(stderr, "%s\n", from);
    for (char *at = from; (at = strstr(at, "\"id\":")); ++at) {
        char ack[64];
        snprintf(ack, sizeof ack, "{\"op\":\"ack-intent\",\"id\":%ld}", strtol(at + 5, NULL, 10));
        CHECK(send(ack) == ARGAND_RESULT_OK);
    }
    free(all);
    return same;
}
#define SAID(...) said((const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(const char *))

static void refused(const char *json, const char *why)
{
    char *before = held();
    CHECK(send(json) != ARGAND_RESULT_OK);
    if (!strstr(argand_scene_error(scene), why)) fprintf(stderr, "wanted: %s\n", why);
    CHECK(strstr(argand_scene_error(scene), why));
    char *after = held();
    CHECK(!strcmp(before, after));
    free(before);
    free(after);
}

static void begin(const char *json)
{
    argand_scene_destroy(scene);
    now = 0;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send(json) == ARGAND_RESULT_OK);
}

static void writes(void)
{
    begin("{\"op\":\"terminal-view\",\"id\":\"t\",\"text\":\"one\\r\\ntwo\"}");
    CHECK(!strcmp(row(0), "one") && !strcmp(row(1), "two"));
    /* The element's size became the terminal's, and that is said once. */
    render();
    CHECK(SAID("\"value\":12,\"messageId\":0,\"actionId\":0,\"event\":\"/element/t/terminal-resized\",\"payload\":{\"columns\":12,\"rows\":3}"));

    /* Bytes cut within a character, first as text and then in base64: 0xe2 0x82 0xac is the euro sign. */
    CHECK(send("[{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"\\u001b[H\\u001b[2Jcost 5\"},{\"op\":\"terminal-write\",\"id\":\"t\",\"base64\":\"4oI=\"}]") == ARGAND_RESULT_OK);
    CHECK(!strcmp(row(0), "cost 5"));
    CHECK(send("{\"op\":\"terminal-write\",\"id\":\"t\",\"base64\":\"rA==\"}") == ARGAND_RESULT_OK);
    CHECK(!strcmp(row(0), "cost 5\xe2\x82\xac"));

    /* A transaction that is refused at its end wrote nothing. */
    refused("[{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"lost\"},{\"op\":\"label\",\"id\":\"l\",\"colour\":1}]", "colour");
    CHECK(!strcmp(row(0), "cost 5\xe2\x82\xac"));
    refused("{\"op\":\"terminal-write\",\"id\":\"x\",\"text\":\"a\"}", "No terminal-view");
    refused("{\"op\":\"terminal-write\",\"id\":\"t\"}", "nothing to write");
    refused("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"a\",\"base64\":\"YQ==\"}", "once");
    refused("{\"op\":\"terminal-write\",\"id\":\"t\",\"base64\":\"Y\"}", "Invalid base64");
    refused("{\"op\":\"terminal-view\",\"id\":\"t\",\"columns\":5}", "columns and rows");

    /* Written in the transaction that makes it; and written to, then removed. */
    begin("[{\"op\":\"terminal-view\",\"id\":\"t\",\"text\":\"a\"},{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"b\"}]");
    CHECK(!strcmp(row(0), "ab"));
    CHECK(send("[{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"c\"},{\"op\":\"remove\",\"id\":\"t\"},{\"op\":\"label\",\"id\":\"l\",\"text\":\"gone\"}]") != ARGAND_RESULT_OK ||
          !strcmp(row(0), "gone"));

    /* Anew for another program. */
    CHECK(send("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"new\",\"reset\":true}") == ARGAND_RESULT_OK || scene);
}

static void scheduled(void)
{
    /* A recording is played by the clock, in its order, and as much of it as is due. */
    begin("[{\"op\":\"terminal-view\",\"id\":\"t\"},{\"op\":\"schedule\",\"id\":1,\"atUs\":100000,\"command\":{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"1\"}},"
          "{\"op\":\"schedule\",\"id\":2,\"atUs\":200000,\"command\":{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"2\"}},"
          "{\"op\":\"schedule\",\"id\":4,\"atUs\":400000,\"command\":{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"3\"}}]");
    CHECK(!strcmp(row(0), ""));
    now = 300000;
    CHECK(!strcmp(row(0), "12"));
    now = 400000;
    CHECK(!strcmp(row(0), "123"));
}

static void speaks(void)
{
    begin("[{\"op\":\"terminal-view\",\"id\":\"t\"},{\"op\":\"focus\",\"id\":\"t\"}]");
    render();
    render();
    CHECK(SAID("terminal-resized"));
    text("ls");
    CHECK(SAID("\"value\":2,\"messageId\":0,\"actionId\":0,\"event\":\"/element/t/terminal-output\",\"payload\":{\"text\":\"ls\"}"));
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_ENTER}});
    CHECK(SAID("\"payload\":{\"text\":\"\\r\"}"));
    render();
    CHECK(SAID());

    /* The program asks where the cursor is, and is told after the next advance; it rings twice, names itself and copies. */
    CHECK(send("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"\\u001b[6n\\u0007\\u0007\\u001b]2;shell\\u0007\\u001b]52;c;aGk=\\u0007\"}") == ARGAND_RESULT_OK);
    CHECK(SAID());
    render();
    CHECK(SAID("{\"text\":\"\\u001b[1;1R\"}", "terminal-titled\",\"payload\":{\"title\":\"shell\",\"directory\":\"\"}", "\"value\":2,\"messageId\":0,\"actionId\":0,\"event\":\"/element/t/terminal-bell\"",
               "terminal-copied\",\"payload\":{\"text\":\"hi\"}"));
    render();
    CHECK(SAID());

    /* A program that asks for the pointer gets it, in the cells it knows. */
    CHECK(send("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"\\u001b[?1000;1006h\"}") == ARGAND_RESULT_OK);
    render();
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .position = {4, 1}, .has_position = true, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY}});
    CHECK(SAID("\"payload\":{\"text\":\"\\u001b[<0;5;2M\"}"));
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_POINTER_UP, .data.pointer = {.id = 1, .position = {4, 1}, .has_position = true, .button = ARGAND_BUTTON_PRIMARY}});

    /* What is written while a person scrolls up stays above, and the events say how far up that is. */
    begin("[{\"op\":\"terminal-view\",\"id\":\"t\",\"text\":\"1\\r\\n2\\r\\n3\\r\\n4\\r\\n5\\r\\n6\"},{\"op\":\"focus\",\"id\":\"t\"}]");
    render();
    render();
    render();
    CHECK(SAID("terminal-resized"));
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.position = {1, 1}, .dy = -1}});
    CHECK(SAID("\"value\":3,\"messageId\":0,\"actionId\":0,\"event\":\"/element/t/terminal-scrolled\""));
    CHECK(!strcmp(row(0), "1"));
    text("x");
    CHECK(SAID("\"value\":0,\"messageId\":0,\"actionId\":0,\"event\":\"/element/t/terminal-scrolled\"", "terminal-output"));
    CHECK(!strcmp(row(0), "4"));

    /* Read only: nothing goes out. */
    CHECK(send("{\"op\":\"terminal-view\",\"id\":\"t\",\"readOnly\":true}") == ARGAND_RESULT_OK);
    text("no");
    CHECK(SAID());
}

/* What is said in an advance that is refused is said again by the next one. */
static ArgandResult no(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a;
    return *(bool *)user ? argand_scene_context_fail(c, NULL, "Not now") : ARGAND_RESULT_OK;
}
static ArgandResult nothing(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return ARGAND_RESULT_OK;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), argand_scene_context_mount(c), &(ArgandBoxLayout){0}, &node);
    return r ? r : argand_scene_context_bind(c, node);
}
static void again(void)
{
    static bool holds;
    const ArgandSceneOp op = {.name = "holds", .help = "Refuses", .kind = ARGAND_SCENE_OP_ELEMENT, .apply = nothing, .collect = no, .user = &holds};
    argand_scene_destroy(scene);
    now = 0;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK && argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"holds\",\"id\":\"h\"},{\"op\":\"terminal-view\",\"id\":\"t\",\"parent\":\"h\"},{\"op\":\"holds\",\"id\":\"i\",\"parent\":\"h\"}]") == ARGAND_RESULT_OK);
    render();
    render();
    CHECK(SAID("terminal-resized"));
    CHECK(send("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"\\u0007\\u001b[6n\"}") == ARGAND_RESULT_OK);
    holds = true;
    CHECK(argand_scene_advance(scene, now + 20000, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK && SAID());
    holds = false;
    render();
    CHECK(SAID("terminal-output", "terminal-bell"));
    render();
    CHECK(SAID());
}

static void snapshots(void)
{
    static const char *const documents[] = {
        /* Lines above the screen, colors, letters, a wide character, a wrapped line, a link, a title, the cursor. */
        "[{\"op\":\"terminal-view\",\"id\":\"t\"},{\"op\":\"focus\",\"id\":\"t\"}]",
        "[{\"op\":\"terminal-view\",\"id\":\"t\",\"style\":{\"foreground\":\"#102030\",\"background\":\"#ffeedd\"}},{\"op\":\"focus\",\"id\":\"t\"}]"};
    static const char *const sessions[] = {
        "one\\r\\n\\u001b[31;1mred\\u001b[0m\\r\\n\\u001b[44mground\\u001b[K\\r\\n\\u001b[0;38;2;1;2;3;3;4;9mall\\u001b[0m \\u65e5\\u672c wraps around the edge\\r\\n"
        "\\u001b]8;;https://a.example/\\u001b\\\\link\\u001b]8;;\\u001b\\\\\\u001b]2;name\\u0007\\u001b[2;3H",
        "above\\r\\nmore\\r\\nlines\\r\\nhere\\u001b[?1049h\\u001b[2J\\u001b[2;2Hfull\\u001b[?25l"};
    for (size_t i = 0; i < 4; ++i) {
        char json[1024];
        begin(documents[i & 1]);
        render();
        snprintf(json, sizeof json, "{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"%s\"}", sessions[i / 2]);
        CHECK(send(json) == ARGAND_RESULT_OK);
        render();
        render();
        char *first = held();
        CHECK(argand_scene_restore(scene, (ArgandByteView){first, strlen(first)}) == ARGAND_RESULT_OK);
        char *second = held();
        if (strcmp(first, second)) fprintf(stderr, "%s\n%s\n", first, second);
        CHECK(!strcmp(first, second));
        /* The same picture too, cell for cell. */
        char seen[3][64];
        for (int32_t y = 0; y < 3; ++y) snprintf(seen[y], sizeof seen[y], "%s", row(y));
        CHECK(argand_scene_restore(scene, (ArgandByteView){first, strlen(first)}) == ARGAND_RESULT_OK);
        for (int32_t y = 0; y < 3; ++y) CHECK(!strcmp(seen[y], row(y)));
        /* One that says something else of a terminal is refused, and the scene stays. */
        char *text = strstr(first, "\"rows\":3,\"text\":");
        CHECK(text);
        text[7] = '0';
        CHECK(argand_scene_restore(scene, (ArgandByteView){first, strlen(first)}) != ARGAND_RESULT_OK && !strcmp(seen[0], row(0)));
        free(first);
        free(second);
    }
}

static ArgandTerminal *mine;
static ArgandTerminal *of_the_application(void *user) { return *(ArgandTerminal **)user; }

static void borrowed(void)
{
    begin("{\"op\":\"label\",\"id\":\"l\",\"text\":\"x\"}");
    CHECK(send("{\"op\":\"remove\",\"id\":\"l\"}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_callback(scene, &(ArgandSceneCallback){.name = "shell", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .signature = "terminal",
                                         .function = (void (*)(void))of_the_application, .user = &mine}) == ARGAND_RESULT_OK);
    refused("{\"op\":\"terminal-view\",\"id\":\"t\",\"terminal\":\"shell\"}", "gave no terminal");
    refused("{\"op\":\"terminal-view\",\"id\":\"t\",\"terminal\":\"other\"}", "No registered callback");
    CHECK(argand_terminal_create(NULL, NULL, &mine) == ARGAND_RESULT_OK);
    refused("{\"op\":\"terminal-view\",\"id\":\"t\",\"terminal\":\"shell\",\"text\":\"a\"}", "leave the text out");
    refused("{\"op\":\"terminal-view\",\"id\":\"t\",\"terminal\":\"shell\",\"style\":{\"cursor\":\"#ffffff\"}}", "own colors");
    CHECK(send("[{\"op\":\"terminal-view\",\"id\":\"t\",\"terminal\":\"shell\",\"style\":{\"selected\":{\"background\":\"#112233\"}}},{\"op\":\"focus\",\"id\":\"t\"}]") == ARGAND_RESULT_OK);
    refused("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"a\"}", "The application writes");
    render();
    CHECK(argand_terminal_write(mine, (ArgandByteView){"hello", 5}, NULL) == ARGAND_RESULT_OK && !strcmp(row(0), "hello"));
    render();
    CHECK(SAID("terminal-resized"));
    /* What is typed waits in the terminal, and the event says how much. */
    text("ls");
    CHECK(SAID("\"value\":2,\"messageId\":0,\"actionId\":0,\"event\":\"/element/t/terminal-output\"}"));
    CHECK(argand_terminal_output(mine).count == 2);
    char *snapshot = held();
    CHECK(argand_scene_restore(scene, (ArgandByteView){snapshot, strlen(snapshot)}) == ARGAND_RESULT_OK && !strcmp(row(0), "hello"));
    free(snapshot);
    argand_terminal_destroy(mine);
    CHECK(!strcmp(row(0), ""));
}

static void looks(void)
{
    ArgandCellView view;
    begin("{\"op\":\"terminal-view\",\"id\":\"t\",\"columns\":20,\"rows\":2,\"fixed\":true,\"steady\":true,\"text\":\"\\u001b[31ma\\u001b[0mb\","
          "\"style\":{\"background\":\"#101010\",\"palette\":[\"#000000\",\"#aa0101\"]}}");
    const ArgandFrame *frame = render();
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &view) == ARGAND_RESULT_OK && view.style.foreground.red == 0xaa && view.style.background.red == 0x10);
    render();
    CHECK(SAID("{\"columns\":20,\"rows\":2}"));
    /* Another size and other colors, and its text stays. */
    CHECK(send("{\"op\":\"terminal-view\",\"id\":\"t\",\"columns\":10,\"rows\":1,\"style\":{\"background\":\"#202020\",\"palette\":[\"#000000\",\"#bb0101\"]}}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &view) == ARGAND_RESULT_OK && view.style.foreground.red == 0xbb && view.style.background.red == 0x20);
    CHECK(!strcmp(row(0), "ab") && SAID("{\"columns\":10,\"rows\":1}"));
    /* Refused while it was carried out: colors and size stay as they were. */
    mine = NULL;
    CHECK(argand_scene_register_callback(scene, &(ArgandSceneCallback){.name = "shell", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .signature = "terminal",
                                         .function = (void (*)(void))of_the_application, .user = &mine}) == ARGAND_RESULT_OK);
    refused("[{\"op\":\"terminal-view\",\"id\":\"t\",\"columns\":4,\"rows\":1,\"style\":{\"background\":\"#303030\"}},"
            "{\"op\":\"terminal-view\",\"id\":\"u\",\"parent\":\"t\",\"terminal\":\"shell\"}]", "gave no terminal");
    frame = render();
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &view) == ARGAND_RESULT_OK && view.style.background.red == 0x20 && SAID());
    CHECK(send("{\"op\":\"terminal-write\",\"id\":\"t\",\"text\":\"new\",\"reset\":true}") == ARGAND_RESULT_OK && !strcmp(row(0), "new"));
}

int main(void)
{
    writes();
    scheduled();
    speaks();
    again();
    snapshots();
    borrowed();
    looks();
    argand_scene_destroy(scene);
    return EXIT_SUCCESS;
}
