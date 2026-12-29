package argand

/*
#include <argand/table.h>
*/
import "C"

import (
	"math"
	"runtime"
	"unsafe"
)

const TableNone uint32 = C.ARGAND_TABLE_NONE

type TableOrder uint32

const (
	TableUnsorted   TableOrder = C.ARGAND_TABLE_UNSORTED
	TableAscending  TableOrder = C.ARGAND_TABLE_ASCENDING
	TableDescending TableOrder = C.ARGAND_TABLE_DESCENDING
)

type TableSort struct {
	Order  TableOrder
	Column uint32
}

// TableKind is what the cells of a column hold, and so how they look and sort. A cell that holds anything else is shown as
// the text it is.
type TableKind uint32

const (
	TableKindText      TableKind = C.ARGAND_TABLE_KIND_TEXT
	TableKindNumber    TableKind = C.ARGAND_TABLE_KIND_NUMBER
	TableKindTime      TableKind = C.ARGAND_TABLE_KIND_TIME // A count of seconds, shown as 0:42, 3:07 or 5d 02:14:09.
	TableKindBar       TableKind = C.ARGAND_TABLE_KIND_BAR
	TableKindSparkline TableKind = C.ARGAND_TABLE_KIND_SPARKLINE // Numbers with spaces between, the last of them as small columns.
	TableKindState     TableKind = C.ARGAND_TABLE_KIND_STATE     // The name of one of TableOptions.States.
)

// TableStateMark is a state that a cell of a TableKindState column can name.
type TableStateMark struct {
	Name string
	Mark string // Before the name, one glyph, or "". It stands alone where there is no room for both.
	Ink  Color  // Transparent: as the column.
}

type TableColumn struct {
	Title      string
	Width      uint32
	Unsortable bool
	Align      Align  // Where the title and the cells sit. Numbers go at AlignEnd.
	Decimals   uint32 // Cells kept after the decimal point of an AlignEnd column, so that points stand under one another.
	Numeric    bool   // Literal rows sort by the number in the cell. Cells without one come last.
	Kind       TableKind
	// What an empty and a full bar stand for, and the lowest and highest small column. Both zero: 0 and 1 for a bar, the
	// least and greatest number of the cell for a sparkline.
	Minimum, Maximum float64
	Ink              Color  // Of its cells, unless a cell has its own. Transparent: as the row.
	Least            uint32 // A column that shares the width left over gets at least so many cells.
	Hide             uint32 // Zero: always there. When the columns do not fit, the one with the greatest number is left out first.
}

type TablePage struct {
	RowCount uint32
	Start    uint32
}

type TableState struct {
	Selected uint32
	FirstRow uint32
	Sort     TableSort
	Column   uint32 // With SelectCells: of the selected cell.
	// With Sideways: how many columns after the pinned ones are scrolled off.
	FirstColumn uint32
}

type TableView struct {
	State                 TableState
	FirstRow, VisibleRows uint32
	Rows                  uint32 // How many there are now.
	Sorting               bool   // The rows of Source are still being put in order: they stand as before.
}

type TableOptions struct {
	Columns                   []TableColumn
	Rows                      [][]string
	Links                     [][]string // Where each cell leads, in the shape of Rows; "" for nowhere. Nil: no cell leads anywhere.
	Page                      *TablePage
	State                     *TableState
	Style                     *ControlStyle // Focused supplies the header colors; Engaged supplies selected rows.
	PreferredRows, MaxColumns uint32
	MaxLoadedRows             uint32
	MaxCellBytes              uint
	ASCII                     bool    // "^" and "v" by the sorted title and "|" for the position, for want of finer marks.
	Position                  bool    // A mark at the right edge says which rows are in view.
	LinkForeground            Color   // Text of a cell that leads somewhere, outside the selected row. Zero: as its row.
	HeaderLetters             Letters // How the letters of the headings look.
	// Source gives the rows in place of Rows, Links and Page. The table shows its first columns, and none once it is closed.
	Source *RowSource
	Follow bool             // With Source: when the last row is in view and rows are added, so are they.
	States []TableStateMark // What the state columns name.
	// SelectCells selects one cell of a row. Left and Right go to the next column.
	SelectCells bool
	// Sideways: columns that do not fit keep their width and are scrolled, but the first PinnedColumns.
	Sideways      bool
	PinnedColumns uint32
	Resizable     bool // A drag on the end of a heading changes the width of its column.
	Bare          bool // No headings: one column, Source and Follow make a list or a log.
}

func (state TableState) native() C.ArgandTableState {
	return C.ArgandTableState{selected: C.uint32_t(state.Selected), first_row: C.uint32_t(state.FirstRow),
		sort:   C.ArgandTableSort{order: C.ArgandTableOrder(state.Sort.Order), column: C.uint32_t(state.Sort.Column)},
		column: C.uint32_t(state.Column), first_column: C.uint32_t(state.FirstColumn)}
}

func tableText(text string, pins *runtime.Pinner) C.ArgandByteView {
	if text != "" {
		pins.Pin(unsafe.StringData(text))
	}
	return nativeBytes(text)
}

func (options TableOptions) native(pins *runtime.Pinner) (C.ArgandTableOptions, error) {
	width, height := len(options.Columns), len(options.Rows)
	if width == 0 {
		return C.ArgandTableOptions{}, InvalidArgument
	}
	if uint64(width) > math.MaxUint32 || uint64(height) > math.MaxUint32 || height > math.MaxInt/width {
		return C.ArgandTableOptions{}, OutOfRange
	}
	columns := make([]C.ArgandTableColumn, width)
	for index, column := range options.Columns {
		columns[index] = C.ArgandTableColumn{title: tableText(column.Title, pins), columns: C.uint32_t(column.Width),
			unsortable: C.bool(column.Unsortable), align: C.ArgandAlign(column.Align), decimals: C.uint32_t(column.Decimals),
			numeric: C.bool(column.Numeric), kind: C.ArgandTableKind(column.Kind), minimum: C.double(column.Minimum),
			maximum: C.double(column.Maximum), ink: column.Ink.native(), least: C.uint32_t(column.Least), hide: C.uint32_t(column.Hide)}
	}
	pins.Pin(&columns[0])
	native := C.ArgandTableOptions{columns: &columns[0], column_count: C.uint32_t(width), row_count: C.uint32_t(height),
		preferred_rows: C.uint32_t(options.PreferredRows), max_columns: C.uint32_t(options.MaxColumns),
		max_loaded_rows: C.uint32_t(options.MaxLoadedRows), max_cell_bytes: C.size_t(options.MaxCellBytes),
		ascii: C.bool(options.ASCII), position: C.bool(options.Position), link_foreground: options.LinkForeground.native(),
		header_letters: C.uint32_t(options.HeaderLetters), follow: C.bool(options.Follow),
		select_cells: C.bool(options.SelectCells), sideways: C.bool(options.Sideways),
		pinned_columns: C.uint32_t(options.PinnedColumns), resizable: C.bool(options.Resizable),
		bare: C.bool(options.Bare)}
	if len(options.States) > 0 {
		states := make([]C.ArgandTableStateMark, len(options.States))
		for index, state := range options.States {
			states[index] = C.ArgandTableStateMark{name: tableText(state.Name, pins), mark: tableText(state.Mark, pins), ink: state.Ink.native()}
		}
		pins.Pin(&states[0])
		native.states, native.state_count = &states[0], C.uint32_t(len(states))
	}
	cells := make([]C.ArgandByteView, 0, width*height)
	for _, row := range options.Rows {
		if len(row) != width {
			return C.ArgandTableOptions{}, InvalidArgument
		}
		for _, cell := range row {
			cells = append(cells, tableText(cell, pins))
		}
	}
	if len(cells) > 0 {
		pins.Pin(&cells[0])
		native.cells, native.cell_count = &cells[0], C.size_t(len(cells))
	}
	if options.Links != nil {
		if len(options.Links) != height {
			return C.ArgandTableOptions{}, InvalidArgument
		}
		links := make([]C.ArgandByteView, 0, width*height)
		for _, row := range options.Links {
			if len(row) != width {
				return C.ArgandTableOptions{}, InvalidArgument
			}
			for _, address := range row {
				links = append(links, tableText(address, pins))
			}
		}
		if len(links) > 0 {
			pins.Pin(&links[0])
			native.links = &links[0]
		}
	}
	if options.Page != nil {
		native.paged, native.row_count, native.page_start = true, C.uint32_t(options.Page.RowCount), C.uint32_t(options.Page.Start)
	}
	if options.State != nil {
		state := options.State.native()
		pins.Pin(&state)
		native.state = &state
	}
	if style := options.Style.native(); style != nil {
		tableStyle := C.ArgandTableStyle{header: style.focused, normal: style.normal, selected: style.engaged, width: style.width}
		pins.Pin(&tableStyle)
		native.style = &tableStyle
	}
	return native, nil
}

// lend gives the options to a call, with their source held open for as long.
func (options TableOptions) lend(call func(*C.ArgandTableOptions) C.ArgandResult) C.ArgandResult {
	var pins runtime.Pinner
	defer pins.Unpin()
	native, err := options.native(&pins)
	if err != nil {
		return nativeStatus(err)
	}
	if options.Source == nil {
		return call(&native)
	}
	return options.Source.lend(func(source *C.ArgandRowSource) C.ArgandResult {
		native.source = source
		return call(&native)
	})
}

// MountTable mounts a table from literal rows, one window of a larger data source, or a RowSource.
func (tree *Tree) MountTable(parent Node, mount MountOptions, options TableOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandTableOptions) C.ArgandResult {
			return C.argand_table_mount(tree, parent, mount.native(), native, out)
		})
	})
}

// ConfigureTable replaces the data or current page without replacing the node.
func (tree *Tree) ConfigureTable(node Node, options TableOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandTableOptions) C.ArgandResult {
			return C.argand_table_configure(tree, id, native)
		})
	})
}

// SetTable changes state without emitting a user intent. TableNone clears selection.
func (tree *Tree) SetTable(node Node, state TableState) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_table_set(tree, id, state.native())
	})
}

// Table reads the current state and the last rendered row range.
func (tree *Tree) Table(node Node) (TableView, error) {
	var out C.ArgandTableView
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_table_view(tree, id, &out)
	})
	return TableView{FirstRow: uint32(out.first_row), VisibleRows: uint32(out.visible_rows),
		Rows: uint32(out.rows), Sorting: bool(out.sorting),
		State: TableState{Selected: uint32(out.state.selected), FirstRow: uint32(out.state.first_row),
			Sort:   TableSort{Order: TableOrder(out.state.sort.order), Column: uint32(out.state.sort.column)},
			Column: uint32(out.state.column), FirstColumn: uint32(out.state.first_column)}}, err
}

// ResizeTableColumn gives a column a width, as a person's drag does. Zero goes back to what it was configured with.
func (tree *Tree) ResizeTableColumn(node Node, column, width uint32) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_table_resize(tree, id, C.uint32_t(column), C.uint32_t(width))
	})
}

// TableWidths is how wide the first count columns are on the last published frame. Zero is one that is not there.
func (tree *Tree) TableWidths(node Node, count uint32) ([]uint32, error) {
	out := make([]uint32, max(count, 1))
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_table_widths(tree, id, (*C.uint32_t)(&out[0]), C.uint32_t(count))
	})
	if err != nil {
		return nil, err
	}
	return out[:count], nil
}

const TableIntentKind uint32 = C.ARGAND_INTENT_TABLE

type TableEventKind uint32

const (
	TableSelected      TableEventKind = C.ARGAND_TABLE_SELECTED
	TableScrolled      TableEventKind = C.ARGAND_TABLE_SCROLLED
	TableSorted        TableEventKind = C.ARGAND_TABLE_SORTED
	TableResized       TableEventKind = C.ARGAND_TABLE_RESIZED
	TableMovedSideways TableEventKind = C.ARGAND_TABLE_MOVED_SIDEWAYS // Index is how many columns are scrolled off.
)

type TableEvent struct {
	Kind   TableEventKind
	Index  uint32 // A row for select or scroll, a column for sort and resize.
	Order  TableOrder
	Column uint32 // Of the cell that was selected, with SelectCells.
	Width  uint32 // Of a column that was resized.
}

// DecodeTableIntent checks the kind and payload of a queued table intent.
func DecodeTableIntent(intent EventIntent) (TableEvent, error) {
	var out C.ArgandTableEvent
	err := intent.lend(func(native C.ArgandEventIntentView) C.ArgandResult { return C.argand_table_event_decode(native, &out) })
	if err != nil {
		return TableEvent{}, err
	}
	return TableEvent{Kind: TableEventKind(out.kind), Index: uint32(out.index), Order: TableOrder(out.order),
		Column: uint32(out.column), Width: uint32(out.width)}, nil
}
