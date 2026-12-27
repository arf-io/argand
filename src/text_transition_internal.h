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

/* The transitions whose letters leave their place (text_transition_path.c)
 * stand behind the formulas in argand_text_transition_info's order. */
typedef struct ArgandTextTransitionPathTune {
    double across, down;            /* What the stock's columns and rows are multiplied by. */
    double wind;                    /* Columns added to where a letter sets out. */
    double variation;
    bool turned, eased, timed, staggered, random;
    int32_t turns;
    ArgandEasing easing;
    ArgandTimeUs duration_us, stagger_us;
} ArgandTextTransitionPathTune;
/* What a run's effect points into. */
typedef struct ArgandTextTransitionPathRoom { ArgandTextLeg legs[2]; ArgandTextWaypoint points[4]; } ArgandTextTransitionPathRoom;
typedef struct ArgandTextTransitionPathStore {
    ArgandTextTransitionPathRoom way, extra_way;
    ArgandTextExtra extra;
} ArgandTextTransitionPathStore;
size_t argand_text_transition_path_count_(void);
void argand_text_transition_path_info_(size_t index, const char **name, const char **description);
void argand_text_transition_path_lay_(size_t index, const ArgandTextTransitionPathTune *tune, ArgandTextTransitionPathStore *store,
                                      ArgandTextEffect *effect);

#endif
