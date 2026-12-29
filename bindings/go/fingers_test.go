package argand

import "testing"

// After tests/consumer/fingers.c.

type touched struct {
	ComponentBase
	fingers        Fingers
	devices        []PointerDevice
	pinch, panX    float64
	longPress      int
	swipe          Swipe
	pressure, wayX float32
	next           Deadline
}

func (*touched) Measure(*Measure, Constraints) (Size, error) { return Size{Columns: 40, Rows: 10}, nil }

func (t *touched) take(report FingersReport, err error) error {
	if err != nil {
		return err
	}
	t.pinch *= report.Pinch
	t.panX += report.PanX
	if report.LongPress {
		t.longPress++
	}
	if report.Swipe != NoSwipe {
		t.swipe = report.Swipe
	}
	t.next = report.Next
	return nil
}

func (t *touched) Update(info UpdateInfo) (UpdateReply, error) {
	err := t.take(t.fingers.Tick(info.Now))
	return UpdateReply{Next: t.next}, err
}

func (t *touched) Event(event *Event) error {
	if phase, err := event.Phase(); err != nil || phase != TargetPhase {
		return err
	}
	if event.Kind() == PointerDownEvent {
		pointer, err := event.Pointer()
		if err != nil {
			return err
		}
		t.devices = append(t.devices, pointer.Device)
		t.pressure, t.wayX = pointer.Pressure, pointer.DX
		if err := event.Capture(TakeCapture); err != nil {
			return err
		}
	}
	if err := t.take(t.fingers.Event(event)); err != nil {
		return err
	}
	return event.WakeAt(t.next)
}

func TestFingers(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	part := &touched{pinch: 1}
	_, err = tree.Mount(Node{}, MountOptions{Enabled: true, HitTestable: true}, part)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 10}))
	touch := func(at uint64, kind EventKind, id uint64, x int32) {
		t.Helper()
		input := PointerInput{ID: id, Position: Point{X: x, Y: 5}, HasPosition: true, Device: FingerPointer, Pressure: .5}
		if kind == PointerDownEvent {
			input.DX = .25
		}
		if kind != PointerMoveEvent {
			input.Button = uint32(PrimaryButton)
		}
		if kind != PointerUpEvent {
			input.Pressed = uint32(PrimaryButton)
		}
		_, err := tree.Dispatch(at, Input{Kind: kind, Pointer: input}, DispatchPolicy{})
		mustOK(t, err)
	}
	touch(1, PointerDownEvent, 1, 10)
	touch(2, PointerDownEvent, 2, 20)
	touch(3, PointerMoveEvent, 2, 30)
	touch(4, PointerUpEvent, 1, 10)
	touch(5, PointerUpEvent, 2, 30)
	if part.pinch < 1.999 || part.pinch > 2.001 || part.panX != 5 || part.longPress != 0 || part.swipe != NoSwipe {
		t.Errorf("two fingers = %+v", part)
	}
	if len(part.devices) != 2 || part.devices[1] != FingerPointer || part.pressure != .5 || part.wayX != .25 {
		t.Errorf("a finger = %v, %v, %v", part.devices, part.pressure, part.wayX)
	}
	touch(1_000_000, PointerDownEvent, 3, 5)
	if !part.next.Scheduled || part.next.At != 1_500_000 {
		t.Errorf("a long press is due at %+v", part.next)
	}
	mustOK(t, tree.Tick(1_499_999, MotionFull))
	if part.longPress != 0 {
		t.Error("a long press before its time")
	}
	mustOK(t, tree.Tick(1_500_000, MotionFull))
	touch(1_600_000, PointerUpEvent, 3, 5)
	touch(2_000_000, PointerDownEvent, 4, 5)
	touch(2_100_000, PointerUpEvent, 4, 30)
	if part.longPress != 1 || part.swipe != SwipeRight {
		t.Errorf("%d long presses, swipe %d", part.longPress, part.swipe)
	}
	part.fingers.Options.SwipeRows = -1
	if _, err := part.fingers.Tick(3_000_000); err != InvalidArgument {
		t.Errorf("a negative way = %v", err)
	}
}
