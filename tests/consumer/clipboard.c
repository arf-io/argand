/* Copy, cut, paste and select all: the keys, the stock editor and prompt, what a document may keep to itself,
 * what a paste may not do, a tree inside another, what goes to a terminal, and that nothing of it happens
 * unless it is asked for. */
#include <argand/clipboard.h>
#include <argand/color_picker.h>
#include <argand/controls.h>
#include <argand/modal_edit.h>
#include <argand/prompt.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "clipboard consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const ArgandMountOptions live = {.enabled = true, .focusable = true, .hit_testable = true};
static const ArgandCellSize SIZE = {80, 4};
static const ArgandDispatchPolicy asked = {.clipboard = true};

static bool is(ArgandByteView text, const char *want)
{
    return text.count == strlen(want) && (!text.count || !memcmp(text.data, want, text.count));
}

static ArgandDispatchResult send(ArgandTree *tree, ArgandEvent event)
{
    ArgandDispatchResult out;
    event.at = 0;
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, &asked, &out));
    return out;
}

static ArgandDispatchResult key(ArgandTree *tree, uint32_t code, uint32_t modifiers)
{
    return send(tree, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = code, .modifiers = modifiers}});
}

static ArgandDispatchResult kind(ArgandTree *tree, ArgandEventKind which) { return send(tree, (ArgandEvent){.kind = which}); }

static ArgandDispatchResult paste(ArgandTree *tree, ArgandByteView text)
{
    return send(tree, (ArgandEvent){.kind = ARGAND_EVENT_PASTE, .data.text = text});
}

static ArgandByteView document(const ArgandEditor *editor) { return argand_text_bytes(argand_editor_text(editor)); }

static void select_span(ArgandEditor *editor, size_t anchor, size_t active)
{
    OK(argand_editor_set_selection(editor, (ArgandEditorSelection){.anchor = {.offset = anchor}, .active = {.offset = active}}));
}

static void keys(void)
{
    const uint32_t ctrl = ARGAND_MOD_CONTROL, shift = ARGAND_MOD_SHIFT, super = ARGAND_MOD_SUPER;
    const struct { uint32_t code, modifiers; ArgandEventKind want; } yes[] = {
        {'c', ctrl, ARGAND_EVENT_COPY}, {'c', ctrl | shift, ARGAND_EVENT_COPY}, {ARGAND_KEY_INSERT, ctrl, ARGAND_EVENT_COPY},
        {'c', super, ARGAND_EVENT_COPY}, {'C', ctrl, ARGAND_EVENT_COPY}, {'c', ctrl | ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK, ARGAND_EVENT_COPY},
        {'x', ctrl, ARGAND_EVENT_CUT}, {'x', ctrl | shift, ARGAND_EVENT_CUT}, {ARGAND_KEY_DELETE, shift, ARGAND_EVENT_CUT}, {'x', super, ARGAND_EVENT_CUT},
        {'v', ctrl, ARGAND_EVENT_PASTE}, {'v', ctrl | shift, ARGAND_EVENT_PASTE}, {ARGAND_KEY_INSERT, shift, ARGAND_EVENT_PASTE},
        {'v', super, ARGAND_EVENT_PASTE}, {'a', ctrl, ARGAND_EVENT_SELECT_ALL}, {'a', super, ARGAND_EVENT_SELECT_ALL},
    };
    const struct { uint32_t code, modifiers; } no[] = {
        {'c', 0}, {'c', shift}, {'c', ARGAND_MOD_ALT}, {'c', ctrl | ARGAND_MOD_ALT}, {'a', ctrl | shift}, {'z', ctrl},
        {ARGAND_KEY_INSERT, 0}, {ARGAND_KEY_DELETE, 0}, {ARGAND_KEY_DELETE, ctrl}, {'v', ctrl | super},
    };
    ArgandEventKind got;
    for (size_t i = 0; i < sizeof yes / sizeof *yes; i++) {
        ArgandKeyInput in = {.key = yes[i].code, .modifiers = yes[i].modifiers};
        CHECK(argand_clipboard_key(&in, &got) && got == yes[i].want);
        in.state = ARGAND_KEY_RELEASE;
        CHECK(!argand_clipboard_key(&in, &got));
    }
    for (size_t i = 0; i < sizeof no / sizeof *no; i++)
        CHECK(!argand_clipboard_key(&(ArgandKeyInput){.key = no[i].code, .modifiers = no[i].modifiers}, &got));
    CHECK(!argand_clipboard_key(NULL, &got) && !argand_clipboard_key(&(ArgandKeyInput){.key = 'c', .modifiers = ctrl}, NULL));
    puts("keys: 16 that ask, 10 that do not, and no release");
}

/* One document in an editor view or a prompt, focused. */
typedef struct Field { ArgandTree *tree; ArgandEditor *editor; ArgandNodeId node; } Field;

static Field field(bool prompt, ArgandByteView text, const ArgandEditorOptions *document_options, const ArgandEditorKeyMap *map,
                   ArgandModalEditor **modal, const ArgandModalOptions *modes)
{
    Field f;
    OK(argand_tree_create(NULL, &f.tree));
    OK(argand_editor_create(NULL, text, document_options, &f.editor));
    OK(argand_editor_set_undo_limit(f.editor, 16));
    if (modal) OK(argand_modal_editor_create(NULL, f.editor, modes, modal));
    if (prompt) {
        ArgandPromptOptions o = argand_prompt_options_default();
        o.editor = f.editor;
        o.keys = map;
        o.modal = modal ? *modal : NULL;
        o.flow = ARGAND_PROMPT_GROW;
        o.min_rows = o.max_rows = 3;
        o.text.color = (ArgandRgba){220, 220, 220, 255};
        OK(argand_prompt_mount(f.tree, (ArgandNodeId){0}, live, &o, &f.node));
    } else {
        const ArgandEditorViewOptions o = {.editor = f.editor, .keys = map, .follow_caret = true, .show_caret = true};
        OK(argand_editor_view_mount(f.tree, (ArgandNodeId){0}, live, &o, &f.node));
    }
    OK(argand_tree_tick(f.tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(f.tree, SIZE));
    OK(argand_tree_set_focus(f.tree, f.node));
    return f;
}

static void end(Field *f)
{
    argand_tree_destroy(f->tree);
    argand_editor_destroy(f->editor);
}

static size_t changes(ArgandTree *tree)
{
    size_t n = 0;
    ArgandIntentView intent;
    for (; argand_tree_peek_intent(tree, &intent); argand_tree_pop_intent(tree)) {
        ArgandControlEvent event;
        OK(argand_control_event_decode(intent, &event));
        n += event.kind == ARGAND_CONTROL_EDITOR_CHANGED;
    }
    return n;
}

static void documents(bool prompt)
{
    Field f = field(prompt, TEXT("one two"), NULL, argand_editor_stock_keys(), NULL, NULL);
    CHECK(!argand_tree_copied(f.tree).count && !argand_tree_copied(NULL).count);
    /* Nothing selected: the key is not used, and keeps what it did. */
    ArgandDispatchResult out = key(f.tree, 'c', ARGAND_MOD_CONTROL);
    CHECK(!out.consumed && !out.copied && !argand_tree_copied(f.tree).count);
    out = key(f.tree, 'x', ARGAND_MOD_CONTROL);
    CHECK(!out.consumed && !out.copied && is(document(f.editor), "one two"));
    CHECK(!kind(f.tree, ARGAND_EVENT_COPY).consumed && !kind(f.tree, ARGAND_EVENT_CUT).consumed);
    /* The paste key is the host's. */
    CHECK(!key(f.tree, 'v', ARGAND_MOD_CONTROL).consumed && !key(f.tree, ARGAND_KEY_INSERT, ARGAND_MOD_SHIFT).consumed);

    /* Shift and an arrow select, Ctrl+C copies. The selection stays. */
    for (int i = 0; i < 3; i++) CHECK(key(f.tree, ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT).consumed);
    out = key(f.tree, 'c', ARGAND_MOD_CONTROL);
    CHECK(out.consumed && out.copied && is(argand_tree_copied(f.tree), "one"));
    CHECK(is(argand_editor_selected_text(f.editor), "one") && !changes(f.tree));
    CHECK(!key(f.tree, ARGAND_KEY_RIGHT, 0).copied && is(argand_tree_copied(f.tree), "one"));

    /* Select all and cut, and the cut is one undo. */
    CHECK(key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed && is(argand_editor_selected_text(f.editor), "one two"));
    CHECK(!changes(f.tree));
    out = key(f.tree, ARGAND_KEY_DELETE, ARGAND_MOD_SHIFT);
    CHECK(out.consumed && out.copied && is(argand_tree_copied(f.tree), "one two") && !document(f.editor).count);
    CHECK(changes(f.tree) == 1);
    CHECK(!key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed);       /* Nothing to select. */
    CHECK(key(f.tree, 'z', ARGAND_MOD_CONTROL).consumed && is(document(f.editor), "one two"));

    /* The program's own text comes back as a paste, replacing the selection. */
    CHECK(kind(f.tree, ARGAND_EVENT_SELECT_ALL).consumed && kind(f.tree, ARGAND_EVENT_COPY).copied);
    OK(argand_editor_move(f.editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false));
    CHECK(paste(f.tree, argand_tree_copied(f.tree)).consumed && is(document(f.editor), "one twoone two"));
    select_span(f.editor, 0, 3);
    CHECK(kind(f.tree, ARGAND_EVENT_CUT).copied && is(argand_tree_copied(f.tree), "one") && is(document(f.editor), " twoone two"));

    /* A private document is selected and pasted into, and gives nothing. */
    OK(argand_editor_set_private(f.editor, true));
    CHECK(argand_editor_private(f.editor) && !argand_editor_private(NULL) && argand_editor_set_private(NULL, true) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed);
    out = key(f.tree, 'c', ARGAND_MOD_CONTROL);
    CHECK(out.consumed && !out.copied && is(argand_tree_copied(f.tree), "one"));
    out = key(f.tree, 'x', ARGAND_MOD_CONTROL);
    CHECK(out.consumed && !out.copied && is(document(f.editor), " twoone two"));
    CHECK(paste(f.tree, TEXT("new")).consumed && is(document(f.editor), "new"));
    end(&f);

    /* A document that is read only is copied, not cut. */
    f = field(prompt, TEXT("fixed"), &(ArgandEditorOptions){.read_only = true}, argand_editor_stock_keys(), NULL, NULL);
    CHECK(key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed && !key(f.tree, 'x', ARGAND_MOD_CONTROL).consumed);
    CHECK(key(f.tree, 'c', ARGAND_MOD_SUPER).copied && is(argand_tree_copied(f.tree), "fixed") && is(document(f.editor), "fixed"));
    end(&f);

    /* A key the document uses itself stays the document's. */
    const ArgandEditorBinding own[] = {
        {.chord = {'a', ARGAND_MOD_CONTROL}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_LINE_START},
        {.chord = {'c', ARGAND_MOD_CONTROL}, .action = ARGAND_EDITOR_ACTION_DELETE_PREVIOUS},
    };
    f = field(prompt, TEXT("abc"), NULL, &(ArgandEditorKeyMap){.bindings = own, .count = 2}, NULL, NULL);
    select_span(f.editor, 3, 3);
    CHECK(key(f.tree, 'c', ARGAND_MOD_CONTROL).consumed && is(document(f.editor), "ab") && !argand_tree_copied(f.tree).count);
    CHECK(send(f.tree, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'c', .modifiers = ARGAND_MOD_CONTROL, .state = ARGAND_KEY_REPEAT}}).copied == false);
    CHECK(key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed && !argand_editor_selected_text(f.editor).count);
    /* The events still work, and the other keys too. */
    CHECK(kind(f.tree, ARGAND_EVENT_SELECT_ALL).consumed && key(f.tree, ARGAND_KEY_INSERT, ARGAND_MOD_CONTROL).copied);
    CHECK(is(argand_tree_copied(f.tree), "ab"));
    end(&f);
    printf("%s: select, copy, cut, undo, paste, private, read only, own keys\n", prompt ? "prompt" : "editor");
}

/* Pasted text is text: nothing in it is a key. */
static void pastes(bool prompt)
{
    static const char hostile[] = "a\x1b[A\x03\x1b]52;c;?\ab\tc\r\nd\re\x7f\xc2\x9b" "f\x00g\n";
    Field f = field(prompt, (ArgandByteView){0}, NULL, argand_editor_stock_keys(), NULL, NULL);
    ArgandDispatchResult out = paste(f.tree, (ArgandByteView){hostile, sizeof hostile - 1});
    CHECK(out.consumed && !out.copied);
    CHECK(is(document(f.editor), "a[A]52;c;?b\tc\nd\nefg\n"));
    CHECK(argand_editor_selection(f.editor).active.offset == document(f.editor).count);
    /* A paste of nothing is used, for a host that asks, and changes nothing, whatever is selected. */
    CHECK(argand_tree_takes_text(f.tree) && key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed && argand_tree_takes_text(f.tree));
    CHECK(paste(f.tree, TEXT("\x1b\a")).consumed && is(document(f.editor), "a[A]52;c;?b\tc\nd\nefg\n"));
    CHECK(key(f.tree, 'c', ARGAND_MOD_CONTROL).copied);          /* Still selected. */
    end(&f);
    f = field(prompt, TEXT("fixed"), &(ArgandEditorOptions){.read_only = true}, argand_editor_stock_keys(), NULL, NULL);
    CHECK(!argand_tree_takes_text(f.tree) && !argand_tree_takes_text(NULL));
    end(&f);
    /* One line takes the lines as one, and no break at the end. */
    f = field(prompt, (ArgandByteView){0}, &(ArgandEditorOptions){.lines = ARGAND_EDITOR_SINGLE_LINE}, argand_editor_stock_keys(), NULL, NULL);
    CHECK(paste(f.tree, TEXT("first\r\nsecond\xe2\x80\xa8third\r\n")).consumed && is(document(f.editor), "first second third"));
    CHECK(key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed && paste(f.tree, TEXT("plain")).consumed && is(document(f.editor), "plain"));
    end(&f);
    printf("%s: control characters and escape sequences in a paste are dropped\n", prompt ? "prompt" : "editor");
}

static void modal(void)
{
    static const ArgandModalBinding typing[] = {
        {.chord = {ARGAND_KEY_ESCAPE, 0}, .action = ARGAND_MODAL_ENTER, .next_mode = 2},
        {.chord = {'z', ARGAND_MOD_CONTROL}, .action = ARGAND_MODAL_COMMAND, .value = ARGAND_MODAL_UNDO},
    };
    static const ArgandModalBinding resting[] = {
        {.chord = {'i', 0}, .action = ARGAND_MODAL_ENTER, .next_mode = 1},
        {.chord = {'c', ARGAND_MOD_CONTROL}, .action = ARGAND_MODAL_ENTER, .next_mode = 1},
    };
    static const ArgandModalMode modes[] = {
        {.label = {"typing", 6}, .bindings = typing, .count = 2, .inserts = true},
        {.label = {"resting", 7}, .bindings = resting, .count = 2},
    };
    ArgandModalEditor *m;
    Field f = field(true, TEXT("alpha beta"), NULL, NULL, &m, &(ArgandModalOptions){.modes = modes, .mode_count = 2});
    CHECK(key(f.tree, 'a', ARGAND_MOD_CONTROL).consumed && key(f.tree, 'c', ARGAND_MOD_CONTROL).copied && is(argand_tree_copied(f.tree), "alpha beta"));
    select_span(f.editor, 0, 6);
    CHECK(key(f.tree, 'x', ARGAND_MOD_CONTROL).copied && is(document(f.editor), "beta"));
    CHECK(key(f.tree, 'z', ARGAND_MOD_CONTROL).consumed && is(document(f.editor), "alpha beta"));
    /* A modal prompt answers every other key: the paste key is left to the host. */
    CHECK(!key(f.tree, 'v', ARGAND_MOD_CONTROL).consumed && paste(f.tree, TEXT("\x1b>")).consumed);
    /* A mode's own Ctrl+C is the mode's. */
    CHECK(key(f.tree, ARGAND_KEY_ESCAPE, 0).consumed && argand_modal_editor_mode(m) == 1);
    CHECK(kind(f.tree, ARGAND_EVENT_SELECT_ALL).consumed);
    CHECK(!key(f.tree, 'c', ARGAND_MOD_CONTROL).copied && argand_modal_editor_mode(m) == 0);
    argand_tree_destroy(f.tree);
    argand_modal_editor_destroy(m);
    argand_editor_destroy(f.editor);
    puts("modal prompt: the mode's keys first, a cut in its history");
}

/* ---- A component that copies, and one that shows a scene ------------------ */

typedef struct Probe { ArgandByteView first, second; ArgandResult fail, said; ArgandScene *scene; } Probe;

static ArgandResult probe_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state; (void)context;
    *out = (ArgandCellSize){bounds.columns.max, bounds.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult probe_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult probe_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)state; (void)paint; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult probe_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Probe *p = state;
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN || event->kind == ARGAND_EVENT_FOCUS_LOSS) return ARGAND_RESULT_OK;
    if (p->scene) {
        const ArgandFrame *ignored;
        ArgandDispatchResult inner;
        OK(argand_scene_render(p->scene, SIZE, &ignored));
        OK(argand_scene_dispatch(p->scene, event, (ArgandByteView){0}, &asked, &inner));
        reply->consume = inner.consumed;
        return inner.copied ? argand_event_copy(context, argand_tree_copied(argand_scene_tree(p->scene))) : ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_COPY) return ARGAND_RESULT_OK;
    reply->consume = p->first.count > 0;
    if (!p->first.data) return ARGAND_RESULT_OK;
    p->said = argand_event_copy(context, p->first);
    if (p->second.data) p->said = argand_event_copy(context, p->second);
    return p->fail;
}

static const ArgandComponentOps probe_ops = {.measure = probe_measure, .layout = probe_layout, .update = NULL, .paint = probe_paint,
                                         .event = probe_event, .dispose = NULL};

typedef struct Refuse { bool now; size_t live; } Refuse;
static void *take(void *context, size_t bytes, size_t alignment)
{
    Refuse *r = context;
    (void)alignment;
    if (r->now) return NULL;
    r->live += bytes;
    return malloc(bytes);
}
static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)alignment;
    ((Refuse *)context)->live -= bytes;
    free(address);
}

static void components(void)
{
    Refuse refuse = {0};
    ArgandTree *tree;
    ArgandNodeId node;
    Probe p = {.first = TEXT("one")};
    OK(argand_tree_create(&(ArgandAllocator){&refuse, take, give}, &tree));
    OK(argand_tree_mount(tree, (ArgandNodeId){0}, &probe_ops, &p, live, &node));
    OK(argand_tree_publish(tree, SIZE));
    OK(argand_tree_set_focus(tree, node));
    CHECK(kind(tree, ARGAND_EVENT_COPY).copied && is(argand_tree_copied(tree), "one"));
    p.second = TEXT("two");
    CHECK(kind(tree, ARGAND_EVENT_COPY).copied && is(argand_tree_copied(tree), "two"));       /* The last one wins. */
    /* A callback that fails copied nothing. */
    const ArgandEvent event = {.kind = ARGAND_EVENT_COPY};
    ArgandDispatchResult out = {0};
    p.first = p.second = TEXT("lost");
    p.fail = ARGAND_RESULT_CALLBACK_FAILED;
    CHECK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &out) == ARGAND_RESULT_CALLBACK_FAILED && !out.copied);
    CHECK(is(argand_tree_copied(tree), "two"));
    /* Refused: no text, text that is not UTF-8, no memory. */
    p = (Probe){.first = {"", 0}};
    CHECK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &out) == ARGAND_RESULT_INVALID_ARGUMENT && p.said == ARGAND_RESULT_INVALID_ARGUMENT);
    p = (Probe){.first = TEXT("\xff")};
    CHECK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    p = (Probe){.first = TEXT("none")};
    refuse.now = true;
    CHECK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &out) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_tree_copy(tree, TEXT("none")) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse.now = false;
    CHECK(is(argand_tree_copied(tree), "two") && argand_event_copy(NULL, TEXT("x")) == ARGAND_RESULT_INVALID_ARGUMENT);

    /* Ctrl+C reserved to end a program: what is selected is copied first. */
    const ArgandKeyChord reserved[] = {{'c', ARGAND_MOD_CONTROL}, {'x', ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy ends = {.reserved = reserved, .reserved_count = 2, .clipboard = true};
    const ArgandDispatchPolicy only_ends = {.reserved = reserved, .reserved_count = 2};
    const ArgandEvent c = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'c', .modifiers = ARGAND_MOD_CONTROL}};
    const ArgandEvent x = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'x', .modifiers = ARGAND_MOD_CONTROL}};
    p = (Probe){.first = TEXT("chosen")};
    OK(argand_tree_dispatch(tree, &c, (ArgandByteView){0}, &only_ends, &out));
    CHECK(out.reserved && !out.consumed && !out.copied && is(argand_tree_copied(tree), "two"));
    OK(argand_tree_dispatch(tree, &c, (ArgandByteView){0}, &ends, &out));
    CHECK(!out.reserved && out.consumed && out.copied && out.target.slot == node.slot && is(argand_tree_copied(tree), "chosen"));
    OK(argand_tree_dispatch(tree, &x, (ArgandByteView){0}, &ends, &out));
    CHECK(out.reserved && !out.copied);                     /* Another reserved key is the program's. */
    p = (Probe){0};
    OK(argand_tree_dispatch(tree, &c, (ArgandByteView){0}, &ends, &out));
    CHECK(out.reserved && !out.consumed && !out.copied);
    p = (Probe){.first = TEXT("lost"), .fail = ARGAND_RESULT_CALLBACK_FAILED};
    CHECK(argand_tree_dispatch(tree, &c, (ArgandByteView){0}, &ends, &out) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(is(argand_tree_copied(tree), "chosen"));

    /* The program copies for itself: the next dispatch reports it, once. */
    p = (Probe){0};
    OK(argand_tree_copy(tree, TEXT("button")));
    OK(argand_tree_copy(tree, TEXT("a longer button")));
    CHECK(is(argand_tree_copied(tree), "a longer button"));
    CHECK(key(tree, ARGAND_KEY_F1, 0).copied && !key(tree, ARGAND_KEY_F1, 0).copied);
    /* A host that asks whether a paste goes in does not eat that report. */
    OK(argand_tree_copy(tree, TEXT("a longer button")));
    CHECK(!argand_tree_takes_text(tree) && key(tree, ARGAND_KEY_F1, 0).copied);
    CHECK(argand_tree_copy(NULL, TEXT("x")) == ARGAND_RESULT_INVALID_ARGUMENT && argand_tree_copy(tree, TEXT("\xff")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_copy(tree, (ArgandByteView){0}) == ARGAND_RESULT_INVALID_ARGUMENT && is(argand_tree_copied(tree), "a longer button"));
    CHECK(!key(tree, ARGAND_KEY_F1, 0).copied);

    /* A scene inside: what its prompt copies is the outer tree's text. */
    OK(argand_scene_create(NULL, NULL, &p.scene));
    OK(argand_scene_register_stock(p.scene));
    const char *made = "[{\"op\":\"box\",\"id\":\"b\",\"kind\":\"column\"},{\"op\":\"prompt\",\"id\":\"p\",\"parent\":\"b\",\"text\":\"inner\",\"focusable\":true},"
                       "{\"op\":\"prompt\",\"id\":\"s\",\"parent\":\"b\",\"text\":\"secret\",\"focusable\":true,\"private\":true},"
                       "{\"op\":\"editor\",\"id\":\"e\",\"parent\":\"b\",\"text\":\"hidden\",\"focusable\":true,\"private\":true},{\"op\":\"focus\",\"id\":\"p\"}]";
    if (argand_scene_command(p.scene, (ArgandByteView){made, strlen(made)}) != ARGAND_RESULT_OK) fprintf(stderr, "%s\n", argand_scene_error(p.scene));
    CHECK(!strcmp(argand_scene_error(p.scene), ""));
    CHECK(!key(tree, 'c', ARGAND_MOD_CONTROL).consumed && key(tree, 'a', ARGAND_MOD_CONTROL).consumed);
    out = key(tree, 'c', ARGAND_MOD_CONTROL);
    CHECK(out.copied && out.consumed && is(argand_tree_copied(tree), "inner"));
    const char *const kept[] = {"{\"op\":\"focus\",\"id\":\"s\"}", "{\"op\":\"focus\",\"id\":\"e\"}"};
    for (size_t i = 0; i < 2; i++) {
        OK(argand_scene_command(p.scene, (ArgandByteView){kept[i], strlen(kept[i])}));
        CHECK(key(tree, 'a', ARGAND_MOD_CONTROL).consumed);
        out = key(tree, 'c', ARGAND_MOD_CONTROL);
        CHECK(out.consumed && !out.copied && is(argand_tree_copied(tree), "inner"));
    }
    argand_tree_destroy(tree);
    argand_scene_destroy(p.scene);
    CHECK(!refuse.live);
    puts("components: staged, refused, released, and passed on from a scene inside");
}

/* ---- A terminal ------------------------------------------------------------ */

typedef struct Out { char bytes[200000]; size_t count; bool fail; } Out;
static Out terminal;

static ArgandResult write_out(void *context, ArgandByteView bytes)
{
    Out *out = context;
    if (out->fail) return ARGAND_RESULT_TRANSPORT_FAILED;
    CHECK(out->count + bytes.count <= sizeof out->bytes);
    memcpy(out->bytes + out->count, bytes.data, bytes.count);
    out->count += bytes.count;
    return ARGAND_RESULT_OK;
}

static void terminals(void)
{
    ArgandCopyStatus status = ARGAND_COPY_NONE;
    OK(argand_clipboard_to_terminal(TEXT("hi\xc3\xa9"), 0, write_out, &terminal, &status));
    CHECK(status == ARGAND_COPY_SENT && is((ArgandByteView){terminal.bytes, terminal.count}, "\x1b]52;c;aGnDqQ==\a"));
    terminal.count = 0;
    OK(argand_clipboard_to_terminal((ArgandByteView){0}, 0, write_out, &terminal, &status));
    CHECK(status == ARGAND_COPY_NONE && !terminal.count);        /* No text would empty the clipboard. */
    /* The longest text that is sent, one byte more, and a limit of the program's own. */
    static char text[ARGAND_CLIPBOARD_TERMINAL_BYTES + 1];
    memset(text, 'x', sizeof text);
    const struct { size_t bytes, limit, sent; } cases[] = {
        {ARGAND_CLIPBOARD_TERMINAL_BYTES, 0, 100000}, {ARGAND_CLIPBOARD_TERMINAL_BYTES + 1, 0, 0},
        {ARGAND_CLIPBOARD_TERMINAL_BYTES + 1, sizeof text, 100004}, {12, 12, 24}, {13, 12, 0},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        terminal.count = 0;
        OK(argand_clipboard_to_terminal((ArgandByteView){text, cases[i].bytes}, cases[i].limit, write_out, &terminal, &status));
        CHECK(terminal.count == cases[i].sent && status == (cases[i].sent ? ARGAND_COPY_SENT : ARGAND_COPY_TOO_LONG));
    }
    terminal.fail = true;
    status = ARGAND_COPY_NONE;
    CHECK(argand_clipboard_to_terminal(TEXT("x"), 0, write_out, &terminal, &status) == ARGAND_RESULT_TRANSPORT_FAILED);
    CHECK(status == ARGAND_COPY_NONE);
    CHECK(argand_clipboard_to_terminal(TEXT("x"), 0, NULL, NULL, &status) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_clipboard_to_terminal(TEXT("x"), 0, write_out, &terminal, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_clipboard_to_terminal((ArgandByteView){NULL, 1}, 0, write_out, &terminal, &status) == ARGAND_RESULT_INVALID_ARGUMENT);
    puts("terminal: OSC 52, 74994 bytes or a limit of the program's own, and no more");
}

/* Without ArgandDispatchPolicy.clipboard every key and paste does what it did before there was a clipboard. */
static void unasked(void)
{
    static const ArgandModalMode modes[] = {{.label = {"typing", 6}, .inserts = true}};
    for (int which = 0; which < 3; which++) {
        ArgandModalEditor *m = NULL;
        Field f = field(which > 0, TEXT("one two"), NULL, which < 2 ? argand_editor_stock_keys() : NULL, which == 2 ? &m : NULL,
                        &(ArgandModalOptions){.modes = modes, .mode_count = 1});
        select_span(f.editor, 0, 3);
        for (size_t i = 0; i < 4; i++) {
            const uint32_t codes[] = {'c', 'x', 'a', 'v'};
            const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = codes[i], .modifiers = ARGAND_MOD_CONTROL}};
            ArgandDispatchResult out;
            OK(argand_tree_dispatch(f.tree, &event, (ArgandByteView){0}, i & 1 ? NULL : &(ArgandDispatchPolicy){0}, &out));
            CHECK(out.consumed == (which == 2) && !out.copied);     /* A mode answers every key. */
        }
        CHECK(!argand_tree_copied(f.tree).count && is(argand_editor_selected_text(f.editor), "one") && is(document(f.editor), "one two"));
        const ArgandEvent paste_event = {.kind = ARGAND_EVENT_PASTE, .data.text = TEXT("a\r\nb")};
        ArgandDispatchResult out;
        OK(argand_tree_dispatch(f.tree, &paste_event, (ArgandByteView){0}, NULL, &out));
        CHECK(out.consumed && is(document(f.editor), "a\r\nb two"));
        argand_tree_destroy(f.tree);
        argand_modal_editor_destroy(m);
        argand_editor_destroy(f.editor);
    }
    puts("unasked: no key, no paste and no document changes");
}

/* The picker has a color to copy at any time: by its own key, and by what a menu asks. */
static void color(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_color_picker_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){true, true, true}, NULL,
                                      argand_color_from_rgba((ArgandRgba){255, 128, 0, 255}), &node));
    OK(argand_tree_publish(tree, (ArgandCellSize){60, 20}));
    OK(argand_tree_set_focus(tree, node));
    ArgandColor held;
    char text[ARGAND_COLOR_TEXT_BYTES];
    size_t bytes = 0;
    OK(argand_color_picker_view_get(tree, node, &held));
    OK(argand_color_format(held, text, sizeof text, &bytes));
    CHECK(bytes && bytes < sizeof text);
    text[bytes] = 0;
    ArgandDispatchResult out;
    const ArgandEvent copies = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'c', .modifiers = ARGAND_MOD_CONTROL}};
    OK(argand_tree_dispatch(tree, &copies, (ArgandByteView){0}, NULL, &out));
    CHECK(out.consumed && !out.copied && !argand_tree_copied(tree).count);     /* Nobody asked for a clipboard. */
    out = key(tree, 'c', ARGAND_MOD_CONTROL);
    CHECK(out.consumed && out.copied && is(argand_tree_copied(tree), text));
    OK(argand_tree_copy(tree, TEXT("other")));
    out = kind(tree, ARGAND_EVENT_COPY);
    CHECK(out.consumed && out.copied && is(argand_tree_copied(tree), text));
    argand_tree_destroy(tree);
    puts("color: the picker's color is copied by its key and from a menu");
}

int main(void)
{
    keys();
    color();
    documents(false);
    documents(true);
    pastes(false);
    pastes(true);
    modal();
    components();
    terminals();
    unasked();
    return EXIT_SUCCESS;
}
