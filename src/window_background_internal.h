#ifndef ARGAND_WINDOW_BACKGROUND_INTERNAL_H
#define ARGAND_WINDOW_BACKGROUND_INTERNAL_H

#include <argand/scene.h>
#include <argand/window_background.h>

/* A background built in memory the caller owns (argand_window_background_size_
 * bytes), so a scene element can keep it for one realization. init
 * validates exactly as create does; argand_window_background_destroy leaves
 * such a block alone. */
size_t argand_window_background_size_(void);
ArgandResult argand_window_background_init_(void *memory, const char *name, const ArgandWindowBackgroundOptions *options);
/* The variant a background was made with, for the warp's starfield. */
ArgandWindowBackgroundVariant argand_window_background_variant_(const ArgandWindowBackground *background);

/* The scene's window background fields (scene_views.c): a background's
 * options with its palette, read into kept memory for one realization;
 * `field` names the element field errors point at. */
#define WINDOW_BACKGROUNDS "linear double-axis wave plasma caustics vortex contours aurora woven moire tunnel diamond bilinear checker warp"
extern const ArgandSceneField scene_window_background_fields[15];
ArgandResult scene_window_background(ArgandSceneContext *c, const char *field, ArgandSceneArg name, ArgandSceneArg options, ArgandWindowBackground **out);

#endif
