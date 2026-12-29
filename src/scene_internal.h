#ifndef ARGAND_SCENE_INTERNAL_H
#define ARGAND_SCENE_INTERNAL_H

#include <argand/color_map.h>
#include <argand/color_picker.h>
#include <argand/controls.h>
#include <argand/event_rules.h>
#include <argand/scene.h>
#include <argand/scene_feed.h>
#include <argand/terminal_view.h>

#include "expression_internal.h"
#include "part_move.h"
#include "heap_internal.h"
#include "inner_names.h"

/* The latest scene time: 2^53 - 1 us, 285 years, the last one a double and a
 * JSON number hold exactly. Absolute times are refused beyond it. */
#define SCENE_LAST_US UINT64_C(9007199254740991)

enum { SCENE_ERROR_BYTES = 384 };

typedef struct ValueMeta {
    bool readonly;
    char *bind_element, *bind_field;
} ValueMeta;

typedef struct Trigger {
    bool used;
    int id;
    ArgandJson *command;           /* Authored command, for snapshots. */
    int target, source;            /* Value slots; source is the scalar form's slot or -1. */
    ArgandCondition *condition;    /* Scalar leaf or tree; NULL with a guard expression. */
    ArgandExpression *guard, *formula, *data;
    int action, edge;
    double value;
    bool from_intent;
    uint64_t debounce_us, cooldown_us;
    char *event;                   /* the event path it waits for, or NULL; the C library's memory, as its documents are */
    bool typing;                   /* It also waits for its key while a part takes it. */
    bool last_truth, pending, pending_truth, has_fired;
    uint64_t pending_us, last_fire_us, pending_intent, last_intent;
    uint64_t fire_count;
    ArgandJson *commands;          /* Extension: commands run when it fires. */
} Trigger;

typedef struct Pending {
    bool used;
    int id;
    uint64_t at_us, sequence;
    char *command;
    size_t length;
} Pending;

/* A timer of the scene. One that waits for quiet and has said so stays, not armed, until the next input. */
typedef struct Timer {
    char *id;                      /* on the scene's allocator */
    uint64_t after_us, due_us;
    int restart;                   /* scene_events.c: once, at every input, every time */
    bool armed;
} Timer;

typedef struct Intent {
    bool used;
    uint64_t id, at_us, message_sequence;
    double value, message_id, action_id;
    char *event;                   /* its path; the C library's memory */
    ArgandJson *payload;
    bool taken;                    /* A key some part took: only for the rules that want it all the same. */
} Intent;

typedef struct StyleRule {
    bool used, enabled, truth;
    int id, priority;
    ArgandJson *command;           /* Normalized arguments with op, for snapshots. */
    ArgandCondition *when;
    ArgandExpression *guard;
    char op[96], role[64];
    char *element;                 /* the id it selects, or NULL for any; on the scene's allocator */
    int selected, checked, focused, hovered, pressed; /* -1 matches either state. */
    ArgandJson *style;             /* Field name: literal, or a mapped number. */
} StyleRule;

typedef struct Memory { void *data; size_t size; int refs; void (*release)(void *data); } Memory;
/* A shared object with a reference per model holding it: resource objects
 * and callback instances. */
typedef struct Shared {
    void *data;
    int refs;
    void (*destroy)(void *data);
    void (*release)(void *user, void *data);
    void *user;
} Shared;
typedef struct Instances { Shared **items; size_t count; } Instances;

typedef struct Resource {
    char *id, *op;
    ArgandJson *args;              /* Normalized arguments. */
    Shared *object;
    uint64_t order;
    Instances instances;           /* Callback instances and kept memory the object uses. */
} Resource;

typedef struct Element {
    char *id, *op, *parent, *role, *hook;
    ArgandJson *args;              /* Authored fields, merged over updates. */
    char *realized;                /* Resolved fields of the last realization. */
    ArgandNodeId node;
    uint64_t order;
    bool dynamic, dirty, fresh;    /* fresh: its node must be mounted anew. */
    bool moves;                    /* Its fields follow the time, or what another part shows. */
    bool renew;                    /* A resource it names is another object now: realize it, whether or not a field changed. */
    bool bound_before;             /* Survives a remount, which clears node before the op runs. */
    bool says;                     /* The name of its node is the scene's, not one the program gave. */
    bool collects;                 /* Its op turns output of the component into events. */
    uint64_t told[4];              /* What events of a terminal said last (scene_terminal.c), and of what size it was. */
    ArgandCellSize told_size;
    bool attempted;                /* Trial only: realization was attempted. */
    Memory *memory;
    Instances instances;           /* Callback instances the node uses. */
    char *live_before;             /* Trial only: property values before this transaction touched the node. */
    ArgandTimeUs authored_us;      /* Scene time of the last command that changed args. */
    ArgandNodeId click_node;       /* The node a click rule opened to input, and what was closed before. */
    bool click_focus, click_hit;
    ArgandExpression *shown_when;  /* scene_shown.c: when the part is there; NULL when that is a plain yes or no. */
    uint64_t shown_after, waits_since; /* How long an answer has to hold, and since when a new one does. */
    bool answer, answered, waits;  /* What the condition last said for long enough, whether it was asked, and whether it now
                                    * says something else. */
    bool told_hidden, hidden_closes; /* By the hide command; and hidden, it leaves no empty place in a box. */
    ArgandMoveLook enter, leave;   /* How it comes and goes; a length of zero is at once. */
    bool leave_reversed;           /* It goes as it comes, backwards. */
    bool stood, stands;            /* Whether it was asked where it stands, and whether it is there or on its way there. */
    bool moving, by_leave;         /* It is on its way, there or away as it stands, and which of the two looks that has. */
    uint64_t move_since;
    double move_from;              /* The share of the way it had then, as ArgandNodeMove has it. */
} Element;

/* What rules say of an element the scene does not have, the last value of
 * each field as one command: values set on it, which it gets when it is
 * made, or, with a parent, the command that makes it once the parent is
 * there. An element can have one of each. */
typedef struct Kept {
    char *id, *parent, *command;
    bool refused;                  /* The element did not take it: the next time it is left out. */
} Kept;

/* How the whole scene is shown, as the look command says it. All zero: the
 * scene says nothing of it, and it stays the host's choice. */
typedef struct SceneLook {
    bool said;
    ArgandGlyphStyle glyphs;
    char colors[40], made[40];     /* Palettes by name; empty colors: as it was made. */
} SceneLook;

/* An event as the project that plays the scene gets it, and those of a transaction in order. */
typedef struct Told { struct Told *next; char *event, *payload; double value; uint64_t at_us; } Told;
typedef struct ToldList { Told *first, *last; size_t count; uint64_t dropped; } ToldList;
/* Bytes a terminal of the scene gets once the transaction that brings them stands. */
typedef struct TerminalWrite {
    struct TerminalWrite *next;
    char *id, *bytes;              /* Behind it, in the same block. */
    size_t count;
    bool reset;
} TerminalWrite;

typedef struct Model {
    TerminalWrite *writes;         /* Trial only. */
    ArgandStore *store;
    Kept *kept;
    size_t kept_count;
    ValueMeta *meta;
    uint32_t meta_count;
    Trigger *triggers;
    Pending *pending;
    Timer *timers;                 /* timer_count of them, at most options.schedules. */
    size_t timer_count;
    Intent *intents;
    StyleRule *styles;
    Element **elements;
    size_t element_count, element_capacity;
    Resource *resources;
    size_t resource_count;
    ArgandTimeUs time;
    uint64_t step, next_intent, next_sequence, next_order;
    bool started;
    bool fresh_tree;               /* reset: realize into a new tree at commit. */
    bool restarted;                /* And that is because the root is shown from its start: the time goes on. */
    char *focus;                   /* A focus request, handed to the scene at commit; NULL for none. */
    SceneLook look;
    ToldList told;                 /* Raised in this transaction, of a played scene. */
} Model;

typedef struct OpEntry { ArgandSceneOp op; char *name; bool stock; } OpEntry;  /* stock: registered by argand_scene_register_stock. */
typedef struct CallbackEntry { ArgandSceneCallback callback; char *name; bool stock; } CallbackEntry;
/* Register a callback of the stock vocabulary: help marks it "stock" until
 * an application registers the name again. */
ArgandResult scene_register_stock_callback(ArgandScene *scene, const ArgandSceneCallback *callback);
/* argand-weave, argand-sway and argand-tide (scene_formulas.c). */
ArgandResult scene_register_formulas(ArgandScene *scene);

/* Input and time commands wait here until their transaction commits, then
 * run in order: they route through the tree as host input does. */
enum { SCENE_INPUTS = 32, SCENE_INPUT_TEXT = 512 };
typedef struct SceneInput {
    bool time;
    ArgandEvent event;
    char text[SCENE_INPUT_TEXT];
    size_t text_bytes;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} SceneInput;
uint32_t scene_key_of(ArgandByteView name);
/* The name of a key that types nothing, NULL when it has none. */
const char *scene_key_name(uint32_t key);

/* A page palette by its name, or one made of a shipped palette by its id. */
bool scene_named_palette(const char *name, ArgandPagePalette *out);

/* The event whose rule runs its commands now, in *view, or NULL when there is none. */
const ArgandExpressionIntent *scene_fired(const ArgandScene *s, const Model *m, ArgandExpressionIntent *view);

struct ArgandScene {
    SceneInput *inputs;            /* SCENE_INPUTS entries, made on first use. */
    size_t input_count;
    ArgandAllocator allocator;
    ArgandSceneOptions options;
    ArgandTree *tree;
    Model *model;                  /* Committed. */
    Model *trial;                  /* During a transaction. */
    OpEntry *ops;
    size_t op_count, op_capacity;
    CallbackEntry *callbacks;
    size_t callback_count, callback_capacity;
    char error[SCENE_ERROR_BYTES];
    bool deferred, dirty_values, in_trigger;
    uint64_t fired;                /* The event whose rule runs its commands now: what they work out may read it. */
    int depth;                     /* Nested command depth. */
    ArgandJsonWriter *scratch;
    ArgandMotionPolicy motion;
    uint64_t executing_pending;
    bool due_ran, careful;         /* This run of steps met a due command; it tries each on a copy first. */
    char refused[SCENE_ERROR_BYTES]; /* Due commands this run of steps dropped, and why. */
    const char *awaited;           /* An element a command may name although it is not there yet. */
    Model *eval;                   /* The model expressions read while resolving. */
    ArgandExpressionHost host;
    uint64_t next_change;          /* The earliest time another tick of the same model could do anything: not after
                                      the tick's own time when the next one may, UINT64_MAX when no rule waits. */
    bool hold;                     /* A track stays between its keys: a color's channel is read. */
    bool beyond;                   /* A track read since this was cleared had passed its keys, as a spring does. */
    unsigned reads;                /* What the host leaves compiled last read: ARGAND_EXPRESSION_CLOCK, _MOTION. */
    int restore_slot;              /* Trigger slot a snapshot restore places, or -1. */
    char *focus;                   /* Element to focus once the tree is next published; NULL for none. */
    ArgandColorMap *look_map;      /* The colors of the committed look, which the tree borrows. */
    int own_registration;          /* Inside argand_scene_register_stock. */
    bool foreign;                  /* An operation or callback from outside the stock set has been used, or the
                                    * application put a part of its own in the tree: what those draw may change
                                    * for reasons the scene cannot see, so every render paints. */
    int own_depth;                 /* Inside the scene's own work on its tree. */
    uint64_t own_from, own_parts;  /* The tree's count of parts when that work began; the parts the scene made. */
    bool resettling;               /* Inside the second sync pass. */
    bool by_steps;                 /* The conditions of parts were followed step by step, or come from a snapshot: settling
                                    * asks them only for an answer, and does not begin or end a wait. */
    struct HostName { ArgandNodeId node; char *name; } *host_names;
    size_t host_name_count;
    struct ScenePack *packs;       /* Registered component packs (scene_pack.c). */
    size_t pack_count, pack_capacity;
    ArgandShaderPainter painter;   /* Of every shader in the scene; zeroed, there is none. */
    struct SceneShader *shaders;   /* The elements' shaders (scene_shader.c). */
    uint32_t key_told;             /* The character of the key before this event, whose text may still come by itself: it
                                    * is that press, not another. 0 when there is none. */
    char *click;                   /* The part a press began a click on, NULL for none, and the pointer that pressed. */
    ArgandPointerId click_pointer;
    /* scene_drive.c: of a scene that a project plays, but for commits and rests_until, which every scene has. */
    bool played;                   /* Its events are told, and are over once the rules were asked. */
    bool giving, arriving;         /* An event is the project's own; what is written is what the scene starts from. */
    ToldList told;                 /* Of the transactions that were accepted. */
    uint64_t commits;              /* How many were. */
    uint64_t rests_until;          /* Before this time an advance finds nothing to do; 0 when that is not known. */
    char key_path[64];             /* The key the last input was, empty for none, */
    bool key_taken;                /* and whether a part took it. */
    bool restoring;                /* Putting the tree back after a refusal: what was accepted before is accepted. */
};

struct ArgandSceneArgs {
    ArgandScene *scene;
    const ArgandJson *json;
    uint32_t object;
    const ArgandSceneField *fields;
    size_t field_count;
    void **texts;                  /* Decoded text owned for the call. */
    size_t text_count, text_capacity;
    bool text_refused;             /* A text was read as empty for want of memory: the op is refused. */
};

struct ArgandSceneContext {
    ArgandScene *scene;
    Model *model;
    const char *at;                /* Error path prefix. */
    Element *element;
    ArgandNodeId parent;
    const ArgandSceneArgs *args;
    bool failed;
    Instances *instances;          /* Realization: instances made so far. */
    Shared *provided;              /* Resource ops: the object handed over. */
    bool resource;
    uint32_t moved;                /* Realization: a bit per ArgandPropertyId whose argument is what input made of it, not
                                    * what the document says. */
};
/* Whether the argument of a field with that property is a person's doing: it may not fit what the document says now. */
static inline bool scene_moved(const ArgandSceneContext *c, ArgandPropertyId id) { return (c->moved >> id & 1u) != 0; }

/* scene.c: a bit per name for a field without a property that does not say what it said when the element was last made or
 * updated. What a person did since then stays while its bit is not set. */
uint32_t scene_said_anew(const ArgandSceneContext *c, const char *const *names, unsigned count);

/* scene_picker.c: what a person did with a color picker, as the model's color and as events. `from` is the path of what
 * raised it, without the event's name. */
ArgandResult scene_color_events(ArgandScene *scene, Model *model, const Element *owner, const char *from, const ArgandColorPickerEvent *event);
/* scene_drive.c */
#define SCENE_GO "/project/go"
typedef struct SceneGiven { const char *event; double value; ArgandByteView payload; } SceneGiven;
typedef ArgandResult (*SceneWrite)(void *user, ArgandScene *scene, Model *model);
/* One transaction: what write puts in, one tick for all of it, and then the events that a rule waits for, each with a tick
 * of its own. arriving: the rules take what was written as how things stand, and do not fire for it, and parts stand where
 * they stand without coming or going. */
ArgandResult scene_change(ArgandScene *scene, bool arriving, SceneWrite write, void *user, const SceneGiven *events, size_t count);
/* In a write: a value of the scene, readonly or not. A path that is not there is passed over. */
ArgandResult scene_put(ArgandScene *scene, Model *model, const char *path, const ArgandJson *json, uint32_t token);
/* A key the scene did not get itself (NULL for none), and that there was input. */
ArgandResult scene_hear(ArgandScene *scene, const char *key, bool taken, bool input, bool *used);
bool scene_listens(const ArgandScene *scene, const char *event);
/* A value the project keeps: /shared/, /known/ and /source/. */
bool scene_project_path(const char *path);
/* The next of what was told, or NULL; free it with scene_told_free. */
Told *scene_told_take(ArgandScene *scene);
void scene_told_free(const ArgandScene *scene, Told *told);
void scene_told_drop(const ArgandScene *scene, ToldList *list);
ArgandResult scene_tell(const ArgandScene *scene, Model *model, const Intent *intent);
/* The trial is the model now. */
void scene_committed(ArgandScene *scene);
/* After a tick: let go of events that were raised before it, up to this id. */
void scene_intents_retire(ArgandScene *scene, Model *model, uint64_t before);
void scene_settle_rest(ArgandScene *scene);
bool scene_rests(const ArgandScene *scene, ArgandTimeUs now);

/* scene.c */
/* A transaction: a copy of the model to work on, and its acceptance, or its end when r is a failure. */
ArgandResult scene_begin(ArgandScene *scene, Model **trial);
ArgandResult scene_finish(ArgandScene *scene, Model *trial, ArgandResult r);
void scene_instances_drop(ArgandScene *scene, Instances *list);
/* Let go of what an element's operation remembers from one realization to the next. */
void scene_memory_drop(ArgandScene *scene, Element *e);
ArgandResult scene_fail(ArgandScene *scene, const char *at, const char *message);
/* Add a message to a list of them, kept to SCENE_ERROR_BYTES. */
void scene_note(char list[SCENE_ERROR_BYTES], const char *message);
ArgandResult scene_run(ArgandScene *scene, Model *model, const ArgandJson *json, uint32_t token, const char *at, bool nested);
ArgandResult scene_run_text(ArgandScene *scene, Model *model, ArgandByteView text, const char *at);
Element *scene_element(const Model *model, const char *id);
/* scene_terminal.c: give the terminals what the transaction wrote to them, or forget it. */
ArgandResult scene_terminal_writes(ArgandScene *scene, Model *m);
void scene_terminal_forget(ArgandScene *scene, Model *m);
bool scene_terminal_event(const ArgandScene *scene, const Element *owner, ArgandNodeId node, ArgandTerminalViewEvent event, const char **what, double *value);
/* The callback an argument names, for a use that says itself when what it gives has changed: other than
 * argand_scene_context_callback it does not have every later render paint. */
const ArgandSceneCallback *scene_known_callback(ArgandSceneContext *context, ArgandSceneArg arg);
/* The resource a JSON string token names, or NULL. */
const Resource *scene_resource_at(const Model *model, const ArgandJson *j, uint32_t token);
/* The element a JSON string token names, read in place: an id is as long as the scene allows. */
Element *scene_element_at(const Model *model, const ArgandJson *j, uint32_t token);
/* A string token as text of the scene's own (free it with scene_text_free): INVALID_ARGUMENT when the token is not a
 * string, ALLOCATION_FAILED when there is no memory. */
ArgandResult scene_text_copy(ArgandScene *s, const ArgandJson *j, uint32_t token, char **out);
void scene_text_free(ArgandScene *s, char *text);
/* text set in place of what *slot held (NULL: nothing); false when there is no memory, and *slot is as it was. */
bool scene_text_set(ArgandScene *s, char **slot, const char *text);
/* The value slot a JSON string token names, read in place; NONE when none does. */
uint32_t scene_store_find_token(const ArgandStore *store, const ArgandJson *j, uint32_t token);
/* Whether a JSON string token's text begins with /, read in place. */
bool scene_json_text_absolute(const ArgandJson *j, uint32_t token);
/* Whether a rule showed this part inside a page that is hidden. */
bool scene_awaits(const Model *model, const char *id);
ArgandResult scene_model_clone(ArgandScene *scene, const Model *source, Model **out);
void scene_model_destroy(ArgandScene *scene, Model *model);
Model *scene_model_new(ArgandScene *scene);
ArgandResult scene_element_remove(ArgandScene *scene, Model *model, const char *id);
ArgandResult scene_bind_write(ArgandScene *scene, Model *model, uint32_t slot);
const ArgandExpressionHost *scene_host(ArgandScene *scene);
/* argand_expression_compile with the scene's leaves, marking what they read. */
ArgandResult scene_expression_compile(ArgandScene *scene, const ArgandStore *store, ArgandExpressionLanguage language, const ArgandJson *json,
                                      uint32_t token, ArgandExpression **out);
/* Help for a field whose table gives none (scene_help_text.c): by "op:path"
 * (list items have no index in path), else by "parent.name". NULL when the
 * table has none. */
enum { SCENE_HELP_PATH = 256 };
const char *scene_help_text(const char *op, const char *path, const char *parent, const char *name);
bool scene_text_valid_id(const ArgandScene *s, const char *id);
bool scene_event_path(const char *path);
/* A copy of text in the C library's memory (free()), for the members of triggers and intents; NULL without memory. */
char *scene_event_dup(const char *text);
/* A text made by a format, as long as it comes out, on the scene's allocator (scene_text_free); NULL without memory. */
char *scene_built(ArgandScene *s, const char *format, ...);
bool scene_value_in_use(ArgandScene *scene, const Model *model, uint32_t slot);
ArgandResult scene_probe(ArgandScene *scene, Model *model, const ArgandJson *json, uint32_t token, const char *at);
ArgandResult scene_resource_remove(ArgandScene *scene, Model *model, const char *id, const char *at);
void scene_model_reset(ArgandScene *scene, Model *model);
ArgandResult scene_validate_binding(ArgandScene *scene, Model *model, const char *element, const char *field, uint32_t slot,
                                    const char *at);

/* scene_values.c */
/* A typed value or a number put into a slot, through its binding. */
ArgandResult scene_value_write(ArgandScene *scene, Model *model, uint32_t slot, const ArgandJson *json, uint32_t token);
ArgandResult scene_values_tick(ArgandScene *scene, Model *model);
ArgandResult scene_evaluate_values(ArgandScene *scene, Model *model);
ArgandResult scene_run_scheduled(ArgandScene *scene, Model *model);
ArgandResult scene_register_values(ArgandScene *scene);
void scene_trigger_clear(Trigger *t);
ArgandResult scene_trigger_clone(const Trigger *source, Trigger *out);
ArgandResult scene_intent_raise(ArgandScene *scene, Model *model, const char *event, double value, const ArgandJson *payload,
                                uint32_t token);
ArgandResult scene_intent_emit(ArgandScene *s, Model *m, const char *event, double value, const ArgandJson *payload, uint32_t token);
void scene_write_triggers(ArgandScene *scene, const Model *model, ArgandJsonWriter *w);
ArgandResult scene_trigger_restore(ArgandScene *scene, Model *model, const ArgandJson *json, uint32_t record);
void scene_trigger_snapshot(const Trigger *t, ArgandJsonWriter *w);

ArgandResult scene_styles_tick(ArgandScene *scene, Model *model);
void scene_style_clear(StyleRule *rule);
ArgandResult scene_style_clone(const StyleRule *source, StyleRule *out);
void scene_write_styles(ArgandScene *scene, const Model *model, ArgandJsonWriter *w, bool snapshot);
bool scene_styles_any(const ArgandScene *scene, const Model *model);
ArgandResult scene_check_field(ArgandScene *scene, Model *model, const char *op, const char *field, const ArgandJson *json,
                               uint32_t token, const char *at, bool *numeric);

/* scene_events.c */
ArgandResult scene_register_events(ArgandScene *scene);
/* Whether a path is the event of a key as it is written: /key/ctrl+shift+s. */
bool scene_key_path(const char *path);
/* Why a path that begins with /key/ is none, with the way it is written where there is one. */
void scene_key_path_help(const char *path, char *out, size_t cap);
/* Whether the key types nothing, so that a rule may have it while a part is typed into. */
bool scene_key_silent(const char *path);
/* The key an event tells of, for the rules that wait for it. out is what the tree made of the event; a key that a rule
 * takes is consumed. */
ArgandResult scene_click_input(ArgandScene *scene, Model *model, const ArgandEvent *event, ArgandDispatchResult *out);
/* After dispatch, before the model is copied: a press that begins a click gives the part the focus. */
void scene_click_press(ArgandScene *scene, const ArgandEvent *event, ArgandDispatchResult *out);
/* Parts with a click rule can be pointed at and focused, unless the document says otherwise; without it they are as before. */
void scene_clicks_settle(ArgandScene *scene, Model *model);
/* The element a node belongs to: its own, or the nearest around it. */
Element *scene_element_of_node(ArgandScene *scene, const Model *model, ArgandNodeId node);
ArgandResult scene_key_input(ArgandScene *scene, Model *model, const ArgandEvent *event, ArgandByteView key_text, ArgandDispatchResult *out);
void scene_timers_free(ArgandScene *scene, Model *model);
/* model holds a copy of source's fields; its timers become its own, also when this fails. */
ArgandResult scene_timers_clone(ArgandScene *scene, const Model *source, Model *model);
/* The time the next timer is due at, UINT64_MAX without one. */
uint64_t scene_timers_next(const Model *model);
ArgandResult scene_timers_run(ArgandScene *scene, Model *model);
void scene_timers_input(Model *model);
bool scene_timers_wait_for_input(const Model *model);
/* Raise a key for the rules that wait for it. One that a part took is raised for those that want it all the same. */
ArgandResult scene_key_raise(ArgandScene *scene, Model *model, const char *path, bool taken, bool *used);
void scene_timers_write(const Model *model, ArgandJsonWriter *w);
ArgandResult scene_timers_restore(ArgandScene *scene, Model *model, const ArgandJson *json, uint32_t list);

/* scene_shown.c */
ArgandResult scene_register_shown(ArgandScene *scene);
/* Whether an operation is hide or show as they are registered there, and not an application's own of that name. */
bool scene_shown_command(const ArgandSceneOp *op);
/* Read what an element's fields say of showing it; at is where the element is, for a refusal. */
ArgandResult scene_shown_read(ArgandScene *scene, const Model *model, Element *e, const char *at);
/* After the values of a step: ask the conditions, and lower next_change to when one may answer otherwise. */
ArgandResult scene_shown_step(ArgandScene *scene, Model *model);
/* At the end of a sync: every condition has to answer, and the tree's nodes follow. */
ArgandResult scene_shown_settle(ArgandScene *scene, Model *model);
/* The nodes of the tree as the model has them, without asking. */
ArgandResult scene_shown_apply(ArgandScene *scene, const Model *model);
/* Whether time alone can change where the element stands. */
bool scene_shown_asks(const Element *e);
/* When a part may stand otherwise than now, by time alone; UINT64_MAX for never. */
uint64_t scene_shown_next(const Model *model);
/* How something comes or goes, from an object with the fields of enter: whether they are right, and what they say. */
ArgandResult scene_look_check(ArgandScene *scene, const ArgandJson *json, uint32_t token, const char *at);
void scene_look_read(const ArgandJson *json, uint32_t object, ArgandMoveLook *look);
void scene_shown_write(const Element *e, bool snapshot, ArgandJsonWriter *w);
/* Of an element that was made from its record. */
ArgandResult scene_shown_restore(const Model *model, Element *e, const ArgandJson *json, uint32_t record);

/* scene_words.c: what a control says of what was done with it, {"text": ...}, when a rule that waits for the event asks for it;
 * otherwise *out stays as it is. what is the last part of the event's path. */
ArgandResult scene_words(ArgandScene *scene, const Model *model, const Element *e, const char *event, const char *what, double value, ArgandJson **out);
/* The editor an element owns, or NULL; the second is a prompt's (scene_views.c). */
const ArgandEditor *scene_editor_of(const Element *e);
const ArgandEditor *scene_prompt_editor_of(const Element *e);

/* scene_stock.c */
ArgandResult scene_register_components(ArgandScene *scene);

/* scene_pack.c: component packs (docs/PACKS.md), vocabulary beside the model. */
/* A component of a pack that has no resolved form: it waits for its base's pack, or its base no longer fits it. */
typedef struct SceneUnresolved { char *name; char why[SCENE_ERROR_BYTES]; bool waits; } SceneUnresolved;
/* source is the document as registered; json is it with every component that has a base resolved into an ordinary one
 * (the same pointer when none has a base). Lookups read json. */
typedef struct ScenePack {
    char *name;
    ArgandJson *source, *json;
    SceneUnresolved *unresolved;
    size_t unresolved_count;
} ScenePack;
ArgandResult scene_register_place(ArgandScene *scene);
void scene_packs_free(ArgandScene *scene);
/* The stock value of each zero member. */
void scene_pack_limits_stock(ArgandPackLimits *limits);
/* Whether a pack of this format can be read. */
bool scene_pack_format(const char *format);
/* The "packs" member of help, when any pack is registered. */
void scene_write_packs(const ArgandScene *scene, ArgandJsonWriter *w);

/* scene_feed.c, for a player of several scenes. As argand_scene_feeds_create; bad, which may be NULL, is the entry
 * that was refused, or SIZE_MAX. */
ArgandResult scene_feeds_read(const ArgandAllocator *allocator, ArgandByteView text, const ArgandSceneFeedOptions *options, ArgandSceneFeeds **out, size_t *bad);
/* What the clock shows from the next run on, which writes it at once when that is another time than before: the options',
 * and how far the time is ahead of what run is called with. */
void scene_feeds_clock(ArgandSceneFeeds *feeds, const ArgandSceneFeedOptions *clock, ArgandTimeUs ahead);

/* Editors a scene creates keep this many undo records. The journal's table is one pointer per record (2 KiB
 * on a 64-bit host) allocated when the editor is made; each record holds only the bytes that edit removed and
 * inserted, so a long session costs what was typed, not 256 copies of the document. */
#define ARGAND_SCENE_UNDO_RECORDS 256

/* The undo journal is not part of a scene's saved state, and a document the host replaces (a draft, a loaded
 * state) is a new document: setting the limit to zero discards the records and setting it again restarts them. */
static inline ArgandResult argand_scene_forget_undo(ArgandEditor *editor)
{
    const ArgandResult r = argand_editor_set_undo_limit(editor, 0);
    return r ? r : argand_editor_set_undo_limit(editor, ARGAND_SCENE_UNDO_RECORDS);
}

#endif
