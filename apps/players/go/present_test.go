package main

import (
	"bytes"
	"strconv"
	"strings"
	"testing"
	"unicode/utf8"

	argand "github.com/arf-io/argand/bindings/go"
)

func TestPresenterWritesOnlyWhatChanged(t *testing.T) {
	e, err := openExhibit("../../exhibits", "signal")
	if err != nil {
		t.Fatal(err)
	}
	defer e.close()
	size := argand.Size{Columns: 80, Rows: 24}
	p, err := newPresenter(argand.TerminalTruecolor, argand.Color{Alpha: 255})
	if err != nil {
		t.Fatal(err)
	}
	if err := e.advance(0, size); err != nil {
		t.Fatal(err)
	}
	first, err := p.frame(e.frame, e.size)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.HasPrefix(first, []byte("\x1b[?2026h")) || !bytes.HasSuffix(first, []byte("\x1b[?2026l")) {
		t.Fatalf("a frame is one synchronized-output bracket: %q...%q", first[:12], first[len(first)-8:])
	}
	first = bytes.Clone(first)

	p.invalidate()
	p.unmarked = true
	unmarked, err := p.frame(e.frame, e.size)
	if err != nil {
		t.Fatal(err)
	}
	if want := first[len("\x1b[?2026h") : len(first)-len("\x1b[?2026l")]; !bytes.Equal(unmarked, want) {
		t.Errorf("an unmarked frame is not the same one without its bracket: %d bytes, not %d", len(unmarked), len(want))
	}
	p.unmarked = false

	again, err := p.frame(e.frame, e.size)
	if err != nil {
		t.Fatal(err)
	}
	if again != nil {
		t.Errorf("an unchanged frame wrote %d bytes", len(again))
	}

	if err := e.advance(500000, size); err != nil {
		t.Fatal(err)
	}
	next, err := p.frame(e.frame, e.size)
	if err != nil {
		t.Fatal(err)
	}
	if next == nil || len(next) >= len(first) {
		t.Errorf("a changed frame wrote %d bytes, the full frame %d", len(next), len(first))
	}

	p.invalidate()
	full, err := p.frame(e.frame, e.size)
	if err != nil {
		t.Fatal(err)
	}
	if len(full) < len(next) {
		t.Errorf("a repaint wrote %d bytes, fewer than the %d of a diff", len(full), len(next))
	}
}

// screen is a minimal terminal: it follows cursor addressing, true-colour SGR
// and text, which is all the presenter writes.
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
			s.y, s.x = numbers[0]-1, numbers[1]-1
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
		}
		text = text[end+1:]
	}
}

// A run of diffs must leave the screen showing exactly what a full repaint of
// the last frame shows.
func TestPresenterDiffsAgreeWithAFullRepaint(t *testing.T) {
	e, err := openExhibit("../../exhibits", "signal")
	if err != nil {
		t.Fatal(err)
	}
	defer e.close()
	size := argand.Size{Columns: 100, Rows: 30}
	p, err := newPresenter(argand.TerminalTruecolor, argand.Color{Alpha: 255})
	if err != nil {
		t.Fatal(err)
	}
	following := newScreen(size)
	for now := uint64(0); now <= 2000000; now += 33333 {
		if err := e.advance(now, size); err != nil {
			t.Fatal(err)
		}
		diff, err := p.frame(e.frame, e.size)
		if err != nil {
			t.Fatal(err)
		}
		following.write(t, diff)

		fresh, err := newPresenter(argand.TerminalTruecolor, argand.Color{Alpha: 255})
		if err != nil {
			t.Fatal(err)
		}
		full, err := fresh.frame(e.frame, e.size)
		if err != nil {
			t.Fatal(err)
		}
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
