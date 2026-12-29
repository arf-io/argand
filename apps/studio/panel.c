/* Panels of controls (panel.h). */
#include "studio.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LIST_ROWS = 12, HIT_BITS = 12 };

/* ---- what is on it ---- */

void panel_begin(Panel *p, PanelTake take)
{
    p->count = p->option_count = p->lines = 0;
    p->take = take;
}

static Control *control(Panel *p, ControlKind kind, int id, int at, int x, int line, int w, const char *label)
{
    static Control beyond;      /* a panel with more than it holds loses the last ones, and nothing else */
    Control *c = p->count < PANEL_CONTROLS ? &p->controls[p->count++] : &beyond;
    *c = (Control){.kind = kind, .id = id, .at = at, .x = x, .line = line, .w = w};
    snprintf(c->label, sizeof c->label, "%s", label ? label : "");
    if (line + 1 > p->lines) p->lines = line + 1;
    return c;
}

void panel_stay(Panel *p, int first)
{
    p->lines = 0;
    for (int i = 0; i < p->count; ++i) {
        p->controls[i].stays = i >= first;
        if (i < first && p->controls[i].line + 1 > p->lines) p->lines = p->controls[i].line + 1;
    }
}

Control *panel_say(Panel *p, int x, int line, int w, PanelTone tone, const char *format, ...)
{
    char text[PANEL_VALUE];
    va_list list;
    va_start(list, format);
    vsnprintf(text, sizeof text, format, list);
    va_end(list);
    Control *c = control(p, CONTROL_TEXT, 0, 0, x, line, w, text);
    c->tone = tone;
    return c;
}

Control *panel_item(Panel *p, int id, int at, int x, int line, int w, bool on, const char *label, const char *right)
{
    Control *c = control(p, CONTROL_ITEM, id, at, x, line, w, label);
    c->on = on;
    snprintf(c->right, sizeof c->right, "%s", right ? right : "");
    return c;
}

Control *panel_choice(Panel *p, int id, int at, int x, int line, int w, const char *label)
{
    Control *c = control(p, CONTROL_CHOICE, id, at, x, line, w, label);
    c->option = p->option_count;
    return c;
}

void panel_option(Panel *p, const char *label, const char *value)
{
    if (!p->count || p->option_count >= PANEL_OPTIONS) return;
    Control *c = &p->controls[p->count - 1];
    PanelOption *o = &p->options[p->option_count];
    snprintf(o->label, sizeof o->label, "%s", label);
    snprintf(o->value, sizeof o->value, "%s", value);
    p->option_count++;
    c->option_count++;
}

Control *panel_number(Panel *p, int id, int at, int x, int line, int w, double number, double low, double high, bool whole, const char *unit)
{
    Control *c = control(p, CONTROL_NUMBER, id, at, x, line, w, "");
    c->number = number; c->low = low; c->high = high; c->whole = whole;
    snprintf(c->hint, sizeof c->hint, "%s", unit ? unit : "");
    return c;
}

Control *panel_line(Panel *p, int id, int at, int x, int line, int w, const char *text, const char *hint)
{
    Control *c = control(p, CONTROL_LINE, id, at, x, line, w, text);
    snprintf(c->hint, sizeof c->hint, "%s", hint ? hint : "");
    return c;
}

Control *panel_key(Panel *p, int id, int at, int x, int line, const char *key)
{
    char words[64];
    panel_key_words(key, words, sizeof words);
    const int n = argand_kit_measure(words, 0) + 4;
    return control(p, CONTROL_KEY, id, at, x, line, n < 7 ? 7 : n, words);
}

Control *panel_tick(Panel *p, int id, int at, int x, int line, const char *label, bool on)
{
    Control *c = control(p, CONTROL_TICK, id, at, x, line, 3 + (label && label[0] ? 1 + argand_kit_measure(label, 0) : 0), label);
    c->on = on;
    return c;
}

int panel_button(Panel *p, int id, int at, int x, int line, const char *label, bool on)
{
    const int w = argand_kit_measure(label, 0) + 2;
    control(p, CONTROL_BUTTON, id, at, x, line, w, label)->on = on;
    return x + w + 1;
}

/* ---- keys by name ---- */

static const char *const key_names[] = {"escape", "enter", "tab", "backspace", "insert", "delete", "home", "end", "page-up",
                                        "page-down", "up", "down", "left", "right", "f1", "f2", "f3", "f4", "f5", "f6", "f7",
                                        "f8", "f9", "f10", "f11", "f12"};
static const char *const key_words[] = {"Esc", "Enter", "Tab", "Backspace", "Insert", "Delete", "Home", "End", "Page Up",
                                        "Page Down", "Up", "Down", "Left", "Right"};
static const struct { const char *name, *words; uint32_t bit; } held_keys[] = {
    {"ctrl", "Ctrl", ARGAND_MOD_CONTROL}, {"alt", "Alt", ARGAND_MOD_ALT}, {"shift", "Shift", ARGAND_MOD_SHIFT},
    {"super", "Super", ARGAND_MOD_SUPER}, {"hyper", "Hyper", ARGAND_MOD_HYPER}, {"meta", "Meta", ARGAND_MOD_META},
};
enum { KEY_NAMES = sizeof key_names / sizeof *key_names, KEY_WORDS = sizeof key_words / sizeof *key_words, HELD_KEYS = sizeof held_keys / sizeof *held_keys };

/* A character that is typed stands for itself: which one, only the text that follows the key says, so a key that types
 * has no name here (panel_text gives it). */
bool panel_key_named(const ArgandEvent *event, char *out, size_t capacity)
{
    if (event->kind != ARGAND_EVENT_KEY || argand_kit_key_types(event)) return false;
    const uint32_t code = event->data.key.key, mods = event->data.key.modifiers;
    char name[8] = "";
    const char *word = NULL;
    if (code >= ARGAND_KEY_ESCAPE && code - ARGAND_KEY_ESCAPE < KEY_NAMES) word = key_names[code - ARGAND_KEY_ESCAPE];
    else if (code == ' ') word = "space";
    else if (code == '/') word = "slash";
    else if (code > ' ' && code < 0x7f) {
        name[0] = (char)(code >= 'A' && code <= 'Z' ? code + 32 : code);
        word = name;
    } else return false;
    size_t n = 0;
    for (size_t i = 0; i < HELD_KEYS; ++i)
        if ((mods & held_keys[i].bit) && n < capacity) n += (size_t)snprintf(out + n, capacity - n, "%s+", held_keys[i].name);
    if (n < capacity) n += (size_t)snprintf(out + n, capacity - n, "%s", word);
    return n < capacity;
}

void panel_key_words(const char *key, char *out, size_t capacity)
{
    if (!capacity) return;
    size_t n = 0;
    out[0] = 0;
    while (key) {
        const char *plus = key[0] ? strchr(key + 1, '+') : NULL;
        if (!plus || !plus[1]) break;
        size_t i = 0;
        while (i < HELD_KEYS && !(strlen(held_keys[i].name) == (size_t)(plus - key) && !strncmp(held_keys[i].name, key, (size_t)(plus - key)))) ++i;
        if (i == HELD_KEYS) break;
        if (n < capacity) n += (size_t)snprintf(out + n, capacity - n, "%s+", held_keys[i].words);
        key = plus + 1;
    }
    if (!key || n >= capacity) return;
    const char *words = key;
    char big[8];
    for (size_t i = 0; i < KEY_NAMES; ++i) if (!strcmp(key_names[i], key)) {
        if (i < KEY_WORDS) words = key_words[i];
        else { snprintf(big, sizeof big, "F%s", key + 1); words = big; }
    }
    if (!strcmp(key, "space")) words = "Space";
    if (!strcmp(key, "slash")) words = "/";
    if (n && key[0] >= 'a' && key[0] <= 'z' && !key[1]) { snprintf(big, sizeof big, "%c", key[0] - 32); words = big; }
    snprintf(out + n, capacity - n, "%s", words);
}

/* ---- the control with the keys ---- */

static bool takes_keys(const Control *c) { return c->kind != CONTROL_TEXT && !c->off; }

static int focused(const Panel *p)
{
    if (!p->focus_id) return -1;
    for (int i = 0; i < p->count; ++i)
        if (takes_keys(&p->controls[i]) && p->controls[i].id == p->focus_id && p->controls[i].at == p->focus_at) return i;
    return -1;
}

static void let_go(Panel *p)
{
    p->list = p->typing = p->waiting = p->typing_all = false;
    p->filter[0] = p->typed[0] = 0;
    p->list_focus = p->list_scroll = 0;
    p->list_followed = (Followed){0};
}

void panel_focus(Panel *p, int id, int at)
{
    if (p->focus_id == id && p->focus_at == at) return;
    let_go(p);
    p->focus_id = id;
    p->focus_at = at;
}

bool panel_busy(const Panel *p) { return p->list || p->typing || p->waiting; }
void panel_cancel(Panel *p) { let_go(p); }

static void done(Studio *studio, Panel *p, const Control *c, const char *value, double number, bool held)
{
    /* A copy: what the owner does with it may build the panel again. */
    char text[PANEL_VALUE];
    snprintf(text, sizeof text, "%s", value ? value : "");
    const PanelDone it = {.kind = c->kind, .id = c->id, .at = c->at, .value = text, .number = number, .held = held};
    if (p->take) p->take(studio, &it);
}

static void number_words(const Control *c, char *out, size_t capacity)
{
    double shown = c->number;
    if (!c->whole) shown = floor(shown * 1000.0 + 0.5) / 1000.0;
    char text[40];
    sj_number_text(shown, text, sizeof text);
    snprintf(out, capacity, c->hint[0] ? "%s %s" : "%s", text, c->hint);
}

static double within(const Control *c, double value)
{
    if (c->whole) value = floor(value + 0.5);
    return value < c->low ? c->low : value > c->high ? c->high : value;
}

/* What was typed is taken, or refused with why. */
static bool typed_take(Studio *studio, Panel *p)
{
    const int i = focused(p);
    if (!p->typing || i < 0) { p->typing = false; return true; }
    const Control c = p->controls[i];
    char text[PANEL_VALUE];
    snprintf(text, sizeof text, "%s", p->typed);
    if (c.kind == CONTROL_NUMBER) {
        char *end = NULL;
        const double value = strtod(text, &end);
        while (end && *end == ' ') ++end;
        if (end == text || !isfinite(value) || (*end && strcmp(end, c.hint))) {
            studio_status(studio, true, "\"%s\" is not a number.", text);
            return false;
        }
        if (value < c.low || value > c.high || (c.whole && value != floor(value))) {
            char low[40], high[40];
            sj_number_text(c.low, low, sizeof low);
            sj_number_text(c.high, high, sizeof high);
            studio_status(studio, true, "It takes %s from %s to %s.", c.whole ? "a whole number" : "a number", low, high);
            return false;
        }
        let_go(p);
        done(studio, p, &c, text, value, false);
        return true;
    }
    let_go(p);
    done(studio, p, &c, text, 0.0, false);
    return true;
}

bool panel_keep(Studio *studio, Panel *p) { return typed_take(studio, p); }

void panel_elsewhere(Studio *studio, Panel *p)
{
    if (p->typing) (void)typed_take(studio, p);
    let_go(p);
}

/* ---- the open list ---- */

/* The options the filter leaves, in order; how many. */
static int left(const Panel *p, const Control *c, int *out, int capacity)
{
    int n = 0;
    for (int i = 0; i < c->option_count && n < capacity; ++i)
        if (!p->filter[0] || studio_text_has(p->options[c->option + i].label, p->filter)) out[n++] = c->option + i;
    return n;
}

static void list_open(Panel *p, const Control *c)
{
    let_go(p);
    p->list = true;
    for (int i = 0; i < c->option_count; ++i) if (!strcmp(p->options[c->option + i].label, c->label)) p->list_focus = i;
}

static void list_pick(Studio *studio, Panel *p, int option)
{
    const int i = focused(p);
    if (i < 0 || option < 0 || option >= p->option_count) return;
    const Control c = p->controls[i];
    char value[PANEL_VALUE];
    snprintf(value, sizeof value, "%s", p->options[option].value);
    let_go(p);
    done(studio, p, &c, value, 0.0, false);
}

/* ---- painting ---- */

static ArgandRgba toned(PanelTone tone)
{
    const ArgandKitStory *s = argand_kit_now();
    switch (tone) {
    case PANEL_QUIET: return s->dim;
    case PANEL_HEAD: return s->bright;
    case PANEL_LIT: return s->c;
    case PANEL_BAD: return s->bad;
    default: return s->text;
    }
}

/* Text in w cells, its end left out with a sign when it is longer. */
static void words(const ArgandKitInk *ink, int x, int y, int w, const char *text, ArgandRgba color)
{
    if (w < 1) return;
    const ArgandKitType type = {.fg = color, .max = w};
    argand_kit_type(ink, x, y, text, &type);
}

static void field(const ArgandKitInk *ink, int x, int y, int w, bool lit)
{
    const ArgandKitStory *s = argand_kit_now();
    argand_kit_clear(ink, x, y, w, 1, lit ? argand_kit_mix(s->raised, s->line, 0.7) : s->raised);
}

static void typed_paint(const Panel *p, const ArgandKitInk *ink, int x, int y, int w)
{
    NameEdit edit = {.all = p->typing_all};
    snprintf(edit.text, sizeof edit.text, "%s", p->typed);
    name_edit_paint(ink, x, y, w, &edit, true);
}

/* How a number's cells are shared: the track, then the number. */
static int track_width(const Control *c)
{
    char text[64];
    number_words(c, text, sizeof text);
    int room = argand_kit_measure(text, 0);
    if (room < 7) room = 7;
    const int w = c->w - room - 1;
    return w < 5 ? 0 : w;
}

static void control_paint(const Panel *p, const ArgandKitInk *ink, const Control *c, int x, int y, bool focus)
{
    const ArgandKitStory *s = argand_kit_now();
    switch (c->kind) {
    case CONTROL_TEXT: words(ink, x, y, c->w, c->label, toned(c->tone)); break;
    case CONTROL_ITEM: {
        if (c->on || focus) argand_kit_fill(ink, x, y, c->w, 1, argand_kit_alpha(c->on ? s->c : s->line, c->on ? 0.22 : 0.5));
        const int right = argand_kit_measure(c->right, 0);
        argand_kit_text(ink, x, y, c->on ? "\xe2\x80\xba" : " ", s->c);
        words(ink, x + 2, y, c->w - 2 - (right ? right + 2 : 0), c->label, c->off ? s->faint : focus || c->on ? s->bright : toned(c->tone));
        if (right) argand_kit_text(ink, x + c->w - 1 - right, y, c->right, s->dim);
        break;
    }
    case CONTROL_CHOICE:
        field(ink, x, y, c->w, focus);
        words(ink, x + 1, y, c->w - 4, c->label, c->off ? s->faint : focus ? s->bright : s->text);
        argand_kit_text(ink, x + c->w - 2, y, "\xe2\x96\xbe", c->off ? s->faint : s->c);
        break;
    case CONTROL_NUMBER: {
        const int w = track_width(c);
        char text[64];
        number_words(c, text, sizeof text);
        if (w) {
            const Slide slide = slide_of(c->whole, true, c->low, c->high, c->number);
            slide_paint(ink, x, y, w, &slide, slide_knob(&slide, c->number, w), true, focus);
        }
        if (focus && p->typing) typed_paint(p, ink, x + (w ? w : -1), y, c->w - w + (w ? 0 : 1));
        else words(ink, x + (w ? w + 1 : 0), y, c->w - (w ? w + 1 : 0), text, focus ? s->bright : s->text);
        break;
    }
    case CONTROL_LINE:
        if (focus && p->typing) { typed_paint(p, ink, x, y, c->w); break; }
        field(ink, x, y, c->w, focus);
        words(ink, x + 1, y, c->w - 2, c->label[0] ? c->label : c->hint, c->off || !c->label[0] ? s->faint : focus ? s->bright : s->text);
        break;
    case CONTROL_KEY: {
        const bool waits = focus && p->waiting;
        argand_kit_fill(ink, x, y, c->w, 1, waits ? argand_kit_alpha(s->c, 0.92) : argand_kit_alpha(focus ? s->line : s->raised, 0.95));
        const char *text = waits ? "press" : c->label[0] ? c->label : "none";
        argand_kit_text(ink, x + (c->w - argand_kit_measure(text, 0)) / 2, y, text, waits ? s->ink : c->label[0] ? s->bright : s->faint);
        break;
    }
    case CONTROL_TICK:
        argand_kit_text(ink, x, y, c->on ? "[x]" : "[ ]", c->off ? s->faint : focus ? s->bright : c->on ? s->c : s->text);
        if (c->label[0]) argand_kit_text(ink, x + 4, y, c->label, c->off ? s->faint : focus ? s->bright : s->text);
        break;
    case CONTROL_BUTTON:
        argand_kit_fill(ink, x, y, c->w, 1, c->on ? argand_kit_alpha(s->c, 0.92) : argand_kit_alpha(focus ? s->line : s->raised, 0.95));
        argand_kit_text(ink, x + 1, y, c->label, c->off ? s->faint : c->on ? s->ink : focus ? s->bright : s->text);
        break;
    }
}

static void list_paint(Panel *p, const ArgandKitInk *ink, const Control *c, int px, int py)
{
    const ArgandKitStory *s = argand_kit_now();
    int rows[PANEL_OPTIONS];
    const int n = left(p, c, rows, PANEL_OPTIONS);
    int width = c->w;
    for (int i = 0; i < c->option_count; ++i) {
        const int cells = argand_kit_measure(p->options[c->option + i].label, 0) + 4;
        if (cells > width) width = cells;
    }
    if (width > p->w - 2) width = p->w - 2;
    int h = n < LIST_ROWS ? n : LIST_ROWS;
    if (h < 1) h = 1;
    /* Under the control where there is room, else over it, else what fits. */
    const int below = p->y + p->h - (py + 1), above = py - p->y;
    const int full = h + 1;
    int y = py + 1;
    if (below < full && above > below) { h = above < full ? above - 1 : h; y = py - h - 1; }
    else if (below < full) h = below - 1;
    if (h < 1) { h = 1; y = p->y; }
    int x = px;
    if (x + width > p->x + p->w) x = p->x + p->w - width;
    if (x < p->x) x = p->x;
    if (p->list_focus > n - 1) p->list_focus = n - 1;
    if (p->list_focus < 0) p->list_focus = 0;
    if (follows(&p->list_followed, p->list_focus, n, h)) {
        if (p->list_scroll > p->list_focus) p->list_scroll = p->list_focus;
        if (p->list_scroll < p->list_focus - h + 1) p->list_scroll = p->list_focus - h + 1;
    }
    if (p->list_scroll > n - h) p->list_scroll = n - h;
    if (p->list_scroll < 0) p->list_scroll = 0;
    p->list_rows = h;
    p->list_x = x; p->list_y = y; p->list_w = width;
    argand_kit_clear(ink, x, y, width, h + 1, argand_kit_mix(s->raised, s->deep, 0.2));
    char top[64];
    if (p->filter[0]) snprintf(top, sizeof top, "%s\xe2\x96\x8f", p->filter);
    else snprintf(top, sizeof top, c->option_count > LIST_ROWS ? "type to find one of %d" : "%d to choose from", c->option_count);
    words(ink, x + 1, y, width - 2, top, p->filter[0] ? s->bright : s->faint);
    if (!n) words(ink, x + 1, y + 1, width - 2, "nothing by that name", s->faint);
    for (int i = 0; i < h && p->list_scroll + i < n; ++i) {
        const int at = p->list_scroll + i, row = y + 1 + i;
        const bool on = at == p->list_focus;
        if (on) argand_kit_fill(ink, x, row, width, 1, argand_kit_alpha(s->c, 0.92));
        words(ink, x + 1, row, width - 3, p->options[rows[at]].label, on ? s->ink : s->text);
    }
    if (p->list_scroll > 0) argand_kit_text(ink, x + width - 1, y + 1, "\xe2\x96\xb4", s->c);
    if (p->list_scroll + h < n) argand_kit_text(ink, x + width - 1, y + h, "\xe2\x96\xbe", s->c);
}

void panel_list_hits(Panel *p, const ArgandKitInk *ink, int index, ArgandKitHits *hits)
{
    const int i = focused(p);
    if (i < 0 || !p->list) return;
    int rows[PANEL_OPTIONS];
    const int n = left(p, &p->controls[i], rows, PANEL_OPTIONS);
    argand_kit_hits_alone(hits, ink);
    argand_kit_hits_area(hits, ink, 0, 0, argand_kit_w(ink), argand_kit_h(ink), HIT_PANEL_AREA, index << HIT_BITS);
    argand_kit_hits_area(hits, ink, p->list_x, p->list_y, p->list_w, p->list_rows + 1, HIT_PANEL_LIST, index << HIT_BITS | 0xfff);
    for (int k = 0; k < n; ++k) {
        const int row = p->list_y + 1 + k - p->list_scroll;
        if (!argand_kit_hits_row(hits, ROWS_CHOICE, &p->list_scroll, row, p->list_y + 1, p->list_rows)) continue;
        argand_kit_hits_add(hits, ink, p->list_x, row, p->list_w, 1, HIT_PANEL_LIST, index << HIT_BITS | k);
        if (k == p->list_focus) argand_kit_hits_chosen(hits, ink);
    }
    argand_kit_hits_section(hits, ROWS_CHOICE);
}

bool panel_follow(Panel *p, int id, int data)
{
    const int at = data & 0xfff;
    if (id == HIT_PANEL_LIST) { if (p->list && at != 0xfff) p->list_focus = at; return false; }
    if (id != HIT_PANEL || at >= p->count || panel_busy(p) || focused(p) == at) return false;
    panel_focus(p, p->controls[at].id, p->controls[at].at);
    return true;
}

void panel_paint(Studio *studio, Panel *p, const ArgandKitInk *ink, int x, int y, int w, int h, int index, ArgandKitHits *hits)
{
    p->x = x; p->y = y; p->w = w; p->h = h;
    const int at = focused(p);
    if (at < 0) let_go(p);          /* the control is gone, and with it what was open on it */
    if (follows(&p->followed, at < 0 ? -1 : p->controls[at].id * 4096 + p->controls[at].at, p->lines, h) && at >= 0 && !p->controls[at].stays) {
        const int line = p->controls[at].line;
        /* The first control brings the heading above it along. */
        if (line < p->scroll) p->scroll = line < 4 ? 0 : line;
        if (line > p->scroll + h - 1) p->scroll = line - h + 1;
    }
    if (p->scroll > p->lines - h) p->scroll = p->lines - h;
    if (p->scroll < 0) p->scroll = 0;
    const int section = hits->section;
    argand_kit_hits_area(hits, ink, x, y, w, h, HIT_PANEL_AREA, index << HIT_BITS);
    for (int i = 0; i < p->count; ++i) {
        const Control *c = &p->controls[i];
        const int row = y + c->line - (c->stays ? 0 : p->scroll);
        /* What stays comes after all that moves by, wherever that is. */
        if (c->stays) argand_kit_hits_section(hits, section + ROWS_STAY);
        if (takes_keys(c) && !c->stays ? !argand_kit_hits_row(hits, section, &p->scroll, row, y, h) : row < y || row >= y + h) continue;
        control_paint(p, ink, c, x + c->x, row, i == at);
        if (!takes_keys(c)) continue;
        argand_kit_hits_add(hits, ink, x + c->x, row, c->w, 1, HIT_PANEL, index << HIT_BITS | i);
        if (i == at && several_has_keys(studio, p)) argand_kit_hits_chosen(hits, ink);
        /* Where on the slider it is pressed matters: by key it is the number that is pressed. */
        if (c->kind == CONTROL_NUMBER && track_width(c)) argand_kit_hits_area(hits, ink, x + c->x, row, track_width(c), 1, HIT_PANEL, index << HIT_BITS | i);
    }
    argand_kit_hits_section(hits, section);
    const ArgandKitStory *s = argand_kit_now();
    if (p->scroll > 0) argand_kit_text(ink, x + w - 1, y, "\xe2\x96\xb4", s->c);
    if (p->scroll + h < p->lines) argand_kit_text(ink, x + w - 1, y + h - 1, "\xe2\x96\xbe", s->c);
    if (at >= 0 && p->list) list_paint(p, ink, &p->controls[at], x + p->controls[at].x, y + p->controls[at].line - p->scroll);
}

/* ---- input ---- */

static void typing_begin(Panel *p, const Control *c, const char *text)
{
    let_go(p);
    p->typing = true;
    if (text) { snprintf(p->typed, sizeof p->typed, "%s", text); return; }
    if (c->kind == CONTROL_NUMBER) sj_number_text(c->number, p->typed, sizeof p->typed);
    else snprintf(p->typed, sizeof p->typed, "%s", c->label);
    p->typing_all = p->typed[0] != 0;
}

/* Enter on a control, or a press on it. */
static void use(Studio *studio, Panel *p, int i)
{
    const Control c = p->controls[i];
    switch (c.kind) {
    case CONTROL_CHOICE: if (p->list) let_go(p); else list_open(p, &c); break;
    case CONTROL_NUMBER: case CONTROL_LINE: if (!p->typing) typing_begin(p, &c, NULL); break;
    case CONTROL_KEY:
        let_go(p);
        p->waiting = true;
        studio_status(studio, false, "Press the key. A click elsewhere leaves it as it is.");
        break;
    case CONTROL_TICK: done(studio, p, &c, "", c.on ? 0.0 : 1.0, false); break;
    case CONTROL_ITEM: case CONTROL_BUTTON: done(studio, p, &c, "", 1.0, false); break;
    default: break;
    }
}

void panel_press(Studio *studio, Panel *p, const ArgandKitHit *hit, int x)
{
    const int data = hit->data & 0xfff;
    if (hit->id == HIT_PANEL_LIST) {
        const int i = focused(p);
        if (i < 0 || !p->list || data == 0xfff) return;
        int rows[PANEL_OPTIONS];
        if (data < left(p, &p->controls[i], rows, PANEL_OPTIONS)) list_pick(studio, p, rows[data]);
        return;
    }
    if (hit->id == HIT_PANEL_AREA || data >= p->count) { panel_elsewhere(studio, p); return; }
    const Control c = p->controls[data];
    const bool same = c.id == p->focus_id && c.at == p->focus_at;
    if (!same) {
        /* What was being typed is taken first, and may change what is on the panel: the press is then for the control
         * of that name, wherever it stands. */
        panel_elsewhere(studio, p);
        panel_focus(p, c.id, c.at);
    }
    if (c.kind == CONTROL_NUMBER) {
        const int w = track_width(&c), from = p->x + c.x;
        if (w && x < from + w) {
            let_go(p);
            p->dragging = true;
            p->drag_x = from; p->drag_w = w; p->drag_from = c.number;
            edits_hold(studio);
            panel_drag(studio, p, x);
            return;
        }
        if (p->typing) { p->typing_all = false; return; }
    }
    if (c.kind == CONTROL_LINE && p->typing) { p->typing_all = false; return; }
    const int i = focused(p);
    if (i >= 0) use(studio, p, i);
}

void panel_drag(Studio *studio, Panel *p, int x)
{
    const int i = focused(p);
    if (!p->dragging || i < 0) return;
    const Control c = p->controls[i];
    const Slide slide = slide_of(c.whole, true, c.low, c.high, p->drag_from);
    const double value = within(&c, slide_value(&slide, p->drag_from, x - p->drag_x, p->drag_w));
    if (value != c.number) {
        p->controls[i].number = value;
        done(studio, p, &c, "", value, true);
    }
}

void panel_release(Studio *studio, Panel *p, int x)
{
    if (!p->dragging) return;
    panel_drag(studio, p, x);
    p->dragging = false;
    const int i = focused(p);
    if (i >= 0) {
        const Control c = p->controls[i];
        done(studio, p, &c, "", c.number, false);
    }
    edits_release(studio);
}

bool panel_wheel(Panel *p, int dy)
{
    if (p->list) {
        p->list_focus += dy;
        return true;                /* kept within the list when it is painted */
    }
    if (p->lines <= p->h) return false;
    p->scroll += dy * 3;
    p->focus_id = 0;                /* the rows stay where the wheel left them */
    let_go(p);
    return true;
}

/* The nearest control on the next line up or down that has one. */
static int beside(const Panel *p, int from, int down)
{
    const Control *c = &p->controls[from];
    int best = -1;
    for (int i = 0; i < p->count; ++i) {
        const Control *o = &p->controls[i];
        if (!takes_keys(o) || (down > 0 ? o->line <= c->line : o->line >= c->line)) continue;
        if (best < 0) { best = i; continue; }
        const Control *b = &p->controls[best];
        const int far = abs(o->line - c->line), was = abs(b->line - c->line);
        if (far < was || (far == was && abs(o->x - c->x) < abs(b->x - c->x))) best = i;
    }
    return best;
}

/* The next one in order that takes keys, round and round. */
static int after(const Panel *p, int from, int step)
{
    for (int n = 1; n <= p->count; ++n) {
        const int i = ((from + step * n) % p->count + p->count) % p->count;
        if (takes_keys(&p->controls[i])) return i;
    }
    return -1;
}

static bool go(Panel *p, int i)
{
    if (i < 0) return true;
    p->focus_id = p->controls[i].id;
    p->focus_at = p->controls[i].at;
    return true;
}

static void key_taken(Studio *studio, Panel *p, const char *key)
{
    const int i = focused(p);
    if (i < 0) { let_go(p); return; }
    if (!strcmp(key, "ctrl+q") || !strcmp(key, "ctrl+c")) {
        studio_status(studio, true, "%s ends the program, so it starts nothing else. Press another key.", !strcmp(key, "ctrl+q") ? "Ctrl+Q" : "Ctrl+C");
        return;
    }
    const Control c = p->controls[i];
    let_go(p);
    done(studio, p, &c, key, 0.0, false);
}

static bool list_key(Studio *studio, Panel *p, const Control *c, const ArgandEvent *event)
{
    const uint32_t code = event->data.key.key;
    int rows[PANEL_OPTIONS];
    const int n = left(p, c, rows, PANEL_OPTIONS);
    if (code == ARGAND_KEY_UP) { if (p->list_focus > 0) --p->list_focus; }
    else if (code == ARGAND_KEY_DOWN) { if (p->list_focus < n - 1) ++p->list_focus; }
    else if (code == ARGAND_KEY_PAGE_UP) p->list_focus = p->list_focus > p->list_rows ? p->list_focus - p->list_rows : 0;
    else if (code == ARGAND_KEY_PAGE_DOWN) p->list_focus = p->list_focus + p->list_rows < n ? p->list_focus + p->list_rows : n - 1;
    else if (code == ARGAND_KEY_HOME) p->list_focus = 0;
    else if (code == ARGAND_KEY_END) p->list_focus = n - 1;
    else if (code == ARGAND_KEY_ENTER) { if (n) list_pick(studio, p, rows[p->list_focus]); }
    else if (code == ARGAND_KEY_TAB) let_go(p);
    else if (code == ARGAND_KEY_BACKSPACE) { text_drop_last(p->filter); p->list_focus = 0; }
    else return argand_kit_key_types(event) ? false : true;     /* its letters come as text */
    if (p->list_focus < 0) p->list_focus = 0;
    return true;
}

static bool typed_key(Studio *studio, Panel *p, const ArgandEvent *event)
{
    const uint32_t code = event->data.key.key;
    if (code == ARGAND_KEY_ENTER) { (void)typed_take(studio, p); return true; }
    if (code == ARGAND_KEY_TAB || code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN) return !typed_take(studio, p);
    if (argand_kit_key_types(event)) return false;
    NameEdit edit = {.all = p->typing_all};
    snprintf(edit.text, sizeof edit.text, "%s", p->typed);
    (void)name_edit_key(&edit, event);
    snprintf(p->typed, sizeof p->typed, "%s", edit.text);
    p->typing_all = edit.all;
    return true;
}

bool panel_key_event(Studio *studio, Panel *p, const ArgandEvent *event)
{
    const int at = focused(p);
    if (at < 0) return false;
    const Control c = p->controls[at];
    const uint32_t code = event->data.key.key, mods = event->data.key.modifiers;
    if (p->waiting) {
        char key[64];
        if (argand_kit_key_types(event)) return false;          /* the text that follows says which character */
        if (panel_key_named(event, key, sizeof key)) key_taken(studio, p, key);
        return true;
    }
    if (p->list) return list_key(studio, p, &c, event);
    if (p->typing && typed_key(studio, p, event)) return true;
    if (p->typing) return false;
    if (mods & (ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META)) return false;
    switch (code) {
    case ARGAND_KEY_UP: return go(p, beside(p, at, -1));
    case ARGAND_KEY_DOWN: return go(p, beside(p, at, 1));
    case ARGAND_KEY_TAB: return go(p, after(p, at, mods & ARGAND_MOD_SHIFT ? -1 : 1));
    case ARGAND_KEY_LEFT: case ARGAND_KEY_RIGHT: {
        const int step = code == ARGAND_KEY_LEFT ? -1 : 1;
        if (c.kind == CONTROL_NUMBER) {
            const Slide slide = slide_of(c.whole, true, c.low, c.high, c.number);
            const double value = within(&c, c.number + step * slide_key(&slide, mods));
            if (value != c.number) done(studio, p, &c, "", value, false);
            return true;
        }
        if (c.kind == CONTROL_CHOICE) {
            int now = -1;
            for (int i = 0; i < c.option_count; ++i) if (!strcmp(p->options[c.option + i].label, c.label)) now = i;
            const int next = now < 0 ? 0 : now + step;
            if (next >= 0 && next < c.option_count) list_pick(studio, p, c.option + next);
            return true;
        }
        for (int i = at + step; i >= 0 && i < p->count && p->controls[i].line == c.line; i += step) if (takes_keys(&p->controls[i])) return go(p, i);
        return true;
    }
    case ARGAND_KEY_ENTER: use(studio, p, at); return true;
    case ' ': if (c.kind == CONTROL_TICK || c.kind == CONTROL_BUTTON) { use(studio, p, at); return true; } return false;
    case ARGAND_KEY_PAGE_UP: case ARGAND_KEY_PAGE_DOWN: {
        const int down = code == ARGAND_KEY_PAGE_DOWN ? 1 : -1;
        int to = at;
        for (int i; (i = beside(p, to, down)) >= 0 && abs(p->controls[i].line - c.line) < p->h; ) to = i;
        return go(p, to);
    }
    default: return false;
    }
}

bool panel_text(Studio *studio, Panel *p, const char *text, size_t count)
{
    const int at = focused(p);
    if (at < 0 || !count) return false;
    const Control c = p->controls[at];
    if (p->waiting) {
        char key[8];
        if (count >= sizeof key) return true;
        memcpy(key, text, count);
        key[count] = 0;
        key_taken(studio, p, !strcmp(key, " ") ? "space" : !strcmp(key, "/") ? "slash" : key);
        return true;
    }
    if (p->list) { field_take(p->filter, sizeof p->filter, text, count); p->list_focus = 0; return true; }
    if (!p->typing) {
        /* A digit begins a number, as on the desk. */
        const bool digit = (text[0] >= '0' && text[0] <= '9') || text[0] == '-' || text[0] == '.';
        if (c.kind != CONTROL_NUMBER || !digit) return false;
        typing_begin(p, &c, "");
    }
    NameEdit edit = {.all = p->typing_all};
    snprintf(edit.text, sizeof edit.text, "%s", p->typed);
    name_edit_text(&edit, text, count);
    snprintf(p->typed, sizeof p->typed, "%s", edit.text);
    p->typing_all = false;
    return true;
}
