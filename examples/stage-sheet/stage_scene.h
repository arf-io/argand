#ifndef STAGE_SCENE_H
#define STAGE_SCENE_H

/* The scene background of a stage screen: the SDK's stage background
 * (<argand/stage_background.h>) set from the example's s.<field> names,
 * and its 16- or 256-colour reduction (<argand/color_reduction.h>). */
#include <argand/color_reduction.h>
#include <argand/stage_background.h>

typedef struct StageScene {
    ArgandStageBackground background;     /* The stock plasma, then the fields. */
    ArgandStageImpulse impulses[ARGAND_STAGE_IMPULSES];
    /* What the background's palette and lists point at once a field gives
     * them; the stage copies them. */
    ArgandRgba palette[256], star_colors[256];
    uint32_t star_glyphs[256], nova_glyphs[256];
    int32_t quantize;                     /* 0 none, 1 ansi16, 2 xterm256. */
    ArgandStage *stage;
    ArgandBackdropLayer layers[ARGAND_STAGE_LAYERS];
    ArgandColorReduction reduction;
} StageScene;

/* The defaults, then one "name=value" field under its config name (the
 * values, or palette, starPalette, glyphs and novaGlyphs as comma lists,
 * or events as x:y:atMs:strength:kind:id items separated by ';'). */
void stage_scene_defaults(StageScene *scene);
int stage_scene_field(StageScene *scene, const char *name, size_t length, const char *value);
/* Make the stage and its layers; the scene must stay put. */
ArgandResult stage_scene_layers(StageScene *scene);
/* Reduce each frame the tree publishes to the scene's palette, if any. */
ArgandResult stage_scene_quantize(ArgandTree *tree, StageScene *scene);

#endif
