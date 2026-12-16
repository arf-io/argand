#ifndef ARGAND_BINDING_H
#define ARGAND_BINDING_H

#include <argand/property.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandBindingSource { ARGAND_BINDING_INPUT, ARGAND_BINDING_PROPERTY, ARGAND_BINDING_COMPUTED } ArgandBindingSource;
typedef ArgandResult (*ArgandBindingCompute)(void *context, const ArgandValue *inputs, size_t count, ArgandValue *out);
typedef struct ArgandBindingValue {
    ArgandValueKind kind;
    ArgandBindingSource source;
    union {
        ArgandPropertyRef property;
        struct {
            const size_t *dependencies;       /* Indices into the declared values. */
            size_t count;
            ArgandBindingCompute evaluate;
            void *context;
        } computed;
    } from;
} ArgandBindingValue;
typedef struct ArgandBindingTarget { ArgandPropertyRef property; size_t value; } ArgandBindingTarget;
typedef struct ArgandBindingGraph ArgandBindingGraph;

/* Copy descriptors and dependency arrays. Borrow compute contexts. Graphs
 * reject cycles and duplicate target properties. Remove/recycle a referenced
 * node or destroy the tree and the graph becomes stale. Caller owns the graph
 * and must destroy it; the tree allocator context must outlive the graph. */
ArgandResult argand_binding_graph_create(ArgandTree *tree, const ArgandBindingValue *values, size_t value_count,
                                         const ArgandBindingTarget *targets, size_t target_count,
                                         ArgandBindingGraph **out);
ArgandResult argand_binding_graph_destroy(ArgandBindingGraph *graph);
/* Supply INPUT values in declaration order. Every property source reads
 * pre-commit state. Compute functions have no state-changing side effects and
 * may return borrowed TEXT valid until its immediate SDK copy after return.
 * All values and property preparations succeed before any commit is called.
 * A stale endpoint fails before any property/compute callback runs. */
ArgandResult argand_binding_graph_apply(ArgandBindingGraph *graph, const ArgandValue *inputs, size_t count);

#ifdef __cplusplus
}
#endif
#endif
