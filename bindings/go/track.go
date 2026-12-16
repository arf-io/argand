package argand

/*
#include <argand/timeline.h>
*/
import "C"

import "unsafe"

// TrackRate is a nonnegative rational multiplier. The zero value means 1:1.
type TrackRate struct{ Numerator, Denominator uint32 }

func (rate TrackRate) native() C.ArgandTrackRate {
	return C.ArgandTrackRate{numerator: C.uint32_t(rate.Numerator), denominator: C.uint32_t(rate.Denominator)}
}

func LimitTrackRate(requested, minimum, maximum TrackRate) (TrackRate, error) {
	if err := ensureABI(); err != nil {
		return TrackRate{}, err
	}
	var out C.ArgandTrackRate
	status := C.argand_track_rate_limit(requested.native(), minimum.native(), maximum.native(), &out)
	return TrackRate{uint32(out.numerator), uint32(out.denominator)}, check(status)
}

type TrackEditKind uint32

const (
	TrackDwell TrackEditKind = C.ARGAND_TRACK_DWELL
	TrackSkip  TrackEditKind = C.ARGAND_TRACK_SKIP
)

type TrackEdit struct {
	Kind           TrackEditKind
	AtUs, LengthUs uint64
}

// TrackTime scales time, rounds down to the quantum and applies ordered edits.
type TrackTime struct {
	Rate      TrackRate
	Edits     []TrackEdit
	QuantumUs uint64
}

func (timing TrackTime) native(arena *RawArena) (C.ArgandTrackTime, error) {
	edits, err := nativeSlice[C.ArgandTrackEdit](arena, len(timing.Edits))
	if err != nil {
		return C.ArgandTrackTime{}, err
	}
	for i, edit := range timing.Edits {
		edits[i] = C.ArgandTrackEdit{kind: C.ArgandTrackEditKind(edit.Kind), at_us: C.ArgandTimeUs(edit.AtUs),
			length_us: C.ArgandTimeUs(edit.LengthUs)}
	}
	return C.ArgandTrackTime{rate: timing.Rate.native(), edits: unsafe.SliceData(edits),
		count: C.size_t(len(edits)), quantum_us: C.ArgandTimeUs(timing.QuantumUs)}, nil
}

func MapTrackTime(timing TrackTime, elapsedUs uint64) (uint64, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	var arena RawArena
	defer arena.close()
	native, err := timing.native(&arena)
	if err != nil {
		return 0, err
	}
	var out C.ArgandTimeUs
	status := C.argand_track_time(&native, C.ArgandTimeUs(elapsedUs), &out)
	return uint64(out), check(status)
}

// RandomTrack describes a deterministic, seeded source sampled in local time.
type RandomTrack struct {
	From, To                 float64
	IntervalUs, Seed, Stream uint64
	Smooth                   bool
}

func (track RandomTrack) native() C.ArgandRandomTrack {
	return C.ArgandRandomTrack{from: C.double(track.From), to: C.double(track.To),
		interval_us: C.ArgandTimeUs(track.IntervalUs), seed: C.uint64_t(track.Seed),
		stream: C.uint64_t(track.Stream), smooth: C.bool(track.Smooth)}
}

func SampleRandomTrack(track RandomTrack, atUs uint64) (float64, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	native := track.native()
	var out C.double
	status := C.argand_random_track_sample(&native, C.ArgandTimeUs(atUs), &out)
	return float64(out), check(status)
}

type TrackSchedule struct {
	StaggerUs, JitterUs, DurationVariationUs uint64
	BatchSize, Seed                          uint64
}

type TrackSlot struct{ DelayUs, SpanUs uint64 }

func (schedule TrackSchedule) native() C.ArgandTrackSchedule {
	return C.ArgandTrackSchedule{stagger_us: C.ArgandTimeUs(schedule.StaggerUs),
		jitter_us: C.ArgandTimeUs(schedule.JitterUs), duration_variation_us: C.ArgandTimeUs(schedule.DurationVariationUs),
		batch_size: C.uint64_t(schedule.BatchSize), seed: C.uint64_t(schedule.Seed)}
}

// Slot derives a slot from the caller's rank and stable item identity.
func (schedule TrackSchedule) Slot(rank, item, spanUs uint64) (TrackSlot, error) {
	if err := ensureABI(); err != nil {
		return TrackSlot{}, err
	}
	native := schedule.native()
	var out C.ArgandTrackSlot
	status := C.argand_track_schedule(&native, C.uint64_t(rank), C.uint64_t(item), C.ArgandTimeUs(spanUs), &out)
	return TrackSlot{uint64(out.delay_us), uint64(out.span_us)}, check(status)
}
