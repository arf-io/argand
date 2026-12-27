package argand

/*
#include "bridge.h"

static ArgandCancelReason go_event_host_reason(const ArgandEvent *event) { return event->data.reason; }
*/
import "C"

import (
	"runtime"
	"unsafe"
)

type EventKind uint32

const (
	KeyEvent           EventKind = C.ARGAND_EVENT_KEY
	TextEvent          EventKind = C.ARGAND_EVENT_TEXT
	PasteEvent         EventKind = C.ARGAND_EVENT_PASTE
	PointerDownEvent   EventKind = C.ARGAND_EVENT_POINTER_DOWN
	PointerMoveEvent   EventKind = C.ARGAND_EVENT_POINTER_MOVE
	PointerUpEvent     EventKind = C.ARGAND_EVENT_POINTER_UP
	WheelEvent         EventKind = C.ARGAND_EVENT_WHEEL
	PointerCancelEvent EventKind = C.ARGAND_EVENT_POINTER_CANCEL
	FocusGainEvent     EventKind = C.ARGAND_EVENT_FOCUS_GAIN
	FocusLossEvent     EventKind = C.ARGAND_EVENT_FOCUS_LOSS
	HostCancelEvent    EventKind = C.ARGAND_EVENT_HOST_CANCEL
	ResizeEvent        EventKind = C.ARGAND_EVENT_RESIZE
	// CopyEvent, CutEvent and SelectAllEvent carry nothing and go to the focus. A component that answers one
	// consumes it. Only DispatchPolicy.Clipboard makes them from keys.
	CopyEvent      EventKind = C.ARGAND_EVENT_COPY
	CutEvent       EventKind = C.ARGAND_EVENT_CUT
	SelectAllEvent EventKind = C.ARGAND_EVENT_SELECT_ALL
)

type KeyState uint32

const (
	KeyPress   KeyState = C.ARGAND_KEY_PRESS
	KeyRepeat  KeyState = C.ARGAND_KEY_REPEAT
	KeyRelease KeyState = C.ARGAND_KEY_RELEASE
)

const (
	KeyEscape    uint32 = C.ARGAND_KEY_ESCAPE
	KeyEnter     uint32 = C.ARGAND_KEY_ENTER
	KeyTab       uint32 = C.ARGAND_KEY_TAB
	KeyBackspace uint32 = C.ARGAND_KEY_BACKSPACE
	KeyInsert    uint32 = C.ARGAND_KEY_INSERT
	KeyDelete    uint32 = C.ARGAND_KEY_DELETE
	KeyHome      uint32 = C.ARGAND_KEY_HOME
	KeyEnd       uint32 = C.ARGAND_KEY_END
	KeyPageUp    uint32 = C.ARGAND_KEY_PAGE_UP
	KeyPageDown  uint32 = C.ARGAND_KEY_PAGE_DOWN
	KeyUp        uint32 = C.ARGAND_KEY_UP
	KeyDown      uint32 = C.ARGAND_KEY_DOWN
	KeyLeft      uint32 = C.ARGAND_KEY_LEFT
	KeyRight     uint32 = C.ARGAND_KEY_RIGHT
	KeyF1        uint32 = C.ARGAND_KEY_F1
	KeyF2        uint32 = C.ARGAND_KEY_F2
	KeyF3        uint32 = C.ARGAND_KEY_F3
	KeyF4        uint32 = C.ARGAND_KEY_F4
	KeyF5        uint32 = C.ARGAND_KEY_F5
	KeyF6        uint32 = C.ARGAND_KEY_F6
	KeyF7        uint32 = C.ARGAND_KEY_F7
	KeyF8        uint32 = C.ARGAND_KEY_F8
	KeyF9        uint32 = C.ARGAND_KEY_F9
	KeyF10       uint32 = C.ARGAND_KEY_F10
	KeyF11       uint32 = C.ARGAND_KEY_F11
	KeyF12       uint32 = C.ARGAND_KEY_F12
)

const (
	ModShift    uint32 = C.ARGAND_MOD_SHIFT
	ModAlt      uint32 = C.ARGAND_MOD_ALT
	ModControl  uint32 = C.ARGAND_MOD_CONTROL
	ModSuper    uint32 = C.ARGAND_MOD_SUPER
	ModHyper    uint32 = C.ARGAND_MOD_HYPER
	ModMeta     uint32 = C.ARGAND_MOD_META
	ModCapsLock uint32 = C.ARGAND_MOD_CAPS_LOCK
	ModNumLock  uint32 = C.ARGAND_MOD_NUM_LOCK
)

const (
	PrimaryButton uint32 = C.ARGAND_BUTTON_PRIMARY
)

type KeyInput struct {
	Code, Modifiers uint32
	State           KeyState
	// Place is where the key is, whatever it types: the key that is there on a US keyboard, in lower case. Zero: the
	// host does not know.
	Place uint32
}

// PointerDevice is what points. UnknownPointer is a host that cannot tell: a terminal sends fingers as it sends the
// mouse.
type PointerDevice uint32

const (
	UnknownPointer PointerDevice = C.ARGAND_POINTER_UNKNOWN
	MousePointer   PointerDevice = C.ARGAND_POINTER_MOUSE
	FingerPointer  PointerDevice = C.ARGAND_POINTER_FINGER
	PenPointer     PointerDevice = C.ARGAND_POINTER_PEN
)

type PointerInput struct {
	ID              uint64
	Position        Point
	Button, Pressed uint32
	HasPosition     bool
	Modifiers       uint32
	Device          PointerDevice
	Pressure        float32 // How hard it is pressed, from 0 to 1. Zero: the host does not know.
	DX, DY          float32 // How far it went since its last event, in cells and parts of one. Both zero: go by the position.
}

func (input PointerInput) native() C.ArgandPointerInput {
	return C.ArgandPointerInput{id: C.ArgandPointerId(input.ID), position: input.Position.native(),
		button: C.uint32_t(input.Button), pressed: C.uint32_t(input.Pressed), has_position: C.bool(input.HasPosition),
		modifiers: C.uint32_t(input.Modifiers), kind: C.ArgandPointerKind(input.Device), pressure: C.float(input.Pressure),
		dx: C.float(input.DX), dy: C.float(input.DY)}
}

func pointerFromNative(input C.ArgandPointerInput) PointerInput {
	return PointerInput{ID: uint64(input.id), Position: pointFromNative(input.position), Button: uint32(input.button),
		Pressed: uint32(input.pressed), HasPosition: bool(input.has_position), Modifiers: uint32(input.modifiers),
		Device: PointerDevice(input.kind), Pressure: float32(input.pressure), DX: float32(input.dx), DY: float32(input.dy)}
}

type WheelInput struct {
	Position  Point
	DX, DY    int32
	Modifiers uint32
	Cells     bool // DX and DY are cells to scroll by, as a finger went, and not notches of a wheel.
}

type CancelReason uint32

const (
	HostCancel       CancelReason = C.ARGAND_CANCEL_HOST
	ReleaseCancel    CancelReason = C.ARGAND_CANCEL_RELEASE
	InterruptedRoute CancelReason = C.ARGAND_CANCEL_ROUTE_INTERRUPTED
	FocusLossCancel  CancelReason = C.ARGAND_CANCEL_FOCUS_LOSS
	IneligibleCancel CancelReason = C.ARGAND_CANCEL_INELIGIBLE
	RemovedCancel    CancelReason = C.ARGAND_CANCEL_REMOVED
)

// Input is a normalized host event. Text also carries associated key text.
type Input struct {
	Kind      EventKind
	Key       KeyInput
	Text      string
	Pointer   PointerInput
	Wheel     WheelInput
	Size      Size
	Cancelled uint64
	Reason    CancelReason
}

type KeyChord struct{ Code, Modifiers uint32 }

type DispatchPolicy struct {
	Reserved      []KeyChord
	TraverseFocus bool
	Clipboard     bool // The copy, cut and select-all keys work where no component uses them (clipboard.go).
}

type Dispatch struct {
	Target                                      Node
	Admitted, Reserved, Consumed, TextDelivered bool
	Copied                                      bool // Text was copied or cut: the tree's or the scene's Copied has it.
}

func (input Input) native(at uint64) C.ArgandGoInput {
	return C.ArgandGoInput{kind: C.ArgandEventKind(input.Kind), at: C.ArgandTimeUs(at),
		key: C.ArgandKeyInput{key: C.uint32_t(input.Key.Code), modifiers: C.uint32_t(input.Key.Modifiers),
			state: C.ArgandKeyState(input.Key.State), place: C.uint32_t(input.Key.Place)},
		pointer: input.Pointer.native(),
		cancel:  C.ArgandPointerCancel{id: C.ArgandPointerId(input.Cancelled), reason: C.ArgandCancelReason(input.Reason)},
		wheel: C.ArgandWheelInput{position: input.Wheel.Position.native(), dx: C.int32_t(input.Wheel.DX),
			dy: C.int32_t(input.Wheel.DY), modifiers: C.uint32_t(input.Wheel.Modifiers), cells: C.bool(input.Wheel.Cells)},
		size: input.Size.native()}
}

// Dispatch returns the native delivery report even when an admitted event fails.
func (tree *Tree) Dispatch(at uint64, input Input, policy DispatchPolicy) (Dispatch, error) {
	state, err := tree.acquire()
	if err != nil {
		return Dispatch{}, err
	}
	defer state.release()
	reserved := make([]C.ArgandKeyChord, len(policy.Reserved))
	for index, chord := range policy.Reserved {
		reserved[index] = C.ArgandKeyChord{key: C.uint32_t(chord.Code), modifiers: C.uint32_t(chord.Modifiers)}
	}
	value := input.native(at)
	out := C.ArgandDispatchResult{target: C.ArgandNodeId{slot: C.UINT32_MAX}}
	status := C.argand_go_dispatch(state.native, &value, nativeBytes(input.Text), unsafe.SliceData(reserved),
		C.size_t(len(reserved)), C.bool(policy.TraverseFocus), C.bool(policy.Clipboard), &out)
	runtime.KeepAlive(input.Text)
	delivery := Dispatch{}
	if out.target.slot != C.UINT32_MAX {
		delivery = Dispatch{Target: state.node(out.target), Admitted: true, Reserved: bool(out.reserved),
			Consumed: bool(out.consumed), TextDelivered: bool(out.text_delivered), Copied: bool(out.copied)}
	}
	return delivery, state.finish(status)
}

type EventPhase uint32

const (
	PreviewPhase EventPhase = C.ARGAND_EVENT_PREVIEW
	TargetPhase  EventPhase = C.ARGAND_EVENT_TARGET
	BubblePhase  EventPhase = C.ARGAND_EVENT_BUBBLE
)

type CaptureRequest uint32

const (
	KeepCapture    CaptureRequest = C.ARGAND_CAPTURE_KEEP
	TakeCapture    CaptureRequest = C.ARGAND_CAPTURE_TAKE
	ReleaseCapture CaptureRequest = C.ARGAND_CAPTURE_RELEASE
)

// Event exposes a callback's normalized input and reply while it is active.
type Event struct {
	scope  *callbackScope
	owner  *treeState
	native *C.ArgandEventContext
	input  *C.ArgandEvent
	reply  *C.ArgandEventReply
	kind   EventKind
	at     uint64
}

func (event *Event) Kind() EventKind { return event.kind }
func (event *Event) At() uint64      { return event.at }

func (event *Event) check() error {
	return event.scope.check(unsafe.Pointer(event.native))
}

func (event *Event) writable() error {
	if err := event.check(); err != nil {
		return err
	}
	if event.scope.evaluatingRule {
		return WrongPhase
	}
	return nil
}

func (event *Event) stageReady() error {
	if err := event.writable(); err != nil {
		return err
	}
	return check(event.scope.eventFailure)
}

// rememberFailure covers managed marshalling failures as well as failures
// that the native event context already holds.
func (event *Event) rememberFailure(err error) error {
	if err != nil && event.scope.eventFailure == C.ARGAND_RESULT_OK {
		event.scope.eventFailure = callbackResult(err)
	}
	return err
}

func (event *Event) Phase() (EventPhase, error) {
	if err := event.check(); err != nil {
		return PreviewPhase, err
	}
	return EventPhase(C.argand_event_phase(event.native)), nil
}

func (event *Event) Key() (KeyInput, error) {
	if err := event.check(); err != nil {
		return KeyInput{}, err
	}
	if event.kind != KeyEvent {
		return KeyInput{}, InvalidArgument
	}
	key := C.argand_go_event_key(event.input)
	return KeyInput{Code: uint32(key.key), Modifiers: uint32(key.modifiers), State: KeyState(key.state), Place: uint32(key.place)}, nil
}

func (event *Event) Text() (string, error) {
	if err := event.check(); err != nil {
		return "", err
	}
	if event.kind != TextEvent && event.kind != PasteEvent {
		return "", InvalidArgument
	}
	return copyBytes(C.argand_go_event_text(event.input))
}

func (event *Event) Pointer() (PointerInput, error) {
	if err := event.check(); err != nil {
		return PointerInput{}, err
	}
	if event.kind != PointerDownEvent && event.kind != PointerMoveEvent && event.kind != PointerUpEvent {
		return PointerInput{}, InvalidArgument
	}
	return pointerFromNative(C.argand_go_event_pointer(event.input)), nil
}

func (event *Event) Wheel() (WheelInput, error) {
	if err := event.check(); err != nil {
		return WheelInput{}, err
	}
	if event.kind != WheelEvent {
		return WheelInput{}, InvalidArgument
	}
	wheel := C.argand_go_event_wheel(event.input)
	return WheelInput{Position: pointFromNative(wheel.position), DX: int32(wheel.dx), DY: int32(wheel.dy),
		Modifiers: uint32(wheel.modifiers), Cells: bool(wheel.cells)}, nil
}

func (event *Event) CancelledPointer() (uint64, CancelReason, error) {
	if err := event.check(); err != nil {
		return 0, 0, err
	}
	if event.kind != PointerCancelEvent {
		return 0, 0, InvalidArgument
	}
	cancellation := C.argand_go_event_cancel(event.input)
	return uint64(cancellation.id), CancelReason(cancellation.reason), nil
}

func (event *Event) HostCancelReason() (CancelReason, error) {
	if err := event.check(); err != nil {
		return 0, err
	}
	if event.kind != HostCancelEvent {
		return 0, InvalidArgument
	}
	return CancelReason(C.go_event_host_reason(event.input)), nil
}

func (event *Event) Resize() (Size, error) {
	if err := event.check(); err != nil {
		return Size{}, err
	}
	if event.kind != ResizeEvent {
		return Size{}, InvalidArgument
	}
	return sizeFromNative(C.argand_go_event_size(event.input)), nil
}

func (event *Event) LocalPosition() (Point, bool, error) {
	if err := event.check(); err != nil {
		return Point{}, false, err
	}
	var point C.ArgandCellPoint
	present := C.argand_event_local_position(event.native, &point)
	return pointFromNative(point), bool(present), nil
}

func (event *Event) Emit(kind uint32, payload string) error {
	if err := event.stageReady(); err != nil {
		return err
	}
	status := C.argand_event_emit(event.native, C.uint32_t(kind), nativeBytes(payload))
	runtime.KeepAlive(payload)
	return event.rememberFailure(check(status))
}

func (event *Event) Consume() error {
	if err := event.writable(); err != nil {
		return err
	}
	event.reply.consume = true
	return nil
}

func (event *Event) Invalidate(reason Invalidation) error {
	if err := event.writable(); err != nil {
		return err
	}
	event.reply.invalidate = C.ArgandInvalidation(reason)
	return nil
}

func (event *Event) Capture(request CaptureRequest) error {
	if err := event.writable(); err != nil {
		return err
	}
	event.reply.capture = C.ArgandCaptureRequest(request)
	return nil
}

// CaptureYielding takes the pointer, and says whether a finger's press gives way when fingers scroll (Tree.SetFingerWheel).
func (event *Event) CaptureYielding(yield PressYield) error {
	if err := event.Capture(TakeCapture); err != nil {
		return err
	}
	event.reply.yield = C.ArgandPressYield(yield)
	return nil
}

// WakeAt has Update called at this time if nothing calls it sooner, such as
// for a long press (FingersReport.Next). No deadline leaves it as it is.
func (event *Event) WakeAt(next Deadline) error {
	if err := event.writable(); err != nil {
		return err
	}
	event.reply.next = C.ArgandDeadline{scheduled: C.bool(next.Scheduled), at: C.ArgandTimeUs(next.At)}
	return nil
}

func (event *Event) RequestFocus() error {
	if err := event.writable(); err != nil {
		return err
	}
	event.reply.focus = true
	return nil
}
