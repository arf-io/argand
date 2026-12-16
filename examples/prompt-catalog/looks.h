#ifndef PROMPT_CATALOG_LOOKS_H
#define PROMPT_CATALOG_LOOKS_H

/* The prompt catalogue's header fill, shared with the scene-json runner. */
#include <argand/prompt.h>

/* The header bar: 0x0b1118 mixed in at 0.9 beneath the label. */
ArgandResult prompt_header_fill(void *user, ArgandPaintContext *paint, ArgandCellSize size);

#endif
