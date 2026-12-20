package argand

import "testing"

func tooltipScreen(t *testing.T, options TooltipOptions) (*Tree, Node, Node, Node) {
	t.Helper()
	tree, err := NewTree()
	mustOK(t, err)
	host, err := tree.MountTooltips(Node{}, MountOptions{Enabled: true, HitTestable: true}, options)
	mustOK(t, err)
	column, err := tree.MountBoxLayout(host, MountOptions{Enabled: true}, BoxLayout{Box: Box{Kind: BoxColumn},
		Fallback: BoxItem{Columns: Extent{Min: 21, Max: 21, Bounded: true}, Rows: Extent{Min: 1, Max: 1, Bounded: true}}})
	mustOK(t, err)
	interactive := MountOptions{Enabled: true, Focusable: true, HitTestable: true}
	save, err := tree.MountButton(column, interactive, "Save", nil)
	mustOK(t, err)
	open, err := tree.MountButton(column, interactive, "Open", nil)
	mustOK(t, err)
	return tree, host, save, open
}

func tooltipAt(t *testing.T, tree *Tree, now uint64) {
	t.Helper()
	mustOK(t, tree.Tick(now, MotionFull))
	mustOK(t, tree.Publish(Size{Columns: 30, Rows: 6}))
}

func tooltipRest(t *testing.T, tree *Tree, now uint64, x, y int32) {
	t.Helper()
	pointer := PointerInput{ID: 1, Position: Point{X: x, Y: y}, HasPosition: true}
	_, err := tree.Dispatch(now, Input{Kind: PointerMoveEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
}

func tooltipGlyph(t *testing.T, tree *Tree, x, y int32) string {
	t.Helper()
	frame, err := tree.Frame()
	mustOK(t, err)
	cell, err := frame.Cell(Point{X: x, Y: y})
	return must(t, cell, err).Glyph
}

func TestTooltipRestSwitchAndLeave(t *testing.T) {
	tree, host, save, open := tooltipScreen(t, TooltipOptions{})
	defer tree.Close()
	mustOK(t, tree.SetTooltip(host, save, "Save the file"))
	mustOK(t, tree.SetTooltip(host, open, "Open"))
	tooltipAt(t, tree, 0)
	tooltipRest(t, tree, 1_000_000, 3, 0)
	tooltipAt(t, tree, 1_000_000)
	if state, err := tree.Tooltips(host); err != nil || state != (TooltipState{Waiting: save, Tips: 2}) {
		t.Fatalf("resting on Save gave %+v (%v)", state, err)
	}
	tooltipAt(t, tree, 1_500_000)
	if state, _ := tree.Tooltips(host); state.Showing != save || tooltipGlyph(t, tree, 1, 1) != "S" {
		t.Fatalf("after the delay %+v, %q", state, tooltipGlyph(t, tree, 1, 1))
	}
	tooltipRest(t, tree, 1_600_000, 3, 1)
	tooltipAt(t, tree, 1_600_000)
	if state, _ := tree.Tooltips(host); state.Showing != open || tooltipGlyph(t, tree, 1, 0) != "O" {
		t.Fatalf("moving on to Open gave %+v", state)
	}
	tooltipRest(t, tree, 1_700_000, 25, 4)
	tooltipAt(t, tree, 1_700_000)
	if state, _ := tree.Tooltips(host); state != (TooltipState{Tips: 2}) {
		t.Fatalf("moving off gave %+v", state)
	}
	mustOK(t, tree.SetTooltip(host, open, ""))
	if state, _ := tree.Tooltips(host); state.Tips != 1 {
		t.Fatalf("taking a tip away left %d", state.Tips)
	}
}

func TestTooltipBelowWrappedAndRefused(t *testing.T) {
	tree, host, save, open := tooltipScreen(t, TooltipOptions{Width: 8, Below: true, DelayUs: 10})
	defer tree.Close()
	mustOK(t, tree.SetTooltip(host, open, "Open a file"))
	tooltipAt(t, tree, 0)
	tooltipRest(t, tree, 100, 3, 1)
	tooltipAt(t, tree, 100)
	tooltipAt(t, tree, 110)
	if a, b := tooltipGlyph(t, tree, 1, 2), tooltipGlyph(t, tree, 1, 3); a != "O" || b != "f" {
		t.Fatalf("wrapped below: %q %q", a, b)
	}
	mustOK(t, tree.ConfigureTooltips(host, TooltipOptions{Width: 40, Below: true}))
	tooltipAt(t, tree, 200)
	if got := tooltipGlyph(t, tree, 8, 2); got != "f" {
		t.Fatalf("one row at 40 columns: %q", got)
	}
	if tree.SetTooltip(host, host, "itself") == nil {
		t.Fatal("a tip for the host was taken")
	}
	if _, err := tree.Tooltips(save); err == nil {
		t.Fatal("a button was read as a tooltip host")
	}
}
