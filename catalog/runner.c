/* catalog_run: replay a catalog command sequence through ArgandScene and
 * the catalog vocabulary.
 *
 *   catalog_run FILE [--time US] [--seed N] [--dump PATH] [--info PATH]
 *               [--help-doc PATH] [--coverage PATH] [--snapshot PATH] [--restore PATH]
 *   catalog_run --probe          (reads one catalog command per stdin line, prints ok or the error)
 *
 * FILE is a JSON array of catalog commands, or {"seed", "timeUs", "commands",
 * "actions": [{"timeUs", "command"}]}: the commands run in order, each
 * action at its time, then the scene advances to --time (or timeUs). The
 * catalog time op advances the scene. --dump writes "x y scalar fg bg" per cell
 * of the screen the catalog resize op set (default 160 x 48).
 */
#include "vocabulary/catalog.h"

#include <argand/json.h>
#include <argand/text.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *slurp(const char *path, size_t *length)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    char *data = malloc(cap);
    for (size_t got; data && (got = fread(data + n, 1, cap - n, f)) > 0;) {
        n += got;
        if (n == cap) { char *grown = realloc(data, cap *= 2); if (!grown) { free(data); data = NULL; } else data = grown; }
    }
    fclose(f);
    *length = n;
    return data;
}

static int write_view(const char *path, ArgandByteView bytes)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const int ok = fwrite(bytes.data, 1, bytes.count, f) == bytes.count;
    return fclose(f) == 0 && ok;
}

/* The dump has one scalar column. A multi-scalar grapheme is U+FFFD. */
static uint32_t decode(ArgandByteView glyph)
{
    uint32_t scalar;
    size_t offset = 0;
    if (argand_utf8_decode(glyph, &offset, &scalar) == ARGAND_RESULT_OK && offset == glyph.count)
        return scalar;
    return 0xfffd;
}

static int dump(const ArgandFrame *frame, ArgandCellSize size, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            if (!ok) break;
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, cell.glyph.count ? decode(cell.glyph) : 32,
                            ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                            ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

static int run_one(ArgandScene *scene, const ArgandJson *doc, uint32_t token, const char *where)
{
    const ArgandByteView span = argand_json_span(doc, token);
    if (catalog_command(scene, span) == ARGAND_RESULT_OK) return 1;
    fprintf(stderr, "catalog_run: %s: %s\n  %.*s\n", where, argand_scene_error(scene), (int)(span.count > 400 ? 400 : span.count), span.data);
    return 0;
}

static int probe(ArgandScene *scene)
{
    char line[1 << 16];
    while (fgets(line, sizeof line, stdin)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (!n) continue;
        const ArgandResult r = argand_scene_command(scene, (ArgandByteView){line, n});
        if (r) printf("error\t%s\n", argand_scene_error(scene));
        else puts("ok");
        fflush(stdout);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *file = NULL, *dump_path = NULL, *info_path = NULL, *help_path = NULL, *coverage_path = NULL,
               *snap_path = NULL, *restore_path = NULL;
    long long time_us = -1;
    double seed = -1;
    int probing = 0;
    for (int i = 1; i < argc; i++) {
        const int more = i + 1 < argc;
        if (!strcmp(argv[i], "--time") && more) time_us = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--seed") && more) seed = atof(argv[++i]);
        else if (!strcmp(argv[i], "--dump") && more) dump_path = argv[++i];
        else if (!strcmp(argv[i], "--info") && more) info_path = argv[++i];
        else if (!strcmp(argv[i], "--help-doc") && more) help_path = argv[++i];
        else if (!strcmp(argv[i], "--coverage") && more) coverage_path = argv[++i];
        else if (!strcmp(argv[i], "--snapshot") && more) snap_path = argv[++i];
        else if (!strcmp(argv[i], "--restore") && more) restore_path = argv[++i];
        else if (!strcmp(argv[i], "--probe")) probing = 1;
        else if (!file && argv[i][0] != '-') file = argv[i];
        else { fprintf(stderr, "catalog_run: unexpected argument %s\n", argv[i]); return 2; }
    }
    ArgandScene *scene;
    ArgandJsonWriter *w;
    const ArgandSceneOptions options = catalog_scene_options();
    if (argand_scene_create(NULL, &options, &scene) || catalog_register_all(scene) || argand_json_writer_create(NULL, 0, &w)) {
        fputs("catalog_run: scene setup failed\n", stderr);
        return 1;
    }
    ArgandJson *doc = NULL;
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 22, .depth = 0};
    if (file) {
        size_t length;
        char *text = slurp(file, &length);
        ArgandJsonError error;
        if (!text || argand_json_parse(NULL, (ArgandByteView){text, length}, &limits, &doc, &error)) {
            fprintf(stderr, "catalog_run: cannot read %s\n", file);
            return 2;
        }
        free(text);
    }
    const uint32_t root = 0;
    const int object = doc && argand_json_token(doc, root)->type == ARGAND_JSON_OBJECT;
    if (seed < 0 && object && argand_json_field(doc, root, "seed") != ARGAND_JSON_NONE) seed = argand_json_token(doc, argand_json_field(doc, root, "seed"))->number;
    if (seed < 0) seed = 2030;
    if (restore_path) {
        size_t n;
        char *bytes = slurp(restore_path, &n);
        if (!bytes || argand_scene_restore(scene, (ArgandByteView){bytes, n})) { fprintf(stderr, "catalog_run: restore: %s\n", argand_scene_error(scene)); return 1; }
        free(bytes);
    } else if (catalog_start(scene, seed)) {
        fprintf(stderr, "catalog_run: start: %s\n", argand_scene_error(scene));
        return 1;
    }
    if (probing) return probe(scene);
    int ok = 1;
    if (doc) {
        /* A Gallery document: {"vocabulary":"catalog","steps":[command | {"advance": us}]}. */
        const uint32_t steps = object ? argand_json_field(doc, root, "steps") : ARGAND_JSON_NONE;
        if (time_us < 0 && object && argand_json_field(doc, root, "timeUs") != ARGAND_JSON_NONE)
            time_us = (long long)argand_json_token(doc, argand_json_field(doc, root, "timeUs"))->number;
        if (steps != ARGAND_JSON_NONE)
            for (uint32_t c = argand_json_first(doc, steps); ok && c != ARGAND_JSON_NONE; c = argand_json_after(doc, steps, c)) {
                const uint32_t advance = argand_json_field(doc, c, "advance");
                if (advance == ARGAND_JSON_NONE) { ok = run_one(scene, doc, c, "step"); continue; }
                const double at = argand_json_token(doc, advance)->number;
                if (time_us >= 0 && at > time_us) break;
                ok = argand_scene_advance(scene, (ArgandTimeUs)at, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK;
            }
        const uint32_t commands = object ? argand_json_field(doc, root, "commands") : root;
        if (commands != ARGAND_JSON_NONE && (steps == ARGAND_JSON_NONE || object))
            for (uint32_t c = argand_json_first(doc, commands); ok && c != ARGAND_JSON_NONE; c = argand_json_after(doc, commands, c))
                ok = run_one(scene, doc, c, "command");
        if (time_us < 0 && object && argand_json_field(doc, root, "timeUs") != ARGAND_JSON_NONE)
            time_us = (long long)argand_json_token(doc, argand_json_field(doc, root, "timeUs"))->number;
        const uint32_t actions = object ? argand_json_field(doc, root, "actions") : ARGAND_JSON_NONE;
        if (actions != ARGAND_JSON_NONE)
            for (uint32_t a = argand_json_first(doc, actions); ok && a != ARGAND_JSON_NONE; a = argand_json_after(doc, actions, a)) {
                const double at = argand_json_token(doc, argand_json_field(doc, a, "timeUs"))->number;
                if (time_us >= 0 && at > time_us) break;
                ok = argand_scene_advance(scene, (ArgandTimeUs)at, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && run_one(scene, doc, argand_json_field(doc, a, "command"), "action");
            }
    }
    if (ok && time_us >= 0 && argand_scene_advance(scene, (ArgandTimeUs)time_us, ARGAND_MOTION_FULL)) {
        fprintf(stderr, "catalog_run: advance: %s\n", argand_scene_error(scene));
        ok = 0;
    }
    ArgandCellSize size;
    const ArgandFrame *frame;
    if (ok && (catalog_scene_size(scene, &size) || argand_scene_render(scene, size, &frame))) { fprintf(stderr, "catalog_run: render: %s\n", argand_scene_error(scene)); ok = 0; }
    if (ok && dump_path) ok = dump(frame, size, dump_path);
    if (ok && info_path) ok = !argand_scene_info(scene, w) && write_view(info_path, argand_json_writer_view(w));
    if (ok && help_path) ok = !argand_scene_help(scene, w) && write_view(help_path, argand_json_writer_view(w));
    if (ok && coverage_path) ok = !catalog_coverage(scene, w) && write_view(coverage_path, argand_json_writer_view(w));
    if (ok && snap_path) ok = !argand_scene_snapshot(scene, w) && write_view(snap_path, argand_json_writer_view(w));
    argand_json_destroy(doc);
    argand_json_writer_destroy(w);
    argand_scene_destroy(scene);
    return ok ? 0 : 1;
}
