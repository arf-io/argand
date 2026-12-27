package argand

import (
	"bytes"
	"errors"
	"reflect"
	"strings"
	"testing"
)

// After tests/consumer/clipboard.c and tests/consumer/links.c.

const linkOne, linkTwo = "https://example.org/one", "https://example.org/two"

var linkInk = Style{Foreground: Color{Red: 235, Green: 240, Blue: 250, Alpha: 255}}

func controlKey(code uint32) Input {
	return Input{Kind: KeyEvent, Key: KeyInput{Code: code, Modifiers: ModControl}}
}

func treeLinks(t *testing.T, tree *Tree) []LinkRun {
	t.Helper()
	frame, err := tree.Frame()
	links, linksErr := must(t, frame, err).Links()
	return must(t, links, linksErr)
}

// badge draws two linked letters and answers a copy with a word of its own.
type badge struct{ ComponentBase }

func (badge) Measure(*Measure, Constraints) (Size, error) { return Size{Columns: 4, Rows: 1}, nil }

func (badge) Paint(paint *Paint, _ Size) error {
	return errors.Join(paint.Link(linkOne), paint.Glyph(Point{}, "a", 1, linkInk), paint.Glyph(Point{X: 1}, "b", 1, linkInk),
		paint.Link(""), paint.Glyph(Point{X: 2}, "c", 1, linkInk))
}

func (badge) Event(event *Event) error {
	if event.Kind() != CopyEvent {
		return nil
	}
	return errors.Join(event.Copy("badge ✓"), event.Consume())
}

func TestClipboardKeys(t *testing.T) {
	for code, want := range map[uint32]EventKind{'c': CopyEvent, 'x': CutEvent, 'v': PasteEvent, 'a': SelectAllEvent} {
		if kind, ok := ClipboardKey(controlKey(code).Key); !ok || kind != want {
			t.Errorf("Ctrl+%c asks for %v, %t", code, kind, ok)
		}
	}
	released := controlKey('c').Key
	released.State = KeyRelease
	for _, key := range []KeyInput{{Code: 'c'}, released} {
		if kind, ok := ClipboardKey(key); ok {
			t.Errorf("%+v asks for %v", key, kind)
		}
	}
}

func TestClipboardInATree(t *testing.T) {
	tree, err := NewTree()
	defer must(t, tree, err).Close()
	editor, err := NewEditor("draft ☾", EditorOptions{SingleLine: true})
	defer must(t, editor, err).Close()
	node, err := tree.MountEditorView(Node{}, MountOptions{Enabled: true, Focusable: true}, EditorViewOptions{Editor: editor})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 20, Rows: 1}))
	if takes, err := tree.TakesText(); must(t, takes, err) {
		t.Error("a paste goes somewhere without a focus")
	}
	mustOK(t, tree.SetFocus(node))
	if takes, err := tree.TakesText(); !must(t, takes, err) {
		t.Error("the editor does not take a paste")
	}
	asked := DispatchPolicy{Clipboard: true}
	send := func(input Input, policy DispatchPolicy) Dispatch {
		t.Helper()
		report, err := tree.Dispatch(1, input, policy)
		return must(t, report, err)
	}
	copied := func(want string) {
		t.Helper()
		if text, err := tree.Copied(); must(t, text, err) != want {
			t.Errorf("copied %q, not %q", text, want)
		}
	}
	send(Input{Kind: SelectAllEvent}, DispatchPolicy{})
	if send(controlKey('c'), DispatchPolicy{}).Copied {
		t.Error("a key copies though nobody asked for a clipboard")
	}
	copied("")
	if !send(controlKey('a'), asked).Consumed || !send(controlKey('c'), asked).Copied {
		t.Error("Ctrl+A and Ctrl+C do not copy")
	}
	copied("draft ☾")
	mustOK(t, editor.SetPrivate(true))
	if private, err := editor.Private(); !must(t, private, err) || send(Input{Kind: CutEvent}, asked).Copied {
		t.Error("a private document is copied")
	}
	mustOK(t, editor.SetPrivate(false))
	if !send(Input{Kind: CutEvent}, asked).Copied {
		t.Error("a cut copies nothing")
	}
	send(Input{Kind: PasteEvent, Text: "a\x1b[Ab"}, asked)
	if value, err := editor.Value(); must(t, value, err) != "a[Ab" {
		t.Errorf("pasted %q", value)
	}
	mustOK(t, tree.Copy("a button's"))
	if !send(Input{Kind: TextEvent, Text: "!"}, asked).Copied {
		t.Error("what the program copied is not reported")
	}
	copied("a button's")
}

func TestClipboardAndLinksOfAComponent(t *testing.T) {
	tree, err := NewTree()
	defer must(t, tree, err).Close()
	node, err := tree.Mount(Node{}, MountOptions{Enabled: true, Focusable: true}, badge{})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 4, Rows: 1}))
	if links := treeLinks(t, tree); !reflect.DeepEqual(links, []LinkRun{{Columns: 2, Address: linkOne}}) {
		t.Errorf("links = %+v", links)
	}
	mustOK(t, tree.SetFocus(node))
	report, err := tree.Dispatch(1, Input{Kind: CopyEvent}, DispatchPolicy{})
	text, copyErr := tree.Copied()
	if !must(t, report, err).Copied || must(t, text, copyErr) != "badge ✓" {
		t.Errorf("copied %q, %+v", text, report)
	}
}

func TestClipboardAndLinksOfAScene(t *testing.T) {
	scene, err := NewScene(nil)
	defer must(t, scene, err).Close()
	mustOK(t, scene.Command(`[{"op":"box","kind":"column","id":"root"},
		{"op":"label","id":"l","parent":"root","text":"docs","foreground":"#ffffff","link":"`+linkOne+`"},
		{"op":"prompt","id":"p","parent":"root","text":"inner","focusable":true}]`))
	frame, err := scene.Render(Size{Columns: 20, Rows: 4})
	links, linksErr := must(t, frame, err).Links()
	if !reflect.DeepEqual(must(t, links, linksErr), []LinkRun{{Columns: 4, Address: linkOne}}) {
		t.Errorf("links = %+v", links)
	}
	mustOK(t, scene.Command(`{"op":"focus","id":"p"}`))
	_, err = scene.Render(Size{Columns: 20, Rows: 4})
	mustOK(t, err)
	if takes, err := scene.TakesText(); !must(t, takes, err) {
		t.Error("the prompt does not take a paste")
	}
	report, err := scene.DispatchReport(1, controlKey('a'), DispatchPolicy{Clipboard: true})
	if !must(t, report, err).Consumed {
		t.Error("Ctrl+A selects nothing")
	}
	report, err = scene.DispatchReport(2, Input{Kind: CopyEvent}, DispatchPolicy{})
	text, copyErr := scene.Copied()
	if !must(t, report, err).Copied || must(t, text, copyErr) != "inner" {
		t.Errorf("copied %q, %+v", text, report)
	}
	mustOK(t, scene.Copy("whole"))
	if text, err := scene.Copied(); must(t, text, err) != "whole" {
		t.Errorf("copied %q", text)
	}
}

type brokenWriter struct{ error }

func (w brokenWriter) Write([]byte) (int, error) { return 0, w.error }

func TestCopyToTerminal(t *testing.T) {
	var out bytes.Buffer
	status, err := CopyToTerminal(&out, "hié", 0)
	if must(t, status, err) != CopySent || out.String() != "\x1b]52;c;aGnDqQ==\a" {
		t.Errorf("status %v, %q", status, out.String())
	}
	out.Reset()
	for text, want := range map[string]CopyStatus{"": CopyNone, strings.Repeat("x", 13): CopyTooLong} {
		if status, err := CopyToTerminal(&out, text, 12); must(t, status, err) != want || out.Len() != 0 {
			t.Errorf("status %v for %q, %d bytes", status, text, out.Len())
		}
	}
	gone := errors.New("gone")
	if _, err := CopyToTerminal(brokenWriter{gone}, "x", 0); !errors.Is(err, gone) {
		t.Errorf("a writer's failure is %v", err)
	}
}

func TestLinksOfLabelsAndTables(t *testing.T) {
	tree, err := NewTree()
	defer must(t, tree, err).Close()
	label, err := tree.MountLink(Node{}, MountOptions{Enabled: true}, "水 docs", linkInk, linkOne)
	mustOK(t, err)
	size := Size{Columns: 12, Rows: 3}
	mustOK(t, tree.Publish(size))
	if links := treeLinks(t, tree); !reflect.DeepEqual(links, []LinkRun{{Columns: 7, Address: linkOne}}) {
		t.Errorf("links = %+v", links)
	}
	frame, err := tree.Frame()
	cell, cellErr := must(t, frame, err).Cell(Point{X: 1})
	if must(t, cell, cellErr).Link != linkOne {
		t.Errorf("the second cell of a wide glyph leads to %q", cell.Link)
	}
	for _, address := range []string{"two words", "https://example.org/é", "a\x1bb"} {
		if err := tree.SetLink(label, "docs", linkInk, address); !errors.Is(err, InvalidArgument) {
			t.Errorf("%q is taken: %v", address, err)
		}
	}
	mustOK(t, tree.SetLink(label, "docs", linkInk, ""))
	mustOK(t, tree.Publish(size))
	if links := treeLinks(t, tree); links != nil {
		t.Errorf("links = %+v", links)
	}

	rows, err := NewTree()
	defer must(t, rows, err).Close()
	table := TableOptions{Columns: []TableColumn{{Title: "Name", Width: 5}, {Title: "Page", Width: 5}},
		Rows: [][]string{{"ant", "one"}, {"bee", "two"}}, Links: [][]string{{"", linkOne}, {"", linkTwo}}, LinkForeground: linkInk.Foreground}
	_, err = rows.MountTable(Node{}, MountOptions{Enabled: true}, table)
	mustOK(t, err)
	mustOK(t, rows.Publish(size))
	links := treeLinks(t, rows)
	if len(links) != 2 || links[0].At.Y != 1 || links[0].Address != linkOne || links[1].At.Y != 2 || links[1].Address != linkTwo {
		t.Errorf("links = %+v", links)
	}
	shown, err := rows.Frame()
	mustOK(t, err)
	name, nameErr := shown.Cell(Point{X: 0, Y: 2})
	page, pageErr := shown.Cell(links[1].At)
	if must(t, page, pageErr).Style.Foreground != linkInk.Foreground || must(t, name, nameErr).Style.Foreground == linkInk.Foreground {
		t.Errorf("a linked cell is %v, one beside it %v", page.Style.Foreground, name.Style.Foreground)
	}
	table.Links = [][]string{{linkOne}}
	if _, err := rows.MountTable(Node{}, MountOptions{Enabled: true}, table); err == nil {
		t.Error("links in another shape than the rows are taken")
	}
}

func TestLinksOfASurface(t *testing.T) {
	frame, err := NewOffscreenFrame(Size{Columns: 6, Rows: 1})
	defer must(t, frame, err).Close()
	surface, err := frame.Surface()
	mustOK(t, err)
	mustOK(t, surface.Link(linkTwo))
	mustOK(t, surface.Glyph(Point{X: 1}, "b", 1, linkInk, 0))
	mustOK(t, surface.Link(""))
	mustOK(t, surface.Glyph(Point{X: 2}, "c", 1, linkInk, 0))
	links, err := frame.Frame().Links()
	if !reflect.DeepEqual(must(t, links, err), []LinkRun{{At: Point{X: 1}, Columns: 1, Address: linkTwo}}) {
		t.Errorf("links = %+v", links)
	}
	if err := surface.Link("no spaces"); !errors.Is(err, InvalidArgument) {
		t.Errorf("an address with a space is taken: %v", err)
	}
}
