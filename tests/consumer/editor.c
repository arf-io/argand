#include <argand/editor.h>
#include <argand/input.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Editor consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})
#define ACCENT "e\xcc\x81"
#define WIDE "\xe7\x95\x8c"
#define ALEF "\xd7\x90"
#define BET "\xd7\x91"
#define RI_A "\xf0\x9f\x87\xa6"
#define RI_B "\xf0\x9f\x87\xa7"
#define EMOJI "👩‍💻"

static ArgandEditor *create(ArgandByteView bytes, const ArgandEditorOptions *options)
{
    ArgandEditor *editor;
    CHECK(argand_editor_create(NULL, bytes, options, &editor) == ARGAND_RESULT_OK);
    return editor;
}

static void equal(ArgandByteView actual, ArgandByteView expected)
{
    CHECK(actual.count == expected.count);
    CHECK(!actual.count || memcmp(actual.data, expected.data, actual.count) == 0);
}

static bool same_caret(ArgandCaret a, ArgandCaret b)
{
    return a.offset == b.offset && a.affinity == b.affinity;
}

static void selection(const ArgandEditor *editor, size_t anchor, size_t active)
{
    const ArgandEditorSelection result = argand_editor_selection(editor);
    CHECK(result.anchor.offset == anchor && result.active.offset == active);
}

static void select_range(ArgandEditor *editor, size_t anchor, size_t active)
{
    const ArgandEditorSelection range = {.anchor = {.offset = anchor, .affinity = ARGAND_CARET_LEADING}, .active = {.offset = active, .affinity = ARGAND_CARET_TRAILING}};
    CHECK(argand_editor_set_selection(editor, range) == ARGAND_RESULT_OK);
}

static ArgandClusterId identity(const ArgandEditor *editor, size_t index)
{
    ArgandTextCluster item;
    CHECK(argand_text_cluster(argand_editor_text(editor), index, &item) == ARGAND_RESULT_OK);
    return item.id;
}

static void selection_replacement_and_aliasing(void)
{
    char source[] = "A" ACCENT EMOJI "Z";
    const size_t text_end = sizeof(source) - 1, emoji_end = text_end - 1;
    ArgandEditor *editor = create(BYTES(source), NULL);
    source[0] = 'Q';
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("A" ACCENT EMOJI "Z"));
    selection(editor, 0, 0);

    select_range(editor, emoji_end, 1);
    equal(argand_editor_selected_text(editor), BYTES(ACCENT EMOJI));
    const ArgandEditorSelection before = argand_editor_selection(editor);
    ArgandEditorSelection invalid = before;
    invalid.active.offset = 2;
    CHECK(argand_editor_set_selection(editor, invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    invalid.active.offset = 1;
    invalid.active.affinity = (ArgandCaretAffinity)7;
    CHECK(argand_editor_set_selection(editor, invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    invalid = before;
    invalid.anchor.offset = text_end + 1;
    CHECK(argand_editor_set_selection(editor, invalid) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same_caret(argand_editor_selection(editor).anchor, before.anchor));
    CHECK(same_caret(argand_editor_selection(editor).active, before.active));

    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, false) == ARGAND_RESULT_OK);
    selection(editor, 1, 1);
    CHECK(same_caret(argand_editor_selection(editor).active, before.active));
    select_range(editor, emoji_end, 1);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_NEXT_CLUSTER, false) == ARGAND_RESULT_OK);
    selection(editor, emoji_end, emoji_end);
    /* A modal editor's own moves, and one past the list, are refused, and the selection stays. */
    {
        const ArgandEditorSelection kept = argand_editor_selection(editor);
        static const ArgandTextMove modal_only[] = {ARGAND_TEXT_MOVE_ROW_UP, ARGAND_TEXT_MOVE_LINE_FIRST, ARGAND_TEXT_MOVE_WORD_END,
                                                    (ArgandTextMove)(ARGAND_TEXT_MOVE_WORD_END + 1)};
        for (size_t i = 0; i < sizeof modal_only / sizeof *modal_only; ++i)
            CHECK(argand_editor_move(editor, modal_only[i], false) == ARGAND_RESULT_INVALID_ARGUMENT);
        selection(editor, emoji_end, emoji_end);
        CHECK(argand_editor_selection(editor).active.offset == kept.active.offset);
    }
    CHECK(same_caret(argand_editor_selection(editor).active, before.anchor));
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, true) == ARGAND_RESULT_OK);
    selection(editor, emoji_end, 4);
    equal(argand_editor_selected_text(editor), BYTES(EMOJI));
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, true) == ARGAND_RESULT_OK);
    selection(editor, emoji_end, 1);

    const ArgandClusterId a = identity(editor, 0), z = identity(editor, 3);
    CHECK(argand_editor_replace_selection(editor, BYTES(WIDE)) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("A" WIDE "Z"));
    CHECK(identity(editor, 0) == a && identity(editor, 2) == z);
    selection(editor, 4, 4);

    ArgandByteView text = argand_text_bytes(argand_editor_text(editor));
    CHECK(argand_editor_replace_selection(editor, (ArgandByteView){text.data + 4, 1}) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("A" WIDE "ZZ"));
    selection(editor, 5, 5);
    CHECK(argand_editor_delete(editor, true) == ARGAND_RESULT_OK);
    CHECK(identity(editor, 2) == z);
    selection(editor, 4, 4);
    select_range(editor, 1, 4);
    const ArgandByteView same_text = argand_editor_selected_text(editor);
    CHECK(argand_editor_replace_selection(editor, same_text) == ARGAND_RESULT_OK);
    CHECK(argand_text_bytes(argand_editor_text(editor)).data + 1 == same_text.data);
    selection(editor, 4, 4);
    CHECK(argand_editor_delete(editor, false) == ARGAND_RESULT_OK);
    CHECK(argand_editor_delete(editor, false) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("A" WIDE));
    CHECK(!argand_editor_selected_text(editor).data);
    argand_editor_destroy(editor);
    puts("PASS grapheme selection, both orientations, aliased replacement, whole-cluster deletion and stable identities");
}

static void resegmentation_relocates_the_caret(void)
{
    ArgandEditor *editor = create(BYTES(RI_B "!"), NULL);
    const ArgandClusterId punctuation = identity(editor, 1);
    CHECK(argand_editor_replace_selection(editor, BYTES(RI_A)) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES(RI_A RI_B "!"));
    selection(editor, 8, 8);
    CHECK(argand_text_cluster_count(argand_editor_text(editor)) == 2 && identity(editor, 1) == punctuation);
    CHECK(argand_editor_delete(editor, true) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("!"));
    selection(editor, 0, 0);
    argand_editor_destroy(editor);

    editor = create(BYTES(RI_A "-" RI_B), NULL);
    select_range(editor, 4, 5);
    CHECK(argand_editor_delete(editor, false) == ARGAND_RESULT_OK);
    CHECK(argand_text_cluster_count(argand_editor_text(editor)) == 1);
    selection(editor, 8, 8);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, false) == ARGAND_RESULT_OK);
    selection(editor, 0, 0);
    argand_editor_destroy(editor);

    editor = create(BYTES("\xcc\x81!"), NULL);
    CHECK(argand_editor_replace_selection(editor, BYTES("e")) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES(ACCENT "!"));
    selection(editor, 3, 3);
    argand_editor_destroy(editor);
    puts("PASS insertion and deletion resnap after regional-indicator and combining-mark joins");
}

static void line_navigation_and_policy(void)
{
    ArgandEditor *editor = create(BYTES("A\r\nBC\xe2\x80\xa8" "D\n"), NULL);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_LINE_END, false) == ARGAND_RESULT_OK);
    selection(editor, 1, 1);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_NEXT_CLUSTER, false) == ARGAND_RESULT_OK);
    selection(editor, 3, 3);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_LINE_END, true) == ARGAND_RESULT_OK);
    selection(editor, 3, 5);
    equal(argand_editor_selected_text(editor), BYTES("BC"));
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_NEXT_CLUSTER, false) == ARGAND_RESULT_OK);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_NEXT_CLUSTER, false) == ARGAND_RESULT_OK);
    selection(editor, 8, 8);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_LINE_END, false) == ARGAND_RESULT_OK);
    selection(editor, 9, 9);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_LINE_START, false) == ARGAND_RESULT_OK);
    selection(editor, 8, 8);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false) == ARGAND_RESULT_OK);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_LINE_START, false) == ARGAND_RESULT_OK);
    selection(editor, 10, 10);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_DOCUMENT_START, true) == ARGAND_RESULT_OK);
    selection(editor, 10, 0);
    argand_editor_destroy(editor);

    const ArgandEditorOptions single = {.lines = ARGAND_EDITOR_SINGLE_LINE, .read_only = false};
    static const ArgandByteView breaks[] = {
        {"\r\n",2}, {"\r",1}, {"\n",1}, {"\v",1}, {"\f",1},
        {"\xc2\x85",2}, {"\xe2\x80\xa8",3}, {"\xe2\x80\xa9",3}
    };
    editor = create(BYTES("old"), &single);
    select_range(editor, 3, 0);
    for (size_t i = 0; i < sizeof(breaks) / sizeof(*breaks); ++i) {
        ArgandEditor *out = editor;
        CHECK(argand_editor_create(NULL, breaks[i], &single, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(out == editor);
        CHECK(argand_editor_replace_selection(editor, breaks[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
        selection(editor, 3, 0);
    }
    CHECK(argand_editor_replace_selection(editor, BYTES("\xc0\xaf")) == ARGAND_RESULT_INVALID_ARGUMENT);
    equal(argand_editor_selected_text(editor), BYTES("old"));
    CHECK(argand_editor_replace_selection(editor, BYTES("new\tvalue")) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("new\tvalue"));
    argand_editor_destroy(editor);

    const ArgandEditorOptions readonly = {.lines = ARGAND_EDITOR_MULTILINE, .read_only = true};
    editor = create(BYTES("read\nonly"), &readonly);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_DOCUMENT_END, true) == ARGAND_RESULT_OK);
    equal(argand_editor_selected_text(editor), BYTES("read\nonly"));
    CHECK(argand_editor_replace_selection(editor, BYTES("change")) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(argand_editor_delete(editor, true) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    selection(editor, 0, 9);
    argand_editor_destroy(editor);
    puts("PASS logical navigation, CRLF as one boundary, single-line rejection and read-only selection");
}

static ArgandTextLayout *layout(const ArgandEditor *editor, uint32_t columns)
{
    const ArgandTextLayoutOptions options = {
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .bounds.columns = {.min = columns, .max = columns, .bounded = true},
        .wrap = ARGAND_WRAP_CLUSTER, .base_direction = ARGAND_DIRECTION_LTR, .tab_stop = 4,
    };
    ArgandTextLayout *result;
    CHECK(argand_text_layout_create(NULL, argand_editor_text(editor), &options, &result) == ARGAND_RESULT_OK);
    return result;
}

static void clamped_motion_keeps_active_affinity(void)
{
    ArgandEditor *editor = create(BYTES("ab"), NULL);
    const ArgandCaret start = {.offset = 0, .affinity = ARGAND_CARET_TRAILING}, end = {.offset = 2, .affinity = ARGAND_CARET_LEADING};
    CHECK(argand_editor_set_selection(editor, (ArgandEditorSelection){.anchor=start,.active=start}) == ARGAND_RESULT_OK);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, false) == ARGAND_RESULT_OK);
    CHECK(same_caret(argand_editor_selection(editor).anchor, start));
    CHECK(same_caret(argand_editor_selection(editor).active, start));
    CHECK(argand_editor_set_selection(editor, (ArgandEditorSelection){.anchor=start,.active=end}) == ARGAND_RESULT_OK);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_NEXT_CLUSTER, true) == ARGAND_RESULT_OK);
    CHECK(same_caret(argand_editor_selection(editor).anchor, start));
    CHECK(same_caret(argand_editor_selection(editor).active, end));
    argand_editor_destroy(editor);
    puts("PASS clamped cluster motion preserves the active edge affinity");
}

static void bidi_hit_paste_and_resize(void)
{
    ArgandEditor *editor = create(BYTES("X " ALEF BET " Y"), NULL);
    ArgandTextLayout *wide = layout(editor, 10), *narrow = layout(editor, 4);
    CHECK(argand_text_layout_size(wide).rows == 1 && argand_text_layout_size(narrow).rows == 2);
    CHECK(argand_editor_select_at(editor, wide, (ArgandCellPoint){3,0}, false) == ARGAND_RESULT_OK);
    selection(editor, 4, 4);
    CHECK(argand_editor_select_at(editor, wide, (ArgandCellPoint){4,0}, true) == ARGAND_RESULT_OK);
    selection(editor, 4, 2);
    equal(argand_editor_selected_text(editor), BYTES(ALEF));
    ArgandCellPoint cell;
    CHECK(argand_editor_caret_position(editor, wide, &cell) == ARGAND_RESULT_OK && cell.x == 4 && cell.y == 0);
    CHECK(argand_editor_caret_position(editor, narrow, &cell) == ARGAND_RESULT_OK && cell.x == 4 && cell.y == 0);
    CHECK(argand_editor_select_at(editor, narrow, (ArgandCellPoint){1,1}, false) == ARGAND_RESULT_OK);
    CHECK(argand_editor_caret_position(editor, narrow, &cell) == ARGAND_RESULT_OK && cell.y == 1);
    selection(editor, 7, 7);
    select_range(editor, 4, 2);

    ArgandInputDecoder *decoder;
    ArgandInputRead input;
    CHECK(argand_input_create(NULL, NULL, &decoder) == ARGAND_RESULT_OK);
    CHECK(argand_input_read(decoder, BYTES("\x1b[200~" ACCENT "\n\0" WIDE "\x1b[201~"), 1, &input) == ARGAND_RESULT_OK);
    CHECK(input.status == ARGAND_INPUT_READY && input.event.kind == ARGAND_EVENT_PASTE);
    CHECK(argand_editor_replace_selection(editor, input.event.data.text) == ARGAND_RESULT_OK);
    argand_input_destroy(decoder);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("X " ACCENT "\n\0" WIDE BET " Y"));
    selection(editor, 10, 10);
    cell = (ArgandCellPoint){17,19};
    CHECK(argand_editor_caret_position(editor, wide, &cell) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(cell.x == 17 && cell.y == 19);
    CHECK(argand_editor_select_at(editor, narrow, (ArgandCellPoint){1,1}, false) == ARGAND_RESULT_STALE_REFERENCE);
    selection(editor, 10, 10);
    argand_text_layout_destroy(narrow);
    argand_editor_destroy(editor);
    equal(argand_text_layout_source(wide), BYTES("X " ALEF BET " Y"));
    argand_text_layout_destroy(wide);

    editor = create(BYTES("ab"), NULL);
    wide = layout(editor, 10);
    select_range(editor, 0, 1);
    CHECK(argand_editor_replace_selection(editor, BYTES("A")) == ARGAND_RESULT_OK);
    CHECK(argand_editor_select_at(editor, wide, (ArgandCellPoint){0,0}, false) == ARGAND_RESULT_STALE_REFERENCE);
    selection(editor, 1, 1);
    select_range(editor, 0, 1);
    CHECK(argand_editor_replace_selection(editor, BYTES("a")) == ARGAND_RESULT_OK);
    CHECK(argand_editor_select_at(editor, wide, (ArgandCellPoint){0,0}, false) == ARGAND_RESULT_OK);
    selection(editor, 0, 0);
    argand_text_layout_destroy(wide);
    argand_editor_destroy(editor);
    puts("PASS bidi hit, layout resize, decoded paste, and stale-layout rejection with owned snapshot lifetime");
}

typedef struct AllocationTrace { size_t calls, fail, live; } AllocationTrace;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    AllocationTrace *trace = context;
    CHECK(bytes > 0 && alignment > 0);
    if (++trace->calls == trace->fail) return NULL;
    void *memory = malloc(bytes);
    if (memory) ++trace->live;
    return memory;
}

static void release(void *context, void *memory, size_t bytes, size_t alignment)
{
    AllocationTrace *trace = context;
    CHECK(trace->live > 0 && bytes > 0 && alignment > 0);
    --trace->live;
    free(memory);
}

static void allocation_failure_and_long_document(void)
{
    AllocationTrace trace = {0};
    const ArgandAllocator allocator = {.context = &trace, .allocate = allocate, .release = release};
    for (size_t site = 1; site <= 4; ++site) {
        trace = (AllocationTrace){.fail=site};
        ArgandEditor *out = NULL;
        CHECK(argand_editor_create(&allocator, BYTES("ABC"), NULL, &out) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!out && trace.live == 0);
    }
    trace = (AllocationTrace){0};
    ArgandEditor *editor = NULL;
    CHECK(argand_editor_create(&allocator, BYTES("ABC"), NULL, &editor) == ARGAND_RESULT_OK);
    select_range(editor, 2, 1);
    const ArgandByteView before = argand_text_bytes(argand_editor_text(editor));
    const ArgandClusterId id = identity(editor, 1);
    for (size_t site = 1; site <= 2; ++site) {
        trace.fail = trace.calls + site;
        CHECK(argand_editor_replace_selection(editor, BYTES(ACCENT)) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(argand_text_bytes(argand_editor_text(editor)).data == before.data && identity(editor, 1) == id);
        equal(before, BYTES("ABC"));
        selection(editor, 2, 1);
        CHECK(trace.live == 4);
    }
    trace.fail = 0;
    CHECK(argand_editor_replace_selection(editor, BYTES(ACCENT)) == ARGAND_RESULT_OK);
    equal(argand_text_bytes(argand_editor_text(editor)), BYTES("A" ACCENT "C"));
    argand_editor_destroy(editor);
    CHECK(trace.live == 0);

    editor = create((ArgandByteView){0}, NULL);
    CHECK(argand_editor_delete(editor, true) == ARGAND_RESULT_OK);
    CHECK(argand_editor_delete(editor, false) == ARGAND_RESULT_OK);
    selection(editor, 0, 0);
    ArgandTextLayout *empty = layout(editor, 10);
    ArgandCellPoint cell;
    CHECK(argand_editor_select_at(editor, empty, (ArgandCellPoint){0,0}, false) == ARGAND_RESULT_OK);
    CHECK(argand_editor_caret_position(editor, empty, &cell) == ARGAND_RESULT_OK && !cell.x && !cell.y);
    argand_text_layout_destroy(empty);
    char *long_text = malloc(32768);
    CHECK(long_text);
    memset(long_text, 'x', 32768);
    CHECK(argand_editor_replace_selection(editor, (ArgandByteView){long_text,32768}) == ARGAND_RESULT_OK);
    free(long_text);
    selection(editor, 32768, 32768);
    CHECK(argand_editor_move(editor, ARGAND_TEXT_MOVE_LINE_START, true) == ARGAND_RESULT_OK);
    selection(editor, 32768, 0);
    CHECK(argand_editor_selected_text(editor).count == 32768);
    CHECK(argand_editor_delete(editor, true) == ARGAND_RESULT_OK);
    selection(editor, 0, 0);
    CHECK(argand_text_cluster_count(argand_editor_text(editor)) == 0);
    argand_editor_destroy(editor);
    puts("PASS allocation rollback and retry, empty and 32,768-byte documents");
}

int main(void)
{
    selection_replacement_and_aliasing();
    resegmentation_relocates_the_caret();
    line_navigation_and_policy();
    clamped_motion_keeps_active_affinity();
    bidi_hit_paste_and_resize();
    allocation_failure_and_long_document();
    return EXIT_SUCCESS;
}
