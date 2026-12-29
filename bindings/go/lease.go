package argand

/*
#include <argand/component.h>
*/
import "C"

import (
	"runtime/cgo"
)

// callbackOwner receives the failures of Go callbacks that native code runs
// on behalf of a tree or scene, and owns the scratch memory those callbacks
// hand back to native code (replacement glyph bytes) until the native call
// that ran them returns.
type callbackOwner interface {
	recordCallbackFailure(phase string, cause error)
	callbackScratch() *RawArena
}

func (state *treeState) callbackScratch() *RawArena { return &state.scratch }

// lease keeps Go callbacks and native records that a node borrows by
// pointer alive until the node drops them: the next configuration that
// replaces them, the node's removal or the tree's destruction.
type lease struct {
	handles  []cgo.Handle
	arena    RawArena
	releases []func()
}

func (held *lease) handle(value any) cgo.Handle {
	handle := cgo.NewHandle(value)
	held.handles = append(held.handles, handle)
	return handle
}

// storage returns the lease's arena with failures reported to the tree.
func (held *lease) storage(state *treeState) *RawArena {
	held.arena.owner = state
	return &held.arena
}

func (held *lease) release() {
	if held == nil {
		return
	}
	for _, handle := range held.handles {
		handle.Delete()
	}
	held.handles = nil
	held.arena.close()
	for _, release := range held.releases {
		release()
	}
	held.releases = nil
}

type leaseSlot uint8

const (
	leasePaintHook leaseSlot = iota
	leaseOptions
	leaseFocusReveal
)

type leaseKey struct {
	node C.ArgandNodeId
	slot leaseSlot
}

// keep replaces the lease a node holds in one slot after a successful native
// call. A nil lease clears the slot.
func (state *treeState) keep(node C.ArgandNodeId, slot leaseSlot, held *lease) {
	key := leaseKey{node, slot}
	state.leases[key].release()
	if held == nil || (len(held.handles) == 0 && len(held.arena.allocations) == 0 && len(held.arena.handles) == 0 &&
		len(held.releases) == 0) {
		held.release()
		delete(state.leases, key)
		return
	}
	if state.leases == nil {
		state.leases = make(map[leaseKey]*lease)
	}
	state.leases[key] = held
}

func (state *treeState) pruneLeases() {
	for key, held := range state.leases {
		// A scene restore replaces its tree; nodes of the old one are gone.
		if state.native != nil && key.node.tree == state.native {
			var geometry C.ArgandNodeGeometry
			if C.argand_tree_geometry(state.native, key.node, &geometry) != C.ARGAND_RESULT_STALE_REFERENCE {
				continue
			}
		}
		held.release()
		delete(state.leases, key)
	}
}

// mountLeased mounts a stock node whose options borrow callbacks or native
// records. build fills the lease; the lease follows the new node on success.
func (tree *Tree) mountLeased(parent Node, mount func(*C.ArgandTree, C.ArgandNodeId, *C.ArgandNodeId, *lease) C.ArgandResult) (Node, error) {
	held := &lease{}
	kept := false
	node, err := tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		status := mount(native, parent, out, held)
		if status == C.ARGAND_RESULT_OK {
			kept = true
			tree.state.keep(*out, leaseOptions, held)
		}
		return status
	})
	if !kept {
		held.release()
	}
	return node, err
}

// setLeased replaces a node's options and the callbacks they borrow.
func (tree *Tree) setLeased(node Node, set func(*C.ArgandTree, C.ArgandNodeId, *lease) C.ArgandResult) error {
	held := &lease{}
	succeeded := false
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		status := set(native, id, held)
		if status == C.ARGAND_RESULT_OK {
			succeeded = true
			tree.state.keep(id, leaseOptions, held)
		}
		return status
	})
	if !succeeded {
		held.release()
	}
	return err
}

// callbackTarget is the handle value a native callback receives.
type callbackTarget struct {
	owner callbackOwner
	tree  *treeState
	phase string
	call  any
}

// run invokes a Go callback, recording its error or panic with the owner.
func (target *callbackTarget) run(call func() error) (status C.ArgandResult) {
	defer func() {
		if cause := recover(); cause != nil {
			target.owner.recordCallbackFailure(target.phase, &PanicError{Value: cause})
			status = C.ARGAND_RESULT_CALLBACK_FAILED
		}
	}()
	if err := call(); err != nil {
		target.owner.recordCallbackFailure(target.phase, err)
		return callbackResult(err)
	}
	return C.ARGAND_RESULT_OK
}

func callbackFrom(handle C.uintptr_t) *callbackTarget {
	return cgo.Handle(handle).Value().(*callbackTarget)
}
