/* The tab of one part: when it is shown and how it comes and goes, where using it leads, and which shared data it takes and
 * gives (several.h). docs/PROJECTS.md. */
#include "flow.h"
#include "several.h"
#include "studio.h"

#include <argand/scene_project.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    PART_SHOWN = 1, PART_AFTER, PART_SPACE, PART_ENTER, PART_LEAVE, PART_MOMENT, PART_INOUT, PART_MOVE, PART_EVENT, PART_GO, PART_TAKES, PART_BEFORE, PART_BEHIND,
    PART_DECIMALS, PART_MISSING, PART_MISSING_TEXT, PART_SHARE, PART_SHARED, PART_UNSHARE, PART_DETAILS,
    PART_IS = 40,                       /* and SHOWN_IDS */
    PART_IN = 60, PART_OUT = 80         /* and LOOK_IDS each */
};

struct PartView {
    Panel panel;
    char part[64], event[32];           /* whose controls they are; what the next move from it starts by */
    /* The part coming and going: a player of this screen alone, in which a field of its own says when. */
    ArgandSceneProject *player;
    const ArgandFrame *frame;
    ArgandTimeUs from;
    double in_us, out_us;
    bool once, shown;
    /* What the scene last said of the parts and of the values. */
    const ArgandScene *asked;
    ArgandTimeUs asked_at;
    char *values;
    char (*hidden)[64];
    int hidden_count;
};

/* It stands so long before it goes again, and is away so long; and the screen settles first. */
enum { STANDS = 1500000, AWAY = 700000, SETTLES = 1500000 };
static const char peek[] = "studio-peek";

PartView *part_new(void) { return calloc(1, sizeof(PartView)); }
Panel *part_panel(PartView *view) { return &view->panel; }

void part_still(PartView *view)
{
    argand_scene_project_destroy(view->player);
    view->player = NULL;
    view->frame = NULL;
}

static void asked_drop(PartView *view)
{
    free(view->values);
    free(view->hidden);
    view->values = NULL;
    view->hidden = NULL;
    view->hidden_count = 0;
    view->asked = NULL;
}

void part_forget(PartView *view)
{
    if (!view) return;
    part_still(view);
    asked_drop(view);
    panel_cancel(&view->panel);
    panel_focus(&view->panel, 0, 0);
    view->part[0] = view->event[0] = 0;
}

void part_focus(PartView *view)
{
    for (int i = 0; i < view->panel.count; ++i)
        if (view->panel.controls[i].kind != CONTROL_TEXT) { panel_focus(&view->panel, view->panel.controls[i].id, view->panel.controls[i].at); return; }
}

void part_free(PartView *view) { part_forget(view); free(view); }

/* ---- what is chosen ---- */

/* Whether the choice is something that is drawn, its id, its kind and its name. */
static bool target(Studio *studio, char id[64], const Op **op, char *name, size_t capacity)
{
    const Project *project = &studio->project;
    if (studio->resource >= 0 || studio->selected < 0 || studio->selected >= project->count) return false;
    const char *fields = *desk_target(studio, op);
    if (!*op || !(*op)->element) return false;
    if (studio->part >= 0 && studio->part < project->pieces[studio->selected].part_count) {
        if (!sj_text_at(fields, "id", id, 64)) return false;
        snprintf(name, capacity, "%s", id);
        return true;
    }
    snprintf(id, 64, "%s", project->pieces[studio->selected].id);
    piece_title(&project->pieces[studio->selected], name, capacity);
    return true;
}

typedef struct Put { const char *member, *value; } Put;
static void apply_put(Studio *studio, void *context)
{
    const Put *put = context;
    sj_change(desk_target(studio, NULL), put->member, put->value);
}

/* A member of the part, NULL to take it away. */
static bool put(Studio *studio, const char *member, const char *value, const char *what)
{
    Put one = {member, value};
    part_still(several_part_view(studio));
    return stage_try(studio, apply_put, &one, what);
}

/* ---- what the stage has hidden ---- */

/* Nothing is asked of a scene in which no part can be hidden: most screens. */
static bool can_hide(const Project *project)
{
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        if (strstr(piece->fields, "\"shownWhen\"") || (piece->data && strstr(piece->data, "\"hid"))) return true;
        for (int k = 0; k < piece->part_count; ++k) if (strstr(piece->parts[k], "\"shownWhen\"")) return true;
    }
    return false;
}

static void ask(Studio *studio, PartView *view)
{
    if (view->asked == studio->scene && view->asked && studio->now - view->asked_at < 100000) return;
    asked_drop(view);
    view->asked = studio->scene;
    view->asked_at = studio->now;
    ArgandJsonWriter *w = NULL;
    if (!studio->scene || !can_hide(&studio->project) || argand_json_writer_create(NULL, 0, &w) != ARGAND_RESULT_OK) return;
    ArgandJson *j = NULL;
    if (argand_scene_info(studio->scene, w) == ARGAND_RESULT_OK && argand_json_parse(NULL, argand_json_writer_view(w), &sj_limits, &j, NULL) == ARGAND_RESULT_OK) {
        const uint32_t values = argand_json_field(j, 0, "values"), elements = argand_json_field(j, 0, "elements");
        const ArgandByteView span = argand_json_span(j, values);
        SjBuffer copy = {0};
        sj_put(&copy, span.data, span.count);
        view->values = sj_take(&copy);
        const ArgandJsonToken *list = argand_json_token(j, elements);
        view->hidden = list && list->count ? calloc(list->count, sizeof *view->hidden) : NULL;
        for (uint32_t e = argand_json_first(j, elements); view->hidden && e != ARGAND_JSON_NONE; e = argand_json_after(j, elements, e)) {
            const ArgandJsonToken *shown = argand_json_token(j, argand_json_field(j, e, "shown"));
            if (shown && shown->type == ARGAND_JSON_FALSE && argand_json_string(j, argand_json_field(j, e, "id"), view->hidden[view->hidden_count], 64, NULL) == ARGAND_RESULT_OK) ++view->hidden_count;
        }
    }
    argand_json_destroy(j);
    argand_json_writer_destroy(w);
}

bool part_hidden(Studio *studio, PartView *view, const char *id)
{
    ask(studio, view);
    for (int i = 0; i < view->hidden_count; ++i) if (!strcmp(view->hidden[i], id)) return true;
    return false;
}

/* ---- the part coming and going ---- */

/* The screen in view alone, with the part shown when the field of our own says so. */
static char *peek_document(Studio *studio)
{
    Project *one = calloc(1, sizeof *one);
    char *text = NULL;
    if (one && project_copy(one, &studio->project)) {
        bool ok = true;
        for (int i = one->screen_count - 1; i >= 0 && ok; --i) if (i != one->screen_at) ok = project_screen_remove(one, i);
        free(one->moves);
        one->moves = NULL;
        one->opens = 0;
        char *field = sj_dup("{\"kind\":\"yes-no\",\"by\":\"program\",\"first\":false}");
        sj_change_text(&field, "id", peek);
        ok = ok && field && project_list_put(&one->shared, project_list_count(one->shared), field);
        free(field);
        if (ok) {
            Piece *piece = &one->pieces[studio->selected];
            char **fields = studio->part >= 0 && studio->part < piece->part_count ? &piece->parts[studio->part] : &piece->fields, when[80];
            snprintf(when, sizeof when, "{\"expression\":{\"path\":\"/shared/%s\"}}", peek);
            sj_change(fields, "shownWhen", when);
            sj_change(fields, "shownAfterUs", NULL);
            text = project_screens_document(one);
        }
    }
    if (one) project_clear(one);
    free(one);
    return text;
}

/* How long a transition of the part takes; at once is nothing. */
static double takes(const char *fields, const char *member)
{
    char *look = sj_get(fields, member);
    double us = look && look[0] == '{' ? sj_number_at(look, "durationUs", 400000) : 0;
    if (look && look[0] == '"') us = takes(fields, "enter");
    free(look);
    return us;
}

static void play(Studio *studio, bool once)
{
    PartView *view = several_part_view(studio);
    char why[240] = "", *text = peek_document(studio);
    part_still(view);
    view->player = text ? flow_dress(studio, stage_player(text, why, sizeof why)) : NULL;
    free(text);
    if (!view->player) { studio_status(studio, true, "It cannot be shown: %s", why[0] ? why : "there is no room for it."); return; }
    const char *fields = *desk_target(studio, NULL);
    view->once = once;
    view->shown = false;
    view->from = studio->now;
    view->in_us = takes(fields, "enter");
    view->out_us = takes(fields, "leave");
    (void)argand_scene_project_advance(view->player, SETTLES, ARGAND_MOTION_FULL);
    studio_status(studio, false, once ? "It comes, stands for a moment and goes." : "It comes and goes. Escape stops it.");
}

bool part_runs(const PartView *view) { return view && view->player; }

const ArgandFrame *part_frame(Studio *studio, PartView *view)
{
    if (!view->player) return NULL;
    /* It is of the part that was chosen when it began. */
    if (studio->interact || !studio->bar_when) { part_still(view); return NULL; }
    const bool still = argand_kit_app_reduced();
    const double in = still ? 0 : view->in_us, out = still ? 0 : view->out_us, round = in + STANDS + out + AWAY, t = (double)(studio->now - view->from);
    if (view->once && t >= round) { part_still(view); return NULL; }
    const double at = t - round * (double)(long)(t / round);
    const bool shown = at < in + STANDS;
    if (shown != view->shown) {
        const char *now = shown ? "true" : "false";
        view->shown = shown;
        (void)argand_scene_project_set(view->player, peek, (ArgandByteView){now, strlen(now)});
    }
    if (argand_scene_project_advance(view->player, SETTLES + (ArgandTimeUs)t, still ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
        argand_scene_project_render(view->player, &view->frame, NULL) != ARGAND_RESULT_OK) { part_still(view); return NULL; }
    return view->frame;
}

/* ---- its controls ---- */

static int lines(Panel *p, int x, int line, int w, PanelTone tone, const char *text)
{
    char rows[8][240];
    const int n = words_in_lines(text, w, rows, 8);
    for (int i = 0; i < n; ++i) panel_say(p, x, line + i, w, tone, "%s", rows[i]);
    return line + n;
}

/* The members of a part that hold what it says or shows, which is what data goes to first. The others take it in DETAILS. */
static const char *const mains[] = {"text", "label", "title", "value", "values", "checked", "selected", "percent", "message", "rows", "items", "points"};
enum { MAINS = (int)(sizeof mains / sizeof mains[0]), LISTS_FROM = MAINS - 3 };

static void add_option(void *context, const char *label, const char *value) { panel_option(context, label, value); }

static int part_data_build(Studio *studio, Panel *p, const char *id, const Op *op, const char *fields, int x, int line, int w)
{
    const Project *project = &studio->project;
    panel_say(p, x, line++, w, PANEL_HEAD, "Takes and gives data");
    const bool tables = project->shared && (strstr(project->shared, "\"table\"") || strstr(project->shared, "\"numbers\""));
    int rows = 0;
    for (int i = 0; i < MAINS; ++i) {
        const Field *field = vocab_field(op, mains[i]);
        /* A list of rows, items or points takes a table, where there is one. */
        if (field && !tables && i >= LISTS_FROM) continue;
        if (!field || !(given_fits(field, "number") || given_fits(field, "text") || given_fits(field, "yes-no") || given_fits(field, "numbers") || given_fits(field, "table"))) continue;
        char *now = sj_get(fields, field->name), words[240], label[48];
        Given given;
        const bool taken = given_read(now, &given);
        if (taken) given_words(project, &given, words, sizeof words);
        else snprintf(words, sizeof words, "%s", now && strstr(now, "\"expression\"") ? "worked out by hand" : "its own");
        free(now);
        snprintf(label, sizeof label, "%s", field->label ? field->label : field->name);
        if (label[0] >= 'a' && label[0] <= 'z') label[0] = (char)(label[0] & ~0x20);
        panel_say(p, x, line, 13, PANEL_QUIET, "%s", label);
        panel_choice(p, PART_TAKES, i, x + 14, line++, w - 14, words);
        panel_option(p, "its own", "");
        (void)given_options(studio, field, add_option, p);
        ++rows;
        if (!taken || field->kind != FIELD_STRING || field->list) continue;
        /* Round a value in a text: words before and after it, and what to say when there is none. */
        panel_say(p, x + 2, line, 11, PANEL_QUIET, "Before it");
        panel_line(p, PART_BEFORE, i, x + 14, line++, w - 14, given.before, "nothing");
        panel_say(p, x + 2, line, 11, PANEL_QUIET, "After it");
        panel_line(p, PART_BEHIND, i, x + 14, line++, w - 14, given.after, "nothing");
        char *shared = project_list_at(project->shared, project_list_find(project->shared, given.field)), kind[16];
        sj_text_at(shared, "kind", kind, sizeof kind);
        free(shared);
        if (!strcmp(kind, "number")) {
            panel_say(p, x + 2, line, 11, PANEL_QUIET, "Decimals");
            char places[8];
            snprintf(places, sizeof places, "%d", given.decimals);
            panel_choice(p, PART_DECIMALS, i, x + 14, line++, w - 14, given.decimals < 0 ? "as many as it has" : places);
            panel_option(p, "as many as it has", "-1");
            for (int k = 0; k < 10; ++k) { snprintf(places, sizeof places, "%d", k); panel_option(p, places, places); }
        }
        panel_tick(p, PART_MISSING, i, x + 2, line++, "say something while there is none", given.has_missing);
        if (given.has_missing) panel_line(p, PART_MISSING_TEXT, i, x + 14, line++, w - 14, given.missing, "nothing");
    }
    /* What it tells the other screens. */
    const char *screen = given_screen(project), *kind = op->name;
    const Gives *what;
    int left = 0;
    for (int k = 0; (what = gives_at(kind, k)); ++k) {
        const int at = what->take ? given_field(project, screen, id, what->event, what->take) : -1;
        if (at < 0) { left += what->take != NULL; continue; }
        char *field = project_list_at(project->shared, at), name[96];
        if (!sj_text_at(field, "name", name, sizeof name)) sj_text_at(field, "id", name, sizeof name);
        free(field);
        panel_say(p, x, line, w - 4, PANEL_PLAIN, "Shares %s", what->given);
        (void)panel_button(p, PART_UNSHARE, k, x + w - 3, line++, "x", false);
        panel_say(p, x + 2, line, 11, PANEL_QUIET, "As");
        panel_line(p, PART_SHARED, k, x + 14, line++, w - 14, name, "a name");
        ++rows;
    }
    if (left) {
        panel_say(p, x, line, 15, PANEL_QUIET, "Share from here");
        panel_choice(p, PART_SHARE, 0, x + 16, line++, w - 16, "nothing");
        for (int k = 0; (what = gives_at(kind, k)); ++k) {
            char value[8];
            if (!what->take || given_field(project, screen, id, what->event, what->take) >= 0) continue;
            snprintf(value, sizeof value, "%d", k);
            panel_option(p, what->given, value);
        }
        ++rows;
    }
    if (!rows) line = lines(p, x, line, w, PANEL_QUIET, "This kind of part has nothing of its own to share. Its options take shared data in DETAILS.");
    return line;
}

static const char *event_words(const char *op, const char *event)
{
    const Gives *what;
    for (int k = 0; (what = gives_at(op, k)); ++k) if (!strcmp(what->event, event)) return what->words;
    return "is clicked";
}

/* The moves that using this part starts, and one more. */
static int used_build(Studio *studio, PartView *view, const char *id, const Op *op, int x, int line, int w)
{
    Panel *p = &view->panel;
    const Project *project = &studio->project;
    const char *screen = given_screen(project), *kind = op->name;
    panel_say(p, x, line++, w, PANEL_HEAD, "What it does when used");
    if (project->screen_count < 2) return lines(p, x, line, w, PANEL_QUIET, "With a second screen it can go there: SCREENS makes one.");
    for (int k = 0; k < project_list_count(project->moves); ++k) {
        char *move = project_list_at(project->moves, k), from[48], to[48];
        sj_text_at(move, "from", from, sizeof from);
        sj_text_at(move, "to", to, sizeof to);
        char *starts = !strcmp(from, screen) ? sj_get(move, "starts") : NULL;
        for (int i = 0; i < sj_members(starts); ++i) {
            char at[8], part[64], event[32] = "clicked";
            snprintf(at, sizeof at, "%d", i);
            char *start = sj_get(starts, at);
            const bool mine = sj_text_at(start, "part", part, sizeof part) && !strcmp(part, id);
            if (mine) (void)sj_text_at(start, "event", event, sizeof event);
            free(start);
            if (!mine) continue;
            char words[240];
            const int there = project_screen_find(project, to);
            snprintf(words, sizeof words, "%s: go to %s", event_words(kind, event[0] ? event : "clicked"), there < 0 ? "the last screen" : project->screens[there].name);
            panel_item(p, PART_MOVE, k, x, line++, w, false, words, "");
        }
        free(starts);
        free(move);
    }
    if (!view->event[0]) snprintf(view->event, sizeof view->event, "%s", gives_at(kind, 0) ? gives_at(kind, 0)->event : "clicked");
    panel_say(p, x, line, 7, PANEL_QUIET, "When it");
    panel_choice(p, PART_EVENT, 0, x + 8, line++, w - 8, event_words(kind, view->event));
    const Gives *what;
    for (int k = 0; (what = gives_at(kind, k)); ++k) if (!k || strcmp(gives_at(kind, k - 1)->event, what->event)) panel_option(p, what->words, what->event);
    panel_option(p, "is clicked", "clicked");
    panel_choice(p, PART_GO, 0, x + 8, line++, w - 8, "Go to a screen");
    for (int i = 0; i < project->screen_count; ++i) if (i != project->screen_at) panel_option(p, project->screens[i].name, project->screens[i].id);
    return line;
}

static void take(Studio *studio, const PanelDone *done);

/* The rows of one way, in or out. */
static int look_build(Panel *p, int id, int looks, const char *title, const char *look, bool out, int x, int line, int w)
{
    char name[64] = "";
    const bool same = look && look[0] == '"';
    if (look && look[0] == '{') sj_text_at(look, "transition", name, sizeof name);
    panel_say(p, x, line, 13, PANEL_QUIET, "%s", title);
    panel_choice(p, id, 0, x + 14, line++, w - 14, same ? "the same, reversed" : name[0] ? name : "at once");
    if (out) panel_option(p, "the same, reversed", "\"");
    look_options(p);
    return name[0] ? look_panel(p, looks, x + 1, line, w - 1, look, "transition") : line;
}

void part_build(Studio *studio, PartView *view, int w)
{
    Panel *p = &view->panel;
    panel_begin(p, take);
    char id[64], name[120], words[SHOWN_TEXT];
    const Op *op = NULL;
    int line = 0;
    const int x = 1;
    w -= 2;
    if (!target(studio, id, &op, name, sizeof name)) {
        line = lines(p, x, line, w, PANEL_QUIET, studio->selected < 0 ? "Choose a part on the stage or in PLACED: here is when it shows, where using it leads, and the data it takes and gives."
                                                                          : "This is not something that is drawn, so it neither shows nor hides.");
        return;
    }
    if (strcmp(id, view->part)) { snprintf(view->part, sizeof view->part, "%s", id); view->event[0] = 0; part_still(view); }
    const char *fields = *desk_target(studio, NULL);
    panel_say(p, x, line, w - 10, PANEL_HEAD, "%s", name);
    panel_say(p, x + w - 9, line++, 9, PANEL_QUIET, "%9s", op->name);
    ++line;
    char *when = sj_get(fields, "shownWhen"), *is = when && when[0] == '{' ? sj_get(when, "expression") : NULL;
    const bool never = when && !strcmp(when, "false"), asks = when && when[0] == '{';
    panel_say(p, x, line, 13, PANEL_QUIET, "Shown");
    panel_choice(p, PART_SHOWN, 0, x + 14, line++, w - 14, asks ? "when ..." : never ? "never" : "always");
    panel_option(p, "always", "always");
    panel_option(p, "when ...", "when");
    panel_option(p, "never", "never");
    if (asks) {
        line = shown_panel(p, &studio->project, PART_IS, x + 1, line, w - 1, is, true);
        panel_say(p, x, line, 13, PANEL_QUIET, "For at least");
        panel_number(p, PART_AFTER, 0, x + 14, line++, w - 14, sj_number_at(fields, "shownAfterUs", 0) / 1e6, 0, 60, false, "s");
    }
    if (asks || never) {
        char space[16];
        sj_text_at(fields, "hiddenSpace", space, sizeof space);
        panel_say(p, x, line, 13, PANEL_QUIET, "Its space");
        panel_choice(p, PART_SPACE, 0, x + 14, line++, w - 14, strcmp(space, "close") ? "stays empty" : "closes up");
        panel_option(p, "stays empty", "keep");
        panel_option(p, "closes up", "close");
    }
    /* A rule can show and hide it too, so these are here with or without a condition. */
    char *enter = sj_get(fields, "enter"), *leave = sj_get(fields, "leave");
    line = look_build(p, PART_ENTER, PART_IN, "Comes in", enter, false, x, line, w);
    line = look_build(p, PART_LEAVE, PART_OUT, "Goes out", leave, true, x, line, w);
    free(enter);
    free(leave);
    if (asks || never) {
        const bool hidden = part_hidden(studio, view, id);
        const int n = snprintf(words, sizeof words, "Now: %s.", hidden ? "hidden" : "shown");
        if (is) shown_now(&studio->project, is, view->values, words + n, sizeof words - (size_t)n);
        line = lines(p, x, line, w, hidden ? PANEL_LIT : PANEL_PLAIN, words);
    }
    const int next = panel_button(p, PART_MOMENT, 0, x, line, "Show it for a moment", view->player && view->once);
    const bool beside = next + 17 <= x + w;
    (void)panel_button(p, PART_INOUT, 0, beside ? next : x, beside ? line : line + 1, "Play in and out", view->player && !view->once);
    line += beside ? 1 : 2;
    if (asks || never) line = lines(p, x, line, w, PANEL_QUIET, "When a key was going to it, the next part that takes keys gets them.");
    free(is);
    free(when);
    line = used_build(studio, view, id, op, x, line + 1, w);
    (void)part_data_build(studio, p, id, op, fields, x, line + 1, w);
}

void part_paint(Studio *studio, PartView *view, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    part_build(studio, view, w);
    panel_paint(studio, &view->panel, ink, x, y, w, h, PANEL_PART, &studio->hits);
}

/* ---- what a person does with them ---- */

/* The value an option has when it takes no data any more: something it can hold, and that says what it was. */
static char *own_value(const Project *project, const Field *field, const char *now)
{
    Given given;
    if (field->list) return sj_dup("[]");
    if (field->kind == FIELD_BOOLEAN) return sj_dup("false");
    if (field->kind == FIELD_NUMBER || field->kind == FIELD_INTEGER) {
        SjBuffer out = {0};
        char text[40];
        sj_number_text(field->bounded && field->minimum > 0 ? field->minimum : 0, text, sizeof text);
        sj_puts(&out, text);
        return sj_take(&out);
    }
    if (field->kind != FIELD_STRING) return NULL;
    char words[240] = "";
    if (given_read(now, &given)) given_words(project, &given, words, sizeof words);
    return sj_quote(words);
}

static void data_take(Studio *studio, const PanelDone *done, const char *id, const char *name, const Op *op)
{
    Project *project = &studio->project;
    const char *screen = given_screen(project);
    if (done->id == PART_SHARE || done->id == PART_SHARED || done->id == PART_UNSHARE) {
        const Gives *what = gives_at(op->name, done->id == PART_SHARE ? atoi(done->value) : done->at);
        if (!what || !what->take) return;
        if (done->id == PART_SHARE) {
            if (given_share(studio, screen, id, name, what) >= 0) several_did(studio, "It is shared: any screen can take it now, under the name you give it here.");
            return;
        }
        const int at = given_field(project, screen, id, what->event, what->take);
        char *field = project_list_at(project->shared, at), had[96], field_id[64];
        if (!field) return;
        sj_text_at(field, "id", field_id, sizeof field_id);
        if (done->id == PART_UNSHARE) {
            char where[200];
            const int uses = given_uses(studio, field_id, where, sizeof where);
            if (uses) studio_status(studio, true, "It is used %d time%s: %s. Take it out there first.", uses, uses == 1 ? "" : "s", where);
            else if (several_list_put(studio, &project->shared, at, NULL, "Share no more")) studio_status(studio, false, "It is not shared any more.");
        } else if (!sj_text_at(field, "name", had, sizeof had) || strcmp(had, done->value)) {
            sj_change_text(&field, "name", done->value[0] ? done->value : field_id);
            (void)several_list_put(studio, &project->shared, at, field, "Its name");
        }
        free(field);
        return;
    }
    const Field *field = done->at >= 0 && done->at < MAINS ? vocab_field(op, mains[done->at]) : NULL;
    if (!field) return;
    char *now = sj_get(*desk_target(studio, NULL), field->name), *value = NULL;
    Given given;
    const bool taken = given_read(now, &given);
    if (done->id == PART_TAKES) {
        if (!done->value[0]) { if (now && now[0] == '{') value = own_value(project, field, now); }
        else {
            /* The field and the option are one step of undo, though the field may be made first. */
            Given from = {.decimals = -1};
            edits_hold(studio);
            if (given_take(studio, done->value, &from)) {
                if (!taken) memset(&given, 0, sizeof given), given.decimals = -1;
                snprintf(given.field, sizeof given.field, "%s", from.field);
                snprintf(given.column, sizeof given.column, "%s", from.column);
                value = given_write(project, &given, field);
                if (value) (void)put(studio, field->name, value, field->name);
                if (value) several_did(studio, "It follows the shared data.");
            }
            edits_release(studio);
            free(value);
            free(now);
            return;
        }
    } else if (taken) {
        if (done->id == PART_BEFORE) snprintf(given.before, sizeof given.before, "%s", done->value);
        else if (done->id == PART_BEHIND) snprintf(given.after, sizeof given.after, "%s", done->value);
        else if (done->id == PART_DECIMALS) given.decimals = atoi(done->value);
        else if (done->id == PART_MISSING) { given.has_missing = done->number != 0; if (given.has_missing && !given.missing[0]) snprintf(given.missing, sizeof given.missing, "--"); }
        else if (done->id == PART_MISSING_TEXT) snprintf(given.missing, sizeof given.missing, "%s", done->value);
        value = given_write(project, &given, field);
    }
    if (value) (void)put(studio, field->name, value, field->name);
    free(value);
    free(now);
}

/* A slider that is held is one step of undo, made when it is let go. */
static void put_held(Studio *studio, const PanelDone *done, const char *member, const char *value, const char *what)
{
    if (done->held && !studio->holding) edits_hold(studio);
    (void)put(studio, member, value, what);
    if (!done->held && studio->holding) edits_release(studio);
}

static void take(Studio *studio, const PanelDone *done)
{
    PartView *view = several_part_view(studio);
    char id[64], name[120];
    const Op *op = NULL;
    if (!target(studio, id, &op, name, sizeof name)) return;
    if (done->id >= PART_TAKES && done->id <= PART_UNSHARE) { data_take(studio, done, id, name, op); return; }
    const char *fields = *desk_target(studio, NULL);
    if (done->id >= PART_IS && done->id < PART_IS + SHOWN_IDS) {
        char *when = sj_get(fields, "shownWhen"), *is = when ? sj_get(when, "expression") : NULL, *next = NULL;
        if (shown_take(&studio->project, done, PART_IS, is, true, &next)) {
            SjBuffer out = {0};
            if (next) sj_printf(&out, "{\"expression\":%s}", next);
            char *value = next ? sj_take(&out) : NULL;
            put_held(studio, done, "shownWhen", value, "Shown");
            free(value);
        }
        free(next);
        free(is);
        free(when);
        return;
    }
    for (int way = 0; way < 2; ++way) {
        const int first = way ? PART_OUT : PART_IN;
        if (done->id < first || done->id >= first + LOOK_IDS) continue;
        char *look = sj_get(fields, way ? "leave" : "enter");
        if (look && look_take(done, first, &look)) put_held(studio, done, way ? "leave" : "enter", look, way ? "Goes out" : "Comes in");
        free(look);
        return;
    }
    switch (done->id) {
    case PART_SHOWN: {
        if (!strcmp(done->value, "always")) { (void)put(studio, "shownWhen", NULL, "Shown"); return; }
        if (!strcmp(done->value, "never")) { (void)put(studio, "shownWhen", "false", "Shown"); return; }
        char *had = sj_get(fields, "shownWhen");
        const bool asks = had && had[0] == '{';
        free(had);
        if (asks) return;
        char *is = shown_first(&studio->project, true);
        if (!is) { studio_status(studio, false, "There is no data to ask yet: a control can share its value, under Takes and gives data."); return; }
        SjBuffer out = {0};
        sj_printf(&out, "{\"expression\":%s}", is);
        char *value = sj_take(&out);
        (void)put(studio, "shownWhen", value, "Shown");
        free(value);
        free(is);
        return;
    }
    case PART_AFTER: {
        char text[40];
        sj_number_text((double)(long long)(done->number * 1e6 + .5), text, sizeof text);
        put_held(studio, done, "shownAfterUs", done->number > 0 ? text : NULL, "For at least");
        return;
    }
    case PART_SPACE: (void)put(studio, "hiddenSpace", !strcmp(done->value, "close") ? "\"close\"" : NULL, "Its space"); return;
    case PART_ENTER: case PART_LEAVE: {
        const char *member = done->id == PART_ENTER ? "enter" : "leave";
        char *was = sj_get(fields, member), *look = done->value[0] == '"' ? sj_dup("\"reversed\"") : done->value[0] ? look_new(done->value, was, "transition") : NULL;
        (void)put(studio, member, look, done->id == PART_ENTER ? "Comes in" : "Goes out");
        free(look);
        free(was);
        return;
    }
    case PART_MOMENT: case PART_INOUT: {
        const bool once = done->id == PART_MOMENT;
        if (view->player && view->once == once) { part_still(view); return; }
        play(studio, once);
        return;
    }
    case PART_MOVE: several_move_open(studio, done->at); return;
    case PART_EVENT: snprintf(view->event, sizeof view->event, "%s", done->value); return;
    case PART_GO: (void)several_move_from_part(studio, id, view->event, done->value); return;
    default: return;
    }
}
