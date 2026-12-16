#include <argand/binding.h>
#include "property_internal.h"

#include <string.h>

typedef struct BoundValue {
    ArgandBindingValue spec;
    size_t input;
    ArgandValue value;
} BoundValue;

typedef struct Visit {
    size_t parent, next;
    bool started, finished;
} Visit;

struct ArgandBindingGraph {
    ArgandAllocator allocator;
    ArgandTreeAttachment attachment;
    BoundValue *values;
    ArgandBindingTarget *targets;
    ArgandPropertyWrite *writes;
    size_t *dependencies, *order;
    ArgandValue *arguments;
    size_t value_count, target_count, edge_count, max_arity, input_count;
    bool releasing;
};

ARGAND_DECLARE_ALIGNMENT(ArgandBindingGraph);
ARGAND_DECLARE_ALIGNMENT(BoundValue);
ARGAND_DECLARE_ALIGNMENT(ArgandBindingTarget);
ARGAND_DECLARE_ALIGNMENT(ArgandPropertyWrite);
ARGAND_DECLARE_ALIGNMENT(ArgandValue);
ARGAND_DECLARE_ALIGNMENT(Visit);
typedef size_t ArgandBindingIndex;
ARGAND_DECLARE_ALIGNMENT(ArgandBindingIndex);

static void release_graph(ArgandBindingGraph *graph)
{
    const ArgandAllocator allocator = graph->allocator;
    argand_release(&allocator, graph->values, graph->value_count * sizeof(*graph->values),
                   ARGAND_ALIGNMENT(BoundValue));
    argand_release(&allocator, graph->targets, graph->target_count * sizeof(*graph->targets),
                   ARGAND_ALIGNMENT(ArgandBindingTarget));
    argand_release(&allocator, graph->writes, graph->target_count * sizeof(*graph->writes),
                   ARGAND_ALIGNMENT(ArgandPropertyWrite));
    argand_release(&allocator, graph->dependencies, graph->edge_count * sizeof(*graph->dependencies),
                   ARGAND_ALIGNMENT(ArgandBindingIndex));
    argand_release(&allocator, graph->order, graph->value_count * sizeof(*graph->order),
                   ARGAND_ALIGNMENT(ArgandBindingIndex));
    argand_release(&allocator, graph->arguments, graph->max_arity * sizeof(*graph->arguments),
                   ARGAND_ALIGNMENT(ArgandValue));
    argand_release(&allocator, graph, sizeof(*graph), ARGAND_ALIGNMENT(ArgandBindingGraph));
}

ArgandResult argand_binding_graph_destroy(ArgandBindingGraph *graph)
{
    if (!graph) return ARGAND_RESULT_OK;
    ArgandTree *tree = graph->attachment.tree;
    if (graph->releasing || (tree && tree->busy)) return ARGAND_RESULT_WRONG_PHASE;
    graph->releasing = true;
    if (tree) {
        tree->busy = true;
        ArgandTreeAttachment **link = &tree->attachments;
        while (*link != &graph->attachment) link = &(*link)->next;
        *link = graph->attachment.next;
    }
    release_graph(graph);
    if (tree) tree->busy = false;
    return ARGAND_RESULT_OK;
}

static ArgandResult matching_property(const ArgandTree *tree, ArgandPropertyRef ref, ArgandValueKind kind,
                                   bool write, ArgandAttachedProperty *out)
{
    const ArgandResult result = argand_property_lookup(tree, ref, write, out);
    return result == ARGAND_RESULT_OK && out->info.kind != kind ? ARGAND_RESULT_INVALID_ARGUMENT : result;
}

static ArgandResult validate_graph(const ArgandTree *tree, const ArgandBindingValue *values,
                                   const ArgandBindingTarget *targets, ArgandBindingGraph *shape)
{
    for (size_t i = 0; i < shape->value_count; ++i) {
        const ArgandBindingValue *value = &values[i];
        if (!argand_value_kind_valid(value->kind)) return ARGAND_RESULT_INVALID_ARGUMENT;
        switch (value->source) {
        case ARGAND_BINDING_INPUT:
            ++shape->input_count;
            break;
        case ARGAND_BINDING_PROPERTY: {
            ArgandAttachedProperty property;
            const ArgandResult result = matching_property(tree, value->from.property, value->kind, false, &property);
            if (result != ARGAND_RESULT_OK) return result;
            break;
        }
        case ARGAND_BINDING_COMPUTED: {
            const size_t count = value->from.computed.count;
            const size_t *indices = value->from.computed.dependencies;
            if (!value->from.computed.evaluate || (count && !indices)) return ARGAND_RESULT_INVALID_ARGUMENT;
            if (count > SIZE_MAX / sizeof(*shape->dependencies) - shape->edge_count)
                return ARGAND_RESULT_OUT_OF_RANGE;
            if (count > SIZE_MAX / sizeof(*shape->arguments)) return ARGAND_RESULT_OUT_OF_RANGE;
            shape->edge_count += count;
            if (count > shape->max_arity) shape->max_arity = count;
            for (size_t j = 0; j < count; ++j)
                if (indices[j] >= shape->value_count) return ARGAND_RESULT_OUT_OF_RANGE;
            break;
        }
        default:
            return ARGAND_RESULT_INVALID_ARGUMENT;
        }
    }
    for (size_t i = 0; i < shape->target_count; ++i) {
        const ArgandBindingTarget *target = &targets[i];
        if (target->value >= shape->value_count) return ARGAND_RESULT_OUT_OF_RANGE;
        ArgandAttachedProperty property;
        const ArgandResult result = matching_property(tree, target->property, values[target->value].kind,
                                                      true, &property);
        if (result != ARGAND_RESULT_OK) return result;
        for (size_t j = 0; j < i; ++j)
            if (targets[j].property.id == target->property.id &&
                argand_node_same(targets[j].property.node, target->property.node))
                return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    return ARGAND_RESULT_OK;
}

/* Iterative dependency walk. A started but unfinished dependency is a cycle. */
static ArgandResult order_values(const ArgandBindingGraph *graph, Visit *visits)
{
    memset(visits, 0, graph->value_count * sizeof(*visits));
    size_t written = 0;
    for (size_t root = 0; root < graph->value_count; ++root) {
        if (visits[root].finished) continue;
        visits[root].parent = SIZE_MAX;
        size_t current = root;
        while (current != SIZE_MAX) {
            Visit *visit = &visits[current];
            const ArgandBindingValue *value = &graph->values[current].spec;
            visit->started = true;
            if (value->source == ARGAND_BINDING_COMPUTED && visit->next < value->from.computed.count) {
                const size_t dependency = value->from.computed.dependencies[visit->next++];
                if (visits[dependency].finished) continue;
                if (visits[dependency].started) return ARGAND_RESULT_INVALID_ARGUMENT;
                visits[dependency].parent = current;
                current = dependency;
            } else {
                visit->finished = true;
                graph->order[written++] = current;
                current = visit->parent;
            }
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult provision(ArgandBindingGraph *graph, const ArgandBindingValue *values,
                              const ArgandBindingTarget *targets)
{
    const ArgandAllocator *allocator = &graph->allocator;
    graph->values = argand_allocate(allocator, graph->value_count * sizeof(*graph->values),
                                    ARGAND_ALIGNMENT(BoundValue));
    graph->targets = argand_allocate(allocator, graph->target_count * sizeof(*graph->targets),
                                     ARGAND_ALIGNMENT(ArgandBindingTarget));
    graph->writes = argand_allocate(allocator, graph->target_count * sizeof(*graph->writes),
                                    ARGAND_ALIGNMENT(ArgandPropertyWrite));
    graph->order = argand_allocate(allocator, graph->value_count * sizeof(*graph->order),
                                   ARGAND_ALIGNMENT(ArgandBindingIndex));
    if (graph->edge_count)
        graph->dependencies = argand_allocate(allocator, graph->edge_count * sizeof(*graph->dependencies),
                                              ARGAND_ALIGNMENT(ArgandBindingIndex));
    if (graph->max_arity)
        graph->arguments = argand_allocate(allocator, graph->max_arity * sizeof(*graph->arguments),
                                           ARGAND_ALIGNMENT(ArgandValue));
    if (!graph->values || !graph->targets || !graph->writes || !graph->order ||
        (graph->edge_count && !graph->dependencies) || (graph->max_arity && !graph->arguments))
        return ARGAND_RESULT_ALLOCATION_FAILED;

    size_t edge = 0, input = 0;
    for (size_t i = 0; i < graph->value_count; ++i) {
        graph->values[i] = (BoundValue){.spec = values[i]};
        ArgandBindingValue *value = &graph->values[i].spec;
        if (value->source == ARGAND_BINDING_INPUT) graph->values[i].input = input++;
        if (value->source == ARGAND_BINDING_COMPUTED) {
            const size_t count = value->from.computed.count;
            if (count) {
                memcpy(graph->dependencies + edge, value->from.computed.dependencies,
                       count * sizeof(*graph->dependencies));
                value->from.computed.dependencies = graph->dependencies + edge;
                edge += count;
            } else value->from.computed.dependencies = NULL;
        }
    }
    for (size_t i = 0; i < graph->target_count; ++i)
        graph->targets[i] = targets[i];
    const size_t bytes = graph->value_count * sizeof(Visit);
    Visit *visits = argand_allocate(allocator, bytes, ARGAND_ALIGNMENT(Visit));
    if (!visits) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult result = order_values(graph, visits);
    argand_release(allocator, visits, bytes, ARGAND_ALIGNMENT(Visit));
    return result;
}

ArgandResult argand_binding_graph_create(ArgandTree *tree, const ArgandBindingValue *values, size_t value_count,
                                         const ArgandBindingTarget *targets, size_t target_count,
                                         ArgandBindingGraph **out)
{
    if (!tree || !values || !value_count || !targets || !target_count || !out)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (value_count > SIZE_MAX / sizeof(BoundValue) || value_count > SIZE_MAX / sizeof(Visit) ||
        value_count > SIZE_MAX / sizeof(size_t) || target_count > SIZE_MAX / sizeof(ArgandBindingTarget) ||
        target_count > SIZE_MAX / sizeof(ArgandPropertyWrite))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandBindingGraph shape = {.allocator = tree->allocator, .attachment.tree = tree,
                                .value_count = value_count, .target_count = target_count};
    ArgandResult result = validate_graph(tree, values, targets, &shape);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ArgandBindingGraph *graph = argand_allocate(&shape.allocator, sizeof(*graph), ARGAND_ALIGNMENT(ArgandBindingGraph));
    if (graph) {
        *graph = shape;
        result = provision(graph, values, targets);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    if (result == ARGAND_RESULT_OK) {
        graph->attachment.next = tree->attachments;
        tree->attachments = &graph->attachment;
        *out = graph;
    } else if (graph) release_graph(graph);
    tree->busy = false;
    return result;
}

static ArgandResult preflight(ArgandBindingGraph *graph, const ArgandValue *inputs)
{
    for (size_t i = 0; i < graph->value_count; ++i) {
        BoundValue *step = &graph->values[i];
        const ArgandBindingValue *value = &step->spec;
        ArgandResult result = ARGAND_RESULT_OK;
        if (value->source == ARGAND_BINDING_PROPERTY) {
            ArgandAttachedProperty property;
            result = matching_property(graph->attachment.tree, value->from.property, value->kind, false, &property);
        } else if (value->source == ARGAND_BINDING_INPUT) {
            result = argand_value_require_kind(inputs[step->input], value->kind);
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    for (size_t i = 0; i < graph->target_count; ++i) {
        const ArgandBindingTarget *target = &graph->targets[i];
        const ArgandResult result = matching_property(graph->attachment.tree, target->property,
            graph->values[target->value].spec.kind, true, &graph->writes[i].property);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult evaluate(ArgandBindingGraph *graph, const ArgandValue *inputs, BoundValue *step)
{
    const ArgandBindingValue *spec = &step->spec;
    ArgandValue value = {.kind = ARGAND_VALUE_RGBA + 1};
    ArgandResult result = ARGAND_RESULT_OK;
    switch (spec->source) {
    case ARGAND_BINDING_INPUT:
        value = inputs[step->input];
        break;
    case ARGAND_BINDING_PROPERTY: {
        ArgandAttachedProperty property;
        result = argand_property_lookup(graph->attachment.tree, spec->from.property, false, &property);
        if (result == ARGAND_RESULT_OK) result = argand_property_read(property, &value);
        break;
    }
    case ARGAND_BINDING_COMPUTED:
        for (size_t i = 0; i < spec->from.computed.count; ++i)
            graph->arguments[i] = graph->values[spec->from.computed.dependencies[i]].value;
        result = spec->from.computed.evaluate(spec->from.computed.context,
            spec->from.computed.count ? graph->arguments : NULL, spec->from.computed.count, &value);
        if (result == ARGAND_RESULT_OK) result = argand_value_require_kind(value, spec->kind);
        break;
    }
    return result == ARGAND_RESULT_OK ? argand_value_copy(&graph->allocator, value, &step->value) : result;
}

ArgandResult argand_binding_graph_apply(ArgandBindingGraph *graph, const ArgandValue *inputs, size_t count)
{
    if (!graph || (count && !inputs)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (graph->releasing) return ARGAND_RESULT_WRONG_PHASE;
    ArgandTree *tree = graph->attachment.tree;
    if (!tree) return ARGAND_RESULT_STALE_REFERENCE;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (count != graph->input_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = preflight(graph, inputs);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    for (size_t i = 0; i < graph->value_count && result == ARGAND_RESULT_OK; ++i)
        if (graph->values[i].spec.source == ARGAND_BINDING_INPUT)
            result = evaluate(graph, inputs, &graph->values[i]);
    for (size_t i = 0; i < graph->value_count && result == ARGAND_RESULT_OK; ++i)
        if (graph->values[i].spec.source == ARGAND_BINDING_PROPERTY)
            result = evaluate(graph, inputs, &graph->values[i]);
    for (size_t i = 0; i < graph->value_count && result == ARGAND_RESULT_OK; ++i) {
        BoundValue *step = &graph->values[graph->order[i]];
        if (step->spec.source == ARGAND_BINDING_COMPUTED) result = evaluate(graph, inputs, step);
    }
    if (result == ARGAND_RESULT_OK) {
        for (size_t i = 0; i < graph->target_count; ++i)
            graph->writes[i].value = graph->values[graph->targets[i].value].value;
        result = argand_property_write_batch(tree, graph->writes, graph->target_count);
    }
    for (size_t i = 0; i < graph->value_count; ++i)
        argand_value_release(&graph->allocator, &graph->values[i].value);
    tree->busy = false;
    return result;
}
