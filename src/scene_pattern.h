#ifndef ARGAND_SCENE_PATTERN_H
#define ARGAND_SCENE_PATTERN_H

#include <argand/pattern_material.h>
#include <argand/scene.h>

/* The pattern material's fields as the scene takes them (periodMs,
 * palette, base and every member), shared by the material resource's
 * stockOptions and the backdrop's stage background. Defined in
 * scene_assets.c. scene_pattern_members applies the members present in o
 * over *p; periodMs, palette and base are left to the caller. */
enum { SCENE_PATTERN_FIELDS = 29 };
extern const ArgandSceneField scene_pattern_fields[SCENE_PATTERN_FIELDS];
void scene_pattern_members(ArgandSceneArg o, ArgandPatternMaterial *p);

#endif
