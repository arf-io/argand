package argand

import "testing"

func TestTreeDamage(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	if damage, err := tree.Damage(); err != nil || damage.Generation != 0 || damage.Reason != DamageFirst || damage.Rects != nil {
		t.Fatalf("before a publish: %+v %v", damage, err)
	}
	_, err = tree.MountDigits(Node{}, skinDisplay, DigitsOptions{Text: "8", Face: DigitsSegments, Foreground: Color{200, 210, 220, 255}})
	mustOK(t, err)
	publishedText(t, tree, Size{16, 8})
	if damage, err := tree.Damage(); err != nil || damage.Generation != 1 || damage.Reason != DamageFirst {
		t.Fatalf("first publish: %+v %v", damage, err)
	}
	mustOK(t, tree.SetGlyphStyle(GlyphsBraille))
	publishedText(t, tree, Size{16, 8})
	if damage, err := tree.Damage(); err != nil || damage.Generation != 2 || damage.Reason != DamageGlyphs || damage.Rects != nil {
		t.Fatalf("after a glyph style: %+v %v", damage, err)
	}
	publishedText(t, tree, Size{16, 8})
	if damage, err := tree.Damage(); err != nil || damage.Generation != 3 || damage.Reason != DamageExplicit {
		t.Fatalf("nothing invalidated: %+v %v", damage, err)
	}
	if DamagePartial.String() != "partial" || DamagePostProcess.String() != "post-process" || DamageGap.String() != "gap" ||
		(DamageGap+1).String() != "" {
		t.Fatalf("names: %q %q %q", DamagePartial, DamagePostProcess, DamageGap)
	}
}
