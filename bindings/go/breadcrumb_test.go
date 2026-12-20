package argand

import "testing"

func TestBreadcrumbChooseFoldAndConfigure(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	path := []string{"Home", "Projects", "Argand", "docs", "guide"}
	node, err := tree.MountBreadcrumb(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, BreadcrumbOptions{Parts: path})
	mustOK(t, err)
	_, err = tree.MountLabel(node, MountOptions{Enabled: true}, "inside", Style{Foreground: Color{235, 240, 250, 255}})
	mustOK(t, err)
	size := Size{Columns: 50, Rows: 8}
	glyph := func(x, y int32) string {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		mustOK(t, err)
		cell, err := frame.Cell(Point{X: x, Y: y})
		return must(t, cell, err).Glyph
	}
	press := func(x, y int32) {
		t.Helper()
		pointer := PointerInput{ID: 1, Position: Point{X: x, Y: y}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
		_, err := tree.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		pointer.Pressed = 0
		_, err = tree.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		mustOK(t, tree.Publish(size))
	}
	chosen := func() (uint, bool) {
		t.Helper()
		var part uint
		found := false
		for {
			intent, ok, err := tree.PeekIntent()
			mustOK(t, err)
			if !ok {
				return part, found
			}
			if intent.Kind == BreadcrumbIntentKind {
				part, err = DecodeBreadcrumbIntent(intent)
				mustOK(t, err)
				found = true
			}
			mustOK(t, tree.PopIntent())
		}
	}
	if glyph(8, 0) != "P" || glyph(0, 1) != "i" {
		t.Fatal("the path or the content is not where it belongs")
	}
	press(20, 0)
	if part, ok := chosen(); !ok || part != 2 {
		t.Fatalf("a press on Argand chose %d (%v)", part, ok)
	}
	size = Size{Columns: 30, Rows: 8}
	if glyph(8, 0) != "\u2026" {
		t.Fatal("no ellipsis at 30 columns")
	}
	press(8, 0)
	state, err := tree.Breadcrumb(node)
	mustOK(t, err)
	if state != (BreadcrumbState{Current: 2, HiddenFrom: 1, HiddenTo: 3, Highlighted: 2, Open: true}) {
		t.Fatalf("after the ellipsis: %+v", state)
	}
	press(9, 2)
	if part, ok := chosen(); !ok || part != 1 {
		t.Fatalf("a press on the list's first row chose %d (%v)", part, ok)
	}
	mustOK(t, tree.ConfigureBreadcrumb(node, BreadcrumbOptions{Parts: path[:2], ASCII: true}))
	if glyph(6, 0) != ">" {
		t.Fatal("no ASCII guillemet")
	}
	if tree.ConfigureBreadcrumb(Node{}, BreadcrumbOptions{}) == nil {
		t.Fatal("a breadcrumb that is not there was configured")
	}
}
