package argand

// #include <argand/reading.h>
// #include <argand/scene.h>
import "C"

import (
	"runtime"
	"unsafe"
)

// Role is what something on the screen is.
type Role uint32

const (
	RoleText         Role = C.ARGAND_ROLE_TEXT
	RoleGroup        Role = C.ARGAND_ROLE_GROUP
	RoleImage        Role = C.ARGAND_ROLE_IMAGE
	RoleLink         Role = C.ARGAND_ROLE_LINK
	RoleButton       Role = C.ARGAND_ROLE_BUTTON
	RoleCheckbox     Role = C.ARGAND_ROLE_CHECKBOX
	RoleList         Role = C.ARGAND_ROLE_LIST
	RoleListItem     Role = C.ARGAND_ROLE_LIST_ITEM
	RoleRadioGroup   Role = C.ARGAND_ROLE_RADIO_GROUP
	RoleRadio        Role = C.ARGAND_ROLE_RADIO
	RoleSelect       Role = C.ARGAND_ROLE_SELECT
	RoleTabList      Role = C.ARGAND_ROLE_TAB_LIST
	RoleTab          Role = C.ARGAND_ROLE_TAB
	RoleMenuBar      Role = C.ARGAND_ROLE_MENU_BAR
	RoleMenu         Role = C.ARGAND_ROLE_MENU
	RoleMenuItem     Role = C.ARGAND_ROLE_MENU_ITEM
	RoleSlider       Role = C.ARGAND_ROLE_SLIDER
	RoleProgress     Role = C.ARGAND_ROLE_PROGRESS
	RoleScrollbar    Role = C.ARGAND_ROLE_SCROLLBAR
	RoleTextField    Role = C.ARGAND_ROLE_TEXT_FIELD
	RoleTable        Role = C.ARGAND_ROLE_TABLE
	RoleColumnHeader Role = C.ARGAND_ROLE_COLUMN_HEADER
	RoleRow          Role = C.ARGAND_ROLE_ROW
	RoleCell         Role = C.ARGAND_ROLE_CELL
	RoleForm         Role = C.ARGAND_ROLE_FORM
	RoleDialog       Role = C.ARGAND_ROLE_DIALOG
	RoleWindow       Role = C.ARGAND_ROLE_WINDOW
	RoleAlert        Role = C.ARGAND_ROLE_ALERT
	RoleStatus       Role = C.ARGAND_ROLE_STATUS
	RoleTooltip      Role = C.ARGAND_ROLE_TOOLTIP
	RoleSection      Role = C.ARGAND_ROLE_SECTION
	RoleTerminal     Role = C.ARGAND_ROLE_TERMINAL
	RoleHeading      Role = C.ARGAND_ROLE_HEADING
)

// String is the role in words, such as "list item"; "" for a number that is no role.
func (role Role) String() string {
	name := C.argand_role_name(C.ArgandRole(role))
	if name == nil {
		return ""
	}
	return C.GoString(name)
}

// ReadingState holds the states of an item, any of them together.
type ReadingState uint32

const (
	ReadingFocused     ReadingState = C.ARGAND_READING_FOCUSED
	ReadingDisabled    ReadingState = C.ARGAND_READING_DISABLED
	ReadingSelected    ReadingState = C.ARGAND_READING_SELECTED
	ReadingChecked     ReadingState = C.ARGAND_READING_CHECKED
	ReadingExpanded    ReadingState = C.ARGAND_READING_EXPANDED
	ReadingCollapsed   ReadingState = C.ARGAND_READING_COLLAPSED
	ReadingHighlighted ReadingState = C.ARGAND_READING_HIGHLIGHTED
	ReadingSecret      ReadingState = C.ARGAND_READING_SECRET
	ReadingInvalid     ReadingState = C.ARGAND_READING_INVALID
	ReadingBusy        ReadingState = C.ARGAND_READING_BUSY
	ReadingBehind      ReadingState = C.ARGAND_READING_BEHIND
	ReadingAscending   ReadingState = C.ARGAND_READING_ASCENDING
	ReadingDescending  ReadingState = C.ARGAND_READING_DESCENDING
)

// ReadingItem is one thing on the screen. Level is how many items it is in,
// Bounds what can be seen of it in cells of the screen, and Place and Places say
// "the third of seven", 0 of 0 when nothing is counted. Node is the component it
// is a part of; it is zero in the reading of a scene, which owns its nodes.
type ReadingItem struct {
	Node          Node
	Role          Role
	State         ReadingState
	Level         uint32
	Bounds        Rect
	Name, Value   string
	Place, Places uint64
}

// Reading is what the screen says, in the order a person reads it. Text is the
// whole of it, a line for each item, the same bytes for the same screen.
type Reading struct {
	Items []ReadingItem
	Text  string
}

func readTree(native *C.ArgandTree, frontOnly bool, node func(C.ArgandNodeId) Node) (Reading, C.ArgandResult) {
	options := C.ArgandReadingOptions{front_only: C.bool(frontOnly)}
	var held *C.ArgandReading
	if status := C.argand_tree_read(native, &options, &held); status != C.ARGAND_RESULT_OK {
		return Reading{}, status
	}
	defer C.argand_reading_destroy(held)
	count := C.argand_reading_count(held)
	reading := Reading{Items: make([]ReadingItem, 0, int(count))}
	for index := C.size_t(0); index < count; index++ {
		var item C.ArgandReadingItem
		if status := C.argand_reading_item(held, index, &item); status != C.ARGAND_RESULT_OK {
			return Reading{}, status
		}
		name, err := copyBytes(item.name)
		if err != nil {
			return Reading{}, C.ARGAND_RESULT_OUT_OF_RANGE
		}
		value, err := copyBytes(item.value)
		if err != nil {
			return Reading{}, C.ARGAND_RESULT_OUT_OF_RANGE
		}
		reading.Items = append(reading.Items, ReadingItem{Node: node(item.node), Role: Role(item.role),
			State: ReadingState(item.state), Level: uint32(item.level), Bounds: rectFromNative(item.bounds),
			Name: name, Value: value, Place: uint64(item.place), Places: uint64(item.places)})
	}
	var required C.size_t
	status := C.argand_reading_text(held, nil, 0, &required)
	if required == 0 {
		return reading, status
	}
	text := make([]byte, int(required))
	if status = C.argand_reading_text(held, (*C.char)(unsafe.Pointer(&text[0])), required, nil); status != C.ARGAND_RESULT_OK {
		return Reading{}, status
	}
	reading.Text = string(text)
	return reading, C.ARGAND_RESULT_OK
}

// Read tells what the tree published last. With frontOnly it leaves out what a
// dialog keeps the keys from. Before the first Publish the error is WrongPhase.
func (tree *Tree) Read(frontOnly bool) (Reading, error) {
	state, err := tree.acquire()
	if err != nil {
		return Reading{}, err
	}
	defer state.release()
	reading, status := readTree(state.native, frontOnly, state.node)
	return reading, state.finish(status)
}

// SetName says what a component is called, for one that has no words of its own,
// such as a slider or a drawing, or in place of those it has. "" takes it away.
func (tree *Tree) SetName(node Node, name string) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		status := C.argand_tree_set_name(native, id, nativeBytes(name))
		runtime.KeepAlive(name)
		return status
	})
}

// Name returns the name given with SetName, "" for none.
func (tree *Tree) Name(node Node) (string, error) {
	var name string
	var copied error
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var view C.ArgandByteView
		status := C.argand_tree_name(native, id, &view)
		name, copied = copyBytes(view)
		return status
	})
	if err == nil {
		err = copied
	}
	return name, err
}

// Read is Tree.Read for a scene. An element is named with "says".
func (scene *Scene) Read(frontOnly bool) (Reading, error) {
	var reading Reading
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var status C.ArgandResult
		reading, status = readTree(C.argand_scene_tree(native), frontOnly, func(C.ArgandNodeId) Node { return Node{} })
		return status
	})
	return reading, err
}
