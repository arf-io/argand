/* A panel of controls at places its owner gives: the screens, the map of moves, a move, a condition, the data sheet.
 *
 * Each time it is painted the owner says anew what is on it (panel_begin, then a call for each control), and what a
 * person does to a control comes back through one function of the owner's. The panel keeps what is between: which
 * control has the keys, the list that is open, the value being typed, the key being waited for, the slider that is held. */
#ifndef ARGAND_STUDIO_PANEL_H
#define ARGAND_STUDIO_PANEL_H

#include "kit.h"

#include <stdbool.h>
#include <stdint.h>

struct Studio;
enum { PANEL_CONTROLS = 700, PANEL_OPTIONS = 1600, PANEL_VALUE = 200 };

typedef enum ControlKind {
    CONTROL_TEXT,       /* words, nothing to do */
    CONTROL_ITEM,       /* a line of a list: chosen by a press or Enter */
    CONTROL_CHOICE,     /* one of its options: a list with a filter; Left and Right step */
    CONTROL_NUMBER,     /* a slider with the number after it, which can also be typed */
    CONTROL_LINE,       /* a line of text, typed */
    CONTROL_KEY,        /* a key of the keyboard, set by pressing it */
    CONTROL_TICK,       /* yes or no */
    CONTROL_BUTTON
} ControlKind;

typedef enum PanelTone { PANEL_PLAIN, PANEL_QUIET, PANEL_HEAD, PANEL_LIT, PANEL_BAD } PanelTone;

typedef struct Control {
    ControlKind kind;
    PanelTone tone;
    int id, at;                         /* the owner's: what it is, and of which line of a list */
    int x, line, w;
    char label[PANEL_VALUE];            /* what it says: a CHOICE and a LINE the value as a person reads it */
    char right[64];                     /* ITEM: at the end of the line */
    char hint[64];                      /* LINE: shown while it is empty; NUMBER: the unit */
    double number, low, high;
    bool whole, on, off;                /* on: chosen, ticked or lit; off: shown, and not to be used */
    int option, option_count;           /* CHOICE: its options in the panel's */
    bool stays;                         /* it does not go up and down with the panel: line is counted from the top of what is seen */
} Control;

typedef struct PanelOption { char label[96], value[PANEL_VALUE]; } PanelOption;

/* Whether another row of a list has come into focus since the last picture, or the list has become longer or its room
 * another: then the row in focus is brought into view, and else the list stays where the wheel or Tab left it. */
typedef struct Followed { int focus, count, room; } Followed;
static inline bool follows(Followed *was, int focus, int count, int room)
{
    const bool same = was->focus == focus + 1 && was->count == count && was->room == room;
    *was = (Followed){focus + 1, count, room};
    return !same;
}

/* What was done. value: the option's value, the text typed or the key's name; number: the slider's, 1 and 0 for a
 * tick. held: the slider is still held, or its key still down, and more may come. */
typedef struct PanelDone { ControlKind kind; int id, at; const char *value; double number; bool held; } PanelDone;
typedef void (*PanelTake)(struct Studio *studio, const PanelDone *done);

typedef struct Panel {
    Control controls[PANEL_CONTROLS];
    PanelOption options[PANEL_OPTIONS];
    int count, option_count, lines;
    PanelTake take;
    int focus_id, focus_at;             /* the control with the keys (focus_id 0: none) */
    int scroll;
    Followed followed, list_followed;   /* what was brought into view last: Tab and the wheel look elsewhere without it */
    int x, y, w, h;                     /* where it was last painted */
    /* The open list of a choice: what was typed to find one, the line in focus, the first one shown. */
    bool list;
    char filter[40];
    int list_focus, list_scroll, list_rows;
    int list_x, list_y, list_w;         /* where it was last painted */
    /* A line or a number being typed. */
    bool typing, typing_all;
    char typed[PANEL_VALUE];
    bool waiting;                       /* for a key */
    /* The slider that is held. */
    bool dragging;
    int drag_x, drag_w;
    double drag_from;
} Panel;

/* The hits of every panel; data tells which one and which control. */
enum { HIT_PANEL = 400, HIT_PANEL_LIST, HIT_PANEL_AREA };

void panel_begin(Panel *panel, PanelTake take);
/* The controls from the one numbered first stand where they are, whatever the panel is scrolled to. */
void panel_stay(Panel *panel, int first);
Control *panel_say(Panel *panel, int x, int line, int w, PanelTone tone, const char *format, ...) __attribute__((format(printf, 6, 7)));
Control *panel_item(Panel *panel, int id, int at, int x, int line, int w, bool on, const char *label, const char *right);
Control *panel_choice(Panel *panel, int id, int at, int x, int line, int w, const char *label);
/* An option of the last choice. */
void panel_option(Panel *panel, const char *label, const char *value);
Control *panel_number(Panel *panel, int id, int at, int x, int line, int w, double number, double low, double high, bool whole, const char *unit);
Control *panel_line(Panel *panel, int id, int at, int x, int line, int w, const char *text, const char *hint);
Control *panel_key(Panel *panel, int id, int at, int x, int line, const char *key);
Control *panel_tick(Panel *panel, int id, int at, int x, int line, const char *label, bool on);
/* The column after the button and one blank. */
int panel_button(Panel *panel, int id, int at, int x, int line, const char *label, bool on);

/* Paint it in a rectangle, scrolled so that the control with the keys is there. index is the panel's number in hits; its
 * lines come in the sections from the one the hits are in. */
void panel_paint(struct Studio *studio, Panel *panel, const ArgandKitInk *ink, int x, int y, int w, int h, int index, ArgandKitHits *hits);
/* An open list is over everything: Tab stays in it, and a press elsewhere closes it. Call it when all else was painted. */
void panel_list_hits(Panel *panel, const ArgandKitInk *ink, int index, ArgandKitHits *hits);
/* Tab came to one of its hits, which has the keys then. Whether that was another than before. */
bool panel_follow(Panel *panel, int id, int data);
/* What is typed is taken, as with Enter; false when it cannot be. */
bool panel_keep(struct Studio *studio, Panel *panel);
/* A press on one of its hits; and one elsewhere: what was typed is taken, a list closes, a key is no longer waited for. */
void panel_press(struct Studio *studio, Panel *panel, const ArgandKitHit *hit, int x);
void panel_elsewhere(struct Studio *studio, Panel *panel);
void panel_drag(struct Studio *studio, Panel *panel, int x);
void panel_release(struct Studio *studio, Panel *panel, int x);
bool panel_wheel(Panel *panel, int dy);
/* A key, or typed text, for the control with the keys; whether it was used. */
bool panel_key_event(struct Studio *studio, Panel *panel, const ArgandEvent *event);
bool panel_text(struct Studio *studio, Panel *panel, const char *text, size_t count);
/* Whether something is open that Escape closes first, and close it with nothing changed. */
bool panel_busy(const Panel *panel);
void panel_cancel(Panel *panel);
/* Put the keys on a control, or take them away (id 0). */
void panel_focus(Panel *panel, int id, int at);
/* A key as a scene writes it after /key/ ("ctrl+s", "f3", "b"); false for one that has no name of its own. */
bool panel_key_named(const ArgandEvent *event, char *out, size_t capacity);
/* The same for a person: "Ctrl+S", "Esc", "Space". */
void panel_key_words(const char *key, char *out, size_t capacity);

#endif
