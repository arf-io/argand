package argand

/*
#include <argand/palette_command.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

// PaletteCommandOptions are a command palette's commands, given as a menu's items, and its look. Each item without
// a list is a command, named by its path. A nil style draws the stock palette.
type PaletteCommandOptions struct {
	Items       []MenuItem
	Placeholder string // drawn faded while the query is empty
	ASCII       bool
	Style       *ControlStyle
}

// PaletteCommandState counts the commands and those that match the query, and names the highlighted item
// (MenuNone when none can be chosen).
type PaletteCommandState struct {
	Commands, Matches, Highlighted uint
}

func (options PaletteCommandOptions) native(pins *runtime.Pinner) C.ArgandPaletteCommandOptions {
	first, count := menuItems(options.Items, pins)
	if options.Placeholder != "" {
		pins.Pin(unsafe.StringData(options.Placeholder))
	}
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandPaletteCommandOptions{items: first, count: count, placeholder: nativeBytes(options.Placeholder),
		ascii: C.bool(options.ASCII), style: style}
}

// MountPaletteCommand mounts a command palette: a query over the commands, the best matches first. Choosing one
// raises the menu's intent, which DecodeMenuIntent reads.
func (tree *Tree) MountPaletteCommand(parent Node, mount MountOptions, options PaletteCommandOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_palette_command_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigurePaletteCommand replaces the commands and look, keeping the query.
func (tree *Tree) ConfigurePaletteCommand(node Node, options PaletteCommandOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_palette_command_configure(tree, id, &native)
	})
}

// SetPaletteQuery replaces the query, one line, and matches it again.
func (tree *Tree) SetPaletteQuery(node Node, query string) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		if query != "" {
			pins.Pin(unsafe.StringData(query))
		}
		return C.argand_palette_command_set_query(tree, id, nativeBytes(query))
	})
}

// PaletteQuery is what is typed.
func (tree *Tree) PaletteQuery(node Node) (string, error) {
	var out C.ArgandByteView
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_palette_command_query(tree, id, &out)
	})
	if err != nil || out.count == 0 {
		return "", err
	}
	return C.GoStringN(out.data, C.int(out.count)), nil
}

func (tree *Tree) PaletteCommand(node Node) (PaletteCommandState, error) {
	var out C.ArgandPaletteCommandState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_palette_command_get(tree, id, &out)
	})
	return PaletteCommandState{Commands: uint(out.commands), Matches: uint(out.matches),
		Highlighted: uint(out.highlighted)}, err
}

// PaletteMatches are the item indexes of the matches, best first.
func (tree *Tree) PaletteMatches(node Node) ([]uint, error) {
	state, err := tree.PaletteCommand(node)
	if err != nil {
		return nil, err
	}
	matches := make([]uint, 0, state.Matches)
	for rank := uint(0); rank < state.Matches; rank++ {
		var item C.size_t
		err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
			return C.argand_palette_command_match(tree, id, C.size_t(rank), &item)
		})
		if err != nil {
			return nil, err
		}
		matches = append(matches, uint(item))
	}
	return matches, nil
}
