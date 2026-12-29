/* A small terminal that shows pictures, for tests: it reads what a presenter writes, keeps the pictures it is given and
 * says what each cell shows. It is strict: what the protocol does not allow, and what no presenter of ours has a reason
 * to write, ends the test. */

/* The marks that count rows and columns, one by one, as the protocol's own table has them. */
enum { PLACEHOLDER_MARKS = 297 };
static const uint32_t counting_marks[PLACEHOLDER_MARKS] = {
    0x0305, 0x030d, 0x030e, 0x0310, 0x0312, 0x033d, 0x033e, 0x033f, 0x0346, 0x034a, 0x034b, 0x034c, 0x0350, 0x0351, 0x0352, 0x0357,
    0x035b, 0x0363, 0x0364, 0x0365, 0x0366, 0x0367, 0x0368, 0x0369, 0x036a, 0x036b, 0x036c, 0x036d, 0x036e, 0x036f, 0x0483, 0x0484,
    0x0485, 0x0486, 0x0487, 0x0592, 0x0593, 0x0594, 0x0595, 0x0597, 0x0598, 0x0599, 0x059c, 0x059d, 0x059e, 0x059f, 0x05a0, 0x05a1,
    0x05a8, 0x05a9, 0x05ab, 0x05ac, 0x05af, 0x05c4, 0x0610, 0x0611, 0x0612, 0x0613, 0x0614, 0x0615, 0x0616, 0x0617, 0x0657, 0x0658,
    0x0659, 0x065a, 0x065b, 0x065d, 0x065e, 0x06d6, 0x06d7, 0x06d8, 0x06d9, 0x06da, 0x06db, 0x06dc, 0x06df, 0x06e0, 0x06e1, 0x06e2,
    0x06e4, 0x06e7, 0x06e8, 0x06eb, 0x06ec, 0x0730, 0x0732, 0x0733, 0x0735, 0x0736, 0x073a, 0x073d, 0x073f, 0x0740, 0x0741, 0x0743,
    0x0745, 0x0747, 0x0749, 0x074a, 0x07eb, 0x07ec, 0x07ed, 0x07ee, 0x07ef, 0x07f0, 0x07f1, 0x07f3, 0x0816, 0x0817, 0x0818, 0x0819,
    0x081b, 0x081c, 0x081d, 0x081e, 0x081f, 0x0820, 0x0821, 0x0822, 0x0823, 0x0825, 0x0826, 0x0827, 0x0829, 0x082a, 0x082b, 0x082c,
    0x082d, 0x0951, 0x0953, 0x0954, 0x0f82, 0x0f83, 0x0f86, 0x0f87, 0x135d, 0x135e, 0x135f, 0x17dd, 0x193a, 0x1a17, 0x1a75, 0x1a76,
    0x1a77, 0x1a78, 0x1a79, 0x1a7a, 0x1a7b, 0x1a7c, 0x1b6b, 0x1b6d, 0x1b6e, 0x1b6f, 0x1b70, 0x1b71, 0x1b72, 0x1b73, 0x1cd0, 0x1cd1,
    0x1cd2, 0x1cda, 0x1cdb, 0x1ce0, 0x1dc0, 0x1dc1, 0x1dc3, 0x1dc4, 0x1dc5, 0x1dc6, 0x1dc7, 0x1dc8, 0x1dc9, 0x1dcb, 0x1dcc, 0x1dd1,
    0x1dd2, 0x1dd3, 0x1dd4, 0x1dd5, 0x1dd6, 0x1dd7, 0x1dd8, 0x1dd9, 0x1dda, 0x1ddb, 0x1ddc, 0x1ddd, 0x1dde, 0x1ddf, 0x1de0, 0x1de1,
    0x1de2, 0x1de3, 0x1de4, 0x1de5, 0x1de6, 0x1dfe, 0x20d0, 0x20d1, 0x20d4, 0x20d5, 0x20d6, 0x20d7, 0x20db, 0x20dc, 0x20e1, 0x20e7,
    0x20e9, 0x20f0, 0x2cef, 0x2cf0, 0x2cf1, 0x2de0, 0x2de1, 0x2de2, 0x2de3, 0x2de4, 0x2de5, 0x2de6, 0x2de7, 0x2de8, 0x2de9, 0x2dea,
    0x2deb, 0x2dec, 0x2ded, 0x2dee, 0x2def, 0x2df0, 0x2df1, 0x2df2, 0x2df3, 0x2df4, 0x2df5, 0x2df6, 0x2df7, 0x2df8, 0x2df9, 0x2dfa,
    0x2dfb, 0x2dfc, 0x2dfd, 0x2dfe, 0x2dff, 0xa66f, 0xa67c, 0xa67d, 0xa6f0, 0xa6f1, 0xa8e0, 0xa8e1, 0xa8e2, 0xa8e3, 0xa8e4, 0xa8e5,
    0xa8e6, 0xa8e7, 0xa8e8, 0xa8e9, 0xa8ea, 0xa8eb, 0xa8ec, 0xa8ed, 0xa8ee, 0xa8ef, 0xa8f0, 0xa8f1, 0xaab0, 0xaab2, 0xaab3, 0xaab7,
    0xaab8, 0xaabe, 0xaabf, 0xaac1, 0xfe20, 0xfe21, 0xfe22, 0xfe23, 0xfe24, 0xfe25, 0xfe26, 0x10a0f, 0x10a38, 0x1d185, 0x1d186, 0x1d187,
    0x1d188, 0x1d189, 0x1d1aa, 0x1d1ab, 0x1d1ac, 0x1d1ad, 0x1d242, 0x1d243, 0x1d244};

#include "../sixel_reader.inc"

typedef struct Stored {
    uint32_t id, columns, rows;    /* id 0: none. */
    ArgandPicture *picture;
} Stored;

typedef struct Shown {             /* What a cell shows. */
    char text[24];
    uint8_t bytes;
    uint32_t ink, paper;           /* 0xRRGGBB, 1 << 24 | an index, or UNSET. */
    uint32_t image, column, row;   /* The picture in it, or zero, and which of its cells. */
    bool painted;                  /* Pixels stand here that were drawn at the cursor, until something is written. */
} Shown;

#define UNSET UINT32_C(0xffffffff)
enum { STORED = 64, GRAPHICS = 1 << 22, LOST = 1 << 20, PIXELS = 72, SEQUENCE = 1048576 };

typedef struct Terminal {
    uint32_t columns, rows, x, y, ink, paper;
    Shown *cells;
    Stored stored[STORED];
    char *upload;                  /* The characters of the picture that is coming in. */
    size_t upload_count;
    Stored coming;
    bool uploading, bracket, wrapped;
    unsigned commands, pictures, deletes, brackets, strays;
    ArgandRgba *pixels;            /* Six by twelve to a cell, for those that are painted. Clear: the paper is seen. */
    ArgandCellSize cell;           /* The pixels of a cell, for sixels. */
    unsigned most_colors;          /* What one image of sixels has said. */
    unsigned images, painted;      /* Images drawn at the cursor, and the cells they covered. */
    size_t longest;                /* The bytes of the longest of them. */
} Terminal;

#define REFUSE(why) do { fprintf(stderr, "terminal line %d: %s at %u,%u\n", __LINE__, why, (unsigned)t->x, (unsigned)t->y); exit(EXIT_FAILURE); } while (0)

static void terminal_start(Terminal *t, uint32_t columns, uint32_t rows)
{
    *t = (Terminal){.columns = columns, .rows = rows, .ink = UNSET, .paper = UNSET, .cell = {6, 12}};
    t->cells = calloc((size_t)columns * rows, sizeof *t->cells);
    t->upload = malloc(GRAPHICS);
    t->pixels = calloc((size_t)columns * rows * PIXELS, sizeof *t->pixels);
    if (!t->cells || !t->upload || !t->pixels) abort();
}

static Stored *terminal_find(Terminal *t, uint32_t id)
{
    for (int i = 0; i < STORED; ++i) if (t->stored[i].id == id) return &t->stored[i];
    return NULL;
}

static unsigned terminal_holds(const Terminal *t)
{
    unsigned count = 0;
    for (int i = 0; i < STORED; ++i) count += t->stored[i].id != 0;
    return count;
}

static void terminal_end(Terminal *t)
{
    for (int i = 0; i < STORED; ++i) argand_picture_release(t->stored[i].picture);
    free(t->cells);
    free(t->upload);
    free(t->pixels);
}

static int digit64(char c)
{
    static const char all[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const char *at = c ? strchr(all, c) : NULL;
    return at ? (int)(at - all) : -1;
}

/* The characters so far as bytes, in place. */
static size_t decode64(Terminal *t)
{
    size_t out = 0;
    if (t->upload_count % 4) REFUSE("base64 of a wrong length");
    for (size_t i = 0; i < t->upload_count; i += 4) {
        const char *c = t->upload + i;
        const unsigned pads = c[3] == '=' ? c[2] == '=' ? 2 : 1 : 0;
        if (pads && i + 4 != t->upload_count) REFUSE("padding inside base64");
        uint32_t three = 0;
        for (unsigned k = 0; k < 4; ++k) {
            const int digit = k >= 4 - pads ? 0 : digit64(c[k]);
            if (digit < 0) REFUSE("not base64");
            three = three << 6 | (uint32_t)digit;
        }
        for (unsigned k = 0; k < 3 - pads; ++k) t->upload[out++] = (char)(uint8_t)(three >> (16 - 8 * k));
    }
    return out;
}

/* One graphics command: keys, then a semicolon and data. */
static void graphics(Terminal *t, const char *s, size_t count)
{
    uint32_t keys[128] = {0};
    bool given[128] = {false};
    size_t i = 0;
    ++t->commands;
    if (t->bracket) REFUSE("a picture inside the bracket of a frame");
    while (i < count && s[i] != ';') {
        const unsigned char key = (unsigned char)s[i];
        if (i + 2 >= count || s[i + 1] != '=' || key > 127 || given[key]) REFUSE("a graphics key");
        i += 2;
        given[key] = true;
        if (s[i] >= '0' && s[i] <= '9') while (i < count && s[i] >= '0' && s[i] <= '9') keys[key] = keys[key] * 10 + (uint32_t)(s[i++] - '0');
        else keys[key] = (unsigned char)s[i++];
        if (i < count && s[i] == ',') ++i;
    }
    if (keys['q'] != 2) REFUSE("a command that asks for an answer");
    if (keys['a'] == 'd') {
        Stored *old = terminal_find(t, keys['i']);
        ++t->deletes;
        if (keys['d'] != 'I' || !keys['i']) REFUSE("a delete that is not of one picture");
        if (t->uploading && t->coming.id == keys['i']) t->uploading = false;
        else if (t->uploading) REFUSE("a delete between the pieces of a picture");
        else if (!old) ++t->strays;
        if (old) {
            argand_picture_release(old->picture);
            *old = (Stored){0};
        }
        return;
    }
    if (t->uploading) {
        for (int k = 0; k < 128; ++k) if (given[k] && k != 'm' && k != 'q') REFUSE("a key in a later piece");
    } else {
        if (keys['a'] != 'T' || keys['U'] != 1 || keys['f'] != 100 || !keys['i'] || !keys['c'] || !keys['r'] || !given['m']) REFUSE("the first piece of a picture");
        if (terminal_find(t, keys['i'])) REFUSE("a number that is taken");
        t->coming = (Stored){.id = keys['i'], .columns = keys['c'], .rows = keys['r']};
        t->uploading = true;
        t->upload_count = 0;
    }
    const size_t data = i < count ? count - i - 1 : 0;
    if (!data || data > 4096 || (keys['m'] && data % 4) || t->upload_count + data > GRAPHICS) REFUSE("the size of a piece");
    memcpy(t->upload + t->upload_count, s + i + 1, data);
    t->upload_count += data;
    if (keys['m']) return;
    ArgandPictureReport report;
    const size_t bytes = decode64(t);
    if (argand_picture_decode((ArgandByteView){t->upload, bytes}, NULL, NULL, &t->coming.picture, &report) != ARGAND_RESULT_OK || report.reason[0]) REFUSE(report.reason);
    Stored *place = terminal_find(t, 0);
    if (!place) REFUSE("too many pictures for the test");
    *place = t->coming;
    ++t->pictures;
    t->uploading = false;
}

/* Pixels at the cursor: a picture of whole cells takes their place. Afterwards nobody knows where the cursor is. */
static void paint_cells(Terminal *t, ArgandPicture *picture, uint32_t columns, uint32_t rows)
{
    const ArgandPictureInfo info = argand_picture_info(picture);
    ArgandImageView view;
    if (!t->bracket) REFUSE("an image outside the bracket of a frame");
    if (!columns || !rows || t->x + columns > t->columns || t->y + rows >= t->rows) REFUSE("an image outside the screen or in its last row");
    if (argand_picture_pixels(picture, 0, &view) != ARGAND_RESULT_OK || info.transparent) REFUSE("an image that is not opaque");
    if (info.width % columns || info.height % rows) REFUSE("an image that is not made of whole cells");
    const bool same = info.width == columns * 6 && info.height == rows * 12;
    for (uint32_t y = 0; y < rows; ++y)
        for (uint32_t x = 0; x < columns; ++x) {
            const size_t at = (size_t)(t->y + y) * t->columns + t->x + x;
            t->cells[at] = (Shown){.ink = UNSET, .paper = UNSET, .painted = true};
            for (uint32_t k = 0; k < PIXELS && same; ++k) t->pixels[at * PIXELS + k] = view.pixels[(size_t)(y * 12 + k / 6) * view.stride + x * 6 + k % 6];
        }
    ++t->images;
    t->painted += columns * rows;
    t->x = t->y = LOST;
}

/* An image of iTerm2: the keys in the order in which we write them, each needed. */
static void inline_image(Terminal *t, const char *s, size_t count)
{
    static const char *const keys[] = {"1337;File=inline=1;size=", ";width=", ";height=", ";preserveAspectRatio=0:"};
    uint32_t value[3] = {0};
    size_t i = 0;
    for (unsigned k = 0; k < 4; ++k) {
        const size_t bytes = strlen(keys[k]);
        if (count - i < bytes || memcmp(s + i, keys[k], bytes)) REFUSE("the keys of an image");
        for (i += bytes; k < 3 && i < count && s[i] >= '0' && s[i] <= '9'; ++i) value[k] = value[k] * 10 + (uint32_t)(s[i] - '0');
    }
    if (count + 4 > SEQUENCE) REFUSE("an image that is too long");
    if (count + 4 > t->longest) t->longest = count + 4;
    memcpy(t->upload, s + i, count - i);
    t->upload_count = count - i;
    ArgandPicture *picture;
    ArgandPictureReport report;
    const size_t bytes = decode64(t);
    if (bytes != value[0]) REFUSE("an image of another size than it says");
    if (argand_picture_decode((ArgandByteView){t->upload, bytes}, NULL, NULL, &picture, &report) != ARGAND_RESULT_OK || report.reason[0]) REFUSE(report.reason);
    paint_cells(t, picture, value[1], value[2]);
    argand_picture_release(picture);
}

/* Sixels at the cursor: they lie over what is there, and where none is drawn it stays. */
static void paint_sixels(Terminal *t, const char *s, size_t count)
{
    enum { SIDE = 1000 };
    static ArgandRgba strip[SIDE * SIDE];
    if (!t->bracket || t->x >= t->columns || t->y >= t->rows) REFUSE("an image outside the bracket of a frame, or of the screen");
    memset(strip, 0, sizeof strip);
    const SixelImage image = sixel_read(s, count, strip, SIDE, SIDE, SIDE);
    if (image.wrong) REFUSE(image.wrong);
    const uint32_t columns = image.width / t->cell.columns, rows = image.height / t->cell.rows;
    if (image.width % t->cell.columns || image.height % t->cell.rows) REFUSE("an image that is not made of whole cells");
    if (t->x + columns > t->columns || t->y + rows >= t->rows) REFUSE("an image outside the screen or in its last row");
    for (uint32_t y = 0; y < rows; ++y)
        for (uint32_t x = 0; x < columns; ++x) {
            const size_t at = (size_t)(t->y + y) * t->columns + t->x + x;
            t->cells[at].painted = true;
            for (uint32_t k = 0; k < PIXELS && t->cell.columns == 6 && t->cell.rows == 12; ++k) {
                const ArgandRgba p = strip[(size_t)(y * 12 + k / 6) * SIDE + x * 6 + k % 6];
                if (p.alpha) t->pixels[at * PIXELS + k] = p;
            }
        }
    if (image.colors > t->most_colors) t->most_colors = image.colors;
    ++t->images;
    t->painted += columns * rows;
    t->x = t->y = LOST;
}

static uint32_t scalar_at(Terminal *t, const char *s, size_t count, size_t *at)
{
    uint32_t c;
    if (argand_utf8_decode((ArgandByteView){s, count}, at, &c) != ARGAND_RESULT_OK) REFUSE("text that is not UTF-8");
    return c;
}

static uint32_t mark_number(Terminal *t, uint32_t mark)
{
    for (uint32_t i = 0; i < PLACEHOLDER_MARKS; ++i) if (counting_marks[i] == mark) return i;
    REFUSE("a mark that counts nothing");
}

static void print(Terminal *t, const char *s, size_t count)
{
    if (t->x >= t->columns || t->y >= t->rows || count >= sizeof t->cells->text) REFUSE("text outside the screen");
    memset(&t->pixels[((size_t)t->y * t->columns + t->x) * PIXELS], 0, PIXELS * sizeof *t->pixels);
    Shown *cell = &t->cells[(size_t)t->y * t->columns + t->x++];
    *cell = (Shown){.bytes = (uint8_t)count, .ink = t->ink, .paper = t->paper};
    memcpy(cell->text, s, count);
    size_t at = 0;
    if (scalar_at(t, s, count, &at) != 0x10eeee) return;
    if (at == count) REFUSE("a placeholder without marks");
    cell->row = mark_number(t, scalar_at(t, s, count, &at));
    if (at == count) REFUSE("a placeholder without a column");
    cell->column = mark_number(t, scalar_at(t, s, count, &at));
    if (at != count || t->ink == UNSET || t->ink >> 24) REFUSE("a placeholder without a number");
    cell->image = t->ink;
}

static void colors(Terminal *t, const uint32_t *p, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        uint32_t *which = p[i] == 38 ? &t->ink : &t->paper;
        if (!p[i]) t->ink = t->paper = UNSET;
        else if ((p[i] == 38 || p[i] == 48) && i + 2 < n && p[i + 1] == 5) *which = UINT32_C(1) << 24 | p[i + 2], i += 2;
        else if ((p[i] == 38 || p[i] == 48) && i + 4 < n && p[i + 1] == 2) *which = p[i + 2] << 16 | p[i + 3] << 8 | p[i + 4], i += 4;
        else if ((p[i] >= 30 && p[i] <= 37) || (p[i] >= 90 && p[i] <= 97)) t->ink = UINT32_C(1) << 24 | (p[i] < 90 ? p[i] - 30 : p[i] - 82);
        else if ((p[i] >= 40 && p[i] <= 47) || (p[i] >= 100 && p[i] <= 107)) t->paper = UINT32_C(1) << 24 | (p[i] < 100 ? p[i] - 40 : p[i] - 92);
        else REFUSE("a color");
    }
}

static void terminal_read(Terminal *t, const char *s, size_t count)
{
    for (size_t i = 0; i < count;) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '\r' || c == '\n') {
            if (t->x >= LOST) REFUSE("a move from where nobody knows");
            if (c == '\r') t->x = 0;
            else if (++t->y >= t->rows) REFUSE("a line feed at the bottom");
            ++i;
        } else if (c != 0x1b) {
            /* A letter and the marks that belong to it. */
            size_t end = i;
            if (c < 0x20) REFUSE("a control character");
            const uint32_t first = scalar_at(t, s, count, &end);
            for (unsigned k = 0; first == 0x10eeee && k < 2 && end < count; ++k) (void)scalar_at(t, s, count, &end);
            print(t, s + i, end - i);
            i = end;
        } else if (i + 1 < count && s[i + 1] == '[') {
            uint32_t p[32] = {0};
            unsigned n = 0;
            const bool own = i + 2 < count && s[i + 2] == '?';
            for (i += own ? 3 : 2; i < count && (s[i] == ';' || (s[i] >= '0' && s[i] <= '9')); ++i) {
                if (s[i] == ';') ++n;
                else p[n] = p[n] * 10 + (uint32_t)(s[i] - '0');
                if (n == 31) REFUSE("too many numbers");
            }
            if (i >= count) REFUSE("a sequence cut off");
            const char final = s[i++];
            if (own && p[0] == 2026 && (final == 'h' || final == 'l')) {
                if (t->bracket == (final == 'h')) REFUSE("a bracket in a bracket");
                t->bracket = final == 'h';
                t->brackets += t->bracket;
            } else if (final == 'm') colors(t, p, n + 1);
            else if (final == 'H') t->y = p[0] ? p[0] - 1 : 0, t->x = p[1] ? p[1] - 1 : 0;
            else if (final == 'C' && t->x < LOST) t->x += p[0] ? p[0] : 1;
            else REFUSE("a sequence");
        } else if (i + 1 < count && s[i + 1] == '\\') {
            i += 2;            /* The end of a string that was cut off before. */
        } else if (i + 1 < count && s[i + 1] == ']') {
            const size_t start = i + 2;
            size_t end = start;
            while (end + 1 < count && !(s[end] == '\x1b' && s[end + 1] == '\\')) ++end;
            if (end + 1 >= count || t->wrapped) REFUSE("a string cut off, or in tmux");
            inline_image(t, s + start, end - start);
            i = end + 2;
        } else if (i + 1 < count && (s[i + 1] == '_' || s[i + 1] == 'P')) {
            const bool tmux = s[i + 1] == 'P' && t->wrapped;
            size_t start = i + 2, end = start;
            while (end + 1 < count && !(s[end] == '\x1b' && s[end + 1] == '\\')) end += tmux && s[end] == '\x1b' ? 2 : 1;
            if (end + 1 >= count) REFUSE("a string cut off");
            if (tmux) {
                static char inner[8192];
                size_t bytes = 0;
                if (!t->wrapped || end - start < 5 || memcmp(s + start, "tmux;", 5) || end - start > sizeof inner) REFUSE("a string for tmux");
                for (size_t k = start + 5; k < end; ++k) {
                    if (s[k] == '\x1b' && s[++k] != '\x1b') REFUSE("an escape that is not said twice");
                    inner[bytes++] = s[k];
                }
                t->wrapped = false;
                terminal_read(t, inner, bytes);
                t->wrapped = true;
            } else if (s[i + 1] == 'P') paint_sixels(t, s + start, end - start);
            else {
                if (t->wrapped || s[start] != 'G') REFUSE("a string that is no graphics command");
                graphics(t, s + start + 1, end - start - 1);
            }
            i = end + 2;
        } else REFUSE("an escape");
    }
}
