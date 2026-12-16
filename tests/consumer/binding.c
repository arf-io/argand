#include <argand/binding.h>
#include <argand/controls.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "binding line %d: %s\n", __LINE__, #expr); exit(EXIT_FAILURE); \
} } while (0)
#define OK(expr) CHECK((expr) == ARGAND_RESULT_OK)
#define BYTES(s) ((ArgandByteView){(s), sizeof(s) - 1})
#define REF(n, p) ((ArgandPropertyRef){.node = (n), .id = (p)})
#define NUMBER(n) ((ArgandValue){.kind = ARGAND_VALUE_U64, .as.u64 = (n)})
#define TEXT(t) ((ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = (t)})

typedef struct AllocationLog { size_t attempt, refuse, live; } AllocationLog;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(bytes && alignment);
    if (++log->attempt == log->refuse) return NULL;
    void *address = malloc(bytes);
    CHECK(address && (uintptr_t)address % alignment == 0);
    memset(address, 0xa5, bytes);
    ++log->live;
    return address;
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(address && bytes && alignment && log->live);
    --log->live;
    free(address);
}

typedef struct State {
    ArgandTree *tree;
    ArgandNodeId id;
    ArgandBindingGraph *graph;
    double amount;
    unsigned prepares, commits, discards, computes, disposals;
} State;

static ArgandResult measure(const void *state, ArgandMeasureContext *ctx, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)ctx;
    (void)limits;
    *out = (ArgandCellSize){1, 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    (void)state;
    (void)ctx;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *ctx, ArgandCellSize size)
{
    (void)state;
    (void)ctx;
    (void)size;
    return ARGAND_RESULT_OK;
}

static void dispose(void *value)
{
    State *state = value;
    CHECK(argand_tree_invalidate(state->tree, state->id, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_WRONG_PHASE);
    ++state->disposals;
}

static ArgandResult read_amount(const void *value, ArgandValue *out)
{
    const State *state = value;
    *out = (ArgandValue){.kind = ARGAND_VALUE_REAL, .as.real = state->amount};
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_amount(const void *value, ArgandValue number, void **out)
{
    State *state = (State *)value;
    CHECK(argand_tree_remove(state->tree, state->id) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_binding_graph_destroy(state->graph) == ARGAND_RESULT_WRONG_PHASE);
    if (number.as.real < 0 || number.as.real > 100) return ARGAND_RESULT_OUT_OF_RANGE;
    double *copy = malloc(sizeof(*copy));
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    *copy = number.as.real;
    *out = copy;
    ++state->prepares;
    return ARGAND_RESULT_OK;
}

static void finish_amount(void *value, ArgandValue number, void *prepared, bool commit)
{
    State *state = value;
    double *copy = prepared;
    CHECK(*copy == number.as.real);
    if (commit) {
        state->amount = *copy;
        ++state->commits;
    } else ++state->discards;
    free(copy);
}

static ArgandResult add(void *context, const ArgandValue *values, size_t count, ArgandValue *out)
{
    State *state = context;
    CHECK(count == 2 && values[0].kind == ARGAND_VALUE_U64 && values[1].kind == ARGAND_VALUE_U64);
    CHECK(argand_tree_invalidate(state->tree, state->id, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_WRONG_PHASE);
    ++state->computes;
    if (values[1].as.u64 > UINT64_MAX - values[0].as.u64) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = NUMBER(values[0].as.u64 + values[1].as.u64);
    return ARGAND_RESULT_OK;
}

static ArgandResult to_real(void *context, const ArgandValue *values, size_t count, ArgandValue *out)
{
    (void)context;
    CHECK(count == 1 && values[0].kind == ARGAND_VALUE_U64);
    *out = (ArgandValue){.kind = ARGAND_VALUE_REAL, .as.real = (double)values[0].as.u64 / 2};
    return ARGAND_RESULT_OK;
}

static void expect_text(ArgandTree *tree, ArgandNodeId label, ArgandByteView expected)
{
    ArgandValue value;
    OK(argand_tree_property_get(tree, REF(label, ARGAND_PROPERTY_TEXT), &value));
    CHECK(value.kind == ARGAND_VALUE_TEXT && value.as.text.count == expected.count);
    CHECK(!expected.count || !memcmp(value.as.text.data, expected.data, expected.count));
}

static void expect_unsigned(ArgandTree *tree, ArgandPropertyRef property, uint64_t expected)
{
    ArgandValue value = TEXT(BYTES("sentinel"));
    OK(argand_tree_property_get(tree, property, &value));
    CHECK(value.kind == ARGAND_VALUE_U64 && value.as.u64 == expected);
}

static void bindings(void)
{
    AllocationLog log = {0};
    const ArgandAllocator allocator = {.context = &log, .allocate = allocate, .release = release};
    const ArgandMountOptions enabled = {.enabled = true};
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .dispose = dispose};
    ArgandTree *tree;
    OK(argand_tree_create(&allocator, &tree));
    ArgandNodeId root, label, progress, scroll, item, check, choice;
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, enabled,
                               &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_COLUMN}, &root));
    ArgandLabelOptions label_options = {.text = BYTES("old"), .style = {
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .tab_stop = 4, .color.foreground = {255,255,255,255}
    }};
    OK(argand_label_mount(tree, root, enabled, &label_options, &label));
    OK(argand_progress_mount(tree, root, enabled, (ArgandProgressOptions){.value = 2, .maximum = 100}, &progress));
    OK(argand_scrollbar_mount(tree, root, enabled, (ArgandScrollBarOptions){.content = 13, .viewport = 2}, &scroll));
    OK(argand_item_mount(tree, root, enabled, BYTES("item"), NULL, false, &item));
    OK(argand_checkbox_mount(tree, root, enabled, BYTES("check"), NULL, false, &check));
    const ArgandChoiceEntry entries[] = {{.label = BYTES("first"), .disabled = false}, {.label = BYTES("second"), .disabled = true}};
    const ArgandChoiceOptions choices = {.entries = entries, .count = 2, .selected = ARGAND_CHOICE_NONE};
    OK(argand_choice_mount(tree, root, enabled, &choices, &choice));
    State model = {.tree = tree, .amount = 17};
    OK(argand_tree_mount(tree, root, &ops, &model, enabled, &model.id));

    enum { CUSTOM_AMOUNT = 400, READ_ONLY = 401 };
    ArgandPropertyDescriptor properties[] = {
        {.id = CUSTOM_AMOUNT, .kind = ARGAND_VALUE_REAL, .invalidation = ARGAND_INVALIDATE_PAINT, .read = read_amount, .prepare = stage_amount, .finish = finish_amount},
        {.id = READ_ONLY, .kind = ARGAND_VALUE_REAL, .invalidation = ARGAND_INVALIDATE_NONE, .read = read_amount, .prepare = NULL, .finish = NULL}
    };
    size_t count = SIZE_MAX;
    OK(argand_tree_property_count(tree, model.id, &count));
    CHECK(count == 0);
    log.refuse = log.attempt + 1;
    CHECK(argand_tree_define_properties(tree, model.id, properties, 2) == ARGAND_RESULT_ALLOCATION_FAILED);
    OK(argand_tree_property_count(tree, model.id, &count));
    CHECK(count == 0);
    OK(argand_tree_define_properties(tree, model.id, properties, 2));
    properties[0].read = NULL;
    ArgandPropertyInfo info;
    OK(argand_tree_property_at(tree, model.id, 0, &info));
    CHECK(info.id == CUSTOM_AMOUNT && info.kind == ARGAND_VALUE_REAL && info.writable);
    OK(argand_tree_property_at(tree, model.id, 1, &info));
    CHECK(info.id == READ_ONLY && !info.writable);
    CHECK(argand_tree_property_set(tree, REF(model.id, READ_ONLY), (ArgandValue){.kind=ARGAND_VALUE_REAL}) ==
          ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    ArgandValue rejected = NUMBER(19);
    CHECK(argand_tree_property_get(tree, REF(root, ARGAND_PROPERTY_TEXT), &rejected) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(rejected.kind == ARGAND_VALUE_U64 && rejected.as.u64 == 19);

    OK(argand_tree_property_set(tree, REF(item, ARGAND_PROPERTY_SELECTED), (ArgandValue){.kind=ARGAND_VALUE_BOOL,.as.flag=true}));
    OK(argand_tree_property_set(tree, REF(check, ARGAND_PROPERTY_CHECKED), (ArgandValue){.kind=ARGAND_VALUE_BOOL,.as.flag=true}));
    bool flag = false;
    OK(argand_item_get(tree, item, &flag));
    CHECK(flag);
    OK(argand_checkbox_get(tree, check, &flag));
    CHECK(flag);
    expect_unsigned(tree, REF(choice, ARGAND_PROPERTY_SELECTED), UINT64_MAX);
    CHECK(argand_tree_property_set(tree, REF(choice, ARGAND_PROPERTY_SELECTED), NUMBER(1)) == ARGAND_RESULT_INVALID_ARGUMENT);
    expect_unsigned(tree, REF(choice, ARGAND_PROPERTY_SELECTED), UINT64_MAX);
    OK(argand_tree_property_set(tree, REF(choice, ARGAND_PROPERTY_SELECTED), NUMBER(0)));
    OK(argand_choice_set(tree, choice, ARGAND_CHOICE_NONE));
    expect_unsigned(tree, REF(choice, ARGAND_PROPERTY_SELECTED), UINT64_MAX);

    size_t summands[] = {2, 3}, dependent[] = {0};
    ArgandBindingValue values[] = {
        {.kind=ARGAND_VALUE_U64, .source=ARGAND_BINDING_COMPUTED, .from.computed={.dependencies = summands, .count = 2, .evaluate = add, .context = &model}},
        {.kind=ARGAND_VALUE_TEXT, .source=ARGAND_BINDING_INPUT},
        {.kind=ARGAND_VALUE_U64, .source=ARGAND_BINDING_PROPERTY, .from.property=REF(progress, ARGAND_PROPERTY_VALUE)},
        {.kind=ARGAND_VALUE_U64, .source=ARGAND_BINDING_INPUT},
        {.kind=ARGAND_VALUE_REAL, .source=ARGAND_BINDING_COMPUTED, .from.computed={.dependencies = dependent, .count = 1, .evaluate = to_real, .context = NULL}},
    };
    ArgandBindingTarget targets[] = {
        {.property = REF(label, ARGAND_PROPERTY_TEXT), .value = 1}, {.property = REF(model.id, CUSTOM_AMOUNT), .value = 4},
        {.property = REF(progress, ARGAND_PROPERTY_VALUE), .value = 0}, {.property = REF(scroll, ARGAND_PROPERTY_OFFSET), .value = 0}
    };
    ArgandBindingGraph *sentinel = NULL;
    summands[0] = 0;
    CHECK(argand_binding_graph_create(tree, values, 5, targets, 4, &sentinel) == ARGAND_RESULT_INVALID_ARGUMENT && !sentinel);
    summands[0] = 2;
    const ArgandBindingTarget duplicates[] = {targets[0], targets[0]};
    CHECK(argand_binding_graph_create(tree, values, 5, duplicates, 2, &sentinel) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandBindingTarget mismatched = {.property = REF(progress, ARGAND_PROPERTY_VALUE), .value = 1};
    CHECK(argand_binding_graph_create(tree, values, 5, &mismatched, 1, &sentinel) == ARGAND_RESULT_INVALID_ARGUMENT);
    size_t create_failures = 0;
    for (size_t offset = 1; offset < 20; ++offset) {
        const size_t before = log.live;
        log.refuse = log.attempt + offset;
        const ArgandResult result = argand_binding_graph_create(tree, values, 5, targets, 4, &model.graph);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && log.live == before && !model.graph);
        ++create_failures;
    }
    log.refuse = 0;
    CHECK(model.graph && create_failures >= 5);
    summands[0] = SIZE_MAX;
    dependent[0] = SIZE_MAX;
    values[2].kind = ARGAND_VALUE_BOOL;

    label_options.text = BYTES("live");
    OK(argand_label_set(tree, label, &label_options));
    OK(argand_tree_publish(tree, (ArgandCellSize){20, 10}));
    const ArgandFrame *published = argand_tree_frame(tree);
    ArgandValue inputs[] = {TEXT(BYTES("next")), NUMBER(20)};
    CHECK(argand_binding_graph_apply(model.graph, inputs, 2) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(model.prepares == 1 && model.discards == 1 && model.commits == 0 && model.amount == 17);
    CHECK(argand_tree_frame(tree) == published && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    expect_text(tree, label, BYTES("live"));
    expect_unsigned(tree, REF(progress, ARGAND_PROPERTY_VALUE), 2);
    inputs[0] = TEXT(BYTES("\xc0"));
    const unsigned before_computes = model.computes;
    CHECK(argand_binding_graph_apply(model.graph, inputs, 2) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(model.computes == before_computes);

    char incoming[] = "copy";
    inputs[0] = TEXT(BYTES(incoming));
    inputs[1] = NUMBER(4);
    size_t apply_failures = 0;
    for (size_t offset = 1; offset < 20; ++offset) {
        const size_t before = log.live;
        log.refuse = log.attempt + offset;
        const ArgandResult result = argand_binding_graph_apply(model.graph, inputs, 2);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && log.live == before);
        CHECK(model.amount == 17 && model.commits == 0);
        CHECK(argand_tree_frame(tree) == published && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
        expect_text(tree, label, BYTES("live"));
        ++apply_failures;
    }
    log.refuse = 0;
    CHECK(model.amount == 3 && model.commits == 1 && apply_failures >= 2);
    CHECK(argand_tree_frame(tree) == published && argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    incoming[0] = 'X';
    expect_text(tree, label, BYTES("copy"));
    expect_unsigned(tree, REF(progress, ARGAND_PROPERTY_VALUE), 6);
    expect_unsigned(tree, REF(scroll, ARGAND_PROPERTY_OFFSET), 6);
    ArgandProgressOptions options;
    OK(argand_progress_get(tree, progress, &options));
    CHECK(options.value == 6);
    OK(argand_tree_publish(tree, (ArgandCellSize){20, 10}));
    ArgandCellView glyph;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){0, 0}, &glyph));
    CHECK(glyph.glyph.count == 1 && glyph.glyph.data[0] == 'c');
    const ArgandValue color = {.kind=ARGAND_VALUE_RGBA,.as.rgba={40, 120, 240, 255}};
    const ArgandPropertyRef foreground = REF(label, ARGAND_PROPERTY_FOREGROUND);
    OK(argand_tree_property_set(tree, foreground, color));
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
    OK(argand_tree_publish(tree, (ArgandCellSize){20, 10}));
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){0, 0}, &glyph));
    CHECK(glyph.style.foreground.red == 40 && glyph.style.foreground.blue == 240);
    const unsigned before_remove = model.computes;
    const ArgandNodeId retired = model.id;
    OK(argand_tree_remove(tree, retired));
    OK(argand_tree_mount(tree, root, &ops, &model, enabled, &model.id));
    CHECK(model.id.slot == retired.slot && model.id.generation != retired.generation);
    CHECK(argand_binding_graph_apply(model.graph, inputs, 2) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(model.computes == before_remove && model.disposals == 1);
    argand_tree_destroy(tree);
    CHECK(model.disposals == 2);
    CHECK(argand_binding_graph_apply(model.graph, inputs, 2) == ARGAND_RESULT_STALE_REFERENCE);
    OK(argand_binding_graph_destroy(model.graph));
    CHECK(log.live == 0);
    printf("binding transaction, stale lifetimes, and %zu create / %zu apply refusal points passed\n",
           create_failures, apply_failures);
}

static ArgandResult one_more(void *context, const ArgandValue *args, size_t count, ArgandValue *out)
{
    (void)context;
    CHECK(count == 1 && args[0].kind == ARGAND_VALUE_U64);
    *out = NUMBER(args[0].as.u64 + 1);
    return ARGAND_RESULT_OK;
}

static void deep_order(void)
{
    enum { DEPTH = 12000 };
    ArgandTree *tree;
    ArgandNodeId progress;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_progress_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled=true},
                             (ArgandProgressOptions){.maximum = DEPTH + 20}, &progress));
    ArgandBindingValue *spec = calloc(DEPTH, sizeof(*spec));
    size_t *edges = calloc(DEPTH, sizeof(*edges));
    CHECK(spec && edges);
    for (size_t i = 0; i < DEPTH; ++i) {
        edges[i] = (i + 1) % DEPTH;
        spec[i] = (ArgandBindingValue){.kind=ARGAND_VALUE_U64,.source=ARGAND_BINDING_COMPUTED,
            .from.computed={.dependencies = &edges[i], .count = 1, .evaluate = one_more, .context = NULL}};
    }
    ArgandBindingGraph *graph = NULL;
    const ArgandBindingTarget target = {.property = REF(progress, ARGAND_PROPERTY_VALUE), .value = 0};
    CHECK(argand_binding_graph_create(tree, spec, DEPTH, &target, 1, &graph) == ARGAND_RESULT_INVALID_ARGUMENT && !graph);
    spec[DEPTH - 1].source = ARGAND_BINDING_INPUT;
    OK(argand_binding_graph_create(tree, spec, DEPTH, &target, 1, &graph));
    free(spec);
    free(edges);
    const ArgandValue input = NUMBER(20);
    OK(argand_binding_graph_apply(graph, &input, 1));
    expect_unsigned(tree, target.property, DEPTH + 19);
    OK(argand_binding_graph_destroy(graph));
    argand_tree_destroy(tree);
    printf("%d-node cycle rejected and then evaluated in dependency order\n", DEPTH);
}

int main(void)
{
    CHECK(argand_value_validate((ArgandValue){.kind=ARGAND_VALUE_REAL,.as.real=INFINITY}) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_value_validate((ArgandValue){.kind=ARGAND_VALUE_I64,.as.i64=INT64_MIN}));
    OK(argand_value_validate((ArgandValue){.kind=ARGAND_VALUE_RGBA,.as.rgba={1,2,3,4}}));
    bindings();
    deep_order();
    return EXIT_SUCCESS;
}
