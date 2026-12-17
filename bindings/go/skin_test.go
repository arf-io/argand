package argand

import (
	"errors"
	"reflect"
	"testing"
)

var (
	skinInk     = Style{Foreground: Color{113, 194, 188, 255}, Background: Color{17, 23, 30, 255}}
	skinDim     = Style{Foreground: Color{41, 66, 70, 255}, Background: Color{17, 23, 30, 255}}
	skinDisplay = MountOptions{Enabled: true}
	skinControl = MountOptions{Enabled: true, Focusable: true, HitTestable: true}
)

func publishedCell(t *testing.T, tree *Tree, x, y int32) Cell {
	t.Helper()
	frame, err := tree.Frame()
	mustOK(t, err)
	cell, err := frame.Cell(Point{X: x, Y: y})
	return must(t, cell, err)
}

func expectRow(t *testing.T, tree *Tree, y int32, glyphs ...string) {
	t.Helper()
	for x, want := range glyphs {
		if got := publishedCell(t, tree, int32(x), y).Glyph; got != want {
			t.Fatalf("cell (%d,%d) = %q, want %q (row %q)", x, y, got, want, glyphs)
		}
	}
}

func skinColumn(t *testing.T, tree *Tree) Node {
	t.Helper()
	box, err := tree.MountBoxLayout(Node{}, skinDisplay, BoxLayout{Box: Box{Kind: BoxColumn},
		Fallback: BoxItem{GrowColumns: true}})
	return must(t, box, err)
}

func TestGlyphSkinValues(t *testing.T) {
	if GlyphOf(0x2588) != "█" || Glyph("#").Valid() != true || !Glyph("").Valid() {
		t.Fatal("glyph constructors")
	}
	for _, refused := range []Glyph{"ab", "漢", "\xff"} {
		if refused.Valid() {
			t.Fatalf("glyph %q accepted", refused)
		}
	}
	if GlyphOf(0x110000) != "" {
		t.Fatal("out-of-range scalar accepted")
	}
	if len(StockRamp(RampEighthsRight).Steps) != 9 || len(StockRamp(RampBrailleRight).Steps) != 3 ||
		len(StockRamp(RampASCII).Steps) != 2 || len(StockRamp(GlyphRampKind(99)).Steps) != 0 {
		t.Fatal("stock ramp sizes")
	}
	pattern := NewGlyphPattern("─·_‾-━", 150000)
	if len(pattern.Glyphs) != 6 || pattern.StepUs != 150000 || pattern.Glyphs[5] != "━" {
		t.Fatalf("pattern = %+v", pattern)
	}
	// Any number of glyphs, more than the eight a pattern once held.
	if nine := NewGlyphPattern("123456789", 0); len(nine.Glyphs) != 9 || nine.Glyphs[8] != "9" {
		t.Fatalf("nine glyphs = %+v", nine)
	}
	if len(NewGlyphPattern("a漢", 0).Glyphs) != 0 || len(NewGlyphPattern("", 0).Glyphs) != 0 {
		t.Fatal("invalid pattern accepted")
	}
	if StockBorder(BorderRounded).TopLeft != "╭" || StockBorder(BorderStyle(99)).Horizontal != "" {
		t.Fatal("border presets")
	}
	if _, err := NewGlyphRamp("·"); err != OutOfRange {
		t.Fatalf("one-step ramp = %v", err)
	}
	// Any number of steps, more than the nine a ramp once held.
	if ramp, err := NewGlyphRamp("a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q"); err != nil ||
		len(ramp.Steps) != 17 {
		t.Fatalf("seventeen-step ramp = %+v, %v", ramp, err)
	}
	if DefaultControlMarks().CheckboxOn != "[x] " {
		t.Fatalf("stock marks = %+v", DefaultControlMarks())
	}
}

func TestProgressSkins(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := Progress{Value: 21, Maximum: 64, Filled: skinInk, Remaining: skinDim}
	node, err := tree.MountProgress(Node{}, skinDisplay, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{8, 1}))
	// 21 of 64 over eight cells is two full cells and five eighths.
	expectRow(t, tree, 0, "█", "█", "▋", " ", " ", " ", " ", " ")
	if cell := publishedCell(t, tree, 2, 0); cell.Style.Foreground != skinInk.Foreground ||
		cell.Style.Background != skinDim.Background {
		t.Fatalf("boundary cell colors = %+v", cell.Style)
	}

	options.Ramp, options.Value = StockRamp(RampBrailleRight), 20
	mustOK(t, tree.SetProgress(node, options))
	mustOK(t, tree.Publish(Size{8, 1}))
	expectRow(t, tree, 0, "⣿", "⣿", "⡇", " ", " ", " ", " ", " ")
	if got, err := tree.Progress(node); err != nil || !reflect.DeepEqual(got, options) {
		t.Fatalf("progress round trip = %+v", got)
	}

	options.Ramp, options.ASCII = GlyphRamp{}, true
	mustOK(t, tree.SetProgress(node, options))
	mustOK(t, tree.Publish(Size{8, 1}))
	expectRow(t, tree, 0, "#", "#", "-", "-", "-", "-", "-", "-")

	options.ASCII, options.Reversed, options.Value = false, true, 32
	mustOK(t, tree.SetProgress(node, options))
	mustOK(t, tree.Publish(Size{8, 1}))
	expectRow(t, tree, 0, " ", " ", " ", " ", "█", "█", "█", "█")

	options.Vertical, options.Value = true, 20
	mustOK(t, tree.SetProgress(node, options))
	mustOK(t, tree.Publish(Size{1, 4}))
	for y, want := range []string{" ", " ", "▂", "█"} {
		if y > 0 && publishedCell(t, tree, 0, int32(y)).Glyph != want {
			t.Fatalf("vertical cell %d = %q", y, publishedCell(t, tree, 0, int32(y)).Glyph)
		}
	}

	ramp, err := NewGlyphRamp("·", "◆")
	mustOK(t, err)
	options = Progress{Value: 32, Maximum: 64, Filled: skinInk, Remaining: skinDim, Ramp: ramp}
	mustOK(t, tree.SetProgress(node, options))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "◆", "◆", "·", "·")

	// Seventeen steps resolve a sixteenth of a cell: 41 of 64 over two cells.
	fine := options
	fine.Ramp, err = NewGlyphRamp("a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q")
	mustOK(t, err)
	fine.Value = 41
	mustOK(t, tree.SetProgress(node, fine))
	mustOK(t, tree.Publish(Size{2, 1}))
	expectRow(t, tree, 0, "q", "e")
	if got, err := tree.Progress(node); err != nil || !reflect.DeepEqual(got.Ramp, fine.Ramp) {
		t.Fatalf("seventeen-step round trip = %+v", got.Ramp)
	}
	mustOK(t, tree.SetProgress(node, options))
	mustOK(t, tree.Publish(Size{4, 1}))

	options.Ramp = GlyphRamp{Steps: []Glyph{"·"}}
	if err := tree.SetProgress(node, options); err != InvalidArgument {
		t.Fatalf("one-step ramp = %v", err)
	}
	options.Ramp = GlyphRamp{Steps: []Glyph{"·", "漢"}}
	if err := tree.SetProgress(node, options); err != InvalidArgument {
		t.Fatalf("wide ramp step = %v", err)
	}
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "◆", "◆", "·", "·")
}

func TestScrollbarCursorWaitSkins(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	box := skinColumn(t, tree)
	options := Scrollbar{Content: 40, Viewport: 10, Offset: 30, Thumb: skinInk, Track: skinDim}
	bar, err := tree.MountScrollbar(box, skinControl, options)
	mustOK(t, err)
	cursor, err := tree.MountCursor(box, skinDisplay, CursorOptions{Style: skinInk, Visible: true, Glyph: "▁"})
	mustOK(t, err)
	_, err = tree.MountWait(box, skinDisplay, WaitOptions{Style: skinInk, PhaseUs: 10, Frames: NewGlyphPattern("◐◓◑◒◇", 0)})
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(Size{8, 3}))
	expectRow(t, tree, 0, "─", "─", "─", "─", "─", "─", "█", "█")
	expectRow(t, tree, 1, "▁")
	expectRow(t, tree, 2, "◐")
	mustOK(t, tree.Tick(40, MotionFull))
	mustOK(t, tree.Publish(Size{8, 3}))
	expectRow(t, tree, 2, "◇")
	mustOK(t, tree.SetFocus(bar))
	mustOK(t, tree.Publish(Size{8, 3}))
	expectRow(t, tree, 0, "━", "━", "━", "━", "━", "━", "█", "█")

	options.ThumbGlyph, options.TrackGlyph, options.FocusedThumbGlyph = "▓", "░", "◆"
	mustOK(t, tree.SetScrollbar(bar, options))
	mustOK(t, tree.Publish(Size{8, 3}))
	expectRow(t, tree, 0, "░", "░", "░", "░", "░", "░", "◆", "◆")
	if got, err := tree.Scrollbar(bar); err != nil || got != options {
		t.Fatalf("scrollbar round trip = %+v", got)
	}

	options = Scrollbar{Content: 40, Viewport: 10, Thumb: skinInk, Track: skinDim, ASCII: true}
	mustOK(t, tree.SetScrollbar(bar, options))
	mustOK(t, tree.Publish(Size{8, 3}))
	expectRow(t, tree, 0, "@", "@", ".", ".", ".", ".", ".", ".")

	// The sequence takes precedence over the frames, one cluster per phase.
	_, err = tree.MountWait(box, skinDisplay, WaitOptions{Style: skinInk, PhaseUs: 10, Sequence: "ab", Frames: NewGlyphPattern("xy", 0)})
	mustOK(t, err)
	mustOK(t, tree.Tick(50, MotionFull))
	mustOK(t, tree.Publish(Size{8, 4}))
	expectRow(t, tree, 3, "b")

	options.TrackGlyph = "漢"
	if err := tree.SetScrollbar(bar, options); err != InvalidArgument {
		t.Fatalf("wide track = %v", err)
	}
	if err := tree.SetCursor(cursor, CursorOptions{Style: skinInk, Visible: true, Glyph: "ab"}); err != InvalidArgument {
		t.Fatalf("two-cluster cursor = %v", err)
	}
}

func TestRulePatternAndBorderGlyphs(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	box := skinColumn(t, tree)
	options := RuleOptions{Style: skinInk, Pattern: NewGlyphPattern("─·_‾-━", 150)}
	frame := PanelOptions{Framed: true, Border: skinInk, Glyphs: StockBorder(BorderRounded)}
	rule, err := tree.MountRule(box, skinDisplay, options)
	mustOK(t, err)
	panel, err := tree.MountPanel(box, skinDisplay, frame)
	mustOK(t, err)
	_, err = tree.MountRule(panel, skinDisplay, RuleOptions{Style: skinInk})
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	if next, _ := tree.NextUpdate(); !next.Scheduled || next.At != 150 {
		t.Fatalf("pattern deadline = %+v", next)
	}
	mustOK(t, tree.Publish(Size{8, 4}))
	expectRow(t, tree, 0, "─", "·", "_", "‾", "-", "━", "─", "·")
	expectRow(t, tree, 1, "╭", "─", "─", "─", "─", "─", "─", "╮")
	expectRow(t, tree, 2, "│", "─")
	expectRow(t, tree, 3, "╰", "─", "─", "─", "─", "─", "─", "╯")
	mustOK(t, tree.Tick(310, MotionFull))
	mustOK(t, tree.Publish(Size{8, 4}))
	expectRow(t, tree, 0, "_", "‾", "-", "━", "─", "·", "_", "‾")
	mustOK(t, tree.Tick(450, MotionReduced))
	mustOK(t, tree.Publish(Size{8, 4}))
	expectRow(t, tree, 0, "─", "·", "_", "‾", "-", "━", "─", "·")

	options.Pattern = GlyphPattern{}
	mustOK(t, tree.SetRule(rule, options))
	frame.Glyphs = BorderGlyphs{TopLeft: "◆", Horizontal: "═"}
	mustOK(t, tree.SetPanel(panel, frame))
	mustOK(t, tree.Tick(460, MotionFull))
	mustOK(t, tree.Publish(Size{8, 4}))
	expectRow(t, tree, 0, "─", "─", "─", "─")
	expectRow(t, tree, 1, "◆", "═", "═", "═", "═", "═", "═", "┐")
	frame.Glyphs = StockBorder(BorderHeavy)
	frame.Glyphs.Vertical = "漢"
	if err := tree.SetPanel(panel, frame); err != InvalidArgument {
		t.Fatalf("wide stroke = %v", err)
	}
	options.Pattern = GlyphPattern{Glyphs: []Glyph{"-", "漢"}}
	if err := tree.SetRule(rule, options); err != InvalidArgument {
		t.Fatalf("wide pattern glyph = %v", err)
	}
	// Ten glyphs, more than the eight a pattern once held, repeat along the rule.
	options.Pattern = NewGlyphPattern("0123456789", 0)
	mustOK(t, tree.SetRule(rule, options))
	mustOK(t, tree.Publish(Size{12, 4}))
	expectRow(t, tree, 0, "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "1")
}

func TestControlMarks(t *testing.T) {
	style := DefaultControlStyle()
	if style.CustomMarks || style.Marks.ButtonOpen == "" {
		t.Fatalf("stock style = %+v", style)
	}
	style.CustomMarks = true
	style.Marks = ControlMarks{ButtonOpen: "▐", ButtonClose: "▌", ItemOff: "○ ", ItemOn: "● ",
		CheckboxOff: "□ ", CheckboxOn: "■■ ", RadioOff: "◇ ", RadioOn: "◆ ", ChoiceDisabled: "× ",
		SelectClosed: "▾ ", SelectOpen: "▴ "}
	entries := []ChoiceEntry{{Label: "One"}, {Label: "Two", Disabled: true}, {Label: "Six"}}
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	box := skinColumn(t, tree)
	button, err := tree.MountButton(box, skinControl, "Go", &style)
	mustOK(t, err)
	item, err := tree.MountItem(box, skinControl, "It", true, &style)
	mustOK(t, err)
	checkbox, err := tree.MountCheckbox(box, skinControl, "Ck", false, &style)
	mustOK(t, err)
	_, err = tree.MountChoice(box, skinControl, ChoiceOptions{Kind: ChoiceRadio, Entries: entries, Style: &style})
	mustOK(t, err)
	_, err = tree.MountChoice(box, skinControl, ChoiceOptions{Kind: ChoiceSelect, Entries: entries, Selected: 2, Style: &style})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{8, 7}))
	expectRow(t, tree, 0, "▐", "G", "o", "", "", "", "", "▌")
	expectRow(t, tree, 1, "●", " ", "I", "t")
	// The unchecked box reserves the three columns of the checked mark.
	expectRow(t, tree, 2, "□", " ", "", "C", "k")
	expectRow(t, tree, 3, "◆", " ", "O", "n", "e")
	expectRow(t, tree, 4, "×", " ", "T", "w", "o")
	expectRow(t, tree, 5, "◇", " ", "S", "i", "x")
	expectRow(t, tree, 6, "▾", " ", "S", "i", "x")
	mustOK(t, tree.SetItem(item, false))
	mustOK(t, tree.SetCheckbox(checkbox, true))
	mustOK(t, tree.Publish(Size{8, 7}))
	expectRow(t, tree, 1, "○", " ", "I", "t")
	expectRow(t, tree, 2, "■", "■", " ", "C", "k")

	// Configure keeps the node and its state while replacing the label and marks.
	style.Marks = ControlMarks{}
	mustOK(t, tree.ConfigureButton(button, "Run", &style))
	mustOK(t, tree.ConfigureCheckbox(checkbox, "Ok", &style))
	mustOK(t, tree.ConfigureItem(item, "Is", nil))
	mustOK(t, tree.Publish(Size{8, 7}))
	expectRow(t, tree, 0, "R", "u", "n", "")
	expectRow(t, tree, 2, "O", "k", "")
	if checked, err := tree.Checkbox(checkbox); err != nil || !checked {
		t.Fatal("configure lost the checkbox state")
	}
	if cell := publishedCell(t, tree, 0, 1); cell.Glyph == "I" {
		t.Fatal("a nil style did not restore the stock item mark")
	}
}

type hookRecord struct {
	glyphs, before, after int
	drop, fail            bool
}

func TestPaintHookOnStockRule(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	rule, err := tree.MountRule(Node{}, skinDisplay, RuleOptions{Style: skinInk})
	mustOK(t, err)
	var state hookRecord
	hook := PaintHook{Glyph: func(cell *PaintCell) (bool, error) {
		state.glyphs++
		if state.fail {
			return true, OutOfRange
		}
		cell.Style.Foreground.Red = uint8(int64(cell.Lead.X)*10 + int64(cell.Now))
		if uint32(cell.Lead.X)+1 == cell.Assigned.Columns {
			cell.Glyph = "»"
		}
		return !(state.drop && cell.Lead.X == 1), nil
	}}
	mustOK(t, tree.SetPaintHook(rule, &hook))
	mustOK(t, tree.Tick(3, MotionFull))
	if next, _ := tree.NextUpdate(); next.Scheduled {
		t.Fatalf("hook without cadence scheduled %+v", next)
	}
	mustOK(t, tree.Publish(Size{4, 1}))
	if state.glyphs != 4 {
		t.Fatalf("hook saw %d glyphs", state.glyphs)
	}
	expectRow(t, tree, 0, "─", "─", "─", "»")
	if red := publishedCell(t, tree, 2, 0).Style.Foreground.Red; red != 23 {
		t.Fatalf("restyled red = %d", red)
	}

	// Drop one glyph, paint beneath and above, and repaint on a cadence.
	state = hookRecord{drop: true}
	hook.Before = func(paint *Paint, assigned Size) error {
		state.before++
		return paint.Fill(Rect{Size: assigned}, Color{9, 9, 9, 255})
	}
	hook.After = func(paint *Paint, assigned Size) error {
		state.after++
		now, err := paint.Time()
		if err != nil || now != 3 && now != 103 {
			t.Errorf("paint time = %d, %v", now, err)
		}
		return paint.Glyph(Point{}, "*", 1, skinInk)
	}
	hook.RepaintUs = 100
	mustOK(t, tree.SetPaintHook(rule, &hook))
	if next, _ := tree.NextUpdate(); !next.Scheduled || next.At != 3 {
		t.Fatalf("cadence deadline = %+v", next)
	}
	mustOK(t, tree.Tick(3, MotionFull))
	if next, _ := tree.NextUpdate(); !next.Scheduled || next.At != 103 {
		t.Fatalf("next cadence = %+v", next)
	}
	mustOK(t, tree.Publish(Size{4, 1}))
	if state.before != 1 || state.after != 1 || state.glyphs != 4 {
		t.Fatalf("hook calls = %+v", state)
	}
	expectRow(t, tree, 0, "*", "", "─", "»")
	if publishedCell(t, tree, 1, 0).Style.Background.Red != 9 {
		t.Fatal("before did not paint beneath")
	}
	mustOK(t, tree.Tick(103, MotionFull))
	mustOK(t, tree.Publish(Size{4, 1}))
	if red := publishedCell(t, tree, 2, 0).Style.Foreground.Red; red != 123 {
		t.Fatalf("repainted red = %d", red)
	}
	mustOK(t, tree.Tick(203, MotionReduced))
	if next, _ := tree.NextUpdate(); next.Scheduled {
		t.Fatal("reduced motion kept the cadence")
	}

	// Replace the component's own paint, then fail a frame and keep the last one.
	state = hookRecord{}
	hook.Replace, hook.RepaintUs = true, 0
	hook.After = func(paint *Paint, assigned Size) error {
		state.after++
		return paint.Glyph(Point{}, "*", 1, skinInk)
	}
	mustOK(t, tree.SetPaintHook(rule, &hook))
	mustOK(t, tree.Publish(Size{4, 1}))
	if state.glyphs != 0 || state.before != 1 || state.after != 1 {
		t.Fatalf("replace calls = %+v", state)
	}
	expectRow(t, tree, 0, "*", "", "", "")
	hook.Replace = false
	state.fail = true
	mustOK(t, tree.SetPaintHook(rule, &hook))
	err = tree.Publish(Size{4, 1})
	var failure *CallError
	if !errors.As(err, &failure) || !errors.Is(err, OutOfRange) || failure.Callbacks[0].Phase != "paint hook" {
		t.Fatalf("failing hook = %v", err)
	}
	expectRow(t, tree, 0, "*", "", "", "")

	mustOK(t, tree.SetPaintHook(rule, nil))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "─", "─", "─", "─")
	if len(tree.state.leases) != 0 {
		t.Fatalf("cleared hook kept %d leases", len(tree.state.leases))
	}
	mustOK(t, tree.SetPaintHook(rule, &hook))
	mustOK(t, tree.Remove(rule))
	if len(tree.state.leases) != 0 {
		t.Fatal("removed node kept its hook")
	}
}

func TestPaintHookTextFillAndBlend(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	panel, err := tree.MountPanel(Node{}, skinDisplay, PanelOptions{Fill: Color{5, 5, 5, 255}, Padding: Insets{Top: 1}})
	mustOK(t, err)
	label, err := tree.MountLabel(panel, skinDisplay, "ab c!", skinInk)
	mustOK(t, err)
	var seen []string
	fills := 0
	hook := PaintHook{
		Glyph: func(cell *PaintCell) (bool, error) {
			seen = append(seen, cell.Glyph)
			if len(cell.Glyph) == 1 && cell.Glyph[0] >= 'a' && cell.Glyph[0] <= 'z' {
				cell.Glyph = string(cell.Glyph[0] - 32)
			}
			if cell.Glyph == "!" {
				cell.Lead.X = 2
			}
			cell.Style.Foreground = Color{uint8(cell.Lead.X * 20), 0, 0, 255}
			return true, nil
		},
		Fill: func(fill *PaintFill) (bool, error) {
			fills++
			fill.Color = Color{0, 0, 77, 255}
			fill.Bounds.Size.Columns = fill.Assigned.Columns - 1
			return true, nil
		},
	}
	mustOK(t, tree.SetPaintHook(label, &hook))
	mustOK(t, tree.Publish(Size{6, 2}))
	if len(seen) < 4 || seen[0] != "a" || seen[1] != "b" {
		t.Fatalf("hook saw %q", seen)
	}
	expectRow(t, tree, 1, "A", "B", "!", "C", "", "")
	if publishedCell(t, tree, 1, 1).Style.Foreground.Red != 20 || publishedCell(t, tree, 3, 1).Style.Foreground.Red != 60 {
		t.Fatal("hook colors by column")
	}

	seen = nil
	mustOK(t, tree.SetPaintHook(label, nil))
	mustOK(t, tree.SetPaintHook(panel, &hook))
	mustOK(t, tree.Publish(Size{6, 2}))
	if fills != 1 || len(seen) != 0 {
		t.Fatalf("panel hook saw %d fills and %q", fills, seen)
	}
	if publishedCell(t, tree, 0, 0).Style.Background.Blue != 77 || publishedCell(t, tree, 5, 0).Style.Background.Blue == 77 {
		t.Fatal("fill hook did not narrow and recolor the panel fill")
	}
	expectRow(t, tree, 1, "a", "b", " ", "c", "!", "")

	// A blend decides every cell the label writes: keep the background beneath.
	mustOK(t, tree.SetPaintHook(panel, nil))
	blends := 0
	mustOK(t, tree.SetPaintHook(label, &PaintHook{Blend: func(cell *PaintBlend) error {
		blends++
		cell.Style.Background = cell.Beneath.Background
		if cell.Glyph == "c" {
			cell.Glyph = "ç"
		}
		return nil
	}}))
	mustOK(t, tree.Publish(Size{6, 2}))
	if blends == 0 {
		t.Fatal("blend was not offered any cell")
	}
	expectRow(t, tree, 1, "a", "b", " ", "ç", "!")
	if publishedCell(t, tree, 0, 1).Style.Background != (Color{5, 5, 5, 255}) {
		t.Fatalf("blend background = %+v", publishedCell(t, tree, 0, 1).Style.Background)
	}
}

func TestPostProcessReducesPublishedFrame(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	panel, err := tree.MountPanel(Node{}, skinDisplay, PanelOptions{Fill: Color{20, 10, 30, 255}})
	mustOK(t, err)
	_, err = tree.MountLabel(panel, skinDisplay, "hi", Style{Foreground: Color{230, 40, 20, 255}})
	mustOK(t, err)
	palette := Palette{{0, 0, 0, 255}, {255, 255, 255, 255}, {255, 0, 0, 255}}
	failAt := 0
	mustOK(t, tree.SetPostProcess(func(frame *OffscreenFrame, _ uint64, _ Motion) error {
		calls := 0
		return frame.MapColors(func(color FrameColor) (Color, error) {
			calls++
			if failAt != 0 && calls == failAt {
				return Color{}, OutOfRange
			}
			index, err := palette.NearestEncoded(color.Color)
			out := palette[index]
			out.Alpha = color.Color.Alpha
			return out, err
		})
	}))
	mustOK(t, tree.Publish(Size{4, 1}))
	expectRow(t, tree, 0, "h")
	if cell := publishedCell(t, tree, 0, 0); cell.Style.Foreground != (Color{255, 0, 0, 255}) {
		t.Fatalf("reduced ink = %+v", cell.Style.Foreground)
	}
	if cell := publishedCell(t, tree, 3, 0); cell.Style.Background.Red != 0 || cell.Style.Background.Blue != 0 {
		t.Fatalf("reduced fill = %+v", cell.Style.Background)
	}
	failAt = 3
	mustOK(t, tree.Invalidate(panel, InvalidatePaint))
	if err := tree.Publish(Size{4, 1}); !errors.Is(err, OutOfRange) {
		t.Fatalf("failing post-process = %v", err)
	}
	if cell := publishedCell(t, tree, 0, 0); cell.Style.Foreground != (Color{255, 0, 0, 255}) {
		t.Fatal("a failed publication replaced the last frame")
	}
	mustOK(t, tree.SetPostProcess(nil))
	mustOK(t, tree.Publish(Size{4, 1}))
	if red := publishedCell(t, tree, 0, 0).Style.Foreground.Red; red != 230 {
		t.Fatalf("cleared post-process red = %d", red)
	}
}

func TestPanelBackgroundShade(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	calls := 0
	shade := func(sample ShadeSample, out *ShadeCell) (bool, error) {
		calls++
		if sample.Position.X == 0 {
			return false, nil
		}
		*out = ShadeTint(sample.Below, Color{0, 0, 255, 255}, 0.5, false, sample.Rules)
		if sample.Position.X == 2 {
			*out = ShadeGlyph(*out, "░", Color{255, 255, 255, 255}, 1, sample.Rules)
		}
		return true, nil
	}
	panel, err := tree.MountPanel(Node{}, skinDisplay, PanelOptions{Fill: Color{0, 0, 0, 255}, Background: shade})
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{4, 1}))
	if calls != 4 {
		t.Fatalf("shade saw %d cells", calls)
	}
	if bg := publishedCell(t, tree, 0, 0).Style.Background; bg != (Color{0, 0, 0, 255}) {
		t.Fatalf("unkept cell = %+v", bg)
	}
	if bg := publishedCell(t, tree, 1, 0).Style.Background; bg.Blue < 120 || bg.Blue > 136 || bg.Red != 0 {
		t.Fatalf("tinted cell = %+v", bg)
	}
	if cell := publishedCell(t, tree, 2, 0); cell.Glyph != "░" || cell.Style.Foreground != (Color{255, 255, 255, 255}) {
		t.Fatalf("glyph cell = %+v", cell)
	}
	if len(tree.state.leases) != 1 {
		t.Fatalf("panel leases = %d", len(tree.state.leases))
	}
	mustOK(t, tree.SetPanel(panel, PanelOptions{Fill: Color{0, 0, 0, 255}}))
	if len(tree.state.leases) != 0 {
		t.Fatal("a panel set without background kept the shade")
	}
	mustOK(t, tree.Publish(Size{4, 1}))
	if bg := publishedCell(t, tree, 1, 0).Style.Background; bg != (Color{0, 0, 0, 255}) {
		t.Fatalf("plain panel = %+v", bg)
	}
}
