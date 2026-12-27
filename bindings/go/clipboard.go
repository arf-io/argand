package argand

/*
#include <argand/clipboard.h>
#include <argand/editor.h>
#include <argand/frame.h>
#include <argand/scene.h>
#include <stdlib.h>
#include <string.h>

typedef struct ArgandGoBytes { char *data; size_t count; } ArgandGoBytes;

static ArgandResult go_collect(void *context, ArgandByteView bytes)
{
    ArgandGoBytes *all = context;
    if (!bytes.count) return ARGAND_RESULT_OK;
    char *grown = realloc(all->data, all->count + bytes.count);
    if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(grown + all->count, bytes.data, bytes.count);
    all->data = grown;
    all->count += bytes.count;
    return ARGAND_RESULT_OK;
}

static ArgandResult go_clipboard_to_terminal(ArgandByteView text, size_t limit, ArgandGoBytes *out, ArgandCopyStatus *status)
{
    return argand_clipboard_to_terminal(text, limit, go_collect, out, status);
}
*/
import "C"

import (
	"io"
	"runtime"
	"unsafe"
)

// ClipboardKey reports what a key asks for: CopyEvent, CutEvent, PasteEvent or SelectAllEvent. Any other key, and every
// release, reports false. A program that reads the terminal itself gives the key to the tree first, and pastes when
// nothing used it.
func ClipboardKey(key KeyInput) (EventKind, bool) {
	native := C.ArgandKeyInput{key: C.uint32_t(key.Code), modifiers: C.uint32_t(key.Modifiers), state: C.ArgandKeyState(key.State), place: C.uint32_t(key.Place)}
	var kind C.ArgandEventKind
	wanted := bool(C.argand_clipboard_key(&native, &kind))
	return EventKind(kind), wanted
}

// CopyStatus says what became of copied text.
type CopyStatus uint32

const (
	CopyNone    CopyStatus = C.ARGAND_COPY_NONE     // Nothing new.
	CopySent    CopyStatus = C.ARGAND_COPY_SENT     // Written to the terminal, which has not yet said whether it takes it.
	CopyTaken   CopyStatus = C.ARGAND_COPY_TAKEN    // Written, and the terminal says that programs may write its clipboard.
	CopyUnsure  CopyStatus = C.ARGAND_COPY_UNSURE   // Written, and the terminal does not say so: it may have dropped it.
	CopyTooLong CopyStatus = C.ARGAND_COPY_TOO_LONG // Longer than the limit: not written.
)

// ClipboardTerminalBytes is the longest text a terminal is sent when no limit is given.
const ClipboardTerminalBytes = C.ARGAND_CLIPBOARD_TERMINAL_BYTES

// CopyToTerminal writes text to a terminal's clipboard with OSC 52, for a program that writes the terminal itself: after
// a dispatch that reports Copied, with what Copied returns. A limit of zero is ClipboardTerminalBytes.
func CopyToTerminal(out io.Writer, text string, limit uint) (CopyStatus, error) {
	var bytes C.ArgandGoBytes
	defer func() { C.free(unsafe.Pointer(bytes.data)) }()
	var status C.ArgandCopyStatus
	err := check(C.go_clipboard_to_terminal(nativeBytes(text), C.size_t(limit), &bytes, &status))
	runtime.KeepAlive(text)
	if err != nil || bytes.count == 0 {
		return CopyStatus(status), err
	}
	_, err = out.Write(unsafe.Slice((*byte)(unsafe.Pointer(bytes.data)), int(bytes.count)))
	return CopyStatus(status), err
}

// Copied returns the text last copied or cut in the tree, "" before the first.
func (tree *Tree) Copied() (string, error) {
	state, err := tree.acquire()
	if err != nil {
		return "", err
	}
	defer state.release()
	return copyBytes(C.argand_tree_copied(state.native))
}

// Copy copies text for the program itself, as a Copy button does. The next dispatch reports it as copied, and so does a
// host that is stepped.
func (tree *Tree) Copy(text string) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	status := C.argand_tree_copy(state.native, nativeBytes(text))
	runtime.KeepAlive(text)
	return state.finish(status)
}

// TakesText reports whether a paste would go into something now.
func (tree *Tree) TakesText() (bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return false, err
	}
	defer state.release()
	takes := bool(C.argand_tree_takes_text(state.native))
	return takes, state.finish(C.ARGAND_RESULT_OK)
}

// Copied returns the text last copied or cut in the scene, "" before the first.
func (scene *Scene) Copied() (string, error) {
	var text string
	var copied error
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		text, copied = copyBytes(C.argand_tree_copied(C.argand_scene_tree(native)))
		return C.ARGAND_RESULT_OK
	})
	if err == nil {
		err = copied
	}
	return text, err
}

// Copy is Tree.Copy for a scene.
func (scene *Scene) Copy(text string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		status := C.argand_tree_copy(C.argand_scene_tree(native), nativeBytes(text))
		runtime.KeepAlive(text)
		return status
	})
}

// TakesText is Tree.TakesText for a scene.
func (scene *Scene) TakesText() (bool, error) {
	var takes bool
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		takes = bool(C.argand_tree_takes_text(C.argand_scene_tree(native)))
		return C.ARGAND_RESULT_OK
	})
	return takes, err
}

// Copy answers a CopyEvent or CutEvent with the text; consume the event too. The dispatch then reports Copied.
func (event *Event) Copy(text string) error {
	if err := event.stageReady(); err != nil {
		return err
	}
	status := C.argand_event_copy(event.native, nativeBytes(text))
	runtime.KeepAlive(text)
	return event.rememberFailure(check(status))
}

// SetPrivate keeps the document's text from being copied or cut, as a password's.
func (editor *Editor) SetPrivate(private bool) error {
	state, err := editor.borrow()
	if err != nil {
		return err
	}
	defer state.mu.Unlock()
	return check(C.argand_editor_set_private(state.native, C.bool(private)))
}

// Private reports whether the document keeps its text from being copied.
func (editor *Editor) Private() (bool, error) {
	state, err := editor.borrow()
	if err != nil {
		return false, err
	}
	defer state.mu.Unlock()
	return bool(C.argand_editor_private(state.native)), nil
}

// LinkRun is cells side by side that lead to one address.
type LinkRun struct {
	At      Point
	Columns uint32
	Address string
}

func linksOf(frame *C.ArgandFrame) ([]LinkRun, error) {
	var runs []LinkRun
	for run := (C.ArgandLinkRun{}); bool(C.argand_frame_next_link(frame, &run)); {
		address, err := copyBytes(run.address)
		if err != nil {
			return nil, err
		}
		runs = append(runs, LinkRun{At: pointFromNative(run.at), Columns: uint32(run.columns), Address: address})
	}
	return runs, nil
}

// Links returns the frame's links in reading order. A host that opens an address should take only the kinds it knows,
// such as https: a program may link what somebody else wrote.
func (frame Frame) Links() ([]LinkRun, error) {
	native, release, err := frame.borrow()
	if err != nil {
		return nil, err
	}
	defer release()
	return linksOf(native)
}

// Links returns the frame's links in reading order.
func (frame SceneFrame) Links() ([]LinkRun, error) {
	var runs []LinkRun
	err := frame.use(func(native *C.ArgandFrame) error {
		var failed error
		runs, failed = linksOf(native)
		return failed
	})
	return runs, err
}
