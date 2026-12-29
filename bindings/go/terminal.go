package argand

/*
#include "bridge.h"
#include <argand/terminal.h>
#include <argand/terminal_view.h>
*/
import "C"

import (
	"math"
	"runtime"
	"sync"
	"unsafe"
)

const (
	// TerminalScrollback is how many lines a terminal keeps above its screen when nothing else is said.
	TerminalScrollback uint32 = C.ARGAND_TERMINAL_SCROLLBACK
	// TerminalNoScrollback keeps none.
	TerminalNoScrollback uint32 = math.MaxUint32
	// TerminalEnd follows the screen.
	TerminalEnd uint64 = math.MaxUint64
)

// TerminalColorScheme is what the program's colors are. Transparent is stock: ink of 220, 220, 220, no ground, a cursor in the ink.
type TerminalColorScheme struct {
	Foreground Color
	Background Color // Of a cell the program gave no ground. Transparent: what lies under it shows.
	Cursor     Color
	Palette    []Color // The colors 0 to 255 by number, as many as are given.
}

type TerminalOptions struct {
	Size         Size   // Zero, both together, is 80 by 24.
	Scrollback   uint32 // Zero is TerminalScrollback.
	Width        WidthPolicy
	Colors       TerminalColorScheme
	IgnoreCopies bool // The program may not hand over text to copy. It is never told what the clipboard holds.
}

type TerminalCursor uint32

const (
	TerminalBlock     TerminalCursor = C.ARGAND_TERMINAL_CURSOR_BLOCK
	TerminalUnderline TerminalCursor = C.ARGAND_TERMINAL_CURSOR_UNDERLINE
	TerminalBar       TerminalCursor = C.ARGAND_TERMINAL_CURSOR_BAR
)

// TerminalMouse is what of the mouse the program asked for.
type TerminalMouse uint32

const (
	TerminalMouseNone    TerminalMouse = C.ARGAND_TERMINAL_MOUSE_NONE
	TerminalMousePresses TerminalMouse = C.ARGAND_TERMINAL_MOUSE_PRESSES
	TerminalMouseButtons TerminalMouse = C.ARGAND_TERMINAL_MOUSE_BUTTONS
	TerminalMouseDrags   TerminalMouse = C.ARGAND_TERMINAL_MOUSE_DRAGS
	TerminalMouseMoves   TerminalMouse = C.ARGAND_TERMINAL_MOUSE_MOVES
)

type TerminalInfo struct {
	Size Size
	// Lines are counted from the first the program ever wrote. The screen begins at Top, and what was scrolled out of it is
	// kept from First on. A resize to other columns gives the lines new, higher numbers.
	First, Top                  uint64
	Cursor                      Point // On the screen.
	CursorVisible, CursorBlinks bool
	CursorShape                 TerminalCursor
	CursorColor                 Color
	Alternate                   bool // A program that uses the whole screen has the alternate one.
	Updating                    bool // It is in the middle of a picture and asks to wait with showing it.
	BracketedPaste, FocusEvents bool
	WheelKeys                   bool // On the alternate screen the wheel is sent as arrow keys.
	Mouse                       TerminalMouse
	Title                       string
	Directory                   string // Where the program is as it says so: an address such as file://host/path.
	Bells                       uint64
	Copied                      string // What the program last asked to copy, and how often it did.
	Copies                      uint64
	Revision                    uint64 // Grows with every change.
}

type TerminalLine struct {
	Revision uint64 // That of the terminal when the line last changed.
	Columns  uint32 // How many cells are in use, from the first on.
	Wraps    bool   // The next line goes on with this one.
}

// TerminalRange goes from one cell up to and without another in reading order, or with Block over the columns between two on
// every line. The last line belongs to it.
type TerminalRange struct {
	FirstLine, LastLine     uint64
	FirstColumn, LastColumn uint32
	Block                   bool
}

type terminalState struct {
	mu     sync.Mutex
	native *C.ArgandTerminal
}

// Terminal is a terminal without a program: its bytes go in with Write, cells come out, and what a person types comes out of
// Output as the bytes the program expects. It starts nothing and opens nothing: read and write the pseudoterminal yourself.
// It needs no tree; MountTerminal shows it in one. Never use it while another goroutine is at work on a tree that shows it.
type Terminal struct{ state *terminalState }

func (colors TerminalColorScheme) native(pins *runtime.Pinner) C.ArgandTerminalColorScheme {
	native := C.ArgandTerminalColorScheme{foreground: colors.Foreground.native(), background: colors.Background.native(),
		cursor: colors.Cursor.native(), palette_count: C.size_t(len(colors.Palette))}
	if len(colors.Palette) > 0 {
		palette := make([]C.ArgandRgba, len(colors.Palette))
		for index, color := range colors.Palette {
			palette[index] = color.native()
		}
		pins.Pin(&palette[0])
		native.palette = &palette[0]
	}
	return native
}

func (value TerminalRange) native() C.ArgandTerminalRange {
	return C.ArgandTerminalRange{first_line: C.uint64_t(value.FirstLine), last_line: C.uint64_t(value.LastLine),
		first_column: C.uint32_t(value.FirstColumn), last_column: C.uint32_t(value.LastColumn), block: C.bool(value.Block)}
}

// NewTerminal makes a terminal. Close it when nothing needs it.
func NewTerminal(options TerminalOptions) (*Terminal, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var pins runtime.Pinner
	defer pins.Unpin()
	state := &terminalState{}
	native := C.ArgandTerminalOptions{size: options.Size.native(), scrollback: C.uint32_t(options.Scrollback),
		widths: options.Width.native(), colors: options.Colors.native(&pins), ignore_copies: C.bool(options.IgnoreCopies)}
	if err := check(C.argand_terminal_create(nil, &native, &state.native)); err != nil {
		return nil, err
	}
	return &Terminal{state}, nil
}

// lend gives the terminal to a call. A nil one is one that is closed.
func (terminal *Terminal) lend(call func(*C.ArgandTerminal) C.ArgandResult) C.ArgandResult {
	if terminal == nil || terminal.state == nil {
		return C.ARGAND_RESULT_STALE_REFERENCE
	}
	terminal.state.mu.Lock()
	defer terminal.state.mu.Unlock()
	if terminal.state.native == nil {
		return C.ARGAND_RESULT_STALE_REFERENCE
	}
	return call(terminal.state.native)
}

// Close lets go of the screen. A view that shows it is empty then.
func (terminal *Terminal) Close() {
	if terminal == nil || terminal.state == nil {
		return
	}
	terminal.state.mu.Lock()
	defer terminal.state.mu.Unlock()
	C.argand_terminal_destroy(terminal.state.native)
	terminal.state.native = nil
}

// Write takes what the program wrote, cut wherever it was cut, and says how much of it was taken: all, unless there is an error.
func (terminal *Terminal) Write(bytes []byte) (int, error) {
	var consumed C.size_t
	err := check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		return C.argand_terminal_write(native, C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.SliceData(bytes))),
			count: C.size_t(len(bytes))}, &consumed)
	}))
	runtime.KeepAlive(bytes)
	return int(consumed), err
}

// Resize gives the screen another size. Tell the program's pseudoterminal yourself.
func (terminal *Terminal) Resize(size Size) error {
	return check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		return C.argand_terminal_resize(native, size.native())
	}))
}

// SetColors gives other colors, also to what is on the screen. What the program set itself is forgotten.
func (terminal *Terminal) SetColors(colors TerminalColorScheme) error {
	var pins runtime.Pinner
	defer pins.Unpin()
	given := colors.native(&pins)
	return check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		return C.argand_terminal_set_colors(native, &given)
	}))
}

// Reset makes it as new, in the size and the colors it has. The lines above the screen go too.
func (terminal *Terminal) Reset() error {
	return check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult { return C.argand_terminal_reset(native) }))
}

// Info reads what there is beside the cells.
func (terminal *Terminal) Info() (TerminalInfo, error) {
	var out TerminalInfo
	var copying error
	err := check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		var info C.ArgandTerminalInfo
		if result := C.argand_terminal_info(native, &info); result != C.ARGAND_RESULT_OK {
			return result
		}
		out = TerminalInfo{Size: Size{Columns: uint32(info.size.columns), Rows: uint32(info.size.rows)}, First: uint64(info.first),
			Top: uint64(info.top), Cursor: pointFromNative(info.cursor), CursorVisible: bool(info.cursor_visible),
			CursorBlinks: bool(info.cursor_blinks), CursorShape: TerminalCursor(info.cursor_shape),
			CursorColor: colorFromNative(info.cursor_color), Alternate: bool(info.alternate), Updating: bool(info.updating),
			BracketedPaste: bool(info.bracketed_paste), FocusEvents: bool(info.focus_events), WheelKeys: bool(info.wheel_keys),
			Mouse: TerminalMouse(info.mouse), Bells: uint64(info.bells), Copies: uint64(info.copies), Revision: uint64(info.revision)}
		for _, text := range []struct {
			to   *string
			from C.ArgandByteView
		}{{&out.Title, info.title}, {&out.Directory, info.directory}, {&out.Copied, info.copied}} {
			if *text.to, copying = copyBytes(text.from); copying != nil {
				break
			}
		}
		return C.ARGAND_RESULT_OK
	}))
	if err == nil {
		err = copying
	}
	return out, err
}

// Line says how a line that is kept or on the screen is.
func (terminal *Terminal) Line(line uint64) (TerminalLine, error) {
	var out C.ArgandTerminalLine
	err := check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		return C.argand_terminal_line(native, C.uint64_t(line), &out)
	}))
	return TerminalLine{Revision: uint64(out.revision), Columns: uint32(out.columns), Wraps: bool(out.wraps)}, err
}

// Cell reads a cell as it is to be drawn, its colors resolved. One without a glyph is empty. The cursor is not in it.
func (terminal *Terminal) Cell(line uint64, column uint32) (Cell, error) {
	var out Cell
	var copying error
	err := check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		var cell C.ArgandCellView
		result := C.argand_terminal_cell(native, C.uint64_t(line), C.uint32_t(column), &cell)
		if result == C.ARGAND_RESULT_OK {
			out, copying = cellFromNative(cell)
		}
		return result
	}))
	if err == nil {
		err = copying
	}
	return out, err
}

// Text is the text in a range, wrapped lines as one.
func (terminal *Terminal) Text(value TerminalRange) (string, error) {
	var text []byte
	err := check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		given := value.native()
		var count C.size_t
		result := C.argand_terminal_text(native, &given, nil, 0, &count)
		if result != C.ARGAND_RESULT_OK || count == 0 {
			return result
		}
		text = make([]byte, int(count))
		return C.argand_terminal_text(native, &given, (*C.char)(unsafe.Pointer(&text[0])), count, &count)
	}))
	if err != nil {
		return "", err
	}
	return string(text), nil
}

// Event puts a key, text, a paste, the pointer on the screen's cells, the wheel or the focus into Output, as the bytes the
// program expects now. It says whether the program has a use for it. Give a key its text: without one a key that types a
// character is not used, and its text comes by itself.
func (terminal *Terminal) Event(input Input) (used bool, err error) {
	var out C.bool
	err = check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		value := input.native(0)
		return C.argand_go_terminal_event(native, &value, nativeBytes(input.Text), &out)
	}))
	runtime.KeepAlive(input.Text)
	return bool(out), err
}

// Output is what waits to be written to the program: what was typed, and answers to its questions. Say with Sent how much
// of it was written.
func (terminal *Terminal) Output() ([]byte, error) {
	var out []byte
	err := check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		text, err := copyBytes(C.argand_terminal_output(native))
		if err != nil {
			return C.ARGAND_RESULT_OUT_OF_RANGE
		}
		out = []byte(text)
		return C.ARGAND_RESULT_OK
	}))
	return out, err
}

// Sent lets go of the first bytes of Output, which were written.
func (terminal *Terminal) Sent(count int) error {
	if count < 0 {
		return OutOfRange
	}
	return check(terminal.lend(func(native *C.ArgandTerminal) C.ArgandResult {
		return C.argand_terminal_sent(native, C.size_t(count))
	}))
}

// TerminalViewOptions is how a terminal is shown.
type TerminalViewOptions struct {
	Terminal  *Terminal
	Preferred Size // By layout. Zero: the size of a fixed terminal, else 80 by 24.
	// Fixed keeps the size of the terminal, and what has no room is cut off. Otherwise the terminal gets the size of the
	// view: compare the size in Info after a publication and tell the pseudoterminal.
	Fixed     bool
	ReadOnly  bool  // Nothing a person does reaches the program.
	TabLeaves bool  // Tab goes on to the next element in place of the program.
	Steady    bool  // The cursor never blinks.
	Selected  Style // Transparent, each: a blue ground, and the ink that is there.
}

// TerminalShown is what of a terminal is in view.
type TerminalShown struct {
	Size      Size
	Line      uint64 // The first line shown.
	Follows   bool   // It shows the screen, and stays with it.
	Selected  bool
	Selection TerminalRange
}

func (options TerminalViewOptions) lend(call func(*C.ArgandTerminalViewOptions) C.ArgandResult) C.ArgandResult {
	return options.Terminal.lend(func(terminal *C.ArgandTerminal) C.ArgandResult {
		return call(&C.ArgandTerminalViewOptions{terminal: terminal, preferred: options.Preferred.native(), fixed: C.bool(options.Fixed),
			read_only: C.bool(options.ReadOnly), tab_leaves: C.bool(options.TabLeaves), steady: C.bool(options.Steady),
			selected: options.Selected.native()})
	})
}

// MountTerminal mounts a view of a terminal. It takes the keys, text, pastes and the pointer to the program, and lets a
// person scroll, select and copy.
func (tree *Tree) MountTerminal(parent Node, mount MountOptions, options TerminalViewOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandTerminalViewOptions) C.ArgandResult {
			return C.argand_terminal_view_mount(tree, parent, mount.native(), native, out)
		})
	})
}

// ConfigureTerminal replaces the options. With the same terminal the place and the selection stay.
func (tree *Tree) ConfigureTerminal(node Node, options TerminalViewOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandTerminalViewOptions) C.ArgandResult {
			return C.argand_terminal_view_configure(tree, id, native)
		})
	})
}

// TerminalShown reads what of the terminal is in view.
func (tree *Tree) TerminalShown(node Node) (TerminalShown, error) {
	var out C.ArgandTerminalShown
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_terminal_view_shown(tree, id, &out)
	})
	return TerminalShown{Size: Size{Columns: uint32(out.size.columns), Rows: uint32(out.size.rows)}, Line: uint64(out.line),
		Follows: bool(out.follows), Selected: bool(out.selected), Selection: TerminalRange{FirstLine: uint64(out.selection.first_line),
			LastLine: uint64(out.selection.last_line), FirstColumn: uint32(out.selection.first_column),
			LastColumn: uint32(out.selection.last_column), Block: bool(out.selection.block)}}, err
}

// ScrollTerminal shows from this line on, as near as there is, without an event. TerminalEnd follows the screen.
func (tree *Tree) ScrollTerminal(node Node, line uint64) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_terminal_view_scroll(tree, id, C.uint64_t(line))
	})
}

// SelectTerminal selects without an event and without scrolling. Nil selects nothing.
func (tree *Tree) SelectTerminal(node Node, value *TerminalRange) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		if value == nil {
			return C.argand_terminal_view_select(tree, id, nil)
		}
		given := value.native()
		return C.argand_terminal_view_select(tree, id, &given)
	})
}

const TerminalIntentKind uint32 = C.ARGAND_INTENT_TERMINAL

type TerminalEventKind uint32

const (
	TerminalOutput   TerminalEventKind = C.ARGAND_TERMINAL_VIEW_OUTPUT   // Count bytes wait for the program.
	TerminalScrolled TerminalEventKind = C.ARGAND_TERMINAL_VIEW_SCROLLED // Line is the first one shown now, or TerminalEnd.
	TerminalSelected TerminalEventKind = C.ARGAND_TERMINAL_VIEW_SELECTED // Count is the bytes of the text that is selected.
)

type TerminalEvent struct {
	Kind        TerminalEventKind
	Line, Count uint64
}

// DecodeTerminalIntent checks the kind and payload of a queued intent of a terminal.
func DecodeTerminalIntent(intent EventIntent) (TerminalEvent, error) {
	var out C.ArgandTerminalViewEvent
	err := intent.lend(func(native C.ArgandEventIntentView) C.ArgandResult {
		return C.argand_terminal_view_event_decode(native, &out)
	})
	if err != nil {
		return TerminalEvent{}, err
	}
	return TerminalEvent{Kind: TerminalEventKind(out.kind), Line: uint64(out.line), Count: uint64(out.count)}, nil
}
