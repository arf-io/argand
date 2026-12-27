package argand

import "testing"

func TestPopoverBesideAndClosing(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	stack, err := tree.MountModalStack(Node{}, MountOptions{Enabled: true})
	mustOK(t, err)
	column, err := tree.MountBoxLayout(stack, MountOptions{Enabled: true}, BoxLayout{Box: Box{Kind: BoxColumn},
		Fallback: BoxItem{Columns: Extent{Min: 10, Max: 10, Bounded: true}, Rows: Extent{Min: 1, Max: 1, Bounded: true}}})
	mustOK(t, err)
	interactive := MountOptions{Enabled: true, Focusable: true, HitTestable: true}
	save, err := tree.MountButton(column, interactive, "Save", nil)
	mustOK(t, err)
	open, err := tree.MountButton(column, interactive, "Open", nil)
	mustOK(t, err)
	pop, err := tree.PushPopover(stack, PopoverOptions{Anchor: save})
	mustOK(t, err)
	if _, shown, err := tree.PopoverPlaced(pop); err != nil || shown {
		t.Fatalf("placed before a publish: %v %v", shown, err)
	}
	_, err = tree.MountButton(pop, interactive, "Yes", nil)
	mustOK(t, err)
	size := Size{Columns: 30, Rows: 8}
	mustOK(t, tree.Publish(size))
	if placed, shown, err := tree.PopoverPlaced(pop); err != nil || !shown || placed.X != 0 || placed.Y != 1 || placed.Side != PlaceBelow {
		t.Fatalf("below Save: %+v %v %v", placed, shown, err)
	}
	mustOK(t, tree.SetPopover(pop, PopoverOptions{Anchor: open, Side: PlaceRight, Size: Size{Columns: 12}}))
	mustOK(t, tree.Publish(size))
	if placed, _, _ := tree.PopoverPlaced(pop); placed != (Placed{X: 10, Y: 1, Columns: 12, Rows: 1, Side: PlaceRight}) {
		t.Fatalf("right of Open: %+v", placed)
	}
	pointer := PointerInput{ID: 1, Position: Point{X: 25, Y: 6}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
	_, err = tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	intent, ok, err := tree.PeekIntent()
	if err != nil || !ok || intent.Kind != ModalDismissIntent {
		t.Fatalf("a press outside gave %+v %v %v", intent, ok, err)
	}
	if tree.SetPopover(pop, PopoverOptions{Anchor: pop}) == nil {
		t.Fatal("the popover was taken as its own anchor")
	}
	removed, err := tree.DismissModal(stack, false)
	if err != nil || !removed {
		t.Fatalf("dismissed %v (%v)", removed, err)
	}
}
