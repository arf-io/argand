#ifndef ARGAND_HOST_POINTS_H
#define ARGAND_HOST_POINTS_H

/* Which pointer is which in a window: its own, and every finger on it while that is down. This decides and calls nothing
 * of a window system, so that it is tested with plain events (tests/consumer/fingers.c); the host only passes on. */
#include <argand/fingers.h>

#include <math.h>
#include <stddef.h>

typedef struct ArgandHostPoint {
    ArgandPointerId id;         /* zero: free */
    const void *touch;          /* what the window system calls the finger, until its last event is queued */
    uint32_t buttons;           /* buttons the tree holds for it */
    bool had_capture;
    double x, y;                /* where it was last, for its way; no number before that */
} ArgandHostPoint;

enum { ARGAND_HOST_POINTS = 1 + ARGAND_FINGERS_LIMIT };

/* The first is the window's own pointer, the others are fingers. */
typedef struct ArgandHostPoints {
    ArgandHostPoint at[ARGAND_HOST_POINTS];
    ArgandPointerId last;       /* the last number given to a finger */
} ArgandHostPoints;

typedef struct ArgandHostTouch {
    const void *touch;
    ArgandEventKind kind;       /* down, move, up or cancel */
    bool fingers;               /* each finger is a pointer of its own */
    bool as_mouse;              /* the window system lets this touch stand for the mouse */
} ArgandHostTouch;

static inline void argand_host_points_start(ArgandHostPoints *points, ArgandPointerId own)
{
    *points = (ArgandHostPoints){.at[0] = {.id = own, .x = NAN, .y = NAN}, .last = own};
}

static inline bool argand_host_point_is_finger(const ArgandHostPoints *points, const ArgandHostPoint *point)
{
    return point != &points->at[0];
}

static inline void argand_host_point_free(const ArgandHostPoints *points, ArgandHostPoint *point)
{
    if (argand_host_point_is_finger(points, point)) *point = (ArgandHostPoint){0};
}

/* The pointer with a number; NULL for a finger that is no more. */
static inline ArgandHostPoint *argand_host_point_with(ArgandHostPoints *points, ArgandPointerId id)
{
    for (size_t i = 0; id && i < ARGAND_HOST_POINTS; ++i)
        if (points->at[i].id == id) return &points->at[i];
    return NULL;
}

/* The pointer a touch is: its own, a new one when it begins, or the window's. NULL: it is nobody's and is left alone. */
static inline ArgandHostPoint *argand_host_point_of(ArgandHostPoints *points, const ArgandHostTouch *touch)
{
    if (!touch->fingers) return touch->as_mouse ? &points->at[0] : NULL;
    const bool begins = touch->kind == ARGAND_EVENT_POINTER_DOWN;
    ArgandHostPoint *room = NULL;
    for (size_t i = 1; i < ARGAND_HOST_POINTS; ++i) {
        ArgandHostPoint *point = &points->at[i];
        if (point->id && point->touch == touch->touch && !begins) return point;
        if (!point->id && !room) room = point;
    }
    if (!begins || !room) return NULL;
    *room = (ArgandHostPoint){.id = ++points->last, .touch = touch->touch, .x = NAN, .y = NAN};
    return room;
}

static inline ArgandPointerKind argand_host_point_kind(const ArgandHostPoint *point, bool touchscreen, bool pen)
{
    return point->touch || touchscreen ? ARGAND_POINTER_FINGER : pen ? ARGAND_POINTER_PEN : ARGAND_POINTER_MOUSE;
}

/* One of the axes that the window system says an event has, or 0. An event can have none at all, whatever it says of them:
 * each touch on Wayland, and each move that GTK makes up when a window is laid out anew. */
static inline double argand_host_point_axis(const double *axes, unsigned count, unsigned which)
{
    return axes && which < count ? axes[which] : 0;
}

/* How hard it is pressed, from 0 to 1. A mouse does not say, and no number is no pressure. */
static inline float argand_host_point_pressure(ArgandPointerKind kind, double pressure)
{
    return kind == ARGAND_POINTER_MOUSE || !(pressure > 0) ? 0 : pressure > 1 ? 1 : (float)pressure;
}

/* It is at x, y now: how far that is from where it was, in cells. */
static inline void argand_host_point_went(ArgandHostPoint *point, double x, double y, double cell_w, double cell_h, ArgandPointerInput *input)
{
    const double dx = (x - point->x) / cell_w, dy = (y - point->y) / cell_h;
    if (fabs(dx) <= 65536 && fabs(dy) <= 65536) {       /* no number is no way */
        input->dx = (float)dx;
        input->dy = (float)dy;
    }
    point->x = x;
    point->y = y;
}

/* A move that follows another of the same pointer in the queue takes its place, and its way is that of both. */
static inline bool argand_host_moves_join(ArgandEvent *last, const ArgandEvent *next)
{
    if (last->kind != ARGAND_EVENT_POINTER_MOVE || next->kind != ARGAND_EVENT_POINTER_MOVE || last->data.pointer.id != next->data.pointer.id)
        return false;
    const float dx = last->data.pointer.dx, dy = last->data.pointer.dy;
    *last = *next;
    last->data.pointer.dx += dx;
    last->data.pointer.dy += dy;
    return true;
}

/* An event of it went to the queue, or was refused there. A finger whose press was refused was never down; one that was
 * lifted or cancelled is no longer known by its touch, which the window system may give to another. */
static inline void argand_host_point_queued(const ArgandHostPoints *points, ArgandHostPoint *point, ArgandEventKind kind, bool kept)
{
    if (!argand_host_point_is_finger(points, point)) return;
    if (kind == ARGAND_EVENT_POINTER_UP || kind == ARGAND_EVENT_POINTER_CANCEL) point->touch = NULL;
    if (kind == ARGAND_EVENT_POINTER_DOWN && !kept) argand_host_point_free(points, point);
}

/* Before an event is delivered: which buttons are down with it. False: it is not, for it is the release of a press the
 * tree no longer holds (a cancelled one), or a second press of a button that is held. */
static inline bool argand_host_point_presses(const ArgandHostPoints *points, ArgandHostPoint *point, ArgandEventKind kind, ArgandPointerInput *input)
{
    if (kind == ARGAND_EVENT_POINTER_DOWN) {
        if (point->buttons & input->button) return false;
        input->pressed = point->buttons | input->button;
    } else if (kind == ARGAND_EVENT_POINTER_UP) {
        if (!(point->buttons & input->button)) {
            argand_host_point_free(points, point);
            return false;
        }
        input->pressed = point->buttons & ~input->button;
    } else input->pressed = point->buttons;
    return true;
}

/* After it was delivered. captured: the tree holds this pointer now. */
static inline void argand_host_point_told(const ArgandHostPoints *points, ArgandHostPoint *point, const ArgandEvent *event, bool captured)
{
    point->buttons = event->data.pointer.pressed;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) point->had_capture = captured;
    if (!point->buttons) point->had_capture = false;
    if (event->kind == ARGAND_EVENT_POINTER_UP) argand_host_point_free(points, point);
}

/* The tree let go of a press by itself. */
static inline void argand_host_point_lost(ArgandHostPoint *point, bool captured)
{
    if (!point->had_capture || !point->buttons || captured) return;
    point->buttons = 0;
    point->had_capture = false;
}

static inline bool argand_host_point_held(const ArgandHostPoint *point) { return point->buttons || point->had_capture; }

/* Nothing of it is held from now on, and a finger is no more. True: the tree has to be told. */
static inline bool argand_host_point_cancel(const ArgandHostPoints *points, ArgandHostPoint *point)
{
    const bool held = argand_host_point_held(point);
    point->buttons = 0;
    point->had_capture = false;
    argand_host_point_free(points, point);
    return held;
}

#endif
