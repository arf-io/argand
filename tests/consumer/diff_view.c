/* The view of a difference: what is drawn in one column and side by side, what folds, what a person does with it, texts that
 * come out of rows, and what is refused. */
#include <argand/diff_view.h>
#include <argand/property.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "diff_view consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define ROW(y, wanted) row_is(tree, y, wanted, __LINE__)
#define NONE ARGAND_DIFF_NONE

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandCellSize size = {40,12};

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
        if (cell.glyph.count && cell.lead.x != (int32_t)x) continue;
        if (cell.glyph.count) memcpy(out + count, cell.glyph.data, cell.glyph.count);
        else out[count] = ' ';
        count += cell.glyph.count ? cell.glyph.count : 1;
        if (cell.glyph.count && *cell.glyph.data != ' ') end = count;
        CHECK(count < sizeof out - 32);
    }
    if (end == strlen(wanted) && !memcmp(out, wanted, end)) return;
    fprintf(stderr, "diff_view consumer line %d: row %d is\n  \"%.*s\", not\n  \"%s\"\n", line, (int)y, (int)end, out, wanted);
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
static void lift(ArgandTree *tree, int32_t x, int32_t y) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_UP, x, y, false)); }
static void click(ArgandTree *tree, int32_t x, int32_t y) { press(tree, x, y); lift(tree, x, y); }

static bool wheel(ArgandTree *tree, int32_t dx, int32_t dy, uint32_t modifiers)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={5,1},.dx=dx,.dy=dy,.modifiers=modifiers}});
}

static ArgandDiffEvent told(ArgandTree *tree, ArgandDiffEventKind kind, int line)
{
    ArgandEventIntentView head;
    ArgandDiffEvent decoded = {0};
    if (!argand_tree_peek_event_intent(tree, &head) || argand_diff_event_decode(head, &decoded) != ARGAND_RESULT_OK || decoded.kind != kind) {
        fprintf(stderr, "diff_view consumer line %d: told %d, not %d\n", line, (int)decoded.kind, (int)kind);
        exit(EXIT_FAILURE);
    }
    argand_tree_pop_intent(tree);
    return decoded;
}
#define TOLD(kind) told(tree, ARGAND_DIFF_##kind, __LINE__)

static void nothing(const ArgandTree *tree, int line)
{
    ArgandEventIntentView head;
    if (!argand_tree_peek_event_intent(tree, &head)) return;
    fprintf(stderr, "diff_view consumer line %d: something was told\n", line);
    exit(EXIT_FAILURE);
}
#define NOTHING() nothing(tree, __LINE__)

static ArgandDiffShown seen(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandDiffShown result;
    OK(argand_diff_view_shown(tree, node, &result));
    return result;
}

static ArgandTree *shown(const ArgandDiffViewOptions *options, ArgandCellSize cells, ArgandNodeId *out)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_diff_view_mount(tree, root, interactive, options, out));
    OK(argand_tree_publish(tree, cells));
    OK(argand_tree_set_focus(tree, *out));
    OK(argand_tree_publish(tree, cells));
    return tree;
}

/* Twelve lines: the second changes, the tenth goes and one is new at the end. */
static const char before[] = "one\nint two = 2;\nthree\nfour\nfive\nsix\nseven\neight\nnine\nten\neleven\ntwelve\n";
static const char after[] = "one\nint two = 3;\nthree\nfour\nfive\nsix\nseven\neight\nnine\neleven\ntwelve\nthirteen";
#define TEXTS .before={before,sizeof before - 1},.after={after,sizeof after - 1},.compare={.context=1}
#define SHUT "\xe2\x96\xb8 "
#define WIDE_OPEN "\xe2\x96\xbe "
#define BAR "\xe2\x94\x82"

static const char patch[] =
    "diff --git a/old.txt b/new.txt\n--- a/old.txt\n+++ b/new.txt\n@@ -1,2 +1,2 @@ first\n one\n-two\n+2\n@@ -9 +9,2 @@\n nine\n+ten\n"
    "--- a/other\n+++ b/other\n@@ -4 +4 @@\n-x\n+y\n";

static void one_column(void)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){TEXTS}, size, &node);
    ROW(0, " 1  1   one");
    ROW(1, " 2    - int two = 2;");
    ROW(2, "    2 + int two = 3;");
    ROW(3, " 3  3   three");
    ROW(4, SHUT "5 unchanged lines");
    ROW(5, " 9  9   nine");
    ROW(6, "10    - ten");
    ROW(7, "11 10   eleven");
    ROW(8, "12 11   twelve");
    ROW(9, "   12 + thirteen  no line end");
    ROW(10, "");
    /* The line that went has its color to the edge, and only the digit is marked. */
    CHECK(same(ground(tree, 7, 1), ground(tree, 39, 1)) && !same(ground(tree, 7, 1), ground(tree, 7, 0)) && !same(ground(tree, 7, 1), ground(tree, 7, 2)));
    CHECK(same(ground(tree, 17, 1), ground(tree, 9, 1)) && !same(ground(tree, 18, 1), ground(tree, 17, 1)) && same(ground(tree, 19, 1), ground(tree, 17, 1)));
    CHECK(!same(ground(tree, 18, 2), ground(tree, 18, 1)));
    ArgandDiffShown is = seen(tree, node);
    CHECK(is.rows == 10 && is.visible_rows == 10 && !is.side_by_side && is.info.removed == 2 && is.info.added == 2 && is.info.sections == 3 && is.state.section == NONE);

    /* Without numbers, and in plain letters. */
    OK(argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){TEXTS,.bare=true,.ascii=true,.headings=true,.unchanged=text("times nothing")}));
    OK(argand_tree_publish(tree, size));
    ROW(0, "v 1                               -1 +1");
    ROW(1, "  one");
    ROW(2, "- int two = 2;");
    ROW(5, "> 5 times nothing");
    argand_tree_destroy(tree);
}

static void side_by_side(void)
{
    ArgandNodeId node;
    const ArgandCellSize wide = {45,10};
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){TEXTS,.layout=ARGAND_DIFF_SIDE_BY_SIDE}, wide, &node);
    ROW(0, " 1   one              " BAR " 1   one");
    ROW(1, " 2 - int two = 2;     " BAR " 2 + int two = 3;");
    ROW(3, SHUT "5 unchanged lines");
    ROW(5, "10 - ten              " BAR);
    ROW(6, "11   eleven           " BAR "10   eleven");
    ROW(8, "                      " BAR "12 + thirteen  no lin\xe2\x80\xa6");
    ArgandDiffShown is = seen(tree, node);
    CHECK(is.rows == 9 && is.side_by_side);
    /* A side is what a click means. Where there is no line on a side, nothing. */
    click(tree, 8, 1);
    ArgandDiffEvent event = TOLD(SELECTED);
    CHECK(event.section == 0 && event.line == 1);
    CHECK(TOLD(ACTIVATED).line == 1);
    click(tree, 30, 1);
    CHECK(TOLD(SELECTED).line == 2);
    CHECK(TOLD(ACTIVATED).line == 2);
    click(tree, 30, 5);
    NOTHING();
    /* The place stays when the sides are put below each other, and by width it is one column here. */
    OK(argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){TEXTS,.layout=ARGAND_DIFF_BY_WIDTH}));
    OK(argand_tree_publish(tree, wide));
    ROW(1, " 2    - int two = 2;");
    CHECK(seen(tree, node).state.line == 2 && !seen(tree, node).side_by_side);
    OK(argand_tree_publish(tree, (ArgandCellSize){100,10}));
    CHECK(seen(tree, node).side_by_side);
    argand_tree_destroy(tree);
}

/* Both sides hold every line once and in order, and each pair is in one row, whatever was compared. */
static void all_beside(void)
{
    uint32_t seed = 7;
    for (int round = 0; round < 300; ++round) {
        char texts[2][256];
        size_t counts[2] = {0,0};
        for (int t = 0; t < 2; ++t) for (int i = 0; i < 12; ++i) {
            seed = seed * 1103515245u + 12345u;
            counts[t] += (size_t)snprintf(texts[t] + counts[t], sizeof texts[t] - counts[t], "word%c more\n", (int)('a' + (seed >> 16) % 5));
        }
        ArgandNodeId node;
        const ArgandDiffViewOptions options = {.before={texts[0],counts[0]},.after={texts[1],counts[1]},.compare={.whole=true},.layout=ARGAND_DIFF_SIDE_BY_SIDE};
        ArgandTree *tree = shown(&options, (ArgandCellSize){60,30}, &node);
        const ArgandFrame *frame = argand_tree_frame(tree);
        const uint32_t rows = seen(tree, node).rows;
        int last[2] = {0,0};
        for (uint32_t y = 0; y < rows; ++y) {
            int numbers[2] = {0,0};
            char signs[2];
            for (int side = 0; side < 2; ++side) {
                ArgandCellView cell;
                const int32_t x = side ? 30 : 0;
                for (int32_t i = 0; i < 2; ++i) {
                    OK(argand_frame_cell(frame, (ArgandCellPoint){x + i,(int32_t)y}, &cell));
                    if (cell.glyph.count && *cell.glyph.data >= '0' && *cell.glyph.data <= '9') numbers[side] = numbers[side] * 10 + *cell.glyph.data - '0';
                }
                OK(argand_frame_cell(frame, (ArgandCellPoint){x + 3,(int32_t)y}, &cell));
                signs[side] = cell.glyph.count ? *cell.glyph.data : ' ';
                if (numbers[side]) { CHECK(numbers[side] == last[side] + 1); last[side] = numbers[side]; }
            }
            CHECK(numbers[0] || numbers[1]);
            CHECK((signs[0] == '-' || signs[0] == ' ') && (signs[1] == '+' || signs[1] == ' '));
            if (signs[0] == ' ' && signs[1] == ' ') CHECK(numbers[0] && numbers[1]);
        }
        CHECK(last[0] == 12 && last[1] == 12);
        const ArgandDiff *diff;
        OK(argand_diff_view_diff(tree, node, &diff));
        argand_tree_destroy(tree);
    }
}

static void folds(void)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){TEXTS,.headings=true}, size, &node);
    bool folded;
    OK(argand_diff_view_folded(tree, node, 1, &folded));
    CHECK(folded);
    click(tree, 3, 5);
    ArgandDiffEvent event = TOLD(SELECTED);
    CHECK(event.section == 1 && event.line == NONE);
    CHECK(TOLD(UNFOLDED).section == 1);
    OK(argand_tree_publish(tree, size));
    ROW(5, WIDE_OPEN "5 unchanged lines");
    ROW(6, " 4  4   four");
    ROW(10, " 8  8   eight");
    /* Another text, a line longer in front: what a person opened stays open, and what was selected selected. */
    char longer[sizeof before + 8], newer[sizeof after + 8];
    strcpy(strcpy(longer, "zero\n") + 5, before);
    strcpy(strcpy(newer, "zero\n") + 5, after);
    OK(argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){.before=text(longer),.after=text(newer),.compare={.context=1},.headings=true}));
    OK(argand_diff_view_folded(tree, node, 1, &folded));
    CHECK(!folded && seen(tree, node).rows == 18);
    OK(argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){TEXTS,.headings=true}));
    /* A line that is folded away gives its selection to the heading. */
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){1,6,0,0}));
    OK(argand_tree_publish(tree, size));
    OK(argand_diff_view_fold(tree, node, 1, true));
    CHECK(seen(tree, node).state.section == 1 && seen(tree, node).state.line == NONE);
    /* And setting a line opens what it is in. */
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){1,6,0,0}));
    OK(argand_diff_view_folded(tree, node, 1, &folded));
    CHECK(!folded && seen(tree, node).state.line == 6);
    /* A line alone finds what it is in. */
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){NONE,13,0,0}));
    CHECK(seen(tree, node).state.section == 2);
    CHECK(argand_diff_view_set(tree, node, (ArgandDiffState){NONE,14,0,0}) == ARGAND_RESULT_OUT_OF_RANGE);
    NOTHING();
    OK(argand_diff_view_fold(tree, node, NONE, true));
    CHECK(seen(tree, node).rows == 3);
    OK(argand_diff_view_fold(tree, node, NONE, false));
    CHECK(seen(tree, node).rows == 3 + 14);
    /* Right and Left do as a click does. */
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){0,NONE,0,0}));
    OK(argand_tree_publish(tree, size));
    CHECK(key(tree, ARGAND_KEY_LEFT));
    CHECK(TOLD(FOLDED).section == 0);
    CHECK(key(tree, ARGAND_KEY_LEFT));
    NOTHING();
    CHECK(key(tree, ARGAND_KEY_RIGHT));
    CHECK(TOLD(UNFOLDED).section == 0);
    CHECK(key(tree, ARGAND_KEY_ENTER));
    CHECK(TOLD(FOLDED).section == 0);
    argand_tree_destroy(tree);
}

static void of_patch(void)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){.patch=text(patch)}, (ArgandCellSize){40,14}, &node);
    ROW(0, WIDE_OPEN "new.txt \xe2\x86\x90 old.txt               -1 +2");
    ROW(1, WIDE_OPEN "1 first                         -1 +1");
    ROW(2, " 1  1   one");
    ROW(3, " 2    - two");
    ROW(4, "    2 + 2");
    ROW(5, WIDE_OPEN "9                               -0 +1");
    ROW(8, WIDE_OPEN "other                           -1 +1");
    ROW(9, WIDE_OPEN "4                               -1 +1");
    /* A file folds with all its parts, and gives them back as they were. */
    OK(argand_diff_view_fold(tree, node, 1, true));
    OK(argand_diff_view_fold(tree, node, 0, true));
    OK(argand_tree_publish(tree, (ArgandCellSize){40,14}));
    ROW(0, SHUT "new.txt \xe2\x86\x90 old.txt               -1 +2");
    ROW(1, WIDE_OPEN "other                           -1 +1");
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){1,2,0,0}));
    OK(argand_tree_publish(tree, (ArgandCellSize){40,14}));
    ROW(4, "    2 + 2");
    /* The file is folded over the selected line. */
    OK(argand_diff_view_fold(tree, node, 0, true));
    CHECK(seen(tree, node).state.section == 0 && seen(tree, node).state.line == NONE);
    argand_tree_destroy(tree);
}

static void moves(void)
{
    ArgandNodeId node;
    const ArgandCellSize low = {40,4};
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){TEXTS}, low, &node);
    CHECK(key(tree, ARGAND_KEY_DOWN));
    CHECK(TOLD(SELECTED).line == 0);
    CHECK(type(tree, "n"));
    CHECK(TOLD(SELECTED).line == 1);
    CHECK(type(tree, "n"));
    CHECK(TOLD(SELECTED).line == 10);
    CHECK(TOLD(SCROLLED).row == 3);
    CHECK(type(tree, "n"));
    CHECK(TOLD(SELECTED).line == 13);
    CHECK(TOLD(SCROLLED).row == 6);
    CHECK(type(tree, "n"));
    NOTHING();
    CHECK(type(tree, "p"));
    CHECK(TOLD(SELECTED).line == 10);
    CHECK(type(tree, "p"));
    CHECK(TOLD(SELECTED).line == 1);
    CHECK(TOLD(SCROLLED).row == 1);
    CHECK(!type(tree, "x"));
    CHECK(key(tree, ARGAND_KEY_END));
    CHECK(TOLD(SELECTED).line == 13);
    CHECK(TOLD(SCROLLED).row == 6);
    CHECK(key(tree, ARGAND_KEY_PAGE_UP));
    CHECK(TOLD(SELECTED).line == 10);
    CHECK(key(tree, ARGAND_KEY_HOME));
    CHECK(TOLD(SELECTED).line == 0);
    CHECK(TOLD(SCROLLED).row == 0);
    CHECK(key(tree, ARGAND_KEY_UP));
    NOTHING();
    CHECK(wheel(tree, 0, 3, 0));
    CHECK(TOLD(SCROLLED).row == 3);
    CHECK(wheel(tree, 0, 30, 0));
    CHECK(TOLD(SCROLLED).row == 6);
    CHECK(!wheel(tree, 0, 1, 0));
    NOTHING();
    /* The property is the line. */
    ArgandValue value;
    OK(argand_tree_property_get(tree, (ArgandPropertyRef){node,ARGAND_PROPERTY_SELECTED}, &value));
    CHECK(value.as.u64 == 0);
    OK(argand_tree_property_set(tree, (ArgandPropertyRef){node,ARGAND_PROPERTY_SELECTED}, (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=13}));
    CHECK(seen(tree, node).state.section == 2);
    CHECK(argand_tree_property_set(tree, (ArgandPropertyRef){node,ARGAND_PROPERTY_SELECTED}, (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=5}) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
}

static void sideways(void)
{
    ArgandNodeId node;
    static const char left[] = "a\tb\r\n\xe5\xad\x97\xe5\xad\x97 0123456789 0123456789 end\n", right[] = "a\tb\n\xe5\xad\x97\xe5\xad\x97 0123456789 0123456780 end\n";
    const ArgandCellSize small = {41,4};
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){.before=text(left),.after=text(right),.layout=ARGAND_DIFF_SIDE_BY_SIDE,.bare=true}, small, &node);
    /* A tab goes to its stop, and a return that is not there any more is what changed. */
    ROW(0, "- a   b\xe2\x90\x8d            " BAR "+ a   b");
    CHECK(!same(ground(tree, 7, 0), ground(tree, 6, 0)));
    ROW(1, "- \xe5\xad\x97\xe5\xad\x97 0123456789 01" BAR "+ \xe5\xad\x97\xe5\xad\x97 0123456789 01");
    CHECK(key(tree, ARGAND_KEY_RIGHT));
    CHECK(TOLD(SCROLLED).column == 4);
    OK(argand_tree_publish(tree, small));
    ROW(1, "-  0123456789 012345" BAR "+  0123456789 012345");
    CHECK(wheel(tree, 0, -1, ARGAND_MOD_SHIFT));
    CHECK(TOLD(SCROLLED).column == 0);
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){NONE,NONE,0,3}));
    OK(argand_tree_publish(tree, small));
    /* Half a letter is none. */
    ROW(1, "-   0123456789 01234" BAR "+   0123456789 01234");
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){NONE,NONE,0,1000}));
    CHECK(wheel(tree, -1, 0, 0));
    CHECK(TOLD(SCROLLED).column < 24);
    argand_tree_destroy(tree);
    /* A line with no end is cut before it is looked at. */
    char *endless = malloc(1000001);
    CHECK(endless);
    memset(endless, 'x', 1000000);
    endless[1000000] = 0;
    tree = shown(&(ArgandDiffViewOptions){.before=text(endless),.after=text("y")}, small, &node);
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){NONE,NONE,0,UINT32_MAX}));
    OK(argand_tree_publish(tree, small));
    free(endless);
    argand_tree_destroy(tree);
}

static void from_rows(void)
{
    ArgandRowSource *source;
    OK(argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns=1}, &source));
    const ArgandRowCell cells[] = {{.text={"one",3}},{.text={"two",3}},{.text={"three",5}}};
    OK(argand_row_source_write(source, 0, cells, 3));
    ArgandNodeId node;
    ArgandTree *tree = shown(&(ArgandDiffViewOptions){.before=text("one\n2\nthree\n"),.after_source=source}, size, &node);
    ROW(1, "2   - 2");
    ROW(2, "  2 + two");
    ROW(3, "3 3   three");
    OK(argand_diff_view_set(tree, node, (ArgandDiffState){0,3,0,0}));
    const ArgandRowCell four = {.text={"four",4}};
    OK(argand_row_source_write(source, 3, &four, 1));
    OK(argand_tree_tick(tree, 1, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, size));
    ROW(4, "  4 + four");
    CHECK(seen(tree, node).state.line == 3 && seen(tree, node).info.added == 2);
    NOTHING();
    /* Gone is empty, not dangling. */
    argand_row_source_destroy(source);
    OK(argand_tree_tick(tree, 2, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, size));
    ROW(0, "1   - one");
    CHECK(seen(tree, node).info.added == 0 && seen(tree, node).info.removed == 3);
    argand_tree_destroy(tree);
}

static void refused(void)
{
    ArgandTree *tree;
    ArgandNodeId node = {0};
    OK(argand_tree_create(NULL, &tree));
#define BAD(...) CHECK(argand_diff_view_mount(tree, root, interactive, &(ArgandDiffViewOptions){__VA_ARGS__}, &node) == ARGAND_RESULT_INVALID_ARGUMENT)
    BAD(TEXTS, .patch=text(patch));
    BAD(TEXTS, .layout=(ArgandDiffLayout)3);
    BAD(TEXTS, .tab_stop=17);
    BAD(.before={"\xff",1});
    BAD(.patch={"--- a\n+++ b\n@@ -1 +1 @@\n-x\n",27});
    BAD(.before={NULL,1});
    BAD(TEXTS, .unchanged=text("two\nlines"));
    const ArgandDiffState nowhere = {9,NONE,0,0}, headless = {0,NONE,0,0};
    CHECK(argand_diff_view_mount(tree, root, interactive, &(ArgandDiffViewOptions){TEXTS,.state=&nowhere}, &node) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_diff_view_mount(tree, root, interactive, &(ArgandDiffViewOptions){TEXTS,.state=&headless}, &node) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_diff_view_mount(tree, root, interactive, NULL, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Nothing at all is a view as well. */
    OK(argand_diff_view_mount(tree, root, interactive, &(ArgandDiffViewOptions){0}, &node));
    OK(argand_tree_publish(tree, size));
    CHECK(seen(tree, node).rows == 0);
    OK(argand_tree_set_focus(tree, node));
    CHECK(!key(tree, ARGAND_KEY_DOWN));
    bool folded;
    CHECK(argand_diff_view_fold(tree, node, 0, true) == ARGAND_RESULT_OUT_OF_RANGE && argand_diff_view_folded(tree, node, 0, &folded) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){TEXTS}));
    CHECK(argand_diff_view_fold(tree, node, 0, true) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* What is refused changes nothing. */
    CHECK(argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){.before={"\xff",1}}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_view_set(tree, node, (ArgandDiffState){0,NONE,0,0}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(seen(tree, node).rows == 10);
    ArgandDiffEvent event;
    CHECK(argand_diff_event_decode((ArgandEventIntentView){0}, &event) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

typedef struct Meter { uint64_t left; } Meter;
static void *meter_allocate(void *context, size_t size_of, size_t alignment)
{
    Meter *meter = context;
    (void)alignment;
    if (!meter->left) return NULL;
    --meter->left;
    return malloc(size_of);
}
static void meter_release(void *context, void *memory, size_t size_of, size_t alignment)
{
    (void)context; (void)size_of; (void)alignment;
    free(memory);
}

/* However little memory there is: it works or it is as it was. */
static void without_memory(void)
{
    bool done = false;
    for (uint64_t allowed = 0; !done && allowed < 4000; ++allowed) {
        Meter meter = {UINT64_MAX};
        ArgandAllocator allocator = {&meter,meter_allocate,meter_release};
        ArgandTree *tree;
        ArgandNodeId node;
        OK(argand_tree_create(&allocator, &tree));
        OK(argand_diff_view_mount(tree, root, interactive, &(ArgandDiffViewOptions){TEXTS}, &node));
        OK(argand_tree_publish(tree, size));
        meter.left = allowed;
        ArgandResult result = argand_diff_view_configure(tree, node, &(ArgandDiffViewOptions){.patch=text(patch)});
        CHECK(result == ARGAND_RESULT_OK || (result == ARGAND_RESULT_ALLOCATION_FAILED && seen(tree, node).rows == 10));
        if (result == ARGAND_RESULT_OK) result = argand_diff_view_fold(tree, node, 0, true);
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        if (result == ARGAND_RESULT_OK) result = argand_tree_publish(tree, size);
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        done = result == ARGAND_RESULT_OK;
        meter.left = UINT64_MAX;
        OK(argand_tree_publish(tree, size));
        argand_tree_destroy(tree);
    }
    CHECK(done);
}

/* The stock style is what no style is, and one color of it can be another. */
static void colors(void)
{
    for (int own = 0; own < 2; ++own) {
        ArgandTree *tree;
        ArgandNodeId node;
        ArgandDiffStyle style = argand_diff_style_default();
        const ArgandRgba removed = style.removed.background, added = style.added.background;
        if (own) style.added.background = (ArgandRgba){1,2,3,255};
        OK(argand_tree_create(NULL, &tree));
        OK(argand_diff_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled=true},
                                  &(ArgandDiffViewOptions){.before=text("a\n"),.after=text("b\n"),.style=own ? &style : NULL}, &node));
        OK(argand_tree_publish(tree, size));
        CHECK(same(ground(tree, 20, 0), removed) && !same(removed, added));
        CHECK(same(ground(tree, 20, 1), own ? (ArgandRgba){1,2,3,255} : added));
        argand_tree_destroy(tree);
    }
}

int main(void)
{
    one_column();
    side_by_side();
    all_beside();
    folds();
    of_patch();
    moves();
    sideways();
    from_rows();
    refused();
    colors();
    without_memory();
    return EXIT_SUCCESS;
}
