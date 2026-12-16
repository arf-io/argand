#ifndef ARGAND_EVENT_RULES_H
#define ARGAND_EVENT_RULES_H

#include <argand/property.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandIntentPayloadKind { ARGAND_INTENT_BYTES, ARGAND_INTENT_FIELDS } ArgandIntentPayloadKind;
typedef struct ArgandIntentField { uint32_t id; ArgandValue value; } ArgandIntentField;
typedef struct ArgandEventIntentView {
    ArgandIntentView intent;
    ArgandIntentPayloadKind payload_kind;
    const ArgandIntentField *fields;
    size_t field_count;
} ArgandEventIntentView;

/* Stage one typed intent for this callback. Field IDs must be strictly
 * increasing and nonzero. The SDK copies fields and their counted text. */
ArgandResult argand_event_emit_fields(ArgandEventContext *context, uint32_t kind,
                                      const ArgandIntentField *fields, size_t count);
/* Inspect either payload kind at the head of the same FIFO used by
 * argand_tree_peek_intent and argand_tree_pop_intent. Borrows end at pop or destroy. */
bool argand_tree_peek_event_intent(const ArgandTree *tree, ArgandEventIntentView *out);

typedef ArgandResult (*ArgandEventPredicate)(void *context, const ArgandEvent *event,
                                             const ArgandValue *properties, size_t count, bool *out);
typedef ArgandResult (*ArgandEventDerive)(void *context, const ArgandEvent *event,
                                          const ArgandValue *properties, size_t count, ArgandValue *out);
typedef struct ArgandEventFieldRule {
    uint32_t id;
    ArgandValueKind kind;
    ArgandEventDerive derive;
} ArgandEventFieldRule;
typedef struct ArgandEventRule {
    ArgandEventKind event;
    ArgandEventPhase phase;
    const ArgandPropertyRef *properties;
    size_t property_count;
    ArgandEventPredicate predicate; /* NULL matches unconditionally. */
    uint32_t intent_kind;
    const ArgandEventFieldRule *fields; /* Increasing, nonzero field IDs. */
    size_t field_count;
    void *context;
} ArgandEventRule;

/* Run in an event callback. Exact event/phase matches read and copy their
 * properties in declaration order. A true predicate stages one typed intent
 * per matching rule, in rule order. emitted is optional and written only on
 * success. A failure discards all of the enclosing callback's staged output.
 * Predicate and derive callbacks preserve state, may not emit or apply rules,
 * and can borrow derived text through the SDK's immediate copy. */
ArgandResult argand_event_apply_rules(ArgandEventContext *context, const ArgandEventRule *rules,
                                      size_t count, size_t *emitted);

#ifdef __cplusplus
}
#endif
#endif
