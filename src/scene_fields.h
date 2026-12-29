#ifndef ARGAND_SCENE_FIELDS_H
#define ARGAND_SCENE_FIELDS_H

#include "scene_internal.h"

#include <argand/layout.h>
#include <argand/page_palette.h>
#include <argand/paint_view.h>
#include <argand/plot.h>
#include <argand/widgets.h>

/* Field-table shorthand and the records the stock ops share. */
#define FLD(n, t, fl, lo, hi, ch, fb, help_) {.name = n, .type = t, .flags = fl, .minimum = lo, .maximum = hi, .choices = ch, .fallback = fb, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define OBJ(n, sub, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = 0, .max_items = 0, .property = 0}
/* The stock window transitions, in argand_window_transition_info order
 * (tests/consumer/window_transition.c checks the two agree). */
#define WINDOW_TRANSITIONS \
    "glass-dissolve elastic-pop lamp-genie scroll-up scroll-down rail-left rail-right rail-top rail-bottom " \
    "center-aperture northwest-aperture northeast-aperture southwest-aperture southeast-aperture circular-iris " \
    "shard-burst concertina portal-fold orbital-bloom venetian ribbon-unfurl silk-dissolve center-bloom " \
    "northwest-bloom northeast-bloom southwest-bloom southeast-bloom circle-bloom reel-up reel-down pocket-left " \
    "pocket-right pocket-top pocket-bottom spring-pop ribbon-genie fragment-scatter accordion-fold origami " \
    "vortex-fold ribbon-unspool petal-bloom gravity-well"
/* The same with inks for a document that names none: roles of its palette, "$text" and the like (names_role in scene.c). */
#define OBJ_INK(n, sub, ink_, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = ink_, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = 0, .max_items = 0, .property = 0}
#define PRP_INK(n, ink_, prop, help_) {.name = n, .type = ARGAND_SCENE_COLOR, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = ink_, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = prop}
#define INK(role) "\"$" role "\""
#define LST(n, sub, lo, hi, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = lo, .max_items = hi, .property = 0}
#define TUP(n, sub, fl, lo, hi, help_) {.name = n, .type = ARGAND_SCENE_TUPLE, .flags = fl, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = lo, .max_items = hi, .property = 0}
#define PRP(n, t, prop, help_) {.name = n, .type = t, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = prop}
#define CBK(n, kind_, fl, help_) {.name = n, .type = ARGAND_SCENE_CALLBACK, .flags = fl, .minimum = 0, .maximum = 0, .choices = kind_, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define RES(n, ops, fl, help) {n, ARGAND_SCENE_RESOURCE, fl, 0, 0, ops, NULL, help, NULL, 0, 0, 0, 0}
#define COUNT(t) (sizeof t / sizeof *t)
/* Where a text leads. scene_link_of reads it and says what is wrong with it. */
#define LINK_FIELD FLD("link", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The address the text leads to.")
/* How a text's letters look: four truths. scene_letters_of and scene_letters_in read them. */
#define LETTERS_FIELDS FLD("bold", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Bold letters, where the terminal, the window or the page shows them."), \
                       FLD("italic", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Slanted letters."), \
                       FLD("underline", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A line under the letters."), \
                       FLD("strike", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A line through the letters.")
/* ArgandEasing, in its order. */
#define EASINGS "linear ease-in ease-out ease-in-out smooth smoother sine step-start step-end cubic-in-out bounce-out spring"
enum { B = ARGAND_SCENE_BOUNDED, R = ARGAND_SCENE_REQUIRED };
/* argand_page_palette_get, in its order. */
#define PAGE_PALETTES "velvet tidal copper pearl ember moss dusk frost desert"

extern const ArgandSceneField style_fields[2], insets_fields[4], width_fields[2], pattern_fields[4], ramp_fields[2],
    border_fields[7], extent_fields[3], item_fields[4], marks_fields[13], control_style_fields[5],
    label_style_fields[8], title_fields[7], size_fields[2], panel_fields[7], rect_fields[4], letters_fields[4];

ArgandCellStyle style_of(ArgandSceneArg o);
ArgandBoxInsets insets_of(ArgandSceneArg o);
ArgandWidthPolicy width_of(ArgandSceneArg o);
ArgandResult pattern_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandGlyphPattern *out);
ArgandResult ramp_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandGlyphRamp *out);
ArgandBorderGlyphs border_of(ArgandSceneArg o);
ArgandExtentRange extent_of(ArgandSceneArg o);
ArgandBoxItem box_item_of(ArgandSceneArg o);
ArgandMark mark_of(ArgandSceneArg o);
ArgandControlStyle control_style_of(ArgandSceneArg o);
ArgandLabelStyle label_style_of(ArgandSceneArg o, bool top);
ArgandResult scene_link_of(ArgandSceneContext *c, const char *field, ArgandSceneArg address, ArgandByteView *out);
/* The ARGAND_LETTERS_ bits of an op's own bold, italic, underline and strike, and of an object's. */
uint32_t scene_letters_of(const ArgandSceneArgs *a);
uint32_t scene_letters_in(ArgandSceneArg o);
ArgandResult scene_place(ArgandSceneContext *c, ArgandResult mounted, const ArgandNodeId *node);
ArgandMountOptions mount_of(ArgandSceneContext *c, const ArgandSceneArgs *a, bool interactive);

/* scene_views.c */
ArgandResult scene_register_views(ArgandScene *scene);
/* The palette a name stands for, as a page: a page palette's, or one made of a shipped palette's colors. */
ArgandResult scene_page_palette(ArgandSceneContext *c, const char *field, ArgandSceneArg name, ArgandPagePalette *out);
/* scene_shader.c: the shader of a shade element, whose options already say what is shown where it cannot be drawn. The
 * options are then those of the shader, with that as its fallback. */
extern const ArgandSceneField scene_shader_fields[9];
ArgandResult scene_shader_of(ArgandSceneContext *c, ArgandSceneArg arg, ArgandShadeViewOptions *options);
/* scene_gradient.c */
ArgandResult scene_register_gradients(ArgandScene *scene);
/* scene_picker.c */
ArgandResult scene_register_pickers(ArgandScene *scene);
/* scene_text_path.c: letters that leave their place. What is kept lives as long as the realization. */
extern const ArgandSceneField scene_text_point_fields[2], scene_text_path_fields[6], scene_text_light_fields[10], scene_text_sparks_fields[8],
    scene_text_extra_fields[11];
ArgandPoint scene_text_point_of(ArgandSceneArg o);
ArgandTextPath scene_text_path_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandResult *status);
ArgandTextLight scene_text_light_of(ArgandSceneArg o);
ArgandTextSparks scene_text_sparks_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandResult *status);
const ArgandTextExtra *scene_text_extras_of(ArgandSceneContext *c, ArgandSceneArg list, size_t *count, ArgandResult *status);
/* scene_assets.c */
ArgandResult scene_register_assets(ArgandScene *scene);
/* scene_rows.c */
ArgandResult scene_register_rows(ArgandScene *scene);
/* scene_terminal.c */
ArgandResult scene_register_terminal(ArgandScene *scene);
ArgandResult scene_material_hook(ArgandSceneContext *c, ArgandSceneArg arg, ArgandPaintHook *out);
/* How colors mix between stops, and how a color lies over what is beneath: as written, with zero for what is absent. The method
 * subcell without a space or a gamut has the defaults for new work (color.h). */
extern const ArgandSceneField scene_interpolation_fields[4], scene_composite_fields[8];
ArgandColorInterpolation scene_interpolation_of(ArgandSceneArg o);
ArgandCompositeOptions scene_composite_of(ArgandSceneArg o);
/* The characters that may draw the parts of a cell, by name, and the ARGAND_GLYPH_SET_ bits of such a list. */
#define SCENE_GLYPH_SETS "quadrants sextants octants eighths wedges shapes shades shapes-sextants glow half-blocks braille"
#define SCENE_GLYPH_SET_LIST(help_) {.name = "glyphs", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = SCENE_GLYPH_SETS, \
    .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 11, .property = 0}
uint32_t scene_glyph_sets_of(ArgandSceneArg list);
extern const ArgandSceneField scene_ground_fields[3], scene_sample_paint_fields[5];
/* Editor key bindings: the list field's members, and the map of a list.
 * An absent list selects argand_editor_stock_keys; an empty one is no keys
 * (NULL). A given list is kept for the transaction. */
/* The paint of a paint resource field, or NULL when the field is absent. */
ArgandResult scene_paint_of(ArgandSceneContext *c, ArgandSceneArg arg, const ArgandPaint **out);
extern const ArgandSceneField scene_binding_fields[7];
ArgandResult scene_keys_of(ArgandSceneContext *c, ArgandSceneArg list, const ArgandEditorKeyMap **out);
ArgandPlotGround scene_ground_of(ArgandSceneArg o);
ArgandResult scene_sample_paint_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandPlotPaint *out);

#endif
