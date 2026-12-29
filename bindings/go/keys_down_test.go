package argand

import (
	"fmt"
	"testing"
)

// After tests/consumer/keys_down.c.

type listener struct {
	ComponentBase
	heard   []string
	updated KeysDown
}

func (*listener) Measure(*Measure, Constraints) (Size, error) { return Size{Columns: 1, Rows: 1}, nil }

func (l *listener) Update(info UpdateInfo) (UpdateReply, error) {
	l.updated = info.Keys
	return UpdateReply{}, nil
}

func (l *listener) Event(event *Event) error {
	if event.Kind() != KeyEvent {
		return nil
	}
	if phase, err := event.Phase(); err != nil || phase != TargetPhase {
		return err
	}
	key, err := event.Key()
	if err != nil {
		return err
	}
	down, err := event.KeysDown()
	l.heard = append(l.heard, fmt.Sprintf("%c at %c %d, %d down", key.Code, key.Place, key.State, len(down)))
	return err
}

func TestKeysDown(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	hears := &listener{}
	node, err := tree.Mount(Node{}, MountOptions{Enabled: true, Focusable: true}, hears)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{Columns: 4, Rows: 1}))
	mustOK(t, tree.SetFocus(node))
	press := func(at uint64, code, place uint32, state KeyState) {
		t.Helper()
		_, err := tree.Dispatch(at, Input{Kind: KeyEvent, Key: KeyInput{Code: code, Place: place, State: state}}, DispatchPolicy{})
		mustOK(t, err)
	}
	keys := func() KeysDown {
		t.Helper()
		down, err := tree.KeysDown()
		return must(t, down, err)
	}
	press(1, 'x', 0, KeyPress)
	if down := keys(); len(down) != 0 {
		t.Fatalf("a tree that was told nothing knows %v", down)
	}
	mustOK(t, tree.SetKeyReleases(true))
	if come, err := tree.KeyReleases(); !must(t, come, err) {
		t.Fatal("releases are not on")
	}
	hears.heard = nil
	press(2, 'z', 'w', KeyPress) // A French keyboard: Z is where W is.
	press(3, 'd', 'd', KeyPress)
	down := keys()
	if len(down) != 2 || down[0] != (HeldKey{Code: 'z', Place: 'w', Since: 2}) || !down.Has('z') || !down.HasPlace('w') || down.HasPlace('z') || down.Has('w') {
		t.Fatalf("down = %v", down)
	}
	mustOK(t, tree.Tick(4, MotionFull))
	if len(hears.updated) != 2 {
		t.Fatalf("an update was given %v", hears.updated)
	}
	press(5, 'Z', 'w', KeyRelease) // It types something else by now.
	mustOK(t, tree.LetGoKeys(6))
	if fmt.Sprint(hears.heard) != "[z at w 0, 1 down d at d 0, 2 down z at w 2, 1 down d at d 2, 0 down]" || len(keys()) != 0 {
		t.Fatalf("heard %q, down %v", hears.heard, keys())
	}
	mustOK(t, tree.SetKeyReleases(false))
	hold := KeyHold{Repeats: true, First: 500_000}
	mustOK(t, tree.SetKeyHold(hold))
	if got, err := tree.KeyHold(); must(t, got, err) != hold {
		t.Fatalf("hold = %+v", got)
	}
	press(1_000_000, 'a', 0, KeyPress)
	mustOK(t, tree.Tick(1_499_999, MotionFull))
	if !keys().HasPlace('a') {
		t.Fatal("let go too early")
	}
	mustOK(t, tree.Tick(1_500_000, MotionFull))
	if len(keys()) != 0 {
		t.Fatal("still down after its repeats stopped")
	}
}
