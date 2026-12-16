#ifndef ARGAND_PROMPT_MATERIAL_H
#define ARGAND_PROMPT_MATERIAL_H

#include <argand/prompt.h>
#include <argand/shade.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Prompt materials ---------------------------------------------------
 *
 * A prompt material is a whole prompt surface as data: an animated field
 * behind everything, drawn at cell, half-block, shade or braille
 * resolution; twinkling stars over it; a layout of labels and instruments
 * around an input row; the input row's ink, scrim, selection, typing
 * effects and cursor; and a hue that steps along marks, frames, bars and
 * typed text. 16 stock materials are selected by name
 * (argand_prompt_material_stock); every member of the record may then be
 * changed, and every formula replaced (field, star, hue, the input row).
 * argand_prompt_surface_mount draws a material over a node at any size;
 * argand_prompt_material_shade draws its field and stars as any cell shade.
 *
 * The arithmetic is integer: colors are 0xRRGGBB bytes, shares are
 * thousandths (permille), times whole milliseconds, a turn of every phase
 * is 1024 steps of a pinned sine table, and a position is in 1024ths of a
 * cell. The same record therefore draws the same cells on every platform.
 *
 * The field at a point (x, y) of an area at time t (ms; zero when motion is
 * off or reduced):
 *   SOLID     base.
 *   LINEAR    u = X + p, where X = (x + origin_x) / scale steps,
 *             Y = (y + origin_y) * aspect / 1000 / scale, and p the phase:
 *             (t mod period) * 1024 / period + phase * 1024 / 360.
 *   DIAGONAL  u = (X cos a + Y sin a) + p at angle a.
 *   WAVE      u = X + sin(Y + p) * wave_amplitude / 1300 + p.
 *   ROTATION  u = X cos p + Y sin p: the gradient turns once a period.
 *   PLASMA    u = (sum of four sines of X + p, Y - p, (X + Y) / 2 + 2p and
 *             the radius of (X mod 8192, Y mod 8192) - 3p, + 4000) * 1024 /
 *             8000 + p, with an integer square root.
 * u selects a color: PALETTE wraps u through the palette's stops, mixing
 * linearly between neighbours (1024 steps a turn); HUE_WHEEL is the HSV hue
 * u * 360 / 1024 + base_hue at saturation 1 and value 0.8; RGB_SINE is
 * 30 + 95 (1 + sin(u + k)) for k = 0, 1/3, 2/3 of a turn. The color is
 * desaturated toward its luma by `saturation`, mixed over base by
 * `brightness`, and grained by a hashed -8..8 times grain / 1000 per cell.
 *
 * Bands: with `bands` set (as the stock materials drawn around a prompt
 * have it) rows fall off from the focus row: at distance d the saturation and brightness are
 * multiplied d times by row_saturation and row_brightness thousandths, and
 * the period divided d times by row_speed thousandths (so a row_speed under
 * 1000 slows the rows away from the prompt), never below 1 ms.
 *
 * Stars: a cell whose seeded hash lands under star_density thousandths
 * holds a star with its own period (star_period_ms plus a hashed share of
 * star_period_range_ms) and phase. It is lit for star_duty of the period,
 * rising over star_attack of that by a smoothstep and falling over the
 * rest; its amount is star_floor + (1000 - star_floor) * envelope, scaled
 * by star_peak, and at 8 thousandths or more it draws a glyph of its set
 * in a hashed star_palette color mixed over the cell by the amount. */

typedef enum ArgandPromptMaterialEffect {
    ARGAND_PROMPT_MATERIAL_SOLID, ARGAND_PROMPT_MATERIAL_LINEAR, ARGAND_PROMPT_MATERIAL_DIAGONAL, ARGAND_PROMPT_MATERIAL_WAVE,
    ARGAND_PROMPT_MATERIAL_ROTATION, ARGAND_PROMPT_MATERIAL_PLASMA
} ArgandPromptMaterialEffect;
typedef enum ArgandPromptMaterialColor {
    ARGAND_PROMPT_MATERIAL_PALETTE, ARGAND_PROMPT_MATERIAL_HUE_WHEEL, ARGAND_PROMPT_MATERIAL_RGB_SINE
} ArgandPromptMaterialColor;
/* How a cell shows the field:
 *   CELL        the field at the cell's top left corner is the background.
 *   UPPER_HALF  an upper half block: the field a quarter of the way down
 *               is its ink, three quarters down its background.
 *   LEFT_HALF   the same across the cell, as a left half block.
 *   SHADE       a light or medium shade in a three-cell diagonal dither,
 *               inked with foreground mixed 130 thousandths over the field.
 *   BRAILLE     eight samples at the dots' centres; a dot is raised where
 *               the sample's mean channel exceeds base's by its threshold
 *               (5 41 / 57 21 / 29 61 / 45 13 by row, left then right),
 *               inked with foreground mixed 250 thousandths over the field
 *               at the corner, which is the background. */
typedef enum ArgandPromptMaterialPixels {
    ARGAND_PROMPT_PIXELS_CELL, ARGAND_PROMPT_PIXELS_UPPER_HALF, ARGAND_PROMPT_PIXELS_LEFT_HALF, ARGAND_PROMPT_PIXELS_SHADE,
    ARGAND_PROMPT_PIXELS_BRAILLE
} ArgandPromptMaterialPixels;
/* What surrounds the field (argand_prompt_surface_mount):
 *   FIELD     the field alone.
 *   PROMPT    a mark and the input row on the focus row, x = 5 cells in
 *             (0 when 12 columns or fewer), with muted labels two rows
 *             above and below it and at the top and bottom when there is
 *             room (more than 8 rows).
 *   CONTROLS  a framed playground of at least 64 x 26 (smaller falls back
 *             to PROMPT): a six-row menu with the `selection` row lit in
 *             its hue, a divider, a live value as a number and an
 *             eighth-block bar, a half-cell rail, a braille interference
 *             graph (27 rows or more; a dotted bar otherwise), and a framed
 *             input row near the bottom. With `modal` everything is dimmed
 *             and a framed panel of the field holds a title, a line, a
 *             dotted bar and two buttons.
 *   RIBBON    a centred input row whose characters each take the next hue,
 *             under a title, with a hue wave of half blocks across the
 *             bottom twelve rows (more than 12 rows).
 *   SCOPE     a framed braille interference graph, a bar and the value
 *             (at least 8 x 8). No input row. */
typedef enum ArgandPromptMaterialLayout {
    ARGAND_PROMPT_LAYOUT_FIELD, ARGAND_PROMPT_LAYOUT_PROMPT, ARGAND_PROMPT_LAYOUT_CONTROLS, ARGAND_PROMPT_LAYOUT_RIBBON,
    ARGAND_PROMPT_LAYOUT_SCOPE
} ArgandPromptMaterialLayout;
/* The input row's cursor: a left half block, a lower eighth, a vertical
 * bar, or a braille dot orbiting the cell every 100 ms (its first dot when
 * motion is off). Each glows in hue 0 mixed over base by 650 to 1000
 * thousandths on a 2.4 s sine. */
typedef enum ArgandPromptMaterialCursor {
    ARGAND_PROMPT_CURSOR_BLOCK, ARGAND_PROMPT_CURSOR_UNDERLINE, ARGAND_PROMPT_CURSOR_BAR, ARGAND_PROMPT_CURSOR_ORBIT
} ArgandPromptMaterialCursor;
/* Star glyphs: a mix of braille dots, middle dots and stars; braille
 * dots; punctuation; mathematical dots and stars; or `glyphs` (none: the
 * mix). A glyph outside ASCII, box drawing, block elements and braille,
 * other than the dots of these sets, draws as '?'. */
typedef enum ArgandPromptMaterialStarGlyphs {
    ARGAND_PROMPT_STARS_MIXED, ARGAND_PROMPT_STARS_BRAILLE, ARGAND_PROMPT_STARS_PUNCTUATION, ARGAND_PROMPT_STARS_MATH,
    ARGAND_PROMPT_STARS_CUSTOM
} ArgandPromptMaterialStarGlyphs;

enum { ARGAND_PROMPT_MATERIAL_COLORS = 8, ARGAND_PROMPT_MATERIAL_GLYPHS = 32 };

/* The text a layout draws besides the input row, by layout. Each is drawn
 * as given, one line; an empty caption draws nothing. The stock materials
 * share one set (argand_prompt_material_stock fills it).
 *   PROMPT    MARK before the row; TITLE at the top, ABOVE and BELOW two
 *             rows from the row, FOOTER at the bottom.
 *   CONTROLS  HEADING on the frame, COLLECTION over six MENU rows (MENU +
 *             0..5), SIGNAL and the value's UNIT over the bar, RAIL, GRAPH,
 *             CLOSING on the bottom frame, and the modal's MODAL_TITLE,
 *             MODAL_LINE and MODAL_BUTTONS.
 *   RIBBON    RIBBON_TITLE and RIBBON_FOOTER.
 *   SCOPE     SCOPE_TITLE on the frame, SCOPE_LINE, and SCOPE_VALUE before
 *             the value. */
typedef enum ArgandPromptMaterialCaption {
    ARGAND_PROMPT_CAPTION_MARK, ARGAND_PROMPT_CAPTION_TITLE, ARGAND_PROMPT_CAPTION_ABOVE, ARGAND_PROMPT_CAPTION_BELOW,
    ARGAND_PROMPT_CAPTION_FOOTER, ARGAND_PROMPT_CAPTION_HEADING, ARGAND_PROMPT_CAPTION_COLLECTION, ARGAND_PROMPT_CAPTION_MENU,
    ARGAND_PROMPT_CAPTION_SIGNAL = ARGAND_PROMPT_CAPTION_MENU + 6, ARGAND_PROMPT_CAPTION_UNIT, ARGAND_PROMPT_CAPTION_RAIL,
    ARGAND_PROMPT_CAPTION_GRAPH, ARGAND_PROMPT_CAPTION_CLOSING, ARGAND_PROMPT_CAPTION_MODAL_TITLE, ARGAND_PROMPT_CAPTION_MODAL_LINE,
    ARGAND_PROMPT_CAPTION_MODAL_BUTTONS, ARGAND_PROMPT_CAPTION_RIBBON_TITLE, ARGAND_PROMPT_CAPTION_RIBBON_FOOTER,
    ARGAND_PROMPT_CAPTION_SCOPE_TITLE, ARGAND_PROMPT_CAPTION_SCOPE_LINE, ARGAND_PROMPT_CAPTION_SCOPE_VALUE,
    ARGAND_PROMPT_MATERIAL_CAPTIONS
} ArgandPromptMaterialCaption;

typedef struct ArgandPromptMaterial ArgandPromptMaterial;

/* A point of a material's field: the drawn area, the clock in whole
 * milliseconds (zero under reduced motion or with motion off) and the
 * position in 1024ths of a cell from the area's top left. */
typedef struct ArgandPromptMaterialPoint {
    ArgandCellSize area;
    uint64_t ms;
    int32_t x, y;
} ArgandPromptMaterialPoint;
/* A lit star: its glyph (a Unicode scalar), ink and amount in thousandths
 * (8..1000) of the ink over the cell. */
typedef struct ArgandPromptMaterialStar {
    bool lit;
    uint32_t scalar;
    ArgandRgba ink;
    int32_t amount;
} ArgandPromptMaterialStar;

/* Formula hooks. Each replaces the stock formula of the same name (which a
 * hook may call). A failure fails the drawing. */
typedef struct ArgandPromptMaterialFieldHook {
    ArgandResult (*color)(void *user, const ArgandPromptMaterial *material, ArgandPromptMaterialPoint point, ArgandRgba *out);
    void *user;
} ArgandPromptMaterialFieldHook;
typedef struct ArgandPromptMaterialStarHook {
    ArgandResult (*star)(void *user, const ArgandPromptMaterial *material, uint64_t ms, int32_t x, int32_t y,
                         ArgandPromptMaterialStar *out);
    void *user;
} ArgandPromptMaterialStarHook;
typedef struct ArgandPromptMaterialHueHook {
    ArgandResult (*hue)(void *user, const ArgandPromptMaterial *material, uint64_t ms, int64_t index, ArgandRgba *out);
    void *user;
} ArgandPromptMaterialHueHook;
/* A layout region's cell formula in place of the stock one. */
typedef struct ArgandPromptMaterialShadeHook { ArgandCellShade shade; void *context; } ArgandPromptMaterialShadeHook;

/* The material record. Ranges (argand_prompt_material_valid refuses others):
 *   seed                 any; origin_x, origin_y  within +-1000000 cells
 *   period_ms            1..86400000   phase, angle, base_hue  +-360000 degrees
 *   scale                1..65536 cells one turn of the field spans
 *   aspect               1..100000 thousandths of a column a row counts
 *   wave_amplitude       0..100000     saturation, brightness, grain  0..1000
 *   palette_count        1..8          focus_row  -1 (the middle) ..1000000
 *   row_speed            1..1000000    row_saturation, row_brightness  0..1000
 *   star_density         0..1000       glyph_count  0..32
 *   star_period_ms       1..1000000    star_period_range_ms  0..1000000
 *   star_duty, star_attack, star_floor, star_peak  0..1000
 *   star_palette_count   1..8          hue_step, hue_speed  +-360000
 *   hue_saturation, hue_brightness, text_scrim  0..1000
 *   value                0..1000000    border  rounded, square, double, heavy
 *   text, captions       valid UTF-8 (the document the material opens with,
 *                        and the layout's captions)
 * Colors are read without their alpha. hue_speed turns the hue that many
 * degrees a second; the hue of index i is base_hue + i * hue_step plus
 * that, at hue_saturation and hue_brightness (HSV). The input row's text is
 * foreground over base mixed in at text_scrim; labels use the same scrim.
 * `paint`, when set (and there is no field hook), is the field instead of
 * the effect: any ArgandPaint, sampled at (x / 1024 + origin_x, y / 1024 +
 * origin_y) on the material clock, so every pixel mode, the stars and the
 * layouts draw over it. Borrowed while drawn. `graph` and `wave`, when
 * set, draw the controls and scope layouts' interference graph and the
 * ribbon's wave in place of argand_prompt_material_graph and _wave. */
struct ArgandPromptMaterial {
    ArgandPromptMaterialEffect effect;
    ArgandPromptMaterialColor color;
    ArgandPromptMaterialPixels pixels;
    ArgandPromptMaterialLayout layout;
    uint32_t seed;
    int32_t origin_x, origin_y;
    uint32_t period_ms;
    int32_t phase, angle, scale, aspect, wave_amplitude, base_hue;
    int32_t saturation, brightness, grain;
    ArgandRgba palette[ARGAND_PROMPT_MATERIAL_COLORS];
    uint32_t palette_count;
    bool bands;
    int32_t focus_row;
    int32_t row_speed, row_saturation, row_brightness;
    bool stars;
    int32_t star_density;
    ArgandPromptMaterialStarGlyphs star_glyphs;
    uint32_t glyphs[ARGAND_PROMPT_MATERIAL_GLYPHS];
    uint32_t glyph_count;
    uint32_t star_period_ms, star_period_range_ms;
    int32_t star_duty, star_attack, star_floor, star_peak;
    ArgandRgba star_palette[ARGAND_PROMPT_MATERIAL_COLORS];
    uint32_t star_palette_count;
    ArgandRgba foreground, base;
    int32_t hue_step, hue_speed, hue_saturation, hue_brightness;
    int32_t text_scrim;
    ArgandPromptMaterialCursor cursor;
    bool motion;                    /* Animate; false holds every clock at zero. */
    ArgandBorderStyle border;
    uint32_t selection;             /* The lit menu row, 0..5; others light none. */
    int32_t value;                  /* The live value, thousandths of a bar. */
    bool modal;
    ArgandByteView text;
    ArgandByteView captions[ARGAND_PROMPT_MATERIAL_CAPTIONS];
    const ArgandPaint *paint;
    ArgandPromptMaterialFieldHook field;
    ArgandPromptMaterialStarHook star;
    ArgandPromptMaterialHueHook hue;
    ArgandPromptMaterialShadeHook graph, wave;
};

typedef struct ArgandPromptMaterialInfo { const char *name, *description; } ArgandPromptMaterialInfo;

size_t argand_prompt_material_count(void);
ArgandResult argand_prompt_material_info(size_t index, ArgandPromptMaterialInfo *out);
/* The index of a material by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_prompt_material_find(const char *name, size_t *index);
/* The named stock material, complete: change any member before drawing. */
ArgandResult argand_prompt_material_stock(const char *name, ArgandPromptMaterial *out);
bool argand_prompt_material_valid(const ArgandPromptMaterial *material);

/* The stock formulas, whatever the record's hooks: the field's color at a
 * point, a cell's star (lit false for none) and the hue of an index. */
ArgandResult argand_prompt_material_field(const ArgandPromptMaterial *material, ArgandPromptMaterialPoint point, ArgandRgba *out);
ArgandResult argand_prompt_material_star(const ArgandPromptMaterial *material, uint64_t ms, int32_t x, int32_t y,
                                         ArgandPromptMaterialStar *out);
ArgandResult argand_prompt_material_hue(const ArgandPromptMaterial *material, uint64_t ms, int64_t index, ArgandRgba *out);

/* The ArgandCellShade drawing a material's field in its pixel mode with its
 * stars, over the shaded region as the area: context is a const
 * ArgandPromptMaterial, borrowed. Every cell is written opaque. */
ArgandResult argand_prompt_material_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);
/* The layouts' stock cell formulas, as cell shades over their region
 * (context a const ArgandPromptMaterial, borrowed): the braille interference
 * graph, two waves of the material's value as amplitude drawn in 2 x 4
 * dots in the hue of each column pair, and the ribbon's wave, a lower half
 * block a column riding a sine six rows down the region, each in the hue of
 * its column. Cells off the curve are kept. */
ArgandResult argand_prompt_material_graph(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);
ArgandResult argand_prompt_material_wave(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

/* ---- A breathing cursor -------------------------------------------------
 *
 * A caret style (ArgandCaretOptions.style, user a const ArgandCaretBreath or NULL
 * for the stock record) whose tint breathes: under full motion tint_alpha
 * is base + amplitude * sin(360 * t / period_us degrees) of the caret's
 * clock t, and `still` otherwise. The stock record is base 0.25, amplitude
 * 0.15, a 4.32 s period and 0.4 still. The sine is argand_sin. */
typedef struct ArgandCaretBreath { double base, amplitude, still; ArgandTimeUs period_us; } ArgandCaretBreath;
ArgandResult argand_caret_breathe(void *user, ArgandCaretState *caret);

/* ---- The prompt surface -------------------------------------------------
 *
 * A node that draws a material at whatever size it is given: the field and
 * the layout, and, for layouts with one, an input row: a stock prompt
 * (<argand/prompt.h>) over the borrowed editor, placed on its row and
 * focusable. The row's options are the material's: one row of scalars
 * showing the text before the caret (the ribbon centred, each character in
 * the next hue), foreground ink over the text scrim, half blocks folding
 * half their ink by truncated thousandths, the cursor, a selection tint
 * of #43637f at 0.8 above the text, typing effects for each pasted
 * character at intensity 0.65, the key map given and a 16 ms repaint.
 * `row`, when set, may change any of them before the row is mounted or set.
 * Everything else the surface paints itself, so a resize lays it out again;
 * it repaints every 16 ms while the material moves. */
typedef struct ArgandPromptSurfaceOptions {
    ArgandPromptMaterial material;  /* Copied, text included. */
    ArgandEditor *editor;           /* Borrowed; required when the layout has an input row. */
    const ArgandEditorKeyMap *keys;
    ArgandResult (*row)(void *user, ArgandPromptOptions *options);
    void *row_user;
} ArgandPromptSurfaceOptions;

ArgandResult argand_prompt_surface_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                         const ArgandPromptSurfaceOptions *options, ArgandNodeId *out);
ArgandResult argand_prompt_surface_set(ArgandTree *tree, ArgandNodeId node, const ArgandPromptSurfaceOptions *options);
/* The input row's prompt node, for drafting, focus and input effects; a
 * zero id when the layout has none. */
ArgandResult argand_prompt_surface_row(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId *row);

#ifdef __cplusplus
}
#endif
#endif
