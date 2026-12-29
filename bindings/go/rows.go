package argand

/*
#include <argand/rows.h>
#include <argand/table.h>
*/
import "C"

import (
	"math"
	"runtime"
	"sync"
	"unsafe"
)

// RowCell is what one column of one row says. A zero one is an empty cell that looks as its row does.
type RowCell struct {
	Text                   string // One line.
	Link                   string // Where it leads, or "".
	Foreground, Background Color  // Its ink, and what lies under it. Transparent: as its row.
}

// RowSourceOptions says what a source of rows holds. A zero MaxCellBytes selects 1024.
type RowSourceOptions struct {
	Columns      uint32
	Rows         uint64 // Empty ones to start with.
	MaxCellBytes uint
}

// RowSourceView is how many rows there are now. Revision grows with every change.
type RowSourceView struct {
	Rows, Revision uint64
	Columns        uint32
}

type rowSourceState struct {
	mu     sync.Mutex
	native *C.ArgandRowSource
}

// RowSource holds rows that may change while tables show them: TableOptions.Source. Only the cells that a Write changes
// are drawn again. Several tables can show one source, also of different trees; a change reaches those trees, so make it
// where they are used, never while another goroutine is at work on one.
type RowSource struct{ state *rowSourceState }

// NewRowSource makes a source. Close it when no table needs it.
func NewRowSource(options RowSourceOptions) (*RowSource, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state := &rowSourceState{}
	native := C.ArgandRowSourceOptions{columns: C.uint32_t(options.Columns), rows: C.uint64_t(options.Rows),
		max_cell_bytes: C.size_t(options.MaxCellBytes)}
	if err := check(C.argand_row_source_create(nil, &native, &state.native)); err != nil {
		return nil, err
	}
	return &RowSource{state}, nil
}

// lend gives the source to a call. A nil source is one that is closed.
func (source *RowSource) lend(call func(*C.ArgandRowSource) C.ArgandResult) C.ArgandResult {
	if source == nil || source.state == nil {
		return C.ARGAND_RESULT_STALE_REFERENCE
	}
	source.state.mu.Lock()
	defer source.state.mu.Unlock()
	if source.state.native == nil {
		return C.ARGAND_RESULT_STALE_REFERENCE
	}
	return call(source.state.native)
}

// Close lets go of the rows. A table that showed them shows none.
func (source *RowSource) Close() {
	if source == nil || source.state == nil {
		return
	}
	source.state.mu.Lock()
	defer source.state.mu.Unlock()
	C.argand_row_source_destroy(source.state.native)
	source.state.native = nil
}

// Write puts rows in from the row first on, which is at most the count there is. Rows after the last are added. Every row
// has one cell per column. A refused call leaves the source as it was.
func (source *RowSource) Write(first uint64, rows [][]RowCell) error {
	if len(rows) == 0 {
		return check(source.lend(func(native *C.ArgandRowSource) C.ArgandResult {
			return C.argand_row_source_write(native, C.uint64_t(first), nil, 0)
		}))
	}
	width := len(rows[0])
	if width == 0 || len(rows) > math.MaxInt/width {
		return InvalidArgument
	}
	var pins runtime.Pinner
	defer pins.Unpin()
	cells := make([]C.ArgandRowCell, 0, width*len(rows))
	for _, row := range rows {
		if len(row) != width {
			return InvalidArgument
		}
		for _, cell := range row {
			cells = append(cells, C.ArgandRowCell{text: tableText(cell.Text, &pins), link: tableText(cell.Link, &pins),
				foreground: cell.Foreground.native(), background: cell.Background.native()})
		}
	}
	return check(source.lend(func(native *C.ArgandRowSource) C.ArgandResult {
		var view C.ArgandRowSourceView
		if result := C.argand_row_source_view(native, &view); result != C.ARGAND_RESULT_OK {
			return result
		}
		if uint64(width) != uint64(view.columns) {
			return C.ARGAND_RESULT_INVALID_ARGUMENT
		}
		return C.argand_row_source_write(native, C.uint64_t(first), unsafe.SliceData(cells), C.size_t(len(cells)))
	}))
}

// Resize makes the rows more, with empty ones, or fewer: the last ones go.
func (source *RowSource) Resize(rows uint64) error {
	return check(source.lend(func(native *C.ArgandRowSource) C.ArgandResult {
		return C.argand_row_source_resize(native, C.uint64_t(rows))
	}))
}

// View reads how many rows there are now.
func (source *RowSource) View() (RowSourceView, error) {
	var out C.ArgandRowSourceView
	err := check(source.lend(func(native *C.ArgandRowSource) C.ArgandResult {
		return C.argand_row_source_view(native, &out)
	}))
	return RowSourceView{Rows: uint64(out.rows), Revision: uint64(out.revision), Columns: uint32(out.columns)}, err
}

// TableRow is which row of the literal data, or of the source, a display index is now: what an event's index stands for
// once the table has sorted.
func (tree *Tree) TableRow(node Node, index uint32) (uint32, error) {
	var out C.uint32_t
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_table_row(tree, id, C.uint32_t(index), &out)
	})
	return uint32(out), err
}
