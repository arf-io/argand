/* The Gallery's screens as Argand Stage examples. See examples.h. */
#include "examples.h"

#include "exhibit.h"
#include "sj.h"
#include "vocab.h"

#include <argand/scene_graph.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int example_count(void) { return (int)exhibit_count(); }

bool example_info(int index, char *id, size_t id_size, char *title, size_t title_size, char *line, size_t line_size)
{
    const ExhibitSpec *spec = index >= 0 ? exhibit_spec((size_t)index) : NULL;
    if (!spec) return false;
    snprintf(id, id_size, "%s", spec->id);
    snprintf(title, title_size, "%s", spec->title ? spec->title : spec->id);
    snprintf(line, line_size, "%s", spec->line ? spec->line : "");
    return true;
}

int example_find(const char *id)
{
    for (int i = 0; i < example_count(); ++i)
        if (!strcmp(exhibit_spec((size_t)i)->id, id)) return i;
    return -1;
}

/* Every command of the document's steps, in order (an array step is a transaction of several). */
static int flatten(const char *steps, char ***out)
{
    int n = 0, capacity = 0;
    *out = NULL;
    for (int i = 0;; ++i) {
        char path[16];
        snprintf(path, sizeof path, "%d", i);
        char *step = sj_get(steps, path);
        if (!step) break;
        for (int k = 0; step[0] == '[' || k == 0; ++k) {
            char inner[16];
            snprintf(inner, sizeof inner, "%d", k);
            char *command = step[0] == '[' ? sj_get(step, inner) : sj_dup(step);
            if (!command) break;
            if (n == capacity) {
                capacity = capacity ? capacity * 2 : 64;
                char **grown = realloc(*out, (size_t)capacity * sizeof *grown);
                if (!grown) { free(command); break; }
                *out = grown;
            }
            (*out)[n++] = command;
            if (step[0] != '[') break;
        }
        free(step);
    }
    return n;
}

static bool text_of(const char *json, const char *path, char *out, size_t capacity)
{
    char *value = sj_get(json, path);
    const bool ok = value && sj_string(value, out, capacity);
    free(value);
    if (!ok) out[0] = 0;
    return ok;
}

bool example_project(int index, Project *out, char *why, size_t capacity)
{
    const ExhibitSpec *spec = index >= 0 ? exhibit_spec((size_t)index) : NULL;
    if (!spec) { snprintf(why, capacity, "no such example"); return false; }
    if (!document_project(spec->id, spec->title, spec->line, spec->document, spec->story, out, why, capacity)) return false;
    snprintf(out->feed, sizeof out->feed, "%s", spec->id);
    return true;
}

/* A set of a value one of the project's define commands makes: that define starts with the value set. */
static bool value_set(Project *project, const char *set)
{
    char path[1024], defined[1024];
    char *value = sj_get(set, "value");
    bool done = false;
    if (value && text_of(set, "path", path, sizeof path))
        for (int k = project->command_count - 1; k >= 0 && !done; --k) {
            char op[32];
            if (!text_of(project->commands[k], "op", op, sizeof op) || strcmp(op, "define") || !text_of(project->commands[k], "path", defined, sizeof defined) || strcmp(path, defined)) continue;
            char *changed = sj_set(project->commands[k], "value", value);
            done = changed && project_command_put(project, k, changed);
            free(changed);
            if (!done) break;
        }
    free(value);
    return done;
}

bool document_project(const char *id, const char *title, const char *line, const char *document, int story, Project *out,
                      char *why, size_t capacity)
{
    char *columns = sj_get(document, "size.0"), *rows = sj_get(document, "size.1");
    double w = 120, h = 36;
    if (columns) sj_number(columns, &w);
    if (rows) sj_number(rows, &h);
    free(columns);
    free(rows);
    project_init(out, title ? title : id, (int)w, (int)h, story);
    if (line && line[0]) out->note = sj_dup(line);
    char *steps = sj_get(document, "steps");
    char **commands = NULL;
    const int n = steps ? flatten(steps, &commands) : 0;
    free(steps);
    /* The root: the first element with no parent. */
    int root = -1;
    for (int k = 0; k < n && root < 0; ++k) {
        char op[32], parent[64];
        text_of(commands[k], "op", op, sizeof op);
        const Op *entry = vocab_op(op);
        if (entry && entry->element && !text_of(commands[k], "parent", parent, sizeof parent)) root = k;
    }
    bool ok = root >= 0;
    if (!ok) snprintf(why, capacity, "the document of %s has no root element", id);
    Piece *piece = NULL;
    if (ok) {
        char op[32], id[64];
        text_of(commands[root], "op", op, sizeof op);
        text_of(commands[root], "id", id, sizeof id);
        char *a = sj_set(commands[root], "op", NULL), *b = a ? sj_set(a, "id", NULL) : NULL;
        piece = project_add(out, op, b ? b : "{}", 0, 0, out->columns, out->rows);
        free(a);
        free(b);
        ok = piece != NULL;
        if (piece) snprintf(piece->id, sizeof piece->id, "%s", id);
        if (piece) piece_call(piece, title ? title : id);
    }
    SjBuffer parts = {0}, script = {0};
    sj_puts(&parts, "[");
    char focus[64] = "";
    bool comma = false;
    int scripted = 0;
    for (int k = 0; ok && k < n; ++k) {
        if (k == root) continue;
        char op[32] = "";
        text_of(commands[k], "op", op, sizeof op);
        /* A step that is not a command (time, a frame, typing) goes to the screen's script, in order. A command after
         * one stays a piece of the screen, made before the script plays. */
        if (!op[0]) {
            ArgandJson *step = NULL;
            char what[160];
            snprintf(what, sizeof what, "a step of the document of %s", id);
            ok = argand_json_parse(NULL, (ArgandByteView){commands[k], strlen(commands[k])}, &sj_limits, &step, NULL) == ARGAND_RESULT_OK &&
                 project_script_step(step, 0, what, why, capacity);
            argand_json_destroy(step);
            if (!ok) break;
            sj_puts(&script, scripted++ ? "," : "[");
            sj_puts(&script, commands[k]);
            continue;
        }
        const Op *entry = vocab_op(op);
        if (!strcmp(op, "focus")) { text_of(commands[k], "id", focus, sizeof focus); continue; }
        /* A value is one of the screen's own commands; a set of one the document defined is what it starts as. */
        if (!strcmp(op, "define")) {
            if (!project_screen_value(commands[k])) { snprintf(why, capacity, "the document of %s defines a value under /studio/, which Argand Stage keeps for its rules", id); ok = false; }
            else if (!project_command_put(out, out->command_count, commands[k])) { snprintf(why, capacity, "%s has more values than a project holds", id); ok = false; }
            continue;
        }
        if (!strcmp(op, "set")) {
            if (!value_set(out, commands[k])) { snprintf(why, capacity, "the document of %s sets a value it does not define", id); ok = false; }
            continue;
        }
        if (!entry || (!entry->element && !entry->resource)) {
            snprintf(why, capacity, "the document of %s has a %s command, which a project holds no place for", id, op);
            ok = false;
            break;
        }
        if (comma) sj_puts(&parts, ",");
        sj_puts(&parts, commands[k]);
        comma = true;
    }
    sj_puts(&parts, "]");
    if (scripted) {
        sj_puts(&script, "]");
        out->script = sj_take(&script);
    } else free(script.text);
    char *array = sj_take(&parts);
    if (ok && array && !piece_set_parts(piece, array)) { snprintf(why, capacity, "%s has more parts than a piece holds", id); ok = false; }
    free(array);
    if (ok && focus[0]) {
        SjBuffer data = {0};
        sj_puts(&data, "{\"focus\":");
        sj_put_string(&data, focus);
        sj_puts(&data, "}");
        piece->data = sj_take(&data);
    }
    for (int k = 0; k < n; ++k) free(commands[k]);
    free(commands);
    return ok;
}

int example_feed_sources(const char *id, const char **names, const char **texts, int capacity)
{
    const int index = example_find(id);
    if (index < 0) return 0;
    static const char *const files[LANG_COUNT] = {"feed.c", "feed.rs", "feed.go", "feed.py", "feed.ts", "feed.wasm.mjs"};
    const ExhibitSpec *spec = exhibit_spec((size_t)index);
    int n = 0;
    for (int k = 0; k < LANG_COUNT && n < capacity; ++k)
        if (spec->code[k]) { names[n] = files[k]; texts[n] = spec->code[k]; ++n; }
    return n;
}

bool example_needs_feed(const char *id)
{
    const int index = example_find(id);
    if (index < 0) return false;
    ArgandScene *scene = NULL;
    if (argand_scene_create(NULL, NULL, &scene) != ARGAND_RESULT_OK) return true;
    argand_scene_register_stock(scene);
    argand_scene_register_graph(scene);
    argand_scene_register_spatial(scene);
    argand_scene_register_simulation(scene);
    char *steps = sj_get(exhibit_spec((size_t)index)->document, "steps");
    char **commands = NULL;
    const int n = steps ? flatten(steps, &commands) : 0;
    bool needs = false;
    for (int k = 0; k < n; ++k) {
        if (!needs && argand_scene_command(scene, (ArgandByteView){commands[k], strlen(commands[k])}) != ARGAND_RESULT_OK)
            needs = strstr(argand_scene_error(scene), "callback") != NULL;
        free(commands[k]);
    }
    free(commands);
    free(steps);
    argand_scene_destroy(scene);
    return needs;
}

/* ---- the feed ------------------------------------------------------------ */

struct ExampleFeed { Exhibit exhibit; };

ExampleFeed *example_feed_open(const char *id, ArgandScene *scene, int columns, int rows)
{
    const int index = example_find(id);
    if (index < 0 || !scene) return NULL;
    ExampleFeed *feed = calloc(1, sizeof *feed);
    if (!feed) return NULL;
    const ExhibitSpec *spec = exhibit_spec((size_t)index);
    feed->exhibit.spec = spec;
    feed->exhibit.scene = scene;
    feed->exhibit.size = (ArgandCellSize){(uint32_t)columns, (uint32_t)rows};
    feed->exhibit.started = true;
    if (spec->open) spec->open(&feed->exhibit);
    return feed;
}

void example_feed_run(ExampleFeed *feed, ArgandTimeUs now)
{
    if (!feed || !feed->exhibit.spec->feed) return;
    feed->exhibit.error[0] = 0;
    feed->exhibit.spec->feed(&feed->exhibit, now);
}

const char *example_feed_error(const ExampleFeed *feed) { return feed ? feed->exhibit.error : ""; }

void example_feed_close(ExampleFeed *feed)
{
    if (!feed) return;
    if (feed->exhibit.spec->close) feed->exhibit.spec->close(&feed->exhibit);
    free(feed->exhibit.words);
    free(feed);
}
