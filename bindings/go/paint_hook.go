package argand

/*
#include "bridge.h"
#include <argand/paint.h>

extern ArgandResult argandGoHookGlyph(uintptr_t handle, ArgandPaintCell *cell, bool *keep);
extern ArgandResult argandGoHookFill(uintptr_t handle, ArgandPaintFill *fill, bool *keep);
extern ArgandResult argandGoHookPaint(uintptr_t handle, ArgandPaintContext *paint, ArgandCellSize assigned, bool after);
extern ArgandResult argandGoHookBlend(uintptr_t handle, ArgandPaintBlend *cell);
extern ArgandResult argandGoPostProcess(uintptr_t handle, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion);

static ArgandResult go_hook_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    return argandGoHookGlyph((uintptr_t)user, cell, keep);
}

static ArgandResult go_hook_fill(void *user, ArgandPaintFill *fill, bool *keep)
{
    return argandGoHookFill((uintptr_t)user, fill, keep);
}

static ArgandResult go_hook_paint(void *user, ArgandPaintContext *paint, ArgandCellSize assigned, bool after)
{
    const void *previous = argand_go_swap_context(paint);
    const ArgandResult result = argandGoHookPaint((uintptr_t)user, paint, assigned, after);
    argand_go_swap_context(previous);
    return result;
}

static ArgandResult go_hook_before(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    return go_hook_paint(user, paint, assigned, false);
}

static ArgandResult go_hook_after(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    return go_hook_paint(user, paint, assigned, true);
}

static ArgandResult go_hook_blend(void *user, ArgandPaintBlend *cell)
{
    return argandGoHookBlend((uintptr_t)user, cell);
}

static ArgandPaintHook go_paint_hook(uintptr_t handle, bool glyph, bool fill, bool before, bool after, bool blend,
                                 bool replace, ArgandTimeUs repaint_us)
{
    return (ArgandPaintHook){.glyph = glyph ? go_hook_glyph : NULL, .fill = fill ? go_hook_fill : NULL,
                         .before = before ? go_hook_before : NULL, .after = after ? go_hook_after : NULL,
                         .blend = blend ? go_hook_blend : NULL, .replace = replace, .repaint_us = repaint_us,
                         .user = (void *)handle};
}

static ArgandResult go_post_process(void *user, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    return argandGoPostProcess((uintptr_t)user, frame, now, motion);
}

static ArgandResult go_set_post_process(ArgandTree *tree, uintptr_t handle)
{
    return argand_tree_set_post_process(tree, handle ? go_post_process : NULL, (void *)handle);
}
*/
import "C"

import "runtime/cgo"

// PaintCell is one glyph a node is about to write, by any route. Change its
// fields to restyle, move or replace it.
type PaintCell struct {
	Lead     Point
	Glyph    string
	Columns  uint8
	Style    Style
	Assigned Size
	Now      uint64
	Motion   Motion
	Sequence uint32
}

// PaintFill is one background fill a node is about to write.
type PaintFill struct {
	Bounds   Rect
	Color    Color
	Assigned Size
	Now      uint64
	Motion   Motion
}

// PaintBlend is one cell a write is about to change, for a hook that
// composites by its own rule. Beneath is the cell as it stands; set Glyph and
// Style to what the cell keeps. An empty glyph clears the cell.
type PaintBlend struct {
	Lead         Point
	Fill         bool
	BeneathGlyph string
	Beneath      Style
	Glyph        string
	Style        Style
	Assigned     Size
	Now          uint64
	Motion       Motion
}

// PaintHook restyles, augments or replaces what one mounted node draws, for
// a stock component as much as a Go one. Every member is optional. Glyph and
// Fill see each write and return false to drop it. Before paints beneath the
// component's own output and After above it; Replace skips the component's
// own paint. RepaintUs repaints the node on that cadence under full motion.
// Blend replaces the stock compositing of every cell the node writes. Hook
// output is owned by the node and clipped to it. A callback error fails the
// publication and is reported through CallError.
type PaintHook struct {
	Glyph     func(cell *PaintCell) (keep bool, err error)
	Fill      func(fill *PaintFill) (keep bool, err error)
	Before    func(paint *Paint, assigned Size) error
	After     func(paint *Paint, assigned Size) error
	Blend     func(cell *PaintBlend) error
	Replace   bool
	RepaintUs uint64
}

func (hook *PaintHook) native(handle cgo.Handle) C.ArgandPaintHook {
	return C.go_paint_hook(C.uintptr_t(handle), C.bool(hook.Glyph != nil), C.bool(hook.Fill != nil),
		C.bool(hook.Before != nil), C.bool(hook.After != nil), C.bool(hook.Blend != nil),
		C.bool(hook.Replace), C.ArgandTimeUs(hook.RepaintUs))
}

// SetPaintHook installs, changes or clears (nil) the paint hook of a node.
// The tree keeps the hook's callbacks until it is replaced, the node is
// removed or the tree closes.
func (tree *Tree) SetPaintHook(node Node, hook *PaintHook) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		if hook == nil {
			status := C.argand_tree_set_paint_hook(native, id, nil)
			if status == C.ARGAND_RESULT_OK {
				tree.state.keep(id, leasePaintHook, nil)
			}
			return status
		}
		held := &lease{}
		copied := *hook
		handle := held.handle(&callbackTarget{owner: tree.state, tree: tree.state, phase: "paint hook", call: &copied})
		record := copied.native(handle)
		status := C.argand_tree_set_paint_hook(native, id, &record)
		if status == C.ARGAND_RESULT_OK {
			tree.state.keep(id, leasePaintHook, held)
		} else {
			held.release()
		}
		return status
	})
}

// scratchBytes copies replacement glyph bytes into native memory that lives
// until the native call running the callback returns.
func scratchBytes(owner callbackOwner, text string) (C.ArgandByteView, error) {
	return arenaByteView(owner.callbackScratch(), text)
}

// replaceBytes keeps the native bytes when the Go text did not change.
func replaceBytes(owner callbackOwner, view C.ArgandByteView, before, after string) (C.ArgandByteView, error) {
	if before == after {
		return view, nil
	}
	return scratchBytes(owner, after)
}

//export argandGoHookGlyph
func argandGoHookGlyph(handle C.uintptr_t, native *C.ArgandPaintCell, keep *C.bool) C.ArgandResult {
	target := callbackFrom(handle)
	hook := target.call.(*PaintHook)
	return target.run(func() error {
		glyph, err := copyBytes(native.glyph)
		if err != nil {
			return err
		}
		cell := PaintCell{Lead: pointFromNative(native.lead), Glyph: glyph, Columns: uint8(native.columns),
			Style: styleFromNative(native.style), Assigned: sizeFromNative(native.assigned),
			Now: uint64(native.now), Motion: Motion(native.motion), Sequence: uint32(native.sequence)}
		kept, err := hook.Glyph(&cell)
		if err != nil {
			return err
		}
		view, err := replaceBytes(target.owner, native.glyph, glyph, cell.Glyph)
		if err != nil {
			return err
		}
		native.lead, native.glyph, native.columns, native.style = cell.Lead.native(), view, C.uint8_t(cell.Columns), cell.Style.native()
		*keep = C.bool(kept)
		return nil
	})
}

//export argandGoHookFill
func argandGoHookFill(handle C.uintptr_t, native *C.ArgandPaintFill, keep *C.bool) C.ArgandResult {
	target := callbackFrom(handle)
	hook := target.call.(*PaintHook)
	return target.run(func() error {
		fill := PaintFill{Bounds: rectFromNative(native.bounds), Color: colorFromNative(native.color),
			Assigned: sizeFromNative(native.assigned), Now: uint64(native.now), Motion: Motion(native.motion)}
		kept, err := hook.Fill(&fill)
		if err != nil {
			return err
		}
		native.bounds, native.color = fill.Bounds.native(), fill.Color.native()
		*keep = C.bool(kept)
		return nil
	})
}

//export argandGoHookPaint
func argandGoHookPaint(handle C.uintptr_t, native *C.ArgandPaintContext, assigned C.ArgandCellSize, after C.bool) C.ArgandResult {
	target := callbackFrom(handle)
	hook := target.call.(*PaintHook)
	scope := beginScope()
	defer scope.active.Store(false)
	paint := &Paint{scope: scope, native: native, owner: target.tree}
	call := hook.Before
	if after {
		call = hook.After
	}
	return target.run(func() error { return call(paint, sizeFromNative(assigned)) })
}

//export argandGoHookBlend
func argandGoHookBlend(handle C.uintptr_t, native *C.ArgandPaintBlend) C.ArgandResult {
	target := callbackFrom(handle)
	hook := target.call.(*PaintHook)
	return target.run(func() error {
		beneath, err := copyBytes(native.beneath_glyph)
		if err != nil {
			return err
		}
		glyph, err := copyBytes(native.glyph)
		if err != nil {
			return err
		}
		cell := PaintBlend{Lead: pointFromNative(native.lead), Fill: bool(native.fill), BeneathGlyph: beneath,
			Beneath: styleFromNative(native.beneath), Glyph: glyph, Style: styleFromNative(native.style),
			Assigned: sizeFromNative(native.assigned), Now: uint64(native.now), Motion: Motion(native.motion)}
		if err := hook.Blend(&cell); err != nil {
			return err
		}
		view, err := replaceBytes(target.owner, native.glyph, glyph, cell.Glyph)
		if err != nil {
			return err
		}
		native.glyph, native.style = view, cell.Style.native()
		return nil
	})
}

// Time reports the tree time of the latest tick.
func (context *Paint) Time() (uint64, error) {
	if err := context.check(); err != nil {
		return 0, err
	}
	return uint64(C.argand_paint_time(context.native)), nil
}

// Motion reports the motion policy of the latest tick.
func (context *Paint) Motion() (Motion, error) {
	if err := context.check(); err != nil {
		return MotionFull, err
	}
	return Motion(C.argand_paint_motion(context.native)), nil
}

// FramePostProcess rewrites each painted frame before it is published. It
// may only change the frame it is given; an error fails the publication and
// keeps the last frame.
type FramePostProcess func(frame *OffscreenFrame, now uint64, motion Motion) error

// SetPostProcess installs or clears (nil) the tree's frame post-process.
func (tree *Tree) SetPostProcess(process FramePostProcess) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	if process == nil {
		status := C.go_set_post_process(state.native, 0)
		if status == C.ARGAND_RESULT_OK {
			state.postProcess.release()
			state.postProcess = nil
		}
		return state.finish(status)
	}
	held := &lease{}
	handle := held.handle(&callbackTarget{owner: state, tree: state, phase: "post-process", call: process})
	status := C.go_set_post_process(state.native, C.uintptr_t(handle))
	if status == C.ARGAND_RESULT_OK {
		state.postProcess.release()
		state.postProcess = held
	} else {
		held.release()
	}
	return state.finish(status)
}

//export argandGoPostProcess
func argandGoPostProcess(handle C.uintptr_t, frame *C.ArgandFrame, now C.ArgandTimeUs, motion C.ArgandMotionPolicy) C.ArgandResult {
	target := callbackFrom(handle)
	process := target.call.(FramePostProcess)
	borrowed := borrowFrame(frame)
	defer borrowed.expire()
	return target.run(func() error { return process(borrowed, uint64(now), Motion(motion)) })
}

// SetMountOptions changes a node's mount options in place. A focused node
// that stops being focusable or enabled loses focus.
func (tree *Tree) SetMountOptions(node Node, options MountOptions) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tree_set_mount_options(native, id, options.native())
	})
}

// MountOptions reads a node's current mount options.
func (tree *Tree) MountOptions(node Node) (MountOptions, error) {
	var out C.ArgandMountOptions
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tree_mount_options(native, id, &out)
	})
	return MountOptions{Enabled: bool(out.enabled), Focusable: bool(out.focusable), HitTestable: bool(out.hit_testable)}, err
}

// Hover reports the node hit by the latest positioned pointer event, and
// Pressed the node a still-held press went down on. Either may be zero or a
// node removed since.
func (tree *Tree) Hover() (Node, error) { return tree.pointerNode(true) }

func (tree *Tree) Pressed() (Node, error) { return tree.pointerNode(false) }

func (tree *Tree) pointerNode(hover bool) (Node, error) {
	state, err := tree.acquire()
	if err != nil {
		return Node{}, err
	}
	defer state.release()
	if hover {
		return state.node(C.argand_tree_hover(state.native)), nil
	}
	return state.node(C.argand_tree_pressed(state.native)), nil
}
