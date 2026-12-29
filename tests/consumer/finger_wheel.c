/* Fingers that scroll and zoom the stock parts, from scripts of events: every choice, and a change between them. */
#include <argand/controls.h>
#include <argand/diff_view.h>
#include <argand/fingers.h>
#include <argand/lanes.h>
#include <argand/layout.h>
#include <argand/slider.h>
#include <argand/table.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define NEAR(a, b) CHECK(fabs((a) - (b)) < 1e-6)
#define BYTES(text) ((ArgandByteView){text, sizeof text - 1})

static const ArgandMountOptions interactive = {.enabled = true, .focusable = true, .hit_testable = true};
static const ArgandNodeId none;
static const ArgandFingerWheel off, one = {.scroll = ARGAND_FINGER_SCROLL_ONE}, two = {.scroll = ARGAND_FINGER_SCROLL_TWO};
static ArgandTree *tree;
static ArgandCellSize size;
static ArgandPointerKind kind = ARGAND_POINTER_FINGER;
static ArgandDispatchResult last;

static void show(void) { OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL)); OK(argand_tree_publish(tree, size)); }

static void parts(ArgandEventKind what, ArgandPointerId id, int32_t x, int32_t y, float dx, float dy)
{
    const ArgandEvent event = {.kind = what, .data.pointer = {.id = id, .position = {x, y}, .has_position = true, .kind = kind, .dx = dx, .dy = dy,
        .button = what == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
        .pressed = what == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY}};
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &last));
    show();
}
static void down(ArgandPointerId id, int32_t x, int32_t y) { parts(ARGAND_EVENT_POINTER_DOWN, id, x, y, 0, 0); }
static void move(ArgandPointerId id, int32_t x, int32_t y) { parts(ARGAND_EVENT_POINTER_MOVE, id, x, y, 0, 0); }
static void up(ArgandPointerId id, int32_t x, int32_t y) { parts(ARGAND_EVENT_POINTER_UP, id, x, y, 0, 0); }
static void cancel(ArgandPointerId id)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_CANCEL, .data.pointer_cancel = {id, ARGAND_CANCEL_HOST}};
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &last));
    show();
}
static void begin(uint32_t columns, uint32_t rows, ArgandFingerWheel wheel)
{
    size = (ArgandCellSize){columns, rows};
    kind = ARGAND_POINTER_FINGER;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_tree_set_finger_wheel(tree, wheel));
}
static void finish(void) { argand_tree_destroy(tree); tree = NULL; }

/* ---- a table ---- */

enum { ROWS = 40, COLUMNS = 6 };
static ArgandNodeId table;

static ArgandNodeId put_table(ArgandNodeId parent, bool sideways)
{
    static ArgandByteView cells[ROWS * COLUMNS];
    static ArgandTableColumn columns[COLUMNS];
    for (size_t i = 0; i < ROWS * COLUMNS; ++i) cells[i] = BYTES("cell");
    for (size_t i = 0; i < COLUMNS; ++i) columns[i] = (ArgandTableColumn){.title = BYTES("name"), .columns = 10};
    const ArgandTableOptions options = {.columns = columns, .column_count = sideways ? COLUMNS : 1, .row_count = ROWS, .cells = cells,
        .cell_count = sideways ? ROWS * COLUMNS : ROWS, .sideways = sideways, .resizable = true, .preferred_rows = 6};
    ArgandNodeId node;
    OK(argand_table_mount(tree, parent, interactive, &options, &node));
    return node;
}
static ArgandTableState state(void)
{
    ArgandTableView view;
    OK(argand_table_view(tree, table, &view));
    return view.state;
}
static void begin_table(ArgandFingerWheel wheel) { begin(20, 9, wheel); table = put_table(none, false); show(); }

static void as_before(void)
{
    /* Zero: a finger goes over the rows, nothing scrolls, and where it goes up is the press. */
    ArgandFingerWheel set;
    begin(20, 9, off);
    set = argand_tree_finger_wheel(tree);
    CHECK(set.scroll == ARGAND_FINGER_SCROLL_OFF && !set.pinch);
    table = put_table(none, false);
    show();
    down(1, 3, 6);
    move(1, 3, 3);
    up(1, 3, 3);
    CHECK(!state().first_row && state().selected == 2);
    down(1, 3, 6), down(2, 5, 6), move(1, 3, 3), move(2, 5, 3);
    CHECK(!state().first_row);
    finish();
}

static void one_finger(void)
{
    begin_table(one);
    /* The rows go with the finger: up brings the later ones. */
    down(1, 3, 6);
    move(1, 3, 5);
    CHECK(state().first_row == 1 && last.consumed && last.target.slot == table.slot);
    CHECK(!argand_tree_capture(tree, 1).tree && !argand_tree_pressed(tree).tree);
    move(1, 3, 2);
    CHECK(state().first_row == 4);
    move(1, 3, 3);
    CHECK(state().first_row == 3);
    up(1, 3, 3);
    CHECK(state().selected == ARGAND_TABLE_NONE && last.consumed);

    /* One that stays on its row is a press as ever, and one that goes a column aside as well. */
    down(1, 3, 2);
    move(1, 4, 2);
    up(1, 4, 2);
    CHECK(state().selected == 4 && state().first_row == 3);

    /* At the end nothing goes on, and it was no press for all that. */
    down(1, 3, 2);
    move(1, 3, 7);
    CHECK(!state().first_row);
    move(1, 3, 8);
    up(1, 3, 8);
    CHECK(!state().first_row && state().selected == 4);

    /* Two fingers go as far as the middle between them. */
    down(1, 3, 6), down(2, 9, 6);
    move(1, 3, 2);
    CHECK(state().first_row == 2);
    move(2, 9, 2);
    CHECK(state().first_row == 4);
    up(2, 9, 2);
    move(1, 3, 1);
    CHECK(state().first_row == 5);
    up(1, 3, 1);
    CHECK(state().selected == 4);
    finish();
}

static void parts_of_a_cell(void)
{
    begin_table(one);
    down(1, 3, 6);
    for (int i = 0; i < 3; ++i) parts(ARGAND_EVENT_POINTER_MOVE, 1, 3, i < 2 ? 6 : 5, 0, -0.25f);
    CHECK(!state().first_row);
    parts(ARGAND_EVENT_POINTER_MOVE, 1, 3, 5, 0, -0.25f);
    CHECK(state().first_row == 1);
    for (int i = 0; i < 4; ++i) parts(ARGAND_EVENT_POINTER_MOVE, 1, 3, i < 1 ? 5 : 4, 0, -0.25f);
    CHECK(state().first_row == 2);
    up(1, 3, 4);
    finish();
}

static void two_fingers(void)
{
    begin_table(two);
    down(1, 3, 6);
    move(1, 3, 3);
    CHECK(!state().first_row);
    up(1, 3, 3);
    CHECK(state().selected == 2);
    down(1, 3, 6), down(2, 9, 6);
    move(1, 3, 4), move(2, 9, 4);
    CHECK(state().first_row == 2);
    /* The one that stays does nothing until another joins it, and that one presses nothing. */
    up(2, 9, 4);
    move(1, 3, 2);
    CHECK(state().first_row == 2);
    down(3, 9, 6);
    CHECK(last.consumed && !argand_tree_capture(tree, 3).tree && !argand_tree_pressed(tree).tree);
    move(3, 9, 4);
    CHECK(state().first_row == 3);
    up(1, 3, 2), up(3, 9, 4);
    CHECK(state().selected == 2);
    /* All are up, so the next is a press again. */
    down(1, 3, 1), up(1, 3, 1);
    CHECK(state().selected == 3);
    finish();
}

static void changed_meanwhile(void)
{
    ArgandFingerWheel set;
    begin_table(one);
    down(1, 3, 6), move(1, 3, 5);
    CHECK(state().first_row == 1);
    OK(argand_tree_set_finger_wheel(tree, one));     /* The same again changes nothing. */
    move(1, 3, 4);
    CHECK(state().first_row == 2);
    OK(argand_tree_set_finger_wheel(tree, off));
    move(1, 3, 2), up(1, 3, 2);
    CHECK(state().first_row == 2 && state().selected == ARGAND_TABLE_NONE);
    /* One that is down as it is switched on goes on as it began. */
    down(1, 3, 6);
    OK(argand_tree_set_finger_wheel(tree, one));
    move(1, 3, 3), up(1, 3, 3);
    CHECK(state().first_row == 2 && state().selected == 4);
    down(1, 3, 6), move(1, 3, 5), up(1, 3, 5);
    CHECK(state().first_row == 3);
    OK(argand_tree_set_finger_wheel(tree, two));
    down(1, 3, 6), move(1, 3, 4), up(1, 3, 4);
    CHECK(state().first_row == 3 && state().selected == 6);
    set = argand_tree_finger_wheel(tree);
    CHECK(set.scroll == ARGAND_FINGER_SCROLL_TWO && !set.pinch);
    finish();
}

static void taken_away(void)
{
    begin_table(one);
    /* A finger the system takes, before it scrolls and while. */
    down(1, 3, 6), cancel(1);
    down(1, 3, 6), move(1, 3, 5), cancel(1);
    CHECK(state().first_row == 1 && state().selected == ARGAND_TABLE_NONE);
    /* All of them. */
    down(1, 3, 6), move(1, 3, 5);
    const ArgandEvent gone = {.kind = ARGAND_EVENT_HOST_CANCEL, .data.reason = ARGAND_CANCEL_HOST};
    OK(argand_tree_dispatch(tree, &gone, (ArgandByteView){0}, NULL, &last));
    down(1, 3, 2), up(1, 3, 2);
    CHECK(state().first_row == 2 && state().selected == 3);
    /* The table goes, and what comes in its place is scrolled by the next finger only. */
    down(1, 3, 6), move(1, 3, 5);
    OK(argand_tree_remove(tree, table));
    table = put_table(none, false);
    show();
    move(1, 3, 2), up(1, 3, 2);
    CHECK(!state().first_row && state().selected == ARGAND_TABLE_NONE);
    down(1, 3, 6), move(1, 3, 5), up(1, 3, 5);
    CHECK(state().first_row == 1);
    /* The tree goes with a finger down. */
    down(1, 3, 6), move(1, 3, 5);
    finish();
}

static void others_do_not(void)
{
    begin_table(one);
    for (kind = ARGAND_POINTER_UNKNOWN; kind <= ARGAND_POINTER_PEN; kind = kind == ARGAND_POINTER_MOUSE ? ARGAND_POINTER_PEN : (ArgandPointerKind)(kind + 1)) {
        down(1, 3, 6), move(1, 3, 3), up(1, 3, 3);
        CHECK(!state().first_row && state().selected == 2);
    }
    finish();
}

static void sideways(void)
{
    begin(32, 9, one);
    table = put_table(none, true);
    show();
    /* A column for every eight cells of the way, and the rows at the same time. */
    down(1, 25, 5);
    move(1, 18, 5);
    CHECK(!state().first_column);
    move(1, 17, 4);
    CHECK(state().first_column == 1 && state().first_row == 1);
    move(1, 9, 4);
    CHECK(state().first_column == 2);
    move(1, 17, 4);
    CHECK(state().first_column == 1);
    up(1, 17, 4);
    /* The end of a heading is dragged and never gives way. */
    ArgandFingerWheel both = {.scroll = ARGAND_FINGER_SCROLL_ONE, .pinch = true};
    OK(argand_tree_set_finger_wheel(tree, both));
    uint32_t widths[COLUMNS];
    down(1, 10, 0);
    move(1, 13, 4);
    up(1, 13, 4);
    OK(argand_table_widths(tree, table, widths, COLUMNS));
    CHECK(widths[1] == 13 && state().first_column == 1 && state().first_row == 1);
    /* The rest of a heading does. */
    down(1, 4, 0);
    move(1, 4, 1);
    up(1, 4, 1);
    CHECK(!state().first_row);
    finish();
}

/* ---- several parts ---- */

static double value(ArgandNodeId slider)
{
    ArgandSliderState now;
    OK(argand_slider_get(tree, slider, &now));
    return now.value;
}

static void beside_a_slider(void)
{
    static const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.grow_columns = true}};
    static const ArgandSliderOptions options = {.maximum = 20};
    ArgandNodeId box, slider;
    begin(21, 8, (ArgandFingerWheel){.scroll = ARGAND_FINGER_SCROLL_ONE, .pinch = true});
    OK(argand_box_layout_mount(tree, none, (ArgandMountOptions){.enabled = true}, &column, &box));
    OK(argand_slider_mount(tree, box, interactive, &options, &slider));
    table = put_table(box, false);
    show();
    /* One finger drags the slider while another scrolls the table, and neither takes the other's. */
    down(1, 2, 0), down(2, 3, 6);
    move(2, 3, 4);
    move(1, 9, 0);
    CHECK(value(slider) == 9 && state().first_row == 2);
    move(1, 10, 3);
    CHECK(value(slider) == 10 && state().first_row == 2);
    up(1, 10, 3), up(2, 3, 4);
    CHECK(state().selected == ARGAND_TABLE_NONE);
    /* Two on the slider are no wheel. */
    down(1, 4, 0), down(2, 8, 0), move(1, 5, 2);
    CHECK(value(slider) == 5);
    up(1, 5, 2), up(2, 8, 0);
    finish();
}

static size_t chosen(ArgandNodeId list)
{
    ArgandChoiceState now;
    OK(argand_choice_get(tree, list, &now));
    return now.selected;
}

static void lists(void)
{
    ArgandChoiceEntry entries[9];
    for (size_t i = 0; i < 9; ++i) entries[i] = (ArgandChoiceEntry){.label = BYTES("entry")};
    ArgandChoiceOptions options = {.entries = entries, .count = 9, .visible_rows = 4};
    ArgandNodeId list;
    begin(12, 4, one);
    OK(argand_choice_mount(tree, none, interactive, &options, &list));
    show();
    /* What the wheel moves is the choice, so that is what a finger moves, an entry for a row. */
    down(1, 3, 3), move(1, 3, 1);
    CHECK(chosen(list) == 2);
    move(1, 3, 0), up(1, 3, 0);
    CHECK(chosen(list) == 3);
    /* All entries in view: there is nothing to scroll, and the finger may still choose where it goes up. */
    options.count = 4;
    OK(argand_choice_configure(tree, list, &options));
    show();
    down(1, 3, 3), move(1, 3, 1);
    CHECK(argand_tree_capture(tree, 1).tree);
    up(1, 3, 1);
    CHECK(chosen(list) == 1);
    finish();
}

static void text(void)
{
    ArgandEditor *editor;
    ArgandNodeId node;
    ArgandCellSize at;
    char lines[60];
    for (size_t i = 0; i < sizeof lines; ++i) lines[i] = i % 3 == 2 ? '\n' : 'a';
    OK(argand_editor_create(NULL, (ArgandByteView){lines, sizeof lines}, NULL, &editor));
    const ArgandEditorViewOptions options = {.editor = editor, .show_caret = true};
    begin(12, 5, one);
    OK(argand_editor_view_mount(tree, none, interactive, &options, &node));
    show();
    /* One finger selects, whichever choice, and two scroll. */
    down(1, 0, 3), move(1, 2, 1);
    OK(argand_editor_view_offset(tree, node, &at));
    CHECK(!at.rows && argand_tree_capture(tree, 1).tree);
    down(2, 6, 3);
    move(1, 2, 0), move(2, 6, 2);
    OK(argand_editor_view_offset(tree, node, &at));
    CHECK(at.rows == 1 && !argand_tree_capture(tree, 1).tree && !argand_tree_capture(tree, 2).tree);
    up(1, 2, 0), up(2, 6, 2);
    finish();
    argand_editor_destroy(editor);
}

static ArgandLanesView lanes_view(ArgandNodeId node)
{
    ArgandLanesView now;
    OK(argand_lanes_view(tree, node, &now));
    return now;
}

static void zooms(void)
{
    static const ArgandLane lane[] = {{.name = {"build", 5}}};
    static const ArgandLaneMark marks[] = {{.start = 0, .end = 34}};
    static const ArgandLanesOptions options = {.lanes = lane, .lane_count = 1, .marks = marks, .mark_count = 1};
    ArgandNodeId node;
    begin(40, 6, (ArgandFingerWheel){.pinch = true});
    OK(argand_lanes_mount(tree, none, interactive, &options, &node));
    show();
    /* Five parts in four as far apart are a notch of the wheel with Control. The switch for scrolling is another. */
    down(1, 18, 1), down(2, 26, 1);
    move(2, 27, 1);
    CHECK(lanes_view(node).start == 0 && lanes_view(node).end == 34);
    move(2, 28, 1);
    ArgandLanesView now = lanes_view(node);
    NEAR(now.end - now.start, 34 / 1.25);
    move(2, 31, 1);                                 /* 13 columns apart, from 10: a notch more. */
    now = lanes_view(node);
    NEAR(now.end - now.start, 34 / 1.5625);
    move(2, 26, 1);
    now = lanes_view(node);
    NEAR(now.end - now.start, 34);
    up(1, 18, 1), up(2, 26, 1);

    /* Without it two fingers that part are no zoom. */
    OK(argand_tree_set_finger_wheel(tree, two));
    ArgandLanesState zoomed = {.start = 5, .end = 22, .selected = ARGAND_LANES_NONE, .cursor = lanes_view(node).state.cursor};
    OK(argand_lanes_set(tree, node, zoomed));
    show();
    down(1, 18, 1), down(2, 22, 1), move(1, 14, 1), move(2, 26, 1);
    now = lanes_view(node);
    NEAR(now.end - now.start, 17);
    up(1, 14, 1), up(2, 26, 1);

    /* Two fingers along the lanes take the time with them, a cell for a cell: half a unit here. */
    OK(argand_lanes_set(tree, node, zoomed));
    show();
    down(1, 20, 3), down(2, 24, 3);
    move(1, 16, 3), move(2, 20, 3);
    now = lanes_view(node);
    CHECK(now.start > 5 + 1 && now.start < 5 + 4.01);
    NEAR(now.end - now.start, 17);
    up(1, 16, 3), up(2, 20, 3);
    finish();
}

static void compared(void)
{
    static char before[600], after[600];
    ArgandDiffViewOptions options = {0};
    ArgandNodeId node;
    ArgandDiffShown now;
    size_t used = 0;
    for (int i = 0; i < 12; ++i) {
        memset(before + used, 'a' + i, 40);
        memset(after + used, 'n' + i, 40);
        used += 40;
        before[used] = after[used] = '\n';
        ++used;
    }
    options.before = (ArgandByteView){before, used};
    options.after = (ArgandByteView){after, used};
    begin(24, 6, one);
    OK(argand_diff_view_mount(tree, none, interactive, &options, &node));
    show();
    down(1, 12, 4);
    move(1, 7, 2);
    OK(argand_diff_view_shown(tree, node, &now));
    CHECK(now.state.first_row == 2 && now.state.first_column == 5);
    up(1, 7, 2);
    finish();
}

/* ---- a component of a program ---- */

typedef struct Own { ArgandPressYield yield; bool take, takes_later, uses; int wheels, ups, cancels, rows, columns; bool cells; uint32_t modifiers; ArgandCellPoint at; } Own;
static Own own;

static ArgandResult own_measure(const void *s, ArgandMeasureContext *c, ArgandConstraints b, ArgandCellSize *out) { (void)s; (void)c; (void)b; *out = (ArgandCellSize){10, 6}; return ARGAND_RESULT_OK; }
static ArgandResult own_layout(const void *s, ArgandLayoutContext *c, ArgandCellSize size_) { (void)s; (void)c; (void)size_; return ARGAND_RESULT_OK; }
static ArgandResult own_paint(const void *s, ArgandPaintContext *c, ArgandCellSize size_) { (void)s; (void)c; (void)size_; return ARGAND_RESULT_OK; }
static ArgandResult own_event(void *s, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Own *o = s;
    if (event->kind == ARGAND_EVENT_WHEEL) {
        ++o->wheels;
        o->rows += event->data.wheel.dy;
        o->columns += event->data.wheel.dx;
        o->cells = event->data.wheel.cells;
        o->modifiers = event->data.wheel.modifiers;
        CHECK(argand_event_local_position(context, &o->at));
        reply->consume = o->uses;
    }
    if ((event->kind == ARGAND_EVENT_POINTER_DOWN && o->take) || (event->kind == ARGAND_EVENT_POINTER_MOVE && o->takes_later)) {
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->yield = o->yield;
        o->takes_later = false;
    }
    o->ups += event->kind == ARGAND_EVENT_POINTER_UP;
    o->cancels += event->kind == ARGAND_EVENT_POINTER_CANCEL;
    return ARGAND_RESULT_OK;
}
static void begin_own(ArgandFingerWheel wheel, Own what, ArgandNodeId *node)
{
    static const ArgandComponentOps ops = {.measure = own_measure, .layout = own_layout, .paint = own_paint, .event = own_event};
    begin(10, 6, wheel);
    own = what;
    OK(argand_tree_mount(tree, none, &ops, &own, (ArgandMountOptions){.enabled = true, .hit_testable = true}, node));
    show();
}

static void of_a_program(void)
{
    ArgandNodeId node;
    /* One that takes nothing hears the wheel, and the press goes on while it has no use for it. */
    begin_own(one, (Own){0}, &node);
    down(1, 5, 5), move(1, 5, 3);
    CHECK(own.wheels == 1 && own.rows == 2 && own.cells && !own.modifiers && !last.consumed);
    CHECK(own.at.x == 5 && own.at.y == 3);
    up(1, 5, 3);
    CHECK(own.ups == 1 && !own.cancels);
    own = (Own){.uses = true};
    down(1, 5, 5), move(1, 1, 5);
    CHECK(own.columns == 4 && !own.rows && last.consumed);
    move(1, 1, -40), up(1, 1, -40);
    CHECK(own.rows == 45 && !own.ups);
    CHECK(own.at.x >= 0 && own.at.x < 10 && own.at.y >= 0 && own.at.y < 6);
    finish();
    /* Its press gives way as it said: to one finger, to two, or to none. */
    begin_own(one, (Own){.take = true, .yield = ARGAND_PRESS_YIELDS}, &node);
    down(1, 5, 5), move(1, 5, 4);
    CHECK(own.wheels == 1 && own.cancels == 1);
    up(1, 5, 4);
    CHECK(!own.ups);
    own = (Own){.take = true, .yield = ARGAND_PRESS_YIELDS_TWO};
    down(1, 5, 5), move(1, 5, 3);
    CHECK(!own.wheels);
    down(2, 6, 5), move(2, 6, 3);
    CHECK(own.wheels == 1 && own.cancels == 2);
    up(1, 5, 3), up(2, 6, 3);
    own = (Own){.take = true};
    down(1, 5, 5), down(2, 6, 5), move(1, 5, 1), move(2, 6, 1), up(1, 5, 1), up(2, 6, 1);
    CHECK(!own.wheels && own.ups == 2);
    /* It may take the finger later, and keep it from then on. */
    own = (Own){.takes_later = true};
    down(1, 5, 5), move(1, 6, 5), move(1, 6, 1), up(1, 6, 1);
    CHECK(!own.wheels && own.ups == 1);
    /* No such answer. */
    own = (Own){.take = true, .yield = (ArgandPressYield)3};
    const ArgandEvent press = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .has_position = true, .kind = ARGAND_POINTER_FINGER,
        .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY}};
    CHECK(argand_tree_dispatch(tree, &press, (ArgandByteView){0}, NULL, &last) == ARGAND_RESULT_INVALID_ARGUMENT);
    finish();
    /* A pinch is the wheel with Control, in notches. */
    begin_own((ArgandFingerWheel){.pinch = true}, (Own){.uses = true}, &node);
    down(1, 2, 3), down(2, 6, 3), move(2, 7, 3);
    CHECK(own.wheels == 1 && own.rows == -1 && !own.cells && own.modifiers == ARGAND_MOD_CONTROL);
    up(1, 2, 3), up(2, 7, 3);
    finish();
}

static void refused(void)
{
    ArgandFingerWheel set;
    OK(argand_tree_create(NULL, &tree));
    CHECK(argand_tree_set_finger_wheel(NULL, one) == ARGAND_RESULT_INVALID_ARGUMENT);
    set = argand_tree_finger_wheel(NULL);
    CHECK(set.scroll == ARGAND_FINGER_SCROLL_OFF && !set.pinch);
    OK(argand_tree_set_finger_wheel(tree, two));
    CHECK(argand_tree_set_finger_wheel(tree, (ArgandFingerWheel){.scroll = (ArgandFingerScroll)3}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_finger_wheel(tree, (ArgandFingerWheel){.scroll = (ArgandFingerScroll)-1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    set = argand_tree_finger_wheel(tree);
    CHECK(set.scroll == ARGAND_FINGER_SCROLL_TWO);
    finish();
}

/* No memory for the fingers: the press is refused whole, and the next one is a press. */
static bool fails;
static void *allocate(void *user, size_t bytes, size_t alignment) { (void)user; (void)alignment; return fails ? NULL : malloc(bytes); }
static void release(void *user, void *memory, size_t bytes, size_t alignment) { (void)user; (void)bytes; (void)alignment; free(memory); }

static void no_memory(void)
{
    const ArgandAllocator allocator = {.allocate = allocate, .release = release};
    size = (ArgandCellSize){20, 9};
    kind = ARGAND_POINTER_FINGER;
    OK(argand_tree_create(&allocator, &tree));
    OK(argand_tree_set_finger_wheel(tree, one));
    table = put_table(none, false);
    show();
    const ArgandEvent press = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .position = {3, 6}, .has_position = true,
        .kind = ARGAND_POINTER_FINGER, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY}};
    fails = true;
    CHECK(argand_tree_dispatch(tree, &press, (ArgandByteView){0}, NULL, &last) == ARGAND_RESULT_ALLOCATION_FAILED);
    fails = false;
    down(1, 3, 6), move(1, 3, 5), up(1, 3, 5);
    CHECK(state().first_row == 1);
    finish();
}

int main(void)
{
    as_before();
    one_finger();
    parts_of_a_cell();
    two_fingers();
    changed_meanwhile();
    taken_away();
    others_do_not();
    sideways();
    beside_a_slider();
    lists();
    text();
    zooms();
    compared();
    of_a_program();
    refused();
    no_memory();
    return 0;
}
