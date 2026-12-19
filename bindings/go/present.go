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
)

type TerminalCapabilities struct {
	Color                   TerminalColorMode
	Interactive, UTF8       bool
	HalfBlocks, Braille     bool
	Pointer, BracketedPaste bool
	Width                   WidthPolicy
}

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
	var arena RawArena
	defer arena.close()
	palette, err := nativeSlice[C.ArgandRgba](&arena, len(options.Palette))
	if err != nil {
		return err
	}
	for index, color := range options.Palette {
		palette[index] = color.native()
	}
	state := &ansiWriter{writer: writer}
	handle := cgo.NewHandle(state)
	defer handle.Delete()
	result := C.argand_go_present_ansi(native, C.uintptr_t(handle), options.Capabilities.native(),
		options.Matte.native(), C.ArgandPaletteView{colors: unsafe.SliceData(palette), count: C.size_t(len(palette))}, C.ArgandTimeUs(now))
	if state.err != nil {
		return state.err
	}
	return check(result)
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
