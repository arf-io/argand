package argand

/*
#include <argand/component.h>
*/
import "C"

// PressYield is what becomes of a finger's press when fingers scroll. One that gives way ends in a PointerCancelEvent,
// and the wheel is heard in its place.
type PressYield uint32

const (
	PressKeeps     PressYield = C.ARGAND_PRESS_KEEPS      // It never gives way: a slider, whatever a finger drags.
	PressYieldsTwo PressYield = C.ARGAND_PRESS_YIELDS_TWO // To two fingers: one alone selects or moves something.
	PressYields    PressYield = C.ARGAND_PRESS_YIELDS     // To one as well: a list whose rows are pressed.
)

// FingerScroll is how many fingers scroll what is under them.
type FingerScroll uint32

const (
	FingerScrollOff FingerScroll = C.ARGAND_FINGER_SCROLL_OFF
	FingerScrollTwo FingerScroll = C.ARGAND_FINGER_SCROLL_TWO // Two fingers scroll, and one presses and drags.
	FingerScrollOne FingerScroll = C.ARGAND_FINGER_SCROLL_ONE // One does where its press gives way, and two everywhere else.
)

// FingerWheel lets fingers scroll and zoom as the wheel does. The component under them hears a WheelEvent with
// WheelInput.Cells. With Pinch two fingers going apart or together are the wheel with Control. The zero value is
// neither: every finger is a pointer of its own.
type FingerWheel struct {
	Scroll FingerScroll
	Pinch  bool
}

// SetFingerWheel says what the next fingers do. Those that are down go on as they began, but scroll no more.
func (tree *Tree) SetFingerWheel(wheel FingerWheel) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_set_finger_wheel(state.native,
		C.ArgandFingerWheel{scroll: C.ArgandFingerScroll(wheel.Scroll), pinch: C.bool(wheel.Pinch)}))
}

// FingerWheel returns what SetFingerWheel set.
func (tree *Tree) FingerWheel() (FingerWheel, error) {
	state, err := tree.acquire()
	if err != nil {
		return FingerWheel{}, err
	}
	defer state.release()
	wheel := C.argand_tree_finger_wheel(state.native)
	return FingerWheel{Scroll: FingerScroll(wheel.scroll), Pinch: bool(wheel.pinch)}, nil
}
