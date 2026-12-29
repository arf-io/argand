#ifndef ARGAND_SCENE_IMAGE_H
#define ARGAND_SCENE_IMAGE_H

#include <argand/picture.h>
#include <argand/scene.h>

/* The object of an `image` resource (scene_picture.c). The view is the first
 * frame, for textures; it lives as long as the picture. */
typedef struct SceneImage { ArgandImageView view; ArgandPicture *picture; } SceneImage;
ArgandResult scene_register_image(ArgandScene *scene);
ArgandResult scene_register_image_view(ArgandScene *scene);

#endif
