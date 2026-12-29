package argand

import (
	"errors"
	"testing"
)

var (
	chartRed   = Color{255, 0, 0, 255}
	chartBlue  = Color{0, 0, 255, 255}
	chartClear = Color{17, 23, 30, 255}
	unitBounds = &PlotBounds{X: PlotDomain{0, 1}, Y: PlotDomain{0, 1}}
)

func TestPlotBarAndRevealOptions(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	data := []PlotDatum{{X: 0, Y: 1, Color: chartRed}, {X: 1, Y: .5, Color: chartBlue}}
	options := PlotOptions{Kind: PlotBars, Data: data, Domain: unitBounds, Sampling: GlyphsBraille,
		SampleColors: true, Foreground: chartRed, Background: chartClear}
	plot, err := tree.MountPlot(Node{}, skinDisplay, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "⣿", "⣿", "⣤", "⣤")
	options.BarFill, options.BarSnap, options.BarGap = 1, true, 2
	mustOK(t, tree.SetPlot(plot, options))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "⣿", "", "⣤", "")
	options.BarFill, options.BarGap = .5, 0
	options.Reveal = PlotReveal{DurationUs: 100, Easing: Linear, Style: PlotRevealGrow}
	mustOK(t, tree.SetPlot(plot, options))
	mustOK(t, tree.Tick(50, MotionFull))
	mustOK(t, tree.Publish(Size{8, 1}))
	expectRow(t, tree, 0, "", "⣤", "⣤", "", "", "⣀", "⣀", "")

	// A Go ink callback sees each datum as drawn and replaces its ink.
	var seen []PlotInkAt
	options.Reveal = PlotReveal{}
	options.Ink = func(at PlotInkAt, color Color) (Color, error) {
		seen = append(seen, at)
		if at.Index == 1 {
			return Color{0, 200, 0, 255}, nil
		}
		return color, nil
	}
	mustOK(t, tree.SetPlot(plot, options))
	mustOK(t, tree.Publish(Size{8, 1}))
	if len(seen) != 2 || seen[1].Point.Y != .5 {
		t.Fatalf("ink saw %+v", seen)
	}
	if green := publishedCell(t, tree, 5, 0).Style.Foreground; green != (Color{0, 200, 0, 255}) {
		t.Fatalf("second bar ink = %+v", green)
	}
	if red := publishedCell(t, tree, 1, 0).Style.Foreground; red != chartRed {
		t.Fatalf("first bar ink = %+v", red)
	}
	if len(tree.state.leases) != 1 {
		t.Fatalf("plot leases = %d", len(tree.state.leases))
	}
	options.Ink = func(PlotInkAt, Color) (Color, error) { return Color{}, errors.New("no ink") }
	mustOK(t, tree.SetPlot(plot, options))
	if err := tree.Publish(Size{8, 1}); !errors.Is(err, CallbackFailed) {
		t.Fatalf("failing ink = %v", err)
	}
	options.Ink, options.BarFill = nil, 1.5
	if err := tree.SetPlot(plot, options); err != InvalidArgument {
		t.Fatalf("bar fill 1.5 = %v", err)
	}
	options.BarFill = 0
	mustOK(t, tree.SetPlot(plot, options))
	if len(tree.state.leases) != 0 {
		t.Fatal("a plot without callbacks kept a lease")
	}
}

func TestPieStartAndScatterMarkers(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	data := []PlotDatum{{X: 0, Y: 1, Color: chartRed}, {X: 1, Y: 1, Color: chartBlue}}
	pie := PlotOptions{Kind: PlotPie, Data: data, Sampling: GlyphsBraille, SampleColors: true, Background: chartClear}
	plot, err := tree.MountPlot(Node{}, skinDisplay, pie)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{8, 4}))
	if publishedCell(t, tree, 5, 1).Style.Foreground != chartRed || publishedCell(t, tree, 2, 1).Style.Foreground != chartBlue {
		t.Fatal("first slice is not the right half")
	}
	pie.StartDegrees = 180
	mustOK(t, tree.SetPlot(plot, pie))
	mustOK(t, tree.Publish(Size{8, 4}))
	if publishedCell(t, tree, 5, 1).Style.Foreground != chartBlue {
		t.Fatal("start degrees did not turn the pie")
	}
	// A Go angle rule mirrors the turn, so the first slice moves to the left.
	pie.StartDegrees = 0
	pie.Turn = func(offset PlotPoint) (float64, error) {
		turn := 0.25
		if offset.X < 0 {
			turn = 0.75
		}
		return 1 - turn, nil
	}
	mustOK(t, tree.SetPlot(plot, pie))
	mustOK(t, tree.Publish(Size{8, 4}))
	if publishedCell(t, tree, 2, 1).Style.Foreground != chartRed {
		t.Fatalf("turn rule = %+v", publishedCell(t, tree, 2, 1).Style.Foreground)
	}

	points := PlotOptions{Kind: PlotScatter, Data: []PlotDatum{{X: .9, Y: 1}}, Domain: unitBounds,
		Sampling: GlyphsBraille, Foreground: chartRed, Background: chartClear}
	mustOK(t, tree.SetPlot(plot, points))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "", "", "", "⠈")
	points.SampleCenters = true
	mustOK(t, tree.SetPlot(plot, points))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "", "", "", "⠁")
	points.Data[0].X, points.Data[0].Y, points.Marker = 3.0/7, 2.0/3, PlotMarkPlus
	mustOK(t, tree.SetPlot(plot, points))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "", "⠺", "⠂")
}

func TestDigitsKeepTheirShapeInATallField(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	number := DigitsOptions{Value: 62, Foreground: chartRed, Background: chartClear, Face: DigitsSegments, Stroke: 4,
		Sampling: GlyphsBraille}
	node, err := tree.MountDigits(Node{}, skinDisplay, number)
	mustOK(t, err)
	rows := func() (first, last int32) {
		mustOK(t, tree.SetDigits(node, number))
		mustOK(t, tree.Publish(Size{18, 24}))
		first = -1
		for y := int32(0); y < 24; y++ {
			for x := int32(0); x < 18; x++ {
				if publishedCell(t, tree, x, y).Glyph != "" {
					if first < 0 {
						first = y
					}
					last = y
				}
			}
		}
		return first, last
	}
	if first, last := rows(); last-first > 9 || first < 6 || last > 17 {
		t.Fatalf("62 stands in rows %d to %d", first, last)
	}
	number.Fit = DigitsFitFill
	if first, last := rows(); first != 0 || last != 23 {
		t.Fatalf("filled, it stands in rows %d to %d", first, last)
	}
	number.Fit, number.Across, number.Down = DigitsFitKeep, DigitsPlaceStart, DigitsPlaceEnd
	if first, last := rows(); first < 13 || last != 23 {
		t.Fatalf("at the end, it stands in rows %d to %d", first, last)
	}
	for _, wrong := range []func(*DigitsOptions){func(o *DigitsOptions) { o.Fit = 3 }, func(o *DigitsOptions) { o.Across = 4 },
		func(o *DigitsOptions) { o.Down = 4 }} {
		bad := number
		wrong(&bad)
		if err := tree.SetDigits(node, bad); err != InvalidArgument {
			t.Fatalf("no such choice = %v", err)
		}
	}
}

func TestSegmentDigitsWithGoInk(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	calls := 0
	number := DigitsOptions{Value: 7, Foreground: chartRed, Background: chartClear, Face: DigitsSegments,
		MinimumDigits: 2, Sampling: GlyphsBraille, InkRepaintUs: 100,
		Ink: func(segment DigitsSegment, _ Color) (Color, error) {
			calls++
			color := chartRed
			if segment.Slot != 0 {
				color = chartBlue
			}
			if segment.Now >= 100 {
				color.Green = 200
			}
			return color, nil
		}}
	digits, err := tree.MountDigits(Node{}, skinDisplay, number)
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	if next, _ := tree.NextUpdate(); !next.Scheduled || next.At != 100 {
		t.Fatalf("ink cadence = %+v", next)
	}
	mustOK(t, tree.Publish(Size{8, 3}))
	if calls != 9 {
		t.Fatalf("ink calls = %d", calls)
	}
	expectRow(t, tree, 0, "⣤", "⠛", "⣤", "", "", "⠛", "⣤", "")
	expectRow(t, tree, 1, "⠛", "", "⠛", "", "", "", "⠛", "")
	expectRow(t, tree, 2, "⠛", "⣤", "⠛", "", "", "", "⠛", "")
	if publishedCell(t, tree, 0, 0).Style.Foreground != chartRed || publishedCell(t, tree, 6, 2).Style.Foreground != chartBlue {
		t.Fatal("segment inks by slot")
	}
	mustOK(t, tree.Tick(100, MotionFull))
	mustOK(t, tree.Publish(Size{8, 3}))
	if publishedCell(t, tree, 0, 0).Style.Foreground != (Color{255, 200, 0, 255}) {
		t.Fatal("ink did not repaint on its cadence")
	}

	strokes := DigitsOptions{Value: 7, Foreground: chartRed, Background: chartClear, MinimumDigits: 2, Glyph: "▓"}
	mustOK(t, tree.SetDigits(digits, strokes))
	mustOK(t, tree.Publish(Size{8, 5}))
	expectRow(t, tree, 0, "▓", "▓", "▓", "", "▓", "▓", "▓", "")
	expectRow(t, tree, 1, "▓", "", "▓", "", "", "", "▓", "")

	// Text replaces the value; a cell face draws each character from Go.
	face := DigitsOptions{Text: "1-", Face: DigitsCells, Foreground: chartRed, Background: chartClear,
		Cells: DigitsCellFace{Columns: 1, Rows: 1, Cell: func(character byte, _, _ uint32) (DigitsCell, error) {
			return DigitsCell{Glyph: Glyph(string(rune('A' + character - '-'))), Segment: 6}, nil
		}}}
	mustOK(t, tree.SetDigits(digits, face))
	mustOK(t, tree.Publish(Size{4, 1}))
	if first, second := publishedCell(t, tree, 0, 0).Glyph, publishedCell(t, tree, 1, 0).Glyph; first != "E" || second != "A" {
		t.Fatalf("cell face = %q %q", first, second)
	}
	strokes.Face = 5
	if err := tree.SetDigits(digits, strokes); err != InvalidArgument {
		t.Fatalf("unknown face = %v", err)
	}
}
