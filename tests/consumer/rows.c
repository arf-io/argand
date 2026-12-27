/* A source of rows, and a table that shows one: what is read, in which order the rows stand, and which cells are drawn
 * again when the source says that something is not what it was. After every such change the frame is compared with that of
 * a table that was made afresh. */
#include <argand/rows.h>
#include <argand/table.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "rows consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(array) (sizeof(array) / sizeof *(array))

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandCellSize size = {30,11};    /* A header and ten rows. */
static const ArgandTableColumn columns[] = {{.title={"Name",4},.columns=10},{.title={"Count",5},.columns=8,.numeric=true},{.title={"Note",4}}};
static const ArgandRgba red = {255,0,0,255}, dark = {40,0,0,255};

static ArgandByteView text(const char *value) { return (ArgandByteView){value,strlen(value)}; }

/* ---------------------------------------------------------------- a source with many rows, that counts what is asked */

typedef struct Many {
    ArgandRowSource *source;
    ArgandTree *tree;
    uint64_t asked, calls, near_first, near_rows, changed;
    ArgandRowOrder order;
    ArgandResult result;
    bool meddle, long_cell;
    char names[4096][3][16];
} Many;

/* Every number below 2^20 once, in no order to speak of. */
static uint32_t mixed(uint64_t row) { return (uint32_t)(row * 658947u + 4u) & 0xFFFFFu; }

static ArgandResult read_many(void *user, const ArgandRowRead *read)
{
    Many *many = user;
    ++many->calls;
    many->asked += read->rows;
    many->order = read->order;
    many->near_first = read->near_first;
    many->near_rows = read->near_rows;
    CHECK(read->rows <= COUNT(many->names));
    CHECK(read->near_rows == 0 || (read->near_first <= read->first && read->near_first + read->near_rows >= read->first + read->rows));
    if (many->meddle) {
        const ArgandRowRead again = {.rows=0};
        CHECK(argand_row_source_resize(many->source, 3) == ARGAND_RESULT_WRONG_PHASE);
        CHECK(argand_row_source_changed(many->source, 0, 1, 0, 0) == ARGAND_RESULT_WRONG_PHASE);
        CHECK(argand_row_source_read(many->source, &again) == ARGAND_RESULT_WRONG_PHASE);
    }
    if (many->result != ARGAND_RESULT_OK) return many->result;
    ArgandRowSourceView view;
    OK(argand_row_source_view(many->source, &view));
    for (uint32_t r = 0; r < read->rows; ++r) {
        const uint64_t place = read->first + r, row = read->order == ARGAND_ROWS_DESCENDING ? view.rows - 1 - place : place;
        for (uint32_t c = 0; c < read->columns; ++c) {
            char *to = many->names[r][c];
            const uint32_t column = read->first_column + c;
            if (column == 0) (void)snprintf(to, 16, "row %llu", (unsigned long long)row);
            else if (column == 1) (void)snprintf(to, 16, "%u", (unsigned)(mixed(row) + (many->changed == row + 1 ? 5000000u : 0u)));
            else (void)snprintf(to, 16, "n%u", (unsigned)(row % 7));
            read->cells[r * read->columns + c].text = many->long_cell ? (ArgandByteView){to,2000} : text(to);
        }
    }
    return ARGAND_RESULT_OK;
}

static Many *make_many(uint64_t rows, bool sorts)
{
    Many *many = calloc(1, sizeof *many);
    CHECK(many);
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=3,.rows=rows,.read=read_many,.user=many,.sorts=sorts}, &many->source));
    return many;
}

static void drop_many(Many *many)
{
    argand_row_source_destroy(many->source);
    free(many);
}

/* ---------------------------------------------------------------- what is seen */

static ArgandTableView view(const ArgandTree *tree, ArgandNodeId table)
{
    ArgandTableView result;
    OK(argand_table_view(tree, table, &result));
    return result;
}

static void glyphs(const ArgandTree *tree, int32_t x, int32_t y, const char *wanted)
{
    for (; *wanted; ++wanted, ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &cell));
        if (*wanted == ' ' ? cell.glyph.count && cell.glyph.data[0] != ' ' : cell.glyph.count != 1 || cell.glyph.data[0] != *wanted) {
            fprintf(stderr, "at %d,%d: wanted '%c'\n", (int)x, (int)y, *wanted);
            CHECK(!"the frame shows what is wanted");
        }
    }
}

static ArgandCellRect damaged(const ArgandTree *tree)
{
    ArgandDamageView damage;
    OK(argand_tree_damage(tree, &damage));
    if (damage.reason != ARGAND_DAMAGE_PARTIAL || damage.count != 1)
        fprintf(stderr, "%s, %zu\n", argand_damage_reason_name(damage.reason), damage.count);
    CHECK(damage.reason == ARGAND_DAMAGE_PARTIAL && damage.count == 1);
    return damage.rects[0];
}

static bool is(ArgandCellRect a, int32_t x, int32_t y, uint32_t w, uint32_t h)
{
    if (a.origin.x != x || a.origin.y != y || a.size.columns != w || a.size.rows != h)
        fprintf(stderr, "%d,%d %ux%u\n", (int)a.origin.x, (int)a.origin.y, (unsigned)a.size.columns, (unsigned)a.size.rows);
    return a.origin.x == x && a.origin.y == y && a.size.columns == w && a.size.rows == h;
}

static bool same_colour(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

/* The table shows what one that is made now from the same options and state shows. */
static void as_new(const ArgandTree *tree, ArgandNodeId table, ArgandTableOptions options)
{
    ArgandTree *fresh;
    ArgandNodeId node;
    const ArgandTableState state = view(tree, table).state;
    options.state = &state;
    OK(argand_tree_create(NULL, &fresh));
    OK(argand_table_mount(fresh, root, interactive, &options, &node));
    OK(argand_tree_publish(fresh, size));
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView a, b;
            OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &a));
            OK(argand_frame_cell(argand_tree_frame(fresh), (ArgandCellPoint){x,y}, &b));
            if (a.glyph.count != b.glyph.count || (a.glyph.count && memcmp(a.glyph.data, b.glyph.data, a.glyph.count)) ||
                !same_colour(a.style.foreground, b.style.foreground) || !same_colour(a.style.background, b.style.background)) {
                fprintf(stderr, "at %d,%d\n", (int)x, (int)y);
                CHECK(!"a part drawn again is what the whole would be");
            }
        }
    argand_tree_destroy(fresh);
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandDispatchResult dispatch;
    ArgandEvent input = {.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={.id=4,.position={x,y},
        .has_position=true,.button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY}};
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
    input.kind = ARGAND_EVENT_POINTER_UP;
    input.data.pointer.pressed = 0;
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
}

static bool popped(ArgandTree *tree, ArgandTableEventKind kind, uint32_t index)
{
    ArgandEventIntentView head;
    ArgandTableEvent event;
    if (!argand_tree_peek_event_intent(tree, &head)) return false;
    OK(argand_table_event_decode(head, &event));
    argand_tree_pop_intent(tree);
    return event.kind == kind && event.index == index;
}

/* Tick until nothing wants another one, and count. */
static uint32_t settle(ArgandTree *tree, ArgandTimeUs *now)
{
    uint32_t ticks = 0;
    for (ArgandDeadline next; (next = argand_tree_next_update(tree)).scheduled && next.at <= *now; ++ticks) {
        CHECK(ticks < 10000);
        OK(argand_tree_tick(tree, *now, ARGAND_MOTION_FULL));
    }
    ++*now;
    return ticks;
}

/* ---------------------------------------------------------------- the source alone */

typedef struct Budget { long remaining, live; } Budget;

static void *budget_allocate(void *context, size_t bytes, size_t alignment)
{
    Budget *b = context;
    (void)alignment;
    if (!b->remaining) return NULL;
    if (b->remaining > 0) --b->remaining;
    ++b->live;
    return malloc(bytes);
}

static void budget_release(void *context, void *address, size_t bytes, size_t alignment)
{
    Budget *b = context;
    (void)bytes; (void)alignment;
    --b->live;
    free(address);
}

static ArgandRowCell read_one(ArgandRowSource *source, uint64_t row, uint32_t column)
{
    ArgandRowCell cell = {.text={"left over",9}};
    OK(argand_row_source_read(source, &(ArgandRowRead){.first=row,.rows=1,.first_column=column,.columns=1,.cells=&cell}));
    return cell;
}

static bool says(ArgandByteView value, const char *wanted)
{
    return value.count == strlen(wanted) && (!value.count || !memcmp(value.data, wanted, value.count));
}

static uint64_t revision(const ArgandRowSource *source)
{
    ArgandRowSourceView seen;
    OK(argand_row_source_view(source, &seen));
    return seen.revision;
}

static void held(void)
{
    ArgandRowSource *source;
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=2,.rows=1,.max_cell_bytes=20}, &source));
    CHECK(says(read_one(source, 0, 1).text, "") && !revision(source));
    char name[] = "Ada";
    const ArgandRowCell rows[] = {{.text=text(name),.link=text("https://a.example")},{.text=text("1"),.foreground=red},
                                  {.text=text("Ben")},{.text=text("2"),.background=dark}};
    OK(argand_row_source_write(source, 0, rows, 4));
    name[0] = 'I';
    ArgandRowSourceView seen;
    OK(argand_row_source_view(source, &seen));
    CHECK(seen.rows == 2 && seen.columns == 2 && seen.holds && !seen.sorts && seen.revision == 1);
    CHECK(says(read_one(source, 0, 0).text, "Ada") && says(read_one(source, 0, 0).link, "https://a.example"));
    CHECK(same_colour(read_one(source, 0, 1).foreground, red) && same_colour(read_one(source, 1, 1).background, dark));
    /* The same once more is no change. */
    OK(argand_row_source_write(source, 1, rows + 2, 2));
    OK(argand_row_source_write(source, 1, NULL, 0));
    OK(argand_row_source_resize(source, 2));
    CHECK(revision(source) == 1);

    /* All or nothing: the second cell is refused, so the first is not written. */
    const struct { ArgandRowCell cell; ArgandResult result; } refused[] = {
        {{.text=text("a text of more than twenty bytes")}, ARGAND_RESULT_OUT_OF_RANGE},
        {{.link=text("https://a.example/and/more")}, ARGAND_RESULT_OUT_OF_RANGE},
        {{.text={"\xff",1}}, ARGAND_RESULT_INVALID_ARGUMENT},
        {{.text={NULL,1}}, ARGAND_RESULT_INVALID_ARGUMENT},
        {{.link=text("a\nb")}, ARGAND_RESULT_INVALID_ARGUMENT}};
    for (size_t i = 0; i < COUNT(refused); ++i) {
        const ArgandRowCell pair[] = {{.text=text("new")},refused[i].cell};
        CHECK(argand_row_source_write(source, 0, pair, 2) == refused[i].result);
        CHECK(argand_row_source_write(source, 2, pair, 2) == refused[i].result);
    }
    CHECK(argand_row_source_write(source, 3, rows, 2) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_row_source_write(source, 0, rows, 3) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_row_source_write(source, 0, NULL, 2) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_row_source_changed(source, 0, 1, 0, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_row_source_read(source, &(ArgandRowRead){.order=ARGAND_ROWS_ASCENDING}) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(argand_row_source_read(source, &(ArgandRowRead){.first=1,.rows=2,.columns=1}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_row_source_read(source, &(ArgandRowRead){.rows=1,.first_column=1,.columns=2}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_row_source_read(source, &(ArgandRowRead){.rows=1,.columns=1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(revision(source) == 1 && says(read_one(source, 0, 0).text, "Ada"));

    OK(argand_row_source_resize(source, 1));
    OK(argand_row_source_resize(source, 3));
    CHECK(revision(source) == 3 && says(read_one(source, 1, 0).text, "") && !read_one(source, 1, 1).background.alpha);
    argand_row_source_destroy(source);
    argand_row_source_destroy(NULL);

    ArgandRowSource *none = NULL;
    CHECK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){0}, &none) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=1,.sorts=true}, &none) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=1,.rows=UINT64_MAX}, &none) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_row_source_create(NULL, NULL, &none) == ARGAND_RESULT_INVALID_ARGUMENT && !none);

    /* Whichever allocation fails, the source stays as it was and nothing is lost. */
    for (long after = 0;; ++after) {
        Budget budget = {.remaining=after};
        const ArgandAllocator allocator = {&budget,budget_allocate,budget_release};
        ArgandResult result = argand_row_source_create(&allocator, &(ArgandRowSourceOptions){.columns=2}, &source);
        if (result == ARGAND_RESULT_OK) {
            result = argand_row_source_write(source, 0, rows, 4);
            OK(argand_row_source_view(source, &seen));
            CHECK(seen.rows == (result == ARGAND_RESULT_OK ? 2u : 0u));
            argand_row_source_destroy(source);
        }
        CHECK(!budget.live);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && after < 100);
    }
}

/* ---------------------------------------------------------------- a million rows */

static void a_million(void)
{
    enum { MILLION = 1000000 };
    Many *many = make_many(MILLION, false);
    ArgandTree *tree;
    ArgandNodeId table;
    ArgandTimeUs now = 1;
    const ArgandTableOptions options = {.columns=columns,.column_count=3,.source=many->source,.position=true};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(many->asked == 0);
    OK(argand_tree_publish(tree, size));
    /* What is on the screen is read, at once, and a page after it is named. */
    CHECK(many->asked == 10 && many->calls == 1 && many->near_first == 0 && many->near_rows == 20);
    CHECK(view(tree, table).rows == MILLION && view(tree, table).visible_rows == 10);
    glyphs(tree, 1, 1, "row 0");
    glyphs(tree, 1, 10, "row 9");

    many->asked = 0;
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE,.first_row=MILLION}));
    OK(argand_tree_publish(tree, size));
    CHECK(many->asked == 10 && many->near_first == MILLION - 20 && many->near_rows == 20 && view(tree, table).first_row == MILLION - 10);
    glyphs(tree, 1, 10, "row 99999");   /* A cell keeps one free after it. */

    /* A person sorts by the count. Every step of the tree reads no more than a step's rows, and the table can be drawn
     * between two of them, as it stood. */
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE}));
    OK(argand_tree_publish(tree, size));
    click(tree, 14, 0);
    CHECK(popped(tree, ARGAND_TABLE_SORTED, 1));
    CHECK(view(tree, table).sorting && argand_tree_next_update(tree).scheduled);
    uint64_t most = 0, all = 0;
    uint32_t steps = 0;
    for (; view(tree, table).sorting; ++steps) {
        many->asked = 0;
        OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL));
        all += many->asked;
        if (many->asked > most) most = many->asked;
        if (steps == 1) {
            OK(argand_tree_publish(tree, size));
            glyphs(tree, 1, 1, "row 0");
        }
        CHECK(steps < 1000);
    }
    ++now;
    printf("a million rows: %u steps, at most %llu rows read in one\n", (unsigned)steps, (unsigned long long)most);
    CHECK(all == MILLION && most <= 1 << 17 && steps > 8 && steps < 200);
    CHECK(!argand_tree_next_update(tree).scheduled);
    many->asked = 0;
    OK(argand_tree_publish(tree, size));
    CHECK(many->asked == 10);
    uint32_t before = 0;
    for (uint32_t place = 0; place < MILLION; place += place < 1000 ? 1 : 997) {
        uint32_t row;
        OK(argand_table_row(tree, table, place, &row));
        CHECK(row < MILLION && (!place || mixed(row) > before));
        before = mixed(row);
    }
    argand_tree_destroy(tree);
    drop_many(many);
}

/* The selection stays with its row when a change moves that, also when the rows are put in order in several steps. */
static void a_row_moves(void)
{
    enum { ROWS = 100000 };
    Many *many = make_many(ROWS, false);
    ArgandTree *tree;
    ArgandNodeId table;
    ArgandTimeUs now = 1;
    const ArgandTableState state = {.selected=3,.sort={ARGAND_TABLE_ASCENDING,1}};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=columns,.column_count=3,.source=many->source,.state=&state}, &table));
    CHECK(view(tree, table).sorting && many->asked == 0);
    CHECK(settle(tree, &now) > 2);
    CHECK(many->asked == ROWS && !view(tree, table).sorting);
    OK(argand_tree_publish(tree, size));
    /* A selection that came with the sort is a place in that order. */
    uint32_t row, moved;
    const uint32_t selected = view(tree, table).state.selected;
    OK(argand_table_row(tree, table, selected, &row));
    CHECK(selected == 3 && row != 3);
    many->changed = (uint64_t)row + 1;
    OK(argand_row_source_changed(many->source, row, 1, 1, 1));
    CHECK(view(tree, table).sorting && view(tree, table).state.selected == selected);
    CHECK(settle(tree, &now) > 2);
    CHECK(view(tree, table).state.selected == ROWS - 1);
    OK(argand_table_row(tree, table, ROWS - 1, &moved));
    CHECK(moved == row);
    /* One that is made while the rows are being put in order is a row that is seen. */
    OK(argand_table_set(tree, table, (ArgandTableState){.selected=ARGAND_TABLE_NONE}));
    OK(argand_table_set(tree, table, state));
    OK(argand_tree_publish(tree, size));
    click(tree, 2, 9);
    CHECK(popped(tree, ARGAND_TABLE_SELECTED, 8) && view(tree, table).sorting);
    OK(argand_table_row(tree, table, 8, &row));
    CHECK(settle(tree, &now) > 2);
    OK(argand_table_row(tree, table, view(tree, table).state.selected, &moved));
    CHECK(moved == row);
    argand_tree_destroy(tree);
    drop_many(many);
}

/* ---------------------------------------------------------------- changes */

static void write_cell(ArgandRowSource *source, uint64_t row, uint32_t column, ArgandRowCell cell)
{
    ArgandRowCell cells[3];
    OK(argand_row_source_read(source, &(ArgandRowRead){.first=row,.rows=1,.columns=3,.cells=cells}));
    char kept[3][32];
    for (uint32_t c = 0; c < 3; ++c) {
        CHECK(cells[c].text.count < sizeof kept[c]);
        if (cells[c].text.count) memcpy(kept[c], cells[c].text.data, cells[c].text.count);
        cells[c].text.data = kept[c];
    }
    cells[column] = cell;
    OK(argand_row_source_write(source, row, cells, 3));
}

static ArgandRowSource *people(uint32_t rows)
{
    ArgandRowSource *source;
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=3}, &source));
    for (uint32_t r = 0; r < rows; ++r) {
        char name[16], count[16];
        (void)snprintf(name, sizeof name, "p%02u", (unsigned)r);
        (void)snprintf(count, sizeof count, "%u", (unsigned)((r * 7) % 100));
        OK(argand_row_source_write(source, r, (ArgandRowCell[]){{.text=text(name)},{.text=text(count)},{.text=text("-")}}, 3));
    }
    return source;
}

static void one_cell(void)
{
    ArgandRowSource *source = people(30);
    ArgandTree *tree;
    ArgandNodeId table, second;
    ArgandTree *other;
    ArgandTimeUs now = 1;
    ArgandTableState state = {.selected=1,.first_row=5};
    ArgandTableOptions options = {.columns=columns,.column_count=3,.source=source,.position=true,.state=&state};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_tree_create(NULL, &other));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_table_mount(other, root, interactive, &(ArgandTableOptions){.columns=columns,.column_count=1,.source=source}, &second));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_publish(other, size));
    glyphs(tree, 1, 1, "p05");

    /* One changed cell is one drawn cell: the column's width in one line. The other table has no such column. */
    write_cell(source, 7, 1, (ArgandRowCell){.text=text("4711"),.foreground=red,.background=dark});
    OK(argand_tree_publish(tree, size));
    CHECK(is(damaged(tree), 11, 3, 8, 1));
    glyphs(tree, 11, 3, "4711");
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){11,3}, &cell));
    CHECK(same_colour(cell.style.foreground, red) && same_colour(cell.style.background, dark));
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){18,3}, &cell));
    CHECK(same_colour(cell.style.background, dark));
    as_new(tree, table, options);
    ArgandDamageView damage;
    OK(argand_tree_publish(other, size));
    OK(argand_tree_damage(other, &damage));
    CHECK(damage.reason == ARGAND_DAMAGE_EXPLICIT || (damage.reason == ARGAND_DAMAGE_PARTIAL && !damage.count));

    /* A row that is not in view changes nothing on the screen; in the selected row the cell's own colours rest. */
    write_cell(source, 20, 1, (ArgandRowCell){.text=text("1")});
    CHECK(!argand_tree_next_update(tree).scheduled);
    state = view(tree, table).state;
    state.selected = 7;
    OK(argand_table_set(tree, table, state));
    OK(argand_tree_publish(tree, size));
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){11,3}, &cell));
    CHECK(!same_colour(cell.style.foreground, red) && !same_colour(cell.style.background, dark));
    as_new(tree, table, options);

    /* In order, the row is found where it stands; a change of the column it is sorted by moves it in the next step. */
    state = (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_DESCENDING,1}};
    OK(argand_table_set(tree, table, state));
    CHECK(!view(tree, table).sorting);
    OK(argand_tree_publish(tree, size));
    glyphs(tree, 1, 1, "p07");
    write_cell(source, 7, 2, (ArgandRowCell){.text=text("top")});
    OK(argand_tree_publish(tree, size));
    CHECK(is(damaged(tree), 19, 1, 10, 1));
    as_new(tree, table, options);
    state.selected = 0;
    OK(argand_table_set(tree, table, state));
    write_cell(source, 7, 1, (ArgandRowCell){.text=text("-1")});
    CHECK(view(tree, table).sorting);
    CHECK(settle(tree, &now) == 1 && !view(tree, table).sorting && view(tree, table).state.selected == 29);
    OK(argand_tree_publish(tree, size));
    as_new(tree, table, options);

    /* Two trees, one source: gone, neither shows a row. */
    argand_row_source_destroy(source);
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_publish(other, size));
    CHECK(!view(tree, table).rows && !view(other, second).rows && view(tree, table).state.selected == ARGAND_TABLE_NONE);
    glyphs(tree, 1, 0, "Name");
    glyphs(tree, 1, 1, "   ");
    CHECK(argand_table_row(tree, table, 0, &(uint32_t){0}) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
    argand_tree_destroy(other);
}

static void add(ArgandRowSource *source, const char *name, const char *count)
{
    ArgandRowSourceView seen;
    OK(argand_row_source_view(source, &seen));
    OK(argand_row_source_write(source, seen.rows, (ArgandRowCell[]){{.text=text(name)},{.text=text(count)},{0}}, 3));
}

static void growth(void)
{
    ArgandRowSource *source = people(4);
    ArgandTree *tree;
    ArgandNodeId table;
    ArgandTimeUs now = 1;
    ArgandTableOptions options = {.columns=columns,.column_count=3,.source=source,.position=true,.follow=true,.preferred_rows=2};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    add(source, "five", "5");
    OK(argand_tree_publish(tree, size));
    ArgandDamageView damage;
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.reason == ARGAND_DAMAGE_PARTIAL);
    for (size_t i = 0; i < damage.count; ++i)
        CHECK(damage.rects[i].origin.y == 5 || damage.rects[i].origin.x == 29);
    glyphs(tree, 1, 5, "five");
    as_new(tree, table, options);
    for (uint32_t i = 6; i < 14; ++i) {
        char name[16];
        (void)snprintf(name, sizeof name, "r%02u", (unsigned)i);
        add(source, name, "9");
        OK(argand_tree_publish(tree, size));
        as_new(tree, table, options);
    }
    /* It followed. A person who scrolled up is left where they are. */
    CHECK(view(tree, table).first_row == 3 && view(tree, table).rows == 13);
    glyphs(tree, 1, 10, "r13");
    ArgandTableState state = view(tree, table).state;
    state.first_row = 1;
    state.selected = 2;
    OK(argand_table_set(tree, table, state));
    OK(argand_tree_publish(tree, size));
    add(source, "more", "3");
    OK(argand_tree_publish(tree, size));
    CHECK(view(tree, table).first_row == 1 && view(tree, table).state.selected == 2);
    as_new(tree, table, options);

    /* Sorted, a row that is added stands last until the next step, and one that goes takes the selection with it. */
    state.sort = (ArgandTableSort){ARGAND_TABLE_ASCENDING,1};
    state.first_row = 0;
    state.selected = 0;
    OK(argand_table_set(tree, table, state));
    add(source, "least", "-5");
    CHECK(view(tree, table).sorting);
    CHECK(settle(tree, &now) == 1 && view(tree, table).state.selected == 1);
    OK(argand_tree_publish(tree, size));
    glyphs(tree, 1, 1, "least");
    as_new(tree, table, options);
    OK(argand_row_source_resize(source, 1));
    CHECK(view(tree, table).state.selected == 0 && view(tree, table).rows == 1);
    (void)settle(tree, &now);
    OK(argand_tree_publish(tree, size));
    as_new(tree, table, options);
    OK(argand_row_source_resize(source, 0));
    CHECK(view(tree, table).state.selected == ARGAND_TABLE_NONE);
    (void)settle(tree, &now);
    OK(argand_tree_publish(tree, size));
    as_new(tree, table, options);
    /* A table that is gone hears nothing more. */
    OK(argand_tree_remove(tree, table));
    add(source, "late", "1");
    argand_tree_destroy(tree);
    argand_row_source_destroy(source);
}

/* A source that sorts is asked for the order, and is never read through. */
static void a_source_that_sorts(void)
{
    Many *many = make_many(5000000000u, true);
    ArgandTree *tree;
    ArgandNodeId table;
    const ArgandTableState state = {.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_DESCENDING,0}};
    const ArgandTableOptions options = {.columns=columns,.column_count=3,.source=many->source,.state=&state};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    CHECK(many->asked == 10 && many->order == ARGAND_ROWS_DESCENDING && view(tree, table).rows == ARGAND_TABLE_NONE - 1);
    CHECK(!view(tree, table).sorting);
    glyphs(tree, 1, 1, "row 49999");
    /* Where a changed row stands only the source knows: the table is drawn whole. */
    OK(argand_row_source_changed(many->source, 9, 1, 2, 1));
    OK(argand_tree_publish(tree, size));
    CHECK(is(damaged(tree), 0, 0, 30, 11));
    OK(argand_row_source_resize(many->source, 5000000001u));
    OK(argand_tree_publish(tree, size));
    CHECK(is(damaged(tree), 0, 0, 30, 11));

    many->meddle = true;
    OK(argand_row_source_changed(many->source, 0, 1, 0, 0));
    OK(argand_tree_publish(tree, size));
    many->meddle = false;

    /* An error leaves the frame, and so does a cell that is too long. */
    many->result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    OK(argand_row_source_changed(many->source, 0, 1, 0, 0));
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    glyphs(tree, 1, 1, "row 5");
    many->result = ARGAND_RESULT_OK;
    many->long_cell = true;
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OUT_OF_RANGE);
    many->long_cell = false;
    OK(argand_tree_publish(tree, size));
    CHECK(argand_row_source_changed(many->source, 0, 1, 3, 0) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_row_source_changed(many->source, 5000000001u, 1, 0, 0) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
    drop_many(many);
}

static void refusals(void)
{
    ArgandRowSource *source = people(3);
    ArgandTree *tree;
    ArgandNodeId table;
    const ArgandByteView cell[3] = {{0}};
    OK(argand_tree_create(NULL, &tree));
    const ArgandTableOptions wrong[] = {
        {.columns=columns,.column_count=3,.source=source,.row_count=3},
        {.columns=columns,.column_count=3,.source=source,.cells=cell,.cell_count=3},
        {.columns=columns,.column_count=3,.source=source,.paged=true},
        {.columns=columns,.column_count=3,.source=source,.links=cell},
        {.columns=columns,.column_count=3,.row_count=1,.cells=cell,.cell_count=3,.follow=true}};
    for (size_t i = 0; i < COUNT(wrong); ++i)
        CHECK(argand_table_mount(tree, root, interactive, &wrong[i], &table) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandTableColumn four[4] = {columns[0],columns[1],columns[2],columns[2]};
    CHECK(argand_table_mount(tree, root, interactive, &(ArgandTableOptions){.columns=four,.column_count=4,.source=source}, &table) ==
          ARGAND_RESULT_OUT_OF_RANGE);
    /* A table refused lets go of the source. */
    add(source, "on", "1");
    argand_tree_destroy(tree);
    argand_row_source_destroy(source);

    /* Any allocation may fail, sorting included, and nothing is lost. */
    for (long after = 0;; ++after) {
        Budget budget = {.remaining=after};
        const ArgandAllocator allocator = {&budget,budget_allocate,budget_release};
        const ArgandTableState state = {.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_ASCENDING,1}};
        ArgandTimeUs now = 1;
        source = people(30);
        ArgandResult result = argand_tree_create(&allocator, &tree);
        if (result == ARGAND_RESULT_OK) {
            result = argand_table_mount(tree, root, interactive,
                &(ArgandTableOptions){.columns=columns,.column_count=3,.source=source,.state=&state}, &table);
            if (result == ARGAND_RESULT_OK) {
                write_cell(source, 9, 1, (ArgandRowCell){.text=text("500")});
                result = argand_tree_tick(tree, now, ARGAND_MOTION_FULL);
                /* What failed goes on where it stopped. */
                if (result == ARGAND_RESULT_ALLOCATION_FAILED) {
                    CHECK(view(tree, table).sorting);
                    budget.remaining = -1;
                    (void)settle(tree, &now);
                    CHECK(!view(tree, table).sorting);
                    uint32_t row;
                    OK(argand_table_row(tree, table, 29, &row));
                    CHECK(row == 9);
                }
            }
            if (result == ARGAND_RESULT_OK) result = argand_tree_publish(tree, size);
            argand_tree_destroy(tree);
        }
        argand_row_source_destroy(source);
        CHECK(!budget.live);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && after < 2000);
    }
}

/* ---------------------------------------------------------------- a table that is given all its cells anew */

static void the_same_but_one(void)
{
    ArgandTree *tree;
    ArgandNodeId table;
    char names[12][8];
    ArgandByteView cells[36], links[36] = {{0}};
    for (uint32_t r = 0; r < 12; ++r) {
        (void)snprintf(names[r], sizeof names[r], "q%02u", (unsigned)r);
        cells[r * 3] = text(names[r]);
        cells[r * 3 + 1] = text(names[r] + 1);
        cells[r * 3 + 2] = text("same");
    }
    ArgandTableOptions options = {.columns=columns,.column_count=3,.row_count=12,.cells=cells,.cell_count=36,.links=links};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_table_mount(tree, root, interactive, &options, &table));
    OK(argand_tree_publish(tree, size));
    cells[4 * 3 + 2] = text("other");
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    CHECK(is(damaged(tree), 19, 5, 11, 1));
    as_new(tree, table, options);
    /* Where a cell leads is seen too. */
    links[0] = text("https://a.example");
    options.link_foreground = red;
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    as_new(tree, table, options);
    links[3] = text("https://b.example");
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    CHECK(is(damaged(tree), 1, 2, 10, 1));
    as_new(tree, table, options);
    /* Sorted, a changed cell may move its row: what is in view is compared as it will stand. */
    const ArgandTableState state = {.selected=ARGAND_TABLE_NONE,.sort={ARGAND_TABLE_DESCENDING,1}};
    OK(argand_table_set(tree, table, state));
    OK(argand_tree_publish(tree, size));
    cells[1] = text("99");
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    as_new(tree, table, options);
    glyphs(tree, 1, 1, "q00");
    /* To a source with the same rows, and to one with others. */
    ArgandRowSource *source = people(12);
    options = (ArgandTableOptions){.columns=columns,.column_count=3,.source=source};
    OK(argand_table_configure(tree, table, &options));
    OK(argand_tree_publish(tree, size));
    as_new(tree, table, options);
    /* A press that began on other rows is no click. */
    ArgandDispatchResult dispatch;
    ArgandEvent input = {.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={.id=4,.position={2,3},
        .has_position=true,.button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY}};
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
    OK(argand_table_configure(tree, table, &options));
    input.kind = ARGAND_EVENT_POINTER_UP;
    input.data.pointer.pressed = 0;
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, NULL, &dispatch));
    CHECK(!popped(tree, ARGAND_TABLE_SELECTED, 2));
    argand_tree_destroy(tree);
    argand_row_source_destroy(source);
}

int main(void)
{
    held();
    a_million();
    a_row_moves();
    one_cell();
    growth();
    a_source_that_sorts();
    refusals();
    the_same_but_one();
    return EXIT_SUCCESS;
}
