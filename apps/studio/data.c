/* The data sheet: every value the screens share, who sets it, what stands there while it is missing, and what it is made up
 * from while mock data is on (several.h). docs/PROJECTS.md. */
#include "connections.h"
#include "flow.h"
#include "several.h"
#include "studio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDE = 130, SIDE = 80, MINUTE = 60, PLACES = 200, LISTED = 256 };

enum {
    DATA_FIELD = 1, DATA_NEW, DATA_REMOVE, DATA_USED, DATA_PLACE, DATA_NAME, DATA_KIND, DATA_BY, DATA_UNIT, DATA_DECIMALS, DATA_LOW, DATA_HIGH, DATA_FIRST, DATA_LONGEST,
    DATA_CHOICES, DATA_COLUMNS, DATA_MISSING, DATA_BEYOND, DATA_HOW, DATA_WILD, DATA_EVERY, DATA_MOCK_LOW, DATA_MOCK_HIGH, DATA_IS_TEXT,
    DATA_MOCK, DATA_SEED, DATA_CASE, DATA_NEXT, DATA_ALL,
    DATA_IS = 60                        /* and SHOWN_IDS */
};

/* A part, a rule or a move that uses the field; and where that is. */
typedef struct UsePlace { char screen[48], part[64], words[160]; int move, field; } UsePlace;

typedef struct Used { char id[64], where[200]; int count; } Used;

struct DataView {
    Panel panel;
    bool open, places_open;
    char chosen[64];                    /* the field whose settings are shown */
    /* Where the fields are used, read when something changed and not for every frame. */
    bool due;
    Used used[LISTED];
    int used_count;
    char own[400];                      /* the live data that the parts make themselves */
    UsePlace places[PLACES];
    int place_count;
    /* The next minute of the chosen field, as it is made up. */
    char *minute_of;                    /* what it was worked out from */
    int minute_from;
    double minute[MINUTE];
    int minute_count;
    char minute_why[200];
    /* The values where nothing but the screens and the program sets them. */
    char *still_of;
    ArgandSceneProject *still;
    /* Every case of the screen in view, small. */
    bool all_open, all_due;
    ArgandFrame *cases[16];
    int cuts[16];
    char case_why[16][120];
    char *cases_of;
    double cases_at;
};

DataView *data_new(void) { return calloc(1, sizeof(DataView)); }
Panel *data_panel(DataView *view) { return &view->panel; }
bool data_on(const DataView *view) { return view->open; }
bool data_all_on(const DataView *view) { return view->open && view->all_open; }
void data_all_leave(DataView *view) { view->all_open = false; }

static void cases_drop(DataView *view)
{
    for (int i = 0; i < 16; ++i) { argand_frame_destroy(view->cases[i]); view->cases[i] = NULL; view->cuts[i] = 0; view->case_why[i][0] = 0; }
    free(view->cases_of);
    view->cases_of = NULL;
}

void data_changed(DataView *view) { view->due = view->all_due = true; }

void data_forget(DataView *view)
{
    if (!view) return;
    cases_drop(view);
    argand_scene_project_destroy(view->still);
    free(view->still_of);
    free(view->minute_of);
    view->still = NULL;
    view->still_of = view->minute_of = NULL;
    view->open = view->places_open = view->all_open = false;
    view->chosen[0] = 0;
    view->used_count = view->place_count = view->minute_count = 0;
    panel_cancel(&view->panel);
    panel_focus(&view->panel, 0, 0);
}

void data_free(DataView *view) { data_forget(view); free(view); }

/* ---- the chosen field ---- */

static int field_at(Studio *studio, DataView *view)
{
    const char *shared = studio->project.shared;
    int at = project_list_find(shared, view->chosen);
    if (at < 0 && project_list_count(shared)) {
        char *first = project_list_at(shared, 0);
        sj_text_at(first, "id", view->chosen, sizeof view->chosen);
        free(first);
        at = 0;
    }
    return at;
}

void data_open(Studio *studio, DataView *view)
{
    view->open = true;
    view->due = true;
    view->panel.scroll = 0;         /* from the top, wherever it was left */
    const int at = field_at(studio, view);
    panel_focus(&view->panel, at < 0 ? DATA_NEW : DATA_FIELD, at < 0 ? 0 : at);
}
void data_leave(DataView *view) { view->open = view->places_open = view->all_open = false; }

/* ---- what is there now ---- */

static ArgandSceneProject *still(Studio *studio, DataView *view)
{
    char *document = studio->project.shared ? project_data_document(&studio->project) : NULL;
    if (view->still && document && !strcmp(view->still_of, document)) { free(document); return view->still; }
    argand_scene_project_destroy(view->still);
    free(view->still_of);
    view->still = NULL;
    view->still_of = document;
    char why[200];
    if (document) view->still = stage_player(document, why, sizeof why);
    if (view->still) (void)argand_scene_project_advance(view->still, 0, ARGAND_MOTION_REDUCED);
    return view->still;
}

/* A value in a few words: as a person reads it, not as JSON has it. */
static void value_words(const char *field, const char *value, char *out, size_t capacity)
{
    char kind[16], unit[24];
    double number;
    bool yes;
    sj_text_at(field, "kind", kind, sizeof kind);
    sj_text_at(field, "unit", unit, sizeof unit);
    if (!strcmp(kind, "table") || !strcmp(kind, "numbers")) {
        const int n = sj_members(value);
        const char *what = !strcmp(kind, "table") ? "row" : "number";
        if (n) snprintf(out, capacity, "%d %s%s", n, what, n == 1 ? "" : "s");
        else snprintf(out, capacity, "no %ss", what);
    } else if (sj_number(value, &number)) {
        char text[40];
        const int decimals = (int)sj_number_at(field, "decimals", -1);
        if (decimals >= 0) snprintf(text, sizeof text, "%.*f", decimals, number);
        else sj_number_text(number, text, sizeof text);
        snprintf(out, capacity, unit[0] ? "%s %s" : "%s", text, unit);
    } else if (sj_bool(value, &yes)) snprintf(out, capacity, "%s", yes ? "yes" : "no");
    else {
        char text[PANEL_VALUE] = "";
        if (!sj_string(value, text, sizeof text)) snprintf(text, sizeof text, "a long text");
        snprintf(out, capacity, text[0] ? "%s" : "(empty)", text);
    }
}

static void now_words(Studio *studio, DataView *view, const char *field, char *out, size_t capacity)
{
    ArgandSceneProject *store = flow_store(studio);
    const bool flows = store != NULL;
    char id[64], path[96], value[4100];
    snprintf(out, capacity, "--");
    if (!store && !(store = still(studio, view))) return;
    sj_text_at(field, "id", id, sizeof id);
    snprintf(path, sizeof path, "/known/%s", id);
    const ArgandByteView known = argand_scene_project_value(store, path);
    if (flows && known.count == 5) {
        char missing[80];
        if (sj_text_at(field, "missing", missing, sizeof missing) && missing[0]) snprintf(out, capacity, "%s", missing);
        return;
    }
    snprintf(path, sizeof path, "/shared/%s", id);
    const ArgandByteView now = argand_scene_project_value(store, path);
    if (!now.count) return;
    if (now.count < sizeof value) { memcpy(value, now.data, now.count); value[now.count] = 0; value_words(field, value, out, capacity); return; }
    char *whole = malloc(now.count + 1);
    if (!whole) return;
    memcpy(whole, now.data, now.count);
    whole[now.count] = 0;
    value_words(field, whole, out, capacity);
    free(whole);
}

/* Whether mock data stands in for it: a connection's field always, the program's where it was asked for. */
static bool made_up(const char *field)
{
    char by[16];
    sj_text_at(field, "by", by, sizeof by);
    char *mock = sj_get(field, "mock");
    const bool own = mock != NULL;
    free(mock);
    return !strcmp(by, "connection") || (!strcmp(by, "program") && own);
}

static void from_words(Studio *studio, const char *field, char *out, size_t capacity)
{
    const Project *project = &studio->project;
    char by[16], id[64];
    sj_text_at(field, "by", by, sizeof by);
    sj_text_at(field, "id", id, sizeof id);
    const char *mock = flow_mocking(studio) && made_up(field) ? " (made up)" : "";
    if (!strcmp(by, "connection")) {
        for (int i = 0, n = project_list_count(project->connections); i < n; ++i) {
            char *one = project_list_at(project->connections, i), *takes = sj_get(one, "take"), name[96], to[64], from[96];
            for (int k = 0, m = sj_members(takes); k < m; ++k) {
                char *take = project_list_at(takes, k);
                const bool this = sj_text_at(take, "to", to, sizeof to) && !strcmp(to, id);
                if (this) {
                    if (!sj_text_at(one, "name", name, sizeof name) || !name[0]) sj_text_at(one, "id", name, sizeof name);
                    sj_text_at(take, "from", from, sizeof from);
                    snprintf(out, capacity, from[0] ? "%s: %s%s" : "%s%s%s", name, from, mock);
                }
                free(take);
                if (this) { free(takes); free(one); return; }
            }
            free(takes);
            free(one);
        }
        snprintf(out, capacity, "a connection, none yet%s", mock);
    } else if (!strcmp(by, "program")) snprintf(out, capacity, "set by the program%s", mock);
    else if (!strcmp(by, "worked-out")) {
        char *is = sj_get(field, "is"), kind[16], words[SHOWN_TEXT];
        sj_text_at(field, "kind", kind, sizeof kind);
        if (!strcmp(kind, "yes-no")) shown_words(project, is, words, sizeof words);
        else snprintf(words, sizeof words, "from others");
        snprintf(out, capacity, "worked out: %.200s", words);
        free(is);
    } else {
        char screen[48], part[64];
        if (!sj_text_at(field, "from.screen", screen, sizeof screen)) { snprintf(out, capacity, "set by the screens"); return; }
        sj_text_at(field, "from.part", part, sizeof part);
        const char *name = screen, *of, *called, *op;
        for (int i = 0; i < project->screen_count; ++i) if (!strcmp(project->screens[i].id, screen)) name = project->screens[i].name;
        for (int i = 0; several_part(studio, screen, i, &of, &called, &op); ++i) if (!strcmp(of, part)) { snprintf(out, capacity, "set by %s: %s", name, called); return; }
        snprintf(out, capacity, "set by %s: %s", name, part);
    }
}

/* ---- where it is used ---- */

static bool holds(const char *text, const char *id)
{
    char path[96], table[96];
    snprintf(path, sizeof path, "\"/shared/%s\"", id);
    if (text && strstr(text, path)) return true;
    snprintf(path, sizeof path, "\"/known/%s\"", id);
    snprintf(table, sizeof table, "{\"table\":\"%s\"", id);
    return text && (strstr(text, path) || strstr(text, table));
}

static UsePlace *place_add(DataView *view)
{
    if (view->place_count == PLACES) return NULL;
    UsePlace *place = &view->places[view->place_count++];
    memset(place, 0, sizeof *place);
    place->move = place->field = -1;
    return place;
}

static void places_on(DataView *view, const Project *on, const char *id, const char *screen, const char *called)
{
    for (int i = 0; i < on->count; ++i) {
        const Piece *piece = &on->pieces[i];
        char name[96];
        piece_title(piece, name, sizeof name);
        if (holds(piece->fields, id)) {
            UsePlace *place = place_add(view);
            if (!place) return;
            snprintf(place->screen, sizeof place->screen, "%s", screen);
            snprintf(place->part, sizeof place->part, "%s", piece->id);
            snprintf(place->words, sizeof place->words, "%s: %s", called, name);
        }
        for (int k = 0; k < piece->part_count; ++k) {
            if (!holds(piece->parts[k], id)) continue;
            char part[64];
            UsePlace *place = place_add(view);
            if (!place) return;
            sj_text_at(piece->parts[k], "id", part, sizeof part);
            snprintf(place->screen, sizeof place->screen, "%s", screen);
            snprintf(place->part, sizeof place->part, "%s", piece->id);
            snprintf(place->words, sizeof place->words, "%s: %s, in %s", called, part[0] ? part : "a rule", name);
        }
    }
    for (int i = 0; i < on->command_count; ++i) {
        if (!holds(on->commands[i], id)) continue;
        UsePlace *place = place_add(view);
        if (!place) return;
        snprintf(place->screen, sizeof place->screen, "%s", screen);
        snprintf(place->words, sizeof place->words, "%s: a rule of the screen", called);
    }
}

static void places_read(Studio *studio, DataView *view, const char *id)
{
    const Project *project = &studio->project;
    view->place_count = 0;
    if (!project->screen_count) places_on(view, project, id, "screen-1", "This screen");
    for (int i = 0; i < project->screen_count; ++i) {
        if (i == project->screen_at) { places_on(view, project, id, project->screens[i].id, project->screens[i].name); continue; }
        if (!project->screens[i].body || !holds(project->screens[i].body->text, id)) continue;
        Project *read = calloc(1, sizeof *read);
        if (read && project_screen_read(project, i, read)) places_on(view, read, id, project->screens[i].id, project->screens[i].name);
        if (read) project_clear(read);
        free(read);
    }
    for (int i = 0, n = project_list_count(project->moves); i < n; ++i) {
        char *move = project_list_at(project->moves, i);
        if (holds(move, id)) { UsePlace *place = place_add(view); if (place) { place->move = i; snprintf(place->words, sizeof place->words, "Move %d", i + 1); } }
        free(move);
    }
    for (int i = 0, n = project_list_count(project->shared); i < n; ++i) {
        char *other = project_list_at(project->shared, i), name[96];
        if (holds(other, id)) {
            UsePlace *place = place_add(view);
            if (!sj_text_at(other, "name", name, sizeof name) || !name[0]) sj_text_at(other, "id", name, sizeof name);
            if (place) { place->field = i; snprintf(place->words, sizeof place->words, "Shared data: %s", name); }
        }
        free(other);
    }
}

/* The live data that parts make themselves is no reading either, but for the time of day and what follows other values. */
static void own_on(DataView *view, const Project *on, const char *called, int *more)
{
    for (int i = 0; i < on->count; ++i) {
        const Piece *piece = &on->pieces[i];
        char *feeds = sj_get(piece->data, "feeds"), name[96], source[24], sources[80] = "";
        for (int k = 0, n = sj_members(feeds); k < n; ++k) {
            char *feed = project_list_at(feeds, k);
            const bool made = feed && sj_text_at(feed, "source", source, sizeof source) && strcmp(source, "clock") && strcmp(source, "follow") && !strstr(sources, source);
            const size_t at = strlen(sources);
            if (made) snprintf(sources + at, sizeof sources - at, "%s%s", at ? ", " : "", source);
            free(feed);
        }
        free(feeds);
        if (!sources[0]) continue;
        piece_title(piece, name, sizeof name);
        const size_t at = strlen(view->own);
        if (!*more && at + strlen(called) + strlen(name) + strlen(sources) + 32 < sizeof view->own)
            snprintf(view->own + at, sizeof view->own - at, "%s%s on %s (%s)", at ? "; " : "", name, called, sources);
        else ++*more;
    }
}

static void own_read(Studio *studio, DataView *view)
{
    const Project *project = &studio->project;
    int more = 0;
    view->own[0] = 0;
    if (!project->screen_count) own_on(view, project, "this screen", &more);
    for (int i = 0; i < project->screen_count; ++i) {
        if (i == project->screen_at) { own_on(view, project, project->screens[i].name, &more); continue; }
        if (!project->screens[i].body || !strstr(project->screens[i].body->text, "\"feeds\"")) continue;
        Project *read = calloc(1, sizeof *read);
        if (read && project_screen_read(project, i, read)) own_on(view, read, project->screens[i].name, &more);
        if (read) project_clear(read);
        free(read);
    }
    const size_t at = strlen(view->own);
    if (more) snprintf(view->own + at, sizeof view->own - at, " and %d more", more);
}

static void used_read(Studio *studio, DataView *view)
{
    if (!view->due) return;
    view->due = false;
    own_read(studio, view);
    view->used_count = 0;
    for (int i = 0, n = project_list_count(studio->project.shared); i < n && i < LISTED; ++i) {
        Used *used = &view->used[view->used_count++];
        char *field = project_list_at(studio->project.shared, i);
        sj_text_at(field, "id", used->id, sizeof used->id);
        used->count = given_uses(studio, used->id, used->where, sizeof used->where);
        free(field);
    }
    if (view->places_open) places_read(studio, view, view->chosen);
}

/* ---- the next minute ---- */

static void minute_read(Studio *studio, DataView *view, const char *field)
{
    char id[64], path[96];
    sj_text_at(field, "id", id, sizeof id);
    char *document = project_data_document(&studio->project);
    if (!document) return;
    SjBuffer key = {0};
    sj_puts(&key, id); sj_puts(&key, " "); sj_puts(&key, document);
    char *of = sj_take(&key);
    const int from = (int)studio->playhead;
    if (of && view->minute_of && from == view->minute_from && !strcmp(of, view->minute_of)) { free(of); free(document); return; }
    free(view->minute_of);
    view->minute_of = of;
    view->minute_from = from;
    view->minute_count = 0;
    ArgandSceneProject *player = stage_player(document, view->minute_why, sizeof view->minute_why);
    free(document);
    if (!player) return;
    (void)argand_scene_project_mock(player, "", 0);
    snprintf(path, sizeof path, "/shared/%s", id);
    for (int i = 0; i < MINUTE; ++i) {
        char text[64];
        if (argand_scene_project_advance(player, (ArgandTimeUs)(from + i) * 1000000, ARGAND_MOTION_REDUCED) != ARGAND_RESULT_OK) break;
        const ArgandByteView value = argand_scene_project_value(player, path);
        if (!value.count || value.count >= sizeof text) break;
        memcpy(text, value.data, value.count);
        text[value.count] = 0;
        if (!sj_number(text, &view->minute[i])) break;
        ++view->minute_count;
    }
    argand_scene_project_destroy(player);
}

static void minute_words(const DataView *view, char *out, size_t capacity)
{
    static const char *const bars[] = {"\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84", "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87", "\xe2\x96\x88"};
    double low = view->minute[0], high = view->minute[0];
    size_t n = 0;
    for (int i = 1; i < view->minute_count; ++i) { low = fmin(low, view->minute[i]); high = fmax(high, view->minute[i]); }
    out[0] = 0;
    for (int i = 0; i < view->minute_count && n + 4 < capacity; ++i)
        n += (size_t)snprintf(out + n, capacity - n, "%s", bars[high > low ? (int)((view->minute[i] - low) / (high - low) * 7 + .5) : 3]);
}

/* ---- the cases side by side ---- */

/* What a text of the data begins, and does not end: how many of them a frame cuts. A text that goes on in the next row, where
 * its row began, is whole. */
static void row_text(const ArgandFrame *frame, int row, char *out, size_t capacity, int *cells)
{
    const ArgandCellSize size = argand_frame_size(frame);
    size_t n = 0;
    out[0] = 0;
    for (int x = 0; x < (int)size.columns && n + 40 < capacity; ++x) {
        ArgandCellView cell;
        if (argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, row}, &cell) != ARGAND_RESULT_OK) break;
        if (cell.glyph.count && cell.lead.x != x) continue;
        const ArgandByteView glyph = cell.glyph;
        if (!glyph.count || glyph.count > 32) { cells[n] = x; out[n++] = ' '; continue; }
        for (size_t k = 0; k < glyph.count; ++k) cells[n + k] = x;
        memcpy(out + n, glyph.data, glyph.count);
        n += glyph.count;
    }
    out[n] = 0;
}

typedef struct Rows { char text[256][1200]; int cells[256][1200]; int count; } Rows;

static size_t same(const char *a, const char *b)
{
    size_t n = 0;
    while (a[n] && a[n] == b[n]) ++n;
    return n;
}

/* 0: the text does not begin there; 1: it is there, whole; -1: it is cut. */
static int found_at(const Rows *rows, int row, const char *at, const char *text)
{
    size_t n = same(at, text);
    const size_t least = strlen(text) < 6 ? strlen(text) : 6;
    if (n < least) return 0;
    const int left = rows->cells[row][at - rows->text[row]];
    for (text += n; *text; text += n) {
        text += strspn(text, " \n");
        if (!*text) break;
        if (++row >= rows->count) return -1;
        const char *next = NULL;
        for (const char *p = rows->text[row]; *p && !next; ++p) if (rows->cells[row][p - rows->text[row]] == left) next = p;
        n = next ? same(next, text) : 0;
        if (n < (strlen(text) < 3 ? strlen(text) : 3)) return -1;
    }
    return 1;
}

/* Whether a text shows somewhere, and nowhere whole. */
static bool cut(const Rows *rows, const char *text)
{
    bool begun = false;
    if (strlen(text) < 2) return false;
    for (int row = 0; row < rows->count; ++row)
        for (const char *p = rows->text[row]; *p; ++p) {
            if (((unsigned char)*p & 0xc0) == 0x80) continue;
            const int is = found_at(rows, row, p, text);
            if (is > 0) return false;
            if (is < 0) begun = true;
        }
    return begun;
}

static int cuts_of(Studio *studio, ArgandSceneProject *player, const ArgandFrame *frame)
{
    const char *shared = studio->project.shared;
    const ArgandCellSize size = argand_frame_size(frame);
    Rows *rows = calloc(1, sizeof *rows);
    int count = 0;
    if (!rows) return 0;
    rows->count = size.rows < 256 ? (int)size.rows : 256;
    for (int i = 0; i < rows->count; ++i) row_text(frame, i, rows->text[i], sizeof rows->text[i], rows->cells[i]);
    for (int i = 0, n = project_list_count(shared); i < n; ++i) {
        char *field = project_list_at(shared, i), id[64], kind[16], path[96];
        sj_text_at(field, "id", id, sizeof id);
        sj_text_at(field, "kind", kind, sizeof kind);
        free(field);
        const bool table = !strcmp(kind, "table");
        if (!table && strcmp(kind, "text") && strcmp(kind, "one-of")) continue;
        snprintf(path, sizeof path, "/shared/%s", id);
        const ArgandByteView value = argand_scene_project_value(player, path);
        char *json = value.count ? malloc(value.count + 1) : NULL, *text = malloc(8200);
        if (json) { memcpy(json, value.data, value.count); json[value.count] = 0; }
        if (json && text && !table) count += sj_string(json, text, 8200) && cut(rows, text);
        for (int row = 0, most = json && text && table ? sj_members(json) : 0; row < most && row < 40; ++row) {
            /* The texts of its cells, whichever way a row is written. */
            char *line = project_list_at(json, row);
            ArgandJson *j = NULL;
            if (line && argand_json_parse(NULL, (ArgandByteView){line, strlen(line)}, &sj_limits, &j, NULL) == ARGAND_RESULT_OK)
                for (uint32_t c = argand_json_first(j, 0); c != ARGAND_JSON_NONE; c = argand_json_after(j, 0, c)) {
                    const uint32_t cell = argand_json_token(j, 0)->type == ARGAND_JSON_OBJECT ? c + 1 : c;
                    if (argand_json_token(j, cell)->type == ARGAND_JSON_STRING && argand_json_string(j, cell, text, 8200, NULL) == ARGAND_RESULT_OK) count += cut(rows, text);
                }
            argand_json_destroy(j);
            free(line);
        }
        free(json);
        free(text);
    }
    free(rows);
    return count;
}

static void cases_read(Studio *studio, DataView *view)
{
    if (!view->all_due && view->cases_of && view->cases_at == studio->playhead) return;
    Project *one = calloc(1, sizeof *one);
    char *document = NULL;
    /* The screen in view alone, as its data would have it. */
    if (one && project_copy(one, &studio->project)) {
        one->opens = one->screen_count ? one->screen_at : 0;
        free(one->moves);
        one->moves = NULL;
        document = project_screens_document(one);
    }
    if (one) project_clear(one);
    free(one);
    view->all_due = false;
    view->cases_at = studio->playhead;
    cases_drop(view);
    view->cases_of = document;
    int count = 0;
    (void)flow_case_at("", &count);
    for (int i = 0; document && i < count && i < 16; ++i) {
        const ArgandFrame *frame = NULL;
        ArgandSceneProject *player = stage_player(document, view->case_why[i], sizeof view->case_why[i]);
        if (!player) continue;
        const ArgandTimeUs at = (ArgandTimeUs)(studio->playhead * 1e6 + 0.5);
        const bool ok = argand_scene_project_mock(player, flow_case_name(i), 0) == ARGAND_RESULT_OK && argand_scene_project_advance(player, at, ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK &&
                        argand_scene_project_render(player, &frame, NULL) == ARGAND_RESULT_OK && argand_frame_copy(NULL, frame, &view->cases[i]) == ARGAND_RESULT_OK;
        if (ok) view->cuts[i] = cuts_of(studio, player, frame);
        else snprintf(view->case_why[i], sizeof view->case_why[i], "%s", argand_scene_project_error(player));
        argand_scene_project_destroy(player);
    }
}

void data_all_paint(Studio *studio, DataView *view, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    int count = 0;
    const int chosen = flow_case_at(flow_case(studio), &count);
    /* A drag of the time line moves on many times; the pictures follow when it rests. */
    if (view->all_due || !view->cases_of || !studio->playing) cases_read(studio, view);
    int across = w >= 150 ? 4 : w >= 90 ? 3 : 2;
    const int down = (count + across - 1) / across, cw = w / across, ch = h / down;
    if (ch < 3) return;
    for (int i = 0; i < count; ++i) {
        const int px = x + i % across * cw, py = y + i / across * ch;
        char title[160], rest[60] = "";
        if (view->cuts[i]) snprintf(rest, sizeof rest, "  %d text%s cut", view->cuts[i], view->cuts[i] == 1 ? "" : "s");
        snprintf(title, sizeof title, "%s", flow_case_words(i));
        const ArgandKitType words = {.fg = i == chosen ? s->bright : s->dim, .max = cw - 2};
        argand_kit_type(ink, px + 1, py, title, &words);
        const int at = argand_kit_measure(title, 0);
        const ArgandKitType bad = {.fg = s->bad, .max = cw - 2 - at};
        if (rest[0] && cw - 2 - at > 4) argand_kit_type(ink, px + 1 + at, py, rest, &bad);
        if (view->cases[i]) argand_kit_thumb(ink, px + 1, py + 1, cw - 2, ch - 2 > 0 ? ch - 2 : 1, view->cases[i], s->deep, 0.0);
        else { const ArgandKitType why = {.fg = s->bad, .max = cw - 2}; argand_kit_type(ink, px + 1, py + 1, view->case_why[i], &why); }
        argand_kit_hits_add(&studio->hits, ink, px, py, cw, ch, HIT_DATA_CASE, i);
    }
}

/* ---- the controls ---- */

static const struct { const char *kind, *words; } kinds[] = {{"number", "number"}, {"text", "text"}, {"yes-no", "yes or no"}, {"one-of", "one of a list"}, {"numbers", "many numbers"}, {"table", "table"}};
static const struct { const char *by, *words; } setters[] = {{"connection", "a connection"}, {"program", "the program"}, {"screens", "the screens"}, {"worked-out", "worked out from others"}};
static const struct { const char *how, *words; } ways[] = {{"steady", "steady"}, {"wanders", "wanders"}, {"waves", "in waves"}, {"steps", "in steps"}, {"recorded", "what was recorded"}, {"like-recorded", "like what was recorded"}};
static const double paces[] = {0.1, 0.5, 1, 2, 5, 10, 30, 60, 300, 3600};
#define COUNT(list) ((int)(sizeof(list) / sizeof *(list)))

static const char *kind_words(const char *kind) { for (int i = 0; i < COUNT(kinds); ++i) if (!strcmp(kinds[i].kind, kind)) return kinds[i].words; return kind; }

/* Whether a recording holds the field. */
static bool recorded(const Project *project, const char *id)
{
    char *all = project->mock ? sj_get(project->mock, "recordings") : NULL, key[80];
    snprintf(key, sizeof key, "\"%s\":", id);
    const bool is = all && strstr(all, key);
    free(all);
    return is;
}

/* A list of texts as a person types it, and back. */
static void list_words(const char *list, char *out, size_t capacity)
{
    size_t n = 0;
    out[0] = 0;
    for (int i = 0, count = sj_members(list); i < count && n < capacity; ++i) {
        char *one = project_list_at(list, i), text[PANEL_VALUE];
        if (!one || !sj_string(one, text, sizeof text)) snprintf(text, sizeof text, "%s", one ? one : "");
        n += (size_t)snprintf(out + n, capacity - n, "%s%s", i ? ", " : "", text);
        free(one);
    }
}

/* The next word up to a comma or the end character, without the blanks round it. */
static const char *typed_next(const char *at, char end, char *out, size_t capacity)
{
    at += strspn(at, " ");
    size_t n = 0;
    while (at[n] && at[n] != ',' && at[n] != end) ++n;
    size_t of = n;
    while (of && at[of - 1] == ' ') --of;
    snprintf(out, capacity, "%.*s", (int)of, at);
    return at + n;
}

static char *list_typed(const char *typed)
{
    SjBuffer out = {0};
    char word[PANEL_VALUE];
    int n = 0;
    sj_puts(&out, "[");
    while (*typed) {
        typed = typed_next(typed, 0, word, sizeof word);
        if (*typed == ',') ++typed;
        if (!word[0]) continue;
        if (n++) sj_puts(&out, ",");
        sj_put_string(&out, word);
    }
    sj_puts(&out, "]");
    return sj_take(&out);
}

static void columns_words(const char *list, char *out, size_t capacity)
{
    size_t n = 0;
    out[0] = 0;
    for (int i = 0, count = sj_members(list); i < count && n < capacity; ++i) {
        char *one = project_list_at(list, i), id[64], kind[16];
        sj_text_at(one, "id", id, sizeof id);
        sj_text_at(one, "kind", kind, sizeof kind);
        n += (size_t)snprintf(out + n, capacity - n, "%s%s %s", i ? ", " : "", id, kind);
        free(one);
    }
}

/* "name text, weight number": a kind that is left out is a text. */
static char *columns_typed(const char *typed)
{
    SjBuffer out = {0};
    char word[PANEL_VALUE];
    int n = 0;
    sj_puts(&out, "[");
    while (*typed) {
        typed = typed_next(typed, 0, word, sizeof word);
        if (*typed == ',') ++typed;
        if (!word[0]) continue;
        char *last = strrchr(word, ' ');
        const char *kind = "text";
        for (int i = 0; last && i < 3; ++i) if (!strcmp(last + 1, ((const char *const[]){"text", "number", "yes-no"})[i])) { kind = ((const char *const[]){"text", "number", "yes-no"})[i]; *last = 0; break; }
        for (char *p = word; *p; ++p) *p = (char)(*p == ' ' ? '-' : *p >= 'A' && *p <= 'Z' ? *p | 0x20 : *p);
        sj_puts(&out, n++ ? ",{\"id\":" : "{\"id\":");
        sj_put_string(&out, word);
        sj_printf(&out, ",\"kind\":\"%s\"}", kind);
    }
    sj_puts(&out, "]");
    return sj_take(&out);
}

static bool cell_put(SjBuffer *out, const char *kind, const char *word)
{
    double number;
    if (!strcmp(kind, "number")) { if (!word[0]) { sj_puts(out, "0"); return true; } if (!sj_number(word, &number)) return false; char text[40]; sj_number_text(number, text, sizeof text); sj_puts(out, text); }
    else if (!strcmp(kind, "yes-no")) { if (strcmp(word, "yes") && strcmp(word, "no")) return false; sj_puts(out, !strcmp(word, "yes") ? "true" : "false"); }
    else sj_put_string(out, word);
    return true;
}

/* The rows a table starts with, "Gull, 4; Tern, 2": the cells in the order of its columns. NULL: they do not fit them. */
static char *rows_typed(const char *field, const char *typed)
{
    char *columns = sj_get(field, "columns"), word[PANEL_VALUE], kind[16];
    const int count = sj_members(columns);
    SjBuffer out = {0};
    bool ok = count > 0;
    int rows = 0;
    sj_puts(&out, "[");
    while (ok && typed[strspn(typed, " ;")]) {
        sj_puts(&out, rows++ ? ",[" : "[");
        for (int i = 0; ok && i < count; ++i) {
            char *one = project_list_at(columns, i);
            sj_text_at(one, "kind", kind, sizeof kind);
            free(one);
            typed = typed_next(typed, ';', word, sizeof word);
            if (i) sj_puts(&out, ",");
            ok = cell_put(&out, kind, word) && (i + 1 < count ? *typed == ',' : *typed != ',');
            if (*typed) ++typed;
        }
        sj_puts(&out, "]");
    }
    sj_puts(&out, "]");
    free(columns);
    char *rows_of = sj_take(&out);
    if (!ok) { free(rows_of); return NULL; }
    return rows_of;
}

static void rows_words(const char *rows, char *out, size_t capacity)
{
    size_t n = 0;
    out[0] = 0;
    for (int i = 0, count = sj_members(rows); i < count && n < capacity; ++i) {
        char *row = project_list_at(rows, i);
        for (int k = 0, m = sj_members(row); k < m && n < capacity; ++k) {
            char *cell = project_list_at(row, k), text[PANEL_VALUE];
            if (!cell || !sj_string(cell, text, sizeof text)) snprintf(text, sizeof text, "%s", !cell ? "" : !strcmp(cell, "true") ? "yes" : !strcmp(cell, "false") ? "no" : cell);
            n += (size_t)snprintf(out + n, capacity - n, "%s%s", k ? ", " : i ? "; " : "", text);
            free(cell);
        }
        free(row);
    }
}

static void pace_words(double seconds, char *out, size_t capacity)
{
    char text[40];
    const bool hours = seconds >= 3600, minutes = !hours && seconds >= 60;
    sj_number_text(hours ? seconds / 3600 : minutes ? seconds / 60 : seconds, text, sizeof text);
    snprintf(out, capacity, "every %s %s", text, hours ? "h" : minutes ? "min" : "s");
}

static void take(Studio *studio, const PanelDone *done);

static int settings_build(Studio *studio, DataView *view, Panel *p, const char *field, int x, int line, int w)
{
    enum { LEFT = 15 };
    const Project *project = &studio->project;
    char id[64], kind[16], by[16], text[PANEL_VALUE], words[SHOWN_TEXT];
    const int v = x + LEFT, vw = w - LEFT, half = vw >= 48 ? 30 : vw;
    sj_text_at(field, "id", id, sizeof id);
    sj_text_at(field, "kind", kind, sizeof kind);
    sj_text_at(field, "by", by, sizeof by);
    const bool number = !strcmp(kind, "number"), numbers = number || !strcmp(kind, "numbers"), table = !strcmp(kind, "table"), worked = !strcmp(by, "worked-out");
    sj_text_at(field, "name", text, sizeof text);
    panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Name");
    panel_line(p, DATA_NAME, 0, v, line++, half, text, id);
    snprintf(words, sizeof words, "A program and a condition written by hand call it /shared/%s.", id);
    panel_say(p, v, line++, vw, PANEL_QUIET, "%s", words);
    panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Kind");
    panel_choice(p, DATA_KIND, 0, v, line++, half, kind_words(kind));
    for (int i = 0; i < COUNT(kinds); ++i) panel_option(p, kinds[i].words, kinds[i].kind);
    panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Set by");
    char *from = sj_get(field, "from");
    if (from) { from_words(studio, field, words, sizeof words); panel_say(p, v, line++, vw, PANEL_PLAIN, "%.190s", words); }
    else {
        const char *setter = by;
        for (int i = 0; i < COUNT(setters); ++i) if (!strcmp(setters[i].by, by)) setter = setters[i].words;
        panel_choice(p, DATA_BY, 0, v, line++, half, setter);
        for (int i = 0; i < COUNT(setters); ++i) panel_option(p, setters[i].words, setters[i].by);
    }
    free(from);
    if (worked) {
        char *is = sj_get(field, "is");
        if (!strcmp(kind, "yes-no")) {
            panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "It is yes when");
            line = shown_panel(p, project, DATA_IS, v, line, vw, is, false);
        } else {
            panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Worked out");
            panel_line(p, DATA_IS_TEXT, 0, v, line++, vw, is && strlen(is) < sizeof text ? is : "", "{\"multiply\":[{\"path\":\"/shared/wind\"},2]}");
            if (is && strlen(is) >= sizeof text) panel_say(p, v, line++, vw, PANEL_QUIET, "It is longer than this line; what is typed here replaces it.");
        }
        free(is);
    }
    if (numbers) {
        sj_text_at(field, "unit", text, sizeof text);
        panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Unit");
        panel_line(p, DATA_UNIT, 0, v, line, 12, text, "none");
        const int decimals = (int)sj_number_at(field, "decimals", -1);
        if (decimals < 0) snprintf(text, sizeof text, "as they come");
        else snprintf(text, sizeof text, "%d", decimals);
        const bool beside = vw >= 40;
        if (!beside) ++line;
        panel_say(p, beside ? v + 14 : x, line, 9, PANEL_QUIET, "Decimals");
        panel_choice(p, DATA_DECIMALS, 0, beside ? v + 23 : v, line++, 17, text);
        panel_option(p, "as they come", "-1");
        for (int i = 0; i < 10; ++i) { snprintf(text, sizeof text, "%d", i); panel_option(p, text, text); }
        for (int i = 0; i < 2; ++i) {
            const char *member = i ? "high" : "low";
            char *is = sj_get(field, member);
            panel_say(p, x, line, LEFT - 1, PANEL_QUIET, i ? "Highest" : "Lowest");
            panel_line(p, i ? DATA_HIGH : DATA_LOW, 0, v, line++, 18, is ? is : "", "no limit");
            free(is);
        }
        if (!strcmp(by, "connection")) {
            sj_text_at(field, "beyond", text, sizeof text);
            panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Beyond that");
            panel_choice(p, DATA_BEYOND, 0, v, line++, half, !strcmp(text, "limit") ? "brought to the limit" : "shown as it comes");
            panel_option(p, "shown as it comes", "");
            panel_option(p, "brought to the limit", "limit");
        }
    }
    if (!strcmp(kind, "one-of")) {
        char *choices = sj_get(field, "choices");
        list_words(choices, words, sizeof words);
        panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "One of");
        panel_line(p, DATA_CHOICES, 0, v, line++, vw, words, "Red, Amber, Green");
        free(choices);
    }
    if (table) {
        char *columns = sj_get(field, "columns");
        columns_words(columns, words, sizeof words);
        panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Columns");
        panel_line(p, DATA_COLUMNS, 0, v, line++, vw, words, "name text, weight number, out yes-no");
        free(columns);
    }
    if (table || !strcmp(kind, "text") || !strcmp(kind, "numbers")) {
        char *is = sj_get(field, "longest");
        panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "At most");
        panel_line(p, DATA_LONGEST, 0, v, line, 18, is ? is : "", table ? "1000" : numbers ? "120" : "4093");
        panel_say(p, v + 19, line++, vw - 19, PANEL_QUIET, "%s", table ? "rows" : numbers ? "numbers" : "characters");
        free(is);
    }
    if (!worked) {
        char *first = sj_get(field, "first"), *low = sj_get(field, "low"), *high = sj_get(field, "high");
        double least, most, at = 0;
        panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Starts as");
        if (number && low && high && sj_number(low, &least) && sj_number(high, &most) && most > least) {
            if (!first || !sj_number(first, &at)) at = least > 0 ? least : most < 0 ? most : 0;
            sj_text_at(field, "unit", text, sizeof text);
            panel_number(p, DATA_FIRST, 0, v, line++, vw < 44 ? vw : 44, at, least, most, false, text);
        } else if (!strcmp(kind, "yes-no")) panel_tick(p, DATA_FIRST, 0, v, line++, "yes", first && !strcmp(first, "true"));
        else if (!strcmp(kind, "one-of")) {
            char *choices = sj_get(field, "choices");
            if (!first || !sj_string(first, text, sizeof text)) { char *one = project_list_at(choices, 0); if (!one || !sj_string(one, text, sizeof text)) text[0] = 0; free(one); }
            panel_choice(p, DATA_FIRST, 0, v, line++, half, text);
            for (int i = 0, n = sj_members(choices); i < n; ++i) { char *one = project_list_at(choices, i), choice[96]; if (one && sj_string(one, choice, sizeof choice)) panel_option(p, choice, choice); free(one); }
            free(choices);
        } else {
            words[0] = 0;
            if (first && table) rows_words(first, words, sizeof words);
            else if (first && numbers && first[0] == '[') snprintf(words, sizeof words, "%.*s", (int)strlen(first) - 2, first + 1);
            else if (first && (!sj_string(first, words, sizeof words) || number)) snprintf(words, sizeof words, "%s", first);
            if (strlen(words) >= PANEL_VALUE) panel_say(p, v, line++, vw, PANEL_PLAIN, "as the file has it: more than fits in a line");
            else panel_line(p, DATA_FIRST, 0, v, line++, vw, words, table ? "no rows; or Gull, 4; Tern, 2" : number ? "0" : numbers ? "none; or 1, 2, 3" : "nothing");
        }
        free(first); free(low); free(high);
    }
    sj_text_at(field, "missing", text, sizeof text);
    panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "When missing");
    panel_line(p, DATA_MISSING, 0, v, line, 18, text, "--");
    panel_say(p, v + 19, line++, vw - 19, PANEL_QUIET, "in a part that newly takes it");
    if (!strcmp(by, "connection") || !strcmp(by, "program")) {
        char *mock = sj_get(field, "mock"), how[20] = "";
        const bool on = made_up(field);
        ++line;
        sj_text_at(mock, "how", how, sizeof how);
        if (!how[0]) {
            sj_text_at(field, "first", text, sizeof text);
            snprintf(how, sizeof how, "%s", !strcmp(kind, "text") && text[0] ? "steady" : "wanders");
        }
        const char *way = how;
        for (int i = 0; i < COUNT(ways); ++i) if (!strcmp(ways[i].how, how)) way = ways[i].words;
        panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "As mock data");
        panel_choice(p, DATA_HOW, 0, v, line++, half, on ? way : "not made up");
        if (!strcmp(by, "program")) panel_option(p, "not made up", "");
        for (int i = 0; i < COUNT(ways); ++i) if (i < 4 || recorded(project, id)) panel_option(p, ways[i].words, ways[i].how);
        if (on) {
            if (strcmp(how, "steady") && strcmp(how, "recorded")) {
                panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Calm to wild");
                panel_number(p, DATA_WILD, 0, v, line++, vw < 44 ? vw : 44, floor(sj_number_at(mock, "wild", 0.3) * 100 + .5), 0, 100, true, "%");
            }
            const double every = sj_number_at(mock, "everyUs", 0) / 1e6;
            if (strcmp(how, "recorded")) {
                if (every > 0) pace_words(every, text, sizeof text);
                else snprintf(text, sizeof text, "%s", strcmp(how, "like-recorded") ? "every 1 s" : "as often as recorded");
                panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "New value");
                panel_choice(p, DATA_EVERY, 0, v, line++, half, text);
                panel_option(p, strcmp(how, "like-recorded") ? "as usual" : "as often as recorded", "");
                for (int i = 0; i < COUNT(paces); ++i) { char pace[40]; pace_words(paces[i], text, sizeof text); snprintf(pace, sizeof pace, "%.17g", paces[i] * 1e6); panel_option(p, text, pace); }
            }
            if (numbers && strcmp(how, "recorded")) {
                char *low = sj_get(mock, "low"), *high = sj_get(mock, "high");
                panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Made up from");
                panel_line(p, DATA_MOCK_LOW, 0, v, line, 14, low ? low : "", "the lowest");
                panel_say(p, v + 15, line, 2, PANEL_QUIET, "to");
                panel_line(p, DATA_MOCK_HIGH, 0, v + 18, line++, 14, high ? high : "", "the highest");
                free(low); free(high);
            }
            if (number) {
                minute_read(studio, view, field);
                char bars[MINUTE * 3 + 1];
                minute_words(view, bars, sizeof bars);
                panel_say(p, x, line, LEFT - 1, PANEL_QUIET, "Next minute");
                panel_say(p, v, line++, vw < MINUTE ? vw : MINUTE, PANEL_LIT, "%s", bars);
            }
        }
        free(mock);
    }
    ++line;
    int next = panel_button(p, DATA_USED, 0, x, line, view->places_open ? "Where it is used: close" : "Where it is used", view->places_open);
    (void)panel_button(p, DATA_REMOVE, 0, next, line++, "Remove", false);
    if (view->places_open) {
        if (!view->place_count) panel_say(p, x + 1, line++, w - 1, PANEL_QUIET, "Nowhere yet: a part takes it on the tab WHEN, or with = beside a value in DETAILS.");
        for (int i = 0; i < view->place_count; ++i) panel_item(p, DATA_PLACE, i, x + 1, line++, w - 1, false, view->places[i].words, "go there");
        if (view->place_count == PLACES) panel_say(p, x + 1, line++, w - 1, PANEL_QUIET, "and more");
    }
    return line;
}

/* A column of a table: the text cut to its cells and a blank after it, so that one never runs into the next. */
static size_t column(char *out, size_t capacity, const char *text, int cells)
{
    size_t n = several_column(out, capacity, text, cells - 1);
    if (n + 1 < capacity) { out[n++] = ' '; out[n] = 0; }
    return n;
}

void data_build(Studio *studio, DataView *view, int w)
{
    Panel *p = &view->panel;
    const Project *project = &studio->project;
    const bool mocking = flow_mocking(studio), wide = w >= WIDE - 4;
    const int count = project_list_count(project->shared), at = field_at(studio, view), x = 1;
    int line = 0;
    char text[PANEL_VALUE], name[160], where[400];
    w -= 2;
    panel_begin(p, take);
    used_read(studio, view);
    panel_tick(p, DATA_MOCK, 0, x, line, "mock data", mocking);
    const unsigned seed = (unsigned)sj_number_at(project->mock, "seed", 2030);
    snprintf(text, sizeof text, "%u", seed);
    panel_say(p, x + 18, line, 4, PANEL_QUIET, "seed");
    panel_line(p, DATA_SEED, 0, x + 23, line, 12, text, "2030");
    int which_of = 0;
    const int which = flow_case_at(flow_case(studio), &which_of);
    panel_say(p, x + 37, line, 4, PANEL_QUIET, "case");
    panel_choice(p, DATA_CASE, 0, x + 42, line, 20, flow_case_words(which));
    for (int i = 0; i < which_of; ++i) panel_option(p, flow_case_words(i), flow_case_name(i));
    const bool row = w >= 100;
    if (!row) ++line;
    int b = panel_button(p, DATA_NEXT, 0, row ? x + 64 : x + 41, line, "Next case", false);
    (void)panel_button(p, DATA_ALL, 0, row ? b : x, line, "All cases side by side", false);
    if (row) panel_say(p, b + 26, line, w - b - 26, PANEL_QUIET, "Case %d of %d on %.60s", which + 1, which_of, project->screen_count ? project->screens[project->screen_at].name : "this screen");
    ++line;
    panel_say(p, x, line++, w, mocking ? PANEL_LIT : PANEL_QUIET, "%s",
              studio->mock_safe && !sj_yes_at(project->mock, "on") ? "What it reads, runs or calls was not allowed here, so what is shown is made up."
              : mocking ? "What is on the screens now is made up from the seed. Nothing is read, run or called."
              : project->connections ? "What is on the screens now comes from where the list says." : "Nothing is read, run or called: no connection is there yet.");
    ++line;
    /* The table of the fields. */
    const int columns[2][6] = {{16, 0, 14, 0, 0, 0}, {18, 14, 16, 44, 14, 0}}, *c = columns[wide];
    /* A row has a mark before it, and its words end before the edge. */
    const int room = w - 4, from_w = wide ? 44 : (room - 30) * 3 / 5, rest = room - from_w - (wide ? 18 + 14 + 16 + 14 : 30);
    if (count) {
        size_t n = column(where, sizeof where, "Name", c[0]);
        if (wide) n += column(where + n, sizeof where - n, "Kind", c[1]);
        n += column(where + n, sizeof where - n, "Now", c[2]);
        n += column(where + n, sizeof where - n, "Comes from", from_w);
        if (wide) n += column(where + n, sizeof where - n, "When missing", c[4]);
        (void)column(where + n, sizeof where - n, "Used on", rest);
        panel_say(p, x + 2, line++, w - 2, PANEL_HEAD, "%.198s", where);
    } else panel_say(p, x, line++, w, PANEL_QUIET, "Nothing is shared yet. A control shares its value on the tab WHEN; New makes a value the program or a connection sets.");
    for (int i = 0; i < count; ++i) {
        char *field = project_list_at(project->shared, i), kind[16], words[260];
        size_t n = 0;
        if (!sj_text_at(field, "name", name, sizeof name) || !name[0]) sj_text_at(field, "id", name, sizeof name);
        sj_text_at(field, "kind", kind, sizeof kind);
        n += column(where + n, sizeof where - n, name, c[0]);
        if (wide) n += column(where + n, sizeof where - n, kind_words(kind), c[1]);
        now_words(studio, view, field, words, sizeof words);
        n += column(where + n, sizeof where - n, words, c[2]);
        from_words(studio, field, words, sizeof words);
        n += column(where + n, sizeof where - n, words, from_w);
        if (wide) {
            if (!sj_text_at(field, "missing", words, sizeof words) || !words[0]) snprintf(words, sizeof words, "--");
            n += column(where + n, sizeof where - n, words, c[4]);
        }
        const Used *used = i < view->used_count ? &view->used[i] : NULL;
        (void)column(where + n, sizeof where - n, used && used->count ? used->where : "nowhere yet", rest);
        panel_item(p, DATA_FIELD, i, x, line++, w, i == at, where, "");
        free(field);
    }
    (void)panel_button(p, DATA_NEW, 0, x, line++, "New", false);
    if (view->own[0]) panel_say(p, x, line++, w, PANEL_QUIET, "Made up by the screens themselves: %s", view->own);
    ++line;
    if (at < 0) return;
    char *field = project_list_at(project->shared, at);
    if (!sj_text_at(field, "name", name, sizeof name) || !name[0]) sj_text_at(field, "id", name, sizeof name);
    panel_say(p, x, line++, wide ? SIDE - 4 : w, PANEL_HEAD, "%s", name);
    (void)settings_build(studio, view, p, field, x + 1, line, (wide ? SIDE - 4 : w) - 1);
    free(field);
}

void data_paint(Studio *studio, DataView *view, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    data_build(studio, view, w);
    panel_paint(studio, &view->panel, ink, x, y, w, h, PANEL_DATA, &studio->hits);
}

/* ---- what a person does with them ---- */

/* A slider that is held is one step of undo, made when it is let go. */
static bool put(Studio *studio, const PanelDone *done, int at, const char *field, const char *what)
{
    if (done && done->held && !studio->holding) edits_hold(studio);
    const bool ok = several_list_put(studio, &studio->project.shared, at, field, what);
    if (ok) studio->rebuild = true;
    if (done && !done->held && studio->holding) edits_release(studio);
    data_changed(several_data_view(studio));
    return ok;
}

/* What is left of a field when its kind or who sets it is another: only what still says something of it. */
static void settled(const Project *project, char **field)
{
    char kind[16], by[16];
    sj_text_at(*field, "kind", kind, sizeof kind);
    sj_text_at(*field, "by", by, sizeof by);
    const bool numbers = !strcmp(kind, "number") || !strcmp(kind, "numbers"), table = !strcmp(kind, "table"), worked = !strcmp(by, "worked-out");
    if (!numbers) { sj_change(field, "low", NULL); sj_change(field, "high", NULL); sj_change(field, "decimals", NULL); sj_change(field, "unit", NULL); sj_change(field, "mock.low", NULL); sj_change(field, "mock.high", NULL); }
    if (!numbers || strcmp(by, "connection")) sj_change(field, "beyond", NULL);
    if (strcmp(kind, "text") && strcmp(kind, "numbers") && !table) sj_change(field, "longest", NULL);
    if (strcmp(kind, "one-of")) sj_change(field, "choices", NULL);
    if (!table) sj_change(field, "columns", NULL);
    if (strcmp(by, "screens")) sj_change(field, "from", NULL);
    if (!worked) sj_change(field, "is", NULL);
    else {
        sj_change(field, "first", NULL);
        char *is = sj_get(*field, "is");
        if (!is) {
            char id[64], self[96];
            sj_text_at(*field, "id", id, sizeof id);
            snprintf(self, sizeof self, "/shared/%s", id);
            /* A condition, or a number, to begin with: of the first field that is another. */
            for (int i = 0, n = project_list_count(project->shared); !is && i < n; ++i) {
                char *other = project_list_at(project->shared, i), of[64], other_kind[16];
                sj_text_at(other, "id", of, sizeof of);
                sj_text_at(other, "kind", other_kind, sizeof other_kind);
                free(other);
                if (!strcmp(of, id)) continue;
                SjBuffer out = {0};
                if (!strcmp(kind, "yes-no") && !strcmp(other_kind, "number")) sj_printf(&out, "{\"greaterThan\":[{\"path\":\"/shared/%s\"},0]}", of);
                else if (!strcmp(kind, "yes-no") && !strcmp(other_kind, "yes-no")) sj_printf(&out, "{\"path\":\"/shared/%s\"}", of);
                else if (!strcmp(kind, other_kind)) sj_printf(&out, "{\"path\":\"/shared/%s\"}", of);
                else continue;
                is = sj_take(&out);
            }
            if (is) sj_change(field, "is", is);
        }
        free(is);
    }
}

static int new_field(Studio *studio)
{
    Project *project = &studio->project;
    char id[48], name[60];
    project_list_id(project->shared, "value", "value", id, sizeof id);
    snprintf(name, sizeof name, "V%s", id + 1);
    for (char *p = name; *p; ++p) if (*p == '-') *p = ' ';
    char *field = sj_dup("{}");
    sj_change_text(&field, "id", id);
    sj_change_text(&field, "name", name);
    sj_change_text(&field, "kind", "number");
    sj_change_text(&field, "by", "program");
    sj_change_number(&field, "low", 0);
    sj_change_number(&field, "high", 100);
    const int at = project_list_count(project->shared);
    const bool ok = field && put(studio, NULL, at, field, "New");
    free(field);
    return ok ? at : -1;
}

static void chosen_put(Studio *studio, DataView *view, int at)
{
    char *field = project_list_at(studio->project.shared, at);
    if (field) sj_text_at(field, "id", view->chosen, sizeof view->chosen);
    free(field);
    if (view->places_open) places_read(studio, view, view->chosen);
}

static void go_to(Studio *studio, DataView *view, const UsePlace *place)
{
    if (place->field >= 0) { chosen_put(studio, view, place->field); panel_focus(&view->panel, DATA_FIELD, place->field); return; }
    const UsePlace to = *place;
    data_leave(view);
    if (to.move >= 0) { several_move_open(studio, to.move); return; }
    const int screen = project_screen_find(&studio->project, to.screen);
    if (studio->project.screen_count && screen >= 0 && screen != studio->project.screen_at && !studio_go_screen(studio, screen)) return;
    const int piece = to.part[0] ? project_find(&studio->project, to.part) : -1;
    if (piece >= 0) studio_select(studio, piece);
    studio_status(studio, false, "%s. d opens the data again.", to.words);
}

/* A number typed in a line, or nothing for none. */
static bool number_line(Studio *studio, char **field, const char *member, const char *typed)
{
    double number;
    if (!typed[strspn(typed, " ")]) { sj_change(field, member, NULL); return true; }
    if (!sj_number(typed, &number)) { studio_status(studio, true, "\"%s\" is not a number.", typed); return false; }
    sj_change_number(field, member, number);
    return true;
}

static bool first_take(Studio *studio, char **field, const PanelDone *done)
{
    char kind[16];
    sj_text_at(*field, "kind", kind, sizeof kind);
    if (done->kind == CONTROL_NUMBER) sj_change_number(field, "first", done->number);
    else if (done->kind == CONTROL_TICK) sj_change(field, "first", done->number != 0 ? "true" : NULL);
    else if (!strcmp(kind, "number")) return number_line(studio, field, "first", done->value);
    else if (!done->value[0]) sj_change(field, "first", NULL);
    else if (!strcmp(kind, "table")) {
        char *rows = rows_typed(*field, done->value);
        if (!rows) { studio_status(studio, true, "Each row has a cell for every column, with commas between, and a semicolon after the row: numbers as numbers, yes or no."); return false; }
        sj_change(field, "first", rows);
        free(rows);
    } else if (!strcmp(kind, "numbers")) {
        SjBuffer out = {0};
        sj_printf(&out, "[%s]", done->value);
        char *list = sj_take(&out);
        const bool ok = list && sj_valid(list);
        if (ok) sj_change(field, "first", list);
        else studio_status(studio, true, "Numbers with commas between them are wanted, such as 1, 2, 3.");
        free(list);
        return ok;
    } else sj_change_text(field, "first", done->value);
    return true;
}

void data_case_next(Studio *studio, DataView *view)
{
    int count = 0;
    const int at = flow_case_at(flow_case(studio), &count), next = (at + 1) % count;
    flow_case_put(studio, flow_case_name(next));
    if (flow_mocking(studio)) studio_status(studio, false, "Case %d of %d: %s.", next + 1, count, flow_case_words(next));
    else studio_status(studio, false, "Case %d of %d: %s. It shows once mock data is on (x).", next + 1, count, flow_case_words(next));
    data_changed(view);
}

static void mock_turn(Studio *studio, DataView *view);

void data_case_pick(Studio *studio, DataView *view, int at)
{
    flow_case_put(studio, flow_case_name(at));
    view->all_open = false;
    if (!flow_mocking(studio)) mock_turn(studio, view);
    if (!flow_mocking(studio)) return;
    studio_status(studio, false, "Mock data is on: %s.", flow_case_words(at));
    data_changed(view);
}

static void mock_turn(Studio *studio, DataView *view)
{
    const bool on = !flow_mocking(studio);
    if (on && !mock_covers(&studio->project)) {
        studio_status(studio, false, "Nothing here is made up yet. \"As mock data\" says how a value moves.");
        return;
    }
    flow_mock(studio, on);
    several_did(studio, on ? "Mock data is on: nothing is read, run or called." : "Mock data is off.");
    data_changed(view);
}

static void settings_take(Studio *studio, DataView *view, const PanelDone *done, int at, char **field)
{
    char was[16];
    const char *what = "Shared data";
    switch (done->id) {
    case DATA_NAME: what = "Its name"; sj_change_text(field, "name", done->value[0] ? done->value : view->chosen); break;
    case DATA_KIND:
        what = "Its kind";
        sj_text_at(*field, "kind", was, sizeof was);
        if (!strcmp(was, done->value)) return;
        sj_change_text(field, "kind", done->value);
        sj_change(field, "first", NULL);
        sj_change(field, "is", NULL);
        if (!strcmp(done->value, "one-of")) sj_change(field, "choices", "[\"First\",\"Second\"]");
        if (!strcmp(done->value, "table")) sj_change(field, "columns", "[{\"id\":\"name\",\"kind\":\"text\"},{\"id\":\"value\",\"kind\":\"number\"}]");
        if (!strcmp(done->value, "table")) {
            /* The screens and what is worked out hold no table. */
            sj_text_at(*field, "by", was, sizeof was);
            if (strcmp(was, "connection")) sj_change_text(field, "by", "program");
        }
        settled(&studio->project, field);
        break;
    case DATA_BY: what = "Who sets it"; sj_change_text(field, "by", done->value); settled(&studio->project, field); break;
    case DATA_UNIT: what = "Its unit"; if (done->value[0]) sj_change_text(field, "unit", done->value); else sj_change(field, "unit", NULL); break;
    case DATA_DECIMALS: what = "Its decimals"; if (atoi(done->value) < 0) sj_change(field, "decimals", NULL); else sj_change_number(field, "decimals", atoi(done->value)); break;
    case DATA_LOW: what = "The lowest"; if (!number_line(studio, field, "low", done->value)) return; break;
    case DATA_HIGH: what = "The highest"; if (!number_line(studio, field, "high", done->value)) return; break;
    case DATA_LONGEST: what = "How much it holds"; if (!number_line(studio, field, "longest", done->value)) return; break;
    case DATA_BEYOND: what = "Beyond its limits"; if (done->value[0]) sj_change_text(field, "beyond", done->value); else sj_change(field, "beyond", NULL); break;
    case DATA_FIRST: what = "What it starts as"; if (!first_take(studio, field, done)) return; break;
    case DATA_CHOICES: case DATA_COLUMNS: {
        char *list = done->id == DATA_CHOICES ? list_typed(done->value) : columns_typed(done->value);
        what = done->id == DATA_CHOICES ? "Its choices" : "Its columns";
        sj_change(field, done->id == DATA_CHOICES ? "choices" : "columns", list);
        /* What it started as may be none of them any more. */
        char *first = sj_get(*field, "first");
        if (first && (done->id == DATA_COLUMNS || !list || !strstr(list, first))) sj_change(field, "first", NULL);
        free(first);
        free(list);
        break;
    }
    case DATA_MISSING: what = "When it is missing"; if (done->value[0]) sj_change_text(field, "missing", done->value); else sj_change(field, "missing", NULL); break;
    case DATA_HOW:
        what = "Its mock data";
        if (done->value[0]) sj_change_text(field, "mock.how", done->value);
        else sj_change(field, "mock", NULL);
        break;
    case DATA_WILD: what = "Its mock data"; sj_change_number(field, "mock.wild", done->number / 100); break;
    case DATA_EVERY: what = "Its mock data"; sj_change(field, "mock.everyUs", done->value[0] ? done->value : NULL); break;
    case DATA_MOCK_LOW: what = "Its mock data"; if (!number_line(studio, field, "mock.low", done->value)) return; break;
    case DATA_MOCK_HIGH: what = "Its mock data"; if (!number_line(studio, field, "mock.high", done->value)) return; break;
    case DATA_IS_TEXT:
        what = "What it is worked out from";
        if (!sj_valid(done->value)) { studio_status(studio, true, "That is no expression: {\"multiply\":[{\"path\":\"/shared/wind\"},2]} is one."); return; }
        sj_change(field, "is", done->value);
        break;
    default: return;
    }
    (void)put(studio, done, at, *field, what);
}

static void take(Studio *studio, const PanelDone *done)
{
    DataView *view = several_data_view(studio);
    Project *project = &studio->project;
    switch (done->id) {
    case DATA_MOCK: mock_turn(studio, view); return;
    case DATA_SEED: {
        double seed;
        if (!sj_number(done->value, &seed) || seed < 1 || seed > 4294967295.0 || seed != floor(seed)) { studio_status(studio, true, "A seed is a whole number from 1 to 4294967295."); return; }
        if (!project->mock) project->mock = sj_dup("{}");
        sj_change_number(&project->mock, "seed", seed);
        studio->rebuild = true;
        edit_record(studio);
        data_changed(view);
        return;
    }
    case DATA_CASE: flow_case_put(studio, done->value); data_changed(view); return;
    case DATA_NEXT: data_case_next(studio, view); return;
    case DATA_ALL: view->all_open = view->all_due = true; return;
    case DATA_NEW: data_new_field(studio, view); return;
    case DATA_FIELD: chosen_put(studio, view, done->at); return;
    case DATA_PLACE: if (done->at < view->place_count) go_to(studio, view, &view->places[done->at]); return;
    case DATA_USED: data_places_turn(studio, view); return;
    default: break;
    }
    const int at = field_at(studio, view);
    char *field = project_list_at(project->shared, at);
    if (!field) return;
    if (done->id == DATA_REMOVE) {
        char where[200];
        const int uses = given_uses(studio, view->chosen, where, sizeof where);
        if (uses) studio_status(studio, true, "It is used %d time%s: %s. Take it out there first.", uses, uses == 1 ? "" : "s", where);
        else if (put(studio, NULL, at, NULL, "Remove")) {
            view->chosen[0] = 0;
            panel_focus(&view->panel, project_list_count(project->shared) ? DATA_FIELD : DATA_NEW, 0);
            studio_status(studio, false, "It is gone. Ctrl+Z brings it back.");
        }
    } else if (done->id >= DATA_IS && done->id < DATA_IS + SHOWN_IDS) {
        char *is = sj_get(field, "is"), *next = NULL;
        if (shown_take(project, done, DATA_IS, is, false, &next)) {
            if (next) { sj_change(&field, "is", next); (void)put(studio, done, at, field, "When it is yes"); }
            else studio_status(studio, false, "It needs one condition; Set by makes it something else than worked out.");
        }
        free(is);
        free(next);
    } else settings_take(studio, view, done, at, &field);
    free(field);
}

void data_new_field(Studio *studio, DataView *view)
{
    const int at = new_field(studio);
    if (at < 0) return;
    chosen_put(studio, view, at);
    panel_focus(&view->panel, DATA_NAME, 0);
    several_did(studio, "A new value that the program sets. Set by says who else could.");
}

void data_places_turn(Studio *studio, DataView *view)
{
    if (!project_list_count(studio->project.shared)) return;
    view->places_open = !view->places_open;
    if (view->places_open) places_read(studio, view, view->chosen);
}

/* The keys of the sheet that are no control's; whether it was one. */
bool data_key(Studio *studio, DataView *view, uint32_t key)
{
    if (view->all_open && key != 't' && key != 'x') return key != ARGAND_KEY_F2 && key != '?';
    switch (key) {
    case 'n': data_new_field(studio, view); return true;
    case 'u': data_places_turn(studio, view); return true;
    case 'x': mock_turn(studio, view); return true;
    case 't': data_case_next(studio, view); return true;
    case 'd': data_leave(view); return true;
    case ARGAND_KEY_F2: case '?': return false;
    default: return true;
    }
}

/* Whether the keys go to a line of the list, which then is the one whose settings are shown. */
void data_followed(Studio *studio, DataView *view)
{
    if (view->panel.focus_id == DATA_FIELD) chosen_put(studio, view, view->panel.focus_at);
}
