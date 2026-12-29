package argand

/*
#include "bridge.h"
#include <stdlib.h>
*/
import "C"

import (
	"io"
	"strings"
	"sync"
	"unsafe"
)

// PictureWay says how pictures go to a terminal.
type PictureWay uint32

const (
	// PicturesCharacters is what every terminal shows.
	PicturesCharacters PictureWay = C.ARGAND_PICTURES_CHARACTERS
	// PicturesAsk is for a host that asks the terminal: AskPictures finds the way. Presented like this, pictures are characters.
	PicturesAsk PictureWay = C.ARGAND_PICTURES_ASK
	// PicturesKitty is the kitty graphics protocol with placeholders.
	PicturesKitty PictureWay = C.ARGAND_PICTURES_KITTY
	// PicturesITerm is the inline images of iTerm2.
	PicturesITerm PictureWay = C.ARGAND_PICTURES_ITERM
	// PicturesSixel is sixels, which need TerminalPictures.Cell.
	PicturesSixel PictureWay = C.ARGAND_PICTURES_SIXEL
)

// String is the way's name: characters, ask, kitty, iterm or sixel.
func (way PictureWay) String() string {
	if name := C.argand_picture_way_name(C.ArgandPictureWay(way)); name != nil {
		return C.GoString(name)
	}
	return "unknown"
}

// ParsePictureWay finds a way by its name, for an option of a program.
func ParsePictureWay(name string) (PictureWay, error) {
	if strings.ContainsRune(name, 0) {
		return PicturesCharacters, InvalidArgument // C would read only what is before it.
	}
	native := C.CString(name)
	defer C.free(unsafe.Pointer(native))
	var way C.ArgandPictureWay
	if err := check(C.argand_picture_way_parse(native, &way)); err != nil {
		return PicturesCharacters, err
	}
	return PictureWay(way), nil
}

// TerminalPictures says how pictures go out and how much of them at once. Zero members are stock: characters, 65,536
// pixels with a frame, 4,194,304 pixels to a picture and 128 MiB in the terminal, 256 colors and images of 1,000 by
// 1,000 pixels for sixels. Tmux wraps what kitty gets for tmux to pass on, which needs its option allow-passthrough.
type TerminalPictures struct {
	Way                    PictureWay
	Cell                   Size
	StepPixels, MostPixels uint32
	TerminalBytes          uint
	FirstID                uint32
	Tmux                   bool
	Colors                 uint32
	ImagePixels            Size
}

func (pictures TerminalPictures) native() C.ArgandTerminalPictures {
	return C.ArgandTerminalPictures{way: C.ArgandPictureWay(pictures.Way), cell: pictures.Cell.native(), step_pixels: C.uint32_t(pictures.StepPixels),
		most_pixels: C.uint32_t(pictures.MostPixels), terminal_bytes: C.size_t(pictures.TerminalBytes), first_id: C.uint32_t(pictures.FirstID),
		tmux: C.bool(pictures.Tmux), colors: C.uint32_t(pictures.Colors), image_pixels: pictures.ImagePixels.native()}
}

func picturesFromNative(pictures C.ArgandTerminalPictures) TerminalPictures {
	return TerminalPictures{Way: PictureWay(pictures.way), Cell: sizeFromNative(pictures.cell), StepPixels: uint32(pictures.step_pixels),
		MostPixels: uint32(pictures.most_pixels), TerminalBytes: uint(pictures.terminal_bytes), FirstID: uint32(pictures.first_id),
		Tmux: bool(pictures.tmux), Colors: uint32(pictures.colors), ImagePixels: sizeFromNative(pictures.image_pixels)}
}

// TerminalAnswer is how far a question to the terminal got.
type TerminalAnswer uint32

const (
	TerminalUnasked  TerminalAnswer = C.ARGAND_TERMINAL_UNASKED
	TerminalWaiting  TerminalAnswer = C.ARGAND_TERMINAL_WAITING
	TerminalAnswered TerminalAnswer = C.ARGAND_TERMINAL_ANSWERED
	TerminalSilent   TerminalAnswer = C.ARGAND_TERMINAL_SILENT
)

// AskPictures asks the terminal how it shows pictures. Its answers come in with the input that the decoder reads, and
// never become events. Call PicturesAnswered after reading.
func (decoder *InputDecoder) AskPictures(writer io.Writer, now uint64) error {
	return withWriter(writer, func(handle C.uintptr_t) error {
		return decoder.call(func(native *C.ArgandInputDecoder) C.ArgandResult {
			return C.argand_go_pictures_ask(native, C.ArgandTimeUs(now), handle)
		})
	})
}

// PicturesAnswered says how far the question got; it may ask again. Once it is answered or silent, the way, the cell and
// the limits of sixels in pictures are the terminal's, and its other members stay.
func (decoder *InputDecoder) PicturesAnswered(writer io.Writer, now uint64, pictures *TerminalPictures) (TerminalAnswer, error) {
	if pictures == nil {
		return TerminalUnasked, InvalidArgument
	}
	native := pictures.native()
	var answer C.ArgandTerminalAnswer
	err := withWriter(writer, func(handle C.uintptr_t) error {
		return decoder.call(func(decoder *C.ArgandInputDecoder) C.ArgandResult {
			return C.argand_go_pictures_answered(decoder, C.ArgandTimeUs(now), handle, &answer, &native)
		})
	})
	if err != nil {
		return TerminalUnasked, err
	}
	*pictures = picturesFromNative(native)
	return TerminalAnswer(answer), nil
}

// ANSIDiff writes frames to a terminal and remembers what it shows, so that only the cells that changed are written. With
// a way in the capabilities' Pictures it sends the pixels of pictures too. Copies share the same terminal.
type ANSIDiff struct{ state *ansiDiffState }

type ansiDiffState struct {
	mu     sync.Mutex
	native *C.ArgandAnsiDiff
}

// ANSIDiffStats counts what was written since the ANSIDiff was made. PictureWay is how pictures went out with the last frame.
type ANSIDiffStats struct {
	Frames, Bytes, CellsChanged, Runs uint64
	LastBytes, LastCellsChanged       uint
	RowsKept                          uint64
	LastRowsKept                      uint
	Pictures, PictureBytes            uint64
	PictureWay                        PictureWay
}

func NewANSIDiff() (*ANSIDiff, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state := &ansiDiffState{}
	if err := check(C.argand_ansi_diff_create(nil, &state.native)); err != nil {
		return nil, err
	}
	return &ANSIDiff{state}, nil
}

func (diff *ANSIDiff) with(call func(*C.ArgandAnsiDiff) error) error {
	if diff == nil || diff.state == nil {
		return StaleReference
	}
	diff.state.mu.Lock()
	defer diff.state.mu.Unlock()
	if diff.state.native == nil {
		return StaleReference
	}
	return call(diff.state.native)
}

// Close forgets everything. It writes nothing: take pictures back with DropPictures first.
func (diff *ANSIDiff) Close() {
	_ = diff.with(func(native *C.ArgandAnsiDiff) error {
		C.argand_ansi_diff_destroy(native)
		diff.state.native = nil
		return nil
	})
}

// Invalidate makes the next present write every cell: after a resize, or when something else wrote to the terminal.
func (diff *ANSIDiff) Invalidate() error {
	return diff.with(func(native *C.ArgandAnsiDiff) error {
		C.argand_ansi_diff_invalidate(native)
		return nil
	})
}

// SetTolerance leaves a color that is this near to what is shown, in levels of 255, where that saves a write. Zero is exact.
func (diff *ANSIDiff) SetTolerance(levels uint8) error {
	return diff.with(func(native *C.ArgandAnsiDiff) error {
		return check(C.argand_ansi_diff_set_tolerance(native, C.uint8_t(levels)))
	})
}

// Present writes what changed since the last frame. With synchronized the terminal is asked to show it all at once.
func (diff *ANSIDiff) Present(frame Frame, writer io.Writer, options ANSIOptions, synchronized bool) error {
	native, release, err := frame.borrow()
	if err != nil {
		return err
	}
	defer release()
	return diff.with(func(diff *C.ArgandAnsiDiff) error {
		return withWriter(writer, func(handle C.uintptr_t) error {
			return options.withPalette(func(palette C.ArgandPaletteView) error {
				return check(C.argand_go_diff_present(diff, native, handle, options.Capabilities.native(), options.Matte.native(), palette,
					C.bool(synchronized)))
			})
		})
	})
}

// Pending is true while some of a picture is still on its way: present again soon, the same frame if there is no newer one.
func (diff *ANSIDiff) Pending() bool {
	pending := false
	_ = diff.with(func(native *C.ArgandAnsiDiff) error {
		pending = bool(C.argand_ansi_diff_pending(native))
		return nil
	})
	return pending
}

// DropPictures takes back the pictures that the terminal was given: when the program leaves it, before the alternate
// screen is left. The options are those of the last Present.
func (diff *ANSIDiff) DropPictures(writer io.Writer, options ANSIOptions) error {
	return diff.with(func(native *C.ArgandAnsiDiff) error {
		return withWriter(writer, func(handle C.uintptr_t) error {
			return options.withPalette(func(palette C.ArgandPaletteView) error {
				return check(C.argand_go_diff_drop_pictures(native, handle, options.Capabilities.native(), options.Matte.native(), palette))
			})
		})
	})
}

// Stats counts what was written.
func (diff *ANSIDiff) Stats() ANSIDiffStats {
	var out ANSIDiffStats
	_ = diff.with(func(native *C.ArgandAnsiDiff) error {
		stats := C.argand_ansi_diff_stats(native)
		out = ANSIDiffStats{Frames: uint64(stats.frames), Bytes: uint64(stats.bytes), CellsChanged: uint64(stats.cells_changed), Runs: uint64(stats.runs),
			LastBytes: uint(stats.last_bytes), LastCellsChanged: uint(stats.last_cells_changed), RowsKept: uint64(stats.rows_kept),
			LastRowsKept: uint(stats.last_rows_kept), Pictures: uint64(stats.pictures), PictureBytes: uint64(stats.picture_bytes),
			PictureWay: PictureWay(stats.picture_way)}
		return nil
	})
	return out
}
