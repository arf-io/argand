#include <argand/schedule.h>

#include "property_internal.h"

typedef struct ScheduledBatch {
    struct ScheduledBatch *next;
    ArgandNodeId owner;
    ArgandScheduleId id;
    ArgandTimeUs deadline;
    size_t count;
    ArgandPropertyAssignment assignments[];
} ScheduledBatch;

typedef struct Subscription {
    struct Subscription *next;
    ArgandNodeId owner;
    ArgandScheduleId id;
    uint32_t kind;
    ArgandIntentReceiver receive;
    void *context;
} Subscription;

struct ArgandSchedule {
    ArgandScheduleLimits limits, used;
    ArgandScheduleId latest;
    ArgandTimeUs now;
    ScheduledBatch *batches;
    Subscription *subscriptions;
};

ARGAND_DECLARE_ALIGNMENT(ArgandSchedule);
ARGAND_DECLARE_ALIGNMENT(Subscription);
ARGAND_DECLARE_ALIGNMENT(ArgandPropertyAssignment);

static ArgandResult schedule_ready(const ArgandTree *tree)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    return tree->schedule ? ARGAND_RESULT_OK : ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

ArgandResult argand_tree_schedule_configure(ArgandTree *tree, ArgandScheduleLimits limits)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandSchedule *schedule = tree->schedule;
    if (!schedule) {
        tree->busy = true;
        schedule = argand_allocate(&tree->allocator, sizeof(*schedule), ARGAND_ALIGNMENT(ArgandSchedule));
        tree->busy = false;
        if (!schedule) return ARGAND_RESULT_ALLOCATION_FAILED;
        *schedule = (ArgandSchedule){0};
        tree->schedule = schedule;
    }
    if (limits.batches < schedule->used.batches || limits.subscriptions < schedule->used.subscriptions)
        return ARGAND_RESULT_OUT_OF_RANGE;
    schedule->limits = limits;
    return ARGAND_RESULT_OK;
}

static size_t batch_bytes(size_t count)
{
    return sizeof(ScheduledBatch) + count * sizeof(ArgandPropertyAssignment);
}

static void release_batch(const ArgandTree *tree, ScheduledBatch *batch, size_t copied)
{
    for (size_t i = 0; i < copied; ++i) argand_value_release(&tree->allocator, &batch->assignments[i].value);
    argand_release(&tree->allocator, batch, batch_bytes(batch->count), ARGAND_ALIGNMENT(ArgandPropertyAssignment));
}

static void drop_batch(ArgandTree *tree, ScheduledBatch **link)
{
    ScheduledBatch *batch = *link;
    *link = batch->next;
    --tree->schedule->used.batches;
    release_batch(tree, batch, batch->count);
}

static void drop_subscription(ArgandTree *tree, Subscription **link)
{
    Subscription *sub = *link;
    *link = sub->next;
    --tree->schedule->used.subscriptions;
    argand_release(&tree->allocator, sub, sizeof(*sub), ARGAND_ALIGNMENT(Subscription));
}

ArgandResult argand_tree_schedule_batch(ArgandTree *tree, ArgandNodeId owner, ArgandTimeUs deadline,
                                        const ArgandPropertyAssignment *assignments, size_t count,
                                        ArgandScheduleId *out)
{
    ArgandResult result = schedule_ready(tree);
    if (result != ARGAND_RESULT_OK) return result;
    if (!out || !count || !assignments) return ARGAND_RESULT_INVALID_ARGUMENT;
    result = argand_node_validate(tree, owner);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandSchedule *schedule = tree->schedule;
    if (schedule->used.batches == schedule->limits.batches || schedule->latest == UINT64_MAX ||
        count > (SIZE_MAX - sizeof(ScheduledBatch)) / sizeof(*assignments)) return ARGAND_RESULT_OUT_OF_RANGE;
    result = argand_property_check_assignments(tree, assignments, count, NULL);
    if (result != ARGAND_RESULT_OK) return result;

    tree->busy = true;
    ScheduledBatch *batch = argand_allocate(&tree->allocator, batch_bytes(count), ARGAND_ALIGNMENT(ArgandPropertyAssignment));
    if (!batch) result = ARGAND_RESULT_ALLOCATION_FAILED;
    else {
        batch->count = count;
        batch->owner = owner;
        batch->deadline = deadline;
        size_t copied = 0;
        for (; copied < count; ++copied) {
            ArgandPropertyAssignment *entry = &batch->assignments[copied];
            entry->property = assignments[copied].property;
            result = argand_value_copy(&tree->allocator, assignments[copied].value, &entry->value);
            if (result != ARGAND_RESULT_OK) break;
        }
        if (result == ARGAND_RESULT_OK) {
            ScheduledBatch **link = &schedule->batches;
            while (*link && (*link)->deadline <= deadline) link = &(*link)->next;
            batch->id = ++schedule->latest;
            batch->next = *link;
            *link = batch;
            ++schedule->used.batches;
            *out = batch->id;
        } else release_batch(tree, batch, copied);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_tree_schedule_subscribe(ArgandTree *tree, ArgandNodeId owner, uint32_t kind,
                                            ArgandIntentReceiver receive, void *context, ArgandScheduleId *out)
{
    ArgandResult result = schedule_ready(tree);
    if (result != ARGAND_RESULT_OK) return result;
    if (!receive || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    result = argand_node_validate(tree, owner);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandSchedule *schedule = tree->schedule;
    if (schedule->used.subscriptions == schedule->limits.subscriptions || schedule->latest == UINT64_MAX)
        return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    Subscription *sub = argand_allocate(&tree->allocator, sizeof(*sub), ARGAND_ALIGNMENT(Subscription));
    if (sub) {
        Subscription **link = &schedule->subscriptions;
        while (*link) link = &(*link)->next;
        *sub = (Subscription){.owner=owner,.id=++schedule->latest,.kind=kind,.receive=receive,.context=context};
        *link = sub;
        ++schedule->used.subscriptions;
        *out = sub->id;
    }
    tree->busy = false;
    return sub ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

ArgandResult argand_tree_schedule_cancel(ArgandTree *tree, ArgandScheduleId id)
{
    const ArgandResult ready = schedule_ready(tree);
    if (ready != ARGAND_RESULT_OK) return ready;
    if (!id) return ARGAND_RESULT_INVALID_ARGUMENT;
    ScheduledBatch **batch = &tree->schedule->batches;
    while (*batch && (*batch)->id != id) batch = &(*batch)->next;
    Subscription **sub = &tree->schedule->subscriptions;
    if (!*batch) while (*sub && (*sub)->id != id) sub = &(*sub)->next;
    if (!*batch && !*sub) return ARGAND_RESULT_STALE_REFERENCE;
    tree->busy = true;
    if (*batch) drop_batch(tree, batch);
    else drop_subscription(tree, sub);
    tree->busy = false;
    return ARGAND_RESULT_OK;
}

ArgandDeadline argand_tree_schedule_next(const ArgandTree *tree)
{
    const ScheduledBatch *head = tree && tree->schedule ? tree->schedule->batches : NULL;
    return head ? (ArgandDeadline){.scheduled=true,.at=head->deadline} : (ArgandDeadline){0};
}

ArgandResult argand_tree_schedule_run(ArgandTree *tree, ArgandTimeUs now, size_t budget, ArgandScheduleRun *out)
{
    ArgandResult result = schedule_ready(tree);
    if (result != ARGAND_RESULT_OK) return result;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSchedule *schedule = tree->schedule;
    if (now < schedule->now) return ARGAND_RESULT_OUT_OF_RANGE;
    schedule->now = now;
    ArgandScheduleRun report = {0};
    tree->busy = true;
    while (report.attempted < budget && schedule->batches && schedule->batches->deadline <= now) {
        ScheduledBatch *batch = schedule->batches;
        result = argand_property_apply_batch(tree, batch->assignments, batch->count);
        ++report.attempted;
        if (result != ARGAND_RESULT_OK) report.failed = batch->id;
        drop_batch(tree, &schedule->batches);
        if (result != ARGAND_RESULT_OK) break;
    }
    tree->busy = false;
    *out = report;
    return result;
}

ArgandResult argand_tree_schedule_deliver(ArgandTree *tree, size_t budget, size_t *delivered)
{
    const ArgandResult result = schedule_ready(tree);
    if (result != ARGAND_RESULT_OK) return result;
    if (!delivered) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t count = 0;
    ArgandEventIntentView intent;
    tree->busy = true;
    while (count < budget && argand_tree_peek_event_intent(tree, &intent)) {
        for (const Subscription *sub = tree->schedule->subscriptions; sub; sub = sub->next)
            if (sub->kind == intent.intent.kind) sub->receive(sub->context, sub->owner, &intent);
        argand_tree_drop_intent(tree);
        ++count;
    }
    tree->busy = false;
    *delivered = count;
    return ARGAND_RESULT_OK;
}

static bool batch_live(const ArgandTree *tree, const ScheduledBatch *batch)
{
    if (!argand_node_live(tree, batch->owner)) return false;
    for (size_t i = 0; i < batch->count; ++i)
        if (!argand_node_live(tree, batch->assignments[i].property.node)) return false;
    return true;
}

void argand_tree_prune_schedule(ArgandTree *tree)
{
    if (!tree->schedule) return;
    ScheduledBatch **batch = &tree->schedule->batches;
    while (*batch) {
        if (batch_live(tree, *batch)) batch = &(*batch)->next;
        else drop_batch(tree, batch);
    }
    Subscription **sub = &tree->schedule->subscriptions;
    while (*sub) {
        if (argand_node_live(tree, (*sub)->owner)) sub = &(*sub)->next;
        else drop_subscription(tree, sub);
    }
}

void argand_tree_release_schedule(ArgandTree *tree)
{
    ArgandSchedule *schedule = tree->schedule;
    if (!schedule) return;
    while (schedule->batches) drop_batch(tree, &schedule->batches);
    while (schedule->subscriptions) drop_subscription(tree, &schedule->subscriptions);
    tree->schedule = NULL;
    argand_release(&tree->allocator, schedule, sizeof(*schedule), ARGAND_ALIGNMENT(ArgandSchedule));
}
