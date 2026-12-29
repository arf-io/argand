package argand

import (
	"errors"
	"slices"
	"testing"
)

// After tests/consumer/gradient_fill.c, gradient_view.c and cell_fit.c.

var (
	sweepRed  = Color{Red: 255, Alpha: 255}
	sweepBlue = Color{Blue: 255, Alpha: 255}
)

func sweep(colors ...Color) Gradient {
	gradient := Gradient{}
	for index, color := range colors {
		gradient.Stops = append(gradient.Stops, GradientStop{Position: float64(index) / float64(len(colors)-1), Color: PaintColorFromRGBA(color)})
	}
	return gradient
}

func ground(t *testing.T, frame Frame, at Point) Color {
	t.Helper()
	background, err := frame.Background(at)
	return must(t, background, err).Color
}

func TestGradientOnASurface(t *testing.T) {
	frame, err := NewOffscreenFrame(Size{Columns: 12, Rows: 2})
	mustOK(t, err)
	defer frame.Close()
	surface, err := frame.Surface()
	mustOK(t, err)
	all := Rect{Size: Size{Columns: 12, Rows: 2}}
	fill := GradientFill{Gradient: sweep(sweepRed, sweepBlue), Owner: 7}
	mustOK(t, surface.FillGradient(all, fill))
	left, middle, right := ground(t, frame.Frame(), Point{}), ground(t, frame.Frame(), Point{X: 6}), ground(t, frame.Frame(), Point{X: 11, Y: 1})
	if left.Red < 230 || left.Blue > 60 || right.Blue < 230 || right.Red > 60 {
		t.Fatalf("ends = %+v %+v", left, right)
	}
	// Nothing said is OKLab, and a record given is taken as it stands: its zero is sRGB.
	encoded := fill
	encoded.Interpolation = &ColorInterpolation{}
	mustOK(t, surface.FillGradient(all, encoded))
	if mixed := ground(t, frame.Frame(), Point{X: 6}); mixed == middle {
		t.Fatalf("sRGB and OKLab both mix %+v", mixed)
	}
	encoded.Interpolation = &ColorInterpolation{Space: ColorOKLab, Gamut: GamutReduceChroma}
	mustOK(t, surface.FillGradient(all, encoded))
	if mixed := ground(t, frame.Frame(), Point{X: 6}); mixed != middle {
		t.Fatalf("OKLab said = %+v, unsaid = %+v", mixed, middle)
	}
	// What is refused changes nothing.
	for name, wrong := range map[string]GradientFill{
		"no stops":              {},
		"one point":             {Gradient: fill.Gradient, From: ContinuousPoint{X: 3}, To: ContinuousPoint{X: 3}},
		"glyphs without a cell": {Gradient: fill.Gradient, Glyphs: CellGlyphsSextants},
		"a ground without both": {Gradient: fill.Gradient, Background: &fill.Gradient},
		"unknown shape":         {Gradient: fill.Gradient, Shape: 9},
		"subcell":               {Gradient: fill.Gradient, Composite: &CompositeOptions{Method: CompositeSubcell}},
		"glyphs of a composite": {Gradient: fill.Gradient, Composite: &CompositeOptions{Glyphs: CellGlyphsSextants}},
	} {
		if err := surface.FillGradient(all, wrong); err != InvalidArgument {
			t.Errorf("%s = %v", name, err)
		}
	}
	if err := surface.FillGradient(Rect{Origin: Point{X: 12}, Size: Size{Columns: 3, Rows: 2}}, fill); err != OutOfRange {
		t.Errorf("beyond the surface = %v", err)
	}
	if mixed := ground(t, frame.Frame(), Point{X: 6}); mixed != middle {
		t.Fatalf("a refused fill left %+v", mixed)
	}
}

func TestGradientInsideTheCells(t *testing.T) {
	frame, err := NewOffscreenFrame(Size{Columns: 16, Rows: 4})
	mustOK(t, err)
	defer frame.Close()
	surface, err := frame.Surface()
	mustOK(t, err)
	two := Palette{{Alpha: 255}, {Red: 255, Green: 255, Blue: 255, Alpha: 255}}
	mustOK(t, surface.FillGradient(Rect{Size: Size{Columns: 16, Rows: 4}}, GradientFill{Gradient: sweep(two[0], two[1]), Target: GradientCell,
		Terminal: &TerminalColors{Depth: DepthPalette, Palette: two}}))
	drawn := 0
	for x := int32(0); x < 16; x++ {
		cell, err := frame.Frame().Cell(Point{X: x, Y: 1})
		mustOK(t, err)
		if !slices.Contains(two, ground(t, frame.Frame(), Point{X: x, Y: 1})) || cell.Glyph != "" && !slices.Contains(two, cell.Style.Foreground) {
			t.Fatalf("cell %d has a color that the palette has not: %+v", x, cell)
		}
		if cell.Glyph != "" && cell.Glyph != " " {
			drawn++
		}
	}
	if drawn < 6 {
		t.Fatalf("%d cells mix the two colors", drawn)
	}
}

func TestGradientComponents(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	mount := MountOptions{Enabled: true}
	fill := GradientFill{Gradient: sweep(sweepRed, sweepBlue)}
	node, err := tree.MountGradientFill(Node{}, mount, fill)
	mustOK(t, err)
	show := func() Frame {
		t.Helper()
		mustOK(t, tree.Publish(Size{Columns: 12, Rows: 2}))
		frame, err := tree.Frame()
		return must(t, frame, err)
	}
	if color := ground(t, show(), Point{}); color.Red < 230 {
		t.Fatalf("left = %+v", color)
	}
	back := GradientFill{Gradient: sweep(sweepBlue, sweepRed), Shape: GradientDiamond}
	mustOK(t, tree.SetGradientFill(node, back))
	if color := ground(t, show(), Point{X: 11}); color.Red < 200 {
		t.Fatalf("right after the turn = %+v", color)
	}
	if err := tree.SetGradientFill(node, GradientFill{}); err != InvalidArgument {
		t.Fatalf("no stops = %v", err)
	}
	if color := ground(t, show(), Point{X: 11}); color.Red < 200 {
		t.Fatalf("right after a refusal = %+v", color)
	}
	mustOK(t, tree.Remove(node))

	text := GradientText{Label: Label{Text: "gradients", Link: "https://example.org/", Letters: LettersBold}, Ink: fill, Under: &back}
	node, err = tree.MountGradientText(Node{}, mount, text)
	mustOK(t, err)
	frame := show()
	first, err := frame.Cell(Point{})
	mustOK(t, err)
	last, err := frame.Cell(Point{X: 8})
	mustOK(t, err)
	if first.Glyph != "g" || last.Glyph != "s" || first.Style.Foreground.Red < 230 || last.Style.Foreground.Blue < 220 ||
		first.Link != text.Label.Link || first.Letters != LettersBold {
		t.Fatalf("text = %+v %+v", first, last)
	}
	text.Ink.Target = GradientBoth
	if err := tree.SetGradientText(node, text); err != InvalidArgument {
		t.Fatalf("a ground for an ink = %v", err)
	}
	mustOK(t, tree.SetGradientText(node, GradientText{Label: Label{Text: "new"}, Ink: fill}))
	if first, err = show().Cell(Point{}); err != nil || first.Glyph != "n" || first.Link != "" {
		t.Fatalf("set text = %+v, %v", first, err)
	}
}

func TestTerminalColors(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	stock, err := tree.TerminalColors()
	mustOK(t, err)
	if stock.Depth != DepthTruecolor || len(stock.Palette) != 0 {
		t.Fatalf("stock = %+v", stock)
	}
	want := TerminalColors{Depth: DepthPalette, Palette: Palette{sweepRed, sweepBlue, sweepRed}, Matte: Color{Green: 9}, ASCII: true, Lacks: CellGlyphsBraille}
	mustOK(t, tree.SetTerminalColors(want))
	check := func() {
		t.Helper()
		has, err := tree.TerminalColors()
		mustOK(t, err)
		if has.Depth != DepthPalette || !slices.Equal(has.Palette, Palette{sweepRed, sweepBlue}) || has.Matte.Green != 9 || !has.ASCII || has.Lacks != CellGlyphsBraille {
			t.Fatalf("has = %+v", has)
		}
	}
	check()
	if err := tree.SetTerminalColors(TerminalColors{Depth: 7}); err != InvalidArgument {
		t.Fatalf("unknown depth = %v", err)
	}
	check()

	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.SetTerminalColors(want))
	mustOK(t, scene.Command(`{"op":"gradient-fill","id":"sky","stops":[{"position":0,"color":"#ff0000"},{"position":1,"color":"#0000ff"}],"target":"cell"}`))
	mustOK(t, scene.Advance(1000, MotionFull))
	frame, err := scene.Render(Size{Columns: 8, Rows: 2})
	mustOK(t, err)
	cell, err := frame.Cell(Point{X: 4, Y: 1})
	mustOK(t, err)
	if len(cell.Glyph) > 1 || !slices.Contains(Palette{sweepRed, sweepBlue}, cell.Style.Background) {
		t.Fatalf("an ASCII terminal of two colors got %+v", cell)
	}
	if err := scene.SetTerminalColors(TerminalColors{Depth: 7}); !errors.Is(err, InvalidArgument) {
		t.Fatalf("a scene took an unknown depth: %v", err)
	}
}

func TestFitCellFor(t *testing.T) {
	gray := Color{Red: 128, Green: 128, Blue: 128, Alpha: 255}
	samples := slices.Repeat([]Color{gray}, 32)
	grid := Size{Columns: 4, Rows: 8}
	plain, err := FitCellFor(samples, grid, CellFit{})
	mustOK(t, err)
	stock, err := FitCell(samples, grid, 0)
	mustOK(t, err)
	if plain != stock {
		t.Fatalf("a zero fit = %+v, FitCell = %+v", plain, stock)
	}
	mono, err := FitCellFor(samples, grid, CellFit{Terminal: TerminalColors{Depth: DepthMono}, Cell: Point{X: 3}})
	mustOK(t, err)
	if mono.Glyph == "" || mono.Glyph == " " || mono == plain {
		t.Fatalf("gray without colors = %+v", mono)
	}
	if _, err := FitCellFor(samples, grid, CellFit{Terminal: TerminalColors{Depth: DepthPalette, Palette: make(Palette, 257)}}); err != OutOfRange {
		t.Fatalf("257 colors = %v", err)
	}
	// A gray of 128 fills half a cell in sRGB, a quarter in linear light and three fifths in OKLab.
	dots := map[ColorSpace]string{ColorOKLab: "", ColorSRGB: "", ColorLinearSRGB: ""}
	for space := range dots {
		cell, err := FitCellFor(samples, grid, CellFit{Glyphs: CellGlyphsBraille, Terminal: TerminalColors{Depth: DepthMono}, Space: &space})
		mustOK(t, err)
		dots[space] = cell.Glyph
	}
	if dots[ColorOKLab] == dots[ColorSRGB] || dots[ColorSRGB] == dots[ColorLinearSRGB] || dots[ColorOKLab] == dots[ColorLinearSRGB] {
		t.Fatalf("gray in three spaces = %q", dots)
	}
	polar := ColorHSL
	if _, err := FitCellFor(samples, grid, CellFit{Space: &polar}); err != InvalidArgument {
		t.Fatalf("a fit in HSL = %v", err)
	}
	mixed := slices.Repeat([]Color{{Green: 255, Alpha: 255}, {Blue: 255, Alpha: 255}, {Blue: 255, Alpha: 255}, {Green: 255, Alpha: 255}}, 2)
	clipped, err := FitCellFor(mixed, Size{Columns: 2, Rows: 4}, CellFit{Glyphs: CellGlyphsQuadrants})
	mustOK(t, err)
	reduced, err := FitCellFor(mixed, Size{Columns: 2, Rows: 4}, CellFit{Glyphs: CellGlyphsQuadrants, Gamut: GamutReduceChroma})
	mustOK(t, err)
	if clipped.Style.Background == reduced.Style.Background {
		t.Fatalf("a mean outside sRGB = %+v either way", reduced)
	}
	if _, err := FitCellFor(samples[1:], grid, CellFit{}); err != InvalidArgument {
		t.Fatalf("31 samples = %v", err)
	}
	if color, err := CompositeRGBA(sweepRed, sweepBlue, &CompositeOptions{Method: CompositeSubcell}); err != InvalidArgument {
		t.Fatalf("subcell = %+v, %v", color, err)
	}
}
