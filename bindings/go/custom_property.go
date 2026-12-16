package argand

/*
#include "bridge.h"
#include <argand/property.h>

extern ArgandResult argandGoPropertyRead(uintptr_t handle, ArgandPropertyId id, ArgandPropertyOutput *out);
extern ArgandResult argandGoPropertyPrepare(uintptr_t handle, ArgandPropertyId id, ArgandValue *value, void **prepared);
extern void argandGoPropertyFinish(uintptr_t handle, ArgandPropertyId id, ArgandValue *value, uintptr_t prepared, bool commit);
extern void argandGoPropertyRelease(uintptr_t handle);

static ArgandResult go_property_read(void *context, ArgandPropertyId id, ArgandPropertyOutput *out)
{
    const void *previous = argand_go_swap_context(NULL);
    const ArgandResult status = argandGoPropertyRead((uintptr_t)context, id, out);
    argand_go_swap_context(previous);
    return status;
}

static ArgandResult go_property_prepare(void *context, ArgandPropertyId id, ArgandValue value, void **prepared)
{
    const void *previous = argand_go_swap_context(NULL);
    const ArgandResult status = argandGoPropertyPrepare((uintptr_t)context, id, &value, prepared);
    argand_go_swap_context(previous);
    return status;
}

static void go_property_finish(void *context, ArgandPropertyId id, ArgandValue value, void *prepared, bool commit)
{
    const void *previous = argand_go_swap_context(NULL);
    argandGoPropertyFinish((uintptr_t)context, id, &value, (uintptr_t)prepared, commit);
    argand_go_swap_context(previous);
}

static void go_property_release(void *context)
{
    argandGoPropertyRelease((uintptr_t)context);
}

static void go_property_prepared_token(void **prepared, uintptr_t handle)
{
    *prepared = (void *)handle;
}

static ArgandResult go_define_properties(ArgandTree *tree, ArgandNodeId node, const ArgandPropertyInfo *info,
                                     size_t count, uintptr_t handle)
{
    const ArgandPropertyProvider provider = {(void *)handle, go_property_read, go_property_prepare,
                                         go_property_finish, go_property_release};
    return argand_tree_define_property_provider(tree, node, info, count, &provider);
}
*/
import "C"

import (
	"runtime/cgo"
	"unsafe"
)

// PropertyInfo describes a declared property in registration order.
type PropertyInfo struct {
	ID           PropertyID
	Kind         PropertyKind
	Writable     bool
	Invalidation Invalidation
}

// PropertyDescriptor supplies a read and optional transaction callbacks.
// Read and Prepare preserve state. Finish commits when commit is true and
// discards prepared resources otherwise. Finish must complete without error.
type PropertyDescriptor struct {
	ID           PropertyID
	Kind         PropertyKind
	Invalidation Invalidation
	Read         func() (PropertyValue, error)
	Prepare      func(value PropertyValue) (any, error)
	Finish       func(value PropertyValue, prepared any, commit bool)
}

type propertyCallbacks struct {
	tree        *treeState
	descriptors map[PropertyID]PropertyDescriptor
}

func (callbacks *propertyCallbacks) invoke(phase string, work func() error) (status C.ArgandResult) {
	defer func() {
		if cause := recover(); cause != nil {
			callbacks.tree.recordCallbackFailure(phase, &PanicError{Value: cause})
			status = C.ARGAND_RESULT_CALLBACK_FAILED
		}
	}()
	if err := work(); err != nil {
		callbacks.tree.recordCallbackFailure(phase, err)
		return callbackResult(err)
	}
	return C.ARGAND_RESULT_OK
}

//export argandGoPropertyRead
func argandGoPropertyRead(handle C.uintptr_t, id C.ArgandPropertyId, out *C.ArgandPropertyOutput) C.ArgandResult {
	callbacks := cgo.Handle(handle).Value().(*propertyCallbacks)
	return callbacks.invoke("propertyRead", func() error {
		value, err := callbacks.descriptors[PropertyID(id)].Read()
		if err != nil {
			return err
		}
		var arena RawArena
		defer arena.close()
		var native C.ArgandValue
		if err = value.writeNative(&arena, &native); err != nil {
			return err
		}
		return check(C.argand_property_output_set(out, native))
	})
}

//export argandGoPropertyPrepare
func argandGoPropertyPrepare(handle C.uintptr_t, id C.ArgandPropertyId, value *C.ArgandValue, out *unsafe.Pointer) C.ArgandResult {
	callbacks := cgo.Handle(handle).Value().(*propertyCallbacks)
	prepare := callbacks.descriptors[PropertyID(id)].Prepare
	if prepare == nil {
		return C.ARGAND_RESULT_OK
	}
	return callbacks.invoke("propertyPrepare", func() error {
		input, err := propertyFromNative(value)
		if err != nil {
			return err
		}
		prepared, err := prepare(input)
		if err == nil && prepared != nil {
			C.go_property_prepared_token(out, C.uintptr_t(cgo.NewHandle(prepared)))
		}
		return err
	})
}

//export argandGoPropertyFinish
func argandGoPropertyFinish(handle C.uintptr_t, id C.ArgandPropertyId, value *C.ArgandValue, prepared C.uintptr_t, commit C.bool) {
	callbacks := cgo.Handle(handle).Value().(*propertyCallbacks)
	callbacks.invoke("propertyFinish", func() error {
		var resource any
		if prepared != 0 {
			token := cgo.Handle(prepared)
			defer token.Delete()
			resource = token.Value()
		}
		input, err := propertyFromNative(value)
		if err != nil {
			return err
		}
		callbacks.descriptors[PropertyID(id)].Finish(input, resource, bool(commit))
		return nil
	})
}

//export argandGoPropertyRelease
func argandGoPropertyRelease(handle C.uintptr_t) {
	cgo.Handle(handle).Delete()
}

// DefineProperties installs one descriptor table on the mount. The tree
// owns the callbacks after successful registration. A nil Finish declares
// a read-only property.
func (tree *Tree) DefineProperties(node Node, descriptors []PropertyDescriptor) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	id, err := state.reference(node)
	if err != nil {
		return err
	}
	var arena RawArena
	defer arena.close()
	info, err := nativeSlice[C.ArgandPropertyInfo](&arena, len(descriptors))
	if err != nil {
		return err
	}
	owned := &propertyCallbacks{tree: state, descriptors: make(map[PropertyID]PropertyDescriptor, len(info))}
	for index, descriptor := range descriptors {
		if descriptor.Read == nil || (descriptor.Prepare != nil && descriptor.Finish == nil) {
			return InvalidArgument
		}
		info[index] = C.ArgandPropertyInfo{id: C.ArgandPropertyId(descriptor.ID), kind: C.ArgandValueKind(descriptor.Kind),
			writable: C.bool(descriptor.Finish != nil), invalidation: C.ArgandInvalidation(descriptor.Invalidation)}
		owned.descriptors[descriptor.ID] = descriptor
	}
	handle := cgo.NewHandle(owned)
	err = check(C.go_define_properties(state.native, id, unsafe.SliceData(info), C.size_t(len(info)), C.uintptr_t(handle)))
	if err != nil {
		handle.Delete()
	}
	return err
}

// Properties returns the declared metadata for a stock or custom mount.
func (tree *Tree) Properties(node Node) ([]PropertyInfo, error) {
	var result []PropertyInfo
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var count C.size_t
		if status := C.argand_tree_property_count(native, id, &count); status != C.ARGAND_RESULT_OK {
			return status
		}
		if uint64(count) > uint64(^uint(0)>>1) {
			return C.ARGAND_RESULT_OUT_OF_RANGE
		}
		result = make([]PropertyInfo, int(count))
		for index := range result {
			var info C.ArgandPropertyInfo
			if status := C.argand_tree_property_at(native, id, C.size_t(index), &info); status != C.ARGAND_RESULT_OK {
				return status
			}
			result[index] = PropertyInfo{ID: PropertyID(info.id), Kind: PropertyKind(info.kind),
				Writable: bool(info.writable), Invalidation: Invalidation(info.invalidation)}
		}
		return C.ARGAND_RESULT_OK
	})
	if err != nil {
		return nil, err
	}
	return result, nil
}
