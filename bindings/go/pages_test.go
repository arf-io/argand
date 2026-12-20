package argand

import "testing"

func TestPagesTurnFoldAndConfigure(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err := tree.MountPages(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, PagesOptions{Count: 5})
	mustOK(t, err)
	size := Size{Columns: 40, Rows: 3}
	glyph := func(x int32) string {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, err := frame.Cell(Point{X: x, Y: 0})
		return must(t, cell, err).Glyph
	}
	press := func(x int32) {
		t.Helper()
		pointer := PointerInput{ID: 1, Position: Point{X: x, Y: 0}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
		_, err := tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		pointer.Pressed = 0
		_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		mustOK(t, tree.Publish(size))
	}
	turned := func() (uint, bool) {
		t.Helper()
		var page uint
		found := false
		for {
			intent, ok, err := tree.PeekIntent()
			mustOK(t, err)
			if !ok {
				return page, found
			}
			if intent.Kind == PagesIntentKind {
				page, err = DecodePagesIntent(intent)
				mustOK(t, err)
				found = true
			}
			mustOK(t, tree.PopIntent())
		}
	}
	if glyph(1) != "\u2039" || glyph(4) != "1" {
		t.Fatal("the numbers are not where they belong")
	}
	press(10)
	if page, ok := turned(); !ok || page != 2 {
		t.Fatalf("a press on 3 turned to %d (%v)", page, ok)
	}
	press(10)
	if _, ok := turned(); ok {
		t.Fatal("turning to the page shown emitted an intent")
	}
	mustOK(t, tree.ConfigurePages(node, PagesOptions{Count: 20, Current: 9}))
	size = Size{Columns: 30, Rows: 3}
	if glyph(7) != "\u2026" {
		t.Fatal("no ellipsis at 30 columns")
	}
	press(7)
	if page, ok := turned(); !ok || page != 4 {
		t.Fatalf("a press on the ellipsis turned to %d (%v)", page, ok)
	}
	mustOK(t, tree.SetPage(node, 19))
	if state, err := tree.Pages(node); must(t, state, err) != (PagesState{Current: 19, Count: 20}) {
		t.Fatalf("after SetPage: %+v", state)
	}
	if tree.SetPage(node, 20) == nil {
		t.Fatal("a page past the last was shown")
	}
	mustOK(t, tree.ConfigurePages(node, PagesOptions{Count: 3, Current: 99, ASCII: true}))
	if glyph(1) != "<" {
		t.Fatal("no ASCII guillemet")
	}
	if state, err := tree.Pages(node); must(t, state, err).Current != 2 {
		t.Fatalf("a page past the last is not the last: %+v", state)
	}
}
