package argand

/*
#include <argand/tooltip.h>
*/
import "C"

import "runtime"

// TooltipOptions says how a tooltip host shows its tips. Zero is stock: a 500 ms rest, 40 columns, above its node.
type TooltipOptions struct {
	// DelayUs is how long the pointer rests on a node before its tip shows, in microseconds; 0 is 500 ms.
	DelayUs uint64
	// Width is the most columns of a tip's text before it wraps; 0 is 40.
	Width uint32
	// Below puts a tip below its node when it fits there; otherwise above.
	Below bool
	// Style is the look; the tips take its focused colours.
	Style *ControlStyle
}

// TooltipState is what a tooltip host shows: the node whose tip shows, the one waiting for the delay (the zero
// Node for none) and how many nodes have a tip.
type TooltipState struct {
	Showing, Waiting Node
	Tips             uint
}

func (options TooltipOptions) native(pins *runtime.Pinner) C.ArgandTooltipOptions {
	native := C.ArgandTooltipOptions{delay_us: C.ArgandTimeUs(options.DelayUs), width: C.uint32_t(options.Width),
		below: C.bool(options.Below)}
	if style := options.Style.native(); style != nil {
		pins.Pin(style)
		native.style = style
	}
	return native
}

// MountTooltips mounts a tooltip host: its children fill it, and any node inside it can be given a tip with
// SetTooltip. A tip shows beside its node when the pointer rests on it, or on anything inside it, or when a key
// leaves the focus there. The host never takes the focus and emits nothing.
func (tree *Tree) MountTooltips(parent Node, mount MountOptions, options TooltipOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_tooltips_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureTooltips replaces the delay, the width, the side and the look; the tips are kept.
func (tree *Tree) ConfigureTooltips(node Node, options TooltipOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_tooltips_configure(tree, id, &native)
	})
}

// SetTooltip gives a node inside the host a tip, changes it, or takes it away with empty text. The text is
// copied; a node that is removed loses its tip.
func (tree *Tree) SetTooltip(host, node Node, text string) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	hostID, err := state.reference(host)
	if err != nil {
		return err
	}
	anchor, err := state.reference(node)
	if err != nil {
		return err
	}
	result := C.argand_tooltip_set(state.native, hostID, anchor, nativeBytes(text))
	runtime.KeepAlive(text)
	return state.finish(result)
}

// Tooltips reads what a tooltip host shows.
func (tree *Tree) Tooltips(node Node) (TooltipState, error) {
	var out C.ArgandTooltipState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tooltips_get(tree, id, &out)
	})
	if err != nil {
		return TooltipState{}, err
	}
	return TooltipState{Showing: tree.state.node(out.showing), Waiting: tree.state.node(out.waiting), Tips: uint(out.tips)}, nil
}
