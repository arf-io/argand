package argand

/*
#include "bridge.h"
#include <argand/layout.h>
#include <argand/widgets.h>

static ArgandResult go_label_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                              ArgandLabelOptions label, ArgandNodeId *out)
{
    return argand_label_mount(tree, parent, options, &label, out);
}

static ArgandResult go_label_set(ArgandTree *tree, ArgandNodeId node, ArgandLabelOptions label)
{
    return argand_label_set(tree, node, &label);
}
*/
import "C"

import (
	"runtime"
	"runtime/cgo"
	"sync/atomic"
)

// Tree owns a native component tree. Close it when done. A concurrent or
// reentrant operation returns WrongPhase. Copies share one native owner.
type Tree struct{ state *treeState }

type treeState struct {
	locked          atomic.Bool
	native          *C.ArgandTree
	revision        uint64
	failures        []CallbackFailure
	editorViews     map[C.ArgandNodeId]editorViewLease
	editorResources map[editorViewResource]int
	receivers       map[ScheduleID]scheduledReceiver
	leases          map[leaseKey]*lease
	postProcess     *lease
	colorMap        *colorMapState
	borrowed        bool // A scene owns the native tree.
	scratch         RawArena
}

type Node struct {
	owner *treeState
	id    C.ArgandNodeId
}

func (node Node) IsZero() bool { return node.owner == nil }

type MountOptions struct {
	Enabled, Focusable, HitTestable bool
}

func (options MountOptions) native() C.ArgandMountOptions {
	return C.ArgandMountOptions{enabled: C.bool(options.Enabled), focusable: C.bool(options.Focusable),
		hit_testable: C.bool(options.HitTestable)}
}

type Geometry struct {
	Parent          Node
	Bounds, Clip    Rect
	Placed, Enabled bool
}

type Intent struct {
	Source  Node
	Kind    uint32
	Payload string
}

// NewTree creates an empty native tree.
func NewTree() (*Tree, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var native *C.ArgandTree
	if err := check(C.argand_tree_create(nil, &native)); err != nil {
		return nil, err
	}
	return &Tree{state: &treeState{native: native}}, nil
}

func (tree *Tree) acquire() (*treeState, error) {
	if tree == nil || tree.state == nil {
		return nil, StaleReference
	}
	state := tree.state
	if !state.locked.CompareAndSwap(false, true) {
		return nil, WrongPhase
	}
	if state.native == nil {
		state.release()
		return nil, StaleReference
	}
	for resource := range state.editorResources {
		if !resource.borrowTree(state) {
			state.release()
			return nil, WrongPhase
		}
	}
	return state, nil
}

func (state *treeState) release() {
	for resource := range state.editorResources {
		resource.releaseTree(state)
	}
	state.locked.Store(false)
}

func (state *treeState) finish(status C.ArgandResult) error {
	state.scratch.close()
	state.scratch = RawArena{}
	native := check(status)
	if len(state.failures) == 0 {
		return native
	}
	failure := &CallError{Native: native, Callbacks: state.failures}
	state.failures = nil
	return failure
}

func (state *treeState) node(id C.ArgandNodeId) Node {
	if id.tree == nil {
		return Node{}
	}
	return Node{owner: state, id: id}
}

func (state *treeState) reference(node Node) (C.ArgandNodeId, error) {
	if node.IsZero() || node.owner == state {
		return node.id, nil
	}
	return C.ArgandNodeId{}, InvalidArgument
}

type nativeMount func(*C.ArgandTree, C.ArgandNodeId, *C.ArgandNodeId) C.ArgandResult

func (tree *Tree) mountNative(parent Node, mount nativeMount) (Node, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, err
	}
	defer state.release()
	id, err := state.reference(parent)
	if err != nil {
		return Node{}, err
	}
	var mounted C.ArgandNodeId
	status := mount(state.native, id, &mounted)
	return state.node(mounted), state.finish(status)
}

func (tree *Tree) Mount(parent Node, options MountOptions, component Component) (Node, error) {
	return tree.mountHostedComponent(parent, component, func(tree *C.ArgandTree, parent C.ArgandNodeId, handle C.uintptr_t, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_go_mount(tree, parent, handle, options.native(), out)
	})
}

type hostedMount func(*C.ArgandTree, C.ArgandNodeId, C.uintptr_t, *C.ArgandNodeId) C.ArgandResult

func (tree *Tree) mountHostedComponent(parent Node, component Component, mount hostedMount) (Node, error) {
	if component == nil {
		return Node{}, InvalidArgument
	}
	state, err := tree.acquire()
	if err != nil {
		return Node{}, err
	}
	defer state.release()
	parentID, err := state.reference(parent)
	if err != nil {
		return Node{}, err
	}
	handle := cgo.NewHandle(&mounted{tree: state, component: component})
	var id C.ArgandNodeId
	status := mount(state.native, parentID, C.uintptr_t(handle), &id)
	if status != C.ARGAND_RESULT_OK {
		handle.Delete()
	}
	return state.node(id), state.finish(status)
}

type BoxKind uint32

const (
	BoxRow    BoxKind = C.ARGAND_BOX_LAYOUT_ROW
	BoxColumn BoxKind = C.ARGAND_BOX_LAYOUT_COLUMN
	BoxStack  BoxKind = C.ARGAND_BOX_LAYOUT_STACK
)

type Insets struct{ Left, Top, Right, Bottom uint32 }

func (insets Insets) native() C.ArgandBoxInsets {
	return C.ArgandBoxInsets{
		left: C.uint32_t(insets.Left), top: C.uint32_t(insets.Top),
		right: C.uint32_t(insets.Right), bottom: C.uint32_t(insets.Bottom),
	}
}

type Box struct {
	Kind    BoxKind
	Padding Insets
	Gap     uint32
}

func (tree *Tree) MountBox(parent Node, options MountOptions, box Box) (Node, error) {
	native := C.ArgandBoxLayout{kind: C.ArgandBoxLayoutKind(box.Kind), gap: C.uint32_t(box.Gap),
		padding: box.Padding.native()}
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_box_layout_mount(tree, parent, options.native(), &native, out)
	})
}

func labelOptions(text string, palette Style) C.ArgandLabelOptions {
	return C.ArgandLabelOptions{text: nativeBytes(text), style: C.ArgandLabelStyle{
		width: C.ArgandWidthPolicy{ambiguous: C.ARGAND_WIDTH_ONE, emoji: C.ARGAND_WIDTH_TWO},
		wrap:  C.ARGAND_WRAP_NONE, align: C.ARGAND_ALIGN_START, direction: C.ARGAND_DIRECTION_AUTO,
		tab_stop: 4, color: palette.native(),
	}}
}

func (tree *Tree) MountLabel(parent Node, options MountOptions, text string, palette Style) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		status := C.go_label_mount(tree, parent, options.native(), labelOptions(text, palette), out)
		runtime.KeepAlive(text)
		return status
	})
}

func (tree *Tree) SetLabel(node Node, text string, palette Style) error {
	return tree.callNode(node, func(tree *C.ArgandTree, node C.ArgandNodeId) C.ArgandResult {
		status := C.go_label_set(tree, node, labelOptions(text, palette))
		runtime.KeepAlive(text)
		return status
	})
}

// Label is a line of text with all it can have.
type Label struct {
	Text    string
	Style   Style
	Link    string  // The address it leads to, "" for nowhere.
	Letters Letters // How its letters look.
	// Keys makes it a line of hints, "n next   esc back": each can be pressed, by pointer, finger or Tab and Enter, and does
	// what its key does. Mount it HitTestable for the pointer and Focusable for Tab.
	Keys bool
}

func (label Label) native() C.ArgandLabelOptions {
	out := labelOptions(label.Text, label.Style)
	out.link = nativeBytes(label.Link)
	out.letters = C.uint32_t(label.Letters)
	out.keys = C.bool(label.Keys)
	return out
}

// MountLabelWith mounts a label with a link, letters, or both.
func (tree *Tree) MountLabelWith(parent Node, options MountOptions, label Label) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		status := C.go_label_mount(tree, parent, options.native(), label.native(), out)
		runtime.KeepAlive(label)
		return status
	})
}

// SetLabelWith changes all of a label: what is left out of it is gone.
func (tree *Tree) SetLabelWith(node Node, label Label) error {
	return tree.callNode(node, func(tree *C.ArgandTree, node C.ArgandNodeId) C.ArgandResult {
		status := C.go_label_set(tree, node, label.native())
		runtime.KeepAlive(label)
		return status
	})
}

// MountLink mounts a label that leads to an address, in a terminal and on a page that have links.
func (tree *Tree) MountLink(parent Node, options MountOptions, text string, palette Style, address string) (Node, error) {
	return tree.MountLabelWith(parent, options, Label{Text: text, Style: palette, Link: address})
}

// SetLink changes a label's text and where it leads; "" for nowhere, as SetLabel leaves it.
func (tree *Tree) SetLink(node Node, text string, palette Style, address string) error {
	return tree.SetLabelWith(node, Label{Text: text, Style: palette, Link: address})
}

func (tree *Tree) callNode(node Node, operation func(*C.ArgandTree, C.ArgandNodeId) C.ArgandResult) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	id, err := state.reference(node)
	if err != nil {
		return err
	}
	return state.finish(operation(state.native, id))
}

func (tree *Tree) Remove(node Node) error {
	return tree.callNode(node, func(native *C.ArgandTree, node C.ArgandNodeId) C.ArgandResult {
		result := C.argand_tree_remove(native, node)
		tree.state.pruneEditorViews()
		tree.state.pruneScheduleReceivers()
		tree.state.pruneLeases()
		return result
	})
}

func (tree *Tree) Move(node, parent Node) error {
	return tree.callNode(node, func(native *C.ArgandTree, node C.ArgandNodeId) C.ArgandResult {
		next, err := tree.state.reference(parent)
		if err != nil {
			return C.ARGAND_RESULT_INVALID_ARGUMENT
		}
		return C.argand_tree_move(native, node, next)
	})
}

func (tree *Tree) Invalidate(node Node, reason Invalidation) error {
	return tree.callNode(node, func(tree *C.ArgandTree, node C.ArgandNodeId) C.ArgandResult {
		return C.argand_tree_invalidate(tree, node, C.ArgandInvalidation(reason))
	})
}

func (tree *Tree) SetFocus(node Node) error {
	return tree.callNode(node, func(tree *C.ArgandTree, node C.ArgandNodeId) C.ArgandResult {
		return C.argand_tree_set_focus(tree, node)
	})
}

// FocusAdvance selects the next published focusable node in traversal order.
func (tree *Tree) FocusAdvance(reverse bool) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_focus_advance(state.native, C.bool(reverse)))
}

func (tree *Tree) Focus() (Node, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, err
	}
	defer state.release()
	return state.node(C.argand_tree_focus(state.native)), nil
}

func (tree *Tree) Capture(pointer uint64) (Node, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, err
	}
	defer state.release()
	return state.node(C.argand_tree_capture(state.native, C.ArgandPointerId(pointer))), nil
}

func (tree *Tree) Geometry(node Node) (Geometry, error) {
	state, err := tree.acquire()
	if err != nil {
		return Geometry{}, err
	}
	defer state.release()
	id, err := state.reference(node)
	if err != nil {
		return Geometry{}, err
	}
	var out C.ArgandNodeGeometry
	if err := check(C.argand_tree_geometry(state.native, id, &out)); err != nil {
		return Geometry{}, err
	}
	return state.geometry(out), nil
}

func (state *treeState) geometry(native C.ArgandNodeGeometry) Geometry {
	return Geometry{Parent: state.node(native.parent), Bounds: rectFromNative(native.bounds), Clip: rectFromNative(native.clip),
		Placed: bool(native.placed), Enabled: bool(native.enabled)}
}

// Hit returns the topmost enabled, hit-testable node at a published point.
// A zero node means the point hit no node.
func (tree *Tree) Hit(point Point) (Node, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, err
	}
	defer state.release()
	var out C.ArgandNodeId
	if err := check(C.argand_tree_hit(state.native, point.native(), &out)); err != nil {
		return Node{}, err
	}
	return state.node(out), nil
}

func (tree *Tree) Tick(now uint64, motion Motion) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_tick(state.native, C.ArgandTimeUs(now), C.ArgandMotionPolicy(motion)))
}

// Time is the time of the last tick. A tick to an earlier one is refused.
func (tree *Tree) Time() (uint64, error) {
	state, err := tree.acquire()
	if err != nil {
		return 0, err
	}
	defer state.release()
	return uint64(C.argand_tree_time(state.native)), nil
}

func (tree *Tree) NextUpdate() (Deadline, error) {
	state, err := tree.acquire()
	if err != nil {
		return Deadline{}, err
	}
	defer state.release()
	next := C.argand_tree_next_update(state.native)
	return Deadline{Scheduled: bool(next.scheduled), At: uint64(next.at)}, nil
}

func (tree *Tree) Publish(size Size) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	status := C.argand_tree_publish(state.native, size.native())
	if status == C.ARGAND_RESULT_OK {
		state.revision++
	}
	return state.finish(status)
}

func (tree *Tree) PeekIntent() (Intent, bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return Intent{}, false, err
	}
	defer state.release()
	var out C.ArgandIntentView
	if !bool(C.argand_tree_peek_intent(state.native, &out)) {
		return Intent{}, false, nil
	}
	payload, err := copyBytes(out.payload)
	if err != nil {
		return Intent{}, false, err
	}
	return Intent{Source: state.node(out.source), Kind: uint32(out.kind), Payload: payload}, true, nil
}

func (tree *Tree) PopIntent() error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	C.argand_tree_pop_intent(state.native)
	return nil
}

// Close destroys the tree and reports any disposal failures from this call.
// A scene's tree closes with its scene.
func (tree *Tree) Close() error {
	state, err := tree.acquire()
	if err == StaleReference {
		return nil
	}
	if err != nil {
		return err
	}
	defer state.release()
	if state.borrowed {
		return WrongPhase
	}
	C.argand_tree_destroy(state.native)
	state.native = nil
	state.pruneEditorViews()
	state.pruneScheduleReceivers()
	state.pruneLeases()
	state.postProcess.release()
	state.postProcess = nil
	state.showThrough(nil)
	return state.finish(C.ARGAND_RESULT_OK)
}
