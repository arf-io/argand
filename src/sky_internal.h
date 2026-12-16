#ifndef ARGAND_SKY_INTERNAL_H
#define ARGAND_SKY_INTERNAL_H

#include <argand/sky.h>

/* A sky built in memory the caller owns (argand_sky_size_ bytes), so a scene
 * element can keep it for one realization. init validates exactly as create
 * does; argand_sky_destroy leaves such a block alone. */
size_t argand_sky_size_(void);
ArgandResult argand_sky_init_(void *memory, const char *name, const ArgandSkyOptions *options);

#endif
