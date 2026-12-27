/* What stays when a document is taken again (examples/scene-json/carry.h). scene_carry DOCUMENT... also goes through
 * whole documents: with a file that says the same, everything stays as it was. */
#include "carry.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene carry line %d%s%s: %s\n", __LINE__, about[0] ? ", " : "", about, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const char *about = "";
static const ArgandCellSize screen = {60, 16};

/* A scene with its document played to a moment. */
typedef struct Session { SceneDocument document; ArgandScene *scene; ScenePlay play; } Session;

static void refused(void *user, uint32_t step, ArgandResult result, const char *why)
{
    (void)user;
    (void)step;
    if (result) fprintf(stderr, "%s: %s\n", about, why);
    CHECK(!result);
}

static Session begin(ArgandByteView text, double to, int pieces)
{
    Session s;
    SceneFault fault;
    char why[256];
    CHECK(scene_document_parse(text, &s.document, &fault));
    CHECK(scene_open(&(SceneSetup){0}, &s.scene, why, sizeof why));
    scene_play_begin(&s.play, &s.document, s.scene, screen);
    for (int i = 1; i <= pieces; i++) {
        const double now = to * i / pieces;
        const ArgandFrame *frame;
        CHECK(!scene_play_to(&s.play, now, refused, NULL, why, sizeof why) && !argand_scene_render(s.scene, screen, &frame));
    }
    return s;
}
static Session session(const char *text, double to) { return begin((ArgandByteView){text, strlen(text)}, to, 7); }
static void end(Session *s) { argand_scene_destroy(s->scene); scene_document_free(&s->document); }

/* Steps of a person. */
static void hand(ArgandScene *scene, const char *steps)
{
    ArgandJson *json;
    uint32_t held = 0;
    char why[SCENE_WHY_BYTES];
    CHECK(!argand_json_parse(NULL, (ArgandByteView){steps, strlen(steps)}, NULL, &json, NULL));
    for (uint32_t step = argand_json_first(json, 0); step != ARGAND_JSON_NONE; step = argand_json_after(json, 0, step)) {
        if (scene_step(scene, screen, json, step, &held, why, sizeof why)) fprintf(stderr, "%s\n", why);
        CHECK(!why[0]);
    }
    argand_json_destroy(json);
}

static char *snapshot(ArgandScene *scene)
{
    ArgandJsonWriter *w;
    const ArgandFrame *frame;
    CHECK(!argand_json_writer_create(NULL, 0, &w) && !argand_scene_render(scene, screen, &frame) && !argand_scene_snapshot(scene, w));
    const ArgandByteView view = argand_json_writer_view(w);
    char *out = malloc(view.count + 1);
    CHECK(out);
    memcpy(out, view.data, view.count);
    out[view.count] = 0;
    argand_json_writer_destroy(w);
    return out;
}

static bool sees(ArgandScene *scene, const char *text)
{
    const ArgandFrame *frame;
    bool found = false;
    CHECK(!argand_scene_render(scene, screen, &frame));
    for (int32_t y = 0; y < (int32_t)screen.rows && !found; y++) {
        char row[1024];
        size_t n = 0;
        for (int32_t x = 0; x < (int32_t)screen.columns; x++) {
            ArgandCellView cell;
            CHECK(!argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
            if (!cell.glyph.count) row[n++] = ' ';
            else if (cell.lead.x == x) { memcpy(row + n, cell.glyph.data, cell.glyph.count); n += cell.glyph.count; }
        }
        row[n] = 0;
        found = strstr(row, text) != NULL;
    }
    return found;
}

static double value_of(ArgandScene *scene, const char *path)
{
    ArgandJsonWriter *w;
    ArgandJson *json;
    CHECK(!argand_json_writer_create(NULL, 0, &w) && !argand_scene_info(scene, w) && !argand_json_parse(NULL, argand_json_writer_view(w), NULL, &json, NULL));
    const uint32_t at = argand_json_field(json, argand_json_field(json, 0, "values"), path);
    CHECK(at != ARGAND_JSON_NONE);
    const double value = argand_json_token(json, at)->number;
    argand_json_destroy(json);
    argand_json_writer_destroy(w);
    return value;
}

/* The person does something in the old document, and the file changes. What comes of it: the scene to go on with. */
typedef struct Taken { Session old, plain, now; SceneCarried how; ArgandScene *scene; char why[SCENE_WHY_BYTES]; } Taken;

static bool anew;
static Taken take(const char *before, const char *steps, const char *after)
{
    Taken t = {.old = session(before, 2000000), .plain = begin((ArgandByteView){before, strlen(before)}, 2000000, 1), .now = begin((ArgandByteView){after, strlen(after)}, 2000000, 1)};
    hand(t.old.scene, steps);
    char *untouched = snapshot(t.now.scene);
    t.how = scene_carry(t.old.scene, t.plain.scene, t.now.scene, screen, anew, t.why, sizeof t.why);
    t.scene = t.how == SCENE_CARRIED_SAME ? t.old.scene : t.now.scene;
    if (t.how != SCENE_CARRIED_MERGED) {
        char *still = snapshot(t.now.scene);
        CHECK(!strcmp(untouched, still));
        free(still);
    }
    CHECK(!t.why[0] == (t.how != SCENE_CARRIED_REFUSED) && argand_scene_time(t.scene) == 2000000);
    free(untouched);
    return t;
}
static void drop(Taken *t) { end(&t->old); end(&t->plain); end(&t->now); }

#define WHITE ", \"foreground\": \"#ffffff\""
#define PAGE "[{\"op\": \"box\", \"id\": \"page\", \"kind\": \"column\", \"item\": {\"growColumns\": true}},"
#define FORM(title, status, more) "[{\"op\": \"define\", \"path\": \"/count\", \"value\": 0}, {\"op\": \"define\", \"path\": \"/level\", \"value\": 1}, " PAGE \
    " {\"op\": \"label\", \"id\": \"title\", \"parent\": \"page\", \"text\": \"" title "\"" WHITE "}," \
    " {\"op\": \"editor\", \"id\": \"name\", \"parent\": \"page\", \"lines\": \"single-line\"}," \
    " {\"op\": \"checkbox\", \"id\": \"loud\", \"parent\": \"page\", \"label\": \"Loud\"}," \
    " {\"op\": \"button\", \"id\": \"save\", \"parent\": \"page\", \"label\": \"Save\"}," \
    " {\"op\": \"label\", \"id\": \"status\", \"parent\": \"page\", \"text\": \"" status "\"" WHITE "}]" more "]"
#define ON_SAVE(id, text) ", {\"op\": \"trigger\", \"id\": " id ", \"event\": \"/element/save/activated\", \"source\": \"/count\", \"threshold\": -1," \
    " \"target\": \"/count\", \"action\": \"increment\", \"value\": 1, \"commands\": [{\"op\": \"label\", \"id\": \"status\", \"text\": \"" text "\"}]}"
#define TYPES "{\"op\": \"focus\", \"id\": \"name\"}, {\"text\": \"Ada\"}"

static void a_form(void)
{
    /* The title changes. What was typed, ticked, pressed and what the press did stay, and so does the focus. */
    Taken t = take(FORM("Settings", "not saved", ON_SAVE("1", "Saved")), "[{\"click\": [1, 2]}, {\"click\": [1, 3]}, {\"click\": [1, 3]}, " TYPES "]",
                   FORM("Options", "not saved", ON_SAVE("1", "Saved")));
    CHECK(t.how == SCENE_CARRIED_MERGED);
    CHECK(sees(t.scene, "Options") && !sees(t.scene, "Settings") && sees(t.scene, "Ada") && sees(t.scene, "Saved") && value_of(t.scene, "/count") == 2);
    hand(t.scene, "[{\"text\": \"!\"}, {\"click\": [1, 3]}]");      /* and the scene goes on */
    CHECK(sees(t.scene, "Ada!") && value_of(t.scene, "/count") == 3);
    drop(&t);
    /* The file changes what the person changed: the file wins, and only there. */
    t = take(FORM("Settings", "not saved", ON_SAVE("1", "Saved")), "[{\"click\": [1, 3]}, " TYPES "]", FORM("Settings", "nothing to save", ON_SAVE("1", "Saved")));
    CHECK(t.how == SCENE_CARRIED_MERGED && sees(t.scene, "nothing to save") && !sees(t.scene, "Saved") && sees(t.scene, "Ada") && value_of(t.scene, "/count") == 1);
    drop(&t);
    /* The rule changes after three presses: nothing fires for them again, the next press runs the new rule. */
    t = take(FORM("Settings", "not saved", ON_SAVE("1", "Saved")), "[{\"click\": [1, 3]}, {\"click\": [1, 3]}, {\"click\": [1, 3]}]", FORM("Settings", "not saved", ON_SAVE("1", "Kept")));
    CHECK(t.how == SCENE_CARRIED_MERGED && value_of(t.scene, "/count") == 3 && sees(t.scene, "Saved"));
    CHECK(!argand_scene_advance(t.scene, 3000000, ARGAND_MOTION_FULL) && value_of(t.scene, "/count") == 3 && !sees(t.scene, "Kept"));
    hand(t.scene, "[{\"click\": [1, 3]}]");
    CHECK(value_of(t.scene, "/count") == 4 && sees(t.scene, "Kept"));
    drop(&t);
    /* Nobody touched it, and the same file with other spaces. */
    t = take(FORM("Settings", "not saved", ""), "[]", FORM("Options", "not saved", ""));
    CHECK(t.how == SCENE_CARRIED_NOTHING && sees(t.scene, "Options"));
    drop(&t);
    t = take(FORM("Settings", "not saved", ON_SAVE("1", "Saved")), "[{\"click\": [1, 3]}, " TYPES "]", "\n  " FORM("Settings", "not saved", ON_SAVE("1", "Saved")) "\n");
    CHECK(t.how == SCENE_CARRIED_SAME && sees(t.scene, "Ada") && value_of(t.scene, "/count") == 1);
    drop(&t);
    /* The same file, and something else about the scene is new: the new one has to take what is theirs. */
    anew = true;
    t = take(FORM("Settings", "not saved", ON_SAVE("1", "Saved")), "[{\"click\": [1, 3]}, " TYPES "]", FORM("Settings", "not saved", ON_SAVE("1", "Saved")));
    CHECK(t.how == SCENE_CARRIED_MERGED && t.scene == t.now.scene && sees(t.scene, "Ada") && sees(t.scene, "Saved") && value_of(t.scene, "/count") == 1);
    drop(&t);
    t = take(FORM("Settings", "not saved", ""), "[]", FORM("Settings", "not saved", ""));
    CHECK(t.how == SCENE_CARRIED_NOTHING && t.scene == t.now.scene);
    drop(&t);
    anew = false;
    /* A part of another kind has nothing of the old one, and one that is gone takes what was typed with it. */
    t = take(FORM("Settings", "not saved", ""), "[" TYPES "]", "[" PAGE " {\"op\": \"label\", \"id\": \"name\", \"parent\": \"page\", \"text\": \"no field\"" WHITE "}]]");
    CHECK(sees(t.scene, "no field") && !sees(t.scene, "Ada"));
    drop(&t);
}

/* A rule that counts when a value passes a mark does not count the same passing twice. */
static void a_counting_rule(void)
{
#define ALARM(title) FORM(title, "calm", ", {\"op\": \"define\", \"path\": \"/alarms\", \"value\": 0}, {\"op\": \"trigger\", \"id\": 4, \"source\": \"/level\", \"threshold\": 3," \
    " \"target\": \"/alarms\", \"action\": \"increment\", \"value\": 1}")
    Taken t = take(ALARM("Pump"), "[{\"op\": \"set\", \"path\": \"/level\", \"value\": 5}]", ALARM("Pumps"));
    CHECK(t.how == SCENE_CARRIED_MERGED && value_of(t.scene, "/level") == 5 && value_of(t.scene, "/alarms") == 1);
    CHECK(!argand_scene_advance(t.scene, 4000000, ARGAND_MOTION_FULL) && value_of(t.scene, "/alarms") == 1);
    hand(t.scene, "[{\"op\": \"set\", \"path\": \"/level\", \"value\": 1}, {\"op\": \"set\", \"path\": \"/level\", \"value\": 6}]");
    CHECK(value_of(t.scene, "/alarms") == 2);
    drop(&t);
}

/* A field that is a formula follows the new formula over the kept value, although both files said zero at first. */
static void a_formula(void)
{
#define GAUGE(factor) "[{\"op\": \"define\", \"path\": \"/level\", \"value\": 0}, {\"op\": \"checkbox\", \"id\": \"high\", \"label\": \"High\"," \
    " \"checked\": {\"expression\": {\"greaterThan\": [{\"path\": \"/level\"}, " factor "]}}}]"
    Taken t = take(GAUGE("2"), "[{\"op\": \"set\", \"path\": \"/level\", \"value\": 5}]", GAUGE("9"));
    CHECK(t.how == SCENE_CARRIED_MERGED && value_of(t.scene, "/level") == 5 && sees(t.old.scene, "[x] High") && sees(t.scene, "[ ] High"));
    drop(&t);
    t = take(GAUGE("9"), "[{\"op\": \"set\", \"path\": \"/level\", \"value\": 5}]", GAUGE("2"));
    CHECK(sees(t.scene, "[x] High"));
    drop(&t);
}

/* Two pages that a press switches: the file changes the head, and the page stays open. */
static void pages(void)
{
#define PAGES(head, second) "[" PAGE " {\"op\": \"label\", \"id\": \"head\", \"parent\": \"page\", \"text\": \"" head "\"" WHITE "}," \
    " {\"op\": \"button\", \"id\": \"next\", \"parent\": \"page\", \"label\": \"Next\"}," \
    " {\"op\": \"box\", \"id\": \"one\", \"parent\": \"page\", \"kind\": \"column\"}, {\"op\": \"label\", \"id\": \"first\", \"parent\": \"one\", \"text\": \"the first page\"" WHITE "}]," \
    " {\"op\": \"define\", \"path\": \"/page\", \"value\": 1}," \
    " {\"op\": \"trigger\", \"id\": 1, \"event\": \"/element/next/activated\", \"source\": \"/page\", \"threshold\": 0, \"target\": \"/page\", \"value\": 2, \"commands\": [" \
    "  {\"op\": \"remove\", \"id\": \"one\"}, {\"op\": \"batch\", \"unless\": \"two\", \"commands\": [{\"op\": \"box\", \"id\": \"two\", \"parent\": \"page\", \"kind\": \"column\"}," \
    "  {\"op\": \"label\", \"id\": \"second\", \"parent\": \"two\", \"text\": \"" second "\"" WHITE "}]}, {\"op\": \"label\", \"id\": \"first\", \"text\": \"seen before\"}]}]"
    Taken t = take(PAGES("Guide", "the second page"), "[{\"click\": [1, 1]}]", PAGES("Handbook", "the second page"));
    if (t.why[0]) fprintf(stderr, "%s\n", t.why);
    CHECK(t.how == SCENE_CARRIED_MERGED && sees(t.scene, "Handbook") && sees(t.scene, "the second page") && !sees(t.scene, "the first page") && value_of(t.scene, "/page") == 2);
    CHECK(!argand_scene_advance(t.scene, 3000000, ARGAND_MOTION_FULL) && sees(t.scene, "the second page"));
    hand(t.scene, "[{\"click\": [1, 1]}]");
    CHECK(sees(t.scene, "the second page"));
    drop(&t);
    /* What a press made keeps what it was made with, until the next press makes it again. */
    t = take(PAGES("Guide", "the second page"), "[{\"click\": [1, 1]}]", PAGES("Guide", "page two"));
    CHECK(t.how == SCENE_CARRIED_MERGED && sees(t.scene, "the second page"));
    drop(&t);
    /* The file adds a part to the page that was closed: the part is gone with it, and nothing is refused. */
    t = take(PAGES("Guide", "the second page"), "[{\"click\": [1, 1]}]",
             "[" PAGE " {\"op\": \"label\", \"id\": \"head\", \"parent\": \"page\", \"text\": \"Guide\"" WHITE "}, {\"op\": \"button\", \"id\": \"next\", \"parent\": \"page\", \"label\": \"Next\"},"
             " {\"op\": \"box\", \"id\": \"one\", \"parent\": \"page\", \"kind\": \"column\"}, {\"op\": \"label\", \"id\": \"first\", \"parent\": \"one\", \"text\": \"the first page\"" WHITE "},"
             " {\"op\": \"label\", \"id\": \"note\", \"parent\": \"one\", \"text\": \"a new note\"" WHITE "}], {\"op\": \"define\", \"path\": \"/page\", \"value\": 1}]");
    if (t.why[0]) fprintf(stderr, "%s\n", t.why);
    CHECK(t.how == SCENE_CARRIED_MERGED && sees(t.scene, "the second page") && !sees(t.scene, "a new note"));
    drop(&t);
}

/* A command that is due later: taken back by hand it stays away, and the file's change of it counts. */
static void later(void)
{
#define LATER(head, at) FORM(head, "early", ", {\"op\": \"schedule\", \"id\": 5, \"atUs\": " at ", \"command\": {\"op\": \"label\", \"id\": \"status\", \"text\": \"late\"}}")
    Taken t = take(LATER("Clock", "5000000"), "[{\"op\": \"cancel-schedule\", \"id\": 5}]", LATER("Watch", "5000000"));
    CHECK(t.how == SCENE_CARRIED_MERGED && !argand_scene_advance(t.scene, 6000000, ARGAND_MOTION_FULL) && sees(t.scene, "early") && sees(t.scene, "Watch"));
    drop(&t);
    t = take(LATER("Clock", "5000000"), "[" TYPES "]", LATER("Clock", "7000000"));
    CHECK(t.how == SCENE_CARRIED_MERGED && !argand_scene_advance(t.scene, 6000000, ARGAND_MOTION_FULL) && sees(t.scene, "early"));
    CHECK(!argand_scene_advance(t.scene, 7000000, ARGAND_MOTION_FULL) && sees(t.scene, "late") && sees(t.scene, "Ada"));
    drop(&t);
    t = take(LATER("Clock", "5000000"), "[{\"op\": \"schedule\", \"id\": 6, \"atUs\": 3000000, \"command\": {\"op\": \"label\", \"id\": \"title\", \"text\": \"by hand\"}}]", LATER("Clock", "7000000"));
    CHECK(t.how == SCENE_CARRIED_MERGED && !argand_scene_advance(t.scene, 3000000, ARGAND_MOTION_FULL) && sees(t.scene, "by hand"));
    drop(&t);
}

/* A color a style rule puts on while the pointer is above does not stick. */
static void styles(void)
{
#define HOVER(head) FORM(head, "calm", ", {\"op\": \"label\", \"id\": \"title\", \"hitTestable\": true}, {\"op\": \"style-rule\", \"id\": 1, \"selector\": {\"op\": \"label\", \"id\": \"title\", \"states\": {\"hovered\": true}}, \"style\": {\"foreground\": \"#ff0000\"}}")
    Taken t = take(HOVER("Pump"), "[" TYPES ", {\"move\": [1, 0]}]", HOVER("Pumps"));
    const ArgandFrame *frame;
    ArgandCellView cell;
    CHECK(!argand_scene_render(t.old.scene, screen, &frame) && !argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell) && cell.style.foreground.green == 0);
    CHECK(t.how == SCENE_CARRIED_MERGED && !argand_scene_render(t.scene, screen, &frame) && !argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell) && cell.style.foreground.green == 255);
    drop(&t);
}

/* What does not fit is said, and the new document stands without it. */
static void refusals(void)
{
    /* By hand a box became the parent of a part, and the file makes that box a label. */
    Taken t = take("[" PAGE " {\"op\": \"box\", \"id\": \"inner\", \"parent\": \"page\"}]]", "[{\"op\": \"label\", \"id\": \"extra\", \"parent\": \"inner\", \"text\": \"by hand\"" WHITE "}]",
                   "[" PAGE " {\"op\": \"label\", \"id\": \"inner\", \"parent\": \"page\", \"text\": \"a label now\"" WHITE "}]]");
    CHECK(t.how == SCENE_CARRIED_REFUSED && strstr(t.why, "does not fit the changed file: ") && sees(t.scene, "a label now") && !sees(t.scene, "by hand"));
    drop(&t);
    ArgandJsonWriter *w;
    bool any = true;
    CHECK(!argand_json_writer_create(NULL, 0, &w));
    Session s = session(FORM("Settings", "not saved", ""), 1000);
    char *good = snapshot(s.scene);
    static const char *const none[] = {"", "{}", "[]", "5", "{\"format\": \"argand-scene-snapshot\"}", "{\"format\": \"argand-scene-snapshot\", \"live\": {}, \"values\": 5}"};
    for (size_t i = 0; i < sizeof none / sizeof *none; i++)
        for (int k = 0; k < 3; k++) {
            ArgandByteView texts[3];
            for (int n = 0; n < 3; n++) texts[n] = n == k ? (ArgandByteView){none[i], strlen(none[i])} : (ArgandByteView){good, strlen(good)};
            CHECK(scene_merge(texts[0], texts[1], texts[2], w, &any) && !any);
        }
    free(good);
    end(&s);
    argand_json_writer_destroy(w);
}

/* Every cell of the picture. */
static char *picture(ArgandScene *scene)
{
    const ArgandFrame *frame;
    char *out = calloc((size_t)screen.columns * screen.rows, 32);
    CHECK(out && !argand_scene_render(scene, screen, &frame));
    for (uint32_t i = 0; i < screen.columns * screen.rows; i++) {
        ArgandCellView cell;
        CHECK(!argand_frame_cell(frame, (ArgandCellPoint){(int32_t)(i % screen.columns), (int32_t)(i / screen.columns)}, &cell));
        memcpy(out + i * 32, cell.glyph.data ? cell.glyph.data : "", cell.glyph.count < 16 ? cell.glyph.count : 16);
        memcpy(out + i * 32 + 16, &cell.style.foreground, 4);
        memcpy(out + i * 32 + 20, &cell.style.background, 4);
    }
    return out;
}

/* Parts that keep to themselves what they were moved to: no snapshot tells it (docs/areas/scene-tests.md). An open select
 * is one of them. */
static bool keeps_to_itself(const char *document)
{
    static const char *const parts[] = {"\"choice\"", "\"slider\"", "\"tabs\"", "\"split\"", "\"accordion\"", "\"viewport\"", "\"menu\"", "\"popover\"", "\"palette-command\"", "\"color-picker\""};
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) if (strstr(document, parts[i])) return true;
    return false;
}

/* Whole documents, with presses and typing all over them. */
static void documents(int count, char **paths)
{
    static const char hands[] = "[{\"key\": \"tab\"}, {\"text\": \"ab\"}, {\"click\": [1, 0]}, {\"click\": [2, 2]}, {\"click\": [3, 1]}, {\"click\": [20, 6]}, {\"key\": \"down\"}, {\"text\": \"c\"}, {\"op\": \"wheel\", \"x\": 5, \"y\": 5, \"dy\": 2}, {\"click\": [40, 10]}, {\"key\": \"tab\"}, {\"key\": \"enter\"}]";
    int touched = 0, seen = 0;
    for (int i = 0; i < count; i++) {
        about = paths[i];
        size_t length;
        char *text = scene_file_read(paths[i], &length);
        CHECK(text);
        const ArgandByteView view = {text, length};
        Session old = begin(view, 1500000, 90), plain = begin(view, 1500000, 1), into = begin(view, 0, 1);
        hand(old.scene, hands);
        char *a = snapshot(old.scene), *b = snapshot(plain.scene);
        const ArgandByteView o = {a, strlen(a)}, p = {b, strlen(b)};
        ArgandJsonWriter *w;
        bool any;
        CHECK(!argand_json_writer_create(NULL, 0, &w));
        /* Nobody touched it: what is taken is the new document, to the byte. */
        CHECK(!scene_merge(p, p, o, w, &any) && !any && argand_json_writer_view(w).count == o.count && !memcmp(argand_json_writer_view(w).data, a, o.count));
        /* The file says the same: what is taken is the old scene, to the byte of its next snapshot. */
        CHECK(!scene_merge(o, p, p, w, &any));
        if (any) {
            touched++;
            if (argand_scene_restore(into.scene, argand_json_writer_view(w))) fprintf(stderr, "%s: %s\n", about, argand_scene_error(into.scene));
            CHECK(!argand_scene_error(into.scene)[0]);
            char *c = snapshot(into.scene);
            if (strcmp(a, c)) {
                size_t at = 0;
                while (a[at] == c[at]) at++;
                fprintf(stderr, "%s\n  %.200s\n  %.200s\n", about, a + (at > 60 ? at - 60 : 0), c + (at > 60 ? at - 60 : 0));
            }
            CHECK(!strcmp(a, c));
            free(c);
            char *before = picture(old.scene), *after = picture(into.scene);
            if (!keeps_to_itself(a)) {
                seen++;
                CHECK(!memcmp(before, after, (size_t)screen.columns * screen.rows * 32));      /* and nothing is seen of it */
            }
            free(before);
            free(after);
        }
        argand_json_writer_destroy(w);
        free(a);
        free(b);
        free(text);
        end(&old);
        end(&plain);
        end(&into);
    }
    about = "";
    if (count) printf("%d documents, %d of them changed by hand\n", count, touched);
    CHECK(!count || (touched >= 8 && seen >= 4));     /* most documents only show something */
}

int main(int argc, char **argv)
{
    a_form();
    a_counting_rule();
    a_formula();
    pages();
    later();
    styles();
    refusals();
    documents(argc - 1, argv + 1);
    return 0;
}
