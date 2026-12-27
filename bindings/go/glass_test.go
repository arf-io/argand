package argand

import (
	"math"
	"testing"
)

// After tests/consumer/glass_panel.c and cell_blend_surface.c.

// glassStage is a blue left half of a cell, a letter, and night.
func glassStage(t *testing.T) (Frame, Surface) {
	t.Helper()
	frame, err := NewOffscreenFrame(Size{Columns: 6, Rows: 1})
	mustOK(t, err)
	t.Cleanup(func() { frame.Close() })
	surface, err := frame.Surface()
	mustOK(t, err)
	mustOK(t, surface.Fill(Rect{Size: Size{Columns: 6, Rows: 1}}, Color{Alpha: 255}, 3))
	mustOK(t, surface.Glyph(Point{}, "▌", 1, Style{Foreground: sweepBlue}, 3))
	mustOK(t, surface.Glyph(Point{X: 3}, "a", 1, Style{Foreground: Color{255, 255, 255, 255}}, 3))
	return frame.Frame(), surface
}

func glassCell(t *testing.T, frame Frame, x int32) Cell {
	t.Helper()
	cell, err := frame.Cell(Point{X: x})
	return must(t, cell, err)
}

func TestGlassOnASurface(t *testing.T) {
	all := Rect{Size: Size{Columns: 6, Rows: 1}}
	frame, surface := glassStage(t)
	before := glassCell(t, frame, 3)
	mustOK(t, surface.Glass(all, Glass{}, 0))
	if after := glassCell(t, frame, 3); after != before {
		t.Fatalf("clear glass made %+v of %+v", after, before)
	}
	mustOK(t, surface.Glass(all, Glass{Tint: Color{Red: 255, Alpha: 128}}, 9))
	if cell := glassCell(t, frame, 3); cell.Glyph != "a" || cell.Owner != 9 || cell.Style.Background.Red < 60 || cell.Style.Foreground.Green > 250 {
		t.Fatalf("beneath a tint = %+v", cell)
	}
	frame, surface = glassStage(t)
	mustOK(t, surface.Glass(all, Glass{Frost: 1.5}, 0))
	for x := int32(0); x < 6; x++ {
		if glassCell(t, frame, x).Glyph == "a" {
			t.Fatal("a letter is to be read through frost")
		}
	}
	frame, surface = glassStage(t)
	mustOK(t, surface.Glass(all, Glass{Refraction: ContinuousPoint{X: 1}}, 0))
	if cell := glassCell(t, frame, 4); cell.Glyph != "a" {
		t.Fatalf("a column to the right = %+v", cell)
	}
	for name, wrong := range map[string]Glass{
		"frost below zero":      {Frost: -1},
		"too much frost":        {Frost: GlassFrostMax + 1},
		"a refraction by none":  {Refraction: ContinuousPoint{X: math.NaN()}},
		"glyphs that none uses": {Composite: &CompositeOptions{Glyphs: CellGlyphsSextants}},
	} {
		if err := surface.Glass(all, wrong, 0); err != InvalidArgument {
			t.Errorf("%s = %v", name, err)
		}
	}
	if cell := glassCell(t, frame, 4); cell.Glyph != "a" {
		t.Fatalf("a refused glass left %+v", cell)
	}
}

func TestCellsOverCells(t *testing.T) {
	one := Rect{Size: Size{Columns: 1, Rows: 1}}
	above := []ShadeCell{{Glyph: "▐", Columns: 1, Style: Style{Foreground: sweepRed}}}
	subcell := &CompositeOptions{Method: CompositeSubcell}
	both := func(style Style) bool {
		return style == Style{Foreground: sweepRed, Background: sweepBlue} || style == Style{Foreground: sweepBlue, Background: sweepRed}
	}
	frame, surface := glassStage(t)
	mustOK(t, surface.BlendCells(one, above, subcell, 5))
	if cell := glassCell(t, frame, 0); !both(cell.Style) || cell.Owner != 5 {
		t.Fatalf("two halves = %+v", cell)
	}
	mustOK(t, surface.BlendFill(one, Color{Green: 255, Alpha: 255}, nil, 0))
	if color := ground(t, frame, Point{}); color != (Color{Green: 255, Alpha: 255}) {
		t.Fatalf("a fill = %+v", color)
	}
	if err := surface.BlendCells(Rect{Size: Size{Columns: 2, Rows: 1}}, above, nil, 0); err != InvalidArgument {
		t.Errorf("a cell too few = %v", err)
	}
	if err := surface.BlendCells(one, above, &CompositeOptions{Method: 7}, 0); err != InvalidArgument {
		t.Errorf("an unknown method = %v", err)
	}

	// A layer that says nothing replaces the character; one that mixes inside the cells keeps both halves.
	source, err := NewOffscreenFrame(Size{Columns: 1, Rows: 1})
	mustOK(t, err)
	defer source.Close()
	mustOK(t, source.SetGlyph(Point{}, "▐", 1, Style{Foreground: sweepRed}, 4))
	for _, way := range []*CompositeOptions{nil, subcell} {
		frame, surface = glassStage(t)
		mustOK(t, surface.Compose([]SurfaceLayer{{Source: source.Frame(), Region: one, Opacity: 1, Composite: way}}))
		if cell := glassCell(t, frame, 0); both(cell.Style) != (way != nil) {
			t.Fatalf("a layer over a half, mixed inside: %t = %+v", way != nil, cell)
		}
	}
}

func TestGlassPanel(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	mount := MountOptions{Enabled: true}
	layers, err := tree.MountBoxLayout(Node{}, mount, BoxLayout{Box: Box{Kind: BoxStack}, Fallback: BoxItem{GrowColumns: true, GrowRows: true}})
	mustOK(t, err)
	_, err = tree.MountLabel(layers, mount, "letters beneath", Style{Foreground: Color{255, 255, 255, 255}})
	mustOK(t, err)
	node, err := tree.MountGlassPanel(layers, mount, PanelOptions{Framed: true, Border: Style{Foreground: Color{255, 255, 255, 255}}}, Glass{Tint: Color{Red: 255, Alpha: 128}})
	mustOK(t, err)
	show := func() Frame {
		t.Helper()
		mustOK(t, tree.Publish(Size{Columns: 15, Rows: 3}))
		frame, err := tree.Frame()
		return must(t, frame, err)
	}
	frame := show()
	if color := ground(t, frame, Point{X: 3, Y: 1}); color.Red < 60 || glassCell(t, frame, 0).Glyph == "l" {
		t.Fatalf("a framed pane = %+v", color)
	}
	stay := &CompositeOptions{Space: ColorOKLab, Gamut: GamutReduceChroma}
	mustOK(t, tree.SetGlassPanel(node, PanelOptions{}, Glass{Tint: Color{Blue: 255, Alpha: 128}, Composite: stay}))
	frame = show()
	if color := ground(t, frame, Point{X: 3, Y: 1}); color.Blue < 60 || glassCell(t, frame, 0).Glyph != "l" {
		t.Fatalf("a pane after a change = %+v", color)
	}
	if err := tree.SetGlassPanel(node, PanelOptions{}, Glass{Frost: -1}); err != InvalidArgument {
		t.Errorf("a refused glass = %v", err)
	}
	if glassCell(t, show(), 0).Glyph != "l" {
		t.Error("a refused glass changed the panel")
	}
}
