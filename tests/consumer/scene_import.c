/* Reading programs for their scene commands (argand_scene_import): each
 * language's literals decoded and joined as the language does, parts made
 * at run time set aside and listed with their lines, documents, live data
 * and packs told apart, an Argand Stage project read back from the comments, and
 * the refusals. The files are text in tests/fixtures/import and in the
 * Gallery's feeds; nothing here compiles or runs them.
 *
 *   argand_scene_import            run the tests
 *   argand_scene_import FILE...    print what the import reads from each file */
#include <argand/json.h>
#include <argand/scene.h>

#include "colliding_keys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

static char *read_file(const char *path, size_t *count)
{
    FILE *file = fopen(path, "rb");
    if (!file) { fprintf(stderr, "cannot read %s\n", path); exit(1); }
    size_t capacity = 1 << 16, n = 0;
    char *data = malloc(capacity);
    for (size_t got; data && (got = fread(data + n, 1, capacity - n, file)) > 0;) {
        n += got;
        if (n == capacity) data = realloc(data, capacity *= 2);
    }
    fclose(file);
    if (!data) exit(1);
    *count = n;
    return data;
}

static ArgandScene *scene;
static ArgandJsonWriter *writer;
static ArgandJson *json;

/* Import text under a name; the result parsed into json, or the error. */
static ArgandResult import(const char *name, const char *text, size_t length)
{
    if (json) argand_json_destroy(json);
    json = NULL;
    /* Exactly its length, with nothing after it: a read past the end is the sanitizer's to see. */
    char *exact = malloc(length ? length : 1);
    if (!exact) exit(1);
    if (length) memcpy(exact, text, length);
    const ArgandResult r = argand_scene_import(scene, name, (ArgandByteView){exact, length}, writer);
    free(exact);
    if (r) return r;
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 22, .depth = 80};
    if (argand_json_parse(NULL, argand_json_writer_view(writer), &limits, &json, NULL)) { fprintf(stderr, "the import wrote invalid JSON\n"); exit(1); }
    return r;
}

static ArgandResult import_text(const char *name, const char *text) { return import(name, text, strlen(text)); }

static ArgandResult import_file(const char *path)
{
    size_t n;
    char *text = read_file(path, &n);
    const ArgandResult r = import(path, text, n);
    free(text);
    return r;
}

static uint32_t list(const char *key) { return argand_json_field(json, 0, key); }
static size_t count(const char *key) { const uint32_t at = list(key); return at == ARGAND_JSON_NONE ? 0 : argand_json_token(json, at)->count; }

static uint32_t item(const char *key, size_t index)
{
    const uint32_t at = list(key);
    uint32_t c = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, at);
    for (size_t i = 0; i < index && c != ARGAND_JSON_NONE; ++i) c = argand_json_after(json, at, c);
    return c;
}

static int line_of(const char *key, size_t index)
{
    const uint32_t at = item(key, index);
    const uint32_t line = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, at, "line");
    return line == ARGAND_JSON_NONE ? -1 : (int)argand_json_token(json, line)->number;
}

/* The text of a value as written, in a static buffer. */
static const char *span(uint32_t at)
{
    static char out[1 << 16];
    if (at == ARGAND_JSON_NONE) return "(none)";
    const ArgandByteView v = argand_json_span(json, at);
    snprintf(out, sizeof out, "%.*s", (int)v.count, v.data);
    return out;
}

static const char *command(size_t index) { const uint32_t at = item("commands", index); return span(at == ARGAND_JSON_NONE ? at : argand_json_field(json, at, "command")); }
/* A note's text, decoded. */
static const char *what(const char *key, size_t index)
{
    static char out[1024];
    const uint32_t at = item(key, index);
    if (at == ARGAND_JSON_NONE || argand_json_string(json, argand_json_field(json, at, "what"), out, sizeof out, NULL)) return "(none)";
    return out;
}

static bool contains(const char *text, const char *needle)
{
    if (strstr(text, needle)) return true;
    fprintf(stderr, "  \"%s\" not in %s\n", needle, text);
    return false;
}

static void print(const char *path)
{
    const ArgandResult r = import_file(path);
    if (r) { printf("%s: refused: %s\n", path, argand_scene_error(scene)); return; }
    const ArgandByteView v = argand_json_writer_view(writer);
    printf("%.*s\n", (int)v.count, v.data);
}

/* The ids and lines of the commands read, in order. */
static void expect_commands(const char *file, const char *const *ids, const int *lines, size_t n)
{
    if (count("commands") != n) { fprintf(stderr, "%s: %zu commands, not %zu\n", file, count("commands"), n); ++failures; return; }
    for (size_t i = 0; i < n; ++i) {
        const uint32_t at = item("commands", i);
        const uint32_t id = argand_json_field(json, argand_json_field(json, at, "command"), "id");
        if (id == ARGAND_JSON_NONE || !argand_json_string_equal(json, id, ids[i]) || line_of("commands", i) != lines[i]) {
            fprintf(stderr, "%s: command %zu is %s at line %d, not %s at line %d\n", file, i, command(i), line_of("commands", i), ids[i], lines[i]);
            ++failures;
        }
    }
}

static bool any_note(const char *key, int line, const char *needle)
{
    for (size_t i = 0; i < count(key); ++i)
        if ((line < 0 || line_of(key, i) == line) && strstr(what(key, i), needle)) return true;
    fprintf(stderr, "no %s note at line %d with \"%s\"\n", key, line, needle);
    for (size_t i = 0; i < count(key); ++i) fprintf(stderr, "  %d %s\n", line_of(key, i), what(key, i));
    return false;
}

static const char *text_of(size_t index)
{
    static char out[512];
    const uint32_t at = argand_json_field(json, argand_json_field(json, item("commands", index), "command"), "text");
    if (at == ARGAND_JSON_NONE || argand_json_string(json, at, out, sizeof out, NULL)) return "(no text)";
    return out;
}

/* What Argand Stage exported, in each language, reads back to its scene document, its live data and its project. */
static void exports(void)
{
    static const char *const mains[] = {"main.c", "main.rs", "main.go", "main.py", "main.ts"};
    static const char *const languages[] = {"c", "rust", "go", "python", "typescript"};
    size_t n;
    char *scene_text = read_file(ARGAND_IMPORT_FIXTURES "/export/scene.json", &n);
    ArgandJson *document = NULL;
    const ArgandJsonLimits limits = {.bytes = 1u << 20, .tokens = 1u << 16, .depth = 40};
    if (argand_json_parse(NULL, (ArgandByteView){scene_text, n}, &limits, &document, NULL)) { fprintf(stderr, "scene.json\n"); exit(1); }
    size_t project_length;
    char *project = read_file(ARGAND_IMPORT_FIXTURES "/export/project.json", &project_length);
    const uint32_t steps = argand_json_field(document, 0, "steps");
    for (size_t m = 0; m < 5; ++m) {
        char path[512];
        snprintf(path, sizeof path, ARGAND_IMPORT_FIXTURES "/export/%s", mains[m]);
        CHECK(import_file(path) == ARGAND_RESULT_OK);
        if (!json) continue;
        CHECK(argand_json_string_equal(json, list("language"), languages[m]));
        CHECK(count("commands") == argand_json_token(document, steps)->count);
        uint32_t step = argand_json_first(document, steps);
        for (size_t i = 0; i < count("commands") && step != ARGAND_JSON_NONE; ++i, step = argand_json_after(document, steps, step))
            if (!argand_json_equal(json, argand_json_field(json, item("commands", i), "command"), document, step)) {
                fprintf(stderr, "%s: command %zu differs from scene.json: %s\n", mains[m], i, command(i));
                ++failures;
            }
        CHECK(count("feeds") == 1);
        CHECK(!strcmp(span(argand_json_field(json, item("feeds", 0), "entries")),
                      "[{\"field\":\"text\",\"source\":\"clock\",\"format\":\"%H:%M\",\"op\":\"label\",\"id\":\"clock\"}]"));
        const uint32_t carried = list("project");
        CHECK(carried != ARGAND_JSON_NONE);
        if (carried != ARGAND_JSON_NONE) {
            static char text[1 << 14];
            size_t length = 0;
            CHECK(!argand_json_string(json, argand_json_field(json, carried, "text"), text, sizeof text, &length));
            CHECK(length == project_length && !memcmp(text, project, length));
            CHECK(argand_json_token(json, argand_json_field(json, carried, "line"))->number > 20);
        }
        CHECK(count("unread") == 0 && count("assumed") == 0);
    }
    /* A damaged carried project is said, and the commands are still read. */
    size_t length;
    char *c = read_file(ARGAND_IMPORT_FIXTURES "/export/main.c", &length);
    const char *mark = strstr(c, "argand-project-base64 begin");
    char *payload = mark ? strstr(mark, "\n// ") : NULL;
    CHECK(payload != NULL);
    if (payload) {
        payload[strlen("\n// ")] = '*';
        CHECK(import("main.c", c, length) == ARGAND_RESULT_OK);
        CHECK(list("project") == ARGAND_JSON_NONE && count("commands") == argand_json_token(document, steps)->count);
        CHECK(any_note("unread", -1, "the Argand Stage project in the comments does not decode"));
    }
    free(c);
    free(project);
    free(scene_text);
    argand_json_destroy(document);
}

/* A document of several screens is taken whole, apart from the commands of one scene, and only when all of it is written. */
static void several_screens(void)
{
    static const char whole[] = "\n"
        "const DOCUMENT = \"{\\\"schema\\\":\\\"argand.screens.v1\\\",\" +\n"
        "  \"\\\"screens\\\":[{\\\"id\\\":\\\"one\\\",\\\"commands\\\":[{\\\"op\\\":\\\"text\\\",\\\"id\\\":\\\"a\\\"}]}]}\";\n";
    CHECK(import("main.ts", whole, sizeof whole - 1) == ARGAND_RESULT_OK);
    CHECK(count("commands") == 0 && count("screens") == 1 && count("unread") == 0);
    CHECK(argand_json_token(json, argand_json_field(json, item("screens", 0), "line"))->number == 2);
    CHECK(!strcmp(span(argand_json_field(json, item("screens", 0), "document")),
                  "{\"schema\":\"argand.screens.v1\",\"screens\":[{\"id\":\"one\",\"commands\":[{\"op\":\"text\",\"id\":\"a\"}]}]}"));
    static const char computed[] = "const D = `{\"schema\":\"argand.screens.v1\",\"screens\":[{\"id\":\"${name()}\",\"commands\":[]}]}`;\n";
    CHECK(import("main.ts", computed, sizeof computed - 1) == ARGAND_RESULT_OK);
    CHECK(list("screens") == ARGAND_JSON_NONE && any_note("unread", 1, "a document of several screens with parts put together at run time"));
    /* Another format is not one, and a file without one has no such list: what it wrote before is unchanged. */
    static const char other[] = "const D = '{\"schema\":\"argand.screens.v2\",\"screens\":[]}';\nconst S = '[{\"op\":\"text\",\"id\":\"a\"}]';\n";
    CHECK(import("main.ts", other, sizeof other - 1) == ARGAND_RESULT_OK);
    CHECK(list("screens") == ARGAND_JSON_NONE && count("commands") == 1);
}

/* Programs written by hand, one per language: the same screen, each literal form of the language. */
static void by_hand(void)
{
    static const char *const ids[] = {"page", "caption", "title", "level", "spliced"};
    static const char ellipsis[] = "\xe2\x80\xa6";
    char computed[200];
    snprintf(computed, sizeof computed, "the text of label `level` is computed (from `level`); shown as `%s`", ellipsis);

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/hello.c") == ARGAND_RESULT_OK);
    expect_commands("hello.c", ids, (const int[]){12, 13, 24, 26, 28}, 5);
    CHECK(!strcmp(text_of(1), "tide \xc2\xb7 12 m") && !strcmp(text_of(2), "Harbour") && !strcmp(text_of(4), "one two"));
    CHECK(contains(command(3), "\"tabStop\":3") && contains(command(3), "\"text\":\"at 3%\""));
    CHECK(count("unread") == 0 && count("assumed") == 2);
    CHECK(any_note("assumed", 24, "`TITLE` is set once, on line 6, to \"Harbour\""));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/hello.rs") == ARGAND_RESULT_OK);
    expect_commands("hello.rs", ids, (const int[]){6, 8, 27, 29, 30}, 5);
    CHECK(!strcmp(text_of(1), "tide \xc2\xb7 12 m") && !strcmp(text_of(2), "Harbour") && !strcmp(text_of(4), "one two"));
    CHECK(count("unread") == 2 && any_note("unread", 29, computed) && any_note("unread", 29, "the tabStop of label `level` is computed (from `level`); left at its default"));
    CHECK(!strstr(command(3), "\"tabStop\""));
    CHECK(argand_json_field(json, item("commands", 3), "computed") != ARGAND_JSON_NONE && argand_json_field(json, item("commands", 2), "computed") == ARGAND_JSON_NONE);

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/hello.go") == ARGAND_RESULT_OK);
    expect_commands("hello.go", ids, (const int[]){14, 20, 22, 24, 25}, 5);
    CHECK(!strcmp(text_of(1), "tide \xc2\xb7 12 m") && !strcmp(text_of(2), "Harbour") && !strcmp(text_of(4), "one two"));
    CHECK(count("unread") == 2 && any_note("unread", 24, computed) && any_note("assumed", 22, "`title` is set once, on line 11"));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/hello.py") == ARGAND_RESULT_OK);
    expect_commands("hello.py", (const char *const[]){"page", "caption", "note", "title", "level", "spliced", "nested"},
                    (const int[]){11, 12, 16, 25, 27, 28, 29}, 7);
    CHECK(!strcmp(text_of(1), "tide \xc2\xb7 12 m") && !strcmp(text_of(3), "Harbour") && !strcmp(text_of(5), "one two"));
    CHECK(count("unread") == 3 && any_note("unread", 27, computed) && any_note("unread", 29, "the text of label `nested` is computed"));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/hello.ts") == ARGAND_RESULT_OK);
    expect_commands("hello.ts", ids, (const int[]){10, 11, 13, 15, 16}, 5);
    CHECK(!strcmp(text_of(1), "tide \xc2\xb7 12 m") && !strcmp(text_of(2), "Harbour") && !strcmp(text_of(4), "one two"));
    CHECK(count("unread") == 2 && any_note("unread", 15, "the text of label `level` is computed (from ``${level}``)"));
}

/* A command whose id is longer than a note names: the note shows it cut, with "...", and the notes stay text.
 * A character of three bytes lies where the cut falls. */
static void long_ids(void)
{
    char id[121];
    memset(id, 'x', 90);
    memcpy(id + 90, "\xe6\xbc\xa2", 3);
    memset(id + 93, 'y', 27);
    id[120] = 0;
    char program[512];
    snprintf(program, sizeof program, "import sys\nlevel = len(sys.argv)\nscene.command(f'{{\"op\":\"label\",\"id\":\"%s\",\"text\":\"{level}\"}}')\n", id);
    CHECK(import_text("long.py", program) == ARGAND_RESULT_OK);
    CHECK(count("commands") == 1 && count("unread") == 1);
    char named[128];
    snprintf(named, sizeof named, "the text of label `%.90s", id);
    CHECK(any_note("unread", 3, named) && any_note("unread", 3, "...` is computed (from `level`)"));
    CHECK(!strstr(what("unread", 0), "yyy"));      /* cut before the end */
}

/* The Gallery's signal desk feed, written in all five languages: one format of five commands with values made each frame. */
static void signal_feeds(void)
{
    static const char *const files[] = {"feed.c", "feed.rs", "feed.go", "feed.py", "feed.ts"};
    static const int first[] = {34, 52, 55, 38, 39};
    for (size_t f = 0; f < 5; ++f) {
        char path[600];
        snprintf(path, sizeof path, ARGAND_SOURCE_ROOT "/apps/exhibits/signal/%s", files[f]);
        CHECK(import_file(path) == ARGAND_RESULT_OK);
        const int l = first[f];
        expect_commands(files[f], (const char *const[]){"wave", "bars", "lat", "load", "hint"}, (const int[]){l, l + 1, l + 2, l + 3, l + 4}, 5);
        CHECK(count("unread") == 6);
        CHECK(any_note("unread", l, "the data of plot `wave` is computed"));
        CHECK(any_note("unread", l + 4, "the text of label `hint` is computed (from `load`)"));
        CHECK(contains(text_of(4), "capacity \xe2\x80\xa6%   \xc2\xb7   p50 \xe2\x80\xa6 ms"));
    }
    /* C passes its format to exhibit_command, a function of its own: read as a format, and said so. */
    CHECK(import_file(ARGAND_SOURCE_ROOT "/apps/exhibits/signal/feed.c") == ARGAND_RESULT_OK);
    CHECK(any_note("assumed", 34, "the text passed to `exhibit_command` is read as a printf format"));
}

/* Literals a reader can get wrong. */
static void traps(void)
{
    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/traps.c") == ARGAND_RESULT_OK);
    expect_commands("traps.c", (const char *const[]){"root", "a", "octal", "wide", "named", "plain"}, (const int[]){4, 4, 6, 7, 15, 16}, 6);
    CHECK(!strcmp(text_of(2), "ABC\xc3\xa9\xf0\x9f\x8c\x99?'") && !strcmp(text_of(4), "1.0 4 w"));
    CHECK(!strcmp(span(list("size")), "[30,10]"));
    CHECK(any_note("unread", 4, "a step that is not a scene command"));
    CHECK(any_note("unread", 9, "part of a scene command whose rest is put together at run time"));
    CHECK(any_note("unread", 13, "a scene command whose op is computed"));
    CHECK(any_note("unread", 14, "a scene command whose id is computed"));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/traps.rs") == ARGAND_RESULT_OK);
    expect_commands("traps.rs", (const char *const[]){"macro", "indexed", "esc"}, (const int[]){9, 10, 12}, 3);
    CHECK(!strcmp(text_of(1), "5indexed") && !strcmp(text_of(2), "A\xf0\x9f\x8c\x99'"));
    CHECK(any_note("assumed", 9, "the text passed to `cmd` is read as a {} format"));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/traps.go") == ARGAND_RESULT_OK);
    expect_commands("traps.go", (const char *const[]){"first", "esc", "raw", "error"}, (const int[]){13, 14, 15, 16}, 4);
    CHECK(!strcmp(text_of(0), "first 2") && !strcmp(text_of(1), "AA\xc3\xa9\xf0\x9f\x8c\x99") && !strcmp(text_of(2), "\n stays"));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/traps.py") == ARGAND_RESULT_OK);
    expect_commands("traps.py", (const char *const[]){"tile1", "again", "esc", "raw", "spec", "cut"}, (const int[]){6, 14, 15, 17, 18, 20}, 6);
    CHECK(count("feeds") == 1 && line_of("feeds", 0) == 9 && count("packs") == 1 && line_of("packs", 0) == 4);
    CHECK(!strcmp(text_of(2), "\xe2\x80\xa6" "AA\xc3\xa9\xf0\x9f\x8c\x99") && !strcmp(text_of(3), "\n"));
    CHECK(any_note("unread", 13, "a scene command whose id is computed"));
    CHECK(any_note("unread", 14, "the text of label `again` is computed (from `WHO`)"));
    CHECK(any_note("unread", 15, "a character given by its name, `\\N{BULLET}`"));
    CHECK(any_note("unread", 20, "(from `who.upper()`)"));

    CHECK(import_file(ARGAND_IMPORT_FIXTURES "/traps.ts") == ARGAND_RESULT_OK);
    expect_commands("traps.ts", (const char *const[]){"after-division", "astral", "lines", "nested", "split", "after"}, (const int[]){4, 5, 6, 8, 9, 12}, 6);
    CHECK(!strcmp(text_of(1), "\xf0\x9f\x8c\x99 \xf0\x9f\x8c\x99 A") && !strcmp(text_of(4), "first"));
    CHECK(any_note("unread", 8, "the text of label `nested` is computed"));
}

static bool refused(ArgandResult r, const char *needle)
{
    if (r != ARGAND_RESULT_INVALID_ARGUMENT) { fprintf(stderr, "not refused (%d): %s\n", (int)r, needle); return false; }
    return contains(argand_scene_error(scene), needle);
}

/* A note quotes text from the file (an id, an expression): a host prints it, so nothing in it moves a terminal's
 * cursor, ends a line or reorders text. */
static void printable_notes(void)
{
    CHECK(import_text("esc.ts", "scene.command('{\"op\":\"label\",\"id\":\"\\\\u001b[2J\\\\u2028\\\\u202e\",\"text\":\"' + x\xe2\x80\xa8 + '\"}');\n") == ARGAND_RESULT_OK);
    CHECK(count("unread") == 1);
    const char *said = what("unread", 0);
    CHECK(contains(said, "the text of label `?[2J??` is computed"));
    CHECK(!strchr(said, 0x1b) && !strstr(said, "\xe2\x80\xa8") && !strstr(said, "\xe2\x80\xae"));
}

/* A character of a private use area in a literal is the file's own text: kept as it is, raw or written with any
 * language's escape or a JSON escape, beside computed parts too, which are still shown as "…". Only a literal holding
 * characters of all three ranges the import marks computed parts with is refused, with its line. */
static void private_use(void)
{
    static const struct { const char *name, *text; } kept[] = {
        {"raw.py", "s = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\xee\x80\x80 main\"}'\n"},
        {"escape.py", "s = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\\ue000 main\"}'\n"},
        {"json.py", "s = r'{\"op\":\"label\",\"id\":\"a\",\"text\":\"\\ue000 main\"}'\n"},
        {"escape.ts", "const s = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\\uE000 main\"}';\n"},
        {"escape.rs", "let s = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"\\u{E000} main\\\"}\";\n"},
        {"escape.go", "s := \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"\\uE000 main\\\"}\"\n"},
        {"escape.c", "const char *s = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"\\uE000 main\\\"}\";\n"},
    };
    for (size_t k = 0; k < sizeof kept / sizeof kept[0]; ++k) {
        if (import_text(kept[k].name, kept[k].text) != ARGAND_RESULT_OK || count("unread") || strcmp(text_of(0), "\xee\x80\x80 main")) {
            fprintf(stderr, "%s: the private use character was not kept: %s\n", kept[k].name, count("commands") ? text_of(0) : argand_scene_error(scene));
            ++failures;
        }
    }
    /* Beside a computed part: the character stays, the part is shown as "…" and said. */
    CHECK(import_text("hole.py", "s = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\xee\x80\x80 ' + x + ' \\ue001\"}'\n") == ARGAND_RESULT_OK);
    CHECK(!strcmp(text_of(0), "\xee\x80\x80 \xe2\x80\xa6 \xee\x80\x81") && count("unread") == 1);
    CHECK(import_text("planes.py", "s = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\xee\x80\x80\xf3\xb0\x80\x80' + x + '\"}'\n") == ARGAND_RESULT_OK);
    CHECK(!strcmp(text_of(0), "\xee\x80\x80\xf3\xb0\x80\x80\xe2\x80\xa6") && count("unread") == 1);
    CHECK(import_text("all.py", "s = 1\nt = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\xee\x80\x80\xf3\xb0\x80\x80\xf4\x80\x80\x80' + x + '\"}'\n") ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(contains(argand_scene_error(scene), "line 2") && contains(argand_scene_error(scene), "private-use"));
    /* A character put together from two literals, raw or as a split JSON escape, beside a computed part: kept, and the
     * part shown as "…" (the reviewer's four). */
    static const struct { const char *name, *text, *expect; } split[] = {
        {"split_ef.c", "snprintf(b, sizeof b, \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"own \\xef\" \"\\x80\\x80 hole %s end\\\"}\", v);\n",
         "own \xef\x80\x80 hole \xe2\x80\xa6 end"},
        {"split_f3.c", "snprintf(b, sizeof b, \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\" own \\xf3\" \"\\xb0\\x80\\x80 hole %s end\\\"}\", v);\n",
         " own \xf3\xb0\x80\x80 hole \xe2\x80\xa6 end"},
        {"split_ef.go", "s.Command(fmt.Sprintf(\"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"own \\xef\" + \"\\x80\\x80 hole %s end\\\"}\", v))\n",
         "own \xef\x80\x80 hole \xe2\x80\xa6 end"},
        {"split_escape.c", "snprintf(b, sizeof b, \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"own \\\\ue0\" \"00 hole %s end\\\"}\", v);\n",
         "own \xee\x80\x80 hole \xe2\x80\xa6 end"},
    };
    for (size_t k = 0; k < sizeof split / sizeof split[0]; ++k) {
        if (import_text(split[k].name, split[k].text) != ARGAND_RESULT_OK || count("unread") != 1 || strcmp(text_of(0), split[k].expect)) {
            fprintf(stderr, "%s: the character put together from two literals was not kept: %s\n", split[k].name,
                    count("commands") ? text_of(0) : argand_scene_error(scene));
            ++failures;
        }
    }
    /* A value taken by name is quoted in its note as it is, private-use characters and all. */
    CHECK(import_text("value.py", "NAME = \"\xee\x80\x80\xee\x80\x81 mine\"\nwho = input()\n"
                                  "s.command(f'{{\"op\":\"label\",\"id\":\"a\",\"text\":\"{NAME} and {who}\"}}')\n") == ARGAND_RESULT_OK);
    CHECK(count("assumed") == 1 && contains(what("assumed", 0), "to \"\xee\x80\x80\xee\x80\x81 mine\""));
    /* Without a computed part there is nothing to mark: all three ranges are text. */
    CHECK(import_text("all-plain.py", "t = '{\"op\":\"label\",\"id\":\"a\",\"text\":\"\xee\x80\x80\xf3\xb0\x80\x80\xf4\x80\x80\x80\"}'\n") == ARGAND_RESULT_OK);
    CHECK(!strcmp(text_of(0), "\xee\x80\x80\xf3\xb0\x80\x80\xf4\x80\x80\x80") && !count("unread"));
}

/* A template that opens another inside each ${, a million deep: read in bounded depth, never by recursion, and said. */
static void deep_nesting(void)
{
    static const struct { const char *name, *start, *level; } cases[] = {
        {"deep.ts", "const a = `x", "${`"},
        {"deep.py", "a = f\"{", "`${"},
    };
    const size_t levels = 1000000;
    for (size_t c = 0; c < 2; ++c) {
        const size_t start = strlen(cases[c].start), step = strlen(cases[c].level), n = start + levels * step + 1;
        char *text = malloc(n);
        if (!text) exit(1);
        memcpy(text, cases[c].start, start);
        for (size_t k = 0; k < levels; ++k) memcpy(text + start + k * step, cases[c].level, step);
        text[n - 1] = '\n';
        const ArgandResult r = import(cases[c].name, text, n);
        free(text);
        CHECK(r == ARGAND_RESULT_OK);
        CHECK(json && any_note("unread", 1, "nested more than 256 deep"));
    }
}

/* A file that ends inside each thing the reader reads: a string, an escape, a template, a format, a character, a
 * regular expression, a directive. Each is copied to a buffer of its exact length; the reader must stay inside it. */
static void ends_anywhere(void)
{
    static const struct { const char *name, *text; } cases[] = {
        {"nest1.ts", "const a = `${x"}, {"nest2.ts", "const a = `${`${x"}, {"nest3.ts", "const a = `${`${`${x"},
        {"m2.ts", "const a = `${\"\\"}, {"over2.c", "#incl"},
        {"over1.go", "x := fmt.Sprintf(\"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"%s\\\"}\", '\\"},
        {"a.c", "'\\"}, {"b.c", "\"\\"}, {"c.c", "\"\\x"}, {"d.c", "#"}, {"e.c", "# include"}, {"f.c", "x = '"},
        {"g.c", "printf(\"{\\\"op\\\":\\\"label\\\",\\\"text\\\":\\\"%"}, {"h.c", "printf(\"%s\", "}, {"i.c", "\"a\" \\"},
        {"a.ts", "x = /\\"}, {"b.ts", "x = /[\\"}, {"c.ts", "`${'\\"}, {"d.ts", "`\\u{12"}, {"e.ts", "'\\u"}, {"f.ts", "`${\"a\" + `"},
        {"g.ts", "'{\"op\":\"label\",\"id\":\"a\",\"text\":\"' + "}, {"h.ts", "`${`${'"},
        {"a.rs", "r#\"abc"}, {"b.rs", "'\\"}, {"c.rs", "'a"}, {"d.rs", "b'"}, {"e.rs", "\"\\u{"}, {"f.rs", "format!(\"{"},
        {"g.rs", "concat!(\"a\""}, {"h.rs", "\"\\\n"}, {"i.rs", "/* /* */"},
        {"a.py", "'''abc"}, {"b.py", "f\"{"}, {"c.py", "f\"{x!"}, {"d.py", "\"\\N{"}, {"e.py", "'%(' % "}, {"f.py", "'{}'.format("},
        {"g.py", "rb'\\"}, {"h.py", "f'{x:"},
        {"a.go", "`abc"}, {"b.go", "'\\"}, {"c.go", "\"\\U0001"}, {"d.go", "fmt.Sprintf(\"%[1"}, {"e.go", "x := \"a\" +"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const ArgandResult r = import(cases[i].name, cases[i].text, strlen(cases[i].text));
        if (r != ARGAND_RESULT_OK && r != ARGAND_RESULT_INVALID_ARGUMENT) { fprintf(stderr, "%s: result %d\n", cases[i].name, (int)r); ++failures; }
        /* And each shorter prefix of it, so the end falls at every byte. */
        for (size_t k = 0; k < strlen(cases[i].text); ++k) {
            const ArgandResult p = import(cases[i].name, cases[i].text, k);
            if (p != ARGAND_RESULT_OK && p != ARGAND_RESULT_INVALID_ARGUMENT) { fprintf(stderr, "%s, %zu bytes: result %d\n", cases[i].name, k, (int)p); ++failures; }
        }
    }
}

#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
enum { SANITIZED = 1 };
#else
enum { SANITIZED = 0 };
#endif

static double seconds_now(void)
{
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* The worst a file of the largest size can be for the reader's time: a hole on every line, each naming a value to
 * look up; calls to look up; brackets that never close. Each must be read in under 10 s (100 s with the sanitizers,
 * which slow every access). ARGAND_IMPORT_WORST_BYTES makes the files smaller. */
static void member_bounds(void);
static void time_bounds(void)
{
    member_bounds();
    static const struct { const char *name, *line; } worst[] = {
        {"holes.py", "s = \"x\" + a\n"}, {"formats.c", "printf(\"%s\", a);\n"}, {"templates.ts", "x = `${a}`;\n"},
        {"formats.go", "x := fmt.Sprintf(\"%s\", a)\n"}, {"captures.rs", "format!(\"{a}\");\n"},
        {"open.py", "(\"x\" + (a\n"}, {"calls.c", "argand_label_mount(0);\n"}, {"commas.c", ",,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\n"},
        {"commands.py", "c('{\"op\":\"label\",\"id\":\"a\",\"text\":\"' + a + '\"}')\n"},
    };
    const char *asked = getenv("ARGAND_IMPORT_WORST_BYTES");
    const size_t bytes = asked ? (size_t)strtoull(asked, NULL, 10) : (size_t)ARGAND_SCENE_IMPORT_BYTES - 64;
    const double limit = SANITIZED ? 100.0 : 10.0;
    for (size_t w = 0; w < sizeof worst / sizeof worst[0]; ++w) {
        /* Each line padded with a comment to 220 bytes, so the file holds as many holes as the import reads
         * (a comment costs it nothing), not so many it is refused at its cap. */
        char line[256];
        const bool python = strstr(worst[w].name, ".py") != NULL, commas = strstr(worst[w].name, "commas") != NULL;
        const size_t base = strlen(worst[w].line) - 1;
        if (commas) snprintf(line, sizeof line, "%s", worst[w].line);
        else snprintf(line, sizeof line, "%.*s %s%-*s\n", (int)base, worst[w].line, python ? "#" : "//", (int)(217 - base - (python ? 1 : 2)), "");
        const size_t step = strlen(line), n = bytes / step * step;
        char *text = malloc(n ? n : 1);
        if (!text) exit(1);
        for (size_t k = 0; k < n; k += step) memcpy(text + k, line, step);
        const double start = seconds_now();
        const ArgandResult r = argand_scene_import(scene, worst[w].name, (ArgandByteView){text, n}, writer);
        const double took = seconds_now() - start;
        free(text);
        printf("  %-13s %5.1f MiB in %.2f s (%s)\n", worst[w].name, (double)n / 1048576.0, took, r ? argand_scene_error(scene) : "read");
        if (took > limit) { fprintf(stderr, "%s took %.2f s, more than %.0f s\n", worst[w].name, took, limit); ++failures; }
    }
}

/* A command of more members than one object may hold (4,096) is refused with its line: 500,000 ordinary members in
 * under 10 s (100 s with the sanitizers), and 100,000 chosen to collide in a hash of keys (colliding_keys.h) in under 5 s
 * (50 s with the sanitizers). One of 4,096 members is read. */
static void member_bounds(void)
{
    enum { MEMBERS = 500000 };
    const size_t room = (size_t)MEMBERS * 17 + 64;
    char *text = malloc(room);
    if (!text) exit(1);
    for (int c = 0; c < 3; ++c) {
        const int members = c == 0 ? MEMBERS : c == 1 ? 100000 : 4094;
        size_t n = (size_t)snprintf(text, room, "S = '{\"op\":\"label\",\"id\":\"a\"");
        if (c == 1) n += colliding_keys(text + n, (size_t)members) * 17;
        else for (int k = 0; k < members; ++k) n += (size_t)snprintf(text + n, room - n, ",\"k%d\":0", k);
        n += (size_t)snprintf(text + n, room - n, "}'\n");
        const char *name = c == 0 ? "members.py" : c == 1 ? "colliding.py" : "most.py";
        const double start = seconds_now();
        const ArgandResult r = argand_scene_import(scene, name, (ArgandByteView){text, n}, writer);
        const double took = seconds_now() - start;
        printf("  %-13s %5.1f MiB in %.2f s (%s)\n", name, (double)n / 1048576.0, took, r ? argand_scene_error(scene) : "read");
        const bool refused = r == ARGAND_RESULT_INVALID_ARGUMENT && contains(argand_scene_error(scene), "line 1") &&
                             contains(argand_scene_error(scene), "more than 4096 members");
        if (c < 2 ? !refused : r != ARGAND_RESULT_OK) { fprintf(stderr, "%s: %d %s\n", name, (int)r, argand_scene_error(scene)); ++failures; }
        /* Ordinary keys are sorted by their text, 500,000 of them in about 0.9 s: they have 2 s. */
        const double limit = c == 0 ? (SANITIZED ? 100.0 : 10.0) : (SANITIZED ? 50.0 : 5.0);
        if (took > limit) { fprintf(stderr, "%s took %.2f s, more than %.0f s\n", name, took, limit); ++failures; }
    }
    free(text);
}

/* C text the compiler never reads is not read: a // comment continued by a backslash, and #if 0 blocks (nested
 * ones too, up to their #else or #endif). */
static void unseen_c(void)
{
    static const char text[] =
        "// a comment that goes on \\\n"
        "const char *ghost1 = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"ghost1\\\"}\";\n"
        "#if 0\n"
        "const char *ghost2 = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"ghost2\\\"}\";\n"
        "#ifdef X\n"
        "const char *ghost3 = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"ghost3\\\"}\";\n"
        "#endif\n"
        "#else\n"
        "const char *seen1 = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"seen1\\\"}\";\n"
        "#endif\n"
        "#if 1\n"
        "const char *seen2 = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"seen2\\\"}\";\n"
        "#endif\n"
        "  #  if 0 // spaced\n"
        "const char *ghost4 = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"ghost4\\\"}\";\n"
        "#endif\n";
    CHECK(import_text("unseen.c", text) == ARGAND_RESULT_OK);
    expect_commands("unseen.c", (const char *const[]){"seen1", "seen2"}, (const int[]){9, 12}, 2);
}

/* Every allocation the import makes, made to fail in turn, and either every one after it too or that one alone: the
 * import says it ran out of memory, or reads the file exactly as it reads with nothing failing. It never refuses a
 * valid file for it (a JSON reader out of memory is not invalid JSON), and never says OK having read less (a carried
 * project it could not decode for want of memory). */
static long allocations_left = -1, allocations_failed;
static bool fail_once;
static void *failing_allocate(void *context, size_t bytes, size_t alignment)
{
    (void)context;
    (void)alignment;
    if (!allocations_left) {
        ++allocations_failed;
        if (fail_once) allocations_left = -1;
        return NULL;
    }
    if (allocations_left > 0) --allocations_left;
    return malloc(bytes);
}
static void failing_release(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)context;
    (void)bytes;
    (void)alignment;
    free(address);
}

static void faults(void)
{
    static const char *const files[] = {"hello.c", "hello.rs", "hello.go", "hello.py", "hello.ts", "traps.py", "export/main.rs",
                                        "export/main.py"};
    const ArgandAllocator failing = {NULL, failing_allocate, failing_release};
    for (size_t f = 0; f < sizeof files / sizeof files[0]; ++f) {
        char path[600];
        snprintf(path, sizeof path, ARGAND_IMPORT_FIXTURES "/%s", files[f]);
        size_t n;
        char *text = read_file(path, &n);
        /* What the file reads as when nothing fails. */
        CHECK(import(files[f], text, n) == ARGAND_RESULT_OK);
        const ArgandByteView whole = argand_json_writer_view(writer);
        char *clean = malloc(whole.count + 1);
        if (!clean) exit(1);
        memcpy(clean, whole.data, whole.count);
        const size_t clean_count = whole.count;
        long points = 0;
        for (int once = 0; once < 2; ++once) {
            fail_once = once;
            for (long k = 0; k < 100000; ++k) {
                ArgandScene *faulty = NULL;
                ArgandJsonWriter *out = NULL;
                allocations_left = -1;
                if (argand_scene_create(&failing, NULL, &faulty) || argand_scene_register_stock(faulty) || argand_json_writer_create(NULL, 0, &out)) exit(1);
                allocations_failed = 0;
                allocations_left = k;
                const ArgandResult r = argand_scene_import(faulty, files[f], (ArgandByteView){text, n}, out);
                allocations_left = -1;
                const ArgandByteView read = argand_json_writer_view(out);
                if (r != ARGAND_RESULT_OK && r != ARGAND_RESULT_ALLOCATION_FAILED) {
                    fprintf(stderr, "%s, allocation %ld failing%s: result %d, %s\n", files[f], k, once ? " alone" : "", (int)r, argand_scene_error(faulty));
                    ++failures;
                } else if (r == ARGAND_RESULT_OK && (read.count != clean_count || memcmp(read.data, clean, clean_count))) {
                    fprintf(stderr, "%s, allocation %ld failing%s: said OK, but read other than the file reads (%zu bytes, not %zu)\n", files[f], k,
                            once ? " alone" : "", read.count, clean_count);
                    ++failures;
                }
                argand_json_writer_destroy(out);
                argand_scene_destroy(faulty);
                if (!allocations_failed) break;
                ++points;
            }
        }
        printf("  %s: %ld runs with an allocation failing, alone or with all after it, said as such or read in full\n", files[f], points);
        free(clean);
        free(text);
    }
}

static void refusals(void)
{
    CHECK(refused(import_text("notes.txt", "{\"op\":\"label\",\"id\":\"a\"}"), "notes.txt: not a C, Rust, Go, Python or TypeScript source"));
    CHECK(refused(import_text("Makefile", "all:"), "not a C, Rust, Go, Python or TypeScript source"));
    CHECK(refused(import_text("plain.py", "print('hello')\n"), "plain.py: no scene commands and no Argand calls found"));
    CHECK(refused(import_text("empty.go", ""), "no scene commands and no Argand calls found"));
    CHECK(refused(import_text("bad.rs", "fn main() {}\nconst S: &str = \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",}\";\n"), "line 2: a scene command that is not valid JSON"));
    CHECK(refused(import("nul.c", "int x;\n\0", 8), "nul.c: not text: a NUL byte at line 2"));
    CHECK(refused(import_text("latin.go", "// caf\xe9\n"), "not text: a byte that is not UTF-8 at line 1"));
    CHECK(refused(import_text("cut.ts", "const a = 'x\xe2\x80"), "not UTF-8"));
    const size_t big = (size_t)ARGAND_SCENE_IMPORT_BYTES + 1;
    char *spaces = malloc(big);
    if (spaces) {
        memset(spaces, ' ', big);
        CHECK(refused(import("big.c", spaces, big), "big.c: 16.0 MiB; the import reads files up to 16 MiB"));
        free(spaces);
    }
    CHECK(argand_scene_import(NULL, "a.c", (ArgandByteView){"", 0}, writer) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_import(scene, NULL, (ArgandByteView){"", 0}, writer) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_import(scene, "a.c", (ArgandByteView){NULL, 3}, writer) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_import(scene, "a.c", (ArgandByteView){"", 0}, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Typed calls and no commands: read, with nothing to show, for the host to say so. */
    CHECK(import_text("typed.c", "int main(void) { argand_label_mount(0, 0); return 0; }\n") == ARGAND_RESULT_OK);
    CHECK(json && count("commands") == 0 && argand_json_token(json, list("calls"))->number == 1);
    CHECK(count("typed") == 1 && line_of("typed", 0) == 1 && argand_json_string_equal(json, argand_json_field(json, item("typed", 0), "op"), "label"));
    /* A refusal leaves the error, and the next import clears it. */
    CHECK(import_text("ok.ts", "const a = '{\"op\":\"label\",\"id\":\"a\"}';") == ARGAND_RESULT_OK && !argand_scene_error(scene)[0]);
}

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

/* The most memory the process has held, in MiB (macOS counts bytes, Linux kibibytes). */
static double peak_mib(void)
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters)) {
        fprintf(stderr, "GetProcessMemoryInfo failed (%lu)\n", GetLastError());
        exit(EXIT_FAILURE);
    }
    return (double)counters.PeakWorkingSetSize / 1048576.0;
#else
    struct rusage use;
    getrusage(RUSAGE_SELF, &use);
#ifdef __APPLE__
    return (double)use.ru_maxrss / 1048576.0;
#else
    return (double)use.ru_maxrss / 1024.0;
#endif
#endif
}

/* The most memory a file of the largest size can make the reader hold: a separate process, so the peak is the
 * import's. Every case is read (or refused with its line); the peak must stay under 12 times the file's size
 * (24 with the sanitizers, whose shadow memory and quarantine hold more). */
static int memory_bounds(void)
{
    static const struct { const char *name, *line; } worst[] = {
        {"commas.c", ",,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\n"}, {"names.go", "a\n"}, {"comments.py", "#\n"},
        {"holes.ts", "x = `${a}${b}${c}${d}`;\n"}, {"fstrings.py", "f'{a}{b}{c}{d}{e}{f}{g}'\n"},
        {"strings.c", "\"a\"\n"}, {"lines.py", "s = '''\n"}, {"commands.py", "c('{\"op\":\"label\",\"id\":\"a\",\"text\":\"' + a + '\"}')\n"},
    };
    const size_t bytes = (size_t)ARGAND_SCENE_IMPORT_BYTES - 64;
    const double bound = (SANITIZED ? 24.0 : 12.0) * (double)bytes / 1048576.0;
    for (size_t w = 0; w < sizeof worst / sizeof worst[0]; ++w) {
        const size_t step = strlen(worst[w].line), n = bytes / step * step;
        char *text = malloc(n);
        if (!text) return 1;
        for (size_t k = 0; k < n; k += step) memcpy(text + k, worst[w].line, step);
        if (!strcmp(worst[w].name, "lines.py")) memcpy(text, "s = '''", 7), memset(text + 7, '\n', n - 7);
        const ArgandResult r = argand_scene_import(scene, worst[w].name, (ArgandByteView){text, n}, writer);
        free(text);
        printf("  %-12s read: %s; peak so far %.0f MiB\n", worst[w].name, r ? argand_scene_error(scene) : "yes", peak_mib());
        if (r && r != ARGAND_RESULT_INVALID_ARGUMENT) { fprintf(stderr, "%s: result %d\n", worst[w].name, (int)r); ++failures; }
    }
    /* One literal as large as the file, every part of it a format placeholder: each placeholder is a part of a string
     * and counts against the most a file may hold. */
    static const struct { const char *name, *head, *unit, *tail; } formats[] = {
        {"formats.c", "snprintf(b, n, \"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"", "%s", "\\\"}\", v);\n"},
        {"formats.py", "s.command('{{\"op\":\"label\",\"id\":\"a\",\"text\":\"", "{}", "\"}}'.format(a))\n"},
        {"formats.go", "s := fmt.Sprintf(\"{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"", "%s", "\\\"}\", v)\n"},
        {"formats.rs", "s.command(&format!(\"{{\\\"op\\\":\\\"label\\\",\\\"id\\\":\\\"a\\\",\\\"text\\\":\\\"", "{}", "\\\"}}\", a));\n"},
    };
    for (size_t w = 0; w < sizeof formats / sizeof formats[0]; ++w) {
        const size_t head = strlen(formats[w].head), unit = strlen(formats[w].unit), tail = strlen(formats[w].tail);
        const size_t units = (bytes - head - tail) / unit, n = head + units * unit + tail;
        char *text = malloc(n);
        if (!text) return 1;
        memcpy(text, formats[w].head, head);
        for (size_t k = 0; k < units; ++k) memcpy(text + head + k * unit, formats[w].unit, unit);
        memcpy(text + head + units * unit, formats[w].tail, tail);
        const ArgandResult r = argand_scene_import(scene, formats[w].name, (ArgandByteView){text, n}, writer);
        free(text);
        printf("  %-12s read: %s; peak so far %.0f MiB\n", formats[w].name, r ? argand_scene_error(scene) : "yes", peak_mib());
        if (r && r != ARGAND_RESULT_INVALID_ARGUMENT) { fprintf(stderr, "%s: result %d\n", formats[w].name, (int)r); ++failures; }
    }
    printf("peak %.0f MiB for files of %.0f MiB (bound %.0f MiB)\n", peak_mib(), (double)bytes / 1048576.0, bound);
    if (peak_mib() > bound) { fprintf(stderr, "the reader held %.0f MiB, more than %.0f\n", peak_mib(), bound); ++failures; }
    return failures ? 1 : 0;
}

/* Mutated programs, deterministic: the fixtures of each language cut, joined, repeated, and given the pieces of
 * syntax a reader can stumble on, from fixed seeds. Each is read from a buffer of its exact length; the reader
 * must read it or refuse it, write valid JSON, and take under a second (five with the sanitizers). */
static uint64_t fuzz_state;
static uint64_t fuzz_next(void)
{
    fuzz_state ^= fuzz_state << 13;
    fuzz_state ^= fuzz_state >> 7;
    fuzz_state ^= fuzz_state << 17;
    return fuzz_state;
}

static int fuzz(void)
{
    static const char *const marks[] = {
        "\"", "'", "`", "${", "}", "{", "(", ")", "[", "]", "\\", "\\u{", "\\x", "\\0", "\\N{", "r#\"", "\"#", "#", "/*", "*/", "//", "\n",
        "\"\"\"", "'''", "f\"", "f'", "b\"", "r\"", "%s", "{}", "{:?}", "%q", "+", " + ", "printf(", "fmt.Sprintf(", "format!(", "concat!(", ",",
        "\\\n", "?\?/", "/", "\r\n", "{\"op\":\"label\",\"id\":\"a\",\"text\":\"", "\"}", "\\ud800", "\\udc00", "argand-project-base64 begin",
        "argand-project-base64 end", "#include", "\xc3\xa9", "\xe2\x80\xa8", "=", "+=", ":=", "#define x \"y\"", "%(", ".format(", "!r",
    };
    static const char *const languages[][3] = {{"c", "hello.c", "traps.c"}, {"rs", "hello.rs", "traps.rs"}, {"go", "hello.go", "traps.go"},
                                               {"py", "hello.py", "traps.py"}, {"ts", "hello.ts", "traps.ts"}};
    const int rounds = 3000;
    const double limit = SANITIZED ? 5.0 : 1.0;
    enum { CAPACITY = 1 << 17 };
    char *buffer = malloc(CAPACITY);
    if (!buffer) return 1;
    for (int l = 0; l < 5; ++l) {
        size_t sizes[3];
        char *seeds[3], path[600];
        for (int k = 0; k < 2; ++k) {
            snprintf(path, sizeof path, ARGAND_IMPORT_FIXTURES "/%s", languages[l][1 + k]);
            seeds[k] = read_file(path, &sizes[k]);
        }
        snprintf(path, sizeof path, ARGAND_IMPORT_FIXTURES "/export/main.%s", languages[l][0]);
        seeds[2] = read_file(path, &sizes[2]);
        char name[16];
        snprintf(name, sizeof name, "x.%s", languages[l][0]);
        fuzz_state = 88172645463325252ull ^ (uint64_t)(l + 1) * 2654435761u;
        double slowest = 0.0;
        int read = 0, refused = 0;
        for (int round = 0; round < rounds; ++round) {
            const int from = (int)(fuzz_next() % 3);
            size_t n = sizes[from] < CAPACITY ? sizes[from] : CAPACITY;
            memcpy(buffer, seeds[from], n);
            const int changes = 1 + (int)(fuzz_next() % 8);
            for (int c = 0; c < changes; ++c) {
                const int kind = (int)(fuzz_next() % 7);
                if (kind == 0 && n) buffer[fuzz_next() % n] = (char)fuzz_next();
                else if (kind == 1 && n) { const size_t at = fuzz_next() % n; n = at + (n - at) / 2 + fuzz_next() % ((n - at) / 2 + 1); }
                else if (kind == 2) {
                    const char *m = marks[fuzz_next() % (sizeof marks / sizeof marks[0])];
                    const size_t length = strlen(m), at = n ? fuzz_next() % (n + 1) : 0;
                    if (n + length < CAPACITY) { memmove(buffer + at + length, buffer + at, n - at); memcpy(buffer + at, m, length); n += length; }
                } else if (kind == 3 && n) {
                    const size_t at = fuzz_next() % n, length = 1 + fuzz_next() % (n - at < 64 ? n - at : 64);
                    memmove(buffer + at, buffer + at + length, n - at - length);
                    n -= length;
                } else if (kind == 4 && n) {
                    const size_t at = fuzz_next() % n, length = 1 + fuzz_next() % (n - at < 200 ? n - at : 200);
                    const int times = 1 + (int)(fuzz_next() % 20);
                    for (int t = 0; t < times && n + length < CAPACITY; ++t) { memmove(buffer + at + length, buffer + at, n - at); memcpy(buffer + at + length, buffer + at, length); n += length; }
                } else if (kind == 5) {
                    const int other = (int)(fuzz_next() % 3);
                    if (sizes[other]) {
                        const size_t at = fuzz_next() % sizes[other], length = 1 + fuzz_next() % (sizes[other] - at), to = n ? fuzz_next() % (n + 1) : 0;
                        if (n + length < CAPACITY) { memmove(buffer + to + length, buffer + to, n - to); memcpy(buffer + to, seeds[other] + at, length); n += length; }
                    }
                } else if (kind == 6 && n) n = fuzz_next() % n;
            }
            const double start = seconds_now();
            const ArgandResult r = import(name, buffer, n);
            const double took = seconds_now() - start;
            if (took > slowest) slowest = took;
            if (r == ARGAND_RESULT_OK) ++read;
            else if (r == ARGAND_RESULT_INVALID_ARGUMENT) ++refused;
            else { fprintf(stderr, "%s round %d: result %d\n", name, round, (int)r); ++failures; }
        }
        printf("  %s: %d mutated programs, %d read, %d refused, slowest %.3f s\n", name, rounds, read, refused, slowest);
        if (slowest > limit) { fprintf(stderr, "%s: one took %.3f s\n", name, slowest); ++failures; }
        for (int k = 0; k < 3; ++k) free(seeds[k]);
    }
    free(buffer);
    return failures ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene) || argand_json_writer_create(NULL, 0, &writer)) return 1;
    if (argc > 1 && !strcmp(argv[1], "--memory")) return memory_bounds();
    if (argc > 1 && !strcmp(argv[1], "--fuzz")) return fuzz();
    if (argc > 1) {
        for (int i = 1; i < argc; ++i) print(argv[i]);
        return 0;
    }
    exports();
    several_screens();
    by_hand();
    long_ids();
    signal_feeds();
    traps();
    printable_notes();
    private_use();
    deep_nesting();
    ends_anywhere();
    unseen_c();
    faults();
    time_bounds();
    refusals();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else printf("scene_import: ok\n");
    if (json) argand_json_destroy(json);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    return failures ? 1 : 0;
}
