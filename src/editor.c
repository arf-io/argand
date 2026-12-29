#include <argand/editor.h>

#include "allocator.h"
#include "editor_internal.h"
#include "text_internal.h"

#include <string.h>

typedef struct ArgandEditorEdit {
    size_t offset, removed, inserted;
    ArgandEditorSelection before, after;
} ArgandEditorEdit;
typedef ArgandEditorEdit *ArgandEditorEditPointer;

typedef struct ArgandEditJournal {
    ArgandEditorEdit **entries;
    size_t limit, first, count, cursor;
} ArgandEditJournal;

typedef struct ArgandEditorHistoryEntry {
    struct ArgandEditorHistoryEntry *older, *newer;
    size_t count;
} ArgandEditorHistoryEntry;

typedef struct ArgandEditorHistory {
    ArgandEditorHistoryEntry *newest, *oldest, *current;
    size_t limit, count;
    ArgandByteView draft;
    ArgandEditorSelection draft_selection;
} ArgandEditorHistory;

struct ArgandEditor {
    ArgandAllocator allocator;
    ArgandText *text;
    ArgandEditorOptions options;
    bool is_private;
    ArgandEditorSelection selection;
    uint64_t change_serial;
    ArgandEditJournal journal;
    ArgandEditorHistory history;
};

ARGAND_DECLARE_ALIGNMENT(ArgandEditor);
ARGAND_DECLARE_ALIGNMENT(ArgandEditorEdit);
ARGAND_DECLARE_ALIGNMENT(ArgandEditorEditPointer);
ARGAND_DECLARE_ALIGNMENT(ArgandEditorHistoryEntry);

static size_t journal_slot(const ArgandEditJournal *journal, size_t index)
{
    const size_t first_run = journal->limit - journal->first;
    return index < first_run ? journal->first + index : index - first_run;
}

static void release_edit(ArgandEditor *editor, ArgandEditorEdit *edit)
{
    argand_release(&editor->allocator, edit, sizeof(*edit) + edit->removed + edit->inserted,
                   ARGAND_ALIGNMENT(ArgandEditorEdit));
}

static void finish_history_browse(ArgandEditor *editor)
{
    ArgandEditorHistory *history = &editor->history;
    argand_release(&editor->allocator, (void *)history->draft.data, history->draft.count, 1);
    history->draft = (ArgandByteView){0};
    history->current = NULL;
}

static void discard_oldest_history(ArgandEditor *editor)
{
    ArgandEditorHistory *history = &editor->history;
    ArgandEditorHistoryEntry *entry = history->oldest;
    history->oldest = entry->newer;
    if (history->oldest) history->oldest->older = NULL;
    else history->newest = NULL;
    --history->count;
    argand_release(&editor->allocator, entry, sizeof(*entry) + entry->count, ARGAND_ALIGNMENT(ArgandEditorHistoryEntry));
}

static ArgandResult validate_lines(ArgandEditorLineMode mode, ArgandByteView bytes)
{
    if (mode == ARGAND_EDITOR_MULTILINE) return ARGAND_RESULT_OK;
    for (size_t offset = 0; offset < bytes.count;) {
        uint32_t scalar;
        const ArgandResult result = argand_utf8_decode(bytes, &offset, &scalar);
        if (result != ARGAND_RESULT_OK) return result;
        if (argand_text_hard_break(scalar)) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_create(const ArgandAllocator *provided, ArgandByteView initial,
                                  const ArgandEditorOptions *options, ArgandEditor **out)
{
    ArgandAllocator allocator;
    if (!out || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEditorOptions selected = options ? *options : (ArgandEditorOptions){0};
    if (selected.lines != ARGAND_EDITOR_MULTILINE && selected.lines != ARGAND_EDITOR_SINGLE_LINE)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = validate_lines(selected.lines, initial);
    if (result != ARGAND_RESULT_OK) return result;

    ArgandText *text;
    result = argand_text_create(provided, initial, &text);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandEditor *editor = argand_allocate(&allocator, sizeof(*editor), ARGAND_ALIGNMENT(ArgandEditor));
    if (!editor) {
        argand_text_destroy(text);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *editor = (ArgandEditor){.allocator = allocator, .text = text, .options = selected};
    *out = editor;
    return ARGAND_RESULT_OK;
}

void argand_editor_destroy(ArgandEditor *editor)
{
    if (!editor) return;
    const ArgandAllocator allocator = editor->allocator;
    (void)argand_editor_set_undo_limit(editor, 0);
    (void)argand_editor_set_history_limit(editor, 0);
    argand_text_destroy(editor->text);
    argand_release(&allocator, editor, sizeof(*editor), ARGAND_ALIGNMENT(ArgandEditor));
}

const ArgandText *argand_editor_text(const ArgandEditor *editor)
{
    return editor ? editor->text : NULL;
}

bool argand_editor_is_read_only(const ArgandEditor *editor)
{
    return editor->options.read_only;
}

bool argand_editor_is_single_line(const ArgandEditor *editor) { return editor->options.lines == ARGAND_EDITOR_SINGLE_LINE; }

ArgandResult argand_editor_set_private(ArgandEditor *editor, bool is_private)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    editor->is_private = is_private;
    return ARGAND_RESULT_OK;
}

bool argand_editor_private(const ArgandEditor *editor) { return editor && editor->is_private; }

uint64_t argand_editor_change_serial(const ArgandEditor *editor)
{
    return editor->change_serial;
}

ArgandEditorSelection argand_editor_selection(const ArgandEditor *editor)
{
    return editor ? editor->selection : (ArgandEditorSelection){0};
}

static ArgandByteSpan selected_span(ArgandEditorSelection selection)
{
    const size_t anchor = selection.anchor.offset, active = selection.active.offset;
    return anchor <= active ? (ArgandByteSpan){anchor, active} : (ArgandByteSpan){active, anchor};
}

ArgandByteView argand_editor_selected_text(const ArgandEditor *editor)
{
    if (!editor) return (ArgandByteView){0};
    const ArgandByteSpan span = selected_span(editor->selection);
    if (span.begin == span.end) return (ArgandByteView){0};
    return (ArgandByteView){argand_text_bytes(editor->text).data + span.begin, span.end - span.begin};
}

/* The final boundary is represented by the cluster count. */
static size_t boundary_at_or_after(const ArgandText *text, size_t offset)
{
    size_t first = 0, end = argand_text_cluster_count(text);
    while (first < end) {
        const size_t middle = first + (end - first) / 2;
        ArgandTextCluster cluster;
        (void)argand_text_cluster(text, middle, &cluster);
        if (cluster.source.begin < offset) first = middle + 1;
        else end = middle;
    }
    return first;
}

static size_t boundary_offset(const ArgandText *text, size_t index)
{
    ArgandTextCluster cluster;
    return argand_text_cluster(text, index, &cluster) == ARGAND_RESULT_OK ?
        cluster.source.begin : argand_text_bytes(text).count;
}

static ArgandResult validate_caret(const ArgandText *text, ArgandCaret caret)
{
    if (caret.affinity != ARGAND_CARET_LEADING && caret.affinity != ARGAND_CARET_TRAILING)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (caret.offset > argand_text_bytes(text).count) return ARGAND_RESULT_OUT_OF_RANGE;
    return boundary_offset(text, boundary_at_or_after(text, caret.offset)) == caret.offset ?
        ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_editor_set_selection(ArgandEditor *editor, ArgandEditorSelection selection)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = validate_caret(editor->text, selection.anchor);
    if (result == ARGAND_RESULT_OK) result = validate_caret(editor->text, selection.active);
    if (result == ARGAND_RESULT_OK) editor->selection = selection;
    return result;
}

static void place_caret(ArgandEditor *editor, ArgandCaret caret, bool extend)
{
    if (!extend) editor->selection.anchor = caret;
    editor->selection.active = caret;
}

static bool line_break_at(const ArgandText *text, size_t index)
{
    size_t offset = boundary_offset(text, index);
    uint32_t scalar;
    return argand_utf8_decode(argand_text_bytes(text), &offset, &scalar) == ARGAND_RESULT_OK &&
           argand_text_hard_break(scalar);
}

/* What a cluster is for a move by words: 0 a blank or a break, 1 a letter of a word, 2 any other sign. */
static int word_kind(const ArgandText *text, size_t index)
{
    size_t offset = boundary_offset(text, index);
    uint32_t scalar;
    if (argand_utf8_decode(argand_text_bytes(text), &offset, &scalar) != ARGAND_RESULT_OK) return 0;
    if (scalar == ' ' || scalar == '\t' || scalar == 0xa0 || scalar == 0x3000 || argand_text_hard_break(scalar)) return 0;
    return scalar >= 0x80 || scalar == '_' || (scalar >= '0' && scalar <= '9') || ((scalar | 32u) >= 'a' && (scalar | 32u) <= 'z') ? 1 : 2;
}

/* The boundary a move by a word reaches from one. */
static size_t word_boundary(const ArgandText *text, size_t index, bool backward)
{
    const size_t count = argand_text_cluster_count(text);
    if (backward) {
        while (index > 0 && !word_kind(text, index - 1)) --index;
        const int kind = index > 0 ? word_kind(text, index - 1) : 0;
        while (index > 0 && word_kind(text, index - 1) == kind) --index;
        return index;
    }
    const int kind = index < count ? word_kind(text, index) : 0;
    while (kind && index < count && word_kind(text, index) == kind) ++index;
    while (index < count && !word_kind(text, index)) ++index;
    return index;
}

ArgandResult argand_editor_move(ArgandEditor *editor, ArgandTextMove move, bool extend)
{
    const bool by_word = move == ARGAND_TEXT_MOVE_WORD_NEXT || move == ARGAND_TEXT_MOVE_WORD_PREVIOUS;
    if (!editor || move < ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER || (move > ARGAND_TEXT_MOVE_DOCUMENT_END && !by_word))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEditorSelection selection = editor->selection;
    const bool previous = move == ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER;
    const bool next = move == ARGAND_TEXT_MOVE_NEXT_CLUSTER;
    if (!extend && (previous || next) && selection.anchor.offset != selection.active.offset) {
        const bool active_is_earlier = selection.active.offset < selection.anchor.offset;
        place_caret(editor, previous == active_is_earlier ? selection.active : selection.anchor, false);
        return ARGAND_RESULT_OK;
    }

    const ArgandText *text = editor->text;
    const size_t count = argand_text_cluster_count(text);
    const size_t current = boundary_at_or_after(text, selection.active.offset);
    size_t index = current;
    switch (move) {
        case ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER:
            if (index > 0) --index;
            break;
        case ARGAND_TEXT_MOVE_NEXT_CLUSTER:
            if (index < count) ++index;
            break;
        case ARGAND_TEXT_MOVE_LINE_START:
            while (index > 0 && !line_break_at(text, index - 1)) --index;
            break;
        case ARGAND_TEXT_MOVE_LINE_END:
            while (index < count && !line_break_at(text, index)) ++index;
            break;
        case ARGAND_TEXT_MOVE_DOCUMENT_START: index = 0; break;
        case ARGAND_TEXT_MOVE_DOCUMENT_END: index = count; break;
        case ARGAND_TEXT_MOVE_WORD_PREVIOUS: index = word_boundary(text, index, true); break;
        case ARGAND_TEXT_MOVE_WORD_NEXT: index = word_boundary(text, index, false); break;
        default: return ARGAND_RESULT_INVALID_ARGUMENT;   /* refused above: a modal editor's own moves */
    }
    const bool leading = previous || move == ARGAND_TEXT_MOVE_LINE_START || move == ARGAND_TEXT_MOVE_DOCUMENT_START ||
                         move == ARGAND_TEXT_MOVE_WORD_PREVIOUS;
    const ArgandCaret caret = (previous || next) && index == current ? selection.active :
        (ArgandCaret){.offset = boundary_offset(text, index), .affinity = leading ? ARGAND_CARET_LEADING : ARGAND_CARET_TRAILING};
    place_caret(editor, caret, extend);
    return ARGAND_RESULT_OK;
}

static ArgandResult check_layout(const ArgandEditor *editor, const ArgandTextLayout *layout)
{
    if (!editor || !layout) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView document = argand_text_bytes(editor->text), source = argand_text_layout_source(layout);
    if (document.count != source.count ||
        (document.count && memcmp(document.data, source.data, document.count) != 0))
        return ARGAND_RESULT_STALE_REFERENCE;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_select_at(ArgandEditor *editor, const ArgandTextLayout *layout, ArgandCellPoint cell,
                            bool extend)
{
    ArgandResult result = check_layout(editor, layout);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandCaret caret;
    result = argand_text_layout_hit(layout, cell, &caret);
    if (result == ARGAND_RESULT_OK) result = validate_caret(editor->text, caret);
    if (result == ARGAND_RESULT_OK) place_caret(editor, caret, extend);
    return result;
}

ArgandResult argand_editor_caret_position(const ArgandEditor *editor, const ArgandTextLayout *layout,
                                 ArgandCellPoint *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = check_layout(editor, layout);
    if (result != ARGAND_RESULT_OK) return result;
    return argand_text_layout_caret_position(layout, editor->selection.active, out);
}

ArgandResult argand_editor_set_undo_limit(ArgandEditor *editor, size_t limit)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandEditJournal *journal = &editor->journal;
    if (journal->limit == limit) return ARGAND_RESULT_OK;
    if (limit > SIZE_MAX / sizeof(*journal->entries)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandEditorEdit **entries = NULL;
    if (limit) {
        entries = argand_allocate(&editor->allocator, limit * sizeof(*entries), ARGAND_ALIGNMENT(ArgandEditorEditPointer));
        if (!entries) return ARGAND_RESULT_ALLOCATION_FAILED;
    }

    const size_t undo = journal->cursor < limit ? journal->cursor : limit;
    const size_t available_redo = journal->count - journal->cursor;
    const size_t redo = available_redo < limit - undo ? available_redo : limit - undo;
    const size_t begin = journal->cursor - undo, end = journal->cursor + redo;
    for (size_t i = 0; i < journal->count; ++i) {
        ArgandEditorEdit *edit = journal->entries[journal_slot(journal, i)];
        if (i >= begin && i < end) entries[i - begin] = edit;
        else release_edit(editor, edit);
    }
    argand_release(&editor->allocator, journal->entries, journal->limit * sizeof(*entries),
                   ARGAND_ALIGNMENT(ArgandEditorEditPointer));
    *journal = (ArgandEditJournal){.entries = entries, .limit = limit, .count = undo + redo, .cursor = undo};
    return ARGAND_RESULT_OK;
}

ArgandEditorUndoState argand_editor_undo_state(const ArgandEditor *editor)
{
    if (!editor) return (ArgandEditorUndoState){0};
    const ArgandEditJournal *journal = &editor->journal;
    return (ArgandEditorUndoState){.undo_count = journal->cursor, .redo_count = journal->count - journal->cursor};
}

static void journal_append(ArgandEditor *editor, ArgandEditorEdit *edit)
{
    ArgandEditJournal *journal = &editor->journal;
    while (journal->count > journal->cursor)
        release_edit(editor, journal->entries[journal_slot(journal, --journal->count)]);
    if (journal->count == journal->limit) {
        release_edit(editor, journal->entries[journal->first]);
        journal->first = (journal->first + 1) % journal->limit;
        --journal->count;
    }
    journal->entries[journal_slot(journal, journal->count)] = edit;
    ++journal->count;
    journal->cursor = journal->count;
}

static ArgandResult replace_range(ArgandEditor *editor, ArgandByteSpan span, ArgandByteView bytes,
                               const ArgandEditorSelection *selection, bool *changed)
{
    const ArgandByteView document = argand_text_bytes(editor->text);
    const size_t removed = span.end - span.begin, retained = document.count - removed;
    if (bytes.count > SIZE_MAX - retained) return ARGAND_RESULT_OUT_OF_RANGE;
    if (bytes.count && !bytes.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = validate_lines(editor->options.lines, bytes);
    if (result != ARGAND_RESULT_OK) return result;

    const bool replaces_bytes = removed != bytes.count ||
        (removed && memcmp(document.data + span.begin, bytes.data, removed) != 0);
    ArgandEditorEdit *edit = NULL;
    if (replaces_bytes && editor->journal.limit) {
        if (editor->options.lines == ARGAND_EDITOR_MULTILINE) {
            result = argand_utf8_validate(bytes, NULL);
            if (result != ARGAND_RESULT_OK) return result;
        }
        if (removed > SIZE_MAX - sizeof(*edit) || bytes.count > SIZE_MAX - sizeof(*edit) - removed)
            return ARGAND_RESULT_OUT_OF_RANGE;
        edit = argand_allocate(&editor->allocator, sizeof(*edit) + removed + bytes.count, ARGAND_ALIGNMENT(ArgandEditorEdit));
        if (!edit) return ARGAND_RESULT_ALLOCATION_FAILED;
        *edit = (ArgandEditorEdit){.offset = span.begin, .removed = removed, .inserted = bytes.count,
                                   .before = editor->selection};
        char *saved = (char *)(edit + 1);
        if (removed) memcpy(saved, document.data + span.begin, removed);
        if (bytes.count) memcpy(saved + removed, bytes.data, bytes.count);
    }
    if (replaces_bytes) {
        result = argand_text_replace(editor->text, span, bytes);
        if (result != ARGAND_RESULT_OK) {
            if (edit) release_edit(editor, edit);
            return result;
        }
        ++editor->change_serial;
    }
    if (selection) {
        editor->selection = *selection;
        /* A caret given for the edited text snaps to the boundary at or after it. */
        ArgandCaret *ends[2] = {&editor->selection.anchor,&editor->selection.active};
        for (int i = 0; i < 2; ++i)
            if (validate_caret(editor->text,*ends[i]) != ARGAND_RESULT_OK) {
                const size_t offset = boundary_offset(editor->text,boundary_at_or_after(editor->text,ends[i]->offset));
                *ends[i] = (ArgandCaret){.offset=offset,.affinity=offset ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING};
            }
    }
    else if (removed || bytes.count) {
        const size_t after = span.begin + bytes.count;
        const size_t offset = boundary_offset(editor->text, boundary_at_or_after(editor->text, after));
        place_caret(editor, (ArgandCaret){.offset = offset, .affinity = offset ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING}, false);
    }
    if (edit) {
        edit->after = editor->selection;
        journal_append(editor, edit);
    }
    if (changed) *changed = replaces_bytes;
    return ARGAND_RESULT_OK;
}

static ArgandResult edit_document(ArgandEditor *editor, ArgandByteSpan span, ArgandByteView bytes)
{
    bool changed;
    const ArgandResult result = replace_range(editor, span, bytes, NULL, &changed);
    if (result == ARGAND_RESULT_OK && changed) finish_history_browse(editor);
    return result;
}

ArgandResult argand_editor_replace_selection(ArgandEditor *editor, ArgandByteView replacement)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (editor->options.read_only) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    return edit_document(editor, selected_span(editor->selection), replacement);
}

ArgandResult argand_editor_replace(ArgandEditor *editor, ArgandByteSpan range, ArgandByteView replacement, ArgandEditorSelection after)
{
    if (!editor || range.begin > range.end) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (editor->options.read_only) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const ArgandByteView document = argand_text_bytes(editor->text);
    if (range.end > document.count) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result = validate_caret(editor->text,(ArgandCaret){.offset=range.begin,.affinity=ARGAND_CARET_LEADING});
    if (result == ARGAND_RESULT_OK) result = validate_caret(editor->text,(ArgandCaret){.offset=range.end,.affinity=ARGAND_CARET_LEADING});
    if (result != ARGAND_RESULT_OK) return result;
    const size_t limit = document.count - (range.end - range.begin) + replacement.count;
    if (after.anchor.offset > limit || after.active.offset > limit) return ARGAND_RESULT_OUT_OF_RANGE;
    bool changed;
    result = replace_range(editor,range,replacement,&after,&changed);
    if (result == ARGAND_RESULT_OK && changed) finish_history_browse(editor);
    return result;
}

ArgandResult argand_editor_delete(ArgandEditor *editor, bool backward)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (editor->options.read_only) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandByteSpan span = selected_span(editor->selection);
    if (span.begin == span.end) {
        const size_t index = boundary_at_or_after(editor->text, span.begin);
        if (backward && index > 0) span.begin = boundary_offset(editor->text, index - 1);
        if (!backward && index < argand_text_cluster_count(editor->text))
            span.end = boundary_offset(editor->text, index + 1);
    }
    return edit_document(editor, span, (ArgandByteView){0});
}

ArgandResult argand_editor_delete_word(ArgandEditor *editor, bool backward)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (editor->options.read_only) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandByteSpan span = selected_span(editor->selection);
    if (span.begin == span.end) {
        const size_t index = boundary_at_or_after(editor->text, span.begin);
        const size_t other = boundary_offset(editor->text, word_boundary(editor->text, index, backward));
        if (backward) span.begin = other;
        else span.end = other;
    }
    return edit_document(editor, span, (ArgandByteView){0});
}

ArgandResult argand_editor_select_word(ArgandEditor *editor)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandText *text = editor->text;
    const size_t count = argand_text_cluster_count(text);
    /* The cluster the caret stands before; at the end of a line the one before it. An empty line has no word. */
    size_t first = boundary_at_or_after(text, editor->selection.active.offset);
    if ((first == count || line_break_at(text, first)) && first > 0 && !line_break_at(text, first - 1)) --first;
    if (first == count || line_break_at(text, first)) return ARGAND_RESULT_OK;
    size_t end = first + 1;
    const int kind = word_kind(text, first);
    while (first > 0 && word_kind(text, first - 1) == kind && !line_break_at(text, first - 1)) --first;
    while (end < count && word_kind(text, end) == kind && !line_break_at(text, end)) ++end;
    editor->selection = (ArgandEditorSelection){.anchor = {.offset = boundary_offset(text, first), .affinity = ARGAND_CARET_LEADING},
                                                .active = {.offset = boundary_offset(text, end), .affinity = ARGAND_CARET_TRAILING}};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_select_line(ArgandEditor *editor)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandText *text = editor->text;
    const size_t count = argand_text_cluster_count(text);
    size_t first = boundary_at_or_after(text, editor->selection.active.offset), end = first;
    while (first > 0 && !line_break_at(text, first - 1)) --first;
    while (end < count && !line_break_at(text, end)) ++end;
    editor->selection = (ArgandEditorSelection){.anchor = {.offset = boundary_offset(text, first), .affinity = ARGAND_CARET_LEADING},
                                                .active = {.offset = boundary_offset(text, end), .affinity = ARGAND_CARET_TRAILING}};
    return ARGAND_RESULT_OK;
}

static ArgandResult replay_edit(ArgandEditor *editor, bool undo, bool *changed)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (editor->options.read_only) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandEditJournal *journal = &editor->journal;
    if (undo ? journal->cursor == 0 : journal->cursor == journal->count) {
        if (changed) *changed = false;
        return ARGAND_RESULT_OK;
    }

    const size_t index = undo ? journal->cursor - 1 : journal->cursor;
    const ArgandEditorEdit *edit = journal->entries[journal_slot(journal, index)];
    const ArgandByteSpan span = {edit->offset, edit->offset + (undo ? edit->inserted : edit->removed)};
    const char *saved = (const char *)(edit + 1);
    const ArgandByteView bytes = undo ? (ArgandByteView){saved, edit->removed} :
        (ArgandByteView){saved + edit->removed, edit->inserted};
    /* An inverse range can touch the interior of a resegmented grapheme. */
    const ArgandResult result = argand_text_replace(editor->text, span, bytes);
    if (result != ARGAND_RESULT_OK) return result;
    ++editor->change_serial;
    editor->selection = undo ? edit->before : edit->after;
    journal->cursor = undo ? index : index + 1;
    finish_history_browse(editor);
    if (changed) *changed = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_undo(ArgandEditor *editor, bool *changed)
{
    return replay_edit(editor, true, changed);
}

ArgandResult argand_editor_redo(ArgandEditor *editor, bool *changed)
{
    return replay_edit(editor, false, changed);
}

ArgandResult argand_editor_set_history_limit(ArgandEditor *editor, size_t limit)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandEditorHistory *history = &editor->history;
    if (history->limit == limit) return ARGAND_RESULT_OK;
    finish_history_browse(editor);
    history->limit = limit;
    while (history->count > limit) discard_oldest_history(editor);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_history_add(ArgandEditor *editor, ArgandByteView bytes)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandEditorHistory *history = &editor->history;
    if (!history->limit) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandEditorHistoryEntry *entry;
    if (bytes.count > SIZE_MAX - sizeof(*entry)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult result = editor->options.lines == ARGAND_EDITOR_SINGLE_LINE ?
        validate_lines(editor->options.lines, bytes) : argand_utf8_validate(bytes, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    entry = argand_allocate(&editor->allocator, sizeof(*entry) + bytes.count, ARGAND_ALIGNMENT(ArgandEditorHistoryEntry));
    if (!entry) return ARGAND_RESULT_ALLOCATION_FAILED;
    *entry = (ArgandEditorHistoryEntry){.count = bytes.count};
    if (bytes.count) memcpy(entry + 1, bytes.data, bytes.count);

    finish_history_browse(editor);
    if (history->count == history->limit) discard_oldest_history(editor);
    entry->older = history->newest;
    if (history->newest) history->newest->newer = entry;
    else history->oldest = entry;
    history->newest = entry;
    ++history->count;
    return ARGAND_RESULT_OK;
}

size_t argand_editor_history_count(const ArgandEditor *editor)
{
    return editor ? editor->history.count : 0;
}

static ArgandByteView history_bytes(const ArgandEditorHistoryEntry *entry)
{
    return (ArgandByteView){entry->count ? (const char *)(entry + 1) : NULL, entry->count};
}

ArgandResult argand_editor_history_entry(const ArgandEditor *editor, size_t index, ArgandByteView *out)
{
    if (!editor || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= editor->history.count) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandEditorHistoryEntry *entry = editor->history.newest;
    for (size_t i = 0; i < index; ++i) entry = entry->older;
    *out = history_bytes(entry);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_history_step(ArgandEditor *editor, bool older, bool *changed)
{
    if (!editor) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (editor->options.read_only) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandEditorHistory *history = &editor->history;
    const ArgandEditorHistoryEntry *current = history->current;
    ArgandEditorHistoryEntry *target = older ? history->newest : NULL;
    if (current) target = older ? current->older : current->newer;
    if (!target && (older || !current)) {
        if (changed) *changed = false;
        return ARGAND_RESULT_OK;
    }

    const ArgandByteView document = argand_text_bytes(editor->text);
    const ArgandEditorSelection before = editor->selection;
    char *draft = NULL;
    if (!current && document.count) {
        draft = argand_allocate(&editor->allocator, document.count, 1);
        if (!draft) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(draft, document.data, document.count);
    }
    const ArgandByteView bytes = target ? history_bytes(target) : history->draft;
    const ArgandCaret end = {.offset = bytes.count, .affinity = bytes.count ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING};
    const ArgandEditorSelection selection = target ? (ArgandEditorSelection){.anchor = end, .active = end} : history->draft_selection;
    const ArgandResult result = replace_range(editor, (ArgandByteSpan){0, document.count}, bytes, &selection, NULL);
    if (result != ARGAND_RESULT_OK) {
        argand_release(&editor->allocator, draft, document.count, 1);
        return result;
    }
    if (!current) {
        history->draft = (ArgandByteView){draft, document.count};
        history->draft_selection = before;
    }
    history->current = target;
    if (!target) finish_history_browse(editor);
    if (changed) *changed = true;
    return ARGAND_RESULT_OK;
}
