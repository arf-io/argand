#include <argand/event_rules.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"event rules line %d: %s\n",__LINE__,#e); exit(EXIT_FAILURE); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)
#define VIEW(s) ((ArgandByteView){(s), sizeof(s)-1})

enum { PREVIEW = 10, RAW, DIRECT, DERIVED, EMPTY, BUBBLE, FOCUS_LOSS, CHOOSE };
enum { TITLE = 100, COUNT };
typedef enum Mode {
    NORMAL, BAD_FIELD, CALLBACK_FAILURE, STALE_SOURCE, BAD_ORDER, REFUSAL, BAD_NOTIFICATION, BAD_EVENT
} Mode;

typedef struct Allocation {
    size_t calls, fail, live;
} Allocation;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    (void)alignment;
    Allocation *allocation = context;
    if (++allocation->calls == allocation->fail) return NULL;
    void *address = malloc(bytes);
    if (address) ++allocation->live;
    return address;
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    Allocation *allocation = context;
    CHECK(allocation->live != 0);
    --allocation->live;
    free(address);
}

typedef struct Model {
    ArgandTree *tree;
    ArgandNodeId root, child, stale;
    ArgandEventContext *active;
    Allocation allocation;
    Mode mode;
    size_t fail_offset, emitted, reads, predicates, fields, disposed, events;
    char title[5], scratch[5];
} Model;

static bool same_node(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static bool equal_bytes(ArgandByteView a, ArgandByteView b)
{
    return a.count == b.count && (!a.count || !memcmp(a.data,b.data,a.count));
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits,
                            ArgandCellSize *preferred)
{
    (void)state;
    *preferred = (ArgandCellSize){limits.columns.min,limits.rows.min};
    if (!argand_measure_child_count(context)) return ARGAND_RESULT_OK;
    ArgandNodeId child;
    ArgandResult result = argand_measure_child_at(context,0,&child);
    return result == ARGAND_RESULT_OK ? argand_measure_child(context,child,limits,preferred) : result;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    if (!argand_layout_child_count(context)) return ARGAND_RESULT_OK;
    ArgandNodeId child;
    ArgandResult result = argand_layout_child_at(context,0,&child);
    return result == ARGAND_RESULT_OK ? argand_layout_place(context,child,(ArgandCellRect){{0,0},assigned},0,NULL) : result;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult read_title(const void *state, ArgandValue *out)
{
    Model *model = (Model *)state;
    ++model->reads;
    *out = (ArgandValue){.kind=ARGAND_VALUE_TEXT,.as.text={model->title,sizeof(model->title)}};
    return ARGAND_RESULT_OK;
}

static ArgandResult read_count(const void *state, ArgandValue *out)
{
    Model *model = (Model *)state;
    ++model->reads;
    *out = (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=33};
    return ARGAND_RESULT_OK;
}

static ArgandResult allows(void *state, const ArgandEvent *event, const ArgandValue *values, size_t n, bool *out)
{
    Model *model = state;
    ++model->predicates;
    CHECK(n == 2 && values[0].kind == ARGAND_VALUE_TEXT && values[1].kind == ARGAND_VALUE_U64);
    CHECK(values[0].as.text.data != model->title);
    CHECK(equal_bytes(values[0].as.text, VIEW("e\xcc\x81\0x")));
    size_t untouched = 999;
    CHECK(argand_event_apply_rules(model->active,NULL,0,&untouched) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(untouched == 999);
    CHECK(argand_event_emit(model->active,RAW,VIEW("forbidden")) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_event_emit_fields(model->active,DIRECT,NULL,0) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_tree_remove(model->tree,model->child) == ARGAND_RESULT_WRONG_PHASE);
    *out = event->data.key.state == ARGAND_KEY_PRESS && values[1].as.u64 == 33;
    return ARGAND_RESULT_OK;
}

static ArgandResult derived_title(void *state, const ArgandEvent *event, const ArgandValue *values,
                                  size_t n, ArgandValue *out)
{
    (void)event;
    Model *model = state;
    ++model->fields;
    CHECK(n == 2);
    memcpy(model->scratch,values[0].as.text.data,sizeof(model->scratch));
    model->scratch[0] = 'E';
    *out = (ArgandValue){.kind=ARGAND_VALUE_TEXT,.as.text={model->scratch,sizeof(model->scratch)}};
    return ARGAND_RESULT_OK;
}

static ArgandResult derived_number(void *state, const ArgandEvent *event, const ArgandValue *values,
                                   size_t n, ArgandValue *out)
{
    Model *model = state;
    ++model->fields;
    CHECK(n == 2);
    memset(model->scratch,'!',sizeof(model->scratch));
    *out = model->mode == BAD_FIELD ? (ArgandValue){.kind=ARGAND_VALUE_BOOL,.as.flag=true} :
        (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=values[1].as.u64 + event->at};
    return ARGAND_RESULT_OK;
}

static ArgandResult on_parent(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)event;
    (void)reply;
    const Model *model = state;
    if (model->mode != NORMAL && model->mode != CALLBACK_FAILURE) return ARGAND_RESULT_OK;
    const ArgandEventRule rules[] = {
        {.event=ARGAND_EVENT_KEY,.phase=ARGAND_EVENT_PREVIEW,.intent_kind=PREVIEW},
        {.event=ARGAND_EVENT_KEY,.phase=ARGAND_EVENT_BUBBLE,.intent_kind=BUBBLE}
    };
    return argand_event_apply_rules(context,rules,2,NULL);
}

static ArgandResult on_child(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Model *model = state;
    CHECK(model->disposed == 0);
    ++model->events;
    const ArgandEventRule others[] = {
        {.event=ARGAND_EVENT_FOCUS_LOSS,.phase=ARGAND_EVENT_TARGET,.intent_kind=FOCUS_LOSS},
        {.event=ARGAND_EVENT_SELECT_ALL,.phase=ARGAND_EVENT_TARGET,.intent_kind=CHOOSE}
    };
    if (event->kind != ARGAND_EVENT_KEY) {
        if (model->mode == BAD_NOTIFICATION && event->kind == ARGAND_EVENT_FOCUS_LOSS) {
            reply->capture = (ArgandCaptureRequest)(ARGAND_CAPTURE_RELEASE + 1);
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
        }
        return argand_event_apply_rules(context,others,2,NULL);
    }
    if (event->data.key.state == ARGAND_KEY_PRESS) {
        char bytes[] = {0,'r',0};
        OK(argand_event_emit(context,RAW,(ArgandByteView){bytes,sizeof(bytes)}));
        bytes[1] = 'b';
        const ArgandIntentField fields[] = {{.id=2,.value={.kind=ARGAND_VALUE_TEXT,.as.text={bytes,sizeof(bytes)}}}};
        OK(argand_event_emit_fields(context,DIRECT,fields,1));
        bytes[1] = '!';
    }
    model->active = context;
    ArgandPropertyRef properties[] = {{.node=model->root,.id=TITLE},{.node=model->root,.id=COUNT}};
    ArgandPropertyRef stale = {.node=model->stale,.id=TITLE};
    ArgandEventFieldRule fields[] = {{.id=1,.kind=ARGAND_VALUE_TEXT,.derive=derived_title},{.id=8,.kind=ARGAND_VALUE_U64,.derive=derived_number}};
    if (model->mode == BAD_ORDER) fields[1].id = 1;
    const ArgandEventRule rules[] = {
        {.event=ARGAND_EVENT_KEY,.phase=ARGAND_EVENT_TARGET,.properties=properties,.property_count=2,
         .predicate=allows,.intent_kind=DERIVED,.fields=fields,.field_count=2,.context=model},
        {.event=model->mode == BAD_EVENT ? (ArgandEventKind)(ARGAND_EVENT_SELECT_ALL + 1) : ARGAND_EVENT_KEY,
         .phase=ARGAND_EVENT_TARGET,.intent_kind=EMPTY,.properties=&stale,
         .property_count=model->mode == STALE_SOURCE},
        {.event=ARGAND_EVENT_TEXT,.phase=ARGAND_EVENT_TARGET,.intent_kind=EMPTY,.properties=&stale,.property_count=1}
    };
    if (model->mode == REFUSAL) model->allocation.fail = model->allocation.calls + model->fail_offset;
    model->emitted = 999;
    const ArgandResult result = argand_event_apply_rules(context,rules,3,&model->emitted);
    model->allocation.fail = 0;
    model->active = NULL;
    if (result != ARGAND_RESULT_OK) {
        CHECK(model->emitted == 999);
        CHECK(argand_event_emit(context,RAW,VIEW("later")) == result);
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    }
    if (model->mode == CALLBACK_FAILURE) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    return ARGAND_RESULT_OK;
}

static void disposed(void *state)
{
    Model *model = state;
    ++model->disposed;
}

static ArgandEventIntentView expect(ArgandTree *tree, ArgandNodeId source, uint32_t kind,
                                    ArgandIntentPayloadKind type, size_t count)
{
    ArgandEventIntentView event;
    ArgandIntentView legacy;
    CHECK(argand_tree_peek_event_intent(tree,&event) && argand_tree_peek_intent(tree,&legacy));
    CHECK(same_node(event.intent.source,source) && same_node(legacy.source,source));
    CHECK(event.intent.kind == kind && legacy.kind == kind);
    CHECK(event.payload_kind == type && event.field_count == count && !!event.fields == !!count);
    CHECK(equal_bytes(event.intent.payload,legacy.payload));
    if (type == ARGAND_INTENT_FIELDS) CHECK(!legacy.payload.count && !legacy.payload.data);
    return event;
}

static void empty(ArgandTree *tree)
{
    ArgandEventIntentView value = {.intent.kind=999};
    CHECK(!argand_tree_peek_event_intent(tree,&value) && value.intent.kind == 999);
}

static ArgandResult key(ArgandTree *tree, ArgandTimeUs at, ArgandKeyState state, bool reserve)
{
    const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.at=at,.data.key={.key=ARGAND_KEY_ENTER,.modifiers=0,.state=state}};
    const ArgandKeyChord chord = {.key=ARGAND_KEY_ENTER,.modifiers=0};
    const ArgandDispatchPolicy policy = {.reserved=&chord,.reserved_count=reserve};
    ArgandDispatchResult report;
    const ArgandResult result = argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&report);
    if (result == ARGAND_RESULT_OK) CHECK(report.reserved == reserve);
    return result;
}

int main(void)
{
    Model model = {.title={'e',(char)0xcc,(char)0x81,0,'x'}};
    const ArgandAllocator allocator = {.context=&model.allocation,.allocate=allocate,.release=release};
    OK(argand_tree_create(&allocator,&model.tree));
    const ArgandMountOptions options = {.enabled=true,.focusable=true};
    const ArgandComponentOps parent = {.measure=measure,.layout=layout,.paint=paint,.event=on_parent};
    const ArgandComponentOps child = {.measure=measure,.layout=layout,.paint=paint,.event=on_child,.dispose=disposed};
    OK(argand_tree_mount(model.tree,(ArgandNodeId){0},&parent,&model,options,&model.root));
    OK(argand_tree_mount(model.tree,model.root,&child,&model,options,&model.child));
    OK(argand_tree_mount(model.tree,model.root,&parent,&model,options,&model.stale));
    OK(argand_tree_remove(model.tree,model.stale));
    const ArgandPropertyDescriptor properties[] = {
        {.id=TITLE,.kind=ARGAND_VALUE_TEXT,.read=read_title},
        {.id=COUNT,.kind=ARGAND_VALUE_U64,.read=read_count}
    };
    OK(argand_tree_define_properties(model.tree,model.root,properties,2));
    OK(argand_tree_publish(model.tree,(ArgandCellSize){5,3}));
    OK(argand_tree_set_focus(model.tree,model.child));
    empty(model.tree);

    OK(key(model.tree,5,ARGAND_KEY_PRESS,true));
    CHECK(model.reads == 0 && model.predicates == 0 && model.fields == 0);
    empty(model.tree);
    OK(key(model.tree,6,ARGAND_KEY_PRESS,false));
    CHECK(model.emitted == 2 && model.reads == 2 && model.predicates == 1 && model.fields == 2);
    expect(model.tree,model.root,PREVIEW,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    ArgandEventIntentView raw = expect(model.tree,model.child,RAW,ARGAND_INTENT_BYTES,0);
    CHECK(equal_bytes(raw.intent.payload,VIEW("\0r\0")));
    argand_tree_pop_intent(model.tree);
    ArgandEventIntentView direct = expect(model.tree,model.child,DIRECT,ARGAND_INTENT_FIELDS,1);
    CHECK(direct.fields[0].id == 2 && direct.fields[0].value.kind == ARGAND_VALUE_TEXT);
    CHECK(equal_bytes(direct.fields[0].value.as.text,VIEW("\0b\0")));
    argand_tree_pop_intent(model.tree);
    ArgandEventIntentView derived = expect(model.tree,model.child,DERIVED,ARGAND_INTENT_FIELDS,2);
    CHECK(derived.fields[0].id == 1 && derived.fields[0].value.kind == ARGAND_VALUE_TEXT);
    CHECK(equal_bytes(derived.fields[0].value.as.text,VIEW("E\xcc\x81\0x")));
    CHECK(derived.fields[1].id == 8 && derived.fields[1].value.kind == ARGAND_VALUE_U64);
    CHECK(derived.fields[1].value.as.u64 == 39);
    argand_tree_pop_intent(model.tree);
    expect(model.tree,model.child,EMPTY,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    expect(model.tree,model.root,BUBBLE,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    empty(model.tree);

    OK(key(model.tree,7,ARGAND_KEY_RELEASE,false));
    CHECK(model.emitted == 1 && model.reads == 4 && model.predicates == 2 && model.fields == 2);
    expect(model.tree,model.root,PREVIEW,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    expect(model.tree,model.child,EMPTY,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    expect(model.tree,model.root,BUBBLE,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    empty(model.tree);

    /* A key that no component used comes a second time, as the wish to select all, and a rule can answer that. */
    const ArgandEvent all = {.kind=ARGAND_EVENT_KEY,.at=7,.data.key={.key='a',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}};
    ArgandDispatchResult report;
    OK(argand_tree_dispatch(model.tree,&all,(ArgandByteView){0},&(ArgandDispatchPolicy){.clipboard=true},&report));
    ArgandEventIntentView last = {.intent.kind=0};
    uint32_t chosen = 0;
    for (; argand_tree_peek_event_intent(model.tree,&last); argand_tree_pop_intent(model.tree)) chosen += last.intent.kind == CHOOSE;
    CHECK(chosen == 1);

    const ArgandFrame *frame = argand_tree_frame(model.tree);
    model.mode = CALLBACK_FAILURE;
    CHECK(key(model.tree,8,ARGAND_KEY_PRESS,false) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    expect(model.tree,model.root,PREVIEW,ARGAND_INTENT_FIELDS,0);
    const size_t held = model.allocation.live;
    CHECK(argand_tree_pending(model.tree) == ARGAND_INVALIDATE_NONE);
    const size_t predicates = model.predicates, fields = model.fields, reads = model.reads;

    model.mode = STALE_SOURCE;
    CHECK(key(model.tree,9,ARGAND_KEY_PRESS,false) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(model.predicates == predicates && model.fields == fields && model.reads == reads);
    model.mode = BAD_ORDER;
    CHECK(key(model.tree,10,ARGAND_KEY_PRESS,false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(model.predicates == predicates && model.fields == fields && model.reads == reads);
    model.mode = BAD_EVENT;
    CHECK(key(model.tree,10,ARGAND_KEY_PRESS,false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(model.predicates == predicates && model.fields == fields && model.reads == reads);
    model.mode = BAD_FIELD;
    CHECK(key(model.tree,11,ARGAND_KEY_PRESS,false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(model.predicates == predicates+1 && model.fields == fields+2 && model.reads == reads+2);
    CHECK(model.allocation.live == held);

    model.mode = REFUSAL;
    for (size_t i = 1; i <= 5; ++i) {
        model.fail_offset = i;
        CHECK(key(model.tree,11+i,ARGAND_KEY_PRESS,false) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(model.allocation.live == held);
        expect(model.tree,model.root,PREVIEW,ARGAND_INTENT_FIELDS,0);
    }
    CHECK(argand_tree_frame(model.tree) == frame && argand_tree_pending(model.tree) == ARGAND_INVALIDATE_NONE);
    argand_tree_pop_intent(model.tree);
    empty(model.tree);

    model.mode = BAD_NOTIFICATION;
    OK(argand_tree_set_focus(model.tree,(ArgandNodeId){0}));
    CHECK(!argand_tree_focus(model.tree).tree && argand_tree_pending(model.tree) == ARGAND_INVALIDATE_NONE);
    empty(model.tree);
    model.mode = REFUSAL;
    OK(argand_tree_set_focus(model.tree,model.child));
    OK(argand_tree_remove(model.tree,model.child));
    CHECK(model.disposed == 1);
    expect(model.tree,model.child,FOCUS_LOSS,ARGAND_INTENT_FIELDS,0);
    argand_tree_pop_intent(model.tree);
    const size_t events = model.events;
    OK(key(model.tree,17,ARGAND_KEY_PRESS,false));
    CHECK(model.events == events);
    empty(model.tree);
    argand_tree_destroy(model.tree);
    CHECK(model.allocation.live == 0 && model.disposed == 1);
    return EXIT_SUCCESS;
}
