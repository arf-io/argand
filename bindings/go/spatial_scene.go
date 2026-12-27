//go:build argand_spatial

package argand

/*
#include <argand/model_view.h>

extern ArgandResult argandGoSpatialShade(uintptr_t handle, ArgandSpatialFragment *fragment, ArgandRgba *color);

static ArgandResult go_spatial_shade(void *user, const ArgandSpatialFragment *fragment, ArgandRgba *color)
{
    return argandGoSpatialShade((uintptr_t)user, (ArgandSpatialFragment *)fragment, color);
}

static void go_raster_shade(ArgandSpatialRasterOptions *options, uintptr_t handle)
{
    options->shade = go_spatial_shade;
    options->shade_user = (void *)handle;
}

static void go_model_view_shade(ArgandModelViewOptions *options, uintptr_t handle)
{
    options->shade = go_spatial_shade;
    options->shade_user = (void *)handle;
}
*/
import "C"

import "unsafe"

// SpatialLines are depth-tested segments: consecutive point pairs, or one
// strip. Colors, one per point, interpolate along each segment; nil uses
// Color. DepthBias moves them toward the camera in view units.
type SpatialLines struct {
	Points    []Vec3
	Colors    []Color
	Color     Color
	Strip     bool
	DepthBias float64
	Transform *SpatialTransform
	ObjectID  uint64
	Owner     uint64
}

// SpatialPoints are depth-tested discs of Radius samples plus WorldRadius
// world units at the point's depth.
type SpatialPoints struct {
	Points                         []Vec3
	Colors                         []Color
	Color                          Color
	Radius, WorldRadius, DepthBias float64
	Transform                      *SpatialTransform
	ObjectID                       uint64
	Owner                          uint64
}

// SpatialLight is flat lighting: ambient + (1 - ambient) * max(0, n . -d) in
// linear light. A zero direction leaves colors unlit. ViewSpace makes the
// direction follow the camera.
type SpatialLight struct {
	Direction Vec3
	Ambient   float64
	ViewSpace bool
}

func (light SpatialLight) native() C.ArgandSpatialLight {
	return C.ArgandSpatialLight{direction: light.Direction.native(), ambient: C.double(light.Ambient),
		view_space: C.bool(light.ViewSpace)}
}

func spatialLightFromNative(light C.ArgandSpatialLight) SpatialLight {
	return SpatialLight{Direction: vecFromNative(light.direction), Ambient: float64(light.ambient),
		ViewSpace: bool(light.view_space)}
}

type SpatialFragmentKind uint32

const (
	SpatialTriangleFragment SpatialFragmentKind = C.ARGAND_SPATIAL_TRIANGLE
	SpatialLineFragment     SpatialFragmentKind = C.ARGAND_SPATIAL_LINE
	SpatialPointFragment    SpatialFragmentKind = C.ARGAND_SPATIAL_POINT
)

// SpatialFragment is one fragment about to be layered, with its tint, mesh
// colors, texture and light applied.
type SpatialFragment struct {
	Kind                  SpatialFragmentKind
	ObjectID, PrimitiveID uint64
	Sample                Point
	Depth                 float64
	View, Normal, Weights Vec3
	UV                    ContinuousPoint
	Color                 Color
}

// SpatialShade replaces a fragment's color. Alpha zero discards it.
type SpatialShade func(fragment SpatialFragment) (Color, error)

//export argandGoSpatialShade
func argandGoSpatialShade(handle C.uintptr_t, fragment *C.ArgandSpatialFragment, color *C.ArgandRgba) C.ArgandResult {
	target := callbackFrom(handle)
	shade := target.call.(SpatialShade)
	return target.run(func() error {
		out, err := shade(SpatialFragment{Kind: SpatialFragmentKind(fragment.kind), ObjectID: uint64(fragment.object_id),
			PrimitiveID: uint64(fragment.primitive_id), Sample: pointFromNative(fragment.sample),
			Depth: float64(fragment.depth), View: vecFromNative(fragment.view), Normal: vecFromNative(fragment.normal),
			Weights: vecFromNative(fragment.weights), UV: plotPointFromNative(fragment.uv),
			Color: colorFromNative(fragment.color)})
		if err == nil {
			*color = out.native()
		}
		return err
	})
}

func nativeVectors(arena *RawArena, points []Vec3) (*C.ArgandVec3, error) {
	out, err := nativeSlice[C.ArgandVec3](arena, len(points))
	for i, point := range points {
		out[i] = point.native()
	}
	return unsafe.SliceData(out), err
}

func nativeTransform(arena *RawArena, transform *SpatialTransform) (*C.ArgandSpatialTransform, error) {
	if transform == nil {
		return nil, nil
	}
	out, err := nativeSlice[C.ArgandSpatialTransform](arena, 1)
	if err != nil {
		return nil, err
	}
	out[0] = transform.native()
	return &out[0], nil
}

func nativeLines(arena *RawArena, lines []SpatialLines) (*C.ArgandSpatialLines, error) {
	out, err := nativeSlice[C.ArgandSpatialLines](arena, len(lines))
	if err != nil {
		return nil, err
	}
	for i, line := range lines {
		record := C.ArgandSpatialLines{count: C.size_t(len(line.Points)), color: line.Color.native(), strip: C.bool(line.Strip),
			depth_bias: C.double(line.DepthBias), object_id: C.uint64_t(line.ObjectID), owner: C.ArgandOwnerToken(line.Owner)}
		if record.points, err = nativeVectors(arena, line.Points); err != nil {
			return nil, err
		}
		if len(line.Colors) != 0 {
			if len(line.Colors) != len(line.Points) {
				return nil, InvalidArgument
			}
			if record.colors, err = nativeColors(arena, line.Colors); err != nil {
				return nil, err
			}
		}
		if record.transform, err = nativeTransform(arena, line.Transform); err != nil {
			return nil, err
		}
		out[i] = record
	}
	return unsafe.SliceData(out), nil
}

func nativePoints(arena *RawArena, points []SpatialPoints) (*C.ArgandSpatialPoints, error) {
	out, err := nativeSlice[C.ArgandSpatialPoints](arena, len(points))
	if err != nil {
		return nil, err
	}
	for i, set := range points {
		record := C.ArgandSpatialPoints{count: C.size_t(len(set.Points)), color: set.Color.native(),
			radius: C.double(set.Radius), world_radius: C.double(set.WorldRadius), depth_bias: C.double(set.DepthBias),
			object_id: C.uint64_t(set.ObjectID), owner: C.ArgandOwnerToken(set.Owner)}
		if record.points, err = nativeVectors(arena, set.Points); err != nil {
			return nil, err
		}
		if len(set.Colors) != 0 {
			if len(set.Colors) != len(set.Points) {
				return nil, InvalidArgument
			}
			if record.colors, err = nativeColors(arena, set.Colors); err != nil {
				return nil, err
			}
		}
		if record.transform, err = nativeTransform(arena, set.Transform); err != nil {
			return nil, err
		}
		out[i] = record
	}
	return unsafe.SliceData(out), nil
}

func nativeComposite(arena *RawArena, composite *CompositeOptions) (*C.ArgandCompositeOptions, error) {
	if composite == nil {
		return nil, nil
	}
	out, err := nativeSlice[C.ArgandCompositeOptions](arena, 1)
	if err != nil {
		return nil, err
	}
	out[0] = *composite.native()
	return &out[0], nil
}

func writeSpatialExtras(arena *RawArena, input *C.ArgandSpatialRasterOptions, lines []SpatialLines, points []SpatialPoints,
	light SpatialLight, layers uint32, composite *CompositeOptions, shade SpatialShade) error {
	var err error
	if input.lines, err = nativeLines(arena, lines); err != nil {
		return err
	}
	if input.points, err = nativePoints(arena, points); err != nil {
		return err
	}
	input.line_count, input.point_count = C.size_t(len(lines)), C.size_t(len(points))
	input.light, input.layers = light.native(), C.uint32_t(layers)
	if input.composite, err = nativeComposite(arena, composite); err != nil {
		return err
	}
	if shade != nil {
		C.go_raster_shade(input, C.uintptr_t(arena.callback("spatial shade", shade)))
	}
	return nil
}

type ModelDraw uint32

const (
	ModelFaces        ModelDraw = C.ARGAND_MODEL_FACES
	ModelWire         ModelDraw = C.ARGAND_MODEL_WIRE
	ModelFacesAndWire ModelDraw = C.ARGAND_MODEL_FACES_AND_WIRE
	ModelPoints       ModelDraw = C.ARGAND_MODEL_POINTS
)

// ModelGesture says what a hand does with a model view's orbit; add them
// together. Without any, the view hears nothing.
type ModelGesture uint32

const (
	// ModelGestureTurn lets a finger drag the model round and tip it, and two push and turn it.
	ModelGestureTurn ModelGesture = C.ARGAND_MODEL_GESTURE_TURN
	// ModelGestureZoom brings it nearer as two fingers go apart.
	ModelGestureZoom ModelGesture = C.ARGAND_MODEL_GESTURE_ZOOM
	// ModelGestureReturn puts it back with a long press.
	ModelGestureReturn ModelGesture = C.ARGAND_MODEL_GESTURE_RETURN
	// ModelGestureMouse gives the mouse's first button what one finger does.
	ModelGestureMouse ModelGesture = C.ARGAND_MODEL_GESTURE_MOUSE
)

// ModelOrbit is what hands have added to the orbit of the options: radians,
// and how many times as near, from 1/8 to 8.
type ModelOrbit struct{ Azimuth, Elevation, Zoom float64 }

// ModelMirror makes a model's surface show the stars of the backdrop it
// stands in. Strength is 0 to 1; zero reflects nothing. Backdrop is the one
// to reflect; the zero Node takes the nearest one beneath the model. It
// follows the stars by itself as they twinkle, drift and turn.
type ModelMirror struct {
	Strength float64
	Backdrop Node
}

// ModelViewOptions mount a view of one mesh. Every member but Mesh is
// optional; DefaultModelViewOptions is the recommended start. A zero Camera
// orbits the mesh bounds by Azimuth, Elevation and Distance (zero fits),
// with a vertical FieldOfView (zero is 0.7). TurnPerSecond adds to the
// azimuth under full motion at a FrameUs cadence (zero is 33 ms). Wire
// colors edges and points; zero alpha uses vertex colors or the tint.
type ModelViewOptions struct {
	Mesh                                                     *SpatialMesh
	Preferred                                                Size
	Transform                                                *SpatialTransform
	Tint, Background, Wire                                   Color
	Texture                                                  *SpatialTexture
	Draw                                                     ModelDraw
	Orthographic                                             bool
	Camera                                                   *SpatialCamera
	Projection                                               SpatialProjection
	Azimuth, Elevation, Distance, FieldOfView, TurnPerSecond float64
	FrameUs                                                  uint64
	Light                                                    SpatialLight
	PointRadius                                              float64
	Sample                                                   SampleOptions
	Lines                                                    []SpatialLines
	Points                                                   []SpatialPoints
	Layers                                                   uint32
	Composite                                                *CompositeOptions
	Shade                                                    SpatialShade
	Gestures                                                 ModelGesture
	Mirror                                                   ModelMirror
}

// DefaultModelViewOptions selects braille sampling, a light that follows the
// camera from its upper left and a three-quarter orbit.
func DefaultModelViewOptions(mesh *SpatialMesh) ModelViewOptions {
	native := C.argand_model_view_options(nil)
	return ModelViewOptions{Mesh: mesh, Preferred: sizeFromNative(native.preferred), Tint: colorFromNative(native.tint),
		Background: colorFromNative(native.background), Wire: colorFromNative(native.wire), Draw: ModelDraw(native.draw),
		Orthographic: bool(native.orthographic), Azimuth: float64(native.azimuth), Elevation: float64(native.elevation),
		Distance: float64(native.distance), FieldOfView: float64(native.field_of_view),
		TurnPerSecond: float64(native.turn_per_second), FrameUs: uint64(native.frame_us),
		Light: spatialLightFromNative(native.light), PointRadius: float64(native.point_radius),
		Sample: SampleOptions{Mode: GlyphStyle(native.sample.mode), Average: SampleAverage(native.sample.average)},
		Layers: uint32(native.layers)}
}

func (options ModelViewOptions) native(state *treeState, held *lease) (C.ArgandModelViewOptions, error) {
	if options.Mesh == nil {
		return C.ArgandModelViewOptions{}, InvalidArgument
	}
	mesh, err := options.Mesh.state.borrow()
	if err != nil {
		return C.ArgandModelViewOptions{}, err
	}
	held.releases = append(held.releases, options.Mesh.state.release)
	arena := held.storage(state)
	out := C.ArgandModelViewOptions{mesh: mesh, preferred: options.Preferred.native(), tint: options.Tint.native(),
		background: options.Background.native(), wire: options.Wire.native(), draw: C.ArgandModelDraw(options.Draw),
		orthographic: C.bool(options.Orthographic), projection: options.Projection.native(),
		azimuth: C.double(options.Azimuth), elevation: C.double(options.Elevation), distance: C.double(options.Distance),
		field_of_view: C.double(options.FieldOfView), turn_per_second: C.double(options.TurnPerSecond),
		frame_us: C.ArgandTimeUs(options.FrameUs), light: options.Light.native(), point_radius: C.double(options.PointRadius),
		sample: options.Sample.native(), line_count: C.size_t(len(options.Lines)),
		point_count: C.size_t(len(options.Points)), layers: C.uint32_t(options.Layers), gestures: C.uint32_t(options.Gestures)}
	out.mirror.strength = C.double(options.Mirror.Strength)
	if out.mirror.backdrop, err = state.reference(options.Mirror.Backdrop); err != nil {
		return out, err
	}
	if options.Transform != nil {
		out.transform = options.Transform.native()
	}
	if options.Camera != nil {
		out.custom_camera, out.camera = true, options.Camera.native()
	}
	if options.Texture != nil {
		var instance C.ArgandSpatialMeshInstance
		if err := options.Texture.writeNative(arena, &instance); err != nil {
			return out, err
		}
		out.texture, out.texture_sampling = instance.texture, instance.sampling
	}
	if out.lines, err = nativeLines(arena, options.Lines); err != nil {
		return out, err
	}
	if out.points, err = nativePoints(arena, options.Points); err != nil {
		return out, err
	}
	if out.composite, err = nativeComposite(arena, options.Composite); err != nil {
		return out, err
	}
	if options.Shade != nil {
		C.go_model_view_shade(&out, C.uintptr_t(arena.callback("model shade", options.Shade)))
	}
	return out, nil
}

// MountModelView mounts a leaf that fills its cells with the mesh. The tree
// keeps the mesh, texture, extra geometry and shade until the next
// SetModelView or the node's removal, so closing the mesh meanwhile is safe.
func (tree *Tree) MountModelView(parent Node, mount MountOptions, options ModelViewOptions) (Node, error) {
	return tree.mountLeased(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := options.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_model_view_mount(native, parent, mount.native(), &record, out)
	})
}

// SetModelView replaces every option of a mounted model view.
func (tree *Tree) SetModelView(node Node, options ModelViewOptions) error {
	return tree.setLeased(node, func(native *C.ArgandTree, id C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := options.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_model_view_set(native, id, &record)
	})
}

// ModelViewOrbit reads what hands have added; other options leave it as it is.
func (tree *Tree) ModelViewOrbit(node Node) (ModelOrbit, error) {
	var out C.ArgandModelOrbit
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_model_view_orbit(native, id, &out)
	})
	return ModelOrbit{float64(out.azimuth), float64(out.elevation), float64(out.zoom)}, err
}

// SetModelViewOrbit puts it elsewhere; ModelOrbit{Zoom: 1} is as the options have it.
func (tree *Tree) SetModelViewOrbit(node Node, orbit ModelOrbit) error {
	record := C.ArgandModelOrbit{azimuth: C.double(orbit.Azimuth), elevation: C.double(orbit.Elevation), zoom: C.double(orbit.Zoom)}
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_model_view_set_orbit(native, id, &record)
	})
}

// ModelViewHit returns the mesh fragment under a component-local cell of the
// last painted frame. The Boolean reports a hit.
func (tree *Tree) ModelViewHit(node Node, cell Point) (SpatialCellHit, bool, error) {
	var out C.ArgandSpatialCellHit
	var found C.bool
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_model_view_hit(native, id, cell.native(), &found, &out)
	})
	return SpatialCellHit{SamplePosition: pointFromNative(out.sample_position),
		Sample: spatialSampleFromNative(out.sample)}, bool(found), err
}
