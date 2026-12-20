package argand

import "testing"

func TestPlacementSidesMovesAndRefusals(t *testing.T) {
	area := [4]int32{0, 0, 40, 12}
	below, err := Place([4]int32{2, 1, 6, 1}, area, 10, 4, PlaceBelow, 0)
	if must(t, below, err) != (Placed{X: 2, Y: 2, Columns: 10, Rows: 4, Side: PlaceBelow}) {
		t.Fatalf("below: %+v", below)
	}
	corner, err := Place([4]int32{39, 11, 0, 0}, area, 8, 3, PlaceBelow, 0)
	if must(t, corner, err) != (Placed{X: 32, Y: 8, Columns: 8, Rows: 3, Side: PlaceAbove, Moved: true}) {
		t.Fatalf("corner: %+v", corner)
	}
	if _, err := Place([4]int32{0, 0, 1, 1}, area, 0, 2, PlaceBelow, 0); err == nil {
		t.Fatal("a box of no columns was placed")
	}
}

func TestMenuOpensChoosesAndCloses(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	items := []MenuItem{{Label: "File", ID: 1}, {Label: "New", Shortcut: "^N", Depth: 1, ID: 10},
		{Depth: 1, Separator: true}, {Label: "Recent", Depth: 1, ID: 12},
		{Label: "a.txt", Depth: 2, ID: 30, Checked: true}, {Label: "Help", ID: 3}}
	menu, err := tree.MountMenu(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, MenuOptions{Items: items})
	mustOK(t, err)
	size := Size{Columns: 30, Rows: 10}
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
	}
	if glyph(1, 0) != "F" {
		t.Fatal("the bar was not drawn")
	}
	press(2, 0)
	if state, err := tree.Menu(menu); must(t, state, err) != (MenuState{Open: 1, Highlighted: MenuNone, Active: true}) {
		t.Fatalf("after a press on File: %+v", state)
	}
	if glyph(2, 2) != "N" {
		t.Fatal("File's list was not drawn below it")
	}
	press(3, 2)
	var chosen MenuChosen
	for {
		intent, found, err := tree.PeekIntent()
		mustOK(t, err)
		if !found {
			break
		}
		if intent.Kind == MenuIntentKind {
			chosen, err = DecodeMenuIntent(intent)
			mustOK(t, err)
		}
		mustOK(t, tree.PopIntent())
	}
	if chosen != (MenuChosen{ID: 10, Index: 1}) {
		t.Fatalf("chosen: %+v", chosen)
	}
	mustOK(t, tree.OpenMenuAt(menu, 28, 9))
	mustOK(t, tree.CloseMenu(menu))
	mustOK(t, tree.ConfigureMenu(menu, MenuOptions{Items: []MenuItem{{Label: "Go", ID: 7}}, ASCII: true}))
	if glyph(1, 0) != "G" {
		t.Fatal("the new bar was not drawn")
	}
	if tree.ConfigureMenu(menu, MenuOptions{Items: []MenuItem{{Separator: true}}}) == nil {
		t.Fatal("a separator on the bar was taken")
	}
}
