//go:build argand_spatial

package argand

/*
#include <argand/backdrop.h>
*/
import "C"

import "unsafe"

// CameraPose is a position with yaw, pitch and roll in degrees.
type CameraPose struct {
	Position         Vec3
	Yaw, Pitch, Roll float64
}

func (pose CameraPose) native() C.ArgandCameraPose {
	return C.ArgandCameraPose{position: pose.Position.native(), yaw: C.double(pose.Yaw), pitch: C.double(pose.Pitch),
		roll: C.double(pose.Roll)}
}

func cameraPoseFromNative(pose C.ArgandCameraPose) CameraPose {
	return CameraPose{Position: vecFromNative(pose.position), Yaw: float64(pose.yaw), Pitch: float64(pose.pitch),
		Roll: float64(pose.roll)}
}

// FlightStepKind is one manoeuvre of a scripted flight.
type FlightStepKind uint32

const (
	FlightCruise FlightStepKind = C.ARGAND_FLIGHT_CRUISE
	FlightTurn   FlightStepKind = C.ARGAND_FLIGHT_TURN
	FlightClimb  FlightStepKind = C.ARGAND_FLIGHT_CLIMB
	FlightDive   FlightStepKind = C.ARGAND_FLIGHT_DIVE
	FlightRoll   FlightStepKind = C.ARGAND_FLIGHT_ROLL
	FlightOrbit  FlightStepKind = C.ARGAND_FLIGHT_ORBIT
)

// FlightPlanKind selects steps, a constant cruise or an orbit.
type FlightPlanKind uint32

const (
	FlightPlanSteps  FlightPlanKind = C.ARGAND_FLIGHT_PLAN_STEPS
	FlightPlanCruise FlightPlanKind = C.ARGAND_FLIGHT_PLAN_CRUISE
	FlightPlanOrbit  FlightPlanKind = C.ARGAND_FLIGHT_PLAN_ORBIT
)

// FlightProfile selects constant turn rates or eased rates.
type FlightProfile uint32

const (
	FlightConstantRate FlightProfile = C.ARGAND_FLIGHT_CONSTANT_RATE
	FlightEased        FlightProfile = C.ARGAND_FLIGHT_EASED
)

// FlightOrbitLaw is how an orbit plan's radius changes.
type FlightOrbitLaw uint32

const (
	FlightOrbitStable  FlightOrbitLaw = C.ARGAND_FLIGHT_ORBIT_STABLE
	FlightOrbitEscape  FlightOrbitLaw = C.ARGAND_FLIGHT_ORBIT_ESCAPE
	FlightOrbitFalling FlightOrbitLaw = C.ARGAND_FLIGHT_ORBIT_FALLING
)

// FlightStep is one manoeuvre. Degrees is the yaw change of a turn, the pitch
// change of a climb or dive, the roll of a roll and the sweep of an orbit
// (zero: a full circle). A Coordinated turn banks by Bank degrees. Yaw, Pitch
// and Roll are further changes in degrees made at the same time as the
// kind's own (Pitch positive climbs); on an orbit step they turn the view away from the target.
type FlightStep struct {
	Kind                                       FlightStepKind
	DurationUs                                 uint64
	Speed, Degrees, Bank                       float64
	Coordinated                                bool
	Target                                     Vec3
	Radius, ApproachRate, AimRate, Growth, Bob float64
	Yaw, Pitch, Roll                           float64
}

func (step FlightStep) native() C.ArgandFlightStep {
	return C.ArgandFlightStep{kind: C.ArgandFlightStepKind(step.Kind), duration_us: C.ArgandTimeUs(step.DurationUs),
		speed: C.double(step.Speed), degrees: C.double(step.Degrees), bank: C.double(step.Bank),
		coordinated: C.bool(step.Coordinated), target: step.Target.native(), radius: C.double(step.Radius),
		approach_rate: C.double(step.ApproachRate), aim_rate: C.double(step.AimRate), growth: C.double(step.Growth),
		bob: C.double(step.Bob), yaw: C.double(step.Yaw), pitch: C.double(step.Pitch), roll: C.double(step.Roll)}
}

// FlightOrbitPlan circles Target from the origin's position, looking at it.
type FlightOrbitPlan struct {
	Law                                  FlightOrbitLaw
	Target                               Vec3
	PeriodSeconds, RadialRate, MinRadius float64
	Bank, BankSeconds                    float64
}

// FlightPlan is a camera path as a value: the pose follows from Origin and
// the elapsed time. Steps run in order and the last pose holds after them,
// or with Repeat play again from the pose reached; a cruise travels at
// CruiseSpeed along the heading (the origin's unless Heading); an orbit
// follows Orbit. Look is a head offset (yaw, pitch, roll).
type FlightPlan struct {
	Kind                       FlightPlanKind
	Origin                     CameraPose
	Steps                      []FlightStep
	Profile                    FlightProfile
	Easing                     Easing
	Quadrature                 uint32
	PitchMin, PitchMax         float64
	CruiseSpeed                float64
	Heading                    bool
	HeadingYaw, HeadingPitch   float64
	Orbit                      FlightOrbitPlan
	TargetOffset, Look         Vec3
	LookPitchMin, LookPitchMax float64
	Repeat                     bool
}

// native builds the plan with its steps in arena, which must outlive every
// native read of the plan.
func (plan *FlightPlan) native(arena *RawArena) (*C.ArgandFlightPlan, error) {
	records, err := nativeSlice[C.ArgandFlightPlan](arena, 1)
	if err != nil {
		return nil, err
	}
	steps, err := nativeSlice[C.ArgandFlightStep](arena, len(plan.Steps))
	if err != nil {
		return nil, err
	}
	for index, step := range plan.Steps {
		steps[index] = step.native()
	}
	orbit := plan.Orbit
	records[0] = C.ArgandFlightPlan{kind: C.ArgandFlightPlanKind(plan.Kind), origin: plan.Origin.native(),
		steps: unsafe.SliceData(steps), step_count: C.size_t(len(steps)), profile: C.ArgandFlightProfile(plan.Profile),
		easing: C.ArgandEasing(plan.Easing), quadrature: C.uint(plan.Quadrature), pitch_min: C.double(plan.PitchMin),
		pitch_max: C.double(plan.PitchMax), cruise_speed: C.double(plan.CruiseSpeed), heading: C.bool(plan.Heading),
		heading_yaw: C.double(plan.HeadingYaw), heading_pitch: C.double(plan.HeadingPitch),
		orbit: C.ArgandFlightOrbit{law: C.ArgandFlightOrbitLaw(orbit.Law), target: orbit.Target.native(),
			period_seconds: C.double(orbit.PeriodSeconds), radial_rate: C.double(orbit.RadialRate),
			min_radius: C.double(orbit.MinRadius), bank: C.double(orbit.Bank), bank_seconds: C.double(orbit.BankSeconds)},
		target_offset: plan.TargetOffset.native(), look: plan.Look.native(),
		look_pitch_min: C.double(plan.LookPitchMin), look_pitch_max: C.double(plan.LookPitchMax), repeat: C.bool(plan.Repeat)}
	return &records[0], nil
}

func (plan *FlightPlan) with(call func(*C.ArgandFlightPlan) C.ArgandResult) error {
	if err := ensureABI(); err != nil {
		return err
	}
	arena := &RawArena{}
	defer arena.close()
	native, err := plan.native(arena)
	if err != nil {
		return err
	}
	return check(call(native))
}

// Pose returns the camera pose elapsedUs into the plan with the stock math.
func (plan FlightPlan) Pose(elapsedUs uint64) (CameraPose, error) {
	var out C.ArgandCameraPose
	err := plan.with(func(native *C.ArgandFlightPlan) C.ArgandResult {
		return C.argand_flight_pose(native, C.ArgandTimeUs(elapsedUs), nil, &out)
	})
	return cameraPoseFromNative(out), err
}

// Duration returns the scripted duration in microseconds; zero for cruise and
// orbit plans.
func (plan FlightPlan) Duration() (uint64, error) {
	var out C.ArgandTimeUs
	err := plan.with(func(native *C.ArgandFlightPlan) C.ArgandResult { return C.argand_flight_duration(native, &out) })
	return uint64(out), err
}

// BackdropView is how backdrop layers are seen: the size in cells, the clock,
// the background, the camera, the horizontal field of view in degrees and the
// depth range (zero values are stock: the frame's size, 60 degrees and depths
// 0.1 to 1000). With a Flight the camera moves by itself: every render
// samples the plan at Time - FlightStartUs into the camera, and ExposureUs
// earlier into the previous pose for trails, so a mounted backdrop flies with
// no per-frame work. Camera and Previous are then not used.
type BackdropView struct {
	Size                            Size
	Time                            uint64
	Background                      Color
	Camera                          CameraPose
	Previous                        *CameraPose
	FOVDegrees, NearDepth, FarDepth float64
	Flight                          *FlightPlan
	FlightStartUs, ExposureUs       uint64
}

func (view BackdropView) native(arena *RawArena) (C.ArgandBackdropView, error) {
	native := C.ArgandBackdropView{size: view.Size.native(), time: C.ArgandTimeUs(view.Time),
		background: view.Background.native(), camera: view.Camera.native(), fov_degrees: C.double(view.FOVDegrees),
		near_depth: C.double(view.NearDepth), far_depth: C.double(view.FarDepth),
		flight_start_us: C.ArgandTimeUs(view.FlightStartUs), exposure_us: C.ArgandTimeUs(view.ExposureUs)}
	if view.Previous != nil {
		native.previous, native.has_previous = view.Previous.native(), true
	}
	if view.Flight != nil {
		plan, err := view.Flight.native(arena)
		if err != nil {
			return native, err
		}
		native.flight = plan
	}
	return native, nil
}

// StarSource places a starfield's stars.
type StarSource uint32

const (
	// StarsLattice fills space with PerCell stars per cell within Radius.
	StarsLattice StarSource = C.ARGAND_STARS_LATTICE
	// StarsList places Count stars in the cube of half-size Radius.
	StarsList StarSource = C.ARGAND_STARS_LIST
)

// StarCull selects the lattice cells a starfield visits.
type StarCull uint32

const (
	StarsSphere StarCull = C.ARGAND_STARS_SPHERE
	StarsCube   StarCull = C.ARGAND_STARS_CUBE
)

// StarOutput selects glyph cells or braille dots.
type StarOutput uint32

const (
	StarsGlyphs StarOutput = C.ARGAND_STARS_GLYPHS
	StarsDots   StarOutput = C.ARGAND_STARS_DOTS
)

// StarStyle is the stock star look as data. A star takes
// Palette[floor(hue * len)] when a palette is given, else Color (transparent:
// a pale white); its alpha fades toward the layer's radius, scaled by its
// luminance, by Alpha (zero: 1) and by the twinkle, and as the twinkle rises
// the color moves toward Peak (transparent: no change). Glyph (zero: U+00B7)
// is for glyph layers; a nonzero TrailAlpha draws a trail when the view or the
// star has a previous position.
type StarStyle struct {
	Color      Color
	Palette    []Color
	Peak       Color
	Glyph      rune
	Alpha      float64
	TrailAlpha float64
	Twinkle    Twinkle
	// Glyphs are the glyphs of stars whose light reaches 0.45, 0.62 and 0.8,
	// in place of Glyph (zero keeps the glyph below it), on glyph layers.
	Glyphs [3]rune
	// TrailByLight scales the trail's alpha by the star's light, so near
	// stars streak and far ones barely do.
	TrailByLight bool
}

// StarDrift carries every star along Velocity (world units a second) by the
// view's time, wrapped into the cube of half-size Wrap (zero: the layer's
// radius) around the camera; with TrailUs each star reports where it was that
// much earlier.
type StarDrift struct {
	Velocity Vec3
	Wrap     float64
	TrailUs  uint64
}

// StarLayer is a stock starfield with no callbacks. Zero values are stock: a
// cell size of 10, a radius of 100, one star per cell. The layer's mix rules
// and dot tag are stock.
type StarLayer struct {
	Source             StarSource
	CellSize, Radius   float64
	PerCell, MaxExtent uint32
	Cull               StarCull
	MirrorZ            bool
	Count              int
	Output             StarOutput
	TrailLimit         float64
	Style              StarStyle
	Drift              StarDrift
}

// BackdropLayer is one data-only layer: Stars, or Cells for stock twinkling
// cells fixed to the screen. Field layers, callback starfields and cells and
// paint layers are in the raw layer.
type BackdropLayer struct {
	Stars *StarLayer
	Cells *CellStars
}

func (layer BackdropLayer) native(arena *RawArena, out *C.ArgandBackdropLayer) error {
	switch {
	case layer.Stars != nil && layer.Cells == nil:
		star := layer.Stars
		palette, err := arenaColors(arena, star.Style.Palette)
		if err != nil {
			return err
		}
		out.kind = C.ARGAND_BACKDROP_LAYER_STARS
		out.stars = C.ArgandStarfield{source: C.ArgandStarSource(star.Source), cell_size: C.double(star.CellSize),
			radius: C.double(star.Radius), per_cell: C.uint(star.PerCell), max_extent: C.uint(star.MaxExtent),
			cull: C.ArgandStarCull(star.Cull), mirror_z: C.bool(star.MirrorZ), count: C.size_t(star.Count),
			output: C.ArgandStarOutput(star.Output), trail_limit: C.double(star.TrailLimit),
			style: C.ArgandStarStyle{color: star.Style.Color.native(), palette: palette,
				palette_count: C.size_t(len(star.Style.Palette)), peak: star.Style.Peak.native(),
				glyph: C.uint32_t(star.Style.Glyph), alpha: C.double(star.Style.Alpha),
				trail_alpha: C.double(star.Style.TrailAlpha), twinkle: star.Style.Twinkle.native(),
				glyphs: [3]C.uint32_t{C.uint32_t(star.Style.Glyphs[0]), C.uint32_t(star.Style.Glyphs[1]),
					C.uint32_t(star.Style.Glyphs[2])},
				trail_by_light: C.bool(star.Style.TrailByLight)},
			drift: C.ArgandStarDrift{velocity: star.Drift.Velocity.native(), wrap: C.double(star.Drift.Wrap),
				trail_us: C.ArgandTimeUs(star.Drift.TrailUs)}}
		return nil
	case layer.Cells != nil && layer.Stars == nil:
		stars, err := layer.Cells.native(arena)
		if err != nil {
			return err
		}
		out.kind = C.ARGAND_BACKDROP_LAYER_CELLS
		out.cells.stars = stars
		return nil
	}
	return InvalidArgument
}

// BackdropOptions are layers seen through a view. A zero RepaintUs repaints a
// mounted backdrop 30 times a second when the view flies or a layer twinkles
// or drifts (BackdropAnimates), and otherwise only when the tree repaints it.
type BackdropOptions struct {
	Layers    []BackdropLayer
	View      BackdropView
	RepaintUs uint64
}

// native builds the options with every array they point at in arena.
func (options BackdropOptions) native(arena *RawArena) (*C.ArgandBackdropOptions, error) {
	records, err := nativeSlice[C.ArgandBackdropOptions](arena, 1)
	if err != nil {
		return nil, err
	}
	layers, err := nativeSlice[C.ArgandBackdropLayer](arena, len(options.Layers))
	if err != nil {
		return nil, err
	}
	for index, layer := range options.Layers {
		if err := layer.native(arena, &layers[index]); err != nil {
			return nil, err
		}
	}
	view, err := options.View.native(arena)
	if err != nil {
		return nil, err
	}
	records[0] = C.ArgandBackdropOptions{layers: unsafe.SliceData(layers), count: C.size_t(len(layers)), view: view,
		repaint_us: C.ArgandTimeUs(options.RepaintUs)}
	return &records[0], nil
}

// RenderBackdrop renders the layers in order into frame, which takes the
// view's size.
func RenderBackdrop(options BackdropOptions, frame *OffscreenFrame) error {
	if err := ensureABI(); err != nil {
		return err
	}
	arena := &RawArena{}
	defer arena.close()
	native, err := options.native(arena)
	if err != nil {
		return err
	}
	return frame.call(func(target *C.ArgandFrame) C.ArgandResult {
		return C.argand_backdrop_render(native.layers, native.count, &native.view, target)
	})
}

// BackdropAnimates reports whether a render of the layers under the view
// changes with time by itself: the view flies, a stock layer twinkles or a
// starfield drifts.
func BackdropAnimates(options BackdropOptions) bool {
	if ensureABI() != nil {
		return false
	}
	arena := &RawArena{}
	defer arena.close()
	native, err := options.native(arena)
	if err != nil {
		return false
	}
	return bool(C.argand_backdrop_animates(native.layers, native.count, &native.view))
}

// MountBackdrop mounts a leaf that renders the layers into its own cells at
// every paint, at the tree's time. The node keeps the palettes, glyph lists,
// flight plan and steps until it is removed or set again.
func (tree *Tree) MountBackdrop(parent Node, mount MountOptions, options BackdropOptions) (Node, error) {
	return tree.mountLeased(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := options.native(held.storage(tree.state))
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_backdrop_mount(native, parent, mount.native(), record, out)
	})
}

// SetBackdrop replaces every option of a mounted backdrop.
func (tree *Tree) SetBackdrop(node Node, options BackdropOptions) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		held := &lease{}
		record, err := options.native(held.storage(tree.state))
		if err != nil {
			held.release()
			return nativeStatus(err)
		}
		status := C.argand_backdrop_set(native, id, record)
		if status == C.ARGAND_RESULT_OK {
			tree.state.keep(id, leaseOptions, held)
		} else {
			held.release()
		}
		return status
	})
}
