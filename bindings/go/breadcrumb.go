package argand

/*
#include <argand/breadcrumb.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

const BreadcrumbIntentKind uint32 = C.ARGAND_INTENT_BREADCRUMB

// BreadcrumbNone is no part: the open list's highlight when the list is closed.
const BreadcrumbNone uint = ^uint(0)

// BreadcrumbOptions are a breadcrumb's parts, first to last, and the look. The content is the children mounted on it.
// A nil style draws the stock palette.
type BreadcrumbOptions struct {
	Parts []string
	ASCII bool
	Style *ControlStyle
}

// BreadcrumbState is the part the keys are on, the parts folded into the ellipsis at the published width (from
// HiddenFrom up to HiddenTo; equal when every part shows), the lit part of the open list (BreadcrumbNone when it is
// closed) and whether that list is open.
type BreadcrumbState struct {
	Current, HiddenFrom, HiddenTo, Highlighted uint
	Open                                       bool
}

func (options BreadcrumbOptions) native(pins *runtime.Pinner) C.ArgandBreadcrumbOptions {
	parts := make([]C.ArgandByteView, len(options.Parts))
	for index, part := range options.Parts {
		if part != "" {
			pins.Pin(unsafe.StringData(part))
		}
		parts[index] = nativeBytes(part)
	}
	var first *C.ArgandByteView
	if len(parts) != 0 {
		first = &parts[0]
		pins.Pin(first)
	}
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandBreadcrumbOptions{parts: first, count: C.size_t(len(parts)), ascii: C.bool(options.ASCII), style: style}
}

// MountBreadcrumb mounts a path along the top row over the content; parts that do not fit fold into an ellipsis that
// lists them. The parts are copied.
func (tree *Tree) MountBreadcrumb(parent Node, mount MountOptions, options BreadcrumbOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_breadcrumb_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureBreadcrumb replaces the parts and the look; the keys go to the last part and the list closes.
func (tree *Tree) ConfigureBreadcrumb(node Node, options BreadcrumbOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_breadcrumb_configure(tree, id, &native)
	})
}

func (tree *Tree) Breadcrumb(node Node) (BreadcrumbState, error) {
	var out C.ArgandBreadcrumbState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_breadcrumb_get(tree, id, &out)
	})
	return BreadcrumbState{Current: uint(out.current), HiddenFrom: uint(out.hidden_from), HiddenTo: uint(out.hidden_to),
		Highlighted: uint(out.highlighted), Open: bool(out.open)}, err
}

// DecodeBreadcrumbIntent reads the part a person chose from a queued breadcrumb intent.
func DecodeBreadcrumbIntent(intent Intent) (uint, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.size_t
	err := check(C.argand_breadcrumb_chosen_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return uint(out), err
}
