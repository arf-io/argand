package argand

import (
	"slices"
	"strings"
	"testing"
)

var pickerBlue = PaintColor{Space: ColorOKLCH, Channels: [4]float64{0.72, 0.13, 250}, Alpha: 1}

func publishedText(t *testing.T, tree *Tree, size Size) string {
	t.Helper()
	mustOK(t, tree.Publish(size))
	frame, err := tree.Frame()
	mustOK(t, err)
	var text strings.Builder
	for y := int32(0); y < int32(size.Rows); y++ {
		for x := int32(0); x < int32(size.Columns); x++ {
			cell, err := frame.Cell(Point{X: x, Y: y})
			mustOK(t, err)
			if cell.Glyph == "" {
				text.WriteByte(' ')
			}
			text.WriteString(cell.Glyph)
		}
		text.WriteByte('\n')
	}
	return text.String()
}

func pressKey(t *testing.T, tree *Tree, code uint32, modifiers uint32) {
	t.Helper()
	_, err := tree.Dispatch(0, Input{Kind: KeyEvent, Key: KeyInput{Code: code, Modifiers: modifiers}}, DispatchPolicy{})
	mustOK(t, err)
}

func nextPick(t *testing.T, tree *Tree) (ColorPickerEvent, bool) {
	t.Helper()
	intent, waiting, err := tree.PeekIntent()
	mustOK(t, err)
	if !waiting {
		return ColorPickerEvent{}, false
	}
	event, err := DecodeColorPickerIntent(intent)
	mustOK(t, err)
	mustOK(t, tree.PopIntent())
	return event, true
}

func TestColorWords(t *testing.T) {
	text, err := pickerBlue.Text()
	if err != nil || text != "oklch 0.72 0.13 250" {
		t.Fatalf("text = %q %v", text, err)
	}
	if color, err := ParseColor(text); err != nil || color != pickerBlue {
		t.Fatalf("parsed = %+v %v", color, err)
	}
	color, err := ParseColor("hsl(200, 0.5, 0.6 / 0.8)")
	if err != nil || color != (PaintColor{ColorHSL, [4]float64{200, 0.5, 0.6}, 0.8}) {
		t.Fatalf("hsl = %+v %v", color, err)
	}
	for _, refused := range []string{"", "sea", "oklch 0.72", "#12"} {
		if _, err := ParseColor(refused); err != InvalidArgument {
			t.Fatalf("%q = %v", refused, err)
		}
	}
	for space := ColorSRGB; space <= ColorCMYK; space++ {
		if again, err := ParseColorSpace(space.String()); err != nil || again != space {
			t.Fatalf("%s = %v %v", space, again, err)
		}
	}
	if _, err := ParseColorSpace(""); err != InvalidArgument {
		t.Fatal("no space accepted")
	}
	for _, none := range []ColorSpace{ColorDefault, 8} {
		if none.String() != "" || len(none.Channels()) != 0 {
			t.Fatalf("%d is a space", none)
		}
	}
	channels := ColorOKLCH.Channels()
	if len(channels) != 3 || channels[2].Name != "hue" || channels[2].High != 360 || !channels[2].Turns || len(ColorCMYK.Channels()) != 4 {
		t.Fatalf("channels = %+v", channels)
	}
}

func TestColorsApart(t *testing.T) {
	want := []Color{{112, 179, 247, 255}, {222, 160, 82, 255}, {225, 143, 198, 255}, {97, 197, 148, 255}}
	for _, count := range []int{4, 9} {
		if made, err := (ColorsApart{}).Colors(count); err != nil || len(made) != count || !slices.Equal(made[:4], want) {
			t.Fatalf("%d colors = %v %v", count, made, err)
		}
	}
	paper := Color{250, 248, 240, 255}
	made, err := ColorsApart{Ground: paper, Contrast: 4.5, Turn: 90}.Colors(3)
	if err != nil || made[0] != (Color{142, 86, 124, 255}) {
		t.Fatalf("on paper = %v %v", made, err)
	}
	for _, color := range made {
		if ColorContrast(color, paper) < 4.5 {
			t.Fatalf("%v is too near to the paper", color)
		}
	}
	if _, err := (ColorsApart{Ground: Color{118, 118, 118, 255}, Contrast: 7}).Colors(2); err != OutOfRange {
		t.Fatalf("a contrast there is not = %v", err)
	}
	if _, err := (ColorsApart{Lightness: 2}).Colors(2); err != InvalidArgument {
		t.Fatalf("a lightness there is not = %v", err)
	}
	if _, err := (ColorsApart{}).Colors(-1); err != InvalidArgument {
		t.Fatalf("fewer than none = %v", err)
	}
}

func TestPagePalettesAndColorMaps(t *testing.T) {
	pages := PagePalettes()
	shipped, err := ShippedPalettes()
	mustOK(t, err)
	if len(pages) != 9 || pages[0].Name != "velvet" || len(shipped) != 48 || PageRole(0).String() != "ink" || PageRole(PageRoles).String() != "" {
		t.Fatalf("%d pages, %d palettes", len(pages), len(shipped))
	}
	if tidal, err := FindPagePalette("tidal"); err != nil || tidal != pages[1] {
		t.Fatalf("tidal = %+v %v", tidal, err)
	}
	if _, err := FindPagePalette("nowhere"); err != InvalidArgument {
		t.Fatal(err)
	}
	last := shipped[len(shipped)-1]
	if found, err := FindShippedPalette(last.ID); err != nil || found.Name != last.Name || len(found.Colors) != len(last.Colors) {
		t.Fatalf("%s = %+v %v", last.ID, found, err)
	}
	if _, err := FindShippedPalette("nowhere"); err != InvalidArgument {
		t.Fatal(err)
	}
	made, err := MakePagePalette(shipped[0].Colors, shipped[0].Background, shipped[0].Ink)
	mustOK(t, err)
	if made.Roles[PageInk] == made.Roles[PageText] || made.Name != "" {
		t.Fatalf("made = %+v", made)
	}
	if _, err := MakePagePalette(nil, Color{}, Color{}); err != InvalidArgument {
		t.Fatalf("a page of nothing = %v", err)
	}

	story, err := NewColorStory(pages[0], pages[1])
	mustOK(t, err)
	if to, err := story.Apply(pages[0].Roles[PageC]); err != nil || to != pages[1].Roles[PageC] {
		t.Fatalf("story = %+v %v", to, err)
	}
	tree, err := NewTree()
	mustOK(t, err)
	deep, through := pages[0].Roles[PageDeep], pages[1].Roles[PageDeep]
	panel, err := tree.MountPanel(Node{}, skinDisplay, PanelOptions{Fill: deep})
	mustOK(t, err)
	show := func(want Color) {
		t.Helper()
		mustOK(t, tree.Publish(Size{4, 2}))
		if got := publishedCell(t, tree, 1, 1).Style.Background; got != want {
			t.Fatalf("panel = %+v, want %+v", got, want)
		}
	}
	show(deep)
	mustOK(t, tree.SetColorMap(story))
	show(through)
	mustOK(t, tree.SetOwnColors(panel, true))
	show(deep)
	mustOK(t, tree.SetOwnColors(panel, false))
	show(through)
	if err := story.Close(); err != WrongPhase {
		t.Fatalf("a map in use closed: %v", err)
	}
	mustOK(t, tree.SetColorMap(nil))
	show(deep)
	mustOK(t, tree.SetColorMap(story))
	mustOK(t, tree.Close())
	mustOK(t, story.Close())
	if _, err := story.Apply(deep); err != StaleReference {
		t.Fatalf("closed map = %v", err)
	}
	red, blue := Color{Red: 9, Alpha: 255}, Color{Blue: 9, Alpha: 255}
	for _, refused := range [][]ColorPair{nil, {{red, blue}, {red, red}}} {
		if _, err := NewColorMap(refused); err != InvalidArgument {
			t.Fatalf("%v = %v", refused, err)
		}
	}
	pair, err := NewColorMap([]ColorPair{{red, blue}})
	mustOK(t, err)
	mustOK(t, pair.Close())
}

func TestTreeGlyphStyle(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	_, err = tree.MountDigits(Node{}, skinDisplay, DigitsOptions{Text: "8", Face: DigitsSegments, Foreground: Color{200, 210, 220, 255}})
	mustOK(t, err)
	drawn := publishedText(t, tree, Size{16, 8})
	mustOK(t, tree.SetGlyphStyle(GlyphsBraille))
	if style, err := tree.GlyphStyle(); err != nil || style != GlyphsBraille {
		t.Fatalf("style = %v %v", style, err)
	}
	dots := publishedText(t, tree, Size{16, 8})
	if dots == drawn || strings.Trim(dots, " \n") == "" {
		t.Fatalf("drawn alike:\n%s", dots)
	}
	for _, glyph := range dots {
		if glyph != ' ' && glyph != '\n' && (glyph < 0x2800 || glyph > 0x28ff) {
			t.Fatalf("%q is not braille", glyph)
		}
	}
	if err := tree.SetGlyphStyle(GlyphsShapesSextants + 1); err != InvalidArgument {
		t.Fatal(err)
	}
}

func TestColorPicker(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	node, err := tree.MountColorPicker(Node{}, skinControl, ColorPickerOptions{}, pickerBlue)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{90, 28}))
	mustOK(t, tree.SetFocus(node))
	if said := publishedText(t, tree, Size{90, 28}); !strings.Contains(said, "chroma across, lightness up") {
		t.Fatal(said)
	}
	if color, err := tree.PickedColor(node); err != nil || color != pickerBlue {
		t.Fatalf("picked = %+v %v", color, err)
	}
	pressKey(t, tree, KeyRight, 0)
	event, waiting := nextPick(t, tree)
	color, err := tree.PickedColor(node)
	mustOK(t, err)
	if !waiting || event.Changes != ColorPickerChanged || event.Color != color || color.Channels[1] <= pickerBlue.Channels[1] {
		t.Fatalf("event = %+v, color %+v", event, color)
	}
	pressKey(t, tree, 'c', ModControl)
	want, err := color.Text()
	mustOK(t, err)
	if event, _ := nextPick(t, tree); event.Changes != ColorPickerCopied || event.Text != want {
		t.Fatalf("copied = %+v, want %q", event, want)
	}
	orange, err := ParseColor("#ff8800")
	mustOK(t, err)
	mustOK(t, tree.SetPickedColor(node, orange))
	if event, waiting := nextPick(t, tree); waiting {
		t.Fatalf("the program's own change = %+v", event)
	}
	if said := publishedText(t, tree, Size{90, 28}); !strings.Contains(said, "#ff8800") {
		t.Fatal(said)
	}

	ember, err := FindPagePalette("ember")
	mustOK(t, err)
	mine := NamedPalette{ID: "mine", Name: "Harbour", Colors: Palette{{0x11, 0x22, 0x33, 255}, {0x44, 0x55, 0x66, 255}}}
	options := ColorPickerOptions{Parts: ColorPickerPalettes | ColorPickerHints, Palettes: []NamedPalette{mine}, Give: true, Given: 2,
		PaletteSets: OwnPalettes | PagePaletteSet, Page: &ember, Words: map[ColorPickerWord]string{ColorWordGive: "u: take it"}}
	mustOK(t, tree.ConfigureColorPicker(node, options))
	said := publishedText(t, tree, Size{90, 20})
	for _, words := range []string{"Harbour", "#445566", "Velvet Circuitry", "u: take it"} {
		if !strings.Contains(said, words) {
			t.Fatalf("no %q in\n%s", words, said)
		}
	}
	pressKey(t, tree, 'u', 0)
	if event, _ := nextPick(t, tree); event.Changes != ColorPickerGiven || event.Palette != 0 {
		t.Fatalf("given = %+v", event)
	}
	mustOK(t, tree.ConfigureColorPicker(node, ColorPickerOptions{Form: ColorPickerStrip, Spaces: []ColorSpace{ColorHSL},
		Gamut: GamutReduceChroma, Opaque: true}))
	if color, err := tree.PickedColor(node); err != nil || color.Space != ColorHSL {
		t.Fatalf("in hsl = %+v %v", color, err)
	}
	for _, refused := range []ColorPickerOptions{{Channel: 5}, {Spaces: []ColorSpace{7}}, {Gamut: GamutReject}, {Title: "a\x00b"},
		{Words: map[ColorPickerWord]string{999: "word"}}, {Palettes: []NamedPalette{{Name: "empty"}}}} {
		if err := tree.ConfigureColorPicker(node, refused); err != InvalidArgument {
			t.Fatalf("%+v = %v", refused, err)
		}
	}
	if _, err := DecodeColorPickerIntent(Intent{Kind: ControlIntentKind}); err == nil {
		t.Fatal("another node's intent decoded")
	}
	if ColorWordHex.String() != "hex" || ColorPickerWord(999).String() != "" {
		t.Fatal("stock words")
	}
}
