#ifndef ARGAND_PROMPT_H
#define ARGAND_PROMPT_H

#include <argand/controls.h>
#include <argand/paint_mix.h>
#include <argand/paint_sample.h>
#include <argand/twinkle.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A marquee keeps one row and slides so the caret stays on its last
 * column. A growing prompt wraps every cluster at the text width, a hard
 * break starting a new row, and scrolls rows to keep the caret visible.
 * ARGAND_PROMPT_GROW_WORDS grows the same way but wraps between words: a row
 * breaks after the last run of spaces that fits, the spaces hang at the end
 * of their row (drawn nowhere, and never at the start of the next), a word
 * longer than the row breaks at a cluster, and a hard break ends its row
 * even when the row is full. */
typedef enum ArgandPromptFlow { ARGAND_PROMPT_MARQUEE, ARGAND_PROMPT_GROW, ARGAND_PROMPT_GROW_WORDS } ArgandPromptFlow;
/* The unit laid out per cell and reported per effect record: a grapheme
 * cluster at its measured width (stock), or every Unicode scalar in one
 * column, combining marks and wide characters included. The caret still
 * sits at cluster boundaries. */
typedef enum ArgandPromptUnit { ARGAND_PROMPT_CLUSTER, ARGAND_PROMPT_SCALAR } ArgandPromptUnit;
/* What a marquee shows. Stock shows the whole document and scrolls so the
 * caret holds the last column. The before-caret choices show only the
 * clusters before the caret, with the caret just past them: the newest
 * that fit (tail) or the first that fit (head). */
typedef enum ArgandPromptShow {
    ARGAND_PROMPT_SHOW_ALL, ARGAND_PROMPT_SHOW_BEFORE_CARET_TAIL, ARGAND_PROMPT_SHOW_BEFORE_CARET_HEAD
} ArgandPromptShow;

typedef enum ArgandPromptAnchor {
    ARGAND_PROMPT_TOP_LEFT, ARGAND_PROMPT_TOP_RIGHT, ARGAND_PROMPT_BOTTOM_LEFT, ARGAND_PROMPT_BOTTOM_RIGHT
} ArgandPromptAnchor;
/* One run of text at a fixed place: a title, a button, a status line, a
 * mark. The offset counts inward from the anchored corner, so a right
 * anchor starts offset.x columns left of the right edge. At most
 * max_columns clusters are drawn (zero: up to the node's edge). Labels are
 * drawn after the border, or after the caret when above is set. */
/* A label's text: its own, the hosted modal editor's mode label, or its
 * status: the command line while one is open, else a set message, else
 * the label's own text. */
typedef enum ArgandPromptLabelSource { ARGAND_PROMPT_LABEL_TEXT, ARGAND_PROMPT_LABEL_MODE, ARGAND_PROMPT_LABEL_STATUS } ArgandPromptLabelSource;
typedef struct ArgandPromptLabel {
    ArgandByteView text;
    ArgandPromptAnchor anchor;
    ArgandCellPoint offset;
    uint32_t max_columns;
    ArgandTint ink;
    bool above;
    ArgandPromptLabelSource source;
} ArgandPromptLabel;

/* Caret drawing. A tint mixes color into the cell's background; a glyph
 * is written over the cell; glyph-on-space writes the glyph when the
 * cluster at the caret is absent or decorative and tints otherwise. */
typedef enum ArgandCaretShape {
    ARGAND_CARET_TINT, ARGAND_CARET_GLYPH, ARGAND_CARET_GLYPH_ON_SPACE, ARGAND_CARET_HIDDEN
} ArgandCaretShape;
/* Fixed ink; a pulse eases from color to secondary and back over the
 * period, as 1/2 - cos(2 pi t / period) / 2; a cycle turns the OKLab hue of
 * color a full turn per period, reducing chroma into gamut. */
typedef enum ArgandCaretInk { ARGAND_CARET_INK_FIXED, ARGAND_CARET_INK_PULSE, ARGAND_CARET_INK_CYCLE } ArgandCaretInk;
/* What the caret is about to draw, handed to the style callback, which can
 * change any member. Under is the document cluster at the caret, empty at
 * the end or on a hard break. */
typedef struct ArgandCaretState {
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    ArgandCellPoint cell;      /* Node-local. */
    ArgandByteView under;
    bool visible;
    ArgandCaretShape shape;
    ArgandGlyph glyph;
    ArgandRgba color;
    double alpha, tint_alpha;
} ArgandCaretState;
/* A zero record is a steady tinted block in the stock engaged color. The
 * glyph defaults to a left one-eighth block. A frame pattern animates the
 * glyph by its step under full motion and shows its first frame otherwise.
 * A nonzero blink hides the caret for the part of each period at or past
 * duty; reduced motion keeps it steady and its ink fixed. */
typedef struct ArgandCaretOptions {
    ArgandCaretShape shape;
    ArgandGlyph glyph;
    ArgandGlyphPattern frames;
    ArgandRgba color, secondary;
    double alpha;              /* Glyph coverage. Zero selects 1. */
    double tint_alpha;         /* Tint coverage. Zero selects 0.25. */
    ArgandCaretInk ink;
    ArgandTimeUs ink_period_us;
    ArgandTimeUs blink_us;
    double duty;               /* 0..1 visible share of a blink period. */
    bool erase_hidden;         /* While blinked off, clear the cell's glyph instead of leaving it. */
    ArgandResult (*style)(void *user, ArgandCaretState *state);
    void *user;
} ArgandCaretOptions;

/* A line-number gutter left of the text: each drawn row shows its visual
 * row number right-aligned, then a space. Its width is the digit count of
 * the logical line count plus one, at least min_columns. */
typedef struct ArgandPromptGutter { bool enabled; uint32_t min_columns; ArgandTint ink; } ArgandPromptGutter;

/* Accepted input reported for effects ("typing weather"). Each inserted
 * cluster gives one record at the frame cell where it is laid out right
 * after the edit; a cluster outside the frame reports the caret cell,
 * clamped into the frame. Hard breaks are skipped. A paste reports every
 * cluster, only its last one (burst) or nothing (off). Deletion and
 * submission optionally report one record at the caret. */
typedef enum ArgandInputEffectKind {
    ARGAND_INPUT_TYPED, ARGAND_INPUT_PASTED, ARGAND_INPUT_DRAFTED, ARGAND_INPUT_DELETED, ARGAND_INPUT_SUBMITTED
} ArgandInputEffectKind;
typedef enum ArgandPastePolicy { ARGAND_PASTE_EACH, ARGAND_PASTE_BURST, ARGAND_PASTE_OFF } ArgandPastePolicy;
typedef struct ArgandInputEffectOptions {
    bool enabled;
    ArgandPastePolicy paste;
    double intensity;          /* 0..1, carried on every record. */
    uint32_t limit;            /* Newest records kept per edit. Zero selects 64. */
    uint32_t capacity;         /* Undrained records kept, oldest dropped first. Zero selects 64. */
    bool deletions, submissions;
} ArgandInputEffectOptions;
typedef struct ArgandInputEffect {
    uint64_t serial;           /* Starts at 1 and increases per record. */
    ArgandInputEffectKind kind;
    ArgandTimeUs at;           /* Tree time of acceptance. */
    ArgandCellPoint cell;      /* Frame coordinates. */
    size_t offset;             /* Byte offset of the cluster after the edit. */
    ArgandGlyph text;          /* Empty for clusters a glyph cannot hold. */
    double intensity;
} ArgandInputEffect;

/* A prompt draws a borrowed editor. Everything it draws is mixed over what
 * lies beneath: the fill, the border, the labels, the gutter, the prefix,
 * the text (per-cluster ink by callback), the selection and the caret.
 * Text sits inside the node at the insets, after the gutter and the
 * prefix. Visible text rows are the content rows plus extra_rows, between
 * min_rows and max_rows (grow), or one (marquee). Strings are copied. */
typedef struct ArgandPromptOptions {
    ArgandEditor *editor;
    const ArgandEditorKeyMap *keys;
    ArgandPromptFlow flow;
    ArgandPromptUnit unit;
    uint32_t min_rows, max_rows, extra_rows;
    /* Size a growing prompt by the rows holding text: a caret that wraps
     * past an exactly full last row scrolls instead of adding a row. Stock
     * sizing counts the caret's row so no text leaves view while typing. */
    bool size_by_text_rows;
    /* Rows below the visible ones that still count for scrolling; text and
     * caret there are not drawn. Stock zero keeps the caret always visible. */
    uint32_t overhang_rows;
    ArgandBoxInsets insets;
    ArgandTint fill;
    ArgandMixOptions fill_mix;
    bool framed;
    ArgandBorderGlyphs border;
    ArgandTint border_ink;
    const ArgandPromptLabel *labels;  /* label_count labels, copied with their text; a count with none is refused. */
    size_t label_count;
    ArgandPromptGutter gutter;
    ArgandMark prefix;         /* Drawn on the first drawn row only. */
    ArgandTint prefix_ink;
    ArgandTint text;
    ArgandTint text_scrim;      /* Mixed into the background under each document glyph. */
    ArgandMixOptions text_mix;  /* Classes and rounding for text, labels and the caret glyph. */
    ArgandPromptShow show;
    bool center;               /* A marquee centers what it shows in the text columns. */
    ArgandGlyph newline;       /* Marquee glyph for a hard break; empty leaves its cell blank. */
    ArgandResult (*ink)(void *user, size_t cluster, ArgandTimeUs now, ArgandRgba *color);
    void *ink_user;
    ArgandTint selection;      /* An alpha of zero, without a selection_paint: a third of the text's ink. */
    bool selection_above;      /* Tint the selection after its text rather than before. */
    ArgandCaretOptions caret;
    bool submit_on_enter;
    /* A borrowed modal editor over the same editor takes key, text and
     * paste input; its current mode's caret replaces caret when the mode
     * has one, and row motions follow this prompt's layout. */
    struct ArgandModalEditor *modal;
    ArgandInputEffectOptions effects;
    ArgandTimeUs repaint_us;   /* Repaint cadence for an animated caret or ink. Zero: none. */
    /* Under ARGAND_PROMPT_SCALAR a lone combining mark has a column of its own.
     * Stock draws it on a dotted circle (U+25CC); this stores the mark
     * alone in its cell, and the presenter adds the base. */
    bool bare_marks;
    /* The prompt as a material, with no callback. Each paint is optional
     * and borrowed, and is sampled at paint_origin plus the cell.
     *   fill_paint       The field behind the prompt, cell by cell, in
     *                    place of fill's color. fill.alpha scales it (zero
     *                    is 1). With fill_index_rows the sample index is
     *                    each row's distance from the caret's row and the
     *                    caret's row is y = 0 of the paint, so a per-index
     *                    paint, or a paint with a row focus at 0, dims,
     *                    desaturates or slows away from the row being
     *                    typed on.
     *   stars            Stock twinkling cells drawn over the fill and
     *                    beneath the text.
     *   selection_paint  The selection, in place of selection's color.
     *   ink_paint        The text ink, cluster by cluster, when there is
     *                    no ink callback: cluster n samples at index
     *                    ink_index + ink_index_step * n, so a hue steps
     *                    along what is typed.
     * With any of these and a zero repaint_us the prompt repaints 30 times
     * a second. */
    const ArgandPaint *fill_paint, *selection_paint, *ink_paint;
    bool fill_index_rows;
    double ink_index, ink_index_step;
    const ArgandCellStars *stars;
    ArgandCellPoint paint_origin;
} ArgandPromptOptions;

/* Stock text and caret colors, one marquee row, no chrome. */
ArgandPromptOptions argand_prompt_options_default(void);
/* Mounts take focus input as the editor view does and emit the same
 * control intents. The editor must outlive the mount. */
ArgandResult argand_prompt_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandPromptOptions *options, ArgandNodeId *out);
ArgandResult argand_prompt_set(ArgandTree *tree, ArgandNodeId node, const ArgandPromptOptions *options);
/* Replace the whole document and place the caret at a byte offset, as an
 * accepted draft: the clusters between the common prefix and suffix of the
 * old and new text are reported as drafted. */
ArgandResult argand_prompt_draft(ArgandTree *tree, ArgandNodeId node, ArgandByteView text, size_t caret);
/* Move queued records out, oldest first. NULL/zero queries the count.
 * Records past capacity stay queued. */
ArgandResult argand_prompt_input_effects(ArgandTree *tree, ArgandNodeId node, ArgandInputEffect *out, size_t capacity,
                                         size_t *count);

#ifdef __cplusplus
}
#endif
#endif
