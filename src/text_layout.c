#include "text_layout_internal.h"

#include "allocator.h"
#include "text_analysis_internal.h"

#include <limits.h>
#include <string.h>

typedef struct LayoutCaret {
    ArgandCellPoint point;
    bool available;
} LayoutCaret;

typedef struct LayoutItem {
    ArgandByteSpan source;
    ArgandClusterId id;
    ArgandGlyphPresentation presentation;
    uint32_t intrinsic, columns;
    uint8_t base;
    bool break_after, ends_paragraph;
    size_t first_scalar, representative;
    LayoutCaret leading, trailing;
    char *transformed;
    size_t allocated;
} LayoutItem;

typedef struct LayoutGlyph {
    ArgandClusterView view;
    ArgandCaret on_left, on_right;
} LayoutGlyph;

typedef struct LayoutRow {
    size_t start, end, newline;
    uint32_t columns;
    uint8_t base;
    bool clipped, marked;
    size_t first_glyph, glyph_count;
    ArgandCaret empty_caret;
    bool empty_anchor;
} LayoutRow;

struct ArgandTextLayout {
    ArgandAllocator allocator;
    ArgandByteView source;
    char *owned;
    LayoutItem *items;
    LayoutRow *rows;
    LayoutGlyph *glyphs;
    size_t item_count, row_count, glyph_count;
    ArgandCellSize size;
    ArgandWidthPolicy width;
    LayoutCaret start, end;
};

typedef struct LayoutScalar {
    size_t item;
    uint32_t display;
    bool separator;
} LayoutScalar;

typedef struct LayoutScratch {
    ArgandBidi *bidi;
    LayoutScalar *scalars;
    ArgandBidiVisual *visual;
    size_t scalar_count;
} LayoutScratch;

ARGAND_DECLARE_ALIGNMENT(ArgandTextLayout);
ARGAND_DECLARE_ALIGNMENT(LayoutItem);
ARGAND_DECLARE_ALIGNMENT(LayoutRow);
ARGAND_DECLARE_ALIGNMENT(LayoutGlyph);
ARGAND_DECLARE_ALIGNMENT(LayoutScalar);
ARGAND_DECLARE_ALIGNMENT(ArgandBidiVisual);
ARGAND_DECLARE_ALIGNMENT(ArgandLineBreak);

static const ArgandByteView ellipsis = {"\xe2\x80\xa6", 3};
static const ArgandByteView replacement = {"\xef\xbf\xbd", 3};
static const ArgandByteView space = {" ", 1};

static bool width_choice(ArgandWidthChoice choice)
{
    return choice == ARGAND_WIDTH_ONE || choice == ARGAND_WIDTH_TWO;
}

static bool extent_valid(ArgandExtentRange extent)
{
    return extent.min <= INT32_MAX &&
           (!extent.bounded || (extent.max <= INT32_MAX && extent.min <= extent.max));
}

bool argand_text_layout_options_valid(const ArgandTextLayoutOptions *options)
{
    return options && options->tab_stop && width_choice(options->width.ambiguous) &&
           width_choice(options->width.emoji) && extent_valid(options->bounds.columns) &&
           extent_valid(options->bounds.rows) &&
           (options->wrap == ARGAND_WRAP_NONE || options->wrap == ARGAND_WRAP_WORD ||
            options->wrap == ARGAND_WRAP_CLUSTER || options->wrap == ARGAND_WRAP_GROUP) &&
           (options->align == ARGAND_ALIGN_START || options->align == ARGAND_ALIGN_CENTER ||
            options->align == ARGAND_ALIGN_END) &&
           (options->base_direction == ARGAND_DIRECTION_AUTO || options->base_direction == ARGAND_DIRECTION_LTR ||
            options->base_direction == ARGAND_DIRECTION_RTL);
}

static uint32_t limit(ArgandExtentRange extent)
{
    return extent.bounded ? extent.max : INT32_MAX;
}

static size_t boundary_byte(const ArgandTextLayout *layout, size_t index)
{
    return index < layout->item_count ? layout->items[index].source.begin : layout->source.count;
}

static ArgandResult initialize_items(ArgandTextLayout *layout, const ArgandText *original,
                                     ArgandWidthPolicy policy)
{
    ArgandGraphemeIterator iterator;
    ArgandResult result = argand_grapheme_iterator_init(&iterator, layout->source);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandGraphemeIterator initial = iterator;
    size_t count = 0;
    bool available;
    ArgandByteSpan span;
    while ((result = argand_grapheme_iterator_next(&iterator, &span, &available)) == ARGAND_RESULT_OK &&
           available) ++count;
    if (result != ARGAND_RESULT_OK) return result;
    if (count > SIZE_MAX / sizeof(LayoutItem) || count >= SIZE_MAX / sizeof(LayoutRow) ||
        count > (SIZE_MAX / sizeof(LayoutGlyph) - 1) / 2) return ARGAND_RESULT_OUT_OF_RANGE;
    layout->item_count = count;
    if (count) {
        layout->items = argand_allocate(&layout->allocator, count * sizeof(*layout->items),
                                        ARGAND_ALIGNMENT(LayoutItem));
        if (!layout->items) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < count; ++i) layout->items[i] = (LayoutItem){0};
    }

    iterator = initial;
    for (size_t i = 0; i < count; ++i) {
        (void)argand_grapheme_iterator_next(&iterator, &span, &available);
        ArgandGlyphMetrics metrics;
        const ArgandByteView glyph = {layout->source.data + span.begin, span.end - span.begin};
        result = argand_glyph_measure(glyph, policy, &metrics);
        if (result != ARGAND_RESULT_OK) return result;
        ArgandClusterId id = (ArgandClusterId)i + 1;
        if (original) {
            ArgandTextCluster cluster;
            result = argand_text_cluster(original, i, &cluster);
            if (result != ARGAND_RESULT_OK) return result;
            id = cluster.id;
        }
        layout->items[i] = (LayoutItem){.source = span, .id = id, .presentation = metrics.presentation,
                                        .intrinsic = metrics.columns, .representative = SIZE_MAX};
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult initialize_breaks(ArgandTextLayout *layout)
{
    const ArgandAllocator *allocator = &layout->allocator;
    const ArgandAllocator *api_allocator = allocator->allocate ? allocator : NULL;
    size_t count;
    ArgandResult result = argand_line_breaks(api_allocator, layout->source, NULL, 0, &count);
    if (result != ARGAND_RESULT_OK) return result;
    if (count > SIZE_MAX / sizeof(ArgandLineBreak)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t bytes = count * sizeof(ArgandLineBreak);
    ArgandLineBreak *breaks = argand_allocate(allocator, bytes, ARGAND_ALIGNMENT(ArgandLineBreak));
    if (!breaks) return ARGAND_RESULT_ALLOCATION_FAILED;
    result = argand_line_breaks(api_allocator, layout->source, breaks, count, &count);
    if (result == ARGAND_RESULT_OK) {
        size_t b = 0;
        for (size_t i = 0; i < layout->item_count; ++i) {
            LayoutItem *item = &layout->items[i];
            while (b < count && breaks[b].offset < item->source.end) ++b;
            item->break_after = b < count && breaks[b].offset == item->source.end;
        }
    }
    argand_release(allocator, breaks, bytes, ARGAND_ALIGNMENT(ArgandLineBreak));
    return result;
}

static void release_scratch(const ArgandAllocator *allocator, LayoutScratch scratch)
{
    argand_bidi_destroy(scratch.bidi);
    argand_release(allocator, scratch.scalars, scratch.scalar_count * sizeof(*scratch.scalars),
                   ARGAND_ALIGNMENT(LayoutScalar));
    argand_release(allocator, scratch.visual, scratch.scalar_count * sizeof(*scratch.visual),
                   ARGAND_ALIGNMENT(ArgandBidiVisual));
}

static ArgandResult initialize_bidi(ArgandTextLayout *layout, ArgandDirection direction, LayoutScratch *scratch)
{
    const ArgandAllocator *allocator = &layout->allocator;
    ArgandResult result = argand_bidi_create(allocator->allocate ? allocator : NULL, layout->source, direction, &scratch->bidi);
    if (result != ARGAND_RESULT_OK) return result;

    const size_t count = argand_bidi_count(scratch->bidi);
    if (count > SIZE_MAX / sizeof(LayoutScalar) || count > SIZE_MAX / sizeof(ArgandBidiVisual))
        return ARGAND_RESULT_OUT_OF_RANGE;
    scratch->scalar_count = count;
    if (!count) return ARGAND_RESULT_OK;
    if (!layout->items) return ARGAND_RESULT_INVALID_ARGUMENT;

    scratch->scalars = argand_allocate(allocator, count * sizeof(*scratch->scalars),
                                       ARGAND_ALIGNMENT(LayoutScalar));
    if (!scratch->scalars) return ARGAND_RESULT_ALLOCATION_FAILED;
    scratch->visual = argand_allocate(allocator, count * sizeof(*scratch->visual),
                                      ARGAND_ALIGNMENT(ArgandBidiVisual));
    if (!scratch->visual) return ARGAND_RESULT_ALLOCATION_FAILED;

    size_t index = 0;
    for (size_t s = 0; s < count; ++s) {
        ArgandBidiScalar info;
        result = argand_bidi_scalar(scratch->bidi, s, &info);
        if (result != ARGAND_RESULT_OK) return result;
        while (index < layout->item_count && info.source.begin >= layout->items[index].source.end)
            ++index;
        if (index == layout->item_count) return ARGAND_RESULT_INVALID_ARGUMENT;
        LayoutItem *item = &layout->items[index];
        if (info.source.begin == item->source.begin) {
            item->base = info.paragraph_level;
            item->first_scalar = s;
        }
        if (item->representative == SIZE_MAX && info.level != ARGAND_BIDI_REMOVED_LEVEL)
            item->representative = s;
        item->ends_paragraph = item->ends_paragraph || info.paragraph_separator;
        scratch->scalars[s] = (LayoutScalar){index, info.scalar, info.paragraph_separator};
    }
    return ARGAND_RESULT_OK;
}

static uint32_t item_width(const LayoutItem *item, uint32_t tab, uint32_t x)
{
    return item->presentation == ARGAND_GLYPH_TAB ? tab - x % tab : item->intrinsic;
}

static bool is_space(const ArgandTextLayout *layout, const LayoutItem *item)
{
    return layout->source.data[item->source.begin] == ' ' && item->source.end - item->source.begin == 1;
}

/* Plan one row. Recompute tab advances when a soft wrap changes the origin. */
static ArgandResult plan_row(ArgandTextLayout *layout, const ArgandTextLayoutOptions *options,
                             size_t start, LayoutRow *row, size_t *next, bool *more)
{
    const size_t count = layout->item_count;
    const uint32_t max = limit(options->bounds.columns);
    const bool wrap = options->bounds.columns.bounded && max && options->wrap != ARGAND_WRAP_NONE;
    uint8_t base = options->base_direction == ARGAND_DIRECTION_RTL;
    if (start < count) base = layout->items[start].base;
    else if (count && !layout->items[count - 1].ends_paragraph)
        base = layout->items[count - 1].base;
    *row = (LayoutRow){.start = start, .end = start, .newline = SIZE_MAX, .base = base};
    const bool groups = options->wrap == ARGAND_WRAP_GROUP, words = groups || options->wrap == ARGAND_WRAP_WORD;
    size_t i = start, break_at = start, group_at = start;
    uint32_t break_width = 0, group_width = 0;
    while (i < count && layout->items[i].presentation != ARGAND_GLYPH_LINE_BREAK) {
        LayoutItem *item = &layout->items[i];
        uint32_t width = item_width(item, options->tab_stop, row->columns);
        if (!row->clipped && width > max - row->columns) {
            if (!options->bounds.columns.bounded) return ARGAND_RESULT_OUT_OF_RANGE;
            if (wrap && i != start && words && is_space(layout, item)) {
                /* The space behind a word hangs over the edge, or the word would go along to the next row. */
                item->columns = 0;
                row->end = ++i;
                break_at = row->end;
                break_width = row->columns;
                if (groups && is_space(layout, item - 1)) {
                    group_at = break_at;
                    group_width = break_width;
                }
                continue;
            }
            if (wrap && i != start) {
                if (group_at != start) {
                    break_at = group_at;
                    break_width = group_width;
                }
                if (words && break_at != start) {
                    i = break_at;
                    row->end = break_at;
                    row->columns = break_width;
                }
                *next = i;
                *more = true;
                return ARGAND_RESULT_OK;
            }
            row->clipped = true;
            if (wrap) {
                ++i;
                break;
            }
        }
        if (!row->clipped) {
            item->columns = width;
            row->columns += width;
            row->end = i + 1;
            if (item->break_after) {
                break_at = row->end;
                break_width = row->columns;
            }
            if (groups && i > start && is_space(layout, item) && is_space(layout, item - 1)) {
                group_at = row->end;
                group_width = row->columns;
            }
        }
        ++i;
    }
    if (i < count && layout->items[i].presentation == ARGAND_GLYPH_LINE_BREAK) {
        row->newline = i;
        *next = i + 1;
        *more = true;
    } else {
        *next = i;
        *more = i < count;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult plan_rows(ArgandTextLayout *layout, const ArgandTextLayoutOptions *options)
{
    const uint32_t max_rows = limit(options->bounds.rows);
    const uint32_t max_cols = limit(options->bounds.columns);
    if (max_rows) {
        layout->rows = argand_allocate(&layout->allocator, (layout->item_count + 1) * sizeof(LayoutRow),
                                    ARGAND_ALIGNMENT(LayoutRow));
        if (!layout->rows) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    bool more = true;
    size_t next = 0;
    while (more && layout->row_count < max_rows) {
        LayoutRow *row = &layout->rows[layout->row_count++];
        ArgandResult result = plan_row(layout, options, next, row, &next, &more);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (more && !options->bounds.rows.bounded) return ARGAND_RESULT_OUT_OF_RANGE;
    if (more && layout->row_count) layout->rows[layout->row_count - 1].clipped = true;

    ArgandGlyphMetrics marker;
    (void)argand_glyph_measure(ellipsis, options->width, &marker);
    uint32_t width = options->bounds.columns.min;
    for (size_t r = 0; r < layout->row_count; ++r) {
        LayoutRow *row = &layout->rows[r];
        if (options->ellipsis && row->clipped && marker.columns <= max_cols) {
            if (!options->bounds.columns.bounded && row->columns > INT32_MAX - (uint32_t)marker.columns)
                return ARGAND_RESULT_OUT_OF_RANGE;
            while (row->columns > max_cols - marker.columns) {
                row->columns -= layout->items[--row->end].columns;
            }
            row->columns += marker.columns;
            row->marked = true;
        }
        if (row->columns > width) width = row->columns;
    }
    const uint32_t height = (uint32_t)layout->row_count;
    layout->size = (ArgandCellSize){width, height > options->bounds.rows.min ? height : options->bounds.rows.min};
    if (layout->size.columns && layout->row_count) {
        layout->glyphs = argand_allocate(&layout->allocator, (2 * layout->item_count + 1) * sizeof(LayoutGlyph),
                                         ARGAND_ALIGNMENT(LayoutGlyph));
        if (!layout->glyphs) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    return ARGAND_RESULT_OK;
}

static size_t encode_scalar(uint32_t value, char *bytes)
{
    if (value <= 0x7f) {
        bytes[0] = (char)value;
        return 1;
    }
    if (value <= 0x7ff) {
        bytes[0] = (char)(0xc0u | (value >> 6));
        bytes[1] = (char)(0x80u | (value & 0x3fu));
        return 2;
    }
    if (value <= 0xffff) {
        bytes[0] = (char)(0xe0u | (value >> 12));
        bytes[1] = (char)(0x80u | ((value >> 6) & 0x3fu));
        bytes[2] = (char)(0x80u | (value & 0x3fu));
        return 3;
    }
    bytes[0] = (char)(0xf0u | (value >> 18));
    bytes[1] = (char)(0x80u | ((value >> 12) & 0x3fu));
    bytes[2] = (char)(0x80u | ((value >> 6) & 0x3fu));
    bytes[3] = (char)(0x80u | (value & 0x3fu));
    return 4;
}

static ArgandResult prepare_glyph(ArgandTextLayout *layout, LayoutItem *item, LayoutScratch scratch,
                                  ArgandByteView *out)
{
    if (item->presentation == ARGAND_GLYPH_TAB) {
        *out = space;
        return ARGAND_RESULT_OK;
    }
    if (item->presentation == ARGAND_GLYPH_PRESENTATION_REPLACEMENT) {
        *out = replacement;
        return ARGAND_RESULT_OK;
    }
    const ArgandByteView source = {layout->source.data + item->source.begin,
                              item->source.end - item->source.begin};
    if (item->presentation == ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK) {
        if (source.count > SIZE_MAX - 3) return ARGAND_RESULT_OUT_OF_RANGE;
        const size_t bytes = 3 + source.count;
        item->transformed = argand_allocate(&layout->allocator, bytes, 1);
        if (!item->transformed) return ARGAND_RESULT_ALLOCATION_FAILED;
        item->allocated = bytes;
        const size_t base = encode_scalar(0x25cc, item->transformed);
        memcpy(item->transformed + base, source.data, source.count);
        *out = (ArgandByteView){item->transformed, bytes};
        return ARGAND_RESULT_OK;
    }

    const size_t start = item->first_scalar;
    bool changed = false;
    size_t total = 0, cursor = item->source.begin;
    for (size_t s = start; cursor < item->source.end; ++s) {
        uint32_t scalar;
        (void)argand_utf8_decode(layout->source, &cursor, &scalar);
        const uint32_t display = scratch.scalars[s].display;
        changed = changed || display != scalar;
        char bytes[4];
        const size_t width = encode_scalar(display, bytes);
        if (width > SIZE_MAX - total) return ARGAND_RESULT_OUT_OF_RANGE;
        total += width;
    }
    if (!changed) {
        *out = source;
        return ARGAND_RESULT_OK;
    }

    item->transformed = argand_allocate(&layout->allocator, total, 1);
    if (!item->transformed) return ARGAND_RESULT_ALLOCATION_FAILED;
    item->allocated = total;
    size_t written = 0;
    cursor = item->source.begin;
    for (size_t s = start; cursor < item->source.end; ++s) {
        uint32_t scalar;
        (void)argand_utf8_decode(layout->source, &cursor, &scalar);
        written += encode_scalar(scratch.scalars[s].display, item->transformed + written);
    }
    const ArgandByteView mirrored = {item->transformed, written};
    ArgandGlyphMetrics metrics;
    /* A Unicode mirror substitution can have different terminal width.
     * Keep the resolved bidi level for renderers that can mirror without
     * changing cell metrics. */
    if (argand_glyph_measure(mirrored, layout->width, &metrics) != ARGAND_RESULT_OK ||
        metrics.columns != item->intrinsic ||
        (metrics.presentation != ARGAND_GLYPH_PRESENTATION_TEXT && metrics.presentation != ARGAND_GLYPH_PRESENTATION_EMOJI)) {
        argand_release(&layout->allocator, item->transformed, item->allocated, 1);
        item->transformed = NULL;
        item->allocated = 0;
        *out = source;
    } else {
        *out = mirrored;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult place_item(ArgandTextLayout *layout, LayoutItem *item, LayoutScratch scratch,
                               uint8_t level, ArgandCellPoint *cursor)
{
    const bool rtl = level & 1u;
    const ArgandCellPoint left = *cursor;
    cursor->x += (int32_t)item->columns;
    item->leading = (LayoutCaret){rtl ? *cursor : left, true};
    item->trailing = (LayoutCaret){rtl ? left : *cursor, true};
    if (!item->columns) return ARGAND_RESULT_OK;

    ArgandByteView glyph;
    ArgandResult result = prepare_glyph(layout, item, scratch, &glyph);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCaret leading = {.offset = item->source.begin, .affinity = ARGAND_CARET_LEADING};
    const ArgandCaret trailing = {.offset = item->source.end, .affinity = ARGAND_CARET_TRAILING};
    layout->glyphs[layout->glyph_count++] = (LayoutGlyph){
        {.id = item->id, .source = item->source, .glyph = glyph, .position = left, .columns = item->columns, .bidi_level = level},
        rtl ? trailing : leading, rtl ? leading : trailing
    };
    return ARGAND_RESULT_OK;
}

static void place_marker(ArgandTextLayout *layout, LayoutRow *row, uint32_t columns, ArgandCellPoint *cursor)
{
    const size_t byte = boundary_byte(layout, row->end);
    const ArgandCaret caret = {.offset = byte, .affinity = ARGAND_CARET_LEADING};
    layout->glyphs[layout->glyph_count++] = (LayoutGlyph){
        {.id = 0, .source = {byte, byte}, .glyph = ellipsis, .position = *cursor, .columns = columns, .bidi_level = row->base}, caret, caret
    };
    const ArgandCellPoint left = *cursor;
    cursor->x += (int32_t)columns;
    const LayoutCaret anchor = {row->base & 1u ? *cursor : left, true};
    if (row->end < layout->item_count) layout->items[row->end].leading = anchor;
    else layout->end = anchor;
}

static int32_t row_origin(const ArgandTextLayout *layout, const LayoutRow *row, ArgandAlign align)
{
    const int32_t padding = (int32_t)(layout->size.columns - row->columns);
    if (align == ARGAND_ALIGN_CENTER) return padding / 2;
    const bool rtl = row->base & 1u;
    return (align == ARGAND_ALIGN_START ? rtl : !rtl) ? padding : 0;
}

static ArgandResult place_logical_range(ArgandTextLayout *layout, size_t first, size_t end,
                                        LayoutScratch scratch, uint8_t level, ArgandCellPoint *cursor)
{
    for (size_t at = first; at < end;) {
        const size_t index = level & 1u ? --end : at++;
        ArgandResult result = place_item(layout, &layout->items[index], scratch, level, cursor);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

/* Reinsert X9-only clusters beside their nearest following logical
 * representative, or beside the last preceding one at the segment end.
 * This preserves cell geometry for BN controls with visible replacements. */
static ArgandResult place_visual_segment(ArgandTextLayout *layout, LayoutScratch scratch,
                                      size_t first, size_t end, size_t count, ArgandCellPoint *cursor)
{
    if (!count)
        return place_logical_range(layout, first, end, scratch, layout->items[first].base, cursor);
    size_t trailing = end;
    while (trailing > first && layout->items[trailing - 1].representative == SIZE_MAX) --trailing;
    for (size_t i = 0; i < count; ++i) {
        const ArgandBidiVisual display = scratch.visual[i];
        const size_t index = scratch.scalars[display.logical_index].item;
        LayoutItem *item = &layout->items[index];
        if (item->representative != display.logical_index) continue;

        size_t before = index;
        while (before > first && layout->items[before - 1].representative == SIZE_MAX) --before;
        const bool rtl = display.level & 1u;
        const bool last = index + 1 == trailing;
        ArgandResult result = ARGAND_RESULT_OK;
        if (rtl && last)
            result = place_logical_range(layout, trailing, end, scratch, display.level, cursor);
        else if (!rtl)
            result = place_logical_range(layout, before, index, scratch, display.level, cursor);
        if (result == ARGAND_RESULT_OK)
            result = place_item(layout, item, scratch, display.level, cursor);
        if (result != ARGAND_RESULT_OK) return result;
        if (rtl)
            result = place_logical_range(layout, before, index, scratch, display.level, cursor);
        else if (last)
            result = place_logical_range(layout, trailing, end, scratch, display.level, cursor);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult order_row(ArgandTextLayout *layout, LayoutRow *row, LayoutScratch scratch,
                              size_t *scan, ArgandCellPoint *cursor)
{
    while (*scan < scratch.scalar_count && scratch.scalars[*scan].item < row->start) ++*scan;
    while (*scan < scratch.scalar_count && scratch.scalars[*scan].item < row->end) {
        const size_t first = *scan;
        ArgandBidiScalar scalar;
        (void)argand_bidi_scalar(scratch.bidi, first, &scalar);
        const size_t begin = scalar.source.begin;
        do {
            (void)argand_bidi_scalar(scratch.bidi, *scan, &scalar);
            if (scratch.scalars[(*scan)++].separator) break;
        } while (*scan < scratch.scalar_count && scratch.scalars[*scan].item < row->end);

        size_t count;
        ArgandResult result = argand_bidi_reorder_line(scratch.bidi, (ArgandByteSpan){begin, scalar.source.end},
                                                       scratch.visual, scratch.scalar_count, &count);
        if (result != ARGAND_RESULT_OK) return result;
        for (size_t i = 0; i < count; ++i) {
            const ArgandBidiVisual display = scratch.visual[i];
            scratch.scalars[display.logical_index].display = display.display_scalar;
        }
        result = place_visual_segment(layout, scratch, scratch.scalars[first].item,
                                      scratch.scalars[*scan - 1].item + 1, count, cursor);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult place_rows(ArgandTextLayout *layout, LayoutScratch scratch, const ArgandTextLayoutOptions *options)
{
    if (!layout->size.columns || !layout->row_count) return ARGAND_RESULT_OK;
    ArgandGlyphMetrics marker;
    (void)argand_glyph_measure(ellipsis, options->width, &marker);
    size_t scan = 0;
    for (size_t r = 0; r < layout->row_count; ++r) {
        LayoutRow *row = &layout->rows[r];
        const int32_t x = row_origin(layout, row, options->align);
        ArgandCellPoint cursor = {x, (int32_t)r};
        const ArgandCellPoint line_start = {x + ((row->base & 1u) ? (int32_t)row->columns : 0), (int32_t)r};
        row->first_glyph = layout->glyph_count;
        if (row->marked && (row->base & 1u)) place_marker(layout, row, marker.columns, &cursor);
        ArgandResult result = order_row(layout, row, scratch, &scan, &cursor);
        if (result != ARGAND_RESULT_OK) return result;
        if (row->marked && !(row->base & 1u)) place_marker(layout, row, marker.columns, &cursor);
        row->glyph_count = layout->glyph_count - row->first_glyph;

        const LayoutCaret line_lead = row->start < row->end ? layout->items[row->start].leading :
                                                               (LayoutCaret){line_start, true};
        const LayoutCaret line_tail = row->start < row->end ? layout->items[row->end - 1].trailing :
                                                               (LayoutCaret){line_start, true};
        if (r == 0 && (!row->clipped || row->start < row->end || row->marked))
            layout->start = row->start < layout->item_count && layout->items[row->start].leading.available ?
                            layout->items[row->start].leading : line_lead;
        if (r && layout->rows[r - 1].newline != SIZE_MAX)
            layout->items[layout->rows[r - 1].newline].trailing = line_lead;
        if (row->newline != SIZE_MAX && !row->clipped)
            layout->items[row->newline].leading = line_tail;
        if (!row->clipped && row->end == layout->item_count) layout->end = line_tail;

        if (!row->glyph_count && !row->clipped) {
            row->empty_caret = (ArgandCaret){.offset = boundary_byte(layout, row->start), .affinity = ARGAND_CARET_LEADING};
            row->empty_anchor = true;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult create_layout(const ArgandAllocator *allocator, ArgandByteView input, const ArgandText *original,
                                  const ArgandTextLayoutOptions *options, ArgandTextLayout **out)
{
    ArgandAllocator resolved;
    if (!out || !argand_text_layout_options_valid(options) || !argand_allocator_get(allocator, &resolved))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!input.data && input.count) return ARGAND_RESULT_INVALID_ARGUMENT;

    ArgandTextLayout *layout = argand_allocate(&resolved, sizeof(*layout), ARGAND_ALIGNMENT(ArgandTextLayout));
    if (!layout) return ARGAND_RESULT_ALLOCATION_FAILED;
    *layout = (ArgandTextLayout){.allocator = resolved, .source = input, .width = options->width};
    if (original && input.count) {
        layout->owned = argand_allocate(&resolved, input.count, 1);
        if (!layout->owned) {
            argand_text_layout_destroy(layout);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(layout->owned, input.data, input.count);
        layout->source.data = layout->owned;
    }
    LayoutScratch scratch = {0};
    ArgandResult result = initialize_items(layout, original, options->width);
    if (result == ARGAND_RESULT_OK && (options->wrap == ARGAND_WRAP_WORD || options->wrap == ARGAND_WRAP_GROUP))
        result = initialize_breaks(layout);
    if (result == ARGAND_RESULT_OK) result = initialize_bidi(layout, options->base_direction, &scratch);
    if (result == ARGAND_RESULT_OK) result = plan_rows(layout, options);
    if (result == ARGAND_RESULT_OK) result = place_rows(layout, scratch, options);
    release_scratch(&resolved, scratch);
    if (result != ARGAND_RESULT_OK) {
        argand_text_layout_destroy(layout);
        return result;
    }
    *out = layout;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_layout_create(const ArgandAllocator *allocator, const ArgandText *text,
                                       const ArgandTextLayoutOptions *options, ArgandTextLayout **out)
{
    if (!text) return ARGAND_RESULT_INVALID_ARGUMENT;
    return create_layout(allocator, argand_text_bytes(text), text, options, out);
}

ArgandResult argand_text_layout_create_borrowed(const ArgandAllocator *allocator, ArgandByteView text,
                                                const ArgandTextLayoutOptions *options, ArgandTextLayout **out)
{
    return create_layout(allocator, text, NULL, options, out);
}

void argand_text_layout_destroy(ArgandTextLayout *layout)
{
    if (!layout) return;
    const ArgandAllocator allocator = layout->allocator;
    for (size_t i = 0; layout->items && i < layout->item_count; ++i) {
        LayoutItem *item = &layout->items[i];
        argand_release(&allocator, item->transformed, item->allocated, 1);
    }
    argand_release(&allocator, layout->glyphs, (2 * layout->item_count + 1) * sizeof(LayoutGlyph),
                   ARGAND_ALIGNMENT(LayoutGlyph));
    argand_release(&allocator, layout->rows, (layout->item_count + 1) * sizeof(LayoutRow),
                   ARGAND_ALIGNMENT(LayoutRow));
    argand_release(&allocator, layout->items, layout->item_count * sizeof(LayoutItem), ARGAND_ALIGNMENT(LayoutItem));
    argand_release(&allocator, layout->owned, layout->source.count, 1);
    argand_release(&allocator, layout, sizeof(*layout), ARGAND_ALIGNMENT(ArgandTextLayout));
}

ArgandWidthPolicy argand_text_layout_width_policy(const ArgandTextLayout *layout)
{
    return layout->width;
}

ArgandCellSize argand_text_layout_size(const ArgandTextLayout *layout)
{
    return layout ? layout->size : (ArgandCellSize){0};
}

ArgandByteView argand_text_layout_source(const ArgandTextLayout *layout)
{
    return layout ? layout->source : (ArgandByteView){0};
}

size_t argand_text_layout_cluster_count(const ArgandTextLayout *layout)
{
    return layout ? layout->glyph_count : 0;
}

ArgandResult argand_text_layout_cluster(const ArgandTextLayout *layout, size_t index, ArgandClusterView *out)
{
    if (!layout || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= layout->glyph_count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = layout->glyphs[index].view;
    return ARGAND_RESULT_OK;
}

static int32_t right_edge(const LayoutGlyph *glyph)
{
    return glyph->view.position.x + (int32_t)glyph->view.columns;
}

ArgandResult argand_text_layout_hit(const ArgandTextLayout *layout, ArgandCellPoint cell, ArgandCaret *out)
{
    if (!layout || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (cell.x < 0 || cell.y < 0 || !layout->size.columns ||
        (uint32_t)cell.x > layout->size.columns || (size_t)cell.y >= layout->row_count)
        return ARGAND_RESULT_OUT_OF_RANGE;

    const LayoutRow *row = &layout->rows[cell.y];
    if (!row->glyph_count) {
        if (!row->empty_anchor) return ARGAND_RESULT_OUT_OF_RANGE;
        *out = row->empty_caret;
        return ARGAND_RESULT_OK;
    }

    const LayoutGlyph *glyphs = layout->glyphs + row->first_glyph;
    size_t lo = 0, hi = row->glyph_count - 1;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (cell.x > right_edge(&glyphs[mid])) lo = mid + 1;
        else hi = mid;
    }
    const LayoutGlyph *glyph = &glyphs[lo];
    const int32_t left = glyph->view.position.x, right = right_edge(glyph);
    if (cell.x <= left) *out = glyph->on_left;
    else if (cell.x >= right) *out = glyph->on_right;
    else *out = cell.x - left < right - cell.x ? glyph->on_left : glyph->on_right;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_layout_caret_position(const ArgandTextLayout *layout, ArgandCaret caret,
                                               ArgandCellPoint *out)
{
    if (!layout || !out || (caret.affinity != ARGAND_CARET_LEADING && caret.affinity != ARGAND_CARET_TRAILING))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (caret.offset > layout->source.count) return ARGAND_RESULT_OUT_OF_RANGE;
    const bool leading = caret.affinity == ARGAND_CARET_LEADING;
    LayoutCaret found = {0};
    if (leading && caret.offset == layout->source.count) {
        found = layout->end;
    } else if (!leading && caret.offset == 0) {
        found = layout->start;
    } else {
        size_t lo = 0, hi = layout->item_count;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            const LayoutItem *item = &layout->items[mid];
            const size_t byte = leading ? item->source.begin : item->source.end;
            if (caret.offset < byte) hi = mid;
            else if (caret.offset > byte) lo = mid + 1;
            else {
                found = leading ? item->leading : item->trailing;
                break;
            }
        }
    }
    if (!found.available) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = found.point;
    return ARGAND_RESULT_OK;
}
