/* A terminal without a pseudoterminal: what the program's bytes make of the screen and the lines above it, what the
 * program is answered, what keys and pointer become, and that broken bytes and missing memory break nothing. */
#include <argand/terminal.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "terminal consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(array) (sizeof(array) / sizeof *(array))
#define SHOWS(t, wanted) shows(t, wanted, __LINE__)
#define SAYS(t, wanted) says(t, wanted, sizeof(wanted) - 1, __LINE__)
#define PUT(t, bytes) put(t, bytes, sizeof(bytes) - 1)
#define EVENT(t, event, wanted) event_says(t, event, wanted, sizeof(wanted) - 1, true, __LINE__)
#define UNUSED(t, event) event_says(t, event, "", 0, false, __LINE__)

static ArgandByteView text(const char *value) { return (ArgandByteView){value, strlen(value)}; }

static ArgandTerminal *make(uint32_t columns, uint32_t rows)
{
    ArgandTerminal *t = NULL;
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {columns, rows}}, &t));
    return t;
}

static void put(ArgandTerminal *t, const char *bytes, size_t count)
{
    size_t taken = 0;
    OK(argand_terminal_write(t, (ArgandByteView){bytes, count}, &taken));
    CHECK(taken == count);
}

static ArgandTerminalInfo info(const ArgandTerminal *t)
{
    ArgandTerminalInfo out;
    OK(argand_terminal_info(t, &out));
    return out;
}

/* Lines one under the other without the empty cells at their ends, a > after one that wraps. */
static size_t lines_of(const ArgandTerminal *t, uint64_t first, uint64_t end, char *out, size_t room)
{
    size_t count = 0;
    const uint32_t columns = info(t).size.columns;
    for (uint64_t line = first; line < end; ++line) {
        size_t used = count;
        for (uint32_t c = 0; c < columns; ++c) {
            ArgandCellView cell;
            OK(argand_terminal_cell(t, line, c, &cell));
            CHECK(count + cell.glyph.count + 3 < room && cell.lead.y == 0);
            if (cell.lead.x != (int32_t)c) {
                CHECK(cell.lead.x == (int32_t)c - 1 && cell.glyph_columns == 2);
                continue;
            }
            if (cell.glyph.count) {
                memcpy(out + count, cell.glyph.data, cell.glyph.count);
                used = count += cell.glyph.count;
            } else out[count++] = ' ';
        }
        count = used;
        ArgandTerminalLine held;
        OK(argand_terminal_line(t, line, &held));
        if (held.wraps) out[count++] = '>';
        out[count++] = '\n';
    }
    while (count > 1 && out[count - 1] == '\n' && out[count - 2] == '\n') --count;
    out[count] = 0;
    return count;
}

static void shows(const ArgandTerminal *t, const char *wanted, int at)
{
    static char out[65536];
    const ArgandTerminalInfo i = info(t);
    (void)lines_of(t, i.top, i.top + i.size.rows, out, sizeof out);
    if (!strcmp(out, wanted)) return;
    fprintf(stderr, "terminal consumer line %d: wanted\n%sgot\n%s", at, wanted, out);
    exit(EXIT_FAILURE);
}

static void says(ArgandTerminal *t, const char *wanted, size_t count, int at)
{
    const ArgandByteView out = argand_terminal_output(t);
    if (out.count != count || (count && memcmp(out.data, wanted, count))) {
        fprintf(stderr, "terminal consumer line %d: wanted %zu bytes, got %zu:", at, count, out.count);
        for (size_t i = 0; i < out.count; ++i) fprintf(stderr, out.data[i] > 32 && out.data[i] < 127 ? " %c" : " %02x", (unsigned char)out.data[i]);
        fputc('\n', stderr);
        exit(EXIT_FAILURE);
    }
    OK(argand_terminal_sent(t, count));
}

static void event_says(ArgandTerminal *t, ArgandEvent event, const char *wanted, size_t count, bool used, int at)
{
    bool was = !used;
    OK(argand_terminal_event(t, &event, (ArgandByteView){0}, &was));
    if (was != used) {
        fprintf(stderr, "terminal consumer line %d: %s\n", at, was ? "used" : "not used");
        exit(EXIT_FAILURE);
    }
    says(t, wanted, count, at);
}

static ArgandCellView cell_at(const ArgandTerminal *t, uint32_t column, uint32_t row)
{
    ArgandCellView cell;
    OK(argand_terminal_cell(t, info(t).top + row, column, &cell));
    return cell;
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static bool at(const ArgandTerminal *t, int32_t column, int32_t row) { return info(t).cursor.x == column && info(t).cursor.y == row; }

/* ---------------------------------------------------------------- the screen */

static void writing(void)
{
    ArgandTerminal *t = make(8, 3);
    CHECK(at(t, 0, 0) && info(t).cursor_visible && !info(t).title.count && !argand_terminal_output(t).count);
    PUT(t, "one\r\ntwo");
    SHOWS(t, "one\ntwo\n");
    CHECK(at(t, 3, 1));
    PUT(t, "\r\n12345678");
    CHECK(at(t, 7, 2));                         /* The next line is begun by the next glyph, not by the last column. */
    SHOWS(t, "one\ntwo\n12345678\n");
    PUT(t, "9");
    SHOWS(t, "two\n12345678>\n9\n");
    CHECK(info(t).top == 1 && info(t).first == 0);
    PUT(t, "\b\bab\tc");                          /* Back as far as the first column. */
    SHOWS(t, "two\n12345678>\nab     c\n");
    PUT(t, "\033[2J\033[Habc\033[1;2H\033[1P");
    SHOWS(t, "ac\n");
    PUT(t, "\033[2@x");
    SHOWS(t, "ax c\n");
    PUT(t, "\033[4hy\033[4lz");
    SHOWS(t, "axyzc\n");
    PUT(t, "\033[1;1H\033[2X");
    SHOWS(t, "  yzc\n");
    PUT(t, "\033[1;3H\033[1K");
    SHOWS(t, "   zc\n");
    PUT(t, "\033[1;5H\033[K-\033[4b");              /* What is repeated is the last glyph. */
    SHOWS(t, "   z---->\n-\n");
    PUT(t, "\033[?7l\r123456789");                 /* Without wrapping the last column is written over. */
    SHOWS(t, "   z---->\n12345679\n");
    PUT(t, "\033c");
    SHOWS(t, "\n");
    CHECK(at(t, 0, 0));
    PUT(t, "\033#8");
    SHOWS(t, "EEEEEEEE\nEEEEEEEE\nEEEEEEEE\n");
    PUT(t, "\033[2;4H\033[J");
    SHOWS(t, "EEEEEEEE\nEEE\n");
    PUT(t, "\033[1;4H\033[1J");
    SHOWS(t, "    EEEE\nEEE\n");
    argand_terminal_destroy(t);

    t = make(20, 4);
    PUT(t, "\033(0lqk\033(B lqk \016\033)0x\017x");
    SHOWS(t, "\xe2\x94\x8c\xe2\x94\x80\xe2\x94\x90 lqk \xe2\x94\x82x\n");
    PUT(t, "\r\n\033*0\033Nqq\033(A#\033(B#");
    SHOWS(t, "\xe2\x94\x8c\xe2\x94\x80\xe2\x94\x90 lqk \xe2\x94\x82x\n\xe2\x94\x80q\xc2\xa3#\n");
    argand_terminal_destroy(t);
}

static void moving(void)
{
    ArgandTerminal *t = make(20, 6);
    static const struct { const char *bytes; int32_t column, row; } moves[] = {
        {"\033[3;5H", 4, 2}, {"\033[A", 4, 1}, {"\033[9A", 4, 0}, {"\033[2B", 4, 2}, {"\033[99B", 4, 5}, {"\033[C", 5, 5}, {"\033[99C", 19, 5},
        {"\033[3D", 16, 5}, {"\033[0D", 15, 5}, {"\033[99D", 0, 5}, {"\033[2F", 0, 3}, {"\033[7G\033[E", 0, 4}, {"\033[8`", 7, 4}, {"\033[2d", 7, 1},
        {"\033[H", 0, 0}, {"\t", 8, 0}, {"\t\t\t", 19, 0}, {"\033[Z", 16, 0}, {"\033[2Z", 0, 0}, {"\033[4G\033H\r\t", 3, 0},
        {"\033[g\r\t", 8, 0}, {"\033[3g\r\t", 19, 0}, {"\033[2;3H\0337\033[H\0338", 2, 1}, {"\033[H\033[s\033[5;5H\033[u", 0, 0},
        {"\033[99;99H", 19, 5}, {"\033[2;4r", 0, 0}, {"\033[?6h", 0, 1}, {"\033[9;9H", 8, 3}, {"\033[9B", 8, 3}, {"\033[9A", 8, 1}, {"\033[?6l", 0, 0},
        {"\033[9B", 0, 3}, {"\033[6;1H\033[9A", 0, 1}, {"\033[r", 0, 0}, {"\033[5;2r", 0, 0}, {"\033[4;4H\033[ 5;5H", 3, 3}, {"\033[>4H", 3, 3}
    };
    for (size_t i = 0; i < COUNT(moves); ++i) {
        put(t, moves[i].bytes, strlen(moves[i].bytes));
        if (at(t, moves[i].column, moves[i].row)) continue;
        fprintf(stderr, "terminal consumer: move %zu ends at %d,%d\n", i, info(t).cursor.x, info(t).cursor.y);
        exit(EXIT_FAILURE);
    }
    argand_terminal_destroy(t);
}

static void scrolling(void)
{
    ArgandTerminal *t = make(4, 5);
    PUT(t, "a\r\nb\r\nc\r\nd\r\ne\033[2;4r");
    const uint64_t top = info(t).top;
    PUT(t, "\033[4;1H\n");
    SHOWS(t, "a\nc\nd\n\ne\n");
    PUT(t, "\033[2;1H\033M");
    SHOWS(t, "a\n\nc\nd\ne\n");
    PUT(t, "\033[2;1HX\033[L");
    SHOWS(t, "a\n\nX\nc\ne\n");
    PUT(t, "\033[2M");
    SHOWS(t, "a\nc\n\n\ne\n");
    PUT(t, "\033[1;1H\033[M");                     /* Outside the region there is nothing to move. */
    SHOWS(t, "a\nc\n\n\ne\n");
    PUT(t, "\033[2T");
    SHOWS(t, "a\n\n\nc\ne\n");
    PUT(t, "\033[9S");
    SHOWS(t, "a\n\n\n\ne\n");
    CHECK(info(t).top == top && info(t).first == top);
    PUT(t, "\033[1;4r\033[4;1Hz\n");                /* What leaves the top is kept, also with a line that stands below. */
    SHOWS(t, "\n\nz\n\ne\n");
    CHECK(info(t).top == top + 1 && info(t).first == top);
    PUT(t, "\033[r\033[H\033[2J");
    CHECK(info(t).top == top + 1);
    PUT(t, "\033[3J");
    CHECK(info(t).first == top + 1);
    argand_terminal_destroy(t);

    /* No more lines than asked for, and each keeps its number. */
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {6, 2}, .scrollback = 3}, &t));
    for (int i = 0; i < 10; ++i) {
        char line[16];
        put(t, line, (size_t)snprintf(line, sizeof line, "%s%d", i ? "\r\n" : "", i));
    }
    const ArgandTerminalInfo i = info(t);
    CHECK(i.top == 8 && i.first == 5);
    char out[64];
    (void)lines_of(t, 5, 10, out, sizeof out);
    CHECK(!strcmp(out, "5\n6\n7\n8\n9\n"));
    ArgandTerminalLine line;
    CHECK(argand_terminal_line(t, 4, &line) == ARGAND_RESULT_OUT_OF_RANGE && argand_terminal_line(t, 10, &line) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_terminal_destroy(t);
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {6, 2}, .scrollback = ARGAND_TERMINAL_NO_SCROLLBACK}, &t));
    PUT(t, "1\r\n2\r\n3");
    CHECK(info(t).top == 1 && info(t).first == 1);
    argand_terminal_destroy(t);
}

static void other_screen(void)
{
    ArgandTerminal *t = make(6, 3);
    PUT(t, "main\033[?1049h");
    CHECK(info(t).alternate && at(t, 4, 0));
    SHOWS(t, "\n");
    PUT(t, "\033[H1\r\n2\r\n3\r\n4");
    SHOWS(t, "2\n3\n4\n");
    CHECK(info(t).first == info(t).top);         /* Nothing of it is kept. */
    PUT(t, "\033[?1049l");
    CHECK(!info(t).alternate && at(t, 4, 0));
    SHOWS(t, "main\n");
    PUT(t, "\033[?1049h\033[?1049l");
    SHOWS(t, "main\n");
    PUT(t, "\033[?47h");                           /* The old way: what was there is there again, and the cursor goes along. */
    PUT(t, "\033[2;2Hx\033[?47l\033[?47h");
    CHECK(at(t, 2, 1));
    SHOWS(t, "\n x\n");
    PUT(t, "\033[?1047l\033[?47h");
    SHOWS(t, "\n");
    argand_terminal_destroy(t);
}

/* ---------------------------------------------------------------- glyphs and what they look like */

static void glyphs(void)
{
    ArgandTerminal *t = make(6, 3);
    PUT(t, "a\xe6\xbc\xa2" "b");
    CHECK(cell_at(t, 1, 0).glyph_columns == 2 && cell_at(t, 2, 0).lead.x == 1 && at(t, 4, 0));
    PUT(t, "\xe6\xbc\xa2\xe6\xbc\xa2");               /* Two columns do not go into one. */
    SHOWS(t, "a\xe6\xbc\xa2" "b\xe6\xbc\xa2>\n\xe6\xbc\xa2\n");
    PUT(t, "\033[1;3Hx");                           /* Half a glyph takes the other half along. */
    SHOWS(t, "a xb\xe6\xbc\xa2>\n\xe6\xbc\xa2\n");
    PUT(t, "\033[2;1Hy");
    SHOWS(t, "a xb\xe6\xbc\xa2>\ny\n");
    PUT(t, "\033[1;5H\033[@");
    SHOWS(t, "a xb\ny\n");
    PUT(t, "\033[2J\033[H12345\xe6\xbc\xa2");
    SHOWS(t, "12345>\n\xe6\xbc\xa2\n");
    PUT(t, "\033[2J\033[He\xcc\x81z\xcc\x88\xcc\xa3");    /* Marks join the letter before. */
    SHOWS(t, "e\xcc\x81z\xcc\x88\xcc\xa3\n");
    CHECK(at(t, 2, 0));
    PUT(t, "\033[H\xcc\x81x");                       /* With nothing before it a mark is left out. */
    SHOWS(t, "xz\xcc\x88\xcc\xa3\n");
    PUT(t, "\r\n\xe1\x84\x80\xe1\x85\xa1\xe1\x86\xa8");    /* A syllable in three parts. */
    CHECK(at(t, 2, 1) && cell_at(t, 0, 1).glyph.count == 9);
    PUT(t, "\033[2J\033[H12345e\xcc\x81");
    CHECK(cell_at(t, 5, 0).glyph.count == 3 && at(t, 5, 0));
    PUT(t, "6");
    SHOWS(t, "12345e\xcc\x81>\n6\n");
    argand_terminal_destroy(t);

    /* A family is as many glyphs as it has members, unless the program counts whole clusters. */
    static const char family[] = "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7";
    t = make(12, 2);
    PUT(t, family);
    CHECK(at(t, 4, 0));
    PUT(t, "\r\n\033[?2027h");
    PUT(t, family);
    CHECK(at(t, 2, 1) && cell_at(t, 0, 1).glyph.count == sizeof family - 1);
    PUT(t, "\xe2\x9d\xa4\xef\xb8\x8f!");                 /* A heart that becomes a picture takes two columns. */
    CHECK(cell_at(t, 2, 1).glyph_columns == 2 && at(t, 5, 1));
    argand_terminal_destroy(t);

    /* One column cannot show two. */
    t = make(1, 2);
    PUT(t, "\xe6\xbc\xa2");
    SHOWS(t, "\xef\xbf\xbd\n");
    argand_terminal_destroy(t);
}

static void looks(void)
{
    static const ArgandRgba ink = {220, 220, 220, 255}, red = {170, 0, 0, 255}, none = {0};
    ArgandTerminal *t = make(20, 4);
    PUT(t, "a\033[31mb\033[1;3;4;9mc\033[0md\033[38;5;196me\033[38;2;1;2;3mf\033[38:2::4:5:6mg\033[38:2:7:8:9mh\033[91;42mi\033[39;49mj");
    CHECK(same(cell_at(t, 0, 0).style.foreground, ink) && same(cell_at(t, 0, 0).style.background, none));
    CHECK(same(cell_at(t, 1, 0).style.foreground, red) && !cell_at(t, 1, 0).letters);
    CHECK(cell_at(t, 2, 0).letters == (ARGAND_LETTERS_BOLD | ARGAND_LETTERS_ITALIC | ARGAND_LETTERS_UNDERLINE | ARGAND_LETTERS_STRIKE));
    CHECK(!cell_at(t, 3, 0).letters && same(cell_at(t, 3, 0).style.foreground, ink));
    CHECK(same(cell_at(t, 4, 0).style.foreground, (ArgandRgba){255, 0, 0, 255}));
    CHECK(same(cell_at(t, 5, 0).style.foreground, (ArgandRgba){1, 2, 3, 255}));
    CHECK(same(cell_at(t, 6, 0).style.foreground, (ArgandRgba){4, 5, 6, 255}));
    CHECK(same(cell_at(t, 7, 0).style.foreground, (ArgandRgba){7, 8, 9, 255}));
    CHECK(same(cell_at(t, 8, 0).style.foreground, (ArgandRgba){255, 85, 85, 255}) && same(cell_at(t, 8, 0).style.background, (ArgandRgba){0, 170, 0, 255}));
    CHECK(same(cell_at(t, 9, 0).style.foreground, ink) && same(cell_at(t, 9, 0).style.background, none));
    PUT(t, "\033[H\033[0;7;31ma\033[27;8mb\033[28mc\033[4:3md\033[4:0me\033[58;5;3;1mf\033[48;5;300mg\033[22mh");
    CHECK(same(cell_at(t, 0, 0).style.background, red) && cell_at(t, 0, 0).style.foreground.alpha == 255);
    CHECK(!cell_at(t, 1, 0).glyph.count && cell_at(t, 2, 0).glyph.count == 1);
    CHECK(cell_at(t, 3, 0).letters == ARGAND_LETTERS_UNDERLINE && !cell_at(t, 4, 0).letters);
    CHECK(cell_at(t, 5, 0).letters == ARGAND_LETTERS_BOLD && same(cell_at(t, 5, 0).style.foreground, red));    /* The underline's colour takes its number along. */
    CHECK(same(cell_at(t, 6, 0).style.background, none) && !cell_at(t, 7, 0).letters);
    PUT(t, "\033[2;1H\033[44m\033[K");                /* What is erased keeps the ground. */
    CHECK(same(cell_at(t, 19, 1).style.background, (ArgandRgba){0, 0, 170, 255}) && !cell_at(t, 19, 1).glyph.count);
    PUT(t, "\033[0m\033[?5h");
    CHECK(same(cell_at(t, 5, 3).style.background, ink));
    PUT(t, "\033[?5l");
    CHECK(same(cell_at(t, 5, 3).style.background, none));

    /* Another palette changes what is there; a colour given by its parts stays. */
    PUT(t, "\033[H\033[0;31ma\033[38;2;1;2;3mb");
    PUT(t, "\033]4;1;rgb:12/3456/f\033\\");
    CHECK(same(cell_at(t, 0, 0).style.foreground, (ArgandRgba){0x12, 0x34, 255, 255}));
    PUT(t, "\033]4;1;?\a\033]10;#010203\a\033]11;?\a\033]10;?\033\\");
    SAYS(t, "\033]4;1;rgb:1212/3434/ffff\a\033]10;rgb:0101/0202/0303\033\\");      /* No ground of its own, no answer. */
    PUT(t, "\033]104\a\033]110\a");
    CHECK(same(cell_at(t, 0, 0).style.foreground, red));
    static const ArgandRgba two[] = {{9, 9, 9, 255}, {8, 8, 8, 255}};
    const uint64_t before = info(t).revision;
    OK(argand_terminal_set_colors(t, &(ArgandTerminalColorScheme){.background = {5, 5, 5, 255}, .cursor = {1, 1, 1, 255}, .palette = two, .palette_count = 2}));
    CHECK(same(cell_at(t, 0, 0).style.foreground, two[1]) && same(cell_at(t, 0, 0).style.background, (ArgandRgba){5, 5, 5, 255}));
    CHECK(info(t).revision > before && same(info(t).cursor_color, (ArgandRgba){1, 1, 1, 255}));
    ArgandTerminalLine line;
    OK(argand_terminal_line(t, info(t).top + 3, &line));
    CHECK(line.revision == info(t).revision);
    argand_terminal_destroy(t);
}

static void strings(void)
{
    ArgandTerminal *t = make(20, 3);
    PUT(t, "\033]0;first\a\033]2;a \xc3\xa9\033\\\033]7;file://host/a\a");
    CHECK(info(t).title.count == 4 && !memcmp(info(t).title.data, "a \xc3\xa9", 4));
    CHECK(info(t).directory.count == 13 && !memcmp(info(t).directory.data, "file://host/a", 13));
    PUT(t, "\033]2;\xff\xff\a");                         /* Not text: it stays as it was. */
    CHECK(info(t).title.count == 4);
    PUT(t, "\033]2;never\033[31mx");                   /* A string that was not ended is none. */
    CHECK(info(t).title.count == 4);
    SHOWS(t, "x\n");
    PUT(t, "\033]2;lost\x18y\033]2;\a");
    CHECK(!info(t).title.count);
    SHOWS(t, "xy\n");

    PUT(t, "\r\033]8;id=1;https://example.org/\033\\ab\033]8;;\033\\c");
    CHECK(cell_at(t, 1, 0).link.count == 20 && !memcmp(cell_at(t, 1, 0).link.data, "https://example.org/", 20) && !cell_at(t, 2, 0).link.count);

    CHECK(!info(t).copies);
    PUT(t, "\033]52;c;aGVsbG8=\a");
    CHECK(info(t).copies == 1 && info(t).copied.count == 5 && !memcmp(info(t).copied.data, "hello", 5));
    PUT(t, "\033]52;c;?\a\033]52;c;/w==\a\033]52;c;!!\a");       /* A question is not answered; what is no text is none. */
    CHECK(info(t).copies == 1);
    SAYS(t, "");
    PUT(t, "\a\a");
    CHECK(info(t).bells == 2);

    /* Too long for anything there is. */
    PUT(t, "\033]2;");
    for (int i = 0; i < 1000; ++i) PUT(t, "0123456789");
    PUT(t, "\a.");
    CHECK(!info(t).title.count);
    /* Pictures of other terminals, and what nobody knows. */
    PUT(t, "\r\033[K\033Pq#0;2;0;0;0#0~~@@\033\\\033_Gf=24;AAAA\033\\\033^private\033\\\033Xstart\033\\\033]1337;File=:AAAA\a\033[?9999h\033[12;13;14~\033[<1;2;3M.");
    SHOWS(t, ".\n");
    argand_terminal_destroy(t);
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.ignore_copies = true}, &t));
    PUT(t, "\033]52;c;aGVsbG8=\a");
    CHECK(!info(t).copies && info(t).size.columns == 80 && info(t).size.rows == 24);
    argand_terminal_destroy(t);
}

static void answers(void)
{
    ArgandTerminal *t = make(20, 5);
    PUT(t, "\033[5n\033[3;4H\033[6n\033[?6n\033[c\033[0c\033[>c\033[>q\033[18t\033Z");
    SAYS(t, "\033[0n\033[3;4R\033[?3;4;1R\033[?62;22;52c\033[?62;22;52c\033[>1;400;0c\033P>|argand\033\\\033[8;5;20t\033[?62;22;52c");
    PUT(t, "\033[?25$p\033[?2004$p\033[?2026h\033[?2026$p\033[?1016$p\033[4$p\033[?1049$p\033[?6$p\033[?1002h\033[?1002$p\033[?1000$p");
    SAYS(t, "\033[?25;1$y\033[?2004;2$y\033[?2026;1$y\033[?1016;0$y\033[4;2$y\033[?1049;2$y\033[?6;2$y\033[?1002;1$y\033[?1000;2$y");
    CHECK(info(t).updating && info(t).mouse == ARGAND_TERMINAL_MOUSE_DRAGS);
    PUT(t, "\033[1;31;48;2;1;2;3m\033P$qm\033\\\033[2;4r\033P$qr\033\\\033[3 q\033P$q q\033\\\033P$q\"p\033\\\033P+q544e\033\\");
    SAYS(t, "\033P1$r0;1;38:5:1;48:2::1:2:3m\033\\\033P1$r2;4r\033\\\033P1$r3 q\033\\\033P0$r\033\\\033P0+r\033\\");
    CHECK(info(t).cursor_shape == ARGAND_TERMINAL_CURSOR_UNDERLINE && info(t).cursor_blinks);
    PUT(t, "\033[6 q\033[?25l");
    CHECK(info(t).cursor_shape == ARGAND_TERMINAL_CURSOR_BAR && !info(t).cursor_blinks && !info(t).cursor_visible);
    PUT(t, "\033[!p");
    CHECK(info(t).cursor_visible);

    /* Who does not listen is not answered without end, and what he typed is still there. */
    for (int i = 0; i < 40000; ++i) PUT(t, "\033[5n");
    const size_t waiting = argand_terminal_output(t).count;
    CHECK(waiting > 65536 && waiting < 65600);
    OK(argand_terminal_event(t, &(ArgandEvent){.kind = ARGAND_EVENT_TEXT, .data.text = text("x")}, (ArgandByteView){0}, NULL));
    CHECK(argand_terminal_output(t).count == waiting + 1);
    CHECK(argand_terminal_sent(t, waiting + 2) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_terminal_sent(t, waiting));
    SAYS(t, "x");
    argand_terminal_destroy(t);
}

/* ---------------------------------------------------------------- keys and pointer */

static ArgandEvent key(uint32_t code, uint32_t modifiers)
{
    return (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = code, .modifiers = modifiers}};
}

static ArgandEvent held(uint32_t code, uint32_t modifiers, ArgandKeyState state)
{
    ArgandEvent event = key(code, modifiers);
    event.data.key.state = state;
    return event;
}

static void keys(void)
{
    enum { SHIFT = ARGAND_MOD_SHIFT, ALT = ARGAND_MOD_ALT, CONTROL = ARGAND_MOD_CONTROL };
    ArgandTerminal *t = make(20, 5);
    EVENT(t, key(ARGAND_KEY_UP, 0), "\033[A");
    EVENT(t, key(ARGAND_KEY_LEFT, CONTROL), "\033[1;5D");
    EVENT(t, key(ARGAND_KEY_HOME, 0), "\033[H");
    EVENT(t, key(ARGAND_KEY_DELETE, 0), "\033[3~");
    EVENT(t, key(ARGAND_KEY_PAGE_UP, SHIFT | ALT), "\033[5;4~");
    EVENT(t, key(ARGAND_KEY_F1, 0), "\033OP");
    EVENT(t, key(ARGAND_KEY_F1, SHIFT), "\033[1;2P");
    EVENT(t, key(ARGAND_KEY_F5, 0), "\033[15~");
    EVENT(t, key(ARGAND_KEY_F12, CONTROL), "\033[24;5~");
    EVENT(t, key(ARGAND_KEY_ENTER, 0), "\r");
    EVENT(t, key(ARGAND_KEY_ENTER, ALT), "\033\r");
    EVENT(t, key(ARGAND_KEY_TAB, 0), "\t");
    EVENT(t, key(ARGAND_KEY_TAB, SHIFT), "\033[Z");
    EVENT(t, key(ARGAND_KEY_ESCAPE, 0), "\033");
    EVENT(t, key(ARGAND_KEY_BACKSPACE, 0), "\x7f");
    EVENT(t, key(ARGAND_KEY_BACKSPACE, CONTROL), "\b");
    EVENT(t, key(ARGAND_KEY_BACKSPACE, ALT), "\033\x7f");
    EVENT(t, key('c', CONTROL), "\x03");
    EVENT(t, key('x', ALT), "\033x");
    EVENT(t, key('x', ALT | SHIFT), "\033X");
    EVENT(t, key('x', ALT | CONTROL), "\033\x18");
    EVENT(t, key(' ', CONTROL), "\0");
    EVENT(t, key('/', CONTROL), "\x1f");
    EVENT(t, key(0xe9, ALT), "\033\xc3\xa9");
    UNUSED(t, key('x', 0));                       /* Its text comes by itself. */
    UNUSED(t, key('x', ARGAND_MOD_SUPER));
    EVENT(t, held('c', CONTROL, ARGAND_KEY_REPEAT), "\x03");
    EVENT(t, held('c', CONTROL, ARGAND_KEY_RELEASE), "");
    UNUSED(t, held('c', 0, ARGAND_KEY_RELEASE));
    bool used = false;
    const ArgandEvent plain = key('x', SHIFT);
    OK(argand_terminal_event(t, &plain, text("X"), &used));
    CHECK(used);
    SAYS(t, "X");
    PUT(t, "\033[?1h\033[20h");
    EVENT(t, key(ARGAND_KEY_UP, 0), "\033OA");
    EVENT(t, key(ARGAND_KEY_END, 0), "\033OF");
    EVENT(t, key(ARGAND_KEY_UP, SHIFT), "\033[1;2A");
    EVENT(t, key(ARGAND_KEY_ENTER, 0), "\r\n");
    PUT(t, "\033[?1l\033[20l\033[>4;1m\033[?4m");
    SAYS(t, "\033[>4;1m");
    EVENT(t, key(ARGAND_KEY_ENTER, CONTROL), "\033[27;5;13~");
    EVENT(t, key('c', CONTROL), "\x03");
    EVENT(t, key(';', CONTROL), "\033[27;5;59~");
    PUT(t, "\033[>4;2m");
    EVENT(t, key('c', CONTROL), "\033[27;5;99~");
    PUT(t, "\033[>4m");
    EVENT(t, key(ARGAND_KEY_ENTER, CONTROL), "\r");

    /* The kitty flags, pushed and taken back. */
    PUT(t, "\033[?u\033[>1u\033[?u");
    SAYS(t, "\033[?0u\033[?1u");
    EVENT(t, key(ARGAND_KEY_ESCAPE, 0), "\033[27u");
    EVENT(t, key('c', CONTROL), "\033[99;5u");
    EVENT(t, key(ARGAND_KEY_ENTER, 0), "\r");
    EVENT(t, key(ARGAND_KEY_ENTER, SHIFT), "\033[13;2u");
    EVENT(t, key(ARGAND_KEY_F3, 0), "\033[13~");
    EVENT(t, key(ARGAND_KEY_UP, 0), "\033[A");
    UNUSED(t, key('x', 0));
    PUT(t, "\033[=2;2u\033[?u");
    SAYS(t, "\033[?3u");
    EVENT(t, held(ARGAND_KEY_UP, 0, ARGAND_KEY_RELEASE), "\033[1;1:3A");
    EVENT(t, held('c', CONTROL, ARGAND_KEY_REPEAT), "\033[99;5:2u");
    UNUSED(t, held('c', 0, ARGAND_KEY_RELEASE));
    PUT(t, "\033[=31u\033[?u");
    SAYS(t, "\033[?11u");                          /* What it does not do it does not claim. */
    EVENT(t, key('x', 0), "\033[120u");
    PUT(t, "\033[<u\033[?u\033[<9u\033[?u");
    SAYS(t, "\033[?0u\033[?0u");
    for (int i = 0; i < 20; ++i) PUT(t, "\033[>1u");
    PUT(t, "\033[<7u\033[?u\033[<u\033[?u");
    SAYS(t, "\033[?1u\033[?0u");
    argand_terminal_destroy(t);
}

static ArgandEvent pointer(ArgandEventKind kind, int32_t column, int32_t row, uint32_t button, uint32_t pressed, uint32_t modifiers)
{
    return (ArgandEvent){.kind = kind, .data.pointer = {.position = {column, row}, .has_position = true, .button = button, .pressed = pressed, .modifiers = modifiers}};
}

static ArgandEvent wheel(int32_t dx, int32_t dy)
{
    return (ArgandEvent){.kind = ARGAND_EVENT_WHEEL, .data.wheel = {.position = {4, 2}, .dx = dx, .dy = dy}};
}

static void pointing(void)
{
    enum { LEFT = ARGAND_BUTTON_PRIMARY, RIGHT = ARGAND_BUTTON_SECONDARY };
    const ArgandEvent down = pointer(ARGAND_EVENT_POINTER_DOWN, 4, 2, LEFT, LEFT, 0), up = pointer(ARGAND_EVENT_POINTER_UP, 4, 2, LEFT, 0, 0);
    ArgandTerminal *t = make(200, 5);
    UNUSED(t, down);
    UNUSED(t, wheel(0, -1));
    PUT(t, "\033[?9h");
    EVENT(t, down, "\033[M %#");
    EVENT(t, up, "");
    PUT(t, "\033[?1000h");
    EVENT(t, down, "\033[M %#");
    EVENT(t, up, "\033[M#%#");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_DOWN, 150, 2, LEFT, LEFT, 0), "");      /* The old form cannot say it. */
    PUT(t, "\033[?1006h");
    EVENT(t, down, "\033[<0;5;3M");
    EVENT(t, up, "\033[<0;5;3m");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_DOWN, 150, 2, RIGHT, RIGHT, ARGAND_MOD_CONTROL), "\033[<18;151;3M");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_MOVE, 8, 2, 0, LEFT, 0), "");
    EVENT(t, wheel(0, -2), "\033[<64;5;3M\033[<64;5;3M");
    EVENT(t, wheel(1, 1), "\033[<65;5;3M\033[<67;5;3M");
    PUT(t, "\033[?1002h");
    EVENT(t, down, "\033[<0;5;3M");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_MOVE, 4, 2, 0, LEFT, 0), "");            /* Still the same cell. */
    EVENT(t, pointer(ARGAND_EVENT_POINTER_MOVE, 5, 2, 0, LEFT, 0), "\033[<32;6;3M");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_MOVE, 900, -4, 0, LEFT, 0), "\033[<32;200;1M");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_MOVE, 9, 2, 0, 0, 0), "");
    PUT(t, "\033[?1003h");
    EVENT(t, pointer(ARGAND_EVENT_POINTER_MOVE, 9, 2, 0, 0, 0), "\033[<35;10;3M");
    PUT(t, "\033[?1003l");
    CHECK(info(t).mouse == ARGAND_TERMINAL_MOUSE_NONE);

    PUT(t, "\033[?1049h");                          /* A program that fills the screen without asking for the mouse. */
    EVENT(t, wheel(0, 1), "\033[B\033[B\033[B");
    PUT(t, "\033[?1007l");
    UNUSED(t, wheel(0, 1));

    const ArgandEvent gain = {.kind = ARGAND_EVENT_FOCUS_GAIN}, loss = {.kind = ARGAND_EVENT_FOCUS_LOSS};
    UNUSED(t, gain);
    PUT(t, "\033[?1004h");
    EVENT(t, gain, "\033[I");
    EVENT(t, loss, "\033[O");

    ArgandEvent paste = {.kind = ARGAND_EVENT_PASTE, .data.text = text("a\r\nb\nc\t\033[201~d")};
    EVENT(t, paste, "a\rb\rc\t[201~d");
    PUT(t, "\033[?2004h");
    EVENT(t, paste, "\033[200~a\rb\rc\t[201~d\033[201~");
    paste.data.text = text("\xc2\x9b" "201~x\xc3\xa9");      /* The same in one sign. */
    EVENT(t, paste, "\033[200~201~x\xc3\xa9\033[201~");
    paste.data.text = text("\xff");
    CHECK(argand_terminal_event(t, &paste, (ArgandByteView){0}, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    SAYS(t, "");
    argand_terminal_destroy(t);
}

/* ---------------------------------------------------------------- sizes */

static void sizes(void)
{
    ArgandTerminal *t = make(10, 4);
    PUT(t, "0123456789abcdef\r\nsecond\r\n");
    SHOWS(t, "0123456789>\nabcdef\nsecond\n");
    CHECK(at(t, 0, 3));
    OK(argand_terminal_resize(t, (ArgandCellSize){20, 4}));
    SHOWS(t, "0123456789abcdef\nsecond\n");
    CHECK(at(t, 0, 2));
    OK(argand_terminal_resize(t, (ArgandCellSize){6, 4}));
    SHOWS(t, "6789ab>\ncdef\nsecond\n");
    CHECK(at(t, 0, 3) && info(t).top - info(t).first == 1);
    OK(argand_terminal_resize(t, (ArgandCellSize){6, 2}));
    SHOWS(t, "second\n");
    CHECK(at(t, 0, 1) && info(t).top - info(t).first == 3);
    OK(argand_terminal_resize(t, (ArgandCellSize){6, 9}));
    SHOWS(t, "012345>\n6789ab>\ncdef\nsecond\n");
    CHECK(at(t, 0, 4) && info(t).top == info(t).first);
    OK(argand_terminal_resize(t, (ArgandCellSize){16, 9}));
    SHOWS(t, "0123456789abcdef\nsecond\n");
    PUT(t, "\033[1;4H");
    OK(argand_terminal_resize(t, (ArgandCellSize){3, 9}));
    CHECK(at(t, 0, 1));                           /* On the glyph it was on. */
    OK(argand_terminal_resize(t, (ArgandCellSize){16, 9}));
    CHECK(at(t, 3, 0));
    PUT(t, "\033[1;1H\033[2J\xe6\xbc\xa2\xe6\xbc\xa2\xe6\xbc\xa2");
    OK(argand_terminal_resize(t, (ArgandCellSize){5, 9}));
    SHOWS(t, "\xe6\xbc\xa2\xe6\xbc\xa2>\n\xe6\xbc\xa2\n");
    OK(argand_terminal_resize(t, (ArgandCellSize){6, 9}));
    SHOWS(t, "\xe6\xbc\xa2\xe6\xbc\xa2\xe6\xbc\xa2\n");
    PUT(t, "\033[?1049hABCDEF\033[4;1Hlast");
    OK(argand_terminal_resize(t, (ArgandCellSize){3, 2}));
    SHOWS(t, "\nlas\n");
    PUT(t, "\033[?1049l");
    OK(argand_terminal_resize(t, (ArgandCellSize){6, 2}));
    SHOWS(t, "\xe6\xbc\xa2\xe6\xbc\xa2\xe6\xbc\xa2\n");
    const uint64_t before = info(t).revision;
    CHECK(argand_terminal_resize(t, (ArgandCellSize){0, 2}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_terminal_resize(t, (ArgandCellSize){4097, 2}) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_terminal_resize(t, (ArgandCellSize){6, 2}));
    CHECK(info(t).revision == before);
    argand_terminal_destroy(t);

    /* A line keeps its text through any sizes. */
    t = make(17, 5);
    char wanted[2048], got[4096];
    size_t count = 0;
    for (int i = 0; i < 60; ++i) {
        const int n = snprintf(wanted + count, sizeof wanted - count, "%d%s%.*s", i, i % 3 ? "" : "\xe6\xbc\xa2 ", i % 40, "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz");
        put(t, wanted + count, (size_t)n);
        PUT(t, "\r\n");
        count += (size_t)n;
        wanted[count++] = '\n';
    }
    static const ArgandCellSize to[] = {{9, 5}, {60, 5}, {60, 30}, {2, 3}, {33, 2}, {17, 50}, {17, 5}};
    for (size_t i = 0; i < COUNT(to); ++i) {
        OK(argand_terminal_resize(t, to[i]));
        const ArgandTerminalInfo now = info(t);
        size_t held_count = 0;
        OK(argand_terminal_text(t, &(ArgandTerminalRange){now.first, now.top + (uint64_t)now.cursor.y, 0, 0, false}, got, sizeof got, &held_count));
        if (held_count != count || memcmp(got, wanted, count)) {
            fprintf(stderr, "terminal consumer: size %zu\n%.*s", i, (int)held_count, got);
            exit(EXIT_FAILURE);
        }
    }
    argand_terminal_destroy(t);
}

static void ranges(void)
{
    ArgandTerminal *t = make(6, 4);
    PUT(t, "abcdefgh\r\n  x\r\n\xe6\xbc\xa2z");
    char out[64];
    size_t count = 0;
    static const struct { ArgandTerminalRange range; const char *wanted; } cases[] = {
        {{0, 3, 0, 6, false}, "abcdefgh\n  x\n\xe6\xbc\xa2z"}, {{0, 0, 1, 3, false}, "bc"}, {{0, 1, 5, 1, false}, "fg"}, {{1, 2, 1, 2, false}, "h\n  "},
        {{0, 3, 1, 3, true}, "bc\nh\n x\nz"}, {{3, 99, 0, 9, false}, "\xe6\xbc\xa2z"}, {{2, 2, 0, 0, false}, ""}
    };
    for (size_t i = 0; i < COUNT(cases); ++i) {
        const size_t wanted = strlen(cases[i].wanted);
        OK(argand_terminal_text(t, &cases[i].range, NULL, 0, &count));
        CHECK(count == wanted);
        OK(argand_terminal_text(t, &cases[i].range, out, sizeof out, &count));
        if (count != wanted || memcmp(out, cases[i].wanted, wanted)) {
            fprintf(stderr, "terminal consumer: range %zu gives '%.*s'\n", i, (int)count, out);
            exit(EXIT_FAILURE);
        }
    }
    out[0] = '?';
    CHECK(argand_terminal_text(t, &cases[0].range, out, 3, &count) == ARGAND_RESULT_INSUFFICIENT_BUFFER && count == 17 && out[0] == '?');
    CHECK(argand_terminal_text(t, &(ArgandTerminalRange){2, 1, 0, 0, false}, out, 3, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_terminal_destroy(t);
}

/* ---------------------------------------------------------------- what is refused, broken or short of memory */

static void refusals(void)
{
    ArgandTerminal *t = NULL, *const none = NULL;
    ArgandTerminalInfo i;
    ArgandTerminalLine line;
    ArgandCellView cell;
    size_t count = 7;
    CHECK(argand_terminal_create(NULL, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {5, 0}}, &t) == ARGAND_RESULT_OUT_OF_RANGE && !t);
    CHECK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.scrollback = ARGAND_TERMINAL_MOST_SCROLLBACK + 1}, &t) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.colors.palette_count = 1}, &t) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_write(none, text("x"), &count) == ARGAND_RESULT_INVALID_ARGUMENT && count == 7);
    CHECK(argand_terminal_info(none, &i) == ARGAND_RESULT_INVALID_ARGUMENT && argand_terminal_resize(none, (ArgandCellSize){1, 1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_reset(none) == ARGAND_RESULT_INVALID_ARGUMENT && !argand_terminal_output(none).count);
    argand_terminal_destroy(none);
    OK(argand_terminal_create(NULL, NULL, &t));
    CHECK(argand_terminal_write(t, (ArgandByteView){NULL, 3}, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_terminal_write(t, (ArgandByteView){0}, &count));
    CHECK(count == 0 && info(t).revision == 1);
    CHECK(argand_terminal_set_colors(t, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_cell(t, 0, 80, &cell) == ARGAND_RESULT_OUT_OF_RANGE && argand_terminal_cell(t, 24, 0, &cell) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_terminal_line(t, 0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_terminal_line(t, 0, &line));
    CHECK(!line.columns && !line.wraps);
    PUT(t, "old\r\n\033]2;name\a\033[31");
    const uint64_t top = info(t).top;
    OK(argand_terminal_reset(t));
    PUT(t, "new");
    SHOWS(t, "new\n");
    CHECK(info(t).top > top && !info(t).title.count && argand_terminal_line(t, top, &line) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_terminal_destroy(t);
}

static void broken_text(void)
{
    static const struct { const char *bytes, *wanted; } cases[] = {
        {"a\xff" "b", "a\xef\xbf\xbd" "b\n"}, {"\xc3(", "\xef\xbf\xbd(\n"}, {"\xe2\x82", "\n"}, {"\xe2\x82x", "\xef\xbf\xbdx\n"},
        {"\xe2\x82\xe2\x82\xac", "\xef\xbf\xbd\xe2\x82\xac\n"}, {"\xc0\xaf", "\xef\xbf\xbd\xef\xbf\xbd\n"}, {"\xed\xa0\x80", "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\n"},
        {"\xf4\x90\x80\x80", "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\n"}, {"\xe0\x80\x80", "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\n"},
        {"\xf0\x8f\xbf\xbf", "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\n"}, {"\xf0\x9f\x98\x1b[mz", "\xef\xbf\xbdz\n"}, {"\xc2\x9b" "31mx", "31mx\n"},
        {"\033[31\033[32mx", "x\n"}, {"\033[31\x18x", "x\n"}, {"\033[3\r1mx", "x\n"}, {"\033[1$2mx", "x\n"}, {"\033(\033[mx", "x\n"}, {"\033[\xc3\xa9x", "\xc3\xa9x\n"},
        {"\033[;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;1mx", "x\n"}, {"\033[99999999999999999999Cx", "        x\n"}
    };
    for (size_t i = 0; i < COUNT(cases); ++i) {
        ArgandTerminal *t = make(9, 2);
        put(t, cases[i].bytes, strlen(cases[i].bytes));
        char out[256];
        (void)lines_of(t, 0, 2, out, sizeof out);
        if (strcmp(out, cases[i].wanted)) {
            fprintf(stderr, "terminal consumer: broken text %zu gives %s", i, out);
            exit(EXIT_FAILURE);
        }
        argand_terminal_destroy(t);
    }
}

/* Everything a terminal holds, as text that can be compared. */
static char *whole(const ArgandTerminal *t, size_t *count)
{
    const ArgandTerminalInfo i = info(t);
    const size_t room = (size_t)(i.top + i.size.rows - i.first) * i.size.columns * 48 + 512;
    char *out = malloc(room);
    CHECK(out);
    size_t n = (size_t)snprintf(out, room, "%d,%d %d%d%d%d%d%d%d%d %u,%u %llu %llu %llu [%.*s] [%.*s]\n", i.cursor.x, i.cursor.y, i.cursor_visible, i.cursor_blinks, i.cursor_shape,
                                i.alternate, i.updating, i.bracketed_paste, i.focus_events, i.mouse, i.size.columns, i.size.rows, (unsigned long long)(i.top - i.first),
                                (unsigned long long)i.bells, (unsigned long long)i.copies, (int)i.title.count, i.title.count ? i.title.data : "", (int)i.copied.count, i.copied.count ? i.copied.data : "");
    for (uint64_t line = i.first; line < i.top + i.size.rows; ++line) {
        for (uint32_t c = 0; c < i.size.columns; ++c) {
            ArgandCellView cell;
            OK(argand_terminal_cell(t, line, c, &cell));
            CHECK(n + cell.glyph.count + 32 < room);
            if (cell.glyph.count) memcpy(out + n, cell.glyph.data, cell.glyph.count);
            n += cell.glyph.count;
            memcpy(out + n, &cell.style, sizeof cell.style);
            n += sizeof cell.style;
            out[n++] = (char)('0' + cell.letters);
            out[n++] = (char)('0' + cell.glyph_columns);
        }
        ArgandTerminalLine held_line;
        OK(argand_terminal_line(t, line, &held_line));
        out[n++] = held_line.wraps ? '>' : '\n';
    }
    *count = n;
    return out;
}

static bool alike(const ArgandTerminal *a, const ArgandTerminal *b)
{
    size_t m, n;
    char *one = whole(a, &m), *two = whole(b, &n);
    const bool result = m == n && !memcmp(one, two, n);
    free(one);
    free(two);
    return result;
}

/* What does most of what there is, in few bytes. */
static const char tour[] =
    "\033[?25l\033]2;tour \xc3\xa9\a\033[1;31mred\033[0m \xe6\xbc\xa2 e\xcc\x81 \xf0\x9f\x98\x80\r\n\033]8;;https://example.org/\033\\link\033]8;;\033\\\r\n"
    "\033[38;2;1;2;3;48;5;17mdirect\033[4:3m!\033[m\r\nfour\r\nfive wraps around the end of its line\r\n\033[2;4r\033[2;1H\033[2L\033M\033[4;1H\n\033[r"
    "\033[?1049h\033[Halternate\033[?1049l\0337\033(0qqq\033(B\0338\033[3b\033[?2004h\033[?1002;1006h\033]52;c;aGVsbG8=\a\033[6n\033[2 q\033[4h.\033[4l\a"
    "\033[3P\033[@\033[5X\033[?2027h\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7\033[1;5H\033[1J\033[9;9H\033[3S\033Pq~~\033\\\xff\xe2\x82.\033]4;1;#abc\033\\";

static void cuts(void)
{
    enum { ALL = sizeof tour - 1 };
    ArgandTerminal *once = make(16, 6);
    PUT(once, tour);
    for (size_t cut = 1; cut < ALL; ++cut) {
        ArgandTerminal *t = make(16, 6);
        put(t, tour, cut);
        put(t, tour + cut, ALL - cut);
        CHECK(alike(once, t));
        argand_terminal_destroy(t);
    }
    ArgandTerminal *t = make(16, 6);
    for (size_t i = 0; i < ALL; ++i) put(t, tour + i, 1);
    CHECK(alike(once, t));
    CHECK(argand_terminal_output(t).count == argand_terminal_output(once).count);
    argand_terminal_destroy(t);
    argand_terminal_destroy(once);
}

/* Bytes from nowhere in particular, among them many that mean something. */
static void noise(void)
{
    static const char *const pieces[] = {
        "\033[", "\033]", "\033P", "\033", "\a", "\033\\", ";", ":", "?", ">", "m", "H", "J", "K", "r", "h", "l", "1049", "2027", "7", "6", "38", "2", "99999",
        "\xe6\xbc\xa2", "\xcc\x81", "\xf0\x9f\x98", "\xe2\x80\x8d", "\r", "\n", "\t", "\b", "abc", "L", "M", "S", "T", "@", "P", "X", "b", "u", "$p", " q", "\033M", "\033D", "\033c", "\x18", "52;c;"
    };
    uint32_t seed = 12345;
    for (int round = 0; round < 60; ++round) {
        ArgandTerminal *t = make(1 + (uint32_t)round % 13, 1 + (uint32_t)round % 7);
        for (int i = 0; i < 4000; ++i) {
            seed = seed * 1664525 + 1013904223;
            const uint32_t pick = seed >> 8;
            if (pick % 5) put(t, pieces[pick % COUNT(pieces)], strlen(pieces[pick % COUNT(pieces)]));
            else {
                const char byte = (char)(pick >> 12);
                put(t, &byte, 1);
            }
            if (pick % 97 == 0) OK(argand_terminal_resize(t, (ArgandCellSize){1 + pick / 97 % 23, 1 + pick / 4000 % 9}));
            if (i % 500 == 499) {
                size_t count;
                free(whole(t, &count));
            }
        }
        const ArgandTerminalInfo i = info(t);
        CHECK(i.cursor.x >= 0 && i.cursor.y >= 0 && (uint32_t)i.cursor.x < i.size.columns && (uint32_t)i.cursor.y < i.size.rows);
        PUT(t, "\x18\033c\033[?2027l+");         /* Whatever came before, the next begins as ever. */
        SHOWS(t, "+\n");
        argand_terminal_destroy(t);
    }
}

typedef struct Memory { int left; size_t blocks; } Memory;
static void *take(void *context, size_t size, size_t alignment)
{
    (void)alignment;
    Memory *memory = context;
    if (!memory->left) return NULL;
    if (memory->left > 0) --memory->left;
    void *block = malloc(size);
    memory->blocks += block != NULL;
    return block;
}
static void give(void *context, void *block, size_t size, size_t alignment)
{
    (void)size;
    (void)alignment;
    if (block) --((Memory *)context)->blocks;
    free(block);
}

static void memory_ends(void)
{
    Memory memory = {-1, 0};
    const ArgandAllocator allocator = {&memory, take, give};
    const ArgandTerminalOptions options = {.size = {16, 6}};
    ArgandTerminal *once = make(16, 6), *t = NULL;
    PUT(once, tour);
    for (int i = 0; ; ++i) {
        memory.left = i;
        const ArgandResult result = argand_terminal_create(&allocator, &options, &t);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && !t && !memory.blocks);
    }
    argand_terminal_destroy(t);
    CHECK(!memory.blocks);

    /* Every time one more succeeds, and what was not taken is given again. */
    int failed = 0;
    for (int every = 0; every < 4; ++every) {
        memory.left = -1;
        OK(argand_terminal_create(&allocator, &options, &t));
        size_t done = 0;
        while (done < sizeof tour - 1) {
            memory.left = every ? 0 : -1;
            size_t taken = 0;
            ArgandResult result = argand_terminal_write(t, (ArgandByteView){tour + done, sizeof tour - 1 - done}, &taken);
            done += taken;
            if (result == ARGAND_RESULT_OK) break;
            CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED);
            ++failed;
            memory.left = every;                 /* One byte with so many blocks, and then none again. */
            result = argand_terminal_write(t, (ArgandByteView){tour + done, 1}, &taken);
            CHECK(result == ARGAND_RESULT_OK || (result == ARGAND_RESULT_ALLOCATION_FAILED && !taken));
            done += taken;
            if (result != ARGAND_RESULT_OK) {
                memory.left = -1;
                OK(argand_terminal_write(t, (ArgandByteView){tour + done++, 1}, NULL));
            }
        }
        CHECK(alike(once, t));
        argand_terminal_destroy(t);
        CHECK(!memory.blocks);
    }
    CHECK(failed > 10);

    /* Another size is taken whole or not at all. */
    memory.left = -1;
    OK(argand_terminal_create(&allocator, &options, &t));
    PUT(t, tour);
    static const ArgandCellSize to[] = {{9, 6}, {9, 3}, {9, 20}, {30, 7}};
    for (size_t s = 0; s < COUNT(to); ++s) {
        size_t before;
        char *was = whole(t, &before);
        for (int i = 0; ; ++i) {
            memory.left = i;
            const ArgandResult result = argand_terminal_resize(t, to[s]);
            memory.left = -1;
            if (result == ARGAND_RESULT_OK) break;
            size_t now;
            char *is = whole(t, &now);
            CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && now == before && !memcmp(is, was, now));
            free(is);
        }
        free(was);
    }
    memory.left = 0;
    OK(argand_terminal_sent(t, argand_terminal_output(t).count));
    static char large[4096];
    memset(large, 'x', sizeof large);
    const ArgandEvent paste = {.kind = ARGAND_EVENT_PASTE, .data.text = {large, sizeof large}};
    CHECK(argand_terminal_event(t, &paste, (ArgandByteView){0}, NULL) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(!argand_terminal_output(t).count);
    argand_terminal_destroy(t);
    CHECK(!memory.blocks);
    argand_terminal_destroy(once);
}

/* So many looks that those nobody uses any more have to go. */
static void many_looks(void)
{
    ArgandTerminal *t = NULL;
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {40, 4}, .scrollback = 50}, &t));
    for (uint32_t i = 0; i < 20000; ++i) {
        char bytes[96];
        const int n = snprintf(bytes, sizeof bytes, "\033[38;2;%u;%u;%um\033]8;;https://example.org/%u\aw\xcc%c", i & 255, i >> 8 & 255, i % 7, i, (char)(0x80 + i % 32));
        put(t, bytes, (size_t)n);
    }
    /* The last hundred are as they were written. */
    for (uint32_t back = 0; back < 100; ++back) {
        const uint32_t i = 19999 - back;
        ArgandCellView cell;
        OK(argand_terminal_cell(t, i / 40, i % 40, &cell));
        char address[48];
        const int n = snprintf(address, sizeof address, "https://example.org/%u", i);
        CHECK(same(cell.style.foreground, (ArgandRgba){(uint8_t)(i & 255), (uint8_t)(i >> 8), (uint8_t)(i % 7), 255}));
        CHECK(cell.link.count == (size_t)n && !memcmp(cell.link.data, address, (size_t)n));
        CHECK(cell.glyph.count == 3 && (unsigned char)cell.glyph.data[2] == 0x80 + i % 32);
    }
    argand_terminal_destroy(t);
}

int main(void)
{
    writing();
    moving();
    scrolling();
    other_screen();
    glyphs();
    looks();
    strings();
    answers();
    keys();
    pointing();
    sizes();
    ranges();
    refusals();
    broken_text();
    cuts();
    noise();
    memory_ends();
    many_looks();
    return EXIT_SUCCESS;
}
