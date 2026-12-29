package argand

/*
#include <argand/text_effect.h>

extern ArgandResult argandGoTextTransform(uintptr_t handle, ArgandTextEffectSample *sample, ArgandTextPose *pose);

static ArgandResult go_text_transform(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    return argandGoTextTransform((uintptr_t)context, (ArgandTextEffectSample *)sample, pose);
}

static void go_text_set_transform(ArgandTextEffect *effect, uintptr_t handle)
{
    effect->transform = go_text_transform;
    effect->context = (void *)handle;
}
*/
import "C"

import (
	"runtime/cgo"
	"unsafe"
)

type TextEffectOrder uint32

const (
	TextLogical        TextEffectOrder = C.ARGAND_TEXT_EFFECT_LOGICAL
	TextReverseLogical TextEffectOrder = C.ARGAND_TEXT_EFFECT_REVERSE_LOGICAL
	TextVisual         TextEffectOrder = C.ARGAND_TEXT_EFFECT_VISUAL
	TextReverseVisual  TextEffectOrder = C.ARGAND_TEXT_EFFECT_REVERSE_VISUAL
	TextRows           TextEffectOrder = C.ARGAND_TEXT_EFFECT_ROWS
	TextColumns        TextEffectOrder = C.ARGAND_TEXT_EFFECT_COLUMNS
	TextDiagonals      TextEffectOrder = C.ARGAND_TEXT_EFFECT_DIAGONALS
	TextRings          TextEffectOrder = C.ARGAND_TEXT_EFFECT_RINGS
	TextSpiral         TextEffectOrder = C.ARGAND_TEXT_EFFECT_SPIRAL
	TextRandom         TextEffectOrder = C.ARGAND_TEXT_EFFECT_RANDOM
	TextSpread         TextEffectOrder = C.ARGAND_TEXT_EFFECT_SPREAD
)

type TextVisibility uint32

const (
	TextReveal  TextVisibility = C.ARGAND_TEXT_REVEAL
	TextHide    TextVisibility = C.ARGAND_TEXT_HIDE
	TextVisible TextVisibility = C.ARGAND_TEXT_VISIBLE
)

type TextGlyphEffectKind uint32

const (
	TextOriginalGlyphs TextGlyphEffectKind = C.ARGAND_TEXT_ORIGINAL_GLYPHS
	TextScramble       TextGlyphEffectKind = C.ARGAND_TEXT_SCRAMBLE
	TextFlipboard      TextGlyphEffectKind = C.ARGAND_TEXT_FLIPBOARD
)

type TextGlyphEffect struct {
	Kind       TextGlyphEffectKind
	Alphabet   []string
	IntervalUs uint64
	Rotations  uint32
}

type TextTrails struct {
	Count     uint32
	SpacingUs uint64
	Decay     float64
}

type TextPose struct {
	Glyph      string
	Offset     ContinuousPoint
	Opacity    float64
	HueDegrees float64
}

// TextEffectSample is a copy of a running cluster and its local clock.
// The sample and its glyph can outlive the callback.
type TextEffectSample struct {
	Cluster                        LayoutCluster
	VisualIndex, LogicalIndex      uint
	Rank, Count                    uint
	LineBegin, LineEnd             int32
	ElapsedUs, LocalUs, DurationUs uint64
	Progress, Travel               float64
	Seed, Identity                 uint64
}

type TextMotion struct {
	Travel, Orbit                             ContinuousPoint
	PhaseTurns, Cycles, RankTurns, HueDegrees float64
	Easing                                    Easing
	SeededPhase                               bool
}

func (sample TextEffectSample) poseClock() C.ArgandTextEffectSample {
	return C.ArgandTextEffectSample{rank: C.size_t(sample.Rank), local_us: C.ArgandTimeUs(sample.LocalUs),
		progress: C.double(sample.Progress), travel: C.double(sample.Travel),
		seed: C.uint64_t(sample.Seed), identity: C.uint64_t(sample.Identity)}
}

func (pose TextPose) nativePlacement() C.ArgandTextPose {
	return C.ArgandTextPose{offset: pose.Offset.native(), opacity: C.double(pose.Opacity), hue_degrees: C.double(pose.HueDegrees)}
}

func textPoseFromNative(glyph string, pose C.ArgandTextPose) TextPose {
	return TextPose{Glyph: glyph, Offset: ContinuousPoint{float64(pose.offset.x), float64(pose.offset.y)},
		Opacity: float64(pose.opacity), HueDegrees: float64(pose.hue_degrees)}
}

// Motion adds a travel-weighted translation, orbit, and hue rotation.
func (sample TextEffectSample) Motion(pose TextPose, motion TextMotion) (TextPose, error) {
	if err := ensureABI(); err != nil {
		return TextPose{}, err
	}
	clock, out := sample.poseClock(), pose.nativePlacement()
	native := C.ArgandTextMotion{travel: motion.Travel.native(), orbit: motion.Orbit.native(),
		phase_turns: C.double(motion.PhaseTurns), cycles: C.double(motion.Cycles),
		rank_turns: C.double(motion.RankTurns), hue_degrees: C.double(motion.HueDegrees),
		easing: C.ArgandEasing(motion.Easing), seeded_phase: C.bool(motion.SeededPhase)}
	if err := check(C.argand_text_pose_motion(&clock, &native, &out)); err != nil {
		return TextPose{}, err
	}
	return textPoseFromNative(pose.Glyph, out), nil
}

// Noise adds seeded, travel-weighted offsets sampled from the cluster clock.
func (sample TextEffectSample) Noise(pose TextPose, extent ContinuousPoint, intervalUs uint64, smooth bool) (TextPose, error) {
	if err := ensureABI(); err != nil {
		return TextPose{}, err
	}
	clock, out := sample.poseClock(), pose.nativePlacement()
	if err := check(C.argand_text_pose_noise(&clock, extent.native(), C.ArgandTimeUs(intervalUs), C.bool(smooth), &out)); err != nil {
		return TextPose{}, err
	}
	return textPoseFromNative(pose.Glyph, out), nil
}

// TextTransform updates the pose for a running cluster, including trail
// samples. Returned glyph bytes are copied for the rest of the draw.
type TextTransform func(sample TextEffectSample, pose TextPose) (TextPose, error)

type TextEffect struct {
	DelayUs, DurationUs uint64
	Schedule            TrackSchedule
	Order               TextEffectOrder
	Visibility          TextVisibility
	OpacityEasing       Easing
	Glyphs              TextGlyphEffect
	Seed                uint64
	Trails              TextTrails
	Transform           TextTransform
	// OrderFrom is where rings, spirals and spreads begin, in shares of the
	// way from the text's middle to its edges; OrderSpanUs is the time from
	// the first beginning to the last, in place of the schedule's stagger.
	OrderFrom    ContinuousPoint
	OrderReverse bool
	OrderSpanUs  uint64
	// Letters that leave their place, and what goes with them.
	Path   TextPath
	Light  TextLight
	Sparks TextSparks
	Extras []TextExtra
}

func (effect TextEffect) native(arena *RawArena) (C.ArgandTextEffect, error) {
	glyphs := effect.Glyphs
	alphabet, err := arenaByteViews(arena, glyphs.Alphabet)
	if err != nil {
		return C.ArgandTextEffect{}, err
	}
	path, err := effect.Path.native(arena)
	if err != nil {
		return C.ArgandTextEffect{}, err
	}
	sparks, err := effect.Sparks.native(arena)
	if err != nil {
		return C.ArgandTextEffect{}, err
	}
	extras, err := nativeSlice[C.ArgandTextExtra](arena, len(effect.Extras))
	if err != nil {
		return C.ArgandTextEffect{}, err
	}
	for index, extra := range effect.Extras {
		if extras[index], err = extra.native(arena); err != nil {
			return C.ArgandTextEffect{}, err
		}
	}
	return C.ArgandTextEffect{
		delay_us: C.ArgandTimeUs(effect.DelayUs), duration_us: C.ArgandTimeUs(effect.DurationUs),
		schedule: effect.Schedule.native(), order: C.ArgandTextEffectOrder(effect.Order),
		visibility: C.ArgandTextVisibility(effect.Visibility), opacity_easing: C.ArgandEasing(effect.OpacityEasing),
		glyphs: C.ArgandTextGlyphEffect{kind: C.ArgandTextGlyphEffectKind(glyphs.Kind), alphabet: unsafe.SliceData(alphabet),
			count: C.size_t(len(alphabet)), interval_us: C.ArgandTimeUs(glyphs.IntervalUs), rotations: C.uint32_t(glyphs.Rotations)},
		seed: C.uint64_t(effect.Seed), trails: C.ArgandTextTrails{count: C.uint32_t(effect.Trails.Count),
			spacing_us: C.ArgandTimeUs(effect.Trails.SpacingUs), decay: C.double(effect.Trails.Decay)},
		order_from: effect.OrderFrom.native(), order_reverse: C.bool(effect.OrderReverse),
		order_span_us: C.ArgandTimeUs(effect.OrderSpanUs), path: path, light: effect.Light.native(), sparks: sparks,
		extras: unsafe.SliceData(extras), extra_count: C.size_t(len(extras)),
	}, nil
}

type textTransformCall struct {
	arena     *RawArena
	transform TextTransform
	cause     error
}

//export argandGoTextTransform
func argandGoTextTransform(handle C.uintptr_t, sample *C.ArgandTextEffectSample, out *C.ArgandTextPose) (status C.ArgandResult) {
	call := cgo.Handle(handle).Value().(*textTransformCall)
	defer func() {
		if cause := recover(); cause != nil {
			call.cause = &PanicError{Value: cause}
			status = C.ARGAND_RESULT_CALLBACK_FAILED
		}
	}()
	cluster, err := layoutClusterFromNative(sample.cluster)
	if err != nil {
		return callbackResult(err)
	}
	glyph, err := copyBytes(out.glyph)
	if err != nil {
		return callbackResult(err)
	}
	pose, err := call.transform(TextEffectSample{
		Cluster: cluster, VisualIndex: uint(sample.visual_index), LogicalIndex: uint(sample.logical_index),
		Rank: uint(sample.rank), Count: uint(sample.count),
		LineBegin: int32(sample.line_begin), LineEnd: int32(sample.line_end),
		ElapsedUs: uint64(sample.elapsed_us), LocalUs: uint64(sample.local_us), DurationUs: uint64(sample.duration_us),
		Progress: float64(sample.progress), Travel: float64(sample.travel),
		Seed: uint64(sample.seed), Identity: uint64(sample.identity),
	}, textPoseFromNative(glyph, *out))
	if err != nil {
		call.cause = err
		return callbackResult(err)
	}
	native := pose.nativePlacement()
	native.glyph = out.glyph
	if pose.Glyph != glyph {
		native.glyph, err = arenaByteView(call.arena, pose.Glyph)
		if err != nil {
			return callbackResult(err)
		}
	}
	*out = native
	return C.ARGAND_RESULT_OK
}

func drawTextEffect(arena *RawArena, layout *TextLayout, options TextPaintOptions, effect TextEffect,
	draw func(*C.ArgandTextLayout, *C.ArgandTextPaintOptions, *C.ArgandTextEffect) C.ArgandResult) error {
	text, release, err := layout.borrow()
	if err != nil {
		return err
	}
	defer release()
	paint, err := options.native(arena)
	if err != nil {
		return err
	}
	native, err := effect.native(arena)
	if err != nil {
		return err
	}
	if effect.Transform == nil {
		return check(draw(text, &paint, &native))
	}
	call := textTransformCall{arena: arena, transform: effect.Transform}
	handle := cgo.NewHandle(&call)
	defer handle.Delete()
	C.go_text_set_transform(&native, C.uintptr_t(handle))
	err = check(draw(text, &paint, &native))
	if call.cause != nil {
		return &CallError{Native: err, Callbacks: []CallbackFailure{{Phase: "paint", Cause: call.cause}}}
	}
	return err
}

// PaintTextEffect evaluates and paints at the given caller time. Any error
// preserves the destination, including errors from a transform.
func (surface Surface) PaintTextEffect(at Point, layout *TextLayout, options TextPaintOptions, effect TextEffect) error {
	return surface.withView(func(arena *RawArena, view *C.ArgandSurfaceView) error {
		return drawTextEffect(arena, layout, options, effect, func(text *C.ArgandTextLayout, paint *C.ArgandTextPaintOptions, native *C.ArgandTextEffect) C.ArgandResult {
			return C.argand_text_effect_paint(view, at.native(), text, paint, native)
		})
	})
}

// PaintTextEffect draws in the component clip and uses the mounted owner.
func (context *Paint) PaintTextEffect(at Point, layout *TextLayout, options TextPaintOptions, effect TextEffect) error {
	if err := context.check(); err != nil {
		return err
	}
	context.scope.drawing = true
	defer func() { context.scope.drawing = false }()
	var arena RawArena
	defer arena.close()
	return drawTextEffect(&arena, layout, options, effect, func(text *C.ArgandTextLayout, paint *C.ArgandTextPaintOptions, native *C.ArgandTextEffect) C.ArgandResult {
		return C.argand_paint_text_effect(context.native, at.native(), text, paint, native)
	})
}
