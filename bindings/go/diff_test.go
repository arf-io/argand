package argand

import (
	"fmt"
	"strings"
	"testing"
)

const testPatch = "--- a/x.txt\n+++ b/x.txt\n@@ -1,2 +1,2 @@ top\n-one\n+two\n same\n"

func testTexts() (string, string) {
	var before strings.Builder
	for line := 1; line <= 20; line++ {
		fmt.Fprintf(&before, "line %d\n", line)
	}
	return before.String(), strings.Replace(before.String(), "line 3\n", "line 3 n\u00f6w\n", 1)
}

func TestDiffOfTwoTexts(t *testing.T) {
	before, after := testTexts()
	diff, err := NewDiff(before, after, DiffOptions{})
	mustOK(t, err)
	info, err := diff.Info()
	mustOK(t, err)
	if info.Removed != 1 || info.Added != 1 || info.Files != 0 || info.Sections != 2 {
		t.Fatalf("info = %+v", info)
	}
	var gone DiffLine
	for index := uint32(0); index < info.Lines && gone.Kind != DiffRemoved; index++ {
		gone, err = diff.Line(index)
		mustOK(t, err)
	}
	became, err := diff.Line(gone.Other)
	mustOK(t, err)
	if gone.Text != "line 3" || gone.Before != 3 || gone.After != 0 || became.Kind != DiffAdded || became.Text != "line 3 n\u00f6w" || became.After != 3 {
		t.Fatalf("%+v became %+v", gone, became)
	}
	marked := ""
	for _, mark := range became.Marks {
		marked += became.Text[mark.Begin:mark.End]
	}
	if !strings.Contains(marked, "n\u00f6w") {
		t.Fatalf("marked %q", marked)
	}
	last, err := diff.Section(1)
	mustOK(t, err)
	if last.Kind != DiffUnchanged || last.Count == 0 {
		t.Fatalf("section = %+v", last)
	}
	if out, err := diff.Apply(0, before); err != nil || out != after {
		t.Fatalf("applied = %q, %v", out, err)
	}
	if _, err := diff.Apply(0, "something else\n"); err == nil {
		t.Error("applied to another text")
	}
	if _, err := diff.Line(999); err == nil {
		t.Error("read a line that is not there")
	}
	diff.Close()
	diff.Close()
	if _, err := diff.Info(); err != StaleReference {
		t.Fatalf("info of a closed one = %v", err)
	}
	empty, err := NewDiff("", "", DiffOptions{})
	mustOK(t, err)
	defer empty.Close()
	if out, err := empty.Apply(0, ""); err != nil || out != "" {
		t.Fatalf("nothing applied to nothing = %q, %v", out, err)
	}
}

func TestDiffOfAPatch(t *testing.T) {
	diff, err := NewPatchDiff(testPatch, DiffOptions{})
	mustOK(t, err)
	defer diff.Close()
	file, err := diff.Section(0)
	mustOK(t, err)
	part, err := diff.Section(1)
	mustOK(t, err)
	if file.Kind != DiffFile || file.Title != "x.txt" || part.Kind != DiffChanged || part.Title != "top" {
		t.Fatalf("sections = %+v, %+v", file, part)
	}
	if out, err := diff.Apply(0, "one\nsame\n"); err != nil || out != "two\nsame\n" {
		t.Fatalf("applied = %q, %v", out, err)
	}
	if _, err := NewPatchDiff("no patch", DiffOptions{}); err == nil {
		t.Error("read a patch out of a text that is none")
	}
}

func TestDiffView(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	style := DefaultDiffStyle()
	style.Added.Background = Color{1, 2, 3, 255}
	options := DiffViewOptions{Style: &style}
	options.Before, options.After = testTexts()
	node, err := tree.MountDiff(Node{}, MountOptions{Enabled: true, Focusable: true}, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 12}))
	first, err := tree.Diff(node)
	mustOK(t, err)
	if first.SideBySide || first.Info.Added != 1 || first.State != (DiffState{Section: DiffNone, Line: DiffNone}) {
		t.Fatalf("shown = %+v", first)
	}
	frame, err := tree.Frame()
	mustOK(t, err)
	if cell, err := frame.Cell(Point{X: 39, Y: 3}); err != nil || cell.Style.Background != style.Added.Background {
		t.Fatalf("an added line is on %+v, %v", cell.Style.Background, err)
	}
	folded := first.Info.Sections - 1
	if is, err := tree.DiffFolded(node, folded); err != nil || !is {
		t.Fatalf("what did not change is folded: %t, %v", is, err)
	}
	mustOK(t, tree.FoldDiff(node, folded, false))
	if shown, err := tree.Diff(node); err != nil || shown.Rows <= first.Rows {
		t.Fatalf("unfolded = %+v, %v", shown, err)
	}
	mustOK(t, tree.FoldDiff(node, DiffNone, true))
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 12}))
	mustOK(t, tree.SetFocus(node))
	pressKey(t, tree, KeyDown, 0)
	event, err := DecodeDiffIntent(nextIntent(t, tree))
	mustOK(t, err)
	if event.Kind != DiffSelected || event.Section != 0 {
		t.Fatalf("event = %+v", event)
	}
	added := uint32(0)
	for ; ; added++ {
		line, err := tree.DiffLine(node, added)
		mustOK(t, err)
		if line.Kind == DiffAdded {
			break
		}
	}
	mustOK(t, tree.SetDiff(node, DiffState{Section: DiffNone, Line: added}))
	options.Layout = DiffSideBySide
	mustOK(t, tree.ConfigureDiff(node, options))
	mustOK(t, tree.Publish(Size{Columns: 80, Rows: 12}))
	view, err := tree.Diff(node)
	mustOK(t, err)
	if !view.SideBySide || view.State.Line != added || view.State.Section != 0 {
		t.Fatalf("side by side = %+v", view)
	}
	if section, err := tree.DiffSection(node, 0); err != nil || section.Kind != DiffChanged || section.Added != 1 {
		t.Fatalf("section = %+v, %v", section, err)
	}
	both := options
	both.Patch = testPatch
	_, noSection := tree.DiffSection(node, 99)
	for at, err := range []error{noSection, tree.ConfigureDiff(node, DiffViewOptions{Patch: "no patch"}), tree.ConfigureDiff(node, both),
		tree.SetDiff(node, DiffState{Section: DiffNone, Line: 9999}), tree.FoldDiff(node, 99, true)} {
		if err == nil {
			t.Errorf("%d was not refused", at)
		}
	}
	if after, err := tree.Diff(node); err != nil || after != view {
		t.Fatalf("what was refused changed %+v to %+v, %v", view, after, err)
	}
}

func TestDiffOutOfRows(t *testing.T) {
	sources := [2]*RowSource{}
	for index := range sources {
		source, err := NewRowSource(RowSourceOptions{Columns: 1})
		mustOK(t, err)
		defer source.Close()
		mustOK(t, source.Write(0, [][]RowCell{{{Text: "one"}}, {{Text: "two"}}}))
		sources[index] = source
	}
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err := tree.MountDiff(Node{}, MountOptions{Enabled: true}, DiffViewOptions{BeforeSource: sources[0], AfterSource: sources[1]})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 5}))
	mustOK(t, sources[1].Write(1, [][]RowCell{{{Text: "three"}}}))
	mustOK(t, tree.Tick(1, MotionFull))
	mustOK(t, tree.Publish(Size{Columns: 40, Rows: 5}))
	if view, err := tree.Diff(node); err != nil || view.Info.Removed != 1 || view.Info.Added != 1 {
		t.Fatalf("view = %+v, %v", view, err)
	}
	line, err := tree.DiffLine(node, 1)
	mustOK(t, err)
	if line.Text != "two" || line.Kind != DiffRemoved {
		t.Fatalf("before and after were taken for one another: %+v", line)
	}
	// Turned round, and one source for both.
	mustOK(t, tree.ConfigureDiff(node, DiffViewOptions{BeforeSource: sources[1], AfterSource: sources[0]}))
	line, err = tree.DiffLine(node, 1)
	mustOK(t, err)
	if line.Text != "three" {
		t.Fatalf("turned round = %+v", line)
	}
	mustOK(t, tree.ConfigureDiff(node, DiffViewOptions{BeforeSource: sources[0], AfterSource: sources[0]}))
	if view, err := tree.Diff(node); err != nil || view.Info.Removed != 0 {
		t.Fatalf("a text and itself = %+v, %v", view, err)
	}
	mustOK(t, tree.ConfigureDiff(node, DiffViewOptions{Before: "one\n", AfterSource: sources[0]}))
}
