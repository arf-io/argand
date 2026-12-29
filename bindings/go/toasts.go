package argand

/*
#include <argand/toasts.h>
*/
import "C"

// ToastsCorner is where the cards stack; zero is the bottom end.
type ToastsCorner uint32

const (
	ToastsBottomEnd    ToastsCorner = C.ARGAND_TOASTS_BOTTOM_END
	ToastsBottomStart  ToastsCorner = C.ARGAND_TOASTS_BOTTOM_START
	ToastsBottomCenter ToastsCorner = C.ARGAND_TOASTS_BOTTOM_CENTER
	ToastsTopEnd       ToastsCorner = C.ARGAND_TOASTS_TOP_END
	ToastsTopStart     ToastsCorner = C.ARGAND_TOASTS_TOP_START
	ToastsTopCenter    ToastsCorner = C.ARGAND_TOASTS_TOP_CENTER
)

// ToastsOptions are the corner, the most cards shown at once (zero is three), the rows between two cards and the
// cells between the cards and the node's edges.
type ToastsOptions struct {
	Corner             ToastsCorner
	Shown, Gap, Margin uint32
}

// ToastsState counts the cards in the stack and those waiting for room.
type ToastsState struct {
	Shown, Waiting uint
}

func (options ToastsOptions) native() C.ArgandToastsOptions {
	return C.ArgandToastsOptions{corner: C.ArgandToastsCorner(options.Corner), shown: C.uint32_t(options.Shown),
		gap: C.uint32_t(options.Gap), margin: C.uint32_t(options.Margin)}
}

// MountToasts mounts notification cards stacked in a corner over the content that is the node's other children.
func (tree *Tree) MountToasts(parent Node, mount MountOptions, options ToastsOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		native := options.native()
		return C.argand_toasts_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureToasts replaces the corner, the number shown, the gap and the margin.
func (tree *Tree) ConfigureToasts(node Node, options ToastsOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		native := options.native()
		return C.argand_toasts_configure(tree, id, &native)
	})
}

// PostToast mounts a card as the newest; a nonzero lasts (microseconds) sets it to expire that long after the tree's
// latest time. The cards that have expired or been dismissed are removed.
func (tree *Tree) PostToast(node Node, card NotificationOptions, lasts uint64) (Node, error) {
	var arena RawArena
	defer arena.close()
	native, err := card.native(&arena)
	if err != nil {
		return Node{}, err
	}
	return tree.mountNative(node, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_toasts_post(tree, parent, &native, C.ArgandTimeUs(lasts), out)
	})
}

func (tree *Tree) Toasts(node Node) (ToastsState, error) {
	var out C.ArgandToastsState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_toasts_get(tree, id, &out)
	})
	return ToastsState{Shown: uint(out.shown), Waiting: uint(out.waiting)}, err
}
