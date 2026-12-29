/* Escape, everywhere in Argand Stage.
 *
 * One press leaves one thing: the innermost of what is open or going on,
 * and whatever that lay over is as it was, with its scroll, its focus and
 * its selection. It never leaves Argand Stage, and to a question it is the
 * answer that changes nothing. The states are the list below, in the order
 * they are left; every handler that gets an Escape calls studio_escape, so
 * the order is written nowhere else.
 *
 * To add a state: a row of the list, where it lies over the rest, with
 * what the line at the bottom says of the press (a window says it itself:
 * NULL), how to tell that a person is in it (seen: a state hidden behind a tab is not
 * one, or the press would seem to do nothing) and what leaves it; and its
 * steps in ESCAPES in test/run.py, which fails for a state it never enters. */
#include "studio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A window of the layer stack: from when it is asked for until it is asked to go. Layers open and close between frames,
 * and two presses can arrive within one. */
#define WINDOW(NAME) \
    static bool NAME##_on(const Studio *studio) { return studio->want_##NAME || (studio->NAME##_node.tree && !studio->close_##NAME); } \
    static void NAME##_shut(Studio *studio) { studio->want_##NAME = false; studio->close_##NAME = studio->NAME##_node.tree != NULL; }
WINDOW(save)
WINDOW(leave)
WINDOW(picker)
WINDOW(menu)
WINDOW(options)
WINDOW(import)
WINDOW(library)
WINDOW(packs)
WINDOW(samples)

/* The desk is what the left bar shows; the shelf's filter takes its place while it is typed in. */
static bool desk_shown(const Studio *studio) { return !studio->bar_shelf && !studio->bar_placed && !studio->bar_screens && !studio->bar_when && !studio->shelf_typing; }

static bool drag_on(const Studio *studio) { return studio->drag != DRAG_NONE; }
static void drag_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio_drag_cancel(studio); }

static void save_leave(Studio *studio, const ArgandEvent *event) { (void)event; save_shut(studio); save_cancel(studio); }
static void leave_leave(Studio *studio, const ArgandEvent *event) { (void)event; leave_shut(studio); leave_stay(studio); }
static void picker_leave(Studio *studio, const ArgandEvent *event) { (void)event; picker_shut(studio); }
static void menu_leave(Studio *studio, const ArgandEvent *event) { (void)event; menu_shut(studio); }
static void options_leave(Studio *studio, const ArgandEvent *event) { (void)event; options_shut(studio); }
static void import_leave(Studio *studio, const ArgandEvent *event) { (void)event; import_shut(studio); }
static void library_leave(Studio *studio, const ArgandEvent *event) { (void)event; library_shut(studio); }
static void packs_leave(Studio *studio, const ArgandEvent *event) { (void)event; packs_shut(studio); }
static void samples_leave(Studio *studio, const ArgandEvent *event) { (void)event; samples_shut(studio); }

static bool option_typed_on(const Studio *studio) { return studio->editing && studio->edit_form == &studio->options; }
static bool value_typed_on(const Studio *studio) { return studio->editing && studio->edit_form != &studio->options && desk_shown(studio); }
static void typed_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio->editing = studio->edit_all = false; }

static bool help_on(const Studio *studio) { return studio->help_open; }
static void help_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio->help_open = false; }

static bool name_on(const Studio *studio) { return studio->naming; }
static void name_leave(Studio *studio, const ArgandEvent *event)
{
    (void)event;
    studio->naming = false;
    studio_status(studio, false, "It is still called %s.", studio->project.name);
}

static bool piece_name_on(const Studio *studio) { return studio->pieces.naming; }
static void piece_name_leave(Studio *studio, const ArgandEvent *event) { (void)event; piece_naming_end(studio, false); }
static bool pieces_on(const Studio *studio) { return studio->pieces.want || (studio->pieces.node.tree && !studio->pieces.close); }
static void pieces_leave(Studio *studio, const ArgandEvent *event)
{
    (void)event;
    studio->pieces.want = false;
    studio->pieces.close = studio->pieces.node.tree != NULL;
}

static bool length_typed_on(const Studio *studio) { return studio->length_typing; }
static void length_typed_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio->length_typing = false; }
static bool length_on(const Studio *studio) { return studio->length_focus; }
static void length_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio->length_focus = false; }

static bool look_on(const Studio *studio) { return studio->look_open; }
static void look_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio_look_close(studio); }

static bool filter_on(const Studio *studio) { return studio->shelf_typing || (studio->bar_shelf && studio->shelf_filter[0]); }
static void filter_leave(Studio *studio, const ArgandEvent *event)
{
    (void)event;
    studio->shelf_typing = false;
    studio->shelf_filter[0] = 0;
}

/* The controls of the screens and the moves (moves.c): what is open in one, the move that runs, the move, the map. */
static void control_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_control_leave(studio); }
static void line_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_line_leave(studio); }
static void move_look_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_look_leave(studio); }
static void move_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_move_leave(studio); }
static void map_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_map_leave(studio); }
static void cases_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_cases_leave(studio); }
static void data_sheet_leave(Studio *studio, const ArgandEvent *event) { (void)event; several_data_leave(studio); }

static bool code_on(const Studio *studio) { return studio->sheet_open; }
static void code_leave(Studio *studio, const ArgandEvent *event)
{
    (void)event;
    studio->sheet_open = false;
    argand_kit_spring_to(&studio->sheet, 0.0, studio->now);
}

/* The screen being used has the press first. One it answers has left something of its own; the next one, or one it does
 * not answer, leaves using it. A screen that answers every Escape keeps nobody. Between several screens Escape is the way
 * back, and one that went to another screen is not counted, as often as there are ways back; F2 leaves at any time. */
static bool using_on(const Studio *studio) { return studio->interact; }
static void using_leave(Studio *studio, const ArgandEvent *event)
{
    const int screen = several_used_screen(studio);
    const bool went = studio->escape_taken && screen != studio->escape_screen && ++studio->escape_ways < 32;
    const bool taken = studio->escape_taken && !went;
    if (!went) studio->escape_ways = 0;
    studio->escape_taken = false;
    if (!taken && studio_forward_key(studio, event)) {
        studio->escape_taken = true;
        studio->escape_screen = screen;
        studio_status(studio, false, screen < 0 ? "The screen took that Escape. Press it again to come back to the design."
                                                : "The screens took that Escape. F2 comes back to the design, and so does Escape where it leads to no other screen.");
        return;
    }
    studio_use_screen(studio, false);
}

static bool key_on(const Studio *studio) { return studio->key_lane >= 0; }
static void key_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio->key_lane = studio->key_index = -1; }

static bool file_on(const Studio *studio) { return studio->pending_op[0] && desk_shown(studio); }
static void file_leave(Studio *studio, const ArgandEvent *event)
{
    (void)event;
    studio_back(studio);
    studio_status(studio, false, "No font was made.");       /* fonts are what is read from a file */
}
static bool row_on(const Studio *studio) { return studio->desk.focus >= 0 && !studio->pending_op[0] && desk_shown(studio); }        /* the row of a file asked for is that question's */
static void row_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio_row_leave(studio); }
static bool part_on(const Studio *studio) { return studio->part >= 0 && desk_shown(studio); }
static bool resource_on(const Studio *studio) { return studio->resource >= 0 && desk_shown(studio); }
static void deeper_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio_back(studio); }

static bool piece_on(const Studio *studio) { return studio->selected >= 0; }
static void piece_leave(Studio *studio, const ArgandEvent *event) { (void)event; studio_deselect(studio); }

static const struct { const char *name, *says; bool (*on)(const Studio *studio); void (*leave)(Studio *studio, const ArgandEvent *event); } states[] = {
    {"a drag", "escape puts it back", drag_on, drag_leave},                 /* what was dragged goes back */
    {"the save sheet", NULL, save_on, save_leave},
    {"a question", NULL, leave_on, leave_leave},                            /* the screen stays */
    {"a picker", NULL, picker_on, picker_leave},                            /* its filter goes with it */
    {"the menu", NULL, menu_on, menu_leave},
    {"a piece's name", "escape keeps the one it had", piece_name_on, piece_name_leave},         /* on the desk, or in the list of pieces */
    {"the list of pieces", NULL, pieces_on, pieces_leave},                  /* what was chosen in it stays chosen */
    {"a value typed in all options", NULL, option_typed_on, typed_leave},   /* the value it had stays */
    {"all options", NULL, options_on, options_leave},
    {"the import sheet", NULL, import_on, import_leave},
    {"the library", NULL, library_on, library_leave},
    {"the packs", NULL, packs_on, packs_leave},                             /* its filter goes with it */
    {"the samples", NULL, samples_on, samples_leave},
    {"the help", "escape closes the help", help_on, help_leave},
    {"the name", "escape keeps the one it had", name_on, name_leave},       /* the old name stays */
    {"a value typed on the desk", "escape leaves it as it was", value_typed_on, typed_leave},
    {"the length typed", "escape keeps the one it had", length_typed_on, length_typed_leave},
    {"the examples of a component", "escape closes the examples", look_on, look_leave},
    {"the filter of the shelf", "escape clears it", filter_on, filter_leave},                   /* its text goes, the shelf is whole again */
    {"the code view", "escape closes the code", code_on, code_leave},
    {"using the screen", "escape or f2 comes back to the design", using_on, using_leave},
    {"a control of the screens", "escape leaves it", several_control_on, control_leave},
    {"a line of the screens", "escape leaves it", several_line_on, line_leave},
    {"the look of a move", "escape stops it", several_look_on, move_look_leave},
    {"a move", "escape goes back to the map", several_move_on, move_leave},
    {"the map of the moves", "escape closes the map", several_map_on, map_leave},
    {"the cases side by side", "escape goes back to the data", several_cases_on, cases_leave},
    {"the data of the project", "escape closes the data", several_data_on, data_sheet_leave},
    {"the length", "escape lets it go", length_on, length_leave},
    {"a key on the timeline", "escape lets it go", key_on, key_leave},
    {"a file asked for", "escape asks for no file", file_on, file_leave},
    {"a row of the desk", "escape leaves the row", row_on, row_leave},      /* studio_escape_says: back to the piece, where it has one */
    {"a part", "escape goes back to the piece", part_on, deeper_leave},
    {"a resource", "escape goes back to where you were", resource_on, deeper_leave},
    {"a piece", "escape lets it go", piece_on, piece_leave},
};
enum { STATES = (int)(sizeof states / sizeof states[0]) };
typedef char states_fit_in_a_word[STATES <= 64 ? 1 : -1];        /* studio_states_trace */

/* With ARGAND_KIT_SCRIPT_TRACE set, what a person is in is printed whenever it changes, innermost first, and what each Escape
 * left. The tests read it. */
static bool traced(void)
{
    static int on = -1;
    if (on < 0) {
        on = getenv("ARGAND_KIT_SCRIPT_TRACE") != NULL;
        for (int i = 0; on && i < STATES; ++i) fprintf(stderr, "%s%s%s", i ? " | " : "states: ", states[i].name, i + 1 < STATES ? "" : "\n");
    }
    return on != 0;
}

void studio_states_trace(const Studio *studio)
{
    static uint64_t before = UINT64_MAX;
    if (!traced()) return;
    uint64_t in = 0;
    for (int i = 0; i < STATES; ++i) if (states[i].on(studio)) in |= UINT64_C(1) << i;
    if (in == before) return;
    before = in;
    fprintf(stderr, "in:");
    for (int i = 0, n = 0; i < STATES; ++i) if (in >> i & 1) fprintf(stderr, "%s %s", n++ ? " |" : "", states[i].name);
    fprintf(stderr, "\n");
}

const char *studio_escape_says(const Studio *studio)
{
    for (int i = 0; i < STATES; ++i) {
        if (!states[i].on(studio)) continue;
        if (states[i].leave == row_leave && piece_on(studio) && !part_on(studio)) return "escape goes back to the piece";
        return states[i].says;
    }
    return NULL;
}

void studio_escape(Studio *studio, const ArgandEvent *event)
{
    /* A key held down is one press. */
    if (event->data.key.state == ARGAND_KEY_REPEAT) return;
    studio_states_trace(studio);
    for (int i = 0; i < STATES; ++i) {
        if (!states[i].on(studio)) continue;
        states[i].leave(studio, event);
        if (traced()) fprintf(stderr, "escape: %s%s\n", states[i].name, states[i].on(studio) ? " (the press was used inside)" : "");
        studio_states_trace(studio);
        return;
    }
    if (traced()) fprintf(stderr, "escape: nothing is open\n");
}
