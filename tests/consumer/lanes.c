/* Lanes over time: what is drawn, what a person does with it, marks that come out of rows, and what is refused. */
#include <argand/lanes.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "lanes consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(array) (sizeof(array) / sizeof *(array))
#define ROW(y, wanted) row_is(tree, y, wanted, __LINE__)
#define NONE ARGAND_LANES_NONE

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandCellSize size = {40,5};
static const ArgandRgba red = {200,0,0,255}, blue = {80,80,255,255};

static ArgandByteView text(const char *value) { return (ArgandByteView){value,strlen(value)}; }

static void row_is(const ArgandTree *tree, int32_t y, const char *wanted, int line)
{
    const ArgandFrame *frame = argand_tree_frame(tree);
    const uint32_t columns = argand_frame_size(frame).columns;
    char out[1024];
    size_t count = 0, end = 0;
    for (uint32_t x = 0; x < columns; ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x,y}, &cell));
        if (cell.glyph.count) memcpy(out + count, cell.glyph.data, cell.glyph.count);
        else out[count] = ' ';
        count += cell.glyph.count ? cell.glyph.count : 1;
        if (cell.glyph.count && *cell.glyph.data != ' ') end = count;
        CHECK(count < sizeof out - 32);
    }
    if (end == strlen(wanted) && !memcmp(out, wanted, end)) return;
    fprintf(stderr, "lanes consumer line %d: row %d is\n  \"%.*s\", not\n  \"%s\"\n", line, (int)y, (int)end, out, wanted);
    exit(EXIT_FAILURE);
}

static ArgandRgba ground(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &cell));
    return cell.style.background;
}

static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

static bool send(ArgandTree *tree, ArgandEvent input)
{
    ArgandDispatchResult dispatch;
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
    return dispatch.consumed;
}

static bool key(ArgandTree *tree, uint32_t identity)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=identity,.state=ARGAND_KEY_PRESS}});
}

static bool type(ArgandTree *tree, const char *what) { return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_TEXT,.data.text=text(what)}); }

static bool pointer(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y, bool held)
{
    const bool changes = kind != ARGAND_EVENT_POINTER_MOVE;
    return send(tree, (ArgandEvent){.kind=kind,.data.pointer={.id=4,.position={x,y},.has_position=true,.button=changes ? ARGAND_BUTTON_PRIMARY : 0,
                                    .pressed=held ? ARGAND_BUTTON_PRIMARY : 0}});
}
static void press(ArgandTree *tree, int32_t x, int32_t y) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_DOWN, x, y, true)); }
static void drag(ArgandTree *tree, int32_t x, int32_t y) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_MOVE, x, y, true)); }
static void lift(ArgandTree *tree, int32_t x, int32_t y) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_UP, x, y, false)); }
static void click(ArgandTree *tree, int32_t x, int32_t y) { press(tree, x, y); lift(tree, x, y); }

static bool wheel(ArgandTree *tree, int32_t dx, int32_t dy, uint32_t modifiers)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={22,2},.dx=dx,.dy=dy,.modifiers=modifiers}});
}

static ArgandLanesEvent told(ArgandTree *tree, ArgandLanesEventKind kind, int line)
{
    ArgandEventIntentView head;
    ArgandLanesEvent decoded = {0};
    if (!argand_tree_peek_event_intent(tree, &head) || argand_lanes_event_decode(head, &decoded) != ARGAND_RESULT_OK || decoded.kind != kind) {
        fprintf(stderr, "lanes consumer line %d: told %d, not %d\n", line, (int)decoded.kind, (int)kind);
        exit(EXIT_FAILURE);
    }
    argand_tree_pop_intent(tree);
    return decoded;
}
#define TOLD(kind) told(tree, ARGAND_LANES_##kind, __LINE__)

static void nothing(const ArgandTree *tree, int line)
{
    ArgandEventIntentView head;
    if (!argand_tree_peek_event_intent(tree, &head)) return;
    fprintf(stderr, "lanes consumer line %d: something was told\n", line);
    exit(EXIT_FAILURE);
}
#define NOTHING() nothing(tree, __LINE__)

static ArgandLanesView view(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandLanesView result;
    OK(argand_lanes_view(tree, node, &result));
    return result;
}

static ArgandTree *shown(const ArgandLanesOptions *options, ArgandNodeId *out)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_lanes_mount(tree, root, interactive, options, out));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_set_focus(tree, *out));
    OK(argand_tree_publish(tree, size));
    return tree;
}

/* Names of five cells and a gap leave 34, and so many units are there: a cell is a unit. */
static const ArgandLane lanes[] = {{{"build",5},{0}},{{"test",4},{80,80,255,255}},{{"ship",4},{0}}};
static const ArgandLaneMark marks[] = {
    {.lane=1,.start=12,.end=20,.label={"unit",4}},
    {.lane=0,.start=0,.end=10,.label={"compile",7}},
    {.lane=0,.start=11,.end=13,.label={"link",4},.ground={200,0,0,255}},
    {.lane=2,.start=24,.end=24,.label={"tag",3}},
    {.lane=1,.start=22,.open=true,.label={"soak",4}},
    {.lane=2,.start=30,.end=34}};
#define LANES .lanes=lanes,.lane_count=3,.marks=marks,.mark_count=6

static void drawn(void)
{
    ArgandLanesOptions options = {LANES,.detail=true};
    ArgandNodeId node;
    ArgandTree *tree = shown(&options, &node);
    ROW(0, "      \xe2\x95\xb7""0        \xe2\x95\xb7""10       \xe2\x95\xb7""20       \xe2\x95\xb7""30");
    ROW(1, "build  compile");
    ROW(2, "test               unit      soak      \xe2\x96\xb8");
    ROW(3, "ship                          \xe2\x97\x86 tag");
    ROW(4, "");
    CHECK(same(ground(tree, 6, 1), ground(tree, 15, 1)) && !same(ground(tree, 16, 1), ground(tree, 15, 1)));   /* From 0 up to 10. */
    CHECK(same(ground(tree, 17, 1), red) && same(ground(tree, 18, 1), red) && !same(ground(tree, 19, 1), red));
    CHECK(same(ground(tree, 18, 2), blue) && same(ground(tree, 39, 2), blue) && !same(ground(tree, 26, 2), blue));
    ArgandLanesView v = view(tree, node);
    CHECK(v.start == 0 && v.end == 34 && v.first == 0 && v.last == 34 && v.lanes == 3 && v.marks == 6 && v.lines == 3 && v.visible_lines == 3);
    CHECK(v.state.start == 0 && v.state.end == 0 && v.state.selected == NONE && v.pointed == NONE);
    /* Where a mark stands. */
    bool visible;
    ArgandCellRect rect;
    OK(argand_lanes_place(tree, node, 2, &visible, &rect));
    CHECK(visible && rect.origin.x == 17 && rect.origin.y == 1 && rect.size.columns == 2 && rect.size.rows == 1);
    CHECK(argand_lanes_place(tree, node, 6, &visible, &rect) == ARGAND_RESULT_OUT_OF_RANGE);
    /* A mark that is selected, the cursor, and what the last line says of it. */
    OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=0,.has_cursor=true,.cursor=28}));
    OK(argand_tree_publish(tree, size));
    ROW(0, "      \xe2\x95\xb7""0        \xe2\x95\xb7""10       \xe2\x95\xb7""20     \xe2\x96\xbe \xe2\x95\xb7""30");
    ROW(1, "build  compile                    \xe2\x94\x82");
    ROW(3, "ship                          \xe2\x97\x86 tag");      /* It takes no letter of a label. */
    ROW(4, "unit                         12 \xe2\x80\x93 20 (8)");
    CHECK(!same(ground(tree, 18, 2), blue) && same(ground(tree, 34, 2), blue));      /* The cursor stands on the mark. */
    /* A part of it: what began before goes in at the left, and what is out is out. */
    OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=NONE,.start=5,.end=22}));
    OK(argand_tree_publish(tree, size));
    ROW(0, "      \xe2\x95\xb7""5        \xe2\x95\xb7""10       \xe2\x95\xb7""15       \xe2\x95\xb7""20");
    argand_tree_destroy(tree);
}

static void times(void)
{
    /* The axis says times, and steps by what a clock steps by. */
    static const struct { double end; bool time; const char *axis; } of[] = {
        {240, true, "\xe2\x95\xb7""0:00     \xe2\x95\xb7""1:00     \xe2\x95\xb7""2:00     \xe2\x95\xb7""3:00"},
        {4, false, "\xe2\x95\xb7""0        \xe2\x95\xb7""1        \xe2\x95\xb7""2        \xe2\x95\xb7""3"},
        {0.4, false, "\xe2\x95\xb7""0.0      \xe2\x95\xb7""0.1      \xe2\x95\xb7""0.2      \xe2\x95\xb7""0.3"},
        {4e6, false, NULL}, {1e-9, false, NULL}, {1e300, false, NULL}, {40 * 86400., true, NULL}, {1e14, true, NULL}, {0.01, true, NULL}};
    for (size_t i = 0; i < COUNT(of); ++i) {
        ArgandNodeId node;
        ArgandTree *tree = shown(&(ArgandLanesOptions){.last=of[i].end,.time=of[i].time}, &node);
        if (of[i].axis) ROW(0, of[i].axis);
        argand_tree_destroy(tree);
    }
}

static void stacked(void)
{
    static const ArgandLaneMark over[] = {{.start=0,.end=20,.label={"a",1}},{.start=5,.end=15,.label={"b",1}},{.start=6,.end=8,.label={"c",1}},
        {.start=15,.end=30,.label={"d",1}},{.start=20,.end=34,.label={"e",1}}};
    ArgandLanesOptions options = {.lanes=lanes,.lane_count=2,.marks=over,.mark_count=5,.stack=3};
    ArgandNodeId node;
    ArgandTree *tree = shown(&options, &node);
    ROW(1, "build  a                   e");
    ROW(2, "            b         d");
    ROW(3, "");                                          /* Two cells have no room for a letter and its margins. */
    ROW(4, "test");
    CHECK(view(tree, node).lines == 4);
    options.stack = 2;
    OK(argand_lanes_configure(tree, node, &options));
    CHECK(view(tree, node).lines == 3);
    options.stack = 0;
    OK(argand_lanes_configure(tree, node, &options));
    CHECK(view(tree, node).lines == 2);
    /* A click finds the one in front. */
    OK(argand_tree_publish(tree, size));
    click(tree, 12, 1);
    CHECK(TOLD(SELECTED).mark == 2 && TOLD(ACTIVATED).mark == 2);
    argand_tree_destroy(tree);
}

static void keys(void)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandLanesOptions){LANES}, &node);
    CHECK(!key(tree, ARGAND_KEY_ENTER));                   /* Nothing is selected. */
    static const struct { uint32_t key, mark; } steps[] = {
        {ARGAND_KEY_RIGHT,1},{ARGAND_KEY_RIGHT,2},{ARGAND_KEY_DOWN,0},{ARGAND_KEY_RIGHT,4},{ARGAND_KEY_DOWN,3},{ARGAND_KEY_END,5},
        {ARGAND_KEY_HOME,3},{ARGAND_KEY_UP,4},{ARGAND_KEY_UP,2},{ARGAND_KEY_LEFT,1}};
    for (size_t i = 0; i < COUNT(steps); ++i) {
        CHECK(key(tree, steps[i].key));
        const uint32_t mark = TOLD(SELECTED).mark;
        if (mark != steps[i].mark) fprintf(stderr, "step %u went to %u, not %u\n", (unsigned)i, (unsigned)mark, (unsigned)steps[i].mark);
        CHECK(mark == steps[i].mark);
        NOTHING();
    }
    CHECK(key(tree, ARGAND_KEY_LEFT) && key(tree, ARGAND_KEY_UP));       /* There is no further one, and the keys are the lanes'. */
    NOTHING();
    CHECK(key(tree, ARGAND_KEY_ENTER) && TOLD(ACTIVATED).mark == 1);
    CHECK(key(tree, ' ') && TOLD(ACTIVATED).mark == 1);
    CHECK(!key(tree, ARGAND_KEY_PAGE_UP) || !argand_tree_peek_event_intent(tree, &(ArgandEventIntentView){0}));   /* All is in view. */
    /* In, around the middle of the selected mark: 5 stays where it was. */
    CHECK(type(tree, "+"));
    ArgandLanesEvent event = TOLD(VIEWED);
    CHECK(fabs(event.start - 5 / 3.) < 1e-9 && fabs(event.end - (5 + 29 / 1.5)) < 1e-9);
    CHECK(key(tree, ARGAND_KEY_PAGE_DOWN));
    event = TOLD(VIEWED);
    CHECK(event.end == 34 && fabs(event.end - event.start - 34 / 1.5) < 1e-9);      /* Not past the end. */
    CHECK(key(tree, ARGAND_KEY_PAGE_UP) && TOLD(VIEWED).start == 0);
    CHECK(type(tree, "-") && TOLD(VIEWED).end == 34);
    CHECK(view(tree, node).state.end == 0);                /* Everything again, and what comes with it. */
    CHECK(type(tree, "-") && type(tree, "0"));
    NOTHING();
    CHECK(!type(tree, "x"));
    /* It does not end in nothing. */
    for (unsigned i = 0; i < 200; ++i) CHECK(type(tree, "="));
    while (argand_tree_peek_event_intent(tree, &(ArgandEventIntentView){0})) (void)TOLD(VIEWED);
    CHECK(view(tree, node).end > view(tree, node).start);
    OK(argand_tree_publish(tree, size));
    CHECK(type(tree, "0") && TOLD(VIEWED).end == 34);
    /* A selection that is out of view is brought in. */
    OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=NONE,.start=0,.end=8}));
    OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=5,.start=0,.end=8}));
    CHECK(view(tree, node).start == 23 && view(tree, node).end == 31);
    NOTHING();                                             /* What a program does it knows. */
    argand_tree_destroy(tree);
}

static void hands(void)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandLanesOptions){LANES,.detail=true}, &node);
    /* Pointing, without a button. */
    (void)pointer(tree, ARGAND_EVENT_POINTER_MOVE, 17, 1, false);
    CHECK(TOLD(POINTED).mark == 2 && view(tree, node).pointed == 2);
    OK(argand_tree_publish(tree, size));
    ROW(4, "link                         11 \xe2\x80\x93 13 (2)");
    (void)pointer(tree, ARGAND_EVENT_POINTER_MOVE, 18, 1, false);
    NOTHING();
    (void)pointer(tree, ARGAND_EVENT_POINTER_MOVE, 25, 1, false);
    CHECK(TOLD(POINTED).mark == NONE);
    /* A click on a mark, and one beside it. */
    click(tree, 30, 3);
    CHECK(TOLD(SELECTED).mark == 3 && TOLD(ACTIVATED).mark == 3);
    click(tree, 30, 3);
    CHECK(TOLD(ACTIVATED).mark == 3);
    click(tree, 36, 1);
    click(tree, 2, 1);                                     /* A name. */
    NOTHING();
    /* A press that ends on another mark is none. */
    press(tree, 17, 1);
    lift(tree, 17, 2);
    NOTHING();
    /* On the axis: the cursor, and never past the ends. */
    press(tree, 16, 0);
    CHECK(TOLD(CURSOR).start == 10);
    drag(tree, 20, 3);
    CHECK(TOLD(CURSOR).start == 14);
    drag(tree, 20, 2);
    NOTHING();
    drag(tree, 0, 0);
    CHECK(TOLD(CURSOR).start == 0);
    lift(tree, 0, 0);
    /* On the lanes: what is in view. All of it cannot be moved. */
    press(tree, 20, 1);
    drag(tree, 24, 1);
    lift(tree, 24, 1);
    NOTHING();
    CHECK(wheel(tree, 0, -1, ARGAND_MOD_CONTROL));         /* Around 16, which stays there. */
    ArgandLanesEvent event = TOLD(VIEWED);
    CHECK(fabs(event.start - 3.2) < 1e-9 && fabs(event.end - 30.4) < 1e-9);
    press(tree, 20, 1);
    drag(tree, 24, 1);
    event = TOLD(VIEWED);
    CHECK(event.start == 0 && fabs(event.end - 27.2) < 1e-9);
    drag(tree, 10, 1);
    event = TOLD(VIEWED);
    CHECK(event.end == 34);
    (void)send(tree, (ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=4}});
    CHECK(wheel(tree, -1, 0, 0));
    CHECK(fabs(TOLD(VIEWED).end - (34 - 2.72)) < 1e-9);
    CHECK(wheel(tree, 0, 1, ARGAND_MOD_SHIFT) && TOLD(VIEWED).end == 34);
    /* Lanes that all fit leave the wheel to what is around them. */
    CHECK(!wheel(tree, 0, 1, 0));
    OK(argand_tree_publish(tree, (ArgandCellSize){40,3}));
    CHECK(view(tree, node).visible_lines == 1);
    CHECK(wheel(tree, 0, 1, 0) && TOLD(SCROLLED).line == 1);
    CHECK(wheel(tree, 0, 5, 0) && TOLD(SCROLLED).line == 2);
    OK(argand_tree_publish(tree, (ArgandCellSize){40,3}));
    CHECK(!wheel(tree, 0, 1, 0));
    CHECK(key(tree, ARGAND_KEY_UP) && TOLD(SELECTED).mark == 4 && TOLD(SCROLLED).line == 1);
    argand_tree_destroy(tree);
}

/* ---------------------------------------------------------------- marks out of rows */

typedef struct Row { const char *lane, *start, *end, *label; } Row;

static void write_rows(ArgandRowSource *source, uint64_t first, const Row *rows, size_t count)
{
    ArgandRowCell cells[64] = {{{0},{0},{0},{0}}};
    CHECK(count * 4 <= COUNT(cells));
    for (size_t i = 0; i < count; ++i) {
        const char *const of[] = {rows[i].lane,rows[i].start,rows[i].end,rows[i].label};
        for (unsigned c = 0; c < 4; ++c) cells[i * 4 + c].text = text(of[c]);
    }
    cells[3].background = red;
    OK(argand_row_source_write(source, first, cells, count * 4));
}

static void step(ArgandTree *tree)
{
    static uint64_t now = 1;
    OK(argand_tree_tick(tree, now += 16000, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, size));
}

static void from_rows(void)
{
    static const Row rows[] = {{"build","0","10","compile"},{"deploy","12","","go"},{"test","oops","3","x"},{"test","9","3","x"},{"test","20","+","soak"},
                               {"deploy","30","34",""}};
    ArgandRowSource *source;
    ArgandNodeId node;
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=4}, &source));
    write_rows(source, 0, rows, COUNT(rows));
    ArgandLanesOptions options = {.lanes=lanes,.lane_count=2,.source=source,.follow=true,.name_columns=6};
    ArgandTree *tree = shown(&options, &node);
    ROW(1, "build  compile");
    ROW(2, "test                       soak        \xe2\x96\xb8");
    ROW(3, "depl\xe2\x80\xa6             \xe2\x97\x86 go");
    CHECK(same(ground(tree, 6, 1), red));
    ArgandLanesView v = view(tree, node);
    CHECK(v.lanes == 3 && v.marks == 6);
    CHECK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=2}) == ARGAND_RESULT_OUT_OF_RANGE);     /* A row that is no mark. */
    OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=5,.start=17,.end=34}));
    /* Later marks come: what saw the end sees it still, as much of it as before. */
    write_rows(source, 6, &(Row){"build","34","51","again"}, 1);
    CHECK(view(tree, node).last == 34);                    /* It is read in the next step. */
    step(tree);
    v = view(tree, node);
    CHECK(v.last == 51 && v.start == 34 && v.end == 51 && v.state.selected == 5 && v.marks == 7);
    /* What does not see the end stays where it is. */
    OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=5,.start=0,.end=20}));
    write_rows(source, 7, &(Row){"build","51","60","more"}, 1);
    step(tree);
    v = view(tree, node);
    CHECK(v.last == 60 && v.start == 0 && v.end == 20);
    /* Rows that go take the selection with them. */
    OK(argand_row_source_resize(source, 1));
    step(tree);
    v = view(tree, node);
    CHECK(v.marks == 1 && v.lanes == 2 && v.state.selected == NONE && v.last == 10);
    /* What a step finds unreadable leaves what is there. */
    argand_row_source_destroy(source);
    step(tree);
    v = view(tree, node);
    CHECK(!v.marks && v.lanes == 2);
    ROW(1, "build");
    argand_tree_destroy(tree);
}

static void many(void)
{
    enum { ROWS = 70000 };
    ArgandRowSource *source;
    ArgandNodeId node;
    ArgandRowCell cells[3] = {{{0},{0},{0},{0}}};
    char at[16];
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=3}, &source));
    cells[0].text = text("one");
    for (unsigned i = 0; i < ROWS; ++i) {
        snprintf(at, sizeof at, "%u", i);
        cells[1].text = text(at);
        OK(argand_row_source_write(source, i, cells, 3));
    }
    ArgandTree *tree = shown(&(ArgandLanesOptions){.source=source}, &node);
    const ArgandLanesView v = view(tree, node);
    CHECK(v.marks == 65536 && v.first == ROWS - 65536 && v.last == ROWS - 1);
    CHECK(key(tree, ARGAND_KEY_END) && TOLD(SELECTED).mark == ROWS - 65536);        /* Nothing was selected. */
    CHECK(key(tree, ARGAND_KEY_END) && TOLD(SELECTED).mark == ROWS - 1);
    argand_tree_destroy(tree);
    argand_row_source_destroy(source);
}

/* ---------------------------------------------------------------- what is refused */

static void refused(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandRowSource *narrow;
    const ArgandLane broken = {{"\xff",1},{0}};
    const ArgandLaneMark elsewhere = {.lane=3}, backwards = {.start=2,.end=1}, never = {.start=(double)NAN}, forever = {.end=(double)INFINITY},
                         two_lines = {.label={"a\nb",3}};
    ArgandLanesStyle wide = {.width={(ArgandWidthChoice)7,ARGAND_WIDTH_TWO}};
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=2}, &narrow));
    OK(argand_tree_create(NULL, &tree));
    const struct { ArgandLanesOptions options; ArgandResult result; } bad[] = {
        {{.lane_count=1},ARGAND_RESULT_INVALID_ARGUMENT}, {{.mark_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.lanes=lanes,.lane_count=1025},ARGAND_RESULT_OUT_OF_RANGE}, {{LANES,.stack=17},ARGAND_RESULT_OUT_OF_RANGE},
        {{.marks=marks,.mark_count=65537},ARGAND_RESULT_OUT_OF_RANGE},
        {{.lanes=&broken,.lane_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.lanes=lanes,.lane_count=3,.marks=&elsewhere,.mark_count=1},ARGAND_RESULT_OUT_OF_RANGE},
        {{.lanes=lanes,.lane_count=3,.marks=&backwards,.mark_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.lanes=lanes,.lane_count=3,.marks=&never,.mark_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.lanes=lanes,.lane_count=3,.marks=&forever,.mark_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.lanes=lanes,.lane_count=3,.marks=&two_lines,.mark_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.first=2,.last=1},ARGAND_RESULT_INVALID_ARGUMENT}, {{.last=(double)INFINITY},ARGAND_RESULT_INVALID_ARGUMENT},
        {{LANES,.source=narrow},ARGAND_RESULT_INVALID_ARGUMENT}, {{.source=narrow},ARGAND_RESULT_OUT_OF_RANGE},
        {{LANES,.style=&wide},ARGAND_RESULT_INVALID_ARGUMENT},
        {{LANES,.state=&(ArgandLanesState){.selected=6}},ARGAND_RESULT_OUT_OF_RANGE},
        {{LANES,.state=&(ArgandLanesState){.selected=NONE,.start=3,.end=3}},ARGAND_RESULT_INVALID_ARGUMENT},
        {{LANES,.state=&(ArgandLanesState){.selected=NONE,.cursor=(double)NAN}},ARGAND_RESULT_INVALID_ARGUMENT}};
    for (size_t i = 0; i < COUNT(bad); ++i) {
        const ArgandResult result = argand_lanes_mount(tree, root, interactive, &bad[i].options, &node);
        if (result != bad[i].result) fprintf(stderr, "case %u: %d\n", (unsigned)i, (int)result);
        CHECK(result == bad[i].result);
    }
    CHECK(argand_lanes_mount(tree, root, interactive, NULL, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_lanes_mount(tree, root, interactive, &(ArgandLanesOptions){LANES}, &node));
    CHECK(argand_lanes_configure(tree, node, &bad[7].options) == bad[7].result);
    CHECK(view(tree, node).marks == 6);                    /* It is as it was. */
    CHECK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=NONE,.start=4,.end=2}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_lanes_view(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Events that no lanes send. */
    ArgandLanesEvent out;
    const struct { uint64_t kind, which; double start, end; } events[] = {{6,0,0,0},{0,NONE,0,0},{0,(uint64_t)NONE + 1,0,0},{3,0,2,2},{4,0,(double)NAN,0}};
    for (size_t i = 0; i < COUNT(events); ++i) {
        const ArgandIntentField fields[] = {{1,{.kind=ARGAND_VALUE_U64,.as.u64=events[i].kind}},{2,{.kind=ARGAND_VALUE_U64,.as.u64=events[i].which}},
            {3,{.kind=ARGAND_VALUE_REAL,.as.real=events[i].start}},{4,{.kind=ARGAND_VALUE_REAL,.as.real=events[i].end}}};
        CHECK(argand_lanes_event_decode((ArgandEventIntentView){.intent={.kind=ARGAND_INTENT_LANES},.payload_kind=ARGAND_INTENT_FIELDS,
                                        .fields=fields,.field_count=4}, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_lanes_event_decode((ArgandEventIntentView){.intent={.kind=ARGAND_INTENT_LANES},.payload_kind=ARGAND_INTENT_FIELDS,
                                        .fields=fields,.field_count=3}, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    argand_tree_destroy(tree);
    argand_row_source_destroy(narrow);
}

/* No size is too small, and nothing in view too odd. */
static void any_size(void)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandLanesOptions){LANES,.detail=true,.stack=2,.time=true}, &node);
    static const double views[][2] = {{0,0},{-1e9,1e9},{23.999,24.001},{24,24.0000001},{100,200},{-5,0},{34,35}};
    for (size_t v = 0; v < COUNT(views); ++v) {
        OK(argand_lanes_set(tree, node, (ArgandLanesState){.selected=v % 6,.start=views[v][0],.end=views[v][1],.has_cursor=true,.cursor=24,.first_line=(uint32_t)v}));
        for (uint32_t columns = 1; columns < 24; ++columns) for (uint32_t rows = 1; rows < 7; ++rows) OK(argand_tree_publish(tree, (ArgandCellSize){columns,rows}));
    }
    argand_tree_destroy(tree);
}

/* The stock style is what no style is, and one color of it can be another. */
static void colors(void)
{
    for (int own = 0; own < 2; ++own) {
        static const ArgandLane lane = {.name={"a",1}};
        static const ArgandLaneMark mark = {.start=0,.end=10};
        ArgandLanesStyle style = argand_lanes_style_default();
        const ArgandRgba stock = style.mark;
        if (own) style.mark = red;
        ArgandNodeId node;
        ArgandTree *tree = shown(&(ArgandLanesOptions){.lanes=&lane,.lane_count=1,.marks=&mark,.mark_count=1,.bare=true,.style=own ? &style : NULL}, &node);
        CHECK(same(ground(tree, 20, 0), own ? red : stock) && !same(red, stock));
        argand_tree_destroy(tree);
    }
}

int main(void)
{
    drawn();
    times();
    stacked();
    keys();
    hands();
    from_rows();
    many();
    refused();
    colors();
    any_size();
    puts("Lanes over time: drawn, pointed at, moved, zoomed, and read out of rows.");
    return 0;
}
