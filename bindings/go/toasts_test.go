package argand

import "testing"

func TestToastsStackWaitAndConfigure(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err := tree.MountToasts(Node{}, MountOptions{Enabled: true, HitTestable: true}, ToastsOptions{Gap: 1, Margin: 1})
	mustOK(t, err)
	size := Size{Columns: 60, Rows: 24}
	cards := make([]Node, 0, 4)
	for index, title := range []string{"One", "Two", "Three", "Four"} {
		card := DefaultNotificationOptions()
		card.ID, card.Title, card.Columns = uint64(index+1), title, 20
		posted, err := tree.PostToast(node, card, 0)
		mustOK(t, err)
		cards = append(cards, posted)
	}
	mustOK(t, tree.Publish(size))
	if state, err := tree.Toasts(node); must(t, state, err) != (ToastsState{Shown: 3, Waiting: 1}) {
		t.Fatalf("four cards: %+v", state)
	}
	geometry, err := tree.Geometry(cards[3])
	mustOK(t, err)
	if !geometry.Placed || geometry.Bounds.Origin.X != 39 || geometry.Bounds.Origin.Y+int32(geometry.Bounds.Size.Rows) != 23 {
		t.Fatalf("the newest card is not in the bottom end corner: %+v", geometry)
	}
	mustOK(t, tree.ConfigureToasts(node, ToastsOptions{Corner: ToastsTopStart, Shown: 1}))
	mustOK(t, tree.Publish(size))
	geometry, err = tree.Geometry(cards[3])
	mustOK(t, err)
	if geometry.Bounds.Origin != (Point{}) {
		t.Fatalf("the newest card is not in the top start corner: %+v", geometry)
	}
	if tree.ConfigureToasts(node, ToastsOptions{Corner: 6}) == nil {
		t.Fatal("a seventh corner was taken")
	}
	if _, err := tree.PostToast(node, DefaultNotificationOptions(), 0); err == nil {
		t.Fatal("a card without an id was posted")
	}
}
