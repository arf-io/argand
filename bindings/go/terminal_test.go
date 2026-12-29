package argand

import (
	"testing"
)

func testTerminal(t *testing.T, options TerminalOptions) *Terminal {
	t.Helper()
	terminal, err := NewTerminal(options)
	mustOK(t, err)
	t.Cleanup(terminal.Close)
	return terminal
}

func typeInto(t *testing.T, terminal *Terminal, bytes string) TerminalInfo {
	t.Helper()
	taken, err := terminal.Write([]byte(bytes))
	mustOK(t, err)
	if taken != len(bytes) {
		t.Fatalf("%d of %d bytes were taken", taken, len(bytes))
	}
	info, err := terminal.Info()
	mustOK(t, err)
	return info
}

func TestTerminalWithoutATree(t *testing.T) {
	red := Color{200, 0, 0, 255}
	terminal := testTerminal(t, TerminalOptions{Size: Size{Columns: 10, Rows: 2}, Colors: TerminalColorScheme{Palette: []Color{{}, red}}})
	// A character cut in two, in a color of the palette.
	typeInto(t, terminal, "\x1b]2;kettle\a\x1b[31m\xc3")
	info := typeInto(t, terminal, "\xa9\x1b[0mtea\a\x1b[6n")
	if info.Title != "kettle" || info.Bells != 1 || info.Cursor != (Point{X: 4}) || !info.CursorVisible || info.Size != (Size{Columns: 10, Rows: 2}) {
		t.Fatalf("info = %+v", info)
	}
	cell, err := terminal.Cell(info.Top, 0)
	mustOK(t, err)
	if cell.Glyph != "\u00e9" || cell.Style.Foreground != red || cell.Columns != 1 {
		t.Fatalf("cell = %+v", cell)
	}
	line, err := terminal.Line(info.Top)
	mustOK(t, err)
	if line.Columns != 4 || line.Wraps || line.Revision == 0 {
		t.Fatalf("line = %+v", line)
	}
	// Its answer waits, and what is typed after it.
	used, err := terminal.Event(Input{Kind: KeyEvent, Key: KeyInput{Code: KeyUp}})
	mustOK(t, err)
	output, err := terminal.Output()
	mustOK(t, err)
	if !used || string(output) != "\x1b[1;5R\x1b[A" {
		t.Fatalf("used %t, output = %q", used, output)
	}
	mustOK(t, terminal.Sent(6))
	if output, err = terminal.Output(); err != nil || string(output) != "\x1b[A" {
		t.Fatalf("what is left = %q, %v", output, err)
	}
	if used, err = terminal.Event(Input{Kind: WheelEvent, Wheel: WheelInput{DY: 1}}); err != nil || used {
		t.Fatalf("a wheel the program did not ask for: used %t, %v", used, err)
	}
	mustOK(t, terminal.Resize(Size{Columns: 3, Rows: 2}))
	info, err = terminal.Info()
	mustOK(t, err)
	text, err := terminal.Text(TerminalRange{FirstLine: info.First, LastLine: info.Top + 1, LastColumn: 3})
	mustOK(t, err)
	if text != "\u00e9tea" {
		t.Fatalf("wrapped anew = %q", text)
	}
	if text, err = terminal.Text(TerminalRange{FirstLine: info.First, LastLine: info.First}); err != nil || text != "" {
		t.Fatalf("nothing = %q, %v", text, err)
	}
	mustOK(t, terminal.SetColors(TerminalColorScheme{Foreground: Color{1, 2, 3, 255}}))
	mustOK(t, terminal.Reset())
	if info, err = terminal.Info(); err != nil || info.Title != "" || info.Cursor != (Point{}) {
		t.Fatalf("after a reset = %+v, %v", info, err)
	}
	typeInto(t, terminal, "a")
	if cell, err = terminal.Cell(info.Top, 0); err != nil || cell.Style.Foreground != (Color{1, 2, 3, 255}) {
		t.Fatalf("in another color = %+v, %v", cell, err)
	}
}

func TestTerminalRefuses(t *testing.T) {
	if _, err := NewTerminal(TerminalOptions{Size: Size{Columns: 5000, Rows: 1}}); err != OutOfRange {
		t.Fatalf("too wide = %v", err)
	}
	terminal := testTerminal(t, TerminalOptions{Size: Size{Columns: 4, Rows: 2}, Scrollback: TerminalNoScrollback})
	info := typeInto(t, terminal, "1\r\n2\r\n3")
	if info.First != info.Top || info.Top != 1 {
		t.Fatalf("no lines are kept: %+v", info)
	}
	_, noCell := terminal.Cell(info.Top, 4)
	_, noLine := terminal.Line(0)
	for at, err := range []error{noCell, noLine, terminal.Sent(1), terminal.Sent(-1), terminal.Resize(Size{Columns: 3})} {
		if err != OutOfRange {
			t.Errorf("%d = %v", at, err)
		}
	}
	terminal.Close()
	terminal.Close()
	if _, err := terminal.Write([]byte("x")); err != StaleReference {
		t.Fatalf("closed = %v", err)
	}
}

func TestTerminalInATree(t *testing.T) {
	terminal := testTerminal(t, TerminalOptions{Colors: TerminalColorScheme{Background: Color{0, 0, 0, 255}}})
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := TerminalViewOptions{Terminal: terminal}
	node, err := tree.MountTerminal(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 12, Rows: 3}))
	info, err := terminal.Info()
	mustOK(t, err)
	first := info.Top
	if info = typeInto(t, terminal, "1\r\n2\r\n3\r\nfour words"); info.Size != (Size{Columns: 12, Rows: 3}) || info.Top != first+1 {
		t.Fatalf("it has the size of its view: %+v", info)
	}
	mustOK(t, tree.Publish(Size{Columns: 12, Rows: 3}))
	frame, err := tree.Frame()
	mustOK(t, err)
	if cell, err := frame.Cell(Point{Y: 2}); err != nil || cell.Glyph != "f" {
		t.Fatalf("shown = %+v, %v", cell, err)
	}
	mustOK(t, tree.SetFocus(node))
	pressKey(t, tree, KeyEnter, 0)
	intent := nextIntent(t, tree)
	event, err := DecodeTerminalIntent(intent)
	mustOK(t, err)
	if event.Kind != TerminalOutput || event.Count != 1 || intent.Kind != TerminalIntentKind {
		t.Fatalf("event = %+v", event)
	}
	if _, err := DecodeLanesIntent(intent); err == nil {
		t.Error("an intent of a terminal was decoded as one of lanes")
	}
	pressKey(t, tree, KeyPageUp, ModShift)
	event, err = DecodeTerminalIntent(nextIntent(t, tree))
	mustOK(t, err)
	if event.Kind != TerminalScrolled || event.Line != first {
		t.Fatalf("event = %+v", event)
	}
	mustOK(t, tree.ScrollTerminal(node, TerminalEnd))
	chosen := TerminalRange{FirstLine: first + 3, LastLine: first + 3, LastColumn: 4}
	mustOK(t, tree.SelectTerminal(node, &chosen))
	shown, err := tree.TerminalShown(node)
	mustOK(t, err)
	if !shown.Follows || shown.Line != first+1 || !shown.Selected || shown.Selection != chosen {
		t.Fatalf("shown = %+v", shown)
	}
	options.Fixed = true
	mustOK(t, tree.ConfigureTerminal(node, options))
	if after, err := tree.TerminalShown(node); err != nil || after != shown {
		t.Fatalf("configured with the same terminal = %+v, %v", after, err)
	}
	mustOK(t, tree.SelectTerminal(node, nil))
	if err := tree.SelectTerminal(node, &TerminalRange{FirstLine: 90, LastLine: 90, LastColumn: 1}); err == nil {
		t.Error("a line that is not there was selected")
	}
	terminal.Close()
	mustOK(t, tree.Publish(Size{Columns: 12, Rows: 3}))
	if err := tree.ConfigureTerminal(node, options); err != StaleReference {
		t.Fatalf("a closed terminal = %v", err)
	}
}
