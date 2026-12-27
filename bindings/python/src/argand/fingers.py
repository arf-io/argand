"""Gestures: what the fingers on a component mean together.

    class Map(Component):
        def __init__(self):
            self.fingers = Fingers()

        def event(self, event):
            if event.kind == lib.ARGAND_EVENT_POINTER_DOWN:
                event.take_capture()
            report = self.fingers.event(event)
            self.scale *= report.pinch"""

from dataclasses import astuple, dataclass

from ._base import check
from .raw import ffi, lib


@dataclass(frozen=True)
class FingerWheel:
    """Whether fingers scroll and zoom as the wheel does. `scroll` is `lib.ARGAND_FINGER_SCROLL_OFF`, `_TWO` (two fingers
    scroll, and one presses and drags) or `_ONE` (one does where its press gives way, and two everywhere else). With
    `pinch` two fingers going apart or together are the wheel with Control. As it stands it is neither."""

    scroll: int = lib.ARGAND_FINGER_SCROLL_OFF
    pinch: bool = False

    def _native(self):
        return ffi.new("ArgandFingerWheel *", {"scroll": self.scroll, "pinch": self.pinch})[0]


@dataclass(frozen=True)
class FingersOptions:
    """Which gestures there are, and their bounds. As it stands it is every gesture, by fingers and pens; `mouse` lets the
    mouse's first button press long and swipe as well. A finger may wander `still_rows` (0: 1) and still press long, after
    `long_press_us` (0: 500 ms). A swipe is over within `swipe_us` (0: 300 ms) and goes at least `swipe_rows` (0: 4). A cell
    is `cell_aspect` times as tall as wide (0: 2)."""

    no_pan: bool = False
    no_pinch: bool = False
    no_turn: bool = False
    no_long_press: bool = False
    no_swipe: bool = False
    mouse: bool = False
    long_press_us: int = 0
    still_rows: float = 0.0
    swipe_us: int = 0
    swipe_rows: float = 0.0
    cell_aspect: float = 0.0


@dataclass(frozen=True)
class FingersReport:
    """What the fingers did since the last event. `at` is the middle between them, in cells of the frame, and `pan` how far
    it went; `pinch` is how many times as far apart they are as before (1 is no pinch); `turn` how far they turned about
    it, in radians and clockwise; `swipe` one of `lib.ARGAND_SWIPE_NONE` and its like. `Fingers.tick` has to be called at
    `next`, a time or None, which an update may return as it is."""

    count: int
    at: tuple
    pan: tuple
    pinch: float
    turn: float
    long_press: bool
    swipe: int
    next: int | None


class Fingers:
    """Makes gestures of pointer events: two fingers move, pinch and turn, one presses long or swipes. A component keeps one,
    captures every finger that goes down on it and gives `event` every event it hears."""

    def __init__(self, options=FingersOptions()):
        self.options = options
        self._state = ffi.new("ArgandFingers *")

    def _report(self, function, argument):
        out = ffi.new("ArgandFingersReport *")
        check(function(self._state, ffi.new("ArgandFingersOptions *", astuple(self.options)), argument, out))
        return FingersReport(out.count, (out.x, out.y), (out.pan_x, out.pan_y), out.pinch, out.turn, bool(out.long_press),
                             int(out.swipe), out.next.at if out.next.scheduled else None)

    def event(self, event):
        """Take an event a component hears. Other events than a pointer's change nothing."""
        event.kind      # Refused after the event is over.
        return self._report(lib.argand_fingers_event, event._event)

    def tick(self, now):
        """Report a long press when its time has come."""
        return self._report(lib.argand_fingers_tick, now)
