/* From a project to programs: the same document, a runnable application in
 * C, Rust, Go, Python and TypeScript, each on that language's binding. */
#include "connections.h"
#include "flow.h"
#include "studio.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

const char *const language_labels[LANG_COUNT] = {"C", "Rust", "Go", "Python", "TypeScript", "JSON"};

extern const char embedded_argand_app_h[];
extern const char embedded_argand_app_rs[];
extern const char embedded_argand_app_go[];
extern const char embedded_argand_app_py[];
extern const char embedded_argand_app_ts[];
extern const char embedded_argand_project_h[];
extern const char embedded_argand_project_rs[];
extern const char embedded_argand_project_go[];
extern const char embedded_argand_project_py[];
extern const char embedded_argand_project_ts[];

/* The runtime a program is written with. A project of several screens has one of its own, which plays the player's
 * document; it is written out under the same name, so a program and its build files read alike. */
static const char *runtime_for(const Project *project, int language)
{
    const bool wide = project_is_wide(project);
    switch (language) {
    case LANG_C: return wide ? embedded_argand_project_h : embedded_argand_app_h;
    case LANG_RUST: return wide ? embedded_argand_project_rs : embedded_argand_app_rs;
    case LANG_GO: return wide ? embedded_argand_project_go : embedded_argand_app_go;
    case LANG_PYTHON: return wide ? embedded_argand_project_py : embedded_argand_app_py;
    case LANG_TYPESCRIPT: return wide ? embedded_argand_project_ts : embedded_argand_app_ts;
    default: return NULL;
    }
}

/* Whether any piece on the screen in view, or any part of one, is one of these ops. */
static bool pieces_use(const Project *project, const char *const *ops)
{
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        for (const char *const *op = ops; *op; ++op) {
            if (!strcmp(piece->op, *op)) return true;
            for (int k = 0; k < piece->part_count; ++k) {
                char *name = sj_get(piece->parts[k], "op"), text[32] = "";
                if (name) sj_string(name, text, sizeof text);
                free(name);
                if (!strcmp(text, *op)) return true;
            }
        }
    }
    return false;
}

static const char *const graph_ops[] = {"graph", NULL};
static const char *const spatial_ops[] = {"model-view", "backdrop", "graph-scene", "layer-view", "mesh", NULL};
static const char *const simulation_ops[] = {"simulation-view", NULL};

/* Whether one of the commands of the screen in view is of this op. */
static bool commands_use(const Project *project, const char *op)
{
    for (int k = 0; k < project->command_count; ++k) {
        char *name = sj_get(project->commands[k], "op"), text[32] = "";
        if (name) sj_string(name, text, sizeof text);
        free(name);
        if (!strcmp(text, op)) return true;
    }
    return false;
}

/* What the program has to be linked with: the vocabularies that any of its screens uses. */
typedef struct Uses { bool graph, spatial, simulation; } Uses;

static Uses uses(const Project *project)
{
    Uses all = {0};
    const int screens = project->screen_count ? project->screen_count : 1;
    for (int i = 0; i < screens; ++i) {
        Project other;
        const bool here = !project->screen_count || i == project->screen_at;
        if (!here && !project_screen_read(project, i, &other)) return (Uses){true, true, true};
        const Project *one = here ? project : &other;
        all.graph = all.graph || pieces_use(one, graph_ops);
        all.spatial = all.spatial || pieces_use(one, spatial_ops) || commands_use(one, "mesh");
        all.simulation = all.simulation || pieces_use(one, simulation_ops);
        if (!here) project_clear(&other);
    }
    return all;
}

/* A name safe to use as a file and target name. */
void name_slug(const char *name, char *out, size_t capacity)
{
    size_t n = 0;
    for (const char *p = name; *p && n + 1 < capacity; ++p) {
        const char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[n++] = c;
        else if (c >= 'A' && c <= 'Z') out[n++] = (char)(c - 'A' + 'a');
        else if (n && out[n - 1] != '-') out[n++] = '-';
    }
    while (n && out[n - 1] == '-') --n;
    if (!n) { memcpy(out, "scene", 6); return; }
    out[n] = 0;
    /* A name a build tool refuses as a package or a target is given a prefix: one starting with a digit (Cargo), one of
     * CMake's own targets, a keyword or built-in crate of Rust, a device name of Windows, or the binding the program
     * depends on and its parts. */
    static const char *const refused[] = {"all", "help", "clean", "install", "test", "package", "package-source", "edit-cache",
                                          "rebuild-cache", "list-install-components", "depend", "preinstall", "all-build",
                                          "zero-check", "run-tests", "self", "crate", "super", "std", "core", "alloc",
                                          "proc-macro", "con", "prn", "aux", "nul", "argand", "argand-app", "main"};
    bool prefix = out[0] >= '0' && out[0] <= '9';
    for (size_t k = 0; !prefix && k < sizeof refused / sizeof refused[0]; ++k) prefix = !strcmp(out, refused[k]);
    if (!prefix && (!strncmp(out, "com", 3) || !strncmp(out, "lpt", 3)) && out[3] >= '1' && out[3] <= '9' && !out[4]) prefix = true;
    if (prefix && capacity > 9) {
        /* Shortened first when the prefix would not fit, never left without it. */
        if (n + 7 >= capacity) {
            n = capacity - 8;
            while (n && out[n - 1] == '-') --n;
            out[n] = 0;
        }
        memmove(out + 7, out, n + 1);
        memcpy(out, "screen-", 7);
    }
}

/* Whether a literal's line ends after this comma: between the commands of a scene, and in the document of several
 * screens also between the screens, their commands, the shared fields and the moves. */
static bool line_ends(const char *comma, int depth, bool wide)
{
    return *comma == ',' && (depth == 1 || (wide && depth <= 4 && comma[1] == '{'));
}

/* JSON text as a C string literal, one command per source line where it can be. */
static void c_literal(SjBuffer *out, const char *json, bool wide)
{
    sj_puts(out, "    \"");
    int depth = 0;
    bool string = false, escaped = false;
    for (const char *p = json; *p; ++p) {
        const char c = *p;
        /* Line breaks in JSON are only ever whitespace between values. */
        if (c == '\n' || c == '\r') continue;
        if (c == '"') sj_puts(out, "\\\"");
        else if (c == '\\') sj_puts(out, "\\\\");
        else if (c == '?') sj_puts(out, "\\?");    /* so ??/ is no trigraph where trigraphs are read (-std=c99) */
        else if ((unsigned char)c >= 0x7f) sj_printf(out, "\\x%02x\"\"", (unsigned char)c);     /* DEL and beyond ASCII */
        else sj_put(out, &c, 1);
        if (string) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') string = false;
            continue;
        }
        if (c == '"') string = true;
        if (c == '{' || c == '[') ++depth;
        if (c == '}' || c == ']') --depth;
        if (line_ends(p, depth, wide)) sj_puts(out, "\"\n    \"");
    }
    sj_puts(out, "\"");
}

/* ---- text from a file, written into a program ------------------------------ */

/* The code point at p and its length; a byte that does not start UTF-8 is itself. */
static uint32_t code_point(const unsigned char *p, int *length)
{
    const unsigned char c = p[0];
    int n = c < 0x80 ? 1 : c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 1;
    for (int k = 1; k < n; ++k) if ((p[k] & 0xc0) != 0x80) n = 1;
    *length = n;
    if (n == 1) return c;
    uint32_t code = c & (0x7f >> n);
    for (int k = 1; k < n; ++k) code = code << 6 | (p[k] & 0x3f);
    return code;
}

/* Text for a comment of any of the five languages: printable ASCII without the characters that end or change a
 * comment in one of them (* / ? \ " ` $). Anything else, a whole multi-byte character included, becomes _. */
static void comment_text(const char *text, char *out, size_t capacity)
{
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p && k + 1 < capacity;) {
        int n;
        const uint32_t code = code_point(p, &n);
        out[k++] = code >= 0x20 && code < 0x7f && !strchr("*/?\\\"`$", (int)code) ? (char)code : '_';
        p += n;
    }
    out[k] = 0;
}

/* Text as a string literal of a language, whole: ASCII that means itself there stays, the rest is an escape that
 * the language decodes to the same text (C: bytes as \x, with ? as \?; the others: code points). */
static void text_literal(SjBuffer *out, const char *text, int language)
{
    sj_puts(out, "\"");
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        int n;
        const uint32_t code = code_point(p, &n);
        if (code == '"' || code == '\\') sj_printf(out, "\\%c", (int)code);
        else if (code == '?' && language == LANG_C) sj_puts(out, "\\?");
        else if (code >= 0x20 && code < 0x7f) sj_put(out, (const char *)p, 1);
        else if (language == LANG_C) for (int k = 0; k < n; ++k) sj_printf(out, "\\x%02x\"\"", p[k]);
        else if (language == LANG_RUST) sj_printf(out, "\\u{%x}", (unsigned)code);
        else if (language == LANG_TYPESCRIPT && code >= 0x10000)
            sj_printf(out, "\\u%04x\\u%04x", (unsigned)(0xd800 + ((code - 0x10000) >> 10)), (unsigned)(0xdc00 + ((code - 0x10000) & 0x3ff)));
        else if (code >= 0x10000) sj_printf(out, "\\U%08x", (unsigned)code);
        else sj_printf(out, "\\u%04x", (unsigned)code);
        p += n;
    }
    sj_puts(out, "\"");
}

/* ---- the script ---------------------------------------------------------- */

/* What a screen's script types and pastes, each from the time of the advance before it. A program draws every frame
 * on its own clock, so the script's advances and renders need nothing more of it; text and paste are sent from feed()
 * when their time has come, as the Gallery's player sends them after the frame at that time. */
typedef struct Typed { ArgandTimeUs at; bool paste; char *text; } Typed;

static void typed_free(Typed *typed, size_t count)
{
    for (size_t i = 0; i < count; ++i) free(typed[i].text);
    free(typed);
}

/* False when out of memory or the script does not read (the project's load checked it). */
static bool script_typed(const Project *project, Typed **out, size_t *count)
{
    *out = NULL;
    *count = 0;
    if (!project->script) return true;
    ArgandJson *j = NULL;
    if (argand_json_parse(NULL, (ArgandByteView){project->script, strlen(project->script)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK)
        return false;
    Typed *typed = NULL;
    size_t n = 0, capacity = 0;
    ArgandTimeUs at = 0;
    bool ok = true;
    for (uint32_t step = argand_json_first(j, 0); ok && step != ARGAND_JSON_NONE; step = argand_json_after(j, 0, step)) {
        const uint32_t member = argand_json_first(j, step);
        if (member == ARGAND_JSON_NONE) continue;
        const ArgandJsonToken *value = argand_json_token(j, member + 1);
        if (argand_json_string_equal(j, member, "advance")) { at = (ArgandTimeUs)value->number; continue; }
        const bool paste = argand_json_string_equal(j, member, "paste");
        if (!paste && !argand_json_string_equal(j, member, "text")) continue;
        if (n == capacity) {
            Typed *more = realloc(typed, (capacity = capacity ? capacity * 2 : 8) * sizeof *typed);
            if (!more) { ok = false; break; }
            typed = more;
        }
        const size_t room = (size_t)(value->end - value->start) + 1;
        size_t length = 0;
        char *text = malloc(room);
        if (!text || argand_json_string(j, member + 1, text, room, &length) != ARGAND_RESULT_OK || length >= room) { free(text); ok = false; break; }
        text[length] = 0;
        typed[n++] = (Typed){at, paste, text};
    }
    argand_json_destroy(j);
    if (!ok) { typed_free(typed, n); return false; }
    *out = typed;
    *count = n;
    return true;
}

static void c_defines(SjBuffer *out, const Project *project)
{
    const Uses with = uses(project);
    if (with.graph) sj_puts(out, "#define ARGAND_APP_GRAPH\n");
    if (with.spatial) sj_puts(out, "#define ARGAND_APP_SPATIAL\n");
    if (with.simulation) sj_puts(out, "#define ARGAND_APP_SIMULATION\n");
}

static char *generate_c(const Project *project)
{
    char *steps = project_steps(project);
    Typed *typed = NULL;
    size_t typed_count = 0;
    if (!steps || !script_typed(project, &typed, &typed_count)) { free(steps); return NULL; }
    SjBuffer out = {0};
    /* A name read from a file must not end, or change, the comment it is written in. */
    char heading[160];
    comment_text(project->name, heading, sizeof heading);
    sj_printf(&out, "/* %s\n * Made in Argand Stage. The scene is data: change it here, or reopen\n"
                    " * project.json in Argand Stage. feed() is where live data comes in. */\n", heading);
    c_defines(&out, project);
    sj_puts(&out, "#define ARGAND_APP_IMPLEMENTATION\n#include \"argand_app.h\"\n\n");
    sj_puts(&out, "/* Every piece is two commands: a slot that places it and the element itself. */\nstatic const char scene[] =\n");
    c_literal(&out, steps, false);
    sj_puts(&out, ";\n\n");
    /* The live data: what each source writes, run by <argand/scene_feed.h>. */
    char *feeds = project_feeds(project);
    sj_puts(&out, "/* The live data the screen shows: each entry names the element and option it\n"
                  " * writes and where the values come from (see <argand/scene_feed.h>). Remove\n"
                  " * an entry and send your own data from feed() instead. */\nstatic const char live[] =\n");
    c_literal(&out, feeds ? feeds : "[]", false);
    free(feeds);
    sj_puts(&out, ";\n\n");
    if (typed_count) {
        sj_puts(&out, "/* The screen's script, as the Gallery plays it: what is typed and pasted into\n"
                      " * the element with the focus, each from its time in microseconds. */\n"
                      "static const struct { ArgandTimeUs at; ArgandEventKind kind; const char *text; } script[] = {\n");
        for (size_t i = 0; i < typed_count; ++i) {
            sj_printf(&out, "    {%llu, %s, ", (unsigned long long)typed[i].at, typed[i].paste ? "ARGAND_EVENT_PASTE" : "ARGAND_EVENT_TEXT");
            text_literal(&out, typed[i].text, LANG_C);
            sj_puts(&out, "},\n");
        }
        sj_puts(&out, "};\n\n/* Called before every frame, after the live data, with the scene's time in\n"
                      " * microseconds: it sends each step of the script once its time has come. A\n"
                      " * command for an existing id merges into that element, so send only what\n"
                      " * changed: argand_scene_command(stage, (ArgandByteView){json, strlen(json)}). */\n"
                      "static void feed(ArgandScene *stage, ArgandTimeUs now, void *user)\n{\n"
                      "    static size_t next;\n    (void)user;\n"
                      "    for (; next < sizeof script / sizeof script[0] && script[next].at <= now; ++next) {\n"
                      "        const ArgandEvent event = {.kind = script[next].kind, .at = now,\n"
                      "                                   .data = {.text = {script[next].text, strlen(script[next].text)}}};\n"
                      "        ArgandDispatchResult routed;\n"
                      "        (void)argand_scene_dispatch(stage, &event, (ArgandByteView){0}, NULL, &routed);\n    }\n}\n");
    } else
        sj_puts(&out, "/* Called before every frame, after the live data, with the scene's time in\n"
                      " * microseconds. A command for an existing id merges into that element, so\n"
                      " * send only what changed: argand_scene_command(stage, (ArgandByteView){json, strlen(json)}). */\n"
                      "static void feed(ArgandScene *stage, ArgandTimeUs now, void *user)\n{\n    (void)stage; (void)now; (void)user;\n}\n");
    typed_free(typed, typed_count);
    sj_puts(&out, "\nint main(int argc, char **argv)\n{\n    return argand_app_main(argc, argv, ");
    text_literal(&out, project->name, LANG_C);
    sj_printf(&out, ", scene, live, %d, %d, feed, NULL);\n}\n", project->columns, project->rows);
    free(steps);
    return sj_take(&out);
}

static char *generate_cmake(const Project *project)
{
    char name[64];
    name_slug(project->name, name, sizeof name);
    const Uses with = uses(project);
    const bool graph = with.graph, spatial = with.spatial, simulation = with.simulation;
    SjBuffer out = {0};
    sj_printf(&out, "cmake_minimum_required(VERSION 3.20)\nproject(%s LANGUAGES C)\n\n", name);
    sj_printf(&out, "# cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/argand-install && cmake --build build\n"
                    "find_package(Argand 0.6 CONFIG REQUIRED%s%s%s%s)\n\n", graph || spatial || simulation ? " COMPONENTS" : "",
              graph ? " graph" : "", spatial || simulation ? " spatial" : "", simulation ? " simulation" : "");
    sj_printf(&out, "add_executable(%s main.c)\ntarget_link_libraries(%s PRIVATE Argand::posix_host%s%s%s)\n", name, name,
              graph ? " Argand::graph" : "", spatial || simulation ? " Argand::spatial" : "", simulation ? " Argand::simulation" : "");
    sj_printf(&out, "target_compile_definitions(%s PRIVATE _POSIX_C_SOURCE=200809L _DARWIN_C_SOURCE)\n"
                    "set_target_properties(%s PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)\n", name, name);
    return sj_take(&out);
}

/* ---- the other languages ------------------------------------------------ */

/* Each program is the scene document and its live data as string constants,
 * a feed() hook, and a main that hands both to the language's copy of the
 * runtime (argand_app.rs, .go, .py, .ts: the twins of argand_app.h). */

typedef enum Style { STYLE_RUST, STYLE_GO, STYLE_PYTHON, STYLE_TYPESCRIPT } Style;

/* JSON text as a string literal of the language, one command per line where
 * it can be: Rust concat!("..", ".."), Go and TypeScript ".." + "..", Python
 * (".." ".."). Only the quote and the backslash need escaping; non-ASCII text
 * stays UTF-8, which every one of these reads. */
static void lang_literal(SjBuffer *out, const char *json, Style style, const char *indent, bool wide)
{
    const char *joiner = style == STYLE_RUST ? "\",\n" : style == STYLE_PYTHON ? "\"\n" : "\" +\n";
    /* Go and TypeScript start on the declaration's line, as gofmt wants. */
    if (style == STYLE_RUST || style == STYLE_PYTHON) sj_printf(out, "%s\n%s", style == STYLE_RUST ? "concat!(" : "(", indent);
    sj_puts(out, "\"");
    int depth = 0;
    bool string = false, escaped = false;
    for (const char *p = json; *p; ++p) {
        const char c = *p;
        if (c == '\n' || c == '\r') continue;
        if (c == '"') sj_puts(out, "\\\"");
        else if (c == '\\') sj_puts(out, "\\\\");
        else if (c == '\t') sj_puts(out, "\\t");
        else if ((unsigned char)c >= 0x7f) {
            /* DEL and beyond ASCII (only ever inside a JSON string): the language's escape for the code point, so no
             * compiler, linter, editor or terminal reads it as a direction, a line break, a byte order mark or a rubout. */
            int n;
            const uint32_t code = code_point((const unsigned char *)p, &n);
            if (style == STYLE_RUST) sj_printf(out, "\\u{%x}", (unsigned)code);
            else if (style == STYLE_TYPESCRIPT && code >= 0x10000)
                sj_printf(out, "\\u%04x\\u%04x", (unsigned)(0xd800 + ((code - 0x10000) >> 10)), (unsigned)(0xdc00 + ((code - 0x10000) & 0x3ff)));
            else if (code >= 0x10000) sj_printf(out, "\\U%08x", (unsigned)code);
            else sj_printf(out, "\\u%04x", (unsigned)code);
            p += n - 1;
            continue;
        }
        else sj_put(out, &c, 1);
        if (string) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') string = false;
            continue;
        }
        if (c == '"') string = true;
        if (c == '{' || c == '[') ++depth;
        if (c == '}' || c == ']') --depth;
        if (line_ends(p, depth, wide)) sj_printf(out, "%s%s\"", joiner, indent);
    }
    sj_puts(out, "\"");
    if (style == STYLE_RUST) sj_puts(out, ",\n)");
    else if (style == STYLE_PYTHON) sj_puts(out, "\n)");
}

static char *generate_rust(const Project *project)
{
    char *steps = project_steps(project), *feeds = project_feeds(project), title[160];
    Typed *typed = NULL;
    size_t typed_count = 0;
    if (!steps || !script_typed(project, &typed, &typed_count)) { free(steps); free(feeds); return NULL; }
    comment_text(project->name, title, sizeof title);   /* for the comment at the top; the literal below holds the name */
    SjBuffer out = {0};
    sj_printf(&out, "//! %s\n//!\n//! Made in Argand Stage. The scene is data: change it here, or reopen\n"
                    "//! project.json in Argand Stage. feed() is where your own data comes in.\n"
                    "mod argand_app;\n\n%s\n", title,
              typed_count ? "use argand::{DispatchPolicy, Input, Scene, Size};\nuse std::sync::atomic::{AtomicUsize, Ordering};\n"
                          : "use argand::{Scene, Size};\n");
    sj_puts(&out, "/// Every piece is two commands: a slot that places it and the element itself.\nconst SCENE: &str = ");
    lang_literal(&out, steps, STYLE_RUST, "    ", false);
    sj_puts(&out, ";\n\n/// The live data the screen shows: each entry names the element and option it\n"
                  "/// writes and where the values come from (see <argand/scene_feed.h>). Remove\n"
                  "/// an entry and send your own data from feed() instead.\nconst LIVE: &str = ");
    lang_literal(&out, feeds ? feeds : "[]", STYLE_RUST, "    ", false);
    if (typed_count) {
        sj_puts(&out, ";\n\n/// The screen's script, as the Gallery plays it: what is typed (false) and\n"
                      "/// pasted (true) into the element with the focus, each from its time in\n"
                      "/// microseconds.\nconst SCRIPT: &[(u64, bool, &str)] = &[\n");
        for (size_t i = 0; i < typed_count; ++i) {
            sj_printf(&out, "    (%llu, %s, ", (unsigned long long)typed[i].at, typed[i].paste ? "true" : "false");
            text_literal(&out, typed[i].text, LANG_RUST);
            sj_puts(&out, "),\n");
        }
        sj_puts(&out, "];\n\n/// Called before every frame, after the live data, with the scene's time in\n"
                      "/// microseconds: it sends each step of the script once its time has come. A\n"
                      "/// command for an existing id merges into that element, so send only what\n"
                      "/// changed: `scene.command(json)`.\nfn feed(scene: &mut Scene, now: u64) {\n"
                      "    static NEXT: AtomicUsize = AtomicUsize::new(0);\n"
                      "    for &(at, paste, text) in &SCRIPT[NEXT.load(Ordering::Relaxed)..] {\n"
                      "        if at > now {\n            break;\n        }\n"
                      "        let input = if paste { Input::Paste(text) } else { Input::Text(text) };\n"
                      "        let _ = scene.dispatch(now, input, DispatchPolicy::default());\n"
                      "        NEXT.fetch_add(1, Ordering::Relaxed);\n    }\n}\n\n");
    } else
        sj_puts(&out, ";\n\n/// Called before every frame, after the live data, with the scene's time in\n"
                      "/// microseconds. A command for an existing id merges into that element, so\n"
                      "/// send only what changed: `scene.command(json)`.\nfn feed(scene: &mut Scene, now: u64) {\n    let _ = (scene, now);\n}\n\n");
    typed_free(typed, typed_count);
    sj_printf(&out, "fn main() -> std::process::ExitCode {\n    let size = Size { columns: %d, rows: %d };\n    argand_app::App::new(",
              project->columns, project->rows);
    text_literal(&out, project->name, LANG_RUST);
    sj_puts(&out, ", SCENE, LIVE, size).feed(feed).run()\n}\n");
    free(steps); free(feeds);
    return sj_take(&out);
}

static char *generate_go(const Project *project)
{
    char *steps = project_steps(project), *feeds = project_feeds(project), title[160];
    Typed *typed = NULL;
    size_t typed_count = 0;
    if (!steps || !script_typed(project, &typed, &typed_count)) { free(steps); free(feeds); return NULL; }
    comment_text(project->name, title, sizeof title);   /* for the comment at the top; the literal below holds the name */
    SjBuffer out = {0};
    sj_printf(&out, "// %s\n//\n// Made in Argand Stage. The scene is data: change it here, or reopen\n"
                    "// project.json in Argand Stage. feed() is where your own data comes in.\n"
                    "package main\n\nimport (\n\t\"os\"\n\n\targand \"github.com/arf-io/argand/bindings/go\"\n)\n\n", title);
    sj_puts(&out, "// Every piece is two commands: a slot that places it and the element itself.\nconst scene = ");
    lang_literal(&out, steps, STYLE_GO, "\t", false);
    sj_puts(&out, "\n\n// The live data the screen shows: each entry names the element and option it\n"
                  "// writes and where the values come from (see <argand/scene_feed.h>). Remove\n"
                  "// an entry and send your own data from feed() instead.\nconst live = ");
    lang_literal(&out, feeds ? feeds : "[]", STYLE_GO, "\t", false);
    if (typed_count) {
        sj_puts(&out, "\n\n// scriptSteps is the screen's script, as the Gallery plays it: what is typed\n"
                      "// and pasted into the element with the focus, each from its time in\n"
                      "// microseconds.\nvar scriptSteps = []struct {\n\tat   uint64\n\tkind argand.EventKind\n\ttext string\n}{\n");
        for (size_t i = 0; i < typed_count; ++i) {
            sj_printf(&out, "\t{%llu, %s, ", (unsigned long long)typed[i].at, typed[i].paste ? "argand.PasteEvent" : "argand.TextEvent");
            text_literal(&out, typed[i].text, LANG_GO);
            sj_puts(&out, "},\n");
        }
        sj_puts(&out, "}\n\n// scriptNext is the first step of the script not yet sent.\nvar scriptNext int\n\n"
                      "// feed is called before every frame, after the live data, with the scene's\n"
                      "// time in microseconds: it sends each step of the script once its time has\n"
                      "// come. A command for an existing id merges into that element, so send only\n"
                      "// what changed: stage.Command(json).\nfunc feed(stage *argand.Scene, now uint64) {\n"
                      "\tfor ; scriptNext < len(scriptSteps) && scriptSteps[scriptNext].at <= now; scriptNext++ {\n"
                      "\t\tstep := scriptSteps[scriptNext]\n"
                      "\t\t_ = stage.Dispatch(now, argand.Input{Kind: step.kind, Text: step.text}, argand.DispatchPolicy{})\n"
                      "\t}\n}\n\n");
    } else
        sj_puts(&out, "\n\n// feed is called before every frame, after the live data, with the scene's\n"
                      "// time in microseconds. A command for an existing id merges into that\n"
                      "// element, so send only what changed: stage.Command(json).\nfunc feed(stage *argand.Scene, now uint64) {}\n\n");
    typed_free(typed, typed_count);
    sj_puts(&out, "func main() {\n\tapp := &App{Title: ");
    text_literal(&out, project->name, LANG_GO);
    sj_printf(&out, ", Steps: scene, Live: live, Size: argand.Size{Columns: %d, Rows: %d}, Feed: feed}\n"
                    "\tos.Exit(app.Main(os.Args[1:]))\n}\n", project->columns, project->rows);
    free(steps); free(feeds);
    return sj_take(&out);
}

static char *generate_python(const Project *project)
{
    char *steps = project_steps(project), *feeds = project_feeds(project), title[160];
    Typed *typed = NULL;
    size_t typed_count = 0;
    if (!steps || !script_typed(project, &typed, &typed_count)) { free(steps); free(feeds); return NULL; }
    comment_text(project->name, title, sizeof title);   /* for the comment at the top; the literal below holds the name */
    SjBuffer out = {0};
    sj_printf(&out, "#!/usr/bin/env python3\n\"\"\"%s\n\nMade in Argand Stage. The scene is data: change it here, or reopen\n"
                    "project.json in Argand Stage. feed() is where your own data comes in.\"\"\"\n\n"
                    "import sys\nfrom pathlib import Path\n\nsys.path.insert(0, str(Path(__file__).resolve().parent))\n"
                    "from argand_app import App  # noqa: E402\n%s\n", title, typed_count ? "from argand import Input  # noqa: E402\n" : "");
    sj_puts(&out, "# Every piece is two commands: a slot that places it and the element itself.\nSCENE = ");
    lang_literal(&out, steps, STYLE_PYTHON, "    ", false);
    sj_puts(&out, "\n\n# The live data the screen shows: each entry names the element and option it\n"
                  "# writes and where the values come from (see <argand/scene_feed.h>). Remove\n"
                  "# an entry and send your own data from feed() instead.\nLIVE = ");
    lang_literal(&out, feeds ? feeds : "[]", STYLE_PYTHON, "    ", false);
    if (typed_count) {
        sj_puts(&out, "\n\n# The screen's script, as the Gallery plays it: what is typed and pasted into\n"
                      "# the element with the focus, each from its time in microseconds.\nSCRIPT = [\n");
        for (size_t i = 0; i < typed_count; ++i) {
            sj_printf(&out, "    (%llu, \"%s\", ", (unsigned long long)typed[i].at, typed[i].paste ? "paste" : "text");
            text_literal(&out, typed[i].text, LANG_PYTHON);
            sj_puts(&out, "),\n");
        }
        sj_puts(&out, "]\nscript_next = 0\n\n\ndef feed(scene, now):\n"
                      "    \"\"\"Called before every frame, after the live data, with the scene's time in\n"
                      "    microseconds: it sends each step of the script once its time has come. A\n"
                      "    command for an existing id merges into that element, so send only what\n"
                      "    changed: scene.command(json).\"\"\"\n    global script_next\n"
                      "    while script_next < len(SCRIPT) and SCRIPT[script_next][0] <= now:\n"
                      "        _, kind, text = SCRIPT[script_next]\n"
                      "        scene.dispatch(now, Input.paste(text) if kind == \"paste\" else Input.text(text))\n"
                      "        script_next += 1\n\n\n");
    } else
        sj_puts(&out, "\n\n\ndef feed(scene, now):\n    \"\"\"Called before every frame, after the live data, with the scene's time in\n"
                      "    microseconds. A command for an existing id merges into that element, so\n"
                      "    send only what changed: scene.command(json).\"\"\"\n\n\n");
    typed_free(typed, typed_count);
    sj_puts(&out, "if __name__ == \"__main__\":\n    sys.exit(App(");
    text_literal(&out, project->name, LANG_PYTHON);
    sj_printf(&out, ", SCENE, LIVE, %d, %d, feed).main(sys.argv[1:]))\n", project->columns, project->rows);
    free(steps); free(feeds);
    return sj_take(&out);
}

static char *generate_typescript(const Project *project)
{
    char *steps = project_steps(project), *feeds = project_feeds(project), title[160];
    Typed *typed = NULL;
    size_t typed_count = 0;
    if (!steps || !script_typed(project, &typed, &typed_count)) { free(steps); free(feeds); return NULL; }
    comment_text(project->name, title, sizeof title);   /* for the comment at the top; the literal below holds the name */
    SjBuffer out = {0};
    sj_printf(&out, "// %s\n//\n// Made in Argand Stage. The scene is data: change it here, or reopen\n"
                    "// project.json in Argand Stage. feed() is where your own data comes in.\n"
                    "import type { Scene } from \"@arf-io/argand\";\nimport { run } from \"./argand_app.ts\";\n\n", title);
    sj_puts(&out, "// Every piece is two commands: a slot that places it and the element itself.\nconst scene = ");
    lang_literal(&out, steps, STYLE_TYPESCRIPT, "  ", false);
    sj_puts(&out, ";\n\n// The live data the screen shows: each entry names the element and option it\n"
                  "// writes and where the values come from (see <argand/scene_feed.h>). Remove\n"
                  "// an entry and send your own data from feed() instead.\nconst live = ");
    lang_literal(&out, feeds ? feeds : "[]", STYLE_TYPESCRIPT, "  ", false);
    if (typed_count) {
        sj_puts(&out, ";\n\n// The screen's script, as the Gallery plays it: what is typed and pasted into\n"
                      "// the element with the focus, each from its time in microseconds.\n"
                      "const script: ReadonlyArray<readonly [bigint, \"text\" | \"paste\", string]> = [\n");
        for (size_t i = 0; i < typed_count; ++i) {
            sj_printf(&out, "  [%llun, \"%s\", ", (unsigned long long)typed[i].at, typed[i].paste ? "paste" : "text");
            text_literal(&out, typed[i].text, LANG_TYPESCRIPT);
            sj_puts(&out, "],\n");
        }
        sj_puts(&out, "];\nlet scriptNext = 0;\n\n// Called before every frame, after the live data, with the scene's time in\n"
                      "// microseconds: it sends each step of the script once its time has come. A\n"
                      "// command for an existing id merges into that element, so send only what\n"
                      "// changed: stage.command(json).\nfunction feed(stage: Scene, now: bigint): void {\n"
                      "  for (const [at, kind, text] of script.slice(scriptNext)) {\n    if (at > now) break;\n"
                      "    stage.dispatch(now, { kind, text });\n    scriptNext += 1;\n  }\n}\n\n");
    } else
        sj_puts(&out, ";\n\n// Called before every frame, after the live data, with the scene's time in\n"
                      "// microseconds. A command for an existing id merges into that element, so\n"
                      "// send only what changed: stage.command(json).\nfunction feed(stage: Scene, now: bigint): void {\n  void stage;\n  void now;\n}\n\n");
    typed_free(typed, typed_count);
    sj_puts(&out, "process.exitCode = await run({ title: ");
    text_literal(&out, project->name, LANG_TYPESCRIPT);
    sj_printf(&out, ", steps: scene, live, columns: %d, rows: %d, feed });\n", project->columns, project->rows);
    free(steps); free(feeds);
    return sj_take(&out);
}

/* ---- a project of several screens ------------------------------------------ */

/* What the screens tell their program: every /out/ event the document names, once each, over as many comment lines as
 * they need. A name is written only when it holds nothing that could end or change a comment. */
static int said_put(SjBuffer *out, const char *document, const char *prefix)
{
    ArgandJson *j = NULL;
    if (argand_json_parse(NULL, (ArgandByteView){document, strlen(document)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK) return 0;
    char names[32][72];
    int count = 0, more = 0;
    for (uint32_t t = 0; t < (uint32_t)argand_json_count(j); ++t) {
        char name[72];
        if (argand_json_token(j, t)->type != ARGAND_JSON_STRING || argand_json_string(j, t, name, sizeof name, NULL) != ARGAND_RESULT_OK) continue;
        if (strncmp(name, "/out/", 5) || !name[5]) continue;
        bool plain = true, known = false;
        for (const char *p = name; *p && plain; ++p)
            plain = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("/-_.", *p);
        for (int k = 0; k < count && !known; ++k) known = !strcmp(names[k], name);
        if (!plain || known) continue;
        if (count == 32) { ++more; continue; }
        memcpy(names[count++], name, sizeof name);
    }
    argand_json_destroy(j);
    size_t column = 0;
    for (int k = 0; k < count; ++k) {
        const size_t n = strlen(names[k]);
        if (!k || column + n + 3 > 76) { sj_printf(out, "%s%s  %s", k ? ",\n" : "", prefix, names[k]); column = strlen(prefix) + 2 + n; }
        else { sj_printf(out, ", %s", names[k]); column += n + 2; }
    }
    if (count) sj_puts(out, more ? " and others\n" : "\n");
    return count;
}

/* The words above on_event, each line after the prefix of a comment of the language. first is the line that names it,
 * calls the lines that name what can be called from it. */
static void event_words(SjBuffer *out, const char *document, const char *prefix, const char *first, const char *calls)
{
    sj_printf(out, "%s%s\n", prefix, first);
    SjBuffer said = {0};
    const int count = said_put(&said, document, prefix);
    char *names = sj_take(&said);
    if (count) sj_printf(out, "%sin order. The screens tell this program:\n%s", prefix, names);
    else sj_printf(out, "%sin order. The screens tell this program nothing yet: a rule that says\n%s/out/NAME does.\n", prefix, prefix);
    free(names);
    sj_printf(out, "%sThe player itself says /project/moved when another screen has come.\n", prefix);
    for (const char *p = calls; *p;) {
        const char *end = strchr(p, '\n');
        const int n = end ? (int)(end - p) : (int)strlen(p);
        sj_printf(out, "%s%.*s\n", prefix, n, p);
        p += n + (end != NULL);
    }
}

/* What of the document is no reading: said in the comment above the program. */
static void made_up_words(SjBuffer *out, const Project *project, const char *document, const char *prefix)
{
    /* An empty line of a comment ends without a blank: gofmt takes it away. */
    int bare = (int)strlen(prefix);
    while (bare && prefix[bare - 1] == ' ') --bare;
    if (sj_yes_at(project->mock, "on") && mock_covers(project)) {
        char names[400], safe[400];
        (void)mock_names(project, names, sizeof names);
        comment_text(names, safe, sizeof safe);
        sj_printf(out, "%.*s\n%sMOCK DATA: this program starts with values that the player makes up, and they\n"
                       "%sare no readings: %s.\n"
                       "%s\"mock\" in the document turns them off, with \"on\": false.\n", bare, prefix, prefix, prefix, safe, prefix);
    }
    /* The live data that a scene makes itself, all but the time of day and what only follows other values. */
    static const char *const sources[] = {"walk", "series", "bars", "counter", "cycle", "log", "messages"};
    int count = 0;
    for (size_t i = 0; i < sizeof sources / sizeof *sources; ++i) {
        char said[40];
        snprintf(said, sizeof said, "\"source\":\"%s\"", sources[i]);
        if (!strstr(document, said)) continue;
        if (!count++) sj_printf(out, "%.*s\n%sThe screens' own live data is made up too:", bare, prefix, prefix);
        sj_printf(out, "%s %s", count > 1 ? "," : "", sources[i]);
    }
    if (count) sj_puts(out, ".\n");
}

/* A program for the player's document, on argand_project's runtime of the language. */
static char *generate_wide(const Project *project, int language)
{
    char *document = project_screens_document(project), title[160];
    if (!document) return NULL;
    comment_text(project->name, title, sizeof title);   /* for the comment at the top; the literal below holds the name */
    const int screens = project->screen_count ? project->screen_count : 1;
    char made[80];
    snprintf(made, sizeof made, "Made in Argand Stage, a project of %d screen%s.", screens, screens == 1 ? "" : "s");
    SjBuffer out = {0};
    static const char first[] = "gets what happens in the project, once each and";
    char named[80];
    snprintf(named, sizeof named, "%s %s", language == LANG_GO || language == LANG_TYPESCRIPT ? "onEvent" : "on_event", first);
    switch (language) {
    case LANG_C:
        sj_printf(&out, "/* %s\n * %s The screens are data: change\n * them here, or reopen project.json in Argand Stage. on_event() is where the\n"
                        " * program's own work comes in.\n *\n * This program reads no file, calls no address and listens on nothing.\n", title, made);
        made_up_words(&out, project, document, " * ");
        sj_puts(&out, " */\n");
        c_defines(&out, project);
        sj_puts(&out, "#define ARGAND_APP_IMPLEMENTATION\n#include \"argand_app.h\"\n\n"
                      "/* The project: its screens, what they share and the way from one to another\n * (docs/PROJECTS.md). */\nstatic const char document[] =\n");
        c_literal(&out, document, true);
        sj_puts(&out, ";\n\n/*\n");
        event_words(&out, document, " * ", named,
                    "argand_app_set(app, field, json), argand_app_raise(app, event, value, json) and\n"
                    "argand_app_go(app, screen) work from here. For data of your own that changes,\n"
                    "give main an .on_frame too: it is called before every frame.");
        sj_puts(&out, " */\nstatic void on_event(ArgandApp *app, const ArgandAppEvent *event, void *user)\n{\n    (void)app; (void)event; (void)user;\n}\n\n"
                      "int main(int argc, char **argv)\n{\n    return argand_app_main(argc, argv, &(ArgandAppOptions){.title = ");
        text_literal(&out, project->name, LANG_C);
        sj_puts(&out, ", .document = document, .on_event = on_event});\n}\n");
        break;
    case LANG_RUST:
        sj_printf(&out, "//! %s\n//!\n//! %s The screens are data:\n//! change them here, or reopen project.json in Argand Stage. on_event() is\n"
                        "//! where the program's own work comes in.\n//!\n//! This program reads no file, calls no address and listens on nothing.\n", title, made);
        made_up_words(&out, project, document, "//! ");
        sj_puts(&out, "mod argand_app;\n\nuse argand_app::{App, Event, Program};\n\n");
        sj_puts(&out, "/// The project: its screens, what they share and the way from one to another\n/// (docs/PROJECTS.md).\nconst DOCUMENT: &str = ");
        lang_literal(&out, document, STYLE_RUST, "    ", true);
        sj_puts(&out, ";\n\n");
        event_words(&out, document, "/// ", named,
                    "`app.set(field, value)?`, `app.raise(event, value, json)?` and\n`app.go(screen)?` work from here. For data of your own that changes, give\n"
                    "main's program an `.on_frame(...)` too: it is called before every frame.");
        sj_puts(&out, "fn on_event(app: &mut App, event: &Event) -> Result<(), argand::SceneError> {\n    let _ = (app, event);\n    Ok(())\n}\n\n"
                      "fn main() -> std::process::ExitCode {\n    Program::new(");
        text_literal(&out, project->name, LANG_RUST);
        sj_puts(&out, ", DOCUMENT).on_event(on_event).run()\n}\n");
        break;
    case LANG_GO:
        sj_printf(&out, "// %s\n//\n// %s The screens are data: change\n// them here, or reopen project.json in Argand Stage. onEvent() is where the\n"
                        "// program's own work comes in.\n//\n// This program reads no file, calls no address and listens on nothing.\n", title, made);
        made_up_words(&out, project, document, "// ");
        sj_puts(&out, "package main\n\nimport (\n\t\"os\"\n)\n\n");
        sj_puts(&out, "// The project: its screens, what they share and the way from one to another\n// (docs/PROJECTS.md).\nconst document = ");
        lang_literal(&out, document, STYLE_GO, "\t", true);
        sj_puts(&out, "\n\n");
        event_words(&out, document, "// ", named,
                    "app.Set(field, value), app.Raise(event, value, payload) and app.Go(screen)\nwork from here. For data of your own that changes, give main's App an OnFrame\n"
                    "too: it is called before every frame.");
        sj_puts(&out, "func onEvent(app *App, event Event) {}\n\nfunc main() {\n\tapp := &App{Title: ");
        text_literal(&out, project->name, LANG_GO);
        sj_puts(&out, ", Document: document, OnEvent: onEvent}\n\tos.Exit(app.Main(os.Args[1:]))\n}\n");
        break;
    case LANG_PYTHON:
        sj_printf(&out, "#!/usr/bin/env python3\n\"\"\"%s\n\n%s The screens are data: change\nthem here, or reopen project.json in Argand Stage. on_event() is where the\n"
                        "program's own work comes in.\n\nThis program reads no file, calls no address and listens on nothing.\n", title, made);
        made_up_words(&out, project, document, "");
        sj_puts(&out, "\"\"\"\n\n"
                        "import sys\nfrom pathlib import Path\n\nsys.path.insert(0, str(Path(__file__).resolve().parent))\n"
                        "from argand_app import ProjectApp  # noqa: E402\n\n");
        sj_puts(&out, "# The project: its screens, what they share and the way from one to another\n# (docs/PROJECTS.md).\nDOCUMENT = ");
        lang_literal(&out, document, STYLE_PYTHON, "    ", true);
        sj_puts(&out, "\n\n\n");
        event_words(&out, document, "# ", named,
                    "app.set(field, value), app.raise_event(event, value) and app.go(screen) work\nfrom here. For data of your own that changes, give ProjectApp an on_frame too: it\n"
                    "is called before every frame.");
        sj_puts(&out, "def on_event(app, event):\n    pass\n\n\nif __name__ == \"__main__\":\n    sys.exit(ProjectApp(");
        text_literal(&out, project->name, LANG_PYTHON);
        sj_puts(&out, ", DOCUMENT, on_event).main(sys.argv[1:]))\n");
        break;
    default:
        sj_printf(&out, "// %s\n//\n// %s The screens are data: change\n// them here, or reopen project.json in Argand Stage. onEvent() is where the\n"
                        "// program's own work comes in.\n//\n// This program reads no file, calls no address and listens on nothing.\n", title, made);
        made_up_words(&out, project, document, "// ");
        sj_puts(&out, "import type { App, Event } from \"./argand_app.ts\";\nimport { run } from \"./argand_app.ts\";\n\n");
        sj_puts(&out, "// The project: its screens, what they share and the way from one to another\n// (docs/PROJECTS.md).\nconst document = ");
        lang_literal(&out, document, STYLE_TYPESCRIPT, "  ", true);
        sj_puts(&out, ";\n\n");
        event_words(&out, document, "// ", named,
                    "app.set(field, value), app.raise(event, value, payload) and app.go(screen) work\nfrom here. For data of your own that changes, give run an onFrame too: it is\n"
                    "called before every frame.");
        sj_puts(&out, "function onEvent(app: App, event: Event): void {\n  void app;\n  void event;\n}\n\nprocess.exitCode = await run({ title: ");
        text_literal(&out, project->name, LANG_TYPESCRIPT);
        sj_puts(&out, ", document, onEvent });\n");
    }
    free(document);
    return sj_take(&out);
}

/* ---- the project, carried ------------------------------------------------- */

/* The project file as base64 in line comments at the end of a program, so
 * that argand-stage --import reads the program back to the same project.
 * Base64 holds no character a comment of any of the five languages treats
 * specially. Left out (and false) when the program would grow past what
 * the import reads. */
static bool carry(SjBuffer *out, const Project *project, int language)
{
    char *saved = project_save(project);
    char *encoded = saved ? base64_of((const unsigned char *)saved, strlen(saved)) : NULL;
    free(saved);
    if (!encoded) return false;
    const bool wide = project_is_wide(project);
    const char *mark = language == LANG_PYTHON ? "#" : "//";
    const size_t length = strlen(encoded);
    const size_t lines = (length + 75) / 76;
    if (out->count + length + lines * 4 + 600 > ARGAND_SCENE_IMPORT_BYTES) { free(encoded); return false; }
    sj_printf(out, "\n%s Argand Stage project this program was made from, as base64, so that\n"
                   "%s argand-stage --import opens the program as the project it was made\n"
                   "%s from. The program does not read it. %s\n"
                   "%s %s\n%s argand-project-base64 begin\n", mark, mark, mark,
              wide ? "What is changed in the document above" : "If the scene above is changed, the", mark,
              wide ? "is not in it: the import says so." : "import reads the scene's commands instead.", mark);
    for (size_t at = 0; at < length; at += 76) sj_printf(out, "%s %.*s\n", mark, (int)(length - at < 76 ? length - at : 76), encoded + at);
    sj_printf(out, "%s argand-project-base64 end\n", mark);
    free(encoded);
    return true;
}

char *codegen_program(const Project *project, int language, bool carried, bool *carries)
{
    char *text = codegen(project, language);
    if (carries) *carries = false;
    if (!text || !carried || language == LANG_JSON) return text;
    SjBuffer out = {0};
    sj_puts(&out, text);
    free(text);
    const bool done = carry(&out, project, language);
    if (carries) *carries = done;
    return sj_take(&out);
}

/* ---- one file each ----------------------------------------------------- */

/* The text of a between two markers (from the start of after, to the start of before, or the end). */
static const char *find_after(const char *text, const char *mark) { const char *at = strstr(text, mark); return at ? at + strlen(mark) : NULL; }

/* A line of a program: where it starts, the first one that is exactly line (which ends in a newline), or NULL. The
 * heading comment holds the project's name, so a name such as "package main" is never taken for the line itself. */
static const char *line_at(const char *text, const char *line)
{
    const size_t n = strlen(line);
    for (const char *at = text; at; at = strchr(at, '\n'), at = at ? at + 1 : NULL)
        if (!strncmp(at, line, n)) return at;
    return NULL;
}

/* A program and its runtime in one file, carrying the project: one file to
 * build beside the language's binding, and to import back. NULL when the
 * program is not as the generators above write it. */
char *codegen_single(const Project *project, int language, bool *carries)
{
    if (carries) *carries = false;
    if (language < LANG_C || language > LANG_TYPESCRIPT) return NULL;
    char *program = codegen(project, language);
    if (!program) return NULL;
    const char *const runtime = runtime_for(project, language);
    const bool wide = project_is_wide(project);
    SjBuffer out = {0};
    bool ok = true;
    if (language == LANG_C) {
        /* The header where it was included. */
        const char *at = line_at(program, "#include \"argand_app.h\"\n");
        ok = at != NULL;
        if (ok) {
            sj_put(&out, program, (size_t)(at - program));
            sj_puts(&out, "/* ---- argand_app.h: the runtime, in this file ---- */\n");
            sj_puts(&out, runtime);
            sj_puts(&out, "/* ---- the screen ---- */\n");
            sj_puts(&out, at + strlen("#include \"argand_app.h\"\n"));
        }
    } else if (language == LANG_RUST) {
        /* The module inline, where it was declared. */
        const char *at = line_at(program, "mod argand_app;\n");
        ok = at != NULL;
        if (ok) {
            sj_put(&out, program, (size_t)(at - program));
            sj_puts(&out, "mod argand_app {\n");
            sj_puts(&out, runtime);
            sj_puts(&out, "}\n");
            sj_puts(&out, at + strlen("mod argand_app;\n"));
        }
    } else if (language == LANG_GO) {
        /* One package clause and the runtime's imports (which hold the program's), then the program, then the runtime. */
        const char *package = line_at(program, "package main\n"), *body = package ? find_after(package, "\n)\n") : NULL;
        const char *helper = line_at(runtime, "package main\n");
        const char *imports = helper ? strstr(helper, "\nimport (\n") : NULL;
        const char *rest = imports ? find_after(imports, "\n)\n") : NULL;
        ok = package && body && helper && imports && rest;
        if (ok) {
            sj_put(&out, program, (size_t)(package - program));
            sj_put(&out, helper, (size_t)(rest - helper));
            sj_puts(&out, body);
            sj_puts(&out, "\n// ---- argand_app.go: the runtime, in this file ----\n\n");
            sj_put(&out, runtime, (size_t)(helper - runtime));
            sj_puts(&out, rest[0] == '\n' ? rest + 1 : rest);
        }
    } else if (language == LANG_PYTHON) {
        /* The runtime after the program's first import, in place of the import of its file. */
        const char *const reach = wide ? "from pathlib import Path\n\nsys.path.insert(0, str(Path(__file__).resolve().parent))\n"
                                         "from argand_app import ProjectApp  # noqa: E402\n"
                                       : "from pathlib import Path\n\nsys.path.insert(0, str(Path(__file__).resolve().parent))\n"
                                         "from argand_app import App  # noqa: E402\n";
        const char *at = strstr(program, reach);
        ok = at != NULL;
        if (ok) {
            sj_put(&out, program, (size_t)(at - program));
            sj_puts(&out, "\n# ---- argand_app.py: the runtime, in this file ----\n\n");
            sj_puts(&out, runtime);
            sj_puts(&out, "\n\n# ---- the screen ----\n");
            sj_puts(&out, at + strlen(reach));
        }
    } else {
        /* The runtime's imports name Scene already. */
        const char *const reach = wide ? "import type { App, Event } from \"./argand_app.ts\";\nimport { run } from \"./argand_app.ts\";\n"
                                       : "import type { Scene } from \"@arf-io/argand\";\nimport { run } from \"./argand_app.ts\";\n";
        const char *at = strstr(program, reach);
        ok = at != NULL;
        if (ok) {
            sj_put(&out, program, (size_t)(at - program));
            sj_puts(&out, "// ---- argand_app.ts: the runtime, in this file ----\n\n");
            sj_puts(&out, runtime);
            sj_puts(&out, "\n// ---- the screen ----\n");
            sj_puts(&out, at + strlen(reach));
        }
    }
    free(program);
    if (!ok) { free(sj_take(&out)); return NULL; }
    const bool done = carry(&out, project, language);
    if (carries) *carries = done;
    return sj_take(&out);
}

char *codegen(const Project *project, int language)
{
    if (project_is_wide(project) && language >= LANG_C && language <= LANG_TYPESCRIPT) return generate_wide(project, language);
    switch (language) {
    case LANG_C: return generate_c(project);
    case LANG_RUST: return generate_rust(project);
    case LANG_GO: return generate_go(project);
    case LANG_PYTHON: return generate_python(project);
    case LANG_TYPESCRIPT: return generate_typescript(project);
    case LANG_JSON: {
        char *document = project_is_wide(project) ? project_screens_document(project) : project_document(project);
        char *pretty = document ? sj_pretty(document, 2) : NULL;
        free(document);
        return pretty;
    }
    default: return NULL;
    }
}

/* ---- the build files ------------------------------------------------------ */

static char *cargo_toml(const char *name)
{
    SjBuffer out = {0};
    sj_printf(&out, "[package]\nname = \"%s\"\nversion = \"0.1.0\"\nedition = \"2021\"\nrust-version = \"1.82\"\npublish = false\n\n"
                    "[[bin]]\nname = \"%s\"\npath = \"src/main.rs\"\n\n"
                    "[dependencies]\n# The Argand Rust binding: bindings/rust of the SDK, or an unpacked\n"
                    "# argand-0.6.0.crate, at this path (see README.md).\n"
                    "argand = { version = \"=0.6.0\", path = \"argand-0.6.0\", features = [\"graph\", \"spatial\", \"simulation\", \"posix-host\"] }\n",
              name, name);
    return sj_take(&out);
}

static char *go_mod(const char *name)
{
    SjBuffer out = {0};
    sj_printf(&out, "module %s\n\ngo 1.23\n\nrequire github.com/arf-io/argand/bindings/go v0.6.0\n", name);
    return sj_take(&out);
}

static char *pyproject(const char *name)
{
    SjBuffer out = {0};
    sj_printf(&out, "[project]\nname = \"%s\"\nversion = \"0.1.0\"\nrequires-python = \">=3.10\"\n"
                    "dependencies = [\"argand==0.6.0\"]\n\n[tool.setuptools]\npy-modules = [\"main\", \"argand_app\"]\n", name);
    return sj_take(&out);
}

static char *package_json(const char *name)
{
    SjBuffer out = {0};
    sj_printf(&out, "{\n  \"name\": \"%s\",\n  \"version\": \"0.1.0\",\n  \"private\": true,\n  \"type\": \"module\",\n"
                    "  \"engines\": { \"node\": \">=24\" },\n  \"scripts\": { \"start\": \"node main.ts\" },\n"
                    "  \"dependencies\": { \"@arf-io/argand\": \"0.6.0\" }\n}\n", name);
    return sj_take(&out);
}

static bool write_file(const char *directory, const char *name, const char *text)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", directory, name);
    FILE *file = fopen(path, "w");
    if (!file) return false;
    const bool ok = fputs(text, file) >= 0;
    return fclose(file) == 0 && ok;
}

static bool make_directory(const char *path)
{
    char partial[1024];
    snprintf(partial, sizeof partial, "%s", path);
    for (char *p = partial + 1; *p; ++p)
        if (*p == '/') {
            *p = 0;
            if (mkdir(partial, 0777) && errno != EEXIST) return false;
            *p = '/';
        }
    return !mkdir(partial, 0777) || errno == EEXIST;
}

/* ---- the README ------------------------------------------------------------ */

void md_text(SjBuffer *out, const char *text)
{
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        int n;
        const uint32_t code = code_point(p, &n);
        if (project_code_unsafe(code)) sj_puts(out, "?");
        /* What opens Markdown or HTML inside a line; the text never starts a line, so list and heading marks stay. */
        else if (code < 0x80 && strchr("\\`*_[]<>&|~", (int)code)) sj_printf(out, "\\%c", (int)code);
        else sj_put(out, (const char *)p, (size_t)n);
        p += n;
    }
}

void md_code(SjBuffer *out, const char *text)
{
    /* A fence of one more backtick than the longest run inside, and a space inside it when the text starts or ends
     * with a backtick or a space, as Markdown takes them. */
    size_t longest = 0, run = 0;
    for (const char *p = text; *p; ++p) {
        run = *p == '`' ? run + 1 : 0;
        if (run > longest) longest = run;
    }
    const size_t n = strlen(text);
    const bool pad = n && (text[0] == '`' || text[n - 1] == '`' || text[0] == ' ' || text[n - 1] == ' ');
    for (size_t k = 0; k <= longest; ++k) sj_puts(out, "`");
    if (pad) sj_puts(out, " ");
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        int length;
        const uint32_t code = code_point(p, &length);
        if (project_code_unsafe(code)) sj_puts(out, "?");
        else sj_put(out, (const char *)p, (size_t)length);
        p += length;
    }
    if (pad) sj_puts(out, " ");
    for (size_t k = 0; k <= longest; ++k) sj_puts(out, "`");
}

void md_safe(SjBuffer *out, const char *text)
{
    /* What GitHub's Markdown makes a link by itself: an address with a scheme, one starting www., an e-mail. */
    bool link = strstr(text, "://") || strchr(text, '@');
    for (const char *p = text; !link && *p; ++p)
        link = (p == text || !((p[-1] >= 'a' && p[-1] <= 'z') || (p[-1] >= 'A' && p[-1] <= 'Z') || (p[-1] >= '0' && p[-1] <= '9'))) &&
               (p[0] == 'w' || p[0] == 'W') && (p[1] == 'w' || p[1] == 'W') && (p[2] == 'w' || p[2] == 'W') && p[3] == '.';
    if (link) md_code(out, text);
    else md_text(out, text);
}

/* Files one screen carries, and where they came from; where names the screen, or "". */
static bool readme_files(SjBuffer *out, const Project *project, const char *where, bool heading)
{
    for (int k = 0; k < project->command_count; ++k) {
        char op[32], id[64], from[400];
        command_op_id(project->commands[k], op, sizeof op, id, sizeof id);
        if (!project_source_get(project, id, from, sizeof from)) continue;
        if (!heading) sj_printf(out, "## Files it carries\n\nThe %s these files in %s scene document (as base64):\n\n", where[0] ? "screens hold" : "screen holds", where[0] ? "their" : "its");
        heading = true;
        /* The id and op are of their alphabets (project_load); where it came from is text from a file. */
        sj_printf(out, "- `%s` (%s%s%s): ", id, op, where[0] ? ", on " : "", where);
        md_code(out, from);
        sj_puts(out, ".\n");
    }
    return heading;
}

/* The first part of the README of a project of several screens. */
static bool readme_wide(SjBuffer *out, const Project *project, const char *name)
{
    const int screens = project->screen_count ? project->screen_count : 1;
    sj_printf(out, "\n\nMade in Argand Stage. The same project of %d screen%s as a program in five languages:\n"
                   "C, Rust, Go, Python and TypeScript, each the document of the screens on that\n"
                   "language's Argand binding, with a terminal host. All five draw the same cells.\n\n"
                   "| File | What |\n|---|---|\n"
                   "| `project.json` | Argand Stage project: reopen it with `argand-stage project.json`. |\n"
                   "| `scene.json` | The compiled document of the screens (`argand.screens.v1`), for any program on `<argand/scene_project.h>`. |\n"
                   "| `c/` | `main.c`, the one-header runtime `argand_app.h` and a CMake file. |\n"
                   "| `rust/` | `src/main.rs`, the runtime `src/argand_app.rs` and `Cargo.toml`. |\n"
                   "| `go/` | `main.go`, the runtime `argand_app.go` and `go.mod`. |\n"
                   "| `python/` | `main.py`, the runtime `argand_app.py` and `pyproject.toml`. |\n"
                   "| `typescript/` | `main.ts`, the runtime `argand_app.ts` and `package.json`, for Node 24 or later. |\n"
                   "| `single/` | Each program in one file with its runtime: `%s.c`, `.rs`, `.go`, `.py` and `.ts`. |\n\n",
              screens, screens == 1 ? "" : "s", name);
    sj_printf(out, "Every program draws the screens at %d x %d, centred in the terminal, and goes from\n"
                   "one to another as the project says. Keys, text, paste, the pointer and the wheel\n"
                   "reach the screen in view; Ctrl+C copies, Ctrl+Q leaves. The programs read no file,\n"
                   "call no address and listen on nothing.\n\n"
                   "`on_event()` in each main file gets what the screens tell the program, and from it the\n"
                   "program works on the project:\n\n"
                   "| | Set a shared field | Raise an event | Go to a screen |\n|---|---|---|---|\n"
                   "| C | `argand_app_set(app, \"field\", \"14.2\")` | `argand_app_raise(app, \"/app/in\", 1, NULL)` | `argand_app_go(app, \"screen\")` |\n"
                   "| Rust | `app.set(\"field\", 14.2)?` | `app.raise(\"/app/in\", 1.0, None)?` | `app.go(\"screen\")?` |\n"
                   "| Go | `app.Set(\"field\", 14.2)` | `app.Raise(\"/app/in\", 1, nil)` | `app.Go(\"screen\")` |\n"
                   "| Python | `app.set(\"field\", 14.2)` | `app.raise_event(\"/app/in\", 1)` | `app.go(\"screen\")` |\n"
                   "| TypeScript | `app.set(\"field\", 14.2)` | `app.raise(\"/app/in\", 1)` | `app.go(\"screen\")` |\n\n"
                   "A program can also give an `on_frame()`, which is called before every frame.\n\n", project->columns, project->rows);
    sj_puts(out, "Every program also runs without a terminal: `[--events FILE] [--seconds S] [--fps N]\n"
                 "[--dump PATH]` plays S seconds at N frames a second (60 by default) and writes the\n"
                 "last frame, one line per cell (`x y scalar fg bg lead`, and a seventh number where\n"
                 "letters are bold, italic, underlined or struck). FILE says what happens when, a line\n"
                 "each, in milliseconds:\n\n```text\nat 1200 key b\nat 1400 dump in-the-move.cells\nat 2000 click 40 12\nat 2500 dump after.cells\n```\n\n"
                 "There every clock shows midnight, 1 January 1970, plus the project's time, so every\n"
                 "language writes the same files, frames in the middle of a move too, and\n"
                 "`argand-stage project.json --events FILE` writes them as well.\n\n");
    if (mock_covers(project)) {
        char names[400];
        (void)mock_names(project, names, sizeof names);
        sj_puts(out, sj_yes_at(project->mock, "on") ? "**The programs start with mock data.** " : "Every program can show mock data: `--mock`. ");
        sj_puts(out, "These values are then made up and are\nno readings: ");
        md_safe(out, names);
        sj_puts(out, ".\n`--seed N` makes up others, the same for the same number in every language, and\n`--case NAME` shows an awkward case: `");
        int count;
        (void)flow_case_at("", &count);
        for (int i = 0; i < count; ++i) sj_printf(out, "%s%s", i ? "`, `" : "", flow_case_name(i));
        sj_puts(out, "`.\nWhile they do, the window's title and a line after the end say so.\n\n");
    }
    bool heading = false, typed = false;
    for (int i = 0; i < screens; ++i) {
        Project other;
        const bool here = !project->screen_count || i == project->screen_at;
        if (!here && !project_screen_read(project, i, &other)) return false;
        const Project *one = here ? project : &other;
        heading = readme_files(out, one, project->screen_count ? project->screens[i].id : "", heading);
        typed = typed || one->script;
        if (!here) project_clear(&other);
    }
    if (typed) sj_puts(out, "\nSome of the screens came with keys that the Gallery types into them. A project of\n"
                            "several screens does not type by itself; give them in an events file (`at 500 text hello`).\n\n");
    return heading;
}

static char *readme_for(const Project *project, const char *name)
{
    SjBuffer out = {0};
    bool heading = false;
    sj_puts(&out, "# ");
    md_safe(&out, project->name);
    if (project_is_wide(project)) heading = readme_wide(&out, project, name);
    else {
        sj_printf(&out, "\n\nMade in Argand Stage. The same screen as a program in five languages: C, Rust,\n"
                        "Go, Python and TypeScript, each the scene document and its live data on that\n"
                        "language's Argand binding, with a terminal host. All five draw the same cells.\n\n"
                        "| File | What |\n|---|---|\n"
                        "| `project.json` | Argand Stage project: reopen it with `argand-stage project.json`. |\n"
                        "| `scene.json` | The compiled scene document, for any Argand scene host. |\n"
                        "| `c/` | `main.c`, the one-header runtime `argand_app.h` and a CMake file. |\n"
                        "| `rust/` | `src/main.rs`, the runtime `src/argand_app.rs` and `Cargo.toml`. |\n"
                        "| `go/` | `main.go`, the runtime `argand_app.go` and `go.mod`. |\n"
                        "| `python/` | `main.py`, the runtime `argand_app.py` and `pyproject.toml`. |\n"
                        "| `typescript/` | `main.ts`, the runtime `argand_app.ts` and `package.json`, for Node 24 or later. |\n"
                        "| `single/` | Each program in one file with its runtime: `%s.c`, `.rs`, `.go`, `.py` and `.ts`. |\n\n",
                  name);
        sj_printf(&out, "Every program draws the screen at %d x %d, centred in the terminal. Keys, text,\n"
                        "paste, the pointer and the wheel reach the screen; Ctrl+C copies, Ctrl+Q leaves. `feed()` in each\n"
                        "main file runs before every frame, after the live data: send scene commands from\n"
                        "it to show your own data.\n\n", project->columns, project->rows);
        sj_puts(&out, "Every program also runs without a terminal: `--seconds S [--fps N] [--dump PATH]`\n"
                      "plays S seconds at N frames a second (60 by default) and writes the last frame,\n"
                      "one line per cell (`x y scalar fg bg lead`, and a seventh number where letters are\n"
                      "bold, italic, underlined or struck). There the live data's clock shows\n"
                      "midnight, 1 January 1970, plus the screen's time, so every language writes the\n"
                      "same file, and `argand-stage project.json --scene-dump PATH --scene-seconds S\n"
                      "--scene-fps 60` writes it too.\n\n");
        heading = readme_files(&out, project, "", false);
    }
    if (heading) sj_puts(&out, "\nThe fonts of the tdfiglet collection are not part of the Argand SDK, and the\n"
                              "collection does not state their licence.\n\n");
    sj_puts(&out, "Each needs the Argand C SDK installed (with the graph, spatial, simulation and\n"
                  "POSIX host components); `/path/to/argand-install` below is where it is, and\n"
                  "`/path/to/argand` the SDK's source tree, for the bindings.\n\n");
    sj_printf(&out, "## C\n\n```sh\ncmake -S c -B c/build -DCMAKE_PREFIX_PATH=/path/to/argand-install\ncmake --build c/build\n./c/build/%s\n```\n\n", name);
    sj_printf(&out, "## Rust\n\n`Cargo.toml` finds the binding at `rust/argand-0.6.0`: link or copy the SDK's\n"
                    "`bindings/rust` there (or unpack `argand-0.6.0.crate`). It builds against the\n"
                    "installed C SDK and needs libclang.\n\n```sh\nln -s /path/to/argand/bindings/rust rust/argand-0.6.0\n"
                    "ARGAND_SDK_PREFIX=/path/to/argand-install cargo run --release --manifest-path rust/Cargo.toml\n```\n\n");
    sj_printf(&out, "## Go\n\nThe binding uses cgo; `argand-config` prints the flags and build tags for the\ninstalled SDK.\n\n"
                    "```sh\ncd go\ngo mod edit -replace=github.com/arf-io/argand/bindings/go=/path/to/argand/bindings/go\n"
                    "go run github.com/arf-io/argand/bindings/go/cmd/argand-config -prefix /path/to/argand-install \\\n"
                    "    -components posix_host,graph,spatial,simulation > cgo.env\n. ./cgo.env\n"
                    "go build -tags \"$ARGAND_GO_TAGS\" -o %s .\n./%s\n```\n\n", name, name);
    sj_puts(&out, "## Python\n\nBuild the binding's wheel against the installed SDK, then run the script.\n\n"
                  "```sh\npython3 -m venv .venv\nARGAND_SDK_PREFIX=/path/to/argand-install ARGAND_PYTHON_COMPONENTS=posix_host,graph,spatial,simulation \\\n"
                  "    .venv/bin/pip install /path/to/argand/bindings/python\n.venv/bin/python python/main.py\n```\n\n");
    sj_puts(&out, "## TypeScript\n\nThe program runs under Node 24 or later on the WebAssembly binding\n"
                  "(`@arf-io/argand`); build it as `bindings/typescript/README.md` says, then:\n\n"
                  "```sh\ncd typescript\nnpm install /path/to/argand/bindings/typescript\nnode main.ts\n```\n");
    return sj_take(&out);
}

/* The project with its mock data on or off: the copy lends all but what it says of mock data. */
static bool mock_put_as(const Project *project, bool on, Project *copy)
{
    *copy = *project;
    copy->mock = project->mock ? sj_dup(project->mock) : NULL;
    return (copy->mock || !project->mock) && mock_say(copy, on, 0, NULL);
}

char *codegen_shown(const Project *project, int language)
{
    if (!sj_yes_at(project->mock, "on")) return codegen(project, language);
    Project copy;
    char *text = mock_put_as(project, mock_alone(project, NULL, 0) > 0, &copy) ? codegen(&copy, language) : NULL;
    free(copy.mock);
    return text;
}

bool codegen_export_as(const Project *project, bool mock, const char *directory, char *message, size_t capacity)
{
    Project copy;
    const bool made = mock_put_as(project, mock, &copy), ok = made && codegen_export(&copy, directory, message, capacity);
    if (!made) snprintf(message, capacity, "out of memory");
    free(copy.mock);
    if (!ok || !mock_covers(project)) return ok;
    const size_t n = strlen(message);
    if (mock) snprintf(message + n, capacity - n, "; the programs start with mock data, and say so");
    else if (sj_yes_at(project->mock, "on")) snprintf(message + n, capacity - n, "; the programs start without the mock data, and show it with --mock");
    return ok;
}

bool codegen_export(const Project *project, const char *directory, char *message, size_t capacity)
{
    char name[64], path[1024];
    name_slug(project->name, name, sizeof name);
    static const char *const subdirectories[] = {"c", "rust/src", "go", "python", "typescript"};
    for (size_t i = 0; i < sizeof subdirectories / sizeof subdirectories[0]; ++i) {
        snprintf(path, sizeof path, "%s/%s", directory, subdirectories[i]);
        if (!make_directory(path)) {
            snprintf(message, capacity, "cannot create %s", path);
            return false;
        }
    }
    char *saved = project_save(project), *document = codegen(project, LANG_JSON), *readme = readme_for(project, name);
    /* Each program carries the project, for --import. */
    bool carried[5];
    char *c = codegen_program(project, LANG_C, true, &carried[0]), *cmake = generate_cmake(project);
    char *rust = codegen_program(project, LANG_RUST, true, &carried[1]), *cargo = cargo_toml(name);
    char *go = codegen_program(project, LANG_GO, true, &carried[2]), *mod = go_mod(name);
    char *python = codegen_program(project, LANG_PYTHON, true, &carried[3]), *project_toml = pyproject(name);
    char *typescript = codegen_program(project, LANG_TYPESCRIPT, true, &carried[4]), *package = package_json(name);
    /* And each as one file: the program with its runtime, carrying the project. */
    static const char *const single_ext[5] = {"c", "rs", "go", "py", "ts"};
    char *single[5];
    bool single_carried[5];
    for (int k = 0; k < 5; ++k) single[k] = codegen_single(project, LANG_C + k, &single_carried[k]);
    const bool all_carry = carried[0] && carried[1] && carried[2] && carried[3] && carried[4] && single_carried[0] && single_carried[1] &&
                           single_carried[2] && single_carried[3] && single_carried[4];
    char rust_dir[1024], rust_src[1024], go_dir[1024], python_dir[1024], ts_dir[1024], c_dir[1024];
    snprintf(c_dir, sizeof c_dir, "%s/c", directory);
    snprintf(rust_dir, sizeof rust_dir, "%s/rust", directory);
    snprintf(rust_src, sizeof rust_src, "%s/rust/src", directory);
    snprintf(go_dir, sizeof go_dir, "%s/go", directory);
    snprintf(python_dir, sizeof python_dir, "%s/python", directory);
    snprintf(ts_dir, sizeof ts_dir, "%s/typescript", directory);
    const bool made = saved && document && readme && c && cmake && rust && cargo && go && mod && python && project_toml && typescript &&
                      package && single[0] && single[1] && single[2] && single[3] && single[4];
    bool ok = made &&
              write_file(directory, "project.json", saved) && write_file(directory, "scene.json", document) &&
              write_file(directory, "README.md", readme) &&
              write_file(c_dir, "main.c", c) && write_file(c_dir, "CMakeLists.txt", cmake) &&
              write_file(c_dir, "argand_app.h", runtime_for(project, LANG_C)) &&
              write_file(rust_src, "main.rs", rust) && write_file(rust_src, "argand_app.rs", runtime_for(project, LANG_RUST)) &&
              write_file(rust_dir, "Cargo.toml", cargo) &&
              write_file(go_dir, "main.go", go) && write_file(go_dir, "argand_app.go", runtime_for(project, LANG_GO)) &&
              write_file(go_dir, "go.mod", mod) &&
              write_file(python_dir, "main.py", python) && write_file(python_dir, "argand_app.py", runtime_for(project, LANG_PYTHON)) &&
              write_file(python_dir, "pyproject.toml", project_toml) &&
              write_file(ts_dir, "main.ts", typescript) && write_file(ts_dir, "argand_app.ts", runtime_for(project, LANG_TYPESCRIPT)) &&
              write_file(ts_dir, "package.json", package);
    char single_dir[1024];
    snprintf(single_dir, sizeof single_dir, "%s/single", directory);
    ok = ok && make_directory(single_dir);
    for (int k = 0; ok && k < 5; ++k) {
        char file[96];
        snprintf(file, sizeof file, "%s.%s", name, single_ext[k]);
        ok = single[k] && write_file(single_dir, file, single[k]);
    }
    for (int k = 0; k < 5; ++k) free(single[k]);
    free(saved); free(document); free(readme); free(c); free(cmake); free(rust); free(cargo);
    free(go); free(mod); free(python); free(project_toml); free(typescript); free(package);
    /* A Gallery screen: its feed comes with it, in every language it is written in. */
    const char *feed_names[8], *feed_texts[8];
    const int feeds = ok && project->feed[0] ? example_feed_sources(project->feed, feed_names, feed_texts, 8) : 0;
    if (feeds) {
        snprintf(path, sizeof path, "%s/feed", directory);
        ok = make_directory(path);
        for (int k = 0; ok && k < feeds; ++k) ok = write_file(path, feed_names[k], feed_texts[k]);
        SjBuffer note = {0};
        const bool needs = example_needs_feed(project->feed);
        sj_printf(&note, "\n## The feed\n\nThis is the Gallery's `%s`. Its feed, the code that keeps it supplied with live data%s, is in `feed/` (",
                  project->feed, needs ? " and registers formulas the document names" : "");
        for (int k = 0; k < feeds; ++k) sj_printf(&note, "%s`%s`", k ? ", " : "", feed_names[k]);
        sj_printf(&note, "), as it runs in the Gallery, on the Gallery's exhibit runtime. The programs above play the document without it: %s\n",
                  needs ? "they cannot load it until the feed's formulas are registered, as the Gallery's player does." :
                          "the screen draws and moves as the document says, and the live data arrives when the feed runs beside it.");
        char *text = sj_take(&note);
        snprintf(path, sizeof path, "%s/README.md", directory);
        FILE *file = ok && text ? fopen(path, "a") : NULL;
        ok = file && fputs(text, file) >= 0;
        if (file && fclose(file)) ok = false;
        free(text);
    }
    if (ok && !all_carry)
        snprintf(message, capacity, "exported to %s; the programs are too large to carry the project, so --import reads their scene commands", directory);
    else if (ok) snprintf(message, capacity, "exported to %s", directory);
    else if (!made) {
        /* Nothing could be written: say why, from what was not made. */
        char *raw = project_is_wide(project) ? project_screens_document(project) : project_document(project);
        const bool valid = raw && sj_valid(raw);
        free(raw);
        snprintf(message, capacity, "could not export to %s: %s", directory,
                 !valid ? "the scene document the project compiles to is not valid JSON" : "a program could not be made from it (out of memory)");
    } else snprintf(message, capacity, "could not write to %s", directory);
    return ok;
}
