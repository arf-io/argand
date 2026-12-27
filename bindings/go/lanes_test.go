package argand

import "testing"

func testLanes() LanesOptions {
	return LanesOptions{Lanes: []Lane{{Name: "a", Ink: Color{200, 0, 0, 255}}, {Name: "b"}},
		Marks: []LaneMark{{Lane: 0, End: 10}, {Lane: 1, Start: 5, End: 5}, {Lane: 1, Start: 8, End: 8, Open: true}}, Last: 20, NameColumns: 2}
}

func TestLanesAreDrawnAndAnswer(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := testLanes()
	node, err := tree.MountLanes(Node{}, MountOptions{Enabled: true, Focusable: true}, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 4}))
	view, err := tree.Lanes(node)
	mustOK(t, err)
	if view.Lanes != 2 || view.Marks != 3 || view.Last != 20 || view.State != (LanesState{Selected: LanesNone}) || view.Pointed != LanesNone {
		t.Fatalf("view = %+v", view)
	}
	place, visible, err := tree.LaneMarkPlace(node, 0)
	mustOK(t, err)
	frame, err := tree.Frame()
	mustOK(t, err)
	cell, err := frame.Cell(place.Origin)
	mustOK(t, err)
	if !visible || place.Size.Rows != 1 || cell.Style.Background != options.Lanes[0].Ink {
		t.Fatalf("mark at %+v, visible %t, on %+v", place, visible, cell.Style.Background)
	}
	mustOK(t, tree.SetFocus(node))
	pressKey(t, tree, KeyHome, 0)
	intent := nextIntent(t, tree)
	event, err := DecodeLanesIntent(intent)
	mustOK(t, err)
	if event.Kind != LanesSelected || event.Mark != 0 {
		t.Fatalf("event = %+v", event)
	}
	if _, err := DecodeDiffIntent(intent); err == nil {
		t.Error("an intent of lanes was decoded as one of a difference")
	}
	state := LanesState{Start: 12, End: 20, Cursor: 15, HasCursor: true, Selected: LanesNone}
	mustOK(t, tree.SetLanes(node, state))
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 4}))
	if _, visible, err = tree.LaneMarkPlace(node, 0); err != nil || visible {
		t.Fatalf("a mark before the view: visible %t, %v", visible, err)
	}
	style := DefaultLanesStyle()
	style.Mark = Color{1, 2, 3, 255}
	options.Style = &style
	mustOK(t, tree.ConfigureLanes(node, options))
	view, err = tree.Lanes(node)
	mustOK(t, err)
	if view.State != state || view.Start != 12 || view.End != 20 {
		t.Fatalf("after another configuration = %+v", view)
	}
	wrongLane, backwards := options, options
	wrongLane.Marks = []LaneMark{{Lane: 7, End: 1}}
	backwards.Marks = []LaneMark{{Start: 2, End: 1}}
	_, _, noMark := tree.LaneMarkPlace(node, 9)
	for at, err := range []error{noMark, tree.ConfigureLanes(node, wrongLane), tree.ConfigureLanes(node, backwards),
		tree.SetLanes(node, LanesState{Selected: 9})} {
		if err == nil {
			t.Errorf("%d was not refused", at)
		}
	}
	if after, err := tree.Lanes(node); err != nil || after != view {
		t.Fatalf("what was refused changed %+v to %+v, %v", view, after, err)
	}
}

func TestLanesOutOfRows(t *testing.T) {
	source, err := NewRowSource(RowSourceOptions{Columns: 4})
	mustOK(t, err)
	mustOK(t, source.Write(0, [][]RowCell{{{Text: "a"}, {Text: "0"}, {Text: "10"}, {Text: "one"}}, {{Text: "new"}, {Text: "5"}, {Text: "+"}, {}}}))
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err := tree.MountLanes(Node{}, MountOptions{Enabled: true}, LanesOptions{Lanes: []Lane{{Name: "a"}}, Source: source})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 4}))
	if view, err := tree.Lanes(node); err != nil || view.Lanes != 2 || view.Marks != 2 {
		t.Fatalf("view = %+v, %v", view, err)
	}
	source.Close()
	if err := tree.ConfigureLanes(node, LanesOptions{Source: source}); err != StaleReference {
		t.Fatalf("a closed source = %v", err)
	}
}
