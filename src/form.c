#include <argand/editor.h>
#include <argand/form.h>
#include <argand/json.h>
#include <argand/text_layout.h>

#include <stdio.h>
#include <string.h>

#include "allocator.h"
#include "clipboard_internal.h"
#include "controls_internal.h"
#include "editor_internal.h"
#include "reading_internal.h"

#define NONE ARGAND_FORM_NONE
/* The stock limits, and what a field of several rows shows when it does not say. */
enum { MAX_FIELDS = 256, MAX_VALUE_BYTES = 4096, MAX_CHOICES = 1024, LINES_ROWS = 4, MAX_ROWS = 1024, NAME_BYTES = 64 };
/* The widest a field gets when nothing is said: a longer one takes the mark at its end away from what it is about. */
enum { FIELD_COLUMNS = 60 };
/* The narrowest a field may be beside its label before the labels go above. */
enum { LEAST_FIELD = 10, NATURAL_FIELD = 26 };
/* The places behind the fields, in the order Tab goes through them: the line that counts what is wrong, Back, and the
 * button that goes on or sends. */
enum { AT_WRONGS, AT_BACK, AT_SEND };
/* Two presses within this time at one cell are a double press. */
#define DOUBLE_PRESS_US 400000u
enum { UNDO_STEPS = 128 };

enum { MSG_REQUIRED, MSG_SHORT, MSG_LONG, MSG_NUMBER, MSG_WHOLE, MSG_SMALL, MSG_LARGE, MSG_SAME, MSG_ONE, MSG_SOME, MESSAGES };
enum { WORD_SUBMIT, WORD_BACK, WORD_NEXT, WORDS };
static const char *const STOCK_MESSAGES[MESSAGES] = {
    "Required", "At least {n} characters", "At most {n} characters", "A number is required", "A whole number is required",
    "At least {n}", "At most {n}", "Does not match", "One field needs a look", "{n} fields need a look",
};
static const char *const STOCK_WORDS[WORDS] = {"Send", "Back", "Next"};

typedef struct Field {
    char *name;
    size_t name_count;
    ArgandText *label, *hint, *message;
    ArgandText *error;             /* What is wrong with it now; NULL when nothing is. */
    uint32_t label_columns, hint_columns;
    ArgandFormKind kind;
    ArgandEditor *editor;          /* Of a text field. */
    ArgandText **choices;
    uint32_t choice_count, widest_choice, selected;
    bool on;
    bool required, has_minimum, has_maximum, whole;
    double minimum, maximum;
    uint32_t min_length, max_length, same_as, rows, step;
    ArgandFormCheck check;
    void *check_user;
    bool changed;                  /* By a person, since it was last checked. */
    bool right;                    /* It was checked and passed, and has not changed since. */
} Field;

/* What the options give: argand_form_configure replaces it whole. */
typedef struct Model {
    Field *fields;
    uint32_t count;
    ArgandText **titles;           /* Of the steps; `steps` of them, or none for a form of one page. */
    uint32_t steps;                /* One at least. */
    bool stepped;                  /* It has steps: a heading, Back and Next. */
    ArgandText *words[WORDS];
    ArgandText *messages[MESSAGES];
    ArgandFormStyle style;
    bool ascii, labels_above;
    uint32_t label_columns, field_columns, widest_label, widest_word;
    uint32_t max_value_bytes;
} Model;

typedef struct Form {
    ArgandAllocator allocator;
    ArgandNodeId node;
    Model model;
    uint32_t step;
    uint32_t place;                /* A field, or model.count and one of AT_. */
    bool refused;                  /* It was sent with something wrong, and not all of that is right yet. */
    uint32_t told;                 /* How many fields `wrongs` counts. */
    ArgandText *wrongs;            /* The line that says so; NULL when it is not shown. */
    uint32_t scroll;               /* Rows out at the top, as last asked for. */
    bool roamed;                   /* Scrolled by the wheel: the place may be out of view until it moves. */
    bool dragging;                 /* A press on a text is held: the pointer selects. */
    uint8_t presses;               /* How many presses at one cell came close together. */
    ArgandTimeUs pressed_at;
    ArgandCellPoint pressed;
} Form;

ARGAND_DECLARE_ALIGNMENT(Field);
ARGAND_DECLARE_ALIGNMENT(Form);
ARGAND_DECLARE_ALIGNMENT(char);
typedef ArgandText *TextPointer;
ARGAND_DECLARE_ALIGNMENT(TextPointer);

static const ArgandComponentOps form_ops;

static bool is_text(ArgandFormKind kind)
{
    return kind == ARGAND_FORM_TEXT || kind == ARGAND_FORM_SECRET || kind == ARGAND_FORM_LINES || kind == ARGAND_FORM_NUMBER;
}

static void raise_to(ArgandEventReply *reply, ArgandInvalidation level)
{
    if (reply->invalidate < level) reply->invalidate = level;
}

static ArgandConstraints one_row(void)
{
    return (ArgandConstraints){.rows = {.min = 0, .max = 1, .bounded = true}};
}

static ArgandByteView bytes_of(const ArgandEditor *editor)
{
    return argand_text_bytes(argand_editor_text(editor));
}

/* ---- the model ---- */

static void dispose_field(const ArgandAllocator *allocator, Field *field)
{
    argand_release(allocator, field->name, field->name_count, ARGAND_ALIGNMENT(char));
    argand_text_destroy(field->label);
    argand_text_destroy(field->hint);
    argand_text_destroy(field->message);
    argand_text_destroy(field->error);
    if (field->editor) argand_editor_destroy(field->editor);
    for (uint32_t i = 0; field->choices && i < field->choice_count; ++i) argand_text_destroy(field->choices[i]);
    argand_release(allocator, field->choices, field->choice_count * sizeof(ArgandText *), ARGAND_ALIGNMENT(TextPointer));
    *field = (Field){0};
}

static void dispose_model(const ArgandAllocator *allocator, Model *model)
{
    for (uint32_t i = 0; model->fields && i < model->count; ++i) dispose_field(allocator, &model->fields[i]);
    argand_release(allocator, model->fields, model->count * sizeof(Field), ARGAND_ALIGNMENT(Field));
    for (uint32_t i = 0; model->titles && i < model->steps; ++i) argand_text_destroy(model->titles[i]);
    if (model->titles) argand_release(allocator, model->titles, model->steps * sizeof(ArgandText *), ARGAND_ALIGNMENT(TextPointer));
    for (int i = 0; i < WORDS; ++i) argand_text_destroy(model->words[i]);
    for (int i = 0; i < MESSAGES; ++i) argand_text_destroy(model->messages[i]);
    *model = (Model){0};
}

/* What may be shown on one row: bytes that are there, and no control character among them. */
static bool one_line(ArgandByteView text)
{
    if (text.count && !text.data) return false;
    for (size_t i = 0; i < text.count; ++i)
        if ((unsigned char)text.data[i] < 0x20 || text.data[i] == 0x7f) return false;
    return true;
}

/* A copy of a text and how many columns it has on one row; no text for no bytes. */
static ArgandResult text_of(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandWidthPolicy width, ArgandText **text, uint32_t *columns)
{
    *text = NULL;
    if (columns) *columns = 0;
    if (!bytes.count) return ARGAND_RESULT_OK;
    ArgandResult result = argand_text_create(argand_control_allocator(allocator), bytes, text);
    if (result != ARGAND_RESULT_OK || !columns) return result;
    ArgandTextLayout *layout;
    result = argand_control_text_layout(allocator, *text, width, ARGAND_WRAP_NONE, one_row(), false, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    *columns = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

static bool bounded(double value)
{
    return value == value && value - value == 0;
}

/* What is wrong with the options before anything is made of them. */
static ArgandResult check_options(const ArgandFormOptions *o)
{
    if (!o || !o->fields || !o->field_count || (o->step_count && !o->steps)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->field_count > (o->max_fields ? o->max_fields : MAX_FIELDS) || (uint64_t)o->step_count > UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t steps = o->step_count ? (uint32_t)o->step_count : 1;
    const size_t value_bytes = o->max_value_bytes ? o->max_value_bytes : MAX_VALUE_BYTES;
    const size_t choices = o->max_choices ? o->max_choices : MAX_CHOICES;
    if (!one_line(o->submit) || !one_line(o->back) || !one_line(o->next)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < o->step_count; ++i)
        if (!one_line(o->steps[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->messages) {
        const ArgandByteView given[MESSAGES] = {o->messages->required, o->messages->too_short, o->messages->too_long, o->messages->not_a_number,
                                                o->messages->not_whole, o->messages->too_small, o->messages->too_large, o->messages->not_the_same,
                                                o->messages->wrong_one, o->messages->wrong_some};
        for (int i = 0; i < MESSAGES; ++i)
            if (!one_line(given[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (o->style && ((o->style->width.ambiguous && o->style->width.ambiguous != ARGAND_WIDTH_ONE && o->style->width.ambiguous != ARGAND_WIDTH_TWO) ||
                     (o->style->width.emoji && o->style->width.emoji != ARGAND_WIDTH_ONE && o->style->width.emoji != ARGAND_WIDTH_TWO)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < o->field_count; ++i) {
        const ArgandFormField *f = &o->fields[i];
        if (!f->name.count || f->name.count > NAME_BYTES || !one_line(f->name) || !one_line(f->label) || !one_line(f->hint) || !one_line(f->message))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t k = 0; k < i; ++k)
            if (argand_bytes_same(o->fields[k].name, f->name)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (f->kind < ARGAND_FORM_TEXT || f->kind > ARGAND_FORM_TOGGLE || f->step >= steps) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (f->min_length && f->max_length && f->min_length > f->max_length) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (f->rows > MAX_ROWS) return ARGAND_RESULT_OUT_OF_RANGE;
        if (f->same_as && (f->same_as > o->field_count || f->same_as - 1 == i || !is_text(f->kind) || !is_text(o->fields[f->same_as - 1].kind)))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        if (is_text(f->kind)) {
            if (f->text.count && !f->text.data) return ARGAND_RESULT_INVALID_ARGUMENT;
            if (f->text.count > value_bytes) return ARGAND_RESULT_OUT_OF_RANGE;
        }
        if (f->kind == ARGAND_FORM_NUMBER) {
            if ((f->has_minimum && !bounded(f->minimum)) || (f->has_maximum && !bounded(f->maximum)) ||
                (f->has_minimum && f->has_maximum && f->minimum > f->maximum)) return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        if (f->kind == ARGAND_FORM_CHOICE) {
            if (!f->choices || !f->choice_count) return ARGAND_RESULT_INVALID_ARGUMENT;
            if (f->choice_count > choices) return ARGAND_RESULT_OUT_OF_RANGE;
            if (f->selected >= f->choice_count) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (size_t k = 0; k < f->choice_count; ++k)
                if (!f->choices[k].count || !one_line(f->choices[k])) return ARGAND_RESULT_INVALID_ARGUMENT;
        }
    }
    /* A step that holds no field would be a page of buttons. */
    for (uint32_t step = 0; step < steps; ++step) {
        bool held = false;
        for (size_t i = 0; i < o->field_count && !held; ++i) held = o->fields[i].step == step;
        if (!held) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    return ARGAND_RESULT_OK;
}

static ArgandFormStyle style_of(const ArgandFormStyle *given)
{
    static const ArgandCellStyle none = {0};
    const ArgandControlStyle stock = argand_control_style_default();
    ArgandFormStyle style = given ? *given : (ArgandFormStyle){0};
#define UNSET(member) argand_cell_style_same(style.member, none)
    if (UNSET(field)) style.field = stock.normal;
    if (UNSET(focused)) style.focused = stock.focused;
    if (UNSET(engaged)) style.engaged = stock.engaged;
    if (UNSET(ready)) style.ready = stock.focused;
    if (UNSET(placed)) style.placed = (ArgandCellStyle){.foreground = stock.focused.foreground};
    if (UNSET(right)) style.right = (ArgandCellStyle){.foreground = {126, 196, 150, 255}};
    if (UNSET(hint)) style.hint = (ArgandCellStyle){.foreground = {(uint8_t)((stock.normal.foreground.red + stock.normal.background.red) / 2),
                                                                   (uint8_t)((stock.normal.foreground.green + stock.normal.background.green) / 2),
                                                                   (uint8_t)((stock.normal.foreground.blue + stock.normal.background.blue) / 2), 255}};
    /* Labels stand back a little, so that the one of the field that has the place comes forward. */
    if (UNSET(label)) style.label = (ArgandCellStyle){.foreground = {(uint8_t)((3 * stock.normal.foreground.red + stock.normal.background.red) / 4),
                                                                     (uint8_t)((3 * stock.normal.foreground.green + stock.normal.background.green) / 4),
                                                                     (uint8_t)((3 * stock.normal.foreground.blue + stock.normal.background.blue) / 4), 255}};
    if (UNSET(button)) style.button = (ArgandCellStyle){.foreground = style.label.foreground, .background = stock.normal.background};
    if (UNSET(error)) style.error = (ArgandCellStyle){.foreground = {255, 132, 124, 255}};
#undef UNSET
    if (!style.width.ambiguous) style.width.ambiguous = ARGAND_WIDTH_ONE;
    if (!style.width.emoji) style.width.emoji = ARGAND_WIDTH_TWO;
    return style;
}

static ArgandResult new_field(const ArgandAllocator *allocator, const ArgandFormField *given, ArgandWidthPolicy width, Field *field)
{
    *field = (Field){.kind = given->kind, .selected = given->selected, .on = given->on, .required = given->required,
                     .has_minimum = given->has_minimum, .has_maximum = given->has_maximum, .whole = given->whole,
                     .minimum = given->minimum, .maximum = given->maximum, .min_length = given->min_length, .max_length = given->max_length,
                     .same_as = given->same_as, .rows = given->rows ? given->rows : LINES_ROWS, .step = given->step,
                     .check = given->check, .check_user = given->check_user};
    field->name = argand_allocate(allocator, given->name.count, ARGAND_ALIGNMENT(char));
    if (!field->name) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(field->name, given->name.data, given->name.count);
    field->name_count = given->name.count;
    ArgandResult result = text_of(allocator, given->label, width, &field->label, &field->label_columns);
    if (result == ARGAND_RESULT_OK) result = text_of(allocator, given->hint, width, &field->hint, &field->hint_columns);
    if (result == ARGAND_RESULT_OK) result = text_of(allocator, given->message, width, &field->message, NULL);
    if (result == ARGAND_RESULT_OK && is_text(given->kind)) {
        const ArgandEditorOptions lines = {.lines = given->kind == ARGAND_FORM_LINES ? ARGAND_EDITOR_MULTILINE : ARGAND_EDITOR_SINGLE_LINE};
        result = argand_editor_create(argand_control_allocator(allocator), given->text, &lines, &field->editor);
        if (result == ARGAND_RESULT_OK) result = argand_editor_set_undo_limit(field->editor, UNDO_STEPS);
        if (result == ARGAND_RESULT_OK && given->kind == ARGAND_FORM_SECRET) result = argand_editor_set_private(field->editor, true);
        /* The caret behind what is there, where a person goes on writing. */
        if (result == ARGAND_RESULT_OK) result = argand_editor_move(field->editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false);
    }
    if (result == ARGAND_RESULT_OK && given->kind == ARGAND_FORM_CHOICE) {
        field->choices = argand_allocate(allocator, given->choice_count * sizeof(ArgandText *), ARGAND_ALIGNMENT(TextPointer));
        if (!field->choices) return ARGAND_RESULT_ALLOCATION_FAILED;
        field->choice_count = (uint32_t)given->choice_count;
        for (uint32_t i = 0; i < field->choice_count; ++i) field->choices[i] = NULL;
        for (uint32_t i = 0; i < field->choice_count && result == ARGAND_RESULT_OK; ++i) {
            uint32_t columns;
            result = text_of(allocator, given->choices[i], width, &field->choices[i], &columns);
            if (columns > field->widest_choice) field->widest_choice = columns;
        }
    }
    return result;
}

static ArgandResult new_model(const ArgandAllocator *allocator, const ArgandFormOptions *o, Model *model)
{
    ArgandResult result = check_options(o);
    if (result != ARGAND_RESULT_OK) return result;
    *model = (Model){.count = (uint32_t)o->field_count, .steps = o->step_count ? (uint32_t)o->step_count : 1, .stepped = o->step_count != 0,
                     .style = style_of(o->style), .ascii = o->ascii, .labels_above = o->labels_above, .label_columns = o->label_columns,
                     .field_columns = o->field_columns ? o->field_columns : FIELD_COLUMNS,
                     .max_value_bytes = o->max_value_bytes ? o->max_value_bytes : MAX_VALUE_BYTES};
    const ArgandWidthPolicy width = model->style.width;
    model->fields = argand_allocate(allocator, model->count * sizeof(Field), ARGAND_ALIGNMENT(Field));
    if (!model->fields) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t i = 0; i < model->count; ++i) model->fields[i] = (Field){0};
    for (uint32_t i = 0; i < model->count && result == ARGAND_RESULT_OK; ++i) {
        result = new_field(allocator, &o->fields[i], width, &model->fields[i]);
        if (model->fields[i].label_columns > model->widest_label) model->widest_label = model->fields[i].label_columns;
    }
    if (result == ARGAND_RESULT_OK && model->stepped) {
        model->titles = argand_allocate(allocator, model->steps * sizeof(ArgandText *), ARGAND_ALIGNMENT(TextPointer));
        if (!model->titles) result = ARGAND_RESULT_ALLOCATION_FAILED;
        for (uint32_t i = 0; model->titles && i < model->steps; ++i) model->titles[i] = NULL;
        for (uint32_t i = 0; i < model->steps && result == ARGAND_RESULT_OK; ++i)
            result = text_of(allocator, o->steps[i], width, &model->titles[i], NULL);
    }
    const ArgandByteView words[WORDS] = {o->submit, o->back, o->next};
    for (int i = 0; i < WORDS && result == ARGAND_RESULT_OK; ++i) {
        uint32_t columns;
        result = text_of(allocator, words[i].count ? words[i] : (ArgandByteView){STOCK_WORDS[i], strlen(STOCK_WORDS[i])}, width, &model->words[i], &columns);
        if (columns > model->widest_word) model->widest_word = columns;
    }
    if (result == ARGAND_RESULT_OK && o->messages) {
        const ArgandByteView given[MESSAGES] = {o->messages->required, o->messages->too_short, o->messages->too_long, o->messages->not_a_number,
                                                o->messages->not_whole, o->messages->too_small, o->messages->too_large, o->messages->not_the_same,
                                                o->messages->wrong_one, o->messages->wrong_some};
        for (int i = 0; i < MESSAGES && result == ARGAND_RESULT_OK; ++i) result = text_of(allocator, given[i], width, &model->messages[i], NULL);
    }
    if (result != ARGAND_RESULT_OK) dispose_model(allocator, model);
    return result;
}

/* ---- what a field holds ---- */

/* How many characters a text has, as a person counts them. */
static size_t characters(const Field *field)
{
    return argand_text_cluster_count(argand_editor_text(field->editor));
}

static bool blank(ArgandByteView text)
{
    for (size_t i = 0; i < text.count; ++i)
        if (text.data[i] != ' ' && text.data[i] != '\t' && text.data[i] != '\n' && text.data[i] != '\r') return false;
    return true;
}

/* A number as a person writes one: a sign, digits with one point among them, an exponent, blanks around it. JSON's
 * own spelling is stricter (no plus, no bare point, no zeroes in front), so it is written that way and read exactly. */
static bool read_number(ArgandByteView text, double *out)
{
    char spelled[128];
    const size_t room = sizeof spelled - 1;    /* the length is checked below; the compiler sees it here */
    size_t begin = 0, end = text.count, n = 0;
    while (begin < end && text.data[begin] == ' ') ++begin;
    while (end > begin && text.data[end - 1] == ' ') --end;
    if (begin == end || end - begin > sizeof spelled - 8) return false;
    size_t at = begin;
    if (text.data[at] == '-') spelled[n++] = text.data[at++];
    else if (text.data[at] == '+') ++at;
    size_t whole = 0, fraction = 0;
    while (at < end && text.data[at] == '0' && at + 1 < end && text.data[at + 1] >= '0' && text.data[at + 1] <= '9') ++at, ++whole;
    while (at < end && n < room && text.data[at] >= '0' && text.data[at] <= '9') spelled[n++] = text.data[at++], ++whole;
    if (!whole) spelled[n++] = '0';
    if (at < end && text.data[at] == '.') {
        ++at;
        const size_t point = n;
        spelled[n++] = '.';
        while (at < end && n < room && text.data[at] >= '0' && text.data[at] <= '9') spelled[n++] = text.data[at++], ++fraction;
        if (!fraction) n = point;              /* "5." is five */
    }
    if (!whole && !fraction) return false;
    if (at < end && (text.data[at] == 'e' || text.data[at] == 'E')) {
        spelled[n++] = 'e';
        ++at;
        if (at < end && (text.data[at] == '+' || text.data[at] == '-')) spelled[n++] = text.data[at++];
        size_t digits = 0;
        while (at < end && n < room && text.data[at] >= '0' && text.data[at] <= '9') spelled[n++] = text.data[at++], ++digits;
        if (!digits) return false;
    }
    return at == end && argand_json_decimal((ArgandByteView){spelled, n}, out) == ARGAND_RESULT_OK;
}

static bool is_whole(double value)
{
    /* Beyond these every number that can be held is whole. */
    if (value >= 9007199254740992.0 || value <= -9007199254740992.0) return true;
    return (double)(int64_t)value == value;
}

/* A limit as it is said in a message: whole where it is, else with as many as six places behind the point. */
static size_t say_number(double value, char *out, size_t capacity)
{
    if (is_whole(value) && value < 1e15 && value > -1e15) return (size_t)snprintf(out, capacity, "%lld", (long long)value);
    const bool negative = value < 0;
    const double size = negative ? -value : value;
    if (size >= 1e15) return (size_t)snprintf(out, capacity, "%s%.0f", negative ? "-" : "", size);
    uint64_t units = (uint64_t)size, millionths = (uint64_t)((size - (double)units) * 1000000.0 + 0.5);
    if (millionths >= 1000000u) ++units, millionths -= 1000000u;
    int places = 6;
    while (places > 1 && millionths % 10 == 0) millionths /= 10, --places;
    return (size_t)snprintf(out, capacity, "%s%llu.%0*llu", negative ? "-" : "", (unsigned long long)units, places, (unsigned long long)millionths);
}

/* The field's error: the sentence of a rule with its number in it, or the bytes a program gave. */
static ArgandResult set_error(const Form *form, Field *field, ArgandByteView message)
{
    ArgandText *error = NULL;
    if (message.count) {
        const ArgandResult result = argand_text_create(argand_control_allocator(&form->allocator), message, &error);
        if (result != ARGAND_RESULT_OK) return result;
    }
    argand_text_destroy(field->error);
    field->error = error;
    return ARGAND_RESULT_OK;
}

/* A sentence with its number in it, cut at a whole character where it is longer than there is room. */
static ArgandByteView say(const Form *form, const ArgandText *own, int rule, const char *number, char *said, size_t capacity)
{
    const ArgandText *given = own ? own : form->model.messages[rule];
    const ArgandByteView sentence = given ? argand_text_bytes(given) : (ArgandByteView){STOCK_MESSAGES[rule], strlen(STOCK_MESSAGES[rule])};
    const size_t most = capacity - 1;
    size_t n = 0;
    for (size_t i = 0; i < sentence.count && n < most; ++i) {
        if (number && i + 3 <= sentence.count && !memcmp(sentence.data + i, "{n}", 3)) {
            const size_t room = most - n, length = strlen(number);
            memcpy(said + n, number, length < room ? length : room);
            n += length < room ? length : room;
            i += 2;
        } else said[n++] = sentence.data[i];
    }
    /* Cut within a character, the rest of it goes too. */
    while (n && n == most && ((unsigned char)said[n - 1] & 0xc0) == 0x80) --n;
    if (n && n == most && (unsigned char)said[n - 1] >= 0xc0) --n;
    return (ArgandByteView){said, n};
}

static uint32_t wrong_fields(const Form *form)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < form->model.count; ++i) count += form->model.fields[i].error != NULL;
    return count;
}

/* Keep the line that counts what is wrong as it has to be: there after the form was refused, gone when all is right. */
static ArgandResult count_wrongs(Form *form)
{
    const uint32_t count = form->refused ? wrong_fields(form) : 0;
    if (count == form->told) return ARGAND_RESULT_OK;
    ArgandText *line = NULL;
    if (count) {
        char number[16], said[512];
        snprintf(number, sizeof number, "%u", (unsigned)count);
        const ArgandResult result = argand_text_create(argand_control_allocator(&form->allocator),
                                                       say(form, NULL, count == 1 ? MSG_ONE : MSG_SOME, number, said, sizeof said), &line);
        if (result != ARGAND_RESULT_OK) return result;
    } else {
        form->refused = false;
        if (form->place == form->model.count + AT_WRONGS) form->place = form->model.count + AT_SEND;
    }
    argand_text_destroy(form->wrongs);
    form->wrongs = line;
    form->told = count;
    return ARGAND_RESULT_OK;
}

/* What the field's value is as text: a text field's text, a choice's entry, "true" or "false". */
static ArgandByteView value_text(const Field *field)
{
    if (is_text(field->kind)) return bytes_of(field->editor);
    if (field->kind == ARGAND_FORM_CHOICE) return argand_text_bytes(field->choices[field->selected]);
    return field->on ? (ArgandByteView){"true", 4} : (ArgandByteView){"false", 5};
}

/* The stock rule that the field's value breaks, with its number, or MESSAGES when it breaks none. */
static int broken_rule(const Form *form, const Field *field, char *number, size_t capacity)
{
    if (field->kind == ARGAND_FORM_TOGGLE) return field->required && !field->on ? MSG_REQUIRED : MESSAGES;
    if (!is_text(field->kind)) return MESSAGES;
    const ArgandByteView text = bytes_of(field->editor);
    const size_t length = characters(field);
    if (blank(text)) {
        if (field->required) return MSG_REQUIRED;
    } else {
        if (field->min_length && length < field->min_length) {
            snprintf(number, capacity, "%u", (unsigned)field->min_length);
            return MSG_SHORT;
        }
        if (field->kind == ARGAND_FORM_NUMBER) {
            double value;
            if (!read_number(text, &value)) return MSG_NUMBER;
            if (field->whole && !is_whole(value)) return MSG_WHOLE;
            if (field->has_minimum && value < field->minimum) {
                say_number(field->minimum, number, capacity);
                return MSG_SMALL;
            }
            if (field->has_maximum && value > field->maximum) {
                say_number(field->maximum, number, capacity);
                return MSG_LARGE;
            }
        }
    }
    if (field->max_length && length > field->max_length) {
        snprintf(number, capacity, "%u", (unsigned)field->max_length);
        return MSG_LONG;
    }
    return field->same_as && !argand_bytes_same(text, bytes_of(form->model.fields[field->same_as - 1].editor)) ? MSG_SAME : MESSAGES;
}

/* Check one field: its error is set or forgotten, and it counts as unchanged. */
static ArgandResult check_field(Form *form, uint32_t index, bool *passed)
{
    Field *field = &form->model.fields[index];
    char number[64] = "", said[512];
    *passed = false;
    field->changed = field->right = false;
    const int rule = broken_rule(form, field, number, sizeof number);
    if (rule != MESSAGES) return set_error(form, field, say(form, field->message, rule, number[0] ? number : NULL, said, sizeof said));
    if (field->check) {
        ArgandByteView message = {0};
        const ArgandResult result = field->check(field->check_user, index, value_text(field), &message);
        if (result != ARGAND_RESULT_OK) return result;
        if (message.count) return argand_utf8_validate(message, NULL) == ARGAND_RESULT_OK && one_line(message) ?
            set_error(form, field, message) : ARGAND_RESULT_INVALID_ARGUMENT;
    }
    *passed = field->right = true;
    return set_error(form, field, (ArgandByteView){0});
}

/* Whether the button that is shown has what it asks for, as far as the stock rules can say. A rule of the program's
 * own is asked only when the form is sent. */
static bool ready(const Form *form)
{
    const bool last = !form->model.stepped || form->step + 1 == form->model.steps;
    char number[64];
    for (uint32_t i = 0; i < form->model.count; ++i) {
        const Field *field = &form->model.fields[i];
        if ((last || field->step == form->step) && (field->error || broken_rule(form, field, number, sizeof number) != MESSAGES)) return false;
    }
    return true;
}

/* Check the fields of one step, or of all with NONE: the first wrong one, or NONE. */
static ArgandResult check_fields(Form *form, uint32_t step, uint32_t *wrong)
{
    *wrong = NONE;
    for (uint32_t i = 0; i < form->model.count; ++i) {
        if (step != NONE && form->model.fields[i].step != step) continue;
        bool passed;
        const ArgandResult result = check_field(form, i, &passed);
        if (result != ARGAND_RESULT_OK) return result;
        if (!passed && *wrong == NONE) *wrong = i;
    }
    if (*wrong != NONE) form->refused = true;
    return count_wrongs(form);
}

/* ---- where things are ---- */

typedef struct Geometry {
    ArgandCellSize size;
    bool above;                /* Labels stand above their fields. */
    bool mark;                 /* A mark at the right edge says where the form is scrolled to. */
    uint32_t columns;          /* Without the mark's. */
    uint32_t field_x, field_w;
    uint32_t text_w;           /* What of a text field its text has: two columns less, where there is room for its mark. */
    uint32_t gap;              /* Rows between two fields. */
    uint32_t head;             /* Rows of a step's heading. */
    uint32_t total;            /* Rows of everything. */
    uint32_t scroll;           /* Rows out at the top. */
} Geometry;

static uint32_t body_rows(const Field *field)
{
    return field->kind == ARGAND_FORM_LINES ? field->rows : 1;
}

/* The rows of a field's message in the columns of its field: all of it is to be read, so it wraps, over four rows
 * at most. */
enum { ERROR_ROWS = 4 };
static uint32_t error_rows(const Form *form, const Field *field, uint32_t width)
{
    if (!field->error) return 0;
    const ArgandConstraints wrapped = {.columns = {.min = 0, .max = width ? width : 1, .bounded = true}};
    ArgandTextLayout *layout;
    uint32_t rows = 1;
    if (argand_control_text_layout(&form->allocator, field->error, form->model.style.width, ARGAND_WRAP_WORD, wrapped, false, &layout) == ARGAND_RESULT_OK) {
        rows = argand_text_layout_size(layout).rows;
        argand_text_layout_destroy(layout);
    }
    return rows < 1 ? 1 : rows > ERROR_ROWS ? ERROR_ROWS : rows;
}

static uint32_t field_rows(const Form *form, const Field *field, const Geometry *g)
{
    return (g->above && field->label ? 1u : 0u) + body_rows(field) + error_rows(form, field, g->field_w);
}

static uint32_t label_width(const Model *model)
{
    return model->label_columns ? model->label_columns : model->widest_label;
}

static uint32_t rows_with(const Form *form, const Geometry *g, uint32_t gap)
{
    uint64_t rows = g->head;
    for (uint32_t i = 0; i < form->model.count; ++i)
        if (form->model.fields[i].step == form->step) rows += field_rows(form, &form->model.fields[i], g) + gap;
    rows += (form->wrongs ? 1 + gap : 0) + 1;      /* what is wrong, and the buttons */
    return rows > UINT32_MAX ? UINT32_MAX : (uint32_t)rows;
}

/* The first row of a shown field among all the rows. */
static uint32_t field_top(const Form *form, const Geometry *g, uint32_t index)
{
    uint64_t y = g->head;
    for (uint32_t i = 0; i < index; ++i)
        if (form->model.fields[i].step == form->step) y += field_rows(form, &form->model.fields[i], g) + g->gap;
    return y > UINT32_MAX ? UINT32_MAX : (uint32_t)y;
}

static void columns_of(const Form *form, Geometry *g, uint32_t columns)
{
    const uint32_t label = label_width(&form->model);
    g->columns = columns;
    g->above = form->model.labels_above || !label || columns < label + 2 + LEAST_FIELD;
    g->field_x = g->above ? 0 : label + 2;
    g->field_w = columns > g->field_x ? columns - g->field_x : 0;
    if (g->field_w > form->model.field_columns) g->field_w = form->model.field_columns;
    g->text_w = g->field_w >= LEAST_FIELD ? g->field_w - 2 : g->field_w;
}

/* The row of the line that counts what is wrong, among all the rows. */
static uint32_t wrongs_row(const Geometry *g) { return g->total - 2 - g->gap; }

static Geometry geometry(const Form *form, ArgandCellSize size)
{
    Geometry g = {.size = size, .head = form->model.stepped ? 2 : 0, .gap = 1};
    columns_of(form, &g, size.columns);
    g.total = rows_with(form, &g, 1);
    if (g.total > size.rows) {
        /* Closer together first; and when that is not enough, a column for the mark. */
        g.gap = 0;
        g.total = rows_with(form, &g, 0);
        if (g.total > size.rows && size.columns > 1) {
            g.mark = true;
            columns_of(form, &g, size.columns - 1);
            g.total = rows_with(form, &g, 0);
        }
    }
    const uint32_t furthest = g.total > size.rows ? g.total - size.rows : 0;
    g.scroll = form->scroll < furthest ? form->scroll : furthest;
    if (!form->roamed && size.rows) {
        /* The place in view, with its label and its error. */
        uint32_t top = g.total - 1, bottom = g.total;
        if (form->place < form->model.count) {
            top = field_top(form, &g, form->place);
            bottom = top + field_rows(form, &form->model.fields[form->place], &g);
        } else if (form->place == form->model.count + AT_WRONGS) {
            top = wrongs_row(&g);
            bottom = top + 1;
        }
        if (top < g.scroll) g.scroll = top;
        else if (bottom > g.scroll + size.rows) g.scroll = bottom - size.rows < top ? bottom - size.rows : top;
        /* The heading is seen with the first field. */
        if (g.scroll <= g.head && top == g.head && bottom <= size.rows) g.scroll = 0;
    }
    return g;
}

static ArgandCellSize node_size(const Form *form)
{
    const ArgandPlacement *placement = argand_tree_placement(form->node.tree, form->node);
    return placement ? placement->surface.bounds.size : (ArgandCellSize){0, 0};
}

static bool has_focus(const Form *form)
{
    return form->node.tree && argand_node_same(argand_tree_focus(form->node.tree), form->node);
}

/* The buttons of the last row: Back where there is a step before, then Next or the one that sends. */
typedef struct Buttons { uint32_t back_x, back_w, send_x, send_w; bool back, next; } Buttons;

static uint32_t word_columns(const Form *form, int word)
{
    ArgandTextLayout *layout;
    uint32_t columns = 0;
    if (argand_control_text_layout(&form->allocator, form->model.words[word], form->model.style.width, ARGAND_WRAP_NONE, one_row(), false, &layout) ==
        ARGAND_RESULT_OK) {
        columns = argand_text_layout_size(layout).columns;
        argand_text_layout_destroy(layout);
    }
    return columns;
}

static Buttons buttons(const Form *form, const Geometry *g)
{
    Buttons b = {.back = form->model.stepped && form->step > 0, .next = form->model.stepped && form->step + 1 < form->model.steps};
    uint32_t x = g->field_x;
    if (b.back) {
        b.back_x = x;
        b.back_w = word_columns(form, WORD_BACK) + 2;
        x += b.back_w + 1;
    }
    b.send_x = x;
    b.send_w = word_columns(form, b.next ? WORD_NEXT : WORD_SUBMIT) + 2;
    return b;
}

/* ---- paint ---- */

static bool row_seen(int64_t y, uint32_t rows)
{
    return y >= 0 && y < (int64_t)rows;
}

static ArgandResult fill_row(ArgandPaintContext *paint, uint32_t x, int64_t y, uint32_t columns, const Geometry *g, ArgandRgba color)
{
    if (!row_seen(y, g->size.rows) || !columns || !color.alpha || x >= g->columns) return ARGAND_RESULT_OK;
    if (columns > g->columns - x) columns = g->columns - x;
    return argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x, (int32_t)y}, {columns, 1}}, color);
}

static ArgandResult glyph_at(ArgandPaintContext *paint, uint32_t x, int64_t y, ArgandByteView glyph, uint32_t columns, const Geometry *g, ArgandCellStyle colors)
{
    if (!row_seen(y, g->size.rows) || x >= g->columns || columns > g->columns - x || columns > 2) return ARGAND_RESULT_OK;
    return argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)x, (int32_t)y}, glyph, (uint8_t)columns, colors);
}

static ArgandResult label_at(const Form *form, ArgandPaintContext *paint, const ArgandText *text, uint32_t x, int64_t y, uint32_t columns,
                             const Geometry *g, ArgandCellStyle colors)
{
    if (!text || !row_seen(y, g->size.rows) || x >= g->columns || !columns) return ARGAND_RESULT_OK;
    if (columns > g->columns - x) columns = g->columns - x;
    return argand_control_draw_label(&form->allocator, text, form->model.style.width, paint, x, (uint32_t)y, columns, colors);
}

/* The layout of a text field's text, borrowing it: one row, or wrapped to the field's width. */
static ArgandResult lay_out(const Form *form, const Field *field, uint32_t width, ArgandTextLayout **out)
{
    if (field->kind != ARGAND_FORM_LINES)
        return argand_control_text_layout(&form->allocator, argand_editor_text(field->editor), form->model.style.width, ARGAND_WRAP_NONE, one_row(), false, out);
    const ArgandConstraints wrapped = {.columns = {.min = 0, .max = width ? width : 1, .bounded = true}};
    return argand_control_text_layout(&form->allocator, argand_editor_text(field->editor), form->model.style.width, ARGAND_WRAP_WORD, wrapped, false, out);
}

/* Which character of a secret the caret stands before: every character is one dot. */
static uint32_t secret_index(const Field *field, size_t offset)
{
    const ArgandText *text = argand_editor_text(field->editor);
    size_t low = 0, high = argand_text_cluster_count(text);
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        ArgandTextCluster cluster;
        if (argand_text_cluster(text, middle, &cluster) != ARGAND_RESULT_OK) break;
        if (cluster.source.begin < offset) low = middle + 1;
        else high = middle;
    }
    return (uint32_t)low;
}

/* Where the caret of a text field is in its own rows and columns, and what is scrolled out so that it is seen. */
typedef struct Caret { uint32_t x, y, skip_x, skip_y; } Caret;

static Caret caret_of(const Field *field, const ArgandTextLayout *layout, uint32_t width, bool placed)
{
    Caret caret = {0};
    /* A field that does not have the form's place shows its beginning, wherever its caret was left. */
    if (!placed) return caret;
    if (field->kind == ARGAND_FORM_SECRET) {
        caret.x = secret_index(field, argand_editor_selection(field->editor).active.offset);
    } else {
        ArgandCellPoint at = {0, 0};
        if (argand_editor_caret_position(field->editor, layout, &at) == ARGAND_RESULT_OK && at.x >= 0 && at.y >= 0) {
            caret.x = (uint32_t)at.x;
            caret.y = (uint32_t)at.y;
        }
    }
    if (field->kind == ARGAND_FORM_LINES) {
        if (caret.y >= field->rows) caret.skip_y = caret.y - field->rows + 1;
        if (width && caret.x >= width) caret.x = width - 1;      /* behind a row that is full */
    } else if (width && caret.x >= width) caret.skip_x = caret.x - width + 1;
    return caret;
}

/* One glyph with these letters, and plain again. */
static ArgandResult marked_at(ArgandPaintContext *paint, uint32_t x, int64_t y, ArgandByteView glyph, uint32_t columns, const Geometry *g,
                              ArgandCellStyle colors, uint32_t letters)
{
    ArgandResult result = argand_paint_letters(paint, letters);
    if (result == ARGAND_RESULT_OK) result = glyph_at(paint, x, y, glyph, columns, g, colors);
    const ArgandResult plain = argand_paint_letters(paint, 0);
    return result == ARGAND_RESULT_OK ? plain : result;
}

/* The caret. Its colours say where it is; where there are none, the line through an empty cell and under a letter do.
 * In an empty cell that line has the colour of its ground, so that only a terminal without colours shows it. */
static ArgandResult caret_at(ArgandPaintContext *paint, uint32_t x, int64_t y, ArgandByteView glyph, uint32_t columns, const Geometry *g, ArgandCellStyle colors)
{
    const bool empty = glyph.count == 1 && glyph.data[0] == ' ';
    if (empty) colors.foreground = colors.background;
    return marked_at(paint, x, y, glyph, columns, g, colors, empty ? ARGAND_LETTERS_STRIKE | ARGAND_LETTERS_UNDERLINE : ARGAND_LETTERS_UNDERLINE);
}

/* The part of a row that nothing is written on has a line under it, as on paper: between the hint and the ground. */
static ArgandResult ruled(const Form *form, ArgandPaintContext *paint, uint32_t x, int64_t y, uint32_t from, uint32_t to, const Geometry *g, ArgandRgba ground)
{
    const ArgandRgba hint = form->model.style.hint.foreground;
    const ArgandCellStyle ink = {.foreground = !ground.alpha ? hint : (ArgandRgba){(uint8_t)((hint.red + ground.red) / 2), (uint8_t)((hint.green + ground.green) / 2),
                                                                                  (uint8_t)((hint.blue + ground.blue) / 2), hint.alpha}};
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t i = from; i < to && result == ARGAND_RESULT_OK; ++i)
        result = marked_at(paint, x + i, y, (ArgandByteView){" ", 1}, 1, g, ink, ARGAND_LETTERS_UNDERLINE);
    return result;
}

static ArgandResult paint_text(const Form *form, const Field *field, ArgandPaintContext *paint, uint32_t x, int64_t y, uint32_t width,
                               const Geometry *g, bool placed)
{
    const ArgandFormStyle *style = &form->model.style;
    const ArgandCellStyle colors = placed ? style->focused : style->field;
    const bool caret_shown = placed && has_focus(form);
    const uint32_t rows = body_rows(field);
    ArgandResult result = ARGAND_RESULT_OK;
    uint32_t ends[MAX_ROWS] = {0};      /* where what is written on each row ends */
    for (uint32_t row = 0; row < rows && result == ARGAND_RESULT_OK; ++row) result = fill_row(paint, x, y + row, g->field_w, g, colors.background);
    if (result != ARGAND_RESULT_OK || !width) return result;
    const ArgandByteView text = bytes_of(field->editor);
    if (!text.count && field->hint) {
        ArgandCellStyle faded = style->hint;
        faded.background = (ArgandRgba){0};
        const uint32_t from = caret_shown ? 1 : 0, hint = field->hint_columns < width - from ? field->hint_columns : width - from;
        if (width > from) result = label_at(form, paint, field->hint, x + from, y, width - from, g, faded);
        if (result != ARGAND_RESULT_OK) return result;
        ends[0] = from + hint;
    }
    const ArgandEditorSelection selection = argand_editor_selection(field->editor);
    const size_t from = selection.anchor.offset < selection.active.offset ? selection.anchor.offset : selection.active.offset;
    const size_t to = selection.anchor.offset < selection.active.offset ? selection.active.offset : selection.anchor.offset;
    ArgandCellStyle ink = colors, chosen = style->engaged;
    ink.background = (ArgandRgba){0};
    if (field->kind == ARGAND_FORM_SECRET) {
        const ArgandByteView dot = form->model.ascii ? (ArgandByteView){"*", 1} : (ArgandByteView){"\xe2\x80\xa2", 3};
        const uint32_t count = (uint32_t)characters(field), first = secret_index(field, from), last = secret_index(field, to);
        const Caret caret = caret_of(field, NULL, width, placed);
        for (uint32_t i = caret.skip_x; i < count && i - caret.skip_x < width && result == ARGAND_RESULT_OK; ++i) {
            const bool selected = i >= first && i < last;
            result = marked_at(paint, x + i - caret.skip_x, y, dot, 1, g, selected ? chosen : ink, selected ? ARGAND_LETTERS_BOLD : 0);
        }
        if (count) ends[0] = count - caret.skip_x < width ? count - caret.skip_x : width;
        if (result == ARGAND_RESULT_OK) result = ruled(form, paint, x, y, ends[0], width, g, colors.background);
        if (result == ARGAND_RESULT_OK && caret_shown && caret.x - caret.skip_x < width)
            result = caret_at(paint, x + caret.x - caret.skip_x, y, caret.x < count ? dot : (ArgandByteView){" ", 1}, 1, g, chosen);
        return result;
    }
    ArgandTextLayout *layout;
    result = lay_out(form, field, width, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const Caret caret = caret_of(field, layout, width, placed);
    const size_t n = argand_text_layout_cluster_count(layout);
    ArgandByteView under = {" ", 1};
    uint32_t under_columns = 1;
    for (size_t k = 0; k < n && result == ARGAND_RESULT_OK; ++k) {
        ArgandClusterView view;
        result = argand_text_layout_cluster(layout, k, &view);
        if (result != ARGAND_RESULT_OK) break;
        if (view.position.x < 0 || view.position.y < 0 || !view.glyph.count || view.columns > 2) continue;
        const uint32_t cx = (uint32_t)view.position.x, cy = (uint32_t)view.position.y;
        if (cy < caret.skip_y || cy - caret.skip_y >= rows || cx < caret.skip_x || cx - caret.skip_x >= width ||
            view.columns > width - (cx - caret.skip_x)) continue;
        if (cx == caret.x && cy == caret.y) {
            under = view.glyph;
            under_columns = view.columns;
        }
        const bool selected = view.source.begin >= from && view.source.begin < to;
        const uint32_t end = cx - caret.skip_x + view.columns;
        if (end > ends[cy - caret.skip_y]) ends[cy - caret.skip_y] = end;
        result = marked_at(paint, x + cx - caret.skip_x, y + (cy - caret.skip_y), view.glyph, view.columns, g, selected ? chosen : ink, selected ? ARGAND_LETTERS_BOLD : 0);
    }
    for (uint32_t row = 0; row < rows && result == ARGAND_RESULT_OK; ++row) result = ruled(form, paint, x, y + row, ends[row], width, g, colors.background);
    if (result == ARGAND_RESULT_OK && caret_shown && caret.x - caret.skip_x < width && caret.y - caret.skip_y < rows) {
        if (under_columns > width - (caret.x - caret.skip_x)) under = (ArgandByteView){" ", 1}, under_columns = 1;
        result = caret_at(paint, x + caret.x - caret.skip_x, y + (caret.y - caret.skip_y), under, under_columns, g, chosen);
    }
    argand_text_layout_destroy(layout);
    return result;
}

/* An empty text, a choice nobody was asked about and a switch that may stand either way are neither right nor wrong. */
static bool worth_a_mark(const Field *field)
{
    return is_text(field->kind) ? !blank(bytes_of(field->editor)) : field->required || field->check;
}

static ArgandResult paint_field(const Form *form, uint32_t index, ArgandPaintContext *paint, int64_t y, const Geometry *g)
{
    const Field *field = &form->model.fields[index];
    const ArgandFormStyle *style = &form->model.style;
    const bool placed = form->place == index;
    const ArgandCellStyle colors = placed ? style->focused : style->field;
    ArgandResult result = ARGAND_RESULT_OK;
    if (field->label) {
        /* The label goes with the place: another colour, and bold. */
        if (placed) result = argand_paint_letters(paint, ARGAND_LETTERS_BOLD);
        if (result == ARGAND_RESULT_OK)
            result = label_at(form, paint, field->label, 0, y, g->above ? g->columns : label_width(&form->model), g, placed ? style->placed : style->label);
        const ArgandResult plain = argand_paint_letters(paint, 0);
        if (result == ARGAND_RESULT_OK) result = plain;
        if (g->above) ++y;
    }
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t x = g->field_x, width = g->field_w;
    uint32_t mark_x = width;           /* where the mark of the field stands; none where that is beyond its end */
    if (is_text(field->kind)) {
        result = paint_text(form, field, paint, x, y, g->text_w, g, placed);
        mark_x = g->text_w + 1;
    } else if (field->kind == ARGAND_FORM_CHOICE) {
        /* An arrow at each side where there is another entry that way; the entry between them. */
        ArgandCellStyle ink = colors;
        ink.background = (ArgandRgba){0};
        const ArgandByteView left = form->model.ascii ? (ArgandByteView){"<", 1} : (ArgandByteView){"\xe2\x80\xb9", 3};
        const ArgandByteView right = form->model.ascii ? (ArgandByteView){">", 1} : (ArgandByteView){"\xe2\x80\xba", 3};
        const uint32_t room = width > 4 ? width - 4 : 0, shown = field->widest_choice < room ? field->widest_choice : room;
        result = fill_row(paint, x, y, shown + 4 < width ? shown + 4 : width, g, colors.background);
        if (result == ARGAND_RESULT_OK && width && field->selected > 0) result = glyph_at(paint, x, y, left, 1, g, ink);
        if (result == ARGAND_RESULT_OK && shown) result = label_at(form, paint, field->choices[field->selected], x + 2, y, shown, g, ink);
        if (result == ARGAND_RESULT_OK && width > shown + 3 && field->selected + 1 < field->choice_count)
            result = glyph_at(paint, x + shown + 3, y, right, 1, g, ink);
        mark_x = shown + 5;
    } else {
        /* A switch, its knob on the side it is on. It has a ground only while it has the place, or it would look like
         * a field to write in. */
        static const struct { const char *cells[3]; } switches[2][2] = {{{{"\xe2\x97\x8b", "\xe2\x94\x80", "\xe2\x94\x80"}}, {{"\xe2\x94\x80", "\xe2\x94\x80", "\xe2\x97\x8f"}}},
                                                                        {{{"[", " ", "]"}}, {{"[", "x", "]"}}}};
        ArgandCellStyle ink = placed ? (ArgandCellStyle){.foreground = colors.foreground} : field->on ? style->right : style->hint;
        ink.background = (ArgandRgba){0};
        if (placed) result = fill_row(paint, x, y, width < 3 ? width : 3, g, colors.background);
        for (uint32_t i = 0; i < 3 && i < width && result == ARGAND_RESULT_OK; ++i) {
            const char *const cell = switches[form->model.ascii][field->on].cells[i];
            result = glyph_at(paint, x + i, y, (ArgandByteView){cell, strlen(cell)}, 1, g, ink);
        }
        mark_x = 4;
    }
    /* What is wrong has a mark, and quietly what was looked at and is right, where there is something to be right. */
    if (result == ARGAND_RESULT_OK && mark_x < width && (field->error || (field->right && worth_a_mark(field)))) {
        const ArgandByteView mark = field->error ? (ArgandByteView){"!", 1} : form->model.ascii ? (ArgandByteView){"+", 1} : (ArgandByteView){"\xe2\x9c\x93", 3};
        ArgandCellStyle ink = field->error ? style->error : style->right;
        ink.background = (ArgandRgba){0};
        result = marked_at(paint, x + mark_x, y, mark, 1, g, ink, field->error ? ARGAND_LETTERS_BOLD : 0);
    }
    const int64_t under = y + body_rows(field);
    if (result == ARGAND_RESULT_OK && field->error && under >= 0 && under < (int64_t)g->size.rows && x < g->columns && width) {
        const uint32_t rows = error_rows(form, field, width), room = g->size.rows - (uint32_t)under;
        result = argand_control_draw_wrapped(&form->allocator, field->error, style->width, ARGAND_WRAP_WORD, paint, x, (uint32_t)under,
                                             (ArgandCellSize){width < g->columns - x ? width : g->columns - x, rows < room ? rows : room}, style->error);
    }
    return result;
}

/* An arrow at each side of what has the form's place, pointing at it. */
static ArgandResult paint_arrows(const Form *form, ArgandPaintContext *paint, uint32_t x, uint32_t width, int64_t y, const Geometry *g, ArgandCellStyle ink)
{
    const ArgandByteView left = form->model.ascii ? (ArgandByteView){">", 1} : (ArgandByteView){"\xe2\x80\xba", 3};
    const ArgandByteView right = form->model.ascii ? (ArgandByteView){"<", 1} : (ArgandByteView){"\xe2\x80\xb9", 3};
    const ArgandResult result = glyph_at(paint, x, y, left, 1, g, ink);
    return result == ARGAND_RESULT_OK ? glyph_at(paint, x + width - 1, y, right, 1, g, ink) : result;
}

static ArgandResult paint_button(const Form *form, ArgandPaintContext *paint, int word, uint32_t x, uint32_t width, int64_t y, const Geometry *g, bool placed, bool full)
{
    const ArgandCellStyle colors = placed ? form->model.style.engaged : full ? form->model.style.ready : form->model.style.button;
    ArgandCellStyle ink = colors;
    ink.background = (ArgandRgba){0};
    ArgandResult result = fill_row(paint, x, y, width, g, colors.background);
    if (result == ARGAND_RESULT_OK && width > 2) {
        if (full) result = argand_paint_letters(paint, ARGAND_LETTERS_BOLD);
        if (result == ARGAND_RESULT_OK) result = label_at(form, paint, form->model.words[word], x + 1, y, width - 2, g, ink);
        const ArgandResult plain = argand_paint_letters(paint, 0);
        if (result == ARGAND_RESULT_OK) result = plain;
        if (result == ARGAND_RESULT_OK && placed) result = paint_arrows(form, paint, x, width, y, g, ink);
    }
    return result;
}

/* "! 3 fields need a look", with a column at each side for the arrows. */
static uint32_t wrongs_columns(const Form *form, const Geometry *g)
{
    ArgandTextLayout *layout;
    uint32_t columns = 0;
    if (argand_control_text_layout(&form->allocator, form->wrongs, form->model.style.width, ARGAND_WRAP_NONE, one_row(), false, &layout) == ARGAND_RESULT_OK) {
        columns = argand_text_layout_size(layout).columns;
        argand_text_layout_destroy(layout);
    }
    const uint32_t room = g->columns > g->field_x ? g->columns - g->field_x : 0;
    return columns > UINT32_MAX - 4 || columns + 4 > room ? room : columns + 4;
}

static ArgandResult paint_wrongs(const Form *form, ArgandPaintContext *paint, const Geometry *g)
{
    const bool placed = form->place == form->model.count + AT_WRONGS;
    const int64_t y = (int64_t)wrongs_row(g) - g->scroll;
    const uint32_t x = g->field_x, width = wrongs_columns(form, g);
    ArgandCellStyle ink = placed ? form->model.style.engaged : form->model.style.error;
    ArgandResult result = fill_row(paint, x, y, width, g, ink.background);
    ink.background = (ArgandRgba){0};
    if (width < 5) return result;
    if (result == ARGAND_RESULT_OK) result = glyph_at(paint, x + 1, y, (ArgandByteView){"!", 1}, 1, g, ink);
    if (result == ARGAND_RESULT_OK) result = label_at(form, paint, form->wrongs, x + 3, y, width - 4, g, ink);
    return result == ARGAND_RESULT_OK && placed ? paint_arrows(form, paint, x, width, y, g, ink) : result;
}

static ArgandResult paint_form(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Form *form = value;
    const Model *model = &form->model;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const Geometry g = geometry(form, size);
    ArgandResult result = model->style.fill.alpha ? argand_paint_fill(paint, (ArgandCellRect){{0, 0}, size}, model->style.fill) : ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK && model->stepped) {
        /* "2 / 3" and the step's title. */
        char count[32];
        const int length = snprintf(count, sizeof count, "%u / %u", (unsigned)form->step + 1, (unsigned)model->steps);
        const int64_t y = -(int64_t)g.scroll;
        for (int i = 0; i < length && result == ARGAND_RESULT_OK; ++i)
            result = glyph_at(paint, (uint32_t)i, y, (ArgandByteView){&count[i], 1}, 1, &g, model->style.hint);
        if (result == ARGAND_RESULT_OK && g.columns > (uint32_t)length + 2)
            result = label_at(form, paint, model->titles[form->step], (uint32_t)length + 2, y, g.columns - (uint32_t)length - 2, &g, model->style.label);
    }
    for (uint32_t i = 0; i < model->count && result == ARGAND_RESULT_OK; ++i)
        if (model->fields[i].step == form->step) result = paint_field(form, i, paint, (int64_t)field_top(form, &g, i) - g.scroll, &g);
    if (result == ARGAND_RESULT_OK) {
        const Buttons b = buttons(form, &g);
        const int64_t y = (int64_t)g.total - 1 - g.scroll;
        if (form->wrongs) result = paint_wrongs(form, paint, &g);
        if (result == ARGAND_RESULT_OK && b.back)
            result = paint_button(form, paint, WORD_BACK, b.back_x, b.back_w, y, &g, form->place == model->count + AT_BACK, false);
        if (result == ARGAND_RESULT_OK)
            result = paint_button(form, paint, b.next ? WORD_NEXT : WORD_SUBMIT, b.send_x, b.send_w, y, &g, form->place == model->count + AT_SEND, ready(form));
    }
    if (result == ARGAND_RESULT_OK && g.mark) {
        /* Which of the rows are in view, at the right edge. */
        const uint32_t length = argand_control_ratio(size.rows, size.rows, g.total), thumb = length ? length : 1;
        const uint32_t top = g.total > size.rows ? argand_control_ratio(size.rows - thumb, g.scroll, g.total - size.rows) : 0;
        const ArgandByteView bar = model->ascii ? (ArgandByteView){"|", 1} : (ArgandByteView){"\xe2\x96\x90", 3};
        for (uint32_t row = top; row < top + thumb && row < size.rows && result == ARGAND_RESULT_OK; ++row)
            result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)size.columns - 1, (int32_t)row}, bar, 1, model->style.hint);
    }
    return result;
}

static ArgandResult measure_form(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)context;
    const Form *form = value;
    const Model *model = &form->model;
    const uint32_t label = label_width(model);
    uint32_t body = NATURAL_FIELD;
    for (uint32_t i = 0; i < model->count; ++i)
        if (model->fields[i].kind == ARGAND_FORM_CHOICE && model->fields[i].widest_choice + 4 > body) body = model->fields[i].widest_choice + 4;
    const uint64_t beside = (uint64_t)label + 2 + body;
    /* As wide as it likes to be, and where that is not there, as it would be in what is there. */
    const bool narrow = model->labels_above || !label || (bounds.columns.bounded && bounds.columns.max < label + 2 + LEAST_FIELD);
    const uint64_t columns = narrow ? (body > label ? body : label) : beside;
    Geometry g = {.head = model->stepped ? 2 : 0, .gap = 1, .above = narrow, .field_w = body, .text_w = body - 2};
    const ArgandCellSize natural = {columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns, rows_with(form, &g, 1)};
    *out = argand_control_fit(natural, bounds);
    return ARGAND_RESULT_OK;
}

/* ---- what a person does ---- */

static ArgandResult emit(ArgandEventContext *context, ArgandFormEventKind kind, uint32_t field)
{
    unsigned char payload[8];
    const uint32_t numbers[2] = {(uint32_t)kind, field};
    for (int i = 0; i < 8; ++i) payload[i] = (unsigned char)(numbers[i / 4] >> (8 * (i % 4)));
    return argand_event_emit(context, ARGAND_INTENT_FORM, (ArgandByteView){.data = (const char *)payload, .count = sizeof payload});
}

/* The places of the step that is shown, in the order Tab goes through them. */
static bool is_place(const Form *form, uint32_t place)
{
    const Model *model = &form->model;
    if (place < model->count) return model->fields[place].step == form->step;
    if (place == model->count + AT_WRONGS) return form->wrongs != NULL;
    if (place == model->count + AT_BACK) return model->stepped && form->step > 0;
    return place == model->count + AT_SEND;
}

static uint32_t next_place(const Form *form, uint32_t from, bool forward)
{
    const uint32_t last = form->model.count + AT_SEND;
    for (uint32_t place = from; forward ? place < last : place > 0;) {
        place = forward ? place + 1 : place - 1;
        if (is_place(form, place)) return place;
    }
    return NONE;
}

static uint32_t first_field(const Form *form, uint32_t step)
{
    for (uint32_t i = 0; i < form->model.count; ++i)
        if (form->model.fields[i].step == step) return i;
    return form->model.count + AT_SEND;
}

/* Leave the place: a field that was changed is checked. */
static ArgandResult leave(Form *form)
{
    if (form->place >= form->model.count || !form->model.fields[form->place].changed) return ARGAND_RESULT_OK;
    bool passed;
    const ArgandResult result = check_field(form, form->place, &passed);
    return result == ARGAND_RESULT_OK ? count_wrongs(form) : result;
}

static ArgandResult go_to(Form *form, uint32_t place, ArgandEventReply *reply)
{
    if (place == form->place) return ARGAND_RESULT_OK;
    const ArgandResult result = leave(form);
    if (result != ARGAND_RESULT_OK) return result;
    form->place = place;
    form->roamed = false;
    form->presses = 0;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

/* A person changed the field: what was wrong with it is forgotten, and the program is told. */
static ArgandResult changed(Form *form, uint32_t index, ArgandEventContext *context, ArgandEventReply *reply)
{
    Field *field = &form->model.fields[index];
    field->changed = true;
    field->right = false;
    form->roamed = false;
    if (field->error) {
        argand_text_destroy(field->error);
        field->error = NULL;
    }
    const ArgandResult result = count_wrongs(form);
    if (result != ARGAND_RESULT_OK) return result;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
    return emit(context, ARGAND_FORM_CHANGED, index);
}

static ArgandResult show_step(Form *form, uint32_t step, ArgandEventContext *context, ArgandEventReply *reply)
{
    form->step = step;
    form->place = first_field(form, step);
    form->scroll = 0;
    form->roamed = false;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
    return emit(context, ARGAND_FORM_STEPPED, step);
}

/* Send the form, or go on to the next step: only when what is asked passes. */
static ArgandResult send(Form *form, ArgandEventContext *context, ArgandEventReply *reply)
{
    const bool last = !form->model.stepped || form->step + 1 == form->model.steps;
    uint32_t wrong;
    const ArgandResult result = check_fields(form, last ? NONE : form->step, &wrong);
    if (result != ARGAND_RESULT_OK) return result;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
    if (wrong != NONE) {
        form->step = form->model.fields[wrong].step;
        form->place = wrong;
        form->roamed = false;
        return emit(context, ARGAND_FORM_REFUSED, wrong);
    }
    return last ? emit(context, ARGAND_FORM_SUBMITTED, NONE) : show_step(form, form->step + 1, context, reply);
}

/* From the line that counts what is wrong to the first of it, on whatever step that is. */
static ArgandResult to_wrong(Form *form, ArgandEventContext *context, ArgandEventReply *reply)
{
    for (uint32_t i = 0; i < form->model.count; ++i) {
        if (!form->model.fields[i].error) continue;
        const uint32_t step = form->model.fields[i].step, from = form->step;
        form->step = step;
        form->place = i;
        form->roamed = false;
        raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
        return step == from ? ARGAND_RESULT_OK : emit(context, ARGAND_FORM_STEPPED, step);
    }
    return ARGAND_RESULT_OK;
}

/* Press what has the form's place behind the fields. */
static ArgandResult press(Form *form, ArgandEventContext *context, ArgandEventReply *reply);

static ArgandResult back(Form *form, ArgandEventContext *context, ArgandEventReply *reply)
{
    const ArgandResult result = leave(form);
    return result == ARGAND_RESULT_OK ? show_step(form, form->step - 1, context, reply) : result;
}

static ArgandResult press(Form *form, ArgandEventContext *context, ArgandEventReply *reply)
{
    return form->place == form->model.count + AT_WRONGS ? to_wrong(form, context, reply) :
           form->place == form->model.count + AT_BACK ? back(form, context, reply) : send(form, context, reply);
}

static ArgandResult choose(Form *form, uint32_t index, uint32_t entry, ArgandEventContext *context, ArgandEventReply *reply)
{
    Field *field = &form->model.fields[index];
    if (entry >= field->choice_count || entry == field->selected) return ARGAND_RESULT_OK;
    field->selected = entry;
    return changed(form, index, context, reply);
}

/* Text, pastes and the editor's keys in a text field. What would make the text longer than the form allows is not
 * taken. */
static ArgandResult edit(Form *form, uint32_t index, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Field *field = &form->model.fields[index];
    ArgandEvent taken = *event;
    char *owned = NULL;
    ArgandResult result = ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_PASTE && argand_event_clipboard(context)) {
        result = argand_clipboard_clean(&form->allocator, field->kind != ARGAND_FORM_LINES, event->data.text, &taken.data.text, &owned);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (taken.kind == ARGAND_EVENT_TEXT || taken.kind == ARGAND_EVENT_PASTE) {
        const size_t held = bytes_of(field->editor).count, selected = argand_editor_selected_text(field->editor).count;
        if (taken.data.text.count > form->model.max_value_bytes || held - selected > form->model.max_value_bytes - taken.data.text.count) {
            argand_release(&form->allocator, owned, event->data.text.count, 1);
            reply->consume = true;
            return ARGAND_RESULT_OK;
        }
    }
    const uint64_t before = argand_editor_change_serial(field->editor);
    bool handled = false;
    result = argand_editor_input(field->editor, &taken, argand_editor_stock_keys(), &handled);
    argand_release(&form->allocator, owned, event->data.text.count, 1);
    if (result == ARGAND_RESULT_UNSUPPORTED_CAPABILITY || result == ARGAND_RESULT_INVALID_ARGUMENT) return ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK || !handled) return result;
    reply->consume = true;
    form->roamed = false;
    raise_to(reply, ARGAND_INVALIDATE_PAINT);
    return before != argand_editor_change_serial(field->editor) ? changed(form, index, context, reply) : ARGAND_RESULT_OK;
}

/* Up and Down in a field of several rows: to the row above or below, at the same column. False at its first and last
 * row, where the key leaves the field. */
static bool row_move(Form *form, Field *field, bool down, bool extend)
{
    const Geometry g = geometry(form, node_size(form));
    ArgandTextLayout *layout;
    if (!g.text_w || lay_out(form, field, g.text_w, &layout) != ARGAND_RESULT_OK) return false;
    ArgandCellPoint at = {0, 0};
    bool moved = false;
    if (argand_editor_caret_position(field->editor, layout, &at) == ARGAND_RESULT_OK) {
        const uint32_t rows = argand_text_layout_size(layout).rows;
        if (down ? (uint32_t)at.y + 1 < rows : at.y > 0) {
            at.y += down ? 1 : -1;
            moved = argand_editor_select_at(field->editor, layout, at, extend) == ARGAND_RESULT_OK;
        }
    }
    argand_text_layout_destroy(layout);
    return moved;
}

static ArgandResult key_form(Form *form, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const Model *model = &form->model;
    /* A key that is let go is nobody's. The locks are no modifiers; Shift is one that most of these keys allow. */
    if (event->data.key.state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    const bool first = event->data.key.state == ARGAND_KEY_PRESS;
    const uint32_t key = event->data.key.key, modifiers = event->data.key.modifiers & ~(uint32_t)(ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK);
    const bool shift = (modifiers & ARGAND_MOD_SHIFT) != 0, plain = !(modifiers & ~(uint32_t)ARGAND_MOD_SHIFT);
    Field *field = form->place < model->count ? &model->fields[form->place] : NULL;
    const bool lines = field && field->kind == ARGAND_FORM_LINES;
    if (key == ARGAND_KEY_TAB && plain) {
        const uint32_t to = next_place(form, form->place, !shift);
        /* At either end the key is the tree's, which goes on to the next part; the field that is left is checked. */
        if (to == NONE) {
            raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
            return leave(form);
        }
        reply->consume = true;
        return go_to(form, to, reply);
    }
    if ((key == ARGAND_KEY_UP || key == ARGAND_KEY_DOWN) && plain) {
        reply->consume = true;
        if (lines && row_move(form, field, key == ARGAND_KEY_DOWN, shift)) {
            raise_to(reply, ARGAND_INVALIDATE_PAINT);
            return ARGAND_RESULT_OK;
        }
        const uint32_t to = shift ? NONE : next_place(form, form->place, key == ARGAND_KEY_DOWN);
        return to == NONE ? ARGAND_RESULT_OK : go_to(form, to, reply);
    }
    if (key == ARGAND_KEY_ESCAPE && !modifiers) {
        reply->consume = true;
        return first ? emit(context, ARGAND_FORM_CANCELLED, NONE) : ARGAND_RESULT_OK;
    }
    if (key == ARGAND_KEY_ENTER && !(lines && plain)) {
        reply->consume = true;
        if (!first) return ARGAND_RESULT_OK;
        if (!field) return press(form, context, reply);
        /* From the last field the form is sent, or its step left; from any other field Enter goes on. */
        const uint32_t to = next_place(form, form->place, true);
        return to == NONE || to >= model->count ? send(form, context, reply) : go_to(form, to, reply);
    }
    if (!field) {
        /* On the buttons: Left and Right go from one to the other, Space presses. */
        if ((key == ARGAND_KEY_LEFT || key == ARGAND_KEY_RIGHT) && !modifiers) {
            const uint32_t to = model->count + (key == ARGAND_KEY_LEFT ? AT_BACK : AT_SEND);
            reply->consume = true;
            return is_place(form, to) ? go_to(form, to, reply) : ARGAND_RESULT_OK;
        }
        if (key == ' ' && !modifiers) {
            reply->consume = true;
            return first ? press(form, context, reply) : ARGAND_RESULT_OK;
        }
        return ARGAND_RESULT_OK;
    }
    if (field->kind == ARGAND_FORM_CHOICE) {
        if ((key == ARGAND_KEY_LEFT || key == ARGAND_KEY_RIGHT || key == ' ' || key == ARGAND_KEY_HOME || key == ARGAND_KEY_END) && !modifiers) {
            reply->consume = true;
            const uint32_t last = field->choice_count - 1;
            const uint32_t to = key == ARGAND_KEY_LEFT ? (field->selected ? field->selected - 1 : 0) : key == ARGAND_KEY_HOME ? 0 : key == ARGAND_KEY_END ? last :
                                key == ' ' ? (field->selected < last ? field->selected + 1 : 0) : (field->selected < last ? field->selected + 1 : last);
            return choose(form, form->place, to, context, reply);
        }
        return ARGAND_RESULT_OK;
    }
    if (field->kind == ARGAND_FORM_TOGGLE) {
        if (key == ' ' && !modifiers) {
            reply->consume = true;
            field->on = !field->on;
            return changed(form, form->place, context, reply);
        }
        return ARGAND_RESULT_OK;
    }
    return edit(form, form->place, context, event, reply);
}

/* What is at a cell of the form: a place, and for a text field the cell of its text. */
typedef struct Spot { uint32_t place; bool on_text; ArgandCellPoint cell; } Spot;

static Spot spot_at(const Form *form, const Geometry *g, ArgandCellPoint at)
{
    Spot spot = {.place = NONE};
    if (at.x < 0 || at.y < 0 || (uint32_t)at.x >= g->columns || (uint32_t)at.y >= g->size.rows) return spot;
    const uint32_t x = (uint32_t)at.x, y = (uint32_t)at.y + g->scroll;
    const Model *model = &form->model;
    if (y + 1 == g->total) {
        const Buttons b = buttons(form, g);
        if (b.back && x >= b.back_x && x < b.back_x + b.back_w) spot.place = model->count + AT_BACK;
        else if (x >= b.send_x && x < b.send_x + b.send_w) spot.place = model->count + AT_SEND;
        return spot;
    }
    if (form->wrongs && y == wrongs_row(g)) {
        if (x >= g->field_x && x < g->field_x + wrongs_columns(form, g)) spot.place = model->count + AT_WRONGS;
        return spot;
    }
    for (uint32_t i = 0; i < model->count; ++i) {
        const Field *field = &model->fields[i];
        if (field->step != form->step) continue;
        const uint32_t top = field_top(form, g, i), body = top + (g->above && field->label ? 1u : 0u);
        if (y < top || y >= body + body_rows(field)) continue;
        spot.place = i;
        if (is_text(field->kind) && y >= body && x >= g->field_x) {
            spot.on_text = true;
            spot.cell = (ArgandCellPoint){(int32_t)(x - g->field_x), (int32_t)(y - body)};
        }
        return spot;
    }
    return spot;
}

/* Put the caret of a text field at a cell of it, or extend the selection to there. */
static ArgandResult caret_to(Form *form, Field *field, const Geometry *g, ArgandCellPoint cell, bool extend, bool placed)
{
    if (field->kind == ARGAND_FORM_SECRET) {
        const ArgandText *text = argand_editor_text(field->editor);
        const Caret caret = caret_of(field, NULL, g->text_w, placed);
        const size_t count = argand_text_cluster_count(text), index = (size_t)cell.x + caret.skip_x < count ? (size_t)cell.x + caret.skip_x : count;
        ArgandTextCluster cluster;
        const size_t offset = index < count && argand_text_cluster(text, index, &cluster) == ARGAND_RESULT_OK ? cluster.source.begin : argand_text_bytes(text).count;
        ArgandEditorSelection selection = argand_editor_selection(field->editor);
        selection.active = (ArgandCaret){.offset = offset, .affinity = ARGAND_CARET_LEADING};
        if (!extend) selection.anchor = selection.active;
        return argand_editor_set_selection(field->editor, selection);
    }
    ArgandTextLayout *layout;
    ArgandResult result = lay_out(form, field, g->text_w, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const Caret caret = caret_of(field, layout, g->text_w, placed);
    result = argand_editor_select_at(field->editor, layout, (ArgandCellPoint){cell.x + (int32_t)caret.skip_x, cell.y + (int32_t)caret.skip_y}, extend);
    argand_text_layout_destroy(layout);
    return result;
}

static ArgandResult pointer_form(Form *form, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ArgandCellPoint at;
    if (event->kind == ARGAND_EVENT_POINTER_UP || event->kind == ARGAND_EVENT_POINTER_CANCEL) {
        if (form->dragging) reply->capture = ARGAND_CAPTURE_RELEASE;
        form->dragging = false;
        return ARGAND_RESULT_OK;
    }
    if (!argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const Geometry g = geometry(form, node_size(form));
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) {
        /* A held press selects to where the pointer is, also beyond the field's ends. */
        if (!form->dragging || form->place >= form->model.count) return ARGAND_RESULT_OK;
        Field *field = &form->model.fields[form->place];
        const uint32_t top = field_top(form, &g, form->place) + (g.above && field->label ? 1u : 0u);
        const int64_t row = (int64_t)at.y + g.scroll - top, column = (int64_t)at.x - g.field_x;
        const ArgandCellPoint cell = {(int32_t)(column < 0 ? 0 : column), (int32_t)(row < 0 ? 0 : row >= (int64_t)body_rows(field) ? (int64_t)body_rows(field) - 1 : row)};
        reply->consume = true;
        if (caret_to(form, field, &g, cell, true, true) == ARGAND_RESULT_OK) raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    }
    if (!(event->data.pointer.button & ARGAND_BUTTON_PRIMARY)) return ARGAND_RESULT_OK;
    const Spot spot = spot_at(form, &g, at);
    reply->consume = true;
    if (form->node.tree->nodes[form->node.slot].options.focusable && !has_focus(form)) reply->focus = true;
    if (spot.place == NONE) return ARGAND_RESULT_OK;
    const Model *model = &form->model;
    /* Presses close together at one cell count up: two select a word, three the line. */
    const bool here = spot.place == form->place;    /* What is seen was drawn for the place before this press. */
    const bool again = form->presses && here && at.x == form->pressed.x && at.y == form->pressed.y &&
                       event->at >= form->pressed_at && event->at - form->pressed_at <= DOUBLE_PRESS_US;
    ArgandResult result = go_to(form, spot.place, reply);
    if (result != ARGAND_RESULT_OK) return result;
    form->presses = again ? (uint8_t)(form->presses < 3 ? form->presses + 1 : 1) : 1;
    form->pressed = at;
    form->pressed_at = event->at;
    raise_to(reply, ARGAND_INVALIDATE_PAINT);
    if (spot.place >= model->count) return press(form, context, reply);
    Field *field = &model->fields[spot.place];
    if (field->kind == ARGAND_FORM_TOGGLE) {
        field->on = !field->on;
        return changed(form, spot.place, context, reply);
    }
    if (field->kind == ARGAND_FORM_CHOICE) {
        /* On the arrows, the entry before and after; anywhere else, the next one, and from the last the first. */
        const uint32_t x = (uint32_t)at.x >= g.field_x ? (uint32_t)at.x - g.field_x : 0, last = field->choice_count - 1;
        const uint32_t room = g.field_w > 4 ? g.field_w - 4 : 0, shown = field->widest_choice < room ? field->widest_choice : room;
        const uint32_t to = x < 2 ? (field->selected ? field->selected - 1 : 0) : x >= shown + 2 ? (field->selected < last ? field->selected + 1 : last) :
                            (field->selected < last ? field->selected + 1 : 0);
        return choose(form, spot.place, to, context, reply);
    }
    if (!spot.on_text) return ARGAND_RESULT_OK;
    result = caret_to(form, field, &g, spot.cell, (event->data.pointer.modifiers & ARGAND_MOD_SHIFT) != 0, here);
    if (result == ARGAND_RESULT_OK && form->presses == 2) result = argand_editor_select_word(field->editor);
    if (result == ARGAND_RESULT_OK && form->presses == 3) result = argand_editor_select_line(field->editor);
    if (result == ARGAND_RESULT_OK) {
        form->dragging = form->presses == 1;
        if (form->dragging) {
            reply->capture = ARGAND_CAPTURE_TAKE;
            reply->yield = ARGAND_PRESS_YIELDS_TWO;
        }
    }
    return result == ARGAND_RESULT_INVALID_ARGUMENT || result == ARGAND_RESULT_OUT_OF_RANGE ? ARGAND_RESULT_OK : result;
}

static ArgandResult event_form(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Form *form = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    Field *field = form->place < form->model.count ? &form->model.fields[form->place] : NULL;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_form(form, context, event, reply);
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        if (field && is_text(field->kind)) return edit(form, form->place, context, event, reply);
        if (field && field->kind == ARGAND_FORM_CHOICE && event->kind == ARGAND_EVENT_TEXT && event->data.text.count) {
            /* A letter goes to the next entry that begins with it, in either case for A to Z. */
            const ArgandByteView typed = event->data.text;
            for (uint32_t step = 1; step <= field->choice_count; ++step) {
                const uint32_t entry = (field->selected + step) % field->choice_count;
                const ArgandByteView text = argand_text_bytes(field->choices[entry]);
                bool begins = text.count >= typed.count;
                for (size_t i = 0; begins && i < typed.count; ++i) {
                    const unsigned char a = (unsigned char)text.data[i], b = (unsigned char)typed.data[i];
                    begins = a == b || ((a | 32u) == (b | 32u) && (a | 32u) >= 'a' && (a | 32u) <= 'z');
                }
                if (begins) {
                    reply->consume = true;
                    return choose(form, form->place, entry, context, reply);
                }
            }
        }
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_COPY: case ARGAND_EVENT_CUT: case ARGAND_EVENT_SELECT_ALL:
        if (field && is_text(field->kind)) {
            ArgandClipboardEdit done;
            const ArgandResult result = argand_clipboard_edit(context, field->editor, NULL, event, reply, &done);
            if (result == ARGAND_RESULT_OK && done.handled) raise_to(reply, ARGAND_INVALIDATE_PAINT);
            return result == ARGAND_RESULT_OK && done.changed ? changed(form, form->place, context, reply) : result;
        }
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: case ARGAND_EVENT_POINTER_CANCEL:
        return pointer_form(form, context, event, reply);
    case ARGAND_EVENT_WHEEL: {
        const Geometry g = geometry(form, node_size(form));
        const uint32_t furthest = g.total > g.size.rows ? g.total - g.size.rows : 0;
        const int64_t wanted = (int64_t)g.scroll + event->data.wheel.dy;
        const uint32_t to = wanted < 0 ? 0 : wanted > (int64_t)furthest ? furthest : (uint32_t)wanted;
        if (to == g.scroll) return ARGAND_RESULT_OK;
        form->scroll = to;
        form->roamed = true;
        reply->consume = true;
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    }
    case ARGAND_EVENT_FOCUS_LOSS: {
        /* The form is left: the field that was being changed is checked, as when its place moves. */
        form->dragging = false;
        raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
        return leave(form);
    }
    case ARGAND_EVENT_FOCUS_GAIN:
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_form(void *value)
{
    Form *form = value;
    const ArgandAllocator allocator = form->allocator;
    argand_text_destroy(form->wrongs);
    dispose_model(&allocator, &form->model);
    argand_release(&allocator, form, sizeof(*form), ARGAND_ALIGNMENT(Form));
}

/* A part of the form that begins in one of its rows. The words of a part that is scrolled out are not told. */
static ArgandResult tell_part(ReadingContext *context, const Geometry *g, uint32_t x, int64_t y, uint32_t columns, uint32_t rows, ReadingPart part)
{
    if (y >= (int64_t)g->size.rows || y + rows <= 0 || !columns || !rows) return ARGAND_RESULT_OK;
    part.bounds = (ArgandCellRect){{(int32_t)x, (int32_t)y}, {columns, rows}};
    return argand_reading_say(context, &part);
}

static ArgandResult tell_field(const Form *form, uint32_t index, ReadingContext *context, const Geometry *g)
{
    const Field *field = &form->model.fields[index];
    int64_t y = (int64_t)field_top(form, g, index) - g->scroll;
    if (g->above && field->label) ++y;
    ReadingPart part = {.role = ARGAND_ROLE_TEXT_FIELD, .name = argand_reading_of(field->label),
                        .state = (form->place == index ? ARGAND_READING_HIGHLIGHTED : 0) | (field->error ? ARGAND_READING_INVALID : 0)};
    if (field->kind == ARGAND_FORM_SECRET) part.state |= ARGAND_READING_SECRET;
    else if (is_text(field->kind)) part.value = bytes_of(field->editor);
    else if (field->kind == ARGAND_FORM_CHOICE) {
        part.role = ARGAND_ROLE_SELECT;
        part.value = argand_reading_of(field->choices[field->selected]);
        part.place = (size_t)field->selected + 1;
        part.places = field->choice_count;
    } else {
        part.role = ARGAND_ROLE_CHECKBOX;
        if (field->on) part.state |= ARGAND_READING_CHECKED;
    }
    const uint32_t rows = body_rows(field);
    ArgandResult result = tell_part(context, g, g->field_x, y, g->field_w, rows, part);
    argand_reading_in(context);
    if (result == ARGAND_RESULT_OK && field->hint && is_text(field->kind) && !bytes_of(field->editor).count)
        result = tell_part(context, g, g->field_x, y, g->field_w, rows, (ReadingPart){.role = ARGAND_ROLE_TEXT, .name = argand_reading_of(field->hint)});
    if (result == ARGAND_RESULT_OK && field->error)
        result = tell_part(context, g, g->field_x, y + rows, g->field_w, error_rows(form, field, g->field_w),
                           (ReadingPart){.role = ARGAND_ROLE_ALERT, .name = argand_reading_of(field->error)});
    argand_reading_out(context);
    return result;
}

static ArgandResult tell_button(const Form *form, ReadingContext *context, const Geometry *g, int word, uint32_t x, uint32_t columns, uint32_t at)
{
    return tell_part(context, g, x, (int64_t)g->total - 1 - g->scroll, columns, 1,
                     (ReadingPart){.role = ARGAND_ROLE_BUTTON, .name = argand_reading_of(form->model.words[word]),
                                   .state = form->place == form->model.count + at ? ARGAND_READING_HIGHLIGHTED : 0});
}

static ArgandResult describe_form(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Form *form = value;
    const Model *model = &form->model;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const Geometry g = geometry(form, size);
    ArgandResult result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_FORM});
    argand_reading_in(context);
    if (result == ARGAND_RESULT_OK && model->stepped)
        result = tell_part(context, &g, 0, -(int64_t)g.scroll, g.columns, 1,
                           (ReadingPart){.role = ARGAND_ROLE_TEXT, .name = argand_reading_of(model->titles[form->step]),
                                         .place = (size_t)form->step + 1, .places = model->steps});
    for (uint32_t i = 0; i < model->count && result == ARGAND_RESULT_OK; ++i)
        if (model->fields[i].step == form->step) result = tell_field(form, i, context, &g);
    if (result == ARGAND_RESULT_OK && form->wrongs)
        result = tell_part(context, &g, g.field_x, (int64_t)wrongs_row(&g) - g.scroll, wrongs_columns(form, &g), 1,
                           (ReadingPart){.role = ARGAND_ROLE_ALERT, .name = argand_reading_of(form->wrongs),
                                         .state = form->place == model->count + AT_WRONGS ? ARGAND_READING_HIGHLIGHTED : 0});
    const Buttons b = buttons(form, &g);
    if (result == ARGAND_RESULT_OK && b.back) result = tell_button(form, context, &g, WORD_BACK, b.back_x, b.back_w, AT_BACK);
    if (result == ARGAND_RESULT_OK) result = tell_button(form, context, &g, b.next ? WORD_NEXT : WORD_SUBMIT, b.send_x, b.send_w, AT_SEND);
    argand_reading_out(context);
    return result;
}

static const ArgandComponentOps form_ops = {.measure = measure_form, .layout = argand_control_leaf, .update = NULL,
                                            .paint = paint_form, .event = event_form, .dispose = dispose_form};

ArgandResult argand_form_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandFormOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    result = check_options(options);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Form *form = argand_allocate(&tree->allocator, sizeof(*form), ARGAND_ALIGNMENT(Form));
    if (!form) {
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *form = (Form){.allocator = tree->allocator};
    result = new_model(&form->allocator, options, &form->model);
    if (result == ARGAND_RESULT_OK) form->place = first_field(form, 0);
    tree->busy = false;
    ArgandNodeId node;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree, parent, &form_ops, form, mount, &node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_form(form);
        tree->busy = false;
        return result;
    }
    form->node = node;
    argand_tree_describes(tree, node, describe_form);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_form(const ArgandTree *tree, ArgandNodeId node, Form **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree, node, &form_ops, &state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

static ArgandResult form_for_change(ArgandTree *tree, ArgandNodeId node, Form **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    return get_form(tree, node, out);
}

/* Replace all the text of an editor, as one step that undo does not go behind: what a program sets is where a
 * person's changes begin. */
static ArgandResult set_text(Field *field, ArgandByteView text)
{
    const ArgandEditorSelection held = argand_editor_selection(field->editor);
    const size_t length = bytes_of(field->editor).count;
    ArgandResult result = argand_editor_set_selection(field->editor, (ArgandEditorSelection){.anchor = {.offset = 0}, .active = {.offset = length}});
    if (result == ARGAND_RESULT_OK) result = argand_editor_replace_selection(field->editor, text);
    if (result != ARGAND_RESULT_OK) {
        (void)argand_editor_set_selection(field->editor, held);
        return result;
    }
    (void)argand_editor_set_undo_limit(field->editor, 0);
    return argand_editor_set_undo_limit(field->editor, UNDO_STEPS);
}

ArgandResult argand_form_configure(ArgandTree *tree, ArgandNodeId node, const ArgandFormOptions *options)
{
    Form *form;
    ArgandResult result = form_for_change(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    Model model;
    tree->busy = true;
    result = new_model(&form->allocator, options, &model);
    const bool made = result == ARGAND_RESULT_OK;
    /* A field of the same name and kind keeps what it holds, where the new one can hold it. */
    for (uint32_t i = 0; result == ARGAND_RESULT_OK && i < model.count; ++i) {
        Field *to = &model.fields[i];
        for (uint32_t k = 0; k < form->model.count; ++k) {
            const Field *from = &form->model.fields[k];
            if (from->kind != to->kind || from->name_count != to->name_count || memcmp(from->name, to->name, to->name_count)) continue;
            if (is_text(to->kind)) {
                const ArgandByteView held = bytes_of(from->editor);
                if (held.count <= model.max_value_bytes && !argand_bytes_same(held, bytes_of(to->editor))) result = set_text(to, held);
                if (result == ARGAND_RESULT_OK) result = argand_editor_move(to->editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false);
            } else if (to->kind == ARGAND_FORM_CHOICE) {
                if (from->selected < to->choice_count) to->selected = from->selected;
            } else to->on = from->on;
            break;
        }
    }
    if (result == ARGAND_RESULT_OK) {
        dispose_model(&form->allocator, &form->model);
        form->model = model;
        argand_text_destroy(form->wrongs);
        form->wrongs = NULL;
        form->told = 0;
        form->refused = false;
        form->step = 0;
        form->place = first_field(form, 0);
        form->scroll = 0;
        form->roamed = form->dragging = false;
        form->presses = 0;
    } else if (made) dispose_model(&form->allocator, &model);
    tree->busy = false;
    return result == ARGAND_RESULT_OK ? argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT) : result;
}

ArgandResult argand_form_field(const ArgandTree *tree, ArgandNodeId node, ArgandByteView name, uint32_t *out)
{
    if (!tree || !out || (name.count && !name.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Form *form;
    const ArgandResult result = get_form(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    for (uint32_t i = 0; i < form->model.count; ++i) {
        const Field *field = &form->model.fields[i];
        if (field->name_count == name.count && !memcmp(field->name, name.data, name.count)) {
            *out = i;
            return ARGAND_RESULT_OK;
        }
    }
    return ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_form_get(const ArgandTree *tree, ArgandNodeId node, uint32_t index, ArgandFormValue *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Form *form;
    const ArgandResult result = get_form(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    if (index >= form->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    const Field *field = &form->model.fields[index];
    *out = (ArgandFormValue){.name = {field->name, field->name_count}, .kind = field->kind, .text = value_text(field),
                             .selected = field->kind == ARGAND_FORM_CHOICE ? field->selected : 0,
                             .on = field->kind == ARGAND_FORM_TOGGLE && field->on,
                             .error = field->error ? argand_text_bytes(field->error) : (ArgandByteView){0}};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_form_set(ArgandTree *tree, ArgandNodeId node, uint32_t index, const ArgandFormValue *value)
{
    Form *form;
    ArgandResult result = form_for_change(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    if (!value) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= form->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    Field *field = &form->model.fields[index];
    tree->busy = true;
    if (is_text(field->kind)) {
        if (value->text.count && !value->text.data) result = ARGAND_RESULT_INVALID_ARGUMENT;
        else if (value->text.count > form->model.max_value_bytes) result = ARGAND_RESULT_OUT_OF_RANGE;
        else if (!argand_bytes_same(value->text, bytes_of(field->editor))) result = set_text(field, value->text);
        if (result == ARGAND_RESULT_OK) result = argand_editor_move(field->editor, ARGAND_TEXT_MOVE_DOCUMENT_END, false);
    } else if (field->kind == ARGAND_FORM_CHOICE) {
        if (value->selected >= field->choice_count) result = ARGAND_RESULT_OUT_OF_RANGE;
        else field->selected = value->selected;
    } else field->on = value->on;
    if (result == ARGAND_RESULT_OK) {
        field->changed = field->right = false;
        argand_text_destroy(field->error);
        field->error = NULL;
        result = count_wrongs(form);
    }
    tree->busy = false;
    return result == ARGAND_RESULT_OK ? argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT) : result;
}

ArgandResult argand_form_set_error(ArgandTree *tree, ArgandNodeId node, uint32_t index, ArgandByteView message)
{
    Form *form;
    ArgandResult result = form_for_change(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    if (index >= form->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!one_line(message) || argand_utf8_validate(message, NULL) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    result = set_error(form, &form->model.fields[index], message);
    if (result == ARGAND_RESULT_OK && message.count) form->model.fields[index].right = false;
    if (result == ARGAND_RESULT_OK) result = count_wrongs(form);
    tree->busy = false;
    return result == ARGAND_RESULT_OK ? argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT) : result;
}

ArgandResult argand_form_check(ArgandTree *tree, ArgandNodeId node, uint32_t *wrong)
{
    Form *form;
    ArgandResult result = form_for_change(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    if (!wrong) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t first;
    tree->busy = true;
    result = check_fields(form, NONE, &first);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    *wrong = first;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_form_go(ArgandTree *tree, ArgandNodeId node, uint32_t index)
{
    Form *form;
    const ArgandResult result = form_for_change(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    if (index != NONE && index >= form->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    if (index != NONE) form->step = form->model.fields[index].step;
    form->place = index == NONE ? form->model.count + AT_SEND : index;
    form->roamed = false;
    form->presses = 0;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_form_state(const ArgandTree *tree, ArgandNodeId node, ArgandFormState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Form *form;
    const ArgandResult result = get_form(tree, node, &form);
    if (result != ARGAND_RESULT_OK) return result;
    uint32_t wrong = NONE;
    for (uint32_t i = 0; i < form->model.count && wrong == NONE; ++i)
        if (form->model.fields[i].error) wrong = i;
    *out = (ArgandFormState){.fields = form->model.count, .steps = form->model.steps, .step = form->step,
                             .place = form->place < form->model.count ? form->place : NONE, .wrong = wrong, .wrongs = wrong_fields(form), .ready = ready(form),
                             .scroll = geometry(form, node_size(form)).scroll};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_form_event_decode(ArgandIntentView intent, ArgandFormEvent *out)
{
    if (!out || intent.kind != ARGAND_INTENT_FORM || intent.payload.count != 8 || !intent.payload.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t numbers[2] = {0, 0};
    for (int i = 0; i < 8; ++i) numbers[i / 4] |= (uint32_t)(unsigned char)intent.payload.data[i] << (8 * (i % 4));
    if (numbers[0] > ARGAND_FORM_STEPPED) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandFormEvent){.kind = (ArgandFormEventKind)numbers[0], .field = numbers[1]};
    return ARGAND_RESULT_OK;
}
