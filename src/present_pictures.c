/* Pictures on their way to a terminal that shows pixels: which it needs, which it has, and the next piece of the one it
 * is getting. The cells that show them are written by the presenter (present_diff.c). */
#include "present_pictures.h"

#include "allocator.h"
#include "picture_internal.h"

#include <argand/text.h>

#include <string.h>

enum {
    STOCK_STEP = 1 << 16, STOCK_BYTES = 128 << 20, STOCK_ID = 0x617267,
    STOCK_PIXELS = 1 << 22, MOST_SIDE = 8192,      /* A larger picture is drawn smaller, and the terminal enlarges it. */
    STRIP = 1 << 13,                               /* Pixels drawn at a time. */
    PIECE = 3072,                                  /* Bytes of the file in one command: 4,096 characters. */
    HEAD = 96,                                     /* The rest of a command, at most. */
    LEAST_ID = 256                                 /* Below it, a number could be taken for one of the 256 colors. */
};
#define NOBODY UINT32_MAX

ARGAND_DECLARE_ALIGNMENT(SentPicture);
ARGAND_DECLARE_ALIGNMENT(SenderNumber);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);

/* ---- what a cell says ---- */

/* The marks that count rows and columns: combining characters above the letter, as the protocol lists them. */
static const struct { uint32_t first; uint8_t count; } marks[] = {
    {0x0305, 1}, {0x030d, 2}, {0x0310, 1}, {0x0312, 1}, {0x033d, 3}, {0x0346, 1}, {0x034a, 3}, {0x0350, 3}, {0x0357, 1}, {0x035b, 1},
    {0x0363, 13}, {0x0483, 5}, {0x0592, 4}, {0x0597, 3}, {0x059c, 6}, {0x05a8, 2}, {0x05ab, 2}, {0x05af, 1}, {0x05c4, 1}, {0x0610, 8},
    {0x0657, 5}, {0x065d, 2}, {0x06d6, 7}, {0x06df, 4}, {0x06e4, 1}, {0x06e7, 2}, {0x06eb, 2}, {0x0730, 1}, {0x0732, 2}, {0x0735, 2},
    {0x073a, 1}, {0x073d, 1}, {0x073f, 3}, {0x0743, 1}, {0x0745, 1}, {0x0747, 1}, {0x0749, 2}, {0x07eb, 7}, {0x07f3, 1}, {0x0816, 4},
    {0x081b, 9}, {0x0825, 3}, {0x0829, 5}, {0x0951, 1}, {0x0953, 2}, {0x0f82, 2}, {0x0f86, 2}, {0x135d, 3}, {0x17dd, 1}, {0x193a, 1},
    {0x1a17, 1}, {0x1a75, 8}, {0x1b6b, 1}, {0x1b6d, 7}, {0x1cd0, 3}, {0x1cda, 2}, {0x1ce0, 1}, {0x1dc0, 2}, {0x1dc3, 7}, {0x1dcb, 2},
    {0x1dd1, 22}, {0x1dfe, 1}, {0x20d0, 2}, {0x20d4, 4}, {0x20db, 2}, {0x20e1, 1}, {0x20e7, 1}, {0x20e9, 1}, {0x20f0, 1}, {0x2cef, 3},
    {0x2de0, 32}, {0xa66f, 1}, {0xa67c, 2}, {0xa6f0, 2}, {0xa8e0, 18}, {0xaab0, 1}, {0xaab2, 2}, {0xaab7, 2}, {0xaabe, 2}, {0xaac1, 1},
    {0xfe20, 7}, {0x10a0f, 1}, {0x10a38, 1}, {0x1d185, 5}, {0x1d1aa, 4}, {0x1d242, 3},
};

static size_t put_scalar(uint32_t c, char *out)
{
    const unsigned bytes = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    static const uint8_t lead[] = {0, 0, 0xc0, 0xe0, 0xf0};
    for (unsigned i = bytes; i-- > 1; c >>= 6) out[i] = (char)(uint8_t)(0x80 | (c & 0x3f));
    out[0] = (char)(uint8_t)(lead[bytes] | c);
    return bytes;
}

static size_t put_mark(uint32_t number, char *out)
{
    size_t i = 0;
    while (number >= marks[i].count) number -= marks[i++].count;
    return put_scalar(marks[i].first + number, out);
}

size_t argand_placeholder(uint32_t column, uint32_t row, char *out)
{
    size_t bytes = put_scalar(0x10eeee, out);
    bytes += put_mark(row, out + bytes);
    return bytes + put_mark(column, out + bytes);
}

/* ---- commands ---- */

/* The same command for the terminal around tmux: in a string of its own, with each escape said twice. */
static size_t wrap(const char *command, size_t count, char *out)
{
    size_t at = 7;
    memcpy(out, "\x1bPtmux;", 7);
    for (size_t i = 0; i < count; ++i) {
        if (command[i] == '\x1b') out[at++] = '\x1b';
        out[at++] = command[i];
    }
    memcpy(out + at, ARGAND_ANSI_STRING_END, 2);
    return at + 2;
}

char *argand_put_text(char *at, const char *text)
{
    const size_t count = strlen(text);
    memcpy(at, text, count);
    return at + count;
}

char *argand_put_key(char *at, const char *key, uint32_t value)
{
    return argand_ansi_put_decimal(argand_put_text(at, key), value);
}

/* `bytes` in 64 characters, three of them in four. */
char *argand_put_base64(char *at, const char *bytes, size_t count)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char *in = (const unsigned char *)bytes;
    for (; count; in += count < 3 ? count : 3, count -= count < 3 ? count : 3) {
        const uint32_t three = (uint32_t)in[0] << 16 | (count > 1 ? (uint32_t)in[1] << 8 : 0) | (count > 2 ? in[2] : 0u);
        *at++ = digits[three >> 18];
        *at++ = digits[three >> 12 & 63];
        *at++ = count > 1 ? digits[three >> 6 & 63] : '=';
        *at++ = count > 2 ? digits[three & 63] : '=';
    }
    return at;
}

static ArgandResult send(const ArgandPictureSender *s, const char *command, size_t count, ArgandAnsiBuffer *out)
{
    if (!s->how.tmux) return argand_ansi_buffer_append(out, (ArgandByteView){command, count});
    char *at = argand_ansi_buffer_reserve(out, count + 16);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    out->count += wrap(command, count, at);
    return ARGAND_RESULT_OK;
}

static ArgandResult take_back(const ArgandPictureSender *s, uint32_t id, ArgandAnsiBuffer *out)
{
    char command[HEAD], *at = argand_put_key(command, "\x1b_Ga=d,d=I,q=2,i=", id);
    at = argand_put_text(at, ARGAND_ANSI_STRING_END);
    return send(s, command, (size_t)(at - command), out);
}

/* The next piece of the file, and whether there is more after it. */
static ArgandResult send_piece(ArgandPictureSender *s, const SentPicture *entry, const char *bytes, size_t count, bool more, ArgandAnsiBuffer *out)
{
    char command[HEAD + (PIECE + 2) / 3 * 4], *at = command;
    if (!s->begun) {
        at = argand_put_key(at, "\x1b_Ga=T,U=1,f=100,q=2,i=", entry->id);
        at = argand_put_key(at, ",c=", entry->box.columns);
        at = argand_put_key(at, ",r=", entry->box.rows);
        at = argand_put_key(at, ",m=", more);
    } else at = argand_put_key(at, "\x1b_Gq=2,m=", more);
    *at++ = ';';
    at = argand_put_text(argand_put_base64(at, bytes, count), ARGAND_ANSI_STRING_END);
    s->begun = true;
    return send(s, command, (size_t)(at - command), out);
}

/* ---- entries ---- */

bool argand_same_place(const SentPicture *a, const SentPicture *b)
{
    return a->picture == b->picture && a->box.columns == b->box.columns && a->box.rows == b->box.rows && a->cell.columns == b->cell.columns &&
           a->cell.rows == b->cell.rows && argand_picture_look_equal(&a->look, &b->look);
}

static ArgandResult find_or_add(ArgandPictureSender *s, const SentPicture *wanted, uint32_t *out)
{
    size_t vacant = s->count;
    for (size_t i = 0; i < s->count; ++i) {
        if (!s->entries[i].picture) vacant = i;
        else if (s->entries[i].frame == wanted->frame && argand_same_place(&s->entries[i], wanted)) {
            *out = (uint32_t)i;
            return ARGAND_RESULT_OK;
        }
    }
    if (vacant == s->capacity) {
        const size_t capacity = s->capacity ? s->capacity * 2 : 8;
        SentPicture *entries = argand_allocate(&s->allocator, capacity * sizeof *entries, ARGAND_ALIGNMENT(SentPicture));
        if (!entries) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (s->count) memcpy(entries, s->entries, s->count * sizeof *entries);
        argand_release(&s->allocator, s->entries, s->capacity * sizeof *entries, ARGAND_ALIGNMENT(SentPicture));
        s->entries = entries;
        s->capacity = capacity;
    }
    s->entries[vacant] = *wanted;
    if (vacant == s->count) ++s->count;
    *out = (uint32_t)vacant;
    return ARGAND_RESULT_OK;
}

/* The rows of a strip. */
static size_t strip_rows(uint32_t width) { return width && width < STRIP ? STRIP / width : 1; }

static void end_upload(ArgandPictureSender *s)
{
    argand_png_close(s->writer);
    argand_picture_release(s->picture);
    argand_release(&s->allocator, s->copy, (size_t)s->pixels.size.columns * s->pixels.size.rows * sizeof(ArgandRgba), ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&s->allocator, s->strip, strip_rows(s->size.columns) * s->size.columns * sizeof(ArgandRgba), ARGAND_ALIGNMENT(ArgandRgba));
    argand_ansi_buffer_release(&s->file);
    s->writer = NULL;
    s->picture = NULL;
    s->copy = s->strip = NULL;
    s->current = 0;
    s->row = 0;
    s->begun = false;
}

static ArgandResult remove_entry(ArgandPictureSender *s, size_t index, ArgandAnsiBuffer *out)
{
    SentPicture *entry = &s->entries[index];
    const bool there = entry->state == PICTURE_SENT || (entry->state == PICTURE_SENDING && s->begun);
    const uint32_t id = entry->id;
    if (entry->state == PICTURE_SENT) s->held -= entry->bytes;
    if (entry->state == PICTURE_SENDING) end_upload(s);
    *entry = (SentPicture){0};
    while (s->count && !s->entries[s->count - 1].picture) --s->count;
    return there ? take_back(s, id, out) : ARGAND_RESULT_OK;
}

ArgandResult argand_sender_drop(ArgandPictureSender *s, ArgandAnsiBuffer *out)
{
    ArgandResult result = s->open ? argand_ansi_buffer_append(out, (ArgandByteView){ARGAND_ANSI_STRING_END, 2}) : ARGAND_RESULT_OK;
    for (size_t i = s->count; i-- > 0 && result == ARGAND_RESULT_OK;) {
        if (i >= s->count || !s->entries[i].picture) continue;
        if (s->entries[i].state == PICTURE_SENT) s->changed = true;
        result = remove_entry(s, i, out);
    }
    if (result == ARGAND_RESULT_OK) s->lost = s->open = false;
    s->number_count = 0;
    s->waiting = false;
    return result;
}

void argand_sender_init(ArgandPictureSender *s, const ArgandAllocator *allocator)
{
    *s = (ArgandPictureSender){.allocator = *allocator, .file.allocator = *allocator};
}

void argand_sender_release(ArgandPictureSender *s)
{
    end_upload(s);
    argand_release(&s->allocator, s->entries, s->capacity * sizeof *s->entries, ARGAND_ALIGNMENT(SentPicture));
    argand_release(&s->allocator, s->numbers, s->number_capacity * sizeof *s->numbers, ARGAND_ALIGNMENT(SenderNumber));
    const ArgandAllocator allocator = s->allocator;
    argand_sender_init(s, &allocator);
}

const SentPicture *argand_sender_shown(const ArgandPictureSender *s, uint16_t number)
{
    if (!number || number > s->number_count) return NULL;
    const SenderNumber n = s->numbers[number - 1];
    if (!n.wanted || n.wanted == NOBODY) return NULL;
    const SentPicture *entry = &s->entries[n.wanted - 1];
    return entry->state == PICTURE_SENT ? entry : n.stands ? &s->entries[n.stands - 1] : NULL;
}

/* ---- what the frame wants ---- */

static ArgandResult look_at(ArgandPictureSender *s, const ArgandFrame *frame)
{
    const ArgandPictureTable *table = frame->pictures;
    s->number_count = 0;
    if (!table || !table->used) return ARGAND_RESULT_OK;
    if (table->count > s->number_capacity) {
        SenderNumber *numbers = argand_allocate(&s->allocator, table->capacity * sizeof *numbers, ARGAND_ALIGNMENT(SenderNumber));
        if (!numbers) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_release(&s->allocator, s->numbers, s->number_capacity * sizeof *numbers, ARGAND_ALIGNMENT(SenderNumber));
        s->numbers = numbers;
        s->number_capacity = table->capacity;
    }
    s->number_count = table->count;
    memset(s->numbers, 0, s->number_count * sizeof *s->numbers);
    const size_t cells = (size_t)frame->size.columns * frame->size.rows;
    for (size_t i = 0; i < cells; ++i) {
        const FrameCell *cell = &frame->cells[i];
        if (!cell->picture || cell->picture > s->number_count || s->numbers[cell->picture - 1].wanted) continue;
        const FramePicture *shown = argand_frame_picture_of(frame, cell);
        if (!shown) continue;
        SenderNumber *number = &s->numbers[cell->picture - 1];
        if (shown->box.columns > PLACEHOLDER_CELLS || shown->box.rows > PLACEHOLDER_CELLS) {
            number->wanted = NOBODY;
            continue;
        }
        const SentPicture wanted = {.picture = argand_picture_info(shown->picture).id, .look = shown->look, .box = shown->box, .cell = shown->cell, .frame = shown->frame};
        uint32_t entry;
        const ArgandResult result = find_or_add(s, &wanted, &entry);
        if (result != ARGAND_RESULT_OK) return result;
        s->entries[entry].used = s->presents;
        number->wanted = entry + 1;
    }
    /* Until a frame of a moving picture is there, the one that arrived last stays. */
    for (size_t n = 0; n < s->number_count; ++n) {
        const uint32_t wanted = s->numbers[n].wanted;
        if (!wanted || wanted == NOBODY || s->entries[wanted - 1].state == PICTURE_SENT) continue;
        uint64_t latest = 0;
        for (size_t i = 0; i < s->count; ++i) {
            const SentPicture *entry = &s->entries[i];
            if (entry->state != PICTURE_SENT || entry->sent <= latest || !argand_same_place(entry, &s->entries[wanted - 1])) continue;
            latest = entry->sent;
            s->numbers[n].stands = (uint32_t)i + 1;
        }
        if (latest) s->entries[s->numbers[n].stands - 1].used = s->presents;
    }
    return ARGAND_RESULT_OK;
}

/* What nobody looks at any more: pictures that were waiting, and the one on its way unless another frame of it is shown,
 * for which it can stand in. */
static ArgandResult let_go(ArgandPictureSender *s, ArgandAnsiBuffer *out)
{
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = s->count; i-- > 0 && result == ARGAND_RESULT_OK;) {
        if (i >= s->count) continue;
        const SentPicture *entry = &s->entries[i];
        if (!entry->picture || entry->state == PICTURE_SENT || entry->used == s->presents) continue;
        bool stays = false;
        if (entry->state == PICTURE_SENDING)
            for (size_t k = 0; k < s->count && !stays; ++k) stays = s->entries[k].picture && s->entries[k].used == s->presents && argand_same_place(&s->entries[k], entry);
        if (!stays) result = remove_entry(s, i, out);
    }
    return result;
}

/* ---- the upload ---- */

/* The pixels of a picture in the terminal: those of its box, or fewer for a very large one. */
static ArgandCellSize raster_size(const ArgandPictureSender *s, const SentPicture *entry)
{
    const ArgandCellSize cell = s->how.cell.columns && s->how.cell.rows ? s->how.cell : entry->cell;
    const uint64_t width = (uint64_t)entry->box.columns * cell.columns, height = (uint64_t)entry->box.rows * cell.rows;
    for (uint64_t part = 1024; ; part -= part > 32 ? part / 32 : 1) {
        const uint64_t w = (width * part + 1023) / 1024, h = (height * part + 1023) / 1024;
        if (part == 1 || (w <= MOST_SIDE && h <= MOST_SIDE && w * h <= s->how.most_pixels)) return (ArgandCellSize){(uint32_t)w, (uint32_t)h};
    }
}

static uint64_t raster_bytes(ArgandCellSize size) { return (uint64_t)size.columns * size.rows * 4; }

/* The first picture of the frame that waits and for which there is room, once what is not shown makes some. */
static const FramePicture *next_wanted(const ArgandPictureSender *s, const ArgandFrame *frame, size_t *index)
{
    uint64_t needed = 0;
    for (size_t i = 0; i < s->count; ++i)
        if (s->entries[i].state == PICTURE_SENT && s->entries[i].used == s->presents) needed += s->entries[i].bytes;
    for (size_t n = 0; n < s->number_count; ++n) {
        const uint32_t wanted = s->numbers[n].wanted;
        if (!wanted || wanted == NOBODY || s->entries[wanted - 1].state != PICTURE_WANTED ||
            needed + raster_bytes(raster_size(s, &s->entries[wanted - 1])) > s->how.terminal_bytes) continue;
        *index = wanted - 1;
        return argand_pictures_find(frame->pictures, (uint16_t)(n + 1));
    }
    return NULL;
}

static ArgandResult make_room(ArgandPictureSender *s, uint64_t bytes, ArgandAnsiBuffer *out)
{
    ArgandResult result = ARGAND_RESULT_OK;
    while (result == ARGAND_RESULT_OK && s->held + bytes > s->how.terminal_bytes) {
        size_t oldest = SIZE_MAX;
        for (size_t i = 0; i < s->count; ++i) {
            const SentPicture *entry = &s->entries[i];
            if (entry->state == PICTURE_SENT && entry->used != s->presents && (oldest == SIZE_MAX || entry->used < s->entries[oldest].used)) oldest = i;
        }
        if (oldest == SIZE_MAX) break;
        result = remove_entry(s, oldest, out);
    }
    return result;
}

static uint32_t new_id(ArgandPictureSender *s)
{
    for (;;) {
        s->last_id = s->last_id ? s->last_id + 1 : s->how.first_id;
        s->last_id &= 0xffffff;
        if (s->last_id < LEAST_ID) s->last_id = LEAST_ID;
        bool taken = false;
        for (size_t i = 0; i < s->count && !taken; ++i) taken = s->entries[i].picture && s->entries[i].id == s->last_id;
        if (!taken) return s->last_id;
    }
}

static ArgandResult begin(ArgandPictureSender *s, const FramePicture *shown, size_t index, ArgandAnsiBuffer *out)
{
    SentPicture *entry = &s->entries[index];
    const ArgandPictureInfo info = argand_picture_info(shown->picture);
    const ArgandCellSize size = raster_size(s, entry);
    ArgandResult result = make_room(s, raster_bytes(size), out);
    if (result == ARGAND_RESULT_OK) result = argand_picture_pixels(shown->picture, entry->frame, &s->pixels);
    if (result != ARGAND_RESULT_OK) return result;
    entry->state = PICTURE_SENDING;
    entry->id = new_id(s);
    entry->bytes = (uint32_t)raster_bytes(size);
    s->current = index + 1;
    s->size = size;
    if (info.frames < 2 || !entry->frame) {
        s->picture = argand_picture_retain(shown->picture);
    } else {
        const size_t line = s->pixels.size.columns, rows = s->pixels.size.rows;
        s->copy = argand_allocate(&s->allocator, line * rows * sizeof *s->copy, ARGAND_ALIGNMENT(ArgandRgba));
        if (!s->copy) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t y = 0; y < rows; ++y) memcpy(s->copy + y * line, s->pixels.pixels + y * s->pixels.stride, line * sizeof *s->copy);
        s->pixels = (ArgandImageView){s->copy, s->pixels.size, line, line * rows};
    }
    s->strip = argand_allocate(&s->allocator, strip_rows(size.columns) * size.columns * sizeof *s->strip, ARGAND_ALIGNMENT(ArgandRgba));
    if (!s->strip) return ARGAND_RESULT_ALLOCATION_FAILED;
    const bool alpha = info.transparent || entry->look.transparency > 0.0 || entry->look.fit == ARGAND_PICTURE_CONTAIN || entry->look.fit == ARGAND_PICTURE_NONE;
    return argand_png_open(&s->allocator, size.columns, size.rows, alpha, &s->writer);
}

/* Draw some rows, pack them, and send what fills a command. */
static ArgandResult upload(ArgandPictureSender *s, uint32_t *budget, ArgandAnsiBuffer *out)
{
    SentPicture *entry = &s->entries[s->current - 1];
    uint32_t rows = (uint32_t)strip_rows(s->size.columns);
    if (rows > *budget / s->size.columns) rows = *budget / s->size.columns;
    if (!rows) rows = 1;
    if (rows > s->size.rows - s->row) rows = s->size.rows - s->row;
    const ArgandPictureDraw draw = {.look = entry->look, .box = entry->box, .cell = entry->cell, .area = {{0, (int32_t)s->row}, {s->size.columns, rows}}};
    argand_picture_sample_pixels(&s->pixels, &draw, (double)s->size.columns / entry->box.columns, (double)s->size.rows / entry->box.rows, s->strip, s->size.columns);
    ArgandResult result = argand_png_rows(s->writer, s->strip, rows, &s->file);
    s->row += rows;
    *budget -= rows * s->size.columns < *budget ? rows * s->size.columns : *budget;
    const bool whole = s->row == s->size.rows;
    size_t at = 0;
    while (result == ARGAND_RESULT_OK && (s->file.count - at > PIECE || (whole && at < s->file.count))) {
        const size_t left = s->file.count - at, count = left > PIECE ? PIECE : left;
        result = send_piece(s, entry, s->file.data + at, count, left > count, out);
        at += count;
    }
    if (result != ARGAND_RESULT_OK) return result;
    if (at) memmove(s->file.data, s->file.data + at, s->file.count - at);
    s->file.count -= at;
    if (!whole) return ARGAND_RESULT_OK;
    entry->state = PICTURE_SENT;
    entry->sent = ++s->arrivals;
    s->held += entry->bytes;
    ++s->pictures;
    s->changed = true;
    end_upload(s);
    return ARGAND_RESULT_OK;
}

/* In the order of ArgandPictureWay. */
static const char *const way_names[] = {"characters", "ask", "kitty", "iterm", "sixel"};

const char *argand_picture_way_name(ArgandPictureWay way) { return (unsigned)way < sizeof way_names / sizeof *way_names ? way_names[way] : NULL; }

ArgandResult argand_picture_way_parse(const char *name, ArgandPictureWay *out)
{
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (unsigned i = 0; i < sizeof way_names / sizeof *way_names; ++i)
        if (!strcmp(name, way_names[i])) {
            *out = (ArgandPictureWay)i;
            return ARGAND_RESULT_OK;
        }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

ArgandTerminalPictures argand_pictures_settled(ArgandTerminalCapabilities capabilities)
{
    ArgandTerminalPictures how = capabilities.pictures;
    /* Between this program and a terminal, tmux moves what is drawn at the cursor to where it does not belong. */
    if (!how.colors) how.colors = 256;
    if (!how.image_pixels.columns) how.image_pixels = (ArgandCellSize){1000, 1000};
    const bool cells = how.cell.columns && how.cell.columns <= how.image_pixels.columns && how.cell.rows <= how.image_pixels.rows && (uint64_t)how.cell.columns * how.cell.rows <= IMAGE_PIXELS;
    const bool direct = !how.tmux && (how.way == ARGAND_PICTURES_ITERM || (how.way == ARGAND_PICTURES_SIXEL && cells));
    if ((how.way != ARGAND_PICTURES_KITTY && !direct) || capabilities.color == ARGAND_COLOR_MONO || !capabilities.interactive) how.way = ARGAND_PICTURES_CHARACTERS;
    if (!how.step_pixels) how.step_pixels = STOCK_STEP;
    if (!how.most_pixels) how.most_pixels = STOCK_PIXELS;
    if (!how.terminal_bytes) how.terminal_bytes = STOCK_BYTES;
    if (!how.first_id) how.first_id = STOCK_ID;
    return how;
}

ArgandResult argand_sender_step(ArgandPictureSender *s, ArgandTerminalPictures how, const ArgandFrame *frame, ArgandAnsiBuffer *out)
{
    if (how.way != ARGAND_PICTURES_KITTY) how.way = ARGAND_PICTURES_CHARACTERS;
    const size_t start = out->count;
    ArgandResult result = ARGAND_RESULT_OK;
    s->changed = s->waiting = false;
    if (s->lost || how.way != s->how.way || how.tmux != s->how.tmux || how.cell.columns != s->how.cell.columns || how.cell.rows != s->how.cell.rows ||
        how.most_pixels != s->how.most_pixels)
        result = argand_sender_drop(s, out);
    s->how = how;
    ++s->presents;
    if (how.way != ARGAND_PICTURES_CHARACTERS) {
        if (result == ARGAND_RESULT_OK) result = look_at(s, frame);
        if (result == ARGAND_RESULT_OK) result = let_go(s, out);
        const FramePicture *next = NULL;
        size_t index = 0;
        for (uint32_t budget = how.step_pixels; result == ARGAND_RESULT_OK;) {
            next = s->current ? NULL : next_wanted(s, frame, &index);
            if (!budget || (!s->current && !next)) break;
            result = next ? begin(s, next, index, out) : upload(s, &budget, out);
        }
        s->waiting = s->current || next;
    }
    s->bytes += out->count - start;
    return result;
}
