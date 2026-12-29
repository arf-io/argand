//go:build argand_spatial

package argand

// #include <argand/pins.h>
import "C"

// PinsOptions says how the pins of a node keep out of each other's way: Gap
// cells stay free between two of them, and with Crowd they may cover each other.
type PinsOptions struct {
	Gap   uint32
	Crowd bool
}

// Pin ties what is mounted on it to a point: of a model, in the space of its
// vertices, or with World in the world; of a graph scene, in its world, or with
// Node beside that node's card. The highest Rank has the first choice of a
// place. Through shows it also where something is in front of the point, and
// Over lays its middle on the point.
type Pin struct {
	Point         Vec3
	Node          uint64
	World         bool
	Rank          int32
	Through, Over bool
	Side          PlaceSide
	Align         Align
}

// PinState is what became of a pin in the last publication.
type PinState uint32

const (
	PinNowhere PinState = C.ARGAND_PIN_NOWHERE
	PinShown   PinState = C.ARGAND_PIN_SHOWN
	PinOutside PinState = C.ARGAND_PIN_OUTSIDE
	PinBehind  PinState = C.ARGAND_PIN_BEHIND
	PinCrowded PinState = C.ARGAND_PIN_CROWDED
)

// PinReport tells where a shown pin is, in the cells of its pins node, on which
// side of its point, and how deep the point lies.
type PinReport struct {
	State PinState
	At    Rect
	Side  PlaceSide
	Depth float64
}

func (options PinsOptions) native() C.ArgandPinsOptions {
	return C.ArgandPinsOptions{gap: C.uint32_t(options.Gap), crowd: C.bool(options.Crowd)}
}

func (pin Pin) native() C.ArgandPin {
	return C.ArgandPin{point: pin.Point.native(), node: C.uint64_t(pin.Node), world: C.bool(pin.World), rank: C.int32_t(pin.Rank),
		through: C.bool(pin.Through), over: C.bool(pin.Over), side: C.ArgandPlaceSide(pin.Side), align: C.ArgandAlign(pin.Align)}
}

// MountPins mounts a node that holds a model view or a graph scene and, over
// it, pins that follow points of it.
func (tree *Tree) MountPins(parent Node, mount MountOptions, options PinsOptions) (Node, error) {
	record := options.native()
	return tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_pins_mount(native, parent, mount.native(), &record, out)
	})
}

// SetPins replaces the options of a pins node.
func (tree *Tree) SetPins(node Node, options PinsOptions) error {
	record := options.native()
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_pins_set(native, id, &record)
	})
}

// MountPin puts a pin in a pins node. What it holds is mounted on it.
func (tree *Tree) MountPin(pins Node, mount MountOptions, pin Pin) (Node, error) {
	record := pin.native()
	return tree.mountNative(pins, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_pin_mount(native, parent, mount.native(), &record, out)
	})
}

// SetPin ties a pin to another point, or places it by other rules.
func (tree *Tree) SetPin(node Node, pin Pin) error {
	record := pin.native()
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_pin_set(native, id, &record)
	})
}

// PinReport tells what became of a pin in the last publication.
func (tree *Tree) PinReport(node Node) (PinReport, error) {
	var out C.ArgandPinReport
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_pin_report(native, id, &out)
	})
	return PinReport{State: PinState(out.state), At: rectFromNative(out.at), Side: PlaceSide(out.side), Depth: float64(out.depth)}, err
}
