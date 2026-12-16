/* Pages that rules show and hide: each button shows one page and hides the
 * others. Hiding a page that is hidden already, or showing the one that is
 * shown, changes nothing and leaves the rest of the change to happen. */
#include <argand/json.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene pages consumer line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }
static ArgandResult press(const char *button)
{
    char json[96];
    snprintf(json, sizeof json, "{\"op\":\"emit-intent\",\"event\":\"/host/go/%s\"}", button);
    return send(json);
}

/* The rendered rows as text, one a line. */
static const char *drawn(void)
{
    static char text[1024];
    const ArgandFrame *frame;
    size_t n = 0;
    CHECK(argand_scene_render(scene, (ArgandCellSize){32, 4}, &frame) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < 4; y++) {
        for (int32_t x = 0; x < 32; x++) {
            ArgandCellView c;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
            if (c.glyph.count && c.lead.x == x) { memcpy(text + n, c.glyph.data, c.glyph.count); n += c.glyph.count; }
            else text[n++] = ' ';
        }
        text[n++] = '\n';
    }
    text[n] = 0;
    return text;
}

/* Exactly these pages are shown. */
static bool pages(bool one, bool two, bool three)
{
    const char *text = drawn();
    return !!strstr(text, "first") == one && !!strstr(text, "second") == two && !!strstr(text, "third") == three;
}

#define PAGE(id, words) \
    "{\"op\":\"box\",\"id\":\"page-" id "\",\"parent\":\"root\",\"kind\":\"column\"}," \
    "{\"op\":\"label\",\"id\":\"text-" id "\",\"parent\":\"page-" id "\",\"foreground\":\"#ffffff\"," \
    "\"text\":{\"expression\":{\"concat\":[\"" words " \",{\"path\":\"/n\"}]}}}," \
    "{\"op\":\"checkbox\",\"id\":\"box-" id "\",\"parent\":\"page-" id "\",\"label\":\"mark\",\"checked\":false}"
#define RULE(number, button, command) \
    "{\"op\":\"trigger\",\"id\":" number ",\"source\":\"/on\",\"threshold\":0,\"event\":\"/host/go/" button "\",\"commands\":[" command "]}"
#define SHOW(id, words) "{\"op\":\"batch\",\"unless\":\"page-" id "\",\"commands\":[" PAGE(id, words) "]}"
#define HIDE(id) "{\"op\":\"remove\",\"id\":\"page-" id "\"}"

static void fresh(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
}

/* The snapshot as text the caller frees. */
static char *saved(void)
{
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    const ArgandByteView text = argand_json_writer_view(writer);
    char *copy = malloc(text.count + 1);
    CHECK(copy);
    memcpy(copy, text.data, text.count);
    copy[text.count] = 0;
    argand_json_writer_destroy(writer);
    return copy;
}

static bool snapshot_has(const char *word)
{
    char *text = saved();
    const bool found = strstr(text, word) != NULL;
    free(text);
    return found;
}

/* Whether the value /count is this. */
static bool counted(int n)
{
    char text[64];
    snprintf(text, sizeof text, "\"path\":\"/count\",\"type\":\"number\",\"value\":%d,", n);
    return snapshot_has(text);
}

/* Rules that name a part which is hidden, or a place inside a hidden page:
 * each press also counts, so a change that was undone shows. */
static void hidden_parts(void)
{
#define COUNT ",{\"op\":\"batch\",\"commands\":[{\"op\":\"set\",\"path\":\"/count\",\"expression\":{\"add\":[{\"path\":\"/count\"},1]}}]}"
#define TEXT(id, fields) "{\"op\":\"label\",\"id\":\"text-" id "\"," fields "}"
    fresh();
    CHECK(send("[{\"op\":\"define\",\"path\":\"/on\",\"value\":1,\"readonly\":true},{\"op\":\"define\",\"path\":\"/n\",\"value\":\"7\"},"
               "{\"op\":\"define\",\"path\":\"/count\",\"value\":0},{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
               RULE("1", "two", SHOW("2", "second")) "," RULE("2", "none", HIDE("2")) ","
               RULE("3", "say", TEXT("2", "\"text\":\"said\"") COUNT) ","
               RULE("4", "again", TEXT("2", "\"text\":\"third\"") COUNT) ","
               RULE("5", "tick", "{\"op\":\"checkbox\",\"id\":\"box-2\",\"checked\":true}" COUNT) ","
               RULE("6", "focus", "{\"op\":\"focus\",\"id\":\"box-2\"}" COUNT) ","
               RULE("8", "wrong", TEXT("2", "\"paintHook\":{\"callback\":\"rule-hue\",\"params\":{\"chroma\":1}}")) ","
               RULE("7", "inner", "{\"op\":\"batch\",\"unless\":\"text-2\",\"commands\":[{\"op\":\"label\",\"id\":\"text-2\",\"parent\":\"page-2\",\"text\":\"inner\"}]}" COUNT)
               "]") == ARGAND_RESULT_OK);
    CHECK(pages(false, false, false) && counted(0));

    /* A hidden part takes no focus, and the rest of the change happens. */
    CHECK(press("focus") == ARGAND_RESULT_OK && counted(1));
    CHECK(!snapshot_has("\"hidden\""));
    /* A part shown inside a hidden page comes with the page, as the page's
     * own commands write it. */
    CHECK(press("inner") == ARGAND_RESULT_OK && pages(false, false, false) && counted(2));
    CHECK(press("two") == ARGAND_RESULT_OK && pages(false, true, false));
    char written[1024];
    snprintf(written, sizeof written, "%s", drawn());
    CHECK(press("none") == ARGAND_RESULT_OK && pages(false, false, false));

    /* A value set on a hidden part waits for it: the last one of a field
     * counts, and what was not set stays as it was written. */
    CHECK(press("say") == ARGAND_RESULT_OK && press("tick") == ARGAND_RESULT_OK && press("again") == ARGAND_RESULT_OK);
    CHECK(pages(false, false, false) && counted(5) && snapshot_has("\"hidden\""));
    /* It comes back with a snapshot. */
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK && !snapshot_has("\"hidden\""));
    CHECK(argand_scene_restore(scene, argand_json_writer_view(writer)) == ARGAND_RESULT_OK && snapshot_has("\"hidden\""));
    CHECK(press("two") == ARGAND_RESULT_OK && pages(false, false, true) && !snapshot_has("\"hidden\""));
    const char *now = drawn();
    const char *box = strstr(now, "mark"), *was = strstr(written, "mark");
    CHECK(box && was && memcmp(box - 4, was - 4, 4));
    /* Hidden and shown once more, the page is as it was written. */
    CHECK(press("none") == ARGAND_RESULT_OK && press("two") == ARGAND_RESULT_OK && pages(false, true, false));
    CHECK(!strcmp(strstr(drawn(), "second"), strstr(written, "second")));

    /* A program that shows the part gets the kept value too. */
    CHECK(press("none") == ARGAND_RESULT_OK && press("say") == ARGAND_RESULT_OK && send(SHOW("2", "second")) == ARGAND_RESULT_OK);
    CHECK(strstr(drawn(), "said") && pages(false, false, false));
    /* A program that names what the scene does not have is told so. */
    CHECK(press("none") == ARGAND_RESULT_OK);
    CHECK(send(TEXT("2", "\"text\":\"said\"")) != ARGAND_RESULT_OK && send("{\"op\":\"focus\",\"id\":\"box-2\"}") != ARGAND_RESULT_OK);
    CHECK(send("{\"op\":\"label\",\"id\":\"text-2\",\"parent\":\"page-2\",\"text\":\"x\"}") != ARGAND_RESULT_OK);
    CHECK(!snapshot_has("\"hidden\""));
    /* A value the part refuses once it is made: the press that shows the page
     * says so, and the next one shows the page without it. */
    CHECK(press("wrong") == ARGAND_RESULT_OK && pages(false, false, false) && snapshot_has("\"hidden\""));
    char *held = saved();
    CHECK(press("two") != ARGAND_RESULT_OK && !strncmp(argand_scene_error(scene), "element text-2:", 15));
    char *after = saved();
    CHECK(!strcmp(held, after));
    free(held);
    free(after);
    CHECK(press("two") == ARGAND_RESULT_OK && pages(false, true, false));
    CHECK(press("wrong") != ARGAND_RESULT_OK && pages(false, true, false));
    /* A snapshot that names such a value wrongly is refused. */
    const ArgandByteView kept = argand_json_writer_view(writer);
    char *copy = malloc(kept.count + 1);
    CHECK(copy);
    memcpy(copy, kept.data, kept.count);
    copy[kept.count] = 0;
    char *op = strstr(copy, "\"hidden\"");
    CHECK(op && (op = strstr(op, "\"label\"")));
    memcpy(op, "\"reset\"", 7);
    CHECK(argand_scene_restore(scene, (ArgandByteView){copy, kept.count}) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "$.hidden"));
    free(copy);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    scene = NULL;
}

/* A page whose own commands do not bring the part: a rule that showed the
 * part while the page was hidden has shown it once the page is there. */
static void waiting_parts(void)
{
#define NOTE "{\"op\":\"batch\",\"unless\":\"note\",\"commands\":[" \
    "{\"op\":\"box\",\"id\":\"note\",\"parent\":\"page-1\",\"kind\":\"column\"}," \
    "{\"op\":\"label\",\"id\":\"line\",\"parent\":\"note\",\"text\":\"written\",\"foreground\":\"#ffffff\"}]}"
    fresh();
    CHECK(send("[{\"op\":\"define\",\"path\":\"/on\",\"value\":1,\"readonly\":true},{\"op\":\"define\",\"path\":\"/n\",\"value\":\"7\"},"
               "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
               RULE("1", "page", SHOW("1", "first")) "," RULE("2", "none", HIDE("1")) "," RULE("3", "note", NOTE) ","
               RULE("4", "hide", "{\"op\":\"remove\",\"id\":\"note\"}") ","
               RULE("5", "set", "{\"op\":\"label\",\"id\":\"line\",\"text\":\"changed\"}") ","
               RULE("6", "lost", "{\"op\":\"label\",\"id\":\"odd\",\"parent\":\"page-1\",\"no-such-field\":1}") ","
               RULE("7", "odd", "{\"op\":\"label\",\"id\":\"odd\",\"parent\":\"page-1\",\"text\":\"odd\",\"paintHook\":{\"callback\":\"rule-hue\",\"params\":{\"chroma\":1}}}")
               "]") == ARGAND_RESULT_OK);
    /* Not shown, it does not come; shown, it comes after what the page brings. */
    CHECK(press("page") == ARGAND_RESULT_OK && pages(true, false, false) && !strstr(drawn(), "written"));
    CHECK(press("none") == ARGAND_RESULT_OK && press("note") == ARGAND_RESULT_OK && press("note") == ARGAND_RESULT_OK);
    CHECK(!strstr(drawn(), "written") && press("page") == ARGAND_RESULT_OK);
    const char *text = drawn();
    CHECK(strstr(text, "written") && strstr(text, "first") < strstr(text, "written") && strstr(text, "mark") < strstr(text, "written"));
    CHECK(!snapshot_has("\"hidden\""));
    /* Hidden with its page, it is not shown with it again. */
    CHECK(press("none") == ARGAND_RESULT_OK && press("page") == ARGAND_RESULT_OK && !strstr(drawn(), "written"));
    /* Shown and hidden while the page is hidden, it is hidden. */
    CHECK(press("none") == ARGAND_RESULT_OK && press("note") == ARGAND_RESULT_OK && snapshot_has("\"hidden\""));
    CHECK(press("hide") == ARGAND_RESULT_OK && !snapshot_has("\"hidden\""));
    CHECK(press("page") == ARGAND_RESULT_OK && pages(true, false, false) && !strstr(drawn(), "written"));
    /* What is set on it counts, set before it was shown or after. */
    for (int before = 0; before < 2; before++) {
        CHECK(press("none") == ARGAND_RESULT_OK && press(before ? "set" : "note") == ARGAND_RESULT_OK && press(before ? "note" : "set") == ARGAND_RESULT_OK);
        char *text_saved = saved();
        CHECK(send("{\"op\":\"reset\"}") == ARGAND_RESULT_OK);
        CHECK(argand_scene_restore(scene, (ArgandByteView){text_saved, strlen(text_saved)}) == ARGAND_RESULT_OK);
        free(text_saved);
        /* A program may be the one that shows the page. */
        CHECK((before ? press("page") : send(SHOW("1", "first"))) == ARGAND_RESULT_OK);
        CHECK(strstr(drawn(), "changed") && !strstr(drawn(), "written"));
    }
    /* A field the part does not have is refused at once. */
    CHECK(press("none") == ARGAND_RESULT_OK && press("lost") != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "Unknown field"));
    /* One it refuses when it is made is told once, by the press that shows
     * the page, and left out from then on. */
    CHECK(press("odd") == ARGAND_RESULT_OK && press("page") != ARGAND_RESULT_OK && !strncmp(argand_scene_error(scene), "element odd:", 12));
    CHECK(pages(false, false, false) && press("page") == ARGAND_RESULT_OK && pages(true, false, false) && !snapshot_has("\"hidden\""));
    argand_scene_destroy(scene);
    scene = NULL;
}

int main(void)
{
    hidden_parts();
    waiting_parts();
    fresh();
    CHECK(send("[{\"op\":\"define\",\"path\":\"/on\",\"value\":1,\"readonly\":true},{\"op\":\"define\",\"path\":\"/n\",\"value\":\"7\"},"
               "{\"op\":\"define\",\"path\":\"/after\",\"value\":0},"
               "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}," PAGE("1", "first") ","
               RULE("1", "one", HIDE("2")) "," RULE("2", "one", SHOW("1", "first")) "," RULE("3", "one", HIDE("3")) ","
               RULE("4", "two", HIDE("1")) "," RULE("5", "two", SHOW("2", "second")) "," RULE("6", "two", HIDE("3")) ","
               /* One rule may do it all. */
               RULE("7", "three", HIDE("1") "," HIDE("2") "," SHOW("3", "third") ",{\"op\":\"set\",\"path\":\"/after\",\"value\":1}") "]") ==
          ARGAND_RESULT_OK);
    CHECK(pages(true, false, false));

    /* Page three was never shown: hiding it is no change, and the rest happens. */
    CHECK(press("two") == ARGAND_RESULT_OK);
    CHECK(pages(false, true, false) && strstr(drawn(), "second 7"));
    CHECK(press("three") == ARGAND_RESULT_OK);
    CHECK(pages(false, false, true));
    CHECK(press("one") == ARGAND_RESULT_OK && pages(true, false, false));

    /* Showing the page that is shown leaves what a person did there. */
    CHECK(send("{\"op\":\"checkbox\",\"id\":\"box-1\",\"checked\":true}") == ARGAND_RESULT_OK);
    char before[1024];
    snprintf(before, sizeof before, "%s", drawn());
    CHECK(press("one") == ARGAND_RESULT_OK && press("one") == ARGAND_RESULT_OK);
    CHECK(!strcmp(before, drawn()));
    /* Once hidden and shown again it starts as it was written. */
    CHECK(press("two") == ARGAND_RESULT_OK && press("one") == ARGAND_RESULT_OK && pages(true, false, false) && strcmp(before, drawn()));

    /* The rules come back with a snapshot. */
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    CHECK(argand_scene_restore(scene, argand_json_writer_view(writer)) == ARGAND_RESULT_OK);
    argand_json_writer_destroy(writer);
    CHECK(press("two") == ARGAND_RESULT_OK && press("two") == ARGAND_RESULT_OK && pages(false, true, false));

    /* A host that names an element the scene does not have is still told so. */
    CHECK(send("{\"op\":\"remove\",\"id\":\"page-3\"}") != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "Unknown element"));
    CHECK(send("{\"op\":\"batch\",\"commands\":[{\"op\":\"remove\",\"id\":\"page-3\"}]}") != ARGAND_RESULT_OK);
    CHECK(send(SHOW("2", "other")) == ARGAND_RESULT_OK && strstr(drawn(), "second 7"));
    CHECK(send(SHOW("3", "third")) == ARGAND_RESULT_OK && pages(false, true, true));
    CHECK(send("{\"op\":\"batch\",\"unless\":4,\"commands\":[]}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
    puts("scene pages: hiding a hidden page and showing a shown one change nothing; a hidden part keeps what a rule sets");
    return 0;
}
