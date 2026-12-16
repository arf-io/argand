#include <argand/text.h>

#include "text_internal.h"

typedef struct WidthRange {
    uint32_t first, last;
    uint16_t flags;
} WidthRange;

#include "unicode_width.inc"

static uint16_t width_flags(uint32_t scalar)
{
    size_t begin = 0;
    size_t end = sizeof(width_ranges) / sizeof(width_ranges[0]);
    while (begin < end) {
        const size_t middle = begin + (end - begin) / 2;
        const WidthRange entry = width_ranges[middle];
        if (scalar < entry.first)
            end = middle;
        else if (scalar > entry.last)
            begin = middle + 1;
        else
            return entry.flags;
    }
    return 0;
}

static bool valid_choice(ArgandWidthChoice choice)
{
    return choice == ARGAND_WIDTH_ONE || choice == ARGAND_WIDTH_TWO;
}

/* The callers below have validated the bytes and cursor. The sentinel is
 * outside Unicode and distinguishes the end from the NUL scalar. */
static uint32_t next_scalar(ArgandByteView glyph, size_t *offset)
{
    uint32_t scalar;
    return argand_utf8_decode(glyph, offset, &scalar) == ARGAND_RESULT_OK ? scalar : UINT32_MAX;
}

static bool keycap(ArgandByteView glyph, uint32_t base, size_t offset, uint32_t next)
{
    if (base != '#' && base != '*' && (base < '0' || base > '9')) return false;
    if (next == 0xfe0f) next = next_scalar(glyph, &offset);
    return next == 0x20e3;
}

static ArgandGlyphMetrics printable_metrics(ArgandByteView glyph, ArgandWidthPolicy policy,
                                            uint32_t scalar, uint32_t next, size_t offset)
{
    bool emoji = false;
    bool mark = false;
    bool modifier_base = false;
    bool pictograph = false;
    bool pictograph_zwj = false;
    bool joined = false;
    bool explicit_text = false;
    uint8_t width = 0;
    for (; scalar != UINT32_MAX; scalar = next, next = next_scalar(glyph, &offset)) {
        const uint16_t flags = width_flags(scalar);
        const bool text_style = (flags & W_TEXT_VARIATION) && next == 0xfe0e;
        const bool emoji_style = (flags & W_EMOJI_VARIATION) && next == 0xfe0f;

        if ((flags & W_CONTROL) && !(flags & W_IGNORABLE))
            return (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_PRESENTATION_REPLACEMENT, .columns = 1 };

        /* UAX #29's pictographic join shape. A valid text selector opts
         * out of joined presentation, even if another base is emoji. */
        explicit_text = explicit_text || text_style;
        if ((flags & W_PICTOGRAPH) && pictograph_zwj) joined = true;
        pictograph_zwj = scalar == 0x200d && pictograph;
        pictograph = (flags & W_PICTOGRAPH) || ((flags & W_EXTEND) && pictograph);

        if (flags & W_MODIFIER) {
            if (modifier_base || width == 0) emoji = true;
        } else if (!(flags & W_IGNORABLE)) {
            if (flags & (W_MARK | W_EXTEND)) {
                mark = true;
            } else {
                const uint8_t base_width = (flags & W_WIDE) ? 2 :
                    (flags & W_AMBIGUOUS) ? (uint8_t)policy.ambiguous : 1;
                if (base_width > width) width = base_width;
                if (emoji_style || ((flags & W_EMOJI) && !text_style) ||
                    keycap(glyph, scalar, offset, next))
                    emoji = true;
            }
        }

        if (scalar != 0xfe0f)
            modifier_base = (flags & W_MODIFIER_BASE) != 0 && !text_style;
    }
    if (emoji || (joined && !explicit_text))
        return (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_PRESENTATION_EMOJI, .columns = (uint8_t)policy.emoji };
    if (width) return (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_PRESENTATION_TEXT, .columns = width };
    if (mark) return (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK, .columns = 1 };
    return (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_INVISIBLE, .columns = 0 };
}

ArgandResult argand_glyph_measure(ArgandByteView glyph, ArgandWidthPolicy policy, ArgandGlyphMetrics *out)
{
    if (!out || !glyph.count || !valid_choice(policy.ambiguous) || !valid_choice(policy.emoji))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    /* Some of the box drawing and block elements are as wide as the policy says ambiguous ones are. */
    const size_t plain = glyph.data ? argand_plain_glyph(glyph, 0) : 0;
    if (plain == glyph.count && (plain == 1 || policy.ambiguous == ARGAND_WIDTH_ONE)) {
        *out = (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_PRESENTATION_TEXT, .columns = 1 };
        return ARGAND_RESULT_OK;
    }
    ArgandGraphemeIterator iterator;
    ArgandResult result = argand_grapheme_iterator_init(&iterator, glyph);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandByteSpan span;
    bool available;
    result = argand_grapheme_iterator_next(&iterator, &span, &available);
    if (result != ARGAND_RESULT_OK) return result;
    if (!available || span.end != glyph.count) return ARGAND_RESULT_INVALID_ARGUMENT;

    size_t offset = 0;
    const uint32_t first = next_scalar(glyph, &offset);
    if (argand_text_hard_break(first)) {
        *out = (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_LINE_BREAK, .columns = 0 };
    } else if (first == 0x09) {
        *out = (ArgandGlyphMetrics){ .presentation = ARGAND_GLYPH_TAB, .columns = 0 };
    } else {
        const uint32_t second = next_scalar(glyph, &offset);
        *out = printable_metrics(glyph, policy, first, second, offset);
    }
    return ARGAND_RESULT_OK;
}
