/* What fingers mean together: moves, pinches, turns, long presses and swipes, from scripts of events. */
#include <argand/controls.h>
#include <argand/fingers.h>
#include <argand/layout.h>
#include <argand/slider.h>

#include "../../src/host_points.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)
#define NEAR(a, b) CHECK(fabs((a) - (b)) < 1e-3)

static ArgandFingers fingers;
static ArgandFingersOptions options;
static ArgandPointerKind kind = ARGAND_POINTER_FINGER;

static ArgandFingersReport tell(ArgandEventKind what, ArgandPointerId id, ArgandTimeUs ms, int32_t x, int32_t y, float dx, float dy)
{
    ArgandEvent event = {.kind = what, .at = ms * 1000};
    if (what == ARGAND_EVENT_POINTER_CANCEL) event.data.pointer_cancel = (ArgandPointerCancel){id, ARGAND_CANCEL_HOST};
    else event.data.pointer = (ArgandPointerInput){.id = id, .position = {x, y}, .has_position = true, .kind = kind, .dx = dx, .dy = dy,
        .button = what == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
        .pressed = what == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY};
    ArgandFingersReport report;
    CHECK(argand_fingers_event(&fingers, &options, &event, &report) == ARGAND_RESULT_OK);
    return report;
}
static ArgandFingersReport down(ArgandPointerId id, ArgandTimeUs ms, int32_t x, int32_t y) { return tell(ARGAND_EVENT_POINTER_DOWN, id, ms, x, y, 0, 0); }
static ArgandFingersReport move(ArgandPointerId id, ArgandTimeUs ms, int32_t x, int32_t y) { return tell(ARGAND_EVENT_POINTER_MOVE, id, ms, x, y, 0, 0); }
static ArgandFingersReport up(ArgandPointerId id, ArgandTimeUs ms, int32_t x, int32_t y) { return tell(ARGAND_EVENT_POINTER_UP, id, ms, x, y, 0, 0); }
static ArgandFingersReport tick(ArgandTimeUs ms)
{
    ArgandFingersReport report;
    CHECK(argand_fingers_tick(&fingers, &options, ms * 1000, &report) == ARGAND_RESULT_OK);
    return report;
}
static void begin(void) { fingers = (ArgandFingers){0}; options = (ArgandFingersOptions){0}; kind = ARGAND_POINTER_FINGER; }
static bool still(ArgandFingersReport r) { return !r.pan_x && !r.pan_y && r.pinch == 1 && !r.turn && !r.long_press && !r.swipe; }

static void two_fingers(void)
{
    begin();
    CHECK(still(down(1, 0, 10, 10)));
    CHECK(still(move(1, 10, 12, 10)));                  /* one finger: its own events say it */
    ArgandFingersReport r = down(2, 20, 22, 10);
    CHECK(still(r) && r.count == 2);
    NEAR(r.x, 17.5); NEAR(r.y, 10.5);

    r = move(2, 30, 32, 10);                            /* 10 columns apart, then 20 */
    NEAR(r.pinch, 2); NEAR(r.pan_x, 5); NEAR(r.turn, 0);
    r = move(2, 40, 22, 10);
    NEAR(r.pinch, .5); NEAR(r.pan_x, -5);

    r = move(2, 50, 12, 15);                            /* a quarter turn: 10 columns are 5 rows */
    NEAR(r.turn, 1.5707963); NEAR(r.pinch, 1);
    options.cell_aspect = 1;
    r = move(2, 60, 7, 10);                             /* square cells */
    NEAR(r.turn, 1.5707963);
    options.cell_aspect = 0;

    /* A finger that leaves or joins makes no jump, and there is no swipe or long press after two were down. */
    CHECK(up(1, 70, 12, 10).count == 1);
    CHECK(still(down(3, 80, 60, 30)));
    CHECK(still(tell(ARGAND_EVENT_POINTER_CANCEL, 3, 90, 0, 0, 0, 0)));
    r = tick(5000);
    CHECK(still(r) && !r.next.scheduled);
    CHECK(still(up(2, 5010, 60, 10)));
    CHECK(!fingers.count && !fingers.together);
}

static void parts_of_a_cell(void)
{
    begin();
    down(1, 0, 10, 10);
    down(2, 0, 20, 10);
    NEAR(tell(ARGAND_EVENT_POINTER_MOVE, 2, 5, 20, 10, .25f, 0).pan_x, .125);
    NEAR(tell(ARGAND_EVENT_POINTER_MOVE, 2, 6, 21, 10, .5f, 0).pan_x, .25);
    /* What the host says of the cell is right, whatever the parts add up to. */
    tell(ARGAND_EVENT_POINTER_MOVE, 2, 7, 30, 10, .5f, 0);
    CHECK(floor(fingers.finger[1].x) == 30);
    tell(ARGAND_EVENT_POINTER_MOVE, 2, 8, 25, 12, -.5f, 9);
    CHECK(floor(fingers.finger[1].x) == 25 && floor(fingers.finger[1].y) == 12);
}

static void on_one_spot(void)
{
    begin();
    down(1, 0, 10, 10);
    down(2, 0, 10, 10);
    const ArgandFingersReport r = move(2, 5, 11, 10);
    CHECK(r.pinch == 1 && r.turn == 0 && isfinite(r.pan_x));
}

static void long_press(void)
{
    begin();
    ArgandFingersReport r = down(1, 100, 10, 10);
    CHECK(r.next.scheduled && r.next.at == 600000);
    CHECK(!tick(599).long_press);
    r = tick(600);
    CHECK(r.long_press && !r.next.scheduled);
    NEAR(r.x, 10.5);
    CHECK(!tick(700).long_press && !up(1, 710, 30, 10).swipe);

    down(1, 1000, 10, 10);                              /* one row or two columns away is still there */
    CHECK(move(1, 1010, 12, 10).next.scheduled);
    CHECK(!move(1, 1020, 13, 10).next.scheduled);
    CHECK(!move(1, 1030, 10, 10).next.scheduled && !tick(9000).long_press);
    up(1, 9000, 10, 10);

    options.long_press_us = 50000;
    options.still_rows = 5;
    down(1, 10000, 10, 10);
    move(1, 10010, 14, 10);
    CHECK(tick(10050).long_press);
    up(1, 10060, 14, 10);
    options.no_long_press = true;
    CHECK(!down(1, 11000, 10, 10).next.scheduled && !tick(20000).long_press);
}

static ArgandSwipe stroke(int32_t x, int32_t y, ArgandTimeUs ms)
{
    down(1, 100000, 50, 50);
    move(1, 100000 + ms / 2, 50 + x / 2, 50 + y / 2);
    return up(1, 100000 + ms, 50 + x, 50 + y).swipe;
}
static void swipes(void)
{
    begin();
    CHECK(stroke(-8, 0, 200) == ARGAND_SWIPE_LEFT && stroke(8, 1, 200) == ARGAND_SWIPE_RIGHT);
    CHECK(stroke(2, -4, 200) == ARGAND_SWIPE_UP && stroke(-2, 4, 300) == ARGAND_SWIPE_DOWN);
    CHECK(!stroke(7, 3, 200) && !stroke(20, 0, 301));
    options.swipe_us = 1000000; options.swipe_rows = 10;
    CHECK(!stroke(19, 0, 400) && stroke(20, 0, 400) == ARGAND_SWIPE_RIGHT);
    options.no_swipe = true;
    CHECK(!stroke(40, 0, 100));
}

static void who(void)
{
    begin();
    for (kind = ARGAND_POINTER_UNKNOWN; kind <= ARGAND_POINTER_PEN; ++kind) {
        const bool finger = kind >= ARGAND_POINTER_FINGER;
        options.mouse = false;
        CHECK(down(1, 0, 1, 1).count == finger);
        up(1, 1, 1, 1);
        options.mouse = true;
        CHECK(down(1, 0, 1, 1).count == 1);
        CHECK(up(1, 1, 1, 1).count == 0);
    }
}

static void switched_off(void)
{
    begin();
    options.no_pan = options.no_pinch = options.no_turn = true;
    down(1, 0, 10, 10); down(2, 0, 20, 10);
    CHECK(still(move(2, 5, 40, 20)));
    options.no_turn = false;                            /* changed while the fingers are down */
    const ArgandFingersReport r = move(2, 6, 20, 10);
    CHECK(r.turn != 0 && r.pinch == 1 && !r.pan_x);
}

static void refused(void)
{
    begin();
    ArgandFingersReport r;
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .button = 1, .pressed = 1, .has_position = true, .kind = ARGAND_POINTER_FINGER}};
    CHECK(argand_fingers_event(NULL, NULL, &event, &r) && argand_fingers_event(&fingers, NULL, NULL, &r) && argand_fingers_event(&fingers, NULL, &event, NULL));
    CHECK(argand_fingers_tick(NULL, NULL, 0, &r) && argand_fingers_tick(&fingers, NULL, 0, NULL));
    const double bad[] = {-1, NAN, INFINITY};
    for (size_t i = 0; i < 3; ++i) {
        const ArgandFingersOptions wrong[] = {{.still_rows = bad[i]}, {.swipe_rows = bad[i]}, {.cell_aspect = bad[i]}};
        for (size_t k = 0; k < 3; ++k) {
            CHECK(argand_fingers_event(&fingers, &wrong[k], &event, &r) == ARGAND_RESULT_INVALID_ARGUMENT);
            CHECK(argand_fingers_tick(&fingers, &wrong[k], 0, &r) == ARGAND_RESULT_INVALID_ARGUMENT);
        }
    }
    const ArgandEvent good = event;
#define REFUSED(field, value) do { event = good; event.data.pointer.field = (value); \
        CHECK(argand_event_validate(&event) == ARGAND_RESULT_INVALID_ARGUMENT); \
        CHECK(argand_fingers_event(&fingers, NULL, &event, &r) == ARGAND_RESULT_INVALID_ARGUMENT); } while (0)
    REFUSED(kind, (ArgandPointerKind)4);
    REFUSED(pressure, 1.01f); REFUSED(pressure, -.01f); REFUSED(pressure, NAN);
    REFUSED(dx, NAN); REFUSED(dy, INFINITY); REFUSED(dx, 65537.f);
    CHECK(!fingers.count);

    /* The eleventh finger is not kept, and says so by the count; none is lost by it. */
    for (uint32_t i = 1; i <= ARGAND_FINGERS_LIMIT + 1; ++i) r = down(i, 0, (int32_t)i, 0);
    CHECK(r.count == ARGAND_FINGERS_LIMIT);
    CHECK(up(ARGAND_FINGERS_LIMIT + 1, 1, 11, 0).count == ARGAND_FINGERS_LIMIT);
    event = (ArgandEvent){.kind = ARGAND_EVENT_HOST_CANCEL, .data.reason = ARGAND_CANCEL_HOST};
    CHECK(argand_fingers_event(&fingers, NULL, &event, &r) == ARGAND_RESULT_OK && !r.count);
    CHECK(up(1, 1, 1, 0).count == 0);                   /* the release of a finger nobody has */
}

/* The parts of a program: two sliders and a button, one row each, under several fingers. */
static ArgandTree *tree;
static ArgandNodeId low, high, button;

static void touch(ArgandEventKind what, ArgandPointerId id, int32_t x, int32_t y)
{
    const ArgandEvent event = {.kind = what, .data.pointer = {.id = id, .position = {x, y}, .has_position = true, .kind = kind,
        .button = what == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
        .pressed = what == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY}};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &result) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && argand_tree_publish(tree, (ArgandCellSize){21, 3}) == ARGAND_RESULT_OK);
}
static void cancel(ArgandPointerId id)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_CANCEL, .data.pointer_cancel = {id, ARGAND_CANCEL_HOST}};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &result) == ARGAND_RESULT_OK);
}
static uint32_t activations(void)
{
    uint32_t count = 0;
    ArgandIntentView view;
    ArgandControlEvent event;
    for (; argand_tree_peek_intent(tree, &view); argand_tree_pop_intent(tree))
        if (view.source.slot == button.slot && argand_control_event_decode(view, &event) == ARGAND_RESULT_OK && event.kind == ARGAND_CONTROL_ACTIVATED) ++count;
    return count;
}
static uint32_t dragged(ArgandNodeId slider, double *value)
{
    ArgandSliderState state;
    CHECK(argand_slider_get(tree, slider, &state) == ARGAND_RESULT_OK);
    *value = state.value;
    return state.dragged;
}
static bool pressed(void)
{
    bool is;
    CHECK(argand_button_pressed(tree, button, &is) == ARGAND_RESULT_OK);
    return is;
}

static void several_parts(void)
{
    static const ArgandMountOptions interactive = {.enabled = true, .focusable = true, .hit_testable = true};
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.grow_columns = true}};
    const ArgandSliderOptions slider = {.maximum = 20};
    ArgandNodeId box;
    double a, b;
    begin();
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &column, &box) == ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(tree, box, interactive, &slider, &low) == ARGAND_RESULT_OK && argand_slider_mount(tree, box, interactive, &slider, &high) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree, box, interactive, (ArgandByteView){"Go", 2}, NULL, &button) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){21, 3}) == ARGAND_RESULT_OK);

    /* Two fingers on two sliders move both, and a third presses the button meanwhile. */
    touch(ARGAND_EVENT_POINTER_DOWN, 1, 2, 0);
    touch(ARGAND_EVENT_POINTER_DOWN, 2, 15, 1);
    touch(ARGAND_EVENT_POINTER_MOVE, 1, 6, 0);
    touch(ARGAND_EVENT_POINTER_MOVE, 2, 11, 1);
    CHECK(dragged(low, &a) && dragged(high, &b) && a == 6 && b == 11);
    touch(ARGAND_EVENT_POINTER_DOWN, 3, 1, 2);
    CHECK(pressed());
    touch(ARGAND_EVENT_POINTER_MOVE, 1, 7, 0);
    CHECK(pressed() && dragged(low, &a) && a == 7);
    touch(ARGAND_EVENT_POINTER_UP, 3, 1, 2);
    CHECK(activations() == 1);
    touch(ARGAND_EVENT_POINTER_UP, 1, 7, 0);
    CHECK(!dragged(low, &a) && dragged(high, &b));
    touch(ARGAND_EVENT_POINTER_UP, 2, 11, 1);
    CHECK(!dragged(high, &b));

    /* A button held by a finger stays held when another goes down on a slider. */
    touch(ARGAND_EVENT_POINTER_DOWN, 1, 1, 2);
    touch(ARGAND_EVENT_POINTER_DOWN, 2, 3, 0);
    CHECK(pressed());
    touch(ARGAND_EVENT_POINTER_UP, 1, 1, 2);
    touch(ARGAND_EVENT_POINTER_UP, 2, 3, 0);
    CHECK(activations() == 1);

    /* Two fingers on one button are one press, and the last one up ends it, whichever that is. */
    for (ArgandPointerId last = 1; last <= 2; ++last) {
        touch(ARGAND_EVENT_POINTER_DOWN, 1, 1, 2);
        touch(ARGAND_EVENT_POINTER_DOWN, 2, 2, 2);
        touch(ARGAND_EVENT_POINTER_UP, 3 - last, 1, 2);
        CHECK(pressed() && !activations());
        touch(ARGAND_EVENT_POINTER_UP, last, 1, 2);
        CHECK(!pressed() && activations() == 1);
    }
    /* One that the system takes away leaves the press to the other; when both are gone there was none. */
    touch(ARGAND_EVENT_POINTER_DOWN, 1, 1, 2);
    touch(ARGAND_EVENT_POINTER_DOWN, 2, 2, 2);
    cancel(1);
    CHECK(pressed());
    cancel(2);
    CHECK(!pressed() && !activations());
    /* More fingers than the button counts. */
    for (ArgandPointerId id = 1; id <= 9; ++id) touch(ARGAND_EVENT_POINTER_DOWN, id, 1, 2);
    for (ArgandPointerId id = 9; id >= 1; --id) touch(ARGAND_EVENT_POINTER_UP, id, 1, 2);
    CHECK(!pressed() && activations() == 1);

    /* Two mice are as before: a press elsewhere takes the focus and ends the drag. */
    kind = ARGAND_POINTER_MOUSE;
    touch(ARGAND_EVENT_POINTER_DOWN, 1, 2, 0);
    touch(ARGAND_EVENT_POINTER_DOWN, 2, 15, 1);
    CHECK(!dragged(low, &a) && dragged(high, &b));
    argand_tree_destroy(tree);
}

/* A component that sleeps, and what an event's reply does about it. */
typedef struct Sleeper { ArgandDeadline from_event, from_update; ArgandTimeUs updated; unsigned updates; ArgandResult answer; } Sleeper;
static ArgandResult sleeper_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *preferred)
{
    (void)state; (void)context; (void)limits;
    *preferred = (ArgandCellSize){21, 3};
    return ARGAND_RESULT_OK;
}
static ArgandResult sleeper_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size) { (void)state; (void)context; (void)size; return ARGAND_RESULT_OK; }
static ArgandResult sleeper_paint(const void *state, ArgandPaintContext *context, ArgandCellSize size) { (void)state; (void)context; (void)size; return ARGAND_RESULT_OK; }
static ArgandResult sleeper_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const Sleeper *s = state;
    (void)context; (void)event;
    reply->next = s->from_event;
    return s->answer;
}
static ArgandResult sleeper_update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Sleeper *s = state;
    s->updated = info.now;
    ++s->updates;
    reply->next = s->from_update;
    return ARGAND_RESULT_OK;
}
static ArgandTimeUs due(void) { const ArgandDeadline next = argand_tree_next_update(tree); return next.scheduled ? next.at : 0; }
static void at(ArgandTimeUs now) { CHECK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK); }
static ArgandResult ping(ArgandTimeUs now)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_MOVE, .at = now, .data.pointer = {.id = 1, .position = {1, 1}, .has_position = true}};
    ArgandDispatchResult result;
    return argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &result);
}

static void an_event_wakes(void)
{
    static const ArgandComponentOps ops = {.measure = sleeper_measure, .layout = sleeper_layout, .paint = sleeper_paint, .event = sleeper_event, .update = sleeper_update};
    Sleeper s = {0};
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &s, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){21, 3}) == ARGAND_RESULT_OK);
    at(1);
    CHECK(s.updates == 1 && !due());
    CHECK(ping(10) == ARGAND_RESULT_OK && !due());                          /* names no time: sleeps on */
    s.from_event = (ArgandDeadline){true, 100};
    CHECK(ping(20) == ARGAND_RESULT_OK && due() == 100);
    s.from_event.at = 200;
    CHECK(ping(30) == ARGAND_RESULT_OK && due() == 100);                    /* the earlier one counts */
    s.from_event.at = 60;
    CHECK(ping(40) == ARGAND_RESULT_OK && due() == 60);
    s.from_event = (ArgandDeadline){0};
    CHECK(ping(50) == ARGAND_RESULT_OK && due() == 60);                     /* none takes nothing back */
    at(59);
    CHECK(s.updates == 1);
    s.from_update = (ArgandDeadline){true, 500};
    at(60);
    CHECK(s.updates == 2 && s.updated == 60 && due() == 500);               /* then the update says when */
    s.from_event = (ArgandDeadline){true, 5};
    CHECK(ping(70) == ARGAND_RESULT_OK);
    s.from_update = (ArgandDeadline){0};
    at(70);
    CHECK(s.updates == 3 && s.updated == 70 && !due());                     /* past is the next tick */
    s.from_event.at = 90;
    s.answer = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    CHECK(ping(80) != ARGAND_RESULT_OK && !due());                          /* a callback that fails names none */
    argand_tree_destroy(tree);
}

/* ---- which finger is which pointer in a window (src/host_points.h) ---- */

static ArgandHostPoints points;
static char glass[ARGAND_HOST_POINTS + 1];         /* what a window system would call its touches */

static ArgandHostPoint *on_glass(int finger, ArgandEventKind what)
{
    const ArgandHostTouch now = {&glass[finger], what, true, finger == 0};
    return argand_host_point_of(&points, &now);
}
/* A press all the way: from the window to the queue, and from there to a tree that takes it. */
static ArgandHostPoint *finger_down(int finger)
{
    ArgandHostPoint *point = on_glass(finger, ARGAND_EVENT_POINTER_DOWN);
    CHECK(point && argand_host_point_is_finger(&points, point));
    argand_host_point_queued(&points, point, ARGAND_EVENT_POINTER_DOWN, true);
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = point->id, .button = ARGAND_BUTTON_PRIMARY}};
    CHECK(argand_host_point_presses(&points, point, event.kind, &event.data.pointer) && event.data.pointer.pressed == ARGAND_BUTTON_PRIMARY);
    argand_host_point_told(&points, point, &event, true);
    CHECK(argand_host_point_held(point));
    return point;
}
/* Its release delivered: whether the tree is told of it. */
static bool finger_up(ArgandPointerId id)
{
    ArgandHostPoint *point = argand_host_point_with(&points, id);
    CHECK(point);
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_UP, .data.pointer = {.id = id, .button = ARGAND_BUTTON_PRIMARY}};
    if (!argand_host_point_presses(&points, point, event.kind, &event.data.pointer)) return false;
    CHECK(!event.data.pointer.pressed);
    argand_host_point_told(&points, point, &event, false);
    return true;
}
static size_t free_places(void)
{
    size_t n = 0;
    for (size_t i = 1; i < ARGAND_HOST_POINTS; ++i) n += !points.at[i].id && !points.at[i].touch && !argand_host_point_held(&points.at[i]);
    return n;
}

static void window_two_at_once(void)
{
    argand_host_points_start(&points, 70);
    CHECK(argand_host_point_with(&points, 70) == &points.at[0] && !argand_host_point_with(&points, 0) && !argand_host_point_with(&points, 71));
    const ArgandPointerId one = finger_down(1)->id, two = finger_down(2)->id;
    CHECK(one == 71 && two == 72 && free_places() == ARGAND_FINGERS_LIMIT - 2);
    CHECK(on_glass(1, ARGAND_EVENT_POINTER_MOVE)->id == one && on_glass(2, ARGAND_EVENT_POINTER_MOVE)->id == two);
    CHECK(!on_glass(3, ARGAND_EVENT_POINTER_MOVE) && !on_glass(3, ARGAND_EVENT_POINTER_UP));           /* nobody saw it go down */
    /* The first is lifted and its touch is given to a new finger, before its release is delivered. */
    argand_host_point_queued(&points, on_glass(1, ARGAND_EVENT_POINTER_UP), ARGAND_EVENT_POINTER_UP, true);
    CHECK(!on_glass(1, ARGAND_EVENT_POINTER_MOVE));
    const ArgandPointerId three = finger_down(1)->id;
    CHECK(three == 73 && finger_up(one) && !argand_host_point_with(&points, one));
    CHECK(argand_host_point_held(argand_host_point_with(&points, two)) && argand_host_point_held(argand_host_point_with(&points, three)));
    CHECK(finger_up(two) && finger_up(three) && free_places() == ARGAND_FINGERS_LIMIT);
    /* One more than there is room for is nobody's, and takes no number. */
    for (int i = 1; i <= ARGAND_FINGERS_LIMIT; ++i) CHECK(finger_down(i)->id == (ArgandPointerId)(73 + i));
    CHECK(!on_glass(0, ARGAND_EVENT_POINTER_DOWN) && points.last == 73 + ARGAND_FINGERS_LIMIT);
    CHECK(finger_up(75) && finger_down(0)->id == 74 + ARGAND_FINGERS_LIMIT);
}

static void window_cancelled(void)
{
    argand_host_points_start(&points, 1);
    ArgandHostPoint *one = finger_down(1), *two = finger_down(2);
    const ArgandPointerId id = one->id;
    argand_host_point_queued(&points, on_glass(1, ARGAND_EVENT_POINTER_CANCEL), ARGAND_EVENT_POINTER_CANCEL, true);
    CHECK(!on_glass(1, ARGAND_EVENT_POINTER_UP) && argand_host_point_with(&points, id) == one);     /* known by its number till it is told */
    CHECK(argand_host_point_cancel(&points, one) && !argand_host_point_with(&points, id) && argand_host_point_held(two));
    /* One whose press was never delivered is gone without a word to the tree. */
    ArgandHostPoint *waits = on_glass(3, ARGAND_EVENT_POINTER_DOWN);
    CHECK(!argand_host_point_held(waits) && !argand_host_point_cancel(&points, waits) && free_places() == ARGAND_FINGERS_LIMIT - 1);
    /* The window's own pointer lets go and stays. */
    points.at[0].buttons = ARGAND_BUTTON_PRIMARY;
    CHECK(argand_host_point_cancel(&points, &points.at[0]) && points.at[0].id == 1 && !argand_host_point_held(&points.at[0]));
    /* The tree let go by itself: the release is not told, and the finger is gone with it. */
    argand_host_point_lost(two, true);
    CHECK(argand_host_point_held(two));
    argand_host_point_lost(two, false);
    CHECK(!argand_host_point_held(two) && !finger_up(two->id) && free_places() == ARGAND_FINGERS_LIMIT);
}

static void window_refused(void)
{
    argand_host_points_start(&points, 1);
    for (int i = 0; i < 3 * ARGAND_FINGERS_LIMIT; ++i) {
        argand_host_point_queued(&points, on_glass(1, ARGAND_EVENT_POINTER_DOWN), ARGAND_EVENT_POINTER_DOWN, false);
        CHECK(free_places() == ARGAND_FINGERS_LIMIT && !on_glass(1, ARGAND_EVENT_POINTER_UP));
    }
    argand_host_point_queued(&points, &points.at[0], ARGAND_EVENT_POINTER_DOWN, false);
    CHECK(points.at[0].id == 1);
    /* A button that is held is not pressed again, and a move says what is held. */
    ArgandHostPoint *own = &points.at[0];
    ArgandPointerInput input = {.button = ARGAND_BUTTON_SECONDARY};
    own->buttons = ARGAND_BUTTON_PRIMARY;
    CHECK(argand_host_point_presses(&points, own, ARGAND_EVENT_POINTER_DOWN, &input) && input.pressed == (ARGAND_BUTTON_PRIMARY | ARGAND_BUTTON_SECONDARY));
    own->buttons = input.pressed;
    CHECK(!argand_host_point_presses(&points, own, ARGAND_EVENT_POINTER_DOWN, &input));
    CHECK(argand_host_point_presses(&points, own, ARGAND_EVENT_POINTER_MOVE, &input) && input.pressed == own->buttons);
    CHECK(argand_host_point_presses(&points, own, ARGAND_EVENT_POINTER_UP, &input) && input.pressed == ARGAND_BUTTON_PRIMARY);
}

static void window_mouse_from_touch(void)
{
    argand_host_points_start(&points, 1);
    ArgandHostTouch now = {&glass[1], ARGAND_EVENT_POINTER_DOWN, false, true};
    CHECK(argand_host_point_of(&points, &now) == &points.at[0]);
    now.as_mouse = false;                           /* the second finger, where the window has one pointer */
    CHECK(!argand_host_point_of(&points, &now) && free_places() == ARGAND_FINGERS_LIMIT);
    CHECK(argand_host_point_kind(&points.at[0], false, false) == ARGAND_POINTER_MOUSE && argand_host_point_kind(&points.at[0], false, true) == ARGAND_POINTER_PEN);
    CHECK(argand_host_point_kind(&points.at[0], true, false) == ARGAND_POINTER_FINGER);
    CHECK(argand_host_point_kind(on_glass(1, ARGAND_EVENT_POINTER_DOWN), false, true) == ARGAND_POINTER_FINGER);
    const double axes[3] = {1, 2, 0.5};
    CHECK(argand_host_point_axis(axes, 3, 2) == 0.5 && argand_host_point_axis(axes, 2, 2) == 0 && argand_host_point_axis(NULL, 3, 2) == 0);
    CHECK(argand_host_point_pressure(ARGAND_POINTER_MOUSE, 0.5) == 0 && argand_host_point_pressure(ARGAND_POINTER_FINGER, 0.5) == 0.5f);
    CHECK(argand_host_point_pressure(ARGAND_POINTER_PEN, 7) == 1 && argand_host_point_pressure(ARGAND_POINTER_PEN, -1) == 0 && argand_host_point_pressure(ARGAND_POINTER_PEN, NAN) == 0);
}

static void window_its_way(void)
{
    argand_host_points_start(&points, 1);
    ArgandEvent first = {.kind = ARGAND_EVENT_POINTER_MOVE, .data.pointer.id = 1}, next = first, other = first;
    argand_host_point_went(&points.at[0], 100, 100, 10, 20, &first.data.pointer);
    CHECK(!first.data.pointer.dx && !first.data.pointer.dy);                /* nobody knows where it was */
    argand_host_point_went(&points.at[0], 105, 90, 10, 20, &first.data.pointer);
    NEAR(first.data.pointer.dx, 0.5); NEAR(first.data.pointer.dy, -0.5);
    argand_host_point_went(&points.at[0], 125, 100, 10, 20, &next.data.pointer);
    next.data.pointer.position = (ArgandCellPoint){12, 5};
    CHECK(argand_host_moves_join(&first, &next) && first.data.pointer.position.x == 12);
    NEAR(first.data.pointer.dx, 2.5); NEAR(first.data.pointer.dy, 0);
    argand_host_point_went(&points.at[0], 1e300, 100, 10, 20, &other.data.pointer);
    CHECK(!other.data.pointer.dx);
    other.data.pointer.id = 2;
    CHECK(!argand_host_moves_join(&first, &other));                         /* another's way is its own */
    other = first;
    other.kind = ARGAND_EVENT_POINTER_UP;
    CHECK(!argand_host_moves_join(&first, &other) && !argand_host_moves_join(&other, &first));
}

int main(void)
{
    several_parts();
    an_event_wakes();
    two_fingers();
    parts_of_a_cell();
    on_one_spot();
    long_press();
    swipes();
    who();
    switched_off();
    refused();
    window_two_at_once();
    window_cancelled();
    window_refused();
    window_mouse_from_touch();
    window_its_way();
    return 0;
}
