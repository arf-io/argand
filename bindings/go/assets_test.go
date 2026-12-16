package argand

import (
	"encoding/binary"
	"os"
	"testing"
)

func TestCellLayerShadeAndFrame(t *testing.T) {
	layer, err := NewCellLayer(Size{2, 1})
	mustOK(t, err)
	defer layer.Close()
	copyOfLayer := *layer
	if err := layer.Composite(&copyOfLayer, DefaultCellComposite()); err != InvalidArgument {
		t.Fatalf("self composite = %v", err)
	}

	ink := Color{Red: 255, Alpha: 255}
	mustOK(t, layer.Glyph(Point{}, 'A', ink, 1, MixRules{}))
	mustOK(t, layer.Shade(Rect{Size: Size{2, 1}}, 23, MotionFull, MixRules{},
		func(sample ShadeSample, out *ShadeCell) (bool, error) {
			if _, err := copyOfLayer.Cell(sample.Cell); err != WrongPhase {
				t.Errorf("reentrant read = %v", err)
			}
			if err := copyOfLayer.Close(); err != WrongPhase {
				t.Errorf("reentrant close = %v", err)
			}
			if sample.Now != 23 {
				t.Errorf("shade clock = %d", sample.Now)
			}
			out.Glyph = "B"
			return sample.Cell == (Point{}), nil
		}))

	frame, err := NewOffscreenFrame(Size{2, 1})
	mustOK(t, err)
	defer frame.Close()
	mustOK(t, layer.WriteFrame(frame))
	cell, err := frame.Frame().Cell(Point{})
	mustOK(t, err)
	if cell.Glyph != "B" || cell.Style.Foreground != ink || cell.Owner != 0 {
		t.Fatalf("painted cell = %+v", cell)
	}
	mustOK(t, copyOfLayer.Close())
	if _, err := layer.Size(); err != StaleReference {
		t.Fatalf("layer after close = %v", err)
	}
}

func TestCellArtMountAndMaterial(t *testing.T) {
	art, err := DecodeANSIArt("\x1b[31mA", ANSIArtLimits{})
	mustOK(t, err)
	defer art.Close()
	size, cells, err := art.Cells()
	mustOK(t, err)
	if size != (Size{1, 1}) || len(cells) != 1 || cells[0].Scalar != 'A' {
		t.Fatalf("decoded art = %+v %+v", size, cells)
	}

	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err := tree.MountCellArt(Node{}, MountOptions{Enabled: true}, CellArtOptions{Art: art, Opacity: 1})
	mustOK(t, err)
	mustOK(t, art.Close())
	mustOK(t, tree.Publish(Size{1, 1}))
	frame, err := tree.Frame()
	mustOK(t, err)
	cell, err := frame.Cell(Point{})
	mustOK(t, err)
	if cell.Glyph != "A" || cell.Style.Foreground != cells[0].Foreground {
		t.Fatalf("mounted cell = %+v", cell)
	}

	tree, err = NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err = tree.MountLabel(Node{}, MountOptions{Enabled: true}, "A", Style{Foreground: Color{255, 255, 255, 255}})
	mustOK(t, err)
	red := Color{Red: 255, Alpha: 255}
	mustOK(t, tree.SetMaterial(node, Material{Ink: &PaintSource{Kind: PaintSolid, Solid: PaintColorFromRGBA(red), Opacity: 1}, InkOpacity: 1}))
	mustOK(t, tree.Publish(Size{1, 1}))
	frame, err = tree.Frame()
	mustOK(t, err)
	cell, err = frame.Cell(Point{})
	mustOK(t, err)
	if cell.Glyph != "A" || cell.Style.Foreground != red {
		t.Fatalf("material cell = %+v", cell)
	}
}

func TestTDFOutlineAndPalettes(t *testing.T) {
	// A one-glyph TheDraw outline font with a single "A" outline code.
	glyph := []byte{1, 1, 'A', 0}
	data := append([]byte("\x13TheDraw FONTS file\x1a"), 0x55, 0xaa, 0x00, 0xff, 4)
	data = append(data, "Test\x00\x00\x00\x00\x00\x00\x00\x00"...)
	data = append(data, 0, 0, 0, 0, byte(TDFOutline), 0)
	data = binary.LittleEndian.AppendUint16(data, uint16(len(glyph)))
	for i := 0; i < 94; i++ {
		offset := uint16(0xffff)
		if i == 'A'-33 {
			offset = 0
		}
		data = binary.LittleEndian.AppendUint16(data, offset)
	}
	data = append(data, glyph...)
	fonts, err := DecodeTDF(data)
	mustOK(t, err)
	defer fonts.Close()
	info, err := fonts.Info(0)
	mustOK(t, err)
	if info.Name != "Test" || info.Kind != TDFOutline || info.Glyphs != 1 {
		t.Fatalf("font = %+v", info)
	}
	line := [18]rune{}
	for i := range line {
		line[i] = ' '
	}
	line[0] = '─'
	art, err := fonts.Render("A", TDFTextOptions{Outline: &line})
	mustOK(t, err)
	defer art.Close()
	_, cells, err := art.Cells()
	mustOK(t, err)
	if len(cells) != 1 || cells[0].Scalar != '─' {
		t.Fatalf("outline = %+v", cells)
	}

	palettes, err := DecodePalettes([]byte(`[{"id":"dusk","name":"Dusk \ud83c\udf19","colors":["#abc"]}]`), PaletteLimits{})
	mustOK(t, err)
	color, err := ParseHexColor("#abc")
	mustOK(t, err)
	if len(palettes) != 1 || palettes[0].Name != "Dusk 🌙" || len(palettes[0].Colors) != 1 ||
		palettes[0].Colors[0] != color || color != (Color{0xaa, 0xbb, 0xcc, 255}) {
		t.Fatalf("palette = %+v", palettes)
	}
	xterm, err := XtermColor(196)
	mustOK(t, err)
	if xterm != (Color{Red: 255, Alpha: 255}) {
		t.Fatalf("xterm color = %+v", xterm)
	}
}

func TestOutlineFontDraw(t *testing.T) {
	// This fixture is produced by tests/consumer/outline_font.c --write-cff.
	data, err := os.ReadFile("testdata/square.otf")
	mustOK(t, err)
	font, err := DecodeOutlineFont(data)
	mustOK(t, err)
	defer font.Close()
	metrics, err := font.Metrics()
	mustOK(t, err)
	glyph, err := font.Glyph('A')
	mustOK(t, err)
	if metrics.UnitsPerEm != 1000 || glyph != 1 {
		t.Fatalf("font metrics = %+v, glyph = %d", metrics, glyph)
	}
	canvas, err := NewCanvas(Size{100, 100})
	mustOK(t, err)
	defer canvas.Close()
	options := OutlineText{Size: 100, Y: 80, Ink: CanvasInk{Color: Color{Red: 255, Alpha: 255}, Owner: 7}}
	width, err := font.Measure("A", options)
	mustOK(t, err)
	drawn, err := font.Draw(canvas, "A", options)
	mustOK(t, err)
	pixel, err := canvas.Pixel(Point{20, 20})
	mustOK(t, err)
	if width != 80 || drawn != width || !pixel.Covered || pixel.Owner != 7 {
		t.Fatalf("width = %v, draw = %v, pixel = %+v", width, drawn, pixel)
	}
}
