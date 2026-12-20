package argand

/*
#include <argand/pages.h>
*/
import "C"

import (
	"runtime"
)

const PagesIntentKind uint32 = C.ARGAND_INTENT_PAGES

// PagesOptions are the number of pages, the page shown (counted from zero; past the last is the last) and the look.
// A nil style draws the stock palette.
type PagesOptions struct {
	Count, Current uint
	ASCII          bool
	Style          *ControlStyle
}

// PagesState is the page shown and the number of pages.
type PagesState struct {
	Current, Count uint
}

func (options PagesOptions) native(pins *runtime.Pinner) C.ArgandPagesOptions {
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandPagesOptions{count: C.size_t(options.Count), current: C.size_t(options.Current),
		ascii: C.bool(options.ASCII), style: style}
}

// MountPages mounts page numbers along one row; numbers that do not fit fold into an ellipsis, the first and the last
// kept.
func (tree *Tree) MountPages(parent Node, mount MountOptions, options PagesOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_pages_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigurePages replaces the count, the page shown and the look.
func (tree *Tree) ConfigurePages(node Node, options PagesOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_pages_configure(tree, id, &native)
	})
}

// SetPage shows a page from the program: no intent is emitted.
func (tree *Tree) SetPage(node Node, page uint) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_pages_set(tree, id, C.size_t(page))
	})
}

func (tree *Tree) Pages(node Node) (PagesState, error) {
	var out C.ArgandPagesState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_pages_get(tree, id, &out)
	})
	return PagesState{Current: uint(out.current), Count: uint(out.count)}, err
}

// DecodePagesIntent reads the page a person turned to from a queued pages intent.
func DecodePagesIntent(intent Intent) (uint, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.size_t
	err := check(C.argand_pages_chosen_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return uint(out), err
}
