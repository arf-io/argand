#include <argand/abi.h>
#include <argand/animation.h>
#include <argand/layout.h>
#include <argand/text.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "ABI conformance line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const char cluster[] = "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb";
static const ArgandCellStyle ink = {.foreground={230,240,255,255},.background={16,24,32,255}};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};

typedef struct Fixture {
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandTimeUs elapsed;
    unsigned updates, disposals, failed_notifications;
    ArgandResult reentrant;
    bool fail_paint, fail_event;
} Fixture;

static ArgandResult measure(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){2,1};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    return size.columns == 2 && size.rows == 1 ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Fixture *fixture = state;
    fixture->elapsed = info.elapsed;
    fixture->reentrant = argand_tree_invalidate(fixture->tree, fixture->node, ARGAND_INVALIDATE_PAINT);
    ++fixture->updates;
    *reply = (ArgandUpdateReply){.invalidate=ARGAND_INVALIDATE_PAINT,.next={.scheduled=fixture->updates == 1,.at=info.now+250}};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)size;
    const Fixture *fixture = state;
    if (fixture->fail_paint) return ARGAND_RESULT_CALLBACK_FAILED;
    return fixture->updates > 1 ?
        argand_paint_glyph(context,(ArgandCellPoint){0,0},(ArgandByteView){"!",1},1,ink) :
        argand_paint_glyph(context,(ArgandCellPoint){0,0},(ArgandByteView){cluster,sizeof cluster-1},2,ink);
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *input,
                       ArgandEventReply *reply)
{
    Fixture *fixture = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (input->kind == ARGAND_EVENT_FOCUS_GAIN) {
        const ArgandResult result = argand_event_emit(context,42,(ArgandByteView){"focus",5});
        if (result != ARGAND_RESULT_OK) return result;
        ++fixture->failed_notifications;
        return ARGAND_RESULT_CALLBACK_FAILED;
    }
    if (input->kind != ARGAND_EVENT_PASTE)
        return ARGAND_RESULT_OK;
    const ArgandResult result = argand_event_emit(context,41,input->data.text);
    if (result != ARGAND_RESULT_OK) return result;
    reply->consume = true;
    return fixture->fail_event ? ARGAND_RESULT_CALLBACK_FAILED : ARGAND_RESULT_OK;
}

static void dispose(void *state)
{
    Fixture *fixture = state;
    ++fixture->disposals;
    fixture->reentrant = argand_tree_remove(fixture->tree,fixture->node);
}

static bool same_node(ArgandNodeId left, ArgandNodeId right)
{
    return left.tree == right.tree && left.slot == right.slot && left.generation == right.generation;
}

int argand_abi_conformance(void);

int argand_abi_conformance(void)
{
    const char *expected_names[] = {
        "ARGAND_RESULT_OK", "ARGAND_RESULT_INVALID_ARGUMENT", "ARGAND_RESULT_OUT_OF_RANGE",
        "ARGAND_RESULT_ALLOCATION_FAILED", "ARGAND_RESULT_INSUFFICIENT_BUFFER",
        "ARGAND_RESULT_STALE_REFERENCE", "ARGAND_RESULT_WRONG_PHASE", "ARGAND_RESULT_UNSUPPORTED_CAPABILITY",
        "ARGAND_RESULT_TRANSPORT_FAILED", "ARGAND_RESULT_CALLBACK_FAILED"
    };
    CHECK(argand_abi_version() == ARGAND_ABI_VERSION && ARGAND_ABI_VERSION == 3);
    for (int32_t i = 0; i < (int32_t)(sizeof expected_names/sizeof *expected_names); ++i) {
        const char *name = argand_result_name(i);
        CHECK(name && strcmp(name,expected_names[i]) == 0);
    }
    CHECK(argand_result_name(-1) == NULL && argand_result_name(INT32_MAX) == NULL);
    const ArgandTween tween = {.from=0,.to=1,.duration_us=1000,.delay_us=0,.easing=ARGAND_LINEAR,.repeat=ARGAND_ONCE};
    ArgandAnimationSample animation;
    CHECK(argand_tween_sample(&tween,375,&animation) == ARGAND_OK && animation.value == .375);

    char payload[] = "x\0\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb";
    const ArgandByteView bytes = {payload,sizeof payload-1};
    ArgandGraphemeIterator iterator;
    ArgandByteSpan span;
    bool available;
    OK(argand_grapheme_iterator_init(&iterator,bytes));
    OK(argand_grapheme_iterator_next(&iterator,&span,&available));
    CHECK(available && span.begin == 0 && span.end == 1);
    OK(argand_grapheme_iterator_next(&iterator,&span,&available));
    CHECK(available && span.begin == 1 && span.end == 2);
    OK(argand_grapheme_iterator_next(&iterator,&span,&available));
    CHECK(available && span.begin == 2 && span.end == bytes.count);
    const size_t cluster_end = span.end;
    OK(argand_grapheme_iterator_next(&iterator,&span,&available));
    CHECK(!available);

    Fixture fixture = {0};
    OK(argand_tree_create(NULL,&fixture.tree));
    ArgandNodeId root;
    const ArgandBoxLayout stack = {.kind=ARGAND_BOX_LAYOUT_STACK,.padding={.left=1,.top=0,.right=0,.bottom=0}};
    OK(argand_box_layout_mount(fixture.tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&stack,&root));
    const ArgandComponentOps callbacks = {.measure=measure,.layout=layout,.update=update,.paint=paint,.event=event,.dispose=dispose};
    ArgandComponentOps borrowed = callbacks;
    OK(argand_tree_mount(fixture.tree,root,&borrowed,&fixture,interactive,&fixture.node));
    borrowed = (ArgandComponentOps){0};
    OK(argand_tree_tick(fixture.tree,1000,ARGAND_MOTION_FULL));
    CHECK(fixture.updates == 1 && fixture.elapsed == 0 && fixture.reentrant == ARGAND_RESULT_WRONG_PHASE);
    const ArgandDeadline deadline = argand_tree_next_update(fixture.tree);
    CHECK(deadline.scheduled && deadline.at == 1250);
    OK(argand_tree_publish(fixture.tree,(ArgandCellSize){4,1}));
    const ArgandFrame *first = argand_tree_frame(fixture.tree);
    ArgandNodeGeometry geometry;
    OK(argand_tree_geometry(fixture.tree,fixture.node,&geometry));
    CHECK(geometry.placed && geometry.bounds.origin.x == 1 && geometry.bounds.origin.y == 0);
    CHECK(geometry.bounds.size.columns == 2 && geometry.bounds.size.rows == 1);
    const int32_t lead_x = geometry.bounds.origin.x;
    ArgandCellView cell;
    OK(argand_frame_cell(first,(ArgandCellPoint){2,0},&cell));
    const size_t first_columns = cell.glyph_columns;
    CHECK(first_columns == 2 && cell.lead.x == 1 && cell.owner == argand_node_owner(fixture.node));
    CHECK(cell.glyph.count == sizeof cluster-1 && !memcmp(cell.glyph.data,cluster,sizeof cluster-1));

    OK(argand_tree_set_focus(fixture.tree,fixture.node));
    CHECK(same_node(argand_tree_focus(fixture.tree),fixture.node) && fixture.failed_notifications == 1);
    ArgandIntentView intent;
    CHECK(!argand_tree_peek_intent(fixture.tree,&intent));
    const ArgandEvent paste = {.kind=ARGAND_EVENT_PASTE,.at=1000,.data.text=bytes};
    ArgandDispatchResult dispatched;
    fixture.fail_event = true;
    CHECK(argand_tree_dispatch(fixture.tree,&paste,(ArgandByteView){0},NULL,&dispatched) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(!argand_tree_peek_intent(fixture.tree,&intent));
    fixture.fail_event = false;
    OK(argand_tree_dispatch(fixture.tree,&paste,(ArgandByteView){0},NULL,&dispatched));
    CHECK(dispatched.consumed && same_node(dispatched.target,fixture.node));
    memset(payload,'?',sizeof payload-1);
    CHECK(argand_tree_peek_intent(fixture.tree,&intent) && intent.kind == 41);
    CHECK(same_node(intent.source,fixture.node) && intent.payload.count == bytes.count);
    CHECK(intent.payload.data[0] == 'x' && intent.payload.data[1] == 0 &&
          !memcmp(intent.payload.data+2,cluster,sizeof cluster-1));
    const uint32_t intent_kind = intent.kind;
    const size_t intent_size = intent.payload.count;
    argand_tree_pop_intent(fixture.tree);

    OK(argand_tree_tick(fixture.tree,1250,ARGAND_MOTION_FULL));
    CHECK(fixture.updates == 2 && fixture.elapsed == 250);
    fixture.fail_paint = true;
    CHECK(argand_tree_publish(fixture.tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(argand_tree_frame(fixture.tree) == first && !memcmp(cell.glyph.data,cluster,sizeof cluster-1));
    fixture.fail_paint = false;
    OK(argand_tree_publish(fixture.tree,(ArgandCellSize){4,1}));
    OK(argand_frame_cell(argand_tree_frame(fixture.tree),(ArgandCellPoint){1,0},&cell));
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == '!');
    const unsigned last_scalar = (unsigned char)cell.glyph.data[0];

    const ArgandNodeId retired = fixture.node;
    OK(argand_tree_remove(fixture.tree,retired));
    CHECK(fixture.disposals == 1 && fixture.reentrant == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_tree_geometry(fixture.tree,retired,&geometry) == ARGAND_RESULT_STALE_REFERENCE);
    ArgandNodeId untouched = root;
    CHECK(argand_tree_mount(fixture.tree,retired,&callbacks,&fixture,interactive,&untouched) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(same_node(untouched,root) && fixture.disposals == 1);
    for (unsigned i = 0; i < 512; ++i) {
        OK(argand_tree_mount(fixture.tree,root,&callbacks,&fixture,interactive,&fixture.node));
        CHECK(!same_node(retired,fixture.node));
        OK(argand_tree_remove(fixture.tree,fixture.node));
    }
    OK(argand_tree_mount(fixture.tree,root,&callbacks,&fixture,interactive,&fixture.node));
    argand_tree_destroy(fixture.tree);
    CHECK(fixture.disposals == 514 && fixture.reentrant == ARGAND_RESULT_WRONG_PHASE);

    printf("{\"fixture\":1,\"abi\":%" PRIu32 ",\"cluster_end\":%zu,\"lead_x\":%" PRId32
           ",\"first_columns\":%zu,\"intent_kind\":%" PRIu32 ",\"intent_size\":%zu,"
           "\"elapsed_us\":%" PRIu64 ",\"last_scalar\":%u,\"disposals\":%u,"
           "\"failed_notifications\":%u,\"tween_value\":%.3f}\n",
           argand_abi_version(),cluster_end,lead_x,first_columns,intent_kind,intent_size,
           fixture.elapsed,last_scalar,fixture.disposals,fixture.failed_notifications,animation.value);
    return 0;
}

#ifdef ARGAND_ABI_TEST_MAIN
int main(void)
{
    return argand_abi_conformance();
}
#endif
