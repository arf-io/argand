package argand

/*
#include <argand/slider.h>
*/
import "C"

import "runtime"

const SliderIntentKind uint32 = C.ARGAND_INTENT_SLIDER

// SliderOptions are a slider's limits, step, value and look: one value, or with Range a low and a high end that never
// cross, between Minimum and Maximum (both zero: 0 to 1), on whole steps from the minimum when Step is not zero.
// Page is what PageUp and PageDown move (zero: a tenth of the range, at least a step). A nil style draws the stock
// palette.
type SliderOptions struct {
	Minimum, Maximum, Step, Page, Value, High float64
	Range, Vertical, ShowValue, ASCII         bool
	Style                                     *ControlStyle
}

// SliderState is what a slider holds: both ends, the thumb the keys move, the thumbs held by a pointer (bit 0 the low,
// bit 1 the high) and whether a number is being typed.
type SliderState struct {
	Value, High float64
	Thumb, Held uint32
	Typing      bool
}

// SliderChange is what a person changed: both ends after the change, the thumb that moved, and whether the change is
// finished (a release, a cancel, a key or a typed number), so one drag can be one undo step.
type SliderChange struct {
	Value, High float64
	Thumb       uint32
	Done        bool
}

func (options SliderOptions) native(pins *runtime.Pinner) C.ArgandSliderOptions {
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandSliderOptions{minimum: C.double(options.Minimum), maximum: C.double(options.Maximum),
		step: C.double(options.Step), page: C.double(options.Page), value: C.double(options.Value),
		high: C.double(options.High), _range: C.bool(options.Range), vertical: C.bool(options.Vertical),
		show_value: C.bool(options.ShowValue), ascii: C.bool(options.ASCII), style: style}
}

// MountSlider mounts a slider.
func (tree *Tree) MountSlider(parent Node, mount MountOptions, options SliderOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_slider_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureSlider replaces everything, the value included; any drag and typing end without an intent.
func (tree *Tree) ConfigureSlider(node Node, options SliderOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_slider_configure(tree, id, &native)
	})
}

// SetSlider sets the value, and a range's high end, from the program: no intent is emitted.
func (tree *Tree) SetSlider(node Node, value, high float64) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_slider_set(tree, id, C.double(value), C.double(high))
	})
}

func (tree *Tree) Slider(node Node) (SliderState, error) {
	var out C.ArgandSliderState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_slider_get(tree, id, &out)
	})
	return SliderState{Value: float64(out.value), High: float64(out.high), Thumb: uint32(out.thumb),
		Held: uint32(out.dragged), Typing: bool(out.typing)}, err
}

// DecodeSliderIntent reads what a person changed from a queued slider intent.
func DecodeSliderIntent(intent Intent) (SliderChange, error) {
	if err := ensureABI(); err != nil {
		return SliderChange{}, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.ArgandSliderChange
	err := check(C.argand_slider_change_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return SliderChange{Value: float64(out.value), High: float64(out.high), Thumb: uint32(out.thumb),
		Done: bool(out.done)}, err
}
