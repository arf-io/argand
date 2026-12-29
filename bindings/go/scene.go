package argand

/*
#include <stdlib.h>
#include "bridge.h"
#include <argand/json.h>
#include <argand/scene.h>

extern ArgandResult argandGoSceneApply(uintptr_t handle, ArgandSceneContext *context, ArgandSceneArgs *args, bool check);

static ArgandResult go_scene_check(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    return argandGoSceneApply((uintptr_t)user, context, (ArgandSceneArgs *)args, true);
}

static ArgandResult go_scene_apply(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    return argandGoSceneApply((uintptr_t)user, context, (ArgandSceneArgs *)args, false);
}

static void go_scene_op_callbacks(ArgandSceneOp *op, uintptr_t handle, bool check)
{
    op->apply = go_scene_apply;
    op->check = check ? go_scene_check : NULL;
    op->user = (void *)handle;
}

extern ArgandResult argandGoDigitsInk(uintptr_t handle, ArgandDigitsSegment segment, ArgandRgba *color);

static ArgandResult go_scene_digits_ink(void *user, ArgandDigitsSegment segment, ArgandRgba *color)
{
    return argandGoDigitsInk((uintptr_t)user, segment, color);
}

static ArgandDigitsInk go_digits_ink_record(uintptr_t handle, ArgandTimeUs repaint_us)
{
    return (ArgandDigitsInk){.color = go_scene_digits_ink, .user = (void *)handle, .repaint_us = repaint_us};
}

static ArgandResult go_scene_write(ArgandScene *scene, int which, ArgandJsonWriter *out)
{
    switch (which) {
    case 0: return argand_scene_info(scene, out);
    case 1: return argand_scene_help(scene, out);
    case 3: return argand_scene_blank(scene, out);
    default: return argand_scene_snapshot(scene, out);
    }
}
*/
import "C"

import (
	"runtime"
	"sync/atomic"
	"unsafe"
)

// SceneOptions bound a scene. Zero members select the stock limits: 120 value
// steps per second, 64 values, 32 triggers, 32 schedules, 64 undelivered
// events, 4096 elements, 32 style rules and 256 resources. A nonzero
// AdvanceChunkSteps commits an advance every that many steps.
type SceneOptions struct {
	StepsPerSecond                                 uint32
	Values, Triggers, Schedules, Intents, Elements uint32
	StyleRules, AdvanceChunkSteps, Resources       uint32
	Packs                                          PackLimits
	// The longest value path, its end included; 1024 when zero.
	StorePathBytes uint64
	// The longest id of an element or a resource, its end included; 256 when zero.
	IDBytes uint32
}

// PackLimits say what a component pack may be. Zero members are stock: a
// document of 16 MiB, 2^21 tokens and a depth of 40; 1024 components; 1000
// columns and rows for a component; a chain of 64 components made one from
// another; names of 255 bytes.
type PackLimits struct {
	DocumentBytes, DocumentTokens uint64
	DocumentDepth                 uint32
	Components, Size, Chain       uint32
	Names                         uint32
}

// Scene is a retained scene driven by JSON commands. It owns its tree, value
// store, triggers, schedules and elements. Every command is one transaction:
// a failure changes nothing observable and SceneError explains it. Close it
// when done. Concurrent or reentrant calls report WrongPhase.
type Scene struct {
	locked    atomic.Bool
	native    *C.ArgandScene
	tree      *treeState
	ops       map[string]*lease
	callbacks map[string]*lease
	failures  []CallbackFailure
	scratch   RawArena
	revision  uint64
	painter   interface{ letGo() } // what draws its shaders and models
}

func (scene *Scene) recordCallbackFailure(phase string, cause error) {
	scene.failures = append(scene.failures, CallbackFailure{Phase: phase, Cause: cause})
}

func (scene *Scene) callbackScratch() *RawArena { return &scene.scratch }

// SceneError is a refused command, advance or restore: the native status and
// the scene's "where: why" message.
type SceneError struct {
	Status  Result
	Message string
}

func (failure *SceneError) Error() string {
	if failure.Message == "" {
		return failure.Status.Error()
	}
	return failure.Message
}

func (failure *SceneError) Unwrap() error { return failure.Status }

// NewScene creates a scene with the value layer, every stock component of the
// linked libraries and the resources they consume registered.
func NewScene(options *SceneOptions) (*Scene, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var native *C.ArgandSceneOptions
	if options != nil {
		native = &C.ArgandSceneOptions{steps_per_second: C.uint32_t(options.StepsPerSecond),
			values: C.uint32_t(options.Values), triggers: C.uint32_t(options.Triggers),
			schedules: C.uint32_t(options.Schedules), intents: C.uint32_t(options.Intents),
			elements: C.uint32_t(options.Elements), style_rules: C.uint32_t(options.StyleRules),
			advance_chunk_steps: C.uint32_t(options.AdvanceChunkSteps), resources: C.uint32_t(options.Resources),
			packs: C.ArgandPackLimits{document: C.ArgandJsonLimits{bytes: C.size_t(options.Packs.DocumentBytes),
				tokens: C.size_t(options.Packs.DocumentTokens), depth: C.uint32_t(options.Packs.DocumentDepth)},
				components: C.uint32_t(options.Packs.Components), size: C.uint32_t(options.Packs.Size), chain: C.uint32_t(options.Packs.Chain),
				names: C.uint32_t(options.Packs.Names)},
			store:    C.ArgandStoreOptions{path_bytes: C.size_t(options.StorePathBytes)},
			id_bytes: C.uint32_t(options.IDBytes)}
	}
	scene := &Scene{tree: &treeState{borrowed: true}, ops: map[string]*lease{}, callbacks: map[string]*lease{}}
	if err := check(C.argand_scene_create(nil, native, &scene.native)); err != nil {
		return nil, err
	}
	for _, register := range sceneRegistrations() {
		if err := check(register(scene.native)); err != nil {
			C.argand_scene_destroy(scene.native)
			return nil, err
		}
	}
	return scene, nil
}

// sceneRegistrations lists the stock vocabularies of the linked libraries.
func sceneRegistrations() []func(*C.ArgandScene) C.ArgandResult {
	registrations := []func(*C.ArgandScene) C.ArgandResult{
		func(scene *C.ArgandScene) C.ArgandResult { return C.argand_scene_register_stock(scene) },
	}
	return append(registrations, optionalSceneRegistrations...)
}

var optionalSceneRegistrations []func(*C.ArgandScene) C.ArgandResult

func (scene *Scene) acquire() error {
	if scene == nil {
		return StaleReference
	}
	if !scene.locked.CompareAndSwap(false, true) {
		return WrongPhase
	}
	if scene.native == nil {
		scene.locked.Store(false)
		return StaleReference
	}
	scene.tree.native = C.argand_scene_tree(scene.native)
	return nil
}

func (scene *Scene) finish(status C.ArgandResult) error {
	scene.scratch.close()
	scene.scratch = RawArena{}
	scene.tree.native = C.argand_scene_tree(scene.native)
	scene.tree.pruneLeases()
	var err error
	if status != C.ARGAND_RESULT_OK {
		err = &SceneError{Status: Result(status), Message: C.GoString(C.argand_scene_error(scene.native))}
	}
	if len(scene.failures) != 0 {
		err = &CallError{Native: err, Callbacks: scene.failures}
		scene.failures = nil
	}
	scene.locked.Store(false)
	return err
}

func (scene *Scene) call(operation func(*C.ArgandScene) C.ArgandResult) error {
	if err := scene.acquire(); err != nil {
		return err
	}
	return scene.finish(operation(scene.native))
}

// Close destroys the scene, its tree and every registration.
func (scene *Scene) Close() error {
	if err := scene.acquire(); err != nil {
		if err == StaleReference {
			return nil
		}
		return err
	}
	C.argand_scene_destroy(scene.native)
	scene.native = nil
	if scene.painter != nil {
		scene.painter.letGo()
		scene.painter = nil
	}
	scene.tree.native = nil
	scene.tree.pruneLeases()
	scene.tree.postProcess.release()
	scene.tree.postProcess = nil
	scene.tree.showThrough(nil)
	for name, held := range scene.ops {
		held.release()
		delete(scene.ops, name)
	}
	for name, held := range scene.callbacks {
		held.release()
		delete(scene.callbacks, name)
	}
	scene.scratch.close()
	scene.locked.Store(false)
	return nil
}

// Command runs one command object, or an array of them, as one transaction.
func (scene *Scene) Command(json string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		status := C.argand_scene_command(native, nativeBytes(json))
		runtime.KeepAlive(json)
		return status
	})
}

// Advance runs value steps up to now, then ticks the tree. Time is monotonic.
func (scene *Scene) Advance(now uint64, motion Motion) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		return C.argand_scene_advance(native, C.ArgandTimeUs(now), C.ArgandMotionPolicy(motion))
	})
}

// Time reports the scene clock in microseconds.
func (scene *Scene) Time() (uint64, error) {
	var now C.ArgandTimeUs
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		now = C.argand_scene_time(native)
		return C.ARGAND_RESULT_OK
	})
	return uint64(now), err
}

// NextUpdate says when the scene has to be advanced and rendered next: when something in it moves, or a scheduled command
// falls due. A host may sleep until then, or until a command or an input comes.
func (scene *Scene) NextUpdate() (Deadline, error) {
	var next C.ArgandDeadline
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		next = C.argand_scene_next_update(native)
		return C.ARGAND_RESULT_OK
	})
	return Deadline{Scheduled: bool(next.scheduled), At: uint64(next.at)}, err
}

// SceneFrame reads the cells of one rendering until the next Render,
// Restore or Close.
type SceneFrame struct {
	scene    *Scene
	revision uint64
	native   *C.ArgandFrame
}

// Render publishes the scene's tree at size.
func (scene *Scene) Render(size Size) (SceneFrame, error) {
	var out *C.ArgandFrame
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var frame *C.ArgandFrame
		status := C.argand_scene_render(native, size.native(), &frame)
		if status == C.ARGAND_RESULT_OK {
			scene.revision++
			out = frame
		}
		return status
	})
	if err != nil {
		return SceneFrame{}, err
	}
	return SceneFrame{scene: scene, revision: scene.revision, native: out}, nil
}

// Frame returns the same frame for everything that takes a Frame: to compose it into another one, to look for its
// pictures, or to show it with an ANSIDiff. It expires with the next Render.
func (frame SceneFrame) Frame() Frame { return Frame{scene: frame} }

func (scene *Scene) release() { scene.locked.Store(false) }

// current is the native frame while no other was rendered. The caller holds the scene.
func (frame SceneFrame) current() (*C.ArgandFrame, error) {
	if frame.revision != frame.scene.revision {
		return nil, StaleReference
	}
	return frame.native, nil
}

func (frame SceneFrame) use(read func(*C.ArgandFrame) error) error {
	scene := frame.scene
	if err := scene.acquire(); err != nil {
		return err
	}
	defer scene.release()
	native, err := frame.current()
	if err != nil {
		return err
	}
	return read(native)
}

func (frame SceneFrame) Size() (Size, error) {
	var size Size
	err := frame.use(func(native *C.ArgandFrame) error {
		size = sizeFromNative(C.argand_frame_size(native))
		return nil
	})
	return size, err
}

func (frame SceneFrame) Cell(at Point) (Cell, error) {
	var cell Cell
	err := frame.use(func(native *C.ArgandFrame) error {
		var out C.ArgandCellView
		if err := check(C.argand_frame_cell(native, at.native(), &out)); err != nil {
			return err
		}
		var err error
		cell, err = cellFromNative(out)
		return err
	})
	return cell, err
}

// Dispatch routes one input event through the tree and turns the intents it
// raised into scene events.
func (scene *Scene) Dispatch(at uint64, input Input, policy DispatchPolicy) error {
	_, err := scene.DispatchReport(at, input, policy)
	return err
}

// DispatchReport is Dispatch, and says what became of the input. Target is the zero Node: a scene's elements have
// names.
func (scene *Scene) DispatchReport(at uint64, input Input, policy DispatchPolicy) (Dispatch, error) {
	var report Dispatch
	reserved := make([]C.ArgandKeyChord, len(policy.Reserved))
	for index, chord := range policy.Reserved {
		reserved[index] = C.ArgandKeyChord{key: C.uint32_t(chord.Code), modifiers: C.uint32_t(chord.Modifiers)}
	}
	value := input.native(at)
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var out C.ArgandDispatchResult
		status := C.argand_go_scene_dispatch(native, &value, nativeBytes(input.Text), unsafe.SliceData(reserved),
			C.size_t(len(reserved)), C.bool(policy.TraverseFocus), C.bool(policy.Clipboard), &out)
		runtime.KeepAlive(input.Text)
		if status == C.ARGAND_RESULT_OK {
			report = Dispatch{Admitted: true, Reserved: bool(out.reserved), Consumed: bool(out.consumed),
				TextDelivered: bool(out.text_delivered), Copied: bool(out.copied)}
		}
		return status
	})
	return report, err
}

func (scene *Scene) write(which C.int) (string, error) {
	var text string
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var writer *C.ArgandJsonWriter
		if status := C.argand_json_writer_create(nil, 0, &writer); status != C.ARGAND_RESULT_OK {
			return status
		}
		defer C.argand_json_writer_destroy(writer)
		status := C.go_scene_write(native, which, writer)
		if status == C.ARGAND_RESULT_OK {
			status = C.argand_json_writer_status(writer)
		}
		if status == C.ARGAND_RESULT_OK {
			text, _ = copyBytes(C.argand_json_writer_view(writer))
		}
		return status
	})
	return text, err
}

// Info describes elements, values, triggers, intents and pending schedules.
func (scene *Scene) Info() (string, error) { return scene.write(0) }

// Help lists every registered op with its fields and every named callback.
func (scene *Scene) Help() (string, error) { return scene.write(1) }

// Blank lists the parts that the scene has and its last picture does not show,
// as a JSON list of id, op, why ("no-room" or "nothing-drawn") and bounds
// ([column, row, columns, rows]). Render first.
func (scene *Scene) Blank() (string, error) { return scene.write(3) }

// Snapshot captures the whole model and runtime state.
func (scene *Scene) Snapshot() (string, error) { return scene.write(2) }

// Restore replaces the scene with a snapshot in a new tree, or fails and
// leaves it unchanged. Restoring an earlier snapshot is how time goes back.
func (scene *Scene) Restore(snapshot string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		status := C.argand_scene_restore(native, nativeBytes(snapshot))
		runtime.KeepAlive(snapshot)
		if status == C.ARGAND_RESULT_OK {
			scene.revision++
		}
		return status
	})
}

// RegisterPack reads a component pack (docs/PACKS.md, argand.pack.v1) and
// keeps it: the place op then makes its components by name. A pack of the
// same name is replaced. Packs are vocabulary: snapshots never hold them.
func (scene *Scene) RegisterPack(pack string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		status := C.argand_scene_register_pack(native, nativeBytes(pack))
		runtime.KeepAlive(pack)
		return status
	})
}

// PackPut puts one component (JSON, as a pack of format 2 holds it) into the
// pack of that name, in place of one of the same name; the pack is made when
// there is none. A refusal changes no pack.
func (scene *Scene) PackPut(pack, component string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		name := C.CString(pack)
		defer C.free(unsafe.Pointer(name))
		status := C.argand_scene_pack_put(native, name, nativeBytes(component))
		runtime.KeepAlive(component)
		return status
	})
}

// PackRemove takes one component out of a pack; a pack left with none is
// unregistered.
func (scene *Scene) PackRemove(pack, component string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		name, which := C.CString(pack), C.CString(component)
		defer C.free(unsafe.Pointer(name))
		defer C.free(unsafe.Pointer(which))
		return C.argand_scene_pack_remove(native, name, which)
	})
}

// PackWrite writes a pack's document, to keep in a file and register another
// day.
func (scene *Scene) PackWrite(pack string) (string, error) {
	var text string
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var writer *C.ArgandJsonWriter
		if status := C.argand_json_writer_create(nil, 0, &writer); status != C.ARGAND_RESULT_OK {
			return status
		}
		defer C.argand_json_writer_destroy(writer)
		name := C.CString(pack)
		defer C.free(unsafe.Pointer(name))
		status := C.argand_scene_pack_write(native, name, writer)
		if status == C.ARGAND_RESULT_OK {
			text, _ = copyBytes(C.argand_json_writer_view(writer))
		}
		return status
	})
	return text, err
}

// MakeComponent writes a component made from an element of the scene and
// what is inside it (docs/PACKS.md), ready for PackPut.
func (scene *Scene) MakeComponent(request string) (string, error) {
	var text string
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var writer *C.ArgandJsonWriter
		if status := C.argand_json_writer_create(nil, 0, &writer); status != C.ARGAND_RESULT_OK {
			return status
		}
		defer C.argand_json_writer_destroy(writer)
		status := C.argand_scene_make_component(native, nativeBytes(request), writer)
		runtime.KeepAlive(request)
		if status == C.ARGAND_RESULT_OK {
			text, _ = copyBytes(C.argand_json_writer_view(writer))
		}
		return status
	})
	return text, err
}

// UnregisterPack forgets a pack; what was placed from it stays.
func (scene *Scene) UnregisterPack(name string) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		text := C.CString(name)
		defer C.free(unsafe.Pointer(text))
		return C.argand_scene_unregister_pack(native, text)
	})
}

// Expand writes what a place request would run, without running it: the
// component's commands with its tokens replaced, its hidden parts, its rules
// and, with targetOp, the fields it merges into a target.
func (scene *Scene) Expand(request string) (string, error) {
	var text string
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var writer *C.ArgandJsonWriter
		if status := C.argand_json_writer_create(nil, 0, &writer); status != C.ARGAND_RESULT_OK {
			return status
		}
		defer C.argand_json_writer_destroy(writer)
		status := C.argand_scene_expand(native, nativeBytes(request), writer)
		runtime.KeepAlive(request)
		if status == C.ARGAND_RESULT_OK {
			text, _ = copyBytes(C.argand_json_writer_view(writer))
		}
		return status
	})
	return text, err
}

// Import reads the scene commands in the source of a program in C, Rust,
// Go, Python or TypeScript (chosen by the extension of name) without
// running it, as JSON: the commands with their lines, live data, packs, an
// Argand Stage project carried in comments, and each part the import could not
// read or took a value for, by line. A refusal says why in LastError.
func (scene *Scene) Import(name, source string) (string, error) {
	var text string
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		var writer *C.ArgandJsonWriter
		if status := C.argand_json_writer_create(nil, 0, &writer); status != C.ARGAND_RESULT_OK {
			return status
		}
		defer C.argand_json_writer_destroy(writer)
		file := C.CString(name)
		defer C.free(unsafe.Pointer(file))
		status := C.argand_scene_import(native, file, nativeBytes(source), writer)
		runtime.KeepAlive(source)
		if status == C.ARGAND_RESULT_OK {
			text, _ = copyBytes(C.argand_json_writer_view(writer))
		}
		return status
	})
	return text, err
}

// LastError is the "where: why" of the last failure, or "" after success.
func (scene *Scene) LastError() string {
	if scene.acquire() != nil {
		return ""
	}
	defer scene.locked.Store(false)
	return C.GoString(C.argand_scene_error(scene.native))
}

// SceneType is the type of one op field.
type SceneType uint32

const (
	SceneNumber     SceneType = C.ARGAND_SCENE_NUMBER
	SceneInteger    SceneType = C.ARGAND_SCENE_INTEGER
	SceneBoolean    SceneType = C.ARGAND_SCENE_BOOLEAN
	SceneString     SceneType = C.ARGAND_SCENE_STRING
	SceneChoice     SceneType = C.ARGAND_SCENE_CHOICE
	SceneColor      SceneType = C.ARGAND_SCENE_COLOR
	SceneGlyph      SceneType = C.ARGAND_SCENE_GLYPH
	SceneElement    SceneType = C.ARGAND_SCENE_ELEMENT
	ScenePath       SceneType = C.ARGAND_SCENE_PATH
	SceneJSON       SceneType = C.ARGAND_SCENE_JSON
	SceneObject     SceneType = C.ARGAND_SCENE_OBJECT
	SceneExpression SceneType = C.ARGAND_SCENE_EXPRESSION
	SceneCondition  SceneType = C.ARGAND_SCENE_CONDITION
	SceneCommand    SceneType = C.ARGAND_SCENE_COMMAND
	SceneCallbackID SceneType = C.ARGAND_SCENE_CALLBACK
	SceneMap        SceneType = C.ARGAND_SCENE_MAP
	SceneTuple      SceneType = C.ARGAND_SCENE_TUPLE
	SceneResource   SceneType = C.ARGAND_SCENE_RESOURCE
)

// Field flags.
const (
	SceneRequired uint32 = C.ARGAND_SCENE_REQUIRED
	SceneList     uint32 = C.ARGAND_SCENE_LIST
	SceneDynamic  uint32 = C.ARGAND_SCENE_DYNAMIC
	SceneNullable uint32 = C.ARGAND_SCENE_NULLABLE
	SceneBounded  uint32 = C.ARGAND_SCENE_BOUNDED
)

// SceneField describes one validated field of an op. Fallback is JSON text
// used when the field is absent. Fields describe object members, map values
// (Fields[0]) or tuple positions.
type SceneField struct {
	Name               string
	Type               SceneType
	Flags              uint32
	Minimum, Maximum   float64
	Choices, Fallback  string
	Help               string
	Fields             []SceneField
	MinItems, MaxItems uint
	Property           uint32
}

type SceneOpKind uint32

const (
	SceneOpCommand  SceneOpKind = C.ARGAND_SCENE_OP_COMMAND
	SceneOpElement  SceneOpKind = C.ARGAND_SCENE_OP_ELEMENT
	SceneOpResource SceneOpKind = C.ARGAND_SCENE_OP_RESOURCE
)

// SceneOpTopLevel keeps an op out of batches, trigger commands and schedules.
const SceneOpTopLevel uint32 = C.ARGAND_SCENE_OP_TOP_LEVEL

// SceneOp is an op implemented in Go. Command ops run inside the
// transaction; element ops realize one element on the scene's tree. Check,
// when set, validates across fields before Apply.
type SceneOp struct {
	Name, Help string
	Kind       SceneOpKind
	Fields     []SceneField
	Check      func(*SceneContext, SceneArgs) error
	Apply      func(*SceneContext, SceneArgs) error
	Flags      uint32
	Realizes   string
}

func cString(arena *RawArena, text string) (*C.char, error) {
	if text == "" {
		return nil, nil
	}
	bytes, err := nativeSlice[byte](arena, len(text)+1)
	if err != nil {
		return nil, err
	}
	copy(bytes, text)
	return (*C.char)(unsafe.Pointer(&bytes[0])), nil
}

func sceneFields(arena *RawArena, fields []SceneField) (*C.ArgandSceneField, error) {
	out, err := nativeSlice[C.ArgandSceneField](arena, len(fields))
	if err != nil {
		return nil, err
	}
	for i, field := range fields {
		record := C.ArgandSceneField{_type: C.ArgandSceneType(field.Type), flags: C.uint32_t(field.Flags),
			minimum: C.double(field.Minimum), maximum: C.double(field.Maximum), field_count: C.size_t(len(field.Fields)),
			min_items: C.size_t(field.MinItems), max_items: C.size_t(field.MaxItems), property: C.ArgandPropertyId(field.Property)}
		for _, text := range []struct {
			value string
			out   **C.char
		}{{field.Name, &record.name}, {field.Choices, &record.choices}, {field.Fallback, &record.fallback}, {field.Help, &record.help}} {
			if *text.out, err = cString(arena, text.value); err != nil {
				return nil, err
			}
		}
		if record.fields, err = sceneFields(arena, field.Fields); err != nil {
			return nil, err
		}
		out[i] = record
	}
	return unsafe.SliceData(out), nil
}

// Register adds or replaces an op. The scene keeps its field tables and Go
// callbacks until the op is replaced, unregistered or the scene closes.
func (scene *Scene) Register(op SceneOp) error {
	if op.Name == "" || op.Apply == nil {
		return InvalidArgument
	}
	held := &lease{}
	held.arena.owner = scene
	var record C.ArgandSceneOp
	var err error
	if record.name, err = cString(&held.arena, op.Name); err == nil {
		if record.help, err = cString(&held.arena, op.Help); err == nil {
			if record.realizes, err = cString(&held.arena, op.Realizes); err == nil {
				record.fields, err = sceneFields(&held.arena, op.Fields)
			}
		}
	}
	if err != nil {
		held.release()
		return err
	}
	record.kind, record.field_count, record.flags = C.ArgandSceneOpKind(op.Kind), C.size_t(len(op.Fields)), C.uint32_t(op.Flags)
	copied := op
	handle := held.handle(&callbackTarget{owner: scene, tree: scene.tree, phase: "scene op " + op.Name, call: &copied})
	C.go_scene_op_callbacks(&record, C.uintptr_t(handle), C.bool(op.Check != nil))
	err = scene.call(func(native *C.ArgandScene) C.ArgandResult { return C.argand_scene_register(native, &record) })
	if err != nil {
		held.release()
		return err
	}
	scene.ops[op.Name].release()
	scene.ops[op.Name] = held
	return nil
}

// Unregister removes an op; WrongPhase while an element of the op exists.
func (scene *Scene) Unregister(name string) error {
	text := C.CString(name)
	defer C.free(unsafe.Pointer(text))
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult { return C.argand_scene_unregister(native, text) })
	if err == nil {
		scene.ops[name].release()
		delete(scene.ops, name)
	}
	return err
}

// SceneContext is the op context while an op callback runs.
type SceneContext struct {
	scope  *callbackScope
	native *C.ArgandSceneContext
	tree   *treeState
}

func (context *SceneContext) check() error {
	if context.scope == nil || !context.scope.active.Load() {
		return StaleReference
	}
	return nil
}

// Fail records why the op failed; at names a field, or "" for the op. Return
// the result from the callback.
func (context *SceneContext) Fail(at, message string) error {
	if err := context.check(); err != nil {
		return err
	}
	where := (*C.char)(nil)
	if at != "" {
		where = C.CString(at)
		defer C.free(unsafe.Pointer(where))
	}
	why := C.CString(message)
	defer C.free(unsafe.Pointer(why))
	return check(C.argand_scene_context_fail(context.native, where, why))
}

// Command runs another command inside this transaction (command ops).
func (context *SceneContext) Command(json string) error {
	if err := context.check(); err != nil {
		return err
	}
	status := C.argand_scene_context_command(context.native, nativeBytes(json))
	runtime.KeepAlive(json)
	return check(status)
}

// Time is the scene clock of the transaction.
func (context *SceneContext) Time() uint64 {
	return uint64(C.argand_scene_context_time(context.native))
}

// Element is the id of the element being realized (element ops).
func (context *SceneContext) Element() string {
	return C.GoString(C.argand_scene_context_element(context.native))
}

// Tree lends the scene's tree for the callback: mount stock or Go components
// under Parent and report the element's node with Bind. The tree closes with
// the scene.
func (context *SceneContext) Tree() *Tree {
	context.tree.native = C.argand_scene_context_tree(context.native)
	return &Tree{state: context.tree}
}

// Parent is where the element mounts, and Node the node realized before
// (zero for the first realization).
func (context *SceneContext) Parent() Node {
	return context.tree.node(C.argand_scene_context_parent(context.native))
}

func (context *SceneContext) Node() Node {
	return context.tree.node(C.argand_scene_context_node(context.native))
}

// Mount is the element's common mount options.
func (context *SceneContext) Mount() MountOptions {
	out := C.argand_scene_context_mount(context.native)
	return MountOptions{Enabled: bool(out.enabled), Focusable: bool(out.focusable), HitTestable: bool(out.hit_testable)}
}

// Bind reports the element's node after mounting or replacing it.
func (context *SceneContext) Bind(node Node) error {
	if err := context.check(); err != nil {
		return err
	}
	id, err := context.tree.reference(node)
	if err != nil {
		return err
	}
	return check(C.argand_scene_context_bind(context.native, id))
}

// Lookup finds the node of another realized element by id.
func (context *SceneContext) Lookup(id string) (Node, error) {
	text := C.CString(id)
	defer C.free(unsafe.Pointer(text))
	var out C.ArgandNodeId
	err := check(C.argand_scene_context_lookup(context.native, text, &out))
	return context.tree.node(out), err
}

// Emit raises the event "/element/<id>/<what>" with a value and an optional
// JSON payload (collect callbacks).
func (context *SceneContext) Emit(what string, value float64, payload string) error {
	text := C.CString(what)
	defer C.free(unsafe.Pointer(text))
	status := C.argand_scene_context_emit(context.native, text, C.double(value), nativeBytes(payload))
	runtime.KeepAlive(payload)
	return check(status)
}

// SceneArgs are an op's validated arguments, readable while its callback runs.
type SceneArgs struct {
	scope  *callbackScope
	native *C.ArgandSceneArgs
}

// SceneArg reads one value. Absent values read as zero, false, empty or the
// stock glyph, after the field's fallback.
type SceneArg struct {
	scope  *callbackScope
	native C.ArgandSceneArg
}

func (args SceneArgs) Get(name string) SceneArg {
	text := C.CString(name)
	defer C.free(unsafe.Pointer(text))
	return SceneArg{scope: args.scope, native: C.argand_scene_get(args.native, text)}
}

func (arg SceneArg) live() bool { return arg.scope != nil && arg.scope.active.Load() }

func (arg SceneArg) Present() bool { return arg.live() && bool(C.argand_scene_present(arg.native)) }

func (arg SceneArg) Member(name string) SceneArg {
	text := C.CString(name)
	defer C.free(unsafe.Pointer(text))
	return SceneArg{scope: arg.scope, native: C.argand_scene_member(arg.native, text)}
}

// Items counts a list's items or a tuple's positions.
func (arg SceneArg) Items() uint { return uint(C.argand_scene_items(arg.native)) }

func (arg SceneArg) Item(index uint) SceneArg {
	return SceneArg{scope: arg.scope, native: C.argand_scene_item(arg.native, C.size_t(index))}
}

func (arg SceneArg) Number() float64 { return float64(C.argand_scene_number(arg.native)) }
func (arg SceneArg) Integer() int64  { return int64(C.argand_scene_integer(arg.native)) }
func (arg SceneArg) Bool() bool      { return bool(C.argand_scene_bool(arg.native)) }
func (arg SceneArg) Choice() uint    { return uint(C.argand_scene_choice(arg.native)) }
func (arg SceneArg) Color() Color    { return colorFromNative(C.argand_scene_color(arg.native)) }
func (arg SceneArg) Glyph() Glyph    { return glyphFromNative(C.argand_scene_glyph(arg.native)) }

// Text copies a string value.
func (arg SceneArg) Text() string {
	text, _ := copyBytes(C.argand_scene_text(arg.native))
	return text
}

//export argandGoSceneApply
func argandGoSceneApply(handle C.uintptr_t, native *C.ArgandSceneContext, args *C.ArgandSceneArgs, check C.bool) C.ArgandResult {
	target := callbackFrom(handle)
	op := target.call.(*SceneOp)
	scope := beginScope()
	defer scope.active.Store(false)
	context := &SceneContext{scope: scope, native: native, tree: target.tree}
	context.tree.native = C.argand_scene_context_tree(native)
	call := op.Apply
	if check {
		call = op.Check
	}
	return target.run(func() error { return call(context, SceneArgs{scope: scope, native: args}) })
}

// RegisterPaintHook names a paint hook that documents attach to elements
// with "paintHook". Each element's node runs the same Go callbacks.
func (scene *Scene) RegisterPaintHook(name, help string, hook PaintHook) error {
	return scene.registerCallback(name, help, func(record *C.ArgandSceneCallback, held *lease) {
		copied := hook
		handle := held.handle(&callbackTarget{owner: scene, tree: scene.tree, phase: "paint hook " + name, call: &copied})
		record.kind = C.ARGAND_SCENE_CALLBACK_PAINT_HOOK
		record.paint = copied.native(handle)
	})
}

// RegisterDigitsInk names a segment ink for digits elements.
func (scene *Scene) RegisterDigitsInk(name, help string, ink DigitsInk, repaintUs uint64) error {
	return scene.registerCallback(name, help, func(record *C.ArgandSceneCallback, held *lease) {
		handle := held.handle(&callbackTarget{owner: scene, tree: scene.tree, phase: "digits ink " + name, call: ink})
		record.kind = C.ARGAND_SCENE_CALLBACK_DIGITS_INK
		record.ink = C.go_digits_ink_record(C.uintptr_t(handle), C.ArgandTimeUs(repaintUs))
	})
}

func (scene *Scene) registerCallback(name, help string, fill func(*C.ArgandSceneCallback, *lease)) error {
	if name == "" {
		return InvalidArgument
	}
	held := &lease{}
	var record C.ArgandSceneCallback
	var err error
	if record.name, err = cString(&held.arena, name); err == nil {
		record.help, err = cString(&held.arena, help)
	}
	if err != nil {
		held.release()
		return err
	}
	fill(&record, held)
	err = scene.call(func(native *C.ArgandScene) C.ArgandResult { return C.argand_scene_register_callback(native, &record) })
	if err != nil {
		held.release()
		return err
	}
	scene.callbacks[name].release()
	scene.callbacks[name] = held
	return nil
}

// UnregisterCallback removes a named callback.
func (scene *Scene) UnregisterCallback(name string) error {
	text := C.CString(name)
	defer C.free(unsafe.Pointer(text))
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult { return C.argand_scene_unregister_callback(native, text) })
	if err == nil {
		scene.callbacks[name].release()
		delete(scene.callbacks, name)
	}
	return err
}
