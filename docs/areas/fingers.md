# Fingers and gestures

Two fingers pull a map wider, turn it and push it about. Two people hold two
sliders on one screen. A finger that rests opens a menu, and one that flicks
turns the page. Argand gives each finger a pointer of its own, and works out
what they mean together in the library, so it is the same in every host.

## Asking for them

| Host | How | What you get |
|---|---|---|
| Browser | `ArgandWebHostOptions.fingers` | Each finger, the mouse and the pen |
| GTK window | `ArgandGtkHostOptions.fingers` | Each finger, the mouse and the pen |
| App kit | `ArgandKitAppOptions.fingers` | Both of the above, and the website |
| Terminal, Windows console | | A finger arrives as the mouse does. No terminal tells more. |
| Your own host | A number of its own in `ArgandPointerInput.id` for each finger | Whatever you dispatch |

It is off until a program asks. A window or a browser is then one pointer:
the first finger is the mouse, and the others are left out.

A pointer then also says what it is:

- `kind`: `ARGAND_POINTER_MOUSE`, `ARGAND_POINTER_FINGER` or
  `ARGAND_POINTER_PEN`. `ARGAND_POINTER_UNKNOWN` is a host that cannot tell.
- `pressure`: how hard it is pressed, from 0 to 1. Zero means that the host
  does not know.
- `dx`, `dy`: how far it went since its last event, in cells and parts of one.
  When both are zero, go by the position.

When the system takes a finger away, for a gesture of its own or a call that
comes in, the finger is cancelled (`ARGAND_EVENT_POINTER_CANCEL`), as a lost
mouse is.

## Gestures

Keep an `ArgandFingers` in your component, capture each finger that goes down
on it, and hand over every event:

```c
static ArgandResult touch(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Map *map = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->capture = ARGAND_CAPTURE_TAKE;
    ArgandFingersReport did;
    const ArgandResult result = argand_fingers_event(&map->fingers, NULL, event, &did);
    if (result != ARGAND_RESULT_OK) return result;
    map->x += did.pan_x;
    map->y += did.pan_y;
    map->zoom *= did.pinch;
    map->angle += did.turn;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}
```

| Gesture | Fingers | In the report |
|---|---|---|
| Pan | two or more | `pan_x`, `pan_y`: how far the middle between them went |
| Pinch | two or more | `pinch`: how many times as far apart as before, 1 for no pinch |
| Turn | two or more | `turn`: radians about the middle, clockwise on the screen |
| Long press | one that stays where it is | `long_press`, once, while it is still down |
| Swipe | one that goes far and is up again soon | `swipe`, as it goes up |

`x`, `y` is the middle, so that a map can grow about the place that the
fingers hold. A finger that joins or leaves makes no jump. One finger alone
reports no pan: its own events say where it goes.

A long press happens while nothing else does, so somebody has to look at the
clock. Give the report's `next` to the event's reply (`reply->next = did.next`)
and to the update's, and call `argand_fingers_tick` in the update:

```c
static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Map *map = state;
    ArgandFingersReport did;
    const ArgandResult result = argand_fingers_tick(&map->fingers, NULL, info.now, &did);
    if (result != ARGAND_RESULT_OK) return result;
    if (did.long_press) open_menu(map, did.x, did.y);
    reply->next = did.next;
    return ARGAND_RESULT_OK;
}
```

A component whose update named no time sleeps until an event's reply names one;
invalidating it only paints it again. In Go that is `event.WakeAt`, in Python
`event.wake_at`, in TypeScript `event.wakeAt`; in Rust `reply.next`.

`ArgandFingersOptions` leaves gestures out and moves their bounds. Zero means:

| Option | Zero means |
|---|---|
| `no_pan`, `no_pinch`, `no_turn`, `no_long_press`, `no_swipe` | Every gesture is there |
| `mouse` | Only fingers and pens; set it, and the mouse's first button presses long and swipes too |
| `long_press_us`, `still_rows` | 500 ms, and it may wander by one row |
| `swipe_us`, `swipe_rows` | Within 300 ms, over at least four rows |
| `cell_aspect` | A cell is twice as tall as it is wide |

Ten fingers at once are kept. In Go, Python and Rust the same is `Fingers`,
and in TypeScript `sdk.createFingers()`.

## Several at once

Two fingers on two sliders move both. A mouse can hold one thing at a time: its
press on another part takes the focus, and what the last part held is let go.
A finger's press takes the focus too, but the other fingers keep what they
hold.

Two fingers on one button are one press. It counts when the last of them goes
up on the button.

## Scrolling and zooming with fingers

`argand_tree_set_finger_wheel` makes fingers scroll what lies under them, as the
wheel does. It can be changed while the program runs; fingers that are down go
on as they began, but scroll no more.

| `ArgandFingerWheel` | Choice | What fingers do |
|---|---|---|
| `scroll` | `ARGAND_FINGER_SCROLL_OFF` (zero) | Every finger is a pointer of its own, as before |
| | `ARGAND_FINGER_SCROLL_TWO` | Two scroll; one presses and drags |
| | `ARGAND_FINGER_SCROLL_ONE` | One scrolls lists and tables, where its press gives way; two scroll everywhere |
| `pinch` | `false` (zero) | Two fingers going apart zoom nothing |
| | `true` | They are the wheel with Control: a notch for each quarter wider or narrower |

What is shown goes with the fingers, cell for cell. Scrolling starts after one
row or two columns. The press is over then: its component gets a
`ARGAND_EVENT_POINTER_CANCEL`, and `ARGAND_EVENT_WHEEL` with `cells` set, which
says that `dx` and `dy` are cells and not notches.

The component that takes the capture says what its press does then:

| `ArgandEventReply.yield` | Gives way | In Argand |
|---|---|---|
| `ARGAND_PRESS_KEEPS` (zero) | Never | Sliders, scroll bars, split bars, buttons, windows, the colour picker |
| `ARGAND_PRESS_YIELDS_TWO` | To two fingers | The editor, text in a form, a terminal view, lanes |
| `ARGAND_PRESS_YIELDS` | To one as well | Tables, differences, and choices that do not all fit |

So one finger can move a slider while another scrolls a list. A mouse and a pen
never scroll this way, nor does a finger in a terminal, which says that it is a
mouse. A switch or a choice in a form changes as the finger comes down, also
when that finger goes on to scroll.

In Go the setting is `Tree.SetFingerWheel`, in Python `tree.finger_wheel`, in
Rust `Tree::set_finger_wheel` and in TypeScript `tree.fingerWheel`.

## Turning a 3D model

A mounted model view takes gestures by itself when `gestures` asks for them:
[a model view turned by hand](spatial.md). It keeps its fingers, also where
fingers scroll the parts beside it.

## A page that scrolls

On a website, one finger has to scroll the page. A stage of the site that is
set to `tap` stays the page's: a finger presses when it is lifted where it came
down, and its program gets one pointer. A stage without it gets every finger.

## Testing without a screen

A script of the app kit has fingers:

```
finger 1 down 10 5
finger 2 down 20 5
finger 2 move 30 5
finger 1 up 10 5
finger 2 gone
```

`gone` is a finger that the system took away. A fourth number after `down` or
`move` is the pressure.

Headers: `argand/fingers.h`, `argand/event.h`, `argand/component.h`, and one for each host. Tests:
`tests/consumer/fingers.c`, `tests/consumer/finger_wheel.c`, `tests/consumer/web_host.py`,
`apps/kit/test/fingers.c`, `site/test/pointers.test.mjs`.
