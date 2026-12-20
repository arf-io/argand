package argand

/*
#include <argand/split.h>
*/
import "C"

import "runtime"

const SplitIntentKind uint32 = C.ARGAND_INTENT_SPLIT

// SplitNone is no edge: what SplitState.Held holds when no pointer holds one.
const SplitNone uint = ^uint(0)

// SplitOptions are a split's shares, least sizes and look: its children are its parts, side by side, or one above
// another when Stacked, each given its share of the room and never less than its least size in cells. A part past
// Shares has share 1, and one past Least least size 1; a second press on an edge within DoublePressUs (zero: 400 ms)
// puts it back. A nil style draws the stock palette.
type SplitOptions struct {
	Shares         []float64
	Least          []uint32
	DoublePressUs  uint64
	Stacked, ASCII bool
	Style          *ControlStyle
}

// SplitState is what a split holds: its parts, the edge the keys move and the edge a pointer holds (SplitNone: none).
type SplitState struct {
	Parts, Edge, Held uint
}

// SplitMove is an edge a person moved: which, the cell it stands on counted from the split's start, and whether the
// move is finished (a release, a cancel, a key or a double press), so one drag can be one undo step.
type SplitMove struct {
	Edge uint
	At   uint32
	Done bool
}

func (options SplitOptions) native(pins *runtime.Pinner) C.ArgandSplitOptions {
	count := max(len(options.Shares), len(options.Least))
	native := C.ArgandSplitOptions{count: C.size_t(count), double_press_us: C.ArgandTimeUs(options.DoublePressUs),
		stacked: C.bool(options.Stacked), ascii: C.bool(options.ASCII)}
	if count > 0 {
		shares, least := make([]C.double, count), make([]C.uint32_t, count)
		for i := range shares {
			shares[i], least[i] = 1, 1
		}
		for i, share := range options.Shares {
			shares[i] = C.double(share)
		}
		for i, size := range options.Least {
			least[i] = C.uint32_t(size)
		}
		pins.Pin(&shares[0])
		pins.Pin(&least[0])
		native.shares, native.least = &shares[0], &least[0]
	}
	if style := options.Style.native(); style != nil {
		pins.Pin(style)
		native.style = style
	}
	return native
}

// MountSplit mounts a split; its children, mounted under it, are its parts.
func (tree *Tree) MountSplit(parent Node, mount MountOptions, options SplitOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_split_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureSplit replaces everything, the shares included; a drag ends without an intent.
func (tree *Tree) ConfigureSplit(node Node, options SplitOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_split_configure(tree, id, &native)
	})
}

// SetSplit sets the shares from the program, as a saved arrangement: no intent is emitted, and a double press still
// puts an edge back where the configured shares place it.
func (tree *Tree) SetSplit(node Node, shares []float64) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		if len(shares) == 0 {
			return C.argand_split_set(tree, id, nil, 0)
		}
		native := make([]C.double, len(shares))
		for i, share := range shares {
			native[i] = C.double(share)
		}
		return C.argand_split_set(tree, id, &native[0], C.size_t(len(native)))
	})
}

func (tree *Tree) Split(node Node) (SplitState, error) {
	var out C.ArgandSplitState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_split_get(tree, id, &out)
	})
	return SplitState{Parts: uint(out.parts), Edge: uint(out.edge), Held: uint(out.dragged)}, err
}

// SplitSizes reads each part's size in cells along the split at the last publication.
func (tree *Tree) SplitSizes(node Node) ([]uint32, error) {
	var count C.size_t
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_split_sizes(tree, id, nil, 0, &count)
	})
	if err != nil || count == 0 {
		return []uint32{}, err
	}
	native := make([]C.uint32_t, count)
	err = tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_split_sizes(tree, id, &native[0], C.size_t(len(native)), &count)
	})
	sizes := make([]uint32, len(native))
	for i, size := range native {
		sizes[i] = uint32(size)
	}
	return sizes, err
}

// DecodeSplitIntent reads the edge a person moved from a queued split intent.
func DecodeSplitIntent(intent Intent) (SplitMove, error) {
	if err := ensureABI(); err != nil {
		return SplitMove{}, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.ArgandSplitMove
	err := check(C.argand_split_move_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return SplitMove{Edge: uint(out.edge), At: uint32(out.at), Done: bool(out.done)}, err
}
