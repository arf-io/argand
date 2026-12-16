#ifndef ARGAND_INTERNAL_COLOR_MAP_H
#define ARGAND_INTERNAL_COLOR_MAP_H

#include <argand/color_map.h>

/* A map in memory of the caller's, aligned for any type, which needs no destroy: the scene keeps one with an element.
 * A refused list of pairs leaves the memory in no particular state. */
size_t argand_color_map_size_(void);
ArgandResult argand_color_map_init_(void *memory, const ArgandColorPair *pairs, size_t count);
/* The pairs of argand_color_map_story, at most ARGAND_PAGE_ROLES of them. */
size_t argand_color_map_story_pairs_(const ArgandPagePalette *from, const ArgandPagePalette *to, ArgandColorPair out[ARGAND_PAGE_ROLES]);

#endif
