/* What programs wrote to a terminal, against what tmux showed of it (tests/fixtures/terminal/record.py): every cell on
 * the screen and above it, and the cursor. The bytes come whole and one by one.
 *
 *     argand_terminal_sessions FOLDER NAME ... */
#include <argand/terminal.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "terminal sessions line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

typedef struct File { char *bytes; size_t count; } File;

static File read_file(const char *folder, const char *name, const char *ending)
{
    char path[4096];
    CHECK((size_t)snprintf(path, sizeof path, "%s/%s%s", folder, name, ending) < sizeof path);
    FILE *file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "terminal sessions: %s is missing\n", path);
        exit(EXIT_FAILURE);
    }
    File out = {0};
    size_t room = 1 << 16, got;
    CHECK((out.bytes = (char *)malloc(room + 1)));
    while ((got = fread(out.bytes + out.count, 1, room - out.count, file))) {
        out.count += got;
        if (out.count == room) CHECK((out.bytes = (char *)realloc(out.bytes, (room *= 2) + 1)));
    }
    fclose(file);
    out.bytes[out.count] = 0;
    return out;
}

static ArgandTerminalInfo info(const ArgandTerminal *t)
{
    ArgandTerminalInfo out;
    OK(argand_terminal_info(t, &out));
    return out;
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static bool same_text(ArgandByteView a, ArgandByteView b) { return a.count == b.count && (!a.count || !memcmp(a.data, b.data, a.count)); }

/* What a person sees is the same: an empty cell and a space are. */
static bool alike(ArgandCellView a, ArgandCellView b)
{
    const bool blank_a = !a.glyph.count || (a.glyph.count == 1 && a.glyph.data[0] == ' '), blank_b = !b.glyph.count || (b.glyph.count == 1 && b.glyph.data[0] == ' ');
    if (!same(a.style.background, b.style.background) || blank_a != blank_b) return false;
    if (blank_a) return (a.letters & ARGAND_LETTERS_UNDERLINE) == (b.letters & ARGAND_LETTERS_UNDERLINE);
    return same_text(a.glyph, b.glyph) && a.glyph_columns == b.glyph_columns && a.lead.x == b.lead.x && same(a.style.foreground, b.style.foreground) &&
           a.letters == b.letters && same_text(a.link, b.link);
}

static void compare(const char *name, size_t place, ArgandTerminal *t, const char *lines, uint32_t count, int32_t x, int32_t y)
{
    const ArgandTerminalInfo now = info(t);
    ArgandTerminal *wanted;
    CHECK(count <= 4096);
    /* So high that no line of it scrolls. */
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {now.size.columns, count}}, &wanted));
    OK(argand_terminal_write(wanted, (ArgandByteView){"\033)0", 3}, NULL));    /* Lines are drawn with the second set. */
    for (uint32_t i = 0; i < count; ++i) {
        const char *end = strchr(lines, '\n');
        CHECK(end);
        if (i) OK(argand_terminal_write(wanted, (ArgandByteView){"\r\n", 2}, NULL));
        OK(argand_terminal_write(wanted, (ArgandByteView){lines, (size_t)(end - lines)}, NULL));
        lines = end + 1;
    }
    if (now.top - now.first + now.size.rows != count || now.cursor.x != x || now.cursor.y != y) {
        fprintf(stderr, "%s after %zu: %llu lines and the cursor at %d,%d, not %u and %d,%d\n", name, place,
                (unsigned long long)(now.top - now.first + now.size.rows), now.cursor.x, now.cursor.y, count, x, y);
        exit(EXIT_FAILURE);
    }
    for (uint32_t i = 0; i < count; ++i)
        for (uint32_t c = 0; c < now.size.columns; ++c) {
            ArgandCellView a, b;
            OK(argand_terminal_cell(t, now.first + i, c, &a));
            OK(argand_terminal_cell(wanted, i, c, &b));
            if (alike(a, b)) continue;
            fprintf(stderr, "%s after %zu: line %u of %u, column %u is '%.*s' %d,%d,%d on %d,%d,%d with %u, not '%.*s' %d,%d,%d on %d,%d,%d with %u\n", name, place, i, count, c,
                    (int)a.glyph.count, a.glyph.count ? a.glyph.data : "", a.style.foreground.red, a.style.foreground.green, a.style.foreground.blue,
                    a.style.background.red, a.style.background.green, a.style.background.blue, a.letters,
                    (int)b.glyph.count, b.glyph.count ? b.glyph.data : "", b.style.foreground.red, b.style.foreground.green, b.style.foreground.blue,
                    b.style.background.red, b.style.background.green, b.style.background.blue, b.letters);
            exit(EXIT_FAILURE);
        }
    argand_terminal_destroy(wanted);
}

static void session(const char *folder, const char *name, bool whole)
{
    const File bytes = read_file(folder, name, ".bytes"), screens = read_file(folder, name, ".screens");
    ArgandCellSize size;
    CHECK(sscanf(screens.bytes, "%u %u", &size.columns, &size.rows) == 2);
    ArgandTerminal *t;
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = size, .scrollback = 50000}, &t));
    size_t done = 0;
    int compared = 0;
    for (const char *at = strchr(screens.bytes, '\n') + 1; at < screens.bytes + screens.count; ++compared) {
        size_t place;
        int x, y;
        unsigned count;
        CHECK(sscanf(at, "@ %zu %d %d %u", &place, &x, &y, &count) == 4 && place <= bytes.count && place >= done);
        if (whole) OK(argand_terminal_write(t, (ArgandByteView){bytes.bytes + done, place - done}, NULL));
        else for (; done < place; ++done) OK(argand_terminal_write(t, (ArgandByteView){bytes.bytes + done, 1}, NULL));
        done = place;
        const char *lines = strchr(at, '\n') + 1;
        compare(name, place, t, lines, count, x, y);
        for (at = lines; count; --count) at = strchr(at, '\n') + 1;
    }
    CHECK(compared);
    argand_terminal_destroy(t);
    free(bytes.bytes);
    free(screens.bytes);
}

int main(int count, char **arguments)
{
    CHECK(count > 2);
    for (int i = 2; i < count; ++i) {
        session(arguments[1], arguments[i], true);
        session(arguments[1], arguments[i], false);
    }
    return EXIT_SUCCESS;
}
