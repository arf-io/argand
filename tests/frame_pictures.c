/* The table of the pictures a frame shows: numbers, what is let go of, and what happens when no number is left. */
#include "frame_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "frame pictures line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static bool failing;
static int left = -1;       /* So many more blocks, then none; negative: as many as are asked for. */
static size_t held;
static void *take(void *context, size_t size, size_t alignment)
{
    (void)context;
    (void)alignment;
    if (failing || !left) return NULL;
    if (left > 0) --left;
    held += size;
    void *block = malloc(size);
    if (block) memset(block, 0xa5, size);       /* What a block held before is seen where nobody writes. */
    return block;
}
static void give(void *context, void *memory, size_t size, size_t alignment)
{
    (void)context;
    (void)alignment;
    if (memory) held -= size;
    free(memory);
}

/* Each byte of a cell's glyph and colors is under its seal. */
static void check_seal(ArgandPicture *picture)
{
    ArgandFrame *frame;
    OK(argand_frame_create(NULL, (ArgandCellSize){1, 1}, &frame));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){0, 0}, (ArgandByteView){"\xe2\x96\x80", 3}, 1,
                              (ArgandCellStyle){.foreground = {1, 2, 3, 255}, .background = {4, 5, 6, 255}}, 1));
    uint16_t number;
    OK(argand_pictures_number(frame->pictures, &(FramePicture){.picture = picture}, &number));
    argand_frame_mark_picture(frame, 0, &(PicturePart){.picture = number, .column = 0, .row = 0, .seen_through = true}, (ArgandRgba){0});
    FrameCell *cell = &frame->cells[0];
    CHECK(argand_frame_picture_of(frame, cell));
    unsigned char *const parts[] = {(unsigned char *)&cell->foreground, (unsigned char *)&cell->background.color, (unsigned char *)cell->glyph.small};
    for (int i = 0; i < 3; ++i)
        for (int byte = 0; byte < 4; ++byte)
            for (unsigned change = 1; change < 256; ++change) {
                parts[i][byte] ^= (unsigned char)change;
                CHECK(!argand_frame_picture_of(frame, cell));
                parts[i][byte] ^= (unsigned char)change;
            }
    CHECK(argand_frame_picture_of(frame, cell));
    argand_frame_destroy(frame);
}

static size_t picture_cells(const ArgandFrame *frame)
{
    size_t shown = 0;
    for (size_t i = 0; i < (size_t)frame->size.columns * frame->size.rows; ++i) shown += argand_frame_picture_of(frame, &frame->cells[i]) != NULL;
    return shown;
}

static bool text_is(ArgandByteView text, const char *expected) { return text.count == strlen(expected) && !memcmp(text.data, expected, text.count); }

/* A copy has everything the frame has, and lives on without it. */
static void check_copy(ArgandPicture *picture)
{
    const ArgandAllocator allocator = {.allocate = take, .release = give};
    const char *const family = "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7";
    const ArgandCellStyle style = {.foreground = {1, 2, 3, 255}, .background = {4, 5, 6, 128}};
    const uint32_t holders = argand_picture_info(picture).holders;
    ArgandFrame *frame, *copy = NULL;
    OK(argand_frame_create(NULL, (ArgandCellSize){6, 2}, &frame));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){1, 0}, (ArgandByteView){family, strlen(family)}, 2, style, 7));
    OK(argand_frame_link(frame, (ArgandByteView){"https://example.org/one", 23}));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){4, 0}, (ArgandByteView){"a", 1}, 1, style, 8));
    OK(argand_frame_link(frame, (ArgandByteView){"https://example.org/two", 23}));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){5, 0}, (ArgandByteView){"b", 1}, 1, style, 8));
    OK(argand_frame_link(frame, (ArgandByteView){0}));
    for (int32_t x = 0; x < 3; ++x) OK(argand_frame_set_glyph(frame, (ArgandCellPoint){x, 1}, (ArgandByteView){"\xe2\x96\x80", 3}, 1, style, 9));
    uint16_t number;
    OK(argand_pictures_number(frame->pictures, &(FramePicture){.picture = picture, .frame = 1}, &number));
    OK(argand_pictures_number(frame->pictures, &(FramePicture){.picture = picture, .frame = 2}, &number));
    argand_frame_mark_picture(frame, 6, &(PicturePart){.picture = number, .column = 3, .row = 4, .seen_through = true}, (ArgandRgba){9, 8, 7, 255});
    argand_frame_mark_picture(frame, 7, &(PicturePart){.picture = number, .column = 4, .row = 4, .seen_through = true}, (ArgandRgba){9, 8, 7, 255});
    argand_frame_mark_picture(frame, 8, &(PicturePart){.picture = number, .column = 5, .row = 4, .seen_through = true}, (ArgandRgba){9, 8, 7, 255});
    frame->cells[8].foreground.red = 200;       /* Written over: a part of the picture no more. */
    CHECK(picture_cells(frame) == 2);

    /* Without room for every block of it there is none, and nothing is kept. */
    int blocks = 0;
    for (;; ++blocks) {
        left = blocks;
        const ArgandResult result = argand_frame_copy(&allocator, frame, &copy);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && !copy && !held && blocks < 50);
    }
    left = -1;
    CHECK(blocks > 3);
    argand_frame_destroy(frame);
    CHECK(argand_frame_size(copy).columns == 6 && argand_frame_size(copy).rows == 2 && picture_cells(copy) == 2);
    CHECK(argand_picture_info(picture).holders == holders + 1);
    ArgandCellView cell;
    OK(argand_frame_cell(copy, (ArgandCellPoint){2, 0}, &cell));
    CHECK(text_is(cell.glyph, family) && cell.lead.x == 1 && cell.glyph_columns == 2 && cell.owner == 7 && !cell.link.count);
    CHECK(!memcmp(&cell.style, &style, sizeof style));
    OK(argand_frame_cell(copy, (ArgandCellPoint){4, 0}, &cell));
    CHECK(text_is(cell.glyph, "a") && text_is(cell.link, "https://example.org/one"));
    OK(argand_frame_cell(copy, (ArgandCellPoint){5, 0}, &cell));
    CHECK(text_is(cell.link, "https://example.org/two") && cell.owner == 8);
    const FramePicture *shown = argand_frame_picture_of(copy, &copy->cells[7]);
    CHECK(shown && shown->picture == picture && shown->frame == 2 && copy->cells[7].tile_column == 4 && copy->cells[7].tile_row == 4 && copy->cells[7].ground.red == 9);
    CHECK(!argand_frame_picture_of(copy, &copy->cells[8]) && copy->cells[8].foreground.red == 200);
    argand_frame_destroy(copy);
    CHECK(!held && argand_picture_info(picture).holders == holders);

    OK(argand_frame_create(NULL, (ArgandCellSize){0, 0}, &frame));
    OK(argand_frame_copy(NULL, frame, &copy));
    CHECK(argand_frame_copy(NULL, frame, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_frame_copy(NULL, NULL, &copy) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(copy);
    argand_frame_destroy(frame);
}

/* A frame's stage has each of its cells and its own long glyphs. Where memory ends on the way, at whichever block, nothing
 * is kept and the frame has all it had. */
static void check_stage(void)
{
    static const char *const glyphs[6] = {"a", "e\xcc\x81\xcc\x82\xcc\x83\xcc\x84\xcc\x85", "", "o\xcc\x81\xcc\x82\xcc\x83\xcc\x84", "u\xcc\x81",
                                          "i\xcc\x81\xcc\x82\xcc\x83\xcc\x84\xcc\x85\xcc\x86"};
    const ArgandAllocator allocator = {.allocate = take, .release = give};
    ArgandFrame *frame, stage;
    OK(argand_frame_create(&allocator, (ArgandCellSize){3, 2}, &frame));
    for (int i = 0; i < 6; ++i)
        if (glyphs[i][0]) OK(argand_frame_set_glyph(frame, (ArgandCellPoint){i % 3, i / 3}, (ArgandByteView){glyphs[i], strlen(glyphs[i])}, 1,
                                                    (ArgandCellStyle){.foreground = {(uint8_t)i, 2, 3, 255}}, 7));
    const size_t before = held;
    for (int blocks = 0; blocks <= 4; ++blocks) {
        left = blocks;
        const ArgandResult result = argand_frame_stage(frame, &stage);
        left = -1;
        CHECK(result == (blocks < 4 ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK) && (held == before) == (blocks < 4));
        for (int i = 0; i < 6; ++i) {
            const FrameCell *cell = &frame->cells[i];
            const size_t bytes = strlen(glyphs[i]);
            CHECK(cell->bytes == bytes && (!bytes || !memcmp(argand_frame_glyph_data(cell), glyphs[i], bytes)));
            if (blocks < 4) continue;
            const FrameCell *copy = &stage.cells[i];
            CHECK(copy->bytes == bytes && (!bytes || !memcmp(argand_frame_glyph_data(copy), glyphs[i], bytes)) && copy->columns == cell->columns &&
                  !memcmp(&copy->foreground, &cell->foreground, sizeof copy->foreground) && copy->glyph_owner == cell->glyph_owner &&
                  !copy->picture && !copy->continuation && !copy->link);
            CHECK(bytes <= 8 || copy->glyph.heap != cell->glyph.heap);
        }
    }
    argand_frame_discard(&stage);
    CHECK(held == before);
    argand_frame_destroy(frame);
    OK(argand_frame_create(&allocator, (ArgandCellSize){0, 2}, &frame));
    OK(argand_frame_stage(frame, &stage));
    CHECK(!stage.cells);
    argand_frame_discard(&stage);
    argand_frame_destroy(frame);
    CHECK(!held);
}

int main(void)
{
    check_stage();
    const ArgandRgba pixel = {1, 2, 3, 255};
    ArgandPicture *picture;
    OK(argand_picture_from_pixels(&(ArgandImageView){&pixel, {1, 1}, 1, 1}, NULL, &picture));
    check_seal(picture);
    check_copy(picture);
    const ArgandAllocator allocator = {.allocate = take, .release = give};
    ArgandPictureTable table;
    argand_pictures_init(&table, &allocator);
    FramePicture shown = {.picture = picture};
    uint16_t number, again;
    failing = true;
    CHECK(argand_pictures_number(&table, &shown, &number) == ARGAND_RESULT_ALLOCATION_FAILED && !table.count && argand_picture_info(picture).holders == 1);
    failing = false;

    /* The same picture has the same number, another way of showing it another. */
    for (uint32_t i = 0; i < 20; ++i) {
        shown.frame = i;
        OK(argand_pictures_number(&table, &shown, &number));
        OK(argand_pictures_number(&table, &shown, &again));
        CHECK(number == i + 1 && again == number && argand_pictures_find(&table, number)->frame == i);
    }
    CHECK(argand_picture_info(picture).holders == 21 && !argand_pictures_find(&table, 0) && !argand_pictures_find(&table, 21));
    FramePicture other = shown;
    other.look.nearest = true;
    OK(argand_pictures_number(&table, &other, &again));
    CHECK(again == 21);
    other = shown;
    other.cell.columns = 9;
    OK(argand_pictures_number(&table, &other, &again));
    CHECK(again == 22);

    /* What no cell has is let go of, and its number is given out again. */
    argand_pictures_keep(&table, 3);
    argand_pictures_keep(&table, 7);
    argand_pictures_keep(&table, 500);
    argand_pictures_sweep(&table);
    CHECK(argand_picture_info(picture).holders == 3 && table.count == 7 && table.used == 2 && argand_pictures_find(&table, 3) && !argand_pictures_find(&table, 4));
    shown.frame = 2;
    OK(argand_pictures_number(&table, &shown, &number));
    CHECK(number == 3);
    shown.frame = 77;
    OK(argand_pictures_number(&table, &shown, &number));
    CHECK(number && number < 7 && number != 3 && table.count == 7);

    /* One that lives long at the end does not make the table look less and less often. */
    for (uint32_t i = 0; i < 3000; ++i) {
        if (table.used >= table.sweep_at) {
            argand_pictures_keep(&table, number);
            argand_pictures_sweep(&table);
        }
        shown.frame = 100 + i;
        OK(argand_pictures_number(&table, &shown, &number));
        CHECK(number && table.used <= 16 && argand_picture_info(picture).holders == table.used + 1);
    }

    /* With every number in use it is no picture, and nothing fails. */
    while (table.capacity < UINT16_MAX) {
        while (table.count < table.capacity) {
            table.entries[table.count] = (FramePicture){.picture = argand_picture_retain(picture), .frame = 1000 + table.count};
            ++table.count;
        }
        for (uint32_t i = 0; i < table.count; ++i)
            if (!table.entries[i].picture) table.entries[i] = (FramePicture){.picture = argand_picture_retain(picture), .frame = 1000 + i};
        shown.frame = 500000 + table.capacity;
        OK(argand_pictures_number(&table, &shown, &number));
        CHECK(number);
    }
    for (; table.count < UINT16_MAX; ++table.count) table.entries[table.count] = (FramePicture){.picture = argand_picture_retain(picture), .frame = 1000 + table.count};
    shown.frame = 400000;
    OK(argand_pictures_number(&table, &shown, &number));
    CHECK(!number && table.count == UINT16_MAX);
    argand_pictures_release(&table);
    CHECK(argand_picture_info(picture).holders == 1 && !table.count);
    argand_picture_release(picture);
    return 0;
}
