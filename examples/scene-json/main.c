/* Scene JSON: feed a JSON document to an ArgandScene and render it.
 *
 *   scene_json FILE [--time MS] [--size CxR] [--dump PATH] [--info PATH]
 *              [--log PATH] [--help-doc PATH] [--snapshot PATH] [--restore PATH]
 *              [--pack PATH]...
 *   scene_json FILE --check [--time MS] [--size CxR] [--pack PATH]...
 *   scene_json --test FILE... [--keep] [--now FOLDER] [--pack PATH]...
 *   scene_json --watch FILE [--test FILE...] [--time MS] [--size CxR] [--restore PATH] [--dump PATH] [--pack PATH]...
 *
 * FILE holds an array of steps, or {"size":[C,R], "timeUs":N, "steps":[...]}.
 * A step is one command object, an array of commands (one transaction) or
 * {"advance": microseconds} or {"click": [column, row]} (a primary press and
 * release at the current time, routed through the rendered frame), or input
 * at the current time: {"move": [column, row]}, {"press": [column, row]},
 * {"release": [column, row]}, {"text": "..."}, {"paste": "..."} or
 * {"key": "enter", "modifiers": ["shift"]} (or a code and bits), or {"render": true} to publish a frame
 * there (as examples that publish partway). A step that is none of these is refused. --chunk N commits advances every N
 * value steps (the catalog uses 240). An advance step past
 * the sample time ends the script there, so one document plays a scripted
 * input to any sample time. With
 * --restore the scene starts from a snapshot file instead of empty, and the
 * document's steps run after it. After the steps the scene advances to --time
 * (milliseconds) or timeUs, renders at the size, and writes the requested
 * outputs: --dump writes "x y scalar fg bg" per cell (--dump-style lead
 * writes glyphless cells as spaces in their background), and two numbers more
 * for bold, italic, underlined and struck letters (screen.h), --info the scene
 * description, --log one {"ok","error"} record per step, --help-doc the
 * vocabulary, --snapshot the scene snapshot. Without --dump the frame goes
 * to stdout as ANSI. --pack registers a component pack (docs/PACKS.md) before
 * the steps run, so they can place its components with the place op.
 *
 * --check names the parts that the document has and the picture does not show, and ends with 1 when there is one.
 *
 * --test plays tests of screens without a terminal (check.c, docs/areas/scene-tests.md): it says what holds and ends
 * with 1 when something does not and with 2 when a file is no test. --keep writes the pictures a test names; --now
 * writes those that differ into a folder, as they are now.
 *
 * --watch runs the document in the terminal and takes it again each time its file is saved (watch.c, the same page).
 * Tests named with it run after each save. --time stands still at that moment, and --dump writes the last screen when
 * Ctrl+Q ends it.
 *
 * The runner registers the stock vocabulary, whose callbacks include the
 * widget looks "rule-hue", "segment-hue", "bar-ink" and "pulse-fill"
 * (<argand/widget_look.h>). streams/ registers every stream's formulas, compiled from the examples'
 * own sources, so a document draws what those examples draw.
 */
#include "check.h"
#include "document.h"
#include "screen.h"
#include "runner_streams.h"
#ifdef RUNNER_TERMINAL
#include "watch.h"
#endif

#include <argand/present.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_file(const char *path, ArgandByteView bytes)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const int ok = fwrite(bytes.data, 1, bytes.count, f) == bytes.count;
    return fclose(f) == 0 && ok;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static int dump(const ArgandFrame *frame, bool lead, const char *path)
{
    size_t length;
    char *cells = screen_cells(frame, lead, &length);
    const int ok = cells && write_file(path, (ArgandByteView){cells, length});
    free(cells);
    return ok;
}

typedef struct Log { ArgandJsonWriter *writer; bool shown; int failures; } Log;     /* shown: refusals go to stderr too */

static void step_done(void *user, uint32_t step, ArgandResult r, const char *why)
{
    Log *log = user;
    (void)step;
    argand_json_write_begin(log->writer, '{');
    argand_json_write_key(log->writer, "ok");
    argand_json_write_bool(log->writer, r == ARGAND_RESULT_OK);
    argand_json_write_key(log->writer, "error");
    argand_json_write_text(log->writer, r ? why : "");
    argand_json_write_end(log->writer);
    if (!r) return;
    log->failures++;
    if (log->shown) fprintf(stderr, "scene_json: step failed: %s\n", why);
}

static const char usage[] =
    "usage: scene_json FILE [--time MS] [--size CxR] [--dump PATH] [--dump-style lead] [--info PATH] [--log PATH]\n"
    "                  [--help-doc PATH] [--snapshot PATH] [--restore PATH] [--chunk N] [--pack PATH]...\n"
    "       scene_json FILE --check [--time MS] [--size CxR] [--chunk N] [--pack PATH]...\n"
    "       scene_json --test FILE... [--keep] [--now FOLDER] [--chunk N] [--pack PATH]...\n"
    "       scene_json --watch FILE [--test FILE...] [--time MS] [--size CxR] [--dump PATH] [--restore PATH]\n"
    "                  [--chunk N] [--pack PATH]...\n";

static bool one_of(const char *word, const char *const *words, size_t count)
{
    for (size_t i = 0; i < count; i++) if (!strcmp(word, words[i])) return true;
    return false;
}

static void blank_told(void *user, const char *id, const char *line)
{
    (void)id;
    printf("%s: %s\n", (const char *)user, line);
}

/* The worst of the tests: 2 for one that is none, 1 for one that does not hold. */
static int run_tests(const SceneCheck *check, const char *const *files, int count)
{
    int worst = 0;
    for (int i = 0; i < count; i++) {
        SceneChecked checked;
        const int code = scene_check(check, files[i], &checked);
        if (code > worst) worst = code;
    }
    return worst;
}

int main(int argc, char **argv)
{
    const char **files = malloc((size_t)(argc > 0 ? argc : 1) * sizeof *files);
    int file_count = 0, test_from = 0;          /* the files after --test are tests */
    bool test = false, keep = false, watch = false, check = false;
    const char *now = NULL, *no_test = NULL, *no_watch = NULL;      /* the last flag that means nothing with --test, and with --watch */
    if (!files) return 1;
    const char *restore_path = NULL;
    ScenePack packs[32];
    int pack_count = 0;
    const char *dump_path = NULL, *info_path = NULL, *log_path = NULL, *help_path = NULL, *snap_path = NULL;
    long long time_ms = -1;
    uint32_t chunk = 0;
    ArgandCellSize size = {80, 24};
    bool size_given = false, lead_style = false;
    for (int i = 1; i < argc; i++) {
        const bool more = i + 1 < argc;
        static const char *const of_tests[] = {"--test", "--chunk", "--pack", "--keep", "--now"}, *const of_watch[] = {"--test", "--chunk", "--pack", "--watch", "--time", "--size", "--dump", "--restore"};
        if (argv[i][0] == '-' && !one_of(argv[i], of_tests, sizeof of_tests / sizeof *of_tests)) no_test = argv[i];
        if (argv[i][0] == '-' && !one_of(argv[i], of_watch, sizeof of_watch / sizeof *of_watch)) no_watch = argv[i];
        if (!strcmp(argv[i], "--time") && more) {
            char *end;
            time_ms = strtoll(argv[++i], &end, 10);
            if (end == argv[i] || *end || time_ms < 0 || time_ms > 9007199254740) { fputs("scene_json: --time MS, a whole number of milliseconds\n", stderr); return 2; }
        }
        else if (!strcmp(argv[i], "--size") && more) {
            unsigned c, r;
            int used = 0;
            if (sscanf(argv[++i], "%ux%u%n", &c, &r, &used) != 2 || argv[i][used] || !scene_size_valid(c, r)) {
                fputs("scene_json: --size CxR, each from 1 to 4096\n", stderr);
                return 2;
            }
            size = (ArgandCellSize){c, r};
            size_given = true;
        } else if (!strcmp(argv[i], "--dump") && more) dump_path = argv[++i];
        else if (!strcmp(argv[i], "--info") && more) info_path = argv[++i];
        else if (!strcmp(argv[i], "--log") && more) log_path = argv[++i];
        else if (!strcmp(argv[i], "--help-doc") && more) help_path = argv[++i];
        else if (!strcmp(argv[i], "--snapshot") && more) snap_path = argv[++i];
        else if (!strcmp(argv[i], "--restore") && more) restore_path = argv[++i];
        else if (!strcmp(argv[i], "--chunk") && more) chunk = (uint32_t)atoll(argv[++i]);
        else if (!strcmp(argv[i], "--dump-style") && more) lead_style = !strcmp(argv[++i], "lead");
        else if (!strcmp(argv[i], "--pack") && more && pack_count < 32) packs[pack_count++] = (ScenePack){.path = argv[++i]};
        else if (!strcmp(argv[i], "--test")) { test = true; test_from = file_count; }
        else if (!strcmp(argv[i], "--watch")) watch = true;
        else if (!strcmp(argv[i], "--check")) check = true;
        else if (!strcmp(argv[i], "--keep")) keep = true;
        else if (!strcmp(argv[i], "--now") && more) now = argv[++i];
        else if (argv[i][0] != '-') files[file_count++] = argv[i];
        else { fprintf(stderr, "scene_json: unexpected argument %s\n", argv[i]); return 2; }
    }
    const SceneSetup setup = {.extend = register_streams, .chunk = chunk, .packs = packs, .pack_count = pack_count, .restore = restore_path};
    const bool one_file = file_count == 1 || (watch && test && test_from == 1 && file_count > 1);
    if (!file_count || (!test && (keep || now)) || ((watch || !test) && !one_file)) { fputs(usage, stderr); return 2; }
    const char *const other = watch ? no_watch : test ? no_test : NULL;
    if (other) { fprintf(stderr, "scene_json: %s means nothing with %s\n", other, watch ? "--watch" : "--test"); return 2; }
    for (int k = 0; k < pack_count; k++)
        if (!(packs[k].data = scene_file_read(packs[k].path, &packs[k].length))) { fprintf(stderr, "scene_json: pack %s: cannot read it\n", packs[k].path); return 1; }
    if (watch) {
#ifdef RUNNER_TERMINAL
        const SceneWatch options = {.file = files[0], .setup = setup, .size = size_given ? size : (ArgandCellSize){0}, .hold_us = time_ms < 0 ? -1 : (double)time_ms * 1000,
                                    .tests = files + 1, .test_count = file_count - 1, .dump = dump_path};
        const int code = scene_watch(&options);
        free(files);
        return code;
#else
        fputs("scene_json: --watch needs the terminal host, and this build has none\n", stderr);
        return 2;
#endif
    }
    if (test) {
        const int worst = run_tests(&(SceneCheck){.setup = setup, .keep = keep, .now = now, .out = stdout}, files, file_count);
        free(files);
        return worst;
    }
    const char *const file = files[0];
    size_t length;
    char *text = scene_file_read(file, &length);
    if (!text) { fprintf(stderr, "scene_json: cannot read %s\n", file); return 2; }
    SceneDocument doc;
    SceneFault fault;
    if (!scene_document_parse((ArgandByteView){text, length}, &doc, &fault)) {
        fprintf(stderr, "scene_json: %s: %s at byte %zu\n", file, fault.text, fault.offset);
        return 2;
    }
    if (!size_given && doc.size.columns) size = doc.size;
    if (time_ms < 0 && doc.time_us >= 0) time_ms = (long long)(doc.time_us / 1000);
    ArgandScene *scene;
    char why[1024];
    if (!scene_open(&setup, &scene, why, sizeof why)) { fprintf(stderr, "scene_json: %s\n", why); return 1; }
    ArgandJsonWriter *w, *log;
    if (argand_json_writer_create(NULL, 0, &w) || argand_json_writer_create(NULL, 0, &log)) {
        fputs("scene_json: out of memory\n", stderr);
        return 1;
    }
    Log steps = {.writer = log, .shown = !log_path};
    ScenePlay play;
    argand_json_write_begin(log, '[');
    scene_play_begin(&play, &doc, scene, size);
    scene_play_until(&play, time_ms < 0 ? -1 : (double)time_ms * 1000, step_done, &steps);
    argand_json_write_end(log);
    int failures = steps.failures;
    if (time_ms >= 0 && argand_scene_advance(scene, (ArgandTimeUs)time_ms * 1000, ARGAND_MOTION_FULL)) {
        fprintf(stderr, "scene_json: advance failed: %s\n", argand_scene_error(scene));
        failures++;
    }
    int ok = 1;
    if (log_path) ok &= write_file(log_path, argand_json_writer_view(log));
    if (info_path) ok &= !argand_scene_info(scene, w) && write_file(info_path, argand_json_writer_view(w));
    if (help_path) ok &= !argand_scene_help(scene, w) && write_file(help_path, argand_json_writer_view(w));
    if (snap_path) ok &= !argand_scene_snapshot(scene, w) && write_file(snap_path, argand_json_writer_view(w));
    const ArgandFrame *frame = NULL;
    if (argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK && frame) {
        if (dump_path) ok &= dump(frame, lead_style, dump_path);
        else if (!info_path && !log_path && !help_path && !snap_path && !check) {
            ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false, .utf8 = true, .letters = ARGAND_LETTERS_ALL,
                                                              .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                              .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                             .write = file_write, .write_context = stdout};
            const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
            ok &= argand_frame_present(&sink, frame, NULL, 0) == ARGAND_RESULT_OK;
        }
    } else if (dump_path) ok = 0;
    if (check) {
        const int blank = scene_blank(scene, blank_told, (void *)file);
        if (!blank && !failures) printf("%s: every part is seen at %ux%u\n", file, size.columns, size.rows);
        ok &= !blank;
    }
    argand_json_writer_destroy(w);
    argand_json_writer_destroy(log);
    argand_scene_destroy(scene);
    scene_document_free(&doc);
    free(text);
    free(files);
    return !ok ? 1 : failures && !log_path ? 1 : 0;
}
