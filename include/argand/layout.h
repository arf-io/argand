#ifndef ARGAND_LAYOUT_H
#define ARGAND_LAYOUT_H

#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandBoxLayoutKind {
    ARGAND_BOX_LAYOUT_ROW, ARGAND_BOX_LAYOUT_COLUMN, ARGAND_BOX_LAYOUT_STACK
} ArgandBoxLayoutKind;

typedef enum ArgandBoxAlign { ARGAND_BOX_START, ARGAND_BOX_CENTER, ARGAND_BOX_END } ArgandBoxAlign;
typedef struct ArgandBoxInsets { uint32_t left, top, right, bottom; } ArgandBoxInsets;

typedef struct ArgandBoxItem {
    ArgandExtentRange columns, rows;
    bool grow_columns, grow_rows;
} ArgandBoxItem;

typedef struct ArgandBoxLayout {
    ArgandBoxLayoutKind kind;
    ArgandBoxInsets padding;
    uint32_t gap;                 /* Cells between adjacent row or column children. */
    ArgandBoxAlign horizontal, vertical;
    ArgandBoxItem fallback;
    const ArgandBoxItem *items;   /* Overrides by direct-child insertion index. */
    size_t item_count;
    ArgandCellPoint offset;       /* Moves each placed child, which may then start before the
                                     content box; children stay clipped to it. */
} ArgandBoxLayout;

/* Mount a container with owned copies of layout and its item overrides.
 * A zero-initialized layout is an intrinsic row aligned to the upper left.
 * The fallback applies after the last override. Bounded min == max fixes
 * that extent. Space is shared equally among eligible children, with
 * earlier children taking leftover cells. Padding clips child paint/hits. */
ArgandResult argand_box_layout_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                     const ArgandBoxLayout *layout, ArgandNodeId *out);
/* Replace the configuration of a mounted box layout and invalidate layout.
 * On failure the existing configuration and published frame stay valid. */
ArgandResult argand_box_layout_set(ArgandTree *tree, ArgandNodeId node, const ArgandBoxLayout *layout);

#ifdef __cplusplus
}
#endif
#endif
