package argand

import (
	"errors"
	"strings"
	"testing"
)

func TestTypedTablePage(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := TableOptions{Columns: []TableColumn{{Title: "Name"}},
		Rows: [][]string{{"A"}, {"B"}}, Page: &TablePage{RowCount: 10000, Start: 95},
		State: &TableState{Selected: 95, FirstRow: 95}}
	node, err := tree.MountTable(Node{}, MountOptions{Enabled: true}, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 14, Rows: 3}))
	view, err := tree.Table(node)
	mustOK(t, err)
	if view.FirstRow != 95 || view.VisibleRows != 2 || view.State.Selected != 95 {
		t.Fatalf("table view = %+v", view)
	}
	mustOK(t, tree.SetTable(node, TableState{Selected: 99, FirstRow: 98}))
	options.State = nil
	options.Page.Start = 98
	options.Rows = [][]string{{"C"}, {"D"}}
	mustOK(t, tree.ConfigureTable(node, options))
	mustOK(t, tree.Publish(Size{Columns: 14, Rows: 3}))
	view, err = tree.Table(node)
	mustOK(t, err)
	if view.FirstRow != 98 || view.State.Selected != 99 {
		t.Fatalf("table view after paging = %+v", view)
	}
	for _, mark := range []string{"\u25b4", "^"} {
		options.ASCII = mark == "^"
		options.State = &TableState{Selected: TableNone, Sort: TableSort{Order: TableAscending}}
		mustOK(t, tree.ConfigureTable(node, options))
		mustOK(t, tree.Publish(Size{Columns: 14, Rows: 3}))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, _ := frame.Cell(Point{X: 6})
		if cell.Glyph != mark {
			t.Fatalf("sort mark = %q, not %q", cell.Glyph, mark)
		}
	}
	options.Rows = [][]string{{"extra", "cell"}}
	if err := tree.ConfigureTable(node, options); err != InvalidArgument {
		t.Fatalf("configure ragged rows = %v", err)
	}
}

func TestTableOfNumbers(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := TableOptions{Columns: []TableColumn{{Title: "Name", Width: 6}, {Title: "Cost", Align: AlignEnd, Decimals: 1, Numeric: true}},
		Rows:  [][]string{{"a", "10"}, {"b", "9.5"}, {"c", ""}, {"d", "11"}},
		State: &TableState{Selected: TableNone, Sort: TableSort{Order: TableAscending, Column: 1}}, Position: true}
	node, err := tree.MountTable(Node{}, MountOptions{Enabled: true}, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 20, Rows: 3}))
	frame, err := tree.Frame()
	mustOK(t, err)
	for _, want := range []struct {
		at    Point
		glyph string
	}{{Point{X: 1, Y: 1}, "b"}, {Point{X: 16, Y: 1}, "."}, {Point{X: 1, Y: 2}, "a"}, {Point{X: 15, Y: 2}, "0"}, {Point{X: 19, Y: 1}, "\u2590"}} {
		if cell, _ := frame.Cell(want.at); cell.Glyph != want.glyph {
			t.Errorf("cell %+v = %q, not %q", want.at, cell.Glyph, want.glyph)
		}
	}
	options.Columns[1].Align = AlignStart
	if err := tree.ConfigureTable(node, options); !errors.Is(err, InvalidArgument) {
		t.Fatalf("decimals without the end alignment: %v", err)
	}
}

func TestTableOfASource(t *testing.T) {
	source, err := NewRowSource(RowSourceOptions{Columns: 2})
	mustOK(t, err)
	defer source.Close()
	red := Color{200, 0, 0, 255}
	mustOK(t, source.Write(0, [][]RowCell{{{Text: "b"}, {Text: "2", Foreground: red}}, {{Text: "a"}, {Text: "10"}}}))
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := TableOptions{Columns: []TableColumn{{Title: "Name", Width: 6}, {Title: "Cost", Numeric: true}}, Source: source, Follow: true}
	node, err := tree.MountTable(Node{}, MountOptions{Enabled: true}, options)
	mustOK(t, err)
	size := Size{Columns: 14, Rows: 3}
	glyph := func(x, y uint32) Cell {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, _ := frame.Cell(Point{X: int32(x), Y: int32(y)})
		return cell
	}
	if cell := glyph(1, 1); cell.Glyph != "b" {
		t.Fatalf("first row = %q", cell.Glyph)
	}
	// One written row is one that is shown, and one that is added comes into view.
	mustOK(t, source.Write(1, [][]RowCell{{{Text: "c"}, {Text: "3"}}, {{Text: "d"}, {Text: "4"}}}))
	if cell := glyph(1, 2); cell.Glyph != "d" {
		t.Fatalf("last row = %q", cell.Glyph)
	}
	view, err := tree.Table(node)
	mustOK(t, err)
	if view.Rows != 3 || view.FirstRow != 1 || view.Sorting {
		t.Fatalf("table view = %+v", view)
	}
	have, err := source.View()
	mustOK(t, err)
	if have.Rows != 3 || have.Columns != 2 || have.Revision == 0 {
		t.Fatalf("source view = %+v", have)
	}
	mustOK(t, tree.SetTable(node, TableState{Selected: TableNone, Sort: TableSort{Order: TableDescending, Column: 1}}))
	if row, err := tree.TableRow(node, 0); err != nil || row != 2 {
		t.Fatalf("first row by cost = %d, %v", row, err)
	}

	// Refused, and nothing is changed.
	if err := source.Write(0, [][]RowCell{{{Text: "x"}}}); err != InvalidArgument {
		t.Fatalf("a row of one cell = %v", err)
	}
	if err := source.Write(0, [][]RowCell{{{Text: "x"}, {Text: "1"}}, {{Text: "y"}}}); err != InvalidArgument {
		t.Fatalf("ragged rows = %v", err)
	}
	if err := source.Write(9, [][]RowCell{{{Text: "x"}, {Text: "1"}}}); err == nil {
		t.Fatal("a row past the end was taken")
	}
	mixed := options
	mixed.Rows = [][]string{{"x", "1"}}
	if err := tree.ConfigureTable(node, mixed); err != InvalidArgument {
		t.Fatalf("rows and a source = %v", err)
	}
	if after, _ := source.View(); after != have {
		t.Fatalf("source view after refusals = %+v", after)
	}
	mustOK(t, source.Resize(1))
	source.Close()
	glyph(0, 0)
	if view, err = tree.Table(node); err != nil || view.Rows != 0 {
		t.Fatalf("after closing = %+v, %v", view, err)
	}
	if err := source.Resize(2); err != StaleReference {
		t.Fatalf("a closed source = %v", err)
	}
	if err := tree.ConfigureTable(node, options); err != StaleReference {
		t.Fatalf("a table of a closed source = %v", err)
	}
}

func TestTableKindsStatesAndColumnsThatMove(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := TableOptions{Columns: []TableColumn{{Title: "Host", Width: 4}, {Title: "Up", Width: 6, Kind: TableKindTime},
		{Title: "Is", Width: 6, Kind: TableKindState}, {Title: "Load", Width: 8, Kind: TableKindBar, Maximum: 10, Ink: Color{9, 8, 7, 255}}},
		Rows: [][]string{{"web", "187", "up", "5"}, {"db", "42", "down", "10"}}, SelectCells: true, Sideways: true, PinnedColumns: 1,
		Resizable: true, States: []TableStateMark{{Name: "up", Mark: "+", Ink: Color{0, 200, 0, 255}}, {Name: "down", Mark: "-"}}}
	node, err := tree.MountTable(Node{}, MountOptions{Enabled: true, Focusable: true}, options)
	mustOK(t, err)
	size := Size{Columns: 40, Rows: 3}
	mustOK(t, tree.Publish(size))
	if row := rowText(t, tree, 1, 40); !strings.Contains(row, "3:07") || !strings.Contains(row, "+ up") {
		t.Fatalf("a row of kinds = %q", row)
	}
	state := TableState{Selected: 1, Column: 2, Sort: TableSort{Order: TableDescending, Column: 2}}
	mustOK(t, tree.SetTable(node, state))
	view, err := tree.Table(node)
	mustOK(t, err)
	if view.State != state {
		t.Fatalf("state = %+v", view.State)
	}
	mustOK(t, tree.SetFocus(node))
	pressKey(t, tree, KeyRight, 0)
	event, err := DecodeTableIntent(nextIntent(t, tree))
	mustOK(t, err)
	if event.Kind != TableSelected || event.Index != 1 || event.Column != 3 {
		t.Fatalf("event = %+v", event)
	}
	mustOK(t, tree.ResizeTableColumn(node, 0, 9))
	mustOK(t, tree.Publish(size))
	widths, err := tree.TableWidths(node, 4)
	mustOK(t, err)
	if len(widths) != 4 || widths[0] != 9 {
		t.Fatalf("widths = %v", widths)
	}
	options.Bare = true
	mustOK(t, tree.ConfigureTable(node, options))
	mustOK(t, tree.Publish(size))
	if row := rowText(t, tree, 0, 40); !strings.HasPrefix(row, " db ") {
		t.Fatalf("the first row without headings = %q", row)
	}
	options.States[0].Name = ""
	_, tooMany := tree.TableWidths(node, 9)
	for at, err := range []error{tooMany, tree.ResizeTableColumn(node, 9, 5), tree.ConfigureTable(node, options)} {
		if err == nil {
			t.Errorf("%d was not refused", at)
		}
	}
	if _, err := DecodeTableIntent(EventIntent{Intent: Intent{Kind: NotificationIntentKind}}); err == nil {
		t.Error("an intent of another kind was decoded")
	}
}

func nextIntent(t *testing.T, tree *Tree) EventIntent {
	t.Helper()
	intent, waiting, err := tree.PeekEventIntent()
	mustOK(t, err)
	if !waiting {
		t.Fatal("no intent waits")
	}
	mustOK(t, tree.PopIntent())
	return intent
}

func rowText(t *testing.T, tree *Tree, y, columns int32) string {
	t.Helper()
	frame, err := tree.Frame()
	mustOK(t, err)
	var row strings.Builder
	for x := int32(0); x < columns; x++ {
		cell, err := frame.Cell(Point{X: x, Y: y})
		mustOK(t, err)
		if cell.Glyph == "" {
			row.WriteByte(' ')
		}
		row.WriteString(cell.Glyph)
	}
	return row.String()
}
