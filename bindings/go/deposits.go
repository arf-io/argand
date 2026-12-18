package argand

/*
#include <argand/deposit.h>

extern ArgandResult argandGoDepositExpired(uintptr_t handle, size_t slot, ArgandDeposit *deposit, ArgandDepositTile *tile);

static ArgandResult go_deposit_expired(void *user, size_t slot, const ArgandDeposit *deposit, const ArgandDepositTile *tile)
{
    return argandGoDepositExpired((uintptr_t)user, slot, (ArgandDeposit *)deposit, (ArgandDepositTile *)tile);
}

static ArgandResult go_deposits_create(uint32_t capacity, uint32_t tile_capacity, uint32_t max_capacity, uintptr_t handle,
                                       ArgandDeposits **out)
{
    const ArgandDepositsOptions options = {capacity, tile_capacity, handle ? go_deposit_expired : NULL, (void *)handle, max_capacity};
    return argand_deposits_create(NULL, &options, out);
}
*/
import "C"

import (
	"runtime/cgo"
	"sync"
)

const (
	DepositSurfaces = C.ARGAND_DEPOSIT_SURFACES
	DepositMax      = C.ARGAND_DEPOSIT_MAX
)

type DepositOverflow uint32

const (
	DepositRejectNew   DepositOverflow = C.ARGAND_DEPOSIT_REJECT_NEW
	DepositMergeToTile DepositOverflow = C.ARGAND_DEPOSIT_MERGE_TO_TILE
)

type DepositTileColor uint32

const (
	DepositTileFirst    DepositTileColor = C.ARGAND_DEPOSIT_TILE_FIRST
	DepositTileMassMean DepositTileColor = C.ARGAND_DEPOSIT_TILE_MASS_MEAN
)

type DepositOutcome uint32

const (
	DepositStored   DepositOutcome = C.ARGAND_DEPOSIT_STORED
	DepositMerged   DepositOutcome = C.ARGAND_DEPOSIT_MERGED
	DepositTiled    DepositOutcome = C.ARGAND_DEPOSIT_TILED
	DepositRejected DepositOutcome = C.ARGAND_DEPOSIT_REJECTED
)

// DepositRules govern retention, fading, and overflow on one receiving surface.
// Zero rules keep nothing.
type DepositRules struct {
	MaxIndividual, MaxTiles uint32
	Overflow                DepositOverflow
	RetentionUs, FadeUs     uint64
	NormalAgreement         float64
	TileColor               DepositTileColor
}

func (rule DepositRules) native() C.ArgandDepositRules {
	return C.ArgandDepositRules{max_individual: C.uint32_t(rule.MaxIndividual), max_tiles: C.uint32_t(rule.MaxTiles),
		overflow: C.ArgandDepositOverflow(rule.Overflow), retention_us: C.ArgandTimeUs(rule.RetentionUs),
		fade_us: C.ArgandTimeUs(rule.FadeUs), normal_agreement: C.double(rule.NormalAgreement), tile_color: C.ArgandDepositTileColor(rule.TileColor)}
}

func depositRulesFromNative(rule C.ArgandDepositRules) DepositRules {
	return DepositRules{MaxIndividual: uint32(rule.max_individual), MaxTiles: uint32(rule.max_tiles),
		Overflow: DepositOverflow(rule.overflow), RetentionUs: uint64(rule.retention_us),
		FadeUs: uint64(rule.fade_us), NormalAgreement: float64(rule.normal_agreement), TileColor: DepositTileColor(rule.tile_color)}
}

// Fade samples the retained entry's opacity at now.
func (rule DepositRules) Fade(at, now uint64) (float64, error) {
	native := rule.native()
	var out C.double
	err := check(C.argand_deposits_fade(&native, C.ArgandTimeUs(at), C.ArgandTimeUs(now), &out))
	return float64(out), err
}

// ParticleState is the saved state of a stepped particle.
type ParticleState struct {
	Ordinal, Serial                  uint64
	Slot, BornStep, LifeSteps, Phase uint32
	Position, Velocity               [3]float64
	Size, Angle, Heat                float64
	User                             uint64
	Settled                          bool
}

func (state ParticleState) native() C.ArgandParticleState {
	value := C.ArgandParticleState{ordinal: C.uint64_t(state.Ordinal), serial: C.uint64_t(state.Serial),
		slot: C.uint32_t(state.Slot), born_step: C.uint32_t(state.BornStep), life_steps: C.uint32_t(state.LifeSteps),
		phase: C.uint32_t(state.Phase), size: C.double(state.Size), angle: C.double(state.Angle), heat: C.double(state.Heat),
		user: C.uint64_t(state.User), settled: C.bool(state.Settled)}
	for i := range state.Position {
		value.position[i], value.velocity[i] = C.double(state.Position[i]), C.double(state.Velocity[i])
	}
	return value
}

func depositParticleFromNative(value C.ArgandParticleState) ParticleState {
	state := ParticleState{Ordinal: uint64(value.ordinal), Serial: uint64(value.serial), Slot: uint32(value.slot),
		BornStep: uint32(value.born_step), LifeSteps: uint32(value.life_steps), Phase: uint32(value.phase),
		Size: float64(value.size), Angle: float64(value.angle), Heat: float64(value.heat), User: uint64(value.user),
		Settled: bool(value.settled)}
	for i := range state.Position {
		state.Position[i], state.Velocity[i] = float64(value.position[i]), float64(value.velocity[i])
	}
	return state
}

// Deposit is one settled entry. Zero mass contributes one when merged. Add sets At.
type Deposit struct {
	ID                uint64
	Surface, Group    uint32
	Key               [4]int64
	Kind              uint64
	Position, Normal  Vec3
	Size, Angle, Mass float64
	Color             Color
	User              uint64
	Particle          ParticleState
	At                uint64
}

func (deposit Deposit) native() C.ArgandDeposit {
	value := C.ArgandDeposit{id: C.uint64_t(deposit.ID), surface: C.uint32_t(deposit.Surface), group: C.uint32_t(deposit.Group),
		kind: C.uint64_t(deposit.Kind), position: deposit.Position.native(), normal: deposit.Normal.native(),
		size: C.double(deposit.Size), angle: C.double(deposit.Angle), mass: C.double(deposit.Mass),
		color: deposit.Color.native(), user: C.uint64_t(deposit.User), particle: deposit.Particle.native(), at_us: C.ArgandTimeUs(deposit.At)}
	for i, key := range deposit.Key {
		value.key[i] = C.int64_t(key)
	}
	return value
}

func depositFromNative(value C.ArgandDeposit) Deposit {
	deposit := Deposit{ID: uint64(value.id), Surface: uint32(value.surface), Group: uint32(value.group),
		Kind: uint64(value.kind), Position: vecFromNative(value.position), Normal: vecFromNative(value.normal),
		Size: float64(value.size), Angle: float64(value.angle), Mass: float64(value.mass), Color: colorFromNative(value.color),
		User: uint64(value.user), Particle: depositParticleFromNative(value.particle), At: uint64(value.at_us)}
	for i, key := range value.key {
		deposit.Key[i] = int64(key)
	}
	return deposit
}

// DepositShape is the caller-supplied shape of a newly opened tile.
// VertexCount is zero, three for a triangle, or four for a quad.
type DepositShape struct {
	Vertices    [4]Vec3
	VertexCount uint32
	Color       Color
	User        uint64
}

func (shape DepositShape) native() C.ArgandDepositShape {
	value := C.ArgandDepositShape{vertex_count: C.uint32_t(shape.VertexCount), color: shape.Color.native(), user: C.uint64_t(shape.User)}
	for i, vertex := range shape.Vertices {
		value.vertices[i] = vertex.native()
	}
	return value
}

func depositShapeFromNative(value C.ArgandDepositShape) DepositShape {
	shape := DepositShape{VertexCount: uint32(value.vertex_count), Color: colorFromNative(value.color), User: uint64(value.user)}
	for i, vertex := range value.vertices {
		shape.Vertices[i] = vecFromNative(vertex)
	}
	return shape
}

// DepositTile aggregates deposits whose surface, group, kind, key, and normal agree.
type DepositTile struct {
	Surface, Group         uint32
	Key                    [4]int64
	Kind                   uint64
	Normal                 Vec3
	Shape                  DepositShape
	Count                  uint32
	Mass                   float64
	Released, OpenedAt, At uint64
	First                  Deposit
}

func (tile DepositTile) native() C.ArgandDepositTile {
	value := C.ArgandDepositTile{surface: C.uint32_t(tile.Surface), group: C.uint32_t(tile.Group), kind: C.uint64_t(tile.Kind),
		normal: tile.Normal.native(), shape: tile.Shape.native(), count: C.uint32_t(tile.Count), mass: C.double(tile.Mass),
		released: C.uint64_t(tile.Released), opened_us: C.ArgandTimeUs(tile.OpenedAt), at_us: C.ArgandTimeUs(tile.At), first: tile.First.native()}
	for i, key := range tile.Key {
		value.key[i] = C.int64_t(key)
	}
	return value
}

func depositTileFromNative(value C.ArgandDepositTile) DepositTile {
	tile := DepositTile{Surface: uint32(value.surface), Group: uint32(value.group), Kind: uint64(value.kind),
		Normal: vecFromNative(value.normal), Shape: depositShapeFromNative(value.shape), Count: uint32(value.count),
		Mass: float64(value.mass), Released: uint64(value.released), OpenedAt: uint64(value.opened_us),
		At: uint64(value.at_us), First: depositFromNative(value.first)}
	for i, key := range value.key {
		tile.Key[i] = int64(key)
	}
	return tile
}

// DepositExpired receives a copy of exactly one expiring entry before removal.
// Returning an error stops the advance and leaves that entry in its slot.
type DepositExpired func(slot uint, deposit *Deposit, tile *DepositTile) error

type DepositsOptions struct {
	Capacity, TileCapacity uint32
	Expired                DepositExpired
	// MaxCapacity is the most either capacity may be; zero: DepositMax.
	MaxCapacity uint32
}

// Deposits owns the native store of settled particles. Copies share one owner.
// Concurrent access and access from its expiry callback return WrongPhase.
type Deposits struct{ state *depositsState }

type depositsState struct {
	mu       sync.Mutex
	native   *C.ArgandDeposits
	handle   cgo.Handle
	callback callOwner
}

func NewDeposits(options DepositsOptions) (*Deposits, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state := &depositsState{}
	if options.Expired != nil {
		state.handle = cgo.NewHandle(&callbackTarget{owner: &state.callback, phase: "deposit expiry", call: options.Expired})
	}
	if err := check(C.go_deposits_create(C.uint32_t(options.Capacity), C.uint32_t(options.TileCapacity),
		C.uint32_t(options.MaxCapacity), C.uintptr_t(state.handle), &state.native)); err != nil {
		if state.handle != 0 {
			state.handle.Delete()
		}
		return nil, err
	}
	return &Deposits{state: state}, nil
}

//export argandGoDepositExpired
func argandGoDepositExpired(handle C.uintptr_t, slot C.size_t, deposit *C.ArgandDeposit, tile *C.ArgandDepositTile) C.ArgandResult {
	target := callbackFrom(handle)
	return target.run(func() error {
		call := target.call.(DepositExpired)
		if deposit != nil {
			value := depositFromNative(*deposit)
			return call(uint(slot), &value, nil)
		}
		value := depositTileFromNative(*tile)
		return call(uint(slot), nil, &value)
	})
}

func (store *Deposits) borrow() (*depositsState, error) {
	if store == nil || store.state == nil {
		return nil, StaleReference
	}
	state := store.state
	if !state.mu.TryLock() {
		return nil, WrongPhase
	}
	if state.native == nil {
		state.mu.Unlock()
		return nil, StaleReference
	}
	return state, nil
}

func (store *Deposits) call(operation func(*C.ArgandDeposits) C.ArgandResult) error {
	state, err := store.borrow()
	if err != nil {
		return err
	}
	defer state.mu.Unlock()
	err = state.callback.result(check(operation(state.native)))
	state.callback.failures = nil
	return err
}

func (store *Deposits) Close() error {
	state, err := store.borrow()
	if err == StaleReference {
		return nil
	}
	if err != nil {
		return err
	}
	defer state.mu.Unlock()
	C.argand_deposits_destroy(state.native)
	state.native = nil
	if state.handle != 0 {
		state.handle.Delete()
		state.handle = 0
	}
	return nil
}

func (store *Deposits) SetRules(surface uint32, rules DepositRules) error {
	value := rules.native()
	return store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_set_rules(native, C.uint32_t(surface), &value)
	})
}

func (store *Deposits) Rules(surface uint32) (DepositRules, error) {
	var value C.ArgandDepositRules
	err := store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_rules(native, C.uint32_t(surface), &value)
	})
	return depositRulesFromNative(value), err
}

// Add returns the outcome and its slot. The slot has no meaning for a rejection.
func (store *Deposits) Add(deposit Deposit, shape *DepositShape, now uint64) (DepositOutcome, uint, error) {
	input := deposit.native()
	var shapeValue C.ArgandDepositShape
	var nativeShape *C.ArgandDepositShape
	if shape != nil {
		shapeValue = shape.native()
		nativeShape = &shapeValue
	}
	var outcome C.ArgandDepositOutcome
	var slot C.size_t
	err := store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_add(native, &input, nativeShape, C.ArgandTimeUs(now), &outcome, &slot)
	})
	return DepositOutcome(outcome), uint(slot), err
}

func (store *Deposits) Advance(now uint64) error {
	return store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_advance(native, C.ArgandTimeUs(now))
	})
}

func (store *Deposits) Capacity() (individuals, tiles uint, err error) {
	var n, t C.size_t
	err = store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_capacity(native, &n, &t)
	})
	return uint(n), uint(t), err
}

func (store *Deposits) Count(surface uint32) (individuals, tiles uint, err error) {
	var n, t C.size_t
	err = store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_count(native, C.uint32_t(surface), &n, &t)
	})
	return uint(n), uint(t), err
}

func (store *Deposits) Get(slot uint) (Deposit, bool, error) {
	var value C.ArgandDeposit
	var used C.bool
	err := store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_get(native, C.size_t(slot), &used, &value)
	})
	return depositFromNative(value), bool(used), err
}

func (store *Deposits) Tile(slot uint) (DepositTile, bool, error) {
	var value C.ArgandDepositTile
	var used C.bool
	err := store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_tile(native, C.size_t(slot), &used, &value)
	})
	return depositTileFromNative(value), bool(used), err
}

func (store *Deposits) Remove(slot uint) error {
	return store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_remove(native, C.size_t(slot))
	})
}

// Take removes count shares of a tile, freeing its slot when empty.
func (store *Deposits) Take(slot uint, count uint32) error {
	return store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_take(native, C.size_t(slot), C.uint32_t(count))
	})
}

// Put restores an individual slot. Pass nil to clear it.
func (store *Deposits) Put(slot uint, deposit *Deposit) error {
	var input C.ArgandDeposit
	if deposit != nil {
		input = deposit.native()
	}
	return store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_put(native, C.size_t(slot), C.bool(deposit != nil), &input)
	})
}

// PutTile restores a tile slot. Pass nil to clear it.
func (store *Deposits) PutTile(slot uint, tile *DepositTile) error {
	var input C.ArgandDepositTile
	if tile != nil {
		input = tile.native()
	}
	return store.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_put_tile(native, C.size_t(slot), C.bool(tile != nil), &input)
	})
}

// CopyTo replaces the destination's entries and rules. Both capacities must match.
func (store *Deposits) CopyTo(destination *Deposits) error {
	source, err := store.borrow()
	if err != nil {
		return err
	}
	defer source.mu.Unlock()
	if destination != nil && destination.state == source {
		return nil
	}
	return destination.call(func(native *C.ArgandDeposits) C.ArgandResult {
		return C.argand_deposits_copy(source.native, native)
	})
}
