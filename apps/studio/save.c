/* A screen's name, and saving it.
 *
 * Saving has one entry, studio_save_asked: the Save button, Ctrl+S and the
 * menu all come here. A screen that has a file is written to it at once; one
 * that has none opens the Save sheet, which asks its name, shows where it
 * will be kept and asks, in the same place, whether the public Gallery may
 * show it. Nothing is written before Save is chosen there.
 *
 * Every save shows: studio_word gives the words that stand by the screen's
 * name in the top bar, and a save puts its time, to the second, in them.
 *
 * What a screen may be called is decided by name_read alone, wherever a name
 * is typed. */
#include "studio.h"

#include <argand/text.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- a name ---------------------------------------------------------- */

static bool blank(uint32_t code)
{
    return code == 0x20 || code == 0x09 || code == 0xa0 || code == 0x1680 || (code >= 0x2000 && code <= 0x200b) || code == 0x202f ||
           code == 0x205f || code == 0x3000;
}

bool name_read(const char *typed, char *name, size_t capacity, char *why, size_t why_capacity)
{
    const bool nothing = !typed[0];
    while (*typed == ' ' || *typed == '\t') ++typed;
    size_t n = strlen(typed);
    while (n && (typed[n - 1] == ' ' || typed[n - 1] == '\t')) --n;
    bool seen = false;
    for (size_t at = 0; at < n;) {
        uint32_t code = 0;
        if (argand_utf8_decode((ArgandByteView){typed, n}, &at, &code) != ARGAND_RESULT_OK) {
            snprintf(why, why_capacity, "That is not text a name can be made of.");
            return false;
        }
        if (!blank(code)) seen = true;
        if (code == '/' || code == '\\') { snprintf(why, why_capacity, "A name cannot hold a slash."); return false; }
        if (project_code_unsafe(code)) { snprintf(why, why_capacity, "That name holds a character that cannot be seen."); return false; }
    }
    if (!seen) { snprintf(why, why_capacity, nothing ? "It needs a name." : "A name needs more than spaces."); return false; }
    if (n >= capacity) { snprintf(why, why_capacity, "That name is too long. Make it shorter."); return false; }
    memcpy(name, typed, n);
    name[n] = 0;
    /* What a project file accepts is the last word, so that what is saved always opens. */
    char reason[160];
    if (!project_name_valid(name, reason, sizeof reason)) { snprintf(why, why_capacity, "A screen cannot be called that."); return false; }
    return true;
}

void name_edit_start(NameEdit *edit, const char *name)
{
    snprintf(edit->text, sizeof edit->text, "%s", name);
    edit->all = edit->text[0] != 0;
}

void name_edit_text(NameEdit *edit, const char *text, size_t count)
{
    if (!count) return;
    if (edit->all) edit->text[0] = 0;
    edit->all = false;
    size_t n = strlen(edit->text);
    for (size_t at = 0; at < count;) {
        const size_t from = at;
        uint32_t code = 0;
        if (argand_utf8_decode((ArgandByteView){text, count}, &at, &code) != ARGAND_RESULT_OK) return;
        if (code == '\n' || code == '\r') return;          /* a pasted name is one line */
        if (code < 0x20) continue;
        if (n + (at - from) >= sizeof edit->text) return;
        memcpy(edit->text + n, text + from, at - from);
        n += at - from;
        edit->text[n] = 0;
    }
}

bool name_edit_key(NameEdit *edit, const ArgandEvent *event)
{
    const uint32_t code = event->data.key.key;
    if ((event->data.key.modifiers & ARGAND_MOD_CONTROL) && code == 'a') { edit->all = edit->text[0] != 0; return true; }
    /* All of it, when it is selected; else the key means what it means elsewhere. */
    if ((event->data.key.modifiers & ARGAND_MOD_CONTROL) && (code == 'c' || code == 'x') && edit->all) {
        if (argand_kit_app_copy(edit->text, strlen(edit->text)) && code == 'x') { edit->text[0] = 0; edit->all = false; }
        return true;
    }
    if (code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT || code == ARGAND_KEY_HOME || code == ARGAND_KEY_END) { edit->all = false; return true; }
    if (code == ARGAND_KEY_BACKSPACE || code == ARGAND_KEY_DELETE) {
        size_t n = strlen(edit->text);
        if (edit->all) n = 0;
        else if (code == ARGAND_KEY_BACKSPACE) {
            while (n > 0 && ((unsigned char)edit->text[n - 1] & 0xc0) == 0x80) --n;
            if (n > 0) --n;
        }
        edit->text[n] = 0;
        edit->all = false;
        return true;
    }
    return false;
}

void name_edit_paint(const ArgandKitInk *ink, int x, int y, int w, const NameEdit *edit, bool focused)
{
    const ArgandKitStory *s = argand_kit_now();
    argand_kit_clear(ink, x, y, w, 1, focused ? argand_kit_mix(s->raised, s->line, 0.5) : s->raised);
    /* Its end, when it is longer than the field: that is where typing goes. */
    const char *shown = edit->text;
    while (*shown && argand_kit_measure(shown, 0) > w - 3) {
        ++shown;
        while (((unsigned char)*shown & 0xc0) == 0x80) ++shown;
    }
    const int n = argand_kit_measure(shown, 0);
    if (focused && edit->all) {
        argand_kit_clear(ink, x + 1, y, n, 1, s->c);
        argand_kit_text(ink, x + 1, y, shown, s->ink);
        return;
    }
    argand_kit_text(ink, x + 1, y, shown, s->bright);
    if (focused) argand_kit_text(ink, x + 1 + n, y, "\xe2\x96\x8f", s->bright);
}

bool studio_rename(Studio *studio, const char *typed)
{
    char name[sizeof studio->project.name], why[160];
    if (!name_read(typed, name, sizeof name, why, sizeof why)) {
        studio_status(studio, true, "%s It is still called %s.", why, studio->project.name);
        return false;
    }
    if (!strcmp(name, studio->project.name)) return true;
    snprintf(studio->project.name, sizeof studio->project.name, "%s", name);
    history_push(&studio->history, &studio->project);
    studio->unsaved = studio->edited = true;
    studio->code_stale = true;
    studio_status(studio, false, studio->library_file[0] && !studio->file_given ? "It is called %s now. The next save renames its file too." : "It is called %s now.", name);
    return true;
}

void naming_start(Studio *studio)
{
    if (studio->naming) { studio->name.all = false; return; }        /* a second click: go on from the end */
    name_edit_start(&studio->name, studio->project.name);
    studio->naming = true;
    studio->editing = studio->shelf_typing = studio->length_focus = studio->length_typing = false;
    studio_status(studio, false, "Type the screen's name. Enter keeps it, Escape leaves it as it was.");
}

bool naming_keep(Studio *studio)
{
    if (!studio->naming) return true;
    if (!studio_rename(studio, studio->name.text)) return false;
    studio->naming = false;
    return true;
}

/* ---- what the top bar says about saving ------------------------------ */

static bool has_file(const Studio *studio) { return studio->file_given || studio->library_file[0]; }

void studio_word(const Studio *studio, char *out, size_t capacity, ArgandRgba *color)
{
    const ArgandKitStory *s = argand_kit_now();
    if (studio->save_failed) { snprintf(out, capacity, "could not save"); *color = s->bad; }
    else if (!has_file(studio)) { snprintf(out, capacity, "not saved yet"); *color = s->warn; }
    else if (studio->unsaved) { snprintf(out, capacity, "changes not saved"); *color = s->warn; }
    else if (studio->saved_time[0]) { snprintf(out, capacity, "saved %s", studio->saved_time); *color = s->good; }
    else { snprintf(out, capacity, "saved"); *color = s->good; }
}

void studio_saved(Studio *studio, bool ok)
{
    studio->save_failed = !ok;
    if (!ok) return;
    const time_t t = time(NULL);
    const struct tm *local = localtime(&t);
    if (!local || !strftime(studio->saved_time, sizeof studio->saved_time, "%H:%M:%S", local)) studio->saved_time[0] = 0;
    studio->saved_at = studio->now;
    studio->save_lit = true;
    studio->unsaved = studio->edited = false;
}

void studio_save_forget(Studio *studio)
{
    studio->save_failed = studio->save_lit = false;
    studio->saved_time[0] = 0;
}

/* ---- asking to save -------------------------------------------------- */

/* The answers to "Show it in the public Gallery?", the one that decides nothing first. */
enum { GALLERY_LATER, GALLERY_YES, GALLERY_NO, GALLERY_ANSWERS };
static const char *const gallery_names[GALLERY_ANSWERS] = {"decide later", "yes", "no"};
static const char *const gallery_kept[GALLERY_ANSWERS] = {"later", "yes", "no"};

static int gallery_of(const Studio *studio)
{
    return !strcmp(studio->project.share, "yes") ? GALLERY_YES : !strcmp(studio->project.share, "no") ? GALLERY_NO : GALLERY_LATER;
}

/* The sheet's fields in the order Tab takes them. */
enum { SAVE_NAME, SAVE_GALLERY, SAVE_SAVE, SAVE_CANCEL, SAVE_FIELDS };

static void sheet_open(Studio *studio, bool copy, bool goes_on)
{
    /* A name another screen has is offered with the next number: a list of three Untitled tells nothing apart. */
    char name[sizeof studio->project.name];
    snprintf(name, sizeof name, "%s", studio->project.name);
    for (int number = 2; library_has(studio, name) && number < 1000; ++number) snprintf(name, sizeof name, "%.*s %d", (int)sizeof name - 6, studio->project.name, number);
    name_edit_start(&studio->save_name, name);
    studio->save_focus = SAVE_NAME;
    studio->save_share = gallery_of(studio);
    studio->save_error[0] = 0;
    studio->save_copy = copy;
    studio->save_goes_on = goes_on;
    studio->want_save = true;
}

/* What is being typed is kept before a save, as Enter would keep it. False when it was refused: nothing is saved then. */
static bool typing_kept(Studio *studio)
{
    studio->status_bad = false;
    (void)naming_keep(studio);
    form_keep(studio);
    timeline_keep(studio);
    if (!studio->status_bad) return true;
    char why[sizeof studio->status];
    snprintf(why, sizeof why, "%s", studio->status);
    studio_status(studio, true, "Not saved: %.200s", why);
    return false;
}

void studio_save_asked(Studio *studio)
{
    if (!typing_kept(studio)) return;
    if (has_file(studio)) (void)studio_save(studio);
    else sheet_open(studio, false, false);
}

void studio_save_as(Studio *studio)
{
    if (typing_kept(studio)) sheet_open(studio, has_file(studio), false);
}

bool studio_save_first(Studio *studio)
{
    if (has_file(studio)) return false;
    sheet_open(studio, false, true);
    return true;
}

bool studio_save_key(Studio *studio, const ArgandEvent *event)
{
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE || event->data.key.key != 's' ||
        !(event->data.key.modifiers & ARGAND_MOD_CONTROL)) return false;
    studio_save_asked(studio);
    return true;
}

/* The screen into the library under a name, with the answer about the Gallery. False, with why on the status line and
 * everything as it was, when it could not be written. */
static bool keep(Studio *studio, const char *name, int gallery, bool copy)
{
    Project *project = &studio->project;
    char old_name[sizeof project->name], old_file[sizeof studio->library_file], old_share[sizeof project->share], old_date[sizeof project->share_date];
    snprintf(old_name, sizeof old_name, "%s", project->name);
    snprintf(old_file, sizeof old_file, "%s", studio->library_file);
    snprintf(old_share, sizeof old_share, "%s", project->share);
    snprintf(old_date, sizeof old_date, "%s", project->share_date);
    const bool old_given = studio->file_given, renamed = strcmp(name, old_name) != 0;
    /* A copy goes to a file of its own. Under the name it already has in the library, it is the same screen. */
    if (copy && (renamed || old_given)) studio->library_file[0] = 0;
    studio->file_given = false;
    snprintf(project->name, sizeof project->name, "%s", name);
    if (gallery == GALLERY_LATER) project->share[0] = project->share_date[0] = 0;
    if (!library_save(studio)) {
        snprintf(project->name, sizeof project->name, "%s", old_name);
        snprintf(studio->library_file, sizeof studio->library_file, "%s", old_file);
        snprintf(project->share, sizeof project->share, "%s", old_share);
        snprintf(project->share_date, sizeof project->share_date, "%s", old_date);
        studio->file_given = old_given;
        return false;
    }
    if (renamed) history_push(&studio->history, project);       /* so that Undo can give the old name back */
    if (gallery != gallery_of(studio)) library_answer(studio, gallery_kept[gallery]);
    return true;
}

/* ---- the Save sheet -------------------------------------------------- */

enum { HIT_SAVE_INSIDE = 1, HIT_SAVE_NAME, HIT_SAVE_GALLERY, HIT_SAVE_BUTTON };

static ArgandResult save_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 120, constraints.rows.bounded ? constraints.rows.max : 40};
    return ARGAND_RESULT_OK;
}

static ArgandResult save_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

/* Where it will be kept, over at most two lines of w cells, the end of a long path kept. */
static int where_lines(char lines[2][200], int w)
{
#ifdef ARGAND_KIT_WEB_PAGE
    (void)w;
    snprintf(lines[0], sizeof lines[0], "this browser");
    snprintf(lines[1], sizeof lines[1], "A copy to download shows at the bottom right.");
    return 2;
#else
    char path[700];
    const char *home = getenv("HOME"), *library = library_path();
    const size_t n = home ? strlen(home) : 0;
    if (n > 1 && !strncmp(library, home, n) && library[n] == '/') snprintf(path, sizeof path, "~%s", library + n);
    else snprintf(path, sizeof path, "%s", library);
    if (w > 199) w = 199;
    const int length = (int)strlen(path);
    if (length <= w) { snprintf(lines[0], sizeof lines[0], "%s", path); return 1; }
    if (length <= 2 * w) {
        snprintf(lines[0], sizeof lines[0], "%.*s", w, path);
        snprintf(lines[1], sizeof lines[1], "%s", path + w);
        return 2;
    }
    snprintf(lines[0], sizeof lines[0], "%.*s\xe2\x80\xa6", w - 1, path);
    snprintf(lines[1], sizeof lines[1], "%s", path + length - w);
    return 2;
#endif
}

static ArgandResult save_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->save_hits);
    argand_kit_glass(&ink, 0, 0, w, h, s->ink, 0.6);
    const int sw = w - 6 < 74 ? w - 6 : 74, sh = 15 < h - 2 ? 15 : h - 2, sx = (w - sw) / 2, sy = (h - sh) / 2;
    const int lx = sx + 3, fx = sx + 13, fw = sx + sw - 3 - fx, tw = sw - 6;
    argand_kit_clear(&ink, sx, sy, sw, sh, s->deep);
    argand_kit_hits_area(&studio->save_hits, &ink, sx, sy, sw, sh, HIT_SAVE_INSIDE, 0);
    const ArgandKitFrame frame = {.line = s->c, .line_to = s->b};
    argand_kit_frame(&ink, sx, sy, sw, sh, &frame);
    const int title = argand_kit_spaced(&ink, lx, sy + 1, studio->save_copy ? "SAVE AS" : "SAVE", s->bright);
    const ArgandKitType sub = {.fg = s->text, .max = tw - title - 3};
    argand_kit_type(&ink, lx + title + 3, sy + 1, studio->save_copy && !studio->file_given ? "a copy, under a name of its own" : "keep this screen in your library", &sub);

    const bool on_name = studio->save_focus == SAVE_NAME;
    argand_kit_text(&ink, lx, sy + 3, "name", on_name ? s->bright : s->text);
    name_edit_paint(&ink, fx, sy + 3, fw, &studio->save_name, on_name);
    argand_kit_hits_add(&studio->save_hits, &ink, sx + 1, sy + 3, sw - 2, 1, HIT_SAVE_NAME, 0);
    if (on_name) argand_kit_hits_chosen(&studio->save_hits, &ink);
    /* Why it cannot be called that, or that another screen already is. */
    const ArgandKitType why = {.fg = studio->save_error[0] ? s->bad : s->warn, .max = fw};
    if (studio->save_error[0]) argand_kit_type(&ink, fx + 1, sy + 4, studio->save_error, &why);
    else if (studio->save_taken) argand_kit_type(&ink, fx + 1, sy + 4, "Another screen has that name. Both are kept.", &why);

    char where[2][200];
    const int lines = where_lines(where, fw - 1);
    argand_kit_text(&ink, lx, sy + 5, "kept in", s->text);
    for (int i = 0; i < lines; ++i) {
        const ArgandKitType path = {.fg = i ? s->text : s->bright, .max = fw - 1};
        argand_kit_type(&ink, fx + 1, sy + 5 + i, where[i], &path);
    }

    const bool on_gallery = studio->save_focus == SAVE_GALLERY;
    argand_kit_text(&ink, lx, sy + 8, "Show it in the public Gallery?", on_gallery ? s->bright : s->text);
    int x = lx;
    for (int i = 0; i < GALLERY_ANSWERS; ++i) {
        char label[40];
        const bool chosen = i == studio->save_share;
        snprintf(label, sizeof label, " %s %s ", chosen ? "\xe2\x97\x8f" : "\xe2\x97\x8b", gallery_names[i]);
        const int n = argand_kit_measure(label, 0);
        if (chosen && on_gallery) argand_kit_fill(&ink, x, sy + 9, n, 1, s->c);
        argand_kit_text(&ink, x, sy + 9, label, chosen ? (on_gallery ? s->ink : s->bright) : s->text);
        argand_kit_hits_add(&studio->save_hits, &ink, x, sy + 9, n, 1, HIT_SAVE_GALLERY, i);
        if (chosen && on_gallery) argand_kit_hits_chosen(&studio->save_hits, &ink);
        x += n + 2;
    }
    const ArgandKitType note = {.fg = s->text, .max = tw};
    argand_kit_type(&ink, lx, sy + 10, studio->save_share == GALLERY_YES
#ifdef ARGAND_KIT_WEB_PAGE
            ? "Saving opens a page where you can send it in."
#else
            ? "Nothing is sent. Share it from the library when you want to."
#endif
            : studio->save_share == GALLERY_NO ? "It stays yours alone. You can change this in DETAILS."
            : "Nothing is sent. You can decide in DETAILS.", &note);

    const int by = sy + sh - 2;
    static const char *const buttons[2] = {"  Save  ", " Cancel "};
    for (int i = 0; i < 2; ++i) {
        const bool focus = studio->save_focus == SAVE_SAVE + i;
        const int bx = lx + i * 10;
        argand_kit_fill(&ink, bx, by, 8, 1, focus ? s->c : s->raised);
        argand_kit_text(&ink, bx, by, buttons[i], focus ? s->ink : s->bright);
        argand_kit_hits_add(&studio->save_hits, &ink, bx, by, 8, 1, HIT_SAVE_BUTTON, i);
        if (focus) argand_kit_hits_chosen(&studio->save_hits, &ink);
    }
    const char *const keys = "enter saves \xc2\xb7 escape cancels";
    const int kw = argand_kit_measure(keys, 0);
    if (lx + 20 + kw <= sx + sw - 3) {
        argand_kit_text(&ink, sx + sw - 3 - kw, by, keys, s->text);
        argand_kit_hits_section(&studio->save_hits, SECTION_KEYS);
        argand_kit_key_hints(&studio->save_hits, &ink, sx + sw - 3 - kw, by, keys);
    }
    return ARGAND_RESULT_OK;
}

void save_cancel(Studio *studio)
{
    studio->save_goes_on = false;        /* the question that asked for it is still there, and still open */
    studio_status(studio, false, "Not saved.");
}

static void sheet_save(Studio *studio)
{
    char name[sizeof studio->project.name];
    if (!name_read(studio->save_name.text, name, sizeof name, studio->save_error, sizeof studio->save_error)) {
        studio->save_focus = SAVE_NAME;
        return;
    }
    if (!keep(studio, name, studio->save_share, studio->save_copy)) {
        snprintf(studio->save_error, sizeof studio->save_error, "%.150s", studio->status);
        return;
    }
    studio->close_save = true;
    if (studio->save_goes_on) {
        studio->save_goes_on = false;
        studio->close_leave = true;
        studio_leave_go(studio);
    }
}

static ArgandResult save_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->consume = true;
    if (studio->close_save) return ARGAND_RESULT_OK;      /* answered already; it goes before the next frame */
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at), on_name = studio->save_focus == SAVE_NAME;
    if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) {     /* left to the host, which pastes */
        reply->consume = !argand_kit_key_pastes(event) && on_name;
        return ARGAND_RESULT_OK;
    }
    const ArgandEvent chord = argand_kit_event_copies(event) ? copying_key(event) : *event;
    event = &chord;
    int button = -1;
    bool changed = false;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        const uint32_t code = event->data.key.key;
        const bool control = (event->data.key.modifiers & ARGAND_MOD_CONTROL) != 0;
        if (argand_kit_key_tabs(event) && !argand_kit_keyboard().tab_off) { reply->consume = false; return ARGAND_RESULT_OK; }
        if (code == ARGAND_KEY_ESCAPE) { studio_escape(studio, event); return ARGAND_RESULT_OK; }
        if (code == ARGAND_KEY_ENTER) button = studio->save_focus == SAVE_CANCEL;
        else if (control && code == 's') button = 0;
        else if (code == ARGAND_KEY_UP || (code == ARGAND_KEY_TAB && (event->data.key.modifiers & ARGAND_MOD_SHIFT)))
            studio->save_focus = (studio->save_focus + SAVE_FIELDS - 1) % SAVE_FIELDS;
        else if (code == ARGAND_KEY_DOWN || code == ARGAND_KEY_TAB) studio->save_focus = (studio->save_focus + 1) % SAVE_FIELDS;
        else if (on_name) changed = name_edit_key(&studio->save_name, event);
        else if (control) (void)0;
        else if (studio->save_focus == SAVE_GALLERY && (code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT || code == ' '))
            studio->save_share = (studio->save_share + (code == ARGAND_KEY_LEFT ? GALLERY_ANSWERS - 1 : 1)) % GALLERY_ANSWERS;
        else if (code == ' ') button = studio->save_focus == SAVE_CANCEL;
        else if (code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT) studio->save_focus = studio->save_focus == SAVE_SAVE ? SAVE_CANCEL : SAVE_SAVE;
        /* A character is typed from the text that follows the key, so the key is left for it. */
        if (on_name && button < 0 && !changed && argand_kit_key_types(event)) reply->consume = false;
    } else if ((event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) && on_name) {
        name_edit_text(&studio->save_name, event->data.text.data, event->data.text.count);
        changed = true;
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && positioned) {
        /* A click beside the sheet is not an answer, and loses nothing that was typed. */
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->save_hits, at.x, at.y);
        ArgandFocusStop stop;
        /* Tab brought the typing to the name already: Enter there saves, as it always does while a name is typed. */
        if (hit && hit->id == HIT_SAVE_NAME && on_name && tab_on(studio, studio->save_node, &stop)) button = 0;
        else if (hit && hit->id == HIT_SAVE_NAME) { if (on_name) studio->save_name.all = false; studio->save_focus = SAVE_NAME; }
        else if (hit && hit->id == HIT_SAVE_GALLERY) { studio->save_share = hit->data; studio->save_focus = SAVE_GALLERY; }
        else if (hit && hit->id == HIT_SAVE_BUTTON) button = hit->data;
    }
    if (changed) { studio->save_error[0] = 0; save_sheet_check(studio); }
    if (button == 0) sheet_save(studio);
    else if (button == 1) { studio->close_save = true; save_cancel(studio); }
    return ARGAND_RESULT_OK;
}

void save_follow(Studio *studio, int id, int data)
{
    if (id == HIT_SAVE_NAME) studio->save_focus = SAVE_NAME;
    else if (id == HIT_SAVE_GALLERY) studio->save_focus = SAVE_GALLERY;
    else if (id == HIT_SAVE_BUTTON) studio->save_focus = SAVE_SAVE + data;
}

void save_sheet_check(Studio *studio)
{
    char name[sizeof studio->project.name], why[160];
    studio->save_taken = name_read(studio->save_name.text, name, sizeof name, why, sizeof why) &&
                         !(studio->library_file[0] && !strcmp(name, studio->project.name)) && library_has(studio, name);
}

const ArgandComponentOps save_ops = {.measure = save_measure, .layout = save_layout, .paint = save_paint, .event = save_event};
