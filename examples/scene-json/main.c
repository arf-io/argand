/* Scene JSON: feed a JSON document to an ArgandScene and render it.
 *
 *   scene_json FILE [--time MS] [--size CxR] [--dump PATH] [--info PATH]
 *              [--log PATH] [--help-doc PATH] [--snapshot PATH] [--restore PATH]
 *              [--pack PATH]...
 *
 * FILE holds an array of steps, or {"size":[C,R], "timeUs":N, "steps":[...]}.
 * A step is one command object, an array of commands (one transaction) or
 * {"advance": microseconds} or {"click": [column, row]} (a primary press and
 * release at the current time, routed through the rendered frame), or input
 * at the current time: {"move": [column, row]}, {"press": [column, row]},
 * {"release": [column, row]}, {"text": "..."}, {"paste": "..."} or
 * {"key": code, "modifiers": bits}, or {"render": true} to publish a frame
 * there (as examples that publish partway). --chunk N commits advances every N
 * value steps (the catalog uses 240). An advance step past
 * the sample time ends the script there, so one document plays a scripted
 * input to any sample time. With
 * --restore the scene starts from a snapshot file instead of empty, and the
 * document's steps run after it. After the steps the scene advances to --time
 * (milliseconds) or timeUs, renders at the size, and writes the requested
 * outputs: --dump writes "x y scalar fg bg" per cell (--dump-style lead
 * writes glyphless cells as spaces in their background), --info the scene
 * description, --log one {"ok","error"} record per step, --help-doc the
 * vocabulary, --snapshot the scene snapshot. Without --dump the frame goes
 * to stdout as ANSI. --pack registers a component pack (docs/PACKS.md) before
 * the steps run, so they can place its components with the place op.
 *
 * The runner registers the stock vocabulary, whose callbacks include the
 * widget looks "rule-hue", "segment-hue", "bar-ink" and "pulse-fill"
 * (<argand/widget_look.h>). streams/ registers every stream's formulas, compiled from the examples'
 * own sources, so a document draws what those examples draw.
 */
#include "streams/streams.h"

#include <argand/present.h>
#include <argand/scene.h>
#include <argand/scene_graph.h>
#include <argand/scene_spatial.h>
#include <argand/text.h>
#ifdef SCENE_JSON_FLOAT
#include <argand/scene_simulation.h>
#endif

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

static int write_file(const char *path, ArgandByteView bytes)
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

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

/* Dump styles of the examples: raw writes every cell as stored; lead
 * writes a cell without a glyph of its own (empty, or the second column of
 * a wide glyph) as a space in its background colour, as the prompt
 * catalogue and the grid do. */
static int lead_style;

static int dump(const ArgandFrame *frame, ArgandCellSize size, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            if (!ok) break;
            const bool blank = lead_style && (!cell.glyph.count || cell.lead.x != x);
            const ArgandRgba f = blank ? cell.style.background : cell.style.foreground, b = cell.style.background;
            fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, cell.glyph.count && !blank ? decode(cell.glyph) : 32,
                            ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                            ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

/* One input event at the scene's time, routed through the rendered frame. */
static ArgandResult deliver(ArgandScene *scene, ArgandCellSize size, const ArgandJson *doc, uint32_t step, int which, uint32_t input,
                            uint32_t *held)
{
    const ArgandTimeUs now = argand_scene_time(scene);
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_MOVE, .at = now, .data = {.pointer = {.id = 1, .position = {0, 0}, .button = 0, .pressed = 0, .has_position = true, .modifiers = 0}}};
    char text[4096];
    size_t n = 0;
    const ArgandJsonToken *v = argand_json_token(doc, input);
    if (which <= 2) {
        if (v->type != ARGAND_JSON_ARRAY || v->count != 2) return ARGAND_RESULT_INVALID_ARGUMENT;
        const ArgandCellPoint at = {(int32_t)argand_json_token(doc, input + 1)->number, (int32_t)argand_json_token(doc, input + 2)->number};
        if (which == 1) *held |= ARGAND_BUTTON_PRIMARY;
        if (which == 2) *held &= ~(uint32_t)ARGAND_BUTTON_PRIMARY;
        event.kind = which == 0 ? ARGAND_EVENT_POINTER_MOVE : which == 1 ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP;
        event.data.pointer = (ArgandPointerInput){.id = 1, .position = at, .button = which ? ARGAND_BUTTON_PRIMARY : 0, .pressed = *held, .has_position = true, .modifiers = 0};
    } else if (which <= 4) {
        if (argand_json_string(doc, input, text, sizeof text, &n)) return ARGAND_RESULT_INVALID_ARGUMENT;
        event.kind = which == 3 ? ARGAND_EVENT_TEXT : ARGAND_EVENT_PASTE;
        event.data.text = (ArgandByteView){text, n};
    } else {
        const uint32_t modifiers = argand_json_field(doc, step, "modifiers");
        event.kind = ARGAND_EVENT_KEY;
        event.data.key = (ArgandKeyInput){.key = (uint32_t)v->number,
                                          .modifiers = modifiers != ARGAND_JSON_NONE ? (uint32_t)argand_json_token(doc, modifiers)->number : 0, .state = ARGAND_KEY_PRESS};
    }
    const ArgandFrame *ignored;
    ArgandDispatchResult routed;
    ArgandResult r = argand_scene_render(scene, size, &ignored);
    return r ? r : argand_scene_dispatch(scene, &event, (ArgandByteView){0}, NULL, &routed);
}

/* Streams whose example sources link together share one runner; the
 * others (their sources define the same helper names) get their own build
 * of this file, selected by SCENE_JSON_STREAMS. */
static ArgandResult register_streams(ArgandScene *scene)
{
    ArgandResult r = argand_scene_register_spatial(scene);
    if (!r) r = argand_scene_register_graph(scene);
#ifdef SCENE_JSON_CORE
    if (!r) r = register_text_stream(scene);
    if (!r) r = register_prompt_stream(scene);
    if (!r) r = register_graph_stream(scene);
    if (!r) r = register_stage_stream(scene);
#endif
#ifdef SCENE_JSON_WINDOW
    if (!r) r = register_window_stream(scene);
#endif
#ifdef SCENE_JSON_WEATHER
    if (!r) r = register_weather_stream(scene);
#endif
#ifdef SCENE_JSON_SKY
    if (!r) r = register_sky_stream(scene);
#endif
#ifdef SCENE_JSON_FLOAT
    if (!r) r = argand_scene_register_simulation(scene);
    if (!r) r = register_float_stream(scene);
#endif
    return r;
}

int main(int argc, char **argv)
{
    const char *restore_path = NULL;
    const char *packs[32];
    int pack_count = 0;
    const char *file = NULL, *dump_path = NULL, *info_path = NULL, *log_path = NULL, *help_path = NULL, *snap_path = NULL;
    long long time_ms = -1;
    uint32_t chunk = 0;
    ArgandCellSize size = {80, 24};
    bool size_given = false;
    for (int i = 1; i < argc; i++) {
        const bool more = i + 1 < argc;
        if (!strcmp(argv[i], "--time") && more) time_ms = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--size") && more) {
            unsigned c, r;
            if (sscanf(argv[++i], "%ux%u", &c, &r) != 2) { fputs("scene_json: --size CxR\n", stderr); return 2; }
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
        else if (!strcmp(argv[i], "--pack") && more && pack_count < 32) packs[pack_count++] = argv[++i];
        else if (!file && argv[i][0] != '-') file = argv[i];
        else { fprintf(stderr, "scene_json: unexpected argument %s\n", argv[i]); return 2; }
    }
    if (!file) {
        fputs("usage: scene_json FILE [--time MS] [--size CxR] [--dump PATH] [--info PATH] [--log PATH]"
              " [--help-doc PATH] [--snapshot PATH] [--restore PATH]\n", stderr);
        return 2;
    }
    size_t length;
    char *text = slurp(file, &length);
    if (!text) { fprintf(stderr, "scene_json: cannot read %s\n", file); return 2; }
    ArgandJson *doc;
    ArgandJsonError error;
    const ArgandJsonLimits document_limits = {.bytes = 0, .tokens = 1u << 22, .depth = 0};
    if (argand_json_parse(NULL, (ArgandByteView){text, length}, &document_limits, &doc, &error)) {
        fprintf(stderr, "scene_json: %s: %s at byte %zu\n", file, error.message, error.offset);
        return 2;
    }
    ArgandScene *scene;
    ArgandJsonWriter *w, *log;
    /* Documents carry fonts, meshes and textures: raise the stock token limit. */
    const ArgandSceneOptions options = {.advance_chunk_steps = chunk, .json = {.bytes = 0, .tokens = 1u << 20, .depth = 0}};
    if (argand_scene_create(NULL, &options, &scene) || argand_scene_register_stock(scene) || register_streams(scene) ||
        argand_json_writer_create(NULL, 0, &w) || argand_json_writer_create(NULL, 0, &log)) {
        fputs("scene_json: scene setup failed\n", stderr);
        return 1;
    }
    for (int k = 0; k < pack_count; k++) {
        size_t n;
        char *bytes = slurp(packs[k], &n);
        if (!bytes || argand_scene_register_pack(scene, (ArgandByteView){bytes, n})) {
            fprintf(stderr, "scene_json: pack %s: %s\n", packs[k], bytes ? argand_scene_error(scene) : "cannot read it");
            return 1;
        }
        free(bytes);
    }
    if (restore_path) {
        size_t n;
        char *bytes = slurp(restore_path, &n);
        if (!bytes || argand_scene_restore(scene, (ArgandByteView){bytes, n})) {
            fprintf(stderr, "scene_json: restore failed: %s\n", argand_scene_error(scene));
            return 1;
        }
        free(bytes);
    }
    uint32_t steps = 0;
    if (argand_json_token(doc, 0)->type == ARGAND_JSON_ARRAY) steps = 0;
    else {
        steps = argand_json_field(doc, 0, "steps");
        if (steps == ARGAND_JSON_NONE) { fputs("scene_json: document needs steps\n", stderr); return 2; }
        const uint32_t sz = argand_json_field(doc, 0, "size");
        if (sz != ARGAND_JSON_NONE && !size_given && argand_json_token(doc, sz)->count == 2) {
            size.columns = (uint32_t)argand_json_token(doc, sz + 1)->number;
            size.rows = (uint32_t)argand_json_token(doc, sz + 2)->number;
        }
        const uint32_t t = argand_json_field(doc, 0, "timeUs");
        if (t != ARGAND_JSON_NONE && time_ms < 0) time_ms = (long long)(argand_json_token(doc, t)->number / 1000);
    }
    int failures = 0;
    uint32_t held = 0;
    argand_json_write_begin(log, '[');
    for (uint32_t step = argand_json_first(doc, steps); step != ARGAND_JSON_NONE; step = argand_json_after(doc, steps, step)) {
        const uint32_t advance = argand_json_field(doc, step, "advance");
        ArgandResult r;
        const uint32_t click = argand_json_field(doc, step, "click");
        const uint32_t render = argand_json_token(doc, step)->type == ARGAND_JSON_OBJECT && argand_json_field(doc, step, "op") == ARGAND_JSON_NONE ?
                                argand_json_field(doc, step, "render") : ARGAND_JSON_NONE;
        uint32_t input = ARGAND_JSON_NONE;
        static const char *const inputs[] = {"move", "press", "release", "text", "paste", "key"};
        int which = -1;
        for (int k = 0; k < 6 && argand_json_token(doc, step)->type == ARGAND_JSON_OBJECT && argand_json_field(doc, step, "op") == ARGAND_JSON_NONE && which < 0; k++)
            if ((input = argand_json_field(doc, step, inputs[k])) != ARGAND_JSON_NONE) which = k;
        /* The sample time cuts a script: steps after it do not run. */
        if (advance != ARGAND_JSON_NONE && time_ms >= 0 && argand_json_token(doc, advance)->number > (double)time_ms * 1000) break;
        if (advance != ARGAND_JSON_NONE) r = argand_scene_advance(scene, (ArgandTimeUs)argand_json_token(doc, advance)->number, ARGAND_MOTION_FULL);
        else if (which >= 0) r = deliver(scene, size, doc, step, which, input, &held);
        else if (render != ARGAND_JSON_NONE) {
            const ArgandFrame *ignored;
            r = argand_scene_render(scene, size, &ignored);
        }
        else if (click != ARGAND_JSON_NONE) {
            const ArgandCellPoint at = {(int32_t)argand_json_token(doc, click + 1)->number, (int32_t)argand_json_token(doc, click + 2)->number};
            const ArgandTimeUs now = argand_scene_time(scene);
            const ArgandEvent down = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = now, .data = {.pointer = {.id = 1, .position = at, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true, .modifiers = 0}}};
            const ArgandEvent up = {.kind = ARGAND_EVENT_POINTER_UP, .at = now, .data = {.pointer = {.id = 1, .position = at, .button = ARGAND_BUTTON_PRIMARY, .pressed = 0, .has_position = true, .modifiers = 0}}};
            const ArgandFrame *ignored;
            ArgandDispatchResult routed;
            r = argand_scene_render(scene, size, &ignored);
            if (!r) r = argand_scene_dispatch(scene, &down, (ArgandByteView){0}, NULL, &routed);
            if (!r) r = argand_scene_dispatch(scene, &up, (ArgandByteView){0}, NULL, &routed);
        }
        else r = argand_scene_command(scene, argand_json_span(doc, step));
        argand_json_write_begin(log, '{');
        argand_json_write_key(log, "ok");
        argand_json_write_bool(log, r == ARGAND_RESULT_OK);
        argand_json_write_key(log, "error");
        argand_json_write_text(log, r ? argand_scene_error(scene) : "");
        argand_json_write_end(log);
        if (r) {
            failures++;
            if (!log_path) fprintf(stderr, "scene_json: step failed: %s\n", argand_scene_error(scene));
        }
    }
    argand_json_write_end(log);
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
        if (dump_path) ok &= dump(frame, size, dump_path);
        else if (!info_path && !log_path && !help_path && !snap_path) {
            ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false, .utf8 = true,
                                                              .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                              .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                             .write = file_write, .write_context = stdout};
            const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
            ok &= argand_frame_present(&sink, frame, NULL, 0) == ARGAND_RESULT_OK;
        }
    } else if (dump_path) ok = 0;
    argand_json_writer_destroy(w);
    argand_json_writer_destroy(log);
    argand_scene_destroy(scene);
    argand_json_destroy(doc);
    free(text);
    return !ok ? 1 : failures && !log_path ? 1 : 0;
}
