package argand

/*
#include <argand/component.h>
#include <argand/frame.h>
*/
import "C"

// Frame reads a published tree snapshot or a live owned offscreen frame.
// A published snapshot expires on the next successful publication or close.
// An offscreen reference sees the current cells until the frame closes.
type Frame struct {
	tree      Tree
	revision  uint64
	offscreen *offscreenState
	scene     SceneFrame
}

// Letters are how the letters of a glyph look, beside its two colors: any of
// these together, and zero for plain. A terminal shows those it knows, a window
// and a page draw them. A mark that is none of these is InvalidArgument.
type Letters uint32

const (
	LettersBold      Letters = C.ARGAND_LETTERS_BOLD
	LettersItalic    Letters = C.ARGAND_LETTERS_ITALIC
	LettersUnderline Letters = C.ARGAND_LETTERS_UNDERLINE
	LettersStrike    Letters = C.ARGAND_LETTERS_STRIKE
	LettersAll       Letters = C.ARGAND_LETTERS_ALL
)

type Cell struct {
	Glyph   string
	Lead    Point
	Columns uint8
	Owner   uint64
	Style   Style
	Link    string  // The address the glyph leads to, "" for none.
	Letters Letters // How the glyph's letters look.
}

// cellFromNative copies a cell out of a frame.
func cellFromNative(out C.ArgandCellView) (Cell, error) {
	glyph, err := copyBytes(out.glyph)
	if err != nil {
		return Cell{}, err
	}
	link, err := copyBytes(out.link)
	return Cell{Glyph: glyph, Lead: pointFromNative(out.lead), Columns: uint8(out.glyph_columns),
		Owner: uint64(out.owner), Style: styleFromNative(out.style), Link: link, Letters: Letters(out.letters)}, err
}

func (tree *Tree) Frame() (Frame, error) {
	state, err := tree.acquire()
	if err != nil {
		return Frame{}, err
	}
	defer state.release()
	if C.argand_tree_frame(state.native) == nil {
		return Frame{}, StaleReference
	}
	return Frame{tree: *tree, revision: state.revision}, nil
}

func (frame Frame) borrow() (*C.ArgandFrame, func(), error) {
	if frame.offscreen != nil {
		native, err := frame.offscreen.acquire()
		if err != nil {
			return nil, nil, err
		}
		return native, frame.offscreen.release, nil
	}
	if scene := frame.scene.scene; scene != nil {
		if err := scene.acquire(); err != nil {
			return nil, nil, err
		}
		native, err := frame.scene.current()
		if err != nil {
			scene.release()
			return nil, nil, err
		}
		return native, scene.release, nil
	}
	state, err := frame.tree.acquire()
	if err != nil {
		return nil, nil, err
	}
	native, err := frame.borrowedNative(state)
	if err != nil {
		state.release()
		return nil, nil, err
	}
	return native, state.release, nil
}

// borrowedNative uses a tree which the caller already holds.
func (frame Frame) borrowedNative(state *treeState) (*C.ArgandFrame, error) {
	if state.revision != frame.revision {
		return nil, StaleReference
	}
	native := C.argand_tree_frame(state.native)
	if native == nil {
		return nil, StaleReference
	}
	return native, nil
}

func (frame Frame) Size() (Size, error) {
	native, release, err := frame.borrow()
	if err != nil {
		return Size{}, err
	}
	defer release()
	return sizeFromNative(C.argand_frame_size(native)), nil
}

func (frame Frame) Cell(at Point) (Cell, error) {
	native, release, err := frame.borrow()
	if err != nil {
		return Cell{}, err
	}
	defer release()
	var out C.ArgandCellView
	if err := check(C.argand_frame_cell(native, at.native(), &out)); err != nil {
		return Cell{}, err
	}
	return cellFromNative(out)
}

type CellBackground struct {
	Color Color
	Owner uint64
}

// Background reads a physical cell's background and its separate owner.
func (frame Frame) Background(at Point) (CellBackground, error) {
	native, release, err := frame.borrow()
	if err != nil {
		return CellBackground{}, err
	}
	defer release()
	var out C.ArgandCellBackground
	status := C.argand_frame_background(native, at.native(), &out)
	return CellBackground{Color: colorFromNative(out.color), Owner: uint64(out.owner)}, check(status)
}

// frameBorrows shares leases across layers of an atomic native call.
type frameBorrows struct {
	paintTree *treeState
	destFrame *offscreenState
	held      map[any]func()
}

func (borrows *frameBorrows) hold(frame Frame) (*C.ArgandFrame, error) {
	if state := frame.offscreen; state != nil {
		if state != borrows.destFrame && borrows.held[state] == nil {
			if _, err := state.acquire(); err != nil {
				return nil, err
			}
			borrows.save(state, state.release)
		}
		return state.native, nil
	}
	if scene := frame.scene.scene; scene != nil {
		if borrows.held[scene] == nil {
			if err := scene.acquire(); err != nil {
				return nil, err
			}
			borrows.save(scene, scene.release)
		}
		return frame.scene.current()
	}
	state := frame.tree.state
	if state == nil {
		return nil, StaleReference
	}
	if state != borrows.paintTree && borrows.held[state] == nil {
		if _, err := frame.tree.acquire(); err != nil {
			return nil, err
		}
		borrows.save(state, state.release)
	}
	return frame.borrowedNative(state)
}

func (borrows *frameBorrows) save(owner any, release func()) {
	if borrows.held == nil {
		borrows.held = make(map[any]func())
	}
	borrows.held[owner] = release
}

func (borrows *frameBorrows) close() {
	for _, release := range borrows.held {
		release()
	}
}
