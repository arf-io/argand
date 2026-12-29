#ifndef ARGAND_SCENE_PROJECT_H
#define ARGAND_SCENE_PROJECT_H

#include <argand/scene.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A program of several screens, played from one document (argand.screens.v1,
 * docs/PROJECTS.md): each screen a scene of its own, the data they share,
 * and how one goes to another. It reads no clock, opens no file and calls no
 * server: time, input and what a source sent are handed to it, and what the
 * program has to do comes out as events.
 *
 *   {"schema": "argand.screens.v1", "size": {"columns": 80, "rows": 24},
 *    "opens": "overview",
 *    "screens": [{"id": "overview", "commands": [...]}, ...],
 *    "shared": [{"id": "wind", "kind": "number", "first": 12, "by": "connection"}, ...],
 *    "rules": [...],
 *    "moves": [{"id": "m1", "from": "overview", "to": "boats",
 *               "transition": {"name": "circular-iris", "durationUs": 420000},
 *               "back": {"transition": "reversed"}}, ...],
 *    "connections": [{"id": "weather", "reads": "json",
 *                     "take": [{"from": "/current/wind", "to": "wind"}]}, ...],
 *    "mock": {"on": false, "case": "everyday", "seed": 2030}}
 *
 * docs/PROJECTS.md names every member. One the player does not know is
 * refused, as is a move, a field or a part that is not there.
 *
 * A screen's "live" is a list as <argand/scene_feed.h> has it: values that
 * wander, clocks and logs, written while the screen is in view.
 *
 * A screen reads a shared field at /shared/<id>, and at /known/<id> whether
 * it has a value: false until the first one arrives. A rule asks for a move with the command
 * {"op": "emit-intent", "event": "/project/go", "payload": "m1"}: the id of a
 * move or of a screen, or "back". A screen that comes into view hears
 * /project/arrived, with the id of the one that was left as its payload,
 * which is "" for the first.
 *
 * One frame is one call of argand_scene_project_advance and one of
 * argand_scene_project_render. All calls are for one thread. */
typedef struct ArgandSceneProject ArgandSceneProject;

/* Zero members select stock behavior. scene is for every screen and for the
 * shared data: at most 1024 values and 160 rules each where it says nothing,
 * and otherwise as argand_scene_create has it. document bounds the document:
 * 16 MiB, 2^21 tokens and a depth of 64. events is how many events wait for
 * argand_scene_project_next_event before the oldest is dropped, 256.
 * prepare is called with every scene once the stock vocabulary is registered
 * and before its commands run, to add operations, callbacks or packs; screen
 * is NULL for the shared data. A failure of it refuses the document. */
typedef struct ArgandSceneProjectOptions {
    ArgandSceneOptions scene;
    ArgandJsonLimits document;
    uint32_t events;
    ArgandResult (*prepare)(void *context, ArgandScene *scene, const char *screen);
    void *context;
} ArgandSceneProjectOptions;

/* Read a document and make its screens. On failure nothing is made, and why,
 * with room for capacity bytes (it may be NULL), says "where: why". options
 * may be NULL. */
ArgandResult argand_scene_project_create(const ArgandAllocator *allocator, ArgandByteView document,
                                         const ArgandSceneProjectOptions *options, ArgandSceneProject **out,
                                         char *why, size_t capacity);
void argand_scene_project_destroy(ArgandSceneProject *project);
/* "where: why" for the last failure, or "" after a success. After an advance
 * that succeeded it can name a rule, a move or a source that was refused. */
const char *argand_scene_project_error(const ArgandSceneProject *project);

/* From the host. What these hand over takes effect in the next advance, in
 * the order it came. */
/* A shared field the program sets ("by": "program"), as JSON of its kind.
 * null: it has no value now; the last one stays, and /known/<id> is false.
 * INVALID_ARGUMENT for a field that is not there, is not the program's or is
 * of another kind; OUT_OF_RANGE past its limits. */
ArgandResult argand_scene_project_set(ArgandSceneProject *project, const char *field, ArgandByteView json);
/* An event for the rules of the screen in view, and then for those of any
 * screen. The event is a path as emit-intent takes it, payload JSON or
 * empty. WRONG_PHASE when 4096 wait already. */
ArgandResult argand_scene_project_raise(ArgandSceneProject *project, const char *event, double value, ArgandByteView payload);
/* Ask for a move by its id, for a screen by its id, or for "back". */
ArgandResult argand_scene_project_go(ArgandSceneProject *project, const char *move_or_screen);
/* What a source sent. It is read as the connection's "reads" says, and its
 * values go to the shared fields the connection names; control characters in
 * it are replaced. An answer that cannot be read changes no field and makes
 * the source failed. The rules get /data/<connection>/arrived, or .../failed. */
ArgandResult argand_scene_project_deliver(ArgandSceneProject *project, const char *connection, ArgandByteView bytes);
/* A source that did not answer, and why in plain words. */
ArgandResult argand_scene_project_fault(ArgandSceneProject *project, const char *connection, const char *why);

/* Mock data: from the next advance on, the fields that a connection sets, and
 * those of the program that the document's "mock" names, get values worked out
 * from the seed, their id and the time alone; the same at any frame rate and
 * in every language. name is a case: everyday, empty, one, long, wide,
 * missing, late, huge, below-zero, error or burst; "" for the document's, and
 * NULL for no mock data. seed is 0 for the document's, 2030 where it says
 * none. /source/<connection>/state is "mock". While it is on, deliver and
 * fault are refused with WRONG_PHASE, and what the program sets waits until it
 * goes off; then every other field has its first value again and none is known.
 * INVALID_ARGUMENT for a case that is not there, and for a project that has
 * no such field: nothing of it is made up, whatever its document says. */
ArgandResult argand_scene_project_mock(ArgandSceneProject *project, const char *name, uint32_t seed);
/* The case, or NULL while mock data is off. */
const char *argand_scene_project_mocking(const ArgandSceneProject *project);
/* What is there now, as JSON: "/shared/wind", "/known/wind",
 * "/source/weather/state", "/source/weather/age" or "/source/weather/why".
 * What was set, delivered or mocked is there from the next advance on. Empty
 * for a path that names nothing; borrowed until the next call. */
ArgandByteView argand_scene_project_value(const ArgandSceneProject *project, const char *path);
/* Input, for the screen in view at once; a key it does not take goes on to
 * the rules of any screen. A pointer press during a transition ends it and
 * goes nowhere else; any other gives the keys to the part it is on, if that
 * can take them. A key gets both the rules of the screen and those of any
 * screen; one that a part took only the rules that say whileTyping. key_text,
 * policy and out as in argand_scene_dispatch; for out's copied,
 * argand_scene_project_copied has the text. */
ArgandResult argand_scene_project_dispatch(ArgandSceneProject *project, const ArgandEvent *event, ArgandByteView key_text,
                                           const ArgandDispatchPolicy *policy, ArgandDispatchResult *out);
/* argand_tree_take_pressed_key for whichever screen a line of keys was pressed
 * on, "n next" for example: a loop of your own asks after each dispatch, and
 * gives the key to the program and then to the project as if it was typed. */
bool argand_scene_project_take_pressed_key(ArgandSceneProject *project, ArgandKeyInput *key, ArgandByteView *text);
/* argand_tree_set_finger_size for every screen. */
ArgandResult argand_scene_project_set_finger_size(ArgandSceneProject *project, ArgandCellSize cells);
/* What was last copied on the screen in view, or empty. */
ArgandByteView argand_scene_project_copied(const ArgandSceneProject *project);

/* What a clock in the live data shows at the project's time zero: Unix time,
 * and local time minus UTC. Until it is said, midnight of 1 January 1970, as
 * in ArgandSceneFeedOptions. OUT_OF_RANGE outside the years 0 to 9999 or more
 * than a day from UTC. */
ArgandResult argand_scene_project_set_clock(ArgandSceneProject *project, int64_t wall_seconds, int32_t utc_offset_seconds);
/* How many pixels a cell has where it is shown, for the pictures on every
 * screen, as argand_tree_set_cell_pixels. */
ArgandResult argand_scene_project_set_cell_pixels(ArgandSceneProject *project, ArgandCellSize pixels);

/* What happens at which time, so that every run draws the same cells
 * (docs/PROJECTS.md, "The same cells, twice"): a line such as
 * "at 1200 key b", its time in milliseconds, for a key, text, paste, move,
 * down, up, click, wheel, raise, set, go, webhook, answer, fault or dump. A
 * line is done in the first advance that reaches its time, before that frame;
 * the very first advance does none. It takes the place of an earlier one.
 * INVALID_ARGUMENT with "line 3: why" for a line that cannot be read or names
 * what is not there, and then nothing changes; a line that is refused when its
 * time comes makes that advance fail and is not done again. */
ArgandResult argand_scene_project_script(ArgandSceneProject *project, ArgandByteView text);
/* The file a dump line names, once its time has come: ask after every render
 * until present is false, and write the frame there. The lines after it wait
 * until it was asked for. path is borrowed until the project gets another
 * script or is destroyed. */
ArgandResult argand_scene_project_script_dump(ArgandSceneProject *project, ArgandByteView *path, bool *present);
/* How many lines are still to come. */
size_t argand_scene_project_script_left(const ArgandSceneProject *project);

/* Run up to now. Time starts at zero and is monotonic. The clock of a screen
 * stands still while it is not in view. With reduced motion moves are at once.
 * A rule or a formula that is refused stops nothing else: the rest of the
 * frame is done, and then the call returns that failure. */
ArgandResult argand_scene_project_advance(ArgandSceneProject *project, ArgandTimeUs now, ArgandMotionPolicy motion);
ArgandTimeUs argand_scene_project_time(const ArgandSceneProject *project);
/* The frame, at the document's size. It is borrowed until the next call.
 * generation, which may be NULL, counts the frames that differ: it is the
 * same as before when nothing changed. */
ArgandResult argand_scene_project_render(ArgandSceneProject *project, const ArgandFrame **out, uint64_t *generation);

/* What happened, for the program: every event of the screens and of the
 * rules for any screen, in order, once, but for those the host raised and
 * for /project/go itself.
 * /out/<name> is what a document says to its program by custom. The player's
 * own are /project/moved, with {"from": id, "to": id}, and /project/refused,
 * with {"asked": text, "why": text}, for a move that was not made. */
typedef struct ArgandSceneProjectEvent {
    ArgandByteView name;           /* The path. All views are borrowed until the next call of the project. */
    ArgandByteView screen;         /* The id of the screen it came from; empty for the rules of any screen. */
    ArgandByteView payload;        /* JSON, or empty. */
    double value;
    ArgandTimeUs at;               /* The project's time. */
    uint64_t dropped;              /* How many before it were dropped because nobody fetched them. */
} ArgandSceneProjectEvent;
/* present says whether there was one; out is zeroed when there was none. */
ArgandResult argand_scene_project_next_event(ArgandSceneProject *project, ArgandSceneProjectEvent *out, bool *present);

ArgandCellSize argand_scene_project_size(const ArgandSceneProject *project);
/* The id of the screen in view. During a transition it is the one that arrives. */
const char *argand_scene_project_screen(const ArgandSceneProject *project);
/* Whether a transition is on its way. */
bool argand_scene_project_moving(const ArgandSceneProject *project);
size_t argand_scene_project_screen_count(const ArgandSceneProject *project);
/* The id of a screen by its place in the document, or NULL. */
const char *argand_scene_project_screen_id(const ArgandSceneProject *project, size_t index);
/* The scene of a screen, or for NULL the one that holds the shared data; NULL
 * for a name that is not there. For reading: values the player keeps are
 * written over. Going to a screen that starts anew makes its scene anew. */
ArgandScene *argand_scene_project_scene(ArgandSceneProject *project, const char *screen);

#ifdef __cplusplus
}
#endif
#endif
