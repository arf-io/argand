package argand

/*
#include <argand/text_path.h>
*/
import "C"

import "unsafe"

// TextPlace is where a waypoint is, for each axis by itself.
type TextPlace uint32

const (
	TextPlaceHome     TextPlace = C.ARGAND_TEXT_PLACE_HOME
	TextPlaceBox      TextPlace = C.ARGAND_TEXT_PLACE_BOX
	TextPlaceRing     TextPlace = C.ARGAND_TEXT_PLACE_RING
	TextPlaceHere     TextPlace = C.ARGAND_TEXT_PLACE_HERE
	TextPlaceOther    TextPlace = C.ARGAND_TEXT_PLACE_OTHER
	TextPlaceOtherRow TextPlace = C.ARGAND_TEXT_PLACE_OTHER_ROW
)

// TextWay is how a leg goes through its points.
type TextWay uint32

const (
	TextWayStraight TextWay = C.ARGAND_TEXT_WAY_STRAIGHT
	TextWayCurved   TextWay = C.ARGAND_TEXT_WAY_CURVED
	TextWayAround   TextWay = C.ARGAND_TEXT_WAY_AROUND
)

// TextGroup is who shares one chance of the points' scatter.
type TextGroup uint32

const (
	TextGroupLetter TextGroup = C.ARGAND_TEXT_GROUP_LETTER
	TextGroupWord   TextGroup = C.ARGAND_TEXT_GROUP_WORD
	TextGroupRow    TextGroup = C.ARGAND_TEXT_GROUP_ROW
	TextGroupColumn TextGroup = C.ARGAND_TEXT_GROUP_COLUMN
	TextGroupAll    TextGroup = C.ARGAND_TEXT_GROUP_ALL
)

// TextWaypoint is one point of a way. The zero value is the letter's own cell.
type TextWaypoint struct {
	Across, Down                              TextPlace
	Share, Offset, Scatter, Stray             ContinuousPoint
	Radius, AngleDegrees, AngleScatterDegrees float64
}

func (point TextWaypoint) native() C.ArgandTextWaypoint {
	return C.ArgandTextWaypoint{across: C.ArgandTextPlace(point.Across), down: C.ArgandTextPlace(point.Down),
		share: point.Share.native(), offset: point.Offset.native(), scatter: point.Scatter.native(), stray: point.Stray.native(),
		radius: C.double(point.Radius), angle_degrees: C.double(point.AngleDegrees),
		angle_scatter_degrees: C.double(point.AngleScatterDegrees)}
}

// TextLeg is one leg of a letter's way, over its points in DurationUs or at
// Speed columns a second. Glyphs stand in for the letter and Colors are laid
// over its own, along the way or in steps of GlyphUs and ColorUs.
type TextLeg struct {
	Points             []TextWaypoint
	Way                TextWay
	Turns, TurnsStep   int32
	Counter            bool
	WaitUs, DurationUs uint64
	Speed              float64
	Easing             Easing
	Repeat             uint32
	Glyphs             []string
	GlyphUs            uint64
	Colors             []Color
	ColorUs            uint64
	Dim                float64
}

func (leg TextLeg) native(arena *RawArena) (C.ArgandTextLeg, error) {
	points, err := nativeSlice[C.ArgandTextWaypoint](arena, len(leg.Points))
	if err != nil {
		return C.ArgandTextLeg{}, err
	}
	for index, point := range leg.Points {
		points[index] = point.native()
	}
	glyphs, err := arenaByteViews(arena, leg.Glyphs)
	if err != nil {
		return C.ArgandTextLeg{}, err
	}
	colors, err := arenaColors(arena, leg.Colors)
	if err != nil {
		return C.ArgandTextLeg{}, err
	}
	return C.ArgandTextLeg{points: unsafe.SliceData(points), count: C.size_t(len(points)), way: C.ArgandTextWay(leg.Way),
		turns: C.int32_t(leg.Turns), turns_step: C.int32_t(leg.TurnsStep), counter: C.bool(leg.Counter),
		wait_us: C.ArgandTimeUs(leg.WaitUs), duration_us: C.ArgandTimeUs(leg.DurationUs), speed: C.double(leg.Speed),
		easing: C.ArgandEasing(leg.Easing), repeat: C.uint32_t(leg.Repeat), glyphs: unsafe.SliceData(glyphs),
		glyph_count: C.size_t(len(glyphs)), glyph_us: C.ArgandTimeUs(leg.GlyphUs), colors: colors,
		color_count: C.size_t(len(leg.Colors)), color_us: C.ArgandTimeUs(leg.ColorUs), dim: C.double(leg.Dim)}, nil
}

// TextPath moves letters: each sets out from Start, follows its Legs and ends
// on its own cell. When it sets out is the effect's order and schedule.
type TextPath struct {
	Start TextWaypoint
	Legs  []TextLeg
	Group TextGroup
	Rings uint32
	// Shown letters stand at the start before they set out.
	Shown bool
	// Fade is the share of the way on which a letter appears.
	Fade float64
}

func (path TextPath) native(arena *RawArena) (C.ArgandTextPath, error) {
	legs, err := nativeSlice[C.ArgandTextLeg](arena, len(path.Legs))
	if err != nil {
		return C.ArgandTextPath{}, err
	}
	for index, leg := range path.Legs {
		if legs[index], err = leg.native(arena); err != nil {
			return C.ArgandTextPath{}, err
		}
	}
	return C.ArgandTextPath{start: path.Start.native(), legs: unsafe.SliceData(legs), count: C.size_t(len(legs)),
		group: C.ArgandTextGroup(path.Group), rings: C.uint32_t(path.Rings), shown: C.bool(path.Shown),
		fade: C.double(path.Fade)}, nil
}

// TextLight is Count lights that wander over the text and show what they fall
// on, and flashes that light all of it. Zero fields take the C defaults.
type TextLight struct {
	Count                        uint32
	Radius, Soft, Rest           float64
	Color                        Color
	WanderUs, DurationUs, OpenUs uint64
	FlashEveryUs, FlashUs        uint64
}

func (light TextLight) native() C.ArgandTextLight {
	return C.ArgandTextLight{count: C.uint32_t(light.Count), radius: C.double(light.Radius), soft: C.double(light.Soft),
		rest: C.double(light.Rest), color: light.Color.native(), wander_us: C.ArgandTimeUs(light.WanderUs),
		duration_us: C.ArgandTimeUs(light.DurationUs), open_us: C.ArgandTimeUs(light.OpenUs),
		flash_every_us: C.ArgandTimeUs(light.FlashEveryUs), flash_us: C.ArgandTimeUs(light.FlashUs)}
}

// TextSparks throws Count sparks where a letter arrives.
type TextSparks struct {
	Count, Every                  uint32
	LifeUs                        uint64
	Speed, SpreadDegrees, Gravity float64
	Glyphs                        []string
	Colors                        []Color
}

func (sparks TextSparks) native(arena *RawArena) (C.ArgandTextSparks, error) {
	glyphs, err := arenaByteViews(arena, sparks.Glyphs)
	if err != nil {
		return C.ArgandTextSparks{}, err
	}
	colors, err := arenaColors(arena, sparks.Colors)
	if err != nil {
		return C.ArgandTextSparks{}, err
	}
	return C.ArgandTextSparks{count: C.uint32_t(sparks.Count), every: C.uint32_t(sparks.Every), life_us: C.ArgandTimeUs(sparks.LifeUs),
		speed: C.double(sparks.Speed), spread_degrees: C.double(sparks.SpreadDegrees), gravity: C.double(sparks.Gravity),
		glyphs: unsafe.SliceData(glyphs), glyph_count: C.size_t(len(glyphs)), colors: colors,
		color_count: C.size_t(len(sparks.Colors))}, nil
}

// TextExtra is characters that are not in the text: Count copies on a Path of
// their own or, with Writes, on the letter that set out last.
type TextExtra struct {
	Glyphs                    []string
	GlyphUs                   uint64
	Count                     uint32
	Writes                    bool
	Path                      TextPath
	StartUs, StepUs, JitterUs uint64
	Offset                    ContinuousPoint
	Colors                    []Color
	Dim                       float64
}

func (extra TextExtra) native(arena *RawArena) (C.ArgandTextExtra, error) {
	glyphs, err := arenaByteViews(arena, extra.Glyphs)
	if err != nil {
		return C.ArgandTextExtra{}, err
	}
	colors, err := arenaColors(arena, extra.Colors)
	if err != nil {
		return C.ArgandTextExtra{}, err
	}
	path, err := extra.Path.native(arena)
	if err != nil {
		return C.ArgandTextExtra{}, err
	}
	return C.ArgandTextExtra{glyphs: unsafe.SliceData(glyphs), glyph_count: C.size_t(len(glyphs)),
		glyph_us: C.ArgandTimeUs(extra.GlyphUs), count: C.uint32_t(extra.Count), writes: C.bool(extra.Writes), path: path,
		start_us: C.ArgandTimeUs(extra.StartUs), step_us: C.ArgandTimeUs(extra.StepUs), jitter_us: C.ArgandTimeUs(extra.JitterUs),
		offset: extra.Offset.native(), colors: colors, color_count: C.size_t(len(extra.Colors)),
		dim: C.double(extra.Dim)}, nil
}

func arenaByteViews(arena *RawArena, entries []string) ([]C.ArgandByteView, error) {
	views, err := nativeSlice[C.ArgandByteView](arena, len(entries))
	if err != nil {
		return nil, err
	}
	for index, entry := range entries {
		if views[index], err = arenaByteView(arena, entry); err != nil {
			return nil, err
		}
	}
	return views, nil
}
