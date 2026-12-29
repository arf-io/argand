/* Columns that hold more than text, cells that are selected one by one, and columns that are hidden, scrolled and pulled
 * wider where there is not room for all. */
#include <argand/scene.h>
#include <argand/table.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "table columns consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(array) (sizeof(array) / sizeof *(array))
#define ROW(y, wanted) row_is(tree, y, wanted, __LINE__)

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandRgba red = {255,0,0,255}, green = {0,200,0,255}, blue = {80,80,255,255};

static ArgandByteView text(const char *value) { return (ArgandByteView){value,strlen(value)}; }

/* One line of the frame, blanks at its end left out. */
static void row_is(const ArgandTree *tree, int32_t y, const char *wanted, int line)
{
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandCellSize size = argand_frame_size(frame);
    char out[1024];
    size_t count = 0, end = 0;
    for (uint32_t x = 0; x < size.columns; ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x,y}, &cell));
        if (cell.glyph.count) memcpy(out + count, cell.glyph.data, cell.glyph.count);
        else out[count] = ' ';
        count += cell.glyph.count ? cell.glyph.count : 1;
        if (cell.glyph.count && *cell.glyph.data != ' ') end = count;
        CHECK(count < sizeof out - 32);
    }
    if (end == strlen(wanted) && !memcmp(out, wanted, end)) return;
    fprintf(stderr, "table columns consumer line %d: row %d is\n  \"%.*s\", not\n  \"%s\"\n", line, (int)y, (int)end, out, wanted);
    exit(EXIT_FAILURE);
}

static ArgandCellStyle look(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &cell));
    return cell.style;
}

static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

static bool send(ArgandTree *tree, ArgandEvent input)
{
    ArgandDispatchResult dispatch;
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
    return dispatch.consumed;
}

static bool key(ArgandTree *tree, uint32_t identity, uint32_t modifiers)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=identity,.modifiers=modifiers,.state=ARGAND_KEY_PRESS}});
}

static bool pointer(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y)
{
    const bool changes = kind != ARGAND_EVENT_POINTER_MOVE;
    return send(tree, (ArgandEvent){.kind=kind,.data.pointer={.id=4,.position={x,y},.has_position=true,.button=changes ? ARGAND_BUTTON_PRIMARY : 0,
                                    .pressed=kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY}});
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    (void)pointer(tree, ARGAND_EVENT_POINTER_DOWN, x, y);
    (void)pointer(tree, ARGAND_EVENT_POINTER_UP, x, y);
}

static bool wheel(ArgandTree *tree, int32_t dx, int32_t dy)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={3,1},.dx=dx,.dy=dy}});
}

static ArgandTableEvent told(ArgandTree *tree, ArgandTableEventKind kind)
{
    ArgandEventIntentView head;
    ArgandTableEvent decoded;
    CHECK(argand_tree_peek_event_intent(tree, &head));
    OK(argand_table_event_decode(head, &decoded));
    CHECK(decoded.kind == kind);
    argand_tree_pop_intent(tree);
    return decoded;
}

static void told_nothing(const ArgandTree *tree)
{
    ArgandEventIntentView head;
    CHECK(!argand_tree_peek_event_intent(tree, &head));
}

static ArgandTableView view(const ArgandTree *tree, ArgandNodeId table)
{
    ArgandTableView result;
    OK(argand_table_view(tree, table, &result));
    return result;
}

static const ArgandTableStateMark states[] = {
    {{"failed",6},{"\xe2\x9c\x97",3},{255,0,0,255}}, {{"running",7},{"\xe2\x97\x8f",3},{0,200,0,255}}, {{"done",4},{0},{0}},
};

/* ---------------------------------------------------------------- what a cell holds */

static void kinds(void)
{
    static const ArgandTableColumn columns[] = {
        {.title={"State",5},.columns=10,.kind=ARGAND_TABLE_KIND_STATE}, {.title={"Up",2},.columns=10,.kind=ARGAND_TABLE_KIND_TIME},
        {.title={"Rows",4},.columns=7,.kind=ARGAND_TABLE_KIND_NUMBER}, {.title={"Load",4},.columns=5,.kind=ARGAND_TABLE_KIND_BAR,.ink={80,80,255,255}},
        {.title={"Lately",6},.columns=9,.kind=ARGAND_TABLE_KIND_SPARKLINE}};
    const ArgandByteView cells[] = {
        text("running"),text("8049"),text("1,204"),text("0.5"),text("0 1 2 3 4 5 6 7"),
        text("failed"),text("42"),text("7"),text("100%"),text("9 9 0 7"),
        text("done"),text("439449"),text("12"),text("0.28"),text("5 - 5"),
        text("paused"),text("soon"),text("n/a"),text("none"),text("no line"),
        text(""),text("-187.6"),text(""),text("-3"),text("")};
    ArgandTableOptions options = {.columns=columns,.column_count=5,.row_count=5,.cells=cells,.cell_count=COUNT(cells),.states=states,.state_count=3};
    const ArgandCellSize size = {42,6};
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    ROW(0, " State            Up   Rows Load Lately");
    ROW(1, " \xe2\x97\x8f running   2:14:09  1,204 \xe2\x96\x88\xe2\x96\x88   \xe2\x96\x81\xe2\x96\x82\xe2\x96\x83\xe2\x96\x84\xe2\x96\x85\xe2\x96\x86\xe2\x96\x87\xe2\x96\x88");
    ROW(2, " \xe2\x9c\x97 failed       0:42      7 \xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88     \xe2\x96\x88\xe2\x96\x88\xe2\x96\x81\xe2\x96\x86");
    ROW(3, " done         5d 02h     12 \xe2\x96\x88\xe2\x96\x8f        \xe2\x96\x85 \xe2\x96\x85");
    ROW(4, " paused         soon    n/a none no line");
    ROW(5, "               -3:08");
    CHECK(same(look(tree, 1, 1).foreground, green) && same(look(tree, 4, 1).foreground, green) && same(look(tree, 1, 2).foreground, red));
    CHECK(same(look(tree, 28, 1).foreground, blue));
    CHECK(same(look(tree, 1, 3).foreground, look(tree, 26, 3).foreground));   /* A state with no ink of its own. */
    /* The names of the states are their order, a time sorts by its seconds, a line by its last number, others follow. */
    static const char *const first[][5] = {
        {" \xe2\x9c\x97 failed", " \xe2\x97\x8f running", " done", " paused", ""},
        {"", " \xe2\x9c\x97 failed", " \xe2\x97\x8f running", " done", " paused"},
        {" \xe2\x9c\x97 failed", " done", " \xe2\x97\x8f running", " paused", ""},
        {"", " done", " \xe2\x97\x8f running", " \xe2\x9c\x97 failed", " paused"},
        {" done", " \xe2\x97\x8f running", " \xe2\x9c\x97 failed", " paused", ""}};
    for (uint32_t c = 0; c < 5; ++c) {
        OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_ASCENDING,c}}));
        OK(argand_tree_publish(tree, (ArgandCellSize){11,6}));
        for (int32_t y = 0; y < 5; ++y) ROW(y + 1, first[c][y]);
    }
    /* Marks for a terminal that has none of these. */
    options.ascii = true;
    options.state = &(ArgandTableState){.selected=ARGAND_TABLE_NONE};
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    ROW(1, " \xe2\x97\x8f running   2:14:09  1,204 ##   _.-=+*%#");
    argand_tree_destroy(tree);
}

static void one_cell(const char *cell, ArgandTableColumn column, uint32_t width, const char *wanted, int line)
{
    ArgandTree *tree;
    ArgandNodeId table;
    column.title = text("T");
    column.columns = width;
    const ArgandByteView bytes = text(cell);
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=&column,.column_count=1,.row_count=1,.cells=&bytes,.cell_count=1,
                          .states=states,.state_count=3}, &table));
    OK(argand_tree_publish(tree, (ArgandCellSize){width + 1,2}));
    row_is(tree, 1, wanted, line);
    argand_tree_destroy(tree);
}

static void little_room(void)
{
#define CELL(cell, width, wanted, ...) one_cell(cell, (ArgandTableColumn){__VA_ARGS__}, width, wanted, __LINE__)
    /* A time loses its small units before a digit of it is cut. */
    CELL("439449", 13, "  5d 02:04:09", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("439449", 8, "  5d 02h", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("439449", 4, "  5d", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("8049", 8, " 2:14:09", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("8049", 7, " 2h 14m", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("8049", 5, "   2h", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("187.64", 8, "  3:07.6", .kind=ARGAND_TABLE_KIND_TIME, .decimals=1);
    CELL("187.64", 6, "  3:08", .kind=ARGAND_TABLE_KIND_TIME, .decimals=1);
    CELL("59.96", 8, "  1:00.0", .kind=ARGAND_TABLE_KIND_TIME, .decimals=1);
    CELL("-0.2", 8, "    0:00", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("0", 8, "    0:00", .kind=ARGAND_TABLE_KIND_TIME);
    CELL("4e15", 9, "     4e15", .kind=ARGAND_TABLE_KIND_TIME);
    /* A bar from a minimum to a maximum. What lies outside is empty or full. */
    CELL("-5", 5, " \xe2\x96\x88\xe2\x96\x88", .kind=ARGAND_TABLE_KIND_BAR, .minimum=-10, .maximum=0);
    CELL("40", 5, " \xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88", .kind=ARGAND_TABLE_KIND_BAR, .minimum=-10, .maximum=0);
    CELL("-40", 5, "", .kind=ARGAND_TABLE_KIND_BAR, .minimum=-10, .maximum=0);
    CELL("3", 5, " \xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88", .kind=ARGAND_TABLE_KIND_BAR, .minimum=3, .maximum=3);
    /* A line shows the last numbers there is room for, over its own range or the column's. */
    CELL("90 1 2 3 4", 5, " \xe2\x96\x81\xe2\x96\x83\xe2\x96\x86\xe2\x96\x88", .kind=ARGAND_TABLE_KIND_SPARKLINE);
    CELL("  0  7 ", 5, "   \xe2\x96\x81\xe2\x96\x84", .kind=ARGAND_TABLE_KIND_SPARKLINE, .maximum=16);
    /* The mark of a state stands alone before it is cut off. */
    CELL("running", 4, " \xe2\x97\x8f", .kind=ARGAND_TABLE_KIND_STATE);
    CELL("running", 7, " \xe2\x97\x8f run\xe2\x80\xa6", .kind=ARGAND_TABLE_KIND_STATE);
#undef CELL
}

/* ---------------------------------------------------------------- which columns there is room for */

static const ArgandTableColumn wide[] = {{.title={"Name",4},.least=6},{.title={"Kind",4},.columns=6,.hide=3},
    {.title={"Size",4},.columns=6,.hide=1},{.title={"Owner",5},.columns=7,.hide=3},{.title={"Age",3},.columns=4}};
static const ArgandByteView files[] = {{"a.txt",5},{"text",4},{"12",2},{"anna",4},{"1d",2},
                                       {"b.png",5},{"image",5},{"900",3},{"bert",4},{"3d",2}};

static void hidden(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    uint32_t widths[5];
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=wide,.column_count=5,.row_count=2,.cells=files,.cell_count=10}, &table));
    OK(argand_table_widths(tree, table, widths, 5));
    for (unsigned i = 0; i < 5; ++i) CHECK(!widths[i]);     /* Nothing was drawn yet. */
    OK(argand_tree_publish(tree, (ArgandCellSize){34,3}));
    ROW(0, " Name      Kind  Size  Owner  Age");
    OK(argand_tree_publish(tree, (ArgandCellSize){30,3}));
    ROW(0, " Name  Kind  Size  Owner  Age");
    /* The last of the greatest goes first. */
    OK(argand_tree_publish(tree, (ArgandCellSize){29,3}));
    ROW(0, " Name        Kind  Size  Age");
    ROW(2, " b.png       image 900   3d");
    OK(argand_tree_publish(tree, (ArgandCellSize){22,3}));
    ROW(0, " Name       Size  Age");
    OK(argand_table_widths(tree, table, widths, 5));
    CHECK(widths[0] == 11 && !widths[1] && widths[2] == 6 && !widths[3] && widths[4] == 4);
    OK(argand_tree_publish(tree, (ArgandCellSize){16,3}));
    ROW(0, " Name       Age");
    /* What always stays is cut when even that does not fit. */
    OK(argand_tree_publish(tree, (ArgandCellSize){9,3}));
    ROW(0, " Name  A");
    OK(argand_tree_publish(tree, (ArgandCellSize){34,3}));
    ROW(1, " a.txt     text  12    anna   1d");
    /* A click finds the column that is there. */
    OK(argand_tree_publish(tree, (ArgandCellSize){22,3}));
    click(tree, 13, 0);
    CHECK(told(tree, ARGAND_TABLE_SORTED).index == 2);
    CHECK(argand_table_widths(tree, table, widths, 6) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_table_widths(tree, table, NULL, 1) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_table_widths(tree, table, NULL, 0));
    argand_tree_destroy(tree);
}

/* `least` where nothing is hidden: what one column needs is taken from the shares of the others. */
static void shares(void)
{
    static const ArgandTableColumn three[] = {{.title={"A",1},.least=12},{.title={"B",1}},{.title={"C",1}}};
    static const uint32_t wanted[][4] = {{31,12,9,9},{41,14,13,13},{13,12,0,0},{9,8,0,0}};
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=three,.column_count=3}, &table));
    for (unsigned i = 0; i < COUNT(wanted); ++i) {
        uint32_t widths[3];
        OK(argand_tree_publish(tree, (ArgandCellSize){wanted[i][0],3}));
        OK(argand_table_widths(tree, table, widths, 3));
        CHECK(!memcmp(widths, &wanted[i][1], sizeof widths));
    }
    argand_tree_destroy(tree);
}

static void sideways(void)
{
    static const ArgandTableColumn columns[] = {{.title={"Name",4},.columns=6},{.title={"One",3},.columns=6},{.title={"Two",3},.columns=6},
        {.title={"Three",5}},{.title={"Four",4},.columns=6}};
    ArgandTableOptions options = {.columns=columns,.column_count=5,.row_count=2,.cells=files,.cell_count=10,.sideways=true,.pinned_columns=1};
    const ArgandCellSize size = {19,3};
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_set_focus(tree, table));
    ROW(0, " Name  One   Two");
    CHECK(key(tree, ARGAND_KEY_RIGHT, 0));
    CHECK(told(tree, ARGAND_TABLE_MOVED_SIDEWAYS).index == 1);
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  Two   Three");       /* As wide as its title, and the gap. */
    ROW(1, " a.txt 12    anna");
    CHECK(wheel(tree, 3, 0));
    CHECK(told(tree, ARGAND_TABLE_MOVED_SIDEWAYS).index == 2);
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  Three Four");
    CHECK(!wheel(tree, 1, 0) && !key(tree, ARGAND_KEY_RIGHT, 0));     /* The last one is seen. */
    told_nothing(tree);
    CHECK(wheel(tree, -1, 0));
    (void)told(tree, ARGAND_TABLE_MOVED_SIDEWAYS);
    /* With room for all nothing is scrolled off, and the place is kept for when there is less again. */
    OK(argand_tree_publish(tree, (ArgandCellSize){40,3}));
    ROW(0, " Name  One   Two   Three          Four");
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  Two   Three");
    /* A state may ask for too much. */
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.first_column=5}));
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  Three Four");
    CHECK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.first_column=6}) == ARGAND_RESULT_OUT_OF_RANGE);
    /* A column wider than the table can still be reached. */
    OK(argand_tree_publish(tree, (ArgandCellSize){8,3}));
    ROW(0, " Name  F");
    options.sideways = false;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  One   Two");
    CHECK(!key(tree, ARGAND_KEY_RIGHT, 0) && !wheel(tree, 1, 0));
    argand_tree_destroy(tree);
}

/* ---------------------------------------------------------------- one cell at a time */

static void cells(void)
{
    static const ArgandTableColumn columns[] = {{.title={"Name",4},.columns=6},{.title={"One",3},.columns=6},{.title={"Two",3},.columns=6},
        {.title={"Three",5},.columns=6},{.title={"Four",4},.columns=6}};
    const ArgandCellSize size = {19,3};
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=columns,.column_count=5,.row_count=2,.cells=files,.cell_count=10,
                          .sideways=true,.pinned_columns=1,.select_cells=true}, &table));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_set_focus(tree, table));
    click(tree, 8, 2);
    ArgandTableEvent event = told(tree, ARGAND_TABLE_SELECTED);
    CHECK(event.index == 1 && event.column == 1);
    OK(argand_tree_publish(tree, size));
    ROW(2, ">b.png image 900");
    const ArgandRgba plain = look(tree, 2, 2).background, chosen = look(tree, 8, 2).background;
    CHECK(!same(plain, chosen) && same(look(tree, 12, 2).background, chosen) && same(look(tree, 13, 2).background, plain));
    CHECK(same(look(tree, 8, 1).background, plain));
    /* A row that is selected in another column is news, the same cell is not. */
    CHECK(key(tree, ARGAND_KEY_RIGHT, 0));
    event = told(tree, ARGAND_TABLE_SELECTED);
    CHECK(event.index == 1 && event.column == 2);
    click(tree, 14, 2);
    told_nothing(tree);
    CHECK(key(tree, ARGAND_KEY_RIGHT, 0) && key(tree, ARGAND_KEY_RIGHT, 0));
    (void)told(tree, ARGAND_TABLE_SELECTED);
    CHECK(told(tree, ARGAND_TABLE_SELECTED).column == 4);
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  Three Four");           /* It is brought into view. */
    CHECK(key(tree, ARGAND_KEY_RIGHT, 0));  /* The table has the keys, also at its end. */
    told_nothing(tree);
    CHECK(key(tree, ARGAND_KEY_UP, 0));
    event = told(tree, ARGAND_TABLE_SELECTED);
    CHECK(event.index == 0 && event.column == 4);
    for (unsigned i = 0; i < 3; ++i) CHECK(key(tree, ARGAND_KEY_LEFT, 0));
    for (unsigned i = 0; i < 3; ++i) (void)told(tree, ARGAND_TABLE_SELECTED);
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  One   Two");
    CHECK(view(tree, table).state.column == 1);
    CHECK(key(tree, ARGAND_KEY_ENTER, 0));    /* It sorts by the column of the cell. */
    CHECK(told(tree, ARGAND_TABLE_SORTED).index == 1);
    CHECK(view(tree, table).state.column == 1 && view(tree, table).state.selected == ARGAND_TABLE_NONE);
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=0,.column=4}));
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name  Three Four");
    CHECK(argand_table_set(tree, table, (ArgandTableState){.selected=0,.column=5}) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
}

/* ---------------------------------------------------------------- pulled wider */

static void resized(void)
{
    ArgandTableColumn columns[] = {{.title={"Name",4},.columns=6},{.title={"Kind",4},.columns=6},{.title={"Size",4}},
        {.title={"Owner",5},.columns=6},{.title={"Age",3},.columns=6}};
    ArgandTableOptions options = {.columns=columns,.column_count=5,.row_count=2,.cells=files,.cell_count=10,.resizable=true,.ascii=true};
    const ArgandCellSize size = {40,3};
    ArgandTree *tree;
    ArgandNodeId table;
    uint32_t widths[5];
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name |Kind |Size          |Owner|Age  |");
    CHECK(pointer(tree, ARGAND_EVENT_POINTER_DOWN, 6, 0));
    told_nothing(tree);
    CHECK(pointer(tree, ARGAND_EVENT_POINTER_MOVE, 9, 1));
    ArgandTableEvent event = told(tree, ARGAND_TABLE_RESIZED);
    CHECK(event.index == 0 && event.width == 9);
    OK(argand_tree_publish(tree, size));
    ROW(0, " Name    |Kind |Size       |Owner|Age  |");
    CHECK(pointer(tree, ARGAND_EVENT_POINTER_MOVE, 9, 2));
    told_nothing(tree);
    CHECK(pointer(tree, ARGAND_EVENT_POINTER_MOVE, 0, 0));      /* It never goes away. */
    CHECK(told(tree, ARGAND_TABLE_RESIZED).width == 2);
    CHECK(pointer(tree, ARGAND_EVENT_POINTER_UP, 7, 0));
    CHECK(told(tree, ARGAND_TABLE_RESIZED).width == 7);
    told_nothing(tree);                                         /* A drag is no click on the heading. */
    /* Its new width stays while the column is configured as it was, and goes with that. */
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    OK(argand_table_widths(tree, table, widths, 5));
    CHECK(widths[0] == 7);
    columns[0].columns = 8;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    OK(argand_table_widths(tree, table, widths, 5));
    CHECK(widths[0] == 8 && widths[2] == 13);
    /* One that shares the width has its own from the first pull on, and a program can give and take it. */
    OK(argand_table_resize(tree, table, 2, 5));
    OK(argand_tree_publish(tree, size));
    OK(argand_table_widths(tree, table, widths, 5));
    CHECK(widths[2] == 5);
    told_nothing(tree);
    OK(argand_table_resize(tree, table, 2, 0));
    OK(argand_tree_publish(tree, size));
    OK(argand_table_widths(tree, table, widths, 5));
    CHECK(widths[2] == 13);
    CHECK(argand_table_resize(tree, table, 5, 3) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_table_resize(NULL, table, 0, 3) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* The rest of a heading still sorts, and a pull that is broken off leaves what it did. */
    click(tree, 3, 0);
    (void)told(tree, ARGAND_TABLE_SORTED);
    CHECK(pointer(tree, ARGAND_EVENT_POINTER_DOWN, 8, 0) && pointer(tree, ARGAND_EVENT_POINTER_MOVE, 10, 0));
    CHECK(told(tree, ARGAND_TABLE_RESIZED).width == 10);
    (void)send(tree, (ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=4}});
    (void)send(tree, (ArgandEvent){.kind=ARGAND_EVENT_POINTER_MOVE,.data.pointer={.id=4,.position={14,0},.has_position=true}});
    told_nothing(tree);
    /* From the keyboard, with a cell selected. */
    options.select_cells = true;
    options.state = &(ArgandTableState){.selected=0,.column=1};
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_set_focus(tree, table));
    CHECK(key(tree, ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT));
    event = told(tree, ARGAND_TABLE_RESIZED);
    CHECK(event.index == 1 && event.width == 7);
    options.resizable = false;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    CHECK(!key(tree, ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT));
    argand_tree_destroy(tree);
}

/* ---------------------------------------------------------------- what is refused, and what is drawn again */

static void refused(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    const ArgandTableColumn good = {.title={"T",1}};
    const ArgandTableStateMark twins[] = {{{"a",1},{0},{0}},{{"a",1},{0},{0}}}, nameless = {{0},{"x",1},{0}}, broken = {{"a",1},{"\xff",1},{0}};
    OK(argand_tree_create(NULL, &tree));
    const struct { ArgandTableColumn column; ArgandTableOptions options; ArgandResult result; } bad[] = {
        {{.title={"T",1},.kind=(ArgandTableKind)6},{0},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.title={"T",1},.minimum=2,.maximum=1},{0},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.title={"T",1},.minimum=(double)NAN},{0},ARGAND_RESULT_INVALID_ARGUMENT},
        {{.title={"T",1},.minimum=(double)INFINITY,.maximum=(double)INFINITY},{0},ARGAND_RESULT_INVALID_ARGUMENT},
        {good,{.pinned_columns=2},ARGAND_RESULT_OUT_OF_RANGE},
        {good,{.state_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {good,{.states=twins,.state_count=2},ARGAND_RESULT_INVALID_ARGUMENT},
        {good,{.states=&nameless,.state_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {good,{.states=&broken,.state_count=1},ARGAND_RESULT_INVALID_ARGUMENT},
        {good,{.states=twins,.state_count=257},ARGAND_RESULT_OUT_OF_RANGE},
        {good,{.state=&(ArgandTableState){.selected=ARGAND_TABLE_NONE,.column=1}},ARGAND_RESULT_OUT_OF_RANGE}};
    for (size_t i = 0; i < COUNT(bad); ++i) {
        ArgandTableOptions options = bad[i].options;
        options.columns = &bad[i].column;
        options.column_count = 1;
        CHECK(argand_table_mount(tree, root, interactive, &options, &table) == bad[i].result);
    }
    /* Events that no table sends. */
    const ArgandIntentField none = {.value={.kind=ARGAND_VALUE_U64}};
    const uint64_t fields[][5] = {{3,3,0,0,0},{4,4,0,0,1},{4,1,0,0,1},{4,3,0,0,0},{4,3,0,1,5},{4,2,0,1,5},{3,5,0,0,0}};
    for (size_t i = 0; i < COUNT(fields); ++i) {
        ArgandIntentField of[4] = {none,none,none,none};
        for (unsigned f = 0; f < 4; ++f) of[f] = (ArgandIntentField){f + 1,{.kind=ARGAND_VALUE_U64,.as.u64=fields[i][f + 1]}};
        ArgandTableEvent out;
        CHECK(argand_table_event_decode((ArgandEventIntentView){.intent={.kind=ARGAND_INTENT_TABLE},.payload_kind=ARGAND_INTENT_FIELDS,
                                        .fields=of,.field_count=(size_t)fields[i][0]}, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    argand_tree_destroy(tree);
}

static void drawn_again(void)
{
    ArgandRowSource *source;
    ArgandTree *tree;
    ArgandNodeId table;
    ArgandRowCell given[10] = {{{0},{0},{0},{0}}};
    ArgandDamageView damage;
    for (unsigned i = 0; i < 10; ++i) given[i].text = files[i];
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=5}, &source));
    OK(argand_row_source_write(source, 0, given, 10));
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=wide,.column_count=5,.source=source}, &table));
    const ArgandCellSize size = {22,3};     /* Name, Size and Age. */
    OK(argand_tree_publish(tree, size));
    given[7].text = text("901");
    OK(argand_row_source_write(source, 0, given, 10));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.reason == ARGAND_DAMAGE_PARTIAL && damage.count == 1);
    CHECK(damage.rects[0].origin.x == 12 && damage.rects[0].origin.y == 2 && damage.rects[0].size.columns == 6 && damage.rects[0].size.rows == 1);
    ROW(2, " b.png      901   3d");
    /* What is hidden asks for no drawing: the next one is there only because this test wants it. */
    given[6].text = text("photo");
    OK(argand_row_source_write(source, 0, given, 10));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.reason == ARGAND_DAMAGE_EXPLICIT);
    argand_tree_destroy(tree);
    argand_row_source_destroy(source);
}

/* ---------------------------------------------------------------- in a scene */

static char *info(ArgandScene *scene)
{
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_info(scene, writer));
    const ArgandByteView bytes = argand_json_writer_view(writer);
    char *json = malloc(bytes.count + 1);
    CHECK(json);
    memcpy(json, bytes.data, bytes.count);
    json[bytes.count] = '\0';
    argand_json_writer_destroy(writer);
    return json;
}

static void in_a_scene(void)
{
    const ArgandCellSize size = {30,4};
    const ArgandFrame *frame;
    ArgandDispatchResult dispatched;
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"jobs\",\"selectCells\":true,\"resizable\":true,\"sideways\":true,\"pinned\":1,"
        "\"states\":[{\"name\":\"stuck\",\"mark\":\"!\",\"ink\":\"#ff0000\"},{\"name\":\"going\"}],"
        "\"columns\":[{\"title\":\"Job\",\"least\":6},{\"title\":\"State\",\"width\":8,\"kind\":\"state\"},"
        "{\"title\":\"For\",\"width\":6,\"kind\":\"time\"},{\"title\":\"Done\",\"width\":6,\"kind\":\"bar\",\"maximum\":10,\"ink\":\"#00c800\"}],"
        "\"rows\":[{\"cells\":[\"wash\",\"going\",\"95\",\"5\"]},{\"cells\":[\"iron\",\"stuck\",\"5\",\"10\"]}]}")));
    OK(argand_scene_command(scene, text("{\"op\":\"focus\",\"id\":\"jobs\"}")));
    OK(argand_scene_render(scene, size, &frame));
    const ArgandTree *tree = argand_scene_tree(scene);
    ROW(1, " wash     going    1:35 \xe2\x96\x88\xe2\x96\x88\xe2\x96\x8c");
    ROW(2, " iron     ! stuck  0:05 \xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88");
    CHECK(same(look(tree, 10, 2).foreground, red) && same(look(tree, 24, 2).foreground, green));
    const uint32_t keys[][2] = {{ARGAND_KEY_DOWN,0},{ARGAND_KEY_RIGHT,0},{ARGAND_KEY_RIGHT,ARGAND_MOD_SHIFT}};
    for (unsigned i = 0; i < COUNT(keys); ++i) {
        const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.data.key={.key=keys[i][0],.modifiers=keys[i][1]}};
        OK(argand_scene_dispatch(scene, &event, (ArgandByteView){0}, NULL, &dispatched));
    }
    char *json = info(scene);
    CHECK(strstr(json, "/element/jobs/row-selected") && strstr(json, "\"column\":1") &&
          strstr(json, "/element/jobs/column-resized") && strstr(json, "\"width\":9"));
    free(json);
    /* The person's width and cell stay when something else is said. */
    OK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"jobs\",\"position\":true}")));
    OK(argand_scene_render(scene, size, &frame));
    ROW(1, ">wash   going     1:35 \xe2\x96\x88\xe2\x96\x88\xe2\x96\x8c");
    OK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"jobs\",\"selectedColumn\":3}")));
    static const char *const bad[][2] = {
        {"\"states\":[]","can say"}, {"\"states\":[{\"name\":\"\"}]","needs a name"}, {"\"states\":[{\"name\":\"a\"},{\"name\":\"a\"}]","same name"},
        {"\"pinned\":5","fewer columns"}, {"\"selectedColumn\":4","no such column"}, {"\"columns\":[{\"title\":\"a\",\"kind\":\"smell\"}]","kind"},
        {"\"columns\":[{\"title\":\"a\",\"minimum\":2}]","minimum"}};
    for (unsigned i = 0; i < COUNT(bad); ++i) {
        char command[256];
        snprintf(command, sizeof command, "{\"op\":\"table\",\"id\":\"jobs\",%s}", bad[i][0]);
        CHECK(argand_scene_command(scene, text(command)) != ARGAND_RESULT_OK);
        if (!strstr(argand_scene_error(scene), bad[i][1])) fprintf(stderr, "%s: %s\n", command, argand_scene_error(scene));
        CHECK(strstr(argand_scene_error(scene), bad[i][1]));
    }
    argand_scene_destroy(scene);
}

static void bare(void)
{
    static const ArgandTableColumn column = {.title={"What",4}};
    ArgandRowSource *rows;
    ArgandTree *tree;
    ArgandNodeId table;
    ArgandTableView view;
    const ArgandCellSize size = {10,3};
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=1}, &rows));
    OK(argand_tree_create(NULL, &tree));
    ArgandTableOptions options = {.columns=&column,.column_count=1,.source=rows,.follow=true,.bare=true};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    ROW(0, "");
    static const char *const words[] = {"one","two","three","four","five"};
    for (unsigned i = 0; i < COUNT(words); ++i) {
        const ArgandRowCell cell = {.text=text(words[i])};
        OK(argand_row_source_write(rows, i, &cell, 1));
        OK(argand_tree_publish(tree, size));
    }
    ROW(0, " three");
    ROW(2, " five");
    OK(argand_table_view(tree, table, &view));
    CHECK(view.first_row == 2 && view.visible_rows == 3 && view.rows == 5);

    /* The first line is a row like the others: a click selects it, and one changed cell is drawn there. */
    click(tree, 2, 0);
    OK(argand_table_view(tree, table, &view));
    CHECK(view.state.selected == 2 && !view.state.sort.order);
    OK(argand_row_source_write(rows, 2, &(ArgandRowCell){.text=text("drei")}, 1));
    OK(argand_tree_publish(tree, size));
    ROW(0, ">drei");
    /* There is no heading to sort by, so Enter is somebody else's. */
    CHECK(!send(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_ENTER}}));
    CHECK(send(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_END}}));
    OK(argand_table_view(tree, table, &view));
    CHECK(view.state.selected == 4 && !view.state.sort.order);

    options.bare = false;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    ROW(0, " What");
    argand_tree_destroy(tree);
    argand_row_source_destroy(rows);
}

int main(void)
{
    kinds();
    little_room();
    hidden();
    shares();
    sideways();
    cells();
    resized();
    refused();
    drawn_again();
    bare();
    in_a_scene();
    puts("Numbers, times, bars, lines and states in a table; cells selected one by one; columns hidden, scrolled and pulled wider.");
    return 0;
}
