package argand

/*
#include <argand/accordion.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

const AccordionIntentKind uint32 = C.ARGAND_INTENT_ACCORDION

// AccordionOptions are an accordion's titles, one per section, the sections open (counted from zero) and the look.
// The bodies are the children mounted on the accordion, in the order of the titles. With Single at most one section
// is open; with Fill the open bodies share the rows the titles leave. A nil style draws the stock palette.
type AccordionOptions struct {
	Titles []string
	Open   []uint
	Single bool
	Fill   bool
	ASCII  bool
	Style  *ControlStyle
}

// AccordionState is the title the keys act on and how many sections are open.
type AccordionState struct {
	Current, Opened uint
}

// AccordionToggle is what a person did: the section, and whether it is now open.
type AccordionToggle struct {
	Index uint
	Open  bool
}

// native reports false when an open section is not one of the titles.
func (options AccordionOptions) native(pins *runtime.Pinner) (C.ArgandAccordionOptions, bool) {
	titles := make([]C.ArgandByteView, len(options.Titles))
	open := make([]C.bool, len(options.Titles))
	for index, title := range options.Titles {
		if title != "" {
			pins.Pin(unsafe.StringData(title))
		}
		titles[index] = nativeBytes(title)
	}
	for _, index := range options.Open {
		if index >= uint(len(open)) {
			return C.ArgandAccordionOptions{}, false
		}
		open[index] = true
	}
	var first *C.ArgandByteView
	var flags *C.bool
	if len(titles) != 0 {
		first, flags = &titles[0], &open[0]
		pins.Pin(first)
		pins.Pin(flags)
	}
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandAccordionOptions{titles: first, count: C.size_t(len(titles)), open: flags, single: C.bool(options.Single),
		fill: C.bool(options.Fill), ascii: C.bool(options.ASCII), style: style}, true
}

// MountAccordion mounts titles on rows of their own, each open section's body below its title. The titles are copied.
func (tree *Tree) MountAccordion(parent Node, mount MountOptions, options AccordionOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native, ok := options.native(&pins)
		if !ok {
			return C.ARGAND_RESULT_INVALID_ARGUMENT
		}
		return C.argand_accordion_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureAccordion replaces the titles, the open sections and the look.
func (tree *Tree) ConfigureAccordion(node Node, options AccordionOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native, ok := options.native(&pins)
		if !ok {
			return C.ARGAND_RESULT_INVALID_ARGUMENT
		}
		return C.argand_accordion_configure(tree, id, &native)
	})
}

// SetSection opens or closes a section from the program: no intent is emitted.
func (tree *Tree) SetSection(node Node, index uint, open bool) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_accordion_set(tree, id, C.size_t(index), C.bool(open))
	})
}

// SectionOpen reads whether a section is open.
func (tree *Tree) SectionOpen(node Node, index uint) (bool, error) {
	var out C.bool
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_accordion_is_open(tree, id, C.size_t(index), &out)
	})
	return bool(out), err
}

func (tree *Tree) Accordion(node Node) (AccordionState, error) {
	var out C.ArgandAccordionState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_accordion_get(tree, id, &out)
	})
	return AccordionState{Current: uint(out.current), Opened: uint(out.opened)}, err
}

// DecodeAccordionIntent reads the section a person opened or closed from a queued accordion intent.
func DecodeAccordionIntent(intent Intent) (AccordionToggle, error) {
	if err := ensureABI(); err != nil {
		return AccordionToggle{}, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.ArgandAccordionToggled
	err := check(C.argand_accordion_toggled_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return AccordionToggle{Index: uint(out.index), Open: bool(out.open)}, err
}
