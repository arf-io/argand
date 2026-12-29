package argand

import (
	"errors"
	"slices"
	"testing"
)

// focusFixture draws three buttons in a row, the last of which is not shown until Tab asks for it.
type focusFixture struct {
	ComponentBase
	pages   int32
	pressed []Point
	refused error
}

func (fixture *focusFixture) Paint(paint *Paint, _ Size) error {
	for section := int32(0); section < fixture.pages; section++ {
		stop := FocusStop{Bounds: Rect{Point{section * 6, 0}, Size{4, 1}}, ID: 7, Data: section, Section: section}
		if err := paint.Stop(stop); err != nil {
			return err
		}
	}
	fixture.refused = paint.Stop(FocusStop{Kind: 99})
	return nil
}

func (fixture *focusFixture) Event(event *Event) error {
	if event.Kind() != PointerDownEvent {
		return nil
	}
	at, positioned, err := event.LocalPosition()
	if err != nil || !positioned {
		return err
	}
	fixture.pressed = append(fixture.pressed, at)
	return event.Consume()
}

func TestTabGoesThroughStops(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	fixture := &focusFixture{pages: 2}
	node, err := tree.Mount(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, fixture)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{20, 2}))
	if !errors.Is(fixture.refused, InvalidArgument) {
		t.Fatalf("an unknown kind of stop = %v", fixture.refused)
	}
	asked := 0
	mustOK(t, tree.SetFocusReveal(node, func(reveal FocusReveal) (int32, bool) {
		if reveal.Asking {
			asked++
		}
		if reveal.Reverse || reveal.From != 1 {
			return 0, false
		}
		if !reveal.Asking && fixture.pages == 2 {
			fixture.pages = 3
			mustOK(t, tree.Invalidate(node, InvalidatePaint))
		}
		return 2, true
	}))
	now := uint64(0)
	press := func(code uint32, modifiers uint32) bool {
		now += 1000
		done, err := tree.Dispatch(now, Input{Kind: KeyEvent, Key: KeyInput{Code: code, Modifiers: modifiers}}, DispatchPolicy{TraverseFocus: true})
		mustOK(t, err)
		mustOK(t, tree.Publish(Size{20, 2}))
		return done.Consumed
	}
	where := func() int32 {
		at, stop, ok, err := tree.FocusStop()
		mustOK(t, err)
		if !ok || at != node || stop.ID != 7 {
			return -1
		}
		return stop.Data
	}
	mustOK(t, tree.SetFocusOptions(FocusOptions{Leaves: true, Mark: FocusMarkNone}))
	if options, err := tree.FocusOptions(); err != nil || !options.Leaves || options.Mark != FocusMarkNone {
		t.Fatalf("options = %+v %v", options, err)
	}
	mustOK(t, tree.FocusOutside())
	for want := int32(0); want < 2; want++ {
		if !press(KeyTab, 0) || where() != want {
			t.Fatalf("Tab came to %d, not %d", where(), want)
		}
	}
	if by, err := tree.FocusByKey(); err != nil || !by {
		t.Fatal("Tab is a key", err)
	}
	if leaves, err := tree.TabLeaves(false); err != nil || leaves || asked == 0 {
		t.Fatal("there is more to show", leaves, asked, err)
	}
	if !press(KeyEnter, 0) || len(fixture.pressed) != 1 || fixture.pressed[0].X < 6 || fixture.pressed[0].X > 9 {
		t.Fatalf("Enter pressed at %v", fixture.pressed)
	}
	if leaves, err := tree.TabLeaves(true); err != nil || leaves {
		t.Fatal("there is one before it", err)
	}
	if press(KeyTab, ModShift); where() != 0 {
		t.Fatalf("Shift+Tab came to %d", where())
	}
	if press(KeyTab, ModShift) || where() != -1 {
		t.Fatal("before the first Tab leaves")
	}
	mustOK(t, tree.SetFocusReveal(node, nil))
	mustOK(t, tree.SetTab(node, TabPassed))
	if use, err := tree.Tab(node); err != nil || use != TabPassed {
		t.Fatal(use, err)
	}
	if err := tree.SetTab(node, 99); !errors.Is(err, InvalidArgument) {
		t.Fatalf("an unknown use = %v", err)
	}
	calm := FocusOptions{Accent: Color{200, 220, 120, 255}, ASCII: true}
	mustOK(t, tree.SetFocusOptions(calm))
	if options, err := tree.FocusOptions(); err != nil || options != calm {
		t.Fatalf("the calm mark = %+v %v", options, err)
	}
	if mark, err := ParseFocusMark("strong"); err != nil || mark != FocusMarkEdge {
		t.Fatal("strong", mark, err)
	}
	if err := tree.SetFocusOptions(FocusOptions{Mark: 99}); !errors.Is(err, InvalidArgument) {
		t.Fatalf("an unknown mark = %v", err)
	}
	if mark, err := ParseFocusMark("edge"); err != nil || mark != FocusMarkEdge {
		t.Fatal(mark, err)
	}
	if _, err := ParseFocusMark("bold"); err == nil {
		t.Fatal("bold is no mark")
	}
}

// pressingFixture presses a key when it is clicked, as a screen within a component does.
type pressingFixture struct{ ComponentBase }

func (*pressingFixture) Event(event *Event) error {
	if event.Kind() != PointerDownEvent {
		return nil
	}
	if err := event.PressKey(KeyInput{Code: 'x', Modifiers: ModControl}); err != nil {
		return err
	}
	return event.Consume()
}

func hintClick(t *testing.T, tree *Tree, x, y int32) {
	t.Helper()
	pointer := PointerInput{ID: 1, Position: Point{x, y}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
	_, err := tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	pointer.Pressed = 0
	_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{20, 3}))
}

func hintPressed(t *testing.T, tree *Tree) (string, uint32) {
	t.Helper()
	key, ok, err := tree.TakePressedKey()
	mustOK(t, err)
	if !ok {
		return "", 0
	}
	if key.Kind != KeyEvent || key.Key.State != KeyPress {
		t.Fatalf("pressed %+v", key)
	}
	return string(rune(key.Key.Code)), key.Key.Modifiers
}

func TestALineOfHintsIsRead(t *testing.T) {
	line := "← back   ctrl+s save   1-9 colour"
	hints, err := KeyHints(line)
	mustOK(t, err)
	want := []KeyHint{{0, 8, KeyLeft, 0, 0}, {11, 22, 's', ModControl, 0}, {25, 35, '1', 0, 8}}
	if !slices.Equal(hints, want) || line[hints[1].Begin:hints[1].End] != "ctrl+s save" {
		t.Fatalf("hints = %+v", hints)
	}
	if hints, err := KeyHints("only words"); err != nil || len(hints) != 0 {
		t.Fatal(hints, err)
	}
	if _, err := KeyHints("\xff"); err == nil {
		t.Fatal("what is no UTF-8 is refused")
	}
	bounds := Rect{Point{2, 1}, Size{6, 1}}
	if stop := (KeyHint{0, 6, 'n', 0, 0}).Stop(bounds); stop != (FocusStop{Bounds: bounds, Data: 'n', Kind: StopKey}) {
		t.Fatalf("stop = %+v", stop)
	}
}

func TestAHintOfALabelCanBePressed(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	hands := MountOptions{Enabled: true, Focusable: true, HitTestable: true}
	node, err := tree.MountLabelWith(Node{}, hands, Label{Text: "n next   1-9 it", Keys: true})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{20, 3}))
	for _, press := range []struct {
		x    int32
		want string
	}{{1, "n"}, {10, "1"}, {10, "2"}, {7, ""}} {
		hintClick(t, tree, press.x, 0)
		if key, _ := hintPressed(t, tree); key != press.want {
			t.Fatalf("a click at %d pressed %q, not %q", press.x, key, press.want)
		}
	}
	at, stop, ok, err := tree.StopAt(Point{1, 0})
	if err != nil || !ok || at != node || stop.Kind != StopKey || stop.Data != 'n' || stop.Bounds.Size != (Size{6, 1}) {
		t.Fatalf("stop at 1 = %+v %v %v", stop, ok, err)
	}
	if _, _, ok, err := tree.StopAt(Point{7, 0}); err != nil || ok {
		t.Fatal("there is nothing between two hints", err)
	}
	for _, code := range []uint32{KeyTab, KeyEnter} {
		_, err := tree.Dispatch(0, Input{Kind: KeyEvent, Key: KeyInput{Code: code}}, DispatchPolicy{TraverseFocus: true})
		mustOK(t, err)
		mustOK(t, tree.Publish(Size{20, 3}))
	}
	if key, _ := hintPressed(t, tree); key != "n" {
		t.Fatalf("Tab and Enter pressed %q", key)
	}
}

func TestAFingerHasMoreOfAHint(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	_, err = tree.MountLabelWith(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, Label{Text: "q", Keys: true})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{20, 3}))
	finger := FingerCells(FingerPixels, 9, 18)
	if finger != (Size{5, 3}) {
		t.Fatalf("a finger = %v", finger)
	}
	for _, step := range []struct {
		size Size
		want string
	}{{Size{}, ""}, {finger, "q"}, {Size{}, ""}} {
		mustOK(t, tree.SetFingerSize(step.size))
		if size, err := tree.FingerSize(); err != nil || size != step.size {
			t.Fatal(size, err)
		}
		hintClick(t, tree, 4, 2)
		if key, _ := hintPressed(t, tree); key != step.want {
			t.Fatalf("with %v a press beside it pressed %q", step.size, key)
		}
	}
	if err := tree.SetFingerSize(Size{1000, 3}); !errors.Is(err, InvalidArgument) {
		t.Fatalf("a finger of 1000 cells = %v", err)
	}
}

func TestAComponentPressesAKey(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	_, err = tree.Mount(Node{}, MountOptions{Enabled: true, HitTestable: true}, &pressingFixture{})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{20, 3}))
	hintClick(t, tree, 1, 1)
	if key, modifiers := hintPressed(t, tree); key != "x" || modifiers != ModControl {
		t.Fatalf("pressed %q %d", key, modifiers)
	}
}
