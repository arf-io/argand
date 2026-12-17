#ifndef ARGAND_STAGE_BACKGROUND_INTERNAL_H
#define ARGAND_STAGE_BACKGROUND_INTERNAL_H

#include <argand/stage_background.h>

/* A stage built in memory the caller owns (argand_stage_size_ bytes for that
 * background, its arrays copied after the stage; zero for an invalid one), so
 * a scene element can keep it for one realization. init validates exactly as
 * create does; argand_stage_destroy leaves such a block alone. */
size_t argand_stage_size_(const ArgandStageBackground *background);
ArgandResult argand_stage_init_(void *memory, const ArgandStageBackground *background);

#endif
