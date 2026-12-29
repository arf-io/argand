package argand

import (
	"errors"
	"testing"
)

func TestReadingTellsTheScreen(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	if _, err := tree.Read(false); err != WrongPhase {
		t.Fatalf("before a publication = %v", err)
	}
	keys := MountOptions{Enabled: true, Focusable: true, HitTestable: true}
	button, err := tree.MountButton(Node{}, keys, "Save", nil)
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(Size{12, 1}))
	mustOK(t, tree.SetFocus(button))
	reading, err := tree.Read(true)
	mustOK(t, err)
	if len(reading.Items) != 1 || reading.Text != "button \"Save\", focused\n" {
		t.Fatalf("the reading: %+v", reading)
	}
	item := reading.Items[0]
	if item.Node != button || item.Role != RoleButton || item.State != ReadingFocused || item.Name != "Save" ||
		item.Bounds.Size.Rows != 1 || item.Level != 0 || item.Places != 0 {
		t.Fatalf("the button: %+v", item)
	}
	mustOK(t, tree.SetName(button, "Save the draft"))
	if name, err := tree.Name(button); err != nil || name != "Save the draft" {
		t.Fatalf("the name: %q %v", name, err)
	}
	reading, err = tree.Read(false)
	mustOK(t, err)
	if reading.Items[0].Name != "Save the draft" {
		t.Fatalf("under its name: %+v", reading)
	}
	if err := tree.SetName(button, "\xff"); err != InvalidArgument {
		t.Fatalf("a name that is no text = %v", err)
	}
	if RoleListItem.String() != "list item" || RoleHeading.String() != "heading" || Role(9999).String() != "" {
		t.Fatal("the names of roles")
	}
}

func TestReadingOfAScene(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(`[{"op":"label","id":"l","text":"12 %","says":"Load"}]`))
	if _, err := scene.Read(false); !errors.Is(err, WrongPhase) {
		t.Fatalf("before a picture = %v", err)
	}
	_, err = scene.Render(Size{12, 1})
	mustOK(t, err)
	reading, err := scene.Read(false)
	if err != nil || len(reading.Items) != 1 || reading.Items[0].Name != "Load" || !reading.Items[0].Node.IsZero() {
		t.Fatalf("the scene: %+v %v", reading, err)
	}
}
