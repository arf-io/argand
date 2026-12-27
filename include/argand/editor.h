#ifndef ARGAND_EDITOR_H
#define ARGAND_EDITOR_H

#include <argand/event.h>
#include <argand/text_layout.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandEditor ArgandEditor;

typedef enum ArgandEditorLineMode { ARGAND_EDITOR_MULTILINE, ARGAND_EDITOR_SINGLE_LINE } ArgandEditorLineMode;
typedef struct ArgandEditorOptions { ArgandEditorLineMode lines; bool read_only; } ArgandEditorOptions;

typedef struct ArgandEditorSelection { ArgandCaret anchor, active; } ArgandEditorSelection;
/* Where a caret goes. An editor (argand_editor_move) takes PREVIOUS_CLUSTER
 * to DOCUMENT_END and the two moves by a word, WORD_NEXT and WORD_PREVIOUS; a
 * modal editor (modal_edit.h) takes them all. A cluster is one character as a
 * person sees it. LINE_FIRST is the line's first character that is not a
 * space, LINE_LAST its last character. For an editor a word is a run of
 * letters, digits and underscores (every character beyond ASCII counts as a
 * letter), or a run of other signs; WORD_NEXT goes to the beginning of the
 * next one and WORD_PREVIOUS to the beginning of this one or the one before. */
typedef enum ArgandTextMove {
    ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, ARGAND_TEXT_MOVE_NEXT_CLUSTER,
    ARGAND_TEXT_MOVE_LINE_START, ARGAND_TEXT_MOVE_LINE_END,
    ARGAND_TEXT_MOVE_DOCUMENT_START, ARGAND_TEXT_MOVE_DOCUMENT_END,
    ARGAND_TEXT_MOVE_ROW_UP, ARGAND_TEXT_MOVE_ROW_DOWN,
    ARGAND_TEXT_MOVE_LINE_FIRST, ARGAND_TEXT_MOVE_LINE_LAST,
    ARGAND_TEXT_MOVE_WORD_NEXT, ARGAND_TEXT_MOVE_WORD_PREVIOUS, ARGAND_TEXT_MOVE_WORD_END
} ArgandTextMove;

/* Copy strict UTF-8 into an editor with a collapsed selection at byte zero.
 * NULL options select an editable multiline document. An editor accepts
 * the same allocator as ArgandText. The caller serializes access. */
ArgandResult argand_editor_create(const ArgandAllocator *allocator, ArgandByteView initial,
                                  const ArgandEditorOptions *options, ArgandEditor **out);
void argand_editor_destroy(ArgandEditor *editor);

/* Borrow the read-only text object. Its byte and cluster borrows follow
 * the normal ArgandText lifetime. Use argand_text_layout_create for a snapshot. */
const ArgandText *argand_editor_text(const ArgandEditor *editor);
ArgandEditorSelection argand_editor_selection(const ArgandEditor *editor);
ArgandByteView argand_editor_selected_text(const ArgandEditor *editor);
/* A private document (a password, a key) can be selected, edited and pasted into, but the stock views never
 * copy or cut its text to the clipboard (clipboard.h). Documents start without it. */
ArgandResult argand_editor_set_private(ArgandEditor *editor, bool is_private);
bool argand_editor_private(const ArgandEditor *editor);

/* Endpoints use logical UTF-8 byte offsets at grapheme boundaries. Motion
 * operates in logical order. A hard line break is one cluster, including
 * CRLF. Extending keeps the anchor. A previous or next move clamped to
 * the active offset preserves its affinity. */
ArgandResult argand_editor_set_selection(ArgandEditor *editor, ArgandEditorSelection selection);
ArgandResult argand_editor_move(ArgandEditor *editor, ArgandTextMove move, bool extend);
/* Use the layout of the displayed frame. Its source must match the current
 * document bytes or the operation returns STALE_REFERENCE. */
ArgandResult argand_editor_select_at(ArgandEditor *editor, const ArgandTextLayout *layout, ArgandCellPoint cell,
                            bool extend);
ArgandResult argand_editor_caret_position(const ArgandEditor *editor, const ArgandTextLayout *layout,
                                 ArgandCellPoint *out);

/* Replace the selection with strict UTF-8, including paste. The replacement
 * may borrow from this editor. A single-line document rejects hard breaks.
 * Collapse to the first grapheme boundary at or after the inserted bytes. */
ArgandResult argand_editor_replace_selection(ArgandEditor *editor, ArgandByteView replacement);
/* Delete the selection, or one whole adjacent cluster when collapsed.
 * Pass true to delete backward. Read-only editors reject content edits. */
ArgandResult argand_editor_delete(ArgandEditor *editor, bool backward);
/* Delete the selection, or with none what argand_editor_move would pass with
 * WORD_PREVIOUS (backward) or WORD_NEXT. One step of undo brings it back. */
ArgandResult argand_editor_delete_word(ArgandEditor *editor, bool backward);
/* Select the word the caret is in or beside, as a double press does: the run
 * of one kind (a word, signs, or blanks) that begins at the active end or
 * holds it, and at the end of a line the one before it. And the line it is
 * in, without its break, as a triple press does. An empty line has no word,
 * and the selection stays as it is. */
ArgandResult argand_editor_select_word(ArgandEditor *editor);
ArgandResult argand_editor_select_line(ArgandEditor *editor);
/* Replace a byte range at grapheme boundaries and leave the given
 * selection, given in offsets of the edited document; an end inside a
 * cluster moves to the next boundary. Undo restores the selection held
 * before the call, redo this one. */
ArgandResult argand_editor_replace(ArgandEditor *editor, ArgandByteSpan range, ArgandByteView replacement, ArgandEditorSelection after);

typedef struct ArgandEditorUndoState { size_t undo_count, redo_count; } ArgandEditorUndoState;

/* Undo is disabled until a positive record limit is set. Zero clears the
 * journal. Limit changes and failed edits preserve the visible document. */
ArgandResult argand_editor_set_undo_limit(ArgandEditor *editor, size_t limit);
ArgandEditorUndoState argand_editor_undo_state(const ArgandEditor *editor);
/* Restore exact bytes and selection. The optional changed output is
 * false when there is no entry in that direction. */
ArgandResult argand_editor_undo(ArgandEditor *editor, bool *changed);
ArgandResult argand_editor_redo(ArgandEditor *editor, bool *changed);

/* Submitted history is separate from the undo journal. A zero limit
 * disables history. Add copies text, and entries are indexed newest first. */
ArgandResult argand_editor_set_history_limit(ArgandEditor *editor, size_t limit);
ArgandResult argand_editor_history_add(ArgandEditor *editor, ArgandByteView text);
size_t argand_editor_history_count(const ArgandEditor *editor);
ArgandResult argand_editor_history_entry(const ArgandEditor *editor, size_t index, ArgandByteView *out);
/* On first backward navigation save the draft and both carets. Moving
 * forward past the newest entry restores that exact draft. */
ArgandResult argand_editor_history_step(ArgandEditor *editor, bool older, bool *changed);

typedef struct ArgandEditorRegisters ArgandEditorRegisters;
typedef struct ArgandEditorRegisterValue { ArgandByteView text; bool occupied; } ArgandEditorRegisterValue;

/* Caller-owned optional bank of UTF-8 slots. The bank copies writes.
 * A read borrows bytes until that slot changes or the bank is destroyed.
 * Byte-identical writes preserve the borrow. */
ArgandResult argand_editor_registers_create(const ArgandAllocator *allocator, size_t slots, ArgandEditorRegisters **out);
void argand_editor_registers_destroy(ArgandEditorRegisters *registers);
ArgandResult argand_editor_register_read(const ArgandEditorRegisters *registers, size_t slot, ArgandEditorRegisterValue *out);
ArgandResult argand_editor_register_write(ArgandEditorRegisters *registers, size_t slot, ArgandByteView text);

typedef enum ArgandEditorAction {
    ARGAND_EDITOR_ACTION_MOVE, ARGAND_EDITOR_ACTION_DELETE_PREVIOUS, ARGAND_EDITOR_ACTION_DELETE_NEXT,
    ARGAND_EDITOR_ACTION_NEWLINE, ARGAND_EDITOR_ACTION_UNDO, ARGAND_EDITOR_ACTION_REDO,
    ARGAND_EDITOR_ACTION_HISTORY_OLDER, ARGAND_EDITOR_ACTION_HISTORY_NEWER,
    ARGAND_EDITOR_ACTION_REGISTER_COPY, ARGAND_EDITOR_ACTION_REGISTER_PASTE,
    ARGAND_EDITOR_ACTION_DELETE_WORD_PREVIOUS, ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT
} ArgandEditorAction;

typedef struct ArgandEditorBinding {
    ArgandKeyChord chord;
    ArgandEditorAction action;
    ArgandTextMove move;
    size_t slot;
    bool extend, repeat;
} ArgandEditorBinding;

typedef struct ArgandEditorKeyMap {
    const ArgandEditorBinding *bindings;
    size_t count;
    ArgandEditorRegisters *registers;
} ArgandEditorKeyMap;

/* A conventional key map, as data. Left and Right move by cluster, Home
 * and End reach the line ends and Control+Home and Control+End the document
 * ends; Control or Alt with Left and Right move by a word; Shift extends the
 * selection on each. Backspace and Delete remove, and with Control or Alt a
 * word. Enter and Shift+Enter break the line. Control+Z undoes, Control+Y and
 * Control+Shift+Z redo. Up and Down step the history. It has no registers.
 * The map is static and immutable: pass it, or copy its bindings and change
 * them. A NULL map still enables no key commands. */
const ArgandEditorKeyMap *argand_editor_stock_keys(void);

/* Handle normalized input after host shortcut reservation. TEXT and PASTE
 * insert their payload. KEY matches an exact caller binding on press and
 * on repeat when allowed. NULL map enables no key commands. */
ArgandResult argand_editor_input(ArgandEditor *editor, const ArgandEvent *event, const ArgandEditorKeyMap *map,
                          bool *handled);

#ifdef __cplusplus
}
#endif
#endif
