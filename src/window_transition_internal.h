#ifndef ARGAND_WINDOW_TRANSITION_INTERNAL_H
#define ARGAND_WINDOW_TRANSITION_INTERNAL_H

#include <argand/window_transition.h>

/* A transition built in memory the caller owns (one block of
 * argand_window_transition_size_ bytes), so a scene element can keep it for one
 * realization with argand_scene_context_keep. init validates exactly as create
 * does. argand_window_transition_destroy leaves such a block alone. */
size_t argand_window_transition_size_(void);
ArgandResult argand_window_transition_init_(void *memory, const char *name, uint32_t seed, const ArgandWindowTransitionOptions *options);

#endif
