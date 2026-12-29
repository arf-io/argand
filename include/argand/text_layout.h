#ifndef ARGAND_TEXT_LAYOUT_H
#define ARGAND_TEXT_LAYOUT_H

#include <argand/text_analysis.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandTextLayout ArgandTextLayout;

typedef enum ArgandCaretAffinity { ARGAND_CARET_LEADING, ARGAND_CARET_TRAILING } ArgandCaretAffinity;
typedef struct ArgandCaret { size_t offset; ArgandCaretAffinity affinity; } ArgandCaret;
/* WORD breaks a row between words, and a word that is wider than a row anywhere. Spaces that no longer fit behind a word stay
 * with it, at the edge, and have no glyph. CLUSTER breaks between any two characters. GROUP breaks where two or more spaces
 * stand side by side, so a line of hints, "n next   esc back", keeps each of them whole; what is wider than a row on its own
 * is broken as WORD does. An editor has no use for it and refuses it. */
typedef enum ArgandWrapMode { ARGAND_WRAP_NONE, ARGAND_WRAP_WORD, ARGAND_WRAP_CLUSTER, ARGAND_WRAP_GROUP } ArgandWrapMode;
typedef struct ArgandTextLayoutOptions {
    ArgandWidthPolicy width;
    ArgandConstraints bounds;
    ArgandWrapMode wrap;
    ArgandAlign align;
    ArgandDirection base_direction;
    uint32_t tab_stop;
    bool ellipsis;
} ArgandTextLayoutOptions;

typedef struct ArgandClusterView {
    ArgandClusterId id;
    ArgandByteSpan source;
    ArgandByteView glyph;
    ArgandCellPoint position;
    uint32_t columns;
    uint8_t bidi_level;
} ArgandClusterView;

/* Construct an immutable terminal layout. The owned form copies text bytes
 * and preserves cluster IDs independently of later edits and destruction.
 * The borrowed form keeps a reference to the caller's unchanged bytes until
 * the layout is destroyed. Its IDs are local to this layout. Both require
 * options and a nonzero tab stop. Errors leave the output unchanged. */
ArgandResult argand_text_layout_create(const ArgandAllocator *allocator, const ArgandText *text,
                                       const ArgandTextLayoutOptions *options, ArgandTextLayout **out);
ArgandResult argand_text_layout_create_borrowed(const ArgandAllocator *allocator, ArgandByteView text,
                                                const ArgandTextLayoutOptions *options, ArgandTextLayout **out);
void argand_text_layout_destroy(ArgandTextLayout *layout);
ArgandCellSize argand_text_layout_size(const ArgandTextLayout *layout);
/* Borrow the immutable logical source for the lifetime of the layout. */
ArgandByteView argand_text_layout_source(const ArgandTextLayout *layout);
/* Enumerate drawable entries in visual row-major order. A tab has a single
 * space glyph and its full column count. An ellipsis has ID zero and a
 * zero-length source span at the omission boundary. Glyph views expire
 * when the layout is destroyed. */
size_t argand_text_layout_cluster_count(const ArgandTextLayout *layout);
ArgandResult argand_text_layout_cluster(const ArgandTextLayout *layout, size_t index, ArgandClusterView *out);
/* Hit a caret grid position. X is an edge column (zero through the layout
 * width, inclusive). Y is a row. Padding snaps to the nearest edge. Shared
 * edges prefer the glyph on the left, and an interior tie snaps right. */
ArgandResult argand_text_layout_hit(const ArgandTextLayout *layout, ArgandCellPoint cell, ArgandCaret *out);
/* LEADING refers to a cluster start and TRAILING to a cluster end,
 * both in logical byte order. Map a visible caret to its visual grid edge.
 * Interior bytes and clipped content do not have caret positions. */
ArgandResult argand_text_layout_caret_position(const ArgandTextLayout *layout, ArgandCaret caret,
                                               ArgandCellPoint *out);

#ifdef __cplusplus
}
#endif
#endif
