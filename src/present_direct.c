/* Pictures for a terminal that keeps none: which cells still want their pixels, and those pixels in rectangles. The text
 * around them is written by the presenter (present_diff.c). */
#include "present_direct.h"

#include "allocator.h"
#include "picture_internal.h"
#include "present_internal.h"

#include <argand/blend.h>

#include <string.h>

enum {
    HEAD = 128,                    /* What a rectangle takes besides its file, at most. */
    SQUARE = 4, SQUARES = 32,      /* A picture's colors are chosen from at most so many squares each way, of so many pixels. */
    KEPT_PRESENTS = 600            /* A place not seen for so long is given up. */
};

ARGAND_DECLARE_ALIGNMENT(DirectPixels);
ARGAND_DECLARE_ALIGNMENT(DirectPlace);
ARGAND_DECLARE_ALIGNMENT(DirectRect);
ARGAND_DECLARE_ALIGNMENT(uint32_t);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);

void argand_direct_init(DirectPainter *d, const ArgandAllocator *allocator)
{
    *d = (DirectPainter){.allocator = *allocator, .file.allocator = *allocator};
}

static void let_go(DirectPainter *d)
{
    argand_release(&d->allocator, d->copy, (size_t)d->held.size.columns * d->held.size.rows * sizeof *d->copy, ARGAND_ALIGNMENT(ArgandRgba));
    d->copy = NULL;
    d->held = (ArgandImageView){0};
    d->held_place = d->unfinished = 0;
}

static void release_cells(DirectPainter *d)
{
    argand_release(&d->allocator, d->cells, d->capacity * sizeof *d->cells, ARGAND_ALIGNMENT(DirectPixels));
    argand_release(&d->allocator, d->due, d->capacity * sizeof *d->due, ARGAND_ALIGNMENT(uint32_t));
    argand_release(&d->allocator, d->grounds, d->capacity * sizeof *d->grounds, ARGAND_ALIGNMENT(uint32_t));
    argand_release(&d->allocator, d->plan, d->capacity, 1);
    d->cells = NULL;
    d->due = d->grounds = NULL;
    d->plan = NULL;
    d->capacity = 0;
    d->known = d->any = false;
}

void argand_direct_release(DirectPainter *d)
{
    let_go(d);
    release_cells(d);
    argand_release(&d->allocator, d->places, d->place_capacity * sizeof *d->places, ARGAND_ALIGNMENT(DirectPlace));
    argand_release(&d->allocator, d->numbers, d->number_capacity * sizeof *d->numbers, ARGAND_ALIGNMENT(uint32_t));
    argand_release(&d->allocator, d->rects, d->rect_capacity * sizeof *d->rects, ARGAND_ALIGNMENT(DirectRect));
    argand_release(&d->allocator, d->strip, d->strip_capacity * sizeof *d->strip, ARGAND_ALIGNMENT(ArgandRgba));
    argand_ansi_buffer_release(&d->file);
    argand_sixel_close(d->sixel);
    const ArgandAllocator allocator = d->allocator;
    argand_direct_init(d, &allocator);
}

void argand_direct_forget(DirectPainter *d)
{
    let_go(d);
    d->changed = d->changed || d->any;
    d->known = d->any = d->waiting = false;
    d->colored_place = 0;
}

/* ---- what the frame wants ---- */

static ArgandResult fit_cells(DirectPainter *d, ArgandCellSize size)
{
    const size_t cells = (size_t)size.columns * size.rows;
    if (cells > d->capacity) {
        release_cells(d);
        if (cells > SIZE_MAX / sizeof *d->cells) return ARGAND_RESULT_OUT_OF_RANGE;
        d->cells = argand_allocate(&d->allocator, cells * sizeof *d->cells, ARGAND_ALIGNMENT(DirectPixels));
        d->due = argand_allocate(&d->allocator, cells * sizeof *d->due, ARGAND_ALIGNMENT(uint32_t));
        d->grounds = argand_allocate(&d->allocator, cells * sizeof *d->grounds, ARGAND_ALIGNMENT(uint32_t));
        d->plan = argand_allocate(&d->allocator, cells, 1);
        d->capacity = cells;
        if (!d->cells || !d->due || !d->grounds || !d->plan) {
            release_cells(d);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
    }
    if (!d->known || d->size.columns != size.columns || d->size.rows != size.rows) {
        if (cells) memset(d->cells, 0, cells * sizeof *d->cells);
        let_go(d);
    }
    d->size = size;
    d->known = true;
    return ARGAND_RESULT_OK;
}

/* The place of a picture shown like this, one that the frame does not have yet. A new one takes the room of one that was
 * not seen for long. */
static ArgandResult find_place(DirectPainter *d, const FramePicture *shown, size_t *out)
{
    const SentPicture what = {.picture = argand_picture_info(shown->picture).id, .look = shown->look, .box = shown->box, .cell = shown->cell, .frame = shown->frame, .used = d->presents};
    size_t vacant = d->place_count;
    for (size_t i = 0; i < d->place_count; ++i) {
        DirectPlace *place = &d->places[i];
        if (place->serial && place->what.used != d->presents && argand_same_place(&place->what, &what)) {
            place->what = what;
            *out = i;
            return ARGAND_RESULT_OK;
        }
        if (!place->serial || d->presents - place->what.used > KEPT_PRESENTS) vacant = i;
    }
    if (vacant == d->place_capacity) {
        const size_t capacity = d->place_capacity ? d->place_capacity * 2 : 8;
        DirectPlace *places = argand_allocate(&d->allocator, capacity * sizeof *places, ARGAND_ALIGNMENT(DirectPlace));
        if (!places) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (d->place_count) memcpy(places, d->places, d->place_count * sizeof *places);
        argand_release(&d->allocator, d->places, d->place_capacity * sizeof *places, ARGAND_ALIGNMENT(DirectPlace));
        d->places = places;
        d->place_capacity = capacity;
    }
    if (d->serials == UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    d->places[vacant] = (DirectPlace){.what = what, .serial = ++d->serials};
    if (vacant == d->place_count) ++d->place_count;
    *out = vacant;
    return ARGAND_RESULT_OK;
}

static ArgandResult fit_numbers(DirectPainter *d, const ArgandPictureTable *table)
{
    if (table->count > d->number_capacity) {
        uint32_t *numbers = argand_allocate(&d->allocator, table->capacity * sizeof *numbers, ARGAND_ALIGNMENT(uint32_t));
        if (!numbers) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_release(&d->allocator, d->numbers, d->number_capacity * sizeof *numbers, ARGAND_ALIGNMENT(uint32_t));
        d->numbers = numbers;
        d->number_capacity = table->capacity;
    }
    if (table->count) memset(d->numbers, 0, table->count * sizeof *d->numbers);
    return ARGAND_RESULT_OK;
}

/* A number for this part of a picture on this ground. Any other part or ground gives another. */
static uint64_t stands_on(const FrameCell *cell)
{
    uint64_t n = (uint64_t)cell->tile_column << 48 | (uint64_t)cell->tile_row << 32 | (uint32_t)cell->ground.red << 24 | (uint32_t)cell->ground.green << 16 | (uint32_t)cell->ground.blue << 8 | cell->ground.alpha;
    n = (n ^ n >> 30) * UINT64_C(0xbf58476d1ce4e5b9);
    n = (n ^ n >> 27) * UINT64_C(0x94d049bb133111eb);
    return n ^ n >> 31;
}

/* Compare each cell with what the terminal shows there. */
static ArgandResult look_at(DirectPainter *d, const ArgandFrame *frame)
{
    const uint32_t columns = frame->size.columns, rows = frame->size.rows;
    d->any = false;
    for (uint32_t y = 0; y < rows; ++y)
        for (uint32_t x = 0; x < columns; ++x) {
            const size_t i = (size_t)y * columns + x;
            const FrameCell *cell = &frame->cells[i];
            DirectPixels *has = &d->cells[i];
            /* An image that ends in the last row makes some terminals scroll. */
            const FramePicture *shown = cell->picture && y + 1 < rows ? argand_frame_picture_of(frame, cell) : NULL;
            d->due[i] = 0;
            d->plan[i] = DIRECT_CHARACTERS;
            if (!shown) {
                d->changed = d->changed || has->place;
                has->place = 0;
                continue;
            }
            uint32_t *number = &d->numbers[cell->picture - 1];
            if (!*number) {
                size_t index;
                const ArgandResult result = find_place(d, shown, &index);
                if (result != ARGAND_RESULT_OK) return result;
                *number = (uint32_t)index + 1;
                DirectPlace *place = &d->places[index];
                place->shown = shown;
                place->cells = place->due = 0;
                const ArgandPictureFit fit = shown->look.fit;
                place->clear = fit == ARGAND_PICTURE_CONTAIN || fit == ARGAND_PICTURE_NONE || shown->look.transparency > 0.0 || argand_picture_info(shown->picture).transparent;
                place->x = (int64_t)x - cell->tile_column;
                place->y = (int64_t)y - cell->tile_row;
                place->ground = cell->ground;
                place->beneath = 0;
                if (d->unfinished == place->serial) place->what.frame = d->unfinished_frame;
            }
            DirectPlace *place = &d->places[*number - 1];
            const bool same = has->place == place->serial && has->column == cell->tile_column && has->row == cell->tile_row && !memcmp(&has->ground, &cell->ground, sizeof has->ground);
            ++place->cells;
            if (place->clear) place->beneath += stands_on(cell);
            d->any = true;
            if (same) d->plan[i] = DIRECT_STAYS;
            else {
                d->changed = d->changed || has->place;
                has->place = 0;
                has->ground = cell->ground;
            }
            if (same && has->frame == place->what.frame) continue;
            d->due[i] = *number;
            ++place->due;
        }
    return ARGAND_RESULT_OK;
}

/* A film that has all of one frame goes on to the one that is shown now. */
static void go_on(DirectPainter *d)
{
    const size_t cells = (size_t)d->size.columns * d->size.rows;
    for (size_t k = 0; k < d->place_count; ++k) {
        DirectPlace *place = &d->places[k];
        if (!place->serial || place->what.used != d->presents || place->due || place->what.frame == place->shown->frame) continue;
        place->what.frame = place->shown->frame;
        place->due = place->cells;
        for (size_t i = 0; i < cells; ++i) if (d->cells[i].place == place->serial) d->due[i] = (uint32_t)k + 1;
    }
}

/* ---- rectangles ---- */

static ArgandCellSize raster_cell(const DirectPainter *d, const DirectPlace *place)
{
    ArgandCellSize cell = d->how.cell.columns ? d->how.cell : place->what.cell;
    /* The terminal enlarges what it gets to the cells it is for. */
    while ((uint64_t)cell.columns * cell.rows > IMAGE_PIXELS) cell = (ArgandCellSize){cell.columns / 2 + cell.columns % 2, cell.rows / 2 + cell.rows % 2};
    return cell;
}

/* Whether the cell at (x, y) wants the part of this picture that is so far from the one at `first`. */
static bool goes_on(const DirectPainter *d, const ArgandFrame *frame, const FrameCell *first, uint32_t place, uint32_t x, uint32_t y, uint32_t right, uint32_t down)
{
    const size_t i = (size_t)y * d->size.columns + x;
    return d->due[i] == place && frame->cells[i].tile_column == first->tile_column + right && frame->cells[i].tile_row == first->tile_row + down;
}

static ArgandResult add_rect(DirectPainter *d, DirectRect rect)
{
    if (d->rect_count == d->rect_capacity) {
        const size_t capacity = d->rect_capacity ? d->rect_capacity * 2 : 16;
        DirectRect *rects = argand_allocate(&d->allocator, capacity * sizeof *rects, ARGAND_ALIGNMENT(DirectRect));
        if (!rects) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (d->rect_count) memcpy(rects, d->rects, d->rect_count * sizeof *rects);
        argand_release(&d->allocator, d->rects, d->rect_capacity * sizeof *rects, ARGAND_ALIGNMENT(DirectRect));
        d->rects = rects;
        d->rect_capacity = capacity;
    }
    d->rects[d->rect_count++] = rect;
    return ARGAND_RESULT_OK;
}

/* Rectangles of the cells that one picture wants, from `at` down, as far as the budget goes: `at` is then where to go on,
 * or past the last cell. A cell is painted whole, and a step paints at least one: a budget of fewer pixels than a cell
 * has gets there too. */
static ArgandResult choose(DirectPainter *d, const ArgandFrame *frame, size_t index, size_t *at, uint32_t *budget)
{
    DirectPlace *place = &d->places[index];
    const ArgandCellSize cell = raster_cell(d, place);
    const uint64_t pixels = (uint64_t)cell.columns * cell.rows;
    const uint32_t wanted = (uint32_t)index + 1;
    const size_t cells = (size_t)d->size.columns * d->size.rows;
    for (; *at < cells; ++*at) {
        if (d->due[*at] != wanted) continue;
        if (d->rect_count && *budget < pixels) *budget = 0;
        if (!*budget) return ARGAND_RESULT_OK;
        const uint32_t x = (uint32_t)(*at % d->size.columns), y = (uint32_t)(*at / d->size.columns);
        const FrameCell *first = &frame->cells[*at];
        const uint64_t most = (*budget < IMAGE_PIXELS ? *budget : IMAGE_PIXELS) / pixels;
        const uint32_t widest = d->how.way == ARGAND_PICTURES_SIXEL ? d->how.image_pixels.columns / cell.columns : UINT32_MAX;
        const uint32_t highest = d->how.way == ARGAND_PICTURES_SIXEL ? d->how.image_pixels.rows / cell.rows : UINT32_MAX;
        uint32_t columns = 1, rows = 1;
        while (columns < most && columns < widest && x + columns < d->size.columns && goes_on(d, frame, first, wanted, x + columns, y, columns, 0)) ++columns;
        for (bool whole = true; whole && rows < highest && (uint64_t)columns * (rows + 1) <= most && y + rows < d->size.rows;) {
            for (uint32_t k = 0; k < columns && whole; ++k) whole = goes_on(d, frame, first, wanted, x + k, y + rows, k, rows);
            rows += whole;
        }
        const ArgandResult result = add_rect(d, (DirectRect){(uint32_t)index, x, y, {columns, rows}});
        if (result != ARGAND_RESULT_OK) return result;
        for (uint32_t j = 0; j < rows; ++j)
            for (uint32_t k = 0; k < columns; ++k) {
                const size_t i = (size_t)(y + j) * d->size.columns + x + k;
                const FrameCell *source = &frame->cells[i];
                d->cells[i] = (DirectPixels){.place = place->serial, .frame = place->what.frame, .column = source->tile_column, .row = source->tile_row, .ground = source->ground};
                d->plan[i] = place->clear && d->how.way == ARGAND_PICTURES_SIXEL ? DIRECT_ERASES : DIRECT_PAINTS;
                d->due[i] = 0;
            }
        const size_t count = (size_t)columns * rows;
        place->due -= count;
        *budget = count * pixels < *budget ? *budget - (uint32_t)(count * pixels) : 0;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_direct_plan(DirectPainter *d, ArgandTerminalPictures how, const ArgandFrame *frame)
{
    /* Sharper or coarser pixels are other pixels. */
    if (how.way != d->how.way || how.cell.columns != d->how.cell.columns || how.cell.rows != d->how.cell.rows || how.colors != d->how.colors) argand_direct_forget(d);
    d->how = how;
    d->rect_count = 0;
    d->waiting = false;
    ++d->presents;
    const ArgandPictureTable *table = frame->pictures;
    const bool none = !table || !table->used;
    if (none && !(d->known && d->any)) {
        let_go(d);
        d->known = d->any = false;
        return ARGAND_RESULT_OK;
    }
    ArgandResult result = fit_cells(d, frame->size);
    if (result == ARGAND_RESULT_OK && table) result = fit_numbers(d, table);
    if (result == ARGAND_RESULT_OK) result = look_at(d, frame);
    if (result != ARGAND_RESULT_OK) return result;
    go_on(d);
    const uint32_t before = d->unfinished;
    d->unfinished = 0;
    size_t first = d->turn;
    for (size_t k = 0; before && k < d->place_count; ++k) if (d->places[k].serial == before && d->places[k].what.used == d->presents) first = k;
    uint32_t budget = how.step_pixels;
    for (size_t k = 0; k < d->place_count; ++k) {
        const size_t index = (first + k) % d->place_count;
        DirectPlace *place = &d->places[index];
        if (!place->serial || place->what.used != d->presents) continue;
        if (place->due && budget) {
            size_t at = place->serial == before ? d->reached : 0;
            result = choose(d, frame, index, &at, &budget);
            if (result != ARGAND_RESULT_OK) return result;
            const bool whole = at >= (size_t)d->size.columns * d->size.rows;
            d->pictures += whole && !place->due;
            if (!whole) {
                d->unfinished = place->serial;
                d->unfinished_frame = place->what.frame;
                d->reached = at;
            }
            d->turn = index + whole;
        }
        d->waiting = d->waiting || place->due || place->what.frame != place->shown->frame;
    }
    d->changed = d->changed || d->rect_count;
    if (!d->unfinished && !d->rect_count) let_go(d);
    return ARGAND_RESULT_OK;
}

/* ---- pixels ---- */

/* The pixels of the frame a place is being given. One that takes more than this step is copied when it belongs to a film. */
static ArgandResult pixels_of(DirectPainter *d, const DirectPlace *place, ArgandImageView *out)
{
    if (d->copy && d->held_place == place->serial && d->held_frame == place->what.frame) {
        *out = d->held;
        return ARGAND_RESULT_OK;
    }
    const ArgandResult result = argand_picture_pixels(place->shown->picture, place->what.frame, out);
    if (result != ARGAND_RESULT_OK || d->unfinished != place->serial || argand_picture_info(place->shown->picture).frames < 2) return result;
    const uint32_t unfinished = d->unfinished;
    let_go(d);
    d->unfinished = unfinished;
    const size_t line = out->size.columns, rows = out->size.rows;
    d->copy = argand_allocate(&d->allocator, line * rows * sizeof *d->copy, ARGAND_ALIGNMENT(ArgandRgba));
    if (!d->copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t y = 0; y < rows; ++y) memcpy(d->copy + y * line, out->pixels + y * out->stride, line * sizeof *d->copy);
    *out = d->held = (ArgandImageView){d->copy, out->size, line, line * rows};
    d->held_place = place->serial;
    d->held_frame = place->what.frame;
    return ARGAND_RESULT_OK;
}

static ArgandRgba shown_as(const ArgandAnsiPresenter *presenter, uint32_t code)
{
    if (argand_color_by_palette(presenter->capabilities.color)) {
        const ArgandPaletteView palette = argand_presenter_palette(presenter);
        return code < palette.count ? palette.colors[code] : (ArgandRgba){0, 0, 0, 255};
    }
    return (ArgandRgba){(uint8_t)(code >> 16), (uint8_t)(code >> 8), (uint8_t)code, 255};
}

static ArgandRgba mixed(ArgandRgba ground, ArgandRgba above)
{
    ArgandRgba color = ground;
    if (above.alpha) (void)argand_rgba_composite(ground, above, NULL, &color);
    return color;
}

static ArgandResult fit_strip(DirectPainter *d, size_t count)
{
    if (count <= d->strip_capacity) return ARGAND_RESULT_OK;
    argand_release(&d->allocator, d->strip, d->strip_capacity * sizeof *d->strip, ARGAND_ALIGNMENT(ArgandRgba));
    d->strip = argand_allocate(&d->allocator, count * sizeof *d->strip, ARGAND_ALIGNMENT(ArgandRgba));
    d->strip_capacity = d->strip ? count : 0;
    return d->strip ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

/* What the terminal shows beneath this cell of a picture, or beneath another where this one is not to be seen. */
static ArgandResult beneath(const DirectPainter *d, const ArgandAnsiPresenter *presenter, const DirectPlace *place, uint32_t column, uint32_t row, ArgandRgba *of, ArgandRgba *is)
{
    const int64_t x = place->x + column, y = place->y + row;
    ArgandRgba ground = place->ground;
    if (x >= 0 && y >= 0 && x < d->size.columns && y < d->size.rows) {
        const size_t i = (size_t)y * d->size.columns + (size_t)x;
        if (d->due[i] == (uint32_t)(place - d->places) + 1 || d->cells[i].place == place->serial) ground = d->cells[i].ground;
    }
    if (is->alpha && !memcmp(&ground, of, sizeof ground)) return ARGAND_RESULT_OK;
    *of = ground;
    ArgandResult result = argand_rgba_composite(presenter->matte, ground, NULL, is);
    if (result != ARGAND_RESULT_OK || !argand_color_by_palette(presenter->capabilities.color)) return result;
    size_t index;
    result = argand_palette_nearest(argand_presenter_palette(presenter), argand_color_from_rgba(*is), ARGAND_GAMUT_CLIP, &index);
    if (result == ARGAND_RESULT_OK) *is = shown_as(presenter, (uint32_t)index);
    return result;
}

/* The colors of a picture come from all of it and not from the part that is painted, so that a part painted later is no
 * other. They stay until it is another's turn, or until something else is beneath its clear parts. */
static ArgandResult choose_colors(DirectPainter *d, const ArgandAnsiPresenter *presenter, const DirectPlace *place, ArgandCellSize cell, const ArgandImageView *pixels)
{
    if (d->sixel && d->colored_place == place->serial && d->colored_frame == place->what.frame && d->colored_beneath == place->beneath) return ARGAND_RESULT_OK;
    ArgandResult result = d->sixel ? ARGAND_RESULT_OK : argand_sixel_open(&d->allocator, &d->sixel);
    if (result == ARGAND_RESULT_OK) result = fit_strip(d, SQUARES * SQUARES * SQUARE * SQUARE);
    if (result != ARGAND_RESULT_OK) return result;
    /* Pixels as they will be drawn, in small squares all over it; of a small picture that is every one. Anything else, a
     * smaller drawing of it say, has mixtures that a drawing in a few flat colors does not have. */
    const ArgandCellSize box = place->what.box, all = {box.columns * cell.columns, box.rows * cell.rows};
    ArgandPictureDraw draw = {.look = place->what.look, .box = box, .cell = place->what.cell};
    draw.area.size = (ArgandCellSize){all.columns < SQUARE ? all.columns : SQUARE, all.rows < SQUARE ? all.rows : SQUARE};
    uint32_t across = (all.columns + SQUARE - 1) / SQUARE, down = (all.rows + SQUARE - 1) / SQUARE;
    if ((uint64_t)across * down > SQUARES * SQUARES) {
        const uint32_t side = across < SQUARES ? across : SQUARES;
        down = down < SQUARES * SQUARES / side ? down : SQUARES * SQUARES / side;
        across = across < SQUARES * SQUARES / down ? across : SQUARES * SQUARES / down;
    }
    const uint32_t count = draw.area.size.columns * draw.area.size.rows;
    ArgandRgba of = {0}, is = {0}, *samples = d->strip;
    for (uint32_t k = 0; k < across * down; ++k, samples += count) {
        const uint32_t x = across > 1 ? (uint32_t)((uint64_t)(k % across) * (all.columns - SQUARE) / (across - 1)) : 0;
        const uint32_t y = down > 1 ? (uint32_t)((uint64_t)(k / across) * (all.rows - SQUARE) / (down - 1)) : 0;
        draw.area.origin = (ArgandCellPoint){(int32_t)x, (int32_t)y};
        argand_picture_sample_pixels(pixels, &draw, cell.columns, cell.rows, samples, draw.area.size.columns);
        for (uint32_t i = 0; i < count; ++i) {
            if (!samples[i].alpha || samples[i].alpha == 255) continue;
            result = beneath(d, presenter, place, (x + i % draw.area.size.columns) / cell.columns, (y + i / draw.area.size.columns) / cell.rows, &of, &is);
            if (result != ARGAND_RESULT_OK) return result;
            samples[i] = mixed(is, samples[i]);
        }
    }
    argand_sixel_colors(d->sixel, d->strip, (size_t)(samples - d->strip), d->how.colors);
    d->colored_place = place->serial;
    d->colored_frame = place->what.frame;
    d->colored_beneath = place->beneath;
    return ARGAND_RESULT_OK;
}

/* Draw the cells of a rectangle, each on the color that the terminal shows beneath it. For sixels, what is clear stays so. */
static ArgandResult draw_rect(DirectPainter *d, const ArgandAnsiPresenter *presenter, const DirectRect *rect, ArgandCellSize cell, const ArgandImageView *pixels)
{
    const DirectPlace *place = &d->places[rect->place];
    const size_t width = (size_t)rect->size.columns * cell.columns, height = (size_t)rect->size.rows * cell.rows, corner = (size_t)rect->y * d->size.columns + rect->x;
    const bool sixels = d->how.way == ARGAND_PICTURES_SIXEL;
    ArgandResult result = sixels ? choose_colors(d, presenter, place, cell, pixels) : ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK) result = fit_strip(d, width * height);
    if (result != ARGAND_RESULT_OK) return result;
    const DirectPixels *first = &d->cells[corner];
    const ArgandPictureDraw draw = {.look = place->what.look, .box = place->what.box, .cell = place->what.cell,
                                    .area = {{(int32_t)(first->column * cell.columns), (int32_t)(first->row * cell.rows)}, {(uint32_t)width, (uint32_t)height}}};
    argand_picture_sample_pixels(pixels, &draw, cell.columns, cell.rows, d->strip, width);
    for (size_t y = 0; y < height; ++y)
        for (size_t x = 0; x < width; ++x) {
            ArgandRgba *p = &d->strip[y * width + x];
            if (p->alpha < 255 && (p->alpha || !sixels)) *p = mixed(shown_as(presenter, d->grounds[corner + y / cell.rows * d->size.columns + x / cell.columns]), *p);
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult put_file(DirectPainter *d, const DirectRect *rect, ArgandCellSize cell, ArgandAnsiBuffer *out)
{
    const uint32_t width = rect->size.columns * cell.columns, height = rect->size.rows * cell.rows;
    PngWriter *writer = NULL;
    d->file.count = 0;
    ArgandResult result = argand_png_open(&d->allocator, width, height, false, &writer);
    if (result == ARGAND_RESULT_OK) result = argand_png_rows(writer, d->strip, height, &d->file);
    argand_png_close(writer);
    if (result != ARGAND_RESULT_OK) return result;
    char *at = argand_ansi_buffer_reserve(out, HEAD + (d->file.count + 2) / 3 * 4);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *const start = at;
    at = argand_put_key(at, "\x1b]1337;File=inline=1;size=", (uint32_t)d->file.count);
    at = argand_put_key(at, ";width=", rect->size.columns);
    at = argand_put_key(at, ";height=", rect->size.rows);
    at = argand_put_text(at, ";preserveAspectRatio=0:");
    at = argand_put_text(argand_put_base64(at, d->file.data, d->file.count), ARGAND_ANSI_STRING_END);
    out->count += (size_t)(at - start);
    return ARGAND_RESULT_OK;
}

static ArgandResult put_sixels(DirectPainter *d, const DirectRect *rect, ArgandCellSize cell, ArgandAnsiBuffer *out)
{
    const DirectPixels *first = &d->cells[(size_t)rect->y * d->size.columns + rect->x];
    const uint32_t width = rect->size.columns * cell.columns, height = rect->size.rows * cell.rows;
    const ArgandCellPoint at = {(int32_t)(first->column * cell.columns), (int32_t)(first->row * cell.rows)};
    const ArgandResult result = argand_sixel_begin(d->sixel, width, height, at, out);
    return result == ARGAND_RESULT_OK ? argand_sixel_rows(d->sixel, d->strip, height, out) : result;
}

ArgandResult argand_direct_paint(DirectPainter *d, const ArgandAnsiPresenter *presenter, ArgandAnsiBuffer *out)
{
    const size_t before = out->count;
    ArgandImageView pixels = {0};
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < d->rect_count && result == ARGAND_RESULT_OK; ++i) {
        const DirectRect *rect = &d->rects[i];
        const DirectPlace *place = &d->places[rect->place];
        const ArgandCellSize cell = raster_cell(d, place);
        if (!i || rect->place != rect[-1].place) result = pixels_of(d, place, &pixels);
        if (result == ARGAND_RESULT_OK) result = draw_rect(d, presenter, rect, cell, &pixels);
        char *at = result == ARGAND_RESULT_OK ? argand_ansi_buffer_reserve(out, 32) : NULL;
        if (!at) return result == ARGAND_RESULT_OK ? ARGAND_RESULT_ALLOCATION_FAILED : result;
        char *const start = at;
        at = argand_put_key(at, "\x1b[", rect->y + 1);
        at = argand_put_key(at, ";", rect->x + 1);
        *at++ = 'H';
        out->count += (size_t)(at - start);
        result = d->how.way == ARGAND_PICTURES_SIXEL ? put_sixels(d, rect, cell, out) : put_file(d, rect, cell, out);
    }
    d->rect_count = 0;
    if (!d->unfinished) let_go(d);
    d->bytes += out->count - before;
    return result;
}
