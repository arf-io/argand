/* What Argand Stage has beside the pieces of one screen: conditions built from lines (shown.c), and the list of screens,
 * the map of the moves between them and the panel of one move (moves.c). */
#ifndef ARGAND_STUDIO_SEVERAL_H
#define ARGAND_STUDIO_SEVERAL_H

#include "panel.h"
#include "project.h"

#include <argand/scene.h>

struct Studio;
struct Field;

/* ---- conditions (shown.c) ---- */

enum { SHOWN_LINES = 8, SHOWN_FIELDS = 400, SHOWN_TEXT = 3000 };
typedef enum ShownCompare { SHOWN_ABOVE, SHOWN_AT_LEAST, SHOWN_BELOW, SHOWN_AT_MOST, SHOWN_IS, SHOWN_IS_NOT, SHOWN_KNOWN, SHOWN_UNKNOWN, SHOWN_COMPARES } ShownCompare;

/* A value a condition can ask for: a shared field, or one the screen in view holds among its commands. */
typedef struct ShownField {
    char path[140], name[96], kind[12], unit[16];
    double low, high;
    char *choices;              /* a list of texts, or NULL */
    bool shared;
} ShownField;
typedef struct ShownFields { ShownField list[SHOWN_FIELDS]; int count; } ShownFields;
/* own: with the values of the screen in view. Free what it holds. */
void shown_fields(const Project *project, bool own, ShownFields *out);
void shown_fields_free(ShownFields *fields);

typedef struct ShownLine { char path[140]; ShownCompare compare; char value[200]; /* JSON */ } ShownLine;
typedef struct Shown { ShownLine lines[SHOWN_LINES]; int count; bool any; } Shown;
/* The lines of a condition; false where it was written by hand and is more than lines can say. NULL and "" have none. */
bool shown_read(const char *json, Shown *out);
/* The condition the lines make, or NULL for none; malloc'd. */
char *shown_write(const Shown *shown);
/* In words: "Wind is above 40 and Storm is yes". Without lines "always", and by hand "a condition written by hand". */
void shown_words(const Project *project, const char *json, char *out, size_t capacity);

/* The condition a person begins with: the first value there is to ask for; NULL where there is none. malloc'd. */
char *shown_first(const Project *project, bool own);
/* What the values a condition asks for are now, in sentences with a blank before each. values: {"PATH": value}. */
void shown_now(const Project *project, const char *json, const char *values, char *out, size_t capacity);

/* The controls of a condition, from a line of a panel down; the next free line comes back. They have the ids from id on. */
enum { SHOWN_IDS = 8 };
int shown_panel(Panel *panel, const Project *project, int id, int x, int line, int w, const char *json, bool own);
/* What was done with one of them: true with the condition as it is then (NULL: none), malloc'd, where something changed. */
bool shown_take(const Project *project, const PanelDone *done, int id, const char *json, bool own, char **out);

/* ---- how something comes and goes (look.c) ---- */

/* A transition is an object whose member naming ("name" in a move, "transition" in a part) says which. The controls have
 * the ids from id on; the choice of the transition itself, LOOK_NAME, is the caller's, with look_options and look_new. */
enum { LOOK_NAME, LOOK_TAKES, LOOK_SHAPE, LOOK_BOUNCE, LOOK_BEND, LOOK_SCATTER, LOOK_FOLDS, LOOK_ANCHOR_X, LOOK_ANCHOR_Y, LOOK_SEED, LOOK_DRAWN, LOOK_IDS };
void look_options(Panel *panel);
/* The settings the transition reads, from a line down; the next free line comes back. */
int look_panel(Panel *panel, int id, int x, int line, int w, const char *look, const char *naming);
/* What was done with one of them, in the look. */
bool look_take(const PanelDone *done, int id, char **look);
/* The look a transition begins with, "null" for at once; it takes as long as the one before. malloc'd. */
char *look_new(const char *name, const char *was, const char *naming);

/* ---- what a part gives and takes (given.c) ---- */

/* What a control tells when it is used, and what of it a shared field can hold: take is "text", "value" or "yes-no" (NULL:
 * it only says that it happened), naming makes the name of the field from that of the part. */
typedef struct Gives { const char *ops, *event, *words, *take, *given, *naming; } Gives;
/* The things a kind of part tells, one by one; NULL after the last. And the one of an event and a take. */
const Gives *gives_at(const char *op, int index);
const Gives *gives_of(const char *event, const char *take);
/* The id of the screen in view. */
const char *given_screen(const Project *project);
/* The shared field that a part sets with it, or -1; and the same field, made where there is none (-1: refused, and said). */
int given_field(const Project *project, const char *screen, const char *part, const char *event, const char *take);
int given_share(struct Studio *studio, const char *screen, const char *part, const char *called, const Gives *what);

/* A shared field as the value of an option: with words round it, decimals (-1: as many as it has) and what stands there
 * while it has no value, where the option is a text. */
/* A table goes to a list of the part (tables.h): all of it, or one column of it. */
typedef struct Given { char field[64], column[64], before[80], after[80], missing[80]; int decimals; bool has_missing, listed; } Given;
bool given_fits(const struct Field *target, const char *kind);
/* Whether the value of an option is one; and that value, malloc'd, NULL where the field does not fit the option. */
bool given_read(const char *json, Given *out);
char *given_write(const Project *project, const Given *given, const struct Field *target);
void given_words(const Project *project, const Given *given, char *out, size_t capacity);
/* Everything an option can take: the shared fields that fit it, and what the parts of the other screens give. Choosing one of
 * those makes the field that part sets. */
int given_options(struct Studio *studio, const struct Field *target, void (*add)(void *context, const char *label, const char *value), void *context);
bool given_take(struct Studio *studio, const char *value, Given *given);
/* How often a shared field is used, by the parts of all the screens, the moves and the other fields; and where, in words. */
int given_uses(struct Studio *studio, const char *field, char *where, size_t capacity);

/* The number of each panel, in its hits. */
enum { PANEL_SCREENS = 0, PANEL_MOVES, PANEL_MOVE, PANEL_PART, PANEL_DATA, PANEL_KINDS };

/* ---- a part: shown and hidden, used, and its data (part.c) ---- */

typedef struct PartView PartView;
PartView *part_new(void);
void part_free(PartView *view);
void part_forget(PartView *view);
Panel *part_panel(PartView *view);
void part_focus(PartView *view);
/* The panel of what is chosen, made anew, and painted. */
void part_build(struct Studio *studio, PartView *view, int w);
void part_paint(struct Studio *studio, PartView *view, const ArgandKitInk *ink, int x, int y, int w, int h);
/* The screen with the part coming and going, while that is looked at; NULL otherwise. */
const ArgandFrame *part_frame(struct Studio *studio, PartView *view);
bool part_runs(const PartView *view);
void part_still(PartView *view);
/* Whether a piece, or a part in one, is hidden on the stage now. */
bool part_hidden(struct Studio *studio, PartView *view, const char *id);

/* ---- the data of the project (data.c) ---- */

/* The data sheet over the stage, and in it every case of the mock data side by side. */
typedef struct DataView DataView;
DataView *data_new(void);
void data_free(DataView *view);
void data_forget(DataView *view);
Panel *data_panel(DataView *view);
bool data_on(const DataView *view);
void data_open(struct Studio *studio, DataView *view);
void data_leave(DataView *view);
bool data_all_on(const DataView *view);
void data_all_leave(DataView *view);
/* The project changed: what the sheet read of it is read again. */
void data_changed(DataView *view);
void data_build(struct Studio *studio, DataView *view, int w);
void data_paint(struct Studio *studio, DataView *view, const ArgandKitInk *ink, int x, int y, int w, int h);
void data_all_paint(struct Studio *studio, DataView *view, const ArgandKitInk *ink, int x, int y, int w, int h);
/* A key that none of its controls took; false where it is the Studio's. */
bool data_key(struct Studio *studio, DataView *view, uint32_t key);
/* The keys went to another line: its settings are shown. */
void data_followed(struct Studio *studio, DataView *view);
void data_new_field(struct Studio *studio, DataView *view);
void data_places_turn(struct Studio *studio, DataView *view);
void data_case_next(struct Studio *studio, DataView *view);
void data_case_pick(struct Studio *studio, DataView *view, int at);

/* ---- the other screens on the stage (beside.c) ---- */

typedef struct Beside Beside;
Beside *beside_new(void);
void beside_free(Beside *beside);
void beside_forget(Beside *beside);
/* Hold a screen next to the one in view; again puts it away. It is drawn from 160 columns up. */
void beside_hold(struct Studio *studio, Beside *beside, int index);
void beside_turn(Beside *beside, const char *left, const char *came);
/* The columns it takes of so many, or 0; what it shows at the playhead; and the picture. */
int beside_width(const struct Studio *studio, const Beside *beside, int w);
void beside_frame(struct Studio *studio, Beside *beside);
void beside_paint(struct Studio *studio, const Beside *beside, const ArgandKitInk *ink, int x, int y, int w, int h);
int beside_names(struct Studio *studio, const Beside *beside, const ArgandKitInk *ink, int x, int y, int room);
/* Where the hidden pieces are; (mx, my) is the design's first cell in the ink. */
void beside_hidden(struct Studio *studio, PartView *view, const ArgandKitInk *ink, int mx, int my);

/* ---- screens and moves (moves.c) ---- */

/* The hits of the map, after those of the panels. */
enum { HIT_MAP_AREA = HIT_PANEL_AREA + 1, HIT_MAP_SCREEN, HIT_MAP_MOVE, HIT_MAP_BESIDE, HIT_DATA_CASE };

typedef struct Several Several;
/* Text in a column of so many cells: cut short with a mark, or filled up. Returns the bytes written. */
size_t several_column(char *out, size_t capacity, const char *text, int cells);
bool several_new(struct Studio *studio);
void several_free(struct Studio *studio);
/* The project is another one: nothing of the last one is chosen, opened or shown. */
void several_forget(struct Studio *studio);
/* An entry of one of the project's lists put at a place, NULL to take it away: refused, and said, where the rest would not hold
 * together any more. what is what a person did. */
bool several_list_put(struct Studio *studio, char **list, int at, const char *entry, const char *what);
/* Say what was done; and, the first time it is so, that the next save is of the new kind. */
void several_did(struct Studio *studio, const char *did);
/* A part of a screen by its number; false after the last. */
bool several_part(struct Studio *studio, const char *screen, int index, const char **id, const char **name, const char **op);
/* The map, with a move open. */
void several_move_open(struct Studio *studio, int index);
/* What the tab of a part keeps. */
PartView *several_part_view(const struct Studio *studio);
DataView *several_data_view(const struct Studio *studio);
/* The held screen (its width first), the names under the stage, and the outlines of what is hidden. */
int several_beside_width(const struct Studio *studio, int w);
void several_beside_paint(struct Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h);
int several_names(struct Studio *studio, const ArgandKitInk *ink, int x, int y, int room);
void several_hidden(struct Studio *studio, const ArgandKitInk *ink, int mx, int my);
/* The first control of the part's tab gets the keys. */
void several_when_focus(struct Studio *studio);
void several_when_paint(struct Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h);
/* Go to a screen, with everything on this one as it is when the person comes back to it. */
bool studio_go_screen(struct Studio *studio, int index);
/* After a step of undo or redo; before: the id of the screen that was in view. */
void several_undone(struct Studio *studio, const char *before);
/* Every screen of another project becomes one of this. */
void several_bring(struct Studio *studio, const Project *other, const char *name);
/* A move from the screen in view that a part of it starts, by one of its events or "clicked". */
bool several_move_from_part(struct Studio *studio, const char *part, const char *event, const char *to);
/* Use the whole project with its moves (F2), or stop; false where there is one screen, which the stage plays itself. */
bool several_use(struct Studio *studio, bool use);
bool several_using(const struct Studio *studio);
ArgandResult several_dispatch(struct Studio *studio, const ArgandEvent *event, ArgandByteView text, const ArgandDispatchPolicy *policy, ArgandDispatchResult *out);
void several_finger(struct Studio *studio, ArgandCellSize cells);
bool several_pressed_key(struct Studio *studio, ArgandKeyInput *key, ArgandByteView *text);
ArgandScene *several_scene(const struct Studio *studio);
int several_used_screen(const struct Studio *studio);        /* which of the screens is shown while they are used, -1 when they are not */
/* The tab of the bar, and what lies over the stage or the whole window. */
void several_tab_paint(struct Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h);
bool several_over(const struct Studio *studio);
void several_over_paint(struct Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h);
/* Input: whether it was for one of them. */
bool several_key(struct Studio *studio, const ArgandEvent *event);
/* Tab came to one of their hits, or (key) a key that follows is about it; Tab itself; and an open list, over all else. */
void several_follow(struct Studio *studio, bool key);
bool several_tab(struct Studio *studio, const ArgandEvent *event);
void several_list_hits(struct Studio *studio, const ArgandKitInk *ink);
bool several_has_keys(const struct Studio *studio, const Panel *panel);
bool several_writes(const struct Studio *studio);
bool several_awaits_text(const struct Studio *studio, const ArgandEvent *event);
/* Whether something is typed, and whether the next key is taken as one, whichever it is. */
bool several_typing(const struct Studio *studio);
bool several_waits(const struct Studio *studio);
bool several_text(struct Studio *studio, const char *text, size_t count);
bool several_press(struct Studio *studio, const ArgandKitHit *hit, int x);
bool several_drag(struct Studio *studio, int x);
bool several_release(struct Studio *studio, int x);
bool several_wheel(struct Studio *studio, const ArgandKitHit *hit, int dy);
void several_elsewhere(struct Studio *studio);
void several_frame(struct Studio *studio);
/* Whether a move runs over the whole stage, with the panels away. */
bool several_peeks(const struct Studio *studio);
/* The states Escape leaves (escape.c), innermost first. */
bool several_control_on(const struct Studio *studio);
void several_control_leave(struct Studio *studio);
bool several_line_on(const struct Studio *studio);
void several_line_leave(struct Studio *studio);
bool several_look_on(const struct Studio *studio);
void several_look_leave(struct Studio *studio);
bool several_move_on(const struct Studio *studio);
void several_move_leave(struct Studio *studio);
bool several_map_on(const struct Studio *studio);
void several_map_leave(struct Studio *studio);
void several_map_open(struct Studio *studio);
bool several_cases_on(const struct Studio *studio);
void several_cases_leave(struct Studio *studio);
bool several_data_on(const struct Studio *studio);
void several_data_leave(struct Studio *studio);
void several_data_open(struct Studio *studio);
/* The next steps on the line at the bottom, while one of them has the keys; how many. */
int several_steps(const struct Studio *studio, const char *out[8]);

#endif
