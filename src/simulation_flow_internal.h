#ifndef ARGAND_SIMULATION_FLOW_INTERNAL_H
#define ARGAND_SIMULATION_FLOW_INTERNAL_H

#include <argand/simulation.h>

/* A flow's sample in fixed storage, for the library's own use: the solver
 * takes at most ARGAND_FLOW_MAX_STAGES stages. */
typedef struct FlowSampleFixed {
    size_t stage_count;
    ArgandFlowPort ports[ARGAND_FLOW_MAX_STAGES + 1];
    double retained[ARGAND_FLOW_MAX_STAGES];
} FlowSampleFixed;

ArgandResult argand_flow_sample_fixed_(const ArgandFlow *flow, ArgandTimeUs time, FlowSampleFixed *out);
/* The caller's storage of a sample: ports set, retained set when the capacity is nonzero. */
bool argand_flow_sample_storage_valid_(const ArgandFlowSample *out);
/* Copy a sample into the caller's storage; a capacity below its stage count
 * is OUT_OF_RANGE and writes nothing. */
ArgandResult argand_flow_sample_copy_(const FlowSampleFixed *from, ArgandFlowSample *out);

#endif
