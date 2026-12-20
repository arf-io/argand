package argand

/*
#include <argand/popover.h>
*/
import "C"

// PopoverOptions say where a popover stands: beside Anchor, a node inside its stack, or, with the zero Node, beside
// At, a stack-local rectangle or point. Size is its content's, a zero dimension taking the content's own; Side is
// the side wanted and Align lines it up with the anchor's start, middle or end. A press outside asks for it to
// close unless Stay.
type PopoverOptions struct {
	Anchor Node
	At     Rect
	Size   Size
	Side   PlaceSide
	Align  Align
	Stay   bool
}

func (options PopoverOptions) native(state *treeState) (C.ArgandPopoverOptions, error) {
	anchor, err := state.reference(options.Anchor)
	return C.ArgandPopoverOptions{anchor: anchor, at: options.At.native(), size: options.Size.native(),
		side: C.ArgandPlaceSide(options.Side), align: C.ArgandAlign(options.Align), stay: C.bool(options.Stay)}, err
}

// PushPopover pushes a popover: a modal layer whose content, mounted as its children, stands beside the anchor on
// the side that has room. Escape and a press outside it (unless it stays) emit ModalDismissIntent; answer with
// DismissModal.
func (tree *Tree) PushPopover(stack Node, options PopoverOptions) (Node, error) {
	var refused error
	node, err := tree.mountNative(stack, func(native *C.ArgandTree, stack C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		record, err := options.native(tree.state)
		if err != nil {
			refused = err
			return C.ARGAND_RESULT_INVALID_ARGUMENT
		}
		return C.argand_popover_push(native, stack, &record, out)
	})
	if refused != nil {
		return Node{}, refused
	}
	return node, err
}

// SetPopover replaces a popover's anchor, size, side, alignment and stay.
func (tree *Tree) SetPopover(popover Node, options PopoverOptions) error {
	var refused error
	err := tree.callNode(popover, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		record, err := options.native(tree.state)
		if err != nil {
			refused = err
			return C.ARGAND_RESULT_INVALID_ARGUMENT
		}
		return C.argand_popover_set(native, id, &record)
	})
	if refused != nil {
		return refused
	}
	return err
}

// PopoverPlaced reads where the last publication put a popover's content; false when it put it nowhere.
func (tree *Tree) PopoverPlaced(popover Node) (Placed, bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return Placed{}, false, err
	}
	defer state.release()
	id, err := state.reference(popover)
	if err != nil {
		return Placed{}, false, err
	}
	var out C.ArgandPlaced
	status := C.argand_popover_placed(state.native, id, &out)
	if status == C.ARGAND_RESULT_OUT_OF_RANGE {
		return Placed{}, false, nil
	}
	if err := state.finish(status); err != nil {
		return Placed{}, false, err
	}
	return Placed{X: int32(out.rect.origin.x), Y: int32(out.rect.origin.y), Columns: uint32(out.rect.size.columns),
		Rows: uint32(out.rect.size.rows), Side: PlaceSide(out.side), Moved: bool(out.moved), Smaller: bool(out.smaller)}, true, nil
}
