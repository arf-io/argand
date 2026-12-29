#ifndef ARGAND_INTERNAL_WIDGETS_H
#define ARGAND_INTERNAL_WIDGETS_H

#include <argand/widgets.h>

#include "allocator.h"

extern const ArgandComponentOps argand_panel_ops;
/* The title of such a state, or nothing. */
ArgandByteView argand_panel_state_title(const void *panel);
ArgandResult argand_panel_state_create(const ArgandAllocator *allocator, const ArgandPanelOptions *options, void **out);

#endif
