#include <argand/component.h>
#include <argand/editor.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Editor history consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})
#define RI_A "\xf0\x9f\x87\xa6"
#define RI_B "\xf0\x9f\x87\xa7"
#define ACCENT "e\xcc\x81"

static ArgandEditor *create(const ArgandAllocator *allocator, ArgandByteView text, const ArgandEditorOptions *options)
{
    ArgandEditor *editor;
    CHECK(argand_editor_create(allocator, text, options, &editor) == ARGAND_RESULT_OK);
    return editor;
}

static void equal_bytes(ArgandByteView bytes, ArgandByteView expected)
{
    CHECK(bytes.count == expected.count);
    CHECK(!bytes.count || memcmp(bytes.data, expected.data, bytes.count) == 0);
}

static void equal_document(ArgandEditor *editor, ArgandByteView expected)
{
    equal_bytes(argand_text_bytes(argand_editor_text(editor)), expected);
}

static void equal_selection(ArgandEditor *editor, ArgandEditorSelection expected)
{
    const ArgandEditorSelection got = argand_editor_selection(editor);
    CHECK(got.anchor.offset == expected.anchor.offset && got.anchor.affinity == expected.anchor.affinity);
    CHECK(got.active.offset == expected.active.offset && got.active.affinity == expected.active.affinity);
}

static void journal_counts(ArgandEditor *editor, size_t undo, size_t redo)
{
    const ArgandEditorUndoState state = argand_editor_undo_state(editor);
    CHECK(state.undo_count == undo && state.redo_count == redo);
}

static void replay(ArgandEditor *editor, bool backward, bool expected)
{
    bool changed = !expected;
    CHECK((backward ? argand_editor_undo(editor, &changed) : argand_editor_redo(editor, &changed)) == ARGAND_RESULT_OK);
    CHECK(changed == expected);
}

static void exact_undo_after_grapheme_join(void)
{
    ArgandEditor *editor = create(NULL, BYTES(RI_B "!"), NULL);
    replay(editor, true, false);
    CHECK(argand_editor_set_undo_limit(editor, 3) == ARGAND_RESULT_OK);
    const ArgandEditorSelection before = {.anchor={.offset=0,.affinity=ARGAND_CARET_TRAILING},.active={.offset=0,.affinity=ARGAND_CARET_LEADING}};
    CHECK(argand_editor_set_selection(editor, before) == ARGAND_RESULT_OK);
    CHECK(argand_editor_replace_selection(editor, BYTES(RI_A)) == ARGAND_RESULT_OK);
    const ArgandEditorSelection after = {.anchor={.offset=8,.affinity=ARGAND_CARET_TRAILING},.active={.offset=8,.affinity=ARGAND_CARET_TRAILING}};
    equal_selection(editor, after);
    ArgandTextCluster old_mark, new_mark;
    CHECK(argand_text_cluster(argand_editor_text(editor), 1, &old_mark) == ARGAND_RESULT_OK);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_DOCUMENT_END, true) == ARGAND_RESULT_OK);
    replay(editor, true, true);
    equal_selection(editor, before);
    equal_document(editor, BYTES(RI_B "!"));
    CHECK(argand_text_cluster(argand_editor_text(editor), 1, &new_mark) == ARGAND_RESULT_OK && old_mark.id == new_mark.id);
    replay(editor, false, true);
    equal_document(editor, BYTES(RI_A RI_B "!"));
    equal_selection(editor, after);
    argand_editor_destroy(editor);

    editor = create(NULL, BYTES(RI_A "-" RI_B), NULL);
    CHECK(argand_editor_set_undo_limit(editor, 1) == ARGAND_RESULT_OK);
    const ArgandEditorSelection reversed = {.anchor={.offset=5,.affinity=ARGAND_CARET_LEADING},.active={.offset=4,.affinity=ARGAND_CARET_TRAILING}};
    CHECK(argand_editor_set_selection(editor, reversed) == ARGAND_RESULT_OK);
    CHECK(argand_editor_delete(editor, true) == ARGAND_RESULT_OK);
    equal_document(editor, BYTES(RI_A RI_B));
    replay(editor, true, true);
    equal_document(editor, BYTES(RI_A "-" RI_B));
    equal_selection(editor, reversed);
    replay(editor, false, true);
    equal_document(editor, BYTES(RI_A RI_B));
    equal_selection(editor, after);
    argand_editor_destroy(editor);
    puts("PASS undo and redo across joined graphemes restore exact bytes, oriented selection and affinity");
}

static void capacity_and_branching(void)
{
    ArgandEditor *editor = create(NULL, (ArgandByteView){0}, NULL);
    CHECK(argand_editor_set_undo_limit(editor, 3) == ARGAND_RESULT_OK);
    for (char letter = 'A'; letter <= 'D'; ++letter)
        CHECK(argand_editor_replace_selection(editor, (ArgandByteView){&letter,1}) == ARGAND_RESULT_OK);
    journal_counts(editor, 3, 0);
    for (size_t i = 0; i < 3; ++i) replay(editor, true, true);
    replay(editor, true, false);
    equal_document(editor, BYTES("A"));
    CHECK(argand_editor_set_undo_limit(editor, 2) == ARGAND_RESULT_OK);
    journal_counts(editor, 0, 2);
    replay(editor, false, true);
    equal_document(editor, BYTES("AB"));
    CHECK(argand_editor_set_undo_limit(editor, 4) == ARGAND_RESULT_OK);
    journal_counts(editor, 1, 1);
    const ArgandEditorSelection tail = {.anchor={.offset=2,.affinity=ARGAND_CARET_TRAILING},.active={.offset=1,.affinity=ARGAND_CARET_LEADING}};
    CHECK(argand_editor_set_selection(editor, tail) == ARGAND_RESULT_OK);
    CHECK(argand_editor_replace_selection(editor, argand_editor_selected_text(editor)) == ARGAND_RESULT_OK);
    journal_counts(editor, 1, 1);
    CHECK(argand_editor_replace_selection(editor, BYTES("x")) == ARGAND_RESULT_OK);
    journal_counts(editor, 2, 0);
    equal_document(editor, BYTES("ABx"));
    replay(editor, false, false);
    CHECK(argand_editor_set_undo_limit(editor, SIZE_MAX) == ARGAND_RESULT_OUT_OF_RANGE);
    journal_counts(editor, 2, 0);
    CHECK(argand_editor_set_undo_limit(editor, 0) == ARGAND_RESULT_OK);
    journal_counts(editor, 0, 0);
    replay(editor, true, false);
    argand_editor_destroy(editor);
    puts("PASS bounded journal wrap, resize, closest redo preservation and branch behavior");
}

static void navigate(ArgandEditor *editor, bool older, bool expected)
{
    bool changed = !expected;
    CHECK(argand_editor_history_step(editor, older, &changed) == ARGAND_RESULT_OK && changed == expected);
}

static void history_round_trip_and_edits(void)
{
    ArgandEditor *editor = create(NULL, BYTES("draft\0" ACCENT), NULL);
    CHECK(argand_editor_history_add(editor, BYTES("command")) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    navigate(editor, true, false);
    CHECK(argand_editor_set_undo_limit(editor, 10) == ARGAND_RESULT_OK);
    CHECK(argand_editor_set_history_limit(editor, 2) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_add(editor, BYTES("discard")) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_add(editor, BYTES("old\nentry")) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_add(editor, BYTES("new")) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_count(editor) == 2);
    ArgandByteView entry;
    CHECK(argand_editor_history_entry(editor, 1, &entry) == ARGAND_RESULT_OK);
    equal_bytes(entry, BYTES("old\nentry"));
    CHECK(argand_editor_history_entry(editor, 2, &entry) == ARGAND_RESULT_OUT_OF_RANGE);
    equal_bytes(entry, BYTES("old\nentry"));

    const ArgandEditorSelection draft = {.anchor={.offset=9,.affinity=ARGAND_CARET_LEADING},.active={.offset=5,.affinity=ARGAND_CARET_TRAILING}};
    CHECK(argand_editor_set_selection(editor, draft) == ARGAND_RESULT_OK);
    navigate(editor, false, false);
    navigate(editor, true, true);
    equal_document(editor, BYTES("new"));
    navigate(editor, true, true);
    equal_document(editor, BYTES("old\nentry"));
    navigate(editor, true, false);
    navigate(editor, false, true);
    equal_document(editor, BYTES("new"));
    navigate(editor, false, true);
    equal_document(editor, BYTES("draft\0" ACCENT));
    equal_selection(editor, draft);
    journal_counts(editor, 4, 0);
    replay(editor, true, true);
    equal_document(editor, BYTES("new"));
    replay(editor, false, true);
    equal_selection(editor, draft);

    navigate(editor, true, true);
    CHECK(argand_editor_replace_selection(editor, BYTES("!")) == ARGAND_RESULT_OK);
    navigate(editor, false, false);
    equal_document(editor, BYTES("new!"));
    navigate(editor, true, true);
    navigate(editor, false, true);
    equal_document(editor, BYTES("new!"));
    CHECK(argand_editor_history_add(editor, entry) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_entry(editor, 0, &entry) == ARGAND_RESULT_OK);
    equal_bytes(entry, BYTES("old\nentry"));
    CHECK(argand_editor_set_history_limit(editor, 0) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_count(editor) == 0);
    argand_editor_destroy(editor);

    const ArgandEditorOptions single = {.lines = ARGAND_EDITOR_SINGLE_LINE, .read_only = false};
    editor = create(NULL, (ArgandByteView){0}, &single);
    CHECK(argand_editor_set_history_limit(editor, 2) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_add(editor, BYTES("invalid\n")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_editor_history_add(editor, (ArgandByteView){0}) == ARGAND_RESULT_OK);
    navigate(editor, true, true);
    navigate(editor, false, true);
    journal_counts(editor, 0, 0);
    argand_editor_destroy(editor);
    puts("PASS submitted history preserves exact draft bytes and carets, with eviction and edit detachment");
}

typedef struct AuditAllocator { size_t calls, fail, live; } AuditAllocator;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    AuditAllocator *audit = context;
    CHECK(bytes && alignment);
    if (++audit->calls == audit->fail) return NULL;
    void *result = malloc(bytes);
    if (result) ++audit->live;
    return result;
}

static void release(void *context, void *bytes, size_t count, size_t alignment)
{
    AuditAllocator *audit = context;
    CHECK(count && alignment && audit->live);
    --audit->live;
    free(bytes);
}

static void allocations_preserve_journal_and_draft(void)
{
    AuditAllocator audit = {0};
    const ArgandAllocator allocator = {.context=&audit,.allocate=allocate,.release=release};
    ArgandEditor *editor = create(&allocator, BYTES("draft"), NULL);
    CHECK(argand_editor_set_undo_limit(editor, 4) == ARGAND_RESULT_OK);
    CHECK(argand_editor_set_history_limit(editor, 2) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_add(editor, BYTES("old")) == ARGAND_RESULT_OK);
    CHECK(argand_editor_replace_selection(editor, BYTES("x")) == ARGAND_RESULT_OK);
    replay(editor, true, true);
    const ArgandByteView original = argand_text_bytes(argand_editor_text(editor));
    const size_t live = audit.live;
    for (size_t site = 1; site <= 3; ++site) {
        audit.fail = audit.calls + site;
        CHECK(argand_editor_replace_selection(editor, BYTES(ACCENT)) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(argand_text_bytes(argand_editor_text(editor)).data == original.data && audit.live == live);
        journal_counts(editor, 0, 1);
    }
    for (size_t site = 1; site <= 4; ++site) {
        audit.fail = audit.calls + site;
        bool changed = true;
        CHECK(argand_editor_history_step(editor, true, &changed) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(changed && argand_text_bytes(argand_editor_text(editor)).data == original.data && audit.live == live);
        journal_counts(editor, 0, 1);
    }
    audit.fail = audit.calls + 1;
    CHECK(argand_editor_set_undo_limit(editor, 2) == ARGAND_RESULT_ALLOCATION_FAILED);
    journal_counts(editor, 0, 1);
    audit.fail = 0;
    navigate(editor, true, true);
    for (size_t site = 1; site <= 2; ++site) {
        audit.fail = audit.calls + site;
        bool changed = false;
        CHECK(argand_editor_undo(editor, &changed) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!changed);
        equal_document(editor, BYTES("old"));
        journal_counts(editor, 1, 0);
    }
    audit.fail = audit.calls + 1;
    CHECK(argand_editor_history_add(editor, BYTES("new")) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_editor_history_count(editor) == 1);
    audit.fail = 0;
    navigate(editor, false, true);
    equal_document(editor, BYTES("draft"));
    argand_editor_destroy(editor);

    ArgandEditorRegisters *registers;
    CHECK(argand_editor_registers_create(&allocator, 2, &registers) == ARGAND_RESULT_OK);
    CHECK(argand_editor_register_write(registers, 0, BYTES(ACCENT)) == ARGAND_RESULT_OK);
    ArgandEditorRegisterValue entry;
    CHECK(argand_editor_register_read(registers, 0, &entry) == ARGAND_RESULT_OK && entry.occupied);
    audit.fail = audit.calls + 1;
    CHECK(argand_editor_register_write(registers, 0, entry.text) == ARGAND_RESULT_OK);
    CHECK(argand_editor_register_write(registers, 0, BYTES("fail")) == ARGAND_RESULT_ALLOCATION_FAILED);
    ArgandEditorRegisterValue intact;
    CHECK(argand_editor_register_read(registers, 0, &intact) == ARGAND_RESULT_OK && intact.text.data == entry.text.data);
    equal_bytes(intact.text, BYTES(ACCENT));
    argand_editor_registers_destroy(registers);
    CHECK(audit.live == 0);
    puts("PASS allocation refusal preserves redo, draft browsing, and occupied register borrows");
}

typedef struct Consumer { ArgandEditor *editor; const ArgandEditorKeyMap *map; } Consumer;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *size)
{
    (void)state;
    (void)context;
    *size = (ArgandCellSize){limits.columns.min,limits.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    Consumer *consumer = state;
    CHECK(argand_event_phase(context) == ARGAND_EVENT_TARGET);
    return argand_editor_input(consumer->editor, input, consumer->map, &reply->consume);
}

static void key(ArgandEditor *editor, const ArgandEditorKeyMap *map, ArgandKeyInput input, bool expected)
{
    const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.data.key=input};
    bool handled = !expected;
    CHECK(argand_editor_input(editor, &event, map, &handled) == ARGAND_RESULT_OK && handled == expected);
}

static void opt_in_key_map_and_registers(void)
{
    Consumer consumer = {create(NULL, BYTES("ab"), NULL),NULL};
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    const ArgandComponentOps ops = {.measure=measure,.layout=layout,.update=NULL,.paint=paint,.event=event,.dispose=NULL};
    ArgandNodeId root;
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &consumer, (ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true}, &root)
          == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){5,2}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree, root) == ARGAND_RESULT_OK);

    ArgandDispatchResult dispatch;
    const ArgandEvent printable = {.kind=ARGAND_EVENT_KEY,.data.key={.key='x',.modifiers=0,.state=ARGAND_KEY_PRESS}};
    CHECK(argand_tree_dispatch(tree, &printable, BYTES("x"), NULL, &dispatch) == ARGAND_RESULT_OK);
    CHECK(!dispatch.reserved && dispatch.text_delivered);
    equal_document(consumer.editor, BYTES("xab"));

    ArgandEditorRegisters *registers;
    CHECK(argand_editor_registers_create(NULL, 2, &registers) == ARGAND_RESULT_OK);
    const ArgandEditorBinding bindings[] = {
        {.chord={.key='x',.modifiers=0},.action=ARGAND_EDITOR_ACTION_DELETE_NEXT},
        {.chord={.key='c',.modifiers=ARGAND_MOD_CONTROL},.action=ARGAND_EDITOR_ACTION_REGISTER_COPY,.slot=0},
        {.chord={.key='v',.modifiers=ARGAND_MOD_CONTROL},.action=ARGAND_EDITOR_ACTION_REGISTER_PASTE,.slot=0,.repeat=true},
        {.chord={.key='p',.modifiers=ARGAND_MOD_CONTROL},.action=ARGAND_EDITOR_ACTION_REGISTER_PASTE,.slot=1},
        {.chord={.key=ARGAND_KEY_ENTER,.modifiers=0},.action=ARGAND_EDITOR_ACTION_NEWLINE},
        {.chord={.key=ARGAND_KEY_LEFT,.modifiers=ARGAND_MOD_SHIFT},.action=ARGAND_EDITOR_ACTION_MOVE,
         .move=ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER,.extend=true},
        {.chord={.key='z',.modifiers=ARGAND_MOD_CONTROL},.action=ARGAND_EDITOR_ACTION_UNDO},
        {.chord={.key='y',.modifiers=ARGAND_MOD_CONTROL},.action=ARGAND_EDITOR_ACTION_REDO},
        {.chord={.key=ARGAND_KEY_UP,.modifiers=0},.action=ARGAND_EDITOR_ACTION_HISTORY_OLDER},
        {.chord={.key=ARGAND_KEY_DOWN,.modifiers=0},.action=ARGAND_EDITOR_ACTION_HISTORY_NEWER},
    };
    const ArgandEditorKeyMap map = {.bindings = bindings, .count = sizeof(bindings) / sizeof(*bindings), .registers = registers};
    consumer.map = &map;
    const ArgandKeyChord chord = {.key='x',.modifiers=0};
    const ArgandDispatchPolicy policy = {.reserved=&chord,.reserved_count=1,.traverse_focus=false};
    CHECK(argand_tree_dispatch(tree, &printable, BYTES("x"), &policy, &dispatch) == ARGAND_RESULT_OK);
    CHECK(dispatch.reserved && !dispatch.text_delivered);
    equal_document(consumer.editor, BYTES("xab"));
    CHECK(argand_tree_dispatch(tree, &printable, BYTES("x"), NULL, &dispatch) == ARGAND_RESULT_OK);
    CHECK(dispatch.consumed && !dispatch.text_delivered);
    equal_document(consumer.editor, BYTES("xb"));

    const ArgandEditorSelection selected = {.anchor={.offset=2,.affinity=ARGAND_CARET_TRAILING},.active={.offset=0,.affinity=ARGAND_CARET_LEADING}};
    CHECK(argand_editor_set_selection(consumer.editor, selected) == ARGAND_RESULT_OK);
    const ArgandEvent copy = {.kind=ARGAND_EVENT_KEY,.data.key={.key='c',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}};
    bool handled;
    CHECK(argand_editor_input(consumer.editor, &copy, &map, &handled) == ARGAND_RESULT_OK && handled);
    ArgandEditorRegisterValue value;
    CHECK(argand_editor_register_read(registers, 0, &value) == ARGAND_RESULT_OK && value.occupied);
    equal_bytes(value.text, BYTES("xb"));
    equal_selection(consumer.editor, selected);
    CHECK(argand_editor_move(consumer.editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false) == ARGAND_RESULT_OK);
    ArgandEvent paste = {.kind=ARGAND_EVENT_KEY,.data.key={.key='v',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_REPEAT}};
    CHECK(argand_editor_input(consumer.editor, &paste, &map, &handled) == ARGAND_RESULT_OK && handled);
    equal_document(consumer.editor, BYTES("xbxb"));
    paste.data.key.state = ARGAND_KEY_RELEASE;
    CHECK(argand_editor_input(consumer.editor, &paste, &map, &handled) == ARGAND_RESULT_OK && !handled);
    paste.data.key.state = ARGAND_KEY_PRESS;
    paste.data.key.modifiers |= ARGAND_MOD_ALT;
    CHECK(argand_editor_input(consumer.editor, &paste, &map, &handled) == ARGAND_RESULT_OK && !handled);
    const ArgandEvent payload = {.kind=ARGAND_EVENT_PASTE,.data.text=BYTES("\0" ACCENT)};
    CHECK(argand_editor_input(consumer.editor, &payload, NULL, &handled) == ARGAND_RESULT_OK && handled);
    equal_document(consumer.editor, BYTES("xbxb\0" ACCENT));
    const ArgandEvent enter = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_ENTER,.modifiers=0,.state=ARGAND_KEY_PRESS}};
    CHECK(argand_editor_input(consumer.editor, &enter, NULL, &handled) == ARGAND_RESULT_OK && !handled);
    CHECK(argand_editor_input(consumer.editor, &enter, &map, &handled) == ARGAND_RESULT_OK && handled);
    equal_document(consumer.editor, BYTES("xbxb\0" ACCENT "\n"));

    CHECK(argand_editor_set_undo_limit(consumer.editor, 4) == ARGAND_RESULT_OK);
    CHECK(argand_editor_set_history_limit(consumer.editor, 2) == ARGAND_RESULT_OK);
    CHECK(argand_editor_history_add(consumer.editor, BYTES("recent")) == ARGAND_RESULT_OK);
    key(consumer.editor, &map, (ArgandKeyInput){.key=ARGAND_KEY_LEFT,.modifiers=ARGAND_MOD_SHIFT,.state=ARGAND_KEY_PRESS}, true);
    equal_bytes(argand_editor_selected_text(consumer.editor), BYTES("\n"));
    key(consumer.editor, &map, (ArgandKeyInput){.key=ARGAND_KEY_LEFT,.modifiers=ARGAND_MOD_SHIFT,.state=ARGAND_KEY_REPEAT}, false);
    equal_bytes(argand_editor_selected_text(consumer.editor), BYTES("\n"));
    key(consumer.editor, &map, (ArgandKeyInput){.key='p',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}, true);
    equal_bytes(argand_editor_selected_text(consumer.editor), BYTES("\n"));
    CHECK(argand_editor_register_write(registers, 1, (ArgandByteView){0}) == ARGAND_RESULT_OK);
    key(consumer.editor, &map, (ArgandKeyInput){.key='p',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}, true);
    equal_document(consumer.editor, BYTES("xbxb\0" ACCENT));
    key(consumer.editor, &map, (ArgandKeyInput){.key='z',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}, true);
    equal_bytes(argand_editor_selected_text(consumer.editor), BYTES("\n"));
    key(consumer.editor, &map, (ArgandKeyInput){.key='y',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}, true);
    equal_document(consumer.editor, BYTES("xbxb\0" ACCENT));
    key(consumer.editor, &map, (ArgandKeyInput){.key=ARGAND_KEY_UP,.modifiers=0,.state=ARGAND_KEY_PRESS}, true);
    equal_document(consumer.editor, BYTES("recent"));
    key(consumer.editor, &map, (ArgandKeyInput){.key=ARGAND_KEY_DOWN,.modifiers=0,.state=ARGAND_KEY_PRESS}, true);
    equal_document(consumer.editor, BYTES("xbxb\0" ACCENT));
    argand_tree_destroy(tree);
    argand_editor_registers_destroy(registers);
    argand_editor_destroy(consumer.editor);
    puts("PASS opt-in chords, host reservations and associated text, register copy and paste, repeat and release");
}

static bool stock_key(ArgandEditor *editor, uint32_t code, uint32_t modifiers, const ArgandEditorKeyMap *map)
{
    ArgandEvent event = {.kind = ARGAND_EVENT_KEY};
    event.data.key = (ArgandKeyInput){.key = code, .modifiers = modifiers};
    bool handled = false;
    CHECK(argand_editor_input(editor, &event, map, &handled) == ARGAND_RESULT_OK);
    return handled;
}

/* The stock map is data a caller may pass; a NULL map still does nothing. */
static void stock_keys(void)
{
    const ArgandEditorKeyMap *keys = argand_editor_stock_keys();
    CHECK(keys && keys->count && keys->bindings && !keys->registers && keys == argand_editor_stock_keys());
    ArgandEditor *editor = create(NULL, BYTES("ab\ncd"), NULL);
    CHECK(argand_editor_set_undo_limit(editor, 8) == ARGAND_RESULT_OK);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false) == ARGAND_RESULT_OK);
    CHECK(!stock_key(editor, ARGAND_KEY_BACKSPACE, 0, NULL));
    equal_document(editor, BYTES("ab\ncd"));
    CHECK(stock_key(editor, ARGAND_KEY_BACKSPACE, 0, keys));
    equal_document(editor, BYTES("ab\nc"));
    CHECK(stock_key(editor, ARGAND_KEY_HOME, 0, keys) && stock_key(editor, ARGAND_KEY_DELETE, 0, keys));
    equal_document(editor, BYTES("ab\n"));
    CHECK(stock_key(editor, ARGAND_KEY_HOME, ARGAND_MOD_CONTROL, keys) && argand_editor_selection(editor).active.offset == 0);
    CHECK(stock_key(editor, ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT, keys) && stock_key(editor, ARGAND_KEY_END, ARGAND_MOD_SHIFT, keys));
    CHECK(argand_editor_selection(editor).anchor.offset == 0 && argand_editor_selection(editor).active.offset == 2);
    CHECK(stock_key(editor, ARGAND_KEY_BACKSPACE, 0, keys));
    equal_document(editor, BYTES("\n"));
    CHECK(stock_key(editor, ARGAND_KEY_ENTER, ARGAND_MOD_SHIFT, keys));
    equal_document(editor, BYTES("\n\n"));
    CHECK(stock_key(editor, 'z', ARGAND_MOD_CONTROL, keys) && stock_key(editor, 'z', ARGAND_MOD_CONTROL, keys));
    equal_document(editor, BYTES("ab\n"));
    CHECK(stock_key(editor, 'y', ARGAND_MOD_CONTROL, keys));
    equal_document(editor, BYTES("\n"));
    CHECK(stock_key(editor, 'z', ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT, keys));
    equal_document(editor, BYTES("\n\n"));
    CHECK(!stock_key(editor, 'q', ARGAND_MOD_CONTROL, keys));
    argand_editor_destroy(editor);
    puts("PASS stock key map moves, extends, deletes, breaks lines, undoes and redoes; NULL enables nothing");
}

int main(void)
{
    stock_keys();
    exact_undo_after_grapheme_join();
    capacity_and_branching();
    history_round_trip_and_edits();
    allocations_preserve_journal_and_draft();
    opt_in_key_map_and_registers();
    return EXIT_SUCCESS;
}
