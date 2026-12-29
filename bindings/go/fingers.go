package argand

/*
#include <argand/fingers.h>
*/
import "C"

// Swipe is where one finger went that was far and up again soon.
type Swipe uint32

const (
	NoSwipe    Swipe = C.ARGAND_SWIPE_NONE
	SwipeLeft  Swipe = C.ARGAND_SWIPE_LEFT
	SwipeRight Swipe = C.ARGAND_SWIPE_RIGHT
	SwipeUp    Swipe = C.ARGAND_SWIPE_UP
	SwipeDown  Swipe = C.ARGAND_SWIPE_DOWN
)

// FingersOptions leaves gestures out and moves their bounds. The zero value is every gesture, by fingers and pens.
type FingersOptions struct {
	NoPan, NoPinch, NoTurn, NoLongPress, NoSwipe bool
	Mouse                                        bool    // The mouse's first button presses long and swipes as well.
	LongPress                                    uint64  // Microseconds. Zero: 500 ms.
	StillRows                                    float64 // So far a finger may wander and still press long. Zero: 1.
	SwipeWithin                                  uint64  // Microseconds in which a swipe is over. Zero: 300 ms.
	SwipeRows                                    float64 // And it goes at least so far. Zero: 4.
	CellAspect                                   float64 // How much taller than wide a cell is. Zero: 2.
}

// FingersReport is what the fingers did since the last event. X, Y is the middle between them, in cells of the frame;
// PanX, PanY how far it went; Pinch how many times as far apart they are as before (1 is no pinch); Turn how far they
// turned about it, in radians and clockwise. Tick has to be called at Next: UpdateReply.Next takes it as it is.
type FingersReport struct {
	Count      int
	X, Y       float64
	PanX, PanY float64
	Pinch      float64
	Turn       float64
	LongPress  bool
	Swipe      Swipe
	Next       Deadline
}

// Fingers makes gestures of pointer events: two fingers move, pinch and turn, one presses long or swipes. A component
// keeps one, captures every finger that goes down on it and gives Event every event it hears. The zero value is ready.
type Fingers struct {
	Options FingersOptions
	native  C.ArgandFingers
}

func (options FingersOptions) native() C.ArgandFingersOptions {
	return C.ArgandFingersOptions{no_pan: C.bool(options.NoPan), no_pinch: C.bool(options.NoPinch), no_turn: C.bool(options.NoTurn),
		no_long_press: C.bool(options.NoLongPress), no_swipe: C.bool(options.NoSwipe), mouse: C.bool(options.Mouse),
		long_press_us: C.ArgandTimeUs(options.LongPress), still_rows: C.double(options.StillRows),
		swipe_us: C.ArgandTimeUs(options.SwipeWithin), swipe_rows: C.double(options.SwipeRows), cell_aspect: C.double(options.CellAspect)}
}

func fingersReport(status C.ArgandResult, report C.ArgandFingersReport) (FingersReport, error) {
	if err := check(status); err != nil {
		return FingersReport{}, err
	}
	return FingersReport{Count: int(report.count), X: float64(report.x), Y: float64(report.y), PanX: float64(report.pan_x),
		PanY: float64(report.pan_y), Pinch: float64(report.pinch), Turn: float64(report.turn), LongPress: bool(report.long_press),
		Swipe: Swipe(report.swipe), Next: Deadline{Scheduled: bool(report.next.scheduled), At: uint64(report.next.at)}}, nil
}

// Event takes an event a component hears. Other events than a pointer's change nothing.
func (fingers *Fingers) Event(event *Event) (FingersReport, error) {
	if err := event.check(); err != nil {
		return FingersReport{}, err
	}
	options := fingers.Options.native()
	var report C.ArgandFingersReport
	return fingersReport(C.argand_fingers_event(&fingers.native, &options, event.input, &report), report)
}

// Tick reports a long press when its time has come.
func (fingers *Fingers) Tick(now uint64) (FingersReport, error) {
	options := fingers.Options.native()
	var report C.ArgandFingersReport
	return fingersReport(C.argand_fingers_tick(&fingers.native, &options, C.ArgandTimeUs(now), &report), report)
}
