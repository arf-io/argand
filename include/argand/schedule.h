#ifndef ARGAND_SCHEDULE_H
#define ARGAND_SCHEDULE_H

#include <argand/event_rules.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t ArgandScheduleId;
typedef struct ArgandScheduleLimits { size_t batches, subscriptions; } ArgandScheduleLimits;
typedef struct ArgandScheduleRun { size_t attempted; ArgandScheduleId failed; } ArgandScheduleRun;
typedef void (*ArgandIntentReceiver)(void *context, ArgandNodeId owner, const ArgandEventIntentView *intent);

/* Set capacities. Reducing either below its current use fails. */
ArgandResult argand_tree_schedule_configure(ArgandTree *tree, ArgandScheduleLimits limits);
/* Queue an owned copy of a nonempty assignment list. Removal of the owner
 * or any target cancels the batch. IDs are scoped to this tree. */
ArgandResult argand_tree_schedule_batch(ArgandTree *tree, ArgandNodeId owner, ArgandTimeUs deadline,
                                        const ArgandPropertyAssignment *assignments, size_t count,
                                        ArgandScheduleId *out);
/* Subscribe to an exact intent kind. The borrowed context must live until
 * cancellation or owner removal. Deliveries borrow payloads for the call. */
ArgandResult argand_tree_schedule_subscribe(ArgandTree *tree, ArgandNodeId owner, uint32_t kind,
                                            ArgandIntentReceiver receive, void *context, ArgandScheduleId *out);
ArgandResult argand_tree_schedule_cancel(ArgandTree *tree, ArgandScheduleId id);
ArgandDeadline argand_tree_schedule_next(const ArgandTree *tree);

/* Attempt at most budget due batches in deadline and registration order.
 * Time is monotonic across admitted runs. A failed batch is consumed and
 * stops the run. The result describes attempted work after admission. */
ArgandResult argand_tree_schedule_run(ArgandTree *tree, ArgandTimeUs now, size_t budget, ArgandScheduleRun *out);
/* Consume at most budget committed intents. Each matching subscription
 * receives each item once in registration order. Receivers run under the
 * tree mutation guard. A budget of zero consumes nothing. */
ArgandResult argand_tree_schedule_deliver(ArgandTree *tree, size_t budget, size_t *delivered);

#ifdef __cplusplus
}
#endif
#endif
