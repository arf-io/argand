#include <argand/present.h>

#include <argand/blend.h>
#include <argand/text.h>

#include "allocator.h"
#include "frame_internal.h"
#include "grapheme_internal.h"
#include "present_internal.h"

#include <string.h>

bool argand_damage_view_valid(const ArgandDamageView *damage)
{
    return !damage || ((unsigned)damage->reason <= ARGAND_DAMAGE_GAP && damage->count <= ARGAND_DAMAGE_RECTS &&
                       (damage->rects || !damage->count));
}

ArgandResult argand_frame_present(const ArgandFrameSink *sink, const ArgandFrame *frame, const ArgandDamageView *damage,
                                  ArgandTimeUs now)
{
    if (!sink || !sink->present || !frame || !argand_damage_view_valid(damage)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return sink->present(sink->context, frame, damage, now);
}

#define LITERAL(text) ((ArgandByteView){text, sizeof(text) - 1})

/* The reference xterm palette: the 16 system colours, the 6x6x6 cube of levels 0, 95, 135, ... 255, and 24 greys
 * from 8 to 238. A constant, so that a presenter given no palette can read it without filling one. */
#define XTERM_LEVEL(i) ((uint8_t)((i) ? 55 + 40 * (i) : 0))
#define XTERM_CUBE(n) {XTERM_LEVEL((n) / 36), XTERM_LEVEL((n) / 6 % 6), XTERM_LEVEL((n) % 6), 255}
#define XTERM_GREY(n) {(uint8_t)(8 + 10 * (n)), (uint8_t)(8 + 10 * (n)), (uint8_t)(8 + 10 * (n)), 255}
#define XTERM_6(m, b) m(b), m((b) + 1), m((b) + 2), m((b) + 3), m((b) + 4), m((b) + 5)
#define XTERM_36(m, b) XTERM_6(m, b), XTERM_6(m, (b) + 6), XTERM_6(m, (b) + 12), XTERM_6(m, (b) + 18), \
                       XTERM_6(m, (b) + 24), XTERM_6(m, (b) + 30)
static const ArgandRgba xterm256[ARGAND_XTERM256_COLORS] = {
    {0,0,0,255}, {205,0,0,255}, {0,205,0,255}, {205,205,0,255},
    {0,0,238,255}, {205,0,205,255}, {0,205,205,255}, {229,229,229,255},
    {127,127,127,255}, {255,0,0,255}, {0,255,0,255}, {255,255,0,255},
    {92,92,255,255}, {255,0,255,255}, {0,255,255,255}, {255,255,255,255},
    XTERM_36(XTERM_CUBE, 0), XTERM_36(XTERM_CUBE, 36), XTERM_36(XTERM_CUBE, 72),
    XTERM_36(XTERM_CUBE, 108), XTERM_36(XTERM_CUBE, 144), XTERM_36(XTERM_CUBE, 180),
    XTERM_6(XTERM_GREY, 0), XTERM_6(XTERM_GREY, 6), XTERM_6(XTERM_GREY, 12), XTERM_6(XTERM_GREY, 18),
};

ArgandPaletteView argand_xterm256_view(void) { return (ArgandPaletteView){.colors = xterm256, .count = ARGAND_XTERM256_COLORS}; }

static const char *const choice_names[] = {"auto", "truecolor", "256", "16", "none"};
static const char *const reason_names[] = {"program", "chosen", "NO_COLOR", "COLORTERM", "TERM", "TERM_PROGRAM", "assumed", "answered", "output"};

const char *argand_color_choice_name(ArgandColorChoice choice) { return (unsigned)choice < sizeof choice_names / sizeof *choice_names ? choice_names[choice] : NULL; }
const char *argand_color_reason_name(ArgandColorReason reason) { return (unsigned)reason < sizeof reason_names / sizeof *reason_names ? reason_names[reason] : NULL; }

ArgandResult argand_color_choice_parse(const char *name, ArgandColorChoice *out)
{
    static const struct { const char *name; ArgandColorChoice choice; } others[] = {
        {"24bit", ARGAND_COLORS_TRUECOLOR}, {"indexed", ARGAND_COLORS_256}, {"mono", ARGAND_COLORS_NONE}};
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (unsigned i = 0; i < sizeof choice_names / sizeof *choice_names; ++i)
        if (!strcmp(name, choice_names[i])) { *out = (ArgandColorChoice)i; return ARGAND_RESULT_OK; }
    for (unsigned i = 0; i < sizeof others / sizeof *others; ++i)
        if (!strcmp(name, others[i].name)) { *out = others[i].choice; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

ArgandColorMode argand_color_choice_mode(ArgandColorChoice choice, ArgandColorMode automatic)
{
    static const ArgandColorMode modes[] = {ARGAND_COLOR_MONO, ARGAND_COLOR_TRUECOLOR, ARGAND_COLOR_INDEXED, ARGAND_COLOR_SIXTEEN, ARGAND_COLOR_MONO};
    return choice == ARGAND_COLORS_AUTO ? automatic : modes[choice];
}

ArgandTerminalColors argand_presenter_colors(const ArgandAnsiPresenter *presenter)
{
    const ArgandTerminalCapabilities *caps = &presenter->capabilities;
    return (ArgandTerminalColors){
        .depth = caps->color == ARGAND_COLOR_TRUECOLOR ? ARGAND_DEPTH_TRUECOLOR : argand_color_by_palette(caps->color) ? ARGAND_DEPTH_PALETTE : ARGAND_DEPTH_MONO,
        .palette = argand_color_by_palette(caps->color) ? argand_presenter_palette(presenter) : (ArgandPaletteView){0},
        .matte = presenter->matte, .ascii = !caps->utf8, .width = caps->width,
        .lacks = ~(uint32_t)caps->glyphs & (ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE)};
}

ArgandResult argand_xterm256_palette(ArgandRgba *colors, size_t count)
{
    if (!colors) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count < ARGAND_XTERM256_COLORS) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    for (size_t i = 0; i < ARGAND_XTERM256_COLORS; ++i) colors[i] = xterm256[i];
    return ARGAND_RESULT_OK;
}

static bool glyph_supported(ArgandByteView glyph, uint8_t columns, ArgandTerminalCapabilities caps)
{
    if (!glyph.count) return false;
    unsigned regional_indicators = 0;
    bool hangul_base = false, trailing_jamo = false;
    for (size_t offset = 0; offset < glyph.count;) {
        uint32_t scalar;
        if (argand_utf8_decode(glyph, &offset, &scalar) != ARGAND_RESULT_OK || scalar < 0x20 ||
            (scalar >= 0x7f && scalar <= 0x9f) || (!caps.utf8 && scalar >= 0x80) ||
            (!(caps.glyphs & ARGAND_GLYPH_SET_HALF_BLOCKS) && (scalar == 0x2580 || scalar == 0x2584)) ||
            (!(caps.glyphs & ARGAND_GLYPH_SET_BRAILLE) && scalar >= 0x2800 && scalar <= 0x28ff))
            return false;
        if (scalar >= 0x1f1e6 && scalar <= 0x1f1ff) ++regional_indicators;
        if ((scalar >= 0x1100 && scalar <= 0x115e) || (scalar >= 0xa960 && scalar <= 0xa97c) ||
            (scalar >= 0xac00 && scalar <= 0xd7a3)) hangul_base = true;
        if ((scalar >= 0x1160 && scalar <= 0x11ff) || (scalar >= 0xd7b0 && scalar <= 0xd7c6) ||
            (scalar >= 0xd7cb && scalar <= 0xd7fb)) trailing_jamo = true;
    }
    /* Terminals can advance only one column for a lone regional indicator,
     * absorb trailing Jamo into the preceding cell, or give those with only
     * a leading filler (U+115F) an extra column. */
    if ((columns == 2 && regional_indicators == 1) || (trailing_jamo && !hangul_base)) return false;
    ArgandGlyphMetrics metrics;
    return argand_glyph_measure(glyph, caps.width, &metrics) == ARGAND_RESULT_OK &&
           (metrics.presentation == ARGAND_GLYPH_PRESENTATION_TEXT || metrics.presentation == ARGAND_GLYPH_PRESENTATION_EMOJI) &&
           metrics.columns == columns &&
           argand_grapheme_separates(LITERAL(" "), glyph) &&
           argand_grapheme_separates(glyph, LITERAL(" "));
}

uint8_t argand_ansi_glyph_class(ArgandTerminalCapabilities caps, ArgandByteView glyph, uint8_t columns)
{
    if (!glyph.count) return 0;
    /* Printable ASCII measures as one column of text under every policy and
     * separates from a space on both sides. */
    if (glyph.count == 1 && (unsigned char)glyph.data[0] >= 0x20 && (unsigned char)glyph.data[0] < 0x7f)
        return columns == 1 ? ARGAND_ANSI_GLYPH_SUPPORTED : 0;
    char based[3 + ARGAND_ANSI_BASED_LIMIT];
    uint8_t glyph_class = 0;
    ArgandGlyphMetrics metrics;
    /* A lone combining mark goes out on a dotted circle, or it would attach
     * to the cell before it. */
    if (glyph.count <= ARGAND_ANSI_BASED_LIMIT &&
        argand_glyph_measure(glyph, caps.width, &metrics) == ARGAND_RESULT_OK &&
        metrics.presentation == ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK) {
        glyph_class |= ARGAND_ANSI_GLYPH_BASED;
        glyph = argand_ansi_glyph_candidate(glyph_class, glyph, based);
    }
    if (glyph_supported(glyph, columns, caps)) glyph_class |= ARGAND_ANSI_GLYPH_SUPPORTED;
    return glyph_class;
}

ArgandByteView argand_ansi_glyph_candidate(uint8_t glyph_class, ArgandByteView glyph, char *based)
{
    if (!(glyph_class & ARGAND_ANSI_GLYPH_BASED)) return glyph;
    memcpy(based, "\xe2\x97\x8c", 3);
    memcpy(based + 3, glyph.data, glyph.count);
    return (ArgandByteView){based, glyph.count + 3};
}

ArgandAnsiGlyphKind argand_ansi_glyph_kind(uint8_t glyph_class, size_t glyph_bytes, uint8_t foreground_alpha,
                                           ArgandByteView previous, ArgandByteView candidate)
{
    if (!glyph_bytes || !foreground_alpha) return ARGAND_ANSI_SPACE;
    return (glyph_class & ARGAND_ANSI_GLYPH_SUPPORTED) && argand_grapheme_separates(previous, candidate)
        ? ARGAND_ANSI_GLYPH : ARGAND_ANSI_FALLBACK;
}

ArgandByteView argand_ansi_glyph_bytes(ArgandAnsiGlyphKind kind, ArgandByteView candidate, uint8_t columns)
{
    if (kind == ARGAND_ANSI_GLYPH) return candidate;
    if (kind == ARGAND_ANSI_SPACE) return columns == 2 ? LITERAL("  ") : LITERAL(" ");
    return columns == 2 ? LITERAL("??") : LITERAL("?");
}

static ArgandRgba flatten(ArgandRgba below, ArgandRgba above)
{
    ArgandRgba color = below;
    (void)argand_rgba_composite(below, above, NULL, &color);
    return color;
}

static uint32_t rgb_code(ArgandRgba color)
{
    return (uint32_t)color.red << 16 | (uint32_t)color.green << 8 | color.blue;
}

ArgandResult argand_ansi_cell_colors(const ArgandAnsiPresenter *presenter, ArgandCellStyle style,
                                     uint32_t *foreground, uint32_t *background)
{
    ArgandRgba matte = presenter->matte;
    matte.alpha = 255;
    const ArgandRgba bg = flatten(matte, style.background);
    const ArgandRgba fg = flatten(bg, style.foreground);
    if (!argand_color_by_palette(presenter->capabilities.color)) {
        *foreground = rgb_code(fg);
        *background = rgb_code(bg);
        return ARGAND_RESULT_OK;
    }
    /* No palette is the reference xterm palette. */
    const ArgandPaletteView palette = argand_presenter_palette(presenter);
    size_t near_fg, near_bg;
    ArgandResult result = argand_palette_nearest(palette, argand_color_from_rgba(fg), ARGAND_GAMUT_CLIP, &near_fg);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_palette_nearest(palette, argand_color_from_rgba(bg), ARGAND_GAMUT_CLIP, &near_bg);
    if (result != ARGAND_RESULT_OK) return result;
    *foreground = (uint32_t)near_fg;
    *background = (uint32_t)near_bg;
    return ARGAND_RESULT_OK;
}

char *argand_ansi_put_decimal(char *at, uint32_t value)
{
    char digits[10];
    int count = 0;
    do digits[count++] = (char)('0' + value % 10); while (value /= 10);
    while (count) *at++ = digits[--count];
    return at;
}

char *argand_ansi_put_color(char *at, ArgandColorMode mode, bool foreground, uint32_t code)
{
    if (mode == ARGAND_COLOR_SIXTEEN) return argand_ansi_put_decimal(at, (code < 8 ? 30 : 90 - 8) + (foreground ? 0 : 10) + code);
    *at++ = foreground ? '3' : '4';
    *at++ = '8';
    *at++ = ';';
    if (mode == ARGAND_COLOR_INDEXED) {
        *at++ = '5';
        *at++ = ';';
        return argand_ansi_put_decimal(at, code);
    }
    *at++ = '2';
    *at++ = ';';
    at = argand_ansi_put_decimal(at, code >> 16 & 0xff);
    *at++ = ';';
    at = argand_ansi_put_decimal(at, code >> 8 & 0xff);
    *at++ = ';';
    return argand_ansi_put_decimal(at, code & 0xff);
}

const ArgandLinkEntry *argand_ansi_link(ArgandTerminalCapabilities caps, const ArgandFrame *frame, uint32_t link)
{
    const ArgandLinkEntry *entry = link && caps.links ? argand_links_find(frame->links, link) : NULL;
    return entry && entry->bytes <= (caps.link_bytes ? caps.link_bytes : ARGAND_LINK_TERMINAL_BYTES) ? entry : NULL;
}

char *argand_ansi_put_link(char *at, uint32_t hash)
{
    memcpy(at, "\x1b]8;id=", 7);
    at += 7;
    for (int shift = 28; shift >= 0; shift -= 4) *at++ = "0123456789abcdef"[hash >> shift & 15];
    *at++ = ';';
    return at;
}

char *argand_ansi_put_letters(char *at, uint32_t from, uint32_t to)
{
    static const struct { uint8_t mark, on, off; } codes[] = {
        {ARGAND_LETTERS_BOLD, 1, 22}, {ARGAND_LETTERS_ITALIC, 3, 23}, {ARGAND_LETTERS_UNDERLINE, 4, 24}, {ARGAND_LETTERS_STRIKE, 9, 29}};
    if (from == to) return at;
    *at++ = '\x1b';
    *at++ = '[';
    for (size_t i = 0; i < sizeof codes / sizeof *codes; ++i) {
        if (!((from ^ to) & codes[i].mark)) continue;
        at = argand_ansi_put_decimal(at, to & codes[i].mark ? codes[i].on : codes[i].off);
        *at++ = ';';
    }
    at[-1] = 'm';
    return at;
}

char *argand_ansi_buffer_reserve(ArgandAnsiBuffer *buffer, size_t extra)
{
    if (extra > SIZE_MAX - buffer->count) return NULL;
    const size_t needed = buffer->count + extra;
    if (needed > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity : 4096;
        while (capacity < needed) capacity = capacity > SIZE_MAX / 2 ? needed : capacity * 2;
        char *data = argand_allocate(&buffer->allocator, capacity, 1);
        if (!data) return NULL;
        if (buffer->count) memcpy(data, buffer->data, buffer->count);
        argand_release(&buffer->allocator, buffer->data, buffer->capacity, 1);
        buffer->data = data;
        buffer->capacity = capacity;
    }
    return buffer->data + buffer->count;
}

ArgandResult argand_ansi_buffer_append(ArgandAnsiBuffer *buffer, ArgandByteView bytes)
{
    if (!bytes.count) return ARGAND_RESULT_OK;
    char *at = argand_ansi_buffer_reserve(buffer, bytes.count);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(at, bytes.data, bytes.count);
    buffer->count += bytes.count;
    return ARGAND_RESULT_OK;
}

void argand_ansi_buffer_release(ArgandAnsiBuffer *buffer)
{
    argand_release(&buffer->allocator, buffer->data, buffer->capacity, 1);
    buffer->data = NULL;
    buffer->count = buffer->capacity = 0;
}

/* Full presentation writes through the presenter per slice, or into a buffer. */
typedef struct AnsiOutput {
    const ArgandAnsiPresenter *presenter;
    ArgandAnsiBuffer *buffer;
} AnsiOutput;

static ArgandResult out(const AnsiOutput *output, ArgandByteView bytes)
{
    if (output->buffer) return argand_ansi_buffer_append(output->buffer, bytes);
    return output->presenter->write(output->presenter->write_context, bytes);
}

typedef struct AnsiStyle {
    uint32_t foreground, background;
    bool active;
} AnsiStyle;

static ArgandResult emit_style(const AnsiOutput *output, ArgandCellStyle style, AnsiStyle *previous)
{
    const ArgandColorMode mode = output->presenter->capabilities.color;
    if (mode == ARGAND_COLOR_MONO) return ARGAND_RESULT_OK;
    uint32_t fg_code, bg_code;
    const ArgandResult result = argand_ansi_cell_colors(output->presenter, style, &fg_code, &bg_code);
    if (result != ARGAND_RESULT_OK) return result;
    if (previous->active && previous->foreground == fg_code && previous->background == bg_code)
        return ARGAND_RESULT_OK;
    char sequence[48] = "\x1b[";
    char *end = argand_ansi_put_color(sequence + 2, mode, true, fg_code);
    *end++ = ';';
    end = argand_ansi_put_color(end, mode, false, bg_code);
    *end++ = 'm';
    const ArgandResult written = out(output, (ArgandByteView){sequence, (size_t)(end - sequence)});
    if (written == ARGAND_RESULT_OK) *previous = (AnsiStyle){fg_code, bg_code, true};
    return written;
}

/* Begin the letters of the next glyph and end those of the one before it, where they differ. */
static ArgandResult emit_letters(const AnsiOutput *output, uint32_t letters, uint32_t *open)
{
    char sequence[ARGAND_ANSI_LETTERS];
    const ArgandResult result = out(output, (ArgandByteView){sequence, (size_t)(argand_ansi_put_letters(sequence, *open, letters) - sequence)});
    if (result == ARGAND_RESULT_OK) *open = letters;
    return result;
}

/* Open the link of the next glyph and close the one before it, where they differ. */
static ArgandResult emit_link(const AnsiOutput *output, const ArgandFrame *frame, uint32_t link, uint32_t *open)
{
    const ArgandLinkEntry *entry = argand_ansi_link(output->presenter->capabilities, frame, link);
    if (!entry) link = 0;
    if (*open == link) return ARGAND_RESULT_OK;
    ArgandResult result;
    if (!entry) result = out(output, LITERAL(ARGAND_ANSI_LINK_END));
    else {
        char start[ARGAND_ANSI_LINK_START];
        result = out(output, (ArgandByteView){start, (size_t)(argand_ansi_put_link(start, entry->hash) - start)});
        if (result == ARGAND_RESULT_OK) result = out(output, (ArgandByteView){entry->address, entry->bytes});
        if (result == ARGAND_RESULT_OK) result = out(output, LITERAL(ARGAND_ANSI_STRING_END));
    }
    if (result == ARGAND_RESULT_OK) *open = link;
    return result;
}

static ArgandResult emit_row_position(const AnsiOutput *output, uint32_t row)
{
    char position[24] = "\x1b[";
    char *end = argand_ansi_put_decimal(position + 2, row + 1);
    memcpy(end, ";1H", 3);
    return out(output, (ArgandByteView){position, (size_t)(end + 3 - position)});
}

static ArgandResult present_frame(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame, ArgandByteView clear,
                                  ArgandAnsiBuffer *buffer)
{
    if (!frame || !presenter || !presenter->write ||
        !argand_ansi_capabilities_valid(presenter->capabilities, presenter->palette))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const AnsiOutput output = {presenter, buffer};
    ArgandResult result;
    const bool interactive = presenter->capabilities.interactive;
    if (interactive) {
        result = out(&output, clear);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const ArgandCellSize size = argand_frame_size(frame);
    AnsiStyle previous = {0};
    uint32_t link = 0, letters = 0;
    /* The cell to the left can be the based form of a mark, so keep two. */
    char based[2][3 + ARGAND_ANSI_BASED_LIMIT];
    for (uint32_t y = 0; size.columns && y < size.rows; ++y) {
        if (interactive) {
            result = emit_row_position(&output, y);
            if (result != ARGAND_RESULT_OK) return result;
        }
        ArgandByteView previous_glyph = {0};
        unsigned spare = 0;
        for (uint32_t x = 0; x < size.columns;) {
            ArgandCellView cell;
            result = argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x,(int32_t)y}, &cell);
            if (result != ARGAND_RESULT_OK) return result;
            const uint8_t columns = cell.glyph_columns ? cell.glyph_columns : 1;
            if (interactive) {
                result = emit_style(&output, cell.style, &previous);
                if (result == ARGAND_RESULT_OK) result = emit_link(&output, frame, cell.link.count ? frame->cells[argand_frame_index(frame, cell.lead)].link : 0, &link);
                /* Only the marks the terminal is said to show. */
                const uint32_t shown = cell.letters & presenter->capabilities.letters;
                if (result == ARGAND_RESULT_OK && shown != letters) result = emit_letters(&output, shown, &letters);
                if (result != ARGAND_RESULT_OK) return result;
            }
            const uint8_t glyph_class = argand_ansi_glyph_class(presenter->capabilities, cell.glyph, columns);
            const ArgandByteView candidate = argand_ansi_glyph_candidate(glyph_class, cell.glyph, based[spare]);
            const ArgandAnsiGlyphKind kind = argand_ansi_glyph_kind(glyph_class, cell.glyph.count,
                                                                    cell.style.foreground.alpha, previous_glyph, candidate);
            const ArgandByteView bytes = argand_ansi_glyph_bytes(kind, candidate, columns);
            result = out(&output, bytes);
            if (result != ARGAND_RESULT_OK) return result;
            previous_glyph = bytes;
            if (bytes.data == based[spare]) spare ^= 1u;
            x += columns;
        }
        if (!interactive) {
            result = out(&output, LITERAL("\n"));
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    if (!interactive) return ARGAND_RESULT_OK;
    result = emit_link(&output, frame, 0, &link);
    return result == ARGAND_RESULT_OK ? out(&output, LITERAL("\x1b[0m")) : result;
}

ArgandResult argand_ansi_encode_full(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame, ArgandByteView clear,
                                     ArgandAnsiBuffer *buffer)
{
    return present_frame(presenter, frame, clear, buffer);
}

ArgandResult argand_ansi_present(void *context, const ArgandFrame *frame, const ArgandDamageView *damage, ArgandTimeUs now)
{
    (void)now;
    if (!argand_damage_view_valid(damage)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return present_frame(context, frame, LITERAL("\x1b[0m\x1b[2J"), NULL);
}

ArgandResult argand_ansi_present_in_place(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame)
{
    /* Conhost's ED 2 can advance the viewport and add its contents to the scrollback. */
    return present_frame(presenter, frame, LITERAL("\x1b[0m\x1b[H\x1b[J"), NULL);
}
