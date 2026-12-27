package argand

import "testing"

// After tests/consumer/finger_wheel.c.

type scrolled struct {
	ComponentBase
	yield               PressYield
	rows                int32
	zooms, cancels, ups int
	notches             bool
}

func (*scrolled) Measure(*Measure, Constraints) (Size, error) {
	return Size{Columns: 40, Rows: 10}, nil
}

func (s *scrolled) Event(event *Event) error {
	if phase, err := event.Phase(); err != nil || phase != TargetPhase {
		return err
	}
	switch event.Kind() {
	case PointerDownEvent:
		return event.CaptureYielding(s.yield)
	case PointerCancelEvent:
		s.cancels++
	case PointerUpEvent:
		s.ups++
	case WheelEvent:
		wheel, err := event.Wheel()
		if err != nil {
			return err
		}
		if wheel.Modifiers&ModControl != 0 {
			s.zooms -= int(wheel.DY)
		} else {
			s.rows += wheel.DY
			s.notches = s.notches || !wheel.Cells
		}
	}
	return nil
}

func TestFingerWheel(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	part := &scrolled{yield: PressYields}
	_, err = tree.Mount(Node{}, MountOptions{Enabled: true, HitTestable: true}, part)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 10}))
	touch := func(kind EventKind, id uint64, x, y int32) {
		t.Helper()
		input := PointerInput{ID: id, Position: Point{X: x, Y: y}, HasPosition: true, Device: FingerPointer}
		if kind != PointerMoveEvent {
			input.Button = uint32(PrimaryButton)
		}
		if kind != PointerUpEvent {
			input.Pressed = uint32(PrimaryButton)
		}
		_, err := tree.Dispatch(1, Input{Kind: kind, Pointer: input}, DispatchPolicy{})
		mustOK(t, err)
	}
	drag := func() {
		t.Helper()
		touch(PointerDownEvent, 1, 5, 8)
		touch(PointerMoveEvent, 1, 5, 5)
		touch(PointerUpEvent, 1, 5, 5)
	}
	if wheel, err := tree.FingerWheel(); err != nil || wheel != (FingerWheel{}) {
		t.Errorf("in the beginning = %+v, %v", wheel, err)
	}
	drag()
	if part.rows != 0 || part.ups != 1 {
		t.Errorf("off: %d rows, %d presses", part.rows, part.ups)
	}

	mustOK(t, tree.SetFingerWheel(FingerWheel{Scroll: FingerScrollOne, Pinch: true}))
	if wheel, err := tree.FingerWheel(); err != nil || wheel != (FingerWheel{Scroll: FingerScrollOne, Pinch: true}) {
		t.Errorf("set = %+v, %v", wheel, err)
	}
	drag()
	if part.rows != 3 || part.cancels != 1 || part.ups != 1 || part.notches {
		t.Errorf("one finger: %d rows, %d cancels, %d presses, notches %v", part.rows, part.cancels, part.ups, part.notches)
	}
	part.yield = PressYieldsTwo
	drag()
	if part.rows != 3 || part.ups != 2 {
		t.Errorf("a press that gives way to two: %d rows, %d presses", part.rows, part.ups)
	}
	touch(PointerDownEvent, 1, 10, 5)
	touch(PointerDownEvent, 2, 20, 5)
	touch(PointerMoveEvent, 1, 5, 5)
	touch(PointerMoveEvent, 2, 25, 5)
	touch(PointerUpEvent, 1, 5, 5)
	touch(PointerUpEvent, 2, 25, 5)
	if part.zooms != 3 || part.ups != 2 {
		t.Errorf("twice as far apart: %d notches, %d presses", part.zooms, part.ups)
	}

	mustOK(t, tree.SetFingerWheel(FingerWheel{}))
	part.yield, part.rows = PressYields, 0
	drag()
	if part.rows != 0 || part.ups != 3 {
		t.Errorf("off again: %d rows, %d presses", part.rows, part.ups)
	}
	if err := tree.SetFingerWheel(FingerWheel{Scroll: 3}); err != InvalidArgument {
		t.Errorf("an unknown choice = %v", err)
	}
}
