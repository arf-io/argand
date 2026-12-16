/* A frame takes a glyph when it measures as text, emoji or an isolated mark. For printable ASCII, box drawing,
 * block elements and braille patterns the frame, the measure and the division into clusters answer without looking
 * anything up. This sets every Unicode scalar, and a set of malformed and longer glyphs, in a frame and requires the
 * frame's answer to be the measure's; and it holds the quick measure and the quick division against the same scalar
 * with an accent on it, which takes the long way. */
#include <argand/frame.h>
#include <argand/text.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #test); exit(EXIT_FAILURE); \
} } while (0)

static size_t encode(uint32_t scalar, char *out)
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) { out[0] = (char)(0xc0 | scalar >> 6); out[1] = (char)(0x80 | (scalar & 0x3f)); return 2; }
    if (scalar < 0x10000) {
        out[0] = (char)(0xe0 | scalar >> 12); out[1] = (char)(0x80 | (scalar >> 6 & 0x3f)); out[2] = (char)(0x80 | (scalar & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | scalar >> 18); out[1] = (char)(0x80 | (scalar >> 12 & 0x3f));
    out[2] = (char)(0x80 | (scalar >> 6 & 0x3f)); out[3] = (char)(0x80 | (scalar & 0x3f));
    return 4;
}

/* What the frame's rule says, from the measure alone. */
static ArgandResult measured(ArgandByteView glyph)
{
    ArgandGlyphMetrics metrics;
    const ArgandWidthPolicy policy = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_ONE};
    const ArgandResult result = argand_glyph_measure(glyph, policy, &metrics);
    if (result != ARGAND_RESULT_OK) return result;
    return metrics.presentation == ARGAND_GLYPH_PRESENTATION_TEXT || metrics.presentation == ARGAND_GLYPH_PRESENTATION_EMOJI ||
           metrics.presentation == ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

/* The accent adds no width, so the long way must say what the quick one says of the scalar alone, for every policy; and
 * every pair of neighbours must be divided where the Unicode rules divide it. */
static void same_as_the_long_way(uint32_t scalar, uint32_t neighbour)
{
    char text[16];
    const size_t one = encode(scalar, text), two = encode(neighbour, text + one);
    for (int wide = 0; wide < 4; ++wide) {
        const ArgandWidthPolicy policy = {wide & 1 ? ARGAND_WIDTH_TWO : ARGAND_WIDTH_ONE, wide & 2 ? ARGAND_WIDTH_TWO : ARGAND_WIDTH_ONE};
        char marked[8];
        memcpy(marked, text, one);
        memcpy(marked + one, "\xcc\x81", 2);
        ArgandGlyphMetrics quick, slow;
        CHECK(argand_glyph_measure((ArgandByteView){text, one}, policy, &quick) == ARGAND_RESULT_OK);
        CHECK(argand_glyph_measure((ArgandByteView){marked, one + 2}, policy, &slow) == ARGAND_RESULT_OK);
        CHECK(quick.columns == slow.columns && quick.presentation == slow.presentation);
    }
    memcpy(text + one + two, "\xcc\x81", 2);
    ArgandGraphemeIterator it;
    ArgandByteSpan span;
    bool available;
    CHECK(argand_grapheme_iterator_init(&it, (ArgandByteView){text, one + two}) == ARGAND_RESULT_OK);
    CHECK(argand_grapheme_iterator_next(&it, &span, &available) == ARGAND_RESULT_OK && available && span.begin == 0 && span.end == one);
    CHECK(argand_grapheme_iterator_next(&it, &span, &available) == ARGAND_RESULT_OK && available && span.begin == one && span.end == one + two);
    CHECK(argand_grapheme_iterator_next(&it, &span, &available) == ARGAND_RESULT_OK && !available);
    /* With an accent on the second, the second goes the long way and keeps it. */
    CHECK(argand_grapheme_iterator_init(&it, (ArgandByteView){text, one + two + 2}) == ARGAND_RESULT_OK);
    CHECK(argand_grapheme_iterator_next(&it, &span, &available) == ARGAND_RESULT_OK && available && span.end == one);
    CHECK(argand_grapheme_iterator_next(&it, &span, &available) == ARGAND_RESULT_OK && available && span.end == one + two + 2);
}

static bool plain(uint32_t scalar)
{
    return (scalar >= 0x20 && scalar <= 0x7e) || (scalar >= 0x2500 && scalar <= 0x259f) || (scalar >= 0x2800 && scalar <= 0x28ff);
}

static size_t taken, refused;

static void same_answer(ArgandFrame *frame, const char *bytes, size_t count)
{
    const ArgandByteView glyph = {bytes, count};
    const ArgandCellStyle style = {.foreground = {255, 255, 255, 255}};
    const ArgandResult expected = count ? measured(glyph) : ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult got = argand_frame_set_glyph(frame, (ArgandCellPoint){0, 0}, glyph, 1, style, 0);
    if (count && got != expected) {
        fprintf(stderr, "glyph");
        for (size_t i = 0; i < count; ++i) fprintf(stderr, " %02x", (unsigned char)bytes[i]);
        fprintf(stderr, ": the frame answered %d, the measure %d\n", (int)got, (int)expected);
        exit(EXIT_FAILURE);
    }
    if (got == ARGAND_RESULT_OK) ++taken; else ++refused;
}

int main(void)
{
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL, (ArgandCellSize){2, 1}, &frame) == ARGAND_RESULT_OK);
    char bytes[8];
    /* Every scalar, surrogates left out: they have no UTF-8 form. */
    for (uint32_t scalar = 1; scalar <= 0x10ffff; ++scalar) {
        if (scalar >= 0xd800 && scalar <= 0xdfff) continue;
        same_answer(frame, bytes, encode(scalar, bytes));
    }
    const size_t scalars_taken = taken;
    /* Every scalar the quick answer covers is one the measure takes. */
    for (uint32_t scalar = 0x20; scalar <= 0x28ff; ++scalar) {
        if ((scalar > 0x7e && scalar < 0x2500) || (scalar > 0x259f && scalar < 0x2800)) continue;
        CHECK(measured((ArgandByteView){bytes, encode(scalar, bytes)}) == ARGAND_RESULT_OK);
    }
    static const uint32_t neighbours[] = {' ', '0', '~', 0x2500, 0x2588, 0x28ff};
    for (uint32_t scalar = 0x20; scalar <= 0x28ff; ++scalar)
        for (size_t i = 0; plain(scalar) && i < sizeof neighbours / sizeof *neighbours; ++i) same_as_the_long_way(scalar, neighbours[i]);
    /* Bytes that only look like the quick ranges: a wrong third byte, a cut sequence, an overlong form. */
    static const char *const malformed[] = {"\xe2\x94\xc0", "\xe2\x94\x20", "\xe2\xa0", "\xe2\x96\xff", "\xe2\xa3\x7f",
                                           "\xe2", "\x80", "\xc0\xa0", "\xe0\x80\xa0", "\xe2\x94\x80\x80"};
    for (size_t i = 0; i < sizeof malformed / sizeof *malformed; ++i) same_answer(frame, malformed[i], strlen(malformed[i]));
    /* Longer glyphs go through the measure as before: a base with a mark, an emoji sequence, two bases. */
    static const char *const longer[] = {"e\xcc\x81", "\xe2\xa0\xbf\xcc\x81", "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x9a\x80",
                                        "ab", "\xe2\x94\x80\xe2\x94\x80", " \xcc\x81", "\xe2\x96\x88\xef\xb8\x8f"};
    for (size_t i = 0; i < sizeof longer / sizeof *longer; ++i) same_answer(frame, longer[i], strlen(longer[i]));
    argand_frame_destroy(frame);
    printf("the frame's answer is the measure's for every scalar (%zu taken) and %zu malformed or longer glyphs; "
           "%zu refused in all\n", scalars_taken, sizeof malformed / sizeof *malformed + sizeof longer / sizeof *longer, refused);
    return 0;
}
