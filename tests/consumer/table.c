#include <argand/scene.h>
#include <argand/table.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "table consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandCellSize size = {20,5};
static const ArgandTableColumn columns[] = {{.title={"Name",4},.columns=8},{.title={"Count",5},.unsortable=true}};

static ArgandByteView text(const char *value)
{
    return (ArgandByteView){value,strlen(value)};
}

static void glyph(const ArgandTree *tree, int32_t x, int32_t y, const char *wanted)
{
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &cell));
    const size_t count = strlen(wanted);
    CHECK(cell.glyph.count == count && (!count || !memcmp(cell.glyph.data,wanted,count)));
}

static bool event(ArgandTree *tree, ArgandEvent input)
{
    ArgandDispatchResult dispatch;
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
    return dispatch.consumed;
}

static bool key(ArgandTree *tree, uint32_t identity)
{
    return event(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=identity,.state=ARGAND_KEY_PRESS}});
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandEvent input = {.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={.id=4,.position={x,y},
        .has_position=true,.button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY}};
    (void)event(tree, input);
    input.kind = ARGAND_EVENT_POINTER_UP;
    input.data.pointer.pressed = 0;
    (void)event(tree, input);
}

static void intent(ArgandTree *tree, ArgandNodeId source, ArgandTableEventKind kind, uint32_t index, ArgandTableOrder order)
{
    ArgandEventIntentView head;
    ArgandTableEvent decoded;
    CHECK(argand_tree_peek_event_intent(tree, &head));
    CHECK(head.intent.source.tree == source.tree && head.intent.source.slot == source.slot);
    OK(argand_table_event_decode(head, &decoded));
    CHECK(decoded.kind == kind && decoded.index == index && decoded.order == order);
    argand_tree_pop_intent(tree);
}

static void no_intent(const ArgandTree *tree)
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

static void literal(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    char name[] = "Zeta";
    const ArgandByteView cells[] = {text(name),text("1"),text("Alpha"),text("2"),
        text("Alpha"),text("3"),text("Beta"),text("4"),text("Gamma"),text("5")};
    ArgandTableOptions options = {.columns=columns,.column_count=2,.row_count=5,.cells=cells,.cell_count=10};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    name[0] = 'X';
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,0,"N");
    glyph(tree,9,0,"C");
    glyph(tree,1,1,"Z");
    CHECK(view(tree, table).state.selected == ARGAND_TABLE_NONE);
    click(tree, 9, 1);
    intent(tree, table, ARGAND_TABLE_SELECTED, 0, ARGAND_TABLE_UNSORTED);
    CHECK(key(tree, ARGAND_KEY_END));
    intent(tree, table, ARGAND_TABLE_SELECTED, 4, ARGAND_TABLE_UNSORTED);
    OK(argand_tree_publish(tree, size));
    CHECK(view(tree, table).first_row == 1 && view(tree, table).visible_rows == 4);
    glyph(tree,1,0,"N");
    glyph(tree,0,4,">");
    CHECK(key(tree, ARGAND_KEY_PAGE_UP));
    intent(tree, table, ARGAND_TABLE_SELECTED, 0, ARGAND_TABLE_UNSORTED);
    OK(argand_tree_publish(tree, size));
    CHECK(view(tree, table).first_row == 0);

    click(tree, 10, 0);
    no_intent(tree);
    click(tree, 2, 0);
    intent(tree, table, ARGAND_TABLE_SORTED, 0, ARGAND_TABLE_ASCENDING);
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,1,"A");
    glyph(tree,9,1,"2");
    glyph(tree,9,2,"3");
    glyph(tree,4,0,"e");
    glyph(tree,5,0,"");
    glyph(tree,6,0,"\xe2\x96\xb4");
    CHECK(key(tree, ARGAND_KEY_ENTER));
    intent(tree, table, ARGAND_TABLE_SORTED, 0, ARGAND_TABLE_DESCENDING);
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,1,"Z");
    glyph(tree,6,0,"\xe2\x96\xbe");

    const ArgandPropertyRef selected = {table,ARGAND_PROPERTY_SELECTED}, offset = {table,ARGAND_PROPERTY_OFFSET};
    OK(argand_tree_property_set(tree, selected, (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=2}));
    const ArgandPropertyAssignment invalid[] = {{selected,{.kind=ARGAND_VALUE_U64,.as.u64=1}},
                                               {offset,{.kind=ARGAND_VALUE_U64,.as.u64=6}}};
    CHECK(argand_tree_properties_apply(tree, invalid, 2) == ARGAND_RESULT_OUT_OF_RANGE);
    ArgandValue got;
    OK(argand_tree_property_get(tree, selected, &got));
    CHECK(got.as.u64 == 2);
    OK(argand_tree_property_set(tree, offset, (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=1}));
    OK(argand_tree_property_get(tree, offset, &got));
    CHECK(got.as.u64 == 1);

    options.max_columns = 1;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    options.max_columns = 0;
    options.max_loaded_rows = 4;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    options.max_loaded_rows = 0;
    options.max_cell_bytes = 3;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_OUT_OF_RANGE);
    options.max_cell_bytes = 0;
    --options.cell_count;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandTableState bad = {.selected=5};
    CHECK(argand_table_set(tree, table, bad) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_ASCENDING,1}};
    CHECK(argand_table_set(tree, table, bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(view(tree, table).state.selected == 2 && view(tree, table).state.sort.order == ARGAND_TABLE_DESCENDING);
    no_intent(tree);
    ++options.cell_count;
    options.ascii = true;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    glyph(tree,6,0,"v");
    /* A heading wider than its column is cut to keep its mark. */
    const ArgandTableColumn narrow[] = {{.title={"Longer name",11},.columns=4},{.title={"Count",5},.columns=2}};
    options.columns = narrow;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,0,"L");
    glyph(tree,2,0,"");
    glyph(tree,3,0,"v");
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_ASCENDING,1}}));
    OK(argand_tree_publish(tree, size));
    glyph(tree,5,0,"^");
    OK(argand_tree_remove(tree, table));
    ArgandTableView out;
    CHECK(argand_table_view(tree, table, &out) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
}

/* A line of the frame as text, one byte for a glyph that is not ASCII. */
static const char *line(const ArgandTree *tree, int32_t y, int32_t width)
{
    static char out[128];
    for (int32_t x = 0; x < width; ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &cell));
        out[x] = cell.glyph.count == 1 ? cell.glyph.data[0] : cell.glyph.count ? '*' : ' ';
    }
    out[width] = '\0';
    return out;
}

#define LINE(y, wanted) do { const char *got = line(tree, y, (int32_t)strlen(wanted)); if (strcmp(got, wanted)) { \
    fprintf(stderr, "table consumer line %d: row %d is [%s], not [%s]\n", __LINE__, (int)(y), got, wanted); exit(EXIT_FAILURE); } } while (0)

static void alignment(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    ArgandTableColumn set[] = {{.title=text("Piece"),.columns=6,.align=ARGAND_ALIGN_CENTER},
        {.title=text("Cost"),.columns=9,.align=ARGAND_ALIGN_END,.decimals=2,.numeric=true},
        {.title=text("Q"),.columns=5,.align=ARGAND_ALIGN_END}};
    const ArgandByteView cells[] = {text("cup"),text("12.5"),text("3"), text("rug"),text("1,204"),text("12"),
        text("a"),text("-0.25"),text("1234567"), text("b"),text("\xe2\x80\x94"),text(""),
        text("c"),text(".5"),text("7"), text("d"),text("12.3456"),text("8"), text("e"),text("123456789"),text("9"),
        text("f"),text("5%"),text("9"), text("g"),text("1.5\xe2\x82\xac"),text("9"), text("h"),text("2 \xe5\x86\x86"),text("9")};
    ArgandTableOptions options = {.columns=set,.column_count=3,.row_count=10,.cells=cells,.cell_count=30};
    const ArgandCellSize wide = {22,11};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, wide));
    LINE(0, " Piece     Cost    Q ");
    LINE(1, "  cup     12.5     3 ");
    LINE(2, "  rug  1,204      12 ");
    LINE(3, "   a      -0.25 123* ");     /* too long: cut with a sign that it was */
    LINE(4, "   b       *         ");     /* no digits: where the units stand */
    LINE(5, "   c        .5     7 ");
    LINE(6, "   d    12.3456    8 ");     /* more decimals than kept: whole, and out of line */
    LINE(7, "   e   1234567*    9 ");
    LINE(8, "   f       5%      9 ");
    LINE(9, "   g       1.5*    9 ");
    LINE(10,"   h       2 **    9 ");     /* a unit two cells wide */
    /* The mark of an end column stands before its title, which does not move. */
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_ASCENDING,1}}));
    OK(argand_tree_publish(tree, wide));
    LINE(0, " Piece   * Cost    Q ");
    glyph(tree,9,0,"\xe2\x96\xb4");
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_DESCENDING,0}}));
    OK(argand_tree_publish(tree, wide));
    LINE(0, " Pie *     Cost    Q ");

    set[2].decimals = 1;
    set[2].align = ARGAND_ALIGN_START;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    set[2].align = ARGAND_ALIGN_CENTER;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    set[2].decimals = 0;
    set[2].align = (ArgandAlign)3;
    CHECK(argand_table_configure(tree, table, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    set[2].align = ARGAND_ALIGN_END;
    set[2].decimals = UINT32_MAX;            /* as far as there is room */
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, wide));
    LINE(1, "  rug  1,204    12   ");         /* the order by name stays */
    argand_tree_destroy(tree);
}

/* The rows in the order a numeric column gives them, by the letter each one has. */
static void order_of(const char *const *numbers, size_t count, const char *up, const char *down)
{
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    const ArgandTableColumn set[] = {{.title=text("K"),.columns=2},{.title=text("Number"),.align=ARGAND_ALIGN_END,.numeric=true}};
    ArgandByteView cells[64];
    char names[32][2];
    CHECK(count <= 32);
    for (size_t i = 0; i < count; ++i) {
        names[i][0] = (char)('a' + i);
        cells[2 * i] = (ArgandByteView){names[i],1};
        cells[2 * i + 1] = text(numbers[i]);
    }
    const ArgandTableOptions options = {.columns=set,.column_count=2,.row_count=(uint32_t)count,.cells=cells,.cell_count=2 * count};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    for (int turn = 0; turn < 2; ++turn) {
        OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,
            .sort={turn ? ARGAND_TABLE_DESCENDING : ARGAND_TABLE_ASCENDING,1}}));
        OK(argand_tree_publish(tree, (ArgandCellSize){48,(uint32_t)count + 1}));
        char got[33] = {0};
        for (size_t i = 0; i < count; ++i) got[i] = line(tree, (int32_t)i + 1, 2)[1];
        const char *wanted = turn ? down : up;
        if (strcmp(got, wanted)) { fprintf(stderr, "table consumer: order %d is %s, not %s\n", turn, got, wanted); exit(EXIT_FAILURE); }
    }
    argand_tree_destroy(tree);
}

static void numbers(void)
{
    /* Cells that hold no number keep their order behind the rest, both ways. */
    order_of((const char *const[]){"10","9","","-10","-9","n/a","1,204","999"}, 8, "debahgcf", "ghabedcf");
    /* The same value written in other ways keeps the order of the rows. */
    order_of((const char *const[]){"1.50","1.25","+1.5","015e-1","150%","0","-0.00","0e9"}, 8, "fghbacde", "acdebfgh");
    order_of((const char *const[]){"$1,204.50","$999"," 5 ","\xe2\x88\x92""7","-$8","\xe2\x82\xac""6"}, 6, "edcfba", "abfcde");
    /* Every digit counts, past what a double holds. */
    order_of((const char *const[]){"900719925474099267890123456793","900719925474099267890123456792","1e29","1e30",".05",".5","0.049"},
             7, "gefcbad", "dabcfeg");
    /* None of these is a number. */
    order_of((const char *const[]){"1,5","12 ms","1.2.3","1,2345","1e","--1",",123","1 2","$","%",".","0x10","3"}, 13, "mabcdefghijkl", "mabcdefghijkl");
    order_of((const char *const[]){"1e999999999999999999999","2e999999999999999999","1e-999999999999999999999","5"}, 4, "cdab", "badc");
}

static void position(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    ArgandByteView cells[16];
    for (size_t i = 0; i < 16; ++i) cells[i] = text(i % 2 ? "9" : "row");
    const ArgandTableColumn set[] = {{.title=text("Name"),.columns=6},{.title=text("Count"),.align=ARGAND_ALIGN_END}};
    ArgandTableOptions options = {.columns=set,.column_count=2,.row_count=8,.cells=cells,.cell_count=16,.position=true};
    const ArgandCellSize view_size = {16,5};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, view_size));
    LINE(0, " Name    Count  ");         /* 15 cells for the columns, one for the mark */
    LINE(1, " row         9 *");
    glyph(tree,15,1,"\xe2\x96\x90");
    glyph(tree,15,2,"\xe2\x96\x90");
    glyph(tree,15,3,"");
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.first_row=1}));
    OK(argand_tree_publish(tree, view_size));
    glyph(tree,15,1,"\xe2\x96\x97");       /* half a cell down */
    glyph(tree,15,2,"\xe2\x96\x90");
    glyph(tree,15,3,"\xe2\x96\x9d");
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.first_row=8}));
    OK(argand_tree_publish(tree, view_size));
    glyph(tree,15,2,"");
    glyph(tree,15,3,"\xe2\x96\x90");
    glyph(tree,15,4,"\xe2\x96\x90");
    /* The chosen row stops short of the mark, which looks the same beside every row. */
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=7,.first_row=8}));
    OK(argand_tree_publish(tree, view_size));
    ArgandCellView chosen, edge, other;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){14,4}, &chosen));
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){15,4}, &edge));
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){15,3}, &other));
    CHECK(memcmp(&chosen.style.background, &edge.style.background, sizeof edge.style.background) &&
          !memcmp(&edge.style, &other.style, sizeof edge.style));
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE}));
    OK(argand_tree_publish(tree, view_size));
    /* The edge belongs to no column: a click on the heading's end sorts nothing, one beside it does. */
    click(tree, 15, 0);
    no_intent(tree);
    click(tree, 14, 0);
    intent(tree, table, ARGAND_TABLE_SORTED, 1, ARGAND_TABLE_ASCENDING);
    options.ascii = true;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, view_size));
    glyph(tree,15,1,"|");
    /* Everything in view: the edge stays empty, and the columns stay where they were. */
    OK(argand_tree_publish(tree, (ArgandCellSize){16,9}));
    LINE(1, " row         9  ");
    OK(argand_tree_publish(tree, (ArgandCellSize){1,3}));
    OK(argand_tree_publish(tree, (ArgandCellSize){16,1}));
    argand_tree_destroy(tree);
}

typedef struct Source {
    uint32_t first, last, reads;
    bool refuses, malformed;
    ArgandTableSort sort;
    char label[16];
} Source;

static ArgandResult read_row(void *value, uint32_t row, ArgandTableSort sort, ArgandByteView *cells, size_t count)
{
    Source *source = value;
    CHECK(count == 2 && row < 100000);
    if (source->refuses) return ARGAND_RESULT_CALLBACK_FAILED;
    if (!source->reads) source->first = row;
    source->last = row;
    source->sort = sort;
    ++source->reads;
    (void)snprintf(source->label, sizeof source->label, "%06u", (unsigned)row);
    cells[0] = source->malformed ? (ArgandByteView){"\xff",1} : text(source->label);
    cells[1] = text("ready");
    return ARGAND_RESULT_OK;
}

static void indexed(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    Source source = {0};
    OK(argand_tree_create(NULL, &tree));
    const ArgandTableOptions options = {.columns=columns,.column_count=2,.row_count=100000,.read_row=read_row,.user=&source};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    CHECK(source.reads == 0);
    OK(argand_tree_publish(tree, size));
    CHECK(source.reads == 4 && source.first == 0 && source.last == 3);
    OK(argand_tree_set_focus(tree, table));
    CHECK(key(tree, ARGAND_KEY_END));
    intent(tree, table, ARGAND_TABLE_SELECTED, 99999, ARGAND_TABLE_UNSORTED);
    source.reads = 0;
    OK(argand_tree_publish(tree, size));
    CHECK(source.reads == 4 && source.first == 99996 && source.last == 99999);
    CHECK(view(tree,table).first_row == 99996);
    glyph(tree,0,4,">");
    CHECK(event(tree, (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={1,1},.dy=-2}}));
    intent(tree, table, ARGAND_TABLE_SCROLLED, 99994, ARGAND_TABLE_UNSORTED);
    OK(argand_tree_publish(tree, size));
    CHECK(view(tree,table).first_row == 99994);
    OK(argand_tree_publish(tree, (ArgandCellSize){12,3}));
    CHECK(view(tree,table).visible_rows == 2);
    ArgandTableState state = view(tree,table).state;
    state.sort = (ArgandTableSort){ARGAND_TABLE_DESCENDING,0};
    OK(argand_table_set(tree, table, state));
    OK(argand_tree_publish(tree, (ArgandCellSize){12,3}));
    CHECK(source.sort.order == ARGAND_TABLE_DESCENDING);
    source.refuses = true;
    OK(argand_table_set(tree, table, state));
    const ArgandFrame *previous = argand_tree_frame(tree);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(argand_tree_frame(tree) == previous && view(tree,table).visible_rows == 2);
    source.refuses = false;
    source.malformed = true;
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_frame(tree) == previous);
    source.malformed = false;
    OK(argand_tree_publish(tree, size));
    no_intent(tree);
    argand_tree_destroy(tree);
}

static void paged(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    OK(argand_tree_create(NULL, &tree));
    const ArgandByteView cells[] = {text("Queued"),text("7")};
    ArgandTableOptions options = {.columns=columns,.column_count=2,.row_count=10000,
        .cells=cells,.cell_count=2,.paged=true,.page_start=100};
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.first_row=100}));
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,1,"Q");
    glyph(tree,1,2,"");
    click(tree, 2, 0);
    intent(tree, table, ARGAND_TABLE_SORTED, 0, ARGAND_TABLE_ASCENDING);
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,1,"");
    options.page_start = 0;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    glyph(tree,1,1,"Q");
    argand_tree_destroy(tree);
}

static void scene_input(ArgandScene *scene, ArgandEvent input)
{
    ArgandDispatchResult result;
    OK(argand_scene_dispatch(scene, &input, (ArgandByteView){0}, NULL, &result));
}

static void scene_table(void)
{
    ArgandScene *scene;
    const ArgandFrame *frame;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"ledger\","
        "\"columns\":[{\"title\":\"Name\",\"width\":8},{\"title\":\"Count\"}],"
        "\"rows\":[{\"cells\":[\"Zeta\",\"1\"]},{\"cells\":[\"Alpha\",\"2\"]}]}")));
    OK(argand_scene_command(scene, text("{\"op\":\"focus\",\"id\":\"ledger\"}")));
    OK(argand_scene_render(scene, size, &frame));
    glyph(argand_scene_tree(scene), 1, 1, "Z");
    scene_input(scene, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_ENTER}});
    OK(argand_scene_render(scene, size, &frame));
    glyph(argand_scene_tree(scene), 1, 1, "A");
    scene_input(scene, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_DOWN}});
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_info(scene, writer));
    const ArgandByteView info = argand_json_writer_view(writer);
    char *json = malloc(info.count + 1);
    CHECK(json);
    memcpy(json, info.data, info.count);
    json[info.count] = '\0';
    CHECK(strstr(json, "/element/ledger/sort-changed") && strstr(json, "\"ascending\"") && strstr(json, "/element/ledger/row-selected"));
    free(json);
    CHECK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"ledger\",\"rows\":[{\"cells\":[\"short\"]}]}")) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "one cell per column"));
    OK(argand_scene_render(scene, size, &frame));
    glyph(argand_scene_tree(scene), 1, 1, "A");
    glyph(argand_scene_tree(scene), 0, 1, ">");
    OK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"ledger\",\"selected\":-1}")));
    OK(argand_scene_render(scene, size, &frame));
    glyph(argand_scene_tree(scene), 0, 1, "");
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
}

static void scene_numbers(void)
{
    ArgandScene *scene;
    const ArgandFrame *frame;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    ArgandTree *tree = argand_scene_tree(scene);
    OK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"t\",\"position\":true,\"sort\":{\"order\":\"ascending\",\"column\":1},"
        "\"columns\":[{\"title\":\"Name\",\"width\":8},{\"title\":\"Cost\",\"align\":\"end\",\"decimals\":1,\"numeric\":true}],"
        "\"rows\":[{\"cells\":[\"ten\",\"10\"]},{\"cells\":[\"nine\",\"9.5\"]},{\"cells\":[\"none\",\"\"]}]}")));
    OK(argand_scene_render(scene, (ArgandCellSize){20,3}, &frame));
    LINE(0, " Name       * Cost  ");
    LINE(1, " nine          9.5 *");
    LINE(2, " ten          10    ");
    CHECK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"t\",\"columns\":[{\"title\":\"A\"},{\"title\":\"B\",\"decimals\":2}]}")) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "decimals needs align end"));
    CHECK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"t\",\"columns\":[{\"title\":\"A\",\"align\":\"right\"},{\"title\":\"B\"}]}")) !=
          ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
}

static void scene_indexed(void)
{
    ArgandScene *scene;
    const ArgandFrame *frame;
    Source source = {0};
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    const ArgandSceneCallback callback = {.name="probe-source",.kind=ARGAND_SCENE_CALLBACK_FUNCTION,
        .function=(void (*)(void))read_row,.user=&source,.signature="table-row"};
    OK(argand_scene_register_callback(scene, &callback));
    const char *command = "{\"op\":\"table\",\"id\":\"ledger\",\"columns\":[{\"title\":\"Index\"},{\"title\":\"State\"}],"
        "\"rowCount\":100000,\"offset\":15380,\"readRow\":\"probe-source\"}";
    OK(argand_scene_command(scene, text(command)));
    OK(argand_scene_render(scene, size, &frame));
    CHECK(source.reads == 4 && source.first == 15380 && source.last == 15383);
    CHECK(argand_scene_command(scene, text("{\"op\":\"table\",\"id\":\"ledger\",\"readRow\":\"unknown-source\"}")) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    argand_scene_destroy(scene);
}

int main(void)
{
    literal();
    alignment();
    numbers();
    position();
    indexed();
    paged();
    scene_table();
    scene_numbers();
    scene_indexed();
    puts("Table headers, stable sorting by text and by number, aligned columns, position, selection, scrolling, and 100,000 rows read by viewport.");
    return 0;
}
