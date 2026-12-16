#include "event_internal.h"
#include "property_internal.h"

#include <string.h>

struct ArgandIntent {
    ArgandIntent *next;
    ArgandIntentView view;
    ArgandIntentPayloadKind payload_kind;
    size_t allocation_bytes, field_count;
    ArgandIntentField fields[];
};

/* offsetof cannot define an alignment wrapper for a flexible-array type. */
ARGAND_DECLARE_ALIGNMENT(ArgandIntentView);
ARGAND_DECLARE_ALIGNMENT(ArgandIntentField);

static size_t intent_alignment(void)
{
    const size_t view = ARGAND_ALIGNMENT(ArgandIntentView);
    const size_t field = ARGAND_ALIGNMENT(ArgandIntentField);
    return view > field ? view : field;
}

static ArgandIntent *allocate_intent(ArgandEventContext *context, uint32_t kind,
                                     size_t bytes, ArgandIntentPayloadKind payload_kind)
{
    ArgandIntent *intent = argand_allocate(&context->tree->allocator, bytes, intent_alignment());
    if (intent) {
        intent->next = NULL;
        intent->view = (ArgandIntentView){.source=context->source, .kind=kind};
        intent->payload_kind = payload_kind;
        intent->allocation_bytes = bytes;
        intent->field_count = 0;
    }
    return intent;
}

bool argand_intent_field_count_valid(size_t count)
{
    return count <= (SIZE_MAX - sizeof(ArgandIntent)) / sizeof(ArgandIntentField);
}

ArgandIntent *argand_intent_create_fields(ArgandEventContext *context, uint32_t kind, size_t count)
{
    return allocate_intent(context, kind, sizeof(ArgandIntent) + count * sizeof(ArgandIntentField),
                           ARGAND_INTENT_FIELDS);
}

ArgandResult argand_intent_append_field(ArgandEventContext *context, ArgandIntent *intent, ArgandIntentField field)
{
    ArgandValue copy;
    const ArgandResult result = argand_value_copy(&context->tree->allocator, field.value, &copy);
    if (result == ARGAND_RESULT_OK)
        intent->fields[intent->field_count++] = (ArgandIntentField){.id = field.id, .value = copy};
    return result;
}

void argand_intent_release(const ArgandTree *tree, ArgandIntent *intent)
{
    if (!intent) return;
    for (size_t i = 0; i < intent->field_count; ++i)
        argand_value_release(&tree->allocator, &intent->fields[i].value);
    argand_release(&tree->allocator, intent, intent->allocation_bytes, intent_alignment());
}

static void release_intents(const ArgandTree *tree, ArgandIntent *first)
{
    while (first) {
        ArgandIntent *next = first->next;
        argand_intent_release(tree, first);
        first = next;
    }
}

void argand_tree_release_intents(ArgandTree *tree)
{
    release_intents(tree, tree->intent_first);
    tree->intent_first = tree->intent_last = NULL;
}

ArgandResult argand_event_output_ready(const ArgandEventContext *context)
{
    if (!context) return ARGAND_RESULT_INVALID_ARGUMENT;
    return context->evaluating ? ARGAND_RESULT_WRONG_PHASE : context->failure;
}

void argand_intent_stage(ArgandEventContext *context, ArgandIntent *intent)
{
    if (context->last) context->last->next = intent;
    else context->first = intent;
    context->last = intent;
}

ArgandResult argand_event_emit(ArgandEventContext *context, uint32_t kind, ArgandByteView payload)
{
    const ArgandResult ready = argand_event_output_ready(context);
    if (ready != ARGAND_RESULT_OK) return ready;
    if (payload.count && !payload.data) return context->failure = ARGAND_RESULT_INVALID_ARGUMENT;
    if (payload.count > SIZE_MAX - sizeof(ArgandIntent))
        return context->failure = ARGAND_RESULT_OUT_OF_RANGE;
    ArgandIntent *intent = allocate_intent(context, kind, sizeof(ArgandIntent) + payload.count,
                                           ARGAND_INTENT_BYTES);
    if (!intent) return context->failure = ARGAND_RESULT_ALLOCATION_FAILED;
    if (payload.count) {
        char *copy = (char *)(intent + 1);
        memcpy(copy, payload.data, payload.count);
        intent->view.payload = (ArgandByteView){copy, payload.count};
    }
    argand_intent_stage(context, intent);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_event_emit_fields(ArgandEventContext *context, uint32_t kind,
                                      const ArgandIntentField *fields, size_t count)
{
    const ArgandResult ready = argand_event_output_ready(context);
    if (ready != ARGAND_RESULT_OK) return ready;
    if (count && !fields) return context->failure = ARGAND_RESULT_INVALID_ARGUMENT;
    if (!argand_intent_field_count_valid(count)) return context->failure = ARGAND_RESULT_OUT_OF_RANGE;
    uint32_t previous = 0;
    for (size_t i = 0; i < count; ++i) {
        if (fields[i].id <= previous) return context->failure = ARGAND_RESULT_INVALID_ARGUMENT;
        const ArgandResult valid = argand_value_validate(fields[i].value);
        if (valid != ARGAND_RESULT_OK) return context->failure = valid;
        previous = fields[i].id;
    }
    ArgandIntent *intent = argand_intent_create_fields(context, kind, count);
    if (!intent) return context->failure = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < count; ++i) {
        const ArgandResult result = argand_intent_append_field(context, intent, fields[i]);
        if (result != ARGAND_RESULT_OK) {
            argand_intent_release(context->tree, intent);
            return context->failure = result;
        }
    }
    argand_intent_stage(context, intent);
    return ARGAND_RESULT_OK;
}

void argand_component_discard_pending_intents(ArgandEventContext *context)
{
    release_intents(context->tree, context->first);
    context->first = context->last = NULL;
}

void argand_component_commit_pending_intents(ArgandEventContext *context)
{
    if (!context->first) return;
    ArgandTree *tree = context->tree;
    if (tree->intent_last) tree->intent_last->next = context->first;
    else tree->intent_first = context->first;
    tree->intent_last = context->last;
    context->first = context->last = NULL;
}

bool argand_tree_peek_intent(const ArgandTree *tree, ArgandIntentView *out)
{
    if (!tree || !out || !tree->intent_first) return false;
    *out = tree->intent_first->view;
    return true;
}

bool argand_tree_peek_event_intent(const ArgandTree *tree, ArgandEventIntentView *out)
{
    if (!tree || !out || !tree->intent_first) return false;
    const ArgandIntent *head = tree->intent_first;
    *out = (ArgandEventIntentView){.intent = head->view, .payload_kind = head->payload_kind,
        .fields = head->field_count ? head->fields : NULL, .field_count = head->field_count};
    return true;
}

void argand_tree_drop_intent(ArgandTree *tree)
{
    ArgandIntent *intent = tree->intent_first;
    tree->intent_first = intent->next;
    if (!tree->intent_first) tree->intent_last = NULL;
    argand_intent_release(tree, intent);
}

void argand_tree_pop_intent(ArgandTree *tree)
{
    if (tree && !tree->busy && tree->intent_first) argand_tree_drop_intent(tree);
}
