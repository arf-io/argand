#include "event_internal.h"
#include "property_internal.h"

ARGAND_DECLARE_ALIGNMENT(ArgandValue);

static bool rule_matches(const ArgandEventContext *context, const ArgandEventRule *rule)
{
    return rule->event == context->event->kind && rule->phase == context->phase;
}

static ArgandResult validate_rule(const ArgandEventContext *context, const ArgandEventRule *rule)
{
    if (rule->event < ARGAND_EVENT_KEY || rule->event > ARGAND_EVENT_SELECT_ALL ||
        rule->phase < ARGAND_EVENT_PREVIEW || rule->phase > ARGAND_EVENT_BUBBLE ||
        (rule->property_count && !rule->properties) || (rule->field_count && !rule->fields))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (rule->property_count > SIZE_MAX / sizeof(ArgandValue) ||
        rule->property_count > SIZE_MAX / sizeof(*rule->properties) ||
        rule->field_count > SIZE_MAX / sizeof(*rule->fields) ||
        !argand_intent_field_count_valid(rule->field_count)) return ARGAND_RESULT_OUT_OF_RANGE;
    uint32_t previous = 0;
    for (size_t i = 0; i < rule->field_count; ++i) {
        const ArgandEventFieldRule *field = &rule->fields[i];
        if (field->id <= previous || !argand_value_kind_valid(field->kind) || !field->derive)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        previous = field->id;
    }
    if (rule_matches(context, rule)) {
        for (size_t i = 0; i < rule->property_count; ++i) {
            ArgandAttachedProperty property;
            const ArgandResult result = argand_property_lookup(context->tree, rule->properties[i], false, &property);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_input(ArgandTree *tree, ArgandPropertyRef ref, ArgandValue *out)
{
    ArgandAttachedProperty property;
    ArgandValue value;
    ArgandResult result = argand_property_lookup(tree, ref, false, &property);
    if (result == ARGAND_RESULT_OK) result = argand_property_read(property, &value);
    if (result == ARGAND_RESULT_OK) result = argand_value_copy(&tree->allocator, value, out);
    return result;
}

static ArgandResult derive_intent(ArgandEventContext *context, const ArgandEventRule *rule, const ArgandValue *inputs)
{
    ArgandIntent *intent = argand_intent_create_fields(context, rule->intent_kind, rule->field_count);
    if (!intent) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < rule->field_count; ++i) {
        const ArgandEventFieldRule *field = &rule->fields[i];
        ArgandValue value = {.kind=ARGAND_VALUE_RGBA + 1};
        ArgandResult result = field->derive(rule->context, context->event, inputs, rule->property_count, &value);
        if (result == ARGAND_RESULT_OK) result = argand_value_require_kind(value, field->kind);
        if (result == ARGAND_RESULT_OK)
            result = argand_intent_append_field(context, intent, (ArgandIntentField){.id = field->id, .value = value});
        if (result != ARGAND_RESULT_OK) {
            argand_intent_release(context->tree, intent);
            return result;
        }
    }
    argand_intent_stage(context, intent);
    return ARGAND_RESULT_OK;
}

static ArgandResult apply_rule(ArgandEventContext *context, const ArgandEventRule *rule, size_t *emissions)
{
    const ArgandAllocator *allocator = &context->tree->allocator;
    const size_t bytes = rule->property_count * sizeof(ArgandValue);
    ArgandValue *inputs = bytes ? argand_allocate(allocator, bytes, ARGAND_ALIGNMENT(ArgandValue)) : NULL;
    if (bytes && !inputs) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t initialized = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    while (initialized < rule->property_count) {
        result = read_input(context->tree, rule->properties[initialized], &inputs[initialized]);
        if (result != ARGAND_RESULT_OK) break;
        ++initialized;
    }
    bool matches = !rule->predicate;
    if (result == ARGAND_RESULT_OK && rule->predicate)
        result = rule->predicate(rule->context, context->event, inputs, rule->property_count, &matches);
    if (result == ARGAND_RESULT_OK && matches) {
        result = derive_intent(context, rule, inputs);
        if (result == ARGAND_RESULT_OK) ++*emissions;
    }
    for (size_t i = 0; i < initialized; ++i) argand_value_release(allocator, &inputs[i]);
    argand_release(allocator, inputs, bytes, ARGAND_ALIGNMENT(ArgandValue));
    return result;
}

ArgandResult argand_event_apply_rules(ArgandEventContext *context, const ArgandEventRule *rules,
                                      size_t count, size_t *emitted)
{
    const ArgandResult ready = argand_event_output_ready(context);
    if (ready != ARGAND_RESULT_OK) return ready;
    if (count && !rules) return context->failure = ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(*rules)) return context->failure = ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        const ArgandResult result = validate_rule(context, &rules[i]);
        if (result != ARGAND_RESULT_OK) return context->failure = result;
    }
    size_t emissions = 0;
    context->evaluating = true;
    for (size_t i = 0; i < count; ++i) {
        if (!rule_matches(context, &rules[i])) continue;
        const ArgandResult result = apply_rule(context, &rules[i], &emissions);
        if (result != ARGAND_RESULT_OK) {
            context->failure = result;
            break;
        }
    }
    context->evaluating = false;
    if (context->failure == ARGAND_RESULT_OK && emitted) *emitted = emissions;
    return context->failure;
}
