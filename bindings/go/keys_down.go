package argand

/*
#include <argand/component.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

// HeldKey is a key that is down. Place is where it is: the key that is there on a US keyboard, in lower case, or zero
// when the host does not know.
type HeldKey struct {
	Code, Place uint32
	Since       uint64
}

// KeysDown are the keys that are down, the oldest first.
type KeysDown []HeldKey

// Has reports whether a key is down, by what it types.
func (keys KeysDown) Has(code uint32) bool {
	for _, key := range keys {
		if key.Code == code {
			return true
		}
	}
	return false
}

// HasPlace reports whether a key is down, by where it is. A key whose place nobody said is where it types.
func (keys KeysDown) HasPlace(place uint32) bool {
	for _, key := range keys {
		if key.Place == place || key.Place == 0 && key.Code == place {
			return true
		}
	}
	return false
}

// KeyHold is for a host that has no releases: a key counts as let go when its repeats stop. A keyboard repeats only the
// key that was pressed last. The zero value is off. First is how long the first repeat may take (zero: 700 ms), Next
// how long each one after it (zero: 150 ms), in microseconds.
type KeyHold struct {
	Repeats     bool
	First, Next uint64
}

func keysDown(view C.ArgandKeysView) KeysDown {
	if view.count == 0 {
		return nil
	}
	keys := make(KeysDown, view.count)
	for i, key := range unsafe.Slice(view.keys, int(view.count)) {
		keys[i] = HeldKey{Code: uint32(key.key), Place: uint32(key.place), Since: uint64(key.since)}
	}
	return keys
}

// KeysDown returns the keys that are down. The tree knows them after SetKeyReleases or SetKeyHold, or when a host that
// has releases told it; until then there are none.
func (tree *Tree) KeysDown() (KeysDown, error) {
	state, err := tree.acquire()
	if err != nil {
		return nil, err
	}
	defer state.release()
	return keysDown(C.argand_tree_keys_down(state.native)), nil
}

// SetKeyReleases tells the tree whether every key that is pressed is let go in a later event. A component that loses the
// focus then gets the releases of the keys that are down.
func (tree *Tree) SetKeyReleases(come bool) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_set_key_releases(state.native, C.bool(come)))
}

// KeyReleases reports whether the tree was told that releases come.
func (tree *Tree) KeyReleases() (bool, error) {
	state, err := tree.acquire()
	if err != nil {
		return false, err
	}
	defer state.release()
	return bool(C.argand_tree_key_releases(state.native)), nil
}

// SetKeyHold makes a key count as let go when its repeats stop, for a host that has no releases.
func (tree *Tree) SetKeyHold(hold KeyHold) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_set_key_hold(state.native, C.ArgandKeyHold{repeats: C.bool(hold.Repeats),
		first_us: C.ArgandTimeUs(hold.First), next_us: C.ArgandTimeUs(hold.Next)}))
}

// KeyHold returns what SetKeyHold set.
func (tree *Tree) KeyHold() (KeyHold, error) {
	state, err := tree.acquire()
	if err != nil {
		return KeyHold{}, err
	}
	defer state.release()
	hold := C.argand_tree_key_hold(state.native)
	return KeyHold{Repeats: bool(hold.repeats), First: uint64(hold.first_us), Next: uint64(hold.next_us)}, nil
}

// LetGoKeys lets go of every key now, as when the keyboard goes to another window. The focus stays.
func (tree *Tree) LetGoKeys(at uint64) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_let_go_keys(state.native, C.ArgandTimeUs(at)))
}

// KeysDown returns the keys that are down while a component handles this event.
func (event *Event) KeysDown() (KeysDown, error) {
	if err := event.check(); err != nil {
		return nil, err
	}
	keys := keysDown(C.argand_event_keys_down(event.native))
	runtime.KeepAlive(event)
	return keys, nil
}
