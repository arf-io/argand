package argand

import "testing"

var (
	depthNight = Color{10, 20, 30, 255}
	depthRed   = Color{200, 0, 0, 255}
	depthBlue  = Color{0, 0, 200, 255}
)

func TestSampleAverages(t *testing.T) {
	var tile CellSamples
	tile.Pixels[0] = CanvasPixel{Color: Color{200, 0, 0, 255}, Covered: true}
	tile.Pixels[1] = CanvasPixel{Color: Color{101, 0, 0, 255}, Covered: true}
	reduce := func(average SampleAverage) SampledCell {
		t.Helper()
		cell, err := ReduceCellSamplesWith(tile, SampleOptions{Mode: SampleBraille, Average: average})
		return must(t, cell, err)
	}
	if cell := reduce(AverageSRGB); cell.Glyph != "⠉" || cell.Style.Foreground.Red != 151 {
		t.Fatalf("sRGB mean = %+v", cell)
	}
	if red := reduce(AverageSRGBFloor).Style.Foreground.Red; red != 150 {
		t.Fatalf("sRGB floor = %d", red)
	}
	if red := reduce(AverageLast).Style.Foreground.Red; red != 101 {
		t.Fatalf("last = %d", red)
	}
	stock, err := ReduceCellSamples(tile, SampleBraille)
	mustOK(t, err)
	if linear := reduce(AverageLinear); linear != stock || linear.Style.Foreground.Red <= 151 {
		t.Fatalf("linear = %+v, stock %+v", linear, stock)
	}
	tile.Pixels[0].Color, tile.Pixels[1].Color = Color{255, 0, 0, 255}, Color{0, 0, 255, 255}
	lab, lch, hsl := reduce(AverageOKLab), reduce(AverageOKLCH), reduce(AverageHSL)
	if lch.Style.Foreground.Green >= lab.Style.Foreground.Green || hsl.Style.Foreground != (Color{255, 0, 255, 255}) {
		t.Fatalf("hue rules: oklab %+v oklch %+v hsl %+v", lab, lch, hsl)
	}
	if _, err := ReduceCellSamplesWith(tile, SampleOptions{Mode: SampleBraille, Average: 99}); err != InvalidArgument {
		t.Fatalf("unknown average = %v", err)
	}
}

func TestCanvasDepthPlane(t *testing.T) {
	canvas, err := NewCanvas(Size{4, 4})
	mustOK(t, err)
	defer canvas.Close()
	mustOK(t, canvas.Clear(depthNight))
	near := CanvasFragment{Sample: Point{1, 1}, Depth: 2, Ink: CanvasInk{Color: depthRed, Owner: 7}}
	if _, err := canvas.Depth(Point{}); err != WrongPhase {
		t.Fatalf("depth before a plane = %v", err)
	}
	if _, err := canvas.Fragment(nil, near); err != WrongPhase {
		t.Fatalf("fragment before a plane = %v", err)
	}
	mustOK(t, canvas.ClearDepth(100))
	if depth, err := canvas.Depth(Point{1, 1}); err != nil || depth != 100 {
		t.Fatalf("cleared depth = %v, %v", depth, err)
	}
	pixel := func(x, y int32) CanvasPixel {
		t.Helper()
		value, err := canvas.Pixel(Point{x, y})
		return must(t, value, err)
	}
	fragment := func(rule *DepthRule, f CanvasFragment) bool {
		t.Helper()
		drawn, err := canvas.Fragment(rule, f)
		return must(t, drawn, err)
	}
	if !fragment(nil, near) || pixel(1, 1).Color != depthRed || pixel(1, 1).Owner != 7 || !pixel(1, 1).Covered {
		t.Fatal("near fragment")
	}
	if fragment(nil, CanvasFragment{Sample: Point{1, 1}, Depth: 5, Ink: CanvasInk{Color: depthBlue}}) {
		t.Fatal("far fragment passed")
	}
	tie := CanvasFragment{Sample: Point{1, 1}, Depth: 2, Ink: CanvasInk{Color: depthBlue}}
	if fragment(nil, tie) || !fragment(&DepthRule{Compare: DepthLessEqual}, tie) || pixel(1, 1).Color != depthBlue {
		t.Fatal("depth ties")
	}

	// Larger is nearer, integer mix, depth kept under a translucent layer.
	mustOK(t, canvas.Clear(depthNight))
	mustOK(t, canvas.ClearDepth(0))
	glass := DepthRule{Compare: DepthGreaterEqual, Mix: MixRatioFloor, OpacityScale: 1000, WriteThreshold: 900}
	fragment(&glass, CanvasFragment{Sample: Point{2, 2}, Depth: 10, Ink: CanvasInk{Color: depthRed}, Opacity: 1000})
	fragment(&glass, CanvasFragment{Sample: Point{2, 2}, Depth: 20, Ink: CanvasInk{Color: depthBlue}, Opacity: 333})
	if pixel(2, 2).Color != (Color{133, 0, 66, 255}) {
		t.Fatalf("ratio floor = %+v", pixel(2, 2).Color)
	}
	if depth, _ := canvas.Depth(Point{2, 2}); depth != 10 {
		t.Fatalf("translucent pane wrote depth %v", depth)
	}

	// A blend callback in Go replaces the mix.
	calls := 0
	custom := DepthRule{Compare: DepthAlways, Blend: func(f FragmentBlend) (Color, error) {
		calls++
		return Color{uint8((uint32(f.Backdrop.Red) + uint32(f.Source.Red)) / 2), 7, 7, 255}, nil
	}}
	mustOK(t, canvas.Clear(Color{0, 0, 0, 255}))
	if !fragment(&custom, CanvasFragment{Sample: Point{3, 3}, Depth: -4, Ink: CanvasInk{Color: Color{100, 0, 0, 255}}}) ||
		calls != 1 || pixel(3, 3).Color != (Color{50, 7, 7, 255}) {
		t.Fatalf("blend = %+v after %d calls", pixel(3, 3).Color, calls)
	}
	failing := DepthRule{Compare: DepthAlways, Blend: func(FragmentBlend) (Color, error) { return Color{}, OutOfRange }}
	if _, err := canvas.Fragment(&failing, CanvasFragment{Sample: Point{3, 3}}); err == nil {
		t.Fatal("failing blend succeeded")
	}
	if _, err := canvas.Fragment(&DepthRule{Compare: 9}, CanvasFragment{}); err != InvalidArgument {
		t.Fatalf("unknown compare = %v", err)
	}
}

func TestCanvasCoverageAndRender(t *testing.T) {
	canvas, err := NewCanvas(Size{4, 4})
	mustOK(t, err)
	defer canvas.Close()
	mustOK(t, canvas.Clear(depthNight))
	mustOK(t, canvas.ClearDepth(0))
	always := &DepthRule{Compare: DepthAlways}
	for x, color := range []Color{depthRed, depthNight, {10, 0, 0, 255}, {13, 0, 0, 255}} {
		_, err := canvas.Fragment(always, CanvasFragment{Sample: Point{int32(x), 0}, Depth: 1, Ink: CanvasInk{Color: color}})
		mustOK(t, err)
	}
	geometric := CanvasRender{Sample: SampleOptions{Mode: SampleBraille, Average: AverageSRGBFloor}}
	contrast := geometric
	contrast.Coverage = CoverageContrast
	if cell, err := canvas.Cell(Point{}, geometric); err != nil || cell.Glyph != "⠉" {
		t.Fatalf("geometric = %+v, %v", cell, err)
	}
	cell, err := canvas.Cell(Point{}, contrast)
	if err != nil || cell.Glyph != "⠁" || cell.Style.Foreground != depthRed || cell.Style.Background != depthNight {
		t.Fatalf("contrast = %+v, %v", cell, err)
	}
	if cell, _ := canvas.Cell(Point{1, 0}, contrast); cell.Style.Foreground.Red != 11 {
		t.Fatalf("floor mean = %d", cell.Style.Foreground.Red)
	}
	rounded := contrast
	rounded.Sample.Average = AverageSRGB
	if cell, _ := canvas.Cell(Point{1, 0}, rounded); cell.Style.Foreground.Red != 12 {
		t.Fatalf("rounded mean = %d", cell.Style.Foreground.Red)
	}
	frame, err := canvas.RenderWith(contrast)
	mustOK(t, err)
	defer frame.Close()
	if cell, err := frame.Frame().Cell(Point{}); err != nil || cell.Glyph != "⠁" {
		t.Fatalf("rendered = %+v, %v", cell, err)
	}
	mustOK(t, canvas.LineWith(Point{0, 1}, Point{3, 3}, CanvasInk{Color: depthRed}, LineBresenham))
	if end, err := canvas.Pixel(Point{3, 3}); err != nil || !end.Covered {
		t.Fatal("line end not drawn")
	}
}
