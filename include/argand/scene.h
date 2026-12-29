#ifndef ARGAND_SCENE_H
#define ARGAND_SCENE_H

#include <argand/component.h>
#include <argand/expression.h>
#include <argand/plot.h>
#include <argand/property.h>
#include <argand/shader.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A retained scene driven by JSON commands. It owns an ArgandTree, a value
 * store, triggers, scheduled commands, delivered events and a table of
 * elements, each created by an element op and realized as tree nodes.
 *
 * Every argand_scene_command is one transaction: the commands run against a
 * trial copy of the scene model, every element they touch is realized, and
 * only then is the trial committed. On any failure nothing observable
 * changes (model, info, snapshot or frame) and argand_scene_error explains it.
 * See docs/SCENE.md for the vocabulary, clock and rollback contracts. */
typedef struct ArgandScene ArgandScene;

/* Zero members select stock behavior: 120 value steps per second, at most
 * 64 values, 32 triggers, 32 scheduled commands, 64 undelivered events,
 * 4096 elements and 32 style rules, and the stock JSON limits. */
/* advance_chunk_steps: zero makes every argand_scene_advance one transaction.
 * N commits the advance every N value steps (240 is a common choice): a failure in a later chunk keeps the chunks before it, and the
 * scene stands at the end of the last committed chunk. resources caps the
 * resource table (stock 256). packs bounds what argand_scene_register_pack
 * takes (ArgandPackLimits). */
/* What a component pack may be (docs/PACKS.md). Zero members are stock:
 * a document of 16 MiB, 2^21 tokens and a depth of 40; 1024 components;
 * 1000 columns and rows for a component; a chain of 64 components made
 * one from another; and names (of packs, components and parameters) of 255
 * bytes. A pack past one of them is refused by name. */
typedef struct ArgandPackLimits {
    ArgandJsonLimits document;
    uint32_t components, size, chain, names;
} ArgandPackLimits;

typedef struct ArgandSceneOptions {
    uint32_t steps_per_second;
    uint32_t values, triggers, schedules, intents, elements;
    ArgandJsonLimits json;
    uint32_t style_rules;
    uint32_t advance_chunk_steps;
    uint32_t resources;
    ArgandPackLimits packs;
    ArgandStoreOptions store;      /* the value store's: paths of 1024 bytes when it says nothing */
    uint32_t id_bytes;             /* the longest id of an element, a resource or a named node, its end included; 256 when 0 */
} ArgandSceneOptions;

ArgandResult argand_scene_create(const ArgandAllocator *allocator, const ArgandSceneOptions *options, ArgandScene **out);
void argand_scene_destroy(ArgandScene *scene);
/* The tree, for C code. Nodes the scene did not create are left alone;
 * nodes it did create are reconciled to the scene model after commands. */
ArgandTree *argand_scene_tree(ArgandScene *scene);

/* What draws the shaders of the scene (the shade element's `shader`): the
 * GPU's painter from <argand/gpu.h>, or one of your own. Copied; NULL or
 * zeroed is none, and then each shows what its element names beside it. It
 * is the host's choice, as the motion policy is: no document or snapshot
 * says it, and a restore or a reset keeps it. The programs of the painter
 * before are released here, so give NULL before closing a gpu. With a
 * painter in place a source it refuses fails the command that brings it,
 * with the compiler's words in argand_scene_error; a source accepted before
 * there was one shows its fallback. WRONG_PHASE inside a transaction. */
ArgandResult argand_scene_set_shader_painter(ArgandScene *scene, const ArgandShaderPainter *painter);

/* One command object, or an array of them, as one transaction. */
ArgandResult argand_scene_command(ArgandScene *scene, ArgandByteView json);
/* "where: why" for the last failure, or "" after a success. where is a
 * path into the command, such as "$[2].fill". After an advance that dropped
 * a scheduled command it says which and why, although the advance succeeded. */
const char *argand_scene_error(const ArgandScene *scene);

/* Run value steps up to now (scheduled commands, then triggers, in steps
 * of 1/steps_per_second), then tick the tree. Time is monotonic. A failing
 * trigger rolls the whole advance back. A scheduled command that is refused
 * when it falls due is dropped and the time goes on: the advance succeeds,
 * and argand_scene_error says "schedule <id>: why" until the next call. */
ArgandResult argand_scene_advance(ArgandScene *scene, ArgandTimeUs now, ArgandMotionPolicy motion);
ArgandTimeUs argand_scene_time(const ArgandScene *scene);
/* When the scene has to be advanced and rendered next, for a host that
 * sleeps in between: the soonest of the tree's own deadline
 * (argand_tree_next_update), the next scheduled command, and the next frame
 * while what was painted last read the time. Not scheduled: nothing changes
 * until a command or an input comes. */
ArgandDeadline argand_scene_next_update(const ArgandScene *scene);
/* Publish the tree at size. The frame borrows from the tree. When nothing was
 * invalidated since the last render, at the same size and motion, the last
 * frame is returned as it is, without painting it again, unless the scene's
 * time has moved and that paint read the time (argand_paint_time, a shade or a
 * paint hook). A scene that has used an operation or callback from outside
 * argand_scene_register_stock is painted at every render: what those draw may
 * change for reasons the scene cannot see. */
ArgandResult argand_scene_render(ArgandScene *scene, ArgandCellSize size, const ArgandFrame **out);
/* Route one input event through the tree, then turn the intents it raised
 * into scene events ("/element/<id>/<what>") and run one value tick. */
ArgandResult argand_scene_dispatch(ArgandScene *scene, const ArgandEvent *event, ArgandByteView key_text,
                                   const ArgandDispatchPolicy *policy, ArgandDispatchResult *out);

/* JSON descriptions. info: elements, values, valueDescriptors, triggers,
 * intents and pending schedules. A text-effect element has endsUs, the
 * scene time its last cluster settles, which can be later than the
 * transition's durationUs: that is each cluster's own duration. help: every registered op with its
 * fields, and every registered callback. A snapshot holds the whole model
 * and runtime state, including property-backed component state that input
 * changed and the focused element; restore replaces the scene with it in a
 * new tree (so argand_scene_tree changes), or fails and leaves the scene and its
 * tree unchanged. Restoring an earlier snapshot is how time goes backward.
 * The writer is reset first. */
ArgandResult argand_scene_info(ArgandScene *scene, ArgandJsonWriter *out);
ArgandResult argand_scene_help(const ArgandScene *scene, ArgandJsonWriter *out);
ArgandResult argand_scene_snapshot(ArgandScene *scene, ArgandJsonWriter *out);
ArgandResult argand_scene_restore(ArgandScene *scene, ArgandByteView snapshot);

/* ---- vocabulary ---- */

typedef enum ArgandSceneType {
    ARGAND_SCENE_NUMBER,   /* JSON number */
    ARGAND_SCENE_INTEGER,  /* integral JSON number */
    ARGAND_SCENE_BOOLEAN,
    ARGAND_SCENE_STRING,      /* UTF-8 without NUL; BOUNDED limits its byte length */
    ARGAND_SCENE_CHOICE,      /* one of the space-separated names in choices */
    ARGAND_SCENE_COLOR,       /* "#rrggbb", "#rrggbbaa", 0xRRGGBB, or {"space","channels","alpha"} */
    ARGAND_SCENE_GLYPH,       /* one single-column cluster, or "" for the stock glyph */
    ARGAND_SCENE_ELEMENT,     /* the id of an existing element */
    ARGAND_SCENE_PATH,        /* a value path, "/..." */
    ARGAND_SCENE_JSON,        /* any JSON */
    ARGAND_SCENE_OBJECT,      /* members described by fields */
    ARGAND_SCENE_EXPRESSION,  /* a data expression over the scene's values */
    ARGAND_SCENE_CONDITION,   /* a condition tree over the scene's values */
    ARGAND_SCENE_COMMAND,     /* a command object for a registered op */
    ARGAND_SCENE_CALLBACK,    /* the name of a registered callback of kind `choices` */
    ARGAND_SCENE_MAP,         /* an object with any keys, each value described by fields[0] */
    ARGAND_SCENE_TUPLE,       /* an array of exactly field_count items, item k described by fields[k] */
    ARGAND_SCENE_RESOURCE     /* the id of an existing resource made by one of the space-separated ops in choices */
} ArgandSceneType;

enum {
    ARGAND_SCENE_REQUIRED = 1u << 0,
    ARGAND_SCENE_LIST = 1u << 1,      /* An array of items of the type, min_items..max_items long. */
    ARGAND_SCENE_DYNAMIC = 1u << 2,   /* Command ops: also {"expression": E}, evaluated once. Element fields always are. */
    ARGAND_SCENE_NULLABLE = 1u << 3,  /* null is accepted and reads as absent. */
    ARGAND_SCENE_BOUNDED = 1u << 4    /* minimum and maximum apply. */
};

typedef struct ArgandSceneField {
    const char *name;
    ArgandSceneType type;
    uint32_t flags;
    double minimum, maximum;
    const char *choices;
    const char *fallback;         /* JSON text used when the field is absent. A color of an element can name a role of
                                   * the scene's palette, "\"$text\"" (docs/SCENE.md). */
    const char *help;
    const struct ArgandSceneField *fields;
    size_t field_count;
    size_t min_items, max_items;  /* Zero max selects 4096. */
    ArgandPropertyId property;    /* Element fields: a change writes this node property instead of realizing. */
} ArgandSceneField;

/* Validated arguments. A view reads one value; absent values read as zero,
 * false, empty or the stock glyph, after the field's fallback. Text is
 * decoded and stays valid for the callback. */
typedef struct ArgandSceneArgs ArgandSceneArgs;
/* item marks one item of a LIST field, so a list of tuples indexes twice. */
typedef struct ArgandSceneArg { const ArgandSceneArgs *args; const ArgandSceneField *field; uint32_t token; bool item; } ArgandSceneArg;
ArgandSceneArg argand_scene_get(const ArgandSceneArgs *args, const char *name);
bool argand_scene_present(ArgandSceneArg arg);
ArgandSceneArg argand_scene_member(ArgandSceneArg object, const char *name);
/* Items of a LIST field, or the positions of a TUPLE. */
size_t argand_scene_items(ArgandSceneArg list);
ArgandSceneArg argand_scene_item(ArgandSceneArg list, size_t index);
double argand_scene_number(ArgandSceneArg arg);
int64_t argand_scene_integer(ArgandSceneArg arg);
bool argand_scene_bool(ArgandSceneArg arg);
ArgandByteView argand_scene_text(ArgandSceneArg arg);
/* The index of a CHOICE value in its choices. */
size_t argand_scene_choice(ArgandSceneArg arg);
/* The glyph style (base.h) a CHOICE or STRING value names, by its name
 * (argand_glyph_style_parse); AS_DRAWN when it is absent or names none. */
ArgandGlyphStyle argand_scene_glyph_style(ArgandSceneArg arg);
ArgandRgba argand_scene_color(ArgandSceneArg arg);
ArgandGlyph argand_scene_glyph(ArgandSceneArg arg);
/* The value's own document and token, or NULL when absent. */
const ArgandJson *argand_scene_json(ArgandSceneArg arg, uint32_t *token);

typedef struct ArgandSceneContext ArgandSceneContext;
/* COMMAND ops run inside the transaction against the trial model. ELEMENT
 * ops create or update one element: the scene merges the command's fields
 * into the element's authored fields, resolves expressions and fallbacks,
 * and calls apply to realize the node (mount it, or update the node it
 * mounted before). A failing apply fails the command. Any element field,
 * at any depth, may be {"expression": E}: E is re-evaluated whenever the
 * scene settles (after each command, advance and dispatch) and the element
 * is realized again when a resolved value changed. */
typedef ArgandResult (*ArgandSceneApply)(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user);
/* RESOURCE ops create a shared, immutable object with an id (common field
 * "id"), such as a mesh, a font or a palette: apply builds it and hands it
 * over with argand_scene_context_provide. Elements and other resources name it
 * in RESOURCE fields. Create dependencies before consumers; remove
 * consumers before resources: remove-resource fails while any element or
 * resource names it. Issuing the op again with the same id replaces the
 * object and realizes its consuming elements again; a resource other
 * resources depend on cannot be replaced. */
typedef enum ArgandSceneOpKind { ARGAND_SCENE_OP_COMMAND, ARGAND_SCENE_OP_ELEMENT, ARGAND_SCENE_OP_RESOURCE } ArgandSceneOpKind;
enum {
    ARGAND_SCENE_OP_TOP_LEVEL = 1u << 0  /* Not allowed inside batch, trigger commands or schedule. */
};
/* Element ops may keep live state that input or time changed and the
 * fields do not hold (an edited document, a caret). save writes it as one
 * JSON value into snapshots; load puts it back after a restore realized
 * the element. Both are optional. */
typedef ArgandResult (*ArgandSceneSave)(ArgandSceneContext *context, ArgandJsonWriter *out, void *user);
typedef ArgandResult (*ArgandSceneLoad)(ArgandSceneContext *context, const ArgandJson *json, uint32_t token, void *user);
typedef struct ArgandSceneOp {
    const char *name, *help;
    ArgandSceneOpKind kind;
    const ArgandSceneField *fields;
    size_t field_count;
    ArgandSceneApply check;       /* Optional cross-field validation after the table. */
    ArgandSceneApply apply;
    void *user;
    uint32_t flags;
    /* Space-separated public C functions the op drives, such as
     * "argand_label_mount argand_label_set". Listed in help; the vocabulary test
     * checks every public mount function has an op. */
    const char *realizes;
    ArgandSceneSave save;
    ArgandSceneLoad load;
    /* Optional: after each dispatch and advance, turn component output
     * (input-effect records, deposits) into scene events with
     * argand_scene_context_emit. */
    ArgandSceneApply collect;
} ArgandSceneOp;

/* The op record is copied; field tables and strings are borrowed and must
 * outlive the registration. Registering an existing name replaces it.
 * Element ops get the common fields id, parent, role, enabled, focusable,
 * hitTestable and paintHook, which their tables must not redefine. */
ArgandResult argand_scene_register(ArgandScene *scene, const ArgandSceneOp *op);
ArgandResult argand_scene_unregister(ArgandScene *scene, const char *name);
const ArgandSceneOp *argand_scene_find_op(const ArgandScene *scene, const char *name);
/* Values, bindings, triggers, schedules, events, style rules, batch, remove,
 * remove-resource and reset, an element op for each stock component of the
 * core library, and resource ops for what they consume. The spatial and
 * simulation libraries register theirs with argand_scene_register_spatial
 * (<argand/scene_spatial.h>) and argand_scene_register_simulation. */
ArgandResult argand_scene_register_stock(ArgandScene *scene);

/* Named callbacks let documents stay pure data while applications supply
 * formulas. PAINT_HOOK carries a whole hook record (elements name it in
 * paintHook), DIGITS_INK a segment ink, and FUNCTION an opaque function
 * an op interprets after checking its signature string. The record and
 * name are copied; user pointers are borrowed.
 *
 * A CALLBACK field is the callback's name, or {"callback": name, "params":
 * JSON} to give the formula its parameters as data. With make, each
 * realization of the element instantiates the callback: make receives the
 * parameters (NULL when absent) and the element's arguments and returns an
 * instance that replaces user for that element (the paint hook's user, the
 * function's first argument). release frees an instance once the element's
 * node no longer uses it: after the next realization or the removal. */
typedef enum ArgandSceneCallbackKind {
    ARGAND_SCENE_CALLBACK_PAINT_HOOK, ARGAND_SCENE_CALLBACK_DIGITS_INK, ARGAND_SCENE_CALLBACK_FUNCTION
} ArgandSceneCallbackKind;
typedef struct ArgandSceneCallback {
    const char *name;
    ArgandSceneCallbackKind kind;
    ArgandPaintHook paint;
    ArgandDigitsInk ink;
    void (*function)(void);
    void *user;
    const char *signature;
    const char *help;
    ArgandResult (*make)(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t token, void **instance);
    void (*release)(void *user, void *instance);
} ArgandSceneCallback;
/* The function of a FUNCTION callback with the signature "row-source", which a rows resource names: the application's rows
 * (<argand/rows.h>). They stay its own, and have to last as long as a scene names them. */
typedef struct ArgandRowSource *(*ArgandSceneRowSource)(void *user);
/* The same with the signature "terminal", which a terminal-view names: the application's terminal (<argand/terminal.h>). */
typedef struct ArgandTerminal *(*ArgandSceneTerminal)(void *user);
ArgandResult argand_scene_register_callback(ArgandScene *scene, const ArgandSceneCallback *callback);
ArgandResult argand_scene_unregister_callback(ArgandScene *scene, const char *name);
const ArgandSceneCallback *argand_scene_find_callback(const ArgandScene *scene, const char *name);

/* What the last picture does not show although the document says it: a list of {"id", "op", "why", "bounds"}, with why
 * "no-room" for a part that got no cell, and "nothing-drawn" for one of which no cell shows anything, because its color
 * is transparent, say. bounds is [column, row, columns, rows]. Only stock parts that are there to be seen are told of,
 * and none that has a reason to be out of sight: it is empty, on its way, scrolled away, folded up, or lies under
 * another. Render first: before a picture the list is empty. The writer is reset first. WRONG_PHASE inside a
 * transaction. */
ArgandResult argand_scene_blank(ArgandScene *scene, ArgandJsonWriter *out);

/* ---- op context ---- */

ArgandScene *argand_scene_context_scene(ArgandSceneContext *context);
ArgandTree *argand_scene_context_tree(ArgandSceneContext *context);
ArgandTimeUs argand_scene_context_time(const ArgandSceneContext *context);
/* Element ops: the scene time of the last command that changed the
 * element's fields (its creation, an update, a bound value). An advance
 * realizes elements once at its end, so a command scheduled within it is
 * realized at the advance's time; this is when it was given. */
ArgandTimeUs argand_scene_context_authored_time(const ArgandSceneContext *context);
/* Record why the op failed; returning an error without a message uses a
 * generic one. at names a field, or NULL for the op. */
ArgandResult argand_scene_context_fail(ArgandSceneContext *context, const char *at, const char *message);
/* COMMAND ops: run another command inside this transaction, so an op can
 * be defined in terms of other ops. The trial value store is readable. */
ArgandResult argand_scene_context_command(ArgandSceneContext *context, ArgandByteView json);
const ArgandStore *argand_scene_context_store(const ArgandSceneContext *context);
/* ELEMENT ops. */
const char *argand_scene_context_element(const ArgandSceneContext *context);
ArgandNodeId argand_scene_context_parent(const ArgandSceneContext *context);
/* The node realized before, or a zero id for the first realization. */
ArgandNodeId argand_scene_context_node(const ArgandSceneContext *context);
/* Report the element's node after mounting or replacing it. */
ArgandResult argand_scene_context_bind(ArgandSceneContext *context, ArgandNodeId node);
ArgandMountOptions argand_scene_context_mount(const ArgandSceneContext *context);
/* Per-element memory that persists across realizations (zeroed on first
 * use), for component inputs that are borrowed or objects the element owns.
 * release (optional) runs once, with the memory, when the element is gone
 * from every model; the first request fixes it. */
ArgandResult argand_scene_context_memory(ArgandSceneContext *context, size_t bytes, void (*release)(void *memory), void **out);
/* The node of any element of the trial model by id, so ops can address
 * other elements (focus, reparenting, composed components). Fails for an
 * unknown id or an element not realized yet in this transaction. */
ArgandResult argand_scene_context_lookup(const ArgandSceneContext *context, const char *id, ArgandNodeId *out);
/* The elements of the trial model in creation order, and each one's
 * authored fields: the members of every command for it merged in order
 * (nulls on nullable fields removed), before expressions and fallbacks
 * resolve; the root token is 0. Lets an op that translates another
 * vocabulary update an element from what earlier commands authored. The
 * document is borrowed until the next command or realization. */
size_t argand_scene_context_element_count(const ArgandSceneContext *context);
const char *argand_scene_context_element_at(const ArgandSceneContext *context, size_t index, const char **op);
ArgandResult argand_scene_context_authored(const ArgandSceneContext *context, const char *id, const ArgandJson **json, const char **op);
/* The callback a CALLBACK argument names, or NULL. */
const ArgandSceneCallback *argand_scene_context_callback(ArgandSceneContext *context, ArgandSceneArg arg);
/* The callback with its instance for this realization: make's result, or
 * the registered user without make. Fails for an absent or unknown name. */
ArgandResult argand_scene_context_instance(ArgandSceneContext *context, ArgandSceneArg arg, const ArgandSceneCallback **callback,
                                           void **instance);
/* Zeroed memory that lives as long as this realization of the element: it
 * is freed after the element's next successful realization, or when the
 * element is gone. For arrays a component borrows until its next set. */
ArgandResult argand_scene_context_keep(ArgandSceneContext *context, size_t bytes, void **out);
/* The object of the resource a RESOURCE argument names, and its op name. */
ArgandResult argand_scene_context_resource(ArgandSceneContext *context, ArgandSceneArg arg, void **object, const char **op);
/* RESOURCE ops: hand over the built object. destroy (optional) runs once
 * when no model holds the resource any more. */
ArgandResult argand_scene_context_provide(ArgandSceneContext *context, void *object, void (*destroy)(void *object));

/* collect: raise the event "/element/<id>/<what>" with a value and an
 * optional JSON payload (NULL or empty for none), delivered to event rules
 * in the same transaction. */
ArgandResult argand_scene_context_emit(ArgandSceneContext *context, const char *what, double value, ArgandByteView payload);

/* Name a node the host mounted itself, so the intents it raises through
 * argand_scene_dispatch become events "/host/<name>/<what>" (the same <what> as
 * elements). An empty or NULL name forgets the node. Intents of unnamed
 * host nodes become "/host/node/<what>" with the node's slot and generation
 * as payload. Names live with the tree: a restore or reset forgets them. */
ArgandResult argand_scene_name_node(ArgandScene *scene, ArgandNodeId node, const char *name);

/* ---- component packs (docs/PACKS.md) ----
 *
 * A pack is a named, versioned set of ready components in the scene
 * vocabulary ("format": "argand.pack.v1", or v2 where a component may be
 * made from another and say only what differs): commands with $id, palette role
 * and $(parameter) tokens, interaction rules, and fields to merge into an
 * element of a given kind. Packs are vocabulary like ops and callbacks: kept
 * beside the model, never in snapshots, kept by reset and restore. The
 * "place" op makes one component in its transaction.
 *
 * register reads and checks the document (within the scene's packs limits)
 * and keeps a copy; a pack of the same name is replaced, and every component
 * made from another is worked out again. One whose base's pack is not
 * registered waits for it, and help says so.
 * An invalid document is INVALID_ARGUMENT with argand_scene_error saying where.
 * unregister forgets one; what was placed from it stays. expand writes what
 * place would run for a request (the fields of place, and targetOp, the op
 * of the element target names) without running it:
 * {"pack","component","root","size","commands","hidden","rules","fields"},
 * and "origins" when the request asks for them.
 * All three are WRONG_PHASE inside a transaction. */
ArgandResult argand_scene_register_pack(ArgandScene *scene, ArgandByteView json);
ArgandResult argand_scene_unregister_pack(ArgandScene *scene, const char *name);
ArgandResult argand_scene_expand(ArgandScene *scene, ArgandByteView request, ArgandJsonWriter *out);
/* pack_put puts one component (a JSON object, as a pack of format 2 holds
 * it) into the pack of that name, in place of one of the same name, or makes
 * that pack when there is none. The pack is checked and worked out again as
 * register does it; a failure leaves every pack as it was. pack_remove takes
 * one out, and a pack left with none is unregistered. pack_write writes a
 * pack's document as it was given or put together, to keep in a file and
 * register another day. The library opens no file. WRONG_PHASE inside a
 * transaction. */
ArgandResult argand_scene_pack_put(ArgandScene *scene, const char *pack, ArgandByteView component);
ArgandResult argand_scene_pack_remove(ArgandScene *scene, const char *pack, const char *component);
ArgandResult argand_scene_pack_write(ArgandScene *scene, const char *pack, ArgandJsonWriter *out);
/* make_component writes a component made from an element of the scene and
 * everything inside it, ready for pack_put. The request:
 * {"element", "name", "title", "description", "palette", "size", "params",
 *  "rules", "hidden", "base"}. element and name are required. The palette's
 * colours are written as its roles (velvet when none is named), ids that
 * begin with the element's as $id, and text that begins with $ as $$.
 * The resources the parts name are taken with them. size is the element's
 * on the screen unless given. params names fields that can be set when it
 * is placed, {"NAME": {"part", "field", "help"}}, with their values now as
 * defaults. With base, {"pack", "component"}, only what differs from that
 * component at its defaults is written: parts, commands and without.
 * WRONG_PHASE inside a transaction. */
ArgandResult argand_scene_make_component(ArgandScene *scene, ArgandByteView request, ArgandJsonWriter *out);

/* ---- reading a program (docs/SCENE.md, "Importing a program") ----
 *
 * import reads the source of a program in C, Rust, Go, Python or
 * TypeScript, chosen by the extension of name (.c .h .rs .go .py .ts .mts
 * .tsx), and writes the scene commands in its string literals, in the order
 * they are written. It never compiles, runs or evaluates the source: the
 * literals are decoded and joined as the language would join them, and a
 * part put together at run time (a format placeholder, a variable spliced
 * in, ${...}) is set aside. Where the file gives that part one literal
 * value, it is used and listed under "assumed"; otherwise a computed text
 * is shown as "…" and a computed value is left out, each listed under
 * "unread" with its line:
 *   {"language", "commands": [{"line", "command", "computed" (true when parts were set aside)}],
 *    "feeds": [{"line", "entries"}], "packs": [{"line", "pack"}],
 *    "screens": [{"line", "document"}] (documents of several screens, whole; only when there is one),
 *    "size": [columns, rows] (from a scene document, when there is one),
 *    "project": {"line", "text"} (an Argand Stage project carried in comments),
 *    "unread": [{"line", "what"}], "assumed": [{"line", "what"}],
 *    "calls": how many argand_ calls it makes,
 *    "typed": [{"line", "call", "op"}] (each call an op of this scene
 *    realizes, argand_label_mount: label; its arguments are not read)}
 * The commands are not run: check them with argand_scene_command on a scene.
 * INVALID_ARGUMENT, with argand_scene_error saying why ("line N: ..." where a
 * line is to blame), for another extension, a file over
 * ARGAND_SCENE_IMPORT_BYTES, a NUL byte or invalid UTF-8, a scene command that
 * is not valid JSON, a file with no scene commands and no Argand calls,
 * and a file past what the reader holds: more than 1,048,576 names,
 * literals and marks, more than 524,288 parts of strings (a format
 * placeholder is one), or strings over more than 1,048,576 lines, an
 * object of more than 4,096 members, and a literal holding private-use
 * characters of U+E000, U+F0000 and U+100000 on beside a computed part.
 * Out of memory is ALLOCATION_FAILED. Measured in a Debug build, a file of
 * up to 16 MiB takes at most 0.6 s, whatever keys it chooses, and holds at
 * most about 150 MiB, whatever it holds; "unread", "assumed" and
 * "typed" list at most 1,000 entries each ("calls" counts them all), the
 * last note saying how many more there were. Strings and templates nested
 * more than 256 deep make the rest of the file one computed part, with a
 * note. The text may be any bytes: nothing past source.count is read.
 * WRONG_PHASE inside a transaction. */
enum { ARGAND_SCENE_IMPORT_BYTES = 16 * 1024 * 1024 };
ArgandResult argand_scene_import(ArgandScene *scene, const char *name, ArgandByteView source, ArgandJsonWriter *out);

#ifdef __cplusplus
}
#endif
#endif
