#ifndef ARGAND_TEXT_TRANSITION_INTERNAL_H
#define ARGAND_TEXT_TRANSITION_INTERNAL_H

#include <argand/text_transition.h>

/* A transition built in memory the caller owns (one block, no inner
 * allocations), so a scene element can keep it for one realization with
 * argand_scene_context_keep. measure validates exactly as create does and
 * reports the bytes; build fills the block. argand_text_transition_destroy
 * leaves such a block alone. */
ArgandResult argand_text_transition_measure_(const char *name, ArgandByteView text, const ArgandTextTransitionOptions *options, size_t *bytes);
ArgandResult argand_text_transition_build_(void *memory, size_t bytes, const char *name, uint32_t seed, ArgandByteView text,
                                           const ArgandTextTransitionOptions *options);

#endif
