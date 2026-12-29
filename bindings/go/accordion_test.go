package argand

import "testing"

func TestAccordionOpenCloseAndConfigure(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	titles := []string{"One", "Two", "Three"}
	node, err := tree.MountAccordion(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true},
		AccordionOptions{Titles: titles, Open: []uint{0}})
	mustOK(t, err)
	for _, text := range []string{"first", "second", "third"} {
		_, err := tree.MountLabel(node, MountOptions{Enabled: true}, text, Style{Foreground: Color{235, 240, 250, 255}})
		mustOK(t, err)
	}
	size := Size{Columns: 30, Rows: 8}
	glyph := func(x, y int32) string {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, err := frame.Cell(Point{X: x, Y: y})
		return must(t, cell, err).Glyph
	}
	toggles := func() []AccordionToggle {
		t.Helper()
		var seen []AccordionToggle
		for {
			intent, ok, err := tree.PeekIntent()
			mustOK(t, err)
			if !ok {
				return seen
			}
			if intent.Kind == AccordionIntentKind {
				toggle, err := DecodeAccordionIntent(intent)
				mustOK(t, err)
				seen = append(seen, toggle)
			}
			mustOK(t, tree.PopIntent())
		}
	}
	if glyph(3, 0) != "O" || glyph(0, 1) != "f" || glyph(3, 2) != "T" {
		t.Fatal("One's body is not below its title")
	}
	pointer := PointerInput{ID: 1, Position: Point{X: 3, Y: 2}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
	_, err = tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	pointer.Pressed = 0
	_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	if seen := toggles(); len(seen) != 1 || seen[0] != (AccordionToggle{Index: 1, Open: true}) {
		t.Fatalf("a press on Two gave %+v", seen)
	}
	if glyph(0, 3) != "s" {
		t.Fatal("Two's body is not below its title")
	}
	if state, err := tree.Accordion(node); err != nil || state != (AccordionState{Current: 1, Opened: 2}) {
		t.Fatalf("state %+v (%v)", state, err)
	}
	mustOK(t, tree.ConfigureAccordion(node, AccordionOptions{Titles: titles, Open: []uint{2}, Single: true}))
	mustOK(t, tree.SetSection(node, 0, true))
	if open, err := tree.SectionOpen(node, 2); err != nil || open {
		t.Fatalf("Three still open with single: %v (%v)", open, err)
	}
	if len(toggles()) != 0 {
		t.Fatal("the program's change emitted an intent")
	}
	if tree.ConfigureAccordion(node, AccordionOptions{Titles: titles, Open: []uint{3}}) == nil {
		t.Fatal("an open section past the titles was taken")
	}
	if tree.ConfigureAccordion(node, AccordionOptions{Titles: titles, Open: []uint{0, 1}, Single: true}) == nil {
		t.Fatal("two open sections were taken with single")
	}
	if tree.SetSection(node, 5, true) == nil {
		t.Fatal("a section past the titles was opened")
	}
	if _, err := tree.SectionOpen(node, 5); err == nil {
		t.Fatal("a section past the titles was read")
	}
}
