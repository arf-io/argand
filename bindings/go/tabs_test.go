package argand

import "testing"

func TestTabsSelectOverflowAndConfigure(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	tabs, err := tree.MountTabs(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true},
		TabsOptions{Names: []string{"One", "Two", "Three"}})
	mustOK(t, err)
	size := Size{Columns: 30, Rows: 6}
	glyph := func(x, y int32) string {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, err := frame.Cell(Point{X: x, Y: y})
		return must(t, cell, err).Glyph
	}
	press := func(x, y int32) {
		t.Helper()
		pointer := PointerInput{ID: 1, Position: Point{X: x, Y: y}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
		_, err := tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		pointer.Pressed = 0
		_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		mustOK(t, tree.Publish(size))
	}
	selected := func() (uint, bool) {
		t.Helper()
		var page uint
		found := false
		for {
			intent, ok, err := tree.PeekIntent()
			mustOK(t, err)
			if !ok {
				return page, found
			}
			if intent.Kind == TabsIntentKind {
				page, err = DecodeTabsIntent(intent)
				mustOK(t, err)
				found = true
			}
			mustOK(t, tree.PopIntent())
		}
	}
	if glyph(6, 0) != "T" {
		t.Fatal("the names were not drawn")
	}
	press(12, 0)
	if page, found := selected(); !found || page != 2 {
		t.Fatalf("a press on Three selected %d (%v)", page, found)
	}

	// Narrow: Two and Three go behind the guillemet, whose list selects.
	size = Size{Columns: 12, Rows: 6}
	if glyph(6, 0) != "\u00bb" {
		t.Fatal("no guillemet for the names that do not fit")
	}
	press(6, 0)
	if state, err := tree.Tabs(tabs); must(t, state, err) != (TabsState{Selected: 2, Hidden: 1, Highlighted: 2, Open: true}) {
		t.Fatalf("after a press on the guillemet: %+v", state)
	}
	press(3, 2)
	if page, found := selected(); !found || page != 1 {
		t.Fatalf("a press on Two in the list selected %d (%v)", page, found)
	}

	mustOK(t, tree.SelectTab(tabs, 0))
	if _, found := selected(); found {
		t.Fatal("the program's selection raised an intent")
	}
	mustOK(t, tree.ConfigureTabs(tabs, TabsOptions{Names: []string{"Left", "Right"}, Selected: 1, ASCII: true}))
	size = Size{Columns: 30, Rows: 6}
	if glyph(7, 0) != "R" {
		t.Fatal("the new names were not drawn")
	}
	if err := tree.ConfigureTabs(tabs, TabsOptions{Names: []string{"A"}, Selected: 2}); err == nil {
		t.Fatal("a selection past the names was taken")
	}
	if err := tree.SelectTab(tabs, 5); err == nil {
		t.Fatal("a page past the names was selected")
	}
	if state, err := tree.Tabs(tabs); must(t, state, err).Highlighted != TabsNone {
		t.Fatalf("a closed list has a lit name: %+v", state)
	}
}
