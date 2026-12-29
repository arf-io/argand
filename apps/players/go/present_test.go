package main

import (
	"bytes"
	"encoding/base64"
	"encoding/json"
	"image"
	"image/color"
	"image/draw"
	"image/png"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"unicode/utf8"

	argand "github.com/arf-io/argand/bindings/go"
)

var truecolor = argand.TerminalCapabilities{Color: argand.TerminalTruecolor, Interactive: true, UTF8: true, HalfBlocks: true, Braille: true}

// onto is a presenter that writes into a buffer.
func onto(t *testing.T, capabilities argand.TerminalCapabilities) (*presenter, *bytes.Buffer) {
	t.Helper()
	terminal := &bytes.Buffer{}
	p, err := newPresenter(terminal, capabilities)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(p.close)
	return p, terminal
}

// sent is what the presenter wrote for the exhibit's frame.
func sent(t *testing.T, p *presenter, terminal *bytes.Buffer, e *exhibit) []byte {
	t.Helper()
	terminal.Reset()
	if err := p.show(e.frame.Frame()); err != nil {
		t.Fatal(err)
	}
	return bytes.Clone(terminal.Bytes())
}

func signalAt(t *testing.T, now uint64, size argand.Size) *exhibit {
	t.Helper()
	e, err := openExhibit("../../exhibits", "signal")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(e.close)
	if err := e.advance(now, size); err != nil {
		t.Fatal(err)
	}
	return e
}

func TestPresenterWritesOnlyWhatChanged(t *testing.T) {
	size := argand.Size{Columns: 80, Rows: 24}
	e := signalAt(t, 0, size)
	p, terminal := onto(t, truecolor)
	first := sent(t, p, terminal, e)
	if !bytes.HasPrefix(first, []byte("\x1b[?2026h")) || !bytes.HasSuffix(first, []byte("\x1b[?2026l")) {
		t.Fatalf("a frame is one synchronized-output bracket: %q...%q", first[:12], first[len(first)-8:])
	}
	if err := p.diff.Invalidate(); err != nil {
		t.Fatal(err)
	}
	p.unmarked = true
	if unmarked := sent(t, p, terminal, e); len(unmarked) == 0 || bytes.Contains(unmarked, []byte("\x1b[?2026")) {
		t.Errorf("a frame for tmux has a bracket, or nothing in it: %d bytes", len(unmarked))
	}
	p.unmarked = false
	if again := sent(t, p, terminal, e); len(again) != 0 {
		t.Errorf("an unchanged frame wrote %d bytes", len(again))
	}
	if err := e.advance(500000, size); err != nil {
		t.Fatal(err)
	}
	next := sent(t, p, terminal, e)
	if len(next) == 0 || len(next) >= len(first) {
		t.Errorf("a changed frame wrote %d bytes, the full frame %d", len(next), len(first))
	}
}

// album is an exhibit that shows one red picture.
func album(t *testing.T) *exhibit {
	t.Helper()
	pixels := image.NewNRGBA(image.Rect(0, 0, 40, 40))
	draw.Draw(pixels, pixels.Bounds(), image.NewUniform(color.NRGBA{R: 255, A: 255}), image.Point{}, draw.Src)
	var file bytes.Buffer
	if err := png.Encode(&file, pixels); err != nil {
		t.Fatal(err)
	}
	document, err := json.Marshal(map[string]any{"steps": []map[string]any{
		{"op": "image", "id": "red", "base64": base64.StdEncoding.EncodeToString(file.Bytes())},
		{"op": "image-view", "id": "view", "image": "red"}}})
	if err != nil {
		t.Fatal(err)
	}
	dir := t.TempDir()
	if err := os.Mkdir(filepath.Join(dir, "album"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(dir, "album", "scene.json"), document, 0o600); err != nil {
		t.Fatal(err)
	}
	e, err := openExhibit(dir, "album")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(e.close)
	if err := e.advance(0, argand.Size{Columns: 20, Rows: 10}); err != nil {
		t.Fatal(err)
	}
	return e
}

func TestATerminalThatHasPixelsGetsThem(t *testing.T) {
	for _, told := range []struct{ name, first, second, pixels string }{
		{"kitty", "\x1bP>|kitty(0.40.0)\x1b\\\x1b[6;20;10t\x1b[?62c", "\x1b_Gi=31;OK\x1b\\\x1b[?62c", "\x1b_G"},
		{"one with sixels", "\x1b[6;20;10t\x1b[?62;4c", "\x1b[?62;4c", "\x1bP"},
		{"one that has neither", "\x1b[6;20;10t\x1b[?62c", "", ""},
	} {
		t.Run(told.name, func(t *testing.T) {
			e := album(t)
			capabilities := truecolor
			capabilities.Pictures.Way = argand.PicturesAsk
			p, terminal := onto(t, capabilities)
			options := argand.DefaultInputDecoderOptions()
			decoder, err := argand.NewInputDecoder(&options)
			if err != nil {
				t.Fatal(err)
			}
			defer decoder.Close()
			if err := p.ask(decoder, 0); err != nil || !bytes.Contains(terminal.Bytes(), []byte("\x1b[c")) {
				t.Fatalf("asked with %q, %v", terminal.Bytes(), err)
			}
			if shown := string(sent(t, p, terminal, e)); strings.Contains(shown, "\x1b_G") || strings.Contains(shown, "\x1bP") || shown == "" {
				t.Fatalf("before the answer pictures are characters: %.200q", shown)
			}
			listener := &player{exhibit: e, decoder: decoder}
			for _, answer := range []string{told.first, told.second} {
				if listener.read([]byte(answer), 1000) {
					t.Fatal("an answer ends the player")
				}
				if err := p.settle(decoder, 1000); err != nil {
					t.Fatal(err)
				}
			}
			if p.asking {
				t.Fatal("still waiting for an answer")
			}
			if want := (argand.Size{Columns: 10, Rows: 20}); p.cell() != want {
				t.Errorf("a cell of %+v pixels, want %+v", p.cell(), want)
			}
			var shown []byte
			for turn := 0; turn == 0 || p.diff.Pending(); turn++ {
				if turn > 100 {
					t.Fatal("the picture never ends")
				}
				shown = append(shown, sent(t, p, terminal, e)...)
			}
			if pixels := told.pixels != ""; pixels != (p.diff.Stats().Pictures > 0) || !bytes.Contains(shown, []byte(told.pixels)) {
				t.Errorf("%d pictures: %.200q", p.diff.Stats().Pictures, shown)
			}
			// Asked again after a resize, a terminal that is too busy to answer still shows them that way.
			way := p.options.Capabilities.Pictures.Way
			if err := p.ask(decoder, 2000); err != nil {
				t.Fatal(err)
			}
			if err := p.ask(decoder, 2001); err != nil || !p.again { // and resized again meanwhile
				t.Fatal("a question on its way is not asked once more", err)
			}
			for now := uint64(10_000_000); p.asking; now += 10_000_000 {
				if now > 100_000_000 {
					t.Fatal("waits for an answer for ever")
				}
				listener.read(nil, now)
				if err := p.settle(decoder, now); err != nil {
					t.Fatal(err)
				}
			}
			if p.options.Capabilities.Pictures.Way != way {
				t.Errorf("silence turned %v into %v", way, p.options.Capabilities.Pictures.Way)
			}
		})
	}
}

// shown is a cell of the test's terminal.
type shown struct {
	glyph  string
	fg, bg uint32
}

// screen is a minimal terminal: it follows the cursor's moves, true-colour SGR
// and text, which is all the presenter writes for an exhibit without links.
type screen struct {
	columns, rows int
	cells         []shown
	x, y          int
	fg, bg        uint32
}

func newScreen(size argand.Size) *screen {
	return &screen{columns: int(size.Columns), rows: int(size.Rows), cells: make([]shown, int(size.Columns*size.Rows))}
}

func (s *screen) write(t *testing.T, data []byte) {
	t.Helper()
	text := string(data)
	for len(text) > 0 {
		if text[0] == '\r' || text[0] == '\n' {
			if text[0] == '\r' {
				s.x = 0
			} else {
				s.y++
			}
			text = text[1:]
			continue
		}
		if text[0] != 0x1b {
			r, n := utf8.DecodeRuneInString(text)
			s.cells[s.y*s.columns+s.x] = shown{glyph: string(r), fg: s.fg, bg: s.bg}
			if s.x++; s.x == s.columns {
				s.x-- // the cursor waits at the margin; the presenter always addresses next
			}
			text = text[n:]
			continue
		}
		end := 2
		for end < len(text) && (text[end] < '@' || text[end] > '~') {
			end++
		}
		params, final := strings.Split(strings.TrimPrefix(text[2:end], "?"), ";"), text[end]
		numbers := make([]int, len(params))
		for i, p := range params {
			numbers[i], _ = strconv.Atoi(p)
		}
		switch {
		case final == 'H':
			if s.y, s.x = numbers[0]-1, 0; len(numbers) > 1 {
				s.x = numbers[1] - 1
			}
		case final == 'C':
			s.x += max(numbers[0], 1)
		case final == 'm' && numbers[0] == 0:
			s.fg, s.bg = 0, 0
		case final == 'm':
			for i := 0; i < len(numbers); i += 5 {
				rgb := uint32(numbers[i+2])<<16 | uint32(numbers[i+3])<<8 | uint32(numbers[i+4])
				if numbers[i] == 38 {
					s.fg = rgb
				} else {
					s.bg = rgb
				}
			}
		case final != 'h' && final != 'l':
			t.Fatalf("a sequence that this terminal does not know: %q", text[:end+1])
		}
		text = text[end+1:]
	}
}

// A run of diffs must leave the screen showing exactly what a full repaint of
// the last frame shows.
func TestPresenterDiffsAgreeWithAFullRepaint(t *testing.T) {
	size := argand.Size{Columns: 100, Rows: 30}
	e := signalAt(t, 0, size)
	p, terminal := onto(t, truecolor)
	following := newScreen(size)
	for now := uint64(0); now <= 2000000; now += 33333 {
		if err := e.advance(now, size); err != nil {
			t.Fatal(err)
		}
		following.write(t, sent(t, p, terminal, e))

		fresh, onFresh := onto(t, truecolor)
		full := sent(t, fresh, onFresh, e)
		repainted := newScreen(size)
		repainted.write(t, full)
		for i := range repainted.cells {
			// Blank cells differ only in a foreground nobody sees.
			a, b := following.cells[i], repainted.cells[i]
			if a.glyph == " " {
				a.fg = 0
			}
			if b.glyph == " " {
				b.fg = 0
			}
			if a != b {
				t.Fatalf("at %d us cell %d (%d,%d): diffs show %+v, a repaint shows %+v",
					now, i, i%int(size.Columns), i/int(size.Columns), a, b)
			}
		}
	}
}
