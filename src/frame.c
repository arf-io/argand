#include "frame_internal.h"

#include <argand/text.h>

#include "allocator.h"
#include "text_internal.h"
#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandFrame);
ARGAND_DECLARE_ALIGNMENT(FrameCell);

static ArgandResult allocate_cells(const ArgandAllocator *allocator, ArgandCellSize size, FrameCell **out)
{
    const uint32_t limit = (uint32_t)INT32_MAX + 1;
    if (size.columns > limit || size.rows > limit)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (!size.columns || !size.rows) {
        *out = NULL;
        return ARGAND_RESULT_OK;
    }
    if (size.rows > (SIZE_MAX / sizeof(FrameCell)) / size.columns)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t count = (size_t)size.columns * size.rows;
    FrameCell *cells = argand_allocate(allocator, count * sizeof(*cells), ARGAND_ALIGNMENT(FrameCell));
    if (!cells) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < count; ++i)
        cells[i] = (FrameCell){0};
    *out = cells;
    return ARGAND_RESULT_OK;
}

static void release_glyph(const ArgandAllocator *allocator, const FrameCell *cell)
{
    if (!argand_frame_glyph_small(cell->bytes)) argand_release(allocator, cell->glyph.heap, cell->bytes, 1);
}

static void release_cells(const ArgandFrame *frame)
{
    if (!frame->cells) return;
    const size_t count = (size_t)frame->size.columns * frame->size.rows;
    for (size_t i = 0; i < count; ++i)
        release_glyph(&frame->allocator, &frame->cells[i]);
    argand_release(&frame->allocator, frame->cells, count * sizeof(*frame->cells),
                   ARGAND_ALIGNMENT(FrameCell));
}

ArgandResult argand_frame_create(const ArgandAllocator *allocator, ArgandCellSize size, ArgandFrame **out)
{
    ArgandAllocator resolved;
    if (!out || !argand_allocator_get(allocator, &resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    FrameCell *cells;
    ArgandResult result = allocate_cells(&resolved, size, &cells);
    if (result != ARGAND_RESULT_OK) return result;

    ArgandFrame *frame = argand_allocate(&resolved, sizeof(*frame), ARGAND_ALIGNMENT(ArgandFrame));
    if (!frame) {
        const ArgandFrame unpublished = { resolved, size, cells, NULL, NULL, ARGAND_GLYPHS_AS_DRAWN };
        release_cells(&unpublished);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *frame = (ArgandFrame){ resolved, size, cells, NULL, NULL, ARGAND_GLYPHS_AS_DRAWN };
    *out = frame;
    return ARGAND_RESULT_OK;
}

void argand_frame_destroy(ArgandFrame *frame)
{
    if (!frame) return;
    const ArgandAllocator allocator = frame->allocator;
    release_cells(frame);
    argand_release(&allocator, frame, sizeof(*frame), ARGAND_ALIGNMENT(ArgandFrame));
}

ArgandCellSize argand_frame_size(const ArgandFrame *frame)
{
    return frame ? frame->size : (ArgandCellSize){0};
}

ArgandResult argand_frame_resize(ArgandFrame *frame, ArgandCellSize size)
{
    if (!frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (size.columns == frame->size.columns && size.rows == frame->size.rows)
        return ARGAND_RESULT_OK;
    if (frame->watch) return ARGAND_RESULT_WRONG_PHASE; /* A node is painting into it, and every node was placed for its size. */
    FrameCell *cells;
    ArgandResult result = allocate_cells(&frame->allocator, size, &cells);
    if (result != ARGAND_RESULT_OK) return result;

    if (cells && frame->cells) {
        const uint32_t rows = size.rows < frame->size.rows ? size.rows : frame->size.rows;
        const uint32_t cols = size.columns < frame->size.columns ? size.columns : frame->size.columns;
        for (uint32_t y = 0; y < rows; ++y) {
            FrameCell *old_row = frame->cells + (size_t)y * frame->size.columns;
            FrameCell *new_row = cells + (size_t)y * size.columns;
            for (uint32_t x = 0; x < cols; ++x) {
                FrameCell *old = &old_row[x];
                if (old->columns > cols - x) {
                    if (!old->attached_background) new_row[x].background = old->background;
                    continue;
                }
                new_row[x] = *old;
                old->bytes = 0;
            }
        }
    }
    release_cells(frame);
    frame->size = size;
    frame->cells = cells;
    return ARGAND_RESULT_OK;
}

static bool contains(const ArgandFrame *frame, ArgandCellPoint cell)
{
    return cell.x >= 0 && cell.y >= 0 && (uint32_t)cell.x < frame->size.columns &&
           (uint32_t)cell.y < frame->size.rows;
}

ArgandResult argand_frame_cell(const ArgandFrame *frame, ArgandCellPoint position, ArgandCellView *out)
{
    if (!frame || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!contains(frame, position)) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_frame_watch_read(frame);

    const FrameCell *cell = &frame->cells[argand_frame_index(frame, position)];
    const FrameCell *lead = cell - cell->continuation;
    position.x -= cell->continuation;
    const ArgandOwnerToken owner = lead->columns &&
        (lead->foreground.alpha || !cell->background.color.alpha) ?
        lead->glyph_owner : cell->background.owner;
    *out = (ArgandCellView){ .glyph = argand_frame_glyph_view(lead), .lead = position, .glyph_columns = lead->columns,
                         .style = {.foreground = lead->foreground, .background = cell->background.color}, .owner = owner };
    return ARGAND_RESULT_OK;
}

ArgandResult argand_frame_background(const ArgandFrame *frame, ArgandCellPoint position, ArgandCellBackground *out)
{
    if (!frame || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!contains(frame, position)) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_frame_watch_read(frame);
    *out = frame->cells[argand_frame_index(frame, position)].background;
    return ARGAND_RESULT_OK;
}

void argand_frame_remove_glyph(ArgandFrame *frame, size_t index, bool preserve_background)
{
    FrameCell *lead = &frame->cells[argand_frame_lead(frame, index)];
    const unsigned count = lead->columns == 2 ? 2 : 1;
    if (frame->watch) {
        /* The node painting now loses what was beneath it: another node's glyph, or the cell's background. */
        argand_frame_watch_write(frame, index, lead->columns ? lead->glyph_owner : frame->watch->owner);
        if (!preserve_background) frame->watch->marks |= ARGAND_PAINT_ENTANGLED;
    }
    release_glyph(&frame->allocator, lead);
    for (unsigned i = 0; i < count; ++i) {
        const ArgandCellBackground background = preserve_background ?
            lead[i].background : (ArgandCellBackground){0};
        lead[i] = (FrameCell){.background = background};
    }
}

ArgandResult argand_frame_validate_glyph(ArgandByteView glyph)
{
    /* A frame takes every plain glyph: no need to measure. */
    if (glyph.data && glyph.count && argand_plain_glyph(glyph, 0) == glyph.count) return ARGAND_RESULT_OK;
    ArgandGlyphMetrics metrics;
    const ArgandWidthPolicy policy = { .ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_ONE };
    const ArgandResult result = argand_glyph_measure(glyph, policy, &metrics);
    if (result != ARGAND_RESULT_OK) return result;
    return metrics.presentation == ARGAND_GLYPH_PRESENTATION_TEXT || metrics.presentation == ARGAND_GLYPH_PRESENTATION_EMOJI ||
           metrics.presentation == ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_frame_copy_glyph(const ArgandFrame *frame, ArgandByteView glyph, FrameGlyph *out)
{
    FrameGlyph copy = {0};
    if (argand_frame_glyph_small(glyph.count)) {
        if (glyph.count) memcpy(copy.small, glyph.data, glyph.count);
    } else {
        copy.heap = argand_allocate(&frame->allocator, glyph.count, 1);
        if (!copy.heap) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(copy.heap, glyph.data, glyph.count);
    }
    *out = copy;
    return ARGAND_RESULT_OK;
}

/* A copy that was made and then not stored. */
void argand_frame_release_glyph(const ArgandFrame *frame, FrameGlyph glyph, size_t bytes)
{
    if (!argand_frame_glyph_small(bytes)) argand_release(&frame->allocator, glyph.heap, bytes, 1);
}

/* Whether the cell at index already leads with exactly this glyph and footprint: writing it again then changes only
 * its colours and owner, and the glyph needs neither measuring nor copying. */
bool argand_frame_holds_glyph(const ArgandFrame *frame, size_t index, ArgandByteView glyph, uint8_t columns)
{
    const FrameCell *cell = &frame->cells[index];
    return !cell->continuation && cell->columns == columns && cell->bytes == glyph.count && glyph.count &&
           !memcmp(argand_frame_glyph_data(cell), glyph.data, glyph.count);
}

void argand_frame_store_glyph(ArgandFrame *frame, size_t index, FrameGlyph glyph, size_t bytes,
                              uint8_t columns, ArgandRgba foreground, ArgandOwnerToken owner,
                              bool preserve_background)
{
    argand_frame_watch_write(frame, index, owner);
    argand_frame_remove_glyph(frame, index, preserve_background);
    if (columns == 2) {
        argand_frame_remove_glyph(frame, index + 1, preserve_background);
        frame->cells[index + 1].continuation = true;
    }
    FrameCell *lead = &frame->cells[index];
    lead->glyph = glyph;
    lead->bytes = bytes;
    lead->foreground = foreground;
    lead->glyph_owner = owner;
    lead->columns = columns;
}

ArgandResult argand_frame_set_glyph(ArgandFrame *frame, ArgandCellPoint lead, ArgandByteView glyph,
                           uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner)
{
    if (!frame || (columns != 1 && columns != 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!contains(frame, lead) || columns > frame->size.columns - (uint32_t)lead.x)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t index = argand_frame_index(frame, lead);
    if (frame->cells[index].continuation) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_frame_validate_glyph(glyph);
    if (result != ARGAND_RESULT_OK) return result;

    if (argand_frame_watch_beyond(frame, index, columns)) return ARGAND_RESULT_OK;

    FrameGlyph copy = {0};
    result = argand_frame_copy_glyph(frame, glyph, &copy);
    if (result != ARGAND_RESULT_OK) return result;
    argand_frame_store_glyph(frame, index, copy, glyph.count, columns, style.foreground, owner, false);
    const ArgandCellBackground background = {.color = style.background, .owner = style.background.alpha ? owner : 0};
    for (unsigned i = 0; i < columns; ++i) {
        frame->cells[index + i].background = background;
        frame->cells[index + i].attached_background = true;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_frame_clear_glyph(ArgandFrame *frame, ArgandCellPoint cell)
{
    if (!frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!contains(frame, cell)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (argand_frame_watch_beyond(frame, argand_frame_index(frame, cell), 1)) return ARGAND_RESULT_OK;
    argand_frame_remove_glyph(frame, argand_frame_index(frame, cell), false);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_frame_stage(const ArgandFrame *frame, ArgandFrame *out)
{
    ArgandFrame stage = {frame->allocator, frame->size, NULL, frame->render, NULL, frame->glyphs};
    ArgandResult result = allocate_cells(&stage.allocator, stage.size, &stage.cells);
    if (result != ARGAND_RESULT_OK) return result;
    const size_t count = (size_t)stage.size.columns * stage.size.rows;
    for (size_t i = 0; i < count; ++i) {
        FrameCell cell = frame->cells[i];
        if (cell.bytes && !argand_frame_glyph_small(cell.bytes)) {
            result = argand_frame_copy_glyph(&stage, argand_frame_glyph_view(&frame->cells[i]), &cell.glyph);
            if (result != ARGAND_RESULT_OK) {
                release_cells(&stage);
                return result;
            }
        }
        stage.cells[i] = cell;
    }
    if (count && frame->render) {
        ++frame->render->full_frame_copies;
        frame->render->cells_copied += count;
    }
    /* What the painting node writes into the copy is not followed cell by cell. */
    argand_frame_watch_read(frame);
    *out = stage;
    return ARGAND_RESULT_OK;
}

void argand_frame_empty(ArgandFrame *frame)
{
    if (!frame->cells) return;
    const size_t count = (size_t)frame->size.columns * frame->size.rows;
    for (size_t i = 0; i < count; ++i) {
        release_glyph(&frame->allocator, &frame->cells[i]);
        frame->cells[i] = (FrameCell){0};
    }
}

void argand_frame_discard(ArgandFrame *frame)
{
    release_cells(frame);
}

void argand_frame_publish(ArgandFrame *frame, ArgandFrame *stage)
{
    FrameCell *previous = frame->cells;
    frame->cells = stage->cells;
    stage->cells = previous;
    release_cells(stage);
}

ArgandResult argand_frame_save_cell(const ArgandFrame *frame, size_t index, FrameCell *out)
{
    FrameCell cell = frame->cells[index];
    if (cell.bytes && !argand_frame_glyph_small(cell.bytes)) {
        const ArgandResult result = argand_frame_copy_glyph(frame, argand_frame_glyph_view(&frame->cells[index]), &cell.glyph);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = cell;
    return ARGAND_RESULT_OK;
}

void argand_frame_restore_cell(ArgandFrame *frame, size_t index, const FrameCell *saved)
{
    release_glyph(&frame->allocator, &frame->cells[index]);
    frame->cells[index] = *saved;
}

void argand_frame_drop_cell(const ArgandFrame *frame, const FrameCell *saved)
{
    release_glyph(&frame->allocator, saved);
}

ArgandResult argand_frame_map_colors(ArgandFrame *frame, ArgandFrameColorMap map, void *user)
{
    if (!frame || !map) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = (size_t)frame->size.columns * frame->size.rows;
    if (argand_frame_watch_beyond(frame, 0, SIZE_MAX)) return ARGAND_RESULT_OK;
    argand_frame_watch_read(frame);
    /* Two passes, so a failing callback changes nothing. */
    for (int commit = 0; commit < 2; ++commit) {
        for (size_t i = 0; i < count; ++i) {
            FrameCell *cell = &frame->cells[i];
            const ArgandCellPoint at = {(int32_t)(i % frame->size.columns), (int32_t)(i / frame->size.columns)};
            if (cell->bytes && !cell->continuation) {
                ArgandRgba mapped = cell->foreground;
                const ArgandFrameColor ink = {.cell = at, .foreground = true, .color = cell->foreground};
                const ArgandResult result = map(user, &ink, &mapped);
                if (result != ARGAND_RESULT_OK) return result;
                if (commit) cell->foreground = mapped;
            }
            ArgandRgba mapped = cell->background.color;
            const ArgandFrameColor paper = {.cell = at, .foreground = false, .color = cell->background.color};
            const ArgandResult result = map(user, &paper, &mapped);
            if (result != ARGAND_RESULT_OK) return result;
            if (commit) cell->background.color = mapped;
        }
    }
    return ARGAND_RESULT_OK;
}
