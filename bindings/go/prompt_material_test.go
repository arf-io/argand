package argand

import (
	"runtime"
	"testing"
)

// After tests/consumer/prompt_material.c: a prompt as a material with no
// callback, a paint for the field behind it, for the selection and for the
// ink of each character, and stock twinkling stars beneath the text.

func promptHue() *PaintSource {
	return &PaintSource{Kind: PaintChannels, Opacity: 1, Channels: PaintChannelSet{Space: ColorOKLCH, PerIndex: true, HueStep: 40,
		Channel: [4]PaintTrack{ConstantTrack(.78), ConstantTrack(.13), ConstantTrack(30), ConstantTrack(0)}}}
}

func promptBands() *PaintSource {
	return &PaintSource{Kind: PaintChannels, Opacity: 1, Channels: PaintChannelSet{Space: ColorOKLCH, PerIndex: true,
		Channel: [4]PaintTrack{{Initial: .5, Step: -.15, Minimum: 0, Maximum: 1}, ConstantTrack(.08), ConstantTrack(260), ConstantTrack(0)}}}
}

func promptSky() *CellStars {
	return &CellStars{Seed: 4, Density: .5, Glyphs: []rune{'*'}, Color: Color{255, 255, 255, 255},
		Twinkle: Twinkle{Shape: TwinkleSine, PeriodUs: 2000000, PeriodRangeUs: 2000000, Floor: .2}}
}

func TestPromptPaintsItsFieldSelectionAndInkWithStarsBeneathTheText(t *testing.T) {
	editor, err := NewEditor("night\nsky", EditorOptions{})
	mustOK(t, err)
	defer editor.Close()
	mustOK(t, editor.SetSelection(Selection{Anchor: Caret{Offset: 1}, Active: Caret{Offset: 3}}))
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	ink := promptHue()
	options := PromptOptions{Editor: editor, Flow: PromptGrow, MinRows: 3, MaxRows: 3,
		Text: &Tint{Color: Color{200, 200, 200, 255}, Alpha: 1}, FillPaint: promptBands(), FillIndexRows: true,
		InkPaint: ink, InkIndexStep: 1,
		SelectionPaint: &PaintSource{Kind: PaintSolid, Solid: PaintColorFromRGBA(Color{255, 204, 51, 255}), Opacity: 1},
		Stars:          promptSky()}
	prompt, err := tree.MountPrompt(Node{}, MountOptions{Enabled: true}, options)
	mustOK(t, err)
	runtime.GC() // the node alone keeps the paints, the stars and their glyphs
	size := Size{24, 3}
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(size))
	deadline, err := tree.NextUpdate()
	mustOK(t, err)
	if !deadline.Scheduled || deadline.At != 33333 {
		t.Fatalf("a prompt with a material asks for %+v", deadline)
	}
	cell := func(x, y int32) Cell {
		t.Helper()
		frame, err := tree.Frame()
		mustOK(t, err)
		out, err := frame.Cell(Point{x, y})
		mustOK(t, err)
		return out
	}

	var previous Color
	for x := int32(0); x < 5; x++ {
		got := cell(x, 0)
		want, err := ink.SampleIndex(PaintSample{Position: ContinuousPoint{X: float64(x)}, Motion: MotionFull}, float64(x), RGBAConversion{})
		mustOK(t, err)
		if got.Glyph != "night"[x:x+1] || (x != 1 && x != 2 && got.Style.Foreground != want) || got.Style.Foreground == previous {
			t.Fatalf("cluster %d = %+v, want ink %+v", x, got, want)
		}
		previous = got.Style.Foreground
	}
	if cell(0, 1).Glyph != "s" {
		t.Fatalf("row 1 = %+v", cell(0, 1))
	}
	row0, row1, row2 := cell(20, 0).Style.Background, cell(20, 1).Style.Background, cell(20, 2).Style.Background
	if row0.Blue <= row1.Blue || row1.Blue <= row2.Blue {
		t.Fatalf("rows %+v %+v %+v", row0, row1, row2)
	}
	picked := cell(1, 0).Style.Background
	if picked.Red <= 200 || picked.Blue >= 120 || cell(2, 0).Style.Background != picked || cell(3, 0).Style.Background == picked {
		t.Fatalf("selection %+v", picked)
	}

	sky := promptSky()
	type star struct {
		x, y int32
		ink  Color
	}
	var before []star
	for y := int32(0); y < 3; y++ {
		for x := int32(0); x < 24; x++ {
			if got := cell(x, y); got.Glyph == "*" {
				sampled, err := sky.Sample(0, x, y)
				mustOK(t, err)
				if !sampled.Visible {
					t.Fatalf("star at (%d, %d) the sampler does not place", x, y)
				}
				before = append(before, star{x, y, got.Style.Foreground})
			}
		}
	}
	if len(before) <= 10 || len(before) >= 60 {
		t.Fatalf("%d stars", len(before))
	}
	mustOK(t, tree.Tick(700000, MotionFull))
	mustOK(t, tree.Publish(size))
	changed := 0
	for _, s := range before {
		if got := cell(s.x, s.y); got.Glyph == "*" && got.Style.Foreground != s.ink {
			changed++
		}
	}
	if changed <= len(before)/3 || cell(0, 0).Glyph != "n" {
		t.Fatalf("%d of %d stars twinkled", changed, len(before))
	}

	options.Stars = &CellStars{Density: 3}
	if err := tree.SetPrompt(prompt, options); err != InvalidArgument {
		t.Fatalf("invalid stars = %v", err)
	}
	// The editor is retained by the prompt until the node goes.
	mustOK(t, tree.Remove(prompt))
}

func TestPromptSamplesItsInkFromThePaintOriginAndIndex(t *testing.T) {
	editor, err := NewEditor("abc", EditorOptions{})
	mustOK(t, err)
	defer editor.Close()
	type seen struct{ x, y, index float64 }
	var samples []seen
	ink := &PaintSource{Kind: PaintSampler, Opacity: 1, Sampler: func(sample PaintSample, index float64) (PaintColor, error) {
		samples = append(samples, seen{sample.Position.X, sample.Position.Y, index})
		return PaintColor{Space: ColorOKLCH, Channels: [4]float64{.7, .1, index * 10}, Alpha: 1}, nil
	}}
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	_, err = tree.MountPrompt(Node{}, MountOptions{Enabled: true}, PromptOptions{Editor: editor, InkPaint: ink, InkIndex: 5,
		InkIndexStep: 2, PaintOrigin: Point{10, 4}, BareMarks: true})
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(Size{24, 1}))
	found := map[float64]bool{}
	origin := false
	for _, sample := range samples {
		found[sample.index] = true
		origin = origin || (sample.x == 10 && sample.y == 4 && sample.index == 5)
	}
	if !found[5] || !found[7] || !found[9] || !origin {
		t.Fatalf("samples %+v", samples)
	}
}

func TestPromptMaterialFieldsInASceneDocument(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(`[{"op":"paint","id":"hue","kind":"channels","channels":{"space":"oklch","perIndex":true,"hueStep":40,
		"channels":[{"initial":0.78,"minimum":0.78,"maximum":0.78},{"initial":0.13,"minimum":0.13,"maximum":0.13},
		{"initial":30,"minimum":30,"maximum":30},{}]}},
		{"op":"paint","id":"dusk","kind":"solid","solid":{"space":"srgb","channels":[0.1,0.1,0.3,0]}},
		{"op":"prompt","id":"p","text":"abc","fillPaint":"dusk","inkPaint":"hue","inkIndexStep":1,
		"stars":{"seed":4,"density":0.5,"glyphs":"*","twinkle":{"shape":"sine","periodUs":2000000,"floor":0.2}}}]`))
	mustOK(t, scene.Advance(0, MotionFull))
	frame, err := scene.Render(Size{24, 2})
	mustOK(t, err)
	cell := func(x int32) Cell {
		out, err := frame.Cell(Point{x, 0})
		mustOK(t, err)
		return out
	}
	a, b, c, far := cell(0), cell(1), cell(2), cell(23)
	if a.Glyph != "a" || b.Glyph != "b" || c.Glyph != "c" || a.Style.Foreground == b.Style.Foreground ||
		b.Style.Foreground == c.Style.Foreground {
		t.Fatalf("ink %+v %+v %+v", a, b, c)
	}
	if far.Style.Background.Blue <= far.Style.Background.Red || far.Style.Background.Blue < 70 {
		t.Fatalf("field %+v", far)
	}
	stars := 0
	for x := int32(3); x < 24; x++ {
		if cell(x).Glyph == "*" {
			stars++
		}
	}
	if stars <= 3 {
		t.Fatalf("%d stars", stars)
	}
}
