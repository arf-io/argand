/* Markdown and code as a person sees them: rows of a frame, in letters, and the same rows with one letter for each color.
 * Then text that arrives in pieces, which must end as the whole does; what is refused; and texts made to be slow. */
#include <argand/component.h>
#include <argand/layout.h>
#include <argand/markdown.h>
#include <argand/viewport.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
#define OK(x) CHECK((x) == ARGAND_RESULT_OK)

static int wrong;

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

/* A color that says which part it is for: the letter is its red. */
#define INK(letter) {letter, 1, 2, 255}
static const ArgandCodeStyle code_inks = {
    .foreground = {INK('.'), INK('c'), INK('k'), INK('t'), INK('n'), INK('s'), INK('0'), INK('a'), INK('f')}, .background = INK('B'), .numbers = INK('N')};
static const ArgandMarkdownStyle inks = {
    .text = INK('.'), .marks = INK('m'), .heading = {INK('1'), INK('2'), INK('3'), INK('4'), INK('5'), INK('6')}, .strong = INK('S'), .emphasis = INK('E'),
    .strike = INK('X'), .link = INK('L'), .code = INK('C'), .code_background = INK('b'), .blocks = &code_inks};

/* The rows of a frame without the spaces behind them, each ended by a /; or the letters of their colors. */
static void rows_of(const ArgandTree *tree, bool colors, char *out, size_t room)
{
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandCellSize size = argand_frame_size(frame);
    size_t at = 0;
    for (uint32_t y = 0; y < size.rows; ++y) {
        size_t end = at;
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell));
            if (cell.lead.x != (int32_t)x) continue;
            const bool blank = !cell.glyph.count || (cell.glyph.count == 1 && cell.glyph.data[0] == ' ');
            CHECK(at + cell.glyph.count + 3 < room);
            if (blank) out[at++] = ' ';
            else if (colors) out[at++] = (char)cell.style.foreground.red, end = at;
            else memcpy(out + at, cell.glyph.data, cell.glyph.count), at += cell.glyph.count, end = at;
        }
        out[at = end] = '/';
        ++at;
    }
    while (at > 1 && out[at - 1] == '/' && out[at - 2] == '/') --at;
    out[at] = 0;
}

static ArgandTree *tree_with(const ArgandMarkdownOptions *options, ArgandNodeId *node)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_markdown_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, options, node));
    return tree;
}

static void draws(int line, const char *text, uint32_t columns, bool open, bool colors, const char *want)
{
    static char got[1 << 16];
    ArgandNodeId node;
    const ArgandMarkdownOptions options = {.text = view(text), .style = &inks, .open = open, .ascii = true};
    ArgandTree *tree = tree_with(&options, &node);
    OK(argand_tree_publish(tree, (ArgandCellSize){columns, 40}));
    rows_of(tree, colors, got, sizeof got);
    if (strcmp(got, want)) {
        fprintf(stderr, "line %d: %s\n got  %s\n want %s\n", line, text, got, want);
        ++wrong;
    }
    argand_tree_destroy(tree);
}
#define SEEN(text, columns, want) draws(__LINE__, text, columns, false, false, want)
#define INKS(text, columns, want) draws(__LINE__, text, columns, false, true, want)
#define OPEN(text, columns, want) draws(__LINE__, text, columns, true, false, want)
#define OPEN_INKS(text, columns, want) draws(__LINE__, text, columns, true, true, want)

static void blocks(void)
{
    SEEN("one\ntwo  \nthree\n\nfour", 20, "one two/three//four/");
    SEEN("one two three four", 8, "one two/three/four/");
    SEEN("# A\n## B ##\n###### C #\n#D\n####### E", 6, "A/======//B/------//C//#D/######/# E/");
    INKS("# A\n## B\n### C\n#### D\n##### E\n###### F", 3, "1/mmm//2/mmm//3//4//5//6/");
    SEEN("A\n b\n===\nC\n-", 4, "A b/====//C/----/");
    SEEN("- a\n- b\n\n  c\n+ d", 9, "- a/- b//  c//- d/");
    SEEN("3. a\n3. b\n10. c\n\nx\n\n7) d", 9, "3. a/4. b/5. c//x//7) d/");
    SEEN("1. one two\n   - three four\n     five", 11, "1. one two/   - three/     four/     five/");
    SEEN("1.  a\n\n    - b\n\n    c", 12, "1. a//   - b//   c/");
    SEEN("- [ ] a\n- [x] b\n- [X] c\n- [y] d\n- [ ]e", 12, "- [ ] a/- [x] b/- [x] c/- [y] d/- [ ]e/");
    SEEN("-\n  a\n-\n\n  b\n- ", 9, "- a/-//b/---------/");
    SEEN("> one two\nthree\n> - a\n>\n> b\n\n> c", 9, "| one two/| three/| - a/|/| b//| c/");
    SEEN("a\n2020. b\n1. c", 20, "a 2020. b//1. c/");
    SEEN("* * *\na\n***\n- - -", 5, "-----//a//-----//-----/");
    SEEN("<div>\n*a*</div>", 20, "<div> a</div>/");
    INKS("- a\n> b\n\n---", 4, "m .//m .//mmmm/");
    SEEN("", 5, "/");
    SEEN("\n\n  \n", 5, "/");
}

static void inline_marks(void)
{
    INKS("a *b* **c** ***d*** _e_ __f__ ~~g~~ ~h~ `i`", 40, ". E S S E S X X C/");
    INKS("*a **b** c* **a *b* c**", 20, "E S E S S S/");
    SEEN("2 * 3 * 4 snake_case_name **a* \\*b\\* *", 60, "2 * 3 * 4 snake_case_name *a *b* */");
    SEEN("`` a`b `` ` c `\n` d", 30, "a`b c ` d/");
    SEEN("&amp;&lt;&#65;&#x42;&#27;&nope; &copy", 40, "&<AB\xef\xbf\xbd&nope; &copy/");
    SEEN("a\\\nb<br>c<br/>d <b>e</b> <!-- *f* -->", 40, "a/b/c/d <b>e</b> <!-- *f* -->/");
    INKS("[a](x) [b][] [c] [d][c] [e]\n\n[B]: <y z> 'title'\n[c]: z\n\"t\"\n[b]: second", 40, "L L L L .../");
}

/* Where the links lead, one after another. */
static void leads(int line, const char *text, const char *want)
{
    char got[4096] = "";
    ArgandNodeId node;
    ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.text = view(text)}, &node);
    OK(argand_tree_publish(tree, (ArgandCellSize){200, 10}));
    ArgandLinkRun run = {0};
    size_t at = 0;
    while (argand_frame_next_link(argand_tree_frame(tree), &run)) {
        CHECK(at + run.address.count + 2 < sizeof got);
        memcpy(got + at, run.address.data, run.address.count);
        at += run.address.count;
        got[at++] = ' ';
        got[at] = 0;
    }
    if (strcmp(got, want)) {
        fprintf(stderr, "line %d: %s\n got  %s\n want %s\n", line, text, got, want);
        ++wrong;
    }
    argand_tree_destroy(tree);
}
#define LEADS(text, want) leads(__LINE__, text, want)

static void links(void)
{
    LEADS("[a](https://x.org/a(b)c \"t\") [b](<u v>) [c]( w 'x' ) [d]()", "https://x.org/a(b)c u%20v w ");
    LEADS("[a](x\xc3\xa9?a&amp;b=\\*) [n][\xc3\xa9]\n\n[\xc3\xa9]: y", "x%C3%A9?a&b=* y ");
    LEADS("see https://x.org/a_b_c. (www.y.org/z) http:// xhttps://no <mailto:a@b.c> <d@e.f> <no> <a:b>", "https://x.org/a_b_c https://www.y.org/z mailto:a@b.c mailto:d@e.f ");
    LEADS("![a *b*](p.png) [![c](q.png)](r) [x [y](z) w](v)", "p.png r z ");
    LEADS("[a](b\nc) [d](e", "");
    LEADS("| [a](b) | c |\n|---|---|\n| `d` | https://e.f |", "b https://e.f ");
    char far[3000] = "[a](";
    memset(far + 4, 'x', 2100);
    memcpy(far + 2104, ")", 2);
    LEADS(far, "");
}

static void code_blocks(void)
{
    SEEN("```c\nint a;\n\n  b\n```\nx\n~~~\n```\n~~~~\n\n    i\n\n\tj\n\nk", 12, " int a;//   b//x// ```// i// j//k/");
    INKS("```c\nint a; // b\n```", 14, " ttt .. cc c/");
    INKS("``` pond x\nint a;\n```", 14, " ... ../");
    SEEN("- ```\n  a\n   b\n  ```\n- > ```\n  > c\n\nd", 12, "-  a/    b/- |  c//d/");
    SEEN("```\nabcdefgh\n", 6, " abcd/ efgh/");
    SEEN("```\n```\na", 6, "//a/");
}

static void tables(void)
{
    SEEN("a|b\n-|-\nc|d", 20, "a | b/--+--/c | d/");
    INKS("| *a* | b |\n|--|--|\n| c | **d** |", 20, "E m S/mmmmm/. m S/");
    /* Beside each other as long as they fit, then the wide ones share what is left, and their words wrap. */
    SEEN("|x|y|\n|-|-|\n|one|two three four|", 15, "x   | y/----+----------/one | two three/    | four/");
    SEEN("|x|y|z|\n|-|-|-|\n|abcdef|ghijkl|m|", 15, "x    | y    | z/-----+------+--/abcd | ghij | m/ef   | kl   |/");
    SEEN("a<br>b | c\n--|--\nd | e<br>f", 20, "a | c/b |/--+--/d | e/  | f/");
    /* No table: another number of cells, nothing that divides, more columns than allowed. */
    SEEN("|a|b|\n|-|", 20, "|a|b| |-|/");
    SEEN("|a|\n|b|", 20, "|a| |b|/");
    SEEN("x\n|a|\n|-|\n- b\n\n> |c|\n> |-|\nd", 20, "x//a/-//- b//| c/| -//d/");
    ArgandNodeId node;
    char wide[1200] = "", *at = wide;
    for (int row = 0; row < 2; ++row) {
        for (int i = 0; i < 33; ++i) at = (char *)memcpy(at, row ? "|-" : "|x", 3) + 2;
        at = (char *)memcpy(at, "|\n", 3) + 2;
    }
    for (uint32_t most = 32; most < 34; ++most) {
        static char got[1 << 16];
        ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.text = view(wide), .ascii = true, .max_columns = most}, &node);
        OK(argand_tree_publish(tree, (ArgandCellSize){200, 6}));
        rows_of(tree, false, got, sizeof got);
        CHECK(!strncmp(got, most == 33 ? "x | x | x" : "|x|x|x", 6));
        argand_tree_destroy(tree);
    }
    SEEN("| a | bb |\n|--:|:-:|\n| c \\| `d\\|e` | f |\n| g |\n| h | i | j |\n\nk", 40,
         "      a | bb/--------+---/c | d|e | f/      g |/      h | i//k/");
}

/* Text that is still arriving: what is begun is shown as finished, and a mark that could become anything waits. */
static void unfinished(void)
{
    OPEN("a **bo", 20, "a bo/");
    OPEN_INKS("a **bo", 20, ". SS/");
    OPEN_INKS("a *b **c", 20, ". E S/");
    OPEN_INKS("a `co", 20, ". CC/");
    OPEN_INKS("see [the pla", 20, "... LLL LLL/");
    OPEN_INKS("see [it](https://x.o", 20, "... LL/");
    OPEN("a **", 20, "a/");
    OPEN("a `", 20, "a/");
    OPEN("a\n-", 20, "a/");
    OPEN("a\n\n#", 20, "a/");
    OPEN("a\n\n1.", 20, "a/");
    OPEN("a\n\n| x | y |\n|--", 20, "a/");
    OPEN("| x | y |\n|--|--|\n| z", 20, "x | y/--+--/z |/");
    OPEN("```\na\n``", 20, " a/");
    OPEN("```\na\n-", 20, " a/ -/");
    /* Finished, the same marks are what they are. */
    SEEN("a **bo", 20, "a **bo/");
    SEEN("a\n-", 20, "a/--------------------/");
    SEEN("see [the pla", 20, "see [the pla/");
}

static const char *const document =
    "# One *two*\n\npara [a][b] and **more**\nof it  \nhere \xf0\x9f\x98\x80\xc3\xa9\n\n- x\n- y\n\n  z\n  1. w\n\n> q\n> r\n\n```c\nint a; /* b\n*/ c\n```\n\n"
    "| h | i |\n|---|--:|\n| `j` | k |\n\nset\n===\n\n[b]: https://x.org/ 'name'\n\n***\nend & <b>c</b> &amp; [d]\n\n[d]: y\n";

static void same_frame(const ArgandTree *a, const ArgandTree *b, const char *what, size_t at)
{
    static char x[2][1 << 16], y[2][1 << 16];
    for (int colors = 0; colors < 2; ++colors) {
        rows_of(a, colors, x[colors], sizeof x[colors]);
        rows_of(b, colors, y[colors], sizeof y[colors]);
        if (strcmp(x[colors], y[colors])) {
            fprintf(stderr, "%s at %zu\n got  %s\n want %s\n", what, at, x[colors], y[colors]);
            exit(1);
        }
    }
}

static void in_pieces(const char *text)
{
    const size_t count = strlen(text);
    const ArgandCellSize size = {24, 60};
    ArgandNodeId whole_node, node;
    ArgandTree *whole = tree_with(&(ArgandMarkdownOptions){.text = view(text), .style = &inks}, &whole_node);
    OK(argand_tree_publish(whole, size));
    /* Cut in two at every byte, characters included. */
    for (size_t cut = 0; cut <= count; ++cut) {
        ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.text = {text, cut}, .open = true, .style = &inks}, &node);
        OK(argand_tree_publish(tree, size));
        OK(argand_markdown_append(tree, node, (ArgandByteView){text + cut, count - cut}, false));
        OK(argand_tree_publish(tree, size));
        same_frame(tree, whole, "cut", cut);
        argand_tree_destroy(tree);
    }
    /* Byte by byte. On the way every frame is the one that the text so far gives by itself. */
    ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.open = true, .style = &inks}, &node), *set = tree_with(&(ArgandMarkdownOptions){.open = true, .style = &inks}, &whole_node);
    for (size_t at = 1; at <= count; ++at) {
        ArgandNodeId fresh_node;
        ArgandTree *fresh = tree_with(&(ArgandMarkdownOptions){.text = {text, at}, .open = true, .style = &inks}, &fresh_node);
        ArgandMarkdownView seen, own;
        OK(argand_markdown_append(tree, node, (ArgandByteView){text + at - 1, 1}, true));
        OK(argand_markdown_set(set, whole_node, (ArgandByteView){text, at}, true));
        OK(argand_tree_publish(tree, size));
        OK(argand_tree_publish(set, size));
        OK(argand_tree_publish(fresh, size));
        same_frame(tree, fresh, "append", at);
        same_frame(set, fresh, "set", at);
        OK(argand_markdown_view(tree, node, &seen));
        OK(argand_markdown_view(fresh, fresh_node, &own));
        CHECK(seen.bytes == at && seen.open && seen.blocks == own.blocks);
        argand_tree_destroy(fresh);
    }
    OK(argand_markdown_append(tree, node, (ArgandByteView){0}, false));
    OK(argand_tree_publish(tree, size));
    same_frame(tree, whole, "end", count);
    argand_tree_destroy(tree);
    argand_tree_destroy(set);
    /* A few bytes at a time, as an answer comes. */
    for (uint32_t seed = 1; seed < 6; ++seed) {
        uint32_t dice = seed;
        tree = tree_with(&(ArgandMarkdownOptions){.open = true, .style = &inks}, &node);
        for (size_t at = 0; at < count;) {
            ArgandNodeId fresh_node;
            dice = dice * 1664525u + 1013904223u;
            const size_t piece = 1 + (dice >> 16) % 9, more = piece < count - at ? piece : count - at;
            OK(argand_markdown_append(tree, node, (ArgandByteView){text + at, more}, true));
            at += more;
            ArgandTree *fresh = tree_with(&(ArgandMarkdownOptions){.text = {text, at}, .open = true, .style = &inks}, &fresh_node);
            OK(argand_tree_publish(tree, size));
            OK(argand_tree_publish(fresh, size));
            same_frame(tree, fresh, "piece", at);
            argand_tree_destroy(fresh);
        }
        argand_tree_destroy(tree);
    }
    argand_tree_destroy(whole);
}

/* Any sequence of marks, whole and in pieces. */
static void any_marks(void)
{
    static const char *const parts[] = {"a", " b", "\n", "\n\n", "- ", "1. ", "> ", "    ", "\t", "*", "**", "_", "`", "```", "~~", "[", "](x)", "]", "[a]: b\n", "|", "|-|", "\n|-|-|\n", "#", "---",
                                        "===", "\\", "<b>", "&amp;", "\xc3\xa9", "https://c.d", "  \n", "![", "<", ">", ":", "- [ ] "};
    uint32_t seed = 11;
    for (int round = 0; round < 60; ++round) {
        char text[400] = "";
        for (int i = 0; i < 24; ++i) {
            seed = seed * 1664525u + 1013904223u;
            strcat(text, parts[(seed >> 16) % (sizeof parts / sizeof *parts)]);
        }
        in_pieces(text);
    }
}

static void what_is_refused(void)
{
    static const char keep[] = "- a\n- b [c](d)";
    ArgandNodeId node, other = {0};
    ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.text = view(keep), .style = &inks, .max_bytes = 32}, &node);
    ArgandTree *same = tree_with(&(ArgandMarkdownOptions){.text = view(keep), .style = &inks}, &other);
    const ArgandCellSize size = {20, 5};
    ArgandMarkdownView seen;
    OK(argand_tree_publish(same, size));
    CHECK(argand_markdown_append(tree, node, view("12345678901234567890"), false) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_markdown_set(tree, node, view("a text of its own that is longer than thirty-two bytes"), false) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_markdown_append(tree, node, view("\xff"), true) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_append(tree, node, view("\xed\xa0"), true) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_append(tree, node, view("\xc3"), false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_append(tree, node, (ArgandByteView){NULL, 1}, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_set(tree, node, (ArgandByteView){NULL, 1}, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_configure(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_configure(tree, node, &(ArgandMarkdownOptions){.text = view("\xc3("), .open = true}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_configure(tree, node, &(ArgandMarkdownOptions){.text = view("x"), .max_depth = 65}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_configure(tree, node, &(ArgandMarkdownOptions){.text = view("x"), .max_columns = 257}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_configure(tree, node, &(ArgandMarkdownOptions){.text = view("x"), .language_count = 1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_configure(tree, node, &(ArgandMarkdownOptions){.text = view("x"), .style = &(ArgandMarkdownStyle){.width = {3, 1}}}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_view(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_append(NULL, node, view("x"), false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_markdown_append(tree, other, view("x"), false) != ARGAND_RESULT_OK);
    CHECK(argand_code_configure(tree, node, &(ArgandCodeOptions){.text = view("x")}) != ARGAND_RESULT_OK);
    /* None of it left a trace. */
    OK(argand_markdown_view(tree, node, &seen));
    CHECK(seen.bytes == strlen(keep) && !seen.open && seen.blocks == 1);
    OK(argand_tree_publish(tree, size));
    same_frame(tree, same, "refused", 0);
    /* And it goes on as if nothing had been. */
    OK(argand_markdown_append(tree, node, view("\n- e"), false));
    OK(argand_markdown_set(same, other, view("- a\n- b [c](d)\n- e"), false));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_publish(same, size));
    same_frame(tree, same, "after", 0);
    argand_tree_destroy(tree);
    argand_tree_destroy(same);
}

static void depth(void)
{
    static char got[1 << 16];
    ArgandNodeId node;
    ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.text = view("> > > a\n- - - b"), .ascii = true, .max_depth = 2}, &node);
    OK(argand_tree_publish(tree, (ArgandCellSize){20, 5}));
    rows_of(tree, false, got, sizeof got);
    CHECK(!strcmp(got, "| | > a//- - - b/"));
    argand_tree_destroy(tree);
}

/* Memory that ends at the nth request. */
typedef struct Memory { size_t left; int live; } Memory;
static void *take(void *context, size_t bytes, size_t alignment)
{
    Memory *memory = context;
    (void)alignment;
    if (!memory->left) return NULL;
    --memory->left;
    ++memory->live;
    return malloc(bytes);
}
static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    --((Memory *)context)->live;
    free(address);
}

static void memory_ends(void)
{
    const ArgandCodeLanguage own = {.names = view("pond"), .keywords = view("duck")};
    const ArgandCellSize size = {24, 60};
    Memory memory = {SIZE_MAX, 0};
    const ArgandAllocator allocator = {&memory, take, give};
    ArgandNodeId node, same_node;
    ArgandTree *tree, *same = tree_with(&(ArgandMarkdownOptions){.text = view(document), .style = &inks}, &same_node);
    OK(argand_tree_publish(same, size));
    OK(argand_tree_create(&allocator, &tree));
    const ArgandMarkdownOptions options = {.text = view(document), .style = &inks, .languages = &own, .language_count = 1};
    size_t failed = 0;
    for (;; ++failed) {
        memory.left = failed;
        const int live = memory.live;
        const ArgandResult result = argand_markdown_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &options, &node);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && memory.live == live);
    }
    CHECK(failed > 20);
    memory.left = SIZE_MAX;
    OK(argand_tree_publish(tree, size));
    /* A text that cannot be added, and one that cannot take its place, leave what is there. */
    for (int way = 0; way < 3; ++way) {
        for (failed = 0;; ++failed) {
            memory.left = failed;
            const ArgandResult result = way == 0 ? argand_markdown_set(tree, node, view("[a]\n\n- b\n\n[a]: c"), false) :
                                        way == 1 ? argand_markdown_append(tree, node, view("\n\n| a |\n|---|\n"), true) :
                                                   argand_markdown_configure(tree, node, &(ArgandMarkdownOptions){.text = view(document), .style = &inks, .ascii = true});
            memory.left = SIZE_MAX;
            if (result == ARGAND_RESULT_OK) break;
            CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED);
            if (way == 1) continue;
            OK(argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT));
            OK(argand_tree_publish(tree, size));
            if (!way) same_frame(tree, same, "failed", failed);
        }
        CHECK(failed > 2);
    }
    argand_tree_destroy(tree);
    CHECK(!memory.live);
    argand_tree_destroy(same);
}

/* Texts that a careless reader would need the square of their length for. Each is read, drawn and added to in a moment; a
 * minute is far more than any of them needs under a sanitizer, and far less than the square. */
static void made_to_be_slow(void)
{
    static const char *const parts[] = {"*a ", "a**b", "*a_ ", "[", "[a](", "![", "`a``b```c", "<", "<a:", "> ", "- ", "\\", "&", "a|", "http://", "[a]: b\n", "[a][", "~~a ~", "_*", "](", "((",
                                        "\n", "#", "```\n", "1. a\n", "|", "\t", "a  \n", "https://a((", "[a]\n\n", "*a", "<!--", "\xf0\x9f\x98\x80"};
    enum { BYTES = 1 << 18 };
    char *text = malloc(BYTES + 16);
    CHECK(text);
    for (size_t i = 0; i < sizeof parts / sizeof *parts; ++i) {
        const size_t length = strlen(parts[i]);
        size_t count = 0;
        while (count + length <= BYTES) memcpy(text + count, parts[i], length), count += length;
        const clock_t begin = clock();
        ArgandNodeId node;
        ArgandTree *tree = tree_with(&(ArgandMarkdownOptions){.text = {text, count}, .open = i & 1}, &node);
        OK(argand_tree_publish(tree, (ArgandCellSize){80, 24}));
        OK(argand_markdown_append(tree, node, view("x\n\ny"), false));
        OK(argand_tree_publish(tree, (ArgandCellSize){79, 24}));
        argand_tree_destroy(tree);
        const double took = (double)(clock() - begin) / CLOCKS_PER_SEC;
        if (took > 60) {
            fprintf(stderr, "%s, over and over, took %.1f s\n", parts[i], took);
            exit(1);
        }
    }
    free(text);
}

/* The processor's time for a hundred words more, each in a frame of its own, in a viewport beside something. */
static double words_more(int times, const char *last)
{
    ArgandTree *tree;
    ArgandNodeId row, window, node, side;
    const ArgandMountOptions still = {.enabled = true};
    const ArgandBoxItem items[] = {{.columns = {40, 40, true}, .grow_rows = true}, {.grow_columns = true, .grow_rows = true}};
    char *text = malloc((size_t)times * strlen(document) + 1);
    CHECK(text);
    *text = 0;
    for (int i = 0; i < times; ++i) memcpy(text + (size_t)i * strlen(document), document, strlen(document) + 1);
    OK(argand_tree_create(NULL, &tree));
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, still, &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_ROW, .items = items, .item_count = 2}, &row));
    OK(argand_viewport_mount(tree, row, still, (ArgandViewportOptions){0}, &side));
    OK(argand_viewport_mount(tree, row, still, (ArgandViewportOptions){.scroll_rows = true, .requested = {0, UINT32_MAX}}, &window));
    OK(argand_markdown_mount(tree, window, still, &(ArgandMarkdownOptions){.text = view(text), .open = true}, &node));
    OK(argand_markdown_append(tree, node, view(last), true));
    OK(argand_tree_publish(tree, (ArgandCellSize){100, 24}));
    const clock_t begin = clock();
    for (int i = 0; i < 100; ++i) {
        OK(argand_markdown_append(tree, node, view(" word"), true));
        OK(argand_tree_publish(tree, (ArgandCellSize){100, 24}));
    }
    const double took = (double)(clock() - begin) / CLOCKS_PER_SEC;
    argand_tree_destroy(tree);
    free(text);
    return took;
}

/* What is finished is neither read nor measured again, whatever comes last: it was twenty times as slow here once. */
static void a_long_text_costs_no_more(void)
{
    static const char *const last[] = {"", "\n\n```py\nif x[0]:\n", "\n\n[c]: https://y"};
    for (size_t i = 0; i < sizeof last / sizeof *last; ++i) {
        const double few = words_more(4, last[i]), many = words_more(200, last[i]);
        if (many <= 6 * few + 0.02) continue;
        fprintf(stderr, "behind \"%s\" a hundred words took %.3f s, and %.3f s in a long text\n", last[i], few, many);
        exit(1);
    }
}

/* A language of one's own is copied, and so are the words in it. */
static void ones_own_language(void)
{
    static char got[1 << 16];
    char words[] = "duck", names[] = "pond";
    ArgandCodeLanguage own = {.names = {names, 4}, .keywords = {words, 4}};
    ArgandNodeId node;
    ArgandMarkdownOptions options = {.text = view("```pond\nduck c\n```\n"), .style = &inks, .languages = &own, .language_count = 1, .open = true};
    ArgandTree *tree = tree_with(&options, &node);
    memset(words, 'x', 4);
    memset(names, 'x', 4);
    own.keywords = view("c");
    OK(argand_markdown_append(tree, node, view("```pond\nc duck"), false));
    OK(argand_tree_publish(tree, (ArgandCellSize){20, 5}));
    rows_of(tree, true, got, sizeof got);
    CHECK(!strcmp(got, " kkkk .// . kkkk/"));
    /* Other words are other options, so everything is read again. The same ones, with more text, are not. */
    own = (ArgandCodeLanguage){.names = view("pond"), .keywords = view("c")};
    options.text = view("```pond\nduck c\n```\nend");
    OK(argand_markdown_configure(tree, node, &options));
    options.text = view("```pond\nduck c\n```\nending");
    OK(argand_markdown_configure(tree, node, &options));
    OK(argand_tree_publish(tree, (ArgandCellSize){20, 5}));
    rows_of(tree, true, got, sizeof got);
    CHECK(!strcmp(got, " .... k//....../"));
    argand_tree_destroy(tree);
}

int main(void)
{
    blocks();
    inline_marks();
    links();
    code_blocks();
    tables();
    unfinished();
    in_pieces(document);
    any_marks();
    what_is_refused();
    depth();
    memory_ends();
    ones_own_language();
    a_long_text_costs_no_more();
    made_to_be_slow();
    CHECK(!wrong);
    puts("markdown: blocks, marks, links, tables, text in pieces, refusals, no memory, and texts made to be slow");
    return 0;
}
