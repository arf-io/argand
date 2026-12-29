package argand

/*
#include <stdlib.h>
#include "bridge.h"
*/
import "C"

import (
	"runtime"
	"sync"
	"unsafe"
)

//export argandGoSceneOptional
func argandGoSceneOptional(scene *C.ArgandScene) C.ArgandResult {
	for _, register := range optionalSceneRegistrations {
		if status := register(scene); status != C.ARGAND_RESULT_OK {
			return status
		}
	}
	return C.ARGAND_RESULT_OK
}

// SceneProject is a program of several screens played from one JSON document
// (<argand/scene_project.h>, docs/PROJECTS.md): each screen a scene of its
// own, the data they share and how one goes to another. It reads no clock and
// calls no server: what Set, Raise, Go, Deliver and Fault hand over takes
// effect in the next Advance. Every screen has the stock components of the
// linked libraries.
type SceneProject struct {
	lock   sync.Mutex
	native *C.ArgandSceneProject
}

// SceneProjectEvent is something that happened, for the program.
type SceneProjectEvent struct {
	Name    string // The path, such as /out/called.
	Screen  string // The screen it came from; empty for the rules of any screen.
	Payload string // JSON, or empty.
	Value   float64
	At      uint64 // The project's time in microseconds.
	Dropped uint64 // How many before it were dropped because nobody fetched them.
}

// NewSceneProject reads a document and makes its screens. A refused document
// is a *SceneError whose message names the place and why.
func NewSceneProject(document string) (*SceneProject, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	project := &SceneProject{}
	const capacity = 512
	why := (*C.char)(C.calloc(1, capacity))
	if why == nil {
		return nil, AllocationFailed
	}
	defer C.free(unsafe.Pointer(why))
	status := C.argand_go_project_create(nativeBytes(document), &project.native, why, capacity)
	runtime.KeepAlive(document)
	if status != C.ARGAND_RESULT_OK {
		return nil, &SceneError{Status: Result(status), Message: C.GoString(why)}
	}
	return project, nil
}

func (project *SceneProject) call(operation func(*C.ArgandSceneProject) C.ArgandResult) error {
	if project == nil {
		return StaleReference
	}
	project.lock.Lock()
	defer project.lock.Unlock()
	if project.native == nil {
		return StaleReference
	}
	if status := operation(project.native); status != C.ARGAND_RESULT_OK {
		return &SceneError{Status: Result(status), Message: C.GoString(C.argand_scene_project_error(project.native))}
	}
	return nil
}

func (project *SceneProject) named(name string, operation func(*C.ArgandSceneProject, *C.char) C.ArgandResult) error {
	text := C.CString(name)
	defer C.free(unsafe.Pointer(text))
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult { return operation(native, text) })
}

// Set gives a shared field of the program ("by": "program") a value, as JSON
// of its kind. "null" is no value for now: the last one stays.
func (project *SceneProject) Set(field, json string) error {
	return project.named(field, func(native *C.ArgandSceneProject, name *C.char) C.ArgandResult {
		status := C.argand_scene_project_set(native, name, nativeBytes(json))
		runtime.KeepAlive(json)
		return status
	})
}

// Raise hands an event to the rules of the screen in view and then to those
// of any screen. payload is JSON or empty.
func (project *SceneProject) Raise(event string, value float64, payload string) error {
	return project.named(event, func(native *C.ArgandSceneProject, name *C.char) C.ArgandResult {
		status := C.argand_scene_project_raise(native, name, C.double(value), nativeBytes(payload))
		runtime.KeepAlive(payload)
		return status
	})
}

// Go asks for a move by its id, for a screen by its id, or for "back".
func (project *SceneProject) Go(moveOrScreen string) error {
	return project.named(moveOrScreen, func(native *C.ArgandSceneProject, name *C.char) C.ArgandResult {
		return C.argand_scene_project_go(native, name)
	})
}

// Deliver hands over what a source sent, to be read as its connection says.
// An answer that cannot be read is no error: it makes the source failed.
func (project *SceneProject) Deliver(connection string, answer []byte) error {
	return project.named(connection, func(native *C.ArgandSceneProject, name *C.char) C.ArgandResult {
		view := C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.SliceData(answer))), count: C.size_t(len(answer))}
		status := C.argand_scene_project_deliver(native, name, view)
		runtime.KeepAlive(answer)
		return status
	})
}

// Fault says that a source did not answer, and why in plain words.
func (project *SceneProject) Fault(connection, why string) error {
	reason := C.CString(why)
	defer C.free(unsafe.Pointer(reason))
	return project.named(connection, func(native *C.ArgandSceneProject, name *C.char) C.ArgandResult {
		return C.argand_scene_project_fault(native, name, reason)
	})
}

// Value is what is there now, as JSON: "/shared/wind", "/known/wind",
// "/source/weather/state", "/source/weather/age" or "/source/weather/why";
// "" for a path that names nothing. What was set is there from the next
// Advance on.
func (project *SceneProject) Value(path string) string {
	var value string
	_ = project.named(path, func(native *C.ArgandSceneProject, name *C.char) C.ArgandResult {
		value = goText(C.argand_scene_project_value(native, name))
		return C.ARGAND_RESULT_OK
	})
	return value
}

// Mock gives, from the next advance on, the fields that a connection sets
// made-up values, the same for a seed in every language. The name is a case:
// everyday, empty, one, long, wide, missing, late, huge, below-zero, error or
// burst; "" is the document's own. A seed of 0 is the document's. While it is
// on, Deliver and Fault are refused.
func (project *SceneProject) Mock(name string, seed uint32) error {
	return project.named(name, func(native *C.ArgandSceneProject, text *C.char) C.ArgandResult {
		return C.argand_scene_project_mock(native, text, C.uint32_t(seed))
	})
}

// EndMock ends the mock data; the fields have what the program set again.
func (project *SceneProject) EndMock() error {
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_scene_project_mock(native, nil, 0)
	})
}

// Dispatch routes one input event to the screen in view and, for a key it
// does not take, to the rules of any screen.
func (project *SceneProject) Dispatch(at uint64, input Input, policy DispatchPolicy) (Dispatch, error) {
	var report Dispatch
	reserved := make([]C.ArgandKeyChord, len(policy.Reserved))
	for index, chord := range policy.Reserved {
		reserved[index] = C.ArgandKeyChord{key: C.uint32_t(chord.Code), modifiers: C.uint32_t(chord.Modifiers)}
	}
	value := input.native(at)
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		var out C.ArgandDispatchResult
		status := C.argand_go_project_dispatch(native, &value, nativeBytes(input.Text), unsafe.SliceData(reserved), C.size_t(len(reserved)),
			C.bool(policy.TraverseFocus), C.bool(policy.Clipboard), &out)
		runtime.KeepAlive(input.Text)
		if status == C.ARGAND_RESULT_OK {
			report = Dispatch{Admitted: true, Reserved: bool(out.reserved), Consumed: bool(out.consumed),
				TextDelivered: bool(out.text_delivered), Copied: bool(out.copied)}
		}
		return status
	})
	return report, err
}

// Copied is what was last copied on the screen in view, or "". A Dispatch
// that says Copied has just changed it.
func (project *SceneProject) Copied() (string, error) {
	var text string
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		text = goText(C.argand_scene_project_copied(native))
		return C.ARGAND_RESULT_OK
	})
	return text, err
}

// SetClock says what a clock in the live data shows at the project's time
// zero: Unix time, and local time minus UTC, both in seconds. Until it is said
// that is midnight of 1 January 1970.
func (project *SceneProject) SetClock(wallSeconds int64, utcOffsetSeconds int32) error {
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_scene_project_set_clock(native, C.int64_t(wallSeconds), C.int32_t(utcOffsetSeconds))
	})
}

// SetCellPixels says how many pixels a cell has where the project is shown,
// for the pictures on every screen.
func (project *SceneProject) SetCellPixels(cell Size) error {
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_scene_project_set_cell_pixels(native, cell.native())
	})
}

// TakePressedKey returns the key that a press of a hint, as "n next", has made on any of the screens, to be given to
// Dispatch (Tree.TakePressedKey).
func (project *SceneProject) TakePressedKey() (Input, bool, error) {
	var key C.ArgandKeyInput
	var text C.ArgandByteView
	var input Input
	var ok bool
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		if ok = bool(C.argand_scene_project_take_pressed_key(native, &key, &text)); ok {
			input = pressedInput(key, text)
		}
		return C.ARGAND_RESULT_OK
	})
	return input, ok, err
}

// SetFingerSize is Tree.SetFingerSize for every screen.
func (project *SceneProject) SetFingerSize(cells Size) error {
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_scene_project_set_finger_size(native, cells.native())
	})
}

// Script says what happens at which time, a line each, such as
// "at 1200 key b" (docs/PROJECTS.md, "The same cells, twice"). A line is done
// in the first Advance that reaches its time, before that frame; the very
// first Advance does none. An error names the line, and changes nothing.
func (project *SceneProject) Script(text string) error {
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		view := C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.StringData(text))), count: C.size_t(len(text))}
		status := C.argand_scene_project_script(native, view)
		runtime.KeepAlive(text)
		return status
	})
}

// ScriptDump is the file the script wants the frame written to, and false
// when it wants none now. Ask after every Render until it is false: the lines
// after a dump wait for it.
func (project *SceneProject) ScriptDump() (string, bool, error) {
	var path string
	var present C.bool
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		var out C.ArgandByteView
		status := C.argand_scene_project_script_dump(native, &out, &present)
		path = goText(out)
		return status
	})
	return path, bool(present), err
}

// ScriptLeft is how many lines of the script are still to come.
func (project *SceneProject) ScriptLeft() (int, error) {
	var left int
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		left = int(C.argand_scene_project_script_left(native))
		return C.ARGAND_RESULT_OK
	})
	return left, err
}

// Advance runs the project up to now, in microseconds. A rule that is refused
// stops nothing else; the frame is finished and the refusal returned.
func (project *SceneProject) Advance(now uint64, motion Motion) error {
	return project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_scene_project_advance(native, C.ArgandTimeUs(now), C.ArgandMotionPolicy(motion))
	})
}

// Generation draws the frame and says which it is: the same number as before
// when nothing changed.
func (project *SceneProject) Generation() (uint64, error) {
	var generation C.uint64_t
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_go_project_render(native, nil, &generation)
	})
	return uint64(generation), err
}

// Render returns the frame at the document's size, as one of its own that
// Close releases, and its generation.
func (project *SceneProject) Render() (*OffscreenFrame, uint64, error) {
	state := &offscreenState{}
	var generation C.uint64_t
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		return C.argand_go_project_render(native, &state.native, &generation)
	})
	if err != nil {
		return nil, 0, err
	}
	return &OffscreenFrame{state: state}, uint64(generation), nil
}

// NextEvent is the next thing that happened, and false when there is none.
func (project *SceneProject) NextEvent() (SceneProjectEvent, bool, error) {
	var event SceneProjectEvent
	var present C.bool
	err := project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		var out C.ArgandSceneProjectEvent
		status := C.argand_scene_project_next_event(native, &out, &present)
		if status == C.ARGAND_RESULT_OK && bool(present) {
			event = SceneProjectEvent{Name: goText(out.name), Screen: goText(out.screen), Payload: goText(out.payload),
				Value: float64(out.value), At: uint64(out.at), Dropped: uint64(out.dropped)}
		}
		return status
	})
	return event, bool(present), err
}

func goText(view C.ArgandByteView) string { return C.GoStringN(view.data, C.int(view.count)) }

// Size is the size of every screen.
func (project *SceneProject) Size() Size {
	var size Size
	_ = project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		size = sizeFromNative(C.argand_scene_project_size(native))
		return C.ARGAND_RESULT_OK
	})
	return size
}

// Time is the project's time in microseconds.
func (project *SceneProject) Time() uint64 {
	var now uint64
	_ = project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		now = uint64(C.argand_scene_project_time(native))
		return C.ARGAND_RESULT_OK
	})
	return now
}

// Screen is the id of the screen in view; during a transition the one that
// arrives.
func (project *SceneProject) Screen() string {
	var screen string
	_ = project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		screen = C.GoString(C.argand_scene_project_screen(native))
		return C.ARGAND_RESULT_OK
	})
	return screen
}

// Mocking is the case of mock data that is on, or "" while there is none.
func (project *SceneProject) Mocking() string {
	var name string
	_ = project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		name = C.GoString(C.argand_scene_project_mocking(native))
		return C.ARGAND_RESULT_OK
	})
	return name
}

// Screens are the ids of all screens, as the document has them.
func (project *SceneProject) Screens() []string {
	var screens []string
	_ = project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		for index := C.size_t(0); index < C.argand_scene_project_screen_count(native); index++ {
			screens = append(screens, C.GoString(C.argand_scene_project_screen_id(native, index)))
		}
		return C.ARGAND_RESULT_OK
	})
	return screens
}

// Moving says whether a transition is on its way.
func (project *SceneProject) Moving() bool {
	moving := false
	_ = project.call(func(native *C.ArgandSceneProject) C.ArgandResult {
		moving = bool(C.argand_scene_project_moving(native))
		return C.ARGAND_RESULT_OK
	})
	return moving
}

// LastError is "where: why" of the last call. After an Advance that succeeded
// it can name a move or a source that was refused.
func (project *SceneProject) LastError() string {
	if project == nil {
		return ""
	}
	project.lock.Lock()
	defer project.lock.Unlock()
	if project.native == nil {
		return ""
	}
	return C.GoString(C.argand_scene_project_error(project.native))
}

// Close releases the project.
func (project *SceneProject) Close() {
	if project == nil {
		return
	}
	project.lock.Lock()
	defer project.lock.Unlock()
	C.argand_scene_project_destroy(project.native)
	project.native = nil
}
