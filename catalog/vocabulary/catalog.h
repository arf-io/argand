#ifndef CATALOG_HOST_H
#define CATALOG_HOST_H

/* What a host of the catalog vocabulary needs: the scene options of the
 * catalog clock, registration, one catalog command (the catalog time op advances the
 * scene), and the screen size the catalog resize op set. */
#include <argand/scene.h>

ArgandSceneOptions catalog_scene_options(void);
/* Stock, spatial and graph vocabularies, every stream the build has, then
 * the catalog vocabulary; or the catalog vocabulary alone over a scene that has
 * the rest already. */
ArgandResult catalog_register_all(ArgandScene *scene);
ArgandResult catalog_register_vocabulary(ArgandScene *scene);
/* The catalog's default world, before the first command: a catalog scene's seed. */
ArgandResult catalog_start(ArgandScene *scene, double seed);
ArgandResult catalog_command(ArgandScene *scene, ArgandByteView json);
ArgandResult catalog_scene_size(ArgandScene *scene, ArgandCellSize *out);
ArgandResult catalog_coverage(ArgandScene *scene, ArgandJsonWriter *out);

#endif
