/* An Argand Stage project: one screen or several, each of pieces placed on a canvas of cells, compiled to a scene
 * document. Saved as `argand.project.v2` JSON while it uses nothing that needs more, and else as `argand.project.v3`
 * (docs/PROJECTS.md). */
#ifndef ARGAND_STUDIO_PROJECT_H
#define ARGAND_STUDIO_PROJECT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <argand/canvas.h>
#include <argand/json.h>
#include <argand/page_palette.h>
#include <argand/palette.h>

enum { PROJECT_PIECES = 256, PROJECT_UNDO = 128, PIECE_PARTS = 2048 };
/* The largest screen, for a project file, an import and the screen's form alike: the stage holds a frame of every
 * cell, about 100 bytes each, so the cells are bounded as well as each side. */
enum { PROJECT_COLUMNS_MAX = 4000, PROJECT_ROWS_MAX = 2000, PROJECT_CELLS_MAX = 1 << 20 };
/* The most a file may list: sources of the screen's files, and per piece, lists of live data, rules and hidden parts. */
enum { SOURCES_MAX = 4096, PIECE_FEEDS = 256, PIECE_RULES = 32, PIECE_HIDDEN = 256 };
/* What the scene holds with its stock options (ArgandSceneOptions, scene.h), which Argand Stage's scenes use: 32 triggers,
 * so 32 rules in all the pieces together, and 256 resources, the screen's own commands and the pieces' resource parts
 * together. A project past either is refused when it loads, not left for the stage to refuse. */
enum { PROJECT_RULES_MAX = 32, PROJECT_RESOURCES_MAX = 256, PROJECT_COMMANDS_MAX = PROJECT_RESOURCES_MAX };
/* A project of several screens: what the player takes (<argand/scene_project.h>), and what the Studio asks of a file. */
enum { PROJECT_SCREENS = 24, PROJECT_SHARED = 256, PROJECT_MOVES = 128, PROJECT_STARTS = 8, PROJECT_CONNECTIONS = 16,
       PROJECT_SCREEN_RULES = 128, PROJECT_FILE_MAX = 16 << 20 };
/* What undo keeps of the texts of its steps, each counted once. */
enum { PROJECT_UNDO_BYTES = 64 << 20 };
/* The most members one object of a project file may have, as the import's literals. */
enum { PROJECT_OBJECT_MEMBERS = 4096 };

/* One element of the scene vocabulary at a place on the canvas, with the
 * parts it brings: resources it names (a mesh, a paint) and elements inside
 * it (the window in a workspace, the layer on a modal stack). A part is a
 * whole command whose id begins "<piece id>-"; one with a "parent" is an
 * element and comes after the piece, one without is a resource and comes
 * before it. */
typedef struct Piece {
    char id[48], op[32];
    char called[96];    /* what it was placed as ("Snow globe"), or "": a name for a person, where it says nothing of its own */
    int x, y, w, h;
    char *fields;       /* the op's fields: a JSON object, expressions included */
    char *motion;       /* optional {"x"|"y"|"width"|"height": {"track": ...}}: geometry that moves */
    char **parts;       /* as many as it brings, up to PIECE_PARTS (a whole Gallery screen is one piece) */
    int part_count, part_capacity;
    /* What the piece does when the screen runs, or NULL:
     *   {"feeds": [...], "rules": [...], "hidden": [part ids]}
     * feeds: live data written into it or its parts (<argand/scene_feed.h>);
     * rules: when it raises an event, set an option, show, hide or focus
     * an element (compiled to scene triggers); hidden: parts that start
     * hidden, for a rule to show. */
    char *data;
    /* The pack component it was placed from, while it follows it, or NULL:
     *   {"pack": NAME, "component": NAME, "was": {the component as it was}}
     * was: the component's document when the piece last took it. When the
     * component is changed, what the person changed on the piece is told from
     * what the component changed by comparing the piece with was, and the piece
     * takes the component again with those changes of its own (packs.c). */
    char *placed;
} Piece;

/* A text that several hold: what is on a screen that is not in view, and in every step of undo that did not change it. */
typedef struct Kept { int holders; size_t bytes; char text[]; } Kept;
Kept *kept_new(const char *text);
Kept *kept_hold(Kept *kept);
void kept_drop(Kept *kept);

/* One of several screens. A person sees the name; the id is made from the first name and stays. */
typedef struct Screen {
    char id[48], name[64];
    bool anew;          /* on return it starts from the beginning, not as it was left */
    Kept *body;         /* what is on it, as a file has it: of the screen in view only as it was when it came into view */
} Screen;

/* The members up to the pieces are of the screen in view, but for name, columns, rows, share and share_date. */
typedef struct Project {
    char name[64];
    int columns, rows, story;
    char background[12];
    double seconds;     /* the length of the timeline: 60 s for a new screen, or its natural loop */
    bool seconds_chosen;        /* the person set the length; otherwise it follows the natural loop */
    /* Commands that run before the pieces, each a JSON object: the screen's
     * own resources (paints, materials, palettes, fonts, images, art...)
     * and values. Compiled in an order where each comes after what it names. */
    char **commands;
    int command_count;
    char *note;         /* what the screen is for and what to look at, or NULL */
    char share[8];      /* may the public Gallery show it: "yes", "no", or "" not answered */
    char share_date[16];        /* when that was answered */
    char glyphs[20];    /* what every picture is drawn with, by the SDK's name ("braille"), or "": as each asks */
    char colors[40];    /* the palette the whole screen is shown in (a page palette, or a shipped one's id), or "": its own */
    char feed[32];      /* a Gallery screen's feed (apps/exhibits/<id>/feed.c) that runs with it, or "" */
    char *sources;      /* where its files came from: [{"id": resource, "from": text}], or NULL */
    char *script;       /* a Gallery document's steps after its commands, as a list: advance, render, text and paste,
                         * played over the timeline as the Gallery's player plays them; or NULL */
    Piece pieces[PROJECT_PIECES];
    int count;
    /* The screens, or none: a project of the one screen that is here, as every project was before 3.0. */
    Screen screens[PROJECT_SCREENS];
    int screen_count, screen_at, opens;
    /* Of the whole project, as the file has them: lists of objects, and an object; or NULL. */
    char *shared, *moves, *connections, *mock;
} Project;

void project_init(Project *project, const char *name, int columns, int rows, int story);
/* Whether a step can be in a screen's script ({"advance": us}, {"render": true}, {"text": s}, {"paste": s}); why not. */
bool project_script_step(const ArgandJson *j, uint32_t at, const char *what, char *why, size_t capacity);
/* Where a resource's file came from (a font of the tdfiglet collection, a file by name), kept with the project. */
void project_source_set(Project *project, const char *id, const char *from);
bool project_source_get(const Project *project, const char *id, char *out, size_t capacity);
void project_source_rename(Project *project, const char *from, const char *to);
void project_clear(Project *project);
bool project_copy(Project *to, const Project *from);
/* A new piece on top; its id is the op with the lowest free number. NULL when full. */
Piece *project_add(Project *project, const char *op, const char *fields, int x, int y, int w, int h);
void project_remove(Project *project, int index);
/* Move a piece up (+1) or down (-1) the stack; returns its new index. */
int project_reorder(Project *project, int index, int direction);
int project_find(const Project *project, const char *id);
bool piece_set_fields(Piece *piece, const char *fields);
bool piece_set_motion(Piece *piece, const char *motion);
/* The screen's commands: append (at == count), replace, or remove (command NULL). */
bool project_command_put(Project *project, int at, const char *command);
/* Replace them all with the commands of a JSON array. */
bool project_commands_set(Project *project, const char *array);
/* As a JSON array, in the order they were made; malloc'd. */
char *project_commands_json(const Project *project);
/* The index of the command with this id, or -1. */
int project_command_find(const Project *project, const char *id);
/* Whether a screen of columns x rows is within the bounds above; otherwise false with why. */
bool project_size_valid(double columns, double rows, char *why, size_t capacity);
/* Whether a define command makes a value a screen may hold among its own commands: one with a path, not under /studio/,
 * which Argand Stage keeps for the values it makes for a piece's rules. */
bool project_screen_value(const char *command);
/* Where a project may hold a command of an op of the scene's vocabulary (vocab.h): "commands,parts" for a resource
 * (the screen's own commands, a piece's parts), "pieces,parts" for an element, "" for anything else, held nowhere. */
struct Op;
const char *project_op_places(const struct Op *op);
/* The most a piece's place or size may be, in cells, either way: a number past it is refused, never cast. */
enum { PROJECT_PLACE_MAX = 1000000 };

/* Whether a screen can be shown so: "" or a glyph style's name; "" or a palette the scene's look command takes. */
bool project_glyphs_valid(const char *name);
bool project_colors_valid(const char *name);
/* The colours a palette's name stands for, as a page. */
bool project_palette(const char *name, ArgandPagePalette *out);

/* Replace a piece's parts with the commands of a JSON array (NULL or "[]": none). */
bool piece_set_parts(Piece *piece, const char *array);
/* Add one part, a copy of a command; false when the piece holds PIECE_PARTS or memory is not there. */
bool piece_add_part(Piece *piece, const char *command);
/* The parts as a JSON array; malloc'd. */
char *piece_parts_json(const Piece *piece);
/* Keep what a piece was placed as: the text as a name may be (project_name_from). */
void piece_call(Piece *piece, const char *called);

/* The period after which every looping track and wave of the screen
 * repeats, in seconds: the least common multiple of their periods (to the
 * millisecond). Zero when nothing loops, or when that period is longer
 * than an hour. */
double project_natural_loop(const Project *project);

/* What a file may hold. A code point that can end a line, reorder text or hide in it where generated text is
 * read (controls, U+2028, U+2029, bidi controls and marks, U+FEFF) is unsafe. A name holds none of them and no
 * slash; project_name_from makes one from any text (a file's name). An id is a scene id shorter than capacity. */
bool project_code_unsafe(uint32_t code);
bool project_name_valid(const char *name, char *why, size_t capacity);
void project_name_from(const char *text, char *out, size_t capacity);
bool project_id_valid(const char *id, size_t capacity);

/* The project file, and its reading. Both produce or need valid JSON. project_load refuses a file whose
 * name, ids, ops, colour, Gallery answer or feed name fall outside what they may hold (see above). */
char *project_save(const Project *project);
bool project_load(Project *project, const char *json, char *error, size_t capacity);
/* The live data of the screen as <argand/scene_feed.h> reads it: a JSON array. */
char *project_feeds(const Project *project);
/* What the rule compiled to trigger number does, in words; false when there is none. */
bool project_rule_words(const Project *project, int number, char *words, size_t capacity);

/* The compiled scene: the array of commands, and the whole document. */
char *project_steps(const Project *project);
/* The same as Studios up to 2.1.1 wrote it, to know a program they exported by; malloc'd. */
char *project_steps_earlier(const Project *project);
char *project_document(const Project *project);
/* The commands that place one piece: its slot and the element itself. */
char *piece_steps(const Piece *piece);
/* Only the slot, for a cheap update while a piece is dragged. */
char *piece_slot(const Piece *piece);

/* ---- several screens (screens.c) ---- */

/* Make the project one of several screens, with the one it has as the first; false without memory. */
bool project_widen(Project *project);
/* Whether the file has to be of the third version, because it holds what the second cannot say. */
bool project_is_wide(const Project *project);
int project_screen_find(const Project *project, const char *id);
/* Put a screen on the stage: the members of Project above are then its own. */
bool project_screen_show(Project *project, int index);
/* A new screen after the one in view, empty or a copy of it, and on the stage. False when there are 24. */
bool project_screen_add(Project *project, const char *name, bool copied);
/* Take a screen away with the moves from and to it; not the only one. */
bool project_screen_remove(Project *project, int index);
/* Move it up (-1) or down (+1) the list; returns its new place. */
int project_screen_reorder(Project *project, int index, int direction);
/* A screen of its own, to read: what is on it, without the others. */
bool project_screen_read(const Project *project, int index, Project *out);
/* What is on the screen, as a file of the third version has it, without its id and name; malloc'd. */
char *project_screen_body(const Project *project);
/* The screens of another project after the ones that are here; how many came. */
int project_screens_bring(Project *project, const Project *other);
/* What the moves and the shared data say of a piece of the screen in view follows its new name. now NULL: the piece is gone,
 * and with it each way it started a move and what it gave to a field. How many places it was. */
int project_piece_renamed(Project *project, const char *was, const char *now);

/* The lists of a project are texts: an entry is added, or the one at a place replaced or taken away (NULL). */
int project_list_count(const char *list);
char *project_list_at(const char *list, int at);
int project_list_find(const char *list, const char *id);
bool project_list_put(char **list, int at, const char *entry);
/* An id made from a name, that no entry of the list has ("Chosen boat": chosen-boat). */
void project_list_id(const char *list, const char *name, const char *otherwise, char *out, size_t capacity);

/* Why the lists of the project cannot be so, or true: every member known, every name one that is there. */
bool project_lists_check(const Project *project, char *why, size_t capacity);
/* The shared fields for the one scene of the stage, as a list of commands: each with the value it starts as. */
char *project_shared_defines(const Project *project);
/* The whole project as the player takes it (argand.screens.v1). */
char *project_screens_document(const Project *project);
/* Its data alone, the same way: every screen is there and empty. For checking the lists, and for the data on the stage. */
char *project_data_document(const Project *project);

/* Undo. A step holds one text for each screen and one for the rest, shared with the other steps where they are the
 * same; at is the screen that was in view. */
typedef struct HistoryStep { Kept *rest; Kept *screens[PROJECT_SCREENS]; char at[48]; } HistoryStep;
typedef struct History { HistoryStep steps[PROJECT_UNDO]; int count, at; } History;
/* Record the project as it stands (after an edit). */
void history_push(History *history, const Project *project);
/* The screen on which something changes comes into view with it. */
bool history_undo(History *history, Project *project);
bool history_redo(History *history, Project *project);
void history_clear(History *history);
/* The project file of the step it is at, or of an earlier one (back: how many); malloc'd, NULL where there is none. */
char *history_text(const History *history, int back);
/* Go back to the last step with this text and forget what came after it; false when none has it. */
bool history_drop_to(History *history, const char *text);
/* How many bytes the steps keep. */
size_t history_bytes(const History *history);

/* For screens.c: one screen's file of the second version, with as many rules as may be on it. */
bool project_load_one(Project *project, const char *json, int rules, char *error, size_t capacity);
bool project_load_wide(Project *project, const ArgandJson *json, char *error, size_t capacity);
char *project_save_wide(const Project *project);
/* Let go of what is on the screen in view, and leave the rest. */
void project_view_clear(Project *project);

#endif
