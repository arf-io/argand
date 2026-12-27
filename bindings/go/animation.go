package argand

/*
#include <argand/animation.h>

static ArgandStatus go_keyframes_sample(const ArgandKeyframe *keys, size_t count,
                                    uint64_t delay, ArgandRepeat repeat, uint64_t elapsed,
                                    ArgandAnimationSample *out)
{
    const ArgandKeyframeTrack track = {keys, count, delay, repeat};
    return argand_keyframes_sample(&track, elapsed, out);
}
*/
import "C"

import "unsafe"

type Easing uint32

const (
	Linear     Easing = C.ARGAND_LINEAR
	EaseIn     Easing = C.ARGAND_EASE_IN
	EaseOut    Easing = C.ARGAND_EASE_OUT
	EaseInOut  Easing = C.ARGAND_EASE_IN_OUT
	Smooth     Easing = C.ARGAND_SMOOTH
	Smoother   Easing = C.ARGAND_SMOOTHER
	Sine       Easing = C.ARGAND_SINE
	StepStart  Easing = C.ARGAND_STEP_START
	StepEnd    Easing = C.ARGAND_STEP_END
	CubicInOut Easing = C.ARGAND_CUBIC_IN_OUT
	BounceOut  Easing = C.ARGAND_BOUNCE_OUT
	// SpringEasing eases like a spring with little friction; Spring is a segment that can be retargeted.
	SpringEasing Easing = C.ARGAND_SPRING
)

type Repeat uint32

const (
	Once     Repeat = C.ARGAND_ONCE
	Loop     Repeat = C.ARGAND_LOOP
	PingPong Repeat = C.ARGAND_PING_PONG
)

type AnimationPhase uint32

const (
	Delayed  AnimationPhase = C.ARGAND_DELAYED
	Running  AnimationPhase = C.ARGAND_RUNNING
	Finished AnimationPhase = C.ARGAND_FINISHED
)

type Tween struct {
	From, To            float64
	DurationUs, DelayUs uint64
	Easing              Easing
	Repeat              Repeat
}

type AnimationSample struct {
	Value, Progress float64
	Iteration       uint64
	Phase           AnimationPhase
	Direction       int32
}

// Ease evaluates the curve at a finite progress in [0, 1].
func Ease(easing Easing, progress float64) (float64, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	var out C.double
	status := C.argand_ease(C.ArgandEasing(easing), C.double(progress), &out)
	return float64(out), animationError(status)
}

// SampleTween evaluates a scalar tween at caller-owned local time in microseconds.
func SampleTween(tween Tween, elapsedUs uint64) (AnimationSample, error) {
	if err := ensureABI(); err != nil {
		return AnimationSample{}, err
	}
	native := tween.native()
	var sample C.ArgandAnimationSample
	status := C.argand_tween_sample(&native, C.uint64_t(elapsedUs), &sample)
	return animationSample(sample, status)
}

// Keyframe describes a value and the easing of the segment starting at AtUs.
type Keyframe struct {
	AtUs   uint64
	Value  float64
	Easing Easing
}

func (key Keyframe) native() C.ArgandKeyframe {
	return C.ArgandKeyframe{at_us: C.uint64_t(key.AtUs), value: C.double(key.Value), easing: C.ArgandEasing(key.Easing)}
}

type KeyframeTrack struct {
	Keys    []Keyframe
	DelayUs uint64
	Repeat  Repeat
}

// SampleKeyframes samples a caller-timed track whose first key is at zero.
// Later keys must have strictly increasing times. A single key plays once.
func SampleKeyframes(track KeyframeTrack, elapsedUs uint64) (AnimationSample, error) {
	if err := ensureABI(); err != nil {
		return AnimationSample{}, err
	}
	keys := make([]C.ArgandKeyframe, len(track.Keys))
	for i, key := range track.Keys {
		keys[i] = key.native()
	}
	var sample C.ArgandAnimationSample
	status := C.go_keyframes_sample(unsafe.SliceData(keys), C.size_t(len(keys)),
		C.uint64_t(track.DelayUs), C.ArgandRepeat(track.Repeat), C.uint64_t(elapsedUs), &sample)
	return animationSample(sample, status)
}

func animationSample(sample C.ArgandAnimationSample, status C.ArgandStatus) (AnimationSample, error) {
	if err := animationError(status); err != nil {
		return AnimationSample{}, err
	}
	return AnimationSample{
		Value: float64(sample.value), Progress: float64(sample.progress),
		Iteration: uint64(sample.iteration), Phase: AnimationPhase(sample.phase),
		Direction: int32(sample.direction),
	}, nil
}

func animationError(status C.ArgandStatus) error {
	switch status {
	case C.ARGAND_OK:
		return nil
	case C.ARGAND_INVALID_ARGUMENT:
		return InvalidArgument
	case C.ARGAND_OUT_OF_RANGE:
		return OutOfRange
	default:
		return Result(status)
	}
}

func (tween Tween) native() C.ArgandTween {
	return C.ArgandTween{
		from: C.double(tween.From), to: C.double(tween.To),
		duration_us: C.uint64_t(tween.DurationUs), delay_us: C.uint64_t(tween.DelayUs),
		easing: C.ArgandEasing(tween.Easing), repeat: C.ArgandRepeat(tween.Repeat),
	}
}

type PlaybackState uint32

const (
	PlaybackPlaying   PlaybackState = C.ARGAND_PLAYING
	PlaybackPaused    PlaybackState = C.ARGAND_PAUSED
	PlaybackCancelled PlaybackState = C.ARGAND_CANCELLED
)

// Playback maps host time to local microseconds. Transitions return a new value.
// Construct it with NewPlayback. Failed transitions return the original value.
type Playback struct {
	native  C.ArgandPlayback
	started bool
}

func NewPlayback(nowUs uint64) (Playback, error) {
	if err := ensureABI(); err != nil {
		return Playback{}, err
	}
	var playback Playback
	err := animationError(C.argand_playback_init(&playback.native, C.uint64_t(nowUs)))
	playback.started = err == nil
	return playback, err
}

func (playback Playback) State() (PlaybackState, error) {
	if !playback.started {
		return 0, InvalidArgument
	}
	return PlaybackState(playback.native.state), nil
}

func (playback Playback) Elapsed(nowUs uint64) (uint64, error) {
	if !playback.started {
		return 0, InvalidArgument
	}
	var elapsed C.uint64_t
	err := animationError(C.argand_playback_elapsed(&playback.native, C.uint64_t(nowUs), &elapsed))
	return uint64(elapsed), err
}

func (playback Playback) transition(call func(*C.ArgandPlayback) C.ArgandStatus) (Playback, error) {
	if !playback.started {
		return playback, InvalidArgument
	}
	err := animationError(call(&playback.native))
	return playback, err
}

func (playback Playback) Pause(nowUs uint64) (Playback, error) {
	return playback.transition(func(native *C.ArgandPlayback) C.ArgandStatus {
		return C.argand_playback_pause(native, C.uint64_t(nowUs))
	})
}

func (playback Playback) Resume(nowUs uint64) (Playback, error) {
	return playback.transition(func(native *C.ArgandPlayback) C.ArgandStatus {
		return C.argand_playback_resume(native, C.uint64_t(nowUs))
	})
}

func (playback Playback) Seek(nowUs, elapsedUs uint64) (Playback, error) {
	return playback.transition(func(native *C.ArgandPlayback) C.ArgandStatus {
		return C.argand_playback_seek(native, C.uint64_t(nowUs), C.uint64_t(elapsedUs))
	})
}

func (playback Playback) Cancel(nowUs uint64) (Playback, error) {
	return playback.transition(func(native *C.ArgandPlayback) C.ArgandStatus {
		return C.argand_playback_cancel(native, C.uint64_t(nowUs))
	})
}

type SpringTuning struct {
	ResponseUs                           uint64
	PositionTolerance, VelocityTolerance float64
}

type SpringSample struct {
	Value, Velocity float64
	Phase           AnimationPhase
}

type RetargetPolicy uint32

const (
	RetargetKeepVelocity  RetargetPolicy = C.ARGAND_RETARGET_KEEP_VELOCITY
	RetargetResetVelocity RetargetPolicy = C.ARGAND_RETARGET_RESET_VELOCITY
	RetargetSettle        RetargetPolicy = C.ARGAND_RETARGET_SETTLE
)

// Spring is a critically damped scalar segment. Retarget returns a new segment.
type Spring struct{ native C.ArgandSpring }

func NewSpring(tuning SpringTuning, value, velocity, target float64, startUs uint64) (Spring, error) {
	if err := ensureABI(); err != nil {
		return Spring{}, err
	}
	settings := C.ArgandSpringTuning{response_us: C.uint64_t(tuning.ResponseUs),
		position_tolerance: C.double(tuning.PositionTolerance), velocity_tolerance: C.double(tuning.VelocityTolerance)}
	var spring Spring
	status := C.argand_spring_init(&spring.native, settings, C.double(value), C.double(velocity),
		C.double(target), C.uint64_t(startUs))
	return spring, animationError(status)
}

func (spring Spring) Sample(nowUs uint64, reducedMotion bool) (SpringSample, error) {
	var out C.ArgandSpringSample
	status := C.argand_spring_sample(&spring.native, C.uint64_t(nowUs), C.bool(reducedMotion), &out)
	return SpringSample{Value: float64(out.value), Velocity: float64(out.velocity), Phase: AnimationPhase(out.phase)},
		animationError(status)
}

func (spring Spring) Retarget(nowUs uint64, target float64, policy RetargetPolicy) (Spring, error) {
	status := C.argand_spring_retarget(&spring.native, C.uint64_t(nowUs), C.double(target), C.ArgandRetargetPolicy(policy))
	return spring, animationError(status)
}
