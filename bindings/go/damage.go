package argand

/*
#include <argand/damage.h>
*/
import "C"

import "unsafe"

// DamageReason says why a publish changed every cell, or DamagePartial when
// only its rectangles changed.
type DamageReason uint32

const (
	DamagePartial     DamageReason = C.ARGAND_DAMAGE_PARTIAL
	DamageFirst       DamageReason = C.ARGAND_DAMAGE_FIRST
	DamageResize      DamageReason = C.ARGAND_DAMAGE_RESIZE
	DamageLayout      DamageReason = C.ARGAND_DAMAGE_LAYOUT
	DamageUnnamed     DamageReason = C.ARGAND_DAMAGE_UNNAMED
	DamageExplicit    DamageReason = C.ARGAND_DAMAGE_EXPLICIT
	DamagePostProcess DamageReason = C.ARGAND_DAMAGE_POST_PROCESS
	DamageMotion      DamageReason = C.ARGAND_DAMAGE_MOTION
	DamageGlyphs      DamageReason = C.ARGAND_DAMAGE_GLYPHS
	DamageColors      DamageReason = C.ARGAND_DAMAGE_COLORS
	DamageHook        DamageReason = C.ARGAND_DAMAGE_HOOK
	DamageOverlap     DamageReason = C.ARGAND_DAMAGE_OVERLAP
	DamageBeneath     DamageReason = C.ARGAND_DAMAGE_BENEATH
	DamageMany        DamageReason = C.ARGAND_DAMAGE_MANY
	DamageReplan      DamageReason = C.ARGAND_DAMAGE_REPLAN
	DamageGap         DamageReason = C.ARGAND_DAMAGE_GAP
)

// String is the reason's name: "partial", "first", ... "gap", or "" for none.
func (reason DamageReason) String() string {
	name := C.argand_damage_reason_name(C.ArgandDamageReason(reason))
	if name == nil {
		return ""
	}
	return C.GoString(name)
}

// Damage is what the tree's last successful publish changed. With
// DamagePartial every cell outside Rects is the generation before's; with any
// other reason every cell may differ.
type Damage struct {
	Generation uint64
	Reason     DamageReason
	Rects      []Rect
}

// Damage reads what the last successful publish changed. Generation is zero,
// with DamageFirst, before the first publish.
func (tree *Tree) Damage() (Damage, error) {
	state, err := tree.acquire()
	if err != nil {
		return Damage{}, err
	}
	defer state.release()
	var view C.ArgandDamageView
	if err := state.finish(C.argand_tree_damage(state.native, &view)); err != nil {
		return Damage{}, err
	}
	out := Damage{Generation: uint64(view.generation), Reason: DamageReason(view.reason)}
	if view.count > 0 && view.rects != nil {
		rects := unsafe.Slice(view.rects, int(view.count))
		out.Rects = make([]Rect, len(rects))
		for i, rect := range rects {
			out.Rects[i] = rectFromNative(rect)
		}
	}
	return out, nil
}
