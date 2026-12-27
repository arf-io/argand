package argand

/*
#include <argand/menu.h>
#include <argand/placement.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

const MenuIntentKind uint32 = C.ARGAND_INTENT_MENU

// MenuNone is no item: a highlight on nothing.
const MenuNone uint = ^uint(0)

type PlaceSide uint32

const (
	PlaceBelow PlaceSide = C.ARGAND_PLACE_BELOW
	PlaceAbove PlaceSide = C.ARGAND_PLACE_ABOVE
	PlaceRight PlaceSide = C.ARGAND_PLACE_RIGHT
	PlaceLeft  PlaceSide = C.ARGAND_PLACE_LEFT
)

// Placed is where argand_place put a box: the rectangle, the side, and whether it was moved or made smaller.
type Placed struct {
	X, Y          int32
	Columns, Rows uint32
	Side          PlaceSide
	Moved         bool
	Smaller       bool
}

// Place is the one placement rule of tooltips, popovers and menus: a box of a size beside an anchor inside an
// area, on the wanted side, another side, moved, and only then smaller. Rectangles are x, y, columns, rows.
func Place(anchor, area [4]int32, columns, rows uint32, wanted PlaceSide, align uint32) (Placed, error) {
	if err := ensureABI(); err != nil {
		return Placed{}, err
	}
	rect := func(r [4]int32) C.ArgandCellRect {
		return C.ArgandCellRect{origin: C.ArgandCellPoint{x: C.int32_t(r[0]), y: C.int32_t(r[1])},
			size: C.ArgandCellSize{columns: C.uint32_t(r[2]), rows: C.uint32_t(r[3])}}
	}
	var out C.ArgandPlaced
	err := check(C.argand_place(rect(anchor), C.ArgandCellSize{columns: C.uint32_t(columns), rows: C.uint32_t(rows)},
		rect(area), C.ArgandPlaceSide(wanted), C.ArgandAlign(align), &out))
	return Placed{X: int32(out.rect.origin.x), Y: int32(out.rect.origin.y), Columns: uint32(out.rect.size.columns),
		Rows: uint32(out.rect.size.rows), Side: PlaceSide(out.side), Moved: bool(out.moved), Smaller: bool(out.smaller)}, err
}

// MenuItem is one item of a menu. The items are an outline: Depth 0 is on the bar, and an item's list is the items
// after it one deeper. ID is the program's own number, given back when the item is chosen.
type MenuItem struct {
	Label, Shortcut              string
	Depth                        uint32
	ID                           uint64
	Separator, Disabled, Checked bool
}

// MenuOptions are a menu's items and look. A nil style draws the stock palette.
type MenuOptions struct {
	Items          []MenuItem
	HideBar, ASCII bool
	Style          *ControlStyle
}

// MenuState is what a menu shows: lists open, the highlighted item (MenuNone for none), and whether it takes keys.
type MenuState struct {
	Open        uint
	Highlighted uint
	Active      bool
}

// MenuChosen is the item a menu's user chose: the program's number for it and its index.
type MenuChosen struct {
	ID    uint64
	Index uint
}

// menuItems converts a menu's items, pinning their texts, for a menu or a command palette.
func menuItems(source []MenuItem, pins *runtime.Pinner) (*C.ArgandMenuItem, C.size_t) {
	items := make([]C.ArgandMenuItem, len(source))
	for index, item := range source {
		for _, text := range []string{item.Label, item.Shortcut} {
			if text != "" {
				pins.Pin(unsafe.StringData(text))
			}
		}
		flags := C.uint32_t(0)
		if item.Separator {
			flags |= C.ARGAND_MENU_SEPARATOR
		}
		if item.Disabled {
			flags |= C.ARGAND_MENU_DISABLED
		}
		if item.Checked {
			flags |= C.ARGAND_MENU_CHECKED
		}
		items[index] = C.ArgandMenuItem{label: nativeBytes(item.Label), shortcut: nativeBytes(item.Shortcut),
			depth: C.uint32_t(item.Depth), id: C.uint64_t(item.ID), flags: flags}
	}
	var first *C.ArgandMenuItem
	if len(items) != 0 {
		first = &items[0]
		pins.Pin(first)
	}
	return first, C.size_t(len(items))
}

func (options MenuOptions) native(pins *runtime.Pinner) C.ArgandMenuOptions {
	first, count := menuItems(options.Items, pins)
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandMenuOptions{items: first, count: count, hide_bar: C.bool(options.HideBar),
		ascii: C.bool(options.ASCII), style: style}
}

// MountMenu mounts a bar over the children mounted on it, with dropdowns, menus in menus and a menu at the
// pointer. The items and their texts are copied.
func (tree *Tree) MountMenu(parent Node, mount MountOptions, options MenuOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_menu_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureMenu replaces the items and look; every list closes.
func (tree *Tree) ConfigureMenu(node Node, options MenuOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_menu_configure(tree, id, &native)
	})
}

// OpenMenuAt opens the bar's items as a list at a point in the menu.
func (tree *Tree) OpenMenuAt(node Node, x, y int32) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_menu_open_at(tree, id, C.ArgandCellPoint{x: C.int32_t(x), y: C.int32_t(y)})
	})
}

func (tree *Tree) CloseMenu(node Node) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_menu_close(tree, id)
	})
}

func (tree *Tree) Menu(node Node) (MenuState, error) {
	var out C.ArgandMenuState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_menu_get(tree, id, &out)
	})
	return MenuState{Open: uint(out.open), Highlighted: uint(out.highlighted), Active: bool(out.active)}, err
}

// DecodeMenuIntent reads the item a menu's user chose from a queued menu intent.
func DecodeMenuIntent(intent Intent) (MenuChosen, error) {
	if err := ensureABI(); err != nil {
		return MenuChosen{}, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.ArgandMenuChosen
	err := check(C.argand_menu_chosen_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return MenuChosen{ID: uint64(out.id), Index: uint(out.index)}, err
}
