#include <argand/controls.h>
#include <argand/property.h>
#include <argand/schedule.h>
#include <argand/state.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"state update line %d: %s\n",__LINE__,#e); exit(EXIT_FAILURE); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)
#define BYTES(s) ((ArgandByteView){(s),sizeof(s)-1})
#define NUMBER(n) ((ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=(n)})
#define TEXT(p,n) ((ArgandValue){.kind=ARGAND_VALUE_TEXT,.as.text={(p),(n)}})

static ArgandNodeId label(ArgandTree *tree, ArgandNodeId root, ArgandByteView text)
{
    const ArgandLabelOptions options = {.text=text,
        .style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,
                .color={.foreground={255,255,255,255},.background={0,0,0,0}}}};
    ArgandNodeId node;
    OK(argand_label_mount(tree,root,(ArgandMountOptions){.enabled=true},&options,&node));
    return node;
}

static void expect_text(ArgandTree *tree, ArgandPropertyRef property, ArgandByteView expected)
{
    ArgandValue value;
    OK(argand_tree_property_get(tree,property,&value));
    CHECK(value.kind == ARGAND_VALUE_TEXT && value.as.text.count == expected.count);
    CHECK(!expected.count || !memcmp(value.as.text.data,expected.data,expected.count));
}

static void atomic_batch(void)
{
    ArgandTree *tree;
    ArgandNodeId root, progress;
    const ArgandMountOptions enabled = {.enabled=true};
    const ArgandBoxLayout box = {.kind=ARGAND_BOX_LAYOUT_COLUMN};
    OK(argand_tree_create(NULL,&tree));
    OK(argand_box_layout_mount(tree,(ArgandNodeId){0},enabled,&box,&root));
    const ArgandNodeId left = label(tree,root,BYTES("one"));
    const ArgandNodeId right = label(tree,root,BYTES("two\0\xc3\xa9"));
    OK(argand_progress_mount(tree,root,enabled,(ArgandProgressOptions){.maximum=12},&progress));
    OK(argand_tree_publish(tree,(ArgandCellSize){20,6}));
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandPropertyRef first = {.node=left,.id=ARGAND_PROPERTY_TEXT}, second = {.node=right,.id=ARGAND_PROPERTY_TEXT};
    const ArgandPropertyRef counter = {.node=progress,.id=ARGAND_PROPERTY_VALUE};
    ArgandValue a, b;
    OK(argand_tree_property_get(tree,first,&a));
    OK(argand_tree_property_get(tree,second,&b));
    ArgandPropertyAssignment update[] = {{.property=first,.value=b},{.property=second,.value=a},{.property=counter,.value=NUMBER(13)}};
    CHECK(argand_tree_properties_apply(tree,update,3) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    expect_text(tree,first,BYTES("one"));
    expect_text(tree,second,BYTES("two\0\xc3\xa9"));

    update[2] = (ArgandPropertyAssignment){.property=first,.value=a};
    CHECK(argand_tree_properties_apply(tree,update,3) == ARGAND_RESULT_INVALID_ARGUMENT);
    update[2] = (ArgandPropertyAssignment){.property=counter,.value=NUMBER(12)};
    OK(argand_tree_properties_apply(tree,update,3));
    CHECK(argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    expect_text(tree,first,BYTES("two\0\xc3\xa9"));
    expect_text(tree,second,BYTES("one"));
    ArgandValue number;
    OK(argand_tree_property_get(tree,counter,&number));
    CHECK(number.kind == ARGAND_VALUE_U64 && number.as.u64 == 12);
    OK(argand_tree_properties_apply(tree,NULL,0));
    OK(argand_tree_remove(tree,right));
    const ArgandPropertyAssignment stale = {.property=second,.value=NUMBER(1)};
    CHECK(argand_tree_properties_apply(tree,&stale,1) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
}

static uint64_t get_number(ArgandTree *tree, ArgandPropertyRef property)
{
    ArgandValue value;
    OK(argand_tree_property_get(tree,property,&value));
    CHECK(value.kind == ARGAND_VALUE_U64);
    return value.as.u64;
}

static void snapshot_round_trip(void)
{
    const ArgandMountOptions enabled = {.enabled=true};
    const ArgandBoxLayout box = {.kind=ARGAND_BOX_LAYOUT_COLUMN};
    ArgandTree *tree;
    ArgandNodeId root, progress;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_box_layout_mount(tree,(ArgandNodeId){0},enabled,&box,&root));
    ArgandNodeId heading = label(tree,root,BYTES("e\xcc\x81\0\xe4\xb8\xad"));
    OK(argand_progress_mount(tree,root,enabled,(ArgandProgressOptions){.value=9,.maximum=10},&progress));
    const ArgandPropertyRef source[] = {{.node=heading,.id=ARGAND_PROPERTY_TEXT},{.node=heading,.id=ARGAND_PROPERTY_FOREGROUND},
                                        {.node=progress,.id=ARGAND_PROPERTY_VALUE}};
    const ArgandValue green = {.kind=ARGAND_VALUE_RGBA,.as.rgba={4,200,19,255}};
    OK(argand_tree_property_set(tree,source[1],green));
    ArgandStateSnapshot *snapshot;
    OK(argand_tree_state_capture(tree,source,3,NULL,&snapshot));
    argand_tree_destroy(tree);
    const ArgandByteView bytes = argand_state_snapshot_bytes(snapshot);
    CHECK(bytes.count < 256 && bytes.count > 16 && !memcmp(bytes.data,"NTST\1\0\0\0\3\0\0\0\0\0\0\0",16));
    char copy[256];
    memcpy(copy,bytes.data,bytes.count);
    ArgandStateSnapshot *imported = NULL;
    for (size_t n = 0; n < bytes.count; ++n) {
        CHECK(argand_state_snapshot_import(NULL,(ArgandByteView){copy,n},&imported) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(!imported);
    }
    copy[4] = 2;
    CHECK(argand_state_snapshot_import(NULL,(ArgandByteView){copy,bytes.count},&imported) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    copy[4] = 1;
    copy[29] = (char)0xff;
    CHECK(argand_state_snapshot_import(NULL,(ArgandByteView){copy,bytes.count},&imported) == ARGAND_RESULT_INVALID_ARGUMENT);
    memcpy(copy,bytes.data,bytes.count);
    copy[bytes.count] = 0;
    CHECK(argand_state_snapshot_import(NULL,(ArgandByteView){copy,bytes.count+1},&imported) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_state_snapshot_import(NULL,(ArgandByteView){copy,bytes.count},&imported));
    argand_state_snapshot_destroy(snapshot);
    memset(copy,0,sizeof(copy));

    OK(argand_tree_create(NULL,&tree));
    OK(argand_box_layout_mount(tree,(ArgandNodeId){0},enabled,&box,&root));
    heading = label(tree,root,BYTES("before"));
    OK(argand_progress_mount(tree,root,enabled,(ArgandProgressOptions){.value=4,.maximum=5},&progress));
    ArgandPropertyRef target[] = {{.node=heading,.id=ARGAND_PROPERTY_TEXT},{.node=heading,.id=ARGAND_PROPERTY_FOREGROUND},
                                  {.node=progress,.id=ARGAND_PROPERTY_VALUE}};
    OK(argand_tree_publish(tree,(ArgandCellSize){20,6}));
    const ArgandFrame *frame = argand_tree_frame(tree);
    CHECK(argand_tree_state_restore(tree,target,3,imported) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    expect_text(tree,target[0],BYTES("before"));
    CHECK(get_number(tree,target[2]) == 4);
    OK(argand_tree_remove(tree,progress));
    CHECK(argand_tree_state_restore(tree,target,3,imported) == ARGAND_RESULT_STALE_REFERENCE);
    OK(argand_progress_mount(tree,root,enabled,(ArgandProgressOptions){.maximum=10},&progress));
    target[2].node = progress;
    OK(argand_tree_state_restore(tree,target,3,imported));
    expect_text(tree,target[0],BYTES("e\xcc\x81\0\xe4\xb8\xad"));
    CHECK(get_number(tree,target[2]) == 9);
    ArgandValue foreground;
    OK(argand_tree_property_get(tree,target[1],&foreground));
    CHECK(foreground.kind == ARGAND_VALUE_RGBA && foreground.as.rgba.green == 200);
    OK(argand_tree_state_capture(tree,target,3,NULL,&snapshot));
    const ArgandByteView after = argand_state_snapshot_bytes(snapshot), saved = argand_state_snapshot_bytes(imported);
    CHECK(after.count == saved.count && !memcmp(after.data,saved.data,after.count));
    argand_state_snapshot_destroy(snapshot);
    argand_state_snapshot_destroy(imported);
    argand_tree_destroy(tree);
}

enum { MESSAGE = 71 };
typedef struct Recorder {
    ArgandTree *tree;
    ArgandNodeId root, publisher;
    ArgandScheduleId child_sub;
    char observed[8];
    size_t count, disposed;
} Recorder;

static ArgandResult publisher_measure(const void *state, ArgandMeasureContext *ctx, ArgandConstraints limits,
                                      ArgandCellSize *preferred)
{
    (void)state;
    (void)ctx;
    (void)limits;
    *preferred = (ArgandCellSize){1,1};
    return ARGAND_RESULT_OK;
}

static ArgandResult publisher_layout(const void *state, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    (void)state;
    (void)ctx;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult publisher_paint(const void *state, ArgandPaintContext *ctx, ArgandCellSize size)
{
    (void)state;
    (void)ctx;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult publisher_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)state;
    (void)reply;
    if (event->kind != ARGAND_EVENT_KEY) return ARGAND_RESULT_OK;
    const ArgandIntentField field = {.id=4,.value=TEXT("q\0z",3)};
    return argand_event_emit_fields(context,MESSAGE,&field,1);
}

static void publisher_dispose(void *state)
{
    Recorder *record = state;
    CHECK(!argand_tree_schedule_next(record->tree).scheduled);
    ++record->disposed;
}

static void receive(void *context, ArgandNodeId owner, const ArgandEventIntentView *view)
{
    Recorder *record = context;
    if (owner.slot == record->publisher.slot) CHECK(!record->disposed);
    CHECK(view->intent.kind == MESSAGE && view->payload_kind == ARGAND_INTENT_FIELDS && view->field_count == 1);
    CHECK(view->fields[0].value.as.text.count == 3 && !memcmp(view->fields[0].value.as.text.data,"q\0z",3));
    CHECK(record->count < sizeof(record->observed));
    record->observed[record->count++] = owner.slot == record->root.slot ? 'R' : 'C';
    CHECK(argand_tree_schedule_cancel(record->tree,record->child_sub) == ARGAND_RESULT_WRONG_PHASE);
    size_t untouched = 123;
    CHECK(argand_tree_schedule_deliver(record->tree,1,&untouched) == ARGAND_RESULT_WRONG_PHASE && untouched == 123);
    argand_tree_pop_intent(record->tree);
    ArgandEventIntentView peek;
    CHECK(argand_tree_peek_event_intent(record->tree,&peek) && peek.fields == view->fields);
}

static void send_key(ArgandTree *tree, ArgandTimeUs at)
{
    const ArgandEvent key = {.kind=ARGAND_EVENT_KEY,.at=at,.data.key={.key=ARGAND_KEY_ENTER,.modifiers=0,.state=ARGAND_KEY_PRESS}};
    ArgandDispatchResult report;
    OK(argand_tree_dispatch(tree,&key,(ArgandByteView){0},NULL,&report));
}

static void scheduled_work(void)
{
    Recorder record = {0};
    ArgandNodeId progress;
    const ArgandMountOptions enabled = {.enabled=true,.focusable=true};
    const ArgandBoxLayout box = {.kind=ARGAND_BOX_LAYOUT_COLUMN};
    const ArgandComponentOps ops = {.measure=publisher_measure,.layout=publisher_layout,.paint=publisher_paint,
                                    .event=publisher_event,.dispose=publisher_dispose};
    OK(argand_tree_create(NULL,&record.tree));
    ArgandTree *tree = record.tree;
    OK(argand_box_layout_mount(tree,(ArgandNodeId){0},enabled,&box,&record.root));
    OK(argand_tree_mount(tree,record.root,&ops,&record,enabled,&record.publisher));
    OK(argand_progress_mount(tree,record.root,enabled,(ArgandProgressOptions){.maximum=12},&progress));
    ArgandNodeId target_label = label(tree,record.root,BYTES("init"));
    const ArgandPropertyRef counter = {.node=progress,.id=ARGAND_PROPERTY_VALUE};
    const ArgandPropertyRef title = {.node=target_label,.id=ARGAND_PROPERTY_TEXT};
    ArgandScheduleRun run = {.attempted=123};
    CHECK(argand_tree_schedule_run(tree,1,1,&run) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY && run.attempted == 123);
    OK(argand_tree_schedule_configure(tree,(ArgandScheduleLimits){.batches=4,.subscriptions=2}));
    ArgandScheduleId first, second, bad, last, ignored = 777;
    char source[] = "saved";
    const ArgandPropertyAssignment early[] = {{.property=title,.value=TEXT(source,5)},{.property=counter,.value=NUMBER(4)}};
    OK(argand_tree_schedule_batch(tree,record.publisher,UINT64_MAX-2,early,2,&first));
    source[0] = '!';
    ArgandPropertyAssignment change = {.property=counter,.value=NUMBER(5)};
    OK(argand_tree_schedule_batch(tree,record.root,UINT64_MAX-2,&change,1,&second));
    change.value = NUMBER(99);
    OK(argand_tree_schedule_batch(tree,record.root,UINT64_MAX-1,&change,1,&bad));
    change.value = NUMBER(8);
    OK(argand_tree_schedule_batch(tree,record.root,UINT64_MAX,&change,1,&last));
    CHECK(first < second && second < bad && bad < last);
    CHECK(argand_tree_schedule_next(tree).at == UINT64_MAX-2);
    CHECK(argand_tree_schedule_batch(tree,record.root,1,&change,1,&ignored) == ARGAND_RESULT_OUT_OF_RANGE && ignored == 777);
    CHECK(argand_tree_schedule_configure(tree,(ArgandScheduleLimits){.batches=3,.subscriptions=2}) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_tree_schedule_run(tree,UINT64_MAX-3,9,&run));
    CHECK(run.attempted == 0 && !run.failed && get_number(tree,counter) == 0);
    OK(argand_tree_schedule_run(tree,UINT64_MAX-2,1,&run));
    CHECK(run.attempted == 1 && !run.failed && get_number(tree,counter) == 4);
    expect_text(tree,title,BYTES("saved"));
    OK(argand_tree_schedule_run(tree,UINT64_MAX-2,1,&run));
    CHECK(run.attempted == 1 && get_number(tree,counter) == 5);
    CHECK(argand_tree_schedule_run(tree,UINT64_MAX,2,&run) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(run.attempted == 1 && run.failed == bad && get_number(tree,counter) == 5);
    CHECK(argand_tree_schedule_cancel(tree,bad) == ARGAND_RESULT_STALE_REFERENCE);
    OK(argand_tree_schedule_run(tree,UINT64_MAX,1,&run));
    CHECK(run.attempted == 1 && !run.failed && get_number(tree,counter) == 8);
    CHECK(argand_tree_schedule_run(tree,0,1,&run) == ARGAND_RESULT_OUT_OF_RANGE && run.attempted == 1);

    ArgandScheduleId root_sub, cancel_batch, cross;
    OK(argand_tree_schedule_subscribe(tree,record.publisher,MESSAGE,receive,&record,&record.child_sub));
    OK(argand_tree_schedule_subscribe(tree,record.root,MESSAGE,receive,&record,&root_sub));
    CHECK(argand_tree_schedule_subscribe(tree,record.root,MESSAGE,receive,&record,&ignored) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_tree_schedule_batch(tree,record.publisher,UINT64_MAX,&change,1,&cancel_batch));
    OK(argand_tree_schedule_cancel(tree,cancel_batch));
    CHECK(argand_tree_schedule_cancel(tree,cancel_batch) == ARGAND_RESULT_STALE_REFERENCE);
    const ArgandPropertyAssignment cross_update = {.property=title,.value=TEXT("else",4)};
    OK(argand_tree_schedule_batch(tree,record.root,UINT64_MAX,&cross_update,1,&cross));
    OK(argand_tree_remove(tree,target_label));
    CHECK(argand_tree_schedule_cancel(tree,cross) == ARGAND_RESULT_STALE_REFERENCE);
    OK(argand_tree_schedule_batch(tree,record.publisher,UINT64_MAX,&change,1,&cancel_batch));
    OK(argand_tree_publish(tree,(ArgandCellSize){20,6}));
    OK(argand_tree_set_focus(tree,record.publisher));
    send_key(tree,0);
    send_key(tree,1);
    size_t delivered = 123;
    OK(argand_tree_schedule_deliver(tree,0,&delivered));
    CHECK(delivered == 0 && record.count == 0);
    OK(argand_tree_schedule_deliver(tree,1,&delivered));
    CHECK(delivered == 1 && record.count == 2 && !memcmp(record.observed,"CR",2));
    OK(argand_tree_remove(tree,record.publisher));
    CHECK(record.disposed == 1 && !argand_tree_schedule_next(tree).scheduled);
    CHECK(argand_tree_schedule_cancel(tree,cancel_batch) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(argand_tree_schedule_cancel(tree,record.child_sub) == ARGAND_RESULT_STALE_REFERENCE);
    OK(argand_tree_schedule_deliver(tree,5,&delivered));
    CHECK(delivered == 1 && record.count == 3 && !memcmp(record.observed,"CRR",3));
    OK(argand_tree_schedule_deliver(tree,5,&delivered));
    CHECK(delivered == 0 && record.count == 3);
    OK(argand_tree_schedule_cancel(tree,root_sub));
    argand_tree_destroy(tree);
}

int main(void)
{
    atomic_batch();
    snapshot_round_trip();
    scheduled_work();
    return EXIT_SUCCESS;
}
