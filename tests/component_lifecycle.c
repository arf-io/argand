#include <argand/component.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARGAND_TEST_PTHREAD
#include <pthread.h>
#endif

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); \
} } while (0)
#define ID_EMPTY ((ArgandNodeId){0})
#define SIZE(w,h) ((ArgandCellSize){w,h})
#define POINT(x,y) ((ArgandCellPoint){x,y})
#define RECT(x,y,w,h) ((ArgandCellRect){{x,y},{w,h}})
#define COUNT(a) (sizeof(a)/sizeof(*(a)))

static const ArgandMountOptions enabled = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandCellStyle ink = {.foreground={255,255,255,255},.background={16,24,32,255}};

typedef struct Heap {
    size_t calls, fail_at, live, bytes;
} Heap;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    CHECK(bytes && alignment);
    if (++heap->calls == heap->fail_at) return NULL;
    void *memory = malloc(bytes);
    if (memory) {
        CHECK((uintptr_t)memory % alignment == 0);
        ++heap->live;
        heap->bytes += bytes;
    }
    return memory;
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    CHECK(address && bytes && alignment && heap->live && heap->bytes >= bytes);
    --heap->live;
    heap->bytes -= bytes;
    free(address);
}

typedef struct Log {
    int values[32];
    size_t count;
} Log;

typedef struct Node {
    ArgandTree *tree;
    ArgandNodeId id;
    ArgandCellRect placement;
    const ArgandRowSpan *spans;
    size_t span_count;
    ArgandByteView glyph;
    ArgandCellPoint glyph_at;
    ArgandCellRect observed_clip;
    ArgandTimeUs elapsed, next;
    unsigned measurements, layouts, paints, updates, gains, losses, disposals;
    int32_t z;
    int tag;
    Log *log;
    bool omit, mask, bad_limits, fail_paint, fail_update, reenter, emit;
    uint8_t columns;
} Node;

static bool same(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static void record(Node *node, int value)
{
    if (!node->log) return;
    CHECK(node->log->count < COUNT(node->log->values));
    node->log->values[node->log->count++] = value;
}

static Node *lookup(const void *state, ArgandNodeId id);
static Node *registry[32];

static Node *lookup(const void *state, ArgandNodeId id)
{
    (void)state;
    for (size_t i = 0; i < COUNT(registry); ++i)
        if (registry[i] && same(registry[i]->id, id)) return registry[i];
    CHECK(false);
    return NULL;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints limits, ArgandCellSize *out)
{
    Node *node = (Node *)state;
    ++node->measurements;
    for (size_t i = 0; i < argand_measure_child_count(context); ++i) {
        ArgandNodeId child;
        ArgandResult result = argand_measure_child_at(context, i, &child);
        if (result != ARGAND_RESULT_OK) return result;
        ArgandCellSize size = SIZE(100,200);
        if (node->bad_limits) {
            CHECK(argand_measure_child(context, child, (ArgandConstraints){.columns={.min=2,.max=1,.bounded=true},.rows={.min=0,.max=0,.bounded=false}}, &size)
                  == ARGAND_RESULT_INVALID_ARGUMENT);
            CHECK(size.columns == 100 && size.rows == 200);
            return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        result = argand_measure_child(context, child, limits, &size);
        if (result != ARGAND_RESULT_OK) return result;
        CHECK(size.columns == limits.columns.min && size.rows == limits.rows.min);
    }
    *out = SIZE(limits.columns.min,limits.rows.min);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    Node *node = (Node *)state;
    (void)size;
    ++node->layouts;
    for (size_t i = 0; i < argand_layout_child_count(context); ++i) {
        ArgandNodeId child;
        ArgandResult result = argand_layout_child_at(context, i, &child);
        if (result != ARGAND_RESULT_OK) return result;
        Node *config = lookup(state, child);
        ArgandCellSize preferred;
        CHECK(argand_layout_child_size(context, child, &preferred) == ARGAND_RESULT_OK);
        if (config->omit) continue;
        const ArgandClipMask mask = {.spans = config->spans, .count = config->span_count};
        result = argand_layout_place(context, child, config->placement, config->z,
                                     config->mask ? &mask : NULL);
        if (result != ARGAND_RESULT_OK) return result;
        CHECK(argand_layout_place(context, child, config->placement, 0, NULL) == ARGAND_RESULT_WRONG_PHASE);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    Node *node = (Node *)state;
    (void)size;
    ++node->paints;
    node->observed_clip = argand_paint_clip(context);
    if (node->reenter) {
        CHECK(argand_tree_remove(node->tree, node->id) == ARGAND_RESULT_WRONG_PHASE);
        CHECK(argand_tree_publish(node->tree, size) == ARGAND_RESULT_WRONG_PHASE);
        CHECK(argand_tree_tick(node->tree, 1000000, ARGAND_MOTION_REDUCED) == ARGAND_RESULT_WRONG_PHASE);
        argand_tree_destroy(node->tree);
    }
    if (node->glyph.count) {
        const ArgandResult result = argand_paint_glyph(context, node->glyph_at, node->glyph, node->columns, ink);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return node->fail_paint ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *out)
{
    Node *node = state;
    CHECK(info.motion == ARGAND_MOTION_FULL || info.motion == ARGAND_MOTION_REDUCED);
    ++node->updates;
    node->elapsed = info.elapsed;
    record(node, node->tag);
    if (node->fail_update) return ARGAND_RESULT_ALLOCATION_FAILED;
    *out = (ArgandUpdateReply){.invalidate=ARGAND_INVALIDATE_PAINT,.next={.scheduled=node->next != 0,.at=node->next}};
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Node *node = state;
    CHECK(argand_event_phase(context) == ARGAND_EVENT_TARGET);
    ArgandCellPoint position = POINT(13,17);
    CHECK(!argand_event_local_position(context, &position) && position.x == 13 && position.y == 17);
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN) {
        CHECK(same(argand_tree_focus(node->tree), node->id));
        ++node->gains;
    } else {
        CHECK(event->kind == ARGAND_EVENT_FOCUS_LOSS && !same(argand_tree_focus(node->tree), node->id));
        ++node->losses;
        record(node, -node->tag);
    }
    CHECK(argand_tree_set_focus(node->tree, ID_EMPTY) == ARGAND_RESULT_WRONG_PHASE);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (node->emit) {
        char data[] = {'a','\0','z'};
        CHECK(argand_event_emit(context, 42, (ArgandByteView){data,sizeof(data)}) == ARGAND_RESULT_OK);
        data[0] = '_';
        return argand_event_emit(context, 99, (ArgandByteView){data,sizeof(data)});
    }
    return ARGAND_RESULT_OK;
}

static void dispose(void *state)
{
    Node *node = state;
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(node->tree, node->id, &geometry) == ARGAND_RESULT_STALE_REFERENCE);
    ++node->disposals;
    record(node, node->tag);
}

static const ArgandComponentOps ops = {.measure=measure,.layout=layout,.update=update,.paint=paint,.event=event,.dispose=dispose};

static void mount(ArgandTree *tree, ArgandNodeId parent, Node *node, ArgandMountOptions options)
{
    node->tree = tree;
    CHECK(argand_tree_mount(tree, parent, &ops, node, options, &node->id) == ARGAND_RESULT_OK);
    for (size_t i = 0; i < COUNT(registry); ++i) if (!registry[i]) {
        registry[i] = node;
        return;
    }
    CHECK(false);
}

static void reset_registry(void)
{
    memset(registry, 0, sizeof(registry));
}

static void hit(ArgandTree *tree, int32_t x, int32_t y, ArgandNodeId expect)
{
    ArgandNodeId actual;
    CHECK(argand_tree_hit(tree, POINT(x,y), &actual) == ARGAND_RESULT_OK && same(actual, expect));
}

static ArgandCellView cell(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, POINT(x,y), &cell) == ARGAND_RESULT_OK);
    return cell;
}

static void partial_tick_keeps_monotonic_watermark(void)
{
    reset_registry();
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    Log log = {0};
    Node p = {.log=&log,.tag=1,.next=20000};
    Node c = {.log=&log,.tag=2,.next=20000,.placement=RECT(0,0,1,1)};
    mount(tree, ID_EMPTY, &p, enabled);
    mount(tree, p.id, &c, enabled);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 0);
    CHECK(argand_tree_time(tree) == 0 && argand_tree_time(NULL) == 0);
    CHECK(argand_tree_tick(tree, 10000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(!p.elapsed && !c.elapsed);
    CHECK(argand_tree_publish(tree, SIZE(1,1)) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, SIZE(1,1)) == ARGAND_RESULT_OK);
    CHECK(p.updates == 1 && c.updates == 1 && p.paints == 2 && c.paints == 2);
    p.next = 30000;
    c.fail_update = true;
    CHECK(argand_tree_tick(tree, 20000, ARGAND_MOTION_FULL) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(log.count == 4 && log.values[2] == 1 && log.values[3] == 2);
    CHECK(argand_tree_tick(tree, 19000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(p.updates == 2 && c.updates == 2 && argand_tree_next_update(tree).at == 20000);
    CHECK(argand_tree_time(tree) == 20000);    /* what was refused moved nothing */
    c.fail_update = false;
    c.next = 40000;
    CHECK(argand_tree_tick(tree, 20000, ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(p.updates == 2 && c.updates == 3 && c.elapsed == 10000);
    CHECK(argand_tree_next_update(tree).at == 30000);
    CHECK(argand_tree_remove(tree, p.id) == ARGAND_RESULT_OK);
    CHECK(log.count == 7 && log.values[5] == 2 && log.values[6] == 1);
    CHECK(p.disposals == 1 && c.disposals == 1 && !argand_tree_next_update(tree).scheduled);
    Node recycled = {0};
    mount(tree, ID_EMPTY, &recycled, enabled);
    CHECK(recycled.id.slot == p.id.slot && recycled.id.generation != p.id.generation);
    CHECK(argand_tree_remove(tree, p.id) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(argand_tree_tick(tree, 100000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(p.updates == 2 && c.updates == 3 && recycled.updates == 1);
    /* Without full motion it is left alone once it asks for nothing; full motion asks it again, once. */
    CHECK(argand_tree_tick(tree, 110000, ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree, 120000, ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK && recycled.updates == 1);
    CHECK(argand_tree_tick(tree, 130000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && recycled.updates == 2 && recycled.elapsed == 30000);
    CHECK(argand_tree_tick(tree, 140000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && recycled.updates == 2);
    argand_tree_destroy(tree);
    CHECK(recycled.disposals == 1);
}

static void mount_validation_and_allocation_failure_are_atomic(void)
{
    reset_registry();
    Heap heap = {0};
    ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    Node root = {0};
    const ArgandNodeId keep = {.tree=tree,.slot=123,.generation=567};
    root.id = keep;
    ArgandComponentOps invalid = ops;
    invalid.paint = NULL;
    CHECK(argand_tree_mount(tree, ID_EMPTY, &invalid, &root, enabled, &root.id) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_mount(tree, keep, &ops, &root, enabled, &root.id) == ARGAND_RESULT_STALE_REFERENCE);
    heap.fail_at = heap.calls + 1;
    CHECK(argand_tree_mount(tree, ID_EMPTY, &ops, &root, enabled, &root.id) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(same(root.id, keep) && root.disposals == 0 && heap.live == 1 && !argand_tree_frame(tree));
    mount(tree, ID_EMPTY, &root, enabled);
    CHECK(!same(root.id, keep) && heap.live == 2);
    ArgandTree *other;
    CHECK(argand_tree_create(NULL, &other) == ARGAND_RESULT_OK);
    CHECK(argand_tree_remove(other, root.id) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(other);
    argand_tree_destroy(tree);
    CHECK(root.disposals == 1 && !heap.live && !heap.bytes);
}

static void publication_preserves_frame_and_paths(void)
{
    reset_registry();
    Heap heap = {0};
    ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    Log log = {0};
    Node root = {.reenter=true};
    Node a = {.tag=1,.log=&log,.placement=RECT(1,0,4,1)};
    Node b = {.tag=2,.log=&log,.placement=RECT(5,0,3,1)};
    Node c = {.tag=3,.log=&log,.placement=RECT(0,0,3,1),.glyph={"界",3},.columns=2};
    mount(tree, ID_EMPTY, &root, (ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false});
    mount(tree, root.id, &a, (ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false});
    mount(tree, root.id, &b, (ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false});
    mount(tree, a.id, &c, enabled);
    CHECK(argand_tree_publish(tree, SIZE(8,1)) == ARGAND_RESULT_OK);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    CHECK(argand_tree_set_focus(tree, c.id) == ARGAND_RESULT_OK && c.gains == 1);
    hit(tree, 2,0,c.id);
    const ArgandFrame *old_frame = argand_tree_frame(tree);
    const ArgandCellView old_cell = cell(old_frame,2,0);
    CHECK(old_cell.owner == argand_node_owner(c.id) && old_cell.lead.x == 1);
    CHECK(argand_tree_move(tree, a.id, c.id) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_move(tree, c.id, b.id) == ARGAND_RESULT_OK);
    c.fail_paint = true;
    CHECK(argand_tree_publish(tree, SIZE(6,1)) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_frame(tree) == old_frame && cell(old_frame,2,0).glyph.data == old_cell.glyph.data);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT && same(argand_tree_focus(tree), c.id));
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree, c.id, &geometry) == ARGAND_RESULT_OK && same(geometry.parent, a.id));
    hit(tree,2,0,c.id);
    hit(tree,5,0,ID_EMPTY);
    c.fail_paint = false;
    CHECK(argand_tree_publish(tree, SIZE(6,1)) == ARGAND_RESULT_OK);
    CHECK(argand_tree_geometry(tree, c.id, &geometry) == ARGAND_RESULT_OK && same(geometry.parent, b.id));
    CHECK(geometry.bounds.origin.x == 5 && geometry.clip.size.columns == 1);
    hit(tree,2,0,ID_EMPTY);
    hit(tree,5,0,c.id);
    CHECK(!cell(argand_tree_frame(tree),5,0).glyph_columns && same(argand_tree_focus(tree), c.id));
    root.bad_limits = true;
    const unsigned before = a.measurements;
    old_frame = argand_tree_frame(tree);
    CHECK(argand_tree_publish(tree, SIZE(8,1)) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(a.measurements == before && argand_tree_frame(tree) == old_frame);
    root.bad_limits = false;
    b.placement = RECT(INT32_MAX,0,3,1);
    c.placement.origin.x = 1;
    CHECK(argand_tree_publish(tree, SIZE(8,1)) == ARGAND_RESULT_OUT_OF_RANGE && argand_tree_frame(tree) == old_frame);
    b.placement = RECT(5,0,3,1);
    c.placement.origin.x = 0;
    CHECK(argand_tree_move(tree, c.id, a.id) == ARGAND_RESULT_OK);
    CHECK(argand_tree_remove(tree, b.id) == ARGAND_RESULT_OK);
    CHECK(log.count == 2 && log.values[0] == -3 && log.values[1] == 2);
    CHECK(c.losses == 1 && !argand_tree_focus(tree).tree && !c.disposals);
    CHECK(argand_tree_geometry(tree, c.id, &geometry) == ARGAND_RESULT_OK && !geometry.placed);
    hit(tree,5,0,ID_EMPTY);
    CHECK(argand_tree_publish(tree, SIZE(8,1)) == ARGAND_RESULT_OK);
    hit(tree,1,0,c.id);
    CHECK(argand_tree_set_focus(tree, c.id) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, SIZE(0,1)) == ARGAND_RESULT_OK && c.losses == 2);
    hit(tree,1,0,ID_EMPTY);
    argand_tree_destroy(tree);
    CHECK(!heap.live && !heap.bytes);
}

static void masked_order_and_allocation_rollback(void)
{
    reset_registry();
    Heap heap = {0};
    ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    ArgandRowSpan spans[] = {{.first=POINT(1,0),.columns=1},{.first=POINT(3,0),.columns=2}};
    Node root = {0};
    Node back = {.placement=RECT(1,0,4,1),.glyph={"B",1},.columns=1};
    /* The front glyph is too long to be held in its cell, so publishing copies it: one of the allocations below.
     * The back glyph is held in its cell and costs none. The others are the frame and its cells, the placements,
     * the paint order, the list of nodes to paint and the front node's clip mask: seven in all, each of which the
     * loop below fails in turn. */
    Node front = {.placement=RECT(0,0,5,1),.z=1,.mask=true,.spans=spans,.span_count=COUNT(spans),
                  .glyph={"界\xcc\x81\xcc\x81\xcc\x81",9},.columns=2,.glyph_at=POINT(3,0)};
    mount(tree, ID_EMPTY, &root, (ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false});
    mount(tree, root.id, &back, enabled);
    mount(tree, root.id, &front, enabled);
    CHECK(argand_tree_publish(tree, SIZE(5,1)) == ARGAND_RESULT_OK);
    hit(tree,1,0,front.id);
    hit(tree,2,0,back.id);
    hit(tree,4,0,front.id);
    const ArgandFrame *old = argand_tree_frame(tree);
    const ArgandCellView borrow = cell(old,4,0);
    CHECK(borrow.owner == argand_node_owner(front.id) && borrow.lead.x == 3);
    CHECK(front.observed_clip.origin.x == 1 && front.observed_clip.size.columns == 4);
    spans[0].columns = 0;
    hit(tree,1,0,front.id);
    CHECK(argand_tree_invalidate(tree, front.id, ARGAND_INVALIDATE_LAYOUT) == ARGAND_RESULT_OK);
    const size_t bytes = heap.bytes, live = heap.live;
    unsigned failures = 0;
    for (unsigned i = 1; i < 16; ++i) {
        heap.fail_at = heap.calls + i;
        const ArgandResult result = argand_tree_publish(tree, SIZE(5,1));
        if (result == ARGAND_RESULT_OK) break;
        ++failures;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT && argand_tree_frame(tree) == old);
        CHECK(cell(old,4,0).glyph.data == borrow.glyph.data && heap.bytes == bytes && heap.live == live);
        hit(tree,1,0,front.id);
    }
    CHECK(failures == 7 && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    heap.fail_at = 0;
    hit(tree,1,0,back.id);
    front.omit = true;
    CHECK(argand_tree_publish(tree, SIZE(5,1)) == ARGAND_RESULT_OK);
    hit(tree,4,0,back.id);
    argand_tree_destroy(tree);
    CHECK(!heap.bytes && !heap.live);
}

static void focus_intents_copy_and_stage_atomically(void)
{
    reset_registry();
    Heap heap = {0};
    ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    Node root = {.emit=true};
    mount(tree, ID_EMPTY, &root, enabled);
    CHECK(argand_tree_set_focus(tree, root.id) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_publish(tree, SIZE(1,1)) == ARGAND_RESULT_OK);
    heap.fail_at = heap.calls + 2;
    CHECK(argand_tree_set_focus(tree, root.id) == ARGAND_RESULT_OK && root.gains == 1);
    ArgandIntentView intent;
    CHECK(!argand_tree_peek_intent(tree, &intent) && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    CHECK(argand_tree_set_focus(tree, ID_EMPTY) == ARGAND_RESULT_OK && root.losses == 1);
    CHECK(argand_tree_peek_intent(tree, &intent) && intent.kind == 42 && same(intent.source, root.id));
    CHECK(intent.payload.count == 3 && !memcmp(intent.payload.data, "a\0z", 3));
    argand_tree_pop_intent(tree);
    CHECK(argand_tree_peek_intent(tree, &intent) && intent.kind == 99 && intent.payload.data[0] == '_');
    argand_tree_pop_intent(tree);
    CHECK(!argand_tree_peek_intent(tree, &intent) && argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
    argand_tree_destroy(tree);
    CHECK(!heap.live && !heap.bytes);
}

static ArgandResult chain_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    if (!argand_layout_child_count(context)) return ARGAND_RESULT_OK;
    ArgandNodeId child;
    CHECK(argand_layout_child_at(context, 0, &child) == ARGAND_RESULT_OK);
    return argand_layout_place(context, child, (ArgandCellRect){{0,0},size}, 0, NULL);
}

static void *rejects_excessive_measure_depth_without_publishing(void *unused)
{
    (void)unused;
    enum { CHILD_DEPTH = 128, MEASURE_COUNT = 1 + CHILD_DEPTH };
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    Node state = {0};
    const ArgandComponentOps chain = {.measure=measure,.layout=chain_layout,.update=NULL,.paint=paint,.event=NULL,.dispose=NULL};
    ArgandNodeId root;
    CHECK(argand_tree_mount(tree, ID_EMPTY, &chain, &state, enabled, &root) == ARGAND_RESULT_OK);
    ArgandNodeId leaf = root;
    for (unsigned i = 0; i < CHILD_DEPTH; ++i)
        CHECK(argand_tree_mount(tree, leaf, &chain, &state, enabled, &leaf) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, SIZE(1,1)) == ARGAND_RESULT_OK && state.measurements == MEASURE_COUNT);
    ArgandNodeId deepest;
    CHECK(argand_tree_mount(tree, leaf, &chain, &state, enabled, &deepest) == ARGAND_RESULT_OK);
    const ArgandFrame *prior = argand_tree_frame(tree);
    CHECK(argand_tree_publish(tree, SIZE(2,1)) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_tree_frame(tree) == prior && state.measurements == 2*MEASURE_COUNT);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    hit(tree,0,0,leaf);
    CHECK(argand_tree_remove(tree, deepest) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, SIZE(2,1)) == ARGAND_RESULT_OK);
    CHECK(argand_frame_size(argand_tree_frame(tree)).columns == 2);
    argand_tree_destroy(tree);
    return NULL;
}

int main(void)
{
    partial_tick_keeps_monotonic_watermark();
    mount_validation_and_allocation_failure_are_atomic();
    publication_preserves_frame_and_paths();
    masked_order_and_allocation_rollback();
    focus_intents_copy_and_stage_atomically();
    rejects_excessive_measure_depth_without_publishing(NULL);
#ifdef ARGAND_TEST_PTHREAD
    pthread_t worker;
    CHECK(pthread_create(&worker, NULL, rejects_excessive_measure_depth_without_publishing, NULL) == 0);
    CHECK(pthread_join(worker, NULL) == 0);
#endif
    puts("Component lifecycle, clipping, monotonic time, publication and allocation rollback passed.");
    return EXIT_SUCCESS;
}
