//go:build argand_spatial

package argand

import "testing"

func TestPinsFollowPointsOfAModel(t *testing.T) {
	mesh, err := DecodeSpatialOBJ(modelCube)
	mustOK(t, err)
	defer mesh.Close()
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	shown := MountOptions{Enabled: true}
	pins, err := tree.MountPins(Node{}, shown, PinsOptions{Gap: 1})
	mustOK(t, err)
	_, err = tree.MountModelView(pins, shown, DefaultModelViewOptions(mesh))
	mustOK(t, err)
	front, err := tree.MountPin(pins, shown, Pin{Point: Vec3{0, 0, 1}, Side: PlaceRight})
	mustOK(t, err)
	_, err = tree.MountLabel(front, shown, "door", Style{Foreground: Color{255, 255, 255, 255}})
	mustOK(t, err)
	back, err := tree.MountPin(pins, shown, Pin{Point: Vec3{0, 0, -1}, Rank: 3})
	mustOK(t, err)
	_, err = tree.MountLabel(back, shown, "yard", Style{Foreground: Color{255, 255, 255, 255}})
	mustOK(t, err)
	if report, err := tree.PinReport(front); err != nil || report.State != PinNowhere {
		t.Fatalf("before a publication: %+v %v", report, err)
	}
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(Size{40, 16}))
	report, err := tree.PinReport(front)
	if err != nil || report.State != PinShown || report.Side != PlaceRight || report.At.Size != (Size{4, 1}) || report.Depth <= 0 {
		t.Fatalf("the front: %+v %v", report, err)
	}
	if cell := publishedCell(t, tree, report.At.Origin.X, report.At.Origin.Y); cell.Glyph != "d" {
		t.Fatalf("the word's first cell holds %q", cell.Glyph)
	}
	if hidden, err := tree.PinReport(back); err != nil || hidden.State != PinBehind || hidden.Depth <= report.Depth {
		t.Fatalf("the back: %+v %v", hidden, err)
	}
	mustOK(t, tree.SetPin(back, Pin{Point: Vec3{0, 0, -1}, Through: true, Over: true}))
	mustOK(t, tree.SetPins(pins, PinsOptions{Crowd: true}))
	mustOK(t, tree.Publish(Size{40, 16}))
	if through, err := tree.PinReport(back); err != nil || through.State != PinShown {
		t.Fatalf("shown through: %+v %v", through, err)
	}
	if _, err := tree.MountPin(front, shown, Pin{}); err != InvalidArgument {
		t.Fatalf("a pin in a pin = %v", err)
	}
	if err := tree.SetPin(front, Pin{Side: 9}); err != InvalidArgument {
		t.Fatalf("a side out of range = %v", err)
	}
}
