#ifndef ARGAND_TEXT_H
#define ARGAND_TEXT_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandByteSpan {
    size_t begin, end;
} ArgandByteSpan;

/* The implementation's pinned Unicode version, e.g. "17.0.0".
 * The returned string has static lifetime. */
const char *argand_unicode_version(void);

/* Decode one strict UTF-8 scalar at *offset. Advance to the next byte on
 * success. Invalid input or pointers return INVALID_ARGUMENT. An offset
 * at or beyond input.count returns OUT_OF_RANGE. Outputs stay unchanged
 * on any error. */
ArgandResult argand_utf8_decode(ArgandByteView input, size_t *offset, uint32_t *scalar);

/* Accepts an empty view with data == NULL, and counts Unicode scalars
 * (including U+0000). scalar_count may be NULL. It stays unchanged on error. */
ArgandResult argand_utf8_validate(ArgandByteView input, size_t *scalar_count);

typedef struct ArgandGraphemeIterator {
    ArgandByteView input;
    size_t offset;
} ArgandGraphemeIterator;

/* Validate the full input before initializing the iterator. It borrows input
 * for all future calls, so the bytes must stay alive and immutable. The
 * iterator is caller-owned. Initialize before use and access its fields
 * through these functions. It may be copied to fork iteration. */
ArgandResult argand_grapheme_iterator_init(ArgandGraphemeIterator *iterator, ArgandByteView input);

/* Visit the next extended grapheme cluster under Unicode UAX #29. Each span
 * consists of half-open UTF-8 byte offsets in the borrowed input. At the
 * end, set *available to false and leave the span unchanged. All pointers
 * are required. The iterator and outputs stay unchanged on error. */
ArgandResult argand_grapheme_iterator_next(ArgandGraphemeIterator *iterator,
                                    ArgandByteSpan *span, bool *available);

typedef struct ArgandText ArgandText;
typedef uint64_t ArgandClusterId;

typedef struct ArgandTextCluster {
    ArgandClusterId id;
    ArgandByteSpan source;
} ArgandTextCluster;

/* Create an owned copy of validated UTF-8. The output is changed on success
 * only. An empty view is valid. The caller serializes access to each object. */
ArgandResult argand_text_create(const ArgandAllocator *allocator, ArgandByteView input, ArgandText **out);
void argand_text_destroy(ArgandText *text);

/* A counted borrow, valid until the next successful content change or
 * destruction. An empty or null object returns a null, zero-length view. */
ArgandByteView argand_text_bytes(const ArgandText *text);
size_t argand_text_cluster_count(const ArgandText *text);
ArgandResult argand_text_cluster(const ArgandText *text, size_t index, ArgandTextCluster *out);

/* Replace a half-open byte range at scalar boundaries. Replacement may
 * borrow from this text. Byte-identical replacement is a no-op. IDs are
 * nonzero and local to this text. An untouched cluster retains its ID when
 * the same source bytes still form exactly one cluster after the edit.
 * New or changed clusters get fresh IDs. Failure leaves the object intact. */
ArgandResult argand_text_replace(ArgandText *text, ArgandByteSpan source, ArgandByteView replacement);

typedef enum ArgandGlyphPresentation {
    ARGAND_GLYPH_PRESENTATION_TEXT,
    ARGAND_GLYPH_PRESENTATION_EMOJI,
    ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK,
    ARGAND_GLYPH_PRESENTATION_REPLACEMENT,
    ARGAND_GLYPH_INVISIBLE,
    ARGAND_GLYPH_TAB,
    ARGAND_GLYPH_LINE_BREAK
} ArgandGlyphPresentation;

typedef struct ArgandGlyphMetrics {
    ArgandGlyphPresentation presentation;
    uint8_t columns;
} ArgandGlyphMetrics;

/* Measure exactly one complete extended grapheme cluster under the given
 * width policy. Tabs and line breaks have zero intrinsic columns. Controls
 * requiring a visible replacement and isolated marks each reserve one cell.
 * See CONTRACTS.md for the Unicode data and presentation rules. Malformed,
 * empty or multi-cluster input, an invalid policy, or a null output returns
 * INVALID_ARGUMENT. The output stays unchanged on failure. */
ArgandResult argand_glyph_measure(ArgandByteView glyph, ArgandWidthPolicy policy, ArgandGlyphMetrics *out);

#ifdef __cplusplus
}
#endif
#endif
