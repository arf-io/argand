package argand

import (
	"math"
	"slices"
	"testing"
)

func TestSplitSharesDragKeysAndBack(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	split, err := tree.MountSplit(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true},
		SplitOptions{Shares: []float64{1, 2}, Least: []uint32{3}})
	mustOK(t, err)
	for _, text := range []string{"left", "right"} {
		_, err := tree.MountLabel(split, MountOptions{Enabled: true}, text, Style{Foreground: Color{255, 255, 255, 255}})
		mustOK(t, err)
	}
	size := Size{Columns: 21, Rows: 2}
	sizes := func() []uint32 {
		t.Helper()
		mustOK(t, tree.Publish(size))
		got, err := tree.SplitSizes(split)
		return must(t, got, err)
	}
	moves := func() []SplitMove {
		t.Helper()
		var seen []SplitMove
		for {
			intent, ok, err := tree.PeekIntent()
			mustOK(t, err)
			if !ok {
				return seen
			}
			if intent.Kind == SplitIntentKind {
				move, err := DecodeSplitIntent(intent)
				seen = append(seen, must(t, move, err))
			}
			mustOK(t, tree.PopIntent())
		}
	}
	if got := sizes(); !slices.Equal(got, []uint32{7, 13}) {
		t.Fatalf("shares of 1 and 2 gave %v", got)
	}
	frame, err := tree.Frame()
	mustOK(t, err)
	if cell, err := frame.Cell(Point{X: 7}); must(t, cell, err).Glyph != "\u2502" {
		t.Fatalf("the edge is %q", cell.Glyph)
	}
	pointer := PointerInput{ID: 1, Position: Point{X: 7}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
	_, err = tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	if state, err := tree.Split(split); err != nil || state != (SplitState{Parts: 2, Held: 0}) {
		t.Fatalf("a press on the edge held %v (%v)", state, err)
	}
	pointer.Position.X, pointer.Button = 12, 0
	_, err = tree.Dispatch(0, Input{Kind: PointerMoveEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	pointer.Position.X, pointer.Button, pointer.Pressed = 1, PrimaryButton, 0
	_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
	mustOK(t, err)
	if seen := moves(); !slices.Equal(seen, []SplitMove{{At: 12}, {At: 3, Done: true}}) {
		t.Fatalf("a drag told %v", seen)
	}
	if got := sizes(); !slices.Equal(got, []uint32{3, 17}) {
		t.Fatalf("after the drag the parts are %v", got)
	}
	if state, err := tree.Split(split); err != nil || state.Held != SplitNone {
		t.Fatalf("after the release %v (%v)", state, err)
	}

	mustOK(t, tree.SetFocus(split))
	mustOK(t, tree.Publish(size))
	_, err = tree.Dispatch(0, Input{Kind: KeyEvent, Key: KeyInput{Code: KeyEnter}}, DispatchPolicy{})
	mustOK(t, err)
	if seen := moves(); !slices.Equal(seen, []SplitMove{{At: 7, Done: true}}) {
		t.Fatalf("Enter told %v", seen)
	}
	mustOK(t, tree.SetSplit(split, []float64{1, 1}))
	if got := sizes(); !slices.Equal(got, []uint32{10, 10}) || len(moves()) != 0 {
		t.Fatalf("the program's shares gave %v", got)
	}
	mustOK(t, tree.ConfigureSplit(split, SplitOptions{Stacked: true, ASCII: true}))
	size = Size{Columns: 4, Rows: 5}
	if got := sizes(); !slices.Equal(got, []uint32{2, 2}) {
		t.Fatalf("stacked in 5 rows the parts are %v", got)
	}
}

func TestSplitRefusals(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	interactive := MountOptions{Enabled: true, Focusable: true, HitTestable: true}
	if _, err := tree.MountSplit(Node{}, interactive, SplitOptions{Shares: []float64{1, 0}}); err == nil {
		t.Fatal("a share of zero was taken")
	}
	split, err := tree.MountSplit(Node{}, interactive, SplitOptions{})
	mustOK(t, err)
	if tree.SetSplit(split, []float64{math.NaN()}) == nil || tree.ConfigureSplit(split, SplitOptions{Shares: []float64{-1}}) == nil {
		t.Fatal("a share that is not above zero was taken")
	}
	mustOK(t, tree.SetSplit(split, nil))
	if sizes, err := tree.SplitSizes(split); err != nil || len(sizes) != 0 {
		t.Fatalf("a split without parts has %v (%v)", sizes, err)
	}
	if _, err := DecodeSplitIntent(Intent{Kind: SplitIntentKind, Payload: "\x01"}); err == nil {
		t.Fatal("a short payload was read")
	}
}
