package argand

/*
#include <argand/diff.h>
#include <argand/diff_view.h>
*/
import "C"

import (
	"runtime"
	"sync"
	"unsafe"
)

// DiffNone is no line and no section.
const DiffNone uint32 = C.ARGAND_DIFF_NONE

type DiffKind uint32

const (
	DiffSame    DiffKind = C.ARGAND_DIFF_SAME
	DiffRemoved DiffKind = C.ARGAND_DIFF_REMOVED
	DiffAdded   DiffKind = C.ARGAND_DIFF_ADDED
)

type DiffSectionKind uint32

const (
	DiffChanged   DiffSectionKind = C.ARGAND_DIFF_CHANGED // Lines that changed with a few around them.
	DiffUnchanged DiffSectionKind = C.ARGAND_DIFF_UNCHANGED
	DiffFile      DiffSectionKind = C.ARGAND_DIFF_FILE // The name of a file, without lines. The sections up to the next one are its own.
)

type DiffLine struct {
	Kind          DiffKind
	Before, After uint32 // Its number in each text, from 1. Zero where it is not.
	Text          string // Without its end.
	Unended       bool   // It is the last of its text and no line end follows it.
	Other         uint32 // The line it was, or that it became, or DiffNone.
	Marks         []ByteSpan
}

type DiffSection struct {
	Kind            DiffSectionKind
	First, Count    uint32 // Its lines.
	Before, After   uint32 // The numbers of its first line in each text.
	Removed, Added  uint32
	Title, OldTitle string // OldTitle is the name a file had, if that was another one.
}

type DiffInfo struct{ Lines, Sections, Files, Removed, Added uint32 }

type DiffOptions struct {
	Context  uint32 // How many unchanged lines stay with a change. Zero is 3.
	Whole    bool   // The unchanged lines get no sections of their own.
	MaxBytes uint
}

type diffState struct {
	mu     sync.Mutex
	native *C.ArgandDiff
}

// Diff is what became of a text: the lines of it and of the text after it, which of them are new, which are gone, and what
// in a line is another word now.
type Diff struct{ state *diffState }

func (options DiffOptions) native() C.ArgandDiffOptions {
	return C.ArgandDiffOptions{context: C.uint32_t(options.Context), whole: C.bool(options.Whole), max_bytes: C.size_t(options.MaxBytes)}
}

func newDiff(options DiffOptions, create func(*C.ArgandDiffOptions, **C.ArgandDiff) C.ArgandResult) (*Diff, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state, native := &diffState{}, options.native()
	if err := check(create(&native, &state.native)); err != nil {
		return nil, err
	}
	return &Diff{state}, nil
}

// NewDiff compares two texts line by line. Close it when it is no longer needed.
func NewDiff(before, after string, options DiffOptions) (*Diff, error) {
	return newDiff(options, func(options *C.ArgandDiffOptions, out **C.ArgandDiff) C.ArgandResult {
		return C.argand_diff_create(nil, nativeBytes(before), nativeBytes(after), options, out)
	})
}

// NewPatchDiff reads a patch as diff -u and git write them, with one file or many. Of the options only MaxBytes counts.
func NewPatchDiff(patch string, options DiffOptions) (*Diff, error) {
	return newDiff(options, func(options *C.ArgandDiffOptions, out **C.ArgandDiff) C.ArgandResult {
		return C.argand_diff_create_patch(nil, nativeBytes(patch), options, out)
	})
}

func (diff *Diff) lend(call func(*C.ArgandDiff) error) error {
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

func (diff *Diff) Close() {
	if diff == nil || diff.state == nil {
		return
	}
	diff.state.mu.Lock()
	defer diff.state.mu.Unlock()
	C.argand_diff_destroy(diff.state.native)
	diff.state.native = nil
}

func diffInfo(out C.ArgandDiffInfo) DiffInfo {
	return DiffInfo{uint32(out.lines), uint32(out.sections), uint32(out.files), uint32(out.removed), uint32(out.added)}
}

func (diff *Diff) Info() (DiffInfo, error) {
	var out C.ArgandDiffInfo
	err := diff.lend(func(native *C.ArgandDiff) error { return check(C.argand_diff_info(native, &out)) })
	return diffInfo(out), err
}

func readDiffLine(native *C.ArgandDiff, index uint32) (DiffLine, error) {
	var out C.ArgandDiffLine
	if err := check(C.argand_diff_line(native, C.uint32_t(index), &out)); err != nil {
		return DiffLine{}, err
	}
	text, err := copyBytes(out.text)
	if err != nil {
		return DiffLine{}, err
	}
	line := DiffLine{Kind: DiffKind(out.kind), Before: uint32(out.before), After: uint32(out.after), Text: text,
		Unended: bool(out.unended), Other: uint32(out.other), Marks: make([]ByteSpan, out.marks)}
	for mark := range line.Marks {
		var span C.ArgandByteSpan
		if err := check(C.argand_diff_mark(native, C.uint32_t(index), C.uint32_t(mark), &span)); err != nil {
			return DiffLine{}, err
		}
		line.Marks[mark] = ByteSpan{uint(span.begin), uint(span.end)}
	}
	return line, nil
}

func readDiffSection(native *C.ArgandDiff, index uint32) (DiffSection, error) {
	var out C.ArgandDiffSection
	if err := check(C.argand_diff_section(native, C.uint32_t(index), &out)); err != nil {
		return DiffSection{}, err
	}
	title, err := copyBytes(out.title)
	if err != nil {
		return DiffSection{}, err
	}
	old, err := copyBytes(out.old_title)
	return DiffSection{Kind: DiffSectionKind(out.kind), First: uint32(out.first), Count: uint32(out.count), Before: uint32(out.before),
		After: uint32(out.after), Removed: uint32(out.removed), Added: uint32(out.added), Title: title, OldTitle: old}, err
}

// Line is one line, with the parts of it that are not in the other one in Marks.
func (diff *Diff) Line(index uint32) (line DiffLine, err error) {
	err = diff.lend(func(native *C.ArgandDiff) (err error) {
		line, err = readDiffLine(native, index)
		return err
	})
	return line, err
}

func (diff *Diff) Section(index uint32) (section DiffSection, err error) {
	err = diff.lend(func(native *C.ArgandDiff) (err error) {
		section, err = readDiffSection(native, index)
		return err
	})
	return section, err
}

// Apply makes the text after out of the text before. File is one of a patch, zero for the first or only one. It is refused
// if the lines it takes out or leaves are not where it says.
func (diff *Diff) Apply(file uint32, before string) (after string, err error) {
	err = diff.lend(func(native *C.ArgandDiff) error {
		var count C.size_t
		status := C.argand_diff_apply(native, C.uint32_t(file), nativeBytes(before), nil, 0, &count)
		if status != C.ARGAND_RESULT_INSUFFICIENT_BUFFER {
			return check(status)
		}
		out := make([]byte, count)
		if err := check(C.argand_diff_apply(native, C.uint32_t(file), nativeBytes(before), (*C.char)(unsafe.Pointer(unsafe.SliceData(out))), count, &count)); err != nil {
			return err
		}
		after = string(out)
		return nil
	})
	return after, err
}

type DiffLayout uint32

const (
	DiffOneColumn  DiffLayout = C.ARGAND_DIFF_ONE_COLUMN
	DiffSideBySide DiffLayout = C.ARGAND_DIFF_SIDE_BY_SIDE
	DiffByWidth    DiffLayout = C.ARGAND_DIFF_BY_WIDTH // Side by side from 100 columns on.
)

// DiffStyle are the colors of a view. Change some of DefaultDiffStyle.
type DiffStyle struct {
	Normal                     Style
	Removed, Added             Style // Whole lines.
	RemovedMark, AddedMark     Style // What changed within them.
	Numbers, Heading, Selected Style
	Width                      WidthPolicy
}

func DefaultDiffStyle() DiffStyle {
	native := C.argand_diff_style_default()
	return DiffStyle{Normal: styleFromNative(native.normal), Removed: styleFromNative(native.removed), Added: styleFromNative(native.added),
		RemovedMark: styleFromNative(native.removed_mark), AddedMark: styleFromNative(native.added_mark),
		Numbers: styleFromNative(native.numbers), Heading: styleFromNative(native.heading), Selected: styleFromNative(native.selected),
		Width: WidthPolicy{WidthChoice(native.width.ambiguous), WidthChoice(native.width.emoji)}}
}

// DiffState is what is selected and what is in view. A Line given with the Section DiffNone finds its own.
type DiffState struct {
	Section, Line         uint32
	FirstRow, FirstColumn uint32
}

// DiffViewOptions are two texts, or a patch in place of both.
type DiffViewOptions struct {
	Before, After string
	// BeforeSource and AfterSource give either text as rows, a line each. When rows change it compares again.
	BeforeSource, AfterSource *RowSource
	Patch                     string
	Compare                   DiffOptions
	Layout                    DiffLayout
	Headings                  bool // A row above every changed part of two texts too. A patch always has them.
	Bare                      bool // No line numbers. The signs stay.
	ASCII                     bool
	TabStop, PreferredRows    uint32
	Unchanged                 string // What stands after the count of lines that are folded away.
	Unended                   string // After a changed last line without a line end.
	Style                     *DiffStyle
	State                     *DiffState // Nil: the beginning and nothing selected, or as the mounted view stands.
}

type DiffShown struct {
	State             DiffState
	Info              DiffInfo
	Rows, VisibleRows uint32 // As they are folded now, and on the last published frame.
	Columns           uint32 // Of the longest line, or a few more.
	SideBySide        bool
}

func (state DiffState) native() C.ArgandDiffState {
	return C.ArgandDiffState{section: C.uint32_t(state.Section), line: C.uint32_t(state.Line),
		first_row: C.uint32_t(state.FirstRow), first_column: C.uint32_t(state.FirstColumn)}
}

// lendRows holds two sources open for a call, also when they are one, and always in the same order.
func lendRows(first, second *RowSource, call func(first, second *C.ArgandRowSource) C.ArgandResult) C.ArgandResult {
	switch {
	case first == nil && second == nil:
		return call(nil, nil)
	case second == nil:
		return first.lend(func(first *C.ArgandRowSource) C.ArgandResult { return call(first, nil) })
	case first == nil:
		return second.lend(func(second *C.ArgandRowSource) C.ArgandResult { return call(nil, second) })
	case first.state == second.state:
		return first.lend(func(both *C.ArgandRowSource) C.ArgandResult { return call(both, both) })
	case uintptr(unsafe.Pointer(first.state)) > uintptr(unsafe.Pointer(second.state)):
		return lendRows(second, first, func(second, first *C.ArgandRowSource) C.ArgandResult { return call(first, second) })
	}
	return first.lend(func(first *C.ArgandRowSource) C.ArgandResult {
		return second.lend(func(second *C.ArgandRowSource) C.ArgandResult { return call(first, second) })
	})
}

func (options DiffViewOptions) lend(call func(*C.ArgandDiffViewOptions) C.ArgandResult) C.ArgandResult {
	var pins runtime.Pinner
	defer pins.Unpin()
	native := C.ArgandDiffViewOptions{before: tableText(options.Before, &pins), after: tableText(options.After, &pins),
		patch: tableText(options.Patch, &pins), compare: options.Compare.native(), layout: C.ArgandDiffLayout(options.Layout),
		headings: C.bool(options.Headings), bare: C.bool(options.Bare), ascii: C.bool(options.ASCII), tab_stop: C.uint32_t(options.TabStop),
		preferred_rows: C.uint32_t(options.PreferredRows), unchanged: tableText(options.Unchanged, &pins), unended: tableText(options.Unended, &pins)}
	if options.State != nil {
		state := options.State.native()
		pins.Pin(&state)
		native.state = &state
	}
	if given := options.Style; given != nil {
		style := C.ArgandDiffStyle{normal: given.Normal.native(), removed: given.Removed.native(), added: given.Added.native(),
			removed_mark: given.RemovedMark.native(), added_mark: given.AddedMark.native(), numbers: given.Numbers.native(),
			heading: given.Heading.native(), selected: given.Selected.native(), width: given.Width.native()}
		pins.Pin(&style)
		native.style = &style
	}
	return lendRows(options.BeforeSource, options.AfterSource, func(before, after *C.ArgandRowSource) C.ArgandResult {
		native.before_source, native.after_source = before, after
		return call(&native)
	})
}

// MountDiff mounts a view of two texts or of a patch: in one column or side by side, with numbers, with what changed within
// a line, and with the parts that did not change folded away.
func (tree *Tree) MountDiff(parent Node, mount MountOptions, options DiffViewOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandDiffViewOptions) C.ArgandResult {
			return C.argand_diff_view_mount(tree, parent, mount.native(), native, out)
		})
	})
}

// ConfigureDiff replaces everything. With no State the place and the selection stay as far as they are still there.
func (tree *Tree) ConfigureDiff(node Node, options DiffViewOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return options.lend(func(native *C.ArgandDiffViewOptions) C.ArgandResult {
			return C.argand_diff_view_configure(tree, id, native)
		})
	})
}

// SetDiff writes state without an event. What is newly selected is brought into view, and unfolded if it has to be.
func (tree *Tree) SetDiff(node Node, state DiffState) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_diff_view_set(tree, id, state.native())
	})
}

// FoldDiff folds or unfolds a section without an event. DiffNone does so with all that have a heading.
func (tree *Tree) FoldDiff(node Node, section uint32, folded bool) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_diff_view_fold(tree, id, C.uint32_t(section), C.bool(folded))
	})
}

func (tree *Tree) DiffFolded(node Node, section uint32) (bool, error) {
	var out C.bool
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_diff_view_folded(tree, id, C.uint32_t(section), &out)
	})
	return bool(out), err
}

// Diff reads what is shown of the difference.
func (tree *Tree) Diff(node Node) (DiffShown, error) {
	var out C.ArgandDiffShown
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_diff_view_shown(tree, id, &out)
	})
	return DiffShown{Info: diffInfo(out.info), Rows: uint32(out.rows), VisibleRows: uint32(out.visible_rows), Columns: uint32(out.columns),
		SideBySide: bool(out.side_by_side), State: DiffState{uint32(out.state.section), uint32(out.state.line),
			uint32(out.state.first_row), uint32(out.state.first_column)}}, err
}

func (tree *Tree) readDiff(node Node, read func(*C.ArgandDiff) error) error {
	var failure error
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var diff *C.ArgandDiff
		status := C.argand_diff_view_diff(tree, id, &diff)
		if status == C.ARGAND_RESULT_OK {
			failure = read(diff)
		}
		return status
	})
	if err != nil {
		return err
	}
	return failure
}

// DiffLine is a line of the difference that is shown.
func (tree *Tree) DiffLine(node Node, index uint32) (line DiffLine, err error) {
	err = tree.readDiff(node, func(diff *C.ArgandDiff) (err error) {
		line, err = readDiffLine(diff, index)
		return err
	})
	return line, err
}

// DiffSection is a section of the difference that is shown.
func (tree *Tree) DiffSection(node Node, index uint32) (section DiffSection, err error) {
	err = tree.readDiff(node, func(diff *C.ArgandDiff) (err error) {
		section, err = readDiffSection(diff, index)
		return err
	})
	return section, err
}

const DiffIntentKind uint32 = C.ARGAND_INTENT_DIFF

type DiffEventKind uint32

const (
	DiffSelected  DiffEventKind = C.ARGAND_DIFF_SELECTED
	DiffActivated DiffEventKind = C.ARGAND_DIFF_ACTIVATED // A click on a line, Enter or Space.
	DiffFolded    DiffEventKind = C.ARGAND_DIFF_FOLDED
	DiffUnfolded  DiffEventKind = C.ARGAND_DIFF_UNFOLDED
	DiffScrolled  DiffEventKind = C.ARGAND_DIFF_SCROLLED // Row and Column are the first ones now.
)

type DiffEvent struct {
	Kind          DiffEventKind
	Section, Line uint32 // DiffNone for a heading, and where they say nothing.
	Row, Column   uint32
}

// DecodeDiffIntent checks the kind and payload of a queued intent of a view of a difference.
func DecodeDiffIntent(intent EventIntent) (DiffEvent, error) {
	var out C.ArgandDiffEvent
	err := intent.lend(func(native C.ArgandEventIntentView) C.ArgandResult { return C.argand_diff_event_decode(native, &out) })
	if err != nil {
		return DiffEvent{}, err
	}
	return DiffEvent{Kind: DiffEventKind(out.kind), Section: uint32(out.section), Line: uint32(out.line),
		Row: uint32(out.row), Column: uint32(out.column)}, nil
}
