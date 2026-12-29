#include <argand/present.h>

#include "allocator.h"
#include "frame_internal.h"
#include "present_internal.h"
#include "present_direct.h"
#include "present_pictures.h"

#include <string.h>

/* The loop over the cells is compiled twice, and a compiler then leaves out of line what both use. */
#if defined(__GNUC__)
#define ALWAYS_INLINE inline __attribute__((always_inline))
#define OUT_OF_THE_WAY __attribute__((noinline, cold))
#elif defined(_MSC_VER)
#define ALWAYS_INLINE __forceinline
#define OUT_OF_THE_WAY __declspec(noinline)
#else
#define ALWAYS_INLINE inline
#define OUT_OF_THE_WAY
#endif

#define LITERAL(text) ((ArgandByteView){text, sizeof(text) - 1})

/* What one terminal column was presented as. A slot starts at a column of
 * nonzero width; the column after a two-column slot has width zero. */
typedef struct DiffCell {
    ArgandRgba foreground_in, background_in;  /* the frame style the codes resolve */
    uint32_t foreground, background;          /* terminal colour codes, as they were sent */
    uint32_t glyph, bytes;                    /* the frame glyph, copied into the grid pool */
    uint32_t link;                            /* in the differ's own table; zero for none, and for one that is not sent */
    uint8_t width, columns, glyph_class, kind;
    uint8_t letters;                       /* the ARGAND_LETTERS_ marks that are sent with it */
    bool blank;                            /* goes out as spaces: its foreground is not seen and not sent */
    bool held;                             /* shows colours within the tolerance, and not the cell's own */
    bool picture;                          /* a placeholder, whose foreground is a number and no colour */
    bool pixels;                           /* spaces under an image: whatever is written here ends it */
} DiffCell;

typedef struct DiffGrid {
    DiffCell *cells;
    size_t cell_capacity;
    char *pool;
    size_t pool_count, pool_capacity;
    ArgandCellSize size;
} DiffGrid;

/* The presenter settings a resolved grid depends on. */
typedef struct DiffConfig {
    ArgandColorMode color;
    bool utf8, half_blocks, braille, links;
    uint32_t link_bytes, letters;
    ArgandWidthPolicy width;
    ArgandRgba matte;
    size_t palette_count;
    ArgandRgba palette[256];
} DiffConfig;

enum { COLOR_SLOTS = 4096, GLYPH_SLOTS = 1024, GLYPH_KEY = 13 };
#define DEFAULT_COLOR UINT32_MAX   /* after SGR 0: no truecolor or index code */

typedef struct ColorSlot {
    uint32_t foreground_in, background_in, foreground, background;
    bool used;
} ColorSlot;

typedef struct GlyphSlot {
    uint8_t bytes, columns, glyph_class;
    char glyph[GLYPH_KEY];
} GlyphSlot;

struct ArgandAnsiDiff {
    ArgandAllocator allocator;
    DiffGrid grids[2];
    unsigned current;          /* the grid of the latest successful present */
    bool retained;             /* grids[current] is a resolution under `config` */
    bool shown;                /* and the terminal shows it */
    bool configured, sgr_known;
    uint8_t tolerance;
    size_t held;               /* columns that show colours within the tolerance, and not their own */
    uint64_t generation;       /* the tree generation grids[current] shows, from the damage it came with; 0 unknown */
    size_t rows_kept;          /* of the present in progress */
    uint32_t sgr_foreground, sgr_background;
    DiffConfig config;
    ArgandAnsiBuffer buffer;
    ArgandLinkTable links;     /* the addresses of what the terminal shows, which may come from any frame */
    bool had_pictures;         /* the grid shown last may hold placeholders */
    bool cut;                  /* a write failed, and what got through may have left a link open */
    ArgandPictureSender pictures;
    DirectPainter direct;
    ArgandAnsiDiffStats stats;
    ColorSlot colors[COLOR_SLOTS];
    GlyphSlot glyphs[GLYPH_SLOTS];
};

ARGAND_DECLARE_ALIGNMENT(ArgandAnsiDiff);
ARGAND_DECLARE_ALIGNMENT(DiffCell);

ArgandResult argand_ansi_diff_create(const ArgandAllocator *provided, ArgandAnsiDiff **out)
{
    ArgandAllocator allocator;
    if (!out || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandAnsiDiff *diff = argand_allocate(&allocator, sizeof(*diff), ARGAND_ALIGNMENT(ArgandAnsiDiff));
    if (!diff) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(diff, 0, sizeof(*diff));
    diff->allocator = allocator;
    diff->buffer.allocator = allocator;
    argand_links_init(&diff->links, &allocator);
    argand_sender_init(&diff->pictures, &allocator);
    argand_direct_init(&diff->direct, &allocator);
    *out = diff;
    return ARGAND_RESULT_OK;
}

static void release_grid(const ArgandAllocator *allocator, DiffGrid *grid)
{
    argand_release(allocator, grid->cells, grid->cell_capacity * sizeof(DiffCell), ARGAND_ALIGNMENT(DiffCell));
    argand_release(allocator, grid->pool, grid->pool_capacity, 1);
    *grid = (DiffGrid){0};
}

void argand_ansi_diff_destroy(ArgandAnsiDiff *diff)
{
    if (!diff) return;
    const ArgandAllocator allocator = diff->allocator;
    release_grid(&allocator, &diff->grids[0]);
    release_grid(&allocator, &diff->grids[1]);
    argand_ansi_buffer_release(&diff->buffer);
    argand_links_release(&diff->links);
    argand_sender_release(&diff->pictures);
    argand_direct_release(&diff->direct);
    argand_release(&allocator, diff, sizeof(*diff), ARGAND_ALIGNMENT(ArgandAnsiDiff));
}

void argand_ansi_diff_invalidate(ArgandAnsiDiff *diff)
{
    if (!diff) return;
    diff->shown = false;
    diff->sgr_known = false;
    diff->generation = 0;
    diff->pictures.lost = true;
}

ArgandResult argand_ansi_diff_set_tolerance(ArgandAnsiDiff *diff, uint8_t levels)
{
    if (!diff || levels > ARGAND_ANSI_TOLERANCE_LIMIT) return ARGAND_RESULT_INVALID_ARGUMENT;
    diff->tolerance = levels;
    return ARGAND_RESULT_OK;
}

size_t argand_ansi_diff_held(const ArgandAnsiDiff *diff)
{
    return diff && diff->shown ? diff->held : 0;
}

bool argand_ansi_diff_pending(const ArgandAnsiDiff *diff)
{
    return diff && (diff->pictures.waiting || diff->direct.waiting);
}

ArgandAnsiDiffStats argand_ansi_diff_stats(const ArgandAnsiDiff *diff)
{
    return diff ? diff->stats : (ArgandAnsiDiffStats){0};
}

static DiffConfig config_of(const ArgandAnsiPresenter *presenter)
{
    const ArgandTerminalCapabilities caps = presenter->capabilities;
    DiffConfig config;
    memset(&config, 0, sizeof(config));
    config.color = caps.color;
    config.utf8 = caps.utf8;
    config.half_blocks = caps.glyphs & ARGAND_GLYPH_SET_HALF_BLOCKS;
    config.braille = caps.glyphs & ARGAND_GLYPH_SET_BRAILLE;
    config.width = caps.width;
    config.links = caps.links;
    config.link_bytes = caps.links ? caps.link_bytes : 0;
    config.letters = caps.letters;
    if (caps.color != ARGAND_COLOR_MONO) config.matte = (ArgandRgba){presenter->matte.red, presenter->matte.green,
                                                                     presenter->matte.blue, 0};
    if (argand_color_by_palette(caps.color)) {
        const ArgandPaletteView palette = argand_presenter_palette(presenter);
        config.palette_count = palette.count;
        memcpy(config.palette, palette.colors, palette.count * sizeof(ArgandRgba));
    }
    return config;
}

static bool same_rgba(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static bool same_config(const DiffConfig *a, const DiffConfig *b)
{
    return a->color == b->color && a->utf8 == b->utf8 && a->half_blocks == b->half_blocks &&
           a->braille == b->braille && a->width.ambiguous == b->width.ambiguous &&
           a->width.emoji == b->width.emoji && a->links == b->links && a->link_bytes == b->link_bytes && a->letters == b->letters && same_rgba(a->matte, b->matte) &&
           a->palette_count == b->palette_count &&
           !memcmp(a->palette, b->palette, a->palette_count * sizeof(ArgandRgba));
}

/* A change of any setting the resolution depends on starts over. */
static void configure(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter)
{
    const DiffConfig config = config_of(presenter);
    if (diff->configured && same_config(&diff->config, &config)) return;
    diff->config = config;
    diff->configured = true;
    diff->retained = diff->shown = diff->sgr_known = false;
    memset(diff->colors, 0, sizeof(diff->colors));
    memset(diff->glyphs, 0, sizeof(diff->glyphs));
}

static uint32_t pack(ArgandRgba color)
{
    return (uint32_t)color.red << 24 | (uint32_t)color.green << 16 | (uint32_t)color.blue << 8 | color.alpha;
}

static ALWAYS_INLINE ArgandResult resolve_colors(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, ArgandRgba foreground,
                                   ArgandRgba background, uint32_t *fg_code, uint32_t *bg_code)
{
    const uint32_t fg = pack(foreground), bg = pack(background);
    const uint32_t hash = (fg * UINT32_C(0x9e3779b1)) ^ (bg * UINT32_C(0x85ebca77));
    ColorSlot *slot = &diff->colors[(hash ^ hash >> 15) & (COLOR_SLOTS - 1)];
    if (slot->used && slot->foreground_in == fg && slot->background_in == bg) {
        *fg_code = slot->foreground;
        *bg_code = slot->background;
        return ARGAND_RESULT_OK;
    }
    const ArgandResult result = argand_ansi_cell_colors(presenter, (ArgandCellStyle){.foreground = foreground, .background = background}, fg_code, bg_code);
    if (result == ARGAND_RESULT_OK) *slot = (ColorSlot){fg, bg, *fg_code, *bg_code, true};
    return result;
}

static ALWAYS_INLINE uint8_t classify(ArgandAnsiDiff *diff, ArgandTerminalCapabilities caps, ArgandByteView glyph, uint8_t width)
{
    if (glyph.count <= 1 || glyph.count > GLYPH_KEY) return argand_ansi_glyph_class(caps, glyph, width);
    uint32_t hash = UINT32_C(2166136261) ^ width;
    for (size_t i = 0; i < glyph.count; ++i) hash = (hash ^ (unsigned char)glyph.data[i]) * UINT32_C(16777619);
    GlyphSlot *slot = &diff->glyphs[(hash ^ hash >> 16) & (GLYPH_SLOTS - 1)];
    if (slot->bytes == glyph.count && slot->columns == width && !memcmp(slot->glyph, glyph.data, glyph.count))
        return slot->glyph_class;
    const uint8_t glyph_class = argand_ansi_glyph_class(caps, glyph, width);
    slot->bytes = (uint8_t)glyph.count;
    slot->columns = width;
    slot->glyph_class = glyph_class;
    memcpy(slot->glyph, glyph.data, glyph.count);
    return glyph_class;
}

static ArgandResult prepare_grid(const ArgandAllocator *allocator, DiffGrid *grid, ArgandCellSize size)
{
    const size_t cells = (size_t)size.columns * size.rows;
    if (size.rows && cells / size.rows != size.columns) return ARGAND_RESULT_OUT_OF_RANGE;
    if (cells > grid->cell_capacity) {
        if (cells > SIZE_MAX / sizeof(DiffCell)) return ARGAND_RESULT_OUT_OF_RANGE;
        DiffCell *storage = argand_allocate(allocator, cells * sizeof(DiffCell), ARGAND_ALIGNMENT(DiffCell));
        if (!storage) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_release(allocator, grid->cells, grid->cell_capacity * sizeof(DiffCell), ARGAND_ALIGNMENT(DiffCell));
        grid->cells = storage;
        grid->cell_capacity = cells;
    }
    grid->size = size;
    grid->pool_count = 0;
    return ARGAND_RESULT_OK;
}

static ALWAYS_INLINE ArgandResult pool_append(const ArgandAllocator *allocator, DiffGrid *grid, ArgandByteView glyph, uint32_t *offset)
{
    if (glyph.count > UINT32_MAX - grid->pool_count) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t needed = grid->pool_count + glyph.count;
    if (needed > grid->pool_capacity) {
        size_t capacity = grid->pool_capacity ? grid->pool_capacity : 4096;
        while (capacity < needed) capacity *= 2;
        char *pool = argand_allocate(allocator, capacity, 1);
        if (!pool) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (grid->pool_count) memcpy(pool, grid->pool, grid->pool_count);
        argand_release(allocator, grid->pool, grid->pool_capacity, 1);
        grid->pool = pool;
        grid->pool_capacity = capacity;
    }
    *offset = (uint32_t)grid->pool_count;
    if (glyph.count) memcpy(grid->pool + grid->pool_count, glyph.data, glyph.count);
    grid->pool_count = needed;
    return ARGAND_RESULT_OK;
}

/* The bytes a resolved slot goes out as. `based` holds 3 + ARGAND_ANSI_BASED_LIMIT bytes. */
static ArgandByteView slot_bytes(const DiffGrid *grid, const DiffCell *cell, char *based)
{
    const ArgandByteView glyph = {cell->bytes ? grid->pool + cell->glyph : NULL, cell->bytes};
    return argand_ansi_glyph_bytes((ArgandAnsiGlyphKind)cell->kind,
                                   argand_ansi_glyph_candidate(cell->glyph_class, glyph, based), cell->width);
}

/* Whether two truecolor codes differ by no more than `levels` in each channel. */
static bool near_to(uint32_t a, uint32_t b, int levels)
{
    if (a == b) return true;
    if (a == DEFAULT_COLOR || b == DEFAULT_COLOR) return false;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        const int apart = (int)(a >> shift & 0xff) - (int)(b >> shift & 0xff);
        if (apart > levels || apart < -levels) return false;
    }
    return true;
}

typedef struct Emitter {
    ArgandAnsiBuffer *buffer;
    const DiffGrid *grid;
    const ArgandLinkTable *links;
    ArgandColorMode mode;
    bool sgr_known, cursor_known;
    uint32_t link;             /* the one that is open; none at the start and at the end of a frame */
    uint32_t letters;          /* the marks that are on; none at the start and at the end of a frame */
    uint32_t foreground, background, x, y;
    size_t cells, runs;
} Emitter;

static unsigned digits(uint32_t value)
{
    unsigned count = 1;
    while (value >= 10) value /= 10, ++count;
    return count;
}

static size_t forward_cost(uint32_t columns)
{
    return columns == 1 ? 3 : 3 + digits(columns);
}

static char *put_forward(char *at, uint32_t columns)
{
    *at++ = '\x1b';
    *at++ = '[';
    if (columns != 1) at = argand_ansi_put_decimal(at, columns);
    *at++ = 'C';
    return at;
}

static ArgandResult set_link(Emitter *e, uint32_t link)
{
    const ArgandLinkEntry *entry = argand_links_find(e->links, link);
    if (e->link == link) return ARGAND_RESULT_OK;
    char *at = argand_ansi_buffer_reserve(e->buffer, ARGAND_ANSI_LINK_START + sizeof ARGAND_ANSI_LINK_END + (entry ? entry->bytes : 0));
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *const start = at;
    const ArgandByteView end = entry ? LITERAL(ARGAND_ANSI_STRING_END) : LITERAL(ARGAND_ANSI_LINK_END);
    if (entry) {
        at = argand_ansi_put_link(at, entry->hash);
        memcpy(at, entry->address, entry->bytes);
        at += entry->bytes;
    }
    memcpy(at, end.data, end.count);
    e->buffer->count += (size_t)(at + end.count - start);
    e->link = link;
    return ARGAND_RESULT_OK;
}

static ArgandResult set_letters(Emitter *e, uint32_t letters)
{
    if (e->letters == letters) return ARGAND_RESULT_OK;
    char *at = argand_ansi_buffer_reserve(e->buffer, ARGAND_ANSI_LETTERS);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    e->buffer->count += (size_t)(argand_ansi_put_letters(at, e->letters, letters) - at);
    e->letters = letters;
    return ARGAND_RESULT_OK;
}

/* Append one slot's link, letter and colour changes and bytes; the cursor advances by its width. */
static ALWAYS_INLINE ArgandResult put_slot(Emitter *e, const DiffCell *cell, ArgandByteView bytes)
{
    if (cell->link != e->link) {
        const ArgandResult result = set_link(e, cell->link);
        if (result != ARGAND_RESULT_OK) return result;
    }
    char *at = argand_ansi_buffer_reserve(e->buffer, 48 + ARGAND_ANSI_LETTERS + bytes.count);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *const start = at;
    if (!e->sgr_known) {
        memcpy(at, "\x1b[0m", 4);
        at += 4;
        e->sgr_known = true;
        e->foreground = e->background = DEFAULT_COLOR;
        e->letters = 0;
    }
    if (cell->letters != e->letters) {
        at = argand_ansi_put_letters(at, e->letters, cell->letters);
        e->letters = cell->letters;
    }
    const bool ink = !cell->blank && cell->foreground != e->foreground, ground = cell->background != e->background;
    if (e->mode != ARGAND_COLOR_MONO && (ink || ground)) {
        *at++ = '\x1b';
        *at++ = '[';
        /* The number of a picture is said in full also where colors are said by their index. */
        if (ink) at = argand_ansi_put_color(at, cell->picture ? ARGAND_COLOR_TRUECOLOR : e->mode, true, cell->foreground);
        if (ink && ground) *at++ = ';';
        if (ground) at = argand_ansi_put_color(at, e->mode, false, cell->background);
        *at++ = 'm';
        if (ink) e->foreground = cell->foreground;
        e->background = cell->background;
    }
    memcpy(at, bytes.data, bytes.count);
    at += bytes.count;
    e->buffer->count += (size_t)(at - start);
    e->x += cell->width;
    return ARGAND_RESULT_OK;
}

/* Rewriting an unchanged gap is cheaper than moving over it when its slots
 * need no colour change and their bytes are fewer than the move. */
static bool bridge(Emitter *e, const DiffCell *row, uint32_t to, size_t limit)
{
    size_t bytes = 0;
    char based[3 + ARGAND_ANSI_BASED_LIMIT];
    for (uint32_t x = e->x; x < to; x += row[x].width) {
        const DiffCell *cell = &row[x];
        if (!cell->width || cell->pixels || cell->link != e->link || cell->letters != e->letters || (e->mode != ARGAND_COLOR_MONO &&
                             ((!cell->blank && cell->foreground != e->foreground) || cell->background != e->background)))
            return false;
        bytes += slot_bytes(e->grid, cell, based).count;
        if (bytes >= limit) return false;
    }
    return true;
}

static ArgandResult move_to(Emitter *e, const DiffCell *row, uint32_t x, uint32_t y)
{
    if (e->cursor_known && e->y == y && e->x == x) return ARGAND_RESULT_OK;
    if (e->cursor_known && e->y == y && e->x < x && e->sgr_known && bridge(e, row, x, forward_cost(x - e->x))) {
        char based[3 + ARGAND_ANSI_BASED_LIMIT];
        while (e->x < x) {
            const ArgandResult result = put_slot(e, &row[e->x], slot_bytes(e->grid, &row[e->x], based));
            if (result != ARGAND_RESULT_OK) return result;
        }
        return ARGAND_RESULT_OK;
    }
    char *at = argand_ansi_buffer_reserve(e->buffer, 32);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *const start = at;
    const size_t absolute = x ? 4 + digits(y + 1) + digits(x + 1) : 3 + digits(y + 1);
    if (e->cursor_known && e->y == y && e->x < x && forward_cost(x - e->x) < absolute) {
        at = put_forward(at, x - e->x);
    } else if (e->cursor_known && e->y + 1 == y && 2 + (x ? forward_cost(x) : 0) < absolute) {
        *at++ = '\r';
        *at++ = '\n';
        if (x) at = put_forward(at, x);
    } else {
        *at++ = '\x1b';
        *at++ = '[';
        at = argand_ansi_put_decimal(at, y + 1);
        if (x) {
            *at++ = ';';
            at = argand_ansi_put_decimal(at, x + 1);
        }
        *at++ = 'H';
    }
    e->buffer->count += (size_t)(at - start);
    e->cursor_known = true;
    e->x = x;
    e->y = y;
    ++e->runs;
    return ARGAND_RESULT_OK;
}

/* The left neighbour a cell's separation is checked against. */
typedef struct Left {
    ArgandAnsiGlyphKind kind;
    uint8_t glyph_class, width;
    ArgandByteView glyph;
    bool present;
} Left;

static ArgandByteView left_bytes(const Left *left, char *based)
{
    if (!left->present) return (ArgandByteView){0};
    return argand_ansi_glyph_bytes(left->kind, argand_ansi_glyph_candidate(left->glyph_class, left->glyph, based),
                                   left->width);
}

/* Whether the damage leaves row y alone. */
static bool row_untouched(const ArgandDamageView *damage, uint32_t y)
{
    for (size_t i = 0; i < damage->count; ++i) {
        const ArgandCellRect r = damage->rects[i];
        if (r.size.columns && (int64_t)y >= r.origin.y && (int64_t)y < (int64_t)r.origin.y + r.size.rows) return false;
    }
    return true;
}

/* Row y of the grid shown, as it was: its cells and their glyph bytes, which go into the next grid's pool. */
static ArgandResult keep_row(ArgandAnsiDiff *diff, const DiffGrid *old, DiffGrid *next, uint32_t y, uint32_t columns, size_t *held)
{
    const DiffCell *from = old->cells + (size_t)y * columns;
    DiffCell *to = next->cells + (size_t)y * columns;
    for (uint32_t x = 0; x < columns; ++x) {
        DiffCell cell = from[x];
        uint32_t offset;
        const ArgandResult result = pool_append(&diff->allocator, next, (ArgandByteView){old->pool + cell.glyph, cell.bytes}, &offset);
        if (result != ARGAND_RESULT_OK) return result;
        cell.glyph = offset;
        if (cell.held) *held += cell.width;
        to[x] = cell;
    }
    return ARGAND_RESULT_OK;
}

/* `pictures` is a constant where this is called: a screen without any is compiled without a question about them. */
static ALWAYS_INLINE ArgandResult resolve_rows(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                               const DiffGrid *old, DiffGrid *next, bool repaint, const ArgandDamageView *damage, Emitter *e, bool pictures)
{
    const ArgandTerminalCapabilities caps = presenter->capabilities;
    const uint32_t columns = frame->size.columns;
    size_t held = 0;
    uint32_t seen = 0, seen_as = 0;    /* the last link of the frame's table, and its number in the differ's */
    char based[2][3 + ARGAND_ANSI_BASED_LIMIT], placeholder[2][PLACEHOLDER_BYTES];    /* this cell's and its left neighbour's */
    /* Partial damage one generation on from what the terminal shows: the rows it leaves alone are as they were. */
    const bool keep = damage && damage->reason == ARGAND_DAMAGE_PARTIAL && old && !repaint && diff->generation &&
                      damage->generation == diff->generation + 1 && (damage->rects || !damage->count) && !diff->pictures.changed && !diff->direct.changed;
    diff->rows_kept = 0;
    for (uint32_t y = 0; columns && y < frame->size.rows; ++y) {
        if (keep && row_untouched(damage, y)) {
            const ArgandResult result = keep_row(diff, old, next, y, columns, &held);
            if (result != ARGAND_RESULT_OK) return result;
            ++diff->rows_kept;
            continue;
        }
        const FrameCell *frame_row = frame->cells + (size_t)y * columns;
        DiffCell *row = next->cells + (size_t)y * columns;
        const DiffCell *old_row = old ? old->cells + (size_t)y * columns : NULL;
        Left left = {0};
        bool left_same = true;
        for (uint32_t x = 0; x < columns;) {
            const FrameCell *cell = &frame_row[x];
            const FrameCell *lead = cell - cell->continuation;
            ArgandByteView glyph = argand_frame_glyph_view(lead);
            const SentPicture *picture = pictures && cell->picture && argand_frame_picture_of(frame, cell) ? argand_sender_shown(&diff->pictures, cell->picture) : NULL;
            const DirectCell direct = pictures ? argand_direct_cell(&diff->direct, (size_t)y * columns + x) : DIRECT_CHARACTERS;
            if (direct) glyph = LITERAL(" ");
            if (picture) glyph = (ArgandByteView){placeholder[x & 1], argand_placeholder(cell->tile_column, cell->tile_row, placeholder[x & 1])};
            const uint8_t width = lead->columns ? lead->columns : 1;
            DiffCell *n = &row[x];
            const DiffCell *o = old_row ? &old_row[x] : NULL;
            uint32_t offset;
            ArgandResult result = pool_append(&diff->allocator, next, glyph, &offset);
            if (result != ARGAND_RESULT_OK) return result;
            *n = (DiffCell){.foreground_in = lead->foreground, .background_in = cell->background.color,
                            .glyph = offset, .bytes = (uint32_t)glyph.count, .width = width,
                            .columns = lead->columns, .picture = picture, .pixels = direct};
            if (picture) {
                /* What shows through it is the background; the picture's own colors are in the terminal. */
                n->foreground_in = (ArgandRgba){(uint8_t)(picture->id >> 16), (uint8_t)(picture->id >> 8), (uint8_t)picture->id, 255};
                n->background_in = cell->ground;
            } else if (direct) {
                n->foreground_in = (ArgandRgba){0, 0, 0, 255};
                n->background_in = cell->ground;
            }
            if (lead->link && caps.links && !direct) {
                if (lead->link != seen) {
                    const ArgandLinkEntry *entry = argand_ansi_link(caps, frame, lead->link);
                    seen_as = 0;
                    result = entry ? argand_links_number(&diff->links, (ArgandByteView){entry->address, entry->bytes}, &seen_as) : ARGAND_RESULT_OK;
                    if (result != ARGAND_RESULT_OK) return result;
                    seen = lead->link;
                }
                n->link = seen_as;
            }
            /* A picture and what lies under an image have no letters of their own. */
            if (lead->columns && !picture && !direct) n->letters = (uint8_t)(lead->letters & caps.letters);
            const bool same_glyph = o && o->width == width && o->columns == lead->columns &&
                                    o->bytes == glyph.count &&
                                    (!glyph.count || !memcmp(old->pool + o->glyph, glyph.data, glyph.count));
            n->glyph_class = picture ? ARGAND_ANSI_GLYPH_SUPPORTED : same_glyph ? o->glyph_class : classify(diff, caps, glyph, width);
            if (caps.color != ARGAND_COLOR_MONO) {
                /* A second half holds no resolution of its own, and a held cell not that of its own colours. */
                if (o && o->width && !o->held && (!pictures || o->picture == n->picture) && same_rgba(o->foreground_in, n->foreground_in) &&
                    same_rgba(o->background_in, n->background_in)) {
                    n->foreground = o->foreground;
                    n->background = o->background;
                } else {
                    result = resolve_colors(diff, presenter, n->foreground_in, n->background_in,
                                            &n->foreground, &n->background);
                    if (result != ARGAND_RESULT_OK) return result;
                    if (picture) n->foreground = picture->id;
                }
            }
            if (picture) {
                n->kind = ARGAND_ANSI_GLYPH;
            } else if (same_glyph && left_same && !o->foreground_in.alpha == !n->foreground_in.alpha) {
                n->kind = o->kind;
            } else {
                const ArgandByteView previous = left_bytes(&left, based[0]);
                const ArgandByteView candidate = argand_ansi_glyph_candidate(n->glyph_class, glyph, based[1]);
                n->kind = (uint8_t)argand_ansi_glyph_kind(n->glyph_class, glyph.count, n->foreground_in.alpha,
                                                          previous, candidate);
            }
            /* A line under a space or through it is drawn in the ink, so such a space is not blank. */
            n->blank = (n->kind == ARGAND_ANSI_SPACE || (n->kind == ARGAND_ANSI_GLYPH && glyph.count == 1 && glyph.data[0] == ' ')) &&
                       !(n->letters & (ARGAND_LETTERS_UNDERLINE | ARGAND_LETTERS_STRIKE));
            /* A slot is unchanged when the same columns went out as the same bytes in the same colours.
             * Any other layout of a column, such as half of a wide glyph, compares unequal. */
            const bool same_output = o && o->width == width && o->kind == n->kind &&
                                     (n->kind != ARGAND_ANSI_GLYPH || same_glyph);
            if (diff->tolerance && caps.color == ARGAND_COLOR_TRUECOLOR && !picture && !direct) {
                /* Near enough to what the cell shows, it stays; near enough to the colour that is set, it takes that.
                 * Both are measured from the cell's own colours, so nothing adds up from frame to frame. */
                const int levels = diff->tolerance;
                const uint32_t ink = n->foreground, ground = n->background;
                const bool stays = !repaint && same_output && near_to(o->background, ground, levels) &&
                                   (n->blank || near_to(o->foreground, ink, levels));
                if (stays || near_to(e->foreground, ink, levels)) n->foreground = stays ? o->foreground : e->foreground;
                if (stays || near_to(e->background, ground, levels)) n->background = stays ? o->background : e->background;
                n->held = n->background != ground || (!n->blank && n->foreground != ink);
                if (n->held) held += width;
            }
            const bool same_colors = caps.color == ARGAND_COLOR_MONO ||
                                     (o && (n->blank || o->foreground == n->foreground) && o->background == n->background);
            if (direct >= DIRECT_PAINTS) diff->direct.grounds[(size_t)y * columns + x] = n->background;
            /* Under an image nothing is written unless it has clear parts, and where one was everything is. */
            if (direct == DIRECT_ERASES || (!direct && (repaint || !same_output || !same_colors || o->link != n->link || o->letters != n->letters || (pictures && o->pixels)))) {
                result = move_to(e, row, x, y);
                if (result != ARGAND_RESULT_OK) return result;
                result = put_slot(e, n, slot_bytes(next, n, based[1]));
                if (result != ARGAND_RESULT_OK) return result;
                e->cells += width;
            }
            left = (Left){(ArgandAnsiGlyphKind)n->kind, n->glyph_class, width, glyph, true};
            left_same = same_output;
            if (width == 2 && x + 1 < columns) row[x + 1] = (DiffCell){0};
            x += width;
        }
    }
    diff->held = held;
    return ARGAND_RESULT_OK;
}

static OUT_OF_THE_WAY ArgandResult picture_rows(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                                const DiffGrid *old, DiffGrid *next, bool repaint, const ArgandDamageView *damage, Emitter *e)
{
    return resolve_rows(diff, presenter, frame, old, next, repaint, damage, e, true);
}

static ArgandResult present_rows(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                 const DiffGrid *old, DiffGrid *next, bool repaint, const ArgandDamageView *damage, Emitter *e)
{
    /* Also on the first frame without: the grid it is compared with still has the numbers of pictures. */
    if (diff->pictures.how.way != ARGAND_PICTURES_CHARACTERS || diff->direct.any || diff->had_pictures)
        return picture_rows(diff, presenter, frame, old, next, repaint, damage, e);
    return resolve_rows(diff, presenter, frame, old, next, repaint, damage, e, false);
}

static void count(ArgandAnsiDiff *diff, size_t bytes, size_t cells, size_t runs)
{
    ++diff->stats.frames;
    diff->stats.bytes += bytes;
    diff->stats.cells_changed += cells;
    diff->stats.runs += runs;
    diff->stats.last_bytes = bytes;
    diff->stats.last_cells_changed = cells;
}

/* After a write that did not get through whole, a link may still be open. */
static ArgandResult close_cut(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter)
{
    return diff->cut && presenter->capabilities.interactive && presenter->capabilities.links ?
        argand_ansi_buffer_append(&diff->buffer, LITERAL(ARGAND_ANSI_LINK_END)) : ARGAND_RESULT_OK;
}

ArgandResult argand_ansi_diff_present_full(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                           bool synchronized)
{
    if (!diff || !frame || !presenter || !presenter->write ||
        !argand_ansi_capabilities_valid(presenter->capabilities, presenter->palette))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    diff->shown = diff->sgr_known = false;
    diff->generation = 0;
    /* The next differential one takes back what the terminal has, and sends what it needs. */
    diff->pictures.lost = true;
    diff->pictures.waiting = false;
    argand_direct_forget(&diff->direct);
    const bool interactive = presenter->capabilities.interactive;
    const bool bracket = synchronized && interactive;
    ArgandAnsiBuffer *buffer = &diff->buffer;
    buffer->count = 0;
    ArgandResult result = bracket ? argand_ansi_buffer_append(buffer, LITERAL("\x1b[?2026h")) : ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK) result = close_cut(diff, presenter);
    if (result == ARGAND_RESULT_OK)
        result = argand_ansi_encode_full(presenter, frame, LITERAL("\x1b[0m\x1b[2J"), buffer);
    if (result == ARGAND_RESULT_OK && bracket) result = argand_ansi_buffer_append(buffer, LITERAL("\x1b[?2026l"));
    if (result == ARGAND_RESULT_OK && buffer->count)
        result = presenter->write(presenter->write_context, (ArgandByteView){buffer->data, buffer->count});
    diff->cut = result != ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellSize size = argand_frame_size(frame);
    diff->stats.picture_way = ARGAND_PICTURES_CHARACTERS;
    count(diff, buffer->count, size.columns ? (size_t)size.columns * size.rows : 0, size.columns ? size.rows : 0);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_ansi_diff_present(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                      const ArgandDamageView *damage, bool synchronized)
{
    if (!diff || !frame || !presenter || !presenter->write ||
        !argand_ansi_capabilities_valid(presenter->capabilities, presenter->palette))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!argand_damage_view_valid(damage)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!presenter->capabilities.interactive) {
        diff->generation = 0;
        return argand_ansi_diff_present_full(diff, presenter, frame, false);
    }
    configure(diff, presenter);
    const DiffGrid *old = diff->retained ? &diff->grids[diff->current] : NULL;
    if (old && (old->size.columns != frame->size.columns || old->size.rows != frame->size.rows)) old = NULL;
    const bool repaint = !old || !diff->shown;
    DiffGrid *next = &diff->grids[diff->current ^ 1u];
    ArgandAnsiBuffer *buffer = &diff->buffer;
    buffer->count = 0;
    Emitter e = {.buffer = buffer, .grid = next, .links = &diff->links, .mode = presenter->capabilities.color,
                 .sgr_known = diff->sgr_known, .foreground = diff->sgr_foreground,
                 .background = diff->sgr_background};
    ArgandResult result = prepare_grid(&diff->allocator, next, frame->size);
    /* A picture's bytes come first and outside the bracket: the terminal goes on showing the frame before meanwhile. */
    const ArgandTerminalPictures how = argand_pictures_settled(presenter->capabilities);
    const uint64_t pictures = diff->pictures.pictures + diff->direct.pictures, picture_bytes = diff->pictures.bytes + diff->direct.bytes;
    if (result == ARGAND_RESULT_OK) result = argand_sender_step(&diff->pictures, how, frame, buffer);
    const bool direct = how.way == ARGAND_PICTURES_ITERM || how.way == ARGAND_PICTURES_SIXEL;
    diff->direct.changed = false;
    if (repaint || !direct) argand_direct_forget(&diff->direct);
    if (result == ARGAND_RESULT_OK && direct) result = argand_direct_plan(&diff->direct, how, frame);
    const size_t ahead = buffer->count;
    if (result == ARGAND_RESULT_OK && synchronized) result = argand_ansi_buffer_append(buffer, LITERAL("\x1b[?2026h"));
    if (result == ARGAND_RESULT_OK) result = close_cut(diff, presenter);
    const size_t header = buffer->count;
    if (result == ARGAND_RESULT_OK) result = present_rows(diff, presenter, frame, old, next, repaint, damage, &e);
    if (result == ARGAND_RESULT_OK) result = set_link(&e, 0);
    if (result == ARGAND_RESULT_OK) result = set_letters(&e, 0);
    /* Images last: each covers the text that was in its cells, and leaves the cursor anywhere. */
    if (result == ARGAND_RESULT_OK) result = argand_direct_paint(&diff->direct, presenter, buffer);
    if (result == ARGAND_RESULT_OK && buffer->count == header) buffer->count = ahead;
    if (result == ARGAND_RESULT_OK && buffer->count > ahead && synchronized)
        result = argand_ansi_buffer_append(buffer, LITERAL("\x1b[?2026l"));
    if (result == ARGAND_RESULT_OK && buffer->count)
        result = presenter->write(presenter->write_context, (ArgandByteView){buffer->data, buffer->count});
    diff->cut = result != ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK) {
        diff->shown = diff->sgr_known = false;
        diff->generation = 0;
        diff->pictures.lost = true;
        diff->pictures.open = how.way != ARGAND_PICTURES_CHARACTERS;
        diff->pictures.pictures = pictures;
        diff->pictures.bytes = picture_bytes;
        diff->direct.pictures = diff->direct.bytes = 0;
        argand_direct_forget(&diff->direct);
        return result;
    }
    diff->stats.picture_way = how.way;
    diff->stats.pictures = diff->pictures.pictures + diff->direct.pictures;
    diff->stats.picture_bytes = diff->pictures.bytes + diff->direct.bytes;
    diff->generation = damage ? damage->generation : 0;
    diff->stats.rows_kept += diff->rows_kept;
    diff->stats.last_rows_kept = diff->rows_kept;
    diff->current ^= 1u;
    diff->retained = diff->shown = true;
    diff->had_pictures = how.way != ARGAND_PICTURES_CHARACTERS;
    diff->sgr_known = e.sgr_known;
    diff->sgr_foreground = e.foreground;
    diff->sgr_background = e.background;
    if (argand_links_due(&diff->links)) {
        const size_t cells = (size_t)next->size.columns * next->size.rows;
        for (size_t i = 0; i < cells; ++i) if (next->cells[i].link) argand_links_keep(&diff->links, next->cells[i].link);
        argand_links_sweep(&diff->links);
    }
    count(diff, buffer->count, e.cells, e.runs);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_ansi_diff_drop_pictures(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter)
{
    if (!diff || !presenter || !presenter->write) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandAnsiBuffer *buffer = &diff->buffer;
    buffer->count = 0;
    ArgandResult result = argand_sender_drop(&diff->pictures, buffer);
    if (result == ARGAND_RESULT_OK && buffer->count) result = presenter->write(presenter->write_context, (ArgandByteView){buffer->data, buffer->count});
    /* The cells still hold the places of what is gone. */
    if (diff->pictures.changed || diff->direct.any) diff->shown = false;
    argand_direct_forget(&diff->direct);
    if (result != ARGAND_RESULT_OK) diff->pictures.lost = true;
    return result;
}
