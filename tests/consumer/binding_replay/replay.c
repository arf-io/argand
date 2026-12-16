#include <argand/animation.h>
#include <argand/component.h>
#include <argand/layout.h>
#include <argand/paint.h>
#include <argand/widgets.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "binding replay line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellStyle ink = {{230, 240, 255, 255}, {16, 24, 32, 255}};
static const ArgandMountOptions passive = {.enabled = true};
static const ArgandMountOptions interactive = {.enabled = true, .focusable = true, .hit_testable = true};
static const char payload[] = "x\0é";

typedef struct Meter {
    unsigned level, keys, updates, disposals;
    ArgandTimeUs elapsed;
    bool fail_paint;
} Meter;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){5, 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Meter *meter = state;
    meter->elapsed = info.elapsed;
    ++meter->updates;
    *reply = (ArgandUpdateReply){ARGAND_INVALIDATE_PAINT, {meter->updates == 1, info.now + 250}};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)size;
    const Meter *meter = state;
    if (meter->fail_paint) return ARGAND_RESULT_CALLBACK_FAILED;
    const char level = (char)('0' + meter->level);
    ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){0, 0}, (ArgandByteView){&level, 1}, 1, ink);
    if (result != ARGAND_RESULT_OK) return result;
    return argand_paint_glyph(context, (ArgandCellPoint){1, 0}, (ArgandByteView){"界", sizeof "界" - 1}, 2, ink);
}

static ArgandResult on_event(void *state, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    if (input->kind != ARGAND_EVENT_KEY || input->data.key.key != '+') return ARGAND_RESULT_OK;
    Meter *meter = state;
    ++meter->keys;
    ++meter->level;
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return argand_event_emit(context, 41, (ArgandByteView){payload, sizeof payload - 1});
}

static void dispose(void *state)
{
    ++((Meter *)state)->disposals;
}

static bool equal_node(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static int record_frame(const ArgandTree *tree, const char *stage)
{
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandCellSize size = argand_frame_size(frame);
    ArgandCellView label, meter, level;
    OK(argand_frame_cell(frame, (ArgandCellPoint){2, 0}, &label));
    OK(argand_frame_cell(frame, (ArgandCellPoint){2, 1}, &meter));
    OK(argand_frame_cell(frame, (ArgandCellPoint){0, 1}, &level));
    CHECK(label.glyph.count == sizeof "👩‍💻" - 1 && meter.glyph.count == sizeof "界" - 1);
    CHECK(level.glyph.count == 1);
    printf("%s %" PRIu32 " %" PRIu32 " %" PRId32 " %" PRId32 " %u %.*s"
           " %" PRId32 " %" PRId32 " %u %.*s %c\n",
           stage, size.columns, size.rows, label.lead.x, label.lead.y,
           (unsigned)label.glyph_columns, (int)label.glyph.count, label.glyph.data,
           meter.lead.x, meter.lead.y, (unsigned)meter.glyph_columns, (int)meter.glyph.count,
           meter.glyph.data, level.glyph.data[0]);
    return 0;
}

static int replay(ArgandTree *tree, Meter *meter)
{
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN};
    const ArgandLabelOptions title = {.text = {"A👩‍💻", sizeof "A👩‍💻" - 1}, .style = {
        .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_TEXT_ALIGN_START,
        .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .color = ink
    }};
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .update = update, .paint = paint,
                                    .event = on_event, .dispose = dispose};
    ArgandNodeId parent, label, node;
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, passive, &column, &parent));
    OK(argand_label_mount(tree, parent, passive, &title, &label));
    OK(argand_tree_mount(tree, parent, &ops, meter, interactive, &node));
    OK(argand_tree_tick(tree, 1000, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){7, 3}));
    CHECK(record_frame(tree, "initial") == 0);
    const ArgandDeadline deadline = argand_tree_next_update(tree);
    CHECK(deadline.scheduled);
    OK(argand_tree_set_focus(tree, node));

    const ArgandKeyChord chord = {'+', 0};
    const ArgandDispatchPolicy policy = {.reserved = &chord, .reserved_count = 1};
    const ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = 1000, .data.key = {'+', 0, ARGAND_KEY_PRESS}};
    ArgandDispatchResult reserved, delivered;
    OK(argand_tree_dispatch(tree, &key, (ArgandByteView){"!", 1}, &policy, &reserved));
    CHECK(meter->keys == 0 && !argand_tree_peek_intent(tree, &(ArgandIntentView){0}));
    OK(argand_tree_dispatch(tree, &key, (ArgandByteView){0}, NULL, &delivered));
    ArgandIntentView intent;
    CHECK(argand_tree_peek_intent(tree, &intent) && equal_node(intent.source, node));
    CHECK(intent.payload.count == sizeof payload - 1 && !memcmp(intent.payload.data, payload, sizeof payload - 1));
    printf("event %d %d %d %d %d %d %u %" PRIu32 " %zu\n",
           reserved.reserved, reserved.consumed, reserved.text_delivered,
           equal_node(delivered.target, node), delivered.consumed, delivered.text_delivered,
           meter->keys, intent.kind, intent.payload.count);
    argand_tree_pop_intent(tree);
    CHECK(!argand_tree_peek_intent(tree, &intent));

    OK(argand_tree_tick(tree, 1250, ARGAND_MOTION_FULL));
    printf("clock %" PRIu64 " %u %" PRIu64 "\n", deadline.at, meter->updates, meter->elapsed);
    meter->fail_paint = true;
    const ArgandResult failure = argand_tree_publish(tree, (ArgandCellSize){5, 2});
    CHECK(failure == ARGAND_RESULT_CALLBACK_FAILED);
    printf("failure %d\n", (int)failure);
    CHECK(record_frame(tree, "held") == 0);
    meter->fail_paint = false;
    OK(argand_tree_publish(tree, (ArgandCellSize){5, 2}));
    CHECK(record_frame(tree, "updated") == 0);
    OK(argand_tree_remove(tree, node));
    for (unsigned i = 0; i < 512; ++i) {
        ArgandNodeId next;
        OK(argand_tree_mount(tree, parent, &ops, meter, interactive, &next));
        CHECK(!equal_node(node, next));
        OK(argand_tree_remove(tree, next));
    }
    OK(argand_tree_mount(tree, parent, &ops, meter, interactive, &node));
    return 0;
}

static int sample_tweens(void)
{
    const ArgandTween tween = {-3.25, 8.5, 1000, 100, ARGAND_SINE, ARGAND_PING_PONG};
    const uint64_t times[] = {0, 100, 433, 1100, 1433, 2100};
    ArgandAnimationSample sample;
    for (size_t i = 0; i < sizeof times / sizeof *times; ++i) {
        CHECK(argand_tween_sample(&tween, times[i], &sample) == ARGAND_OK);
        printf("sample %" PRIu64 " %.17g %.17g %" PRIu64 " %d %d\n",
               times[i], sample.value, sample.progress, sample.iteration, (int)sample.phase, sample.direction);
    }
    const ArgandTween loop = {0, 1, 1, 0, ARGAND_LINEAR, ARGAND_LOOP};
    CHECK(argand_tween_sample(&loop, UINT64_MAX, &sample) == ARGAND_OK);
    printf("iteration %" PRIu64 "\n", sample.iteration);
    const ArgandTween invalid = {0, 1, 0, 0, ARGAND_LINEAR, ARGAND_LOOP};
    const ArgandStatus status = argand_tween_sample(&invalid, 0, &sample);
    printf("invalid %d\n", (int)status);
    return 0;
}

int main(void)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    Meter meter = {.level = 4};
    const int error = replay(tree, &meter);
    argand_tree_destroy(tree);
    if (error) return error;
    printf("dispose %u\n", meter.disposals);
    return sample_tweens();
}
