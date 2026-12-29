#ifndef ARGAND_STUDIO_H
#define ARGAND_STUDIO_H

#include "kit.h"
#include "kit_sky.h"
#include "examples.h"
#include "project.h"
#include "several.h"
#include "sj.h"
#include "vocab.h"

#include <argand/scene.h>
#include <argand/scene_feed.h>

enum { LANG_C, LANG_RUST, LANG_GO, LANG_PYTHON, LANG_TYPESCRIPT, LANG_JSON, LANG_COUNT };
enum { ROWS_MAX = 1600, KEYS_MAX = 64, LANES_MAX = 32, FORM_OPEN = 96, FORM_PAGES = 16, LIST_PAGE = 24 };

typedef enum Drag { DRAG_NONE, DRAG_MOVE, DRAG_RESIZE, DRAG_PAN, DRAG_SCRUB, DRAG_TIME, DRAG_KEY, DRAG_SLIDE, DRAG_LENGTH } Drag;
/* A line of a form:
 *   SECTION  a heading            GROUP  an object or a tuple, folding
 *   VALUE    one editable value   SWATCHES  the story's colours under a colour
 *   PART     a part of the piece  LIST  a list's heading, with "+ add"
 *   ITEM     one row of a list, with up, down and remove
 *   ACTION   a command (All options)   NOTE  a quiet line (paging a long list) */
typedef enum RowKind { ROW_SECTION, ROW_GROUP, ROW_VALUE, ROW_PART, ROW_LIST, ROW_ITEM, ROW_ACTION, ROW_NOTE, ROW_RESOURCE } RowKind;
/* Rows that do more than set the value at their path:
 *   RENAME   a resource's id: renames it and every reference to it
 *   FILE     a path to read: its bytes become the resource's base64 field
 *   PENDING  the path of the file a new font is made from
 *   NEW      "+ new resource": a picker of every resource kind
 *   DELETE   remove the selected resource
 *   SPACE, CHANNEL, ALPHA, GAMUT  the parts of a colour (color_path)
 *   OBJ      a Model's mesh from a Wavefront OBJ file: the path to read
 *   TDF      a font resource from the tdfiglet collection: a searchable list of its files
 *   KEEP     keep a placed component as a new component of one's own
 *   BASE     change the component a placed one follows (packs.c) */
typedef enum RowSpecial { SPECIAL_NONE, SPECIAL_RENAME, SPECIAL_FILE, SPECIAL_PENDING, SPECIAL_NEW, SPECIAL_DELETE,
                          SPECIAL_SPACE, SPECIAL_CHANNEL, SPECIAL_ALPHA, SPECIAL_GAMUT, SPECIAL_OBJ, SPECIAL_TDF,
                          SPECIAL_KEEP, SPECIAL_BASE, SPECIAL_DATA } RowSpecial;

typedef struct Row {
    RowKind kind;
    char path[112], label[44];
    const Field *field;         /* the vocabulary's field (for an ITEM, the list's) */
    FieldKind value_kind;
    bool geometry, screen, open, set, keyed, moving;
    bool data;                  /* edits the piece's data (live data, rules), not its fields */
    bool resource;              /* edits one of the screen's resources */
    RowSpecial special;
    bool given;                 /* the value is one of the data the screens share (given.c) */
    bool brief;                 /* without the line that says what it does */
    char color_path[112];       /* the colour a SPACE, CHANNEL, ALPHA or GAMUT row belongs to */
    int depth, part;            /* PART: which part (-1 the piece itself) */
    int item, items;            /* ITEM: its index; LIST: how many it holds */
    /* A position of a tuple that is absent is set by writing the whole tuple. */
    char tuple_path[112];
    const Field *tuple;
    /* Of a piece that follows its component: who set the value (packs.c), and the title of the level of its chain
     * that gives one there. */
    int origin;
    char who[48];
} Row;

/* A row as drawn: segments of text on visual lines. Painting draws exactly
 * these, and the layout check measures them, so nothing is cut off:
 *   l label  v value (wrapped)  d description (wrapped)  h heading
 *   n note   s summary of a group or list item   c a list's count
 *   p a part or resource's id   o its op   a an action */
typedef struct Segment { short row, line, x; char part; bool glued; char text[160]; } Segment;   /* glued: continues the previous piece without a space */
enum { SEGMENTS_MAX = 12000 };

/* The rows the desk shows for the selection, or, in the All options sheet,
 * every option of one layer. Forms are built while painting and read by
 * input; open holds the groups the person unfolded (on the desk) or folded
 * (on the sheet, where everything starts open). */
/* Where the rows of what scrolls begin among the sections of what can be clicked (argand_kit_hits_section): what stands
 * above them has a lower one. */
enum { ROWS_SHELF = 1000, ROWS_FORM = 1000, ROWS_SHEET = 1000, ROWS_PIECES = 20000, ROWS_LANES = 60010, SECTION_MAP = 70000, ROWS_MOVES = 71000, ROWS_MOVE = 72000, ROWS_CHOICE = 90000,
       SECTION_KEYS = 2000000,          /* what the last line says about keys: after everything else */
       ROWS_STAY = 900,              /* in a panel: what does not go up and down with its rows, after them */
       ROWS_APART = 1000 };         /* a list with something beside it for the row that is chosen: that comes after this row */

typedef struct Form {
    int index;                  /* 0 the desk, 1 the sheet */
    bool all;
    int layer;
    Row rows[ROWS_MAX];
    int count, focus, scroll, visible;    /* scroll and visible count visual lines */
    bool loose;                 /* the wheel has moved the rows since this row came into focus: they stay where it left them */
    int loose_focus;
    int rest;                   /* scroll as it was before a row came into focus and was brought into view, or as the wheel left it since */
    int paint_x, paint_y, paint_w;  /* where the rows were last painted, in the window */
    int paint_at;               /* paint_x in the columns the layout counts in */
    char open[FORM_OPEN][112];
    int open_count;
    char page_path[FORM_PAGES][112];
    int page_at[FORM_PAGES], page_count;
    /* The layout: segments, the visual lines they fill, and each row's first line and count. */
    Segment segments[SEGMENTS_MAX];
    int segment_count, line_count;
    short row_line[ROWS_MAX], row_lines[ROWS_MAX];
    /* Each number's track: its visual line (-1 where the row has none), its first column and its width,
     * and the number it shows (track_known is false where there is none to show). */
    short track_line[ROWS_MAX], track_x[ROWS_MAX], track_w[ROWS_MAX];
    double track_value[ROWS_MAX];
    bool track_known[ROWS_MAX];
} Form;

/* The colour picker (colorpicker.c): the row it is for, and the SDK's picker, which has the colour in full while the
 * row is written to four places. */
typedef struct ColorSheet {
    ArgandNodeId layer, node;
    bool want, close;
    Row row;
    bool hex_only;              /* the row is written #rrggbb, whatever the tab */
    int gamut;                  /* what the row says of a colour no screen shows; below zero: nothing */
    struct ArgandColorPicker *picker;
    char *mark, *before;        /* the project as it was when the picker opened (edits_mark), and what the row said */
    unsigned paints;
} ColorSheet;

/* What the example board shows (board.c). */
typedef enum BoardKind { BOARD_NOTHING, BOARD_STARTER, BOARD_PACK, BOARD_GROUP, BOARD_SAMPLE, BOARD_EXAMPLE, BOARD_COMPONENT } BoardKind;
/* GROUP: a whole pack, by its first component. COMPONENT: one of the shelf's components (catalog.c), with its looks. */

/* A number's track (slider.c): over its limits when they are near enough to show (ranged), otherwise on from the
 * value it has, the middle of the track, by `cell` for each cell. key is what one press of an arrow adds. */
typedef struct Slide { bool whole, limited, ranged; double low, high, key, cell; } Slide;
Slide slide_of(bool whole, bool limited, double low, double high, double value);
/* One press of an arrow: with Shift ten times as far, with Alt a tenth (a whole number by one at least). */
double slide_key(const Slide *slide, uint32_t modifiers);
/* The cell of a track this wide the knob is in. */
int slide_knob(const Slide *slide, double value, int width);
/* The value at a cell; from is the value the drag began with. */
double slide_value(const Slide *slide, double from, int cell, int width);
/* One line. knob is the cell it is drawn in, or -1 for none; set says the value is the person's, not a default. */
void slide_paint(const ArgandKitInk *ink, int x, int y, int width, const Slide *slide, int knob, bool set, bool focus);

enum { LAYER_BASICS, LAYER_LAYOUT, LAYER_STYLE, LAYER_MOTION, LAYER_DATA, LAYER_INTERACTION, LAYER_COUNT };
extern const char *const layer_names[LAYER_COUNT];

/* A key holds a number, or for a colour lane its channels and alpha (c[4]). */
typedef struct Key { uint64_t at_us; double value; int easing; double c[5]; } Key;
typedef struct Lane {
    char path[112];
    bool geometry, color;
    int space, gamut;           /* a colour lane: ArgandColorSpace and ArgandGamutPolicy its keys are in */
    Key keys[KEYS_MAX];
    int count;
    Row row;
} Lane;

/* A name being typed. all: the whole of it is selected, so typing replaces it. */
typedef struct NameEdit { char text[200]; bool all; } NameEdit;

/* A number of the selected piece that is a wave: it has no keys, and moves all the same. */
typedef struct Wave { char path[112]; double seconds; } Wave;

/* The list of the screen's pieces under the bar, the sheet with all of them, and the name being typed. seen and
 * sheet_seen are the selection each was last brought to. */
typedef struct PieceList {
    int scroll, seen, sheet_scroll, sheet_seen, sheet_rows, tab_scroll, tab_seen;
    bool naming;
    char name[48];
    bool want, close;
    ArgandNodeId layer, node;
    ArgandKitHits hits;
} PieceList;

enum { FOLLOW_PICKER, FOLLOW_SAMPLES, FOLLOW_MENU, FOLLOW_PACKS, FOLLOW_LIBRARY, FOLLOW_VERSIONS, FOLLOW_COUNT };

typedef struct Studio {
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandKitSky *sky;
    ArgandTimeUs now;
    ArgandCellSize size;

    Project project;
    History history;
    char file[512];
    bool unsaved;
    /* The person has changed the screen since it was opened, imported or saved: there is work of theirs to
     * lose. A program just imported is unsaved and not edited. */
    bool edited;
    bool file_given;            /* opened from a file named on the command line: saved there, not in the library */
    char library_file[100];     /* its file in the library, once saved there */
    char library_message[120];  /* the next commit's verb, when it is not "Save" */

    /* The stage: the project as a live scene, with its live data running. */
    ArgandScene *scene;
    struct ArgandSceneFeeds *feeds;
    bool feeds_failed;
    struct Flow *flow;          /* the data its screens share, as it moves (flow.h) */
    char *tables;               /* the parts of the screen in view that show a table of it (tables.h), or NULL */
    bool mock_safe;             /* what it reads, runs or calls was not allowed: made up data, whatever the project says */
    ExampleFeed *example;       /* a Gallery screen's own feed, on the stage's scene */
    const ArgandFrame *frame;
    bool rebuild;
    bool follow_due;            /* a screen just opened: its placed components take what changed in their components */
    char scene_error[220];
    char dropped[400];          /* what the scene dropped while it was built: timed commands refused when they fell due */
    char dropped_told[1600];    /* those told already, a line each, until the design changes */
    uint64_t scene_design;      /* the design the scene was built from, as a number */
    bool scene_stuck;           /* the scene's time could not go on to stuck_at, which was told */
    double stuck_at;
    double playhead, scene_seconds;
    int script_next;            /* the screen's script: the next step to play in the scene on the stage */
    bool playing, interact;
    bool key_used;   /* the screen being tried out used the last key itself */
    bool escape_taken;          /* and that key was Escape: the next one comes back to the design */
    int escape_screen, escape_ways;     /* the screen in use when it was pressed, and how many went back to another in a row */
    ArgandTimeUs play_from_wall;
    double play_from;

    /* Layout, set while painting and read by input. canvas_x and canvas_y
     * are where design cell (0, 0) would be on the window: the view shows
     * view_cols by view_rows design cells from (pan_x, pan_y). */
    int shelf_w, desk_w, timeline_h;
    int stage_x, stage_y, stage_w, stage_h, canvas_x, canvas_y;
    int view_x, view_y, view_cols, view_rows, pan_x, pan_y;
    int pan_grab_x, pan_grab_y, pan_from_x, pan_from_y;
    int timeline_x, timeline_y, timeline_w, lane_x, lane_w;
    ArgandKitHits hits;

    int selected, hover;
    int part;                   /* the part of the selected piece the desk edits, -1 the piece itself */
    int resource;               /* the screen's command the desk edits (selected is then -1), or -1 */
    char pending_op[32];        /* a font waiting for the path of its file, or "" */
    Row pending_assign;         /* the value the new resource is for, when pending_assigns */
    bool pending_assigns;
    Drag drag;
    int handle, grab_x, grab_y;
    int before_box[4];          /* the dragged piece's cells where it was drawn when the drag began */
    int down_selected;          /* the selection before the press, to cycle through a stack */
    bool down_moved;
    Piece before;
    bool pointer_in;
    int pointer_x, pointer_y;
    bool guide_x_on, guide_y_on;
    int guide_x, guide_y;
    ArgandKitSpring sel[4], light_x, light_y, sheet;

    /* The desk, and the All options sheet on a modal layer. One value is
     * edited as text at a time, in edit_form. */
    Form desk, options;
    Form *edit_form, *scrub_form;
    int shelf_scroll;
    /* The bar on the left is the shelf, or the configurator of the selection (or of the screen). */
    bool bar_shelf;
    bool bar_placed;            /* or, with bar_shelf false, the list of what is on the screen */
    bool bar_screens;           /* or, with both false, the screens of the project (moves.c) */
    bool bar_when;              /* or when the chosen part shows, where it leads and its data (part.c); it stays with another choice */
    bool hidden_out;            /* the parts that are hidden now are left out, not outlined (h) */
    Several *several;
    bool bringing;              /* the projects sheet is open to bring one in, not to open it */
    /* The examples of what the pointer (or an arrow key, while the filter is typed) is on in the shelf: wanted, since when,
     * and shown over the stage. */
    BoardKind look_kind;
    int look_index;
    ArgandTimeUs look_since;
    bool look_open;
    /* The shelf: type to filter ("/" or a click on the filter line), click a group to fold it. */
    char shelf_filter[40];
    bool shelf_typing;
    unsigned shelf_folded;      /* one bit per group, in shelf order */
    bool editing;
    char edit[600];
    size_t edit_at;             /* where the caret is in it, in bytes */
    bool edit_all, edit_touched;    /* all of it is chosen; something was typed or taken out */
    double scrub_from;
    int scrub_x;
    /* The number being dragged, on its value (scrub) or on its track (slide), as it was when the drag began: the
     * rows are built again while it moves. */
    Row drag_row;
    Slide slide;
    double slide_from;
    int slide_x, slide_w, slide_cell;
    /* Edits made while this is on are one step of undo, recorded by edits_release. */
    bool holding, held;

    /* The timeline. Its length is typed (click it) or stepped with the
     * arrows while it has focus; natural is the screen's natural loop. */
    Lane lanes[LANES_MAX];
    int lane_count, key_lane, key_index;
    bool length_focus, length_typing;
    char length_text[16];
    int length_x, length_w;     /* the track of its length, as last painted (no width: there was no room) */
    double natural;

    /* Modal layers over Argand Stage: the options sheet and the pickers. They
     * are pushed and removed between frames (the tree is busy during input). */
    ArgandNodeId stack, options_layer, options_node, picker_layer, picker_node, samples_layer, samples_node;
    ArgandNodeId library_layer, library_node, packs_layer, packs_node;
    bool want_packs, close_packs;
    int packs_focus, packs_scroll;
    char packs_filter[40];
    bool want_options, want_picker, close_options, close_picker, want_samples, close_samples;
    bool want_library, close_library;
    int samples_focus, library_focus, library_version;
    bool library_in_history;
    Row picker_row;             /* the value being picked */
    /* Which of its options the component takes as things stand (tried when the picker opened), and why not. */
    bool picker_refused[320];
    char picker_why[320][96];
    Form *picker_form;
    ColorSheet colors;
    int picker_x, picker_y, picker_focus, picker_scroll;
    char picker_filter[40];
    ArgandKitHits options_hits, picker_hits;

    /* The code sheet. */
    bool sheet_open, help_open;
    /* The first line the help shows, and how many lie beyond what it can show (set when it is drawn). */
    int help_scroll, help_beyond;
    int language, code_scroll, code_width, code_rows, code_last;
    char *code;
    bool code_stale;

    char status[600];
    ArgandTimeUs status_at;
    bool status_bad;

    /* What the last import read and could not read, line by line, until the project is closed. */
    char *import_report;
    char import_file[128];
    /* The import sheet: a path typed or pasted, and the report of the last import. */
    ArgandNodeId import_layer, import_node;
    bool want_import, close_import;
    /* The menu: every function of the top bar, for a window too narrow to show them all there. */
    ArgandNodeId menu_layer, menu_node;
    bool want_menu, close_menu;
    /* A request that would put the open screen away, or leave Argand Stage, while the screen has changes that are
     * not saved: held here while Argand Stage asks what to do with them. */
    ArgandNodeId leave_layer, leave_node;
    bool want_leave, close_leave, leave_from_sheet;
    int leave_kind, leave_index, leave_focus;
    char leave_path[1024], leave_hash[64];
    bool export_mock;           /* the programs begin with mock data */
    ArgandKitHits leave_hits;
    int menu_focus, menu_scroll;
    char import_path[1024], import_error[300];
    int import_scroll;

    /* Saving (save.c). What the last save of this screen did: its time, for the words by the name, and whether
     * the Save button is still lit by it. */
    char saved_time[12];
    ArgandTimeUs saved_at;
    bool save_lit, save_failed;
    /* The Save sheet. copy: "save as"; goes_on: the question about unsaved changes waits under it. */
    ArgandNodeId save_layer, save_node;
    bool want_save, close_save, save_copy, save_goes_on, save_taken;
    NameEdit save_name;
    int save_focus, save_share;
    char save_error[160];
    ArgandKitHits save_hits;
    char library_name[64];      /* the name its library file was last saved under: another one moves the file */
    /* The screen's name being typed, at the top of the window. */
    bool naming;
    NameEdit name;
    /* The desk's edit is of a name, wholly selected: typing replaces it. */
    bool bar_back;              /* the tab to go back to when the piece or resource on the desk is let go of */
    /* Opening a screen. The press that opened one, or asked about it, and where: the second press of a double click there
     * does nothing, on whatever came up under it. The name is lit for a moment after. */
    ArgandTimeUs press_at, opened_at;
    ArgandCellPoint press_cell;
    bool pressed, opened_lit;
    /* Where the desk was before it turned to a part or a resource, innermost last, and how far the screen's own rows were
     * scrolled before a piece was selected: Escape goes back there. */
    struct Under { char piece[64], resource[64]; int part, focus, scroll, rest; bool shelf; } under[8];
    int under_count, screen_scroll;
    /* As it was when the button went down, for a drag that Escape takes back. drag_state: the whole screen, for the drags
     * that change it step by step. */
    char *drag_state;
    int drag_box[4];
    double drag_playhead;
    bool drag_playing, drag_unsaved, drag_edited;
    /* The lists of the sheets: how far they are scrolled, and the library row the pointer is over (-1: none) and since when. */
    int samples_scroll, library_scroll, library_hover;
    Followed followed[FOLLOW_COUNT];
    ArgandFocusStop tab_stop;        /* what Tab was last seen on in the top layer: nothing while it shows nowhere */
    ArgandNodeId tab_node;
    ArgandTimeUs library_hover_at;
    PieceList pieces;
    /* The timeline's rows: the lanes, then the waves; the first one shown, and the row of the desk last brought to view. */
    Wave waves[LANES_MAX];
    int wave_count, lane_scroll, lane_seen;
} Studio;

/* timeline.c: how many rows of a window h rows tall it takes; the time of a column of it, the roundest there is in that cell. */
int timeline_height(const Studio *studio, int h);
double timeline_time_at(const Studio *studio, int x);
/* What K does: key the number in focus at the playhead, or with no row in focus the place of the piece; again removes it. */
void key_here(Studio *studio);
void key_remove(Studio *studio, int lane, int key);
/* A press on a lane's name puts the focus on its row of the desk; the count beside the ruler shows the next lanes. */
void timeline_lane_press(Studio *studio, int lane);
int timeline_hit_lane(void);

/* pieces.c: the pieces in their order, the front one first. */
enum { DESK_FIRST = 1 };    /* the first row of a piece's details that takes the focus: x, under its heading */
/* How much of a bar h rows tall the list takes; it is painted at the bar's foot, and adds its hits by these ids. */
int pieces_height(const Studio *studio, int h);
void pieces_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h, int hit_row, int hit_all, int hit_area);
/* The tab beside the shelf and the details: every piece on the screen, by what it says or what it was placed as. */
void pieces_tab_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h, int hit_row, int hit_area);
/* A name for a person: never empty, whatever the piece is. */
void piece_title(const Piece *piece, char *out, size_t capacity);
/* Select the next piece down the list (1), or up it (-1), from the last to the first again. */
void pieces_step(Studio *studio, int down);
/* Move into the details of the selected piece. */
void pieces_details(Studio *studio);
void pieces_sheet_open(Studio *studio);
ArgandResult pieces_sheet_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned);
ArgandResult pieces_sheet_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply);
/* Name the selected piece: Enter keeps what is typed, and so does a click elsewhere. */
void piece_naming_begin(Studio *studio);
void piece_naming_end(Studio *studio, bool keep);
bool piece_naming_key(Studio *studio, const ArgandEvent *event);
void piece_naming_text(Studio *studio, const char *text, size_t count);
/* The selected piece's name, or the one being typed, in w cells; the cells used. */
int piece_name_paint(const Studio *studio, const ArgandKitInk *ink, int x, int y, int w, ArgandRgba fg);
/* studio.c: select a piece (-1 none); put the focus on a row of the desk; a key pressed with the focus on the stage. */
void studio_select(Studio *studio, int index);
void studio_look_close(Studio *studio);       /* the examples over the stage go */
void studio_placed(Studio *studio, int before, int scroll, bool shelf);      /* the desk shows the piece just placed; what it showed before */
void studio_desk_focus(Studio *studio, int row);
void studio_stage_key(Studio *studio, const ArgandEvent *event);

/* library.c: saved screens, kept in a Git repository in a terminal. */
typedef struct LibraryEntry { char file[100], name[64], saved[32], message[120]; bool known, gone; } LibraryEntry;
/* file: what the screen's file was called then. */
typedef struct LibraryVersion { char hash[16], date[32], message[120], file[100]; } LibraryVersion;
void library_set(const char *directory);
const char *library_path(void);
/* Whether a file is in the library (by its real path). */
bool library_holds(const char *path);
bool library_save(struct Studio *studio);
bool library_open(struct Studio *studio, const char *file);
/* Its screens become screens of the open project (several_bring). */
bool library_bring(struct Studio *studio, const char *file);
/* Every screen of the library, newest first, on the heap: those index.json lists, then any other design in the folder. */
LibraryEntry *library_list(int *count);
/* What its last commit says, and whether the file is there: asked once, when its row is first drawn. */
void library_detail(LibraryEntry *entry);
/* Its file and its place in the list go; the Git history keeps what was there. */
bool library_delete(struct Studio *studio, const char *file);
/* -1 where there is no Git (a page). */
int library_history(const char *file, LibraryVersion *versions, int capacity);
bool library_restore(struct Studio *studio, const char *file, const char *hash);
bool library_has_remote(void);
void library_push(struct Studio *studio);
void library_share(struct Studio *studio);
/* The answer to "Show it in the public Gallery?", yes or no, recorded with the screen. */
void library_answer(struct Studio *studio, const char *answer);
/* That answer and today's date, put on the open screen; its next save keeps them. */
void library_mark(struct Studio *studio, const char *answer);
/* Whether the library holds another screen's file under the one this name would take. */
bool library_has(const struct Studio *studio, const char *name);

/* save.c: a screen's name, and saving it. */
/* What was typed as the name a screen can have (the spaces at its ends dropped); false, with why, when it cannot be one. */
bool name_read(const char *typed, char *name, size_t capacity, char *why, size_t why_capacity);
void name_edit_start(NameEdit *edit, const char *name);
void name_edit_text(NameEdit *edit, const char *text, size_t count);
/* True when it used the key. */
bool name_edit_key(NameEdit *edit, const ArgandEvent *event);
void name_edit_paint(const ArgandKitInk *ink, int x, int y, int w, const NameEdit *edit, bool focused);
/* Save was asked for: written at once when the screen has a file, else the Save sheet opens. */
void studio_save_asked(struct Studio *studio);
void studio_save_as(struct Studio *studio);
/* Ctrl+S from inside a sheet. True when the event was that. */
bool studio_save_key(struct Studio *studio, const ArgandEvent *event);
/* "Save, then go on" for a screen with no file: opens the Save sheet, which goes on once it has saved. False when the
 * screen has a file and can be saved as it is. */
bool studio_save_first(struct Studio *studio);
/* The screen called what was typed: a change like any other, which Undo takes back. False, with why on the status line,
 * when it cannot be called that. */
bool studio_rename(struct Studio *studio, const char *typed);
/* Typing the name at the top: begun, and ended as Enter ends it. False when what was typed was refused. */
void naming_start(struct Studio *studio);
bool naming_keep(struct Studio *studio);
/* A save was tried: record how it went. And forget it, when another screen is opened. */
void studio_saved(struct Studio *studio, bool ok);
void studio_save_forget(struct Studio *studio);
/* The words by the screen's name that say whether it is saved, and their colour. */
void studio_word(const struct Studio *studio, char *out, size_t capacity, ArgandRgba *color);
void save_sheet_check(struct Studio *studio);
extern const ArgandComponentOps save_ops;
void save_follow(Studio *studio, int id, int data);        /* Tab came to one of its things */

/* resources.c: the screen's own resources (paints, materials, palettes, fonts, images, art...). */
bool command_is_resource(const char *command);
void command_op_id(const char *command, char *op, size_t op_size, char *id, size_t id_size);
/* The string field a file's bytes go to (base64, objBase64, ansiBase64), or NULL. */
const char *resource_file_field(const Op *op);
/* Whether a new one can only be made from a file (a font). */
bool resource_needs_file(const char *op);
/* A command that makes a new resource of op with this id, or NULL with why. base64 is a file's bytes, or NULL. */
char *resource_seed(const Project *project, const char *op, const char *id, const char *base64, char *why, size_t capacity);
void resource_new_id(const Project *project, const char *op, char *out, size_t capacity);
/* Where the screen names a resource: "label1.material, material1.ink"; the count. */
int resource_consumers(const Project *project, const char *id, char *out, size_t capacity);
/* Give a resource a new id, and every field that names it. */
void resource_rename_in(Project *project, const char *from, const char *to);
/* How many bytes a base64 string of a document holds, quotes and all. */
size_t base64_bytes(const char *json);
/* A kind of resource for a person: its name ("picture"), what it is, where one is used, and its name with the scene's
 * ("picture (image)"). */
const char *resource_name(const char *op);
const char *resource_what(const char *op);
const char *resource_where(const char *op);
void resource_label(const char *op, char *out, size_t capacity);
/* Whether the font a lettering is written in is there: false, with the kind of font to make first, when the screen has
 * none. True for every other kind. */
bool resource_font(const Project *project, const char *op, char *font, size_t capacity);
/* A piece under a new id, with its parts and what they name: alone (a copy), or wherever the screen names it too. */
void piece_rename_alone(Piece *piece, const char *to);
void piece_rename_in(Project *project, int index, const char *to);
/* Whether the piece may be called to, or why not. */
bool piece_name_free(const Project *project, int index, const char *to, char *why, size_t capacity);
/* A file as base64; malloc'd, or NULL with why. */
char *file_base64(const char *path, char *why, size_t capacity, size_t *bytes);
/* The bytes of a file of at most 6 MiB (full: the cleaned path), or NULL and why. */
unsigned char *file_bytes(const char *path, char *why, size_t capacity, size_t *count, char *full, size_t full_capacity);
void file_path_clean(const char *path, char *full, size_t capacity);
char *base64_of(const unsigned char *data, size_t count);
/* A Wavefront OBJ file read into the selected Model, or a new one placed from
 * the shelf: its mesh becomes the file (objBase64) and the camera fits it.
 * False, with the reason on the status line, when the file is refused. */
bool model_load_obj(Studio *studio, const char *path);
/* A PNG, JPEG or GIF file read into the image the desk shows, the selected Picture, or a new one placed from the shelf in
 * the picture's shape. False, with the reason on the status line, when the file is refused. */
bool picture_load(Studio *studio, const char *path);
/* Whether text names an OBJ file, or a picture, as a terminal pastes a dragged one. */
bool looks_like_obj_path(const char *text, size_t length);
bool looks_like_picture_path(const char *text, size_t length);
/* fonts.c: TheDraw fonts by their path in the tdfiglet collection. */
int tdf_collection_count(void);
const char *tdf_collection_at(int index);
bool tdf_collection_path(const char *path);
/* Where the file of a collection path is on this machine: a clone, the cache, or fetched now. */
bool tdf_resolve(Studio *studio, const char *path, char *full, size_t capacity, char *why, size_t why_capacity);
/* A font by collection path or file path into the selected font resource, or a new one (assigned to assign). */
bool tdf_load(Studio *studio, const char *path, bool into_selected, const Row *assign);
bool looks_like_tdf_path(const char *text, size_t length);
void resource_select(Studio *studio, int index);
/* Make one (from a file when path is given) and, when assign is given, set that value to it. */
bool resource_create(Studio *studio, const char *op, const char *path, const Row *assign);
/* A stock material picked by name for a value: the screen's own material of that stock, made if it has none. */
bool resource_stock_material(Studio *studio, const char *stock, const Row *assign);
void resource_delete(Studio *studio);
void resource_rename(Studio *studio, const char *to);
void resource_load_file(Studio *studio, const char *path);

/* relations.c: what a component takes together. */
/* Whether the option at path is offered, given the rest of target (the op's fields or command). */
bool relation_offered(const char *op, const char *target, const char *path);
/* After the option at path was set (or cleared): clear what it cannot stand beside, or what needed it; note names them. */
void relation_apply(const char *op, char **target, const char *path, bool setting, char *note, size_t capacity);
/* A new row of a list at item_path ("draws.0"), given what its component needs a row to hold. */
void relation_seed(const char *op, const char *item_path, char **item);

/* colors.c: a colour in any space the scene takes. */
#include <argand/color.h>
bool color_read(const char *json, ArgandColor *out, int *gamut, bool *hex);
/* JSON for a colour: "#rrggbb[aa]" when space < 0, else {"space","channels","alpha"[,"gamut"]}; malloc'd. */
char *color_write(ArgandColor color, int space, int gamut);
bool color_rgba(const char *json, ArgandRgba *out);
/* What a person typed: "#rrggbb[aa]", "rrggbb", or "oklch 0.7 0.12 250 [alpha]" (commas and parentheses allowed); malloc'd JSON or NULL. */
char *color_typed(const char *typed, bool hex_only);
void color_label(const char *json, char *out, size_t capacity);
/* A colour as color_typed takes it: "#rrggbb", or its space and channels, and alpha where it is not 1. */
void color_words(const char *json, char *out, size_t capacity);
const char *color_space_name(int space);
int color_space_index(const char *name);
int color_channel_count(int space);
/* The fields the parts of a colour are edited with. */
const Field *color_space_field(const Field *of);
const Field *color_channel_field(int space, int channel);
const Field *color_alpha_field(void);
const Field *color_gamut_field(void);

/* grids.c: a resource of columns by rows: an image, a frame, a drawing made of cells. The name of its list, or NULL for another kind; its size;
 * the most one side may be beside the other; and its size changed with the list cut or filled to fit, in one step, with
 * what was done in said. */
const char *grid_list(const char *op);
bool grid_size(const char *command, int *columns, int *rows);
int grid_room(int other);
bool grid_fit(char **command, const char *op, int columns, int rows, char *said, size_t capacity);

/* words.c: what an option is called on the desk, and its help without the names of functions. A time the scene counts in
 * microseconds is shown and typed in seconds ("4", "4 s", "250 ms", "900 us"). */
void field_label(const Field *field, char *out, size_t capacity);
void path_words(const char *path, char *out, size_t capacity);      /* "emitter.startUs" as "emitter start" */
void help_plain(char *help, size_t capacity, bool seconds);
bool field_seconds(const Field *field);
void seconds_text(double us, char *out, size_t capacity);
bool seconds_read(const char *text, double *us);

/* typing.c: a value being typed on a row of a form. Start chooses all of text; take puts text in at the caret, its line
 * ends as spaces unless lines; key moves the caret, takes out, chooses all and copies: true when it used the key. */
void typing_start(Studio *studio, Form *form, const char *text);
void typing_take(Studio *studio, const char *bytes, size_t count, bool lines);
bool typing_key(Studio *studio, const ArgandEvent *event);
void text_drop_last(char *text);    /* its last character */
/* A field of one line typed at its end: a filter, a path, a length. Key copies it, cuts it and clears it (Ctrl+C, Ctrl+X,
 * Ctrl+U): true when it did. Take puts in what fits of what was typed or pasted, whole characters, on one line. */
bool field_key(Studio *studio, const ArgandEvent *event, char *text);
/* The key for the host's copy, cut or select all, which the Studio answers as that key: Ctrl+C, Ctrl+X or Ctrl+A. */
ArgandEvent copying_key(const ArgandEvent *event);
void field_take(char *text, size_t size, const char *bytes, size_t count);
/* Text to the clipboard, with what it is said in the status line; false where the window has none. */
bool studio_copy(Studio *studio, const char *text, const char *what);
/* form.c: takes what is being typed, as Enter does: true when it was taken, or nothing was typed. What the row refuses
 * stays in it, being typed still, when stay says so. */
bool form_commit(Studio *studio, bool stay);
/* form.c: the value of the row in focus to the clipboard, as it is typed: false when no row is in focus. */
bool form_copy(Studio *studio, const Form *form);
/* form.c: copied, and taken out as Backspace takes it out: a list's entry goes, a value goes back to its default. */
bool form_cut(Studio *studio, Form *form);
/* form.c: pasted text, into what is being typed or over the row in focus: false when neither takes it. */
bool form_paste(Studio *studio, Form *form, const char *bytes, size_t count);

/* studio.c: a piece's cells as drawn at the playhead (keyed geometry sampled). */
void piece_box(const Studio *studio, const Piece *piece, int box[4]);

/* stage.c */
void stage_rebuild(Studio *studio);
/* A scene with everything registered; with a Gallery screen's feed opened on it (into feed, or only its formulas when NULL). */
ArgandScene *stage_scene(const Project *project, ExampleFeed **feed);
/* The player of a document of several screens, with everything registered in each; NULL with why. */
struct ArgandSceneProject *stage_player(const char *document, char *why, size_t capacity);
/* What a clock shows at the start of a scene that began so many seconds ago. */
ArgandSceneFeedOptions stage_clock(double since);
/* The live data of a project, for a scene that began so many seconds ago; false where it cannot be read. */
bool stage_feeds(const Project *project, double since, ArgandSceneFeeds **out);
/* Live data's clock shows midnight, 1 January 1970, plus the scene time from now on, not the time of day: for headless runs. */
void stage_pin_clock(bool pinned);
void stage_update(Studio *studio, ArgandTimeUs now);
bool stage_command(Studio *studio, const char *json);
/* Tell what the running screen could not do between two moments, from the scene's own words for it, at the bottom. */
void stage_tell(Studio *studio, const char *error, double from, double to, bool stopped);
/* Whether a project's scene takes it, built fresh and advanced to seconds (the live stage is left alone). */
bool stage_accepts(const Project *project, double seconds, char *why, size_t capacity);
/* Try an edit: apply() changes the project; if the scene refuses the result the project is restored. */
/* What the scene said when it refused something, for a person: without the number of the command it was in, and the place
 * only when it is not what was being changed. */
void scene_words(const char *error, const char *what, char *out, size_t capacity);
bool stage_try(Studio *studio, void (*apply)(Studio *studio, void *context), void *context, const char *what);
void studio_status(Studio *studio, bool bad, const char *format, ...);
/* The project has changed: a step of undo, and work to save. */
void edit_record(Studio *studio);
/* From a hold to its release every edit is one step of undo: a drag is one change, however many values it passes. */
void edits_hold(Studio *studio);
void edits_release(Studio *studio);
/* The project as last recorded, to come back to; malloc'd. */
char *edits_mark(const Studio *studio);
/* Whether the project is as it was at a mark, and back to it, as undo goes back: redo brings the edits again. */
bool edits_at(const Studio *studio, const char *mark);
void edits_back(Studio *studio, const char *mark);
void studio_undo(Studio *studio, bool redo);
/* Stops the playhead where it is: a keyed value is set at it, and a drag while it runs would leave a key at every step. */
void studio_hold_still(Studio *studio);

/* colorpicker.c: opens on a row that holds a colour. */
void colors_open(Studio *studio, const Row *row);
void colors_free(ColorSheet *colors);
void colors_undo(Studio *studio, bool redo);
ArgandResult colors_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned);
ArgandResult colors_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply);

/* form.c: the desk and the options sheet. */
void form_build(Studio *studio, Form *form);
/* The rows in a rectangle, scrolled; describe adds each option's description where there is room. */
void form_paint(Studio *studio, Form *form, const ArgandKitInk *ink, int x, int y, int w, int h, ArgandKitHits *hits, bool describe);
/* Lay the rows out at width w from column x: every label, value and description whole, wrapped. */
void form_layout(Studio *studio, Form *form, int x, int w);
/* The text a row's value reads as (what the layout wraps). */
void form_value_text(Studio *studio, const Form *form, const Row *row, int index, char *out, size_t capacity);
/* The desk: the selection's name and its form. */
void desk_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h);
/* A press on a form's hit (see form_hit); x is the window column. */
void form_press(Studio *studio, Form *form, int data, int x, int y, bool secondary);
bool form_key(Studio *studio, Form *form, const ArgandEvent *event);
/* Turn the focused number into a wave over time, or a wave back into a number. */
void form_wave(Studio *studio, Form *form);
void form_text(Studio *studio, const char *bytes, size_t count);
/* Keeps what is being typed in a row, as Enter does. */
void form_keep(Studio *studio);
void form_scrub(Studio *studio, int x);
/* studio.c: gives the screen a story, Argand Stage with it and the pieces placed from then on, and says so. */
void studio_take_story(Studio *studio, int story);
/* A drag along a number's track; x is the window column. */
void form_slide(Studio *studio, int x);
/* Whether a row is a number with a track, and that track for a value. */
bool row_slides(const Row *row);
Slide row_slide(const Studio *studio, const Row *row, double value);
void form_release(Studio *studio, int x);
void form_wheel(Studio *studio, Form *form, int row, int dy);
/* The rows stay where they are scrolled to until another one comes into focus. */
void form_loosen(Form *form);
void studio_desk_area(void);          /* the keys belong to the desk now */
bool studio_desk_has_keys(void);
/* Whether what Tab is on is in this layer, and what it is. */
static inline bool tab_on(const Studio *studio, ArgandNodeId layer, ArgandFocusStop *stop)
{
    ArgandNodeId node = {0};
    return argand_tree_focus_stop(studio->tree, &node, stop) && node.tree && node.slot == layer.slot && node.generation == layer.generation;
}
/* Set a row's value (NULL: back to its default); false when the scene refused it. */
bool form_set(Studio *studio, const Row *row, const char *value);
/* "+ add" on a list row, as a press makes it; false when the scene refused the new row. */
bool form_list_add(Studio *studio, Form *form, const Row *row);
/* The current value of a row as JSON text (sampled at the playhead when keyed); malloc'd or NULL. */
char *form_value(const Studio *studio, const Row *row);
/* The JSON the forms edit for the selected piece: its fields, or one of its
 * parts (a whole command). op is the vocabulary entry for it. */
char **desk_target(Studio *studio, const Op **op);
/* The hit id every form row registers; data is form << 24 | row << 8 | sub. */
int form_hit(void);
Form *form_of(Studio *studio, int data);
/* Which layer of the options sheet a field belongs to, and a line saying what it is. */
int field_layer(const Field *field);
void field_describe(const Field *field, char *out, size_t capacity);
/* Whether Argand Stage has an editor for a field (and everything inside it). */
bool field_editable(const Field *field, char *why, size_t capacity);
/* What a picker offers for a row: count, and the i-th value (as shown, and as JSON). */
int picker_count(Studio *studio, const Row *row);
bool picker_option(Studio *studio, const Row *row, int index, char *label, size_t label_size, char *json, size_t json_size);
/* A line saying what the i-th option is (a callback's help, an event, a kind of resource); false when none. */
bool picker_help(Studio *studio, const Row *row, int index, char *help, size_t capacity);
/* Whether setting a row's value would be taken by the scene, tried on a copy of the screen. */
bool form_accepts(Studio *studio, const Row *row, const char *json, char *why, size_t capacity);
/* Take a picked option: set the value, or make, assign or open a resource. */
void form_pick(Studio *studio, const Row *row, const char *json);

/* The functions of the top bar. A window under 140 columns cannot show a button for each, so there the bar
 * has a menu button, and the menu lists every one of them with what it does and its key. */
enum { BUTTON_LIBRARY, BUTTON_SAMPLES, BUTTON_SAVE, BUTTON_EXPORT, BUTTON_CODE, BUTTON_HELP, BUTTON_PACKS, BUTTON_IMPORT,
       BUTTON_COUNT, BUTTON_MENU = BUTTON_COUNT, BUTTON_SAVE_AS };
/* What a person can ask for that puts the open screen away, or ends the session. */
enum { LEAVE_SAMPLE = 1, LEAVE_LIBRARY, LEAVE_RESTORE, LEAVE_SHARE, LEAVE_IMPORT, LEAVE_QUIT, LEAVE_DELETE, LEAVE_EXPORT, LEAVE_MOCK };
/* A question of its own, over whatever is open: delete this library file, or export where something is already. */
void studio_ask(Studio *studio, int kind, const char *path);
void studio_export_to(Studio *studio, const char *directory);
/* Export with the mock data or without; asks first where the folder is there. */
void studio_export_go(Studio *studio, bool mock);
/* The first folder name with a number after it that nothing has. */
void studio_export_beside(const char *directory, char *out, size_t capacity);
/* Why a file that is not there cannot be read: on a page, that a path on the person's machine means nothing to it. */
void file_unseen(const char *path, const char *reason, char *why, size_t capacity);
/* A file for the desk: into the row in use when that asks for one, or into any row that does. */
bool form_take_file(Studio *studio, const char *path, bool in_use);
/* Whether the message at the bottom is still shown: a long one stays as long as it takes to read. */
bool status_fresh(const Studio *studio, ArgandTimeUs now);
/* The message at the bottom, in as many rows as it needs. */
void status_lines(const ArgandKitInk *ink, const char *text, ArgandRgba color);
/* Text at the end of a line being typed: whole characters, nothing that is not one; and the last one taken back. */
void line_add(char *line, size_t capacity, const char *text, size_t count);
void line_back(char *line);
/* Whether a path names an Argand Stage design (.json), which import opens as it is. */
bool studio_design_path(const char *path);
/* Does it at once when the person has changed nothing since the screen was opened, imported or saved.
 * Otherwise asks first: save and go on, go on without saving, or stay; nothing is put away until the answer. `index` is the sample's, `path` the library file or
 * the program to import, `hash` the version to restore; `from_sheet` says the import sheet asked, which shows
 * the import's own refusal. Returns whether it was done at once. */
bool studio_leave(Studio *studio, int kind, int index, const char *path, const char *hash, bool from_sheet);
/* Does what studio_leave held back: the answer was to go on. */
void studio_leave_go(Studio *studio);
void studio_function(Studio *studio, int function);
/* Another screen was opened: nothing selected or half done, and the left bar on the screen's own tab, its name first. */
void studio_show_screen(Studio *studio);
/* The desk is about to show a piece or a resource: the left bar turns to it, and remembers the tab it was on. */
void studio_show_desk(Studio *studio);
void menu_open(Studio *studio);

/* layers.c: the options sheet and the pickers, on the SDK's modal stack. */
bool layers_mount(Studio *studio, ArgandNodeId parent, ArgandNodeId *studio_parent);
void layers_frame(Studio *studio);
void options_open(Studio *studio);
void samples_open(Studio *studio);
void library_sheet_open(Studio *studio);
/* The import sheet: a path to read, and what the last import read and could not. */
void import_sheet_open(Studio *studio);
void picker_open(Studio *studio, Form *form, const Row *row, int x, int y);

/* timeline.c */
/* Keeps the length being typed, as Enter does. */
void timeline_keep(Studio *studio);
void lanes_build(Studio *studio);
void timeline_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h);
bool lane_read(const char *json, Lane *lane);
char *lane_write(const Lane *lane, bool integer);
double lane_sample(const Lane *lane, double seconds);
/* Add, move or remove the key at the playhead for a row; value NULL toggles. */
void key_toggle(Studio *studio, const Row *row);
void key_set(Studio *studio, const Row *row, double value);
/* A colour at the playhead on a keyed colour row (value is colour JSON). */
void key_set_color(Studio *studio, const Row *row, const char *value);
/* A colour lane's channels at a time. */
ArgandColor lane_sample_color(const Lane *lane, double seconds);
char *lane_write_color(const Lane *lane);

void key_move(Studio *studio, int lane, int key, double seconds);
/* Every keyed value of the selection, in the order of the vocabulary. */
void lanes_collect(Studio *studio);
void key_ease(Studio *studio, int lane, int key);
int timeline_hit_time(void);
int timeline_hit_key(void);
int timeline_hit_play(void);
int timeline_hit_loop(void);
int timeline_hit_natural(void);
int timeline_hit_length(void);
/* A press on the track of the length, and a drag along it; x is the window column. */
void timeline_length_press(Studio *studio, int x);
void timeline_length_slide(Studio *studio, int x);
/* Set the timeline's length (the person chose it); keys past a shorter end are kept. */
void timeline_length(Studio *studio, double seconds);
/* After an edit: a screen whose length nobody chose follows its natural loop, up to 60 s. */
void timeline_settle(Studio *studio);
bool timeline_key(Studio *studio, const ArgandEvent *event);

/* packs.c: component packs (docs/PACKS.md), shipped and the person's own. */
typedef struct PackItem {
    char pack[64], pack_title[96], name[64], title[96], description[400];
    char targets[160];          /* the element kinds it applies to, space-separated */
    int w, h, pw, ph, rules;    /* its size, its preview's size, how many rules it has */
    double at;                  /* the preview's time, seconds */
    bool standalone, own;       /* placed on its own; from the person's own pack */
} PackItem;
bool packs_load(void);
/* A piece placed from a component follows it (packs.c): tie it to the component as it is now; read what it
 * follows; take every placed piece whose component has changed again, keeping what the person changed on it (one
 * step of undo; how many changed); and take the selected one apart into ordinary pieces. */
void pack_tie(Piece *piece, const char *pack, const char *component);
bool pack_tied(const Piece *piece, char *pack, size_t pack_capacity, char *component, size_t component_capacity);
int pack_follow(Studio *studio);
/* Who set a value of a piece that follows its component: HERE the person, on this piece (it differs from what the
 * component gives); BASE a level of the component's chain; STOCK nobody, so the op's own; NONE the piece follows no
 * component. part is the part's id (the piece's own for its fields), path a field in it, value what the piece has
 * there (JSON, or NULL). who receives the title of the level of the chain that gives a value there, "" where none
 * does; given (optional) that value, malloc'd JSON, or NULL. */
typedef enum PackOrigin { PACK_ORIGIN_NONE, PACK_ORIGIN_HERE, PACK_ORIGIN_BASE, PACK_ORIGIN_STOCK } PackOrigin;
PackOrigin pack_origin(const Studio *studio, const Piece *piece, const char *part, const char *path, const char *value,
                       char *who, size_t capacity, char **given);
/* The title of the component a piece follows, and of the one that is made from ("" when it has no base). */
bool pack_made_from(const Studio *studio, const Piece *piece, char *title, size_t title_capacity, char *base, size_t base_capacity);
bool pack_take_apart(Studio *studio, char *message, size_t capacity);
/* What of the packs could not be taken, in words, or NULL. */
const char *packs_trouble(void);
/* Every pack Argand Stage has (shipped and the person's own), registered in a scene. */
void packs_register(ArgandScene *scene);
void packs_free(void);
int pack_item_count(void);
const PackItem *pack_item(int index);
int pack_find(const char *pack, const char *component);
/* The packs in order: how many, and one's first component (its pack and title) with its count. */
int pack_group_count(void);
const PackItem *pack_group(int group, int *components);
/* A number that changes whenever the packs are indexed again. Where the chain of one of the person's own components
 * ends: the pack that ships and its component that the last base names; false for one with no base, or a chain that
 * stays among the person's own. */
int pack_generation(void);
bool pack_chain_end(int index, char *pack, size_t pack_capacity, char *component, size_t component_capacity);

/* The shelf by what things are (catalog.c): packs/components.json's groups and components, each with its looks (a
 * starter or a pack's component; the settings of each are looks too) and then the person's own components whose chain
 * ends at one of them; the packs of whole screens; where each pack item stands. A look has a starter or a pack item,
 * the other -1. */
typedef struct CatalogLook { char name[120]; int starter, pack; bool own; } CatalogLook;
int catalog_group_count(void);
const char *catalog_group(int group);
int catalog_count(void);
int catalog_group_of(int component);
const char *catalog_name(int component);
const char *catalog_what(int component);
int catalog_looks(int component, CatalogLook *out, int capacity);
int catalog_of_item(int item);
/* Whether the list says a text of a starter: its component's group, name or words, or its look's. */
bool catalog_answers(const char *starter, const char *wanted);
/* Whether a text holds another, ignoring case; an empty one is in none. */
bool studio_text_has(const char *text, const char *wanted);
bool catalog_screens(const char *pack);
bool catalog_lists(const char *pack);
/* The document of a registered pack, or NULL. */
const char *pack_document(const char *pack);
/* argand_scene_expand for a component: id NULL with target_op for the fields it merges; malloc'd or NULL with why. */
char *pack_expand(const PackItem *item, const char *id, const char *palette, const char *target_op, char *why, size_t capacity);
/* Fill a piece from an expansion: the root's fields, the parts, the rules and hidden parts; false without a root. */
bool pack_fill_piece(Piece *piece, const char *expanded);
bool pack_applies(const PackItem *item, const char *op);
/* fields with an expansion's target fields merged in; malloc'd. */
char *pack_apply_fields(const char *fields, const char *expanded);
/* Place a component at the centre of the view, or apply it to the selected piece. */
bool pack_place(Studio *studio, int index, bool apply);
bool pack_save_selection(Studio *studio, char *message, size_t capacity);
/* The desk's buttons of a placed component: keep it as a new component of the person's own, made from the one it
 * follows, never in place of one they have; or change the one it follows, theirs only (a shipped one stays as it is),
 * so every piece placed from it takes the change. That is one step of undo, which puts the component back too. */
bool pack_keep_selection(Studio *studio, char *message, size_t capacity);
bool pack_change_base(Studio *studio, char *message, size_t capacity);
/* Whether a piece follows a component of the person's own pack. */
bool pack_own(const Piece *piece);
/* Undo has left a state, or redo reached one: a component changed from the desk there goes back, or again. */
void packs_history(Studio *studio, const char *state, bool redo);
/* The name of the palette a colour story is; the kind of element the root of an expansion is, where its id is this. */
const char *pack_palette(int story);
bool pack_root_op(const char *expanded, const char *id, char *op, size_t capacity);
/* The component placed by the scene's place op in a scene of its own, at the time since it was first shown. */
const ArgandFrame *pack_preview(int index, int story, ArgandTimeUs now, char *why, size_t capacity);
void packs_open(Studio *studio);
/* Open the sheet with a filter typed (a pack's title, the shelf's filter). */
void packs_open_filtered(Studio *studio, const char *filter);

/* board.c: the example board. One thing that can be put on a screen, running, and round it the same thing in other looks
 * and motions, each of which can be placed as it stands. One board is open at a time. */
enum { MOVE_NONE, MOVE_UNROLL, MOVE_SLIDE, MOVE_RISE, MOVE_OPEN };
/* A piece that can be put on any screen: its ids are the board's until then, except where it has its own (a Gallery screen). */
typedef struct Made {
    char op[32], id[48], feed[32];
    char glyphs[20], colors[40];    /* how a whole screen is shown (Project) */
    int w, h, motion;
    bool under;                 /* goes beneath what is already placed */
    char *fields, *parts, *data;
} Made;
void made_free(Made *made);
bool made_fill(const Made *made, Piece *piece);
void board_show(BoardKind kind, int index, const Project *project, ArgandTimeUs now);
bool board_on(void);
bool board_shows(BoardKind kind, int index);
void board_close(void);
/* Other looks than these, by another lot. */
void board_shuffle(ArgandTimeUs now);
/* Painted in this box, with a hit for each tile (data: its number, -1 the thing itself) and for "other looks". */
void board_paint(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandKitHits *hits, int hit_tile, int hit_shuffle);
void board_focus(int tile);
int board_focused(void);
/* The pack item, or the starter, a tile of the board shows as it is; -1 for none. */
int board_tile_pack(int tile);
int board_tile_starter(int tile);
int board_count(void);
bool board_busy(void);          /* still looking for other looks */
void board_scroll(int lines);
/* An arrow key: true when it moved the focus. */
bool board_key(uint32_t key);
/* What a tile is, with its name in words; NULL where there is none. */
const Made *board_made(int tile, char *label, size_t capacity);
/* Put a tile on the screen, in the middle of what the stage shows, and select it. */
bool board_place(Studio *studio, int tile);
/* How many other looks one thing has, looked for until there are enough; -1 where it shows nothing itself. */
int board_check(BoardKind kind, int index, const Project *project, int enough, char *title, size_t capacity);
/* A sample or a Gallery screen in the look of a tile: kept until that screen is opened, which then has it. */
void board_choose(int tile);
bool board_chosen(BoardKind kind, int index, Project *project);
/* layers.c: text in lines of at most room cells; how many. */
int words_in_lines(const char *text, int room, char lines[][240], int capacity);
/* studio.c: the saved project of one of Argand Stage's own samples, malloc'd, or NULL; and how many there are. */
char *studio_sample_json(int index);
int json_sample_count(void);

/* codegen.c */
/* Text from a file as Markdown text on one line: what opens Markdown or HTML inside a line (\\ ` * _ [ ] < > & | ~)
 * escaped with a backslash, unsafe code points (project_code_unsafe) as ?. */
void md_text(SjBuffer *out, const char *text);
/* Text as one Markdown code span: nothing in it is a link, emphasis or HTML. */
void md_code(SjBuffer *out, const char *text);
/* Text as md_text writes it, or as a code span when GitHub's Markdown would make a link of it (://, www., @). */
void md_safe(SjBuffer *out, const char *text);
/* A name as a file and target name: a-z, 0-9 and single hyphens ("screen" when nothing is left). */
void name_slug(const char *name, char *out, size_t capacity);
char *codegen(const Project *project, int language);
/* The same as the export writes it unasked: with mock data on only where nothing else would bring a value. */
char *codegen_shown(const Project *project, int language);
/* A program as the export writes it: with carried, the project at its end in
 * comments for --import (carries says whether it fitted). */
char *codegen_program(const Project *project, int language, bool carried, bool *carries);
/* A program and its runtime in one file (argand_app.h, .rs, .go, .py or .ts inside it), carrying the project:
 * what export writes to single/, for one file to pass on. */
char *codegen_single(const Project *project, int language, bool *carries);
bool codegen_export(const Project *project, const char *directory, char *message, size_t capacity);
/* The same with the mock data of the project included, so that the programs start with it, or left out; what is left out is said. */
bool codegen_export_as(const Project *project, bool mock, const char *directory, char *message, size_t capacity);
extern const char *const language_labels[LANG_COUNT];

/* import.c: a program's source opened as a project (argand_scene_import). */
/* The project the source makes, and a report of what was read and what was not, a line each; false with why. */
bool import_source(const char *name, const char *source, size_t length, Project *out, char **report, char *why, size_t capacity);
/* Open a file as the project; false with the reason on the status line, the open project unchanged. */
bool studio_import(Studio *studio, const char *path);
/* Whether text names a source file by its extension, as a terminal pastes a dragged one. */
bool looks_like_source_path(const char *text, size_t length);

/* studio.c */
bool studio_mount(Studio *studio, ArgandNodeId parent);
void studio_frame(Studio *studio, ArgandTimeUs now, ArgandCellSize size);
bool studio_save(Studio *studio);
bool studio_open(Studio *studio, const char *path);
/* A background just placed, and selected, goes beneath every piece that is not one (always: whatever it is); whether
 * it went beneath any. */
bool studio_settle_background(Studio *studio, bool always);
/* Whether the screen holds as many pieces as it can; then the line at the bottom says what was not done, and why. */
bool studio_full(Studio *studio, const char *what);
/* Cells of a rectangle of the stage's frame that show something (main.c). */
int drawn_cells(const Studio *studio, int x0, int y0, int w, int h);
/* submission.c (not in the page): check a screen offered to the Gallery, write what may be published of it into
 * the directory preview (or NULL), and say so in JSON; the exit status, 0 when it may be published. */
int submission_check(Studio *studio, const char *path, const char *preview);
/* argand-stage --check-screens, --check-saved FILE and --check-document FILE (check_screens.c). */
int check_screens(void);
int check_file(const char *path, bool document);
/* The sample screens (samples.json, embedded). */
int sample_count(void);
bool sample_info(int index, char *slug, size_t slug_size, char *name, size_t name_size, char *note, size_t note_size);
int sample_find(const char *slug);
/* ---- Escape (escape.c) ---- */
/* Leaves the innermost thing a person is in, and only that. Every handler gives its Escape to this. */
void studio_escape(Studio *studio, const ArgandEvent *event);
/* What the line at the bottom says the next Escape does; NULL where nothing is open, or where its window says it. */
const char *studio_escape_says(const Studio *studio);
/* Try the screen out, or design it again. */
void studio_use_screen(Studio *studio, bool use);
/* With ARGAND_KIT_SCRIPT_TRACE set, prints what a person is in when it changed. */
void studio_states_trace(const Studio *studio);
/* The desk is about to turn to a part or a resource of what it shows, and back to where it was before that. */
void studio_deeper(Studio *studio);
void studio_back(Studio *studio);
void studio_deselect(Studio *studio);
void studio_row_leave(Studio *studio);
/* The answers that change nothing: the Save sheet cancelled, and the question about unsaved work answered with stay. */
void save_cancel(Studio *studio);
void leave_stay(Studio *studio);
/* A drag begins, before anything of it is done; and is taken back, the button still down. */
void studio_drag_start(Studio *studio, int drag);
void studio_drag_cancel(Studio *studio);
/* A key for the screen being used: whether it used it. */
bool studio_forward_key(Studio *studio, const ArgandEvent *event);

/* Another screen is open: lights its name for a moment. */
void studio_opened(Studio *studio);
/* A press in a sheet that opens something, and whether a press is only the second half of that one. */
void studio_press(Studio *studio, ArgandCellPoint at);
bool studio_press_again(const Studio *studio, ArgandCellPoint at);
bool studio_open_sample(Studio *studio, int index);
/* A scene document of the Gallery's (a catalogue entry) as a new screen: one piece holding the whole document. */
bool studio_open_document(Studio *studio, const char *id, const char *title, const char *line, const char *document);

#endif
