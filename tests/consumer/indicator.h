#ifndef ARGAND_CONSUMER_INDICATOR_H
#define ARGAND_CONSUMER_INDICATOR_H

#include <argand/component.h>

typedef struct IndicatorStats {
    bool defer_paint;
    unsigned disposed, updates, focus_gains, focus_losses;
} IndicatorStats;

ArgandResult indicator_mount(ArgandTree *tree, ArgandNodeId parent, IndicatorStats *stats, ArgandNodeId *out);

#endif
