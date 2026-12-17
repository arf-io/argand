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
#define LST(n, sub, lo, hi, help_) {.name = n, .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = lo, .max_items = hi, .property = 0}
#define TUP(n, sub, fl, lo, hi, help_) {.name = n, .type = ARGAND_SCENE_TUPLE, .flags = fl, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = sub, .field_count = sizeof sub / sizeof *sub, .min_items = lo, .max_items = hi, .property = 0}
#define PRP(n, t, prop, help_) {.name = n, .type = t, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = prop}
#define CBK(n, kind_, fl, help_) {.name = n, .type = ARGAND_SCENE_CALLBACK, .flags = fl, .minimum = 0, .maximum = 0, .choices = kind_, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}
#define RES(n, ops, fl, help) {n, ARGAND_SCENE_RESOURCE, fl, 0, 0, ops, NULL, help, NULL, 0, 0, 0, 0}
#define COUNT(t) (sizeof t / sizeof *t)
enum { B = ARGAND_SCENE_BOUNDED, R = ARGAND_SCENE_REQUIRED };
/* argand_page_palette_get, in its order. */
#define PAGE_PALETTES "velvet tidal copper pearl ember moss dusk frost desert"

extern const ArgandSceneField style_fields[2], insets_fields[4], width_fields[2], pattern_fields[4], ramp_fields[2],
    border_fields[7], extent_fields[3], item_fields[4], marks_fields[13], control_style_fields[5],
    label_style_fields[8], title_fields[2], size_fields[2], panel_fields[7], rect_fields[4];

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
ArgandResult place(ArgandSceneContext *c, ArgandResult mounted, const ArgandNodeId *node);
ArgandMountOptions mount_of(ArgandSceneContext *c, const ArgandSceneArgs *a, bool interactive);

/* scene_views.c */
ArgandResult scene_register_views(ArgandScene *scene);
/* The palette a name stands for, as a page: a page palette's, or one made of a shipped palette's colors. */
ArgandResult scene_page_palette(ArgandSceneContext *c, const char *field, ArgandSceneArg name, ArgandPagePalette *out);
/* scene_shader.c: the shader of a shade element, whose options already say what is shown where it cannot be drawn. The
 * options are then those of the shader, with that as its fallback. */
extern const ArgandSceneField scene_shader_fields[6];
ArgandResult scene_shader_of(ArgandSceneContext *c, ArgandSceneArg arg, ArgandShadeViewOptions *options);
/* scene_picker.c */
ArgandResult scene_register_pickers(ArgandScene *scene);
/* scene_assets.c */
ArgandResult scene_register_assets(ArgandScene *scene);
ArgandResult scene_material_hook(ArgandSceneContext *c, ArgandSceneArg arg, ArgandPaintHook *out);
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
