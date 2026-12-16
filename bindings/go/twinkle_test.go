package argand

import (
	"math"
	"testing"
)

// After tests/consumer/sky_motion.c: twinkle levels at known points.
func TestTwinkleLevelsAtKnownPoints(t *testing.T) {
	near := func(a, b float64) bool { return math.Abs(a-b) < 1e-9 }
	if level, rise := TwinkleLevel(nil, 5, .3, .3); level != 1 || rise != 0 {
		t.Fatalf("nil twinkle = %v %v", level, rise)
	}
	none := Twinkle{Shape: TwinkleNone, PeriodUs: 1000000, Floor: .2}
	if level, _ := none.Level(250000, 0, 0); !none.Valid() || level != 1 {
		t.Fatalf("none = %v", level)
	}
	if level, _ := (Twinkle{Shape: TwinkleSine, Floor: .2}).Level(250000, 0, 0); level != 1 {
		t.Fatalf("no period = %v", level)
	}
	sine := Twinkle{Shape: TwinkleSine, PeriodUs: 1000000, Floor: .66, Peak: 1}
	if level, rise := sine.Level(250000, 0, 0); !near(level, 1) || !near(rise, 1) {
		t.Fatalf("sine peak = %v %v", level, rise)
	}
	if level, rise := sine.Level(750000, 0, 0); !near(level, .66) || !near(rise, 0) {
		t.Fatalf("sine floor = %v %v", level, rise)
	}
	for _, check := range []struct {
		time         uint64
		phase, level float64
	}{{0, 0, .83}, {0, .25, 1}, {1250000, 0, 1}} {
		if level, _ := sine.Level(check.time, check.phase, 0); !near(level, check.level) {
			t.Fatalf("sine at %d phase %v = %v", check.time, check.phase, level)
		}
	}
	pulse := Twinkle{Shape: TwinklePulse, PeriodUs: 2000000, Peak: .7}
	if level, _ := pulse.Level(1000000, 0, 0); !near(level, .7) {
		t.Fatalf("pulse flare = %v", level)
	}
	if level, _ := pulse.Level(500000, 0, 0); !near(level, .7*math.Pow(math.Sin(math.Pi/4), 8)) {
		t.Fatalf("pulse quarter = %v", level)
	}
	soft := pulse
	soft.Exponent = 1
	if a, _ := soft.Level(500000, 0, 0); a <= .7*math.Pow(math.Sin(math.Pi/4), 8) {
		t.Fatalf("soft pulse = %v", a)
	}
	envelope := Twinkle{Shape: TwinkleEnvelope, PeriodUs: 1000000, Floor: .025, Peak: 1, Duty: .5, Attack: .35}
	if level, _ := envelope.Level(600000, 0, 0); !near(level, .025) {
		t.Fatalf("envelope dark = %v", level)
	}
	if level, rise := envelope.Level(87500, 0, 0); !near(level, .025+.975*.5) || !near(rise, .5) {
		t.Fatalf("envelope rising = %v %v", level, rise)
	}
	ranged := Twinkle{Shape: TwinkleSine, PeriodUs: 1000000, PeriodRangeUs: 1000000, Peak: 1}
	if level, _ := ranged.Level(375000, 0, .5); !near(level, 1) {
		t.Fatalf("ranged = %v", level)
	}
	for _, bad := range []Twinkle{{Shape: 9}, {Shape: TwinkleSine, Floor: 1.5}, {Shape: TwinkleSine, Peak: -1},
		{Shape: TwinklePulse, Exponent: -2}, {Shape: TwinkleEnvelope, Duty: 2}} {
		if level, _ := bad.Level(1, 0, 0); bad.Valid() || level != 1 {
			t.Fatalf("invalid %+v = %v", bad, level)
		}
	}
}

func TestCellStarsSampleAsAPureFunction(t *testing.T) {
	stars := CellStars{Seed: 4, Density: .5, Glyphs: []rune{'*'}, Color: Color{255, 255, 255, 255},
		Twinkle: Twinkle{Shape: TwinkleSine, PeriodUs: 2000000, Floor: .2}}
	if !stars.Valid() || (CellStars{Density: 3}).Valid() {
		t.Fatal("validity")
	}
	lit := 0
	for x := int32(0); x < 40; x++ {
		star, err := stars.Sample(0, x, 0)
		mustOK(t, err)
		again, err := stars.Sample(0, x, 0)
		mustOK(t, err)
		if star != again {
			t.Fatalf("sample at %d changed: %+v %+v", x, star, again)
		}
		if star.Visible {
			lit++
			if star.Glyph != '*' || star.Alpha <= 0 || star.Alpha > 1 {
				t.Fatalf("star = %+v", star)
			}
		}
	}
	if lit <= 5 || lit >= 35 {
		t.Fatalf("%d of 40 cells lit", lit)
	}
	if _, err := (CellStars{Density: 3}).Sample(0, 0, 0); err != InvalidArgument {
		t.Fatalf("invalid sample = %v", err)
	}
}
