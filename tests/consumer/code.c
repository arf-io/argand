/* The code component: its rows and colors, numbers, wrapping and tabs, a viewport around it, and what it refuses. */
#include <argand/code.h>
#include <argand/viewport.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
#define OK(x) CHECK((x) == ARGAND_RESULT_OK)

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

/* The letter of a color is its red. */
#define INK(letter) {letter, 1, 2, 255}
static const ArgandCodeStyle inks = {.foreground = {INK('.'), INK('c'), INK('k'), INK('t'), INK('n'), INK('s'), INK('0'), INK('a'), INK('f')},
                                     .background = INK('B'), .numbers = INK('N')};
static const ArgandMountOptions still = {.enabled = true};

/* The rows without the spaces behind them, each ended by a /; or the letters of their colors. */
static const char *rows_of(const ArgandTree *tree, bool colors)
{
    static char out[1 << 14];
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandCellSize size = argand_frame_size(frame);
    size_t at = 0;
    for (uint32_t y = 0; y < size.rows; ++y) {
        size_t end = at;
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell));
            if (cell.lead.x != (int32_t)x) continue;
            CHECK(cell.style.background.red == 'B' && at + cell.glyph.count + 3 < sizeof out);
            if (!cell.glyph.count || (cell.glyph.count == 1 && cell.glyph.data[0] == ' ')) out[at++] = ' ';
            else if (colors) out[at++] = (char)cell.style.foreground.red, end = at;
            else memcpy(out + at, cell.glyph.data, cell.glyph.count), at += cell.glyph.count, end = at;
        }
        out[at = end] = '/';
        ++at;
    }
    while (at > 1 && out[at - 1] == '/' && out[at - 2] == '/') --at;
    out[at] = 0;
    return out;
}

static ArgandTree *shown(ArgandCodeOptions options, ArgandCellSize size, ArgandNodeId *node)
{
    ArgandTree *tree;
    if (!options.style) options.style = &inks;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_code_mount(tree, (ArgandNodeId){0}, still, &options, node));
    OK(argand_tree_publish(tree, size));
    return tree;
}

static void draws(int line, ArgandCodeOptions options, uint32_t columns, const char *text, const char *colors)
{
    ArgandNodeId node;
    ArgandTree *tree = shown(options, (ArgandCellSize){columns, 8}, &node);
    if (strcmp(rows_of(tree, false), text) || (colors && strcmp(rows_of(tree, true), colors))) {
        fprintf(stderr, "line %d\n got  %s\n want %s\n", line, rows_of(tree, false), text);
        fprintf(stderr, " got  %s\n want %s\n", rows_of(tree, true), colors ? colors : "any");
        exit(1);
    }
    argand_tree_destroy(tree);
}
#define DRAWS(columns, text, colors, ...) draws(__LINE__, (ArgandCodeOptions){__VA_ARGS__}, columns, text, colors)

static void drawing(void)
{
    const char *const source = "int a; /* b\r\n\tc */ return 7;\n\nd\n";
    DRAWS(24, "int a; /* b/    c */ return 7;//d/", "ttt .. cc c/    c cc kkkkkk 0.//./", .text = view(source), .language = view("C"));
    DRAWS(24, "int a; /* b/    c */ return 7;//d/", "... .. .. ./    . .. ...... ..//./", .text = view(source));
    DRAWS(24, "int a; /* b/  c */ return 7;//d/", NULL, .text = view(source), .tab_stop = 2);
    /* A line that is too long: an ellipsis, or the next row. */
    DRAWS(8, "int a; \xe2\x80\xa6/    c *\xe2\x80\xa6//d/", NULL, .text = view(source), .language = view("c"));
    DRAWS(8, "abcdefgh/ij/k/", "ssssssss/ss/s/", .text = view("abcdefghij\nk"), .wrap = true, .style = &(ArgandCodeStyle){.foreground = {INK('s')}, .background = INK('B')});
    /* Numbers stand at the end of their column. A row that goes on has none. */
    DRAWS(12, " 9  ab/10  cd/11  if/", " N  ../NN  ../NN  kk/", .text = view("ab\ncd\nif"), .language = view("py"), .numbers = true, .first_number = 9);
    DRAWS(7, "1  abcd/   ef/2  g/", NULL, .text = view("abcdef\ng\n"), .numbers = true, .wrap = true);
    DRAWS(9, "\xe6\xbc\xa2\xe5\xad\x97 \xf0\x9f\x98\x80/", NULL, .text = view("\xe6\xbc\xa2\xe5\xad\x97 \xf0\x9f\x98\x80"));
    DRAWS(9, "/", NULL, .text = view(""));
    const ArgandCodeLanguage own = {.names = view("pond c"), .keywords = view("duck")};
    DRAWS(9, "duck int/", "kkkk .../", .text = view("duck int"), .language = view("c"), .languages = &own, .language_count = 1);
}

/* In a viewport it has all of its rows, and only those in view are drawn. */
static void scrolling(void)
{
    static char lines[40000];
    size_t at = 0;
    for (int i = 0; i < 5000; ++i) lines[at++] = (char)('a' + i % 26), lines[at++] = '\n';
    ArgandTree *tree;
    ArgandNodeId window, node;
    ArgandViewportView seen;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_viewport_mount(tree, (ArgandNodeId){0}, still, (ArgandViewportOptions){.scroll_rows = true, .requested = {0, 4998}}, &window));
    OK(argand_code_mount(tree, window, still, &(ArgandCodeOptions){.text = {lines, at}, .style = &inks, .numbers = true}, &node));
    OK(argand_tree_publish(tree, (ArgandCellSize){10, 3}));
    OK(argand_viewport_view(tree, window, &seen));
    CHECK(seen.content.rows == 5000 && seen.effective.rows == 4997);
    CHECK(!strcmp(rows_of(tree, false), "4998  f/4999  g/5000  h/"));
    argand_tree_destroy(tree);
}

static void replacing_and_refusing(void)
{
    ArgandNodeId node, untouched = {0};
    ArgandTree *tree = shown((ArgandCodeOptions){.text = view("if a"), .language = view("c")}, (ArgandCellSize){12, 2}, &node);
    const ArgandCodeOptions bad[] = {
        {.text = view("x"), .language = view("klingon")}, {.text = {NULL, 1}}, {.text = view("\xff")}, {.text = view("x"), .language_count = 1, .language = view("c")},
        {.text = view("x"), .style = &(ArgandCodeStyle){.width = {ARGAND_WIDTH_ONE, 3}}},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        CHECK(argand_code_configure(tree, node, &bad[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_code_mount(tree, node, still, &bad[i], &untouched) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    CHECK(argand_code_configure(tree, node, &(ArgandCodeOptions){.text = view("12345"), .max_bytes = 4}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_code_configure(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_code_configure(NULL, node, &bad[0]) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_code_mount(tree, node, still, NULL, &untouched) == ARGAND_RESULT_INVALID_ARGUMENT && !untouched.tree);
    OK(argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT));
    OK(argand_tree_publish(tree, (ArgandCellSize){12, 2}));
    CHECK(!strcmp(rows_of(tree, true), "kk ./"));
    OK(argand_code_configure(tree, node, &(ArgandCodeOptions){.text = view("1234"), .max_bytes = 4, .style = &inks, .language = view("go")}));
    OK(argand_tree_publish(tree, (ArgandCellSize){12, 2}));
    CHECK(!strcmp(rows_of(tree, true), "0000/"));
    argand_tree_destroy(tree);
}

int main(void)
{
    drawing();
    scrolling();
    replacing_and_refusing();
    puts("code: colors, numbers, tabs, wrapping, five thousand lines in a viewport, and what is refused");
    return 0;
}
