#ifndef ARGAND_FORM_H
#define ARGAND_FORM_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A form: fields with their rules, each error under its field, the first wrong one brought into view; on one page
 * or in steps.
 *
 * The fields are data, as a menu's items are, and the form draws and drives them itself. It is one focusable node
 * that keeps its own place among its fields, so it knows where its caret is and scrolls itself: put it where it has
 * room, not into a viewport.
 *
 * A text field is an editor (editor.h) on one line, or on several for ARGAND_FORM_LINES: whole characters however
 * wide, right to left, selection with Shift and by dragging, a double press for a word and a triple one for the line,
 * undo and redo, paste, and copying where the tree's dispatch allows it (clipboard.h). A secret is shown as dots and
 * is never copied or cut.
 *
 * Keys while it has the focus: Tab and Shift+Tab move between fields and leave the form at its ends. Up and Down do
 * the same where a field has no use for them. Enter moves on from a field of one line and sends the form from the
 * last field and from its button; in ARGAND_FORM_LINES it breaks the line. Left, Right and Space change a choice
 * or a toggle, and a letter goes to the next choice that begins with it. Escape asks to cancel. A press on a field
 * goes there, on its text puts the caret there, and the wheel scrolls a form that is taller than its room.
 *
 * A field is checked when it is left after a change, and all of them when the form is sent. What is wrong is said
 * under the field in the error colours. A form that is sent with something wrong is not sent: the first wrong field
 * gets the form's place and is scrolled into view, and a line above the buttons says how many fields need a look until
 * none does. Enter or a press on that line goes to the first of them, on whatever step it is.
 *
 * What a person needs to see is said with marks and letters as well as with colours, so it holds in sixteen colours
 * and in none. The label of the field that has the form's place is bold. "!" at the end of a field says that it is
 * wrong, a small tick that it was looked at and is right. The rest of a text field is underlined. The button that
 * sends is bold once every stock rule passes, and has an arrow at each side while it has the form's place. */

enum { ARGAND_INTENT_FORM = 0x4e550008 };
/* No field: the place of a form whose button has it, and "nothing is wrong". */
#define ARGAND_FORM_NONE UINT32_MAX

typedef enum ArgandFormKind {
    ARGAND_FORM_TEXT,      /* One line. */
    ARGAND_FORM_SECRET,    /* One line shown as dots. Its text is never copied or cut. */
    ARGAND_FORM_LINES,     /* Several rows. */
    ARGAND_FORM_NUMBER,    /* One line that must read as a number: digits, a sign, one point, an exponent. */
    ARGAND_FORM_CHOICE,    /* One of `choices`. */
    ARGAND_FORM_TOGGLE     /* Yes or no. */
} ArgandFormKind;

/* A rule of the program's own for one field, asked after the stock rules pass. `value` is the field's text, for a
 * choice its chosen entry and for a toggle "true" or "false". Leave *message empty when the value passes; a message
 * is copied before the callback is called again. Anything but OK is the result of the call that asked. */
typedef ArgandResult (*ArgandFormCheck)(void *user, uint32_t field, ArgandByteView value, ArgandByteView *message);

typedef struct ArgandFormField {
    ArgandByteView name;        /* What the program calls it. Not shown. One to 64 bytes, no two fields alike. */
    ArgandByteView label;       /* Shown beside the field, or above it where the form is narrow. */
    ArgandByteView hint;        /* Shown faded in an empty text field. */
    ArgandFormKind kind;
    ArgandByteView text;        /* What a text field starts with. One line unless it is ARGAND_FORM_LINES. */
    const ArgandByteView *choices; /* ARGAND_FORM_CHOICE: one at least, each one line. */
    size_t choice_count;
    uint32_t selected;          /* ARGAND_FORM_CHOICE: the entry it starts with. */
    bool on;                    /* ARGAND_FORM_TOGGLE: what it starts with. */
    bool required;              /* A text must not be empty or all blanks; a toggle must be on. */
    uint32_t min_length, max_length; /* Of a text, in characters as a person counts them. Zero: no limit. */
    bool has_minimum, has_maximum, whole; /* ARGAND_FORM_NUMBER: its range, ends included, and no fraction. */
    double minimum, maximum;
    uint32_t same_as;           /* One more than the field whose text this one must repeat; zero: none. */
    uint32_t rows;              /* ARGAND_FORM_LINES: rows shown. Zero is 4. */
    uint32_t step;              /* The step it is on, from zero, in a form that has steps. */
    ArgandByteView message;     /* Said for any stock rule this field fails, in place of the form's sentence. */
    ArgandFormCheck check;      /* Optional. */
    void *check_user;
} ArgandFormField;

/* The sentence for each stock rule. An empty one is the stock sentence, written beside it here. "{n}" in a sentence
 * is replaced by the rule's number. */
typedef struct ArgandFormMessages {
    ArgandByteView required;        /* "Required" */
    ArgandByteView too_short;       /* "At least {n} characters" */
    ArgandByteView too_long;        /* "At most {n} characters" */
    ArgandByteView not_a_number;    /* "A number is required" */
    ArgandByteView not_whole;       /* "A whole number is required" */
    ArgandByteView too_small;       /* "At least {n}" */
    ArgandByteView too_large;       /* "At most {n}" */
    ArgandByteView not_the_same;    /* "Does not match" */
    ArgandByteView wrong_one;       /* "One field needs a look" */
    ArgandByteView wrong_some;      /* "{n} fields need a look" */
} ArgandFormMessages;

/* A style of zeroes is the stock one, which follows argand_control_style_default. */
typedef struct ArgandFormStyle {
    ArgandCellStyle label;          /* Labels and the title of a step. */
    ArgandCellStyle placed;         /* The label of the field that has the form's place; it is bold as well. */
    ArgandCellStyle field;          /* A field that does not have the form's place. */
    ArgandCellStyle focused;        /* The field that has it. */
    ArgandCellStyle hint;           /* The hint of an empty field. */
    ArgandCellStyle error;          /* A message under a field, its mark, and the line that counts them. */
    ArgandCellStyle right;          /* The mark of a field that was looked at and is right, and a toggle that is on. */
    ArgandCellStyle button;         /* Back, and Next or the button that sends while something is still missing. */
    ArgandCellStyle ready;          /* Next or the button that sends, once the stock rules pass; it is bold as well. */
    ArgandCellStyle engaged;        /* The button that has the form's place, the caret and selected text. */
    ArgandRgba fill;                /* Behind everything. Zeroes leave what is there. */
    ArgandWidthPolicy width;        /* Zeroes: ambiguous characters are one cell wide, emoji two. */
} ArgandFormStyle;

typedef struct ArgandFormOptions {
    const ArgandFormField *fields;  /* Copied with their texts. */
    size_t field_count;             /* One at least. */
    const ArgandByteView *steps;    /* The titles of the steps, copied. NULL with no count: one page. With steps every
                                     * field's `step` is below the count. */
    size_t step_count;
    ArgandByteView submit, back, next; /* The words on the buttons. Empty: "Send", "Back" and "Next". */
    const ArgandFormMessages *messages; /* NULL: the stock sentences. Copied. */
    const ArgandFormStyle *style;   /* NULL: the stock colours. */
    bool ascii;                     /* [x] [ ] < > * and + for want of finer marks. */
    bool labels_above;              /* Labels above their fields also where the form is wide. */
    uint32_t label_columns;         /* Columns kept for labels beside the fields. Zero: as wide as the widest label. */
    uint32_t field_columns;         /* The widest a field gets, however wide the form is. Zero is 60. */
    uint32_t max_fields;            /* More fields than this are OUT_OF_RANGE. Zero allows 256. */
    uint32_t max_value_bytes;       /* Of one text. What would make it longer is not taken. Zero allows 4096. */
    uint32_t max_choices;           /* Of one field. Zero allows 1024. */
} ArgandFormOptions;

/* What a field is and holds. `text` is a text field's text, a choice's chosen entry, and "true" or "false" for a
 * toggle. `selected` and `on` are those of a choice and a toggle. `error` is what is wrong with it now, empty when
 * nothing is. The texts are borrowed until the form is changed. Setting takes `text` for a text field, `selected`
 * for a choice and `on` for a toggle, and leaves the rest unread. */
typedef struct ArgandFormValue {
    ArgandByteView name;
    ArgandFormKind kind;
    ArgandByteView text;
    uint32_t selected;
    bool on;
    ArgandByteView error;
} ArgandFormValue;

typedef struct ArgandFormState {
    uint32_t fields, steps;         /* How many there are; steps is one for a form of one page. */
    uint32_t step;                  /* The step that is shown. */
    uint32_t place;                 /* The field that has the form's place; ARGAND_FORM_NONE on a button. */
    uint32_t wrong;                 /* The first field with an error, of all steps; ARGAND_FORM_NONE when none has. */
    uint32_t wrongs;                /* How many fields have one. */
    bool ready;                     /* What the button that is shown asks for passes the stock rules, and has no error. */
    uint32_t scroll;                /* Rows scrolled out at the top. */
} ArgandFormState;

typedef enum ArgandFormEventKind {
    ARGAND_FORM_CHANGED,            /* A person changed a field's value: `field` says which. */
    ARGAND_FORM_SUBMITTED,          /* Sent, with every rule passed. */
    ARGAND_FORM_REFUSED,            /* Sent with something wrong: `field` is the first wrong one. */
    ARGAND_FORM_CANCELLED,          /* Escape. */
    ARGAND_FORM_STEPPED             /* Another step is shown: `field` is the step. */
} ArgandFormEventKind;
typedef struct ArgandFormEvent { ArgandFormEventKind kind; uint32_t field; } ArgandFormEvent;
/* Read an ARGAND_INTENT_FORM. An intent of another kind or with another payload is INVALID_ARGUMENT. */
ArgandResult argand_form_event_decode(ArgandIntentView intent, ArgandFormEvent *out);

/* Invalid options are refused and leave the tree as it was: no field, a field without a name or with a name twice, a
 * kind that does not exist, a choice without entries or beginning beyond them, a text of several lines where one is
 * wanted, a least length above the greatest, a least number above the greatest, `same_as` that names the field
 * itself or none, a step beyond the steps, text that is not UTF-8. More fields, bytes or entries than the limits
 * allow are OUT_OF_RANGE. */
ArgandResult argand_form_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandFormOptions *options,
                               ArgandNodeId *out);
/* Replace the fields and the look. A field keeps what it holds when a field of its name and kind is among the new
 * ones; errors are forgotten, and the form's place goes to the first field of the first step. */
ArgandResult argand_form_configure(ArgandTree *tree, ArgandNodeId node, const ArgandFormOptions *options);

/* A field's number by its name; OUT_OF_RANGE when no field has it. */
ArgandResult argand_form_field(const ArgandTree *tree, ArgandNodeId node, ArgandByteView name, uint32_t *out);
ArgandResult argand_form_get(const ArgandTree *tree, ArgandNodeId node, uint32_t field, ArgandFormValue *out);
/* Set what a field holds, as a program does: no intent is emitted, the field's error is forgotten and it counts as
 * unchanged. A text that the field's kind cannot hold, an entry beyond the choices and a text longer than
 * max_value_bytes are refused and change nothing. */
ArgandResult argand_form_set(ArgandTree *tree, ArgandNodeId node, uint32_t field, const ArgandFormValue *value);
/* Say what is wrong with a field, for what only the program can know (a name that is taken). It is shown as any
 * error is, and forgotten when the field is changed. An empty message forgets it now. */
ArgandResult argand_form_set_error(ArgandTree *tree, ArgandNodeId node, uint32_t field, ArgandByteView message);
/* Check every field now, as sending does, without sending: *wrong is the first wrong field, or ARGAND_FORM_NONE. The
 * form's place does not move. A failing callback's result is returned and the errors stay as they were. */
ArgandResult argand_form_check(ArgandTree *tree, ArgandNodeId node, uint32_t *wrong);
/* Move the form's place to a field, showing its step and scrolling it into view; ARGAND_FORM_NONE moves to the
 * button that sends. The field that is left is not checked. */
ArgandResult argand_form_go(ArgandTree *tree, ArgandNodeId node, uint32_t field);
ArgandResult argand_form_state(const ArgandTree *tree, ArgandNodeId node, ArgandFormState *out);

#ifdef __cplusplus
}
#endif
#endif
