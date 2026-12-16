package argand

import (
	"math"
	"runtime"
	"strings"
	"testing"
)

// After tests/consumer/component_color.c: color effects, a material whose
// index steps along a label's characters, blend modes on what a stock
// component writes, and the same as scene material fields.

var (
	teal      = Color{40, 180, 160, 200}
	night     = Color{20, 30, 60, 255}
	paper     = Color{240, 240, 240, 255}
	orange    = Color{250, 150, 40, 255}
	mint      = Color{200, 255, 220, 255}
	stageSize = Size{16, 3}
)

func oneEffect(kind ColorEffectKind, amount float64) Color {
	return ApplyEffects(teal, []ColorEffect{{kind, amount}})
}

func nearColor(a, b Color) bool {
	d := func(x, y uint8) bool { return x-y <= 1 || y-x <= 1 }
	return d(a.Red, b.Red) && d(a.Green, b.Green) && d(a.Blue, b.Blue)
}

func TestColorEffectValuesOrderAndValidation(t *testing.T) {
	expect := func(got, want Color) {
		t.Helper()
		if got != want {
			t.Fatalf("got %+v, want %+v", got, want)
		}
	}
	expect(ApplyEffects(teal, nil), teal)
	expect(oneEffect(EffectInvert, 1), Color{215, 75, 95, 200})
	expect(oneEffect(EffectInvert, 0), teal)
	expect(oneEffect(EffectOpacity, .5), Color{40, 180, 160, 100})
	if gray := oneEffect(EffectGrayscale, 1); gray.Red != gray.Green || gray.Green != gray.Blue || gray.Red <= 40 || gray.Red >= 180 {
		t.Fatalf("grayscale %+v", gray)
	}
	if up := oneEffect(EffectExposure, 1); up.Red <= 40 || up.Green <= 180 || up.Blue <= 160 {
		t.Fatalf("exposure %+v", up)
	}
	expect(oneEffect(EffectExposure, 0), teal)
	expect(oneEffect(EffectContrast, 1), teal)
	expect(oneEffect(EffectContrast, 0), Color{128, 128, 128, 200})
	expect(oneEffect(EffectContrast, 2), Color{0, 233, 193, 200})
	expect(oneEffect(EffectGamma, 1), teal)
	if oneEffect(EffectGamma, 2).Red <= 40 || oneEffect(EffectGamma, .5).Red >= 40 {
		t.Fatal("gamma")
	}
	expect(oneEffect(EffectPosterize, 2), Color{0, 255, 255, 200})
	expect(oneEffect(EffectPosterize, 3), Color{0, 128, 128, 200})
	expect(oneEffect(EffectThreshold, .2), Color{255, 255, 255, 200})
	expect(oneEffect(EffectThreshold, .6), Color{0, 0, 0, 200})
	if turned := oneEffect(EffectHue, 180); turned.Red <= turned.Green || turned.Alpha != 200 {
		t.Fatalf("hue %+v", turned)
	}
	if !nearColor(oneEffect(EffectHue, 360), teal) || !nearColor(oneEffect(EffectSaturate, 1), teal) {
		t.Fatal("identity hue or saturation")
	}
	expect(oneEffect(EffectBrightness, .5), Color{20, 90, 80, 200})
	expect(oneEffect(EffectBrightness, 4), Color{160, 255, 255, 200})
	chain := []ColorEffect{{EffectGrayscale, 1}, {EffectInvert, 1}, {EffectOpacity, .25}}
	if gray, both := ApplyEffects(teal, chain[:1]), ApplyEffects(teal, chain); both.Red != 255-gray.Red || both.Alpha != 50 {
		t.Fatalf("chain %+v %+v", gray, both)
	}
	for _, bad := range []ColorEffect{{EffectInvert, 2}, {EffectGamma, 0}, {EffectPosterize, 1}, {EffectContrast, -1},
		{EffectOpacity, math.NaN()}, {40, 1}} {
		if ColorEffectsValid([]ColorEffect{bad}) || ApplyEffects(teal, []ColorEffect{bad}) != teal {
			t.Fatalf("invalid %+v applied", bad)
		}
	}
	if !ColorEffectsValid(nil) {
		t.Fatal("empty list invalid")
	}
	if kind, err := ParseColorEffect("posterize"); err != nil || kind != EffectPosterize {
		t.Fatalf("parse posterize = %v %v", kind, err)
	}
	if _, err := ParseColorEffect("sepia"); err != UnsupportedCapability {
		t.Fatalf("parse sepia = %v", err)
	}
}

type colorStage struct {
	tree         *Tree
	stack, label Node
}

func newColorStage(t *testing.T, back, ink, fill Color) *colorStage {
	t.Helper()
	tree, err := NewTree()
	mustOK(t, err)
	display := MountOptions{Enabled: true}
	panel, err := tree.MountPanel(Node{}, display, PanelOptions{Fill: back})
	mustOK(t, err)
	exact := func(n uint32) Extent { return Extent{Min: n, Max: n, Bounded: true} }
	stack, err := tree.MountBoxLayout(panel, display, BoxLayout{Box: Box{Kind: BoxStack},
		Fallback: BoxItem{Columns: exact(16), Rows: exact(3)}})
	mustOK(t, err)
	slot, err := tree.MountBoxLayout(stack, display, BoxLayout{Box: Box{Kind: BoxStack, Padding: Insets{Left: 2, Top: 1}},
		Fallback: BoxItem{Columns: exact(8), Rows: exact(1)}})
	mustOK(t, err)
	label, err := tree.MountLabel(slot, display, "ARCHWAYS", Style{Foreground: ink, Background: fill})
	mustOK(t, err)
	return &colorStage{tree, stack, label}
}

func (stage *colorStage) show(t *testing.T, node Node, material *Material) {
	t.Helper()
	if material != nil {
		mustOK(t, stage.tree.SetMaterial(node, *material))
		runtime.GC() // the node alone keeps the paints, composites and effect lists
	}
	mustOK(t, stage.tree.Tick(0, MotionFull))
	mustOK(t, stage.tree.Publish(stageSize))
}

func (stage *colorStage) cell(t *testing.T, x, y int32) Cell {
	t.Helper()
	frame, err := stage.tree.Frame()
	mustOK(t, err)
	cell, err := frame.Cell(Point{x, y})
	mustOK(t, err)
	return cell
}

func hueSteps() *PaintSource {
	return &PaintSource{Kind: PaintChannels, Opacity: 1, Channels: PaintChannelSet{Space: ColorOKLCH, PerIndex: true, HueStep: 30,
		Channel: [4]PaintTrack{ConstantTrack(.75), ConstantTrack(.14), ConstantTrack(20), ConstantTrack(0)}}}
}

func TestMaterialInkStepsAlongALabelAndAFillAlongItsCells(t *testing.T) {
	hue := hueSteps()
	stage := newColorStage(t, night, paper, Color{})
	defer stage.tree.Close()
	stage.show(t, stage.label, &Material{Ink: hue})
	flat := stage.cell(t, 2, 1).Style.Foreground
	for x := int32(3); x < 10; x++ {
		if stage.cell(t, x, 1).Style.Foreground != flat {
			t.Fatalf("unstepped ink differs at %d", x)
		}
	}
	stage.show(t, stage.label, &Material{Ink: hue, IndexStep: 1})
	for x := int32(2); x < 10; x++ {
		cell := stage.cell(t, x, 1)
		want, err := hue.SampleIndex(PaintSample{Position: ContinuousPoint{X: float64(x - 2)}, Motion: MotionFull}, float64(x-2), RGBAConversion{})
		mustOK(t, err)
		if cell.Glyph != "ARCHWAYS"[x-2:x-1] || cell.Style.Foreground != want {
			t.Fatalf("glyph %d = %+v, want ink %+v", x, cell, want)
		}
		if x > 2 && cell.Style.Foreground == stage.cell(t, x-1, 1).Style.Foreground {
			t.Fatalf("glyphs %d and %d share a hue", x-1, x)
		}
	}
	stage.show(t, stage.label, &Material{Fill: hue, FillIndexStep: 2})
	third, err := hue.SampleIndex(PaintSample{Position: ContinuousPoint{X: 3}, Motion: MotionFull}, 6, RGBAConversion{})
	mustOK(t, err)
	if stage.cell(t, 5, 1).Style.Background != third || stage.cell(t, 6, 1).Style.Background == third {
		t.Fatalf("fill step: %+v, want %+v", stage.cell(t, 5, 1).Style.Background, third)
	}
}

func composite(t *testing.T, backdrop, source Color, options CompositeOptions) Color {
	t.Helper()
	out, err := CompositeRGBA(backdrop, source, &options)
	mustOK(t, err)
	return out
}

func TestMaterialBlendModesOnFillsInkAndAFillPaint(t *testing.T) {
	multiply, screen := CompositeOptions{Blend: BlendMultiply}, CompositeOptions{Blend: BlendScreen}
	stage := newColorStage(t, night, mint, orange)
	defer stage.tree.Close()
	stage.show(t, stage.label, nil)
	if cell := stage.cell(t, 4, 1); cell.Style.Background != orange || cell.Style.Foreground != mint {
		t.Fatalf("plain label %+v", cell)
	}
	stage.show(t, stage.label, &Material{FillComposite: &multiply, InkComposite: &screen})
	plate := composite(t, night, orange, multiply)
	cell := stage.cell(t, 4, 1)
	if cell.Style.Background != plate || plate == orange || plate.Red >= night.Red+1 {
		t.Fatalf("multiplied plate %+v, want %+v", cell.Style.Background, plate)
	}
	if cell.Style.Foreground != composite(t, plate, mint, screen) || cell.Glyph != "C" {
		t.Fatalf("screened ink %+v", cell)
	}
	if stage.cell(t, 0, 0).Style.Background != night {
		t.Fatal("outside the label changed")
	}
	stage.show(t, stage.label, &Material{InkComposite: &multiply})
	if cell := stage.cell(t, 4, 1); !nearColor(cell.Style.Background, orange) || cell.Style.Foreground != composite(t, orange, mint, multiply) {
		t.Fatalf("ink only %+v", cell)
	}

	clear := newColorStage(t, night, mint, Color{})
	defer clear.tree.Close()
	wash := Color{255, 128, 128, 255}
	clear.show(t, clear.label, &Material{Fill: &PaintSource{Kind: PaintSolid, Solid: PaintColorFromRGBA(wash), Opacity: 1}, FillComposite: &screen})
	if want := composite(t, night, wash, screen); clear.cell(t, 4, 1).Style.Background != want || want.Blue <= night.Blue || want.Blue == 255 {
		t.Fatalf("blended fill paint %+v, want %+v", clear.cell(t, 4, 1).Style.Background, want)
	}

	under := newColorStage(t, night, mint, Color{})
	defer under.tree.Close()
	glass := Color{90, 60, 200, 255}
	plateNode, err := under.tree.MountPanel(under.stack, MountOptions{Enabled: true}, PanelOptions{Fill: glass})
	mustOK(t, err)
	under.show(t, plateNode, &Material{FillComposite: &screen})
	ground := composite(t, night, glass, screen)
	if cell := under.cell(t, 4, 1); cell.Style.Background != ground || cell.Glyph != "C" || cell.Style.Foreground != composite(t, mint, glass, screen) {
		t.Fatalf("text under a screened plate %+v", cell)
	}

	half := newColorStage(t, night, mint, Color{250, 150, 40, 128})
	defer half.tree.Close()
	half.show(t, half.label, &Material{FillComposite: &CompositeOptions{Blend: BlendDissolve, Seed: 5}})
	panel := 0
	for x := int32(2); x < 10; x++ {
		if half.cell(t, x, 1).Style.Background == night {
			panel++
		}
	}
	if panel == 0 || panel == 8 {
		t.Fatalf("dissolve kept the panel in %d of 8 cells", panel)
	}

	// A mix rule and a composite together fail the frame.
	mustOK(t, stage.tree.SetMaterial(stage.label, Material{FillComposite: &multiply, Mix: &MaterialMix{FillAlpha: .5}}))
	if err := stage.tree.Publish(stageSize); err != InvalidArgument {
		t.Fatalf("mix and composite = %v", err)
	}
}

func TestMaterialEffectsOnInkAndFills(t *testing.T) {
	gray := []ColorEffect{{EffectGrayscale, 1}}
	negative := []ColorEffect{{EffectInvert, 1}, {EffectBrightness, .5}}
	stage := newColorStage(t, night, mint, orange)
	defer stage.tree.Close()
	stage.show(t, stage.label, &Material{InkEffects: gray, FillEffects: negative})
	if cell := stage.cell(t, 4, 1); cell.Style.Foreground != ApplyEffects(mint, gray) || cell.Style.Background != ApplyEffects(orange, negative) {
		t.Fatalf("effects %+v", cell)
	}
	if stage.cell(t, 0, 0).Style.Background != night {
		t.Fatal("outside the label changed")
	}
	red := &PaintSource{Kind: PaintSolid, Solid: PaintColorFromRGBA(Color{255, 0, 0, 255}), Opacity: 1}
	stage.show(t, stage.label, &Material{Ink: red, InkEffects: negative[:1]})
	if got := stage.cell(t, 4, 1).Style.Foreground; got != (Color{0, 255, 255, 255}) {
		t.Fatalf("effect after ink paint %+v", got)
	}
	mustOK(t, stage.tree.SetMaterial(stage.label, Material{InkEffects: []ColorEffect{{EffectPosterize, 1}}}))
	if err := stage.tree.Publish(stageSize); err != InvalidArgument {
		t.Fatalf("invalid effects = %v", err)
	}
}

func TestMaterialFieldsInASceneDocument(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(`[{"op":"paint","id":"hue","kind":"channels","channels":{"space":"oklch","perIndex":true,"hueStep":30,
		"channels":[{"initial":0.75,"minimum":0.75,"maximum":0.75},{"initial":0.14,"minimum":0.14,"maximum":0.14},
		{"initial":20,"minimum":20,"maximum":20},{}]}},
		{"op":"material","id":"rainbow","ink":"hue","indexStep":1,"fillComposite":{"blend":"multiply"},
		"inkEffects":[{"kind":"brightness","amount":0.5}]},
		{"op":"panel","id":"back","fill":"#fa9628"},
		{"op":"label","id":"word","parent":"back","text":"ARCHWAYS","foreground":"#ffffff","material":"rainbow"}]`))
	mustOK(t, scene.Advance(0, MotionFull))
	frame, err := scene.Render(Size{12, 2})
	mustOK(t, err)
	var previous Color
	for x := int32(0); x < 8; x++ {
		cell, err := frame.Cell(Point{x, 0})
		mustOK(t, err)
		ink := cell.Style.Foreground
		if cell.Glyph != "ARCHWAYS"[x:x+1] || ink == previous || ink.Red > 128 || ink.Green > 128 || ink.Blue > 128 {
			t.Fatalf("document cell %d = %+v", x, cell)
		}
		previous = ink
	}
	for _, refused := range [][2]string{
		{`{"op":"material","id":"m","mix":{"fillAlpha":0.5},"inkComposite":{"blend":"screen"}}`, "mix"},
		{`{"op":"material","id":"m","inkEffects":[{"kind":"gamma","amount":0}]}`, "inkEffects"},
		{`{"op":"material","id":"m","fillEffects":[{"kind":"sepia","amount":1}]}`, "kind"},
	} {
		scene, err := NewScene(nil)
		mustOK(t, err)
		err = scene.Command(refused[0])
		scene.Close()
		if err == nil || !strings.Contains(err.Error(), refused[1]) {
			t.Fatalf("%s: %v", refused[0], err)
		}
	}
}
