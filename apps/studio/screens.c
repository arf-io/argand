/* A project of several screens: the screens themselves, the lists that belong to all of them, the file of the third
 * version, the document the player takes, and undo. What is on a screen stays with project.c. */
#include "project.h"

#include "connections.h"
#include "kit.h"
#include "lists.h"
#include "tables.h"

#include <argand/scene_project.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- a text that several hold ---- */

Kept *kept_new(const char *text)
{
    const size_t n = strlen(text);
    Kept *kept = malloc(sizeof *kept + n + 1);
    if (!kept) return NULL;
    kept->holders = 1;
    kept->bytes = n + 1;
    memcpy(kept->text, text, n + 1);
    return kept;
}

Kept *kept_hold(Kept *kept)
{
    if (kept) ++kept->holders;
    return kept;
}

void kept_drop(Kept *kept)
{
    if (kept && !--kept->holders) free(kept);
}

static bool kept_is(const Kept *kept, const char *text) { return kept && !strcmp(kept->text, text); }

/* ---- lists as texts ---- */

ArgandJson *list_parsed_any(const char *text)
{
    ArgandJson *j = NULL;
    if (!text || argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK) return NULL;
    return j;
}

ArgandJson *list_parsed(const char *list)
{
    ArgandJson *j = list_parsed_any(list);
    if (j && argand_json_token(j, 0)->type == ARGAND_JSON_ARRAY) return j;
    argand_json_destroy(j);
    return NULL;
}

static char *span_dup(const ArgandJson *j, uint32_t at)
{
    const ArgandByteView span = argand_json_span(j, at);
    char *text = malloc(span.count + 1);
    if (!text) return NULL;
    memcpy(text, span.data, span.count);
    text[span.count] = 0;
    return text;
}

/* The number a token is; false: it is none. */
bool list_number(const ArgandJson *j, uint32_t at, double *out)
{
    if (at == ARGAND_JSON_NONE || argand_json_token(j, at)->type != ARGAND_JSON_NUMBER) return false;
    *out = argand_json_token(j, at)->number;
    return true;
}

bool list_text(const ArgandJson *j, uint32_t at, const char *name, char *out, size_t capacity)
{
    out[0] = 0;
    const uint32_t field = argand_json_field(j, at, name);
    return field != ARGAND_JSON_NONE && argand_json_token(j, field)->type == ARGAND_JSON_STRING &&
           argand_json_string(j, field, out, capacity, NULL) == ARGAND_RESULT_OK;
}

int project_list_count(const char *list)
{
    ArgandJson *j = list_parsed(list);
    const int count = j ? (int)argand_json_token(j, 0)->count : 0;
    argand_json_destroy(j);
    return count;
}

char *project_list_at(const char *list, int at)
{
    char path[16];
    snprintf(path, sizeof path, "%d", at);
    return list && at >= 0 ? sj_get(list, path) : NULL;
}

int project_list_find(const char *list, const char *id)
{
    ArgandJson *j = list_parsed(list);
    int found = -1, at = 0;
    char have[64];
    for (uint32_t i = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE && found < 0; i = argand_json_after(j, 0, i), ++at)
        if (list_text(j, i, "id", have, sizeof have) && !strcmp(have, id)) found = at;
    argand_json_destroy(j);
    return found;
}

bool project_list_put(char **list, int at, const char *entry)
{
    ArgandJson *j = list_parsed(*list);
    SjBuffer out = {0};
    sj_puts(&out, "[");
    int k = 0, written = 0;
    for (uint32_t i = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE; i = argand_json_after(j, 0, i), ++k) {
        if (k == at && !entry) continue;
        if (written++) sj_puts(&out, ",");
        if (k == at) sj_puts(&out, entry);
        else {
            const ArgandByteView span = argand_json_span(j, i);
            sj_put(&out, span.data, span.count);
        }
    }
    if (at >= k && entry) { if (written++) sj_puts(&out, ","); sj_puts(&out, entry); }
    argand_json_destroy(j);
    sj_puts(&out, "]");
    char *text = sj_take(&out);
    if (!text) return false;
    free(*list);
    if (!written) { free(text); text = NULL; }
    *list = text;
    return true;
}

/* A name in the letters an id has. */
static void slug(const char *name, const char *otherwise, char *out, size_t capacity)
{
    size_t n = 0;
    for (const char *c = name; *c && n + 1 < capacity; ++c) {
        const char l = *c >= 'A' && *c <= 'Z' ? (char)(*c + 32) : *c;
        if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9')) out[n++] = l;
        else if (n && out[n - 1] != '-') out[n++] = '-';
    }
    while (n && out[n - 1] == '-') --n;
    out[n] = 0;
    if (!n || !strcmp(out, "any") || !strcmp(out, "back")) snprintf(out, capacity, "%s", otherwise);
}

void project_list_id(const char *list, const char *name, const char *otherwise, char *out, size_t capacity)
{
    char base[40];
    slug(name, otherwise, base, sizeof base);
    snprintf(out, capacity, "%s", base);
    for (int n = 2; project_list_find(list, out) >= 0; ++n) snprintf(out, capacity, "%s-%d", base, n);
}

/* ---- the screens ---- */

/* The words the file uses for what a part does by itself when it comes and goes. */
static const char *const shown_fields[] = {"shownWhen", "shownAfterUs", "hiddenSpace", "enter", "leave"};

static bool shown_said(const char *fields)
{
    for (size_t i = 0; fields && i < sizeof shown_fields / sizeof *shown_fields; ++i) {
        char quoted[24];
        snprintf(quoted, sizeof quoted, "\"%s\"", shown_fields[i]);
        if (!strstr(fields, quoted)) continue;
        char *value = sj_get(fields, shown_fields[i]);
        const bool said = value != NULL;
        free(value);
        if (said) return true;
    }
    return false;
}

bool project_is_wide(const Project *project)
{
    if (project->screen_count > 1 || project->shared || project->moves || project->connections || project->mock) return true;
    for (int i = 0; i < project->count; ++i) {
        if (shown_said(project->pieces[i].fields)) return true;
        for (int k = 0; k < project->pieces[i].part_count; ++k) if (shown_said(project->pieces[i].parts[k])) return true;
    }
    return false;
}

int project_screen_find(const Project *project, const char *id)
{
    for (int i = 0; i < project->screen_count; ++i) if (!strcmp(project->screens[i].id, id)) return i;
    return -1;
}

static void screen_id(const Project *project, const char *name, char *out, size_t capacity)
{
    char base[40];
    slug(name, "screen", base, sizeof base);
    snprintf(out, capacity, "%s", base);
    for (int n = 2; project_screen_find(project, out) >= 0 || project_list_find(project->moves, out) >= 0; ++n) snprintf(out, capacity, "%s-%d", base, n);
}

/* What stands on the stage goes back to its screen. */
static bool keep_view(Project *project)
{
    char *text = project_screen_body(project);
    if (!text) return false;
    Screen *screen = &project->screens[project->screen_at];
    if (!kept_is(screen->body, text)) {
        Kept *kept = kept_new(text);
        if (!kept) { free(text); return false; }
        kept_drop(screen->body);
        screen->body = kept;
    }
    free(text);
    return true;
}

bool project_widen(Project *project)
{
    if (project->screen_count) return true;
    memset(&project->screens[0], 0, sizeof project->screens[0]);
    snprintf(project->screens[0].id, sizeof project->screens[0].id, "screen-1");
    snprintf(project->screens[0].name, sizeof project->screens[0].name, "Screen 1");
    project->screen_at = project->opens = 0;
    if (!keep_view(project)) return false;
    project->screen_count = 1;
    return true;
}

/* The file of the second version that has this on its one screen. */
static char *one_screen(const Project *project, const char *name, const char *body)
{
    SjBuffer out = {0};
    sj_puts(&out, "{\"schema\":\"argand.project.v2\",\"name\":");
    sj_put_string(&out, name);
    sj_printf(&out, ",\"viewport\":{\"columns\":%d,\"rows\":%d}", project->columns, project->rows);
    if (strspn(body + 1, " \t\r\n") != strcspn(body + 1, "}")) sj_puts(&out, ",");
    sj_puts(&out, body + 1);
    return sj_take(&out);
}

static bool body_load(const Project *project, const char *body, const char *name, Project *out, char *error, size_t capacity)
{
    memset(out, 0, sizeof *out);
    char *text = one_screen(project, name, body);
    if (!text) { snprintf(error, capacity, "Out of memory."); return false; }
    const bool ok = project_load_one(out, text, PROJECT_SCREEN_RULES, error, capacity);
    free(text);
    return ok;
}

/* What is of the whole project, from one that lets go of it. */
static void take_whole(Project *to, Project *from)
{
    memcpy(to->name, from->name, sizeof to->name);
    to->columns = from->columns;
    to->rows = from->rows;
    memcpy(to->share, from->share, sizeof to->share);
    memcpy(to->share_date, from->share_date, sizeof to->share_date);
    memcpy(to->screens, from->screens, sizeof to->screens);
    to->screen_count = from->screen_count;
    to->screen_at = from->screen_at;
    to->opens = from->opens;
    to->shared = from->shared;
    to->moves = from->moves;
    to->connections = from->connections;
    to->mock = from->mock;
    from->shared = from->moves = from->connections = from->mock = NULL;
    from->screen_count = 0;
}

/* Put on the stage what is kept of a screen; what stands there goes. */
static bool view(Project *project, int index)
{
    char error[200];
    Project next;
    if (!project->screens[index].body || !body_load(project, project->screens[index].body->text, project->name, &next, error, sizeof error)) return false;
    take_whole(&next, project);
    project_view_clear(project);
    *project = next;
    project->screen_at = index;
    return true;
}

bool project_screen_show(Project *project, int index)
{
    if (index < 0 || index >= project->screen_count) return false;
    if (index == project->screen_at) return true;
    return keep_view(project) && view(project, index);
}

bool project_screen_read(const Project *project, int index, Project *out)
{
    char error[200];
    if (!project->screen_count || index == project->screen_at) {
        memset(out, 0, sizeof *out);
        if (!project_copy(out, project)) return false;
        for (int i = 0; i < out->screen_count; ++i) kept_drop(out->screens[i].body);
        out->screen_count = 0;
        free(out->shared); free(out->moves); free(out->connections); free(out->mock);
        out->shared = out->moves = out->connections = out->mock = NULL;
        return true;
    }
    return index >= 0 && index < project->screen_count && body_load(project, project->screens[index].body->text, project->name, out, error, sizeof error);
}

static void screen_insert(Project *project, int at, const Screen *screen)
{
    memmove(&project->screens[at + 1], &project->screens[at], (size_t)(project->screen_count - at) * sizeof *screen);
    project->screens[at] = *screen;
    ++project->screen_count;
    if (project->opens >= at) ++project->opens;
}

bool project_screen_add(Project *project, const char *name, bool copied)
{
    if (!project_widen(project) || project->screen_count >= PROJECT_SCREENS || !keep_view(project)) return false;
    Screen screen = {0};
    screen_id(project, name, screen.id, sizeof screen.id);
    snprintf(screen.name, sizeof screen.name, "%s", name);
    screen.anew = copied && project->screens[project->screen_at].anew;
    if (copied) screen.body = kept_hold(project->screens[project->screen_at].body);
    else {
        /* As a new project is, in the colours of the one in view. */
        Project empty;
        project_init(&empty, project->name, project->columns, project->rows, project->story);
        memcpy(empty.background, project->background, sizeof empty.background);
        char *text = project_screen_body(&empty);
        screen.body = text ? kept_new(text) : NULL;
        free(text);
        project_clear(&empty);
    }
    if (!screen.body) return false;
    const int at = project->screen_at + 1;
    screen_insert(project, at, &screen);
    return view(project, at);
}

/* The moves without those from and to a screen, and the shared data without what a part of it gave. */
static void forget_screen(Project *project, const char *id)
{
    for (int k = project_list_count(project->moves) - 1; k >= 0; --k) {
        char *move = project_list_at(project->moves, k), end[48];
        ArgandJson *j = list_parsed_any(move);
        const bool gone = j && ((list_text(j, 0, "from", end, sizeof end) && !strcmp(end, id)) || (list_text(j, 0, "to", end, sizeof end) && !strcmp(end, id)));
        argand_json_destroy(j);
        free(move);
        if (gone) (void)project_list_put(&project->moves, k, NULL);
    }
    for (int k = project_list_count(project->shared) - 1; k >= 0; --k) {
        char *field = project_list_at(project->shared, k), *from = field ? sj_get(field, "from.screen") : NULL, screen[48];
        if (from && sj_string(from, screen, sizeof screen) && !strcmp(screen, id)) {
            char *without = sj_set(field, "from", NULL);
            if (without) (void)project_list_put(&project->shared, k, without);
            free(without);
        }
        free(from);
        free(field);
    }
}

bool project_screen_remove(Project *project, int index)
{
    if (index < 0 || index >= project->screen_count || project->screen_count < 2) return false;
    if (index == project->screen_at) { if (!project_screen_show(project, index ? index - 1 : 1)) return false; }
    else if (!keep_view(project)) return false;
    forget_screen(project, project->screens[index].id);
    kept_drop(project->screens[index].body);
    --project->screen_count;
    memmove(&project->screens[index], &project->screens[index + 1], (size_t)(project->screen_count - index) * sizeof project->screens[0]);
    memset(&project->screens[project->screen_count], 0, sizeof project->screens[0]);
    if (project->screen_at > index) --project->screen_at;
    if (project->opens > index) --project->opens;
    else if (project->opens == index) project->opens = 0;
    return true;
}

int project_screen_reorder(Project *project, int index, int direction)
{
    const int to = index + direction;
    if (index < 0 || index >= project->screen_count || to < 0 || to >= project->screen_count) return index;
    const Screen moved = project->screens[index];
    project->screens[index] = project->screens[to];
    project->screens[to] = moved;
    int *const places[] = {&project->screen_at, &project->opens};
    for (int k = 0; k < 2; ++k) *places[k] = *places[k] == index ? to : *places[k] == to ? index : *places[k];
    return to;
}

/* Every use of one id as another: the whole JSON text "<before>OLD<after>" as "<before>NEW<after>". */
static char *renamed(const char *text, const char *before, const char *was, const char *now)
{
    char from[128], to[128];
    snprintf(from, sizeof from, "\"%s%s\"", before, was);
    snprintf(to, sizeof to, "\"%s%s\"", before, now);
    SjBuffer out = {0};
    const char *at = text, *next;
    while ((next = strstr(at, from))) {
        sj_put(&out, at, (size_t)(next - at));
        sj_puts(&out, to);
        at = next + strlen(from);
    }
    sj_puts(&out, at);
    return sj_take(&out);
}

int project_screens_bring(Project *project, const Project *other)
{
    Project from = {0};
    if (!project_copy(&from, other)) return 0;
    const bool plain = !from.screen_count;
    if (!project_widen(&from) || !keep_view(&from) || !project_widen(project) || !keep_view(project)) { project_clear(&from); return 0; }
    if (plain) snprintf(from.screens[0].name, sizeof from.screens[0].name, "%s", from.name);
    char ids[PROJECT_SCREENS][48], (*fields)[2][64] = NULL;
    int came = 0;
    /* A shared field whose id is taken here comes under another. */
    const int shared = project_list_count(from.shared);
    fields = calloc((size_t)(shared ? shared : 1), sizeof *fields);
    for (int k = 0; fields && k < shared && project_list_count(project->shared) < PROJECT_SHARED; ++k) {
        char *field = project_list_at(from.shared, k), *id = field ? sj_get(field, "id") : NULL, name[64] = "";
        if (id) (void)sj_string(id, fields[k][0], sizeof fields[k][0]);
        project_list_id(project->shared, fields[k][0], "field", fields[k][1], sizeof fields[k][1]);
        char *quoted = sj_quote(fields[k][1]), *put = field && quoted ? sj_set(field, "id", quoted) : NULL;
        (void)name;
        if (put) (void)project_list_put(&project->shared, project_list_count(project->shared), put);
        free(put); free(quoted); free(id); free(field);
    }
    for (int i = 0; i < from.screen_count; ++i) ids[i][0] = 0;
    for (int i = 0; i < from.screen_count && project->screen_count < PROJECT_SCREENS; ++i) {
        Screen screen = from.screens[i];
        char *text = sj_dup(screen.body->text);
        for (int k = 0; fields && text && k < shared; ++k) {
            if (!strcmp(fields[k][0], fields[k][1]) || !fields[k][0][0]) continue;
            char *once = renamed(text, "/shared/", fields[k][0], fields[k][1]), *twice = once ? renamed(once, "/known/", fields[k][0], fields[k][1]) : NULL;
            free(once); free(text);
            text = twice;
        }
        screen_id(project, screen.name, screen.id, sizeof screen.id);
        screen.body = text ? kept_new(text) : NULL;
        free(text);
        if (!screen.body) break;
        snprintf(ids[i], sizeof ids[i], "%s", screen.id);
        project->screens[project->screen_count++] = screen;
        ++came;
    }
    /* And the moves between them, and what the fields say of parts and of one another. */
    for (int k = 0; k < project_list_count(from.moves) && project_list_count(project->moves) < PROJECT_MOVES; ++k) {
        char *move = project_list_at(from.moves, k), id[64];
        bool whole = move != NULL;
        for (int e = 0; e < 2 && whole; ++e) {
            const char *member = e ? "to" : "from";
            char *end = sj_get(move, member), screen[48] = "";
            if (end) (void)sj_string(end, screen, sizeof screen);
            free(end);
            const int at = project_screen_find(&from, screen);
            if (at < 0) { whole = !e || !strcmp(screen, "back"); if (!e) whole = false; continue; }     /* "any" would be any screen of this project */
            whole = ids[at][0] != 0;
            char *quoted = sj_quote(ids[at]), *next = quoted ? sj_set(move, member, quoted) : NULL;
            free(quoted); free(move);
            move = next;
            whole = whole && move;
        }
        for (int f = 0; fields && whole && f < shared; ++f) {
            char *next = renamed(move, "/shared/", fields[f][0], fields[f][1]);
            free(move);
            move = next;
            whole = move != NULL;
        }
        for (int n = 1; whole; ++n) {
            snprintf(id, sizeof id, "m%d", n);
            if (project_list_find(project->moves, id) < 0 && project_screen_find(project, id) < 0) break;
        }
        char *quoted = whole ? sj_quote(id) : NULL, *put = quoted ? sj_set(move, "id", quoted) : NULL;
        if (put) (void)project_list_put(&project->moves, project_list_count(project->moves), put);
        free(put); free(quoted); free(move);
    }
    for (int k = 0; fields && k < shared; ++k) {
        const int at = project_list_find(project->shared, fields[k][1]);
        char *field = project_list_at(project->shared, at);
        for (int f = 0; field && f < shared; ++f) {
            char *next = renamed(field, "/shared/", fields[f][0], fields[f][1]);
            free(field);
            field = next;
        }
        char *part = field ? sj_get(field, "from.screen") : NULL, screen[48] = "";
        if (part && sj_string(part, screen, sizeof screen)) {
            const int s = project_screen_find(&from, screen);
            char *quoted = s >= 0 && ids[s][0] ? sj_quote(ids[s]) : NULL, *next = sj_set(field, quoted ? "from.screen" : "from", quoted);
            free(quoted); free(field);
            field = next;
        }
        free(part);
        if (field) (void)project_list_put(&project->shared, at, field);
        free(field);
    }
    free(fields);
    project_clear(&from);
    return came;
}

/* The id of a part under the new name of its piece, "" for a part that is gone; false where it belongs to another piece. */
static bool part_renamed(const Project *project, const char *part, const char *was, const char *now, char *out, size_t capacity)
{
    const size_t n = strlen(was);
    if (strncmp(part, was, n) || (part[n] && part[n] != '-')) return false;
    /* The second gauge is no part of the first: "gauge-2" beside "gauge". */
    for (int i = 0; i < project->count; ++i) {
        const char *other = project->pieces[i].id;
        const size_t m = strlen(other);
        if (m > n && !strncmp(part, other, m) && (!part[m] || part[m] == '-')) return false;
    }
    snprintf(out, capacity, "%s%s", now ? now : "", now ? part + n : "");
    return true;
}

int project_piece_renamed(Project *project, const char *was, const char *now)
{
    if (!project->screen_count) return 0;
    const char *screen = project->screens[project->screen_at].id;
    char end[48], part[64], to[112];
    int uses = 0;
    for (int k = 0; k < project_list_count(project->moves); ++k) {
        char *move = project_list_at(project->moves, k);
        ArgandJson *j = list_parsed_any(move);
        /* A move starts by a part of the screen it leaves, and its way back by one of the screen it went to. */
        for (int back = 0; j && back < 2; ++back) {
            if (!list_text(j, 0, back ? "to" : "from", end, sizeof end) || strcmp(end, screen)) continue;
            const uint32_t way = back ? argand_json_field(j, 0, "back") : 0;
            const uint32_t starts = way == ARGAND_JSON_NONE ? way : argand_json_field(j, way, "starts");
            if (starts == ARGAND_JSON_NONE) continue;
            SjBuffer list = {0};
            int found = 0;
            bool comma = false;
            sj_puts(&list, "[");
            for (uint32_t s = argand_json_first(j, starts); s != ARGAND_JSON_NONE; s = argand_json_after(j, starts, s)) {
                const ArgandByteView span = argand_json_span(j, s);
                SjBuffer copy = {0};
                sj_put(&copy, span.data, span.count);
                char *start = sj_take(&copy);
                if (list_text(j, s, "part", part, sizeof part) && part_renamed(project, part, was, now, to, sizeof to)) {
                    char *quoted = now ? sj_quote(to) : NULL, *next = quoted && start ? sj_set(start, "part", quoted) : NULL;
                    free(quoted);
                    free(start);
                    start = next;
                    ++found;
                }
                if (start && comma) sj_puts(&list, ",");
                if (start) { sj_puts(&list, start); comma = true; }
                free(start);
            }
            sj_puts(&list, "]");
            char *text = sj_take(&list), *put = text && found ? sj_set(move, back ? "back.starts" : "starts", text) : NULL;
            if (put) { free(move); move = put; uses += found; }
            free(text);
        }
        argand_json_destroy(j);
        if (move) (void)project_list_put(&project->moves, k, move);
        free(move);
    }
    for (int k = 0; k < project_list_count(project->shared); ++k) {
        char *field = project_list_at(project->shared, k), *place = field ? sj_get(field, "from.screen") : NULL, *held = field ? sj_get(field, "from.part") : NULL;
        if (place && held && sj_string(place, end, sizeof end) && !strcmp(end, screen) && sj_string(held, part, sizeof part) && part_renamed(project, part, was, now, to, sizeof to)) {
            char *quoted = now ? sj_quote(to) : NULL, *put = sj_set(field, now ? "from.part" : "from", quoted);
            if (put) { (void)project_list_put(&project->shared, k, put); ++uses; }
            free(put);
            free(quoted);
        }
        free(place); free(held); free(field);
    }
    return uses;
}

/* ---- the document of the player ---- */

/* The members of an object that are named, as they are. */
void list_members_put(SjBuffer *out, const ArgandJson *j, uint32_t at, const char *names)
{
    bool comma = false;
    sj_puts(out, "{");
    char name[32];
    while (sscanf(names, "%31s", name) == 1) {
        names = strstr(names, name) + strlen(name);
        const uint32_t member = argand_json_field(j, at, name);
        if (member == ARGAND_JSON_NONE) continue;
        if (comma) sj_puts(out, ",");
        comma = true;
        const ArgandByteView span = argand_json_span(j, member);
        sj_printf(out, "\"%s\":", name);
        sj_put(out, span.data, span.count);
    }
    sj_puts(out, "}");
}

void list_put(SjBuffer *out, const char *list, const char *names)
{
    ArgandJson *j = list_parsed(list);
    bool comma = false;
    sj_puts(out, "[");
    for (uint32_t i = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE; i = argand_json_after(j, 0, i)) {
        if (comma) sj_puts(out, ",");
        comma = true;
        list_members_put(out, j, i, names);
    }
    argand_json_destroy(j);
    sj_puts(out, "]");
}

enum { TRIGGERS_FROM = 1000 };     /* the rules of moves and shared data, after any that the pieces have */
typedef struct Rules { SjBuffer out; int next; bool comma; char seen[1024]; } Rules;

static void rule_head(Rules *rules)
{
    if (rules->comma) sj_puts(&rules->out, ",");
    rules->comma = true;
    sj_printf(&rules->out, "{\"op\":\"trigger\",\"id\":%d", TRIGGERS_FROM + rules->next++);
}

void list_member_put(SjBuffer *out, const ArgandJson *j, uint32_t at)
{
    const ArgandByteView span = argand_json_span(j, at);
    sj_put(out, span.data, span.count);
}

/* What starts a move, as rules that ask for it. go: the move's id, or "back". */
static void starts_put(Rules *rules, const ArgandJson *j, uint32_t starts, uint32_t when, const char *go, const char *timer, bool back)
{
    int n = 0;
    for (uint32_t s = starts == ARGAND_JSON_NONE ? starts : argand_json_first(j, starts); s != ARGAND_JSON_NONE; s = argand_json_after(j, starts, s), ++n) {
        char kind[16], part[64], word[96], event[192] = "", id[80];
        list_text(j, s, "kind", kind, sizeof kind);
        double us = 0;
        const uint32_t span = argand_json_field(j, s, "us");
        if (span != ARGAND_JSON_NONE) (void)list_number(j, span, &us);
        const bool waits = !strcmp(kind, "after"), idle = !strcmp(kind, "idle"), holds = !strcmp(kind, "when");
        if (!strcmp(kind, "key") && list_text(j, s, "key", word, sizeof word)) snprintf(event, sizeof event, "/key/%s", word);
        else if (!strcmp(kind, "used") && list_text(j, s, "part", part, sizeof part))
            snprintf(event, sizeof event, "/element/%s/%s", part, list_text(j, s, "event", word, sizeof word) ? word : "activated");
        else if (!strcmp(kind, "clicked") && list_text(j, s, "part", part, sizeof part)) snprintf(event, sizeof event, "/element/%s/clicked", part);
        else if (!strcmp(kind, "says") && list_text(j, s, "name", word, sizeof word)) snprintf(event, sizeof event, "/app/%s", word);
        else if (!strcmp(kind, "webhook") && list_text(j, s, "name", word, sizeof word)) snprintf(event, sizeof event, "/webhook/%s", word);
        else if ((!strcmp(kind, "arrived") || !strcmp(kind, "failed")) && list_text(j, s, "source", word, sizeof word)) snprintf(event, sizeof event, "/data/%s/%s", word, kind);
        else if (waits || idle) {
            snprintf(id, sizeof id, "go-%s-%d", timer, n + 1);
            snprintf(event, sizeof event, "/timer/%s", id);
        }
        if (!event[0] && !holds) continue;
        /* Two ways lead back from here by the same key: one of them is enough. */
        if (back) {
            char line[200];
            snprintf(line, sizeof line, "\n%s\n", event);
            if (event[0] && strstr(rules->seen, line)) continue;
            if (event[0] && strlen(rules->seen) + strlen(line) < sizeof rules->seen) strcat(rules->seen, line);
        }
        if (waits || idle) {
            /* From when the screen comes, each time anew; what is for any screen begins with the program. */
            SjBuffer set = {0};
            sj_puts(&set, "{\"op\":\"timer\",\"id\":");
            sj_put_string(&set, id);
            sj_printf(&set, ",\"afterUs\":%.0f%s}", us, idle ? ",\"restart\":\"input\"" : "");
            char *command = sj_take(&set);
            if (command && back == false && !strcmp(timer, go) && rules->seen[0] == '*') {
                if (rules->comma) sj_puts(&rules->out, ",");
                rules->comma = true;
                sj_puts(&rules->out, command);
            } else if (command) {
                rule_head(rules);
                sj_printf(&rules->out, ",\"event\":\"/project/arrived\",\"whenExpression\":true,\"commands\":[%s]}", command);
            }
            free(command);
        }
        rule_head(rules);
        if (event[0]) { sj_puts(&rules->out, ",\"event\":"); sj_put_string(&rules->out, event); }
        const uint32_t typing = argand_json_field(j, s, "whileTyping"), is = argand_json_field(j, s, "is");
        if (typing != ARGAND_JSON_NONE && argand_json_token(j, typing)->type == ARGAND_JSON_TRUE) sj_puts(&rules->out, ",\"whileTyping\":true");
        sj_puts(&rules->out, ",\"whenExpression\":");
        if (holds && is != ARGAND_JSON_NONE && when != ARGAND_JSON_NONE) {
            sj_puts(&rules->out, "{\"and\":[");
            list_member_put(&rules->out, j, is);
            sj_puts(&rules->out, ",");
            list_member_put(&rules->out, j, when);
            sj_puts(&rules->out, "]}");
        } else if (holds && is != ARGAND_JSON_NONE) list_member_put(&rules->out, j, is);
        else if (when != ARGAND_JSON_NONE) list_member_put(&rules->out, j, when);
        else sj_puts(&rules->out, "true");
        if (holds && us > 0) { char ms[32]; sj_number_text(us / 1000, ms, sizeof ms); sj_printf(&rules->out, ",\"debounceMs\":%s", ms); }
        sj_puts(&rules->out, ",\"commands\":[{\"op\":\"emit-intent\",\"event\":\"/project/go\",\"payload\":");
        sj_put_string(&rules->out, go);
        sj_puts(&rules->out, "}]}");
    }
}

/* The rules of a screen, or of any screen (NULL), that the moves and the shared data ask for: a list without brackets. */
static char *rules_of(const Project *project, const char *screen)
{
    Rules rules = {0};
    if (!screen) rules.seen[0] = '*';
    ArgandJson *moves = list_parsed(project->moves), *shared = screen ? list_parsed(project->shared) : NULL;
    char id[64], end[48];
    for (uint32_t m = moves ? argand_json_first(moves, 0) : ARGAND_JSON_NONE; m != ARGAND_JSON_NONE; m = argand_json_after(moves, 0, m)) {
        list_text(moves, m, "id", id, sizeof id);
        list_text(moves, m, "from", end, sizeof end);
        if (!strcmp(end, screen ? screen : "any")) starts_put(&rules, moves, argand_json_field(moves, m, "starts"), argand_json_field(moves, m, "when"), id, id, false);
    }
    for (uint32_t m = screen && moves ? argand_json_first(moves, 0) : ARGAND_JSON_NONE; m != ARGAND_JSON_NONE; m = argand_json_after(moves, 0, m)) {
        char timer[72];
        list_text(moves, m, "id", id, sizeof id);
        snprintf(timer, sizeof timer, "%s-back", id);
        const uint32_t back = argand_json_field(moves, m, "back");
        if (back == ARGAND_JSON_NONE || argand_json_token(moves, back)->type != ARGAND_JSON_OBJECT || !list_text(moves, m, "to", end, sizeof end) || strcmp(end, screen)) continue;
        starts_put(&rules, moves, argand_json_field(moves, back, "starts"), ARGAND_JSON_NONE, "back", timer, true);
    }
    for (uint32_t f = shared ? argand_json_first(shared, 0) : ARGAND_JSON_NONE; f != ARGAND_JSON_NONE; f = argand_json_after(shared, 0, f)) {
        char part[64], event[40], take[16], path[80];
        const uint32_t from = argand_json_field(shared, f, "from");
        if (from == ARGAND_JSON_NONE || !list_text(shared, from, "screen", end, sizeof end) || strcmp(end, screen)) continue;
        list_text(shared, f, "id", id, sizeof id);
        list_text(shared, from, "part", part, sizeof part);
        list_text(shared, from, "event", event, sizeof event);
        list_text(shared, from, "take", take, sizeof take);
        snprintf(path, sizeof path, "/shared/%s", id);
        rule_head(&rules);
        SjBuffer *out = &rules.out;
        char full[140];
        snprintf(full, sizeof full, "/element/%s/%s", part, event);
        sj_puts(out, ",\"event\":"); sj_put_string(out, full);
        sj_puts(out, ",\"whenExpression\":true,\"commands\":[{\"op\":\"set\",\"path\":"); sj_put_string(out, path);
        sj_printf(out, ",\"expression\":%s}]}", !strcmp(take, "text") ? "{\"intentPath\":\"/text\"}" : !strcmp(take, "yes-no") ? "{\"greaterThan\":[{\"intentField\":\"value\"},0]}" : "{\"intentField\":\"value\"}");
    }
    argand_json_destroy(moves);
    argand_json_destroy(shared);
    char *text = sj_take(&rules.out);
    return text;
}

/* bare: the screens without what is on them, to see whether the rest holds together. */
static char *document(const Project *project, bool bare)
{
    SjBuffer out = {0};
    sj_printf(&out, "{\"schema\":\"argand.screens.v1\",\"size\":{\"columns\":%d,\"rows\":%d},\"screens\":[", project->columns, project->rows);
    const int screens = project->screen_count ? project->screen_count : 1;
    bool ok = true;
    for (int i = 0; i < screens && ok; ++i) {
        const Screen *screen = &project->screens[i];
        const char *id = project->screen_count ? screen->id : "screen-1";
        sj_puts(&out, i ? ",{\"id\":" : "{\"id\":");
        sj_put_string(&out, id);
        if (project->screen_count && screen->anew) sj_puts(&out, ",\"onReturn\":\"from-the-start\"");
        sj_puts(&out, ",\"commands\":");
        char *steps = NULL, *live = NULL, *tables = NULL;
        if (!bare) {
            Project one;
            ok = project_screen_read(project, i, &one);
            if (ok) { steps = tables_split(project_steps(&one), project->shared, &tables); live = project_feeds(&one); project_clear(&one); }
            ok = ok && steps && live;
        }
        char *rules = rules_of(project, id);
        size_t n = steps ? strlen(steps) : 0;
        if (n && steps[n - 1] == ']') sj_put(&out, steps, n - 1);
        else sj_puts(&out, "[");
        if (rules && rules[0]) { if (n > 2) sj_puts(&out, ","); sj_puts(&out, rules); }
        sj_puts(&out, "]");
        if (live && strcmp(live, "[]")) { sj_puts(&out, ",\"live\":"); sj_puts(&out, live); }
        if (tables) { sj_puts(&out, ",\"tables\":"); list_put(&out, tables, "table part field column as"); }
        sj_puts(&out, "}");
        free(tables);
        free(rules);
        free(steps);
        free(live);
    }
    sj_puts(&out, "]");
    if (project->screen_count) { sj_puts(&out, ",\"opens\":"); sj_put_string(&out, project->screens[project->opens].id); }
    if (project->shared) { sj_puts(&out, ",\"shared\":"); list_put(&out, project->shared, "id kind by first low high longest decimals unit choices columns is beyond"); }
    if (project->moves) {
        sj_puts(&out, ",\"moves\":[");
        ArgandJson *j = list_parsed(project->moves);
        bool comma = false;
        for (uint32_t m = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; m != ARGAND_JSON_NONE; m = argand_json_after(j, 0, m)) {
            if (comma) sj_puts(&out, ",");
            comma = true;
            SjBuffer one = {0};
            list_members_put(&one, j, m, "id from to transition onReturn");
            char *text = sj_take(&one);
            const uint32_t back = argand_json_field(j, m, "back"), look = back == ARGAND_JSON_NONE ? back : argand_json_field(j, back, "transition");
            if (text && look != ARGAND_JSON_NONE) {
                text[strlen(text) - 1] = 0;
                sj_puts(&out, text);
                sj_puts(&out, ",\"back\":{\"transition\":");
                list_member_put(&out, j, look);
                sj_puts(&out, "}}");
            } else sj_puts(&out, text ? text : "null");
            free(text);
        }
        argand_json_destroy(j);
        sj_puts(&out, "]");
        char *rules = rules_of(project, NULL);
        if (rules && rules[0]) sj_printf(&out, ",\"rules\":[%s]", rules);
        free(rules);
    }
    connections_put(&out, project);
    mock_put(&out, project);
    sj_puts(&out, "}");
    char *text = sj_take(&out);
    if (!ok) { free(text); return NULL; }
    return text;
}

char *project_screens_document(const Project *project) { return document(project, false); }
char *project_data_document(const Project *project) { return document(project, true); }

char *project_shared_defines(const Project *project)
{
    ArgandJson *j = list_parsed(project->shared);
    SjBuffer out = {0};
    bool comma = false;
    sj_puts(&out, "[");
    for (uint32_t f = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; f != ARGAND_JSON_NONE; f = argand_json_after(j, 0, f)) {
        char id[64], kind[16], by[16], path[80];
        list_text(j, f, "id", id, sizeof id);
        list_text(j, f, "kind", kind, sizeof kind);
        list_text(j, f, "by", by, sizeof by);
        const uint32_t first = argand_json_field(j, f, "first"), low = argand_json_field(j, f, "low"), choices = argand_json_field(j, f, "choices"), is = argand_json_field(j, f, "is");
        if (!strcmp(kind, "table")) continue;       /* it goes to the part that shows it */
        if (comma) sj_puts(&out, ",");
        comma = true;
        snprintf(path, sizeof path, "/shared/%s", id);
        sj_puts(&out, "{\"op\":\"define\",\"path\":"); sj_put_string(&out, path); sj_puts(&out, ",\"value\":");
        if (is != ARGAND_JSON_NONE && !strcmp(kind, "yes-no")) sj_puts(&out, "false");
        else if (first != ARGAND_JSON_NONE) list_member_put(&out, j, first);
        else if (!strcmp(kind, "number")) { double least = 0; if (low != ARGAND_JSON_NONE) (void)list_number(j, low, &least); if (least > 0) list_member_put(&out, j, low); else sj_puts(&out, "0"); }
        else if (!strcmp(kind, "yes-no")) sj_puts(&out, "false");
        else if (!strcmp(kind, "one-of") && choices != ARGAND_JSON_NONE && argand_json_first(j, choices) != ARGAND_JSON_NONE) list_member_put(&out, j, argand_json_first(j, choices));
        else if (!strcmp(kind, "numbers")) sj_puts(&out, "[]");
        else sj_puts(&out, "\"\"");
        sj_puts(&out, "}");
        snprintf(path, sizeof path, "/known/%s", id);
        sj_puts(&out, ",{\"op\":\"define\",\"path\":"); sj_put_string(&out, path); sj_puts(&out, ",\"value\":true}");
    }
    argand_json_destroy(j);
    j = list_parsed(project->connections);
    for (uint32_t c = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(j, 0, c)) {
        static const struct { const char *part, *value; } parts[] = {{"state", "\"waiting\""}, {"age", "0"}, {"why", "\"nothing has come yet\""}};
        char id[64], path[96];
        list_text(j, c, "id", id, sizeof id);
        for (int k = 0; k < 3; ++k) {
            snprintf(path, sizeof path, "/source/%s/%s", id, parts[k].part);
            sj_printf(&out, "%s{\"op\":\"define\",\"path\":", comma ? "," : "");
            sj_put_string(&out, path);
            sj_printf(&out, ",\"value\":%s}", parts[k].value);
            comma = true;
        }
    }
    argand_json_destroy(j);
    sj_puts(&out, "]");
    return sj_take(&out);
}

/* ---- what the lists may hold ---- */

bool list_members_ok(const ArgandJson *j, uint32_t at, const char *names, const char *where, char *why, size_t capacity)
{
    if (at == ARGAND_JSON_NONE || argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) { snprintf(why, capacity, "%s is not an object", where); return false; }
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char name[48], spaced[52], list[400];
        if (argand_json_string(j, key, name, sizeof name, NULL) != ARGAND_RESULT_OK || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != strlen(name)) snprintf(name, sizeof name, "a name of other letters");
        snprintf(spaced, sizeof spaced, " %s ", name);
        snprintf(list, sizeof list, " %s ", names);
        if (!strstr(list, spaced)) { snprintf(why, capacity, "%s has a member this Argand Stage does not know: %s", where, name); return false; }
    }
    return true;
}

bool list_word_in(const char *word, const char *words)
{
    char spaced[64], list[200];
    snprintf(spaced, sizeof spaced, " %s ", word);
    snprintf(list, sizeof list, " %s ", words);
    return word[0] && !strchr(word, ' ') && strstr(list, spaced);
}

static bool starts_ok(const ArgandJson *j, uint32_t starts, bool any, const char *where, char *why, size_t capacity)
{
    if (starts == ARGAND_JSON_NONE) return true;
    if (argand_json_token(j, starts)->type != ARGAND_JSON_ARRAY || argand_json_token(j, starts)->count > PROJECT_STARTS) {
        snprintf(why, capacity, "%s: what starts it is not a list of up to %d", where, PROJECT_STARTS);
        return false;
    }
    for (uint32_t s = argand_json_first(j, starts); s != ARGAND_JSON_NONE; s = argand_json_after(j, starts, s)) {
        char kind[16] = "", word[96];
        if (argand_json_token(j, s)->type == ARGAND_JSON_OBJECT) list_text(j, s, "kind", kind, sizeof kind);
        static const struct { const char *kind, *members, *needs; bool part; } kinds[] = {
            {"key", "kind key whileTyping", "key", false}, {"used", "kind part event", "part", true}, {"clicked", "kind part", "part", true},
            {"when", "kind is us", "is", false}, {"after", "kind us", "us", false}, {"idle", "kind us", "us", false}, {"says", "kind name", "name", false},
            {"arrived", "kind source", "source", false}, {"failed", "kind source", "source", false}, {"webhook", "kind name", "name", false}};
        size_t k = 0;
        while (k < sizeof kinds / sizeof *kinds && strcmp(kinds[k].kind, kind)) ++k;
        if (k == sizeof kinds / sizeof *kinds) { snprintf(why, capacity, "%s: one of the ways to start it is none this Argand Stage knows", where); return false; }
        char what[120];
        snprintf(what, sizeof what, "%s: what starts it", where);
        if (!list_members_ok(j, s, kinds[k].members, what, why, capacity)) return false;
        const uint32_t needs = argand_json_field(j, s, kinds[k].needs);
        if (needs == ARGAND_JSON_NONE) { snprintf(why, capacity, "%s: a start by %s does not say its %s", where, kind, kinds[k].needs); return false; }
        if (any && kinds[k].part) { snprintf(why, capacity, "%s: it leaves from any screen, and a part is on one", where); return false; }
        if (!strcmp(kinds[k].needs, "us") || !strcmp(kind, "when")) {
            double us = 1;
            const uint32_t span = argand_json_field(j, s, "us");
            if (span != ARGAND_JSON_NONE && (!list_number(j, span, &us) || us < 1 || us > 86400e6)) { snprintf(why, capacity, "%s: a time of a start is not between a microsecond and a day", where); return false; }
        } else {
            char id[64];
            if (!list_text(j, s, kinds[k].needs, word, sizeof word) || !word[0]) { snprintf(why, capacity, "%s: the %s of a start is not a text", where, kinds[k].needs); return false; }
            if (strcmp(kind, "key") && strcmp(kind, "says") && !project_id_valid(word, sizeof id)) { snprintf(why, capacity, "%s: the %s of a start is no id", where, kinds[k].needs); return false; }
            const uint32_t event = argand_json_field(j, s, "event");
            if (event != ARGAND_JSON_NONE && (!list_text(j, s, "event", word, sizeof word) || strspn(word, "abcdefghijklmnopqrstuvwxyz-") != strlen(word) || !word[0])) {
                snprintf(why, capacity, "%s: what the part does is no event", where);
                return false;
            }
        }
    }
    return true;
}

bool project_lists_check(const Project *project, char *why, size_t capacity)
{
    char where[96], name[64], id[64];
    bool ok = true;
    ArgandJson *shared = project->shared ? list_parsed(project->shared) : NULL, *moves = project->moves ? list_parsed(project->moves) : NULL;
    if ((project->shared && !shared) || (project->moves && !moves)) { snprintf(why, capacity, "its shared data or its moves are not a list"); ok = false; }
    if (ok) ok = connections_check(project->connections, why, capacity) && mock_check(project, why, capacity);
    int n = 0;
    for (uint32_t f = ok && shared ? argand_json_first(shared, 0) : ARGAND_JSON_NONE; ok && f != ARGAND_JSON_NONE; f = argand_json_after(shared, 0, f)) {
        snprintf(where, sizeof where, "shared field %d", ++n);
        ok = list_members_ok(shared, f, "id name kind by first low high longest decimals unit choices columns is beyond missing from mock", where, why, capacity);
        if (ok && (argand_json_field(shared, f, "name") != ARGAND_JSON_NONE) && (!list_text(shared, f, "name", name, sizeof name) || !project_name_valid(name, why, capacity))) {
            snprintf(why, capacity, "%s has no name that can be shown", where);
            ok = false;
        }
        const uint32_t from = ok ? argand_json_field(shared, f, "from") : ARGAND_JSON_NONE;
        if (from == ARGAND_JSON_NONE) continue;
        char screen[48], part[64], event[40], take[16], by[16];
        ok = list_members_ok(shared, from, "screen part event take", where, why, capacity);
        if (ok && (!list_text(shared, from, "screen", screen, sizeof screen) || (project->screen_count ? project_screen_find(project, screen) < 0 : strcmp(screen, "screen-1") != 0))) { snprintf(why, capacity, "%s comes from a screen that is not there", where); ok = false; }
        if (ok && (!list_text(shared, from, "part", part, sizeof part) || !project_id_valid(part, sizeof part) || !list_text(shared, from, "event", event, sizeof event) ||
                   strspn(event, "abcdefghijklmnopqrstuvwxyz-") != strlen(event) || !event[0] || !list_text(shared, from, "take", take, sizeof take) || !list_word_in(take, "text value yes-no") ||
                   !list_text(shared, f, "by", by, sizeof by) || strcmp(by, "screens"))) { snprintf(why, capacity, "%s does not say which part of the screen sets it, and with what", where); ok = false; }
    }
    n = 0;
    for (uint32_t m = ok && moves ? argand_json_first(moves, 0) : ARGAND_JSON_NONE; ok && m != ARGAND_JSON_NONE; m = argand_json_after(moves, 0, m)) {
        char from[48];
        list_text(moves, m, "id", id, sizeof id);
        snprintf(where, sizeof where, "move %d", ++n);
        ok = list_members_ok(moves, m, "id from to starts when transition back onReturn", where, why, capacity);
        if (ok) list_text(moves, m, "from", from, sizeof from);
        if (ok) ok = starts_ok(moves, argand_json_field(moves, m, "starts"), !strcmp(from, "any"), where, why, capacity);
        const uint32_t back = ok ? argand_json_field(moves, m, "back") : ARGAND_JSON_NONE;
        if (back == ARGAND_JSON_NONE || argand_json_token(moves, back)->type == ARGAND_JSON_NULL) continue;
        snprintf(where, sizeof where, "the way back of move %d", n);
        ok = list_members_ok(moves, back, "starts transition", where, why, capacity) && starts_ok(moves, argand_json_field(moves, back, "starts"), false, where, why, capacity);
    }
    argand_json_destroy(shared);
    argand_json_destroy(moves);
    if (!ok || (!project->shared && !project->moves && !project->connections && !project->mock)) return ok;
    /* The rest the player knows best: ends, limits, transitions, conditions, what follows from what. */
    char *text = document(project, true), error[300] = "";
    ArgandSceneProject *player = NULL;
    const ArgandResult r = text ? argand_scene_project_create(NULL, (ArgandByteView){text, strlen(text)}, NULL, &player, error, sizeof error) : ARGAND_RESULT_ALLOCATION_FAILED;
    argand_scene_project_destroy(player);
    free(text);
    if (r) snprintf(why, capacity, "%s", error[0] ? error : "Out of memory.");
    return !r;
}

/* ---- the file of the third version ---- */

/* All but what is on the screens; bodies: with that too. */
static char *save(const Project *project, bool bodies)
{
    SjBuffer out = {0};
    sj_puts(&out, "{\"schema\":\"argand.project.v3\",\"needs\":[\"screens\"],\"name\":");
    sj_put_string(&out, project->name);
    sj_printf(&out, ",\"viewport\":{\"columns\":%d,\"rows\":%d}", project->columns, project->rows);
    if (project->share[0]) {
        sj_puts(&out, ",\"gallery\":{\"share\":");
        sj_put_string(&out, project->share);
        sj_puts(&out, ",\"answered\":");
        sj_put_string(&out, project->share_date);
        sj_puts(&out, "}");
    }
    sj_puts(&out, ",\"opens\":");
    sj_put_string(&out, project->screen_count ? project->screens[project->opens].id : "screen-1");
    sj_puts(&out, ",\"screens\":[");
    for (int i = 0; i < (project->screen_count ? project->screen_count : 1); ++i) {
        const Screen *screen = &project->screens[i];
        sj_puts(&out, i ? ",{\"id\":" : "{\"id\":");
        sj_put_string(&out, project->screen_count ? screen->id : "screen-1");
        sj_puts(&out, ",\"name\":");
        sj_put_string(&out, project->screen_count ? screen->name : "Screen 1");
        if (project->screen_count && screen->anew) sj_puts(&out, ",\"onReturn\":\"from-the-start\"");
        if (bodies) {
            char *view = !project->screen_count || i == project->screen_at ? project_screen_body(project) : NULL;
            const char *body = view ? view : screen->body ? screen->body->text : "{\"elements\":[]}";
            sj_puts(&out, ",");
            sj_puts(&out, body + 1);
            free(view);
        } else sj_puts(&out, "}");
    }
    sj_puts(&out, "]");
    if (project->shared) sj_printf(&out, ",\"shared\":%s", project->shared);
    if (project->moves) sj_printf(&out, ",\"moves\":%s", project->moves);
    if (project->connections) sj_printf(&out, ",\"connections\":%s", project->connections);
    if (project->mock) sj_printf(&out, ",\"mock\":%s", project->mock);
    sj_puts(&out, "}");
    return sj_take(&out);
}

char *project_save_wide(const Project *project) { return save(project, true); }

static bool pieces_ok(const ArgandJson *j, uint32_t elements, const char *where, char *why, size_t capacity)
{
    if (elements == ARGAND_JSON_NONE || argand_json_token(j, elements)->type != ARGAND_JSON_ARRAY) return true;       /* told by the reader of a screen */
    char what[120];
    int n = 0;
    for (uint32_t e = argand_json_first(j, elements); e != ARGAND_JSON_NONE; e = argand_json_after(j, elements, e)) {
        snprintf(what, sizeof what, "%s: piece %d", where, ++n);
        if (!list_members_ok(j, e, "id op name x y width height fields activation motion parts data placed", what, why, capacity)) return false;
    }
    return true;
}

/* What is on a screen: its members without the ones that are not of a file of one screen. */
static char *body_of(const ArgandJson *j, uint32_t at)
{
    SjBuffer out = {0};
    sj_puts(&out, "{");
    bool comma = false;
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        if (argand_json_string_equal(j, key, "id") || argand_json_string_equal(j, key, "name") || argand_json_string_equal(j, key, "onReturn")) continue;
        if (comma) sj_puts(&out, ",");
        comma = true;
        const ArgandByteView label = argand_json_span(j, key), value = argand_json_span(j, key + 1);
        sj_put(&out, label.data, label.count);
        sj_puts(&out, ":");
        sj_put(&out, value.data, value.count);
    }
    sj_puts(&out, "}");
    return sj_take(&out);
}

static bool screen_load(const ArgandJson *j, uint32_t at, Project *loaded, const char *where, char *why, size_t capacity)
{
    Screen screen = {0};
    char word[24];
    if (!list_members_ok(j, at, "id name onReturn background timeUs seed story seconds secondsChosen commands note glyphs colors feed sources script elements timeline", where, why, capacity)) return false;
    if (!list_text(j, at, "id", screen.id, sizeof screen.id) || !project_id_valid(screen.id, sizeof screen.id) || !strcmp(screen.id, "any") || !strcmp(screen.id, "back")) { snprintf(why, capacity, "%s has no id", where); return false; }
    if (project_screen_find(loaded, screen.id) >= 0) { snprintf(why, capacity, "%s has the id of another, %s", where, screen.id); return false; }
    if (argand_json_field(j, at, "name") == ARGAND_JSON_NONE) snprintf(screen.name, sizeof screen.name, "%s", screen.id);
    else if (!list_text(j, at, "name", screen.name, sizeof screen.name) || !project_name_valid(screen.name, why, capacity)) { snprintf(why, capacity, "%s has no name that can be shown", where); return false; }
    if (argand_json_field(j, at, "onReturn") != ARGAND_JSON_NONE) {
        if (!list_text(j, at, "onReturn", word, sizeof word) || !list_word_in(word, "as-left from-the-start")) { snprintf(why, capacity, "%s: on return it is neither as-left nor from-the-start", where); return false; }
        screen.anew = !strcmp(word, "from-the-start");
    }
    if (!pieces_ok(j, argand_json_field(j, at, "elements"), where, why, capacity)) return false;
    /* Read as a file of its own, and kept as this Argand Stage writes it. */
    char *text = body_of(j, at), reason[240] = "Out of memory.";
    Project one;
    const bool ok = text && body_load(loaded, text, loaded->name, &one, reason, sizeof reason);
    free(text);
    text = ok ? project_screen_body(&one) : NULL;
    if (ok) project_clear(&one);
    screen.body = text ? kept_new(text) : NULL;
    free(text);
    if (!screen.body) { snprintf(why, capacity, "screen %s: %s", screen.id, reason); return false; }
    loaded->screens[loaded->screen_count++] = screen;
    return true;
}

static bool wide_members(const ArgandJson *j, Project *loaded, char *why, size_t capacity)
{
    char word[64];
    const uint32_t needs = argand_json_field(j, 0, "needs"), screens = argand_json_field(j, 0, "screens"), name = argand_json_field(j, 0, "name"),
                   viewport = argand_json_field(j, 0, "viewport"), gallery = argand_json_field(j, 0, "gallery");
    /* First what it needs: with one of these unknown the rest cannot be judged. */
    if (needs != ARGAND_JSON_NONE && argand_json_token(j, needs)->type != ARGAND_JSON_ARRAY) { snprintf(why, capacity, "what it needs is not a list"); return false; }
    for (uint32_t n = needs == ARGAND_JSON_NONE ? needs : argand_json_first(j, needs); n != ARGAND_JSON_NONE; n = argand_json_after(j, needs, n)) {
        if (argand_json_token(j, n)->type != ARGAND_JSON_STRING || argand_json_string(j, n, word, sizeof word, NULL) != ARGAND_RESULT_OK || !project_id_valid(word, sizeof word)) snprintf(word, sizeof word, "something it does not name");
        if (strcmp(word, "screens")) { snprintf(why, capacity, "it needs %s, which this Argand Stage does not know", word); return false; }
    }
    if (!list_members_ok(j, 0, "schema needs name viewport gallery opens screens shared moves connections mock", "it", why, capacity)) return false;
    if (name != ARGAND_JSON_NONE && (argand_json_token(j, name)->type != ARGAND_JSON_STRING || argand_json_string(j, name, loaded->name, sizeof loaded->name, NULL) != ARGAND_RESULT_OK)) {
        snprintf(why, capacity, "its name is not text of up to %d bytes", (int)sizeof loaded->name - 1);
        return false;
    }
    if (!project_name_valid(loaded->name, why, capacity)) return false;
    if (viewport != ARGAND_JSON_NONE) {
        double columns = loaded->columns, rows = loaded->rows;
        const uint32_t c = argand_json_field(j, viewport, "columns"), r = argand_json_field(j, viewport, "rows");
        if (!list_members_ok(j, viewport, "columns rows", "its size", why, capacity)) return false;
        if ((c != ARGAND_JSON_NONE && !list_number(j, c, &columns)) || (r != ARGAND_JSON_NONE && !list_number(j, r, &rows))) { snprintf(why, capacity, "its size is not two numbers"); return false; }
        if (!project_size_valid(columns, rows, why, capacity)) return false;
        loaded->columns = (int)columns;
        loaded->rows = (int)rows;
    }
    if (gallery != ARGAND_JSON_NONE) {
        if (!list_members_ok(j, gallery, "share answered", "its Gallery answer", why, capacity)) return false;
        list_text(j, gallery, "share", loaded->share, sizeof loaded->share);
        list_text(j, gallery, "answered", loaded->share_date, sizeof loaded->share_date);
        if (strspn(loaded->share_date, "0123456789-") != strlen(loaded->share_date) || (loaded->share[0] && !list_word_in(loaded->share, "yes no later"))) { snprintf(why, capacity, "its Gallery answer is not yes, no or later with a date"); return false; }
    }
    if (screens == ARGAND_JSON_NONE || argand_json_token(j, screens)->type != ARGAND_JSON_ARRAY || !argand_json_token(j, screens)->count) { snprintf(why, capacity, "it has no list of screens"); return false; }
    if (argand_json_token(j, screens)->count > PROJECT_SCREENS) { snprintf(why, capacity, "it has %d screens; a project has at most %d", (int)argand_json_token(j, screens)->count, PROJECT_SCREENS); return false; }
    int n = 0;
    for (uint32_t s = argand_json_first(j, screens); s != ARGAND_JSON_NONE; s = argand_json_after(j, screens, s)) {
        char where[32];
        snprintf(where, sizeof where, "screen %d", ++n);
        if (!screen_load(j, s, loaded, where, why, capacity)) return false;
    }
    if (argand_json_field(j, 0, "opens") != ARGAND_JSON_NONE) {
        if (!list_text(j, 0, "opens", word, sizeof word) || (loaded->opens = project_screen_find(loaded, word)) < 0) { loaded->opens = 0; snprintf(why, capacity, "it opens with a screen that is not there"); return false; }
    }
    static const struct { const char *name; int most; size_t at; } lists[] = {{"shared", PROJECT_SHARED, offsetof(Project, shared)}, {"moves", PROJECT_MOVES, offsetof(Project, moves)},
                                                                             {"connections", PROJECT_CONNECTIONS, offsetof(Project, connections)}};
    for (size_t k = 0; k < sizeof lists / sizeof *lists; ++k) {
        const uint32_t list = argand_json_field(j, 0, lists[k].name);
        if (list == ARGAND_JSON_NONE) continue;
        if (argand_json_token(j, list)->type != ARGAND_JSON_ARRAY) { snprintf(why, capacity, "its %s is not a list", lists[k].name); return false; }
        if ((int)argand_json_token(j, list)->count > lists[k].most) { snprintf(why, capacity, "it has more than %d in %s", lists[k].most, lists[k].name); return false; }
        if (argand_json_token(j, list)->count && !(*(char **)((char *)loaded + lists[k].at) = span_dup(j, list))) { snprintf(why, capacity, "Out of memory."); return false; }
    }
    const uint32_t mock = argand_json_field(j, 0, "mock");
    if (mock != ARGAND_JSON_NONE && !(loaded->mock = span_dup(j, mock))) { snprintf(why, capacity, "Out of memory."); return false; }
    return project_lists_check(loaded, why, capacity);
}

bool project_load_wide(Project *project, const ArgandJson *j, char *error, size_t capacity)
{
    if (argand_json_span(j, 0).count > PROJECT_FILE_MAX) { snprintf(error, capacity, "it is larger than %d MiB", PROJECT_FILE_MAX >> 20); return false; }
    Project loaded;
    project_init(&loaded, "untitled", 96, 28, 0);
    if (!wide_members(j, &loaded, error, capacity) || !view(&loaded, loaded.opens)) { project_clear(&loaded); return false; }
    project_clear(project);
    *project = loaded;
    return true;
}

/* ---- undo ---- */

static void step_drop(HistoryStep *step)
{
    kept_drop(step->rest);
    for (int k = 0; k < PROJECT_SCREENS; ++k) kept_drop(step->screens[k]);
    memset(step, 0, sizeof *step);
}

void history_clear(History *history)
{
    for (int i = 0; i < history->count; ++i) step_drop(&history->steps[i]);
    memset(history, 0, sizeof *history);
}

/* The text, or the one of the step before with the same in it. */
static Kept *share(const HistoryStep *before, int at, const char *text)
{
    if (before && kept_is(at < 0 ? before->rest : before->screens[at], text)) return kept_hold(at < 0 ? before->rest : before->screens[at]);
    for (int k = 0; before && at >= 0 && k < PROJECT_SCREENS && before->screens[k]; ++k) if (kept_is(before->screens[k], text)) return kept_hold(before->screens[k]);
    return kept_new(text);
}

static bool step_make(HistoryStep *step, const HistoryStep *before, const Project *project)
{
    memset(step, 0, sizeof *step);
    char *rest = project->screen_count ? save(project, false) : project_save(project);
    step->rest = rest ? share(before, -1, rest) : NULL;
    free(rest);
    if (project->screen_count) snprintf(step->at, sizeof step->at, "%s", project->screens[project->screen_at].id);
    for (int k = 0; k < project->screen_count && step->rest; ++k) {
        if (k != project->screen_at) { step->screens[k] = kept_hold(project->screens[k].body); continue; }
        char *body = project_screen_body(project);
        step->screens[k] = body ? share(before, k, body) : NULL;
        free(body);
        if (!step->screens[k]) { step_drop(step); return false; }
    }
    return step->rest != NULL;
}

static bool step_same(const HistoryStep *a, const HistoryStep *b)
{
    if (strcmp(a->rest->text, b->rest->text)) return false;
    for (int k = 0; k < PROJECT_SCREENS; ++k) {
        if (!a->screens[k] != !b->screens[k]) return false;
        if (a->screens[k] != b->screens[k] && strcmp(a->screens[k]->text, b->screens[k]->text)) return false;
    }
    return true;
}

size_t history_bytes(const History *history)
{
    size_t bytes = 0;
    for (int i = 0; i < history->count; ++i) {
        const HistoryStep *step = &history->steps[i], *before = i ? &history->steps[i - 1] : NULL;
        if (!before || before->rest != step->rest) bytes += step->rest->bytes;
        for (int k = 0; k < PROJECT_SCREENS && step->screens[k]; ++k) {
            bool had = false;
            for (int n = 0; before && n < PROJECT_SCREENS && !had; ++n) had = before->screens[n] == step->screens[k];
            for (int n = 0; n < k && !had; ++n) had = step->screens[n] == step->screens[k];
            if (!had) bytes += step->screens[k]->bytes;
        }
    }
    return bytes;
}

static void drop_oldest(History *history)
{
    step_drop(&history->steps[0]);
    memmove(&history->steps[0], &history->steps[1], (size_t)(history->count - 1) * sizeof history->steps[0]);
    memset(&history->steps[--history->count], 0, sizeof history->steps[0]);
    if (history->at > 0) --history->at;
}

void history_push(History *history, const Project *project)
{
    HistoryStep step;
    const HistoryStep *before = history->at > 0 ? &history->steps[history->at - 1] : NULL;
    if (!step_make(&step, before, project)) return;
    if (before && step_same(before, &step)) { step_drop(&step); return; }
    /* A new edit drops what could have been redone. */
    for (int i = history->at; i < history->count; ++i) step_drop(&history->steps[i]);
    history->count = history->at;
    if (history->count == PROJECT_UNDO) drop_oldest(history);
    history->steps[history->count++] = step;
    history->at = history->count;
    while (history->count > 2 && history_bytes(history) > PROJECT_UNDO_BYTES) drop_oldest(history);
}

/* The project of a step, with a screen in view that it has: the one named, or that of the step. */
static bool step_load(const HistoryStep *step, const char *see, Project *project)
{
    char error[64];
    if (!step->screens[0]) return project_load(project, step->rest->text, error, sizeof error);
    ArgandJson *j = list_parsed_any(step->rest->text);
    if (!j) return false;
    Project loaded;
    project_init(&loaded, "untitled", 96, 28, 0);
    list_text(j, 0, "name", loaded.name, sizeof loaded.name);
    const uint32_t viewport = argand_json_field(j, 0, "viewport"), gallery = argand_json_field(j, 0, "gallery"), screens = argand_json_field(j, 0, "screens"),
                   shared = argand_json_field(j, 0, "shared"), moves = argand_json_field(j, 0, "moves"), connections = argand_json_field(j, 0, "connections"), mock = argand_json_field(j, 0, "mock");
    double columns = 0, rows = 0;
    (void)list_number(j, argand_json_field(j, viewport, "columns"), &columns);
    (void)list_number(j, argand_json_field(j, viewport, "rows"), &rows);
    loaded.columns = (int)columns;
    loaded.rows = (int)rows;
    if (gallery != ARGAND_JSON_NONE) {
        list_text(j, gallery, "share", loaded.share, sizeof loaded.share);
        list_text(j, gallery, "answered", loaded.share_date, sizeof loaded.share_date);
    }
    for (uint32_t s = argand_json_first(j, screens); s != ARGAND_JSON_NONE && step->screens[loaded.screen_count]; s = argand_json_after(j, screens, s)) {
        Screen *screen = &loaded.screens[loaded.screen_count];
        list_text(j, s, "id", screen->id, sizeof screen->id);
        list_text(j, s, "name", screen->name, sizeof screen->name);
        screen->anew = argand_json_field(j, s, "onReturn") != ARGAND_JSON_NONE;
        screen->body = kept_hold(step->screens[loaded.screen_count++]);
    }
    char opens[48];
    list_text(j, 0, "opens", opens, sizeof opens);
    loaded.opens = project_screen_find(&loaded, opens);
    if (loaded.opens < 0) loaded.opens = 0;
    loaded.shared = shared == ARGAND_JSON_NONE ? NULL : span_dup(j, shared);
    loaded.moves = moves == ARGAND_JSON_NONE ? NULL : span_dup(j, moves);
    loaded.connections = connections == ARGAND_JSON_NONE ? NULL : span_dup(j, connections);
    loaded.mock = mock == ARGAND_JSON_NONE ? NULL : span_dup(j, mock);
    argand_json_destroy(j);
    int at = project_screen_find(&loaded, see);
    if (at < 0) at = project_screen_find(&loaded, step->at);
    if (at < 0 || !view(&loaded, at)) { project_clear(&loaded); return false; }
    project_clear(project);
    *project = loaded;
    return true;
}

bool history_undo(History *history, Project *project)
{
    if (history->at < 2) return false;
    --history->at;
    return step_load(&history->steps[history->at - 1], history->steps[history->at].at, project);
}

bool history_redo(History *history, Project *project)
{
    if (history->at >= history->count) return false;
    ++history->at;
    return step_load(&history->steps[history->at - 1], history->steps[history->at - 1].at, project);
}

char *history_text(const History *history, int back)
{
    const int at = history->at - 1 - back;
    if (at < 0) return NULL;
    const HistoryStep *step = &history->steps[at];
    if (!step->screens[0]) return sj_dup(step->rest->text);
    /* The file it is: what is on each screen goes into its place. */
    SjBuffer out = {0};
    const char *text = step->rest->text, *list = strstr(text, ",\"screens\":[");
    ArgandJson *j = list_parsed_any(text);
    if (!list || !j) { argand_json_destroy(j); return NULL; }
    size_t done = 0;
    int k = 0;
    const uint32_t screens = argand_json_field(j, 0, "screens");
    for (uint32_t s = argand_json_first(j, screens); s != ARGAND_JSON_NONE && step->screens[k]; s = argand_json_after(j, screens, s), ++k) {
        const ArgandByteView span = argand_json_span(j, s);
        const size_t end = (size_t)argand_json_token(j, s)->start + span.count - 1;       /* before its closing brace */
        sj_put(&out, text + done, end - done);
        sj_puts(&out, ",");
        sj_puts(&out, step->screens[k]->text + 1);
        done = end + 1;
    }
    sj_puts(&out, text + done);
    argand_json_destroy(j);
    return sj_take(&out);
}

bool history_drop_to(History *history, const char *text)
{
    for (int back = 0; back < history->at; ++back) {
        char *have = history_text(history, back);
        const bool same = have && !strcmp(have, text);
        free(have);
        if (!same) continue;
        const int keep = history->at - back;
        for (int i = keep; i < history->count; ++i) step_drop(&history->steps[i]);
        history->count = history->at = keep;
        return true;
    }
    return false;
}
