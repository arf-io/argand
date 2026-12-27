/* A test is a JSON file: {"scene": "settings.json", "size": [80, 24], "steps": [...]}. Its steps are those of a document
 * (scene_step), with time that goes on by "wait", places given by an element's id, and things to expect. Beside it the
 * scene's own document plays along, as it does in front of a person. */
#include "check.h"
#include "screen.h"

#include <argand/text.h>

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct Text { char *data; size_t length; const char *name; } Text;

typedef struct Run {
    const SceneCheck *check;
    SceneChecked *result;
    Text test, scene_text;
    SceneDocument document;     /* the scene's */
    ArgandJson *json;           /* the test's */
    ArgandScene *scene;
    ScenePlay play;
    ArgandCellSize size;
    double now;                 /* microseconds */
    uint32_t held, step;        /* the step it is at */
    const char *folder;         /* of the test file, with its slash */
    int kept;
    bool failed;
} Run;

static void say(const Run *run, const char *format, ...)
{
    if (!run->check->out) return;
    va_list arguments;
    va_start(arguments, format);
    vfprintf(run->check->out, format, arguments);
    va_end(arguments);
}

static void explain(SceneChecked *result, const Text *text, size_t offset, const char *why)
{
    uint32_t line, column;
    screen_place(text->data, text->length, offset, &line, &column);
    if (snprintf(result->why, sizeof result->why, "%s:%u:%u: %s", text->name, line, column, why) < 0) result->why[0] = 0;
}

/* Something does not hold: said once, and the test ends. */
static void fail(Run *run, const char *format, ...)
{
    if (run->failed) return;
    char why[SCENE_WHY_BYTES];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(why, sizeof why, format, arguments);
    va_end(arguments);
    run->failed = true;
    explain(run->result, &run->test, argand_json_token(run->json, run->step)->start, why);
}

static const ArgandFrame *look(Run *run)
{
    const ArgandFrame *frame = NULL;
    if (argand_scene_render(run->scene, run->size, &frame) || !frame) { fail(run, "the scene cannot be drawn: %s", argand_scene_error(run->scene)); return NULL; }
    return frame;
}

/* ---- time ---- */

static void scene_step_done(void *user, uint32_t step, ArgandResult result, const char *why)
{
    Run *run = user;
    if (run->failed || (!result && !why[0])) return;
    run->failed = true;
    explain(run->result, &run->scene_text, argand_json_token(run->document.json, step)->start, why);
}

static void go(Run *run, double to)
{
    char why[SCENE_WHY_BYTES - 64];
    const ArgandResult r = scene_play_to(&run->play, to, scene_step_done, run, why, sizeof why);
    if (r || why[0]) fail(run, "on the way to %.3f s: %s", to / 1e6, why);
    run->now = (double)argand_scene_time(run->scene);
}

/* ---- elements by id ---- */

typedef struct Lookup { ArgandNodeId node; } Lookup;
static const ArgandSceneField where_fields[] = {{.name = "id", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_REQUIRED}};
static ArgandResult where_apply(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    char id[1024];
    const ArgandByteView name = argand_scene_text(argand_scene_get(args, "id"));
    if (name.count >= sizeof id) return argand_scene_context_fail(context, "id", "too long");
    memcpy(id, name.data, name.count);
    id[name.count] = 0;
    return argand_scene_context_lookup(context, id, &((Lookup *)user)->node);
}

/* The node of an element. Only an op can ask a scene for it, so one is there for as long as the question takes. */
static bool find_element(Run *run, uint32_t id, ArgandNodeId *node)
{
    static const char name[] = "argand-scene-json-where";
    Lookup lookup = {{0}};
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return false;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op");
    argand_json_write_text(w, name);
    argand_json_write_key(w, "id");
    argand_json_write_raw(w, argand_json_span(run->json, id));
    argand_json_write_end(w);
    const ArgandSceneOp op = {.name = name, .kind = ARGAND_SCENE_OP_COMMAND, .fields = where_fields, .field_count = 1, .apply = where_apply, .user = &lookup};
    ArgandResult r = argand_scene_register(run->scene, &op);
    if (!r) {
        r = argand_scene_command(run->scene, argand_json_writer_view(w));
        argand_scene_unregister(run->scene, name);
    }
    argand_json_writer_destroy(w);
    *node = lookup.node;
    return !r && lookup.node.tree;
}

static bool same(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

static bool within(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId part)
{
    ArgandNodeGeometry geometry;
    while (part.tree && !same(part, node)) {
        if (argand_tree_geometry(tree, part, &geometry)) return false;
        part = geometry.parent;
    }
    return part.tree != NULL;
}

/* The area of an element that is on the screen; false when none of it is. */
static bool area_of(Run *run, ArgandNodeId node, ArgandCellRect *out)
{
    ArgandNodeGeometry g;
    if (argand_tree_geometry(argand_scene_tree(run->scene), node, &g) || !g.placed) return false;
    const int64_t left = g.bounds.origin.x > g.clip.origin.x ? g.bounds.origin.x : g.clip.origin.x, top = g.bounds.origin.y > g.clip.origin.y ? g.bounds.origin.y : g.clip.origin.y;
    int64_t right = (int64_t)g.bounds.origin.x + g.bounds.size.columns, bottom = (int64_t)g.bounds.origin.y + g.bounds.size.rows;
    if (right > (int64_t)g.clip.origin.x + g.clip.size.columns) right = (int64_t)g.clip.origin.x + g.clip.size.columns;
    if (bottom > (int64_t)g.clip.origin.y + g.clip.size.rows) bottom = (int64_t)g.clip.origin.y + g.clip.size.rows;
    if (right <= left || bottom <= top) return false;
    *out = (ArgandCellRect){{(int32_t)left, (int32_t)top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
    return true;
}

/* ---- what a step may say ---- */

typedef enum Kind { WAIT, SEE, UNSEEN, SHOWN, GONE, VALUE, FOCUS, CELL, PICTURE, KINDS } Kind;
static const struct { const char *name, *fields[8]; } kinds[KINDS] = {
    {"wait", {0}}, {"see", {"in"}}, {"unseen", {"in"}}, {"shown", {0}}, {"gone", {0}}, {"value", {"is", "within"}}, {"focus", {0}},
    {"cell", {"glyph", "foreground", "background", "bold", "italic", "underline", "strike"}}, {"picture", {0}}};

static Kind kind_of(const ArgandJson *json, uint32_t step)
{
    Kind kind = WAIT;
    if (argand_json_token(json, step)->type != ARGAND_JSON_OBJECT || argand_json_field(json, step, "op") != ARGAND_JSON_NONE) return KINDS;
    while (kind < KINDS && argand_json_field(json, step, kinds[kind].name) == ARGAND_JSON_NONE) kind++;
    return kind;
}

/* Every field has to be one the step knows: a misspelled one would let a test hold that looks at nothing. */
static bool fields_known(Run *run, Kind kind)
{
    for (uint32_t key = argand_json_first(run->json, run->step); key != ARGAND_JSON_NONE; key = argand_json_after(run->json, run->step, key)) {
        bool known = argand_json_string_equal(run->json, key, kinds[kind].name);
        for (int i = 0; i < 8 && kinds[kind].fields[i]; i++) known |= argand_json_string_equal(run->json, key, kinds[kind].fields[i]);
        const ArgandByteView name = argand_json_span(run->json, key);
        if (!known) { fail(run, "%.*s is no field of %s", (int)(name.count < 80 ? name.count : 80), (const char *)name.data, kinds[kind].name); return false; }
    }
    return true;
}

static uint32_t field(const Run *run, const char *name) { return argand_json_field(run->json, run->step, name); }
static ArgandJsonType type(const Run *run, uint32_t token) { return token == ARGAND_JSON_NONE ? ARGAND_JSON_NULL : argand_json_token(run->json, token)->type; }

/* A text of the test, or NULL and the test has failed. */
static bool words(Run *run, const char *name, uint32_t token, char *out, size_t capacity)
{
    if (type(run, token) == ARGAND_JSON_STRING && !argand_json_string(run->json, token, out, capacity, NULL) && out[0]) return true;
    fail(run, "%s is a text of 1 to %zu bytes", name, capacity - 1);
    return false;
}

static bool named(Run *run, const char *name, uint32_t token, ArgandNodeId *node, char *id, size_t capacity)
{
    if (!words(run, name, token, id, capacity)) return false;
    if (find_element(run, token, node)) return true;
    fail(run, "the scene has no element \"%s\"", id);
    return false;
}

/* ---- expectations ---- */

static void expect_text(Run *run, bool wanted)
{
    char text[1024], id[256];
    const uint32_t in = field(run, "in");
    ArgandCellRect area = {{0, 0}, run->size};
    ArgandCellPoint at;
    const char *const what = wanted ? "see" : "unseen";
    if (!words(run, what, field(run, what), text, sizeof text)) return;
    if (strchr(text, '\n')) { fail(run, "%s looks along one row: a text with a line break is never found", what); return; }
    const ArgandFrame *frame = look(run);
    if (!frame) return;
    if (in != ARGAND_JSON_NONE) {
        ArgandNodeId node;
        if (!named(run, "in", in, &node, id, sizeof id)) return;
        if (!area_of(run, node, &area)) { fail(run, "\"%s\" is not on the screen", id); return; }
        if (!(frame = look(run))) return;
    }
    const bool found = screen_find(frame, area, text, &at);
    if (found == wanted) return;
    if (wanted) fail(run, "expected to see \"%s\"%s%s", text, in != ARGAND_JSON_NONE ? " in " : "", in != ARGAND_JSON_NONE ? id : "");
    else fail(run, "expected no \"%s\", and it stands at [%d, %d]", text, (int)at.x, (int)at.y);
}

static void expect_place(Run *run, bool wanted)
{
    char id[256];
    const char *const what = wanted ? "shown" : "gone";
    ArgandNodeId node;
    ArgandCellRect area;
    if (!words(run, what, field(run, what), id, sizeof id) || !look(run)) return;
    const bool there = find_element(run, field(run, what), &node) && area_of(run, node, &area);
    if (there && !wanted) fail(run, "expected \"%s\" to be gone, and it stands at [%d, %d], %ux%u", id, (int)area.origin.x, (int)area.origin.y, area.size.columns, area.size.rows);
    if (!there && wanted) fail(run, "expected \"%s\" on the screen", id);
}

/* A description of the scene as a document, or NULL and the test has failed. */
static ArgandJson *described(Run *run, ArgandResult (*describe)(ArgandScene *, ArgandJsonWriter *))
{
    ArgandJsonWriter *w;
    ArgandJson *json = NULL;
    if (argand_json_writer_create(NULL, 0, &w)) { fail(run, "out of memory"); return NULL; }
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 22, .depth = 64};
    if (describe(run->scene, w) || argand_json_parse(NULL, argand_json_writer_view(w), &limits, &json, NULL)) fail(run, "the scene cannot be described");
    argand_json_writer_destroy(w);
    return json;
}

static void expect_value(Run *run)
{
    char path[1024];
    const uint32_t is = field(run, "is"), near = field(run, "within");
    if (!words(run, "value", field(run, "value"), path, sizeof path)) return;
    if (is == ARGAND_JSON_NONE) { fail(run, "a value needs \"is\""); return; }
    if (near != ARGAND_JSON_NONE && (type(run, near) != ARGAND_JSON_NUMBER || argand_json_token(run->json, near)->number < 0 || type(run, is) != ARGAND_JSON_NUMBER)) {
        fail(run, "within is a number from 0 on, beside an \"is\" that is a number");
        return;
    }
    ArgandJson *info = described(run, argand_scene_info);
    if (!info) return;
    const uint32_t value = argand_json_field(info, argand_json_field(info, 0, "values"), path);
    if (value == ARGAND_JSON_NONE) fail(run, "the scene has no value %s", path);
    else {
        const double off = argand_json_token(info, value)->number - argand_json_token(run->json, is)->number;
        const bool holds = near == ARGAND_JSON_NONE ? argand_json_equal(info, value, run->json, is) :
                           argand_json_token(info, value)->type == ARGAND_JSON_NUMBER && (off < 0 ? -off : off) <= argand_json_token(run->json, near)->number;
        const ArgandByteView has = argand_json_span(info, value), wants = argand_json_span(run->json, is);
        if (!holds) fail(run, "expected %s to be %.*s, and it is %.*s", path, (int)(wants.count < 120 ? wants.count : 120), (const char *)wants.data,
                         (int)(has.count < 120 ? has.count : 120), (const char *)has.data);
    }
    argand_json_destroy(info);
}

static void expect_focus(Run *run)
{
    char id[256], has[256] = "";
    const uint32_t wanted = field(run, "focus");
    ArgandNodeId node = {0};
    if (!look(run) || (type(run, wanted) != ARGAND_JSON_NULL && !named(run, "focus", wanted, &node, id, sizeof id))) return;
    const ArgandTree *tree = argand_scene_tree(run->scene);
    const ArgandNodeId focus = argand_tree_focus(tree);
    if (type(run, wanted) == ARGAND_JSON_NULL ? !focus.tree : within(tree, node, focus)) return;
    ArgandJson *snapshot = described(run, argand_scene_snapshot);
    if (!snapshot) return;
    if (argand_json_string(snapshot, argand_json_field(snapshot, argand_json_field(snapshot, 0, "live"), "focus"), has, sizeof has, NULL)) has[0] = 0;
    argand_json_destroy(snapshot);
    const char *const quote = has[0] ? "\"" : "", *const on = has[0] ? has : focus.tree ? "a part without a name" : "nothing";
    if (node.tree) fail(run, "expected the focus on \"%s\", and it is on %s%s%s", id, quote, on, quote);
    else fail(run, "expected the focus on nothing, and it is on %s%s%s", quote, on, quote);
}

static bool color_of(const Run *run, uint32_t token, ArgandRgba *out)
{
    char text[8];
    unsigned value;
    int used = 0;
    if (type(run, token) != ARGAND_JSON_STRING || argand_json_string(run->json, token, text, sizeof text, NULL) || strlen(text) != 7 || text[0] != '#' ||
        strspn(text + 1, "0123456789abcdefABCDEF") != 6 || sscanf(text + 1, "%x%n", &value, &used) != 1 || used != 6) return false;
    *out = (ArgandRgba){(uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value, 255};
    return true;
}

static bool number_in(const Run *run, uint32_t token, uint32_t limit, int32_t *out)
{
    const ArgandJsonToken *t = argand_json_token(run->json, token);
    if (!t || t->type != ARGAND_JSON_NUMBER || t->number < 0 || t->number >= limit || t->number != (double)(int32_t)t->number) return false;
    *out = (int32_t)t->number;
    return true;
}

static void expect_cell(Run *run)
{
    const uint32_t cell = field(run, "cell"), glyph = field(run, "glyph");
    char text[128] = "";
    ArgandCellPoint at;
    if (type(run, cell) != ARGAND_JSON_ARRAY || argand_json_token(run->json, cell)->count != 2 || !number_in(run, cell + 1, run->size.columns, &at.x) ||
        !number_in(run, cell + 2, run->size.rows, &at.y)) { fail(run, "cell is [column, row] on a screen of %ux%u, both from 0", run->size.columns, run->size.rows); return; }
    static const struct { const char *field, *look; uint32_t mark; } marks[] = {{"bold", "bold", ARGAND_LETTERS_BOLD}, {"italic", "slanted", ARGAND_LETTERS_ITALIC},
        {"underline", "underlined", ARGAND_LETTERS_UNDERLINE}, {"strike", "struck", ARGAND_LETTERS_STRIKE}};
    bool some = glyph != ARGAND_JSON_NONE || field(run, "foreground") != ARGAND_JSON_NONE || field(run, "background") != ARGAND_JSON_NONE;
    for (size_t i = 0; i < sizeof marks / sizeof *marks; i++) {
        const uint32_t token = field(run, marks[i].field);
        if (token == ARGAND_JSON_NONE) continue;
        some = true;
        if (type(run, token) != ARGAND_JSON_TRUE && type(run, token) != ARGAND_JSON_FALSE) { fail(run, "%s is true or false", marks[i].field); return; }
    }
    if (!some) {
        fail(run, "a cell needs a glyph, a color or a look of its letters to expect");
        return;
    }
    if (glyph != ARGAND_JSON_NONE && !words(run, "glyph", glyph, text, sizeof text)) return;
    const ArgandFrame *frame = look(run);
    ArgandCellView view;
    if (!frame || argand_frame_cell(frame, at, &view)) return;
    const char *const has = view.glyph.count ? view.glyph.data : " ";
    const size_t count = view.glyph.count ? view.glyph.count : 1;
    if (glyph != ARGAND_JSON_NONE && (count != strlen(text) || memcmp(has, text, count))) {
        fail(run, "expected \"%s\" at [%d, %d], and it is \"%.*s\"", text, (int)at.x, (int)at.y, (int)count, has);
        return;
    }
    for (size_t i = 0; i < sizeof marks / sizeof *marks; i++) {
        const uint32_t token = field(run, marks[i].field);
        const bool wanted = type(run, token) == ARGAND_JSON_TRUE;
        if (token == ARGAND_JSON_NONE || wanted == !!(view.letters & marks[i].mark)) continue;
        fail(run, "expected [%d, %d] %sto be %s, and it is%s", (int)at.x, (int)at.y, wanted ? "" : "not ", marks[i].look, wanted ? " not" : "");
        return;
    }
    static const char *const names[] = {"foreground", "background"};
    for (int i = 0; i < 2; i++) {
        const uint32_t token = field(run, names[i]);
        const ArgandRgba now = i ? view.style.background : view.style.foreground;
        ArgandRgba wanted;
        if (token == ARGAND_JSON_NONE) continue;
        if (!color_of(run, token, &wanted)) { fail(run, "%s is a color such as \"#20c0ff\"", names[i]); return; }
        if (now.red != wanted.red || now.green != wanted.green || now.blue != wanted.blue) {
            fail(run, "expected the %s #%02x%02x%02x at [%d, %d], and it is #%02x%02x%02x", names[i], wanted.red, wanted.green, wanted.blue, (int)at.x, (int)at.y,
                 now.red, now.green, now.blue);
            return;
        }
    }
}

/* ---- pictures ---- */

typedef struct Drawn { ArgandCellSize size; uint32_t *cells; } Drawn;   /* FACTS of each cell: scalar, foreground, background and letters */
enum { FACTS = 4 };

/* A picture in the format of --dump, every cell once and in its place. */
static bool drawn_read(const char *text, Drawn *out)
{
    size_t lines = 0;
    uint32_t columns = 0;
    for (const char *p = text; *p; p++) lines += *p == '\n';
    *out = (Drawn){.cells = malloc((lines ? lines : 1) * FACTS * sizeof *out->cells)};
    if (!out->cells) return false;
    size_t n = 0;
    for (const char *p = text; *p; n++) {
        unsigned x, y, c[FACTS] = {0}, first;
        int used = 0, more = 0;
        if (n == lines || sscanf(p, "%u\t%u\t%u\t%u\t%u%n", &x, &y, &c[0], &c[1], &c[2], &used) != 5) break;
        if (p[used] == '\t' && sscanf(p + used, "\t%u\t%u%n", &first, &c[3], &more) == 2) used += more;
        if (p[used] != '\n') break;
        if (!y) columns = x + 1;
        if (!columns || x != n % columns || y != n / columns) break;
        for (size_t i = 0; i < FACTS; i++) out->cells[n * FACTS + i] = c[i];
        p += used + 1;
        if (!*p && !((n + 1) % columns)) {
            out->size = (ArgandCellSize){columns, (uint32_t)((n + 1) / columns)};
            return true;
        }
    }
    free(out->cells);
    out->cells = NULL;
    return false;
}

static void drawn_row(const Run *run, const Drawn *d, uint32_t y)
{
    for (uint32_t x = 0; x < d->size.columns; x++) {
        char bytes[4];
        size_t n = 0;
        const uint32_t s = d->cells[((size_t)y * d->size.columns + x) * FACTS];
        if (s < 0x80) bytes[n++] = (char)(s < 32 ? ' ' : s);
        else if (s < 0x800) { bytes[n++] = (char)(0xc0 | s >> 6); bytes[n++] = (char)(0x80 | (s & 63)); }
        else if (s < 0x10000) { bytes[n++] = (char)(0xe0 | s >> 12); bytes[n++] = (char)(0x80 | (s >> 6 & 63)); bytes[n++] = (char)(0x80 | (s & 63)); }
        else { bytes[n++] = (char)(0xf0 | s >> 18); bytes[n++] = (char)(0x80 | (s >> 12 & 63)); bytes[n++] = (char)(0x80 | (s >> 6 & 63)); bytes[n++] = (char)(0x80 | (s & 63)); }
        say(run, "%.*s", (int)n, bytes);
        /* The format repeats a wide glyph in its second column. */
        ArgandGlyphMetrics glyph;
        if (s >= 0x80 && !argand_glyph_measure((ArgandByteView){bytes, n}, (ArgandWidthPolicy){.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, &glyph) && glyph.columns == 2) x++;
    }
}

/* The rows that differ, as they were kept and as they are now. */
static void say_difference(const Run *run, const Drawn *kept, const Drawn *now)
{
    enum { ROWS = 12 };
    uint32_t said = 0, more = 0;
    for (uint32_t y = 0; y < now->size.rows; y++) {
        uint32_t first = now->size.columns, last = 0, glyphs = 0, colors = 0;
        for (uint32_t x = 0; x < now->size.columns; x++) {
            const uint32_t *a = kept->cells + ((size_t)y * now->size.columns + x) * FACTS, *b = now->cells + ((size_t)y * now->size.columns + x) * FACTS;
            if (!memcmp(a, b, FACTS * sizeof *a)) continue;
            if (first > x) first = x;
            last = x;
            glyphs += a[0] != b[0];
            colors += a[1] != b[1] || a[2] != b[2];
        }
        if (first == now->size.columns) continue;
        if (said == ROWS) { more++; continue; }
        said++;
        say(run, "  row %u, columns %u to %u%s\n", y, first, last, glyphs ? "" : colors ? ": only the colors" : ": only how the letters look");
        if (!glyphs) continue;
        say(run, "    kept |");
        drawn_row(run, kept, y);
        say(run, "|\n    now  |");
        drawn_row(run, now, y);
        say(run, "|\n");
    }
    if (more) say(run, "  and %u more rows\n", more);
}

static bool write_text(const char *path, const char *text, size_t length)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const bool ok = fwrite(text, 1, length, f) == length;
    return fclose(f) == 0 && ok;
}

static void expect_picture(Run *run)
{
    char name[128], path[1200];
    if (!words(run, "picture", field(run, "picture"), name, sizeof name)) return;
    if (strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != strlen(name)) { fail(run, "the name of a picture has letters, digits, - and _"); return; }
    const ArgandFrame *frame = look(run);
    if (!frame) return;
    if (snprintf(path, sizeof path, "%s%s.cells", run->folder, name) >= (int)sizeof path) { fail(run, "the path of picture %s is too long", name); return; }
    size_t length, kept_length = 0;
    char *now = screen_cells(frame, false, &length), *kept = NULL;
    Drawn a = {0}, b = {0};
    if (!now) fail(run, "out of memory");
    else if (run->check->keep) {
        if (write_text(path, now, length)) run->kept++;
        else fail(run, "cannot write %s", path);
    } else if (!(kept = scene_file_read(path, &kept_length))) fail(run, "there is no kept picture %s: look at the screen, then keep it with --keep", path);
    else if (kept_length != length || memcmp(kept, now, length)) {
        char *text = realloc(kept, kept_length + 1);
        if (text) (kept = text)[kept_length] = 0;
        if (!text || !drawn_read(kept, &a)) fail(run, "%s is no picture of cells", path);
        else if (!drawn_read(now, &b)) fail(run, "out of memory");
        else if (a.size.columns != b.size.columns || a.size.rows != b.size.rows)
            fail(run, "the kept picture %s is %ux%u, and the screen %ux%u", name, a.size.columns, a.size.rows, b.size.columns, b.size.rows);
        else { fail(run, "the screen is not the kept picture %s", name); say_difference(run, &a, &b); }
        if (run->check->now && (snprintf(path, sizeof path, "%s/%s.cells", run->check->now, name) >= (int)sizeof path || !write_text(path, now, length)))
            say(run, "  cannot write %s\n", path);
    }
    free(a.cells);
    free(b.cells);
    free(kept);
    free(now);
}

/* ---- what is there and not seen ---- */

/* The parts a test names as meant to be blank. */
static bool meant(const Run *run, const char *id)
{
    const uint32_t list = argand_json_field(run->json, 0, "blank");
    for (uint32_t item = list == ARGAND_JSON_NONE ? list : argand_json_first(run->json, list); item != ARGAND_JSON_NONE; item = argand_json_after(run->json, list, item))
        if (argand_json_string_equal(run->json, item, id)) return true;
    return false;
}

static void blank_told(void *user, const char *id, const char *line)
{
    Run *run = user;
    if (!meant(run, id)) fail(run, "%s. If it is meant to, name it in the test's \"blank\"", line);
}

/* ---- steps ---- */

/* {"click": "save"}: the middle of what is on the screen of an element, which has to be the element there, not one above. */
static bool place_of(Run *run, uint32_t token, bool pressed, ArgandCellPoint *at)
{
    char id[256];
    ArgandNodeId node, hit;
    ArgandCellRect area;
    if (!look(run) || !named(run, "a place", token, &node, id, sizeof id)) return false;
    if (!area_of(run, node, &area)) { fail(run, "\"%s\" is not on the screen", id); return false; }
    *at = (ArgandCellPoint){area.origin.x + (int32_t)((area.size.columns - 1) / 2), area.origin.y + (int32_t)((area.size.rows - 1) / 2)};
    const ArgandTree *tree = argand_scene_tree(run->scene);
    if (!pressed || (!argand_tree_hit(tree, *at, &hit) && within(tree, node, hit))) return true;
    fail(run, "\"%s\" does not get the press at its middle, [%d, %d]: it takes none, or something lies above it", id, (int)at->x, (int)at->y);
    return false;
}

static void act(Run *run)
{
    static const char *const places[] = {"click", "press", "move", "release"};
    const ArgandJson *json = run->json;
    uint32_t step = run->step;
    ArgandJson *placed = NULL;
    char why[SCENE_WHY_BYTES];
    const bool object = type(run, step) == ARGAND_JSON_OBJECT && field(run, "op") == ARGAND_JSON_NONE;
    const uint32_t to = object ? field(run, "advance") : ARGAND_JSON_NONE;
    for (int i = 0; object && i < 4; i++) {
        const uint32_t token = field(run, places[i]);
        ArgandCellPoint at;
        char text[80];
        if (type(run, token) != ARGAND_JSON_STRING || argand_json_token(json, step)->count != 1) continue;
        if (!place_of(run, token, i < 2, &at)) return;
        const int n = snprintf(text, sizeof text, "{\"%s\": [%d, %d]}", places[i], (int)at.x, (int)at.y);
        if (argand_json_parse(NULL, (ArgandByteView){text, (size_t)n}, NULL, &placed, NULL)) { fail(run, "out of memory"); return; }
        json = placed;
        step = 0;
        break;
    }
    if (type(run, to) == ARGAND_JSON_NUMBER && argand_json_token(json, step)->count == 1 && argand_json_token(json, to)->number <= 9007199254740991.0) {
        if (argand_json_token(json, to)->number < run->now) fail(run, "the time is %.0f by now, and does not go back", run->now);
        else go(run, argand_json_token(json, to)->number);
        return;
    }
    const ArgandResult r = scene_step(run->scene, run->size, json, step, &run->held, why, sizeof why);
    argand_json_destroy(placed);
    if (r || why[0]) fail(run, "%s", why);
    if ((double)argand_scene_time(run->scene) > run->now) run->now = (double)argand_scene_time(run->scene);     /* {"op": "time"} */
}

static void one_step(Run *run)
{
    const Kind kind = kind_of(run->json, run->step);
    if (kind == KINDS) { act(run); return; }
    if (!fields_known(run, kind)) return;
    const uint32_t wait = field(run, "wait");
    switch (kind) {
    case WAIT:
        if (type(run, wait) != ARGAND_JSON_NUMBER || argand_json_token(run->json, wait)->number < 0 || run->now + argand_json_token(run->json, wait)->number > 9007199254740991.0)
            fail(run, "wait is a number of microseconds from 0 on");
        else go(run, run->now + argand_json_token(run->json, wait)->number);
        return;
    case SEE: case UNSEEN: expect_text(run, kind == SEE); break;
    case SHOWN: case GONE: expect_place(run, kind == SHOWN); break;
    case VALUE: expect_value(run); break;
    case FOCUS: expect_focus(run); break;
    case CELL: expect_cell(run); break;
    default: expect_picture(run); break;
    }
    /* A picture may be as expected and still lack a part that the document says. */
    if (!run->failed && look(run) && scene_blank(run->scene, blank_told, run) < 0) fail(run, "out of memory");
    if (!run->failed) run->result->held++;
}

static void say_screen(Run *run)
{
    const ArgandFrame *frame;
    if (!run->check->out || argand_scene_render(run->scene, run->size, &frame)) return;
    say(run, "the screen at %.3f s, %ux%u:\n", (double)argand_scene_time(run->scene) / 1e6, run->size.columns, run->size.rows);
    for (uint32_t y = 0; y < run->size.rows; y++) {
        char *row = screen_row(frame, (ArgandCellRect){{0, 0}, run->size}, y);
        say(run, "  |%s|\n", row ? row : "");
        free(row);
    }
}

/* ---- the file ---- */

static bool text_read(Text *text, const char *path)
{
    *text = (Text){.name = path};
    text->data = scene_file_read(path, &text->length);
    return text->data != NULL;
}

/* The scene a test names, beside the test's own file. */
static bool scene_of(Run *run, char *path, size_t capacity)
{
    const uint32_t scene = argand_json_field(run->json, 0, "scene");
    char name[512];
    SceneFault fault;
    if (scene == ARGAND_JSON_NONE) return true;
    if (type(run, scene) != ARGAND_JSON_STRING || argand_json_string(run->json, scene, name, sizeof name, NULL) || !name[0]) {
        explain(run->result, &run->test, argand_json_token(run->json, scene)->start, "scene is the name of a file beside this one");
        return false;
    }
    if (snprintf(path, capacity, "%s%s", name[0] == '/' ? "" : run->folder, name) >= (int)capacity || !text_read(&run->scene_text, path)) {
        char why[600];
        snprintf(why, sizeof why, "cannot read the scene %s", name);
        explain(run->result, &run->test, argand_json_token(run->json, scene)->start, why);
        return false;
    }
    if (scene_document_parse((ArgandByteView){run->scene_text.data, run->scene_text.length}, &run->document, &fault)) return true;
    explain(run->result, &run->scene_text, fault.offset, fault.text);
    return false;
}

static bool prepare(Run *run, char *scene_path, size_t capacity)
{
    SceneFault fault;
    SceneDocument test;
    if (!scene_document_parse((ArgandByteView){run->test.data, run->test.length}, &test, &fault)) { explain(run->result, &run->test, fault.offset, fault.text); return false; }
    run->json = test.json;      /* the size and the steps were checked with it */
    int expected = 0;
    if (argand_json_token(run->json, 0)->type == ARGAND_JSON_OBJECT)
        for (uint32_t key = argand_json_first(run->json, 0); key != ARGAND_JSON_NONE; key = argand_json_after(run->json, 0, key))
            if (!argand_json_string_equal(run->json, key, "scene") && !argand_json_string_equal(run->json, key, "size") && !argand_json_string_equal(run->json, key, "steps") &&
                !argand_json_string_equal(run->json, key, "blank")) {
                explain(run->result, &run->test, argand_json_token(run->json, key)->start, "a test has a scene, a size, steps and a list of what is blank, and nothing else");
                return false;
            }
    const uint32_t blank = argand_json_token(run->json, 0)->type == ARGAND_JSON_OBJECT ? argand_json_field(run->json, 0, "blank") : ARGAND_JSON_NONE;
    bool names = blank == ARGAND_JSON_NONE || type(run, blank) == ARGAND_JSON_ARRAY;
    for (uint32_t item = names && blank != ARGAND_JSON_NONE ? argand_json_first(run->json, blank) : ARGAND_JSON_NONE; item != ARGAND_JSON_NONE; item = argand_json_after(run->json, blank, item))
        names = names && type(run, item) == ARGAND_JSON_STRING;
    if (!names) { explain(run->result, &run->test, argand_json_token(run->json, blank)->start, "blank is a list of ids"); return false; }
    for (uint32_t step = argand_json_first(run->json, test.steps); step != ARGAND_JSON_NONE; step = argand_json_after(run->json, test.steps, step)) {
        const Kind kind = kind_of(run->json, step);
        expected += kind != KINDS && kind != WAIT;
    }
    if (!expected) { explain(run->result, &run->test, argand_json_token(run->json, test.steps)->start, "this test expects nothing, so it could never fail"); return false; }
    run->step = argand_json_first(run->json, test.steps);
    if (!scene_of(run, scene_path, capacity)) return false;
    run->size = test.size.columns ? test.size : run->document.size.columns ? run->document.size : (ArgandCellSize){80, 24};
    char why[SCENE_WHY_BYTES - 64];
    if (!scene_open(&run->check->setup, &run->scene, why, sizeof why)) { explain(run->result, &run->test, 0, why); return false; }
    if (run->document.json) scene_play_begin(&run->play, &run->document, run->scene, run->size);
    else run->play = (ScenePlay){.scene = run->scene, .size = run->size, .step = ARGAND_JSON_NONE};
    return true;
}

int scene_check(const SceneCheck *check, const char *path, SceneChecked *out)
{
    char scene_path[2048], folder[1024];
    Run run = {.check = check, .result = out, .folder = folder, .document = {.time_us = -1}};
    int code = 2;
    *out = (SceneChecked){0};
    const char *slash = strrchr(path, '/');
    const size_t length = slash ? (size_t)(slash - path) + 1 : 0;
    if (length >= sizeof folder || !text_read(&run.test, path)) snprintf(out->why, sizeof out->why, "%.400s: cannot read it", path);
    else {
        memcpy(folder, path, length);
        folder[length] = 0;
        if (prepare(&run, scene_path, sizeof scene_path)) {
            const uint32_t steps = argand_json_token(run.json, 0)->type == ARGAND_JSON_ARRAY ? 0 : argand_json_field(run.json, 0, "steps");
            go(&run, argand_scene_time(run.scene));
            for (; run.step != ARGAND_JSON_NONE && !run.failed; run.step = argand_json_after(run.json, steps, run.step)) one_step(&run);
            code = run.failed;
        }
    }
    if (code) say(&run, "%s\n", out->why);
    if (code == 1 && run.scene) say_screen(&run);
    if (!code) {
        say(&run, "%s: %d %s", path, out->held, out->held == 1 ? "expectation holds" : "expectations hold");
        if (run.kept) say(&run, ", %d %s kept", run.kept, run.kept == 1 ? "picture" : "pictures");
        say(&run, "\n");
    }
    argand_scene_destroy(run.scene);
    scene_document_free(&run.document);
    argand_json_destroy(run.json);
    free(run.scene_text.data);
    free(run.test.data);
    return code;
}
