/* A form: fields with their rules, each error under its field, the first wrong one brought into view; text entry as
 * people know it, with wide letters; steps; and everything it refuses. */
#include <argand/clipboard.h>
#include <argand/form.h>
#include <argand/layout.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "form consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define V(text) ((ArgandByteView){text, sizeof(text) - 1})
/* The same, for a static initializer. */
#define T(text) {text, sizeof(text) - 1}

static const ArgandMountOptions interactive = {.enabled = true, .focusable = true, .hit_testable = true};
static ArgandCellSize area = {40, 24};
static ArgandTimeUs now = 1000000;

enum { NAME, PASSWORD, AGAIN, AGE, COLOUR, NEWS, NOTES, FIELDS };
static const ArgandByteView colours[] = {T("Red"), T("Green"), T("Blue")};
/* Field rows when there is room for a row between two: 0, 2, 4, 6, 8, 10, 12 to 14, and the button on 16. Labels are
 * eight columns at most, so a field begins at column 10 and has 30. */
static const ArgandFormField fields[FIELDS] = {
    [NAME] = {.name = T("name"), .label = T("Name"), .hint = T("as on the door"), .kind = ARGAND_FORM_TEXT, .required = true, .min_length = 3, .max_length = 12},
    [PASSWORD] = {.name = T("password"), .label = T("Password"), .kind = ARGAND_FORM_SECRET, .min_length = 6},
    [AGAIN] = {.name = T("again"), .label = T("Again"), .kind = ARGAND_FORM_SECRET, .same_as = PASSWORD + 1},
    [AGE] = {.name = T("age"), .label = T("Age"), .kind = ARGAND_FORM_NUMBER, .whole = true, .has_minimum = true, .has_maximum = true, .maximum = 150},
    [COLOUR] = {.name = T("colour"), .label = T("Colour"), .kind = ARGAND_FORM_CHOICE, .choices = colours, .choice_count = 3},
    [NEWS] = {.name = T("news"), .label = T("News"), .kind = ARGAND_FORM_TOGGLE},
    [NOTES] = {.name = T("notes"), .label = T("Notes"), .kind = ARGAND_FORM_LINES, .rows = 3},
};
static const ArgandFormOptions stock = {.fields = fields, .field_count = FIELDS};

static void publish(ArgandTree *tree)
{
    OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, area));
}

static ArgandResult dispatch(ArgandTree *tree, ArgandEvent event, const ArgandDispatchPolicy *policy)
{
    ArgandDispatchResult result;
    event.at = now;
    return argand_tree_dispatch(tree, &event, (ArgandByteView){0}, policy, &result);
}

static void send(ArgandTree *tree, ArgandEvent event)
{
    const ArgandResult sent = dispatch(tree, event, NULL);
    if (sent != ARGAND_RESULT_OK) fprintf(stderr, "event %d refused: %d\n", (int)event.kind, (int)sent);
    CHECK(sent == ARGAND_RESULT_OK);
    publish(tree);
}

static void key(ArgandTree *tree, uint32_t which, uint32_t modifiers)
{
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = which, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}});
}

static void type(ArgandTree *tree, const char *text)
{
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_TEXT, .data.text = {text, strlen(text)}});
}

static void pointer(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y)
{
    send(tree, (ArgandEvent){.kind = kind, .data.pointer = {.id = 1, .position = {x, y},
                                                           .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                                           .pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY,
                                                           .has_position = true}});
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    pointer(tree, ARGAND_EVENT_POINTER_DOWN, x, y);
    pointer(tree, ARGAND_EVENT_POINTER_UP, x, y);
}

/* What the form told the program since the last look: how many of each kind, and the field of the last of each. */
typedef struct Told { unsigned count[5]; uint32_t field[5]; } Told;
static Told told(ArgandTree *tree)
{
    Told out = {{0}, {0}};
    ArgandIntentView intent;
    while (argand_tree_peek_intent(tree, &intent)) {
        if (intent.kind == ARGAND_INTENT_FORM) {
            ArgandFormEvent event;
            OK(argand_form_event_decode(intent, &event));
            CHECK((unsigned)event.kind < 5);
            ++out.count[event.kind];
            out.field[event.kind] = event.field;
        }
        argand_tree_pop_intent(tree);
    }
    return out;
}

static ArgandFormState state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandFormState s;
    OK(argand_form_state(tree, node, &s));
    return s;
}

static bool holds(const ArgandTree *tree, ArgandNodeId node, uint32_t field, const char *text)
{
    ArgandFormValue value;
    OK(argand_form_get(tree, node, field, &value));
    const bool is = value.text.count == strlen(text) && (!value.text.count || !memcmp(value.text.data, text, value.text.count));
    if (!is) fprintf(stderr, "field %u holds '%.*s', not '%s'\n", (unsigned)field, (int)value.text.count, value.text.data, text);
    return is;
}

static bool wrong_with(const ArgandTree *tree, ArgandNodeId node, uint32_t field, const char *error)
{
    ArgandFormValue value;
    OK(argand_form_get(tree, node, field, &value));
    const bool is = value.error.count == strlen(error) && (!value.error.count || !memcmp(value.error.data, error, value.error.count));
    if (!is) fprintf(stderr, "field %u says '%.*s', not '%s'\n", (unsigned)field, (int)value.error.count, value.error.data, error);
    return is;
}

static void set(ArgandTree *tree, ArgandNodeId node, uint32_t field, const char *text)
{
    const ArgandFormValue value = {.text = {text, strlen(text)}};
    OK(argand_form_set(tree, node, field, &value));
    publish(tree);
}

/* A row of the frame as text, an empty cell as a space, a wide glyph once. */
static const char *row(const ArgandTree *tree, int32_t y)
{
    static char text[1024];
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)area.columns; ++x) {
        ArgandCellView view;
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &view));
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        CHECK(at + view.glyph.count < sizeof text);
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    text[at] = 0;
    return text;
}

static ArgandTree *mounted(const ArgandFormOptions *options, ArgandNodeId *node)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, options, node));
    publish(tree);
    OK(argand_tree_set_focus(tree, *node));
    publish(tree);
    (void)told(tree);
    return tree;
}

/* ---- typing, moving and the rules ---- */

static void fields_and_rules(void)
{
    ArgandNodeId node;
    ArgandTree *tree = mounted(&stock, &node);
    CHECK(state(tree, node).fields == FIELDS && state(tree, node).steps == 1 && state(tree, node).place == NAME && state(tree, node).wrong == ARGAND_FORM_NONE);
    /* The labels at the left, the hint in the empty field behind the caret, the button under the last field. */
    CHECK(!strncmp(row(tree, 0), "Name      ", 10) && strstr(row(tree, 0), "as on the door") && !strncmp(row(tree, 2), "Password", 8));
    CHECK(!strncmp(row(tree, 12), "Notes", 5) && !strncmp(row(tree, 16) + 10, " Send ", 6));

    /* Typing: the value, the picture and a word to the program for each change. The hint is gone. */
    type(tree, "Ad");
    type(tree, "a");
    CHECK(holds(tree, node, NAME, "Ada") && !strncmp(row(tree, 0) + 10, "Ada", 3) && !strstr(row(tree, 0), "door"));
    Told t = told(tree);
    CHECK(t.count[ARGAND_FORM_CHANGED] == 2 && t.field[ARGAND_FORM_CHANGED] == NAME);

    /* Tab goes on and checks what it leaves; nothing is wrong with three characters. A secret shows dots. */
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(state(tree, node).place == PASSWORD && wrong_with(tree, node, NAME, ""));
    type(tree, "secret");
    CHECK(holds(tree, node, PASSWORD, "secret") && !strstr(row(tree, 2), "secret") &&
          !strncmp(row(tree, 2) + 10, "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 ", 19));
    /* It is never copied or cut, whatever is selected. */
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_SELECT_ALL});
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_COPY});
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_CUT});
    CHECK(!argand_tree_copied(tree).count && holds(tree, node, PASSWORD, "secret"));
    key(tree, ARGAND_KEY_END, 0);

    /* The second one must say the same. The message stands under its field, and what is below moves down a row. */
    key(tree, ARGAND_KEY_TAB, 0);
    type(tree, "secreT");
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(state(tree, node).place == AGE && wrong_with(tree, node, AGAIN, "Does not match") && state(tree, node).wrong == AGAIN);
    CHECK(!strncmp(row(tree, 5) + 10, "Does not match", 14) && !strncmp(row(tree, 7), "Age", 3));
    /* Changing it forgets the message at once; right, it passes. */
    key(tree, ARGAND_KEY_TAB, ARGAND_MOD_SHIFT);
    key(tree, ARGAND_KEY_BACKSPACE, 0);
    CHECK(wrong_with(tree, node, AGAIN, "") && !strncmp(row(tree, 6), "Age", 3));
    type(tree, "t");
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(wrong_with(tree, node, AGAIN, "") && state(tree, node).wrong == ARGAND_FORM_NONE && state(tree, node).place == AGE);

    /* A number: what is none, what is not whole, what is too small and too large, each with its sentence and its
     * limit; and the ways people write one that are taken. */
    static const struct { const char *typed, *error; } numbers[] = {
        {"abc", "A number is required"}, {"12.5", "A whole number is required"}, {"-1", "At least 0"}, {"200", "At most 150"},
        {"1e3", "At most 150"}, {"1.2.3", "A number is required"}, {"--4", "A number is required"}, {"4e", "A number is required"},
        {".", "A number is required"}, {"12 3", "A number is required"},
        {"42", ""}, {"+7", ""}, {"007", ""}, {" 5 ", ""}, {"1e2", ""}, {"15.0", ""}, {"0", ""}, {"150", ""}, {"", ""},
    };
    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; ++i) {
        set(tree, node, AGE, "");
        if (numbers[i].typed[0]) type(tree, numbers[i].typed);
        key(tree, ARGAND_KEY_TAB, 0);
        CHECK(wrong_with(tree, node, AGE, numbers[i].error));
        key(tree, ARGAND_KEY_TAB, ARGAND_MOD_SHIFT);
        CHECK(state(tree, node).place == AGE);
    }
    set(tree, node, AGE, "42");
    (void)told(tree);

    /* A choice: Right and Left stop at the ends, Space goes round, a letter finds the next entry that begins with it. */
    key(tree, ARGAND_KEY_DOWN, 0);
    CHECK(state(tree, node).place == COLOUR && holds(tree, node, COLOUR, "Red") && strstr(row(tree, 8), "Red"));
    key(tree, ARGAND_KEY_LEFT, 0);
    CHECK(holds(tree, node, COLOUR, "Red") && !told(tree).count[ARGAND_FORM_CHANGED]);
    key(tree, ARGAND_KEY_RIGHT, 0);
    key(tree, ARGAND_KEY_RIGHT, 0);
    key(tree, ARGAND_KEY_RIGHT, 0);
    t = told(tree);
    CHECK(holds(tree, node, COLOUR, "Blue") && t.count[ARGAND_FORM_CHANGED] == 2 && t.field[ARGAND_FORM_CHANGED] == COLOUR);
    key(tree, ' ', 0);
    CHECK(holds(tree, node, COLOUR, "Red"));
    type(tree, "g");
    CHECK(holds(tree, node, COLOUR, "Green"));
    type(tree, "x");
    ArgandFormValue value;
    OK(argand_form_get(tree, node, COLOUR, &value));
    CHECK(value.selected == 1 && !value.on);
    key(tree, ARGAND_KEY_END, 0);
    CHECK(holds(tree, node, COLOUR, "Blue"));
    key(tree, ARGAND_KEY_HOME, 0);
    CHECK(holds(tree, node, COLOUR, "Red"));

    /* A toggle. */
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(state(tree, node).place == NEWS && holds(tree, node, NEWS, "false") && strstr(row(tree, 10), "\xe2\x97\x8b\xe2\x94\x80\xe2\x94\x80"));
    key(tree, ' ', 0);
    OK(argand_form_get(tree, node, NEWS, &value));
    CHECK(value.on && holds(tree, node, NEWS, "true") && strstr(row(tree, 10), "\xe2\x94\x80\xe2\x94\x80\xe2\x97\x8f"));

    /* Several rows: Enter breaks the line, Up and Down move within it and leave it at its first and last row. */
    key(tree, ARGAND_KEY_TAB, 0);
    type(tree, "one");
    key(tree, ARGAND_KEY_ENTER, 0);
    type(tree, "two");
    CHECK(holds(tree, node, NOTES, "one\ntwo") && !strncmp(row(tree, 12) + 10, "one", 3) && !strncmp(row(tree, 13) + 10, "two", 3));
    key(tree, ARGAND_KEY_UP, 0);
    CHECK(state(tree, node).place == NOTES);
    type(tree, "!");
    CHECK(holds(tree, node, NOTES, "one!\ntwo"));
    key(tree, ARGAND_KEY_UP, 0);
    CHECK(state(tree, node).place == NEWS);
    key(tree, ARGAND_KEY_DOWN, 0);
    key(tree, ARGAND_KEY_DOWN, 0);
    CHECK(state(tree, node).place == NOTES);
    key(tree, ARGAND_KEY_DOWN, 0);
    CHECK(state(tree, node).place == ARGAND_FORM_NONE);       /* the button */
    (void)told(tree);

    /* Sent with nothing wrong. */
    key(tree, ARGAND_KEY_ENTER, 0);
    t = told(tree);
    CHECK(t.count[ARGAND_FORM_SUBMITTED] == 1 && !t.count[ARGAND_FORM_REFUSED]);

    /* Sent with two things wrong: it is not sent, both fields say why, and the first of them has the form's place. */
    set(tree, node, NAME, "");
    set(tree, node, PASSWORD, "abc");
    OK(argand_form_go(tree, node, ARGAND_FORM_NONE));
    publish(tree);
    key(tree, ' ', 0);
    t = told(tree);
    CHECK(!t.count[ARGAND_FORM_SUBMITTED] && t.count[ARGAND_FORM_REFUSED] == 1 && t.field[ARGAND_FORM_REFUSED] == NAME);
    CHECK(state(tree, node).place == NAME && state(tree, node).wrong == NAME && wrong_with(tree, node, NAME, "Required") &&
          wrong_with(tree, node, PASSWORD, "At least 6 characters") && wrong_with(tree, node, AGAIN, "Does not match"));
    CHECK(!strncmp(row(tree, 1) + 10, "Required", 8));
    /* Too long is said with its number too. Blanks alone are nothing. */
    set(tree, node, NAME, "a name far too long");
    uint32_t first;
    OK(argand_form_check(tree, node, &first));
    CHECK(first == NAME && wrong_with(tree, node, NAME, "At most 12 characters"));
    set(tree, node, NAME, "   ");
    OK(argand_form_check(tree, node, &first));
    CHECK(first == NAME && wrong_with(tree, node, NAME, "Required"));
    set(tree, node, NAME, "ab");
    OK(argand_form_check(tree, node, &first));
    CHECK(first == NAME && wrong_with(tree, node, NAME, "At least 3 characters") && state(tree, node).place == NAME);

    /* What only the program can know: it says so itself, and typing forgets it. */
    set(tree, node, NAME, "Ada");
    OK(argand_form_set_error(tree, node, NAME, V("That name is taken")));
    publish(tree);
    CHECK(wrong_with(tree, node, NAME, "That name is taken") && !strncmp(row(tree, 1) + 10, "That name is taken", 18));
    type(tree, "!");
    CHECK(wrong_with(tree, node, NAME, "") && holds(tree, node, NAME, "Ada!"));
    OK(argand_form_set_error(tree, node, NAME, V("x")));
    OK(argand_form_set_error(tree, node, NAME, (ArgandByteView){0}));
    CHECK(wrong_with(tree, node, NAME, ""));

    /* Escape asks to cancel and changes nothing. */
    key(tree, ARGAND_KEY_ESCAPE, 0);
    t = told(tree);
    CHECK(t.count[ARGAND_FORM_CANCELLED] == 1 && holds(tree, node, NAME, "Ada!"));

    /* By name. */
    uint32_t found = 99;
    OK(argand_form_field(tree, node, V("colour"), &found));
    CHECK(found == COLOUR && argand_form_field(tree, node, V("nobody"), &found) == ARGAND_RESULT_OUT_OF_RANGE && found == COLOUR);
    argand_tree_destroy(tree);
    puts("fields and rules: typing, dots, choices, a toggle, rows; each rule with its sentence; sent, refused, cancelled");
}

/* ---- text entry as people know it ---- */

static void text_entry(void)
{
    ArgandNodeId node;
    ArgandTree *tree = mounted(&stock, &node);
    /* Undo and redo. */
    type(tree, "abc");
    type(tree, "def");
    key(tree, 'z', ARGAND_MOD_CONTROL);
    CHECK(holds(tree, node, NAME, "abc"));
    key(tree, 'y', ARGAND_MOD_CONTROL);
    CHECK(holds(tree, node, NAME, "abcdef"));
    /* What a program sets is where a person's changes begin: undo does not go behind it. */
    set(tree, node, NAME, "one two");
    key(tree, 'z', ARGAND_MOD_CONTROL);
    CHECK(holds(tree, node, NAME, "one two"));

    /* By a word with Control or Alt, selecting with Shift; typing replaces what is selected. */
    key(tree, ARGAND_KEY_LEFT, ARGAND_MOD_CONTROL);
    type(tree, "X");
    CHECK(holds(tree, node, NAME, "one Xtwo"));
    key(tree, ARGAND_KEY_LEFT, ARGAND_MOD_ALT | ARGAND_MOD_SHIFT);
    type(tree, "-");
    CHECK(holds(tree, node, NAME, "one -two"));
    key(tree, ARGAND_KEY_BACKSPACE, ARGAND_MOD_CONTROL);
    CHECK(holds(tree, node, NAME, "one two"));
    key(tree, ARGAND_KEY_HOME, 0);
    key(tree, ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT);
    key(tree, ARGAND_KEY_DELETE, 0);
    CHECK(holds(tree, node, NAME, "ne two"));
    /* Select everything, copy it, cut it, paste it back: with the policy that makes pastes the clipboard's. */
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_SELECT_ALL});
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_COPY});
    CHECK(argand_tree_copied(tree).count == 6 && !memcmp(argand_tree_copied(tree).data, "ne two", 6));
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_CUT});
    CHECK(holds(tree, node, NAME, ""));
    const ArgandDispatchPolicy clipboard = {.clipboard = true};
    OK(dispatch(tree, (ArgandEvent){.kind = ARGAND_EVENT_PASTE, .data.text = V("two\nlines\there")}, &clipboard));
    publish(tree);
    CHECK(holds(tree, node, NAME, "two lines\there"));                     /* one line, whatever was pasted */
    (void)told(tree);

    /* Letters of every width: each is one character to the caret, to Backspace and to the count of a rule. */
    set(tree, node, NAME, "");
    type(tree, "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e");                 /* three wide letters */
    CHECK(holds(tree, node, NAME, "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e") && !strncmp(row(tree, 0) + 10, "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e ", 10));
    uint32_t first;
    OK(argand_form_check(tree, node, &first));
    CHECK(wrong_with(tree, node, NAME, ""));                                /* three characters are enough for "at least 3" */
    key(tree, ARGAND_KEY_BACKSPACE, 0);
    CHECK(holds(tree, node, NAME, "\xe6\x97\xa5\xe6\x9c\xac"));
    OK(argand_form_check(tree, node, &first));
    CHECK(wrong_with(tree, node, NAME, "At least 3 characters"));
    type(tree, "e\xcc\x81");                                               /* an e and its accent: one character */
    OK(argand_form_check(tree, node, &first));
    CHECK(wrong_with(tree, node, NAME, ""));
    key(tree, ARGAND_KEY_LEFT, 0);
    type(tree, "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x9a\x80");         /* a person, a joiner and a rocket: one character */
    key(tree, ARGAND_KEY_LEFT, 0);
    key(tree, ARGAND_KEY_DELETE, 0);
    CHECK(holds(tree, node, NAME, "\xe6\x97\xa5\xe6\x9c\xac" "e\xcc\x81"));
    /* Right to left: what is typed is kept in the order it was typed. */
    set(tree, node, NAME, "");
    type(tree, "\xd7\x90");
    type(tree, "\xd7\x91");
    CHECK(holds(tree, node, NAME, "\xd7\x90\xd7\x91"));
    /* A secret of wide letters is as many dots as it has characters. */
    set(tree, node, PASSWORD, "\xe6\x97\xa5\xe6\x9c\xac");
    CHECK(!strncmp(row(tree, 2) + 10, "\xe2\x80\xa2\xe2\x80\xa2 ", 7));

    /* A longer text than the field is wide: the caret stays in view, and Home shows the beginning again. */
    set(tree, node, NAME, "0123456789012345678901234567890123456789");
    CHECK(strstr(row(tree, 0) + 10, "0123456789") && !strncmp(row(tree, 0) + 10, "34567", 5));
    key(tree, ARGAND_KEY_HOME, 0);
    CHECK(!strncmp(row(tree, 0) + 10, "01234", 5));
    /* A field that does not have the form's place shows its beginning, wherever its caret was left; and a press
     * on it puts the caret at the letter that was seen there. */
    key(tree, ARGAND_KEY_END, 0);
    CHECK(!strncmp(row(tree, 0) + 10, "34567", 5));
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(state(tree, node).place == PASSWORD && !strncmp(row(tree, 0) + 10, "01234", 5));
    click(tree, 15, 0);
    type(tree, "_");
    CHECK(state(tree, node).place == NAME && holds(tree, node, NAME, "01234_56789012345678901234567890123456789"));

    /* The pointer: a press goes to a field and puts the caret there; a held press selects; two presses take a
     * word and three the line. */
    set(tree, node, NAME, "hello brave world");
    click(tree, 12, 0);
    type(tree, "_");
    CHECK(holds(tree, node, NAME, "he_llo brave world") && state(tree, node).place == NAME);
    key(tree, 'z', ARGAND_MOD_CONTROL);
    pointer(tree, ARGAND_EVENT_POINTER_DOWN, 16, 0);
    pointer(tree, ARGAND_EVENT_POINTER_MOVE, 21, 0);
    pointer(tree, ARGAND_EVENT_POINTER_UP, 21, 0);
    type(tree, "X");
    CHECK(holds(tree, node, NAME, "hello X world"));
    now += 2000000;
    click(tree, 20, 0);
    now += 100000;
    click(tree, 20, 0);
    type(tree, "moon");
    CHECK(holds(tree, node, NAME, "hello X moon"));
    now += 2000000;
    click(tree, 11, 0);
    now += 100000;
    click(tree, 11, 0);
    now += 100000;
    click(tree, 11, 0);
    type(tree, "all");
    CHECK(holds(tree, node, NAME, "all"));
    /* Two presses far apart in time are two presses. */
    set(tree, node, NAME, "one two");
    now += 2000000;
    click(tree, 11, 0);
    now += 900000;
    click(tree, 11, 0);
    type(tree, "_");
    CHECK(holds(tree, node, NAME, "o_ne two"));
    /* A press on another field goes there, on a toggle changes it, on the ends of a choice steps it, on the button sends. */
    click(tree, 12, 6);
    CHECK(state(tree, node).place == AGE);
    click(tree, 11, 10);
    ArgandFormValue value;
    OK(argand_form_get(tree, node, NEWS, &value));
    CHECK(value.on && state(tree, node).place == NEWS);
    click(tree, 14, 8);
    CHECK(holds(tree, node, COLOUR, "Green"));
    click(tree, 10, 8);
    CHECK(holds(tree, node, COLOUR, "Red"));
    (void)told(tree);
    click(tree, 12, 16);
    CHECK(told(tree).count[ARGAND_FORM_REFUSED] == 1);                      /* the password has two letters where six are wanted */
    argand_tree_destroy(tree);

    /* No more bytes than the form allows: what would be too many is not taken, typed or pasted. */
    ArgandFormOptions small = stock;
    small.max_value_bytes = 8;
    tree = mounted(&small, &node);
    type(tree, "12345678");
    type(tree, "9");
    CHECK(holds(tree, node, NAME, "12345678"));
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_PASTE, .data.text = V("abcdefghijk")});
    CHECK(holds(tree, node, NAME, "12345678"));
    key(tree, ARGAND_KEY_BACKSPACE, 0);
    type(tree, "\xc3\xa9");                                               /* two bytes where one is free */
    CHECK(holds(tree, node, NAME, "1234567"));
    const ArgandFormValue long_value = {.text = V("123456789")};
    CHECK(argand_form_set(tree, node, NAME, &long_value) == ARGAND_RESULT_OUT_OF_RANGE && holds(tree, node, NAME, "1234567"));
    argand_tree_destroy(tree);
    puts("text entry: undo, words, copy and paste, wide and joined letters, right to left, the pointer, a limit of bytes");
}

/* ---- the program's own words and rules ---- */

static ArgandResult not_root(void *user, uint32_t field, ArgandByteView value, ArgandByteView *message)
{
    unsigned *asked = user;
    ++*asked;
    CHECK(field == 0);
    if (value.count == 4 && !memcmp(value.data, "root", 4)) *message = V("Not that one");
    if (value.count == 5 && !memcmp(value.data, "crash", 5)) return ARGAND_RESULT_TRANSPORT_FAILED;
    return ARGAND_RESULT_OK;
}

static void own_words(void)
{
    unsigned asked = 0;
    const ArgandFormField own[] = {
        {.name = T("user"), .label = T("Benutzer"), .kind = ARGAND_FORM_TEXT, .required = true, .min_length = 2, .check = not_root, .check_user = &asked},
        {.name = T("pin"), .label = T("PIN"), .kind = ARGAND_FORM_NUMBER, .required = true, .has_minimum = true, .minimum = 0.5, .message = T("Bitte eine Zahl ab {n}")},
        {.name = T("ok"), .label = T("Einverstanden"), .kind = ARGAND_FORM_TOGGLE, .required = true},
    };
    const ArgandFormMessages german = {.required = T("Fehlt"), .too_short = T("Mindestens {n} Zeichen, nicht weniger als {n}")};
    const ArgandFormOptions options = {.fields = own, .field_count = 3, .messages = &german, .submit = T("Senden")};
    ArgandNodeId node;
    ArgandTree *tree = mounted(&options, &node);
    CHECK(strstr(row(tree, 6), " Senden "));
    uint32_t first;
    OK(argand_form_check(tree, node, &first));
    /* The form's sentences in place of the stock ones, the number wherever the sentence wants it; a field's own
     * sentence for whatever stock rule it fails; a toggle that must be on. */
    CHECK(first == 0 && wrong_with(tree, node, 0, "Fehlt") && wrong_with(tree, node, 1, "Bitte eine Zahl ab {n}") && wrong_with(tree, node, 2, "Fehlt"));
    set(tree, node, 0, "x");
    set(tree, node, 1, "0.25");
    OK(argand_form_check(tree, node, &first));
    CHECK(wrong_with(tree, node, 0, "Mindestens 2 Zeichen, nicht weniger als 2") && wrong_with(tree, node, 1, "Bitte eine Zahl ab 0.5"));
    /* The program's rule is asked after the stock ones pass, and not before. */
    CHECK(asked == 0);
    set(tree, node, 0, "root");
    set(tree, node, 1, "3");
    OK(argand_form_check(tree, node, &first));
    CHECK(asked == 1 && first == 0 && wrong_with(tree, node, 0, "Not that one") && wrong_with(tree, node, 1, ""));
    set(tree, node, 0, "ada");
    OK(argand_form_check(tree, node, &first));
    CHECK(asked == 2 && first == 2 && wrong_with(tree, node, 0, ""));
    /* A rule that fails is the failure of what asked, and the form says nothing new. */
    set(tree, node, 0, "crash");
    CHECK(argand_form_check(tree, node, &first) == ARGAND_RESULT_TRANSPORT_FAILED && first == 2);
    OK(argand_form_go(tree, node, ARGAND_FORM_NONE));
    CHECK(dispatch(tree, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_ENTER, .state = ARGAND_KEY_PRESS}}, NULL) ==
          ARGAND_RESULT_TRANSPORT_FAILED);
    CHECK(!told(tree).count[ARGAND_FORM_SUBMITTED]);
    argand_tree_destroy(tree);
    puts("own words: the form's sentences, a field's own, the number in them, a rule of the program's and its failure");
}

/* ---- what a person sees: where they are, what is right, what is wrong and what is missing ---- */

static uint32_t letters_at(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &view));
    return view.letters;
}

static bool is_at(const ArgandTree *tree, int32_t x, int32_t y, const char *glyph)
{
    ArgandCellView view;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &view));
    return view.glyph.count == strlen(glyph) && !memcmp(view.glyph.data, glyph, view.glyph.count);
}

static bool shows(const ArgandTree *tree, int32_t x, int32_t y, const char *glyph)
{
    const bool is = is_at(tree, x, y, glyph);
    if (!is) fprintf(stderr, "[%d, %d] does not show '%s'\n", (int)x, (int)y, glyph);
    return is;
}

#define TICK "\xe2\x9c\x93"
#define ARROW "\xe2\x80\xba"        /* at the left of what has the place; the other one stands at its right */
#define ARROW_BACK "\xe2\x80\xb9"

static void seen_states(void)
{
    enum { LINE = ARGAND_LETTERS_UNDERLINE, BOLD = ARGAND_LETTERS_BOLD, MARK = 39, BUTTON = 10 };
    ArgandNodeId node;
    ArgandTree *tree = mounted(&stock, &node);
    /* The label of the field that has the place is bold, and no other. What nothing is written on has a line under it,
     * the hint and the column of the mark have none, and the caret is seen without a colour too. */
    CHECK(letters_at(tree, 0, 0) == BOLD && letters_at(tree, 3, 0) == BOLD && !letters_at(tree, 0, 2) && !letters_at(tree, 0, 12));
    CHECK(letters_at(tree, 10, 0) == (LINE | ARGAND_LETTERS_STRIKE) && !letters_at(tree, 11, 0) && letters_at(tree, 30, 0) == LINE && !letters_at(tree, 38, 0));
    CHECK(letters_at(tree, 10, 2) == LINE && letters_at(tree, 37, 14) == LINE);
    ArgandCellView caret;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){10, 0}, &caret));
    CHECK(!memcmp(&caret.style.foreground, &caret.style.background, sizeof caret.style.foreground));      /* with colours its line is not seen */
    /* The name is asked for and is not there: the button is quiet. */
    CHECK(!state(tree, node).ready && !letters_at(tree, BUTTON + 1, 16) && !is_at(tree, MARK, 0, TICK));
    type(tree, "Ada");
    CHECK(state(tree, node).ready && letters_at(tree, BUTTON + 1, 16) == BOLD && !is_at(tree, MARK, 0, TICK));
    /* It was not looked at until it is left; then it is right, until it changes. The label goes with the place. */
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(shows(tree, MARK, 0, TICK) && !letters_at(tree, 0, 0) && letters_at(tree, 0, 2) == BOLD);
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(!is_at(tree, MARK, 2, TICK));                       /* nothing was written there, so nothing is right */
    key(tree, ARGAND_KEY_TAB, ARGAND_MOD_SHIFT);
    key(tree, ARGAND_KEY_TAB, ARGAND_MOD_SHIFT);
    type(tree, "!");
    CHECK(!is_at(tree, MARK, 0, TICK));
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(shows(tree, MARK, 0, TICK));
    set(tree, node, NAME, "Bo");                              /* by the program: it was not looked at */
    CHECK(!is_at(tree, MARK, 0, TICK) && !state(tree, node).ready);

    /* Chosen text is bold, and the letter under the caret has a line. */
    set(tree, node, NAME, "Ada");
    OK(argand_form_go(tree, node, NAME));
    publish(tree);
    key(tree, ARGAND_KEY_LEFT, ARGAND_MOD_SHIFT);
    CHECK(!letters_at(tree, 11, 0) && letters_at(tree, 12, 0) == LINE);
    key(tree, ARGAND_KEY_LEFT, ARGAND_MOD_SHIFT);
    CHECK(letters_at(tree, 12, 0) == BOLD && letters_at(tree, 11, 0) == LINE);

    /* Sent with three things wrong: each has its mark, and a line above the button counts them. */
    set(tree, node, NAME, "");
    set(tree, node, PASSWORD, "abc");
    CHECK(!strstr(row(tree, 16), "need"));
    OK(argand_form_go(tree, node, ARGAND_FORM_NONE));
    publish(tree);
    CHECK(shows(tree, BUTTON, 16, ARROW) && shows(tree, BUTTON + 5, 16, ARROW_BACK));
    key(tree, ARGAND_KEY_ENTER, 0);
    CHECK(state(tree, node).wrongs == 3 && shows(tree, MARK, 0, "!") && letters_at(tree, MARK, 0) == BOLD);
    /* Name 0 and 1, Password 3 and 4, Again 6 and 7, Age 9, Colour 11, News 13, Notes 15 to 17, the line 19, the button 21. */
    CHECK(!strncmp(row(tree, 19) + 10, " ! 3 fields need a look ", 24) && !strncmp(row(tree, 21) + 10, " Send ", 6));
    CHECK(shows(tree, MARK, 3, "!") && shows(tree, MARK, 6, "!"));
    /* It is a place between the last field and the button. Enter there goes to the first that is wrong. */
    (void)told(tree);
    OK(argand_form_go(tree, node, NOTES));
    publish(tree);
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(state(tree, node).place == ARGAND_FORM_NONE && shows(tree, 10, 19, ARROW) && shows(tree, 33, 19, ARROW_BACK) && !is_at(tree, BUTTON, 21, ARROW));
    key(tree, ARGAND_KEY_ENTER, 0);
    CHECK(state(tree, node).place == NAME && !told(tree).count[ARGAND_FORM_REFUSED]);
    /* It counts down as things are mended, says one as one, and goes when nothing is left. */
    type(tree, "Ada");
    CHECK(state(tree, node).wrongs == 2 && strstr(row(tree, 18), "! 2 fields need a look"));
    click(tree, 14, 18);
    CHECK(state(tree, node).place == PASSWORD);
    type(tree, "defg");
    CHECK(state(tree, node).wrongs == 1 && strstr(row(tree, 17), "! One field needs a look"));
    click(tree, 9, 17);                                       /* beside it: nothing */
    CHECK(state(tree, node).place == PASSWORD);
    OK(argand_form_go(tree, node, NOTES));
    publish(tree);
    key(tree, ARGAND_KEY_TAB, 0);
    key(tree, ' ', 0);
    CHECK(state(tree, node).place == AGAIN);
    OK(argand_form_go(tree, node, NOTES));
    publish(tree);
    key(tree, ARGAND_KEY_TAB, 0);
    set(tree, node, AGAIN, "abcdefg");                        /* mended by the program while the line has the place */
    CHECK(!state(tree, node).wrongs && !strstr(row(tree, 16), "need") && shows(tree, BUTTON, 16, ARROW) && state(tree, node).ready);
    /* What is wrong before the form was sent is said under its field, and not counted. */
    OK(argand_form_set_error(tree, node, AGE, V("Too young for this")));
    publish(tree);
    CHECK(state(tree, node).wrongs == 1 && !state(tree, node).ready && !strstr(row(tree, 17), "needs"));
    argand_tree_destroy(tree);

    /* A switch that has to be on is right when it is; one that may stand either way is neither right nor wrong. */
    static const ArgandFormField few[] = {
        {.name = T("rules"), .label = T("Rules"), .kind = ARGAND_FORM_TOGGLE, .required = true},
        {.name = T("news"), .label = T("News"), .kind = ARGAND_FORM_TOGGLE},
        {.name = T("mail"), .label = T("Mail"), .kind = ARGAND_FORM_TEXT, .required = true, .step = 1},
    };
    static const ArgandByteView titles[] = {T("One"), T("Two")};
    static const ArgandFormMessages german = {.wrong_one = T("Ein Feld stimmt nicht"), .wrong_some = T("{n} Felder stimmen nicht")};
    const ArgandFormOptions options = {.fields = few, .field_count = 3, .steps = titles, .step_count = 2, .ascii = true, .messages = &german};
    tree = mounted(&options, &node);
    CHECK(shows(tree, 7, 2, "[") && shows(tree, 8, 2, " ") && !state(tree, node).ready);
    key(tree, ' ', 0);
    CHECK(shows(tree, 8, 2, "x") && state(tree, node).ready);         /* of this step: the next one is not asked yet */
    key(tree, ARGAND_KEY_TAB, 0);
    key(tree, ' ', 0);
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(shows(tree, 11, 2, "+") && !is_at(tree, 11, 4, "+") && shows(tree, 7, 6, ">") && shows(tree, 12, 6, "<"));
    key(tree, ARGAND_KEY_ENTER, 0);
    CHECK(state(tree, node).step == 1 && !state(tree, node).ready);
    /* The line leads to another step as well, and says so. */
    type(tree, "a@b");
    CHECK(state(tree, node).ready);
    const ArgandFormValue off = {.on = false};
    OK(argand_form_set(tree, node, 0, &off));
    publish(tree);
    CHECK(!state(tree, node).ready);
    key(tree, ARGAND_KEY_ENTER, 0);
    CHECK(state(tree, node).step == 0 && state(tree, node).place == 0 && strstr(row(tree, 7), "! Ein Feld stimmt nicht"));
    OK(argand_form_go(tree, node, 2));
    publish(tree);
    (void)told(tree);
    key(tree, ARGAND_KEY_TAB, 0);
    key(tree, ARGAND_KEY_ENTER, 0);
    const Told t = told(tree);
    CHECK(state(tree, node).step == 0 && state(tree, node).place == 0 && t.count[ARGAND_FORM_STEPPED] == 1 && t.field[ARGAND_FORM_STEPPED] == 0);
    argand_tree_destroy(tree);

    /* On a wide screen a field is 60 columns, or what is asked for; a press beyond its end is still a press on it. */
    area = (ArgandCellSize){200, 24};
    tree = mounted(&stock, &node);
    CHECK(letters_at(tree, 10 + 57, 2) == LINE && !letters_at(tree, 10 + 58, 2));
    type(tree, "Ada");
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(shows(tree, 10 + 59, 0, TICK));
    argand_tree_destroy(tree);
    ArgandFormOptions wide = stock;
    wide.field_columns = 100;
    tree = mounted(&wide, &node);
    CHECK(letters_at(tree, 10 + 97, 2) == LINE && !letters_at(tree, 10 + 98, 2));
    argand_tree_destroy(tree);

    /* A field of a few columns keeps all of them for its text. */
    area = (ArgandCellSize){9, 24};
    tree = mounted(&stock, &node);
    type(tree, "Adaline");
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(!strncmp(row(tree, 1), "Adaline  ", 9) && letters_at(tree, 8, 1) == LINE);
    argand_tree_destroy(tree);
    area = (ArgandCellSize){40, 24};
    puts("states: where one is, what is right and wrong, how much is missing and the way there, with marks as well as colours");
}

/* ---- steps, and a form taller than its room ---- */

static void steps_and_room(void)
{
    static const ArgandFormField two[] = {
        {.name = T("first"), .label = T("First"), .kind = ARGAND_FORM_TEXT, .required = true},
        {.name = T("last"), .label = T("Last"), .kind = ARGAND_FORM_TEXT},
        {.name = T("mail"), .label = T("Mail"), .kind = ARGAND_FORM_TEXT, .required = true, .step = 1},
    };
    static const ArgandByteView titles[] = {T("Who"), T("Where")};
    const ArgandFormOptions options = {.fields = two, .field_count = 3, .steps = titles, .step_count = 2};
    ArgandNodeId node;
    ArgandTree *tree = mounted(&options, &node);
    CHECK(state(tree, node).steps == 2 && state(tree, node).step == 0 && !strncmp(row(tree, 0), "1 / 2  Who", 10) && strstr(row(tree, 6), " Next ") &&
          !strstr(row(tree, 6), "Back"));
    /* Next checks the step it leaves, and only that one. */
    key(tree, ARGAND_KEY_TAB, 0);
    key(tree, ARGAND_KEY_ENTER, 0);
    Told t = told(tree);
    CHECK(t.count[ARGAND_FORM_REFUSED] == 1 && t.field[ARGAND_FORM_REFUSED] == 0 && state(tree, node).step == 0 && state(tree, node).place == 0);
    type(tree, "Ada");
    key(tree, ARGAND_KEY_ENTER, 0);
    key(tree, ARGAND_KEY_ENTER, 0);
    t = told(tree);
    CHECK(t.count[ARGAND_FORM_STEPPED] == 1 && t.field[ARGAND_FORM_STEPPED] == 1 && state(tree, node).step == 1 && state(tree, node).place == 2);
    CHECK(!strncmp(row(tree, 0), "2 / 2  Where", 12) && strstr(row(tree, 4), " Back ") && strstr(row(tree, 4), " Send "));
    /* Back shows the step before with what it held. Sending from the last step checks every step. */
    key(tree, ARGAND_KEY_TAB, 0);
    CHECK(state(tree, node).place == ARGAND_FORM_NONE);
    key(tree, ' ', 0);
    t = told(tree);
    CHECK(t.count[ARGAND_FORM_STEPPED] == 1 && t.field[ARGAND_FORM_STEPPED] == 0 && state(tree, node).step == 0 && holds(tree, node, 0, "Ada"));
    set(tree, node, 0, "");
    set(tree, node, 2, "a@b");
    OK(argand_form_go(tree, node, 2));
    publish(tree);
    CHECK(state(tree, node).step == 1);
    key(tree, ARGAND_KEY_ENTER, 0);
    t = told(tree);
    CHECK(t.count[ARGAND_FORM_REFUSED] == 1 && t.field[ARGAND_FORM_REFUSED] == 0 && state(tree, node).step == 0 && state(tree, node).place == 0);
    set(tree, node, 0, "Ada");
    OK(argand_form_go(tree, node, ARGAND_FORM_NONE));
    publish(tree);
    key(tree, ARGAND_KEY_LEFT, 0);                                          /* no Back on the first step: nothing happens */
    key(tree, ARGAND_KEY_ENTER, 0);
    key(tree, ARGAND_KEY_TAB, 0);
    key(tree, ARGAND_KEY_TAB, 0);
    key(tree, ARGAND_KEY_LEFT, 0);                                          /* from Send to Back */
    key(tree, ARGAND_KEY_RIGHT, 0);
    key(tree, ARGAND_KEY_ENTER, 0);
    t = told(tree);
    CHECK(t.count[ARGAND_FORM_SUBMITTED] == 1);
    argand_tree_destroy(tree);

    /* Less room than rows: closer together, then a mark at the right edge and scrolling. The place stays in view,
     * and so does the first wrong field of a form that was not sent. */
    area = (ArgandCellSize){40, 5};
    tree = mounted(&stock, &node);
    CHECK(state(tree, node).scroll == 0 && !strncmp(row(tree, 0), "Name", 4) && !strncmp(row(tree, 1), "Password", 8));
    ArgandCellView mark;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){39, 0}, &mark));
    CHECK(mark.glyph.count == 3 && !memcmp(mark.glyph.data, "\xe2\x96\x90", 3));
    OK(argand_form_go(tree, node, NOTES));
    publish(tree);
    CHECK(state(tree, node).scroll == 4 && !strncmp(row(tree, 2), "Notes", 5));
    OK(argand_form_go(tree, node, ARGAND_FORM_NONE));
    publish(tree);
    CHECK(state(tree, node).scroll == 5 && strstr(row(tree, 4), ARROW "Send" ARROW_BACK));
    key(tree, ARGAND_KEY_ENTER, 0);
    CHECK(told(tree).count[ARGAND_FORM_REFUSED] == 1 && state(tree, node).place == NAME && state(tree, node).scroll == 0 &&
          !strncmp(row(tree, 0), "Name", 4) && !strncmp(row(tree, 1) + 10, "Required", 8));
    /* The wheel looks around; typing comes back to the caret. */
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.position = {5, 2}, .dy = 3}});
    CHECK(state(tree, node).scroll == 3 && state(tree, node).place == NAME);
    send(tree, (ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.position = {5, 2}, .dy = 99}});
    CHECK(state(tree, node).scroll == 7);                                   /* the message and the line that counts it are rows too */
    type(tree, "A");
    CHECK(state(tree, node).scroll == 0 && holds(tree, node, NAME, "A"));
    argand_tree_destroy(tree);

    /* Narrow: the labels stand above their fields, which have the whole width. */
    area = (ArgandCellSize){16, 24};
    tree = mounted(&stock, &node);
    CHECK(!strncmp(row(tree, 0), "Name", 4) && !strncmp(row(tree, 1), " as on the d", 12) && !strncmp(row(tree, 3), "Password", 8));
    type(tree, "Ada");
    CHECK(!strncmp(row(tree, 1), "Ada", 3));
    /* A message longer than the field is wide is read whole: it goes on in the next row, and what is below makes room. */
    OK(argand_form_set_error(tree, node, NAME, V("This name is taken by another")));
    publish(tree);
    CHECK(!strncmp(row(tree, 2), "This name is", 12) && !strncmp(row(tree, 3), "taken by another", 16) && !strncmp(row(tree, 4), "Password", 8));
    argand_tree_destroy(tree);
    area = (ArgandCellSize){40, 24};
    puts("steps and room: Next checks its step, Back keeps what was held, sending checks all; scrolling keeps the place in view");
}

/* ---- among other parts ---- */

static void among_others(void)
{
    /* Tab and Shift+Tab leave the form at its ends for the tree's next part, and check the field they leave. */
    ArgandTree *tree;
    ArgandNodeId box, before, form, after;
    OK(argand_tree_create(NULL, &tree));
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN};
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &column, &box));
    OK(argand_button_mount(tree, box, interactive, V("Before"), NULL, &before));
    static const ArgandFormField one[] = {{.name = T("only"), .label = T("Only"), .kind = ARGAND_FORM_TEXT, .required = true}};
    const ArgandFormOptions options = {.fields = one, .field_count = 1};
    OK(argand_form_mount(tree, box, interactive, &options, &form));
    OK(argand_button_mount(tree, box, interactive, V("After"), NULL, &after));
    publish(tree);
    OK(argand_tree_set_focus(tree, form));
    publish(tree);
    const ArgandDispatchPolicy traverse = {.traverse_focus = true};
    const ArgandEvent tab = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_TAB, .state = ARGAND_KEY_PRESS}};
    ArgandEvent back_tab = tab;
    back_tab.data.key.modifiers = ARGAND_MOD_SHIFT;
    type(tree, "x");
    OK(dispatch(tree, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_BACKSPACE, .state = ARGAND_KEY_PRESS}}, &traverse));
    OK(dispatch(tree, tab, &traverse));                                     /* to the form's button */
    CHECK(argand_node_owner(argand_tree_focus(tree)) == argand_node_owner(form) && wrong_with(tree, form, 0, "Required"));
    OK(dispatch(tree, tab, &traverse));                                     /* and out */
    CHECK(argand_node_owner(argand_tree_focus(tree)) == argand_node_owner(after));
    OK(dispatch(tree, back_tab, &traverse));
    CHECK(argand_node_owner(argand_tree_focus(tree)) == argand_node_owner(form));
    OK(dispatch(tree, back_tab, &traverse));                                /* from the button to the field */
    CHECK(argand_node_owner(argand_tree_focus(tree)) == argand_node_owner(form) && state(tree, form).place == 0);
    OK(dispatch(tree, back_tab, &traverse));
    CHECK(argand_node_owner(argand_tree_focus(tree)) == argand_node_owner(before));
    /* Without the focus it shows no caret, and takes no text. */
    type(tree, "y");
    CHECK(holds(tree, form, 0, ""));
    argand_tree_destroy(tree);
    puts("among others: Tab leaves at the ends and checks what it leaves");
}

/* ---- what is refused ---- */

typedef struct Memory { size_t live, blocks; long fail_after; } Memory;
static void *take(void *context, size_t bytes, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    if (m->fail_after >= 0 && m->fail_after-- == 0) return NULL;
    void *block = malloc(bytes ? bytes : 1);
    if (block) { m->live += bytes; ++m->blocks; }
    return block;
}
static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    CHECK(m->live >= bytes && m->blocks);
    m->live -= bytes;
    --m->blocks;
    free(address);
}

static void refusals(void)
{
    ArgandTree *tree;
    ArgandNodeId node = {0}, none = {0};
    OK(argand_tree_create(NULL, &tree));
    /* Each of these is one thing wrong with otherwise good options. */
    static const ArgandByteView no_choices[] = {T("")};
    static const ArgandByteView two_lines[] = {T("a\nb")};
    static const ArgandByteView one_title[] = {T("Only")};
#define BAD(...) {.fields = (const ArgandFormField[]){__VA_ARGS__}, .field_count = sizeof((const ArgandFormField[]){__VA_ARGS__}) / sizeof(ArgandFormField)}
    const ArgandFormOptions invalid[] = {
        {.fields = NULL, .field_count = 1},
        {.fields = fields, .field_count = 0},
        {.fields = fields, .field_count = FIELDS, .step_count = 1},                                    /* steps without titles */
        {.fields = fields, .field_count = FIELDS, .submit = T("two\nrows")},
        BAD({.label = T("Nameless"), .kind = ARGAND_FORM_TEXT}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT}, {.name = T("a"), .kind = ARGAND_FORM_TEXT}),     /* a name twice */
        BAD({.name = T("a"), .kind = (ArgandFormKind)6}),
        BAD({.name = T("a"), .kind = (ArgandFormKind)-1}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .text = T("two\nrows")}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .text = {"\xff\xfe", 2}}),                         /* not UTF-8 */
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .label = T("tab\tbed")}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .min_length = 5, .max_length = 4}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_NUMBER, .has_minimum = true, .has_maximum = true, .minimum = 2, .maximum = 1}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_NUMBER, .has_minimum = true, .minimum = 1e308 * 10}),      /* no number */
        BAD({.name = T("a"), .kind = ARGAND_FORM_CHOICE}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_CHOICE, .choices = colours, .choice_count = 3, .selected = 3}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_CHOICE, .choices = no_choices, .choice_count = 1}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_CHOICE, .choices = two_lines, .choice_count = 1}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .same_as = 1}),                                    /* the same as itself */
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .same_as = 3}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .same_as = 2}, {.name = T("b"), .kind = ARGAND_FORM_TOGGLE}),
        BAD({.name = T("a"), .kind = ARGAND_FORM_TEXT, .step = 1}),                                       /* a step in a form of one page */
        {.fields = (const ArgandFormField[]){{.name = T("a"), .kind = ARGAND_FORM_TEXT}}, .field_count = 1, .steps = one_title, .step_count = 1,
         .style = &(ArgandFormStyle){.width = {(ArgandWidthChoice)7, ARGAND_WIDTH_TWO}}},
    };
#undef BAD
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        const ArgandResult result = argand_form_mount(tree, (ArgandNodeId){0}, interactive, &invalid[i], &node);
        if (result != ARGAND_RESULT_INVALID_ARGUMENT) fprintf(stderr, "invalid options %zu gave %d\n", i, (int)result);
        CHECK(result == ARGAND_RESULT_INVALID_ARGUMENT && !node.tree);
    }
    /* A step without a field. */
    static const ArgandByteView titles[] = {T("One"), T("Two")};
    const ArgandFormOptions empty_step = {.fields = fields, .field_count = FIELDS, .steps = titles, .step_count = 2};
    CHECK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &empty_step, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* More than the limits allow, the stock ones and the program's. */
    ArgandFormOptions limited = stock;
    limited.max_fields = FIELDS - 1;
    CHECK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &limited, &node) == ARGAND_RESULT_OUT_OF_RANGE);
    limited = stock;
    limited.max_choices = 2;
    CHECK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &limited, &node) == ARGAND_RESULT_OUT_OF_RANGE);
    const ArgandFormField wordy[] = {{.name = T("a"), .kind = ARGAND_FORM_TEXT, .text = T("123456789")}};
    const ArgandFormOptions long_text = {.fields = wordy, .field_count = 1, .max_value_bytes = 8};
    CHECK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &long_text, &node) == ARGAND_RESULT_OUT_OF_RANGE);
    const ArgandFormField tall[] = {{.name = T("a"), .kind = ARGAND_FORM_LINES, .rows = 5000}};
    const ArgandFormOptions rows = {.fields = tall, .field_count = 1};
    CHECK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &rows, &node) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_form_mount(NULL, (ArgandNodeId){0}, interactive, &stock, &node) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_mount(tree, (ArgandNodeId){0}, interactive, NULL, &node) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_mount(tree, (ArgandNodeId){0}, interactive, &stock, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && !node.tree);

    /* A mounted form refuses what it cannot hold and is as it was. */
    OK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &stock, &node));
    publish(tree);
    set(tree, node, NAME, "Ada");
    ArgandFormValue value = {.text = V("two\nrows")};
    CHECK(argand_form_set(tree, node, NAME, &value) != ARGAND_RESULT_OK && holds(tree, node, NAME, "Ada"));
    value = (ArgandFormValue){.text = {"\xc3", 1}};
    CHECK(argand_form_set(tree, node, NAME, &value) != ARGAND_RESULT_OK && holds(tree, node, NAME, "Ada"));
    value = (ArgandFormValue){.selected = 3};
    CHECK(argand_form_set(tree, node, COLOUR, &value) == ARGAND_RESULT_OUT_OF_RANGE && holds(tree, node, COLOUR, "Red"));
    value = (ArgandFormValue){.selected = 2};
    OK(argand_form_set(tree, node, COLOUR, &value));
    value = (ArgandFormValue){.on = true};
    OK(argand_form_set(tree, node, NEWS, &value));
    CHECK(holds(tree, node, COLOUR, "Blue") && holds(tree, node, NEWS, "true"));
    CHECK(argand_form_set(tree, node, FIELDS, &value) == ARGAND_RESULT_OUT_OF_RANGE && argand_form_set(tree, node, NAME, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_form_get(tree, node, FIELDS, &value) == ARGAND_RESULT_OUT_OF_RANGE && argand_form_get(tree, node, NAME, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_form_set_error(tree, node, FIELDS, V("x")) == ARGAND_RESULT_OUT_OF_RANGE &&
          argand_form_set_error(tree, node, NAME, V("two\nrows")) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_set_error(tree, node, NAME, (ArgandByteView){"\xff", 1}) == ARGAND_RESULT_INVALID_ARGUMENT && wrong_with(tree, node, NAME, ""));
    CHECK(argand_form_go(tree, node, FIELDS) == ARGAND_RESULT_OUT_OF_RANGE && argand_form_check(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_state(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_form_field(tree, node, V("name"), NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A node that is no form, and one that is gone. */
    ArgandNodeId label;
    CHECK(argand_form_state(tree, none, &(ArgandFormState){0}) != ARGAND_RESULT_OK);
    CHECK(argand_form_configure(tree, node, &invalid[4]) == ARGAND_RESULT_INVALID_ARGUMENT && holds(tree, node, NAME, "Ada") && state(tree, node).fields == FIELDS);
    OK(argand_tree_remove(tree, node));
    CHECK(argand_form_get(tree, node, NAME, &value) != ARGAND_RESULT_OK && argand_form_go(tree, node, NAME) != ARGAND_RESULT_OK);
    OK(argand_button_mount(tree, (ArgandNodeId){0}, interactive, V("No form"), NULL, &label));
    CHECK(argand_form_get(tree, label, 0, &value) == ARGAND_RESULT_INVALID_ARGUMENT && argand_form_configure(tree, label, &stock) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* An intent that is not a form's, or not whole. */
    ArgandFormEvent event = {.kind = ARGAND_FORM_STEPPED, .field = 7};
    const unsigned char payload[8] = {9, 0, 0, 0, 1, 0, 0, 0};
    CHECK(argand_form_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_CONTROL, .payload = {(const char *)payload, 8}}, &event) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_FORM, .payload = {(const char *)payload, 7}}, &event) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_FORM, .payload = {(const char *)payload, 8}}, &event) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_form_event_decode((ArgandIntentView){.kind = ARGAND_INTENT_FORM, .payload = {(const char *)payload, 8}}, NULL) == ARGAND_RESULT_INVALID_ARGUMENT &&
          event.kind == ARGAND_FORM_STEPPED && event.field == 7);

    /* Memory that runs out at any moment of mounting or of replacing the fields: the call fails, nothing is lost,
     * and the form that was there is as it was. */
    Memory memory = {.fail_after = -1};
    const ArgandAllocator allocator = {&memory, take, give};
    bool mounted_once = false;
    for (long at = 0; at < 4000 && !mounted_once; ++at) {
        memory = (Memory){.fail_after = -1};
        OK(argand_tree_create(&allocator, &tree));
        const size_t before = memory.live;
        memory.fail_after = at;
        const ArgandResult result = argand_form_mount(tree, (ArgandNodeId){0}, interactive, &stock, &node);
        memory.fail_after = -1;
        CHECK(result == ARGAND_RESULT_OK || (result == ARGAND_RESULT_ALLOCATION_FAILED && memory.live == before));
        mounted_once = result == ARGAND_RESULT_OK;
        argand_tree_destroy(tree);
        CHECK(!memory.live && !memory.blocks);
    }
    CHECK(mounted_once);
    bool replaced = false;
    for (long at = 0; at < 4000 && !replaced; ++at) {
        memory = (Memory){.fail_after = -1};
        OK(argand_tree_create(&allocator, &tree));
        OK(argand_form_mount(tree, (ArgandNodeId){0}, interactive, &stock, &node));
        const ArgandFormValue ada = {.text = V("Ada")};
        OK(argand_form_set(tree, node, NAME, &ada));
        memory.fail_after = at;
        const ArgandResult result = argand_form_configure(tree, node, &stock);
        memory.fail_after = -1;
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(holds(tree, node, NAME, "Ada") && state(tree, node).fields == FIELDS);
        replaced = result == ARGAND_RESULT_OK;
        argand_tree_destroy(tree);
        CHECK(!memory.live && !memory.blocks);
    }
    CHECK(replaced);
    puts("refusals: every wrong option by itself, the limits, values a field cannot hold, memory that runs out");
}

/* ---- other fields in place of these ---- */

static void replaced_fields(void)
{
    ArgandNodeId node;
    ArgandTree *tree = mounted(&stock, &node);
    set(tree, node, NAME, "Ada");
    set(tree, node, AGE, "x");
    uint32_t first;
    OK(argand_form_check(tree, node, &first));
    ArgandFormValue value = {.selected = 2};
    OK(argand_form_set(tree, node, COLOUR, &value));
    OK(argand_form_go(tree, node, NEWS));
    /* A field keeps what it holds when one of its name and kind is among the new ones; errors and the place are new. */
    static const ArgandByteView fewer[] = {T("Red"), T("Green")};
    const ArgandFormField other[] = {
        {.name = T("age"), .label = T("Years"), .kind = ARGAND_FORM_NUMBER},
        {.name = T("name"), .label = T("Name"), .kind = ARGAND_FORM_LINES},            /* another kind: it starts anew */
        {.name = T("colour"), .label = T("Colour"), .kind = ARGAND_FORM_CHOICE, .choices = fewer, .choice_count = 2, .selected = 1},
        {.name = T("city"), .label = T("City"), .kind = ARGAND_FORM_TEXT, .text = T("Ys")},
    };
    const ArgandFormOptions options = {.fields = other, .field_count = 4};
    OK(argand_form_configure(tree, node, &options));
    publish(tree);
    CHECK(state(tree, node).fields == 4 && state(tree, node).place == 0 && state(tree, node).wrong == ARGAND_FORM_NONE);
    CHECK(holds(tree, node, 0, "x") && holds(tree, node, 1, "") && holds(tree, node, 2, "Green") && holds(tree, node, 3, "Ys") && !strncmp(row(tree, 0), "Years", 5));
    argand_tree_destroy(tree);
    puts("replaced fields: what a field of the same name and kind held is kept");
}

int main(void)
{
    fields_and_rules();
    text_entry();
    own_words();
    seen_states();
    steps_and_room();
    among_others();
    refusals();
    replaced_fields();
    return 0;
}
