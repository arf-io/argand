package argand

/*
#include <argand/lanes.h>
*/
import "C"

import (
	"math"
	"runtime"
)

// LanesNone is no mark.
const LanesNone uint32 = C.ARGAND_LANES_NONE

// Lane is a line for one thing that goes on.
type Lane struct {
	Name string
	Ink  Color // What its marks are filled with, unless they say otherwise. Transparent: as the style.
}

// LaneMark is one time that it did. An End at the Start is a moment, shown as a diamond.
type LaneMark struct {
	Lane        uint32
	Start, End  float64
	Open        bool // It has not ended yet: it goes on to the end of the view.
	Label       string
	Ground, Ink Color // Its filling and its letters. Transparent: as the lane, and dark or light by the filling.
}

// LanesStyle are the colors of lanes. Change some of DefaultLanesStyle.
type LanesStyle struct {
	Axis, Names, Normal, Selected Style
	Mark                          Color // The filling of the marks of a lane without an ink.
	Cursor                        Color
	Width                         WidthPolicy
}

func DefaultLanesStyle() LanesStyle {
	native := C.argand_lanes_style_default()
	return LanesStyle{Axis: styleFromNative(native.axis), Names: styleFromNative(native.names), Normal: styleFromNative(native.normal),
		Selected: styleFromNative(native.selected), Mark: colorFromNative(native.mark), Cursor: colorFromNative(native.cursor),
		Width: WidthPolicy{WidthChoice(native.width.ambiguous), WidthChoice(native.width.emoji)}}
}

// LanesState is what is in view: with Start and End zero everything there is, also what is still to come.
type LanesState struct {
	Start, End float64
	Cursor     float64
	HasCursor  bool   // A line through all lanes at Cursor.
	Selected   uint32 // A mark or LanesNone.
	FirstLine  uint32 // Lines scrolled off.
}

type LanesOptions struct {
	Lanes []Lane
	Marks []LaneMark
	// Source gives the marks as rows, in place of Marks: the name of the lane, start, end, and if there is a fourth
	// column, the label. An empty end is a moment, and "+" goes on.
	Source         *RowSource
	First, Last    float64 // What everything reaches over at least. Both zero: from the first mark to the last.
	Time           bool    // The numbers are seconds, and the axis says 0:42 and 2h 14m.
	Follow         bool    // When the end of everything is in view and later marks come, so are they.
	Bare           bool    // No axis.
	Detail         bool    // A line at the bottom about the mark under the pointer, or else the selected one.
	Stack          uint32  // Marks of a lane that overlap stand under one another, in up to so many lines.
	NameColumns    uint32
	PreferredLines uint32
	ASCII          bool
	Style          *LanesStyle
	State          *LanesState // Nil: everything in view and nothing selected, or as the mounted view stands.
}

type LanesView struct {
	State               LanesState
	Start, End          float64 // What is in view, in numbers also when that is everything.
	First, Last         float64 // What everything is.
	Lanes, Marks        uint32
	Lines, VisibleLines uint32
	Pointed             uint32 // The mark under the pointer or LanesNone.
}

func (state LanesState) native() C.ArgandLanesState {
	return C.ArgandLanesState{start: C.double(state.Start), end: C.double(state.End), cursor: C.double(state.Cursor),
		has_cursor: C.bool(state.HasCursor), selected: C.uint32_t(state.Selected), first_line: C.uint32_t(state.FirstLine)}
}

// lend gives the options to a call, with their source held open for as long.
func (options LanesOptions) lend(call func(*C.ArgandLanesOptions) C.ArgandResult) C.ArgandResult {
	if uint64(len(options.Lanes)) > math.MaxUint32 || uint64(len(options.Marks)) > math.MaxUint32 {
		return C.ARGAND_RESULT_OUT_OF_RANGE
	}
	var pins runtime.Pinner
	defer pins.Unpin()
	native := C.ArgandLanesOptions{lane_count: C.uint32_t(len(options.Lanes)), mark_count: C.uint32_t(len(options.Marks)),
		first: C.double(options.First), last: C.double(options.Last), time: C.bool(options.Time), follow: C.bool(options.Follow),
		bare: C.bool(options.Bare), detail: C.bool(options.Detail), stack: C.uint32_t(options.Stack),
		name_columns: C.uint32_t(options.NameColumns), preferred_lines: C.uint32_t(options.PreferredLines), ascii: C.bool(options.ASCII)}
	if len(options.Lanes) > 0 {
		lanes := make([]C.ArgandLane, len(options.Lanes))
		for index, lane := range options.Lanes {
			lanes[index] = C.ArgandLane{name: tableText(lane.Name, &pins), ink: lane.Ink.native()}
		}
		pins.Pin(&lanes[0])
		native.lanes = &lanes[0]
	}
	if len(options.Marks) > 0 {
		marks := make([]C.ArgandLaneMark, len(options.Marks))
		for index, mark := range options.Marks {
			marks[index] = C.ArgandLaneMark{lane: C.uint32_t(mark.Lane), start: C.double(mark.Start), end: C.double(mark.End),
				open: C.bool(mark.Open), label: tableText(mark.Label, &pins), ground: mark.Ground.native(), ink: mark.Ink.native()}
		}
		pins.Pin(&marks[0])
		native.marks = &marks[0]
	}
	if options.State != nil {
		state := options.State.native()
		pins.Pin(&state)
		native.state = &state
	}
	if given := options.Style; given != nil {
		style := C.ArgandLanesStyle{axis: given.Axis.native(), names: given.Names.native(), normal: given.Normal.native(),
			selected: given.Selected.native(), mark: given.Mark.native(), cursor: given.Cursor.native(), width: given.Width.native()}
		pins.Pin(&style)
		native.style = &style
	}
	if options.Source == nil {
		return call(&native)
	}
	return options.Source.lend(func(source *C.ArgandRowSource) C.ArgandResult {
		native.source = source
		return call(&native)
	})
}

// MountLanes mounts lanes over time: a line for each thing that goes on, marks for when it did, one axis for all of them.
func (tree *Tree) MountLanes(parent Node, mount MountOptions, options LanesOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandLanesOptions) C.ArgandResult {
			return C.argand_lanes_mount(tree, parent, mount.native(), native, out)
		})
	})
}

// ConfigureLanes replaces everything. With no State what is in view, the cursor and the selection stay.
func (tree *Tree) ConfigureLanes(node Node, options LanesOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandLanesOptions) C.ArgandResult {
			return C.argand_lanes_configure(tree, id, native)
		})
	})
}

// SetLanes writes state without an event. A mark that is newly selected is brought into view.
func (tree *Tree) SetLanes(node Node, state LanesState) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_lanes_set(tree, id, state.native())
	})
}

// Lanes reads what is in view and what there is.
func (tree *Tree) Lanes(node Node) (LanesView, error) {
	var out C.ArgandLanesView
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_lanes_view(tree, id, &out)
	})
	return LanesView{Start: float64(out.start), End: float64(out.end), First: float64(out.first), Last: float64(out.last),
		Lanes: uint32(out.lanes), Marks: uint32(out.marks), Lines: uint32(out.lines), VisibleLines: uint32(out.visible_lines),
		Pointed: uint32(out.pointed), State: LanesState{Start: float64(out.state.start), End: float64(out.state.end),
			Cursor: float64(out.state.cursor), HasCursor: bool(out.state.has_cursor), Selected: uint32(out.state.selected),
			FirstLine: uint32(out.state.first_line)}}, err
}

// LaneMarkPlace is where a mark stands on the last published frame, in cells of the view, and whether it is in it.
func (tree *Tree) LaneMarkPlace(node Node, mark uint32) (Rect, bool, error) {
	var out C.ArgandCellRect
	var visible C.bool
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_lanes_place(tree, id, C.uint32_t(mark), &visible, &out)
	})
	return rectFromNative(out), bool(visible), err
}

const LanesIntentKind uint32 = C.ARGAND_INTENT_LANES

type LanesEventKind uint32

const (
	LanesSelected  LanesEventKind = C.ARGAND_LANES_SELECTED  // Mark.
	LanesActivated LanesEventKind = C.ARGAND_LANES_ACTIVATED // Mark: a click, Enter or Space.
	LanesPointed   LanesEventKind = C.ARGAND_LANES_POINTED   // Mark, or LanesNone when the pointer went from one to an empty place.
	LanesViewed    LanesEventKind = C.ARGAND_LANES_VIEWED    // Start and End are in view now.
	LanesCursor    LanesEventKind = C.ARGAND_LANES_CURSOR    // Start is where the cursor is now.
	LanesScrolled  LanesEventKind = C.ARGAND_LANES_SCROLLED  // Line is the first one now.
)

type LanesEvent struct {
	Kind       LanesEventKind
	Mark, Line uint32
	Start, End float64
}

// DecodeLanesIntent checks the kind and payload of a queued intent of lanes.
func DecodeLanesIntent(intent EventIntent) (LanesEvent, error) {
	var out C.ArgandLanesEvent
	err := intent.lend(func(native C.ArgandEventIntentView) C.ArgandResult { return C.argand_lanes_event_decode(native, &out) })
	if err != nil {
		return LanesEvent{}, err
	}
	return LanesEvent{Kind: LanesEventKind(out.kind), Mark: uint32(out.mark), Line: uint32(out.line),
		Start: float64(out.start), End: float64(out.end)}, nil
}
