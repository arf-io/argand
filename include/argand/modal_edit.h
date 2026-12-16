#ifndef ARGAND_MODAL_EDIT_H
#define ARGAND_MODAL_EDIT_H

#include <argand/prompt.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Modal editing over an ArgandEditor. Each mode is data: a key map, whether
 * plain text inserts, builds counts or edits a command line, a label and
 * an optional caret style. A binding runs one action and may then enter
 * another mode. Counts multiply, operators wait for a motion, a register
 * prefix names where the next deletion or yank goes, and the last deletion
 * can be repeated. Positions are Unicode scalars of the document; every
 * edit lands on grapheme boundaries. */
typedef struct ArgandModalEditor ArgandModalEditor;

typedef enum ArgandModalAction {
    ARGAND_MODAL_UNBOUND,
    ARGAND_MODAL_MOVE,          /* value: ArgandModalMotion. */
    ARGAND_MODAL_OPERATOR,      /* value: ArgandModalOperator; waits for a motion. */
    ARGAND_MODAL_COMMAND,       /* value: ArgandModalCommand. */
    ARGAND_MODAL_REGISTER,      /* The next key names a register. */
    ARGAND_MODAL_COMMAND_LINE,  /* Enter the binding's mode with the key's scalar typed. */
    ARGAND_MODAL_ENTER          /* Only change mode. */
} ArgandModalAction;

/* Motions. Character steps cross line ends. Rows are resolved by the view
 * that lays the document out (see ArgandModalView). Line start, first
 * non-blank, last character and end are on the caret's hard line. Word
 * motions classify scalars as blank, word or punctuation; big words join
 * the last two. An empty line is a word. */
typedef enum ArgandModalMotion {
    ARGAND_MODAL_CHAR_PREVIOUS, ARGAND_MODAL_CHAR_NEXT, ARGAND_MODAL_ROW_UP, ARGAND_MODAL_ROW_DOWN,
    ARGAND_MODAL_DOCUMENT_START, ARGAND_MODAL_DOCUMENT_END, ARGAND_MODAL_LINE_START, ARGAND_MODAL_LINE_FIRST,
    ARGAND_MODAL_LINE_LAST, ARGAND_MODAL_LINE_END, ARGAND_MODAL_WORD_NEXT, ARGAND_MODAL_WORD_PREVIOUS, ARGAND_MODAL_WORD_END
} ArgandModalMotion;
/* An operator's range runs from the caret to its motion; word ends and the
 * last character are inclusive. Its own key again, or a row motion, makes
 * it linewise over whole lines. Change over a word from inside one stops
 * at the word's end. */
typedef enum ArgandModalOperator { ARGAND_MODAL_DELETE, ARGAND_MODAL_CHANGE, ARGAND_MODAL_YANK } ArgandModalOperator;
typedef enum ArgandModalCommand {
    ARGAND_MODAL_INSERT_NEWLINE,
    ARGAND_MODAL_DELETE_BACKWARD,  /* The selection, or the scalar before the caret. */
    ARGAND_MODAL_DELETE_FORWARD,   /* The selection, or the scalar at the caret. */
    ARGAND_MODAL_DELETE_UNDER,     /* Count scalars from the caret, never joining lines, into a register. */
    ARGAND_MODAL_DELETE_BEFORE,    /* Count scalars before the caret, likewise. */
    ARGAND_MODAL_DELETE_TO_LINE_END,
    ARGAND_MODAL_PUT_AFTER, ARGAND_MODAL_PUT_BEFORE,   /* Linewise registers put whole lines. */
    ARGAND_MODAL_OPEN_BELOW, ARGAND_MODAL_OPEN_ABOVE,  /* A new line below or above the caret's line. */
    ARGAND_MODAL_STEP_RIGHT,      /* One scalar right unless at the end (append). */
    ARGAND_MODAL_UNDO, ARGAND_MODAL_REDO,
    ARGAND_MODAL_REPEAT,          /* The last counted deletion again. */
    ARGAND_MODAL_ESCAPE,          /* Collapse a selection; otherwise enter the binding's mode. */
    ARGAND_MODAL_SEARCH_NEXT,     /* The next occurrence of the last search, wrapping. */
    ARGAND_MODAL_SELECT_ALL
} ArgandModalCommand;

/* Modes are numbered from zero; next_mode is that number plus one, zero
 * staying in the current mode. extend selects with the motion; collapse
 * drops a selection to its near end first (as plain arrows do). */
typedef struct ArgandModalBinding {
    ArgandKeyChord chord;           /* A printable key uses its scalar. */
    ArgandModalAction action;
    uint32_t value;
    bool big, extend, collapse;
    bool not_after_operator;        /* A motion an operator may not take. */
    uint32_t next_mode;
} ArgandModalBinding;

typedef struct ArgandModalMode {
    ArgandByteView label;
    const ArgandModalBinding *bindings;
    size_t count;
    bool inserts;         /* Unbound printable keys, text and paste insert. */
    bool counts;          /* Digits build a count; zero only continues one. */
    bool registers;       /* Pending counts, operators and registers apply. */
    bool command_line;    /* Text extends the command line; see argand_modal_editor_input. */
    uint32_t return_mode; /* One-based mode after a command line ends. */
    bool own_caret;
    ArgandCaretOptions caret;
} ArgandModalMode;

/* Registers are named by scalars: a lower-case letter writes its slot, the
 * upper-case letter appends to it, discard throws the text away and
 * unnamed is the default, which every write also fills. */
typedef struct ArgandModalOptions {
    const ArgandModalMode *modes;
    size_t mode_count;
    uint32_t initial_mode;
    uint32_t count_limit;            /* Zero selects 9999; a longer count is rejected. */
    uint32_t unnamed_register, discard_register;
    uint32_t search_prefix;          /* A command line starting with it searches on Enter. */
    int (*word_class)(void *user, uint32_t scalar);   /* NULL: blank 0, word 1 (alphanumeric, _, non-ASCII), else 2. */
    void *word_user;
    /* Runs a finished command line (without its prefix scalar trimmed) and
     * may set the message. */
    ArgandResult (*execute)(void *user, ArgandModalEditor *modal, ArgandByteView line);
    void *execute_user;
    ArgandByteView not_found;        /* Message when a search fails. */
} ArgandModalOptions;

/* How the view resolves row motions: from a caret byte offset, the offset
 * one visual row up (direction -1) or down (+1). The prompt supplies this
 * when it hosts a modal editor. */
typedef struct ArgandModalView {
    ArgandResult (*row)(void *user, size_t caret, int direction, size_t *out);
    void *user;
} ArgandModalView;

/* The editor is borrowed; mode tables and their bindings are copied. */
ArgandResult argand_modal_editor_create(const ArgandAllocator *allocator, ArgandEditor *editor, const ArgandModalOptions *options,
                         ArgandModalEditor **out);
void argand_modal_editor_destroy(ArgandModalEditor *modal);
/* Handle one key, text or paste event. Unbound keys and invalid commands
 * return UNSUPPORTED_CAPABILITY or OUT_OF_RANGE and change nothing; handled
 * is set when the event was consumed. A command line consumes text, removes
 * its last scalar on Backspace, ends on Escape and runs on Enter. */
ArgandResult argand_modal_editor_input(ArgandModalEditor *modal, const ArgandEvent *event, const ArgandModalView *view, bool *handled);
uint32_t argand_modal_editor_mode(const ArgandModalEditor *modal);
ArgandResult argand_modal_editor_set_mode(ArgandModalEditor *modal, uint32_t mode);
const ArgandModalMode *argand_modal_editor_mode_record(const ArgandModalEditor *modal, uint32_t mode);
ArgandByteView argand_modal_editor_command_line(const ArgandModalEditor *modal);
ArgandByteView argand_modal_editor_message(const ArgandModalEditor *modal);
ArgandResult argand_modal_editor_set_message(ArgandModalEditor *modal, ArgandByteView message);
/* A register's text and whether it holds whole lines. */
ArgandResult argand_modal_editor_register(const ArgandModalEditor *modal, uint32_t name, ArgandByteView *text, bool *linewise);
/* Pending state: a count being typed, a waiting operator, a named register. */
typedef struct ArgandModalPending { uint32_t count, register_name; bool operating, naming; } ArgandModalPending;
ArgandModalPending argand_modal_editor_pending(const ArgandModalEditor *modal);
/* Undo or redo steps: undo returns to the caret before each edit and redo
 * to the caret held when it was undone. Edits through the modal editor
 * record these carets; use this rather than argand_editor_undo for them. */
ArgandResult argand_modal_editor_history(ArgandModalEditor *modal, bool redo, uint32_t steps);
/* The result of the last argand_modal_editor_input, for hosts that consume input. */
ArgandResult argand_modal_editor_last_result(const ArgandModalEditor *modal);

#ifdef __cplusplus
}
#endif
#endif
