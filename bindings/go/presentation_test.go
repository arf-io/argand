package argand

import (
	"strings"
	"testing"
)

func publishedRow(t *testing.T, tree *Tree, y int32, columns int) string {
	t.Helper()
	var line strings.Builder
	for x := 0; x < columns; x++ {
		glyph := publishedCell(t, tree, int32(x), y).Glyph
		if glyph == "" {
			glyph = " "
		}
		line.WriteString(glyph)
	}
	return line.String()
}

func TestTextEffectViewTransition(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	transformed := 0
	options := TextEffectViewOptions{Text: "abcd", Preferred: Size{4, 1}, StartUs: 1000, DoneUs: 400,
		Paint:  TextPaintOptions{Base: TextPaintStyle{Color: skinInk}},
		Effect: TextEffect{DurationUs: 400, Visibility: TextReveal, OpacityEasing: Linear}}
	view, err := tree.MountTextEffectView(Node{}, skinDisplay, options)
	mustOK(t, err)
	mustOK(t, tree.Tick(1000, MotionFull))
	mustOK(t, tree.Publish(Size{4, 1}))
	if row := publishedRow(t, tree, 0, 4); strings.TrimSpace(row) != "" {
		t.Fatalf("revealed before the start: %q", row)
	}
	if next, _ := tree.NextUpdate(); !next.Scheduled || next.At > 1000+16000 {
		t.Fatalf("transition cadence = %+v", next)
	}
	mustOK(t, tree.Tick(1400, MotionFull))
	mustOK(t, tree.Publish(Size{4, 1}))
	if row := publishedRow(t, tree, 0, 4); row != "abcd" {
		t.Fatalf("finished reveal = %q", row)
	}
	// A Go transform replaces glyphs through the mounted view.
	options.Effect.Visibility, options.StartUs = TextVisible, 1450
	options.Effect.Transform = func(_ TextEffectSample, pose TextPose) (TextPose, error) {
		transformed++
		pose.Glyph = strings.ToUpper(pose.Glyph)
		return pose, nil
	}
	mustOK(t, tree.SetTextEffectView(view, options))
	mustOK(t, tree.Tick(1500, MotionFull))
	mustOK(t, tree.Publish(Size{4, 1}))
	if row := publishedRow(t, tree, 0, 4); row != "ABCD" || transformed != 4 {
		t.Fatalf("transformed view = %q after %d calls", row, transformed)
	}
}

func TestShadeViewAndModalStack(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	dim := func(sample ShadeSample, out *ShadeCell) (bool, error) {
		*out = ShadeTint(sample.Below, Color{0, 0, 0, 255}, .5, false, sample.Rules)
		return true, nil
	}
	panel, err := tree.MountPanel(Node{}, skinDisplay, PanelOptions{Fill: Color{200, 100, 0, 255}})
	mustOK(t, err)
	stack, err := tree.MountModalStack(panel, skinDisplay)
	mustOK(t, err)
	_, err = tree.MountLabel(stack, skinDisplay, "base", skinInk)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{8, 3}))
	if bg := publishedCell(t, tree, 6, 2).Style.Background; bg != (Color{200, 100, 0, 255}) {
		t.Fatalf("base fill = %+v", bg)
	}
	layer, err := tree.PushModal(stack, ModalLayer{Bounds: Rect{Origin: Point{2, 1}, Size: Size{4, 1}},
		Dismissible: true, Backdrop: dim})
	mustOK(t, err)
	_, err = tree.MountLabel(layer, skinDisplay, "top", skinInk)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{8, 3}))
	if bg := publishedCell(t, tree, 6, 2).Style.Background; bg.Red < 95 || bg.Red > 105 || bg.Green < 45 || bg.Green > 55 {
		t.Fatalf("dimmed base = %+v", bg)
	}
	if row := publishedRow(t, tree, 1, 8); !strings.Contains(row, "top") {
		t.Fatalf("layer row = %q", row)
	}
	if depth, err := tree.ModalDepth(stack); err != nil || depth != 1 {
		t.Fatalf("modal depth = %d, %v", depth, err)
	}
	if top, err := tree.ModalTop(stack); err != nil || top != layer {
		t.Fatalf("modal top = %+v, %v", top, err)
	}
	if len(tree.state.leases) != 1 {
		t.Fatalf("modal leases = %d", len(tree.state.leases))
	}
	removed, err := tree.DismissModal(stack, false)
	if err != nil || !removed || len(tree.state.leases) != 0 {
		t.Fatalf("dismiss = %v, %v with %d leases", removed, err, len(tree.state.leases))
	}
	mustOK(t, tree.Publish(Size{8, 3}))
	if bg := publishedCell(t, tree, 6, 2).Style.Background; bg != (Color{200, 100, 0, 255}) {
		t.Fatalf("restored base = %+v", bg)
	}

	// A shade view stacked over a panel darkens only its region.
	shaded, err := NewTree()
	mustOK(t, err)
	defer shaded.Close()
	box, err := shaded.MountBoxLayout(Node{}, skinDisplay, BoxLayout{Box: Box{Kind: BoxStack}, Fallback: BoxItem{GrowColumns: true, GrowRows: true}})
	mustOK(t, err)
	_, err = shaded.MountPanel(box, skinDisplay, PanelOptions{Fill: Color{200, 100, 0, 255}})
	mustOK(t, err)
	shade, err := shaded.MountShadeView(box, skinDisplay, ShadeViewOptions{Shade: dim, Region: Rect{Size: Size{2, 1}}})
	mustOK(t, err)
	mustOK(t, shaded.Publish(Size{8, 3}))
	if bg := publishedCell(t, shaded, 0, 0).Style.Background; bg.Red > 105 {
		t.Fatalf("shaded cell = %+v", bg)
	}
	if bg := publishedCell(t, shaded, 3, 0).Style.Background; bg != (Color{200, 100, 0, 255}) {
		t.Fatalf("unshaded cell = %+v", bg)
	}
	if err := shaded.SetShadeView(shade, ShadeViewOptions{}); err != InvalidArgument {
		t.Fatalf("shade view without a shade = %v", err)
	}
}

func TestWindowChromeControls(t *testing.T) {
	ink := Style{Foreground: Color{0xf1, 0x8c, 0x8c, 255}, Background: Color{0x1e, 0x29, 0x38, 255}}
	controls := []WindowControl{
		{Action: WindowMinimize, Glyph: GlyphOf(0x2212), Label: "Min", Ink: ink, Framed: true, Border: StockBorder(BorderRounded)},
		{Action: WindowMaximize, Glyph: "+", Label: "Max", Ink: ink, Framed: true, Border: StockBorder(BorderRounded)},
		{Action: WindowClose, Glyph: GlyphOf(0xd7), Label: "Close", Ink: ink, Framed: true, Border: StockBorder(BorderRounded)}}
	right := WindowChrome{Controls: controls, Side: WindowChromeRight, Control: Size{10, 3}, Inset: 3, Gap: 1, Top: 1}
	left := right
	left.Side = WindowChromeLeft
	rects, err := right.Layout(60)
	mustOK(t, err)
	if rects[0].Origin.X != 25 || rects[2].Origin.X != 47 || rects[2].Origin.Y != 1 {
		t.Fatalf("right layout = %+v", rects)
	}
	if index, hit, err := left.Hit(60, Point{15, 2}); err != nil || !hit || index != 1 {
		t.Fatalf("hit = %d %v %v", index, hit, err)
	}
	if _, hit, _ := left.Hit(60, Point{13, 2}); hit {
		t.Fatal("the gap between controls was hit")
	}
	// Twelve controls, more than the eight the record once held.
	many := WindowChrome{Side: WindowChromeLeft, Control: Size{2, 1}}
	for i := 0; i < 12; i++ {
		many.Controls = append(many.Controls, WindowControl{Action: WindowCustom, Glyph: "x", Ink: ink})
	}
	manyRects, err := many.Layout(40)
	mustOK(t, err)
	if len(manyRects) != 12 || manyRects[11].Origin.X != 22 {
		t.Fatalf("twelve controls = %+v", manyRects)
	}
	if index, hit, err := many.Hit(40, Point{23, 0}); err != nil || !hit || index != 11 {
		t.Fatalf("hit the twelfth = %d %v %v", index, hit, err)
	}
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	root, err := tree.MountPanel(Node{}, skinDisplay, PanelOptions{Fill: Color{0x10, 0x13, 0x19, 255}})
	mustOK(t, err)
	bar, err := tree.MountWindowChrome(root, MountOptions{Enabled: true, HitTestable: true}, right)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{60, 5}))
	if publishedCell(t, tree, 25, 1).Glyph != "╭" || publishedCell(t, tree, 34, 3).Glyph != "╯" ||
		publishedCell(t, tree, 27, 2).Glyph != "−" || publishedCell(t, tree, 29, 2).Glyph != "M" {
		t.Fatalf("chrome row = %q", publishedRow(t, tree, 2, 60))
	}
	for _, down := range []bool{true, false} {
		kind := PointerDownEvent
		if !down {
			kind = PointerUpEvent
		}
		pressed := uint32(0)
		if down {
			pressed = PrimaryButton
		}
		_, err := tree.Dispatch(1, Input{Kind: kind, Pointer: PointerInput{ID: 1, Position: Point{37, 2},
			Button: PrimaryButton, Pressed: pressed, HasPosition: true}}, DispatchPolicy{})
		mustOK(t, err)
	}
	intent, pending, err := tree.PeekIntent()
	if err != nil || !pending || intent.Kind != WindowChromeIntent || intent.Payload != "\x01\x00\x00\x00\x00\x00\x00\x00" {
		t.Fatalf("chrome intent = %+v %v %v", intent, pending, err)
	}
	left.Controls[0].Label = "Back"
	mustOK(t, tree.SetWindowChrome(bar, left))
	mustOK(t, tree.Publish(Size{60, 5}))
	if publishedCell(t, tree, 7, 2).Glyph != "B" {
		t.Fatalf("replaced chrome row = %q", publishedRow(t, tree, 2, 60))
	}
}
