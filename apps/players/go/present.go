package main

import (
	"strconv"

	argand "github.com/arf-io/argand/bindings/go"
)

// shown is one terminal cell as the presenter draws it: what to print and the
// colours to print it in, already flattened to opaque RGB.
type shown struct {
	glyph  string // empty for a continuation cell, which the wide glyph before it draws
	fg, bg uint32
	wide   bool
}

// presenter writes frames to a terminal. It keeps what the terminal shows and
// emits only the cells that changed, as cursor-addressed runs, in one buffer
// per frame wrapped in synchronized output (DEC 2026).
//
// This is the differential presentation of the SDK's argand_ansi_diff_present
// done over the cells a Scene publishes: the binding does not lend a Scene's
// native frame to the SDK's presenter (see the README).
type presenter struct {
	color   argand.TerminalColorMode
	matte   argand.Color
	palette []argand.Color // xterm 256, for indexed terminals
	indexed map[uint32]uint8

	unmarked bool // frames are not wrapped in synchronized output

	size    argand.Size
	prev    []shown
	known   bool // prev describes the terminal
	out     []byte
	x, y    int    // cursor, -1 when unknown
	fg, bg  uint32 // colours set on the terminal
	colored bool   // fg and bg describe the terminal
}

func newPresenter(color argand.TerminalColorMode, matte argand.Color) (*presenter, error) {
	p := &presenter{color: color, matte: matte, indexed: map[uint32]uint8{}}
	if color == argand.TerminalIndexed {
		colors, err := argand.Xterm256Palette()
		if err != nil {
			return nil, err
		}
		p.palette = colors[:]
	}
	return p, nil
}

// invalidate forgets what the terminal shows: the next frame repaints every
// cell. Call it after a resize or anything else drew on the terminal.
func (p *presenter) invalidate() { p.known = false }

// blank reports whether a glyph draws nothing visible in a cell.
func blank(glyph string) bool {
	if glyph == "" {
		return true
	}
	for i := 0; i < len(glyph); i++ {
		if glyph[i] < 0x20 || glyph[i] == 0x7f {
			return true
		}
	}
	return false
}

// read resolves the frame into one shown cell per terminal cell.
func (p *presenter) read(frame argand.SceneFrame, size argand.Size) ([]shown, error) {
	cells := make([]shown, int(size.Columns)*int(size.Rows))
	for y := uint32(0); y < size.Rows; y++ {
		for x := uint32(0); x < size.Columns; x++ {
			at := argand.Point{X: int32(x), Y: int32(y)}
			cell, err := frame.Cell(at)
			if err != nil {
				return nil, err
			}
			if cell.Lead != at {
				continue // a continuation: the wide glyph before it draws it
			}
			bg := over(p.matte, cell.Style.Background)
			drawn := shown{glyph: " ", bg: packRGB(bg)}
			if !blank(cell.Glyph) && cell.Style.Foreground.Alpha != 0 {
				drawn.glyph = cell.Glyph
				drawn.fg = packRGB(over(bg, cell.Style.Foreground))
				drawn.wide = cell.Columns == 2
			}
			cells[int(y)*int(size.Columns)+int(x)] = drawn
		}
	}
	return cells, nil
}

// frame returns the bytes that bring the terminal from what it shows to the
// frame, or nil when nothing changed.
func (p *presenter) frame(frame argand.SceneFrame, size argand.Size) ([]byte, error) {
	cells, err := p.read(frame, size)
	if err != nil {
		return nil, err
	}
	columns, rows := int(size.Columns), int(size.Rows)
	if size != p.size {
		p.size, p.known = size, false
	}
	p.out = p.out[:0]
	if !p.unmarked {
		p.out = append(p.out, "\x1b[?2026h"...)
	}
	header := len(p.out)
	if !p.known {
		p.out = append(p.out, "\x1b[0m"...)
		p.colored = false
	}
	p.x, p.y = -1, -1
	for y := 0; y < rows; y++ {
		for x := 0; x < columns; x++ {
			cell := cells[y*columns+x]
			if cell.glyph == "" || p.known && cell == p.prev[y*columns+x] {
				continue
			}
			if p.y != y || p.x != x {
				p.out = strconv.AppendInt(append(p.out, "\x1b["...), int64(y+1), 10)
				p.out = strconv.AppendInt(append(p.out, ';'), int64(x+1), 10)
				p.out = append(p.out, 'H')
			}
			p.write(cell)
			p.x, p.y = x+1, y
			if cell.wide {
				p.x++
			}
			if p.x >= columns {
				p.x = -1 // the cursor waits at the margin: address it again
			}
		}
	}
	p.prev, p.known = cells, true
	if len(p.out) == header {
		return nil, nil
	}
	if p.unmarked {
		return p.out, nil
	}
	return append(p.out, "\x1b[?2026l"...), nil
}

// write appends one cell: colours that differ from what is set, then the glyph.
func (p *presenter) write(cell shown) {
	if p.color != argand.TerminalMono {
		if !p.colored || (cell.fg != p.fg && cell.glyph != " ") {
			p.out = p.appendColor(p.out, 38, cell.fg)
			p.fg = cell.fg
		}
		if !p.colored || cell.bg != p.bg {
			p.out = p.appendColor(p.out, 48, cell.bg)
			p.bg = cell.bg
		}
		p.colored = true
	}
	p.out = append(p.out, cell.glyph...)
}

// appendColor appends the SGR that sets a foreground (38) or background (48).
func (p *presenter) appendColor(out []byte, plane int, rgb uint32) []byte {
	out = strconv.AppendInt(append(out, "\x1b["...), int64(plane), 10)
	if p.color == argand.TerminalTruecolor {
		out = append(out, ";2;"...)
		out = strconv.AppendUint(out, uint64(rgb>>16&255), 10)
		out = append(out, ';')
		out = strconv.AppendUint(out, uint64(rgb>>8&255), 10)
		out = append(out, ';')
		out = strconv.AppendUint(out, uint64(rgb&255), 10)
	} else {
		out = append(out, ";5;"...)
		out = strconv.AppendUint(out, uint64(p.nearest(rgb)), 10)
	}
	return append(out, 'm')
}

// nearest is the xterm-256 index closest to rgb. The first sixteen entries
// are whatever the terminal's theme says, so they are not candidates.
func (p *presenter) nearest(rgb uint32) uint8 {
	if index, ok := p.indexed[rgb]; ok {
		return index
	}
	r, g, b := int(rgb>>16&255), int(rgb>>8&255), int(rgb&255)
	best, distance := 16, 1<<30
	for index := 16; index < len(p.palette); index++ {
		c := p.palette[index]
		dr, dg, db := r-int(c.Red), g-int(c.Green), b-int(c.Blue)
		if d := dr*dr + dg*dg + db*db; d < distance {
			best, distance = index, d
		}
	}
	p.indexed[rgb] = uint8(best)
	return uint8(best)
}
