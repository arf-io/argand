package argand

/*
#include <argand/focus.h>
#include <argand/scene.h>
#include <stdint.h>
#include <stdlib.h>

extern bool argandGoFocusReveal(uintptr_t handle, ArgandFocusReveal *reveal, int32_t *section);

static bool go_focus_reveal(void *user, const ArgandFocusReveal *reveal, int32_t *section)
{
    ArgandFocusReveal copy = *reveal;
    return argandGoFocusReveal((uintptr_t)user, &copy, section);
}

static ArgandResult go_set_focus_reveal(ArgandTree *tree, ArgandNodeId node, uintptr_t handle)
{
    return argand_tree_set_focus_reveal(tree, node, handle ? go_focus_reveal : NULL, (void *)handle);
}
*/
import "C"

import (
	"math"
	"runtime"
	"unsafe"
)

// StopKind says what a FocusStop is.
type StopKind uint32

const (
	StopClick  StopKind = C.ARGAND_STOP_CLICK  // A click there does something.
	StopCover  StopKind = C.ARGAND_STOP_COVER  // No stop: it lies over what was said before it, and takes clicks from it.
	StopAlone  StopKind = C.ARGAND_STOP_ALONE  // No stop: from here on a dialog is drawn. What was said before is out of reach.
	StopChosen StopKind = C.ARGAND_STOP_CHOSEN // No stop: the one the program's own keys have chosen, from which Tab goes on.
	StopKey    StopKind = C.ARGAND_STOP_KEY    // A click there presses a key: a hint that can be pressed. KeyHint.Stop makes one.
)

// FocusStop is a thing to click that a component draws. Tab goes from one to the next, by section, then by row, then by
// column; Enter and Space do what a click there does.
type FocusStop struct {
	Bounds   Rect  // In the node's own cells.
	ID, Data int32 // What it is, for the program. Two of the same in one section are one stop, in two parts.
	Section  int32 // Lower ones come first, whatever their rows.
	Kind     StopKind
}

func (stop FocusStop) native() C.ArgandFocusStop {
	return C.ArgandFocusStop{bounds: stop.Bounds.native(), id: C.int32_t(stop.ID), data: C.int32_t(stop.Data),
		section: C.int32_t(stop.Section), kind: C.ArgandStopKind(stop.Kind)}
}

// Stop says that there is something to click, while the node paints. It holds until the node is painted again.
func (context *Paint) Stop(stop FocusStop) error {
	if err := context.check(); err != nil {
		return err
	}
	native := stop.native()
	return check(C.argand_paint_stop(context.native, &native))
}

// TabUse is what a node does with Tab.
type TabUse uint32

const (
	// TabAutomatic asks the component first, as with every key, unless it has stops and nothing is being typed into it.
	TabAutomatic TabUse = C.ARGAND_TAB_AUTOMATIC
	TabKept      TabUse = C.ARGAND_TAB_KEPT   // The component is asked first always: an editor in which Tab writes.
	TabTaken     TabUse = C.ARGAND_TAB_TAKEN  // The component never gets Tab: an editor that Tab leaves.
	TabInner     TabUse = C.ARGAND_TAB_INNER  // The component shows a tree of its own, and is asked when Tab comes to it.
	TabPassed    TabUse = C.ARGAND_TAB_PASSED // Tab passes it by. A click still gives it the focus.
)

// SetTab says what a node does with Tab.
func (tree *Tree) SetTab(node Node, use TabUse) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tree_set_tab(native, id, C.ArgandTabUse(use))
	})
}

// Tab returns what a node does with Tab.
func (tree *Tree) Tab(node Node) (TabUse, error) {
	var use TabUse
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		use = TabUse(C.argand_tree_tab(native, id))
		return C.ARGAND_RESULT_OK
	})
	return use, err
}

// Where Tab comes from when it comes from before the node, or from after it.
const (
	RevealBefore int32 = math.MinInt32
	RevealAfter  int32 = math.MaxInt32
)

// FocusReveal says that Tab is about to go out of a section of a node, or into the node.
type FocusReveal struct {
	From    int32 // The section it leaves, or RevealBefore or RevealAfter.
	Reverse bool  // Shift+Tab.
	Asking  bool  // Only a question whether Tab would leave: change nothing.
}

// FocusRevealer begins to bring the section next to From into view and returns it, when there is one that is not shown;
// the focus waits until it has a stop. false: the tree goes on with what is shown.
type FocusRevealer func(reveal FocusReveal) (section int32, ok bool)

// SetFocusReveal lets Tab reach what a node does not show yet. nil takes it away.
func (tree *Tree) SetFocusReveal(node Node, reveal FocusRevealer) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var held *lease
		var handle C.uintptr_t
		if reveal != nil {
			held = &lease{}
			handle = C.uintptr_t(held.handle(&callbackTarget{owner: tree.state, tree: tree.state, phase: "focus reveal", call: reveal}))
		}
		status := C.go_set_focus_reveal(native, id, handle)
		if status == C.ARGAND_RESULT_OK {
			tree.state.keep(id, leaseFocusReveal, held)
		} else {
			held.release()
		}
		return status
	})
}

//export argandGoFocusReveal
func argandGoFocusReveal(handle C.uintptr_t, reveal *C.ArgandFocusReveal, section *C.int32_t) C.bool {
	target := callbackFrom(handle)
	found := false
	target.run(func() error {
		var next int32
		next, found = target.call.(FocusRevealer)(FocusReveal{From: int32(reveal.from), Reverse: bool(reveal.reverse), Asking: bool(reveal.asking)})
		if found {
			*section = C.int32_t(next)
		}
		return nil
	})
	return C.bool(found)
}

// FocusMark is how the stop that has the focus is marked.
type FocusMark uint32

const (
	FocusMarkAutomatic FocusMark = C.ARGAND_FOCUS_MARK_AUTOMATIC // Calm: one or two rows are filled, more get a thin line round them.
	FocusMarkFill      FocusMark = C.ARGAND_FOCUS_MARK_FILL
	FocusMarkEdge      FocusMark = C.ARGAND_FOCUS_MARK_EDGE // Strong: a filled edge, one cell wide.
	FocusMarkNone      FocusMark = C.ARGAND_FOCUS_MARK_NONE // The program draws its own, from Tree.FocusStop.
)

// ParseFocusMark reads "calm" or "automatic", "fill", "strong" or "edge", and "none".
func ParseFocusMark(name string) (FocusMark, error) {
	text := C.CString(name)
	defer C.free(unsafe.Pointer(text))
	var mark C.ArgandFocusMark
	err := check(C.argand_focus_mark_parse(text, &mark))
	return FocusMark(mark), err
}

// FocusOptions is how a tree shows the focus, and where Tab ends. Zero is stock.
type FocusOptions struct {
	Mark   FocusMark
	Color  Color // Alpha zero: amber, or blue on light, or another that stands out.
	Leaves bool  // After the last stop, and before the first, Tab is not used, for what is around the tree to take.
	Accent Color // A color the program would like, such as its palette's: taken where it stands out. Unused with a Color.
	ASCII  bool  // The thin line is drawn with + - and |.
}

// SetFocusOptions changes the mark, and whether Tab goes out of the tree at its ends.
func (tree *Tree) SetFocusOptions(options FocusOptions) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	native := C.ArgandFocusOptions{mark: C.ArgandFocusMark(options.Mark), color: options.Color.native(), leaves: C.bool(options.Leaves),
		accent: options.Accent.native(), ascii: C.bool(options.ASCII)}
	return state.finish(C.argand_tree_set_focus_options(state.native, &native))
}

// FocusOptions returns what SetFocusOptions was given.
func (tree *Tree) FocusOptions() (FocusOptions, error) {
	state, err := tree.acquire()
	if err != nil {
		return FocusOptions{}, err
	}
	defer state.release()
	native := C.argand_tree_focus_options(state.native)
	return FocusOptions{Mark: FocusMark(native.mark), Color: colorFromNative(native.color), Leaves: bool(native.leaves),
		Accent: colorFromNative(native.accent), ASCII: bool(native.ascii)}, nil
}

// FocusStop returns the stop that has the focus and its node. false when none has, or the pointer was used since.
func (tree *Tree) FocusStop() (Node, FocusStop, bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, FocusStop{}, false, err
	}
	defer state.release()
	var id C.ArgandNodeId
	var stop C.ArgandFocusStop
	if !bool(C.argand_tree_focus_stop(state.native, &id, &stop)) {
		return Node{}, FocusStop{}, false, nil
	}
	return state.node(id), FocusStop{Bounds: rectFromNative(stop.bounds), ID: int32(stop.id), Data: int32(stop.data),
		Section: int32(stop.section), Kind: StopKind(stop.kind)}, true, nil
}

// StopAt returns what a press at this cell of the tree is on: the node and its stop there. A node that says no stops takes
// every press on it, and the stop is then empty. false where nothing can be pressed. For a pointer that changes its shape.
func (tree *Tree) StopAt(at Point) (Node, FocusStop, bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, FocusStop{}, false, err
	}
	defer state.release()
	var id C.ArgandNodeId
	var stop C.ArgandFocusStop
	if !bool(C.argand_tree_stop_at(state.native, at.native(), &id, &stop)) {
		return Node{}, FocusStop{}, false, nil
	}
	return state.node(id), FocusStop{Bounds: rectFromNative(stop.bounds), ID: int32(stop.id), Data: int32(stop.data),
		Section: int32(stop.section), Kind: StopKind(stop.kind)}, true, nil
}

// KeyHint is a key that a line of hints names, "n next": bytes Begin to End of the line say so with what the key does.
// More keys after it belong to it too: 8 for "1-9", and each press of the hint is the next one.
type KeyHint struct {
	Begin, End      uint
	Code, Modifiers uint32
	More            uint32
}

// KeyHints reads a line such as "n next   ctrl+s save   1-9 palette". Between two hints are two spaces, " · " or " | ";
// what does not begin with a key names none.
func KeyHints(text string) ([]KeyHint, error) {
	var count C.size_t
	err := check(C.argand_key_hints(nativeBytes(text), nil, 0, &count))
	if err != nil || count == 0 {
		runtime.KeepAlive(text)
		return nil, err
	}
	found := make([]C.ArgandKeyHint, count)
	err = check(C.argand_key_hints(nativeBytes(text), &found[0], count, &count))
	runtime.KeepAlive(text)
	out := make([]KeyHint, len(found))
	for index, hint := range found {
		out[index] = KeyHint{uint(hint.begin), uint(hint.end), uint32(hint.key), uint32(hint.modifiers), uint32(hint.more)}
	}
	return out, err
}

// Stop is the hint drawn at these cells, for Paint.Stop. Give it the section it belongs to.
func (hint KeyHint) Stop(bounds Rect) FocusStop {
	native := C.ArgandKeyHint{begin: C.size_t(hint.Begin), end: C.size_t(hint.End), key: C.uint32_t(hint.Code),
		modifiers: C.uint32_t(hint.Modifiers), more: C.uint32_t(hint.More)}
	stop := C.argand_key_hint_stop(&native, bounds.native())
	return FocusStop{Bounds: bounds, ID: int32(stop.id), Data: int32(stop.data), Kind: StopKind(stop.kind)}
}

func pressedKey(tree *C.ArgandTree) (Input, bool) {
	var key C.ArgandKeyInput
	var text C.ArgandByteView
	if !bool(C.argand_tree_take_pressed_key(tree, &key, &text)) {
		return Input{}, false
	}
	return pressedInput(key, text), true
}

func pressedInput(key C.ArgandKeyInput, text C.ArgandByteView) Input {
	typed, _ := copyBytes(text)
	return Input{Kind: KeyEvent, Text: typed,
		Key: KeyInput{Code: uint32(key.key), Modifiers: uint32(key.modifiers), State: KeyState(key.state)}}
}

// TakePressedKey returns the key that a press of a hint has made since the last call, to be given to Dispatch. A loop of
// your own asks after each Dispatch, until it says false; the library's hosts do it by themselves.
func (tree *Tree) TakePressedKey() (Input, bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return Input{}, false, err
	}
	defer state.release()
	key, ok := pressedKey(state.native)
	return key, ok, nil
}

// TakePressedKey is Tree.TakePressedKey for a scene.
func (scene *Scene) TakePressedKey() (Input, bool, error) {
	var key Input
	var ok bool
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		key, ok = pressedKey(C.argand_scene_tree(native))
		return C.ARGAND_RESULT_OK
	})
	return key, ok, err
}

// PressKey presses a key in the tree this component is in, as when a hint was pressed in a tree of its own. It counts
// only when the callback succeeds.
func (event *Event) PressKey(key KeyInput) error {
	if err := event.stageReady(); err != nil {
		return err
	}
	native := C.ArgandKeyInput{key: C.uint32_t(key.Code), modifiers: C.uint32_t(key.Modifiers), state: C.ArgandKeyState(key.State)}
	return event.rememberFailure(check(C.argand_event_press_key(event.native, &native)))
}

// FingerPixels is what a finger needs.
const FingerPixels = C.ARGAND_FINGER_PIXELS

// FingerCells is what a finger of so many pixels takes where a cell has these, for SetFingerSize.
func FingerCells(pixels, cellWidth, cellHeight float64) Size {
	return sizeFromNative(C.argand_finger_cells(C.double(pixels), C.double(cellWidth), C.double(cellHeight)))
}

// SetFingerSize makes each hint of a key at least this large to press, however small it is drawn. A host sets it before
// the events of a finger, and to zero before those of a mouse.
func (tree *Tree) SetFingerSize(cells Size) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_set_finger_size(state.native, cells.native()))
}

// SetFingerSize is Tree.SetFingerSize for a scene.
func (scene *Scene) SetFingerSize(cells Size) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		return C.argand_tree_set_finger_size(C.argand_scene_tree(native), cells.native())
	})
}

// FingerSize returns what SetFingerSize was given.
func (tree *Tree) FingerSize() (Size, error) {
	state, err := tree.acquire()
	if err != nil {
		return Size{}, err
	}
	defer state.release()
	return sizeFromNative(C.argand_tree_finger_size(state.native)), nil
}

// FocusByKey reports whether the focus was moved by a key, and not by the pointer since.
func (tree *Tree) FocusByKey() (bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return false, err
	}
	defer state.release()
	return bool(C.argand_tree_focus_by_key(state.native)), nil
}

// TabLeaves reports whether Tab, or Shift+Tab, would now go out of the tree (FocusOptions.Leaves).
func (tree *Tree) TabLeaves(reverse bool) (bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return false, err
	}
	defer state.release()
	leaves := bool(C.argand_tree_tab_leaves(state.native, C.bool(reverse)))
	return leaves, state.finish(C.ARGAND_RESULT_OK)
}

// FocusOutside says that the focus is elsewhere: the next Tab comes to the first stop, Shift+Tab to the last.
func (tree *Tree) FocusOutside() error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_focus_outside(state.native))
}
