package argand

import (
	"reflect"
	"testing"
)

func TestPaletteCommandMatchesChoosesAndConfigures(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	items := []MenuItem{{Label: "File"}, {Label: "New", Shortcut: "Ctrl+N", Depth: 1, ID: 1},
		{Label: "Save", Depth: 1, ID: 2}, {Label: "Save As", Depth: 1, ID: 3}, {Label: "View"},
		{Label: "Zoom", Depth: 1, Disabled: true}, {Label: "In", Depth: 2, ID: 5}, {Label: "Help", ID: 6}}
	node, err := tree.MountPaletteCommand(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true},
		PaletteCommandOptions{Items: items, Placeholder: "Find", ASCII: true})
	mustOK(t, err)
	size := Size{Columns: 40, Rows: 10}
	mustOK(t, tree.Publish(size))
	mustOK(t, tree.SetFocus(node))
	if state, err := tree.PaletteCommand(node); must(t, state, err) != (PaletteCommandState{5, 5, 1}) {
		t.Fatalf("every command: %+v", state)
	}
	mustOK(t, tree.SetPaletteQuery(node, "sav"))
	if matches, err := tree.PaletteMatches(node); !reflect.DeepEqual(must(t, matches, err), []uint{2, 3}) {
		t.Fatalf("sav: %v", matches)
	}
	send := func(input Input) {
		t.Helper()
		_, err := tree.Dispatch(0, input, DispatchPolicy{})
		mustOK(t, err)
	}
	send(Input{Kind: TextEvent, Text: "a"})
	if query, err := tree.PaletteQuery(node); must(t, query, err) != "sava" {
		t.Fatalf("typed: %q", query)
	}
	send(Input{Kind: KeyEvent, Key: KeyInput{Code: KeyBackspace, State: KeyPress}})
	send(Input{Kind: KeyEvent, Key: KeyInput{Code: KeyDown, State: KeyPress}})
	send(Input{Kind: KeyEvent, Key: KeyInput{Code: KeyEnter, State: KeyPress}})
	var chosen MenuChosen
	for {
		intent, found, err := tree.PeekIntent()
		mustOK(t, err)
		if !found {
			break
		}
		if decoded, err := DecodeMenuIntent(intent); err == nil {
			chosen = decoded
		}
		mustOK(t, tree.PopIntent())
	}
	if chosen != (MenuChosen{ID: 3, Index: 3}) {
		t.Fatalf("chosen: %+v", chosen)
	}
	mustOK(t, tree.SetPaletteQuery(node, "zi"))
	if state, err := tree.PaletteCommand(node); must(t, state, err) != (PaletteCommandState{5, 1, MenuNone}) {
		t.Fatalf("under an item that is off: %+v", state)
	}
	mustOK(t, tree.ConfigurePaletteCommand(node, PaletteCommandOptions{Items: []MenuItem{{Label: "Zip", ID: 9}}}))
	if state, err := tree.PaletteCommand(node); must(t, state, err) != (PaletteCommandState{1, 1, 0}) {
		t.Fatalf("configured: %+v", state)
	}
	if tree.SetPaletteQuery(node, "two\nlines") == nil {
		t.Fatal("a query of two lines was taken")
	}
	if tree.ConfigurePaletteCommand(node, PaletteCommandOptions{Items: []MenuItem{{Label: "Deep", Depth: 1}}}) == nil {
		t.Fatal("items that start deep were taken")
	}
}
