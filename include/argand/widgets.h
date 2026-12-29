#ifndef ARGAND_WIDGETS_H
#define ARGAND_WIDGETS_H

#include <argand/layout.h>
#include <argand/shade.h>
#include <argand/skin.h>
#include <argand/text_layout.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandLabelStyle {
    ArgandWidthPolicy width;  /* Set both ambiguous and emoji widths. */
    ArgandWrapMode wrap;
    ArgandAlign align;
    ArgandDirection direction;
    uint32_t tab_stop;      /* Must be positive. */
    bool ellipsis;
    ArgandCellStyle color;
} ArgandLabelStyle;

typedef struct ArgandLabelOptions {
    ArgandByteView text;
    ArgandLabelStyle style;
    ArgandByteView link;    /* The address the text leads to, in a terminal and on a page that have links; empty for
                             * none. Printable ASCII without spaces (argand_frame_link). */
    uint32_t letters;       /* Bold, italic, underlined, struck: ARGAND_LETTERS_ bits (frame.h). Zero is plain. */
    bool keys;              /* The text is a line of hints, "n next   esc back" (argand_key_hints): each can be clicked, and
                             * presses its key (focus.h). Mount the label hit-testable for the pointer and focusable for Tab.
                             * A label's own: a panel's title and gradient text refuse it. */
} ArgandLabelOptions;

/* A panel background drawn over the fill and beneath the frame. The
 * shade sees every cell already drawn under the panel, so it can be
 * translucent glass over what is behind, a tint, a procedural or textured
 * paint, or scanlines. Animate it with a paint hook's repaint_us. The
 * context is borrowed for the life of the options. The record is an
 * ArgandShadeHook (shade.h). */

/* The frame strokes default to light square corners, or to ASCII when
 * ascii is set. argand_border_glyphs supplies rounded, double and heavy sets,
 * and any stroke can be given on its own. */
typedef struct ArgandPanelOptions {
    ArgandRgba fill;
    ArgandBoxInsets padding;
    bool framed, ascii;
    ArgandCellStyle border;
    ArgandLabelOptions title;
    const ArgandClipMask *body_mask;  /* Optional child-local shape. */
    ArgandBorderGlyphs glyphs;
    ArgandShadeHook background;
    uint32_t title_inset;         /* Columns from the frame's left edge to the title; zero is one. */
} ArgandPanelOptions;

/* The rule glyph defaults to a light line, or to ASCII when ascii is set.
 * A pattern repeats along the rule and travels when it has a step. */
typedef struct ArgandRuleOptions {
    bool vertical, ascii;
    ArgandCellStyle color;
    ArgandGlyphPattern pattern;
} ArgandRuleOptions;

/* Stock components own copies of counted text and optional mask spans.
 * A label and a rule are leaves. A panel or fill-only box has at most one
 * direct child, which can itself be a container. Setters retain the mount
 * and either replace all options or leave the prior options intact. */
ArgandResult argand_label_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                const ArgandLabelOptions *label, ArgandNodeId *out);
ArgandResult argand_label_set(ArgandTree *tree, ArgandNodeId node, const ArgandLabelOptions *label);
ArgandResult argand_panel_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                const ArgandPanelOptions *panel, ArgandNodeId *out);
ArgandResult argand_panel_set(ArgandTree *tree, ArgandNodeId node, const ArgandPanelOptions *panel);
ArgandResult argand_rule_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                               ArgandRuleOptions rule, ArgandNodeId *out);
ArgandResult argand_rule_set(ArgandTree *tree, ArgandNodeId node, ArgandRuleOptions rule);

#ifdef __cplusplus
}
#endif
#endif
