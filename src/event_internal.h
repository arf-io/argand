#ifndef ARGAND_INTERNAL_EVENT_H
#define ARGAND_INTERNAL_EVENT_H

#include <argand/event_rules.h>
#include "component_internal.h"

struct ArgandEventContext {
    ArgandTree *tree;
    ArgandNodeId source;
    const ArgandEvent *event;
    ArgandEventPhase phase;
    ArgandLocalPosition local;
    bool has_position, evaluating;
    ArgandResult failure;
    ArgandIntent *first, *last;
    char *copy;             /* What this callback copied, until it succeeds. */
    size_t copy_bytes;
    bool presses;           /* And the key it pressed, likewise. */
    ArgandKeyInput press;
};

ArgandResult argand_event_output_ready(const ArgandEventContext *context);
/* Pass NULL for both input and reserved to validate before reading a key. */
ArgandResult argand_key_policy_check(const ArgandDispatchPolicy *policy, const ArgandKeyInput *input, bool *reserved);
bool argand_intent_field_count_valid(size_t count);
ArgandIntent *argand_intent_create_fields(ArgandEventContext *context, uint32_t kind, size_t count);
ArgandResult argand_intent_append_field(ArgandEventContext *context, ArgandIntent *intent, ArgandIntentField field);
void argand_intent_stage(ArgandEventContext *context, ArgandIntent *intent);
void argand_intent_release(const ArgandTree *tree, ArgandIntent *intent);
void argand_component_commit_pending_intents(ArgandEventContext *context);

#endif
