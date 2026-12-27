package main

import (
	"bytes"
	"os"
	"path/filepath"
	"regexp"
	"testing"

	argand "github.com/arf-io/argand/bindings/go"
)

// desk opens a small document with a linked label and a prompt that has the focus.
func desk(t *testing.T) *exhibit {
	t.Helper()
	dir := t.TempDir()
	if err := os.Mkdir(filepath.Join(dir, "desk"), 0o755); err != nil {
		t.Fatal(err)
	}
	document := `{"steps":[{"op":"box","kind":"column","id":"root"},
		{"op":"label","id":"l","parent":"root","text":"docs","foreground":"#ffffff","link":"https://example.org/docs"},
		{"op":"prompt","id":"p","parent":"root","text":"inner","focusable":true},{"op":"focus","id":"p"}]}`
	if err := os.WriteFile(filepath.Join(dir, "desk", "scene.json"), []byte(document), 0o600); err != nil {
		t.Fatal(err)
	}
	e, err := openExhibit(dir, "desk")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(e.close)
	if err := e.advance(0, argand.Size{Columns: 20, Rows: 3}); err != nil {
		t.Fatal(err)
	}
	return e
}

func TestCopyKeysReachTheTerminalOnceAndCtrlCStillQuits(t *testing.T) {
	var terminal bytes.Buffer
	p := &player{exhibit: desk(t), clipboard: &terminal}
	press := func(raw string) (quit bool) {
		for _, event := range decode(t, raw) {
			quit = p.give(1, event) || quit
		}
		return quit
	}
	if press("\x01") || press("\x03") { // Ctrl+A, Ctrl+C
		t.Fatal("copying a selection quits")
	}
	if got := terminal.String(); got != "\x1b]52;c;aW5uZXI=\a" {
		t.Fatalf("the terminal was sent %q", got)
	}
	// The paste key brings the player's own copy back: over the selection, and once more behind it.
	press("\x16\x16")
	press("\x01\x18") // Ctrl+A, Ctrl+X
	if text, err := p.exhibit.scene.Copied(); err != nil || text != "innerinner" {
		t.Fatalf("cut %q, %v", text, err)
	}
	if !press("\x03") {
		t.Error("Ctrl+C with nothing selected does not quit")
	}
	if !press("\x11") {
		t.Error("Ctrl+Q does not quit")
	}
}

func TestPresenterTellsWhereALinkLeads(t *testing.T) {
	e := desk(t)
	p, terminal := onto(t, truecolor)
	if bytes.Contains(sent(t, p, terminal, e), []byte("\x1b]8;")) {
		t.Error("a terminal that was not asked gets a link")
	}
	capabilities := truecolor
	capabilities.Links = true
	p, terminal = onto(t, capabilities)
	linked := sent(t, p, terminal, e)
	whole := regexp.MustCompile(`\x1b\]8;id=[0-9a-f]+;https://example\.org/docs\x1b\\(?:\x1b\[[0-9;]*m)*docs\x1b\]8;;\x1b\\`)
	if found := whole.FindAll(linked, -1); len(found) != 1 || bytes.Count(linked, []byte("\x1b]8;")) != 2 {
		t.Errorf("one link, begun and ended: %q", linked)
	}
}
