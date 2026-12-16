#ifndef FIELD_LOG_PULSE_H
#define FIELD_LOG_PULSE_H

#include <argand/component.h>

typedef struct Pulse {
    ArgandCellStyle colors;
    unsigned phase;
} Pulse;

extern const ArgandComponentOps pulse_ops;

#endif
