package main

import (
	"io"
	"os"
	"time"

	argand "github.com/arf-io/argand/bindings/go"
)

// presenter shows an exhibit on a terminal with the SDK's differential
// presenter: the cells that changed and, where the terminal answers that it
// has them, the pixels of pictures.
type presenter struct {
	diff     *argand.ANSIDiff
	options  argand.ANSIOptions
	terminal io.Writer
	unmarked bool // frames are not wrapped in synchronized output (DEC 2026)

	asks          bool // the terminal may be asked how it shows pictures
	asking, again bool // it was, and has not answered; and is to be asked once more, for its font may be another
}

func newPresenter(terminal io.Writer, capabilities argand.TerminalCapabilities) (*presenter, error) {
	palette, err := argand.Xterm256Palette()
	if err != nil {
		return nil, err
	}
	diff, err := argand.NewANSIDiff()
	if err != nil {
		return nil, err
	}
	// Pictures have numbers that all programs in a terminal share: begin somewhere of our own.
	capabilities.Pictures.FirstID = (uint32(os.Getpid())^uint32(time.Now().UnixNano()))*0x9e3779b1>>8 | 1
	return &presenter{diff: diff, terminal: terminal, asks: capabilities.Pictures.Way == argand.PicturesAsk,
		options: argand.ANSIOptions{Capabilities: capabilities, Matte: argand.Color{Alpha: 255}, Palette: palette[:]}}, nil
}

// show brings the terminal from what it shows to the frame, in one write, or
// in none when nothing changed. A large picture takes several frames.
func (p *presenter) show(frame argand.Frame) error {
	return p.diff.Present(frame, p.terminal, p.options, !p.unmarked)
}

// ask asks the terminal how it shows pictures. Its answer comes with the input.
func (p *presenter) ask(decoder *argand.InputDecoder, now uint64) error {
	if !p.asks || p.asking {
		p.again = p.asking
		return nil
	}
	p.asking, p.again = true, false
	return decoder.AskPictures(p.terminal, now)
}

// settle takes the answer once it is there. Until then pictures are characters.
func (p *presenter) settle(decoder *argand.InputDecoder, now uint64) error {
	if !p.asking {
		return nil
	}
	pictures := p.options.Capabilities.Pictures
	answer, err := decoder.PicturesAnswered(p.terminal, now, &pictures)
	if err != nil || answer == argand.TerminalWaiting {
		return err
	}
	p.asking = false
	if p.again {
		return p.ask(decoder, now)
	}
	// A terminal that once said how, and is too busy to say it again, still shows them that way.
	if known := &p.options.Capabilities.Pictures; answer == argand.TerminalAnswered || known.Way == argand.PicturesAsk {
		*known = pictures
	}
	return nil
}

// cell is the pixels of a cell, zero while they are unknown. Pictures keep their shape by it.
func (p *presenter) cell() argand.Size { return p.options.Capabilities.Pictures.Cell }

// close takes the pictures back. The terminal's modes are the caller's.
func (p *presenter) close() {
	_ = p.diff.DropPictures(p.terminal, p.options)
	p.diff.Close()
}
