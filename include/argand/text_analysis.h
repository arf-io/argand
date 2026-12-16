#ifndef ARGAND_TEXT_ANALYSIS_H
#define ARGAND_TEXT_ANALYSIS_H

#include <argand/text.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandDirection {
    ARGAND_DIRECTION_AUTO,
    ARGAND_DIRECTION_LTR,
    ARGAND_DIRECTION_RTL
} ArgandDirection;

typedef struct ArgandLineBreak {
    size_t offset;
    bool mandatory;
} ArgandLineBreak;

/* Unicode 17 default UAX #14 opportunities in increasing UTF-8 byte order.
 * The last opportunity is mandatory, including offset zero for empty text.
 * Use a null array and zero capacity to query count. An insufficient array
 * leaves its elements unchanged and reports the required count. Other errors
 * preserve all outputs. A terminal layout intersects these opportunities
 * with its grapheme boundaries. */
ArgandResult argand_line_breaks(const ArgandAllocator *allocator, ArgandByteView input,
                                ArgandLineBreak *breaks, size_t capacity, size_t *count);

typedef struct ArgandBidi ArgandBidi;

/* Resolve paragraphs using Unicode 17 UAX #9. The result owns decoded scalars
 * and byte offsets, so input bytes may be released when this call returns.
 * AUTO uses each paragraph's first strong type outside isolates, with LTR
 * as fallback. The output is unchanged on failure. */
ArgandResult argand_bidi_create(const ArgandAllocator *allocator, ArgandByteView input,
                                ArgandDirection direction, ArgandBidi **out);
void argand_bidi_destroy(ArgandBidi *bidi);
size_t argand_bidi_count(const ArgandBidi *bidi);

#define ARGAND_BIDI_REMOVED_LEVEL UINT8_MAX

typedef struct ArgandBidiScalar {
    ArgandByteSpan source;
    uint32_t scalar;
    uint8_t level;
    uint8_t paragraph_level;
    bool paragraph_separator; /* Unicode bidi class B. */
} ArgandBidiScalar;

/* Inspect a logical scalar. Its level precedes line-level resets and is
 * ARGAND_BIDI_REMOVED_LEVEL for the controls excluded by rule X9. A separator
 * belongs to the paragraph it ends. The text end also ends its paragraph. */
ArgandResult argand_bidi_scalar(const ArgandBidi *bidi, size_t index, ArgandBidiScalar *out);

typedef struct ArgandBidiVisual {
    size_t logical_index;
    ArgandByteSpan source;
    uint32_t display_scalar;
    uint8_t level;
} ArgandBidiVisual;

/* Apply UAX #9 L1 and L2 to a line within one paragraph. Both ends must
 * be scalar boundaries. Return records in visual order with resolved levels
 * and Unicode mirror substitutions where available. X9 controls are omitted.
 * Empty lines are valid. Query and insufficient-buffer rules match
 * argand_line_breaks. The caller may reuse the immutable analysis across lines. */
ArgandResult argand_bidi_reorder_line(const ArgandBidi *bidi, ArgandByteSpan line,
                                      ArgandBidiVisual *visual, size_t capacity, size_t *count);

typedef struct ArgandScriptRun {
    ArgandByteSpan source;
    char script[5]; /* NUL-terminated ISO 15924 code, e.g. "Latn". */
} ArgandScriptRun;

/* Resolve Unicode 17 Script and Script_Extensions over complete graphemes
 * and return adjoining runs in logical order. Query and insufficient-buffer
 * rules match argand_line_breaks. Empty text has zero runs. */
ArgandResult argand_script_runs(const ArgandAllocator *allocator, ArgandByteView input,
                                ArgandScriptRun *runs, size_t capacity, size_t *count);

#ifdef __cplusplus
}
#endif
#endif
