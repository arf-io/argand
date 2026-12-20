package argand

import "testing"

func TestSliderKeysDragAndRange(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	slider, err := tree.MountSlider(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true},
		SliderOptions{Maximum: 10, Step: 1, Value: 3, ShowValue: true})
	mustOK(t, err)
	size := Size{Columns: 24, Rows: 1}
	glyph := func(x int32) string {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, err := frame.Cell(Point{X: x, Y: 0})
		return must(t, cell, err).Glyph
	}
	key := func(code uint32) {
		t.Helper()
		_, err := tree.Dispatch(0, Input{Kind: KeyEvent, Key: KeyInput{Code: code}}, DispatchPolicy{})
		mustOK(t, err)
	}
	changes := func() []SliderChange {
		t.Helper()
		var seen []SliderChange
		for {
			intent, ok, err := tree.PeekIntent()
			mustOK(t, err)
			if !ok {
				return seen
			}
			if intent.Kind == SliderIntentKind {
				change, err := DecodeSliderIntent(intent)
				mustOK(t, err)
				seen = append(seen, change)
			}
			mustOK(t, tree.PopIntent())
		}
	}
	if glyph(6) != "\u25cf" || glyph(22) != "3" {
		t.Fatal("the slider was not drawn")
	}
	mustOK(t, tree.SetFocus(slider))
	mustOK(t, tree.Publish(size))
	key(KeyRight)
	if seen := changes(); len(seen) != 1 || seen[0] != (SliderChange{Value: 4, High: 4, Done: true}) {
		t.Fatalf("Right told %v", seen)
	}
	pointer := PointerInput{ID: 1, Position: Point{X: 10}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
	_, err = tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	if state, err := tree.Slider(slider); err != nil || state != (SliderState{Value: 5, High: 5, Held: 1}) {
		t.Fatalf("a press held %v (%v)", state, err)
	}
	pointer.Position.X, pointer.Pressed = 20, 0
	_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	if seen := changes(); len(seen) != 2 || seen[0].Done || !seen[1].Done || seen[1].Value != 10 {
		t.Fatalf("a drag told %v", seen)
	}

	mustOK(t, tree.ConfigureSlider(slider, SliderOptions{Maximum: 100, Value: 20, High: 80, Range: true}))
	size = Size{Columns: 21, Rows: 1}
	mustOK(t, tree.Publish(size))
	key(' ')
	key(KeyPageUp)
	if seen := changes(); len(seen) != 1 || seen[0] != (SliderChange{Value: 20, High: 90, Thumb: 1, Done: true}) {
		t.Fatalf("PageUp on the high thumb told %v", seen)
	}
	mustOK(t, tree.SetSlider(slider, 30, 40))
	if seen := changes(); len(seen) != 0 {
		t.Fatalf("the program's change told %v", seen)
	}
	if tree.SetSlider(slider, 50, 40) == nil || tree.ConfigureSlider(slider, SliderOptions{Minimum: 2, Maximum: 1}) == nil {
		t.Fatal("a high end below the value, or limits the wrong way round, were taken")
	}
	if state, _ := tree.Slider(slider); state.Value != 30 || state.High != 40 {
		t.Fatalf("a refusal changed the slider: %v", state)
	}
}
