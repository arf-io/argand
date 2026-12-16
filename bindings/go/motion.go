package argand

/*
#include <argand/panel_transform.h>

static ArgandStatus go_path_length(const ArgandPoint *points, size_t count, int closed,
                                ArgandRepeat boundary, double *out)
{
    const ArgandPath path = {points, count, closed, boundary};
    return argand_path_length(&path, out);
}

static ArgandStatus go_path_sample(const ArgandPoint *points, size_t count, int closed,
                                ArgandRepeat boundary, double distance, ArgandPathSample *out)
{
    const ArgandPath path = {points, count, closed, boundary};
    return argand_path_sample(&path, distance, out);
}
*/
import "C"

import "unsafe"

// Vec3 is a position or direction with three components.
type Vec3 struct{ X, Y, Z float64 }

func (value Vec3) native() C.ArgandVec3 {
	return C.ArgandVec3{x: C.double(value.X), y: C.double(value.Y), z: C.double(value.Z)}
}

func vecFromNative(value C.ArgandVec3) Vec3 {
	return Vec3{X: float64(value.x), Y: float64(value.y), Z: float64(value.z)}
}

// Path follows the straight segments between consecutive points.
// Closed paths include the segment from the last point to the first.
type Path struct {
	Points   []ContinuousPoint
	Closed   bool
	Boundary Repeat
}

type PathSample struct {
	Position, Tangent ContinuousPoint
	Distance, Length  float64
}

func (path Path) nativePoints() ([]C.ArgandPoint, C.int) {
	points := make([]C.ArgandPoint, len(path.Points))
	for i, point := range path.Points {
		points[i] = point.native()
	}
	var closed C.int
	if path.Closed {
		closed = 1
	}
	return points, closed
}

func (path Path) Length() (float64, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	points, closed := path.nativePoints()
	var length C.double
	status := C.go_path_length(unsafe.SliceData(points), C.size_t(len(points)), closed, C.ArgandRepeat(path.Boundary), &length)
	return float64(length), animationError(status)
}

// Sample resolves distance using the boundary policy and returns a travel tangent.
func (path Path) Sample(distance float64) (PathSample, error) {
	if err := ensureABI(); err != nil {
		return PathSample{}, err
	}
	points, closed := path.nativePoints()
	var sample C.ArgandPathSample
	status := C.go_path_sample(unsafe.SliceData(points), C.size_t(len(points)), closed, C.ArgandRepeat(path.Boundary),
		C.double(distance), &sample)
	return PathSample{Position: plotPointFromNative(sample.position), Tangent: plotPointFromNative(sample.tangent),
		Distance: float64(sample.distance), Length: float64(sample.length)}, animationError(status)
}

// PanelPose scales and rotates around Anchor, then translates by Offset.
// Positive turns rotate clockwise in terminal coordinates.
type PanelPose struct {
	Anchor, Offset, Scale ContinuousPoint
	Turns, Opacity        float64
}

func (pose PanelPose) native() C.ArgandPanelPose {
	return C.ArgandPanelPose{anchor: pose.Anchor.native(), offset: pose.Offset.native(), scale: pose.Scale.native(),
		turns: C.double(pose.Turns), opacity: C.double(pose.Opacity)}
}

func panelPoseFromNative(pose C.ArgandPanelPose) PanelPose {
	return PanelPose{Anchor: plotPointFromNative(pose.anchor), Offset: plotPointFromNative(pose.offset),
		Scale: plotPointFromNative(pose.scale), Turns: float64(pose.turns), Opacity: float64(pose.opacity)}
}

func (pose PanelPose) Project(point ContinuousPoint) (ContinuousPoint, error) {
	if err := ensureABI(); err != nil {
		return ContinuousPoint{}, err
	}
	native := pose.native()
	var out C.ArgandPoint
	status := C.argand_panel_project_point(&native, point.native(), &out)
	return plotPointFromNative(out), check(status)
}

type PanelTransition struct {
	From, To            PanelPose
	DelayUs, DurationUs uint64
	Easing              Easing
}

// Sample returns the eased pose at elapsedUs. Reduced motion selects To.
func (transition PanelTransition) Sample(elapsedUs uint64, motion Motion) (PanelPose, error) {
	if err := ensureABI(); err != nil {
		return PanelPose{}, err
	}
	native := C.ArgandPanelTransition{from: transition.From.native(), to: transition.To.native(),
		delay_us: C.ArgandTimeUs(transition.DelayUs), duration_us: C.ArgandTimeUs(transition.DurationUs),
		easing: C.ArgandEasing(transition.Easing)}
	var out C.ArgandPanelPose
	status := C.argand_panel_pose_at(&native, C.ArgandTimeUs(elapsedUs), C.ArgandMotionPolicy(motion), &out)
	return panelPoseFromNative(out), check(status)
}
