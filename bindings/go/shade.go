package argand

/*
#include <argand/shade.h>
#include <argand/widgets.h>

extern ArgandResult argandGoCellShade(uintptr_t handle, ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

static ArgandResult go_cell_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    return argandGoCellShade((uintptr_t)context, (ArgandShadeSample *)sample, out, keep);
}

static ArgandPanelBackground go_panel_background(uintptr_t handle)
{
    return (ArgandPanelBackground){.shade = handle ? go_cell_shade : NULL, .context = (void *)handle};
}

static ArgandResult go_paint_shade(ArgandPaintContext *paint, ArgandCellRect local, uintptr_t handle)
{
    return argand_paint_shade(paint, local, go_cell_shade, (void *)handle);
}

static ArgandResult go_surface_shade(const ArgandSurfaceView *view, ArgandCellRect local, ArgandTimeUs now, ArgandMotionPolicy motion,
                                 uintptr_t handle, ArgandOwnerToken owner)
{
    return argand_surface_shade(view, local, now, motion, go_cell_shade, (void *)handle, owner);
}
*/
import "C"

import (
	"runtime"
	"runtime/cgo"
)

// ShadeCell is one drawn cell as a shade reads and writes it. An empty glyph
// is a cell with background only.
type ShadeCell struct {
	Glyph   string
	Columns uint8
	Style   Style
}

func (cell ShadeCell) native(owner callbackOwner) (C.ArgandShadeCell, error) {
	glyph, err := scratchBytes(owner, cell.Glyph)
	return C.ArgandShadeCell{glyph: glyph, columns: C.uint8_t(cell.Columns), style: cell.Style.native()}, err
}

func shadeCellFromNative(cell C.ArgandShadeCell) (ShadeCell, error) {
	glyph, err := copyBytes(cell.glyph)
	return ShadeCell{Glyph: glyph, Columns: uint8(cell.columns), Style: styleFromNative(cell.style)}, err
}

// ShadeSample is one cell of a shaded region: its region-local position, the
// cell as drawn so far, the same cell in its target, and the target's mix
// rules for mixing over Below.
type ShadeSample struct {
	Position Point
	Size     Size
	Now      uint64
	Motion   Motion
	Below    ShadeCell
	Cell     Point
	Rules    MixRules
}

// CellShade rewrites one cell from what is drawn beneath it: glass, tints,
// procedural fills or scanlines. out starts as Below; return false to leave
// the cell unchanged.
type CellShade func(sample ShadeSample, out *ShadeCell) (keep bool, err error)

//export argandGoCellShade
func argandGoCellShade(handle C.uintptr_t, native *C.ArgandShadeSample, out *C.ArgandShadeCell, keep *C.bool) C.ArgandResult {
	target := callbackFrom(handle)
	shade := target.call.(CellShade)
	return target.run(func() error {
		below, err := shadeCellFromNative(native.below)
		if err != nil {
			return err
		}
		cell, err := shadeCellFromNative(*out)
		if err != nil {
			return err
		}
		before := cell.Glyph
		kept, err := shade(ShadeSample{Position: pointFromNative(native.position), Size: sizeFromNative(native.size),
			Now: uint64(native.now), Motion: Motion(native.motion), Below: below, Cell: pointFromNative(native.cell),
			Rules: mixRulesFromNative(native.rules)}, &cell)
		if err != nil {
			return err
		}
		view, err := replaceBytes(target.owner, out.glyph, before, cell.Glyph)
		if err != nil {
			return err
		}
		*out = C.ArgandShadeCell{glyph: view, columns: C.uint8_t(cell.Columns), style: cell.Style.native()}
		*keep = C.bool(kept)
		return nil
	})
}

// ShadeTint mixes the background toward color by alpha, starting from the
// color the cell flattens to when flatten is set. The glyph and ink stay.
func ShadeTint(cell ShadeCell, color Color, alpha float64, flatten bool, rules MixRules) ShadeCell {
	native := rules.native()
	in := C.ArgandShadeCell{glyph: nativeBytes(cell.Glyph), columns: C.uint8_t(cell.Columns), style: cell.Style.native()}
	out := C.argand_shade_tint(in, color.native(), C.double(alpha), C.bool(flatten), &native)
	result, _ := shadeCellFromNative(out)
	runtime.KeepAlive(cell.Glyph)
	return result
}

// ShadeGlyph writes a one-column glyph over the color the cell flattens to,
// with its ink mixed from that color toward color by alpha.
func ShadeGlyph(cell ShadeCell, glyph string, color Color, alpha float64, rules MixRules) ShadeCell {
	native := rules.native()
	in := C.ArgandShadeCell{glyph: nativeBytes(cell.Glyph), columns: C.uint8_t(cell.Columns), style: cell.Style.native()}
	out := C.argand_shade_glyph(in, nativeBytes(glyph), color.native(), C.double(alpha), &native)
	result, _ := shadeCellFromNative(out)
	runtime.KeepAlive(cell.Glyph)
	runtime.KeepAlive(glyph)
	return result
}

// Shade rewrites every visible cell of a component-local region from what is
// already drawn there, with the paint's time and motion.
func (context *Paint) Shade(local Rect, shade CellShade) error {
	if err := context.check(); err != nil {
		return err
	}
	if shade == nil {
		return InvalidArgument
	}
	context.scope.drawing = true
	defer func() { context.scope.drawing = false }()
	owner := &callOwner{}
	defer owner.close()
	handle := cgo.NewHandle(&callbackTarget{owner: owner, phase: "shade", call: shade})
	defer handle.Delete()
	err := check(C.go_paint_shade(context.native, local.native(), C.uintptr_t(handle)))
	return owner.result(err)
}

// Shade rewrites every visible cell of a view-local region at the caller's
// time. The region publishes atomically on success.
func (surface Surface) Shade(local Rect, now uint64, motion Motion, shade CellShade, owner uint64) error {
	if shade == nil {
		return InvalidArgument
	}
	return surface.withView(func(_ *RawArena, view *C.ArgandSurfaceView) error {
		calls := &callOwner{}
		defer calls.close()
		handle := cgo.NewHandle(&callbackTarget{owner: calls, phase: "shade", call: shade})
		defer handle.Delete()
		err := check(C.go_surface_shade(view, local.native(), C.ArgandTimeUs(now), C.ArgandMotionPolicy(motion),
			C.uintptr_t(handle), C.ArgandOwnerToken(owner)))
		return calls.result(err)
	})
}

// callOwner collects callback failures for one synchronous native call.
type callOwner struct {
	scratch  RawArena
	failures []CallbackFailure
}

func (owner *callOwner) recordCallbackFailure(phase string, cause error) {
	owner.failures = append(owner.failures, CallbackFailure{Phase: phase, Cause: cause})
}

func (owner *callOwner) callbackScratch() *RawArena { return &owner.scratch }

func (owner *callOwner) close() { owner.scratch.close() }

func (owner *callOwner) result(err error) error {
	if len(owner.failures) == 0 {
		return err
	}
	return &CallError{Native: err, Callbacks: owner.failures}
}

// panelBackground leases the panel's shade to the node.
func panelBackground(state *treeState, held *lease, shade CellShade) C.ArgandPanelBackground {
	if shade == nil {
		return C.go_panel_background(0)
	}
	handle := held.handle(&callbackTarget{owner: state, tree: state, phase: "panel background", call: shade})
	return C.go_panel_background(C.uintptr_t(handle))
}
