package argand

/*
#include <argand/tabs.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

const TabsIntentKind uint32 = C.ARGAND_INTENT_TABS

// TabsNone is no name: the open list's highlight when the list is closed.
const TabsNone uint = ^uint(0)

// TabsOptions are tabs' names, one per page, the selected page and the look. The pages are the children mounted on
// the tabs, in the order of the names. A nil style draws the stock palette.
type TabsOptions struct {
	Names    []string
	Selected uint
	ASCII    bool
	Style    *ControlStyle
}

// TabsState is what tabs show: the selected page, the first name that does not fit (the count when all do), the
// lit name in the open list of those that do not (TabsNone when it is closed), and whether that list is open.
type TabsState struct {
	Selected, Hidden, Highlighted uint
	Open                          bool
}

func (options TabsOptions) native(pins *runtime.Pinner) C.ArgandTabsOptions {
	names := make([]C.ArgandByteView, len(options.Names))
	for index, name := range options.Names {
		if name != "" {
			pins.Pin(unsafe.StringData(name))
		}
		names[index] = nativeBytes(name)
	}
	var first *C.ArgandByteView
	if len(names) != 0 {
		first = &names[0]
		pins.Pin(first)
	}
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandTabsOptions{names: first, count: C.size_t(len(names)), selected: C.size_t(options.Selected),
		ascii: C.bool(options.ASCII), style: style}
}

// MountTabs mounts a row of names over the page of the selected one. The names are copied.
func (tree *Tree) MountTabs(parent Node, mount MountOptions, options TabsOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_tabs_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureTabs replaces the names, the selection and the look; the list closes.
func (tree *Tree) ConfigureTabs(node Node, options TabsOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_tabs_configure(tree, id, &native)
	})
}

// SelectTab selects a page from the program: no intent is emitted.
func (tree *Tree) SelectTab(node Node, index uint) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tabs_select(tree, id, C.size_t(index))
	})
}

func (tree *Tree) Tabs(node Node) (TabsState, error) {
	var out C.ArgandTabsState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tabs_get(tree, id, &out)
	})
	return TabsState{Selected: uint(out.selected), Hidden: uint(out.hidden), Highlighted: uint(out.highlighted),
		Open: bool(out.open)}, err
}

// DecodeTabsIntent reads the page a person selected from a queued tabs intent.
func DecodeTabsIntent(intent Intent) (uint, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.size_t
	err := check(C.argand_tabs_selected_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return uint(out), err
}
