// Package argand hosts native Argand components from Go.
package argand

/*
#include <argand/abi.h>
#include <argand/text.h>
*/
import "C"

import (
	"fmt"
	"unsafe"
)

// Result preserves a native Argand status.
type Result int32

const (
	OK                    Result = C.ARGAND_RESULT_OK
	InvalidArgument       Result = C.ARGAND_RESULT_INVALID_ARGUMENT
	OutOfRange            Result = C.ARGAND_RESULT_OUT_OF_RANGE
	AllocationFailed      Result = C.ARGAND_RESULT_ALLOCATION_FAILED
	InsufficientBuffer    Result = C.ARGAND_RESULT_INSUFFICIENT_BUFFER
	StaleReference        Result = C.ARGAND_RESULT_STALE_REFERENCE
	WrongPhase            Result = C.ARGAND_RESULT_WRONG_PHASE
	UnsupportedCapability Result = C.ARGAND_RESULT_UNSUPPORTED_CAPABILITY
	TransportFailed       Result = C.ARGAND_RESULT_TRANSPORT_FAILED
	CallbackFailed        Result = C.ARGAND_RESULT_CALLBACK_FAILED
)

func (result Result) Error() string {
	name := C.argand_result_name(C.int32_t(result))
	if name == nil {
		return fmt.Sprintf("unknown Argand result (%d)", result)
	}
	return C.GoString(name)
}

func check(value C.ArgandResult) error {
	if value == C.ARGAND_RESULT_OK {
		return nil
	}
	return Result(value)
}

// ABIVersion reports the version of the linked native library.
func ABIVersion() uint32 { return uint32(C.argand_abi_version()) }

func ensureABI() error {
	if ABIVersion() != C.ARGAND_ABI_VERSION {
		return UnsupportedCapability
	}
	return nil
}

// UnicodeVersion reports the Unicode data version used by the native library.
func UnicodeVersion() string { return C.GoString(C.argand_unicode_version()) }

func nativeBytes(value string) C.ArgandByteView {
	return C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.StringData(value))), count: C.size_t(len(value))}
}

func copyBytes(view C.ArgandByteView) (string, error) {
	if view.count == 0 {
		return "", nil
	}
	if uint64(view.count) > uint64(^uint(0)>>1) {
		return "", OutOfRange
	}
	return string(unsafe.Slice((*byte)(unsafe.Pointer(view.data)), int(view.count))), nil
}
