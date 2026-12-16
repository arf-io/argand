#ifndef ARGAND_STYLE_H
#define ARGAND_STYLE_H

#include <argand/property.h>
#include <argand/text_paint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t ArgandStyleTag;
typedef struct ArgandStyleElement {
    ArgandStyleTag role, region;
    uint64_t states;
} ArgandStyleElement;
typedef struct ArgandStyleCondition {
    ArgandStyleTag role, region;  /* Zero is a wildcard. */
    uint64_t require, forbid;   /* Disjoint caller-defined state masks. */
} ArgandStyleCondition;
typedef enum ArgandStyleRelation { ARGAND_STYLE_SELF, ARGAND_STYLE_PARENT, ARGAND_STYLE_ANCESTOR } ArgandStyleRelation;
typedef struct ArgandStyleSelector {
    ArgandStyleCondition subject, ancestor;
    ArgandStyleRelation relation;
    ArgandStyleTag text_region;  /* Zero is a wildcard. */
    ArgandClusterId cluster_id;  /* Zero is a wildcard. */
    bool match_bytes, match_characters;
    ArgandByteSpan bytes;       /* Match the first logical byte in [begin, end). */
    uint32_t first_scalar, last_scalar; /* Inclusive Unicode scalar interval. */
} ArgandStyleSelector;

typedef struct ArgandStyleRule {
    ArgandStyleSelector selector;
    ArgandPropertyId property;
    ArgandValue value;
    bool override;
} ArgandStyleRule;
typedef struct ArgandStyleSheet ArgandStyleSheet;
typedef struct ArgandStyleSheets {
    const ArgandStyleSheet *const *items; /* Earlier sheets have earlier declaration order. */
    size_t count;
} ArgandStyleSheets;

/* Copy rules and TEXT payloads. Sheet storage is immutable and shareable. */
ArgandResult argand_style_sheet_create(const ArgandAllocator *allocator, const ArgandStyleRule *rules,
                                size_t count, ArgandStyleSheet **out);
void argand_style_sheet_destroy(ArgandStyleSheet *sheet);

typedef struct ArgandStylePath {
    ArgandStyleElement element;
    const ArgandStyleElement *ancestors; /* Immediate parent first. */
    size_t ancestor_count;
} ArgandStylePath;
typedef struct ArgandStyleRegion { ArgandStyleTag tag; ArgandByteSpan bytes; } ArgandStyleRegion;
typedef struct ArgandStyleSubject {
    ArgandStylePath path;
    ArgandByteView source;
    ArgandByteSpan text;         /* Empty for a component or a synthetic glyph. */
    ArgandClusterId cluster_id;
    const ArgandStyleRegion *regions;
    size_t region_count;
} ArgandStyleSubject;

/* Highest priority tier, then specificity, then latest declaration.
 * No match writes false to matched and leaves out unchanged. A selected
 * TEXT value borrows from the winning sheet until it is destroyed. */
ArgandResult argand_style_resolve(ArgandStyleSheets sheets, const ArgandStyleSubject *subject, ArgandPropertyId property,
                           bool *matched, ArgandValue *out);

typedef struct ArgandStyleMount { ArgandNodeId node; ArgandStyleElement element; } ArgandStyleMount;
/* Style only the listed writable properties, using current tree ancestry.
 * Mount annotations are unique and optional, defaulting to zero for omitted
 * nodes. A property with no match is untouched. All matched writes commit
 * together. The caller keeps sheets and their views live for the call. */
ArgandResult argand_tree_apply_styles(ArgandTree *tree, ArgandStyleSheets sheets, const ArgandStyleMount *mounts,
                               size_t mount_count, const ArgandPropertyRef *targets, size_t target_count);

typedef struct ArgandTextStyles {
    ArgandStyleSheets sheets;
    ArgandStylePath path;
    const ArgandStyleRegion *regions;
    size_t region_count;
} ArgandTextStyles;

/* Overlay the winning RGBA foreground and background declarations on each
 * visible cluster's existing span/base style. Other properties are ignored.
 * A matched channel replaces its procedural paint. Ownership is preserved
 * on a surface, or assigned to the mounted node in a paint callback. */
ArgandResult argand_style_text_paint(const ArgandSurfaceView *view, ArgandCellPoint position, const ArgandTextLayout *layout,
                              const ArgandTextPaintOptions *paint, const ArgandTextStyles *styles);
ArgandResult argand_paint_styled_text(ArgandPaintContext *paint, ArgandCellPoint position, const ArgandTextLayout *layout,
                                      const ArgandTextPaintOptions *options, const ArgandTextStyles *styles);

#ifdef __cplusplus
}
#endif
#endif
