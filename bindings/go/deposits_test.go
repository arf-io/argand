package argand

import (
	"errors"
	"testing"
)

func TestDepositsMergeRestoreAndExpire(t *testing.T) {
	var store *Deposits
	stop := errors.New("stop expiry")
	var expirations []uint
	var allowExpiry bool
	options := DepositsOptions{Capacity: 1, TileCapacity: 2, Expired: func(slot uint, deposit *Deposit, tile *DepositTile) error {
		if _, _, err := store.Count(0); err != WrongPhase {
			t.Errorf("reentrant count = %v", err)
		}
		expirations = append(expirations, slot)
		if allowExpiry {
			return nil
		}
		return stop
	}}
	var err error
	store, err = NewDeposits(options)
	mustOK(t, err)
	defer store.Close()
	rules := DepositRules{MaxIndividual: 1, MaxTiles: 2, Overflow: DepositMergeToTile,
		RetentionUs: 10, FadeUs: 5, TileColor: DepositTileMassMean}
	mustOK(t, store.SetRules(0, rules))
	deposit := Deposit{ID: 7, Key: [4]int64{-20}, Normal: Vec3{Y: 1}, Mass: 1, Color: Color{255, 0, 0, 255},
		Particle: ParticleState{Serial: 9, Position: [3]float64{1, 2, 3}}}

	for step, expected := range []struct {
		outcome DepositOutcome
		now     uint64
		color   Color
		mass    float64
	}{
		{DepositStored, 60, deposit.Color, 1},
		{DepositTiled, 61, deposit.Color, 1},
		{DepositMerged, 62, Color{0, 0, 255, 255}, 3},
	} {
		deposit.Color, deposit.Mass = expected.color, expected.mass
		outcome, slot, err := store.Add(deposit, nil, expected.now)
		mustOK(t, err)
		if outcome != expected.outcome || slot != 0 {
			t.Fatalf("add %d = (%v, %d)", step, outcome, slot)
		}
	}
	tile, used, err := store.Tile(0)
	mustOK(t, err)
	if !used || tile.First.ID != 7 || tile.First.Particle != deposit.Particle || tile.Key != deposit.Key ||
		tile.Count != 2 || tile.Mass != 4 || tile.At != 62 || tile.Shape.Color != (Color{64, 0, 191, 255}) {
		t.Fatalf("tile = %+v, used = %v", tile, used)
	}
	fade, err := rules.Fade(62, 70)
	mustOK(t, err)
	if fade != 0.4 {
		t.Fatalf("fade = %v", fade)
	}
	mustOK(t, store.Take(0, 2))
	mustOK(t, store.PutTile(0, &tile))
	copyOfStore, err := NewDeposits(DepositsOptions{Capacity: 1, TileCapacity: 2})
	mustOK(t, err)
	defer copyOfStore.Close()
	mustOK(t, store.CopyTo(copyOfStore))
	copied, used, err := copyOfStore.Tile(0)
	mustOK(t, err)
	if !used || copied != tile {
		t.Fatalf("copied tile = %+v, used = %v", copied, used)
	}

	err = store.Advance(72)
	var failure *CallError
	if !errors.As(err, &failure) || len(failure.Callbacks) != 1 || failure.Callbacks[0].Cause != stop {
		t.Fatalf("expiry failure = %v", err)
	}
	held, tiles, err := store.Count(0)
	mustOK(t, err)
	if held != 1 || tiles != 1 {
		t.Fatalf("blocked expiry count = (%d, %d)", held, tiles)
	}
	allowExpiry = true
	mustOK(t, store.Advance(72))
	held, tiles, err = store.Count(0)
	mustOK(t, err)
	if held != 0 || tiles != 0 || len(expirations) != 3 {
		t.Fatalf("expiry count = (%d, %d), callbacks = %v", held, tiles, expirations)
	}
	alias := *store
	mustOK(t, alias.Close())
	if _, _, err := store.Count(0); err != StaleReference {
		t.Fatalf("closed store = %v", err)
	}
}
