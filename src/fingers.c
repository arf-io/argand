#include <argand/fingers.h>

#include "argand_math.h"

#include <math.h>
#include <string.h>

/* Closer together than this, in columns, two fingers have no direction from one to the other. */
#define TOGETHER 0.5

static double or_default(double value, double standard) { return value > 0 ? value : standard; }

static ArgandResult read_options(const ArgandFingersOptions *given, ArgandFingersOptions *o)
{
    *o = given ? *given : (ArgandFingersOptions){0};
    const double numbers[] = {o->still_rows, o->swipe_rows, o->cell_aspect};
    for (size_t i = 0; i < sizeof numbers / sizeof numbers[0]; ++i)
        if (!isfinite(numbers[i]) || numbers[i] < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    o->still_rows = or_default(o->still_rows, 1);
    o->swipe_rows = or_default(o->swipe_rows, 4);
    o->cell_aspect = or_default(o->cell_aspect, 2);
    if (!o->long_press_us) o->long_press_us = 500000;
    if (!o->swipe_us) o->swipe_us = 300000;
    return ARGAND_RESULT_OK;
}

static bool finger_like(const ArgandPointerInput *p, const ArgandFingersOptions *o)
{
    return p->kind == ARGAND_POINTER_FINGER || p->kind == ARGAND_POINTER_PEN || o->mouse;
}

static ArgandFinger *find(ArgandFingers *f, ArgandPointerId id)
{
    for (uint32_t i = 0; i < f->count; ++i) if (f->finger[i].id == id) return &f->finger[i];
    return NULL;
}

/* Where the host said it is, to parts of a cell where it said how far it went. */
static void follow(ArgandFinger *finger, const ArgandPointerInput *p)
{
    finger->x += p->dx;
    finger->y += p->dy;
    if (!p->has_position) return;
    const bool parts = p->dx != 0 || p->dy != 0;
    if (floor(finger->x) != p->position.x) finger->x = !parts ? p->position.x + 0.5 : finger->x < p->position.x ? p->position.x : p->position.x + 0.999;
    if (floor(finger->y) != p->position.y) finger->y = !parts ? p->position.y + 0.5 : finger->y < p->position.y ? p->position.y : p->position.y + 0.999;
}

static void middle(const ArgandFingers *f, double *x, double *y)
{
    *x = *y = 0;
    for (uint32_t i = 0; i < f->count; ++i) { *x += f->finger[i].x / f->count; *y += f->finger[i].y / f->count; }
}

static double wandered(const ArgandFinger *finger, double aspect)
{
    return argand_hypot((finger->x - finger->from_x) / aspect, finger->y - finger->from_y);
}

/* What the same fingers did between two moments. */
static void compare(const ArgandFingers *before, const ArgandFingers *after, const ArgandFingersOptions *o, ArgandFingersReport *r)
{
    double ax, ay, bx, by, near = 0, far = 0, cross = 0, dot = 0;
    middle(before, &ax, &ay);
    middle(after, &bx, &by);
    for (uint32_t i = 0; i < after->count; ++i) {
        const double ux = before->finger[i].x - ax, uy = (before->finger[i].y - ay) * o->cell_aspect;
        const double vx = after->finger[i].x - bx, vy = (after->finger[i].y - by) * o->cell_aspect;
        near += ux * ux + uy * uy;
        far += vx * vx + vy * vy;
        cross += ux * vy - uy * vx;
        dot += ux * vx + uy * vy;
    }
    if (!o->no_pan) { r->pan_x = bx - ax; r->pan_y = by - ay; }
    const double least = TOGETHER * TOGETHER / 4 * after->count;
    if (near < least || far < least) return;
    if (!o->no_pinch) r->pinch = sqrt(far / near);
    if (!o->no_turn && (cross != 0 || dot != 0)) r->turn = argand_atan2(cross, dot);
}

/* A long press that is due, or when it will be. */
static void press(ArgandFingers *f, const ArgandFingersOptions *o, ArgandTimeUs now, ArgandFingersReport *r)
{
    if (o->no_long_press || f->count != 1 || f->together || f->pressed || f->moved) return;
    const ArgandTimeUs since = f->finger[0].since;
    const ArgandTimeUs due = since > UINT64_MAX - o->long_press_us ? UINT64_MAX : since + o->long_press_us;
    if (now >= due) f->pressed = r->long_press = true;
    else r->next = (ArgandDeadline){.scheduled = true, .at = due};
}

static ArgandSwipe swiped(const ArgandFingers *f, const ArgandFingersOptions *o, ArgandTimeUs now)
{
    const ArgandFinger *finger = &f->finger[0];
    if (o->no_swipe || f->count != 1 || f->together || f->pressed || now < finger->since || now - finger->since > o->swipe_us) return ARGAND_SWIPE_NONE;
    const double x = (finger->x - finger->from_x) / o->cell_aspect, y = finger->y - finger->from_y;
    if (fabs(x) < o->swipe_rows && fabs(y) < o->swipe_rows) return ARGAND_SWIPE_NONE;
    return fabs(x) > fabs(y) ? x < 0 ? ARGAND_SWIPE_LEFT : ARGAND_SWIPE_RIGHT : y < 0 ? ARGAND_SWIPE_UP : ARGAND_SWIPE_DOWN;
}

static void leave(ArgandFingers *f, ArgandFinger *finger)
{
    const uint32_t at = (uint32_t)(finger - f->finger);
    memmove(finger, finger + 1, (f->count - at - 1) * sizeof *finger);
    if (!--f->count) *f = (ArgandFingers){0};
}

ArgandResult argand_fingers_event(ArgandFingers *fingers, const ArgandFingersOptions *options, const ArgandEvent *event,
                                  ArgandFingersReport *report)
{
    ArgandFingersOptions o;
    if (!fingers || !event || !report || fingers->count > ARGAND_FINGERS_LIMIT) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = read_options(options, &o);
    if (result == ARGAND_RESULT_OK) result = argand_event_validate(event);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandFingersReport r = {.pinch = 1};
    bool placed = false;
    if (event->kind == ARGAND_EVENT_HOST_CANCEL) *fingers = (ArgandFingers){0};
    else if (event->kind == ARGAND_EVENT_POINTER_CANCEL) {
        ArgandFinger *gone = find(fingers, event->data.pointer_cancel.id);
        if (gone) leave(fingers, gone);
    } else if (event->kind >= ARGAND_EVENT_POINTER_DOWN && event->kind <= ARGAND_EVENT_POINTER_UP) {
        const ArgandPointerInput *p = &event->data.pointer;
        ArgandFinger *finger = find(fingers, p->id);
        const bool down = (p->pressed & ARGAND_BUTTON_PRIMARY) != 0;
        if (finger) {
            const ArgandFingers before = *fingers;
            follow(finger, p);
            fingers->moved = fingers->moved || wandered(finger, o.cell_aspect) > o.still_rows;
            if (fingers->count > 1) compare(&before, fingers, &o, &r);
            if (!down) {
                r.swipe = swiped(fingers, &o, event->at);
                middle(fingers, &r.x, &r.y);
                placed = fingers->count == 1;
                leave(fingers, finger);
            }
        } else if (event->kind == ARGAND_EVENT_POINTER_DOWN && down && p->has_position && finger_like(p, &o) &&
                   fingers->count < ARGAND_FINGERS_LIMIT) {
            fingers->finger[fingers->count++] = (ArgandFinger){.id = p->id, .x = p->position.x + 0.5, .y = p->position.y + 0.5,
                .from_x = p->position.x + 0.5, .from_y = p->position.y + 0.5, .since = event->at};
            if (fingers->count > 1) fingers->together = true;
        }
    }
    press(fingers, &o, event->at, &r);
    r.count = fingers->count;
    if (!placed) middle(fingers, &r.x, &r.y);
    *report = r;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_fingers_tick(ArgandFingers *fingers, const ArgandFingersOptions *options, ArgandTimeUs now,
                                 ArgandFingersReport *report)
{
    ArgandFingersOptions o;
    if (!fingers || !report || fingers->count > ARGAND_FINGERS_LIMIT) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = read_options(options, &o);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandFingersReport r = {.count = fingers->count, .pinch = 1};
    middle(fingers, &r.x, &r.y);
    press(fingers, &o, now, &r);
    *report = r;
    return ARGAND_RESULT_OK;
}
