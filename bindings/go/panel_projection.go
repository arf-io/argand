package argand

/*
#include <argand/component.h>
#include <argand/panel_transform.h>

extern ArgandResult argandGoPanelRemap(uintptr_t handle, ArgandPanelSample *sample, ArgandPanelPixel *out);

static ArgandResult go_panel_remap(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *out)
{
    return argandGoPanelRemap((uintptr_t)context, (ArgandPanelSample *)sample, out);
}

static void go_panel_set_remap(ArgandPanelLayer *layer, uintptr_t handle)
{
    layer->remap = go_panel_remap;
    layer->remap_context = (void *)handle;
}
*/
import "C"

import (
	"runtime/cgo"
	"unsafe"
)

// Shape is an outline: a window's shape takes ShapeRectangle to ShapePolygon; a
// surface's mask takes ShapeRectangle, ShapeRounded, ShapeEllipse, ShapeDiamond
// and ShapeAlpha, a mask of its own.
type Shape uint32

const (
	ShapeRectangle Shape = C.ARGAND_SHAPE_RECTANGLE
	ShapeRounded   Shape = C.ARGAND_SHAPE_ROUNDED
	ShapeEllipse   Shape = C.ARGAND_SHAPE_ELLIPSE
	ShapeHexagon   Shape = C.ARGAND_SHAPE_HEXAGON
	ShapeDiamond   Shape = C.ARGAND_SHAPE_DIAMOND
	ShapeCapsule   Shape = C.ARGAND_SHAPE_CAPSULE
	ShapeTicket    Shape = C.ARGAND_SHAPE_TICKET
	ShapeSquircle  Shape = C.ARGAND_SHAPE_SQUIRCLE
	ShapePetal     Shape = C.ARGAND_SHAPE_PETAL
	ShapeWave      Shape = C.ARGAND_SHAPE_WAVE
	ShapeCloud     Shape = C.ARGAND_SHAPE_CLOUD
	ShapePolygon   Shape = C.ARGAND_SHAPE_POLYGON
	ShapeAlpha     Shape = C.ARGAND_SHAPE_ALPHA
)

// SurfaceMask clips a layer in viewport-local cells. Alpha is row-major.
type SurfaceMask struct {
	Kind   Shape
	Bounds Rect
	Radius float64
	Alpha  []byte
	Stride uint
}

func (mask *SurfaceMask) native(arena *RawArena) (*C.ArgandSurfaceMask, error) {
	if mask == nil {
		return nil, nil
	}
	alpha, err := nativeSlice[byte](arena, len(mask.Alpha))
	if err != nil {
		return nil, err
	}
	copy(alpha, mask.Alpha)
	record, err := nativeSlice[C.ArgandSurfaceMask](arena, 1)
	if err != nil {
		return nil, err
	}
	record[0] = C.ArgandSurfaceMask{kind: C.ArgandShape(mask.Kind), bounds: mask.Bounds.native(),
		radius: C.double(mask.Radius), alpha: (*C.uint8_t)(unsafe.Pointer(unsafe.SliceData(alpha))),
		stride: C.size_t(mask.Stride), count: C.size_t(len(alpha))}
	return &record[0], nil
}

type PanelSample struct {
	Destination, Source      ContinuousPoint
	ViewportSize, RegionSize Size
	ElapsedUs                uint64
}

type PanelPixel struct {
	Source  ContinuousPoint
	Opacity float64
}

type PanelRemap func(PanelSample) (PanelPixel, error)

// PanelLayer projects a published frame crop into the paint context's viewport.
type PanelLayer struct {
	Source           Frame
	Region, Viewport Rect
	Pose             PanelPose
	ElapsedUs        uint64
	Mask             *SurfaceMask
	Remap            PanelRemap
}

//export argandGoPanelRemap
func argandGoPanelRemap(handle C.uintptr_t, sample *C.ArgandPanelSample, out *C.ArgandPanelPixel) (status C.ArgandResult) {
	call := cgo.Handle(handle).Value().(*surfaceCallback)
	defer func() {
		if cause := recover(); cause != nil {
			call.cause = &PanicError{Value: cause}
			status = C.ARGAND_RESULT_CALLBACK_FAILED
		}
	}()
	pixel, err := call.remap(PanelSample{
		Destination: plotPointFromNative(sample.destination), Source: plotPointFromNative(sample.source),
		ViewportSize: sizeFromNative(sample.viewport_size), RegionSize: sizeFromNative(sample.region_size),
		ElapsedUs: uint64(sample.elapsed_us),
	})
	if err != nil {
		call.cause = err
		return callbackResult(err)
	}
	*out = C.ArgandPanelPixel{source: pixel.Source.native(), opacity: C.double(pixel.Opacity)}
	return C.ARGAND_RESULT_OK
}

// ProjectPanels stages all layers atomically and uses the mounted node's owner.
// Source frames and mask storage are borrowed for the call. Remappers are synchronous.
func (context *Paint) ProjectPanels(layers []PanelLayer) error {
	if err := context.check(); err != nil {
		return err
	}
	context.scope.drawing = true
	defer func() { context.scope.drawing = false }()
	var arena RawArena
	defer arena.close()
	native, err := nativeSlice[C.ArgandPanelLayer](&arena, len(layers))
	if err != nil {
		return err
	}
	borrows := frameBorrows{paintTree: context.owner}
	defer borrows.close()
	var callbacks surfaceCallbacks
	defer callbacks.close()
	for i, layer := range layers {
		if err := layer.writeNative(&native[i], &arena, &borrows, &callbacks); err != nil {
			return err
		}
	}
	status := C.argand_paint_project_panels(context.native, unsafe.SliceData(native), C.size_t(len(native)))
	return callbacks.result(status)
}

func (layer PanelLayer) writeNative(out *C.ArgandPanelLayer, arena *RawArena, borrows *frameBorrows, callbacks *surfaceCallbacks) error {
	frame, err := borrows.hold(layer.Source)
	if err != nil {
		return err
	}
	mask, err := layer.Mask.native(arena)
	if err != nil {
		return err
	}
	*out = C.ArgandPanelLayer{source: frame, region: layer.Region.native(), viewport: layer.Viewport.native(),
		pose: layer.Pose.native(), elapsed_us: C.ArgandTimeUs(layer.ElapsedUs), mask: mask}
	if layer.Remap != nil {
		C.go_panel_set_remap(out, callbacks.add(&surfaceCallback{remap: layer.Remap}))
	}
	return nil
}
