package argand

/*
#include "bridge.h"
*/
import "C"

import (
	"io"
	"runtime/cgo"
	"unsafe"
)

type TerminalColorMode uint32

const (
	TerminalMono      TerminalColorMode = C.ARGAND_COLOR_MONO
	TerminalIndexed   TerminalColorMode = C.ARGAND_COLOR_INDEXED
	TerminalTruecolor TerminalColorMode = C.ARGAND_COLOR_TRUECOLOR
	// TerminalSixteen is the nearest of the palette's first sixteen. It is not less than TerminalTruecolor as a number.
	TerminalSixteen TerminalColorMode = C.ARGAND_COLOR_SIXTEEN
)

type TerminalCapabilities struct {
	Color                   TerminalColorMode
	Interactive, UTF8       bool
	HalfBlocks, Braille     bool
	Pointer, BracketedPaste bool
	Width                   WidthPolicy
	Clipboard               bool    // Copied text goes to the terminal's clipboard, for a host that reads it (clipboard.go).
	Links                   bool    // Glyphs that lead to an address are sent as links, OSC 8. Off, they are plain text.
	LinkBytes               uint32  // A longer address is sent as plain text; zero is LinkTerminalBytes.
	Letters                 Letters // The marks the terminal shows, sent without colors too. A mark not named here is not sent.
	// Pictures says how an ANSIDiff sends pictures; zero is as characters.
	Pictures TerminalPictures
}

// LinkTerminalBytes is the longest address a terminal is sent when nothing else is asked for.
const LinkTerminalBytes = C.ARGAND_LINK_TERMINAL_BYTES

func (caps TerminalCapabilities) native() C.ArgandTerminalCapabilities {
	var glyphs C.ArgandGlyphSet
	if caps.HalfBlocks {
		glyphs |= C.ARGAND_GLYPH_SET_HALF_BLOCKS
	}
	if caps.Braille {
		glyphs |= C.ARGAND_GLYPH_SET_BRAILLE
	}
	return C.ArgandTerminalCapabilities{
		color: C.ArgandColorMode(caps.Color), interactive: C.bool(caps.Interactive), utf8: C.bool(caps.UTF8),
		glyphs: glyphs, pointer: C.bool(caps.Pointer),
		bracketed_paste: C.bool(caps.BracketedPaste), width: caps.Width.native(),
		clipboard: C.bool(caps.Clipboard), links: C.bool(caps.Links), link_bytes: C.uint32_t(caps.LinkBytes),
		pictures: caps.Pictures.native(), letters: C.uint32_t(caps.Letters),
	}
}

type ANSIOptions struct {
	Capabilities TerminalCapabilities
	Matte        Color
	Palette      []Color
}

const Xterm256Colors = C.ARGAND_XTERM256_COLORS

func Xterm256Palette() ([Xterm256Colors]Color, error) {
	var palette [Xterm256Colors]Color
	if err := ensureABI(); err != nil {
		return palette, err
	}
	var native [Xterm256Colors]C.ArgandRgba
	if err := check(C.argand_xterm256_palette(&native[0], C.size_t(len(native)))); err != nil {
		return palette, err
	}
	for index, color := range native {
		palette[index] = colorFromNative(color)
	}
	return palette, nil
}

type ansiWriter struct {
	writer io.Writer
	err    error
}

// WriteANSI presents a frame synchronously through the native frame sink.
// Interactive output assumes caller ownership of the display region.
// A writer failure can leave a partially written frame.
func (frame Frame) WriteANSI(writer io.Writer, options ANSIOptions, now uint64) error {
	if writer == nil {
		return InvalidArgument
	}
	native, release, err := frame.borrow()
	if err != nil {
		return err
	}
	defer release()
	return withWriter(writer, func(handle C.uintptr_t) error {
		return options.withPalette(func(palette C.ArgandPaletteView) error {
			return check(C.argand_go_present_ansi(native, handle, options.Capabilities.native(), options.Matte.native(), palette, C.ArgandTimeUs(now)))
		})
	})
}

func (options ANSIOptions) withPalette(call func(C.ArgandPaletteView) error) error {
	var arena RawArena
	defer arena.close()
	palette, err := nativeSlice[C.ArgandRgba](&arena, len(options.Palette))
	if err != nil {
		return err
	}
	for index, color := range options.Palette {
		palette[index] = color.native()
	}
	return call(C.ArgandPaletteView{colors: unsafe.SliceData(palette), count: C.size_t(len(palette))})
}

// withWriter lends a writer to native code as a handle. Its own failure comes before the result that it led to.
func withWriter(writer io.Writer, call func(C.uintptr_t) error) error {
	if writer == nil {
		return InvalidArgument
	}
	state := &ansiWriter{writer: writer}
	handle := cgo.NewHandle(state)
	defer handle.Delete()
	err := call(C.uintptr_t(handle))
	if state.err != nil {
		return state.err
	}
	return err
}

//export argandGoANSIWrite
func argandGoANSIWrite(handle C.uintptr_t, view C.ArgandByteView) (result C.ArgandResult) {
	state := cgo.Handle(handle).Value().(*ansiWriter)
	defer func() {
		if cause := recover(); cause != nil {
			state.err = &PanicError{Value: cause}
			result = C.ARGAND_RESULT_CALLBACK_FAILED
		}
	}()
	text, err := copyBytes(view)
	if err != nil {
		return callbackResult(err)
	}
	n, err := state.writer.Write([]byte(text))
	if err == nil && n != len(text) {
		err = io.ErrShortWrite
	}
	if err == nil {
		return C.ARGAND_RESULT_OK
	}
	state.err = err
	return callbackResult(err)
}
