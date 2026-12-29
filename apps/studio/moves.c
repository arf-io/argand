/* The screens of a project, the map of the moves between them, one move, and what it looks like (several.h).
 *
 * The list of screens is a tab of the bar. The map lies over the stage where the window is wide, with the chosen move under
 * it, and takes the whole window where it is not; there a move is a panel of its own. What a move looks like is drawn by
 * the player itself (<argand/scene_project.h>) from the two real screens, so that it is what a program will show. */
#include "flow.h"
#include "several.h"
#include "studio.h"

#include <argand/scene_feed.h>
#include <argand/scene_project.h>
#include <argand/window_transition.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDE = 160, PARTS_SHOWN = 300 };

/* Where a person was on a screen, for when they come back to it. */
typedef struct Place { char id[48], selected[64]; int pan_x, pan_y, scroll, tab; double playhead; } Place;
typedef struct PartName { char id[64], name[96], op[32]; } PartName;
/* What a screen has that a move can start from, kept until the screen is another. */
typedef struct Parts { Kept *body; PartName *list; int count, pieces; } Parts;
typedef enum Run { RUN_STILL, RUN_OUT, RUN_BACK, RUN_BOTH } Run;

struct Several {
    Panel list, moves, move;
    PartView *part;
    Beside *beside;
    DataView *data;
    bool map_open, move_open;
    int chosen;                         /* the move, or -1 */
    Place places[PROJECT_SCREENS];
    int place_count;
    Parts parts[PROJECT_SCREENS];
    /* The look of the chosen move: a player of its two screens, how far it is, and whether it runs. */
    ArgandSceneProject *look;
    char *look_text;                    /* the document it was made from */
    char look_why[240], look_from[48], look_to[48], look_move[48];
    bool look_safe;                     /* made up because the project was opened so */
    bool look_due, look_ready, look_turned, look_long;
    ArgandTimeUs look_at;               /* the player's time */
    double look_place;                  /* 0 the first screen, 1 the second */
    Run run;
    ArgandTimeUs run_from;
    bool peek;                          /* the panel is away while it runs over the stage */
    const ArgandFrame *look_frame;
    /* The whole project being used (F2). */
    ArgandSceneProject *use;
    ArgandTimeUs use_from;
    bool told_wide;
};

/* The controls. */
enum {
    LIST_SCREEN = 1, LIST_NEW, LIST_COPY, LIST_REMOVE, LIST_BRING, LIST_MAP, LIST_NAME, LIST_OPENS, LIST_RETURN, LIST_PAPER, LIST_UP, LIST_DOWN, LIST_MOVE,
    MAP_MOVE = 40, MAP_NEW, MAP_CHANGE, MAP_PLAY, MAP_BACK, MAP_REMOVE,
    MOVE_FROM = 60, MOVE_TO, MOVE_KIND, MOVE_KEY, MOVE_TYPING, MOVE_PART, MOVE_EVENT, MOVE_TIME, MOVE_SAYS, MOVE_SOURCE, MOVE_LESS, MOVE_MORE, MOVE_MORE_BACK,
    MOVE_LOOK, /* and LOOK_IDS of them */ MOVE_RETURNS = MOVE_LOOK + LOOK_IDS, MOVE_LOOK_BACK, MOVE_TAKES_BACK, MOVE_ANEW, MOVE_PLACE, MOVE_PLAY, MOVE_PLAY_BACK, MOVE_BOTH, MOVE_DONE, MOVE_REMOVE,
    MOVE_WHEN = 120, MOVE_IS = 130      /* and SHOWN_IDS each for every start, there and back */
};

static Several *several(const Studio *studio) { return studio->several; }

/* ---- small helpers ---- */

size_t several_column(char *out, size_t capacity, const char *text, int cells)
{
    size_t n = 0;
    int used = 0;
    const bool whole = argand_kit_measure(text, 0) <= cells;
    while (*text && n + 8 < capacity) {
        size_t bytes = 1;
        while (((unsigned char)text[bytes] & 0xc0) == 0x80) ++bytes;
        char glyph[8] = "";
        if (bytes < sizeof glyph) memcpy(glyph, text, bytes);
        const int width = argand_kit_measure(glyph, 0);
        if (used + width > (whole ? cells : cells - 1)) break;
        memcpy(out + n, text, bytes);
        n += bytes; used += width; text += bytes;
    }
    if (!whole && n + 4 < capacity && used < cells) { memcpy(out + n, "\xe2\x80\xa6", 3); n += 3; ++used; }
    while (used < cells && n + 1 < capacity) { out[n++] = ' '; ++used; }
    out[n] = 0;
    return n;
}

/* ---- the screens by name ---- */

static int screens_of(const Project *project) { return project->screen_count ? project->screen_count : 1; }
static const char *screen_name(const Project *project, const char *id)
{
    if (!strcmp(id, "any")) return "Any screen";
    if (!strcmp(id, "back")) return "back";
    const int at = project_screen_find(project, id);
    return at < 0 ? id : project->screens[at].name;
}

static void parts_drop(Parts *parts)
{
    kept_drop(parts->body);
    free(parts->list);
    memset(parts, 0, sizeof *parts);
}

static bool parts_add(Parts *parts, int *room, const char *id, const char *name, const char *op)
{
    if (parts->count == *room) {
        PartName *more = realloc(parts->list, (size_t)(*room = *room * 2 + 32) * sizeof *more);
        if (!more) return false;
        parts->list = more;
    }
    PartName *part = &parts->list[parts->count++];
    snprintf(part->id, sizeof part->id, "%s", id);
    snprintf(part->name, sizeof part->name, "%s", name);
    snprintf(part->op, sizeof part->op, "%s", op);
    return true;
}

static void parts_read(Parts *parts, const Project *project)
{
    int room = parts->count;
    parts->count = 0;
    parts->pieces = project->count;
    for (int i = project->count - 1; i >= 0; --i) {
        char name[96];
        piece_title(&project->pieces[i], name, sizeof name);
        if (!parts_add(parts, &room, project->pieces[i].id, name, project->pieces[i].op)) return;
    }
    /* What is inside a piece, as far as it is an element of its own. */
    for (int i = 0; i < project->count; ++i)
        for (int k = 0; k < project->pieces[i].part_count && parts->count < PARTS_SHOWN; ++k) {
            char id[64], *parent = sj_get(project->pieces[i].parts[k], "parent");
            const bool element = parent != NULL;
            free(parent);
            if (!element) continue;
            char op[32];
            command_op_id(project->pieces[i].parts[k], op, sizeof op, id, sizeof id);
            if (!parts_add(parts, &room, id, id, op)) return;
        }
}

/* The parts of a screen; those of the one in view are read each time. */
static const Parts *parts_of(Studio *studio, const char *screen)
{
    Several *m = several(studio);
    const Project *project = &studio->project;
    const int at = project->screen_count ? project_screen_find(project, screen) : 0;
    if (at < 0) return NULL;
    Parts *parts = &m->parts[at];
    if (!project->screen_count || at == project->screen_at) {
        kept_drop(parts->body);
        parts->body = NULL;
        parts_read(parts, project);
        return parts;
    }
    if (parts->body == project->screens[at].body && parts->body) return parts;
    Project *read = calloc(1, sizeof *read);
    if (!read) return NULL;
    parts_drop(parts);
    if (project_screen_read(project, at, read)) { parts_read(parts, read); parts->body = kept_hold(project->screens[at].body); }
    project_clear(read);
    free(read);
    return parts;
}

bool several_part(Studio *studio, const char *screen, int index, const char **id, const char **name, const char **op)
{
    /* The parts of the screen in view are read once for a walk through them. */
    const int at = studio->project.screen_count ? project_screen_find(&studio->project, screen) : 0;
    const Parts *parts = index && at >= 0 ? &several(studio)->parts[at] : parts_of(studio, screen);
    if (!parts || index < 0 || index >= parts->count) return false;
    *id = parts->list[index].id;
    *name = parts->list[index].name;
    *op = parts->list[index].op;
    return true;
}

static int pieces_on(Studio *studio, int at)
{
    if (!studio->project.screen_count || at == studio->project.screen_at) return studio->project.count;
    const Parts *parts = parts_of(studio, studio->project.screens[at].id);
    return parts ? parts->pieces : 0;
}

static void part_name(Studio *studio, const char *screen, const char *part, char *out, size_t capacity)
{
    const Parts *parts = parts_of(studio, screen);
    for (int i = 0; parts && i < parts->count; ++i) if (!strcmp(parts->list[i].id, part)) { snprintf(out, capacity, "%s", parts->list[i].name); return; }
    snprintf(out, capacity, "%s", part);
}

/* ---- a move in words ---- */

/* What a part can say that starts a move, and how a person says it. */
static const struct { const char *event, *words, *brief; } part_events[] = {
    {"activated", "is pressed", ""}, {"item-changed", "has another row chosen", "a row of "}, {"editor-submitted", "has a line entered", "Enter in "},
    {"choice-changed", "has another choice", "a choice in "}, {"checkbox-changed", "is ticked or cleared", "a tick in "}, {"menu-chosen", "has a line chosen", "a line of "},
    {"tab-selected", "shows another tab", "a tab of "}, {"slider-changed", "is moved", "moving "}, {"row-selected", "has a row of its table chosen", "a row of "},
    {"form-submitted", "is sent", "sending "}, {"form-cancelled", "is given up", "leaving "}, {"dismiss", "is closed", "closing "}, {"color-kept", "has a colour kept", "a colour in "}};
enum { PART_EVENTS = (int)(sizeof part_events / sizeof part_events[0]) };

static void time_words(double us, char *out, size_t capacity)
{
    char text[40];
    seconds_text(us, text, sizeof text);
    snprintf(out, capacity, "%s", text);
}

static void start_words(Studio *studio, const char *start, const char *screen, char *out, size_t capacity)
{
    char kind[16], word[160], more[60];
    sj_text_at(start, "kind", kind, sizeof kind);
    out[0] = 0;
    if (!strcmp(kind, "key")) {
        sj_text_at(start, "key", word, sizeof word);
        panel_key_words(word, more, sizeof more);
        snprintf(out, capacity, "key %s", more);
    } else if (!strcmp(kind, "used") || !strcmp(kind, "clicked")) {
        char part[64], name[96];
        sj_text_at(start, "part", part, sizeof part);
        part_name(studio, screen, part, name, sizeof name);
        if (!strcmp(kind, "clicked")) { snprintf(out, capacity, "click on %s", name); return; }
        sj_text_at(start, "event", word, sizeof word);
        const char *brief = "";
        for (int i = 0; i < PART_EVENTS; ++i) if (!strcmp(part_events[i].event, word)) brief = part_events[i].brief;
        snprintf(out, capacity, "%s\"%s\"", brief, name);
    } else if (!strcmp(kind, "when")) {
        char *is = sj_get(start, "is");
        shown_words(&studio->project, is, word, sizeof word);
        free(is);
        const double us = sj_number_at(start, "us", 0);
        time_words(us, more, sizeof more);
        if (us > 0) snprintf(out, capacity, "%s for %s", word, more);
        else snprintf(out, capacity, "%s", word);
    } else if (!strcmp(kind, "after") || !strcmp(kind, "idle")) {
        time_words(sj_number_at(start, "us", 0), more, sizeof more);
        snprintf(out, capacity, kind[0] == 'a' ? "after %s" : "no input for %s", more);
    } else if (!strcmp(kind, "says")) { sj_text_at(start, "name", word, sizeof word); snprintf(out, capacity, "the program says %s", word); }
    else if (!strcmp(kind, "webhook")) { sj_text_at(start, "name", word, sizeof word); snprintf(out, capacity, "a call of /hook/%s", word); }
    else { sj_text_at(start, "source", word, sizeof word); snprintf(out, capacity, kind[0] == 'f' ? "%s fails" : "%s answers", word); }
}

static void starts_words(Studio *studio, const char *move, const char *member, const char *screen, char *out, size_t capacity)
{
    char *starts = sj_get(move, member);
    const int count = sj_members(starts);
    size_t n = 0;
    out[0] = 0;
    for (int i = 0; i < count && n + 4 < capacity; ++i) {
        char at[16], words[240];
        snprintf(at, sizeof at, "%d", i);
        char *start = sj_get(starts, at);
        if (start) start_words(studio, start, screen, words, sizeof words);
        else words[0] = 0;
        free(start);
        n += (size_t)snprintf(out + n, capacity - n, "%s%s", i ? ", " : "", words);
    }
    if (!count) snprintf(out, capacity, "nothing yet");
    free(starts);
}

static void look_words(const char *move, char *out, size_t capacity)
{
    char name[64], time[40];
    sj_text_at(move, "transition.name", name, sizeof name);
    if (!name[0]) { snprintf(out, capacity, "at once"); return; }
    time_words(sj_number_at(move, "transition.durationUs", 400000), time, sizeof time);
    snprintf(out, capacity, "%s %s", name, time);
}

static void back_words(Studio *studio, const char *move, char *out, size_t capacity)
{
    char *back = sj_get(move, "back"), to[48];
    sj_text_at(move, "to", to, sizeof to);
    if (!back || back[0] != '{') snprintf(out, capacity, "none");
    else starts_words(studio, move, "back.starts", to, out, capacity);
    free(back);
}

static void ends_words(const Project *project, const char *move, const char *between, char *out, size_t capacity)
{
    char from[48], to[48];
    sj_text_at(move, "from", from, sizeof from);
    sj_text_at(move, "to", to, sizeof to);
    snprintf(out, capacity, "%s%s%s", screen_name(project, from), between, screen_name(project, to));
}

/* ---- changes ---- */

/* What a change of the lists or of the screens is done with: kept when everything still holds together, else undone. */
static bool changed(Studio *studio, char **list, char *before, const char *what)
{
    char why[240] = "";
    if (project_lists_check(&studio->project, why, sizeof why)) {
        free(before);
        several(studio)->look_due = true;
        data_changed(several(studio)->data);
        studio->code_stale = true;
        edit_record(studio);
        return true;
    }
    free(*list);
    *list = before;
    studio_status(studio, true, "%s: %s. Nothing was changed.", what, why);
    return false;
}

bool several_list_put(Studio *studio, char **list, int at, const char *entry, const char *what)
{
    char *before = *list ? sj_dup(*list) : NULL;
    if (!project_list_put(list, at, entry)) { free(before); studio_status(studio, true, "%s: it did not fit.", what); return false; }
    return changed(studio, list, before, what);
}

/* Replace a move (entry NULL: take it away). */
static bool move_put(Studio *studio, int at, const char *entry, const char *what) { return several_list_put(studio, &studio->project.moves, at, entry, what); }

void several_did(Studio *studio, const char *did)
{
    Several *m = several(studio);
    if (m->told_wide || !project_is_wide(&studio->project)) { studio_status(studio, false, "%s", did); return; }
    m->told_wide = true;
    studio_status(studio, false, "%s The next save uses the new project format, which an Argand Stage before 3.0 cannot open.", did);
}

/* ---- going to a screen ---- */

static void place_keep(Studio *studio)
{
    Several *m = several(studio);
    const Project *project = &studio->project;
    if (!project->screen_count) return;
    const char *id = project->screens[project->screen_at].id;
    int at = 0;
    while (at < m->place_count && strcmp(m->places[at].id, id)) ++at;
    if (at == PROJECT_SCREENS) at = 0;
    else if (at == m->place_count) ++m->place_count;
    Place *place = &m->places[at];
    *place = (Place){.pan_x = studio->pan_x, .pan_y = studio->pan_y, .scroll = studio->desk.scroll, .playhead = studio->playhead};
    snprintf(place->id, sizeof place->id, "%s", id);
    if (studio->selected >= 0 && studio->selected < project->count) snprintf(place->selected, sizeof place->selected, "%s", project->pieces[studio->selected].id);
}

/* The stage and the desk for the screen that has come into view. */
static void place_take(Studio *studio)
{
    Several *m = several(studio);
    const Project *project = &studio->project;
    const bool shelf = studio->bar_shelf, placed = studio->bar_placed, screens = studio->bar_screens, when = studio->bar_when;
    studio_show_screen(studio);
    studio->pan_x = studio->pan_y = 0;
    studio->playhead = studio->play_from = 0;
    studio->play_from_wall = studio->now;
    for (int i = 0; project->screen_count && i < m->place_count; ++i) {
        const Place *place = &m->places[i];
        if (strcmp(place->id, project->screens[project->screen_at].id)) continue;
        studio->selected = place->selected[0] ? project_find(project, place->selected) : -1;
        studio->pan_x = place->pan_x; studio->pan_y = place->pan_y;
        studio->desk.scroll = place->scroll;
        studio->playhead = studio->play_from = place->playhead <= project->seconds ? place->playhead : 0;
    }
    studio->bar_shelf = shelf; studio->bar_placed = placed; studio->bar_screens = screens; studio->bar_when = when;
    studio->natural = 0;
    studio->rebuild = true;
    studio->code_stale = true;
    argand_kit_story_set(project->story, studio->now);
    timeline_settle(studio);
}

/* What is being typed or dragged is done with before the screen under it goes. */
static void leave_view(Studio *studio)
{
    form_keep(studio);
    if (studio->naming) studio->naming = false;
    if (studio->pieces.naming) piece_naming_end(studio, true);
    edits_release(studio);
}

bool studio_go_screen(Studio *studio, int index)
{
    Project *project = &studio->project;
    if (index < 0 || index >= project->screen_count || index == project->screen_at) return false;
    char left[sizeof project->screens[0].id];
    snprintf(left, sizeof left, "%s", project->screens[project->screen_at].id);
    leave_view(studio);
    place_keep(studio);
    if (!project_screen_show(project, index)) { studio_status(studio, true, "%s cannot be shown.", project->screens[index].name); return false; }
    place_take(studio);
    beside_turn(several(studio)->beside, left, project->screens[index].id);
    data_changed(several(studio)->data);
    several(studio)->look_due = true;
    studio_status(studio, false, "%s, screen %d of %d.", project->screens[index].name, index + 1, project->screen_count);
    return true;
}

void several_undone(Studio *studio, const char *before)
{
    Several *m = several(studio);
    const Project *project = &studio->project;
    if (!m) return;
    m->look_due = true;
    data_changed(m->data);
    if (m->chosen >= project_list_count(project->moves)) { m->chosen = project_list_count(project->moves) - 1; if (m->chosen < 0) m->move_open = false; }
    /* The screen that changed came into view: what was chosen on the other is not chosen here. */
    if (strcmp(before, project->screen_count ? project->screens[project->screen_at].id : "")) place_take(studio);
}

static void screen_added(Studio *studio, bool copied)
{
    Project *project = &studio->project;
    if (project->screen_count == PROJECT_SCREENS) { studio_status(studio, true, "A project holds %d screens, the most it can.", PROJECT_SCREENS); return; }
    leave_view(studio);
    place_keep(studio);
    char name[64];
    if (copied) {
        const char *of = project->screen_count ? project->screens[project->screen_at].name : project->name;
        snprintf(name, sizeof name, "%.50s, a copy", of);
    } else snprintf(name, sizeof name, "Screen %d", screens_of(project) + 1);
    if (!project_screen_add(project, name, copied)) { studio_status(studio, true, "There is no room for another screen."); return; }
    place_take(studio);
    edit_record(studio);
    panel_focus(&several(studio)->list, LIST_NAME, 0);
    char did[160];
    snprintf(did, sizeof did, copied ? "%s is here: its own rules came with it, the moves did not." : "%s is here, and empty.", project->screens[project->screen_at].name);
    several_did(studio, did);
}

/* Where a screen is named, for a person who takes it away. */
static void screen_removed(Studio *studio)
{
    Project *project = &studio->project;
    if (project->screen_count < 2) { studio_status(studio, true, "It is the only screen."); return; }
    leave_view(studio);
    char id[48], name[64], end[48], fields[120] = "";
    snprintf(id, sizeof id, "%s", project->screens[project->screen_at].id);
    snprintf(name, sizeof name, "%s", project->screens[project->screen_at].name);
    int lead = 0, set = 0;
    for (int i = 0; i < project_list_count(project->moves); ++i) {
        char *move = project_list_at(project->moves, i);
        if (sj_text_at(move, "to", end, sizeof end) && !strcmp(end, id)) ++lead;
        else if (sj_text_at(move, "from", end, sizeof end) && !strcmp(end, id)) ++lead;
        free(move);
    }
    for (int i = 0; i < project_list_count(project->shared); ++i) {
        char *field = project_list_at(project->shared, i), called[64];
        if (sj_text_at(field, "from.screen", end, sizeof end) && !strcmp(end, id)) {
            if (!sj_text_at(field, "name", called, sizeof called)) sj_text_at(field, "id", called, sizeof called);
            if (!set++) snprintf(fields, sizeof fields, "%s", called);
        }
        free(field);
    }
    if (!project_screen_remove(project, project->screen_at)) { studio_status(studio, true, "It could not be taken away."); return; }
    place_take(studio);
    several(studio)->chosen = -1;
    several(studio)->move_open = false;
    several(studio)->look_due = true;
    edit_record(studio);
    char with[260] = "";
    if (lead) snprintf(with, sizeof with, " %d move%s from it and to it went too.", lead, lead == 1 ? "" : "s");
    if (set) snprintf(with + strlen(with), sizeof with - strlen(with), " %s%s was set there, and keeps what it starts as.", fields, set > 1 ? " and more" : "");
    studio_status(studio, false, "%s is gone.%s Ctrl+Z brings it back.", name, with);
}

static void apply_paper(Studio *studio, void *context) { snprintf(studio->project.background, sizeof studio->project.background, "%s", (const char *)context); }

/* ---- a new move, and its going ---- */

static int move_count(const Studio *studio) { return project_list_count(studio->project.moves); }

/* A key that no move from this screen has: the first letter of where it goes, or another. */
static void free_key(const Project *project, const char *from, const char *name, char out[8])
{
    char used[1200] = " ";
    for (int i = 0; i < project_list_count(project->moves); ++i) {
        char *move = project_list_at(project->moves, i), end[48];
        const bool here = sj_text_at(move, "from", end, sizeof end) && (!strcmp(end, from) || !strcmp(end, "any"));
        for (int k = 0; here && k < PROJECT_STARTS; ++k) {
            char at[32], key[32];
            snprintf(at, sizeof at, "starts.%d.key", k);
            if (sj_text_at(move, at, key, sizeof key) && strlen(used) + strlen(key) + 2 < sizeof used) { strcat(used, key); strcat(used, " "); }
        }
        free(move);
    }
    char tried[128];
    snprintf(tried, sizeof tried, "%sabcdefghijklmnoprstuvwxyz123456789", name);
    for (const char *c = tried; *c; ++c) {
        const char key = (char)(*c >= 'A' && *c <= 'Z' ? *c | 0x20 : *c);
        const char look[4] = {' ', key, ' ', 0};
        if (((key >= 'a' && key <= 'z') || (key >= '1' && key <= '9')) && !strstr(used, look)) { out[0] = key; out[1] = 0; return; }
    }
    snprintf(out, 8, "f12");
}

static bool move_new(Studio *studio, const char *from, const char *to, const char *start)
{
    Several *m = several(studio);
    Project *project = &studio->project;
    if (project->screen_count < 2) { studio_status(studio, true, "A move goes from one screen to another: New screen, in the SCREENS tab, makes a second."); return false; }
    if (move_count(studio) == PROJECT_MOVES) { studio_status(studio, true, "A project holds %d moves, the most it can.", PROJECT_MOVES); return false; }
    char id[48], made[600], key[8];
    int number = move_count(studio) + 1;
    do snprintf(id, sizeof id, "m%d", number++); while (project_list_find(project->moves, id) >= 0 || project_screen_find(project, id) >= 0);
    free_key(project, from, screen_name(project, to), key);
    char own[64];
    snprintf(own, sizeof own, "{\"kind\":\"key\",\"key\":\"%s\"}", key);
    snprintf(made, sizeof made, "{\"id\":\"%s\",\"from\":\"%s\",\"to\":\"%s\",\"starts\":[%s]%s}", id, from, to, start ? start : own,
             strcmp(to, "back") ? ",\"back\":{\"starts\":[{\"kind\":\"key\",\"key\":\"escape\"}]}" : "");
    if (!move_put(studio, move_count(studio), made, "The new move")) return false;
    m->chosen = move_count(studio) - 1;
    m->look_place = 0;
    char did[260];
    snprintf(did, sizeof did, "%s goes to %s%s%s.", screen_name(project, from), screen_name(project, to), start ? "" : " by the key ", start ? "" : key);
    several_did(studio, did);
    return true;
}

static void move_new_here(Studio *studio)
{
    const Project *project = &studio->project;
    const int at = project->screen_at, to = at + 1 < project->screen_count ? at + 1 : 0;
    if (move_new(studio, project->screen_count ? project->screens[at].id : "", project->screens[to].id, NULL)) several(studio)->move_open = true;
}

bool several_move_from_part(Studio *studio, const char *part, const char *event, const char *to)
{
    const Project *project = &studio->project;
    char start[240];
    if (!project->screen_count) return false;
    if (!strcmp(event, "clicked")) snprintf(start, sizeof start, "{\"kind\":\"clicked\",\"part\":\"%s\"}", part);
    else snprintf(start, sizeof start, "{\"kind\":\"used\",\"part\":\"%s\",\"event\":\"%s\"}", part, event);
    return move_new(studio, project->screens[project->screen_at].id, to, start);
}

PartView *several_part_view(const Studio *studio) { return several(studio)->part; }
int several_beside_width(const Studio *studio, int w) { return beside_width(studio, several(studio)->beside, w); }
void several_beside_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h) { beside_paint(studio, several(studio)->beside, ink, x, y, w, h); }
int several_names(Studio *studio, const ArgandKitInk *ink, int x, int y, int room) { return beside_names(studio, several(studio)->beside, ink, x, y, room); }
void several_hidden(Studio *studio, const ArgandKitInk *ink, int mx, int my) { beside_hidden(studio, several(studio)->part, ink, mx, my); }
void several_when_focus(Studio *studio) { part_focus(several(studio)->part); }
void several_when_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    argand_kit_hits_section(&studio->hits, ROWS_SHELF);
    part_paint(studio, several(studio)->part, ink, x, y, w, h);
}

void several_move_open(Studio *studio, int index)
{
    Several *m = several(studio);
    if (index < 0 || index >= move_count(studio)) return;
    several_map_open(studio);
    m->chosen = index;
    m->move_open = m->look_due = true;
    m->look_place = 0;
}

static void move_remove(Studio *studio)
{
    Several *m = several(studio);
    if (m->chosen < 0 || m->chosen >= move_count(studio)) return;
    char *move = project_list_at(studio->project.moves, m->chosen), words[180];
    ends_words(&studio->project, move, " to ", words, sizeof words);
    free(move);
    if (!move_put(studio, m->chosen, NULL, "Remove")) return;
    if (m->chosen >= move_count(studio)) m->chosen = move_count(studio) - 1;
    m->move_open = false;
    m->run = RUN_STILL;
    m->peek = false;
    panel_focus(&m->moves, m->chosen >= 0 ? MAP_MOVE : 0, m->chosen);
    studio_status(studio, false, "The move %s is gone. Ctrl+Z brings it back.", words);
}

/* ---- what it looks like ---- */

static void look_close(Several *m)
{
    argand_scene_project_destroy(m->look);
    m->look = NULL;
    m->look_frame = NULL;
    free(m->look_text);
    m->look_text = NULL;
}

/* The two screens and this one move, as a document of the player. */
static char *look_document(Studio *studio, char from[48], char to[48])
{
    const Project *project = &studio->project;
    Several *m = several(studio);
    char *move = project_list_at(project->moves, m->chosen), *text = NULL;
    if (!move) return NULL;
    sj_text_at(move, "id", m->look_move, sizeof m->look_move);
    sj_text_at(move, "from", from, 48);
    sj_text_at(move, "to", to, 48);
    if (!strcmp(from, "any")) {
        /* From the screen in view, or where that is the one it goes to, from another. */
        int at = project->screen_at;
        if (!strcmp(project->screens[at].id, to)) at = at ? 0 : 1;
        snprintf(from, 48, "%s", project->screens[at].id);
    }
    if (!strcmp(to, "back")) {
        /* Back is where this screen was come to from: the first move that leads here says one. */
        int back = !strcmp(project->screens[0].id, from) ? 1 : 0;
        for (int i = project_list_count(project->moves) - 1; i >= 0; --i) {
            char *other = project_list_at(project->moves, i), end[48];
            if (sj_text_at(other, "to", end, sizeof end) && !strcmp(end, from) && sj_text_at(other, "from", end, sizeof end) && strcmp(end, "any")) back = project_screen_find(project, end);
            free(other);
        }
        snprintf(to, 48, "%s", project->screens[back].id);
    }
    Project *pair = calloc(1, sizeof *pair);
    if (pair && project_copy(pair, project)) {
        bool ok = true;
        for (int i = pair->screen_count - 1; i >= 0 && ok; --i)
            if (strcmp(pair->screens[i].id, from) && strcmp(pair->screens[i].id, to)) ok = project_screen_remove(pair, i);
        pair->opens = project_screen_find(pair, from);
        sj_change(&move, "starts", "[]");
        sj_change(&move, "when", NULL);
        sj_change_text(&move, "from", from);
        sj_change_text(&move, "to", to);
        char *back = sj_get(move, "back");
        if (back && back[0] == '{') sj_change(&move, "back.starts", "[]");
        free(back);
        free(pair->moves);
        pair->moves = NULL;
        if (ok && project_list_put(&pair->moves, 0, move)) text = project_screens_document(pair);
    }
    if (pair) project_clear(pair);
    free(pair);
    free(move);
    return text;
}

static double look_length(Studio *studio, bool back)
{
    char *move = project_list_at(studio->project.moves, several(studio)->chosen), name[64];
    sj_text_at(move, "transition.name", name, sizeof name);
    double us = name[0] ? sj_number_at(move, "transition.durationUs", 400000) : 0;
    char *own = back ? sj_get(move, "back.transition") : NULL;
    if (own) us = !strcmp(own, "null") ? 0 : sj_number_at(own, "durationUs", 400000);
    free(own);
    free(move);
    return us;
}

/* Both screens a moment after they came, so that what comes in by itself is there. */
enum { SETTLED = 1500000 };

static void look_make(Studio *studio)
{
    Several *m = several(studio);
    m->look_due = false;
    if (m->chosen < 0 || m->chosen >= move_count(studio)) { look_close(m); return; }
    char *text = look_document(studio, m->look_from, m->look_to);
    if (text && m->look && m->look_text && !strcmp(text, m->look_text) && m->look_safe == studio->mock_safe) { free(text); return; }
    look_close(m);
    m->look_text = text;
    m->look_safe = studio->mock_safe;
    m->look_why[0] = 0;
    m->look = text ? flow_dress(studio, stage_player(text, m->look_why, sizeof m->look_why)) : NULL;
    m->look_ready = false;
}

/* The player at a place of the way out (or of the way back): made to start again where it is past it. */
static void look_to(Studio *studio, double place, bool turned)
{
    Several *m = several(studio);
    if (!m->look) return;
    const double length = look_length(studio, turned);
    const ArgandTimeUs start = turned ? 2 * (ArgandTimeUs)SETTLED + (ArgandTimeUs)look_length(studio, false) : (ArgandTimeUs)SETTLED;
    const double done = turned ? 1 - place : place;
    const ArgandTimeUs want = start + (ArgandTimeUs)(done * length) + (done >= 1 ? 1 : 0);
    if (m->look_ready && (turned != m->look_turned || want < m->look_at)) {
        argand_scene_project_destroy(m->look);
        m->look = flow_dress(studio, stage_player(m->look_text, m->look_why, sizeof m->look_why));
        m->look_ready = false;
        if (!m->look) return;
    }
    if (!m->look_ready) {
        m->look_ready = true;
        m->look_turned = turned;
        (void)argand_scene_project_advance(m->look, SETTLED, ARGAND_MOTION_FULL);
        (void)argand_scene_project_go(m->look, m->look_move);
        if (turned) {
            (void)argand_scene_project_advance(m->look, SETTLED, ARGAND_MOTION_FULL);
            (void)argand_scene_project_advance(m->look, start, ARGAND_MOTION_FULL);
            (void)argand_scene_project_go(m->look, "back");
        }
        (void)argand_scene_project_advance(m->look, start, ARGAND_MOTION_FULL);
        m->look_at = start;
    }
    if (want > m->look_at) { (void)argand_scene_project_advance(m->look, want, ARGAND_MOTION_FULL); m->look_at = want; }
    if (argand_scene_project_render(m->look, &m->look_frame, NULL) != ARGAND_RESULT_OK) m->look_frame = NULL;
}

static bool has_back(Studio *studio)
{
    char *move = project_list_at(studio->project.moves, several(studio)->chosen), *back = move ? sj_get(move, "back") : NULL;
    const bool yes = back && back[0] == '{';
    free(back);
    free(move);
    return yes;
}

static void play(Studio *studio, Run run)
{
    Several *m = several(studio);
    if (m->chosen < 0 || m->chosen >= move_count(studio)) { studio_status(studio, false, "There is no move to play yet: n makes one."); return; }
    if ((run == RUN_BACK || run == RUN_BOTH) && !has_back(studio)) {
        if (run == RUN_BACK) { studio_status(studio, false, "This move has no way back."); return; }
        run = RUN_OUT;
    }
    m->run = run;
    m->run_from = studio->now;
    /* Where there is no room beside the controls the two real screens are the stage for a moment. */
    m->peek = studio->size.columns < WIDE;
    look_make(studio);
    if (m->look_why[0]) { studio_status(studio, true, "It cannot be shown: %s", m->look_why); m->run = RUN_STILL; m->peek = false; }
    else studio_status(studio, false, m->peek ? "%s to %s. Any key comes back to the panel." : "%s to %s.", screen_name(&studio->project, m->look_from), screen_name(&studio->project, m->look_to));
}

static void run_look(Studio *studio)
{
    Several *m = several(studio);
    const bool shown = (m->map_open || m->move_open) && m->chosen >= 0 && m->chosen < move_count(studio);
    if (!shown) { m->run = RUN_STILL; m->peek = false; if (m->look) look_close(m); return; }
    if (studio->size.columns < WIDE && !m->peek) return;
    if (m->look_due || !m->look) look_make(studio);
    if (!m->look) return;
    bool turned = m->look_place < 0;
    double place = m->look_place;
    if (m->run != RUN_STILL) {
        const bool still = argand_kit_app_reduced();
        const double out = still ? 0 : look_length(studio, false), back = still ? 0 : look_length(studio, true), rest = 400000;
        double t = (double)(studio->now - m->run_from);
        if (m->run == RUN_BOTH) while (t >= out + back + 2 * rest) { t -= out + back + 2 * rest; m->run_from += (ArgandTimeUs)(out + back + 2 * rest); }
        turned = m->run == RUN_BACK || (m->run == RUN_BOTH && t >= out + rest);
        if (m->run == RUN_BOTH && turned) t -= out + rest;
        const double length = turned ? back : out, way = length > 0 ? argand_kit_clamp(t / length, 0, 1) : 1;
        place = turned ? 1 - way : way;
        if (m->run != RUN_BOTH && t >= length + rest) {
            m->run = RUN_STILL;
            /* The panel is back by itself, and no key is needed for it. */
            if (m->peek) studio_status(studio, false, "%s to %s.", screen_name(&studio->project, m->look_from), screen_name(&studio->project, m->look_to));
            m->peek = false;
        }
        m->look_place = place;
    }
    look_to(studio, argand_kit_clamp(place, 0, 1), turned);
}

/* ---- using the whole project ---- */

static void use_close(Several *m)
{
    argand_scene_project_destroy(m->use);
    m->use = NULL;
}

bool several_use(Studio *studio, bool use)
{
    Several *m = several(studio);
    use_close(m);
    if (!use || studio->project.screen_count < 2) return false;
    Project *whole = calloc(1, sizeof *whole);
    char why[240] = "", *text = NULL;
    if (whole && project_copy(whole, &studio->project)) { whole->opens = whole->screen_at; text = project_screens_document(whole); }
    m->use = text ? flow_dress(studio, stage_player(text, why, sizeof why)) : NULL;
    if (m->use) {
        const ArgandSceneFeedOptions clock = stage_clock(0);
        (void)argand_scene_project_set_clock(m->use, clock.wall_seconds, clock.utc_offset_seconds);
    }
    if (whole) project_clear(whole);
    free(whole);
    free(text);
    if (!m->use) { studio_status(studio, true, "The screens cannot be used together: %s", why); return false; }
    m->use_from = studio->now;
    return true;
}

bool several_using(const Studio *studio) { return several(studio)->use != NULL; }

ArgandResult several_dispatch(Studio *studio, const ArgandEvent *event, ArgandByteView text, const ArgandDispatchPolicy *policy, ArgandDispatchResult *out)
{
    return argand_scene_project_dispatch(several(studio)->use, event, text, policy, out);
}
/* What a finger covers, on every screen, and the key of a hint that was pressed, whichever screen is in view after it. */
void several_finger(Studio *studio, ArgandCellSize cells) { (void)argand_scene_project_set_finger_size(several(studio)->use, cells); }
bool several_pressed_key(Studio *studio, ArgandKeyInput *key, ArgandByteView *text) { return argand_scene_project_take_pressed_key(several(studio)->use, key, text); }

ArgandScene *several_scene(const Studio *studio)
{
    ArgandSceneProject *use = several(studio)->use;
    return use ? argand_scene_project_scene(use, argand_scene_project_screen(use)) : NULL;
}

int several_used_screen(const Studio *studio)
{
    const ArgandSceneProject *use = several(studio)->use;
    const char *now = use ? argand_scene_project_screen(use) : NULL;
    for (size_t i = 0; now && i < argand_scene_project_screen_count(use); ++i) if (!strcmp(argand_scene_project_screen_id(use, i), now)) return (int)i;
    return -1;
}

static void run_use(Studio *studio)
{
    Several *m = several(studio);
    ArgandSceneProjectEvent event;
    bool present;
    (void)argand_scene_project_advance(m->use, studio->now - m->use_from, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL);
    /* A move that was asked for and not made is told, or the key would seem to do nothing. */
    while (argand_scene_project_next_event(m->use, &event, &present) == ARGAND_RESULT_OK && present)
        if (event.name.count == strlen("/project/refused") && !memcmp(event.name.data, "/project/refused", event.name.count))
            studio_status(studio, true, "A move was not made: %.*s", (int)(event.payload.count < 200 ? event.payload.count : 200), (const char *)event.payload.data);
    const ArgandFrame *frame;
    if (argand_scene_project_render(m->use, &frame, NULL) == ARGAND_RESULT_OK) studio->frame = frame;
}

void several_frame(Studio *studio)
{
    Several *m = several(studio);
    if (m->use && !studio->interact) use_close(m);
    if (m->use) { run_use(studio); return; }
    beside_frame(studio, m->beside);
    run_look(studio);
    if (m->peek && m->look_frame) { studio->frame = m->look_frame; return; }
    const ArgandFrame *part = part_frame(studio, m->part);
    if (part) studio->frame = part;
}

bool several_peeks(const Studio *studio) { return several(studio)->peek; }

/* ---- the tab of the screens ---- */

static void list_take(Studio *studio, const PanelDone *done);

static void uses_of(Studio *studio, Panel *p, int *line, int x, int w)
{
    const Project *project = &studio->project;
    SjBuffer named = {0};
    int count = 0;
    char *body = project_screen_body(project);
    for (int i = 0; body && i < project_list_count(project->shared); ++i) {
        char *field = project_list_at(project->shared, i), id[64], name[96], path[90];
        sj_text_at(field, "id", id, sizeof id);
        if (!sj_text_at(field, "name", name, sizeof name)) snprintf(name, sizeof name, "%s", id);
        snprintf(path, sizeof path, "\"/shared/%s\"", id);
        if (strstr(body, path)) sj_printf(&named, "%s%s", count++ ? ", " : "", name);
        free(field);
    }
    free(body);
    char *names = sj_take(&named);
    if (count) {
        ++*line;
        panel_say(p, x, (*line)++, w, PANEL_HEAD, "Uses the data");
        char rows[4][240];
        const int n = words_in_lines(names ? names : "", w - 2, rows, 4);
        for (int i = 0; i < n; ++i) panel_say(p, x + 2, (*line)++, w - 2, PANEL_PLAIN, "%s", rows[i]);
    }
    free(names);
}

static void list_build(Studio *studio, int w)
{
    Several *m = several(studio);
    Panel *p = &m->list;
    const Project *project = &studio->project;
    const int x = 1, room = w - 2, count = screens_of(project);
    int line = 0;
    char label[200], right[64];
    panel_begin(p, list_take);
    panel_say(p, x, line++, room, PANEL_HEAD, count > 1 ? "Opens first, then" : "The one screen");
    for (int i = 0; i < count; ++i) {
        const bool here = !project->screen_count || i == project->screen_at;
        const int parts = pieces_on(studio, i);
        snprintf(label, sizeof label, "%d %s", i + 1, project->screen_count ? project->screens[i].name : project->name);
        snprintf(right, sizeof right, "%s%d part%s", project->screen_count && i == project->opens && i ? "first, " : "", parts, parts == 1 ? "" : "s");
        panel_item(p, LIST_SCREEN, i, x, line++, room, here, label, right);
    }
    ++line;
    int at = panel_button(p, LIST_NEW, 0, x, line, "New screen", false);
    at = panel_button(p, LIST_COPY, 0, at, line, "Copy this one", false);
    if (room < 44) { ++line; at = x; }
    if (project->screen_count > 1) at = panel_button(p, LIST_REMOVE, 0, at, line, "Remove", false);
    if (room < 44) { (void)panel_button(p, LIST_MAP, 0, at, line, "Map of the moves", m->map_open); ++line; }
    else (void)panel_button(p, LIST_MAP, 0, at, line++, room < 52 ? "Map" : "Map of the moves", m->map_open);
    (void)panel_button(p, LIST_BRING, 0, x, line++, room < 44 ? "Bring in a saved project" : "Bring in a saved project as a screen", false);
    ++line;
    if (!project->screen_count) {
        char rows[6][240];
        const int n = words_in_lines("A project can have up to 24 screens, with keys, buttons and data that go from one to another.", room, rows, 6);
        for (int i = 0; i < n; ++i) panel_say(p, x, line++, room, PANEL_QUIET, "%s", rows[i]);
        return;
    }
    const Screen *screen = &project->screens[project->screen_at];
    const int values = x + 13, value_w = room - 13;
    panel_say(p, x, line++, room, PANEL_HEAD, "%s", screen->name);
    panel_say(p, x + 1, line, 12, PANEL_QUIET, "Name");
    panel_line(p, LIST_NAME, 0, values, line++, value_w, screen->name, "a name");
    panel_say(p, x + 1, line, 12, PANEL_QUIET, "Opens first");
    panel_tick(p, LIST_OPENS, 0, values, line++, "", project->screen_at == project->opens);
    panel_say(p, x + 1, line, 12, PANEL_QUIET, "On return");
    panel_choice(p, LIST_RETURN, 0, values, line++, value_w, screen->anew ? "From the start" : "As it was left");
    panel_option(p, "As it was left", "left");
    panel_option(p, "From the start", "anew");
    panel_say(p, x + 1, line, 12, PANEL_QUIET, "Background");
    panel_line(p, LIST_PAPER, 0, values, line++, value_w, project->background, "none");
    panel_say(p, x + 1, line, 12, PANEL_QUIET, "In the list");
    at = panel_button(p, LIST_UP, 0, values, line, "Up", false);
    (void)panel_button(p, LIST_DOWN, 0, at, line++, "Down", false);
    for (int coming = 0; coming < 2; ++coming) {
        int n = 0;
        ++line;
        for (int i = 0; i < move_count(studio); ++i) {
            char *move = project_list_at(project->moves, i), from[48], to[48], words[200];
            sj_text_at(move, "from", from, sizeof from);
            sj_text_at(move, "to", to, sizeof to);
            if (!strcmp(coming ? to : from, screen->id) || (!coming && !strcmp(from, "any") && strcmp(to, screen->id))) {
                if (!n++) panel_say(p, x, line++, room, PANEL_HEAD, coming ? "Comes from" : "Goes to");
                starts_words(studio, move, "starts", from, words, sizeof words);
                char text[260];
                const size_t used = several_column(text, sizeof text, screen_name(project, coming ? from : to), 14);
                snprintf(text + used, sizeof text - used, " %s", words);
                panel_item(p, LIST_MOVE, i, x + 1, line++, room - 1, false, text, "");
            }
            char *back = coming ? NULL : sj_get(move, "back");
            if (!coming && back && back[0] == '{' && !strcmp(to, screen->id)) {
                if (!n++) panel_say(p, x, line++, room, PANEL_HEAD, "Goes to");
                starts_words(studio, move, "back.starts", to, words, sizeof words);
                char text[260];
                const size_t used = several_column(text, sizeof text, !strcmp(from, "any") ? "back" : screen_name(project, from), 14);
                snprintf(text + used, sizeof text - used, " %s", words);
                panel_item(p, LIST_MOVE, i, x + 1, line++, room - 1, false, text, "");
            }
            free(back);
            free(move);
        }
        if (!n) { panel_say(p, x, line++, room, PANEL_QUIET, coming ? "No move leads here." : "No move leaves from here."); }
    }
    uses_of(studio, p, &line, x, room);
}

void several_bring(Studio *studio, const Project *other, const char *name)
{
    Project *project = &studio->project;
    leave_view(studio);
    place_keep(studio);
    const int had = screens_of(project), out = other->columns > project->columns || other->rows > project->rows;
    const int came = project_screens_bring(project, other);
    if (!came) { studio_status(studio, true, "%s was not brought in: a project holds %d screens.", name, PROJECT_SCREENS); return; }
    several(studio)->look_due = true;
    studio->rebuild = true;
    edit_record(studio);
    char did[240];
    snprintf(did, sizeof did, "%d screen%s came from %s.", came, came == 1 ? "" : "s", name);
    if (out) snprintf(did + strlen(did), sizeof did - strlen(did), " It was made for %d by %d cells, so parts of it lie outside this one.", other->columns, other->rows);
    several_did(studio, did);
    (void)studio_go_screen(studio, had < project->screen_count ? had : project->screen_count - 1);
}

static void list_take(Studio *studio, const PanelDone *done)
{
    Several *m = several(studio);
    Project *project = &studio->project;
    Screen *screen = &project->screens[project->screen_at];
    switch (done->id) {
    case LIST_SCREEN: (void)studio_go_screen(studio, done->at); break;
    case LIST_NEW: screen_added(studio, false); break;
    case LIST_COPY: screen_added(studio, true); break;
    case LIST_REMOVE: screen_removed(studio); break;
    case LIST_BRING: library_sheet_open(studio); studio->bringing = true; break;
    case LIST_MAP: several_map_open(studio); break;
    case LIST_NAME: {
        char why[200];
        if (!project->screen_count || !strcmp(done->value, screen->name)) break;
        if (!project_name_valid(done->value, why, sizeof why) || strlen(done->value) >= sizeof screen->name) { studio_status(studio, true, "%s", strlen(done->value) >= sizeof screen->name ? "The name is too long." : why); break; }
        snprintf(screen->name, sizeof screen->name, "%s", done->value);
        edit_record(studio);
        break;
    }
    case LIST_OPENS:
        if (done->number > 0) { project->opens = project->screen_at; edit_record(studio); }
        else studio_status(studio, false, "One screen opens first: tick it on another one.");
        break;
    case LIST_RETURN: screen->anew = !strcmp(done->value, "anew"); edit_record(studio); break;
    case LIST_PAPER: {
        const char *digits = done->value + (done->value[0] == '#');
        char paper[12] = "";
        if (done->value[0] && (strlen(digits) != 6 || strspn(digits, "0123456789abcdefABCDEF") != 6)) { studio_status(studio, true, "A background is a colour such as #0c0d16, or nothing."); break; }
        if (done->value[0]) snprintf(paper, sizeof paper, "#%s", digits);
        (void)stage_try(studio, apply_paper, paper, "background");
        break;
    }
    case LIST_UP: case LIST_DOWN: {
        const int was = project->screen_at, now = project_screen_reorder(project, was, done->id == LIST_UP ? -1 : 1);
        if (now != was) edit_record(studio);
        break;
    }
    case LIST_MOVE: m->chosen = done->at; several_map_open(studio); m->move_open = true; break;
    default: break;
    }
}

void several_tab_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    list_build(studio, w);
    argand_kit_hits_section(&studio->hits, ROWS_SHELF);
    panel_paint(studio, &several(studio)->list, ink, x, y, w, h, PANEL_SCREENS, &studio->hits);
}

/* ---- the map ---- */

typedef struct Boxes { int columns, rows, w, h, gap_x, gap_y, x, y, off; } Boxes;

static Boxes boxes_for(int count, int w, int h, int see)
{
    Boxes b = {.w = w >= 96 ? 24 : 18, .gap_x = w >= 96 ? 13 : 12};
    b.columns = (w + b.gap_x) / (b.w + b.gap_x);
    if (b.columns < 1) b.columns = 1;
    if (b.columns > count) b.columns = count;
    b.rows = (count + b.columns - 1) / b.columns;
    static const int sizes[5][2] = {{7, 5}, {6, 4}, {5, 4}, {4, 3}, {4, 2}};
    int k = 0;
    while (k < 4 && b.rows * sizes[k][0] + (b.rows - 1) * sizes[k][1] > h) ++k;
    b.h = sizes[k][0]; b.gap_y = sizes[k][1];
    const int all_w = b.columns * b.w + (b.columns - 1) * b.gap_x, all_h = b.rows * b.h + (b.rows - 1) * b.gap_y;
    b.x = (w - all_w) / 2;
    b.y = all_h < h ? (h - all_h) / 2 : 0;
    if (all_h > h && see >= 0) {
        /* The screen in view is in the part that shows. */
        const int top = see / b.columns * (b.h + b.gap_y);
        b.off = top - (h - b.h) / 2;
        if (b.off < 0) b.off = 0;
        if (b.off > all_h - h) b.off = all_h - h;
    }
    return b;
}

/* Where the box of a screen is; one alone in the last row stands in the middle of it. */
static void box_place(const Boxes *b, int count, int i, int *x, int *y)
{
    const int row = i / b->columns, last = count - row * b->columns;
    int column_at = i % b->columns;
    *x = b->x + column_at * (b->w + b->gap_x);
    if (last < b->columns) *x += (b->columns - last) * (b->w + b->gap_x) / 2;
    *y = b->y + row * (b->h + b->gap_y) - b->off;
}

/* Words that begin a label of a line between two boxes. */
static void link_label(Studio *studio, int a, int b, bool *right, bool *left, int *first, char *out, size_t capacity)
{
    const Project *project = &studio->project;
    int count = 0;
    *right = *left = false;
    *first = -1;
    out[0] = 0;
    for (int i = 0; i < move_count(studio); ++i) {
        char *move = project_list_at(project->moves, i), from[48], to[48];
        sj_text_at(move, "from", from, sizeof from);
        sj_text_at(move, "to", to, sizeof to);
        const int f = project_screen_find(project, from), t = project_screen_find(project, to);
        if ((f == a && t == b) || (f == b && t == a)) {
            char *back = sj_get(move, "back");
            const bool returns = back && back[0] == '{';
            free(back);
            if (f == a || returns) *right = true;
            if (f == b || returns) *left = true;
            if (!count++) {
                char *starts = sj_get(move, "starts"), *start = starts ? sj_get(starts, "0") : NULL, kind[16] = "", key[40];
                *first = i;
                if (start) {
                    sj_text_at(start, "kind", kind, sizeof kind);
                    if (!strcmp(kind, "key") && sj_text_at(start, "key", key, sizeof key)) panel_key_words(key, out, capacity);
                    else start_words(studio, start, from, out, capacity);
                }
                free(start);
                free(starts);
            }
        }
        free(move);
    }
    if (count > 1) { const size_t n = strlen(out); snprintf(out + n, capacity - n, " +%d", count - 1); }
}

static void line_across(const ArgandKitInk *ink, int x, int y, int n, bool right, bool left, const char *label, ArgandRgba line, ArgandRgba text)
{
    const ArgandRgba none = {0, 0, 0, 0};
    for (int i = 0; i < n; ++i) argand_kit_glyph(ink, x + i, y, "\xe2\x94\x80", line, none);
    if (left) argand_kit_glyph(ink, x, y, "\xe2\x97\x80", line, none);
    if (right) argand_kit_glyph(ink, x + n - 1, y, "\xe2\x96\xb6", line, none);
    char shown[80];
    int room = argand_kit_measure(label, 0);
    if (room > n - 4) room = n - 4;
    if (room < 1) return;
    (void)several_column(shown, sizeof shown, label, room);
    const int at = x + (n - room) / 2;
    argand_kit_text(ink, at - 1, y, " ", text);
    argand_kit_clear(ink, at - 1, y, room + 2, 1, argand_kit_now()->deep);
    argand_kit_text(ink, at, y, shown, text);
}

static void line_down(const ArgandKitInk *ink, int x, int y, int n, bool down, bool up, const char *label, int room, ArgandRgba line, ArgandRgba text)
{
    const ArgandRgba none = {0, 0, 0, 0};
    for (int i = 0; i < n; ++i) argand_kit_glyph(ink, x, y + i, "\xe2\x94\x82", line, none);
    if (up) argand_kit_glyph(ink, x, y, "\xe2\x96\xb2", line, none);
    if (down) argand_kit_glyph(ink, x, y + n - 1, "\xe2\x96\xbc", line, none);
    const ArgandKitType words = {.fg = text, .max = room};
    if (room > 3) argand_kit_type(ink, x + 2, y + (n - 1) / 2, label, &words);
}

static void map_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    Several *m = several(studio);
    const Project *project = &studio->project;
    const int count = screens_of(project);
    const ArgandKitInk clip = argand_kit_sub(ink, x, y, w, h);
    const Boxes b = boxes_for(count, w, h, project->screen_count ? project->screen_at : 0);
    char label[240];
    for (int i = 0; i < count; ++i) {
        int bx, by;
        box_place(&b, count, i, &bx, &by);
        /* The lines first: a box lies over where they end. */
        const int beside = i + 1 < count && (i + 1) % b.columns ? i + 1 : -1, under = i + b.columns < count ? i + b.columns : -1;
        for (int k = 0; k < 2 && project->screen_count; ++k) {
            const int other = k ? under : beside;
            bool there, back;
            int first, ox, oy;
            if (other < 0) continue;
            link_label(studio, i, other, &there, &back, &first, label, sizeof label);
            if (first < 0) continue;
            box_place(&b, count, other, &ox, &oy);
            const bool lit = first == m->chosen;
            const ArgandRgba line = lit ? s->c : s->line, text = lit ? s->bright : s->text;
            if (!k) {
                line_across(&clip, bx + b.w, by + b.h / 2, b.gap_x, there, back, label, line, text);
                argand_kit_hits_add(&studio->hits, &clip, bx + b.w, by + b.h / 2, b.gap_x, 1, HIT_MAP_MOVE, first);
            } else {
                const int lx = (bx > ox ? bx : ox) + 4;
                line_down(&clip, lx, by + b.h, b.gap_y, there, back, label, w - lx - 3, line, text);
                argand_kit_hits_add(&studio->hits, &clip, lx, by + b.h, argand_kit_measure(label, 0) + 2, b.gap_y, HIT_MAP_MOVE, first);
            }
        }
        const bool here = !project->screen_count || i == project->screen_at;
        const char *name = project->screen_count ? project->screens[i].name : project->name;
        const ArgandKitFrame edge = {.line = here ? s->c : s->line, .line_to = here ? s->b : argand_kit_mix(s->line, s->c, 0.4)};
        argand_kit_clear(&clip, bx, by, b.w, b.h, here ? s->raised : s->deep);
        argand_kit_frame(&clip, bx, by, b.w, b.h, &edge);
        argand_kit_textf(&clip, bx + 2, by, here ? s->bright : s->dim, " %d%s ", i + 1, !project->screen_count || i == project->opens ? " first" : "");
        const ArgandKitType words = {.fg = here ? s->bright : s->text, .max = b.w - 4};
        argand_kit_type(&clip, bx + 2, by + (b.h > 5 ? 2 : 1), name, &words);
        if (b.h > 3) argand_kit_textf(&clip, bx + 2, by + (b.h > 5 ? 3 : 2), s->dim, pieces_on(studio, i) == 1 ? "%d part" : "%d parts", pieces_on(studio, i));
        argand_kit_hits_add(&studio->hits, &clip, bx, by, b.w, b.h, HIT_MAP_SCREEN, i);
        /* What leads here from anywhere is told at the box itself. */
        for (int k = 0; k < move_count(studio); ++k) {
            char *move = project_list_at(project->moves, k), from[48], to[48], words_of[200];
            const bool any = sj_text_at(move, "from", from, sizeof from) && !strcmp(from, "any") && sj_text_at(move, "to", to, sizeof to) && project->screen_count && !strcmp(to, project->screens[i].id);
            if (any) {
                starts_words(studio, move, "starts", from, words_of, sizeof words_of);
                snprintf(label, sizeof label, "any screen: %s", words_of);
                const bool above = by >= 2, lit = k == m->chosen;
                const ArgandKitType small = {.fg = lit ? s->bright : s->text, .max = b.w + b.gap_x - 3};
                const ArgandRgba none = {0, 0, 0, 0};
                const int ly = above ? by - 1 : by + b.h, lx = bx + b.w / 2 + 2;
                argand_kit_glyph(&clip, lx - 2, ly, above ? "\xe2\x96\xbc" : "\xe2\x96\xb2", lit ? s->c : s->line, none);
                argand_kit_type(&clip, lx, ly, label, &small);
                argand_kit_hits_add(&studio->hits, &clip, lx - 2, ly, argand_kit_measure(label, 0) < small.max ? argand_kit_measure(label, 0) + 2 : small.max + 2, 1, HIT_MAP_MOVE, k);
            }
            free(move);
        }
    }
}

static void moves_take(Studio *studio, const PanelDone *done)
{
    Several *m = several(studio);
    if (done->id == MAP_MOVE) { m->chosen = done->at; m->move_open = true; m->look_due = true; }
    else if (done->id == MAP_NEW) move_new_here(studio);
    else if (done->id == MAP_CHANGE) m->move_open = m->chosen >= 0;
    else if (done->id == MAP_PLAY) play(studio, RUN_OUT);
    else if (done->id == MAP_BACK) play(studio, RUN_BACK);
    else if (done->id == MAP_REMOVE) move_remove(studio);
}

static void moves_build(Studio *studio, int w)
{
    Several *m = several(studio);
    Panel *p = &m->moves;
    const Project *project = &studio->project;
    panel_begin(p, moves_take);
    const int count = move_count(studio), ends = w >= 96 ? 30 : 23, looks = w >= 96 ? 28 : 21, back = w >= 96 ? 16 : 8;
    if (!count) {
        panel_say(p, 1, 0, w - 2, PANEL_QUIET, "%s", project->screen_count > 1 ? "No move yet: n makes one from this screen to the next." : "A move goes to another screen: New screen, in the SCREENS tab, makes one.");
        return;
    }
    for (int i = 0; i < count; ++i) {
        char *move = project_list_at(project->moves, i), words[240], text[600];
        size_t n = (size_t)snprintf(text, sizeof text, "%d ", i + 1);
        ends_words(project, move, " > ", words, sizeof words);
        n += several_column(text + n, sizeof text - n, words, ends);
        text[n++] = ' ';
        char from[48];
        sj_text_at(move, "from", from, sizeof from);
        starts_words(studio, move, "starts", from, words, sizeof words);
        n += several_column(text + n, sizeof text - n, words, w - 6 - ends - looks - back - 3);
        text[n++] = ' ';
        look_words(move, words, sizeof words);
        n += several_column(text + n, sizeof text - n, words, looks);
        text[n++] = ' ';
        back_words(studio, move, words, sizeof words);
        (void)several_column(text + n, sizeof text - n, words, back);
        panel_item(p, MAP_MOVE, i, 1, i, w - 2, i == m->chosen, text, "");
        free(move);
    }
}

/* ---- one move ---- */

static void move_take(Studio *studio, const PanelDone *done);

/* The kinds of start there are, and what a person calls them. A part is on one screen, so not for a move from any. */
static const struct { const char *kind, *words; bool part, source; } start_kinds[] = {
    {"key", "Key is pressed", false, false}, {"used", "Part is used", true, false}, {"clicked", "Part is clicked", true, false},
    {"when", "Data is so", false, false}, {"after", "Time has gone by", false, false}, {"idle", "Nobody does a thing", false, false},
    {"says", "The program says", false, false}, {"arrived", "A source answers", false, true}, {"failed", "A source fails", false, true}, {"webhook", "A webhook is called", false, true}};
enum { START_KINDS = (int)(sizeof start_kinds / sizeof start_kinds[0]) };

static void part_options(Studio *studio, Panel *p, const char *screen)
{
    const Parts *parts = parts_of(studio, screen);
    for (int i = 0; parts && i < parts->count && i < PARTS_SHOWN; ++i) panel_option(p, parts->list[i].name, parts->list[i].id);
}

/* The lines of what starts a move, or its way back. first: the number its controls count from. */
static int starts_build(Studio *studio, Panel *p, const char *starts, int first, const char *screen, int x, int line, int w)
{
    const int count = sj_members(starts), kind_w = w >= 62 ? 24 : 21, rest = x + 2 + kind_w + 1;
    for (int i = 0; i < count; ++i) {
        const int at = first + i, room = w - 2 - kind_w - 1 - 5;
        char name[16], kind[16], word[96], label[120];
        snprintf(name, sizeof name, "%d", i);
        char *start = sj_get(starts, name);
        if (!start) continue;
        sj_text_at(start, "kind", kind, sizeof kind);
        panel_say(p, x, line, 2, PANEL_QUIET, "%d", i + 1);
        const char *words = kind;
        for (int k = 0; k < START_KINDS; ++k) if (!strcmp(start_kinds[k].kind, kind)) words = start_kinds[k].words;
        panel_choice(p, MOVE_KIND, at, x + 2, line, kind_w, words);
        for (int k = 0; k < START_KINDS; ++k)
            if (!(start_kinds[k].part && !strcmp(screen, "any")) && (!start_kinds[k].source || project_list_count(studio->project.connections) || !strcmp(start_kinds[k].kind, kind)))
                panel_option(p, start_kinds[k].words, start_kinds[k].kind);
        (void)panel_button(p, MOVE_LESS, at, x + w - 4, line, "x", false);
        if (!strcmp(kind, "key")) {
            sj_text_at(start, "key", word, sizeof word);
            const Control *key = panel_key(p, MOVE_KEY, at, rest, line, word);
            const int after = rest + (key ? key->w : 8) + 2;
            /* A letter that is typed into a text cannot also go somewhere; a key that types nothing can. */
            if (strchr(word, '+') || (word[0] == 'f' && word[1] >= '1' && word[1] <= '9')) panel_tick(p, MOVE_TYPING, at, after, line, "also while typing", sj_yes_at(start, "whileTyping"));
            else panel_say(p, after, line, x + w - 5 - after, PANEL_QUIET, "press to change");
        } else if (!strcmp(kind, "used") || !strcmp(kind, "clicked")) {
            sj_text_at(start, "part", word, sizeof word);
            part_name(studio, screen, word, label, sizeof label);
            panel_choice(p, MOVE_PART, at, rest, line, room, word[0] ? label : "choose one");
            part_options(studio, p, screen);
            if (kind[0] == 'u') {
                sj_text_at(start, "event", word, sizeof word);
                const char *said = word;
                for (int k = 0; k < PART_EVENTS; ++k) if (!strcmp(part_events[k].event, word)) said = part_events[k].words;
                panel_choice(p, MOVE_EVENT, at, rest, ++line, room, said);
                for (int k = 0; k < PART_EVENTS; ++k) panel_option(p, part_events[k].words, part_events[k].event);
            }
        } else if (!strcmp(kind, "when")) {
            char *is = sj_get(start, "is");
            line = shown_panel(p, &studio->project, MOVE_IS + at * SHOWN_IDS, x + 3, line + 1, w - 4, is, strcmp(screen, "any") && studio->project.screen_count && !strcmp(screen, studio->project.screens[studio->project.screen_at].id));
            free(is);
            panel_say(p, x + 3, line, 12, PANEL_QUIET, "For at least");
            panel_number(p, MOVE_TIME, at, x + 16, line, w - 17 < 40 ? w - 17 : 40, sj_number_at(start, "us", 0) / 1e6, 0, 60, false, "s");
        } else if (!strcmp(kind, "after") || !strcmp(kind, "idle")) panel_number(p, MOVE_TIME, at, rest, line, room, sj_number_at(start, "us", 0) / 1e6, 0.1, 120, false, "s");
        else if (!strcmp(kind, "says") || !strcmp(kind, "webhook")) { sj_text_at(start, "name", word, sizeof word); panel_line(p, MOVE_SAYS, at, rest, line, room, word, "a name"); }
        else {
            sj_text_at(start, "source", word, sizeof word);
            panel_choice(p, MOVE_SOURCE, at, rest, line, room, word);
            for (int k = 0; k < project_list_count(studio->project.connections); ++k) {
                char *source = project_list_at(studio->project.connections, k), id[64], called[64];
                sj_text_at(source, "id", id, sizeof id);
                if (!sj_text_at(source, "name", called, sizeof called)) snprintf(called, sizeof called, "%s", id);
                panel_option(p, called, id);
                free(source);
            }
        }
        ++line;
        free(start);
    }
    if (count < PROJECT_STARTS) (void)panel_button(p, first ? MOVE_MORE_BACK : MOVE_MORE, 0, x + 2, line++, count ? "Add another way" : "Add a way", false);
    return line;
}

static void move_build(Studio *studio, int w, bool wide)
{
    Several *m = several(studio);
    Panel *p = &m->move;
    const Project *project = &studio->project;
    panel_begin(p, move_take);
    char *move = project_list_at(project->moves, m->chosen);
    if (!move) return;
    char from[48], to[48], name[64], label[160];
    sj_text_at(move, "from", from, sizeof from);
    sj_text_at(move, "to", to, sizeof to);
    const int x = 1, room = wide ? 58 : w - 2;
    int line = 0;
    panel_say(p, x, line, 5, PANEL_QUIET, "From");
    panel_choice(p, MOVE_FROM, 0, x + 6, line, room / 2 - 8, screen_name(project, from));
    panel_option(p, "Any screen", "any");
    for (int i = 0; i < project->screen_count; ++i) panel_option(p, project->screens[i].name, project->screens[i].id);
    panel_say(p, x + room / 2, line, 3, PANEL_QUIET, "to");
    panel_choice(p, MOVE_TO, 0, x + room / 2 + 3, line++, room / 2 - 4, screen_name(project, to));
    for (int i = 0; i < project->screen_count; ++i) panel_option(p, project->screens[i].name, project->screens[i].id);
    panel_option(p, "back", "back");
    ++line;
    panel_say(p, x, line++, room, PANEL_HEAD, "What starts it");
    char *starts = sj_get(move, "starts");
    line = starts_build(studio, p, starts, 0, from, x + 1, line, room - 1);
    free(starts);
    char *when = sj_get(move, "when");
    panel_say(p, x, line, 11, PANEL_HEAD, "Only when");
    if (!when) panel_say(p, x + 12, line, 10, PANEL_PLAIN, "always");
    ++line;
    line = shown_panel(p, project, MOVE_WHEN, x + 3, line, room - 4, when, project->screen_count && !strcmp(from, project->screens[project->screen_at].id));
    free(when);
    ++line;
    panel_say(p, x, line++, room, PANEL_HEAD, "How it looks");
    char *look = sj_get(move, "transition");
    sj_text_at(look, "name", name, sizeof name);
    panel_say(p, x + 1, line, 13, PANEL_QUIET, "Transition");
    panel_choice(p, MOVE_LOOK, 0, x + 15, line, 27, name[0] ? name : "at once");
    look_options(p);
    panel_say(p, x + 43, line++, room - 43, PANEL_QUIET, "%d to choose from", (int)argand_window_transition_count());
    line = look_panel(p, MOVE_LOOK, x + 1, line, room - 1, look, "name");
    free(look);
    ++line;
    if (strcmp(to, "back")) {
        char *back = sj_get(move, "back"), *own = back ? sj_get(back, "transition") : NULL, *back_starts = back ? sj_get(back, "starts") : NULL;
        const bool returns = back && back[0] == '{';
        panel_say(p, x, line, 13, PANEL_HEAD, "The way back");
        panel_tick(p, MOVE_RETURNS, 0, x + 15, line++, "it can be gone back", returns);
        if (returns) {
            line = starts_build(studio, p, back_starts, PROJECT_STARTS, to, x + 1, line, room - 1);
            sj_text_at(own, "name", name, sizeof name);
            panel_say(p, x + 1, line, 13, PANEL_QUIET, "Looks");
            panel_choice(p, MOVE_LOOK_BACK, 0, x + 15, line++, 27, !own ? "the same, reversed" : name[0] ? name : "at once");
            panel_option(p, "the same, reversed", "=");
            look_options(p);
            if (own && name[0]) {
                panel_say(p, x + 1, line, 13, PANEL_QUIET, "Takes");
                panel_number(p, MOVE_TAKES_BACK, 0, x + 15, line++, room - 15 < 44 ? room - 15 : 44, sj_number_at(own, "durationUs", 400000) / 1e6, 0.05, 5, false, "s");
            }
        }
        sj_text_at(move, "onReturn", label, sizeof label);
        panel_say(p, x + 1, line, 18, PANEL_QUIET, "The screen left");
        const char *anew = !strcmp(label, "from-the-start") ? "starts again on return" : !strcmp(label, "as-left") ? "stays as it was left" : "as that screen says";
        panel_choice(p, MOVE_ANEW, 0, x + 19, line++, room - 19 < 30 ? room - 19 : 30, anew);
        panel_option(p, "as that screen says", "");
        panel_option(p, "stays as it was left", "as-left");
        panel_option(p, "starts again on return", "from-the-start");
        free(back); free(own); free(back_starts);
        ++line;
    }
    if (!wide) {
        panel_say(p, x, line++, room, PANEL_HEAD, "Look at it");
        int at = panel_button(p, MOVE_PLAY, 0, x + 1, line, "Play", false);
        at = panel_button(p, MOVE_PLAY_BACK, 0, at, line, "Play back", false);
        (void)panel_button(p, MOVE_BOTH, 0, at, line++, "Both, again and again", m->run == RUN_BOTH);
        ++line;
    }
    int at = panel_button(p, MOVE_DONE, 0, x, line, "Done", false);
    (void)panel_button(p, MOVE_REMOVE, 0, at, line++, "Remove this move", false);
    if (!wide) panel_say(p, x, line, room, PANEL_QUIET, "Play closes this panel, shows the two real screens, and opens it again.");
    else {
        /* Beside the controls, under the picture. */
        const int px = x + room + 2, pw = w - room - 5, foot = p->h > 4 ? p->h - 2 : 14, first = p->count;
        panel_number(p, MOVE_PLACE, 0, px, foot - 1, pw, (double)(int)(argand_kit_clamp(m->look_place, 0, 1) * 100 + .5), 0, 100, true, "%");
        int b = panel_button(p, MOVE_PLAY, 0, px, foot, "Play", m->run == RUN_OUT);
        b = panel_button(p, MOVE_PLAY_BACK, 0, b, foot, "Play back", m->run == RUN_BACK);
        (void)panel_button(p, MOVE_BOTH, 0, b, foot, "Both", m->run == RUN_BOTH);
        panel_stay(p, first);
    }
    free(move);
}

/* A start as it begins when its kind is chosen. */
static char *start_new(Studio *studio, const char *kind, const char *screen)
{
    char text[400] = "";
    const Parts *parts = parts_of(studio, screen);
    const char *part = parts && parts->count ? parts->list[0].id : NULL;
    if (!strcmp(kind, "key")) {
        char key[8];
        free_key(&studio->project, screen, "", key);
        snprintf(text, sizeof text, "{\"kind\":\"key\",\"key\":\"%s\"}", key);
    } else if (!strcmp(kind, "used") || !strcmp(kind, "clicked")) {
        if (!part) { studio_status(studio, true, "There is no part on that screen yet."); return NULL; }
        snprintf(text, sizeof text, "{\"kind\":\"%s\",\"part\":\"%s\"%s}", kind, part, kind[0] == 'u' ? ",\"event\":\"activated\"" : "");
    } else if (!strcmp(kind, "when")) snprintf(text, sizeof text, "{\"kind\":\"when\",\"is\":false}");
    else if (!strcmp(kind, "after") || !strcmp(kind, "idle")) snprintf(text, sizeof text, "{\"kind\":\"%s\",\"us\":%d}", kind, kind[0] == 'a' ? 5000000 : 60000000);
    else if (!strcmp(kind, "says") || !strcmp(kind, "webhook")) snprintf(text, sizeof text, "{\"kind\":\"%s\",\"name\":\"go\"}", kind);
    else {
        char *source = project_list_at(studio->project.connections, 0), id[64];
        sj_text_at(source, "id", id, sizeof id);
        free(source);
        snprintf(text, sizeof text, "{\"kind\":\"%s\",\"source\":\"%s\"}", kind, id);
    }
    return sj_dup(text);
}

static void move_take(Studio *studio, const PanelDone *done)
{
    Several *m = several(studio);
    const Project *project = &studio->project;
    char *move = project_list_at(project->moves, m->chosen), path[80], from[48], to[48];
    if (!move) return;
    sj_text_at(move, "from", from, sizeof from);
    sj_text_at(move, "to", to, sizeof to);
    const bool back = done->at >= PROJECT_STARTS;
    const int at = back ? done->at - PROJECT_STARTS : done->at;
    const char *list = back ? "back.starts" : "starts", *screen = back ? to : from;
    bool change = true, show = false;
    snprintf(path, sizeof path, "%s.%d", list, at);
    if (done->held) edits_hold(studio);
    if (done->id >= MOVE_IS && done->id < MOVE_IS + 2 * PROJECT_STARTS * SHOWN_IDS) {
        const int start = (done->id - MOVE_IS) / SHOWN_IDS;
        const bool there = start < PROJECT_STARTS;
        snprintf(path, sizeof path, "%s.%d.is", there ? "starts" : "back.starts", start % PROJECT_STARTS);
        char *is = sj_get(move, path), *now = NULL;
        const char *of = there ? from : to;
        change = shown_take(project, done, MOVE_IS + start * SHOWN_IDS, is, project->screen_count && !strcmp(of, project->screens[project->screen_at].id), &now);
        if (change) sj_change(&move, path, now ? now : "false");
        free(is); free(now);
    } else if (done->id >= MOVE_WHEN && done->id < MOVE_WHEN + SHOWN_IDS) {
        char *when = sj_get(move, "when"), *now = NULL;
        change = shown_take(project, done, MOVE_WHEN, when, project->screen_count && !strcmp(from, project->screens[project->screen_at].id), &now);
        if (change) sj_change(&move, "when", now);
        free(when); free(now);
    } else if (done->id > MOVE_LOOK && done->id < MOVE_LOOK + LOOK_IDS) {
        char *look = sj_get(move, "transition");
        change = look && look_take(done, MOVE_LOOK, &look);
        if (change) sj_change(&move, "transition", look);
        free(look);
        show = !done->held && (done->id == MOVE_LOOK + LOOK_TAKES || done->id == MOVE_LOOK + LOOK_SHAPE);
    } else switch (done->id) {
    case MOVE_FROM: {
        sj_change_text(&move, "from", done->value);
        /* A part is on one screen: a start by one that is not there is none. */
        for (int i = PROJECT_STARTS - 1; i >= 0; --i) {
            char part[64], which[24], kept[32];
            snprintf(which, sizeof which, "starts.%d.part", i);
            snprintf(kept, sizeof kept, "starts.%d", i);
            if (!sj_text_at(move, which, part, sizeof part)) continue;
            const Parts *parts = parts_of(studio, done->value);
            bool there = false;
            for (int k = 0; parts && strcmp(done->value, "any") && k < parts->count; ++k) there |= !strcmp(parts->list[k].id, part);
            if (!there) sj_change(&move, kept, NULL);
        }
        break;
    }
    case MOVE_TO: sj_change_text(&move, "to", done->value); if (!strcmp(done->value, "back")) sj_change(&move, "back", NULL); break;
    case MOVE_KIND: { char *start = start_new(studio, done->value, screen); if (start) sj_change(&move, path, start); else change = false; free(start); break; }
    case MOVE_MORE: case MOVE_MORE_BACK: {
        const bool other = done->id == MOVE_MORE_BACK;
        const char *in = other ? "back.starts" : "starts";
        char *starts = sj_get(move, in), *start = start_new(studio, "key", other ? to : from), where[32];
        if (!starts) sj_change(&move, in, "[]");
        snprintf(where, sizeof where, "%s.%d", in, sj_members(starts));
        if (start) {
            /* A list grows by its text: an entry is added at its end. */
            char *grown = starts ? sj_dup(starts) : sj_dup("[]");
            SjBuffer out = {0};
            if (grown) grown[strlen(grown) - 1] = 0;
            sj_printf(&out, "%s%s", grown ? grown : "[", sj_members(starts) ? "," : "");
            sj_puts(&out, start);
            sj_puts(&out, "]");
            char *next = sj_take(&out);
            if (next) sj_change(&move, in, next);
            free(next); free(grown);
        }
        free(starts); free(start);
        break;
    }
    case MOVE_LESS: sj_change(&move, path, NULL); break;
    case MOVE_KEY: {
        char words[60];
        panel_key_words(done->value, words, sizeof words);
        if (!strcmp(done->value, "ctrl+q") || !strcmp(done->value, "ctrl+c")) { studio_status(studio, true, "%s leaves the program or copies, so a screen never gets it: choose another key.", words); change = false; break; }
        snprintf(path, sizeof path, "%s.%d.key", list, at);
        sj_change_text(&move, path, done->value);
        snprintf(path, sizeof path, "%s.%d.whileTyping", list, at);
        sj_change(&move, path, NULL);
        break;
    }
    case MOVE_TYPING: snprintf(path, sizeof path, "%s.%d.whileTyping", list, at); sj_change(&move, path, done->number > 0 ? "true" : NULL); break;
    case MOVE_PART: snprintf(path, sizeof path, "%s.%d.part", list, at); sj_change_text(&move, path, done->value); break;
    case MOVE_EVENT: snprintf(path, sizeof path, "%s.%d.event", list, at); sj_change_text(&move, path, done->value); break;
    case MOVE_TIME: {
        char kind[16];
        snprintf(path, sizeof path, "%s.%d.kind", list, at);
        sj_text_at(move, path, kind, sizeof kind);
        snprintf(path, sizeof path, "%s.%d.us", list, at);
        if (!strcmp(kind, "when") && done->number <= 0) sj_change(&move, path, NULL);
        else sj_change_number(&move, path, (double)(long long)(done->number * 1e6 + .5));
        break;
    }
    case MOVE_SAYS: snprintf(path, sizeof path, "%s.%d.name", list, at); sj_change_text(&move, path, done->value); break;
    case MOVE_SOURCE: snprintf(path, sizeof path, "%s.%d.source", list, at); sj_change_text(&move, path, done->value); break;
    case MOVE_LOOK: case MOVE_LOOK_BACK: {
        const char *where = done->id == MOVE_LOOK ? "transition" : "back.transition";
        char *was = sj_get(move, where);
        if (done->id == MOVE_LOOK_BACK && !strcmp(done->value, "=")) sj_change(&move, where, NULL);
        else {
            char *look = look_new(done->value, was ? was : "{}", "name");
            /* Nothing said is at once on the way out, and the same reversed on the way back. */
            sj_change(&move, where, done->id == MOVE_LOOK && !done->value[0] ? NULL : look);
            free(look);
        }
        free(was);
        show = true;
        break;
    }
    case MOVE_TAKES_BACK: sj_change_number(&move, "back.transition.durationUs", (double)(long long)(done->number * 1e6 + .5)); break;
    case MOVE_RETURNS: sj_change(&move, "back", done->number > 0 ? "{\"starts\":[{\"kind\":\"key\",\"key\":\"escape\"}]}" : NULL); break;
    case MOVE_ANEW: if (done->value[0]) sj_change_text(&move, "onReturn", done->value); else sj_change(&move, "onReturn", NULL); break;
    default:
        change = false;
        if (done->id == MOVE_PLACE) { m->run = RUN_STILL; m->look_place = done->number / 100; }
        else if (done->id == MOVE_PLAY) play(studio, RUN_OUT);
        else if (done->id == MOVE_PLAY_BACK) play(studio, RUN_BACK);
        else if (done->id == MOVE_BOTH) play(studio, m->run == RUN_BOTH ? RUN_OUT : RUN_BOTH);
        else if (done->id == MOVE_DONE) { m->move_open = false; panel_focus(&m->moves, MAP_MOVE, m->chosen); }
        else if (done->id == MOVE_REMOVE) { free(move); move_remove(studio); return; }
    }
    if (change) {
        const bool kept = move_put(studio, m->chosen, move, "The move");
        /* A look is chosen by looking: it runs in the small picture at once, or over the stage where there is no room for
         * one. A way back is looked at going back. */
        if (kept && show) play(studio, done->id == MOVE_LOOK_BACK ? RUN_BACK : RUN_OUT);
    }
    if (!done->held) edits_release(studio);
    free(move);
}

/* ---- over the stage, or over everything ---- */

bool several_over(const Studio *studio) { const Several *m = several(studio); return (m->map_open || m->move_open || data_on(m->data)) && !m->peek && !studio->interact; }

static void titled(const ArgandKitInk *ink, int x, int y, int w, int h, const char *title)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandKitFrame edge = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.6)};
    argand_kit_clear(ink, x, y, w, h, s->deep);
    argand_kit_frame(ink, x, y, w, h, &edge);
    const ArgandKitType words = {.fg = s->bright, .max = w - 6};
    argand_kit_type(ink, x + 2, y, title, &words);
}

void several_over_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    Several *m = several(studio);
    const ArgandKitStory *s = argand_kit_now();
    const Project *project = &studio->project;
    const bool wide = argand_kit_w(ink) >= WIDE;
    char title[260], ends[180] = "";
    if (data_on(m->data)) {
        const bool all = data_all_on(m->data);
        if (all) snprintf(title, sizeof title, " Every case on %s ", project->screen_count ? project->screens[project->screen_at].name : project->name);
        else snprintf(title, sizeof title, " Data of %s ", project->name);
        titled(ink, x, y, w, h, title);
        const int at = argand_kit_measure(title, 0);
        if (flow_mocking(studio) || all) argand_kit_text(ink, x + 3 + at, y, " MOCK DATA ", s->bad);
        argand_kit_text(ink, x + w - (all ? 11 : 12), y, all ? " Esc back " : " Esc close ", s->dim);
        argand_kit_hits_area(&studio->hits, ink, x, y, w, h, HIT_MAP_AREA, 0);
        if (all) data_all_paint(studio, m->data, ink, x + 1, y + 1, w - 2, h - 2);
        else data_paint(studio, m->data, ink, x + 1, y + 1, w - 2, h - 2);
        return;
    }
    if (m->chosen >= move_count(studio)) m->chosen = move_count(studio) - 1;
    if (m->chosen < 0 && move_count(studio)) m->chosen = 0;
    if (m->chosen < 0) m->move_open = false;
    argand_kit_hits_section(&studio->hits, SECTION_MAP);
    argand_kit_hits_area(&studio->hits, ink, x, y, w, h, HIT_MAP_AREA, 0);
    if (m->chosen >= 0) { char *move = project_list_at(project->moves, m->chosen); ends_words(project, move, " \xe2\x86\x92 ", ends, sizeof ends); free(move); }
    if (!wide && m->move_open) {
        snprintf(title, sizeof title, " %s ", ends);
        titled(ink, x, y, w, h, title);
        move_build(studio, w - 2, false);
        argand_kit_hits_section(&studio->hits, ROWS_MOVE);
        panel_paint(studio, &m->move, ink, x + 1, y + 1, w - 2, h - 2, PANEL_MOVE, &studio->hits);
        return;
    }
    const int moves = move_count(studio), rows = moves < 1 ? 1 : moves;
    if (wide) {
        const int under = m->chosen >= 0 ? (h - 2 > 40 ? 24 : h * 5 / 9) : 0, map_h = h - under;
        const int list_h = rows < 5 ? rows : 5;
        snprintf(title, sizeof title, " Map   %d screen%s, %d move%s ", screens_of(project), screens_of(project) == 1 ? "" : "s", moves, moves == 1 ? "" : "s");
        titled(ink, x, y, w, map_h, title);
        map_paint(studio, ink, x + 2, y + 1, w - 4, map_h - 3 - list_h);
        moves_build(studio, w - 4);
        argand_kit_hits_section(&studio->hits, ROWS_MOVES);
        panel_paint(studio, &m->moves, ink, x + 2, y + map_h - 1 - list_h, w - 4, list_h, PANEL_MOVES, &studio->hits);
        if (under) {
            snprintf(title, sizeof title, " Move %d   %s ", m->chosen + 1, ends);
            titled(ink, x, y + map_h, w, under, title);
            move_build(studio, w - 2, true);
            argand_kit_hits_section(&studio->hits, ROWS_MOVE);
            panel_paint(studio, &m->move, ink, x + 1, y + map_h + 1, w - 2, under - 2, PANEL_MOVE, &studio->hits);
            const int px = x + 62, pw = w - 64, ph = under - 5;
            if (pw > 12 && ph > 4) {
                snprintf(title, sizeof title, " %s to %s, %d%% ", screen_name(project, m->look_from), screen_name(project, m->look_to), (int)(argand_kit_clamp(m->look_place, 0, 1) * 100 + .5));
                titled(ink, px, y + map_h + 1, pw, ph, title);
                /* The whole screen where it is small enough, else its middle. */
                if (m->look_frame) {
                    const int fw = project->columns < pw - 2 ? project->columns : pw - 2, fh = project->rows < ph - 2 ? project->rows : ph - 2;
                    if (project->columns <= pw - 2 && project->rows <= ph - 2) argand_kit_blit(ink, px + 1 + (pw - 2 - fw) / 2, y + map_h + 2 + (ph - 2 - fh) / 2, fw, fh, m->look_frame, 1.0);
                    else argand_kit_thumb(ink, px + 1, y + map_h + 2, pw - 2, ph - 2, m->look_frame, s->deep, 0.0);
                } else if (m->look_why[0]) { const ArgandKitType why = {.fg = s->bad, .max = pw - 4}; argand_kit_type(ink, px + 2, y + map_h + 3, m->look_why, &why); }
            }
        }
        return;
    }
    snprintf(title, sizeof title, " Map of %s   %d screen%s, %d move%s ", project->name, screens_of(project), screens_of(project) == 1 ? "" : "s", moves, moves == 1 ? "" : "s");
    titled(ink, x, y, w, h, title);
    argand_kit_text(ink, x + w - 12, y, " Esc close ", s->dim);
    argand_kit_key_hints(&studio->hits, ink, x + w - 11, y, "Esc close");
    const int list_h = rows < 6 ? rows : 6;
    map_paint(studio, ink, x + 2, y + 1, w - 4, h - 3 - list_h);
    moves_build(studio, w - 2);
    argand_kit_hits_section(&studio->hits, ROWS_MOVES);
    panel_paint(studio, &m->moves, ink, x + 1, y + h - 1 - list_h, w - 2, list_h, PANEL_MOVES, &studio->hits);
}

/* ---- input ---- */

/* The panel that has the keys: a move, the map, or the list while its tab is shown and one of its controls has them. */
static Panel *active(const Studio *studio)
{
    Several *m = several(studio);
    if (studio->interact || m->peek) return NULL;
    if (data_on(m->data)) return data_panel(m->data);
    if (m->move_open) return &m->move;
    if (m->map_open) return &m->moves;
    if (studio->bar_shelf || studio->shelf_typing || studio->bar_placed) return NULL;
    if (studio->bar_when) { Panel *part = part_panel(m->part); return part->focus_id ? part : NULL; }
    return studio->bar_screens && m->list.focus_id ? &m->list : NULL;
}

/* A panel in the bar, beside which the stage goes on: it gives its keys back, and leaves the letters to the stage. */
static bool in_bar(const Studio *studio, const Panel *panel) { return panel == &several(studio)->list || panel == part_panel(several(studio)->part); }

void several_map_open(Studio *studio)
{
    Several *m = several(studio);
    leave_view(studio);
    data_leave(m->data);
    m->map_open = true;
    m->look_due = true;
    if (m->chosen < 0 && move_count(studio)) m->chosen = 0;
    panel_focus(&m->moves, move_count(studio) ? MAP_MOVE : 0, m->chosen);
}

void several_data_open(Studio *studio)
{
    Several *m = several(studio);
    leave_view(studio);
    m->map_open = m->move_open = false;
    data_open(studio, m->data);
}

/* The controls as they are now: more than one key can come between two frames, and the second acts on what the first made. */
static void build_anew(Studio *studio, Panel *panel)
{
    Several *m = several(studio);
    if (panel->w <= 0) return;
    if (panel == &m->move) move_build(studio, panel->w, studio->size.columns >= WIDE);
    else if (panel == &m->moves) moves_build(studio, panel->w);
    else if (panel == &m->list) list_build(studio, panel->w);
    else if (panel == data_panel(m->data)) data_build(studio, m->data, panel->w);
    else part_build(studio, m->part, panel->w);
}

static Panel *panel_at(Several *m, int index)
{
    switch (index) {
    case PANEL_SCREENS: return &m->list;
    case PANEL_MOVES: return &m->moves;
    case PANEL_MOVE: return &m->move;
    case PANEL_PART: return part_panel(m->part);
    case PANEL_DATA: return data_panel(m->data);
    default: return NULL;
    }
}

/* A key is about what Tab has come to: a control of a panel, an option of a list, a move on the map. Tab alone only goes
 * by, and changes nothing that is shown under it (key is false); in an open list it moves the mark of the list itself. */
void several_follow(Studio *studio, bool key)
{
    Several *m = several(studio);
    ArgandNodeId node;
    ArgandFocusStop stop;
    if (studio->interact || m->peek || !argand_tree_focus_stop(studio->tree, &node, &stop) || memcmp(&node, &studio->node, sizeof node) || stop.kind == ARGAND_STOP_KEY) return;
    const int id = (int)stop.id, data = (int)stop.data;
    if (id == HIT_PANEL || id == HIT_PANEL_LIST) {
        const int index = data >> 12;
        Panel *panel = panel_at(m, index);
        if (!panel || (!key && !panel->list)) return;
        if (index == PANEL_MOVE) m->move_open = true;
        if (!panel_follow(panel, id, data) || index != PANEL_MOVES) return;
        m->move_open = false;
        if (panel->focus_id != MAP_MOVE || panel->focus_at == m->chosen) return;
        m->chosen = panel->focus_at;
    } else if (!key) return;
    else if (id == HIT_MAP_MOVE && data != m->chosen) {
        m->move_open = false;
        m->chosen = data;
        panel_focus(&m->moves, MAP_MOVE, data);
    } else {
        if (id != HIT_MAP_MOVE) { panel_focus(&m->list, 0, 0); panel_focus(part_panel(m->part), 0, 0); }
        return;
    }
    m->look_due = true;
    m->look_place = 0;
    m->run = RUN_STILL;
}

/* Tab. True when it goes on from where it is; else what is open has used it, or cannot be left yet. */
bool several_tab(Studio *studio, const ArgandEvent *event)
{
    Several *m = several(studio);
    Panel *panel = active(studio);
    if (m->peek || (panel && panel->waiting)) { (void)several_key(studio, event); return false; }
    return !panel || !panel->typing || panel_keep(studio, panel);
}

void several_list_hits(Studio *studio, const ArgandKitInk *ink)
{
    Several *m = several(studio);
    Panel *const panel = active(studio);
    for (int i = 0; panel && panel->list && i < PANEL_KINDS; ++i) if (panel_at(m, i) == panel) { panel_list_hits(panel, ink, i, &studio->hits); break; }
}

/* While the screens are used the keys are theirs. */
bool several_has_keys(const Studio *studio, const Panel *panel) { return !studio->interact && active(studio) == panel; }
/* Whether what is typed goes into one of them, Enter and Space with it. */
bool several_writes(const Studio *studio) { const Panel *panel = active(studio); return panel && (panel->typing || panel->waiting); }

bool several_key(Studio *studio, const ArgandEvent *event)
{
    Several *m = several(studio);
    several_follow(studio, true);
    const uint32_t key = event->data.key.key, mods = event->data.key.modifiers;
    if (studio->interact) return false;
    if (m->peek) {
        m->peek = false;
        m->run = RUN_STILL;
        /* While looks are stepped through, the next arrow is the next look and not only the way back to the panel. */
        const bool stepping = m->move_open && (m->move.focus_id == MOVE_LOOK || m->move.focus_id == MOVE_LOOK_BACK) && !m->move.list;
        if (!stepping || mods || (key != ARGAND_KEY_LEFT && key != ARGAND_KEY_RIGHT)) return true;
    }
    Panel *panel = active(studio);
    if (!panel) return false;
    if (!panel->focus_id && !in_bar(studio, panel) && (key == ARGAND_KEY_DOWN || key == ARGAND_KEY_UP || key == ARGAND_KEY_TAB)) {
        if (panel == &m->move) panel_focus(panel, MOVE_FROM, 0);
        else if (panel == data_panel(m->data)) data_open(studio, m->data);
        else panel_focus(panel, MAP_MOVE, m->chosen);
        return true;
    }
    if (data_all_on(m->data)) return data_key(studio, m->data, key);
    const bool busy = panel_busy(panel);
    build_anew(studio, panel);
    if (panel_key_event(studio, panel, event)) {
        if (panel == &m->moves && panel->focus_id == MAP_MOVE && panel->focus_at != m->chosen) { m->chosen = panel->focus_at; m->look_due = true; m->look_place = 0; m->run = RUN_STILL; }
        if (panel == data_panel(m->data) && !panel_busy(panel)) data_followed(studio, m->data);
        return true;
    }
    if (busy) return false;
    if (mods & ~(uint32_t)ARGAND_MOD_SHIFT) return false;
    if (in_bar(studio, panel)) return false;
    if (panel == data_panel(m->data)) return data_key(studio, m->data, key);
    /* On the map and in a move these keys are theirs, whatever they are on the stage. */
    switch (key) {
    case 'n': move_new_here(studio); return true;
    case 'p': play(studio, RUN_OUT); return true;
    case 'r': play(studio, RUN_BACK); return true;
    case 's': m->move_open = false; m->map_open = !m->map_open; return true;
    case '<': case ',': (void)studio_go_screen(studio, studio->project.screen_at - 1); return true;
    case '>': case '.': (void)studio_go_screen(studio, studio->project.screen_at + 1); return true;
    case ARGAND_KEY_DELETE: case ARGAND_KEY_BACKSPACE: move_remove(studio); return true;
    case ARGAND_KEY_F2: case '?': return false;
    default: return true;
    }
}

/* Whether a key that types should be left for its text, which comes after it. */
bool several_awaits_text(const Studio *studio, const ArgandEvent *event)
{
    const Panel *panel = active(studio);
    if (!panel || !argand_kit_key_types(event)) return false;
    if (panel->typing || panel->list || panel->waiting) return true;
    /* A digit begins a number. */
    const uint32_t key = event->data.key.key;
    for (int i = 0; panel->focus_id && ((key >= '0' && key <= '9') || key == '-' || key == '.') && i < panel->count; ++i)
        if (panel->controls[i].id == panel->focus_id && panel->controls[i].at == panel->focus_at) return panel->controls[i].kind == CONTROL_NUMBER;
    return false;
}
bool several_typing(const Studio *studio) { const Panel *panel = active(studio); return panel && panel_busy(panel); }
bool several_waits(const Studio *studio) { const Panel *panel = active(studio); return panel && panel->waiting; }
bool several_text(Studio *studio, const char *text, size_t count)
{
    Panel *panel = active(studio);
    return panel && panel_text(studio, panel, text, count);
}

static Panel *panel_of(Studio *studio, const ArgandKitHit *hit)
{
    Several *m = several(studio);
    const int index = hit->data >> 12;
    return panel_at(m, index);
}

bool several_press(Studio *studio, const ArgandKitHit *hit, int x)
{
    Several *m = several(studio);
    if (m->peek) { m->peek = false; m->run = RUN_STILL; return true; }
    switch (hit->id) {
    case HIT_PANEL: case HIT_PANEL_LIST: case HIT_PANEL_AREA: {
        Panel *panel = panel_of(studio, hit);
        if (!panel) return false;
        Panel *const all[PANEL_KINDS] = {&m->list, &m->moves, &m->move, part_panel(m->part), data_panel(m->data)};
        for (int i = 0; i < PANEL_KINDS; ++i) if (all[i] != panel) panel_elsewhere(studio, all[i]);
        /* The one that is pressed has the keys. */
        if (panel == &m->move) m->move_open = true;
        else if (panel == &m->moves) m->move_open = false;
        panel_press(studio, panel, hit, x);
        return true;
    }
    case HIT_MAP_SCREEN: several_elsewhere(studio); (void)studio_go_screen(studio, hit->data); return true;
    case HIT_MAP_MOVE:
        several_elsewhere(studio);
        m->chosen = hit->data;
        m->look_due = true;
        m->look_place = 0;
        panel_focus(&m->moves, MAP_MOVE, m->chosen);
        return true;
    case HIT_MAP_BESIDE: several_elsewhere(studio); beside_hold(studio, m->beside, hit->data); return true;
    case HIT_DATA_CASE: data_case_pick(studio, m->data, hit->data); return true;
    case HIT_MAP_AREA: several_elsewhere(studio); return true;
    default: return false;
    }
}

static Panel *dragging(const Studio *studio)
{
    Several *m = several(studio);
    return data_panel(m->data)->dragging ? data_panel(m->data) : part_panel(m->part)->dragging ? part_panel(m->part) : m->list.dragging ? &m->list : m->moves.dragging ? &m->moves : m->move.dragging ? &m->move : NULL;
}
bool several_drag(Studio *studio, int x) { Panel *panel = dragging(studio); if (panel) panel_drag(studio, panel, x); return panel != NULL; }
bool several_release(Studio *studio, int x) { Panel *panel = dragging(studio); if (panel) panel_release(studio, panel, x); return panel != NULL; }

bool several_wheel(Studio *studio, const ArgandKitHit *hit, int dy)
{
    if (hit->id < HIT_PANEL || hit->id > HIT_PANEL_AREA) return hit->id >= HIT_MAP_AREA && hit->id <= HIT_DATA_CASE;
    Panel *panel = panel_of(studio, hit);
    return panel && panel_wheel(panel, dy);
}

void several_elsewhere(Studio *studio)
{
    Several *m = several(studio);
    panel_elsewhere(studio, &m->list);
    panel_elsewhere(studio, &m->moves);
    panel_elsewhere(studio, &m->move);
    panel_elsewhere(studio, part_panel(m->part));
    panel_elsewhere(studio, data_panel(m->data));
    panel_focus(&m->list, 0, 0);
    panel_focus(part_panel(m->part), 0, 0);
}

/* ---- what Escape leaves ---- */

bool several_control_on(const Studio *studio) { const Panel *panel = active(studio); return panel && panel_busy(panel); }
void several_control_leave(Studio *studio) { panel_cancel(active(studio)); }
bool several_line_on(const Studio *studio) { const Panel *panel = active(studio); return panel && in_bar(studio, panel) && panel->focus_id; }
void several_line_leave(Studio *studio) { panel_focus(active(studio), 0, 0); }
bool several_look_on(const Studio *studio) { return (several(studio)->run != RUN_STILL || part_runs(several(studio)->part)) && !studio->interact; }
void several_look_leave(Studio *studio) { several(studio)->run = RUN_STILL; several(studio)->peek = false; part_still(several(studio)->part); }
bool several_move_on(const Studio *studio) { return several(studio)->move_open && !studio->interact; }
void several_move_leave(Studio *studio)
{
    Several *m = several(studio);
    m->move_open = false;
    panel_focus(&m->moves, MAP_MOVE, m->chosen);
}
bool several_map_on(const Studio *studio) { return several(studio)->map_open && !studio->interact; }
void several_map_leave(Studio *studio) { several(studio)->map_open = false; }
bool several_cases_on(const Studio *studio) { return data_all_on(several(studio)->data) && !studio->interact; }
void several_cases_leave(Studio *studio) { data_all_leave(several(studio)->data); }
bool several_data_on(const Studio *studio) { return data_on(several(studio)->data) && !studio->interact; }
void several_data_leave(Studio *studio) { data_leave(several(studio)->data); }
DataView *several_data_view(const Studio *studio) { return several(studio)->data; }

int several_steps(const Studio *studio, const char *out[8])
{
    const Several *m = several(studio);
    const Panel *panel = active(studio);
    int n = 0;
    if (!panel) return 0;
    if (panel->waiting) { out[n++] = "press the key, escape too"; out[n++] = "a click elsewhere leaves it"; return n; }
    if (panel->list) { out[n++] = "type to find one"; out[n++] = "enter takes it"; return n; }
    if (panel->typing) { out[n++] = "enter keeps what you typed"; return n; }
    if (in_bar(studio, panel)) { out[n++] = "up and down: another line"; out[n++] = "enter changes it"; return n; }
    if (data_all_on(m->data)) { out[n++] = "a click takes the case"; out[n++] = "t next case"; return n; }
    if (panel == data_panel(m->data)) {
        out[n++] = "n new"; out[n++] = "enter change"; out[n++] = "u where it is used"; out[n++] = "x mock data"; out[n++] = "t next case";
        return n;
    }
    if (panel == &m->moves) out[n++] = "enter change";
    out[n++] = "n new move";
    out[n++] = "p play it";
    out[n++] = "r play it back";
    if (panel == &m->moves) { out[n++] = "del remove"; out[n++] = "< > other screen"; }
    return n;
}

/* ---- made and unmade ---- */

bool several_new(Studio *studio)
{
    studio->several = calloc(1, sizeof *studio->several);
    if (!studio->several) return false;
    studio->several->chosen = -1;
    studio->several->part = part_new();
    studio->several->beside = beside_new();
    studio->several->data = data_new();
    if (studio->several->part && studio->several->beside && studio->several->data) return true;
    part_free(studio->several->part);
    beside_free(studio->several->beside);
    data_free(studio->several->data);
    free(studio->several);
    studio->several = NULL;
    return false;
}

void several_forget(Studio *studio)
{
    Several *m = several(studio);
    if (!m) return;
    look_close(m);
    use_close(m);
    part_forget(m->part);
    beside_forget(m->beside);
    data_forget(m->data);
    /* So is its data: nothing that the last one held stands in the next. */
    flow_close(studio);
    free(studio->tables);
    studio->tables = NULL;
    studio->mock_safe = false;
    for (int i = 0; i < PROJECT_SCREENS; ++i) parts_drop(&m->parts[i]);
    m->map_open = m->move_open = m->peek = false;
    m->run = RUN_STILL;
    m->chosen = -1;
    m->place_count = 0;
    m->look_place = 0;
    m->told_wide = project_is_wide(&studio->project);
    panel_cancel(&m->list); panel_cancel(&m->moves); panel_cancel(&m->move);
    panel_focus(&m->list, 0, 0); panel_focus(&m->moves, 0, 0); panel_focus(&m->move, 0, 0);
}

void several_free(Studio *studio)
{
    if (!studio->several) return;
    several_forget(studio);
    part_free(studio->several->part);
    beside_free(studio->several->beside);
    data_free(studio->several->data);
    free(studio->several);
    studio->several = NULL;
}
