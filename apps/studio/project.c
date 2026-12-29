#include "project.h"

#include "examples.h"
#include "kit.h"
#include "sj.h"
#include "vocab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One read of a project file or of a member of it. */
#define file_limits sj_limits

static void hex_color(ArgandRgba color, char out[12])
{
    snprintf(out, 12, "#%02x%02x%02x", color.red, color.green, color.blue);
}

void project_init(Project *project, const char *name, int columns, int rows, int story)
{
    memset(project, 0, sizeof *project);
    snprintf(project->name, sizeof project->name, "%s", name);
    project->columns = columns;
    project->rows = rows;
    project->story = story;
    project->seconds = 60.0;
    project->seconds_chosen = false;
    hex_color(argand_kit_story(story)->ink, project->background);
}

static void free_parts(Piece *piece)
{
    for (int k = 0; k < piece->part_count; ++k) free(piece->parts[k]);
    free(piece->parts);
    piece->parts = NULL;
    piece->part_count = piece->part_capacity = 0;
}

/* Room for one more part; false when the piece is full or memory is not there. */
static bool part_room(Piece *piece)
{
    if (piece->part_count < piece->part_capacity) return true;
    if (piece->part_capacity >= PIECE_PARTS) return false;
    const int next = piece->part_capacity ? piece->part_capacity * 2 : 8;
    char **grown = realloc(piece->parts, (size_t)next * sizeof *grown);
    if (!grown) return false;
    piece->parts = grown;
    piece->part_capacity = next;
    return true;
}

bool project_size_valid(double columns, double rows, char *why, size_t capacity)
{
    /* Compared as read, before any number becomes an int. */
    if (columns >= 4 && columns <= PROJECT_COLUMNS_MAX && rows >= 2 && rows <= PROJECT_ROWS_MAX &&
        (long long)columns * (long long)rows <= PROJECT_CELLS_MAX) return true;
    snprintf(why, capacity, "a screen of %g x %g is out of range: 4 to %d columns, 2 to %d rows and at most %d cells", columns, rows,
             PROJECT_COLUMNS_MAX, PROJECT_ROWS_MAX, PROJECT_CELLS_MAX);
    return false;
}

void project_view_clear(Project *project)
{
    for (int i = 0; i < project->count; ++i) {
        free(project->pieces[i].fields);
        free(project->pieces[i].motion);
        free(project->pieces[i].data);
        free(project->pieces[i].placed);
        free_parts(&project->pieces[i]);
    }
    for (int k = 0; k < project->command_count; ++k) free(project->commands[k]);
    free(project->commands);
    free(project->note);
    free(project->sources);
    free(project->script);
    project->commands = NULL;
    project->note = project->sources = project->script = NULL;
    project->command_count = project->count = 0;
}

void project_clear(Project *project)
{
    project_view_clear(project);
    for (int k = 0; k < project->screen_count; ++k) kept_drop(project->screens[k].body);
    free(project->shared);
    free(project->moves);
    free(project->connections);
    free(project->mock);
    memset(project, 0, sizeof *project);
}

/* The screen's own commands. */
bool project_command_put(Project *project, int at, const char *command)
{
    if (at < 0 || at > project->command_count) return false;
    if (!command) {
        if (at == project->command_count) return false;
        free(project->commands[at]);
        memmove(&project->commands[at], &project->commands[at + 1], (size_t)(project->command_count - at - 1) * sizeof(char *));
        --project->command_count;
        return true;
    }
    char *copy = sj_dup(command);
    if (!copy) return false;
    if (at < project->command_count) { free(project->commands[at]); project->commands[at] = copy; return true; }
    char **grown = realloc(project->commands, (size_t)(project->command_count + 1) * sizeof(char *));
    if (!grown) { free(copy); return false; }
    project->commands = grown;
    project->commands[project->command_count++] = copy;
    return true;
}

bool project_commands_set(Project *project, const char *array)
{
    for (int k = 0; k < project->command_count; ++k) free(project->commands[k]);
    project->command_count = 0;
    for (int k = 0; array; ++k) {
        char path[16];
        snprintf(path, sizeof path, "%d", k);
        char *command = sj_get(array, path);
        if (!command) break;
        const bool ok = project_command_put(project, project->command_count, command);
        free(command);
        if (!ok) return false;
    }
    return true;
}

char *project_commands_json(const Project *project)
{
    SjBuffer out = {0};
    sj_puts(&out, "[");
    for (int k = 0; k < project->command_count; ++k) {
        if (k) sj_puts(&out, ",");
        sj_puts(&out, project->commands[k]);
    }
    sj_puts(&out, "]");
    return sj_take(&out);
}

int project_command_find(const Project *project, const char *id)
{
    for (int k = 0; k < project->command_count; ++k) {
        char *text = sj_get(project->commands[k], "id"), name[64] = "";
        if (text) sj_string(text, name, sizeof name);
        free(text);
        if (name[0] && !strcmp(name, id)) return k;
    }
    return -1;
}

bool project_copy(Project *to, const Project *from)
{
    project_clear(to);
    *to = *from;
    to->commands = NULL;
    to->command_count = 0;
    for (int k = 0; k < from->command_count; ++k) project_command_put(to, k, from->commands[k]);
    to->note = from->note ? sj_dup(from->note) : NULL;
    to->sources = from->sources ? sj_dup(from->sources) : NULL;
    to->script = from->script ? sj_dup(from->script) : NULL;
    for (int i = 0; i < from->count; ++i) {
        to->pieces[i].fields = sj_dup(from->pieces[i].fields ? from->pieces[i].fields : "{}");
        to->pieces[i].motion = from->pieces[i].motion ? sj_dup(from->pieces[i].motion) : NULL;
        to->pieces[i].parts = NULL;
        to->pieces[i].part_count = to->pieces[i].part_capacity = 0;
        for (int k = 0; k < from->pieces[i].part_count && part_room(&to->pieces[i]); ++k)
            to->pieces[i].parts[to->pieces[i].part_count++] = sj_dup(from->pieces[i].parts[k]);
        to->pieces[i].data = from->pieces[i].data ? sj_dup(from->pieces[i].data) : NULL;
        to->pieces[i].placed = from->pieces[i].placed ? sj_dup(from->pieces[i].placed) : NULL;
    }
    for (int k = 0; k < from->screen_count; ++k) (void)kept_hold(to->screens[k].body);
    to->shared = from->shared ? sj_dup(from->shared) : NULL;
    to->moves = from->moves ? sj_dup(from->moves) : NULL;
    to->connections = from->connections ? sj_dup(from->connections) : NULL;
    to->mock = from->mock ? sj_dup(from->mock) : NULL;
    return true;
}

/* The sources, parsed once: NULL when there are none (or they are not a list). */
static ArgandJson *sources_parsed(const Project *project)
{
    ArgandJson *json = NULL;
    if (!project->sources) return NULL;
    if (argand_json_parse(NULL, (ArgandByteView){project->sources, strlen(project->sources)}, &file_limits, &json, NULL) != ARGAND_RESULT_OK) return NULL;
    if (argand_json_token(json, 0)->type != ARGAND_JSON_ARRAY) { argand_json_destroy(json); return NULL; }
    return json;
}

/* The sources again, each entry but the one of the id skip ("" none), then id and from when id is given. */
static void sources_with(Project *project, const char *skip, const char *id, const char *from)
{
    ArgandJson *json = sources_parsed(project);
    SjBuffer out = {0};
    sj_puts(&out, "[");
    bool comma = false;
    for (uint32_t entry = json ? argand_json_first(json, 0) : ARGAND_JSON_NONE; entry != ARGAND_JSON_NONE; entry = argand_json_after(json, 0, entry)) {
        const uint32_t named = argand_json_field(json, entry, "id");
        if (named != ARGAND_JSON_NONE && argand_json_string_equal(json, named, skip)) continue;
        const ArgandByteView span = argand_json_span(json, entry);
        if (comma) sj_puts(&out, ",");
        sj_put(&out, span.data, span.count);
        comma = true;
    }
    argand_json_destroy(json);
    if (id) {
        sj_printf(&out, "%s{\"id\":", comma ? "," : "");
        sj_put_string(&out, id);
        sj_puts(&out, ",\"from\":");
        sj_put_string(&out, from);
        sj_puts(&out, "}");
    }
    sj_puts(&out, "]");
    char *next = sj_take(&out);
    if (!next) return;
    free(project->sources);
    project->sources = strcmp(next, "[]") ? next : NULL;
    if (!project->sources) free(next);
}

void project_source_set(Project *project, const char *id, const char *from)
{
    sources_with(project, id, id, from);
}

bool project_source_get(const Project *project, const char *id, char *out, size_t capacity)
{
    ArgandJson *json = sources_parsed(project);
    bool found = false;
    for (uint32_t entry = json ? argand_json_first(json, 0) : ARGAND_JSON_NONE; entry != ARGAND_JSON_NONE && !found; entry = argand_json_after(json, 0, entry))
        found = argand_json_field(json, entry, "id") != ARGAND_JSON_NONE && argand_json_field(json, entry, "from") != ARGAND_JSON_NONE &&
                argand_json_string_equal(json, argand_json_field(json, entry, "id"), id) &&
                argand_json_string(json, argand_json_field(json, entry, "from"), out, capacity, NULL) == ARGAND_RESULT_OK;
    argand_json_destroy(json);
    return found;
}

void project_source_rename(Project *project, const char *from, const char *to)
{
    char text[400];
    if (!project_source_get(project, from, text, sizeof text)) return;
    sources_with(project, to, to, text);
    sources_with(project, from, NULL, NULL);
}

int project_find(const Project *project, const char *id)
{
    for (int i = 0; i < project->count; ++i)
        if (!strcmp(project->pieces[i].id, id)) return i;
    return -1;
}

Piece *project_add(Project *project, const char *op, const char *fields, int x, int y, int w, int h)
{
    if (project->count >= PROJECT_PIECES) return NULL;
    Piece *piece = &project->pieces[project->count];
    memset(piece, 0, sizeof *piece);
    snprintf(piece->op, sizeof piece->op, "%s", op);
    /* Ids read as names: "label1", "plot2". Hyphens in an op become nothing ("texteffect1"). */
    char stem[32];
    size_t n = 0;
    for (const char *p = op; *p && n + 1 < sizeof stem; ++p)
        if (*p != '-') stem[n++] = *p;
    stem[n] = 0;
    for (int number = 1; number < 10000; ++number) {
        snprintf(piece->id, sizeof piece->id, "%s%d", stem, number);
        if (project_find(project, piece->id) < 0) break;
    }
    piece->x = x; piece->y = y; piece->w = w; piece->h = h;
    piece->fields = sj_dup(fields && *fields ? fields : "{}");
    if (!piece->fields) return NULL;
    ++project->count;
    return piece;
}

void project_remove(Project *project, int index)
{
    if (index < 0 || index >= project->count) return;
    free(project->pieces[index].fields);
    free(project->pieces[index].motion);
    free(project->pieces[index].data);
    free(project->pieces[index].placed);
    free_parts(&project->pieces[index]);
    memmove(&project->pieces[index], &project->pieces[index + 1], (size_t)(project->count - index - 1) * sizeof(Piece));
    --project->count;
}

int project_reorder(Project *project, int index, int direction)
{
    const int other = index + direction;
    if (index < 0 || index >= project->count || other < 0 || other >= project->count) return index;
    const Piece swap = project->pieces[index];
    project->pieces[index] = project->pieces[other];
    project->pieces[other] = swap;
    return other;
}

bool piece_set_fields(Piece *piece, const char *fields)
{
    char *copy = sj_dup(fields);
    if (!copy) return false;
    free(piece->fields);
    piece->fields = copy;
    return true;
}

void piece_call(Piece *piece, const char *called)
{
    piece->called[0] = 0;
    if (called && *called) project_name_from(called, piece->called, sizeof piece->called);
}

bool piece_set_parts(Piece *piece, const char *array)
{
    free_parts(piece);
    for (int k = 0; array; ++k) {
        char path[16];
        snprintf(path, sizeof path, "%d", k);
        char *part = sj_get(array, path);
        if (!part) break;
        if (!part_room(piece)) { free(part); return false; }
        piece->parts[piece->part_count++] = part;
    }
    return true;
}

bool piece_add_part(Piece *piece, const char *command)
{
    if (!part_room(piece)) return false;
    char *part = sj_dup(command);
    if (!part) return false;
    piece->parts[piece->part_count++] = part;
    return true;
}

char *piece_parts_json(const Piece *piece)
{
    SjBuffer out = {0};
    sj_puts(&out, "[");
    for (int k = 0; k < piece->part_count; ++k) {
        if (k) sj_puts(&out, ",");
        sj_puts(&out, piece->parts[k]);
    }
    sj_puts(&out, "]");
    return sj_take(&out);
}

bool piece_set_motion(Piece *piece, const char *motion)
{
    char *copy = motion && strcmp(motion, "{}") ? sj_dup(motion) : NULL;
    free(piece->motion);
    piece->motion = copy;
    return true;
}

/* ---- loops ----------------------------------------------------------- */

static uint64_t gcd(uint64_t a, uint64_t b)
{
    while (b) { const uint64_t t = a % b; a = b; b = t; }
    return a;
}

typedef struct Periods { uint64_t lcm_ms; bool any, too_long; } Periods;

static void add_period(Periods *periods, double us)
{
    const uint64_t ms = (uint64_t)(us / 1000.0 + 0.5);
    if (!ms) return;
    periods->any = true;
    if (periods->too_long) return;
    const uint64_t lcm = periods->lcm_ms ? periods->lcm_ms / gcd(periods->lcm_ms, ms) * ms : ms;
    if (lcm > 3600000) periods->too_long = true;
    else periods->lcm_ms = lcm;
}

static int kind_at(const ArgandJson *json, uint32_t at) { return (int)argand_json_token(json, at)->type; }
static double number_at(const ArgandJson *json, uint32_t at) { return argand_json_token(json, at)->number; }

static double number_of(const ArgandJson *json, uint32_t at, const char *name, double fallback)
{
    const uint32_t member = argand_json_field(json, at, name);
    if (member == ARGAND_JSON_NONE || kind_at(json, member) != ARGAND_JSON_NUMBER) return fallback;
    return number_at(json, member);
}

/* Waves and repeating tracks anywhere in a JSON value. */
static void find_periods(const ArgandJson *json, uint32_t at, Periods *periods, int depth)
{
    if (depth > 40) return;
    const int kind = kind_at(json, at);
    if (kind != ARGAND_JSON_OBJECT && kind != ARGAND_JSON_ARRAY) return;
    if (kind == ARGAND_JSON_OBJECT) {
        const uint32_t wave = argand_json_field(json, at, "wave");
        if (wave != ARGAND_JSON_NONE && kind_at(json, wave) == ARGAND_JSON_OBJECT) add_period(periods, number_of(json, wave, "periodUs", 0.0));
        const uint32_t track = argand_json_field(json, at, "track");
        if (track != ARGAND_JSON_NONE && kind_at(json, track) == ARGAND_JSON_OBJECT) {
            const uint32_t repeat = argand_json_field(json, track, "repeat"), keys = argand_json_field(json, track, "keys");
            const bool loop = repeat != ARGAND_JSON_NONE && argand_json_string_equal(json, repeat, "loop");
            const bool ping = repeat != ARGAND_JSON_NONE && argand_json_string_equal(json, repeat, "ping-pong");
            if ((loop || ping) && keys != ARGAND_JSON_NONE && kind_at(json, keys) == ARGAND_JSON_ARRAY) {
                double first = -1.0, last = 0.0;
                for (uint32_t key = argand_json_first(json, keys); key != ARGAND_JSON_NONE; key = argand_json_after(json, keys, key)) {
                    const double t = number_of(json, key, "atUs", 0.0);
                    if (first < 0.0) first = t;
                    last = t;
                }
                if (first >= 0.0 && last > first) add_period(periods, (last - first) * (ping ? 2.0 : 1.0));
            }
        }
    }
    for (uint32_t child = argand_json_first(json, at); child != ARGAND_JSON_NONE; child = argand_json_after(json, at, child))
        find_periods(json, kind == ARGAND_JSON_OBJECT ? child + 1 : child, periods, depth + 1);
}

static void periods_in(const char *text, Periods *periods)
{
    if (!text) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 22, .depth = 64};
    if (argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, &limits, &json, NULL) != ARGAND_RESULT_OK) return;
    find_periods(json, 0, periods, 0);
    argand_json_destroy(json);
}

double project_natural_loop(const Project *project)
{
    Periods periods = {0};
    for (int k = 0; k < project->command_count; ++k) periods_in(project->commands[k], &periods);
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        periods_in(piece->fields, &periods);
        periods_in(piece->motion, &periods);
        for (int k = 0; k < piece->part_count; ++k) periods_in(piece->parts[k], &periods);
    }
    if (!periods.any || periods.too_long) return 0.0;
    return (double)periods.lcm_ms / 1000.0;
}

/* ---- compile --------------------------------------------------------- */

/* The length of the screen being compiled, in microseconds. A track the
 * Argand Stage keyed (it has no "repeat") plays over the timeline and starts
 * again at its end, as the preview does: compiled, it gets a key at 0 and
 * one at the end holding its values, repeats as a loop, and keys past the
 * end (kept in the project, shown out of range) are left out. */
static double loop_us = 60e6;

static void looped(SjBuffer *out, const ArgandJson *json, uint32_t at, int depth);

static void looped_track(SjBuffer *out, const ArgandJson *json, uint32_t track)
{
    const uint32_t keys = argand_json_field(json, track, "keys");
    uint32_t kept[64];
    int count = 0;
    double first = 0.0, last = 0.0;
    for (uint32_t key = keys == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, keys); key != ARGAND_JSON_NONE && count < 62;
         key = argand_json_after(json, keys, key)) {
        const uint32_t t = argand_json_field(json, key, "atUs");
        const double at = t == ARGAND_JSON_NONE ? 0.0 : argand_json_token(json, t)->number;
        if (at > loop_us) continue;
        if (!count) first = at;
        last = at;
        kept[count++] = key;
    }
    if (!count) { const ArgandByteView span = argand_json_span(json, track); sj_put(out, span.data, span.count); return; }
    const uint32_t v0 = argand_json_field(json, kept[0], "value"), vn = argand_json_field(json, kept[count - 1], "value");
    const ArgandByteView first_value = argand_json_span(json, v0), last_value = argand_json_span(json, vn);
    sj_puts(out, "{\"keys\":[");
    bool comma = false;
    if (first > 0.0) { sj_printf(out, "{\"atUs\":0,\"value\":%.*s}", (int)first_value.count, first_value.data); comma = true; }
    for (int k = 0; k < count; ++k) {
        const ArgandByteView span = argand_json_span(json, kept[k]);
        if (comma) sj_puts(out, ",");
        sj_put(out, span.data, span.count);
        comma = true;
    }
    const bool closing = last < loop_us;
    if (closing) sj_printf(out, ",{\"atUs\":%.0f,\"value\":%.*s}", loop_us, (int)last_value.count, last_value.data);
    const int total = count + (first > 0.0) + closing;
    sj_puts(out, total > 1 ? "],\"repeat\":\"loop\"" : "]");
    for (uint32_t name = argand_json_first(json, track); name != ARGAND_JSON_NONE; name = argand_json_after(json, track, name)) {
        if (argand_json_string_equal(json, name, "keys")) continue;
        const ArgandByteView key = argand_json_span(json, name), value = argand_json_span(json, name + 1);
        sj_printf(out, ",%.*s:%.*s", (int)key.count, key.data, (int)value.count, value.data);
    }
    sj_puts(out, "}");
}

static void looped(SjBuffer *out, const ArgandJson *json, uint32_t at, int depth)
{
    const ArgandJsonToken *token = argand_json_token(json, at);
    if (depth > 60 || (token->type != ARGAND_JSON_OBJECT && token->type != ARGAND_JSON_ARRAY)) {
        const ArgandByteView span = argand_json_span(json, at);
        sj_put(out, span.data, span.count);
        return;
    }
    const bool object = token->type == ARGAND_JSON_OBJECT;
    sj_puts(out, object ? "{" : "[");
    bool comma = false;
    for (uint32_t child = argand_json_first(json, at); child != ARGAND_JSON_NONE; child = argand_json_after(json, at, child)) {
        if (comma) sj_puts(out, ",");
        comma = true;
        if (!object) { looped(out, json, child, depth + 1); continue; }
        const ArgandByteView key = argand_json_span(json, child);
        sj_put(out, key.data, key.count);
        sj_puts(out, ":");
        const uint32_t value = child + 1;
        if (argand_json_string_equal(json, child, "track") && argand_json_token(json, value)->type == ARGAND_JSON_OBJECT &&
            argand_json_field(json, value, "repeat") == ARGAND_JSON_NONE)
            looped_track(out, json, value);
        else looped(out, json, value, depth + 1);
    }
    sj_puts(out, object ? "}" : "]");
}

/* text with Argand Stage's tracks looped; malloc'd, or a copy when there are none. */
static char *with_loops(const char *text)
{
    if (!text || !strstr(text, "\"track\"")) return sj_dup(text ? text : "{}");
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 22, .depth = 64};
    if (argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, &limits, &json, NULL) != ARGAND_RESULT_OK) return sj_dup(text);
    SjBuffer out = {0};
    looped(&out, json, 0, 0);
    argand_json_destroy(json);
    return sj_take(&out);
}

/* Text as a JSON string, with a suffix ("label1" "__at"): ids are of their alphabet when loaded, and written as
 * strings all the same, so nothing in one can change the JSON around it. */
static void put_text(SjBuffer *out, const char *text, const char *suffix)
{
    char joined[160];
    snprintf(joined, sizeof joined, "%s%s", text, suffix);
    sj_put_string(out, joined);
}

/* A geometry number: fixed, or the piece's track for it, rounded to cells. */
static void geometry(SjBuffer *out, const Piece *piece, const char *name, int fixed)
{
    char *track = piece->motion ? sj_get(piece->motion, name) : NULL;
    char *loops = track ? with_loops(track) : NULL;
    if (track) sj_printf(out, "{\"expression\":{\"round\":%s}}", loops ? loops : track);
    else sj_printf(out, "%d", fixed);
    free(loops);
    free(track);
}

static void slot(SjBuffer *out, const Piece *piece)
{
    sj_puts(out, "{\"op\":\"box\",\"id\":");
    put_text(out, piece->id, "__at");
    sj_puts(out, ",\"parent\":\"__layers\",\"kind\":\"stack\",\"padding\":{\"left\":");
    geometry(out, piece, "x", piece->x);
    sj_puts(out, ",\"top\":");
    geometry(out, piece, "y", piece->y);
    sj_puts(out, "},\"item\":{\"columns\":{\"min\":");
    geometry(out, piece, "width", piece->w);
    sj_puts(out, ",\"max\":");
    geometry(out, piece, "width", piece->w);
    sj_puts(out, ",\"bounded\":true},\"rows\":{\"min\":");
    geometry(out, piece, "height", piece->h);
    sj_puts(out, ",\"max\":");
    geometry(out, piece, "height", piece->h);
    sj_puts(out, ",\"bounded\":true}}}");
}

/* The piece's own command: its op, id and parent, then each member of its fields as the parse of them gives it (a
 * key, a colon, a value); fields that are not one object add nothing. */
static void element(SjBuffer *out, const Piece *piece)
{
    sj_puts(out, "{\"op\":");
    put_text(out, piece->op, "");
    sj_puts(out, ",\"id\":");
    put_text(out, piece->id, "");
    sj_puts(out, ",\"parent\":");
    put_text(out, piece->id, "__at");
    char *compiled = with_loops(piece->fields);
    ArgandJson *json = NULL;
    if (compiled && argand_json_parse(NULL, (ArgandByteView){compiled, strlen(compiled)}, &file_limits, &json, NULL) == ARGAND_RESULT_OK &&
        argand_json_token(json, 0)->type == ARGAND_JSON_OBJECT) {
        for (uint32_t key = argand_json_first(json, 0); key != ARGAND_JSON_NONE; key = argand_json_after(json, 0, key)) {
            if (argand_json_string_equal(json, key, "op") || argand_json_string_equal(json, key, "id") || argand_json_string_equal(json, key, "parent")) continue;
            const ArgandByteView name = argand_json_span(json, key), value = argand_json_span(json, key + 1);
            sj_puts(out, ",");
            sj_put(out, name.data, name.count);
            sj_puts(out, ":");
            sj_put(out, value.data, value.count);
        }
    }
    argand_json_destroy(json);
    sj_puts(out, "}");
    free(compiled);
}

char *piece_slot(const Piece *piece)
{
    SjBuffer out = {0};
    slot(&out, piece);
    return sj_take(&out);
}

static bool part_is_element(const char *part)
{
    char *parent = sj_get(part, "parent");
    free(parent);
    return parent != NULL;
}

static bool text_member(const char *json, const char *name, char *out, size_t capacity)
{
    char *value = sj_get(json, name);
    const bool ok = value && sj_string(value, out, capacity);
    free(value);
    if (!ok) out[0] = 0;
    return ok;
}

static unsigned text_hash(const char *text)
{
    unsigned h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) h = (h ^ *p) * 16777619u;
    return h;
}

/* Which parts of a piece start hidden: a part listed in its data's hidden, or one inside a part that starts hidden.
 * Read once for the piece: each part's id and parent once, the list once, then each part's state from its parent's
 * through a table of ids, remembered, up to 64 levels (deeper is not hidden). malloc'd, one per part; NULL when
 * none starts hidden or memory is not there (then none is). */
static bool *parts_hidden(const Piece *piece)
{
    if (!piece->data || !piece->part_count) return NULL;
    char *list = sj_get(piece->data, "hidden");
    if (!list) return NULL;
    const int n = piece->part_count;
    char (*ids)[64] = calloc((size_t)n, sizeof *ids), (*parents)[64] = calloc((size_t)n, sizeof *parents);
    signed char *state = calloc((size_t)n, 1);     /* 0 not known yet, 1 shown, 2 hidden */
    int slots = 64;
    while (slots < n * 2) slots *= 2;
    int *table = malloc((size_t)slots * sizeof *table);
    bool *hidden = calloc((size_t)n, sizeof *hidden);
    int *chain = malloc(66 * sizeof *chain);
    bool any = false;
    if (ids && parents && state && table && hidden && chain) {
        for (int i = 0; i < slots; ++i) table[i] = -1;
        for (int k = 0; k < n; ++k) {
            text_member(piece->parts[k], "id", ids[k], sizeof ids[k]);
            text_member(piece->parts[k], "parent", parents[k], sizeof parents[k]);
            if (!ids[k][0]) continue;
            /* Every part, in order: the parts of one id follow each other along their probe, the first first. */
            int at = (int)(text_hash(ids[k]) & (unsigned)(slots - 1));
            while (table[at] >= 0) at = (at + 1) & (slots - 1);
            table[at] = k;
        }
        ArgandJson *json = NULL;
        if (argand_json_parse(NULL, (ArgandByteView){list, strlen(list)}, &file_limits, &json, NULL) == ARGAND_RESULT_OK && argand_json_token(json, 0)->type == ARGAND_JSON_ARRAY) {
            for (uint32_t entry = argand_json_first(json, 0); entry != ARGAND_JSON_NONE; entry = argand_json_after(json, 0, entry)) {
                char id[64];
                if (argand_json_string(json, entry, id, sizeof id, NULL) != ARGAND_RESULT_OK) continue;
                /* Every part of that id is listed. */
                for (int at = (int)(text_hash(id) & (unsigned)(slots - 1)); table[at] >= 0; at = (at + 1) & (slots - 1))
                    if (!strcmp(ids[table[at]], id)) state[table[at]] = 2;
            }
        }
        argand_json_destroy(json);
        for (int k = 0; k < n; ++k) {
            int length = 0, at = k;
            signed char found = 1;
            while (length <= 64) {
                if (state[at]) { found = state[at]; break; }
                chain[length++] = at;
                if (!parents[at][0]) break;
                /* The first other part of the parent's id, as a search through the parts finds it. */
                int up = -1;
                for (int slot = (int)(text_hash(parents[at]) & (unsigned)(slots - 1)); table[slot] >= 0 && up < 0; slot = (slot + 1) & (slots - 1))
                    if (table[slot] != at && !strcmp(ids[table[slot]], parents[at])) up = table[slot];
                if (up < 0) break;
                at = up;
            }
            if (length > 64) found = 1;
            for (int i = 0; i < length; ++i) state[chain[i]] = found;
        }
        for (int k = 0; k < n; ++k) if ((hidden[k] = state[k] == 2)) any = true;
    }
    free(ids); free(parents); free(state); free(table); free(chain); free(list);
    if (!any) { free(hidden); return NULL; }
    return hidden;
}

/* A piece's commands: its resources, its slot, itself, then its child elements. */
static void piece_commands(SjBuffer *out, const Piece *piece, bool comma)
{
    for (int k = 0; k < piece->part_count; ++k)
        if (!part_is_element(piece->parts[k])) { if (comma) sj_puts(out, ","); sj_puts(out, piece->parts[k]); comma = true; }
    if (comma) sj_puts(out, ",");
    slot(out, piece);
    sj_puts(out, ",");
    element(out, piece);
    bool *hidden = parts_hidden(piece);
    for (int k = 0; k < piece->part_count; ++k)
        if (part_is_element(piece->parts[k]) && !(hidden && hidden[k])) { sj_puts(out, ","); sj_puts(out, piece->parts[k]); }
    free(hidden);
}

/* The fields of an element of the project by id (a piece's fields, or a part command); borrowed. */
static const char *fields_of(const Project *project, const char *id)
{
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        if (!strcmp(piece->id, id)) return piece->fields;
        for (int k = 0; k < piece->part_count; ++k) {
            char part[64];
            text_member(piece->parts[k], "id", part, sizeof part);
            if (!strcmp(part, id)) return piece->parts[k];
        }
    }
    return NULL;
}

/* The op of an element of the project by id: a piece or a part. */
static bool op_of(const Project *project, const char *id, char *out, size_t capacity)
{
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        if (!strcmp(piece->id, id)) { snprintf(out, capacity, "%s", piece->op); return true; }
        for (int k = 0; k < piece->part_count; ++k) {
            char part[64];
            text_member(piece->parts[k], "id", part, sizeof part);
            if (!strcmp(part, id)) return text_member(piece->parts[k], "op", out, capacity);
        }
    }
    return false;
}

/* The commands that bring back a hidden part: it and the parts inside it, in order. */
static void show_commands(SjBuffer *out, const Project *project, const char *id, bool *comma)
{
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        for (int k = 0; k < piece->part_count; ++k) {
            char part[64], parent[64];
            text_member(piece->parts[k], "id", part, sizeof part);
            if (strcmp(part, id)) continue;
            if (*comma) sj_puts(out, ",");
            sj_puts(out, piece->parts[k]);
            *comma = true;
            for (int j = 0; j < piece->part_count; ++j) {
                text_member(piece->parts[j], "parent", parent, sizeof parent);
                char child[64];
                text_member(piece->parts[j], "id", child, sizeof child);
                if (!strcmp(parent, id)) show_commands(out, project, child, comma);
            }
            return;
        }
    }
}

/* A typed value as JSON: a number, true or false, or text. */
static void typed_value(SjBuffer *out, const char *text)
{
    double number;
    if (argand_json_decimal((ArgandByteView){text, strlen(text)}, &number) == ARGAND_RESULT_OK) { char n[48]; sj_number_text(number, n, sizeof n); sj_puts(out, n); }
    else if (!strcmp(text, "true") || !strcmp(text, "false")) sj_puts(out, text);
    else sj_put_string(out, text);
}

/* A value of parsed JSON as text; malloc'd. */
static char *span_text_of(const ArgandJson *json, uint32_t at)
{
    const ArgandByteView span = argand_json_span(json, at);
    char *copy = malloc(span.count + 1);
    if (copy) { memcpy(copy, span.data, span.count); copy[span.count] = 0; }
    return copy;
}

/* Every rule of every piece, as a scene trigger on the event it waits for; earlier, as Studios up to 2.1.1 wrote
 * the rules that show a part: its commands alone. The rule of trigger number, if there is one, in words ("show page,
 * as a rule of button says"). */
static void rules(SjBuffer *out, const Project *project, bool earlier, int number, char *words, size_t capacity)
{
    int trigger = 1;
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        char *list = piece->data ? sj_get(piece->data, "rules") : NULL;
        ArgandJson *parsed = NULL;
        if (list && argand_json_parse(NULL, (ArgandByteView){list, strlen(list)}, &file_limits, &parsed, NULL) != ARGAND_RESULT_OK) parsed = NULL;
        free(list);
        const bool listed = parsed && argand_json_token(parsed, 0)->type == ARGAND_JSON_ARRAY;
        for (uint32_t entry = listed ? argand_json_first(parsed, 0) : ARGAND_JSON_NONE; entry != ARGAND_JSON_NONE; entry = argand_json_after(parsed, 0, entry)) {
            char *rule = span_text_of(parsed, entry);
            if (!rule) break;
            char when[40], action[16], target[64], field[112], value[400], source[64], op[32], from[16], extra[64] = "";
            text_member(rule, "when", when, sizeof when);
            text_member(rule, "from", from, sizeof from);
            text_member(rule, "do", action, sizeof action);
            text_member(rule, "target", target, sizeof target);
            text_member(rule, "field", field, sizeof field);
            text_member(rule, "value", value, sizeof value);
            if (!text_member(rule, "source", source, sizeof source) || !source[0]) snprintf(source, sizeof source, "%s", piece->id);
            if (!when[0]) snprintf(when, sizeof when, "activated");
            if (!target[0]) snprintf(target, sizeof target, "%s", piece->id);
            SjBuffer commands = {0};
            bool comma = false;
            if (!strcmp(action, "hide")) { sj_puts(&commands, "{\"op\":\"remove\",\"id\":"); put_text(&commands, target, ""); sj_puts(&commands, "}"); comma = true; }
            else if (!strcmp(action, "show")) {
                /* Nothing runs while the part is shown. */
                SjBuffer part = {0};
                show_commands(&part, project, target, &comma);
                char *shown = sj_take(&part);
                if (comma && shown && earlier) sj_puts(&commands, shown);
                else if (comma && shown) {
                    sj_puts(&commands, "{\"op\":\"batch\",\"unless\":");
                    put_text(&commands, target, "");
                    sj_printf(&commands, ",\"commands\":[%s]}", shown);
                }
                free(shown);
            }
            else if (!strcmp(action, "focus")) { sj_puts(&commands, "{\"op\":\"focus\",\"id\":"); put_text(&commands, target, ""); sj_puts(&commands, "}"); comma = true; }
            else if (field[0] && op_of(project, target, op, sizeof op)) {
                /* The value: typed, or read from the value the trigger writes (the event's value, its text or its time). */
                const bool words = !strcmp(from, "event-text"), live = words || !strcmp(from, "event-value") || !strcmp(from, "event-time");
                SjBuffer set = {0};
                if (live) sj_printf(&set, "{\"expression\":{\"path\":\"/studio/rule/%d\"}}", trigger);
                else typed_value(&set, value);
                char *json = sj_take(&set);
                /* A nested option (emitter.startUs) sets its whole top-level option, the rest as authored. */
                char top[112];
                snprintf(top, sizeof top, "%s", field);
                char *dot = strchr(top, '.');
                char *member = NULL;
                if (dot) {
                    *dot = 0;
                    const char *fields = fields_of(project, target);
                    char *base = fields ? sj_get(fields, top) : NULL;
                    member = json ? sj_set(base && base[0] == '{' ? base : "{}", dot + 1, json) : NULL;
                    free(base);
                }
                sj_puts(&commands, "{\"op\":");
                put_text(&commands, op, "");
                sj_puts(&commands, ",\"id\":");
                put_text(&commands, target, "");
                sj_puts(&commands, ",");
                sj_put_string(&commands, top);
                sj_puts(&commands, ":");
                sj_puts(&commands, member ? member : json ? json : "null");
                sj_puts(&commands, "}");
                free(member);
                free(json);
                comma = true;
                if (live) {
                    /* Written by the trigger before its commands run. */
                    sj_printf(out, ",{\"op\":\"define\",\"path\":\"/studio/rule/%d\",\"value\":%s}", trigger, words ? "\"\"" : "0");
                    snprintf(extra, sizeof extra, "%s", words ? ",\"expression\":{\"intentPath\":\"/text\"}" : !strcmp(from, "event-value") ? ",\"valueFrom\":\"intentValue\"" : ",\"expression\":{\"time\":\"us\"}");
                }
            }
            char *list = sj_take(&commands);
            if (comma && list) {
                /* An event rule rides on a scalar that always holds: the value /studio/rules, 1. */
                if (trigger == 1) sj_puts(out, ",{\"op\":\"define\",\"path\":\"/studio/rules\",\"value\":1,\"readonly\":true}");
                char event[160];
                snprintf(event, sizeof event, "/element/%s/%s", source, when);
                sj_printf(out, ",{\"op\":\"trigger\",\"id\":%d,\"source\":\"/studio/rules\",\"threshold\":0,\"event\":", trigger);
                put_text(out, event, "");
                if (extra[0]) sj_printf(out, ",\"target\":\"/studio/rule/%d\"%s", trigger, extra);
                sj_printf(out, ",\"commands\":[%s]}", list);
                if (trigger == number && words) {
                    const bool sets = strcmp(action, "hide") && strcmp(action, "show") && strcmp(action, "focus");
                    snprintf(words, capacity, "%s%s%s%s, as a rule of %s says", sets ? "set " : action, sets ? field : "",
                             sets ? " of " : " ", target, piece->id);
                }
                ++trigger;
            }
            free(list);
            free(rule);
        }
        argand_json_destroy(parsed);
    }
}

bool project_rule_words(const Project *project, int number, char *words, size_t capacity)
{
    SjBuffer unused = {0};
    words[0] = 0;
    rules(&unused, project, false, number, words, capacity);
    free(sj_take(&unused));
    return words[0] != 0;
}

char *project_feeds(const Project *project)
{
    SjBuffer out = {0};
    sj_puts(&out, "[");
    bool comma = false;
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        char *list = piece->data ? sj_get(piece->data, "feeds") : NULL;
        ArgandJson *parsed = NULL;
        if (list && argand_json_parse(NULL, (ArgandByteView){list, strlen(list)}, &file_limits, &parsed, NULL) != ARGAND_RESULT_OK) parsed = NULL;
        free(list);
        const bool listed = parsed && argand_json_token(parsed, 0)->type == ARGAND_JSON_ARRAY;
        for (uint32_t entry = listed ? argand_json_first(parsed, 0) : ARGAND_JSON_NONE; entry != ARGAND_JSON_NONE; entry = argand_json_after(parsed, 0, entry)) {
            char *feed = span_text_of(parsed, entry);
            if (!feed) break;
            char target[64], op[32];
            if (!text_member(feed, "target", target, sizeof target) || !target[0]) snprintf(target, sizeof target, "%s", piece->id);
            if (op_of(project, target, op, sizeof op)) {
                char *with_op = sj_set(feed, "op", NULL), *quoted_op = sj_quote(op), *quoted_id = sj_quote(target);
                char *a = with_op && quoted_op ? sj_set(with_op, "op", quoted_op) : NULL;
                char *b = a && quoted_id ? sj_set(a, "id", quoted_id) : NULL;
                char *c = b ? sj_set(b, "target", NULL) : NULL;
                if (c) { if (comma) sj_puts(&out, ","); sj_puts(&out, c); comma = true; }
                free(with_op); free(quoted_op); free(quoted_id); free(a); free(b); free(c);
            }
            free(feed);
        }
        argand_json_destroy(parsed);
    }
    sj_puts(&out, "]");
    return sj_take(&out);
}

char *piece_steps(const Piece *piece)
{
    SjBuffer out = {0};
    sj_puts(&out, "[");
    piece_commands(&out, piece, false);
    sj_puts(&out, "]");
    return sj_take(&out);
}

static bool text_member_of(const char *json, const char *name, char *out, size_t capacity)
{
    char *value = sj_get(json, name);
    const bool ok = value && sj_string(value, out, capacity);
    free(value);
    if (!ok) out[0] = 0;
    return ok;
}

bool project_palette(const char *name, ArgandPagePalette *out)
{
    size_t index;
    ArgandNamedPalette named;
    if (argand_page_palette_find(name, &index) == ARGAND_RESULT_OK) return argand_page_palette_get(index, out) == ARGAND_RESULT_OK;
    return argand_shipped_palette_find((ArgandByteView){name, strlen(name)}, &index) == ARGAND_RESULT_OK && argand_shipped_palette_get(index, &named) == ARGAND_RESULT_OK &&
           argand_page_palette_make(named.colors, named.background, named.ink, out) == ARGAND_RESULT_OK;
}

bool project_glyphs_valid(const char *name) { ArgandGlyphStyle style; return !name[0] || argand_glyph_style_parse(name, &style) == ARGAND_RESULT_OK; }
bool project_colors_valid(const char *name) { ArgandPagePalette page; return !name[0] || project_palette(name, &page); }

static void steps(SjBuffer *out, const Project *project, bool earlier)
{
    loop_us = (project->seconds > 0.0 ? project->seconds : 60.0) * 1e6;
    sj_puts(out, "[{\"op\":\"panel\",\"id\":\"__screen\",\"fill\":");
    put_text(out, project->background, "");
    sj_puts(out, "},");
    sj_printf(out, "{\"op\":\"box\",\"id\":\"__layers\",\"parent\":\"__screen\",\"kind\":\"stack\",\"item\":{\"columns\":{\"min\":%d,\"max\":%d,"
                   "\"bounded\":true},\"rows\":{\"min\":%d,\"max\":%d,\"bounded\":true}}}",
              project->columns, project->columns, project->rows, project->rows);
    /* The screen's own commands, each after the ones it names: a material
     * after its paints, lettering after its font. */
    const int n = project->command_count;
    char (*ids)[64] = calloc((size_t)(n ? n : 1), sizeof *ids);
    bool *done = calloc((size_t)(n ? n : 1), sizeof *done);
    for (int k = 0; ids && k < n; ++k) {
        char *text = sj_get(project->commands[k], "id");
        if (!text || !sj_string(text, ids[k], sizeof ids[k])) ids[k][0] = 0;
        free(text);
    }
    for (int emitted = 0, pass = 0; ids && done && emitted < n && pass <= n; ++pass)
        for (int k = 0; k < n; ++k) {
            if (done[k]) continue;
            /* Waiting on another command it names that is not out yet (a cycle goes out as it stands). */
            bool waiting = false;
            for (int other = 0; other < n && !waiting && pass < n; ++other) {
                if (other == k || done[other] || !ids[other][0]) continue;
                char quoted[70];
                snprintf(quoted, sizeof quoted, "\"%s\"", ids[other]);
                const char *found = strstr(project->commands[k], quoted);
                waiting = found != NULL;
            }
            if (waiting) continue;
            sj_puts(out, ",");
            sj_puts(out, project->commands[k]);
            done[k] = true;
            ++emitted;
        }
    free(ids);
    free(done);
    for (int i = 0; i < project->count; ++i) piece_commands(out, &project->pieces[i], true);
    rules(out, project, earlier, 0, NULL, 0);
    /* How the whole screen is shown, where that is not as it was made. */
    ArgandPagePalette made;
    const bool recolored = project->colors[0] && argand_page_palette_get((size_t)project->story, &made) == ARGAND_RESULT_OK;
    if (project->glyphs[0] || recolored) {
        sj_puts(out, ",{\"op\":\"look\"");
        if (project->glyphs[0]) { sj_puts(out, ",\"glyphs\":"); put_text(out, project->glyphs, ""); }
        if (recolored) { sj_puts(out, ",\"made\":"); put_text(out, made.name, ""); sj_puts(out, ",\"colors\":"); put_text(out, project->colors, ""); }
        sj_puts(out, "}");
    }
    /* The element a piece gives the focus to when the screen opens (a Gallery screen's prompt). */
    for (int i = 0; i < project->count; ++i) {
        char focus[64];
        if (project->pieces[i].data && text_member_of(project->pieces[i].data, "focus", focus, sizeof focus) && focus[0])
            { sj_puts(out, ",{\"op\":\"focus\",\"id\":"); put_text(out, focus, ""); sj_puts(out, "}"); }
    }
    sj_puts(out, "]");
}

char *project_steps(const Project *project)
{
    SjBuffer out = {0};
    steps(&out, project, false);
    return sj_take(&out);
}

char *project_steps_earlier(const Project *project)
{
    SjBuffer out = {0};
    steps(&out, project, true);
    return sj_take(&out);
}

char *project_document(const Project *project)
{
    SjBuffer out = {0};
    sj_printf(&out, "{\"size\":[%d,%d],\"timeUs\":0,\"steps\":", project->columns, project->rows);
    steps(&out, project, false);
    /* The script after the commands, as the document had it. */
    const char *open = project->script ? strchr(project->script, '[') : NULL, *close = open ? strrchr(open, ']') : NULL;
    const char *first = open ? open + 1 : NULL;
    while (first && first < close && (*first == ' ' || *first == '\n' || *first == '\t' || *first == '\r')) ++first;
    if (first && first < close && out.count && out.text[out.count - 1] == ']') {
        --out.count;
        sj_puts(&out, ",");
        sj_put(&out, first, (size_t)(close - first));
        sj_puts(&out, "]");
    }
    sj_puts(&out, "}");
    return sj_take(&out);
}

/* ---- the project file ------------------------------------------------ */

/* What is on the screen, from its background on; gallery: with the answer about the Gallery, which a file of the second
 * version has in the middle of it. */
static void body(SjBuffer *out, const Project *project, bool gallery)
{
    char *commands = project_commands_json(project);
    sj_puts(out, "\"background\":");
    put_text(out, project->background, "");
    sj_printf(out, ",\"timeUs\":0,\"seed\":2030,"
                   "\"story\":%d,\"seconds\":%.3f,\"secondsChosen\":%s,\"commands\":%s",
              project->story, project->seconds,
              project->seconds_chosen ? "true" : "false", commands ? commands : "[]");
    free(commands);
    /* Before the elements, where a reader of the file meets them. */
    if (project->note) { sj_puts(out, ",\"note\":"); sj_put_string(out, project->note); }
    if (gallery && project->share[0]) {
        sj_puts(out, ",\"gallery\":{\"share\":");
        put_text(out, project->share, "");
        sj_puts(out, ",\"answered\":");
        put_text(out, project->share_date, "");
        sj_puts(out, "}");
    }
    if (project->glyphs[0]) { sj_puts(out, ",\"glyphs\":"); put_text(out, project->glyphs, ""); }
    if (project->colors[0]) { sj_puts(out, ",\"colors\":"); put_text(out, project->colors, ""); }
    if (project->feed[0]) { sj_puts(out, ",\"feed\":"); put_text(out, project->feed, ""); }
    if (project->sources) sj_printf(out, ",\"sources\":%s", project->sources);
    if (project->script) sj_printf(out, ",\"script\":%s", project->script);
    sj_puts(out, ",\"elements\":[");
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        sj_puts(out, i ? ",{\"id\":" : "{\"id\":");
        put_text(out, piece->id, "");
        sj_puts(out, ",\"op\":");
        put_text(out, piece->op, "");
        /* What it was placed as. Where that is not known it is the id, as Studios before 3.0 always wrote. */
        sj_puts(out, ",\"name\":");
        sj_put_string(out, piece->called[0] ? piece->called : piece->id);
        sj_printf(out, ",\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"fields\":%s,\"activation\":[]",
                  piece->x, piece->y, piece->w, piece->h, piece->fields ? piece->fields : "{}");
        if (piece->motion) sj_printf(out, ",\"motion\":%s", piece->motion);
        if (piece->part_count) {
            char *parts = piece_parts_json(piece);
            sj_printf(out, ",\"parts\":%s", parts ? parts : "[]");
            free(parts);
        }
        if (piece->data) sj_printf(out, ",\"data\":%s", piece->data);
        if (piece->placed) sj_printf(out, ",\"placed\":%s", piece->placed);
        sj_puts(out, "}");
    }
    sj_puts(out, "],\"timeline\":[]");
}

char *project_screen_body(const Project *project)
{
    SjBuffer out = {0};
    sj_puts(&out, "{");
    body(&out, project, false);
    sj_puts(&out, "}");
    return sj_take(&out);
}

char *project_save(const Project *project)
{
    if (project_is_wide(project)) return project_save_wide(project);
    SjBuffer out = {0};
    sj_puts(&out, "{\"schema\":\"argand.project.v2\",\"name\":");
    sj_put_string(&out, project->name);
    sj_printf(&out, ",\"viewport\":{\"columns\":%d,\"rows\":%d},", project->columns, project->rows);
    body(&out, project, true);
    sj_puts(&out, "}");
    return sj_take(&out);
}

/* ---- what a file may hold ----------------------------------------- */

/* The code point at p, and its length in bytes; a byte that does not start UTF-8 is itself, length 1. */
static uint32_t code_at(const unsigned char *p, int *length)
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

/* A code point that can end a line, reorder text or hide in it where generated text is read: controls (C0, DEL,
 * C1), the line and paragraph separators, the bidi controls and marks, and the byte order mark. */
bool project_code_unsafe(uint32_t code)
{
    return code < 0x20 || code == 0x7f || (code >= 0x80 && code <= 0x9f) || code == 0x2028 || code == 0x2029 ||
           (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069) || code == 0x200e || code == 0x200f ||
           code == 0x061c || code == 0xfeff;
}

bool project_name_valid(const char *name, char *why, size_t capacity)
{
    if (!name[0]) { snprintf(why, capacity, "its name is empty"); return false; }
    for (const unsigned char *p = (const unsigned char *)name; *p;) {
        int n;
        const uint32_t code = code_at(p, &n);
        if (project_code_unsafe(code)) { snprintf(why, capacity, "its name holds U+%04X, which a name may not hold", (unsigned)code); return false; }
        if (code == '/' || code == '\\') { snprintf(why, capacity, "its name holds a slash"); return false; }
        p += n;
    }
    return true;
}

void project_name_from(const char *text, char *out, size_t capacity)
{
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p && k + 5 < capacity;) {
        int n;
        const uint32_t code = code_at(p, &n);
        const bool keep = !project_code_unsafe(code) && code != '/' && code != '\\';
        if (keep) { memcpy(out + k, p, (size_t)n); k += (size_t)n; }
        else if (k && out[k - 1] != '-') out[k++] = '-';
        p += n;
    }
    out[k] = 0;
    if (!k) snprintf(out, capacity, "imported");
}

bool project_id_valid(const char *id, size_t capacity)
{
    const size_t n = strlen(id);
    if (!n || n >= capacity) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    }
    return strcmp(id, ".") && strcmp(id, "..");
}

/* Text of a small alphabet: an op or an event name (a-z, 0-9, -), a feed's name (also _), a date (0-9, -). */
static bool alphabet(const char *text, const char *extra)
{
    for (const char *p = text; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || strchr(extra, *p))) return false;
    return true;
}

/* The op of a command, read; "" when it has none. */
static void op_of_command(const char *command, char *out, size_t capacity)
{
    char *op = sj_get(command, "op");
    if (!op || !sj_string(op, out, capacity)) out[0] = 0;
    free(op);
}
bool project_screen_value(const char *command)
{
    char *text = sj_get(command, "path"), path[1024] = "";
    const bool read = text && sj_string(text, path, sizeof path);
    free(text);
    return read && path[0] && strncmp(path, "/studio/", 8);
}


/* What the scene and Argand Stage hold: pieces are elements of the vocabulary, their parts elements or resources,
 * the screen's own commands anything but elements; the colour story is one of Argand Stage's; a Gallery feed is
 * one this Argand Stage has. */
static bool project_meaning(const Project *project, int most_rules, char *why, size_t capacity)
{
    if (!vocab_count()) { snprintf(why, capacity, "the scene's vocabulary is not loaded"); return false; }
    if (project->story < 0 || project->story >= ARGAND_KIT_STORY_COUNT) { snprintf(why, capacity, "its colour story is out of range"); return false; }
    if (!project_glyphs_valid(project->glyphs)) { snprintf(why, capacity, "it is drawn with %s, which is no glyph style of the SDK", project->glyphs); return false; }
    if (!project_colors_valid(project->colors)) { snprintf(why, capacity, "it is shown in %s, which is no palette of the SDK", project->colors); return false; }
    if (project->feed[0] && example_find(project->feed) < 0) { snprintf(why, capacity, "it names a Gallery feed, %s, that this Argand Stage does not have", project->feed); return false; }
    char op[40];
    /* What the scene holds in all: its triggers (one per rule) and its resources. */
    int rules = 0, resources = project->command_count;
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        char *list = piece->data ? sj_get(piece->data, "rules") : NULL;
        ArgandJson *parsed = NULL;
        if (list && argand_json_parse(NULL, (ArgandByteView){list, strlen(list)}, &file_limits, &parsed, NULL) == ARGAND_RESULT_OK)
            rules += (int)argand_json_token(parsed, 0)->count;
        argand_json_destroy(parsed);
        free(list);
        for (int k = 0; k < piece->part_count; ++k) {
            op_of_command(piece->parts[k], op, sizeof op);
            const Op *known = vocab_op(op);
            if (known && known->resource) ++resources;
        }
    }
    if (rules > most_rules) {
        snprintf(why, capacity, "it has %d rules in all; the scene holds %d", rules, most_rules);
        return false;
    }
    if (resources > PROJECT_RESOURCES_MAX) {
        snprintf(why, capacity, "it has %d resources in all; the scene holds %d", resources, PROJECT_RESOURCES_MAX);
        return false;
    }
    for (int k = 0; k < project->command_count; ++k) {
        op_of_command(project->commands[k], op, sizeof op);
        const Op *known = vocab_op(op);
        /* A resource or a value, and nothing else: what the load checks, held to again for a project made another way. */
        if (!strcmp(op, "define") && project_screen_value(project->commands[k])) continue;
        if (!known || !known->resource) { snprintf(why, capacity, "the screen holds a command of op %s, which is no resource of the scene nor a value of its own", op); return false; }
    }
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        const Op *known = vocab_op(piece->op);
        if (!known || !known->element) { snprintf(why, capacity, "piece %s is of op %s, which is no element of the scene", piece->id, piece->op); return false; }
        for (int k = 0; k < piece->part_count; ++k) {
            op_of_command(piece->parts[k], op, sizeof op);
            known = vocab_op(op);
            if (!known || (!known->element && !known->resource)) {
                snprintf(why, capacity, "piece %s holds a part of op %s, which is no element or resource of the scene", piece->id, op);
                return false;
            }
        }
    }
    return true;
}

/* What the project file may hold where it is written into what Argand Stage generates: names without line
 * breaks or direction controls, and ids, ops, colours, dates and feed names of their alphabets. */
static bool project_check(const Project *project, char *why, size_t capacity)
{
    if (!project_name_valid(project->name, why, capacity)) return false;
    bool hex = strlen(project->background) == 7 && project->background[0] == '#';
    for (int i = 1; hex && i < 7; ++i) hex = strchr("0123456789abcdefABCDEF", project->background[i]) != NULL;
    if (!hex) { snprintf(why, capacity, "its background is not a colour (#rrggbb)"); return false; }
    if (project->share[0] && strcmp(project->share, "yes") && strcmp(project->share, "no") && strcmp(project->share, "later")) {
        snprintf(why, capacity, "its Gallery answer is not yes, no or later");
        return false;
    }
    if (!alphabet(project->share_date, "-")) { snprintf(why, capacity, "its Gallery answer's date is not a date"); return false; }
    if (!alphabet(project->feed, "_-")) { snprintf(why, capacity, "its feed's name is not a feed's name"); return false; }
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        if (!project_id_valid(piece->id, sizeof piece->id)) { snprintf(why, capacity, "a piece's id is not a scene id"); return false; }
        if (!piece->op[0] || !alphabet(piece->op, "-")) { snprintf(why, capacity, "piece %s has an op of another alphabet", piece->id); return false; }
    }
    return true;
}

/* ---- the members of a project file, as parsed ---- */

/* A member's name for a reason: as it is when it is of the id alphabet, otherwise said to be not. */
static void name_of(const ArgandJson *j, uint32_t key, char *out, size_t capacity)
{
    char text[48];
    if (argand_json_string(j, key, text, sizeof text, NULL) == ARGAND_RESULT_OK && project_id_valid(text, 40)) snprintf(out, capacity, "`%s`", text);
    else snprintf(out, capacity, "a member named outside the id alphabet");
}

/* Whether a value holds a command anywhere inside it: an object with a member named op. */
static bool holds_op(const ArgandJson *j, uint32_t at)
{
    const ArgandJsonType type = argand_json_token(j, at)->type;
    if (type != ARGAND_JSON_OBJECT && type != ARGAND_JSON_ARRAY) return false;
    for (uint32_t child = argand_json_first(j, at); child != ARGAND_JSON_NONE; child = argand_json_after(j, at, child)) {
        if (type == ARGAND_JSON_OBJECT && argand_json_string_equal(j, child, "op")) return true;
        if (holds_op(j, type == ARGAND_JSON_OBJECT ? child + 1 : child)) return true;
    }
    return false;
}

static const Field *field_named(const Field *fields, int count, const ArgandJson *j, uint32_t key)
{
    for (int k = 0; k < count; ++k)
        if (argand_json_string_equal(j, key, fields[k].name)) return &fields[k];
    return NULL;
}

/* A member an op takes: one of its own fields, or for an element one of the fields every element takes. Exact names
 * only: a dotted name is no member. */
static const Field *op_field(const Op *op, const ArgandJson *j, uint32_t key)
{
    const Field *field = field_named(op->fields, op->field_count, j, key);
    if (!field && op->element) {
        int count;
        const Field *common = vocab_common(&count);
        field = field_named(common, count, j, key);
    }
    return field;
}

static bool is_id(const ArgandJson *j, uint32_t at)
{
    char text[80];
    return argand_json_token(j, at)->type == ARGAND_JSON_STRING && argand_json_string(j, at, text, sizeof text, NULL) == ARGAND_RESULT_OK &&
           project_id_valid(text, 64);
}

/* A command of the screen or a part of a piece: an object of an op the scene has, whose id (and an element's parent)
 * are scene ids and whose other members are that op's fields, none holding a command but a field of JSON. */
const char *project_op_places(const Op *op)
{
    if (op && op->resource) return "commands,parts";
    if (op && op->element) return "pieces,parts";
    return "";
}

/* Whether a project may hold a command of this op among the screen's own commands (screen) or a piece's parts. */
static bool op_held(const Op *op, bool screen)
{
    return screen ? op && op->resource : op && (op->element || op->resource);
}

bool project_script_step(const ArgandJson *j, uint32_t at, const char *what, char *why, size_t capacity)
{
    const ArgandJsonToken *step = argand_json_token(j, at);
    char name[16] = "";
    const uint32_t member = step->type == ARGAND_JSON_OBJECT && step->count == 1 ? argand_json_first(j, at) : ARGAND_JSON_NONE;
    if (member != ARGAND_JSON_NONE) argand_json_string(j, member, name, sizeof name, NULL);
    const ArgandJsonToken *value = member != ARGAND_JSON_NONE ? argand_json_token(j, member + 1) : NULL;
    const bool ok = value && ((!strcmp(name, "advance") && value->type == ARGAND_JSON_NUMBER && value->number >= 0 && value->number <= 9007199254740992.0) ||
                              (!strcmp(name, "render") && value->type == ARGAND_JSON_TRUE) ||
                              ((!strcmp(name, "text") || !strcmp(name, "paste")) && value->type == ARGAND_JSON_STRING));
    if (!ok) snprintf(why, capacity, "%s is not one of advance (microseconds), render (true), text or paste (a string)", what);
    return ok;
}

static bool command_ok(const ArgandJson *j, uint32_t at, const char *what, bool screen, char *why, size_t capacity)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) { snprintf(why, capacity, "%s is not an object", what); return false; }
    char name[40] = "";
    const uint32_t op_at = argand_json_field(j, at, "op");
    if (op_at == ARGAND_JSON_NONE || argand_json_string(j, op_at, name, sizeof name, NULL) != ARGAND_RESULT_OK || !name[0] || !alphabet(name, "-")) {
        snprintf(why, capacity, "%s has no op, or one of another alphabet", what);
        return false;
    }
    const Op *op = vocab_op(name);
    if (!op) { snprintf(why, capacity, "%s is of op %s, which the scene does not have", what, name); return false; }
    /* Only what the screen draws: resources and values (define) among the screen's commands, elements and resources
     * among a piece's parts; never a command of the scene (batch, trigger, schedule, set, reset, ...). A value under
     * /studio/ is the Stage's own, which it makes for a piece's rules. */
    const bool value = screen && !strcmp(name, "define");
    if (value) {
        char path[1024] = "";
        const uint32_t path_at = argand_json_field(j, at, "path");
        if (path_at != ARGAND_JSON_NONE) (void)argand_json_string(j, path_at, path, sizeof path, NULL);
        if (!path[0] || !strncmp(path, "/studio/", 8)) { snprintf(why, capacity, "%s defines a value under /studio/, or of no path, which a screen does not hold: Argand Stage keeps /studio/ for a piece's rules", what); return false; }
    }
    if (!value && !op_held(op, screen)) {
        snprintf(why, capacity, "%s is of op %s, which is not a resource%s of the scene", what, name, screen ? "" : " or an element");
        return false;
    }
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char member[64];
        name_of(j, key, member, sizeof member);
        if (argand_json_string_equal(j, key, "op")) continue;
        const bool parent = argand_json_string_equal(j, key, "parent");
        if (parent && !op->element) {
            snprintf(why, capacity, "%s, a %s, has a member `parent`, which only an element has", what, name);
            return false;
        }
        if (parent || argand_json_string_equal(j, key, "id")) {
            if (!is_id(j, key + 1)) { snprintf(why, capacity, "%s, a %s command, has an id that is not a scene id", what, name); return false; }
            continue;
        }
        const Field *field = op_field(op, j, key);
        if (!field) { snprintf(why, capacity, "%s has a member %s, which is not a field of %s", what, member, name); return false; }
        /* No member holds a command, a field of JSON included: nothing a project holds is run as one. */
        if (holds_op(j, key + 1)) {
            snprintf(why, capacity, "%s holds a command in its member %s", what, member);
            return false;
        }
    }
    return true;
}

/* A piece's fields: an object of the fields of its op, without the op, id and parent the piece sets itself, none
 * holding a command. An op the scene does not have is named by project_meaning. */
static bool fields_ok(const ArgandJson *j, uint32_t at, const char *op_name, const char *piece, char *why, size_t capacity)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) { snprintf(why, capacity, "piece %s: its fields are not an object", piece); return false; }
    const Op *op = vocab_op(op_name);
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char member[64];
        name_of(j, key, member, sizeof member);
        if (argand_json_string_equal(j, key, "op") || argand_json_string_equal(j, key, "id") || argand_json_string_equal(j, key, "parent")) {
            snprintf(why, capacity, "piece %s: its fields hold %s, which the piece itself sets", piece, member);
            return false;
        }
        if (!op) continue;
        const Field *field = op_field(op, j, key);
        if (!field) { snprintf(why, capacity, "piece %s: its fields hold %s, which is not a field of %s", piece, member, op_name); return false; }
        if (holds_op(j, key + 1)) {
            snprintf(why, capacity, "piece %s: its field %s holds a command", piece, member);
            return false;
        }
    }
    return true;
}

/* A piece's motion: an object of x, y, width and height, each an object (a track or an expression) holding no command. */
static bool motion_ok(const ArgandJson *j, uint32_t at, const char *piece, char *why, size_t capacity)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) { snprintf(why, capacity, "piece %s: its motion is not an object", piece); return false; }
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char member[64];
        name_of(j, key, member, sizeof member);
        if (!argand_json_string_equal(j, key, "x") && !argand_json_string_equal(j, key, "y") && !argand_json_string_equal(j, key, "width") &&
            !argand_json_string_equal(j, key, "height")) {
            snprintf(why, capacity, "piece %s: its motion holds %s, which is not x, y, width or height", piece, member);
            return false;
        }
        if (argand_json_token(j, key + 1)->type != ARGAND_JSON_OBJECT) {
            snprintf(why, capacity, "piece %s: its motion's %s is not an object", piece, member);
            return false;
        }
        if (holds_op(j, key + 1)) { snprintf(why, capacity, "piece %s: its motion's %s holds a command", piece, member); return false; }
    }
    return true;
}

/* A value of a member of Argand Stage's own data, of the kind its field says (list or one). */
static bool value_of_kind(const ArgandJson *j, uint32_t at, const Field *field, bool item)
{
    const ArgandJsonToken *token = argand_json_token(j, at);
    if (field->list && !item) {
        if (token->type != ARGAND_JSON_ARRAY) return false;
        for (uint32_t entry = argand_json_first(j, at); entry != ARGAND_JSON_NONE; entry = argand_json_after(j, at, entry))
            if (!value_of_kind(j, entry, field, true)) return false;
        return true;
    }
    switch (field->kind) {
    case FIELD_NUMBER: return token->type == ARGAND_JSON_NUMBER;
    case FIELD_INTEGER: return token->type == ARGAND_JSON_NUMBER && token->number == (double)(long long)token->number;
    case FIELD_BOOLEAN: return token->type == ARGAND_JSON_TRUE || token->type == ARGAND_JSON_FALSE;
    case FIELD_ELEMENT: return is_id(j, at);
    case FIELD_CHOICE:
        if (token->type == ARGAND_JSON_TRUE || token->type == ARGAND_JSON_FALSE) return field->flags;
        for (int k = 0; k < field->choice_count; ++k)
            if (field->flags && (!strcmp(field->choices[k], "true") || !strcmp(field->choices[k], "false"))) continue;
            else if (token->type == ARGAND_JSON_STRING && argand_json_string_equal(j, at, field->choices[k])) return true;
        return false;
    default: return token->type == ARGAND_JSON_STRING;
    }
}

/* An entry of live data or a rule: an object holding only the members its field lists, each of its kind. */
static bool entry_ok(const ArgandJson *j, uint32_t at, const Field *list, const char *what, char *why, size_t capacity)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) { snprintf(why, capacity, "%s is not an object", what); return false; }
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char member[64];
        name_of(j, key, member, sizeof member);
        const Field *field = field_named(list->fields, list->field_count, j, key);
        if (!field) { snprintf(why, capacity, "%s holds %s, which it may not hold", what, member); return false; }
        if (!value_of_kind(j, key + 1, field, false)) { snprintf(why, capacity, "%s: its member %s is not what that member holds", what, member); return false; }
    }
    return true;
}

/* A piece's data: an object of live data (feeds), rules, hidden parts and the focus, each as Argand Stage writes it. */
static bool data_ok(const ArgandJson *j, uint32_t at, const char *piece, char *why, size_t capacity)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) { snprintf(why, capacity, "piece %s: its data is not an object", piece); return false; }
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char member[64], what[120];
        name_of(j, key, member, sizeof member);
        const uint32_t value = key + 1;
        const bool feeds = argand_json_string_equal(j, key, "feeds"), rules = argand_json_string_equal(j, key, "rules");
        if (feeds || rules) {
            const Field *list = studio_data_field(feeds ? "feeds" : "rules");
            if (argand_json_token(j, value)->type != ARGAND_JSON_ARRAY) {
                snprintf(why, capacity, "piece %s: its %s are not a list", piece, feeds ? "live data" : "rules");
                return false;
            }
            const int most = feeds ? PIECE_FEEDS : PIECE_RULES;
            if ((int)argand_json_token(j, value)->count > most) {
                snprintf(why, capacity, "piece %s holds more than %d %s", piece, most, feeds ? "lists of live data" : "rules");
                return false;
            }
            int n = 0;
            for (uint32_t entry = argand_json_first(j, value); entry != ARGAND_JSON_NONE; entry = argand_json_after(j, value, entry)) {
                snprintf(what, sizeof what, "piece %s: %s %d", piece, feeds ? "live data" : "rule", ++n);
                if (!list || !entry_ok(j, entry, list, what, why, capacity)) return false;
            }
        } else if (argand_json_string_equal(j, key, "hidden")) {
            const Field *hidden = studio_data_field("hidden");
            if (argand_json_token(j, value)->type == ARGAND_JSON_ARRAY && (int)argand_json_token(j, value)->count > PIECE_HIDDEN) {
                snprintf(why, capacity, "piece %s holds more than %d hidden parts", piece, PIECE_HIDDEN);
                return false;
            }
            if (!hidden || !value_of_kind(j, value, hidden, false)) {
                snprintf(why, capacity, "piece %s: its hidden parts are not a list of scene ids", piece);
                return false;
            }
        } else if (argand_json_string_equal(j, key, "focus")) {
            if (!is_id(j, value)) { snprintf(why, capacity, "piece %s: its focus is not a scene id", piece); return false; }
        } else {
            snprintf(why, capacity, "piece %s: its data holds %s, which it may not hold", piece, member);
            return false;
        }
    }
    return true;
}

static char *span_copy(const ArgandJson *j, uint32_t at)
{
    const ArgandByteView span = argand_json_span(j, at);
    char *copy = malloc(span.count + 1);
    if (copy) { memcpy(copy, span.data, span.count); copy[span.count] = 0; }
    return copy;
}

/* A member by a dotted path of object members, or ARGAND_JSON_NONE. */
static uint32_t member_at(const ArgandJson *j, uint32_t at, const char *path)
{
    char name[40];
    while (*path && at != ARGAND_JSON_NONE) {
        const char *dot = strchr(path, '.');
        const size_t n = dot ? (size_t)(dot - path) : strlen(path);
        if (n >= sizeof name) return ARGAND_JSON_NONE;
        memcpy(name, path, n);
        name[n] = 0;
        at = argand_json_field(j, at, name);
        path = dot ? dot + 1 : path + n;
    }
    return at;
}

static bool number_member(const ArgandJson *j, uint32_t at, const char *path, double *out)
{
    const uint32_t value = member_at(j, at, path);
    if (value == ARGAND_JSON_NONE || argand_json_token(j, value)->type != ARGAND_JSON_NUMBER) return false;
    *out = argand_json_token(j, value)->number;
    return true;
}

/* A whole number of cells or a choice, from lo to hi, made an int only once it is within them; absent leaves out as it
 * is. False, with why, for a number outside them (one too large for an int among them). */
static bool int_member(const ArgandJson *j, uint32_t at, const char *path, int *out, int lo, int hi, const char *what, char *error, size_t capacity)
{
    double value;
    if (!number_member(j, at, path, &value)) return true;
    if (!(value >= lo && value <= hi)) {
        snprintf(error, capacity, "%s, %g, is out of range (%d to %d)", what, value, lo, hi);
        return false;
    }
    *out = (int)value;
    return true;
}

static bool text_member_at(const ArgandJson *j, uint32_t at, const char *path, char *out, size_t capacity)
{
    const uint32_t value = member_at(j, at, path);
    return value != ARGAND_JSON_NONE && argand_json_token(j, value)->type == ARGAND_JSON_STRING && argand_json_string(j, value, out, capacity, NULL) == ARGAND_RESULT_OK;
}

/* A piece's "placed": a pack's name, a component's, and the component as it was, an object. */
static bool placed_ok(const ArgandJson *j, uint32_t at)
{
    char name[64];
    return argand_json_token(j, at)->type == ARGAND_JSON_OBJECT && text_member_at(j, at, "pack", name, sizeof name) && name[0] &&
           text_member_at(j, at, "component", name, sizeof name) && name[0] && argand_json_field(j, at, "was") != ARGAND_JSON_NONE &&
           argand_json_token(j, argand_json_field(j, at, "was"))->type == ARGAND_JSON_OBJECT;
}

static bool project_schema(const ArgandJson *j)
{
    const uint32_t at = argand_json_field(j, 0, "schema");
    return argand_json_string_equal(j, at, "argand.project.v2");
}

/* Every member Argand Stage reads, from one parse: scalars decoded, and what it copies into what it builds (the
 * commands, and each piece's fields, motion, parts and data) checked for what it must be before it is copied. The
 * pieces' "activation" and "name" and the file's "timeline", "timeUs" and "seed" are not read. */
static bool load_members(const ArgandJson *j, Project *loaded, char *error, size_t capacity)
{
    if (argand_json_token(j, 0)->type != ARGAND_JSON_OBJECT || !project_schema(j)) {
        snprintf(error, capacity, "not an argand.project.v2 file");
        return false;
    }
    const uint32_t name = argand_json_field(j, 0, "name");
    if (name != ARGAND_JSON_NONE && argand_json_string(j, name, loaded->name, sizeof loaded->name, NULL) != ARGAND_RESULT_OK) {
        snprintf(error, capacity, "its name is not text of up to %d bytes", (int)sizeof loaded->name - 1);
        return false;
    }
    double columns = loaded->columns, rows = loaded->rows;
    number_member(j, 0, "viewport.columns", &columns);
    number_member(j, 0, "viewport.rows", &rows);
    if (!project_size_valid(columns, rows, error, capacity)) return false;
    loaded->columns = (int)columns;
    loaded->rows = (int)rows;
    if (!int_member(j, 0, "story", &loaded->story, 0, ARGAND_KIT_STORY_COUNT - 1, "its colour story", error, capacity)) return false;
    text_member_at(j, 0, "background", loaded->background, sizeof loaded->background);
    text_member_at(j, 0, "glyphs", loaded->glyphs, sizeof loaded->glyphs);
    text_member_at(j, 0, "colors", loaded->colors, sizeof loaded->colors);
    /* A file keeps the length it was saved with: one the timeline can have, 0.5 to 3600 s. */
    if (number_member(j, 0, "seconds", &loaded->seconds)) {
        if (!(loaded->seconds >= 0.5 && loaded->seconds <= 3600.0)) {
            snprintf(error, capacity, "its timeline length, %g s, is out of range (0.5 to 3600 s)", loaded->seconds);
            return false;
        }
        loaded->seconds_chosen = true;
    }
    const uint32_t chosen = argand_json_field(j, 0, "secondsChosen");
    if (chosen != ARGAND_JSON_NONE && (argand_json_token(j, chosen)->type == ARGAND_JSON_TRUE || argand_json_token(j, chosen)->type == ARGAND_JSON_FALSE))
        loaded->seconds_chosen = argand_json_token(j, chosen)->type == ARGAND_JSON_TRUE;
    if (!(loaded->seconds > 0.0)) loaded->seconds = 60.0;
    const uint32_t commands = argand_json_field(j, 0, "commands");
    if (commands != ARGAND_JSON_NONE) {
        if (argand_json_token(j, commands)->type != ARGAND_JSON_ARRAY) { snprintf(error, capacity, "its commands are not a list"); return false; }
        if (argand_json_token(j, commands)->count > PROJECT_COMMANDS_MAX) {
            snprintf(error, capacity, "it has more than %d commands of its own", PROJECT_COMMANDS_MAX);
            return false;
        }
        int n = 0;
        for (uint32_t c = argand_json_first(j, commands); c != ARGAND_JSON_NONE; c = argand_json_after(j, commands, c)) {
            char what[64];
            snprintf(what, sizeof what, "the screen's command %d", ++n);
            if (!command_ok(j, c, what, true, error, capacity)) return false;
            char *command = span_copy(j, c);
            const bool put = command && project_command_put(loaded, loaded->command_count, command);
            free(command);
            if (!put) { snprintf(error, capacity, "Out of memory."); return false; }
        }
    }
    text_member_at(j, 0, "gallery.share", loaded->share, sizeof loaded->share);
    text_member_at(j, 0, "gallery.answered", loaded->share_date, sizeof loaded->share_date);
    text_member_at(j, 0, "feed", loaded->feed, sizeof loaded->feed);
    /* A Gallery document's script: what its player does after the commands. */
    const uint32_t script = argand_json_field(j, 0, "script");
    if (script != ARGAND_JSON_NONE) {
        if (argand_json_token(j, script)->type != ARGAND_JSON_ARRAY) { snprintf(error, capacity, "its script is not a list"); return false; }
        int n = 0;
        for (uint32_t step = argand_json_first(j, script); step != ARGAND_JSON_NONE; step = argand_json_after(j, script, step)) {
            char what[48];
            snprintf(what, sizeof what, "step %d of its script", ++n);
            if (!project_script_step(j, step, what, error, capacity)) return false;
        }
        loaded->script = span_copy(j, script);
        if (!loaded->script) { snprintf(error, capacity, "Out of memory."); return false; }
    }
    /* Where the screen's files came from: a list of {id, from}. An entry whose id is no scene id, or whose label is
     * not one line of text, is dropped (it only labels where a file came from); the rest is refused. */
    const uint32_t sources = argand_json_field(j, 0, "sources");
    if (sources != ARGAND_JSON_NONE) {
        if (argand_json_token(j, sources)->type != ARGAND_JSON_ARRAY) { snprintf(error, capacity, "its sources are not a list"); return false; }
        if (argand_json_token(j, sources)->count > SOURCES_MAX) { snprintf(error, capacity, "it lists more than %d sources", SOURCES_MAX); return false; }
        SjBuffer kept = {0};
        sj_puts(&kept, "[");
        bool comma = false;
        int n = 0;
        for (uint32_t entry = argand_json_first(j, sources); entry != ARGAND_JSON_NONE; entry = argand_json_after(j, sources, entry)) {
            ++n;
            if (argand_json_token(j, entry)->type != ARGAND_JSON_OBJECT) {
                snprintf(error, capacity, "source %d is not an object", n);
                free(kept.text);
                return false;
            }
            for (uint32_t key = argand_json_first(j, entry); key != ARGAND_JSON_NONE; key = argand_json_after(j, entry, key)) {
                char member[64];
                name_of(j, key, member, sizeof member);
                const bool known = argand_json_string_equal(j, key, "id") || argand_json_string_equal(j, key, "from");
                if (!known || argand_json_token(j, key + 1)->type != ARGAND_JSON_STRING) {
                    snprintf(error, capacity, "source %d holds %s%s", n, member, known ? ", which is not text" : ", which it may not hold");
                    free(kept.text);
                    return false;
                }
            }
            char id[80], from[400];
            bool keep = text_member_at(j, entry, "id", id, sizeof id) && text_member_at(j, entry, "from", from, sizeof from) && project_id_valid(id, 64);
            for (const unsigned char *p = (const unsigned char *)from; keep && *p;) {
                int length;
                keep = !project_code_unsafe(code_at(p, &length));
                p += length;
            }
            if (!keep) continue;
            sj_printf(&kept, "%s{\"id\":", comma ? "," : "");
            sj_put_string(&kept, id);
            sj_puts(&kept, ",\"from\":");
            sj_put_string(&kept, from);
            sj_puts(&kept, "}");
            comma = true;
        }
        sj_puts(&kept, "]");
        char *text = sj_take(&kept);
        if (!text) { snprintf(error, capacity, "Out of memory."); return false; }
        if (strcmp(text, "[]")) loaded->sources = text;
        else free(text);
    }
    char note[2048];
    if (text_member_at(j, 0, "note", note, sizeof note) && note[0]) {
        /* Text Argand Stage shows: lines of it, and nothing that moves a terminal's cursor or reorders what it shows. */
        for (const unsigned char *p = (const unsigned char *)note; *p;) {
            int length;
            const uint32_t code = code_at(p, &length);
            if (code != '\n' && project_code_unsafe(code)) {
                snprintf(error, capacity, "its note holds U+%04X, which a note may not hold", (unsigned)code);
                return false;
            }
            p += length;
        }
        loaded->note = sj_dup(note);
    }
    const uint32_t elements = argand_json_field(j, 0, "elements");
    if (elements == ARGAND_JSON_NONE) return true;
    if (argand_json_token(j, elements)->type != ARGAND_JSON_ARRAY) { snprintf(error, capacity, "its elements are not a list"); return false; }
    if (argand_json_token(j, elements)->count > PROJECT_PIECES) { snprintf(error, capacity, "it has more than %d pieces", PROJECT_PIECES); return false; }
    int i = 0;
    for (uint32_t e = argand_json_first(j, elements); e != ARGAND_JSON_NONE; e = argand_json_after(j, elements, e), ++i) {
        char op[32], id[48] = "", piece_name[64], what[96];
        if (argand_json_token(j, e)->type != ARGAND_JSON_OBJECT) { snprintf(error, capacity, "element %d is not an object", i + 1); return false; }
        if (!text_member_at(j, e, "op", op, sizeof op)) { snprintf(error, capacity, "element %d has no op of up to %d bytes", i + 1, (int)sizeof op - 1); return false; }
        const uint32_t id_at = argand_json_field(j, e, "id");
        if (id_at != ARGAND_JSON_NONE && !(is_id(j, id_at) && argand_json_string(j, id_at, id, sizeof id, NULL) == ARGAND_RESULT_OK)) {
            snprintf(error, capacity, "element %d: its id is not a scene id of up to %d bytes", i + 1, (int)sizeof id - 1);
            return false;
        }
        if (id[0]) snprintf(piece_name, sizeof piece_name, "%s", id);
        else snprintf(piece_name, sizeof piece_name, "%d", i + 1);
        const uint32_t fields = argand_json_field(j, e, "fields");
        if (fields != ARGAND_JSON_NONE && !fields_ok(j, fields, op, piece_name, error, capacity)) return false;
        char *fields_text = fields != ARGAND_JSON_NONE ? span_copy(j, fields) : NULL;
        Piece *piece = project_add(loaded, op, fields_text ? fields_text : "{}", 0, 0, 8, 1);
        free(fields_text);
        if (!piece) { snprintf(error, capacity, "Out of memory."); return false; }
        if (id[0]) snprintf(piece->id, sizeof piece->id, "%s", id);
        char called[96];
        if (text_member_at(j, e, "name", called, sizeof called) && strcmp(called, id)) piece_call(piece, called);
        static const char *const places[4] = {"x", "y", "width", "height"};
        int *const at[4] = {&piece->x, &piece->y, &piece->w, &piece->h};
        for (int k = 0; k < 4; ++k) {
            snprintf(what, sizeof what, "piece %s's %s", piece_name, places[k]);
            if (!int_member(j, e, places[k], at[k], k < 2 ? -PROJECT_PLACE_MAX : 0, PROJECT_PLACE_MAX, what, error, capacity)) return false;
        }
        const uint32_t motion = argand_json_field(j, e, "motion");
        if (motion != ARGAND_JSON_NONE) {
            if (!motion_ok(j, motion, piece_name, error, capacity)) return false;
            char *text = span_copy(j, motion);
            if (!text) { snprintf(error, capacity, "Out of memory."); return false; }
            piece_set_motion(piece, text);
            free(text);
        }
        const uint32_t parts = argand_json_field(j, e, "parts");
        if (parts != ARGAND_JSON_NONE) {
            if (argand_json_token(j, parts)->type != ARGAND_JSON_ARRAY) { snprintf(error, capacity, "piece %s: its parts are not a list", piece_name); return false; }
            int n = 0;
            for (uint32_t c = argand_json_first(j, parts); c != ARGAND_JSON_NONE; c = argand_json_after(j, parts, c)) {
                snprintf(what, sizeof what, "piece %s's part %d", piece_name, ++n);
                if (!command_ok(j, c, what, false, error, capacity)) return false;
                if (piece->part_count >= PIECE_PARTS) { snprintf(error, capacity, "piece %s has more parts than a piece holds (%d)", piece_name, PIECE_PARTS); return false; }
                char *part = span_copy(j, c);
                const bool added = part && piece_add_part(piece, part);
                free(part);
                if (!added) { snprintf(error, capacity, "Out of memory."); return false; }
            }
        }
        const uint32_t data = argand_json_field(j, e, "data");
        if (data != ARGAND_JSON_NONE) {
            if (!data_ok(j, data, piece_name, error, capacity)) return false;
            piece->data = span_copy(j, data);
            if (!piece->data) { snprintf(error, capacity, "Out of memory."); return false; }
        }
        /* The component it follows, written by Argand Stage from 0.3: a file from before has none. */
        const uint32_t placed = argand_json_field(j, e, "placed");
        if (placed != ARGAND_JSON_NONE) {
            if (!placed_ok(j, placed)) { snprintf(error, capacity, "piece %s: what it was placed from is not a pack, a component and what that was", piece_name); return false; }
            piece->placed = span_copy(j, placed);
            if (!piece->placed) { snprintf(error, capacity, "Out of memory."); return false; }
        }
    }
    return true;
}

/* Names of glyph styles that files of earlier Studios hold, in a layout, a window background's sampling or a grid, as
 * the one list of glyph styles names them (base.h). */
static const struct { const char *key, *was, *now; } earlier_glyphs[] = {
    {"layout", "upper-lower", "half-block"}, {"layout", "left-right", "half-columns"}, {"layout", "quadrants", "quadrant"},
    {"layout", "sextants", "sextant"}, {"layout", "octants", "octant"}, {"layout", "wedges", "wedge"},
    {"sampling", "half", "half-block"}, {"sampling", "vertical", "half-columns"}, {"sampling", "quadrants", "quadrant"},
    {"sampling", "sextants", "sextant"}, {"sampling", "octants", "octant"}, {"sampling", "wedges", "wedge"},
    {"grid", "half", "half-block"}, {"grid", "vertical", "half-columns"}, {"grid", "cells", "cell"}, {"grid", "halves", "half-block"},
    {"grid", "vertical-halves", "half-columns"},
};

/* text with every "key": "was" of earlier_glyphs as "key": "now"; malloc'd, or text itself when nothing was. */
static char *glyphs_now(char *text)
{
    if (!text) return text;
    SjBuffer out = {0};
    bool any = false;
    for (const char *at = text; *at;) {
        size_t taken = 0;
        for (size_t i = 0; i < sizeof earlier_glyphs / sizeof *earlier_glyphs && !taken; ++i) {
            const size_t k = strlen(earlier_glyphs[i].key);
            if (at[0] != '"' || strncmp(at + 1, earlier_glyphs[i].key, k) || at[1 + k] != '"') continue;
            const char *p = at + 2 + k;
            while (*p == ' ') ++p;
            if (*p != ':') continue;
            ++p;
            while (*p == ' ') ++p;
            const size_t w = strlen(earlier_glyphs[i].was);
            if (*p != '"' || strncmp(p + 1, earlier_glyphs[i].was, w) || p[1 + w] != '"') continue;
            sj_put(&out, at, (size_t)(p - at));
            sj_printf(&out, "\"%s\"", earlier_glyphs[i].now);
            taken = (size_t)(p - at) + w + 2;
            any = true;
        }
        if (taken) at += taken;
        else sj_put(&out, at++, 1);
    }
    if (!any) { free(sj_take(&out)); return text; }
    char *now = sj_take(&out);
    if (!now) return text;
    free(text);
    return now;
}

static void earlier_glyph_names(Project *p)
{
    for (int i = 0; i < p->count; ++i) {
        Piece *piece = &p->pieces[i];
        piece->fields = glyphs_now(piece->fields);
        for (int k = 0; k < piece->part_count; ++k) piece->parts[k] = glyphs_now(piece->parts[k]);
    }
}

static bool load(Project *project, const char *json, int rules, bool one, char *error, size_t capacity)
{
    ArgandJson *j = NULL;
    ArgandJsonError problem = {0};
    const ArgandResult parsed = argand_json_parse(NULL, (ArgandByteView){json, strlen(json)}, &file_limits, &j, &problem);
    if (parsed == ARGAND_RESULT_ALLOCATION_FAILED) { snprintf(error, capacity, "Out of memory."); return false; }
    if (parsed != ARGAND_RESULT_OK) { snprintf(error, capacity, "not valid JSON: %s at byte %zu", problem.message, problem.offset); return false; }
    /* No object of a project holds more members than any Argand Stage writes could. */
    for (uint32_t t = 0; t < (uint32_t)argand_json_count(j); ++t)
        if (argand_json_token(j, t)->type == ARGAND_JSON_OBJECT && argand_json_token(j, t)->count > PROJECT_OBJECT_MEMBERS) {
            snprintf(error, capacity, "an object at byte %u has more than %d members", (unsigned)argand_json_token(j, t)->start, PROJECT_OBJECT_MEMBERS);
            argand_json_destroy(j);
            return false;
        }
    if (!one && argand_json_token(j, 0)->type == ARGAND_JSON_OBJECT && argand_json_string_equal(j, argand_json_field(j, 0, "schema"), "argand.project.v3")) {
        const bool read = project_load_wide(project, j, error, capacity);
        argand_json_destroy(j);
        return read;
    }
    Project loaded;
    project_init(&loaded, "untitled", 96, 28, 0);
    const bool read = load_members(j, &loaded, error, capacity);
    argand_json_destroy(j);
    if (!read) {
        project_clear(&loaded);
        return false;
    }
    earlier_glyph_names(&loaded);
    if (!project_check(&loaded, error, capacity) || !project_meaning(&loaded, rules, error, capacity)) {
        project_clear(&loaded);
        return false;
    }
    project_clear(project);
    *project = loaded;
    return true;
}

bool project_load(Project *project, const char *json, char *error, size_t capacity) { return load(project, json, PROJECT_RULES_MAX, false, error, capacity); }
bool project_load_one(Project *project, const char *json, int rules, char *error, size_t capacity) { return load(project, json, rules, true, error, capacity); }
