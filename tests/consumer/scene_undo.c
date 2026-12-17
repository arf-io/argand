/* Undo and redo in the editors a scene creates: the prompt and editor ops keep an undo history, through the
 * conventional key map and through modal commands; a draft or a restored state starts a new history. And a modal
 * prompt's motions, named in the scene, move the caret where their names say. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ArgandCellSize SIZE = {30, 6};
static ArgandScene *scene;
static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; \
    fprintf(stderr, "scene undo line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); } } while (0)

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static int shows(const char *needle)
{
    const ArgandFrame *frame;
    if (argand_scene_render(scene, SIZE, &frame) != ARGAND_RESULT_OK) return 0;
    for (int32_t y = 0; y < (int32_t)SIZE.rows; y++) {
        char line[64] = "";
        for (int32_t x = 0; x < (int32_t)SIZE.columns; x++) {
            ArgandCellView c;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) != ARGAND_RESULT_OK) return 0;
            line[x] = c.glyph.count == 1 ? c.glyph.data[0] : ' ';
        }
        if (strstr(line, needle)) return 1;
    }
    return 0;
}

static void ctrl(const char *key, int shift)
{
    char json[128];
    snprintf(json, sizeof json, "{\"op\":\"key\",\"key\":\"%s\",\"modifiers\":[\"control\"%s]}", key, shift ? ",\"shift\"" : "");
    CHECK(send(json) == ARGAND_RESULT_OK);
}

/* "abc", then a paste of "de", a paste of "f", and a backspace: four steps of history to walk. */
static void walk(const char *element_op)
{
    char json[1024];
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    snprintf(json, sizeof json, "[%s,{\"op\":\"focus\",\"id\":\"p\"}]", element_op);
    CHECK(send(json) == ARGAND_RESULT_OK && shows("abc"));
    CHECK(send("{\"op\":\"key\",\"key\":\"end\",\"modifiers\":[\"control\"]}") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"paste\",\"text\":\"de\"}") == ARGAND_RESULT_OK && shows("abcde"));
    CHECK(send("{\"op\":\"paste\",\"text\":\"f\"}") == ARGAND_RESULT_OK && shows("abcdef"));
    CHECK(send("{\"op\":\"key\",\"key\":\"backspace\"}") == ARGAND_RESULT_OK && shows("abcde") && !shows("abcdef"));
    ctrl("z", 0);
    CHECK(shows("abcdef"));
    ctrl("z", 0);
    CHECK(shows("abcde") && !shows("abcdef"));
    ctrl("z", 0);
    CHECK(shows("abc") && !shows("abcde"));
    ctrl("z", 0);                               /* nothing earlier: the text stays what it was made as */
    CHECK(shows("abc") && !shows("abcde"));
    ctrl("y", 0);
    CHECK(shows("abcde"));
    ctrl("z", 1);                               /* control+shift+z is redo too */
    CHECK(shows("abcde"));
    ctrl("y", 0);
    ctrl("y", 0);
    CHECK(shows("abcde") && !shows("abcdef"));
}

/* Each motion by its name: a mark pasted after the move shows where the caret is. */
static void motions(void)
{
    static const char *const keys[][2] = {{"n", "row-down"}, {"a", "line-start"}, {"p", "row-up"}, {"e", "line-end"},
                                          {"f", "line-first"}, {"l", "line-last"}, {"w", "word-next"}, {"b", "word-previous"}};
    char op[2048], *at = op;
    const char *const end = op + sizeof op;
    at += snprintf(at, (size_t)(end - at), "[{\"op\":\"prompt\",\"id\":\"p\",\"lines\":\"multiline\",\"text\":\"ab cd\\n  ef gh\","
                   "\"textInk\":{\"color\":\"#ffffff\",\"alpha\":1},\"modal\":{\"modes\":[{\"label\":\"\",\"inserts\":true,\"bindings\":[");
    for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i)
        at += snprintf(at, (size_t)(end - at), "%s{\"key\":\"%s\",\"action\":\"move\",\"value\":\"%s\",\"modifiers\":[\"control\"],\"collapse\":true}",
                       i ? "," : "", keys[i][0], keys[i][1]);
    snprintf(at, (size_t)(end - at), "]}]}},{\"op\":\"focus\",\"id\":\"p\"}]");
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(send(op) == ARGAND_RESULT_OK && shows("ab cd") && shows("  ef gh"));
    /* The caret starts at the start. */
    ctrl("e", 0);                                   /* line-end: after "ab cd" */
    CHECK(send("{\"op\":\"paste\",\"text\":\"1\"}") == ARGAND_RESULT_OK && shows("ab cd1"));
    ctrl("n", 0);                                   /* row-down: the second row, at its end */
    CHECK(send("{\"op\":\"paste\",\"text\":\"2\"}") == ARGAND_RESULT_OK && shows("  ef gh2"));
    ctrl("f", 0);                                   /* line-first: before "ef", past the spaces */
    CHECK(send("{\"op\":\"paste\",\"text\":\"3\"}") == ARGAND_RESULT_OK && shows("  3ef gh2"));
    ctrl("a", 0);                                   /* line-start: before the spaces */
    CHECK(send("{\"op\":\"paste\",\"text\":\"4\"}") == ARGAND_RESULT_OK && shows("4  3ef gh2"));
    ctrl("p", 0);                                   /* row-up: into the first line, at its start or a column in as drawn */
    CHECK(send("{\"op\":\"paste\",\"text\":\"5\"}") == ARGAND_RESULT_OK && shows("4  3ef gh2") && (shows("5ab cd1") || shows("a5b cd1")));
}

static void snapshots(void)
{
    ArgandJsonWriter *writer;
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"abc\",\"textInk\":{\"color\":\"#ffffff\",\"alpha\":1}},{\"op\":\"focus\",\"id\":\"p\"}]") == ARGAND_RESULT_OK);
    CHECK(shows("abc"));
    CHECK(send("{\"op\":\"key\",\"key\":\"end\",\"modifiers\":[\"control\"]}") == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"paste\",\"text\":\"de\"}") == ARGAND_RESULT_OK && shows("abcde"));
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"paste\",\"text\":\"fg\"}") == ARGAND_RESULT_OK && shows("abcdefg"));
    CHECK(argand_scene_restore(scene, argand_json_writer_view(writer)) == ARGAND_RESULT_OK && shows("abcde") && !shows("abcdefg"));
    /* A restored document is a new one: the history before the snapshot is not in it, and editing goes on. */
    ctrl("z", 0);
    CHECK(shows("abcde"));
    CHECK(send("{\"op\":\"paste\",\"text\":\"X\"}") == ARGAND_RESULT_OK && shows("abcdeX"));
    ctrl("z", 0);
    CHECK(shows("abcde") && !shows("abcdeX"));
    ctrl("z", 0);
    CHECK(shows("abcde"));
    argand_json_writer_destroy(writer);

    /* A draft replaces the document without a record to go back to; typing after it can be undone. */
    CHECK(send("{\"op\":\"prompt\",\"id\":\"p\",\"draft\":{\"text\":\"fresh\",\"caret\":5}}") == ARGAND_RESULT_OK && shows("fresh"));
    ctrl("z", 0);
    CHECK(shows("fresh") && !shows("abcde"));
    CHECK(send("{\"op\":\"paste\",\"text\":\"!\"}") == ARGAND_RESULT_OK && shows("fresh!"));
    ctrl("z", 0);
    CHECK(shows("fresh") && !shows("fresh!"));
    /* A changed `text` on an existing prompt is not applied (it makes the document once). */
    CHECK(send("{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"other\"}") == ARGAND_RESULT_OK && shows("fresh") && !shows("other"));
}

static void limit(void)
{
    /* 256 records are kept: after 300 one-letter pastes, 256 undos reach the 44th letter, and no more. */
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"editor\",\"id\":\"p\",\"text\":\"\"},{\"op\":\"focus\",\"id\":\"p\"}]") == ARGAND_RESULT_OK);
    CHECK(!shows("~"));                         /* a frame first: input goes to what has been laid out */
    for (int i = 0; i < 300; ++i) {
        char json[64];
        snprintf(json, sizeof json, "{\"op\":\"paste\",\"text\":\"%c\"}", 'a' + i % 26);
        CHECK(send(json) == ARGAND_RESULT_OK);
    }
    for (int i = 0; i < 256; ++i) ctrl("z", 0);
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    const ArgandByteView snapshot = argand_json_writer_view(writer);
    char kept[64];
    snprintf(kept, sizeof kept, "\"saved\":{\"p\":{\"text\":\"");
    const char *at = strstr(snapshot.data, kept);
    size_t length = 0;
    if (at) for (at += strlen(kept); at[length] && at[length] != '"'; ++length) {}
    CHECK(at && length == 44);                  /* 300 - 256 */
    argand_json_writer_destroy(writer);
}

/* An allocator that refuses its Nth request from now (0: none) and counts the bytes that are out. */
typedef struct Supply { size_t refuse, asked, out; } Supply;

static void *take(void *context, size_t bytes, size_t alignment)
{
    Supply *supply = context;
    (void)alignment;
    if (++supply->asked == supply->refuse) return NULL;
    void *address = malloc(bytes ? bytes : 1);
    if (address) supply->out += bytes;
    return address;
}

static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    Supply *supply = context;
    (void)alignment;
    if (address) supply->out -= bytes;
    free(address);
}

/* Without the memory for an editor or its history the command is refused, the scene stands as it was and nothing is lost. */
static void short_of_memory(const char *element_op)
{
    Supply supply = {0};
    const ArgandAllocator allocator = {&supply, take, give};
    ArgandScene *kept = scene;
    size_t refused = 0;
    CHECK(argand_scene_create(&allocator, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
               "{\"op\":\"label\",\"id\":\"l\",\"parent\":\"root\",\"text\":\"before\",\"foreground\":\"#ffffff\"}]") == ARGAND_RESULT_OK && shows("before"));
    for (size_t n = 1;; ++n) {
        supply.asked = 0;
        supply.refuse = n;
        const ArgandResult result = send(element_op);
        supply.refuse = 0;
        if (supply.asked < n) {                                     /* every request was met */
            CHECK(result == ARGAND_RESULT_OK && shows("before") && shows("abc"));
            break;
        }
        if (result == ARGAND_RESULT_OK) continue;                   /* one it can do without */
        ++refused;
        CHECK(shows("before") && !shows("abc"));
    }
    CHECK(refused > 0);
    argand_scene_destroy(scene);
    CHECK(supply.out == 0);
    scene = kept;
}

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    const char *ink = "\"textInk\":{\"color\":\"#ffffff\",\"alpha\":1}";
    char op[2048];

    /* The prompt, through the conventional key map. */
    snprintf(op, sizeof op, "{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"abc\",%s}", ink);
    walk(op);
    /* The prompt, through modal commands (the plain key map is replaced by these bindings). */
    snprintf(op, sizeof op,
             "{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"abc\",%s,\"modal\":{\"modes\":[{\"label\":\"\",\"inserts\":true,\"bindings\":["
             "{\"key\":\"end\",\"action\":\"move\",\"value\":\"document-end\",\"modifiers\":[\"control\"],\"collapse\":true},"
             "{\"key\":\"backspace\",\"action\":\"command\",\"value\":\"delete-backward\"},"
             "{\"key\":\"z\",\"action\":\"command\",\"value\":\"undo\",\"modifiers\":[\"control\"]},"
             "{\"key\":\"y\",\"action\":\"command\",\"value\":\"redo\",\"modifiers\":[\"control\"]},"
             "{\"key\":\"z\",\"action\":\"command\",\"value\":\"redo\",\"modifiers\":[\"control\",\"shift\"]}]}]}}", ink);
    walk(op);
    /* The editor op. */
    walk("{\"op\":\"editor\",\"id\":\"p\",\"text\":\"abc\"}");
    motions();
    snapshots();
    limit();
    snprintf(op, sizeof op, "{\"op\":\"prompt\",\"id\":\"p\",\"parent\":\"root\",\"text\":\"abc\",%s}", ink);
    short_of_memory(op);
    short_of_memory("{\"op\":\"editor\",\"id\":\"p\",\"parent\":\"root\",\"text\":\"abc\"}");
    argand_scene_destroy(scene);
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
