// Package kit holds the small helpers exhibit feeds use. They are the Go
// twins of argand_kit_clamp, argand_kit_smooth, argand_kit_hash and argand_kit_noise in apps/kit/kit_color.c
// and must stay arithmetic-for-arithmetic identical: the same document has to
// produce the same cells in every language.
package kit

import (
	"math"
	"sync"

	argand "github.com/arf-io/argand/bindings/go"
)

// Clamp limits v to [lo, hi].
func Clamp(v, lo, hi float64) float64 {
	if v < lo {
		return lo
	}
	if v > hi {
		return hi
	}
	return v
}

// Smooth is the cubic smoothstep of t clamped to [0, 1].
func Smooth(t float64) float64 {
	t = Clamp(t, 0.0, 1.0)
	return t * t * (3.0 - 2.0*t)
}

// Hash is a 32-bit integer avalanche.
func Hash(x uint32) uint32 {
	x ^= x >> 16
	x *= 0x7feb352d
	x ^= x >> 15
	x *= 0x846ca68b
	x ^= x >> 16
	return x
}

func lattice(x, y, z int32) float64 {
	h := Hash(uint32(x)*73856093 ^ uint32(y)*19349663 ^ uint32(z)*83492791)
	return float64(h&0xffff) / 65535.0
}

// Noise is smooth value noise in three dimensions, in [0, 1].
func Noise(x, y, t float64) float64 {
	fx, fy, ft := math.Floor(x), math.Floor(y), math.Floor(t)
	ix, iy, it := int32(fx), int32(fy), int32(ft)
	ux, uy, ut := Smooth(x-fx), Smooth(y-fy), Smooth(t-ft)
	var plane [2]float64
	for k := int32(0); k < 2; k++ {
		a, b := lattice(ix, iy, it+k), lattice(ix+1, iy, it+k)
		c, d := lattice(ix, iy+1, it+k), lattice(ix+1, iy+1, it+k)
		plane[k] = a + (b-a)*ux + (c-a)*uy + (a-b-c+d)*ux*uy
	}
	return plane[0] + (plane[1]-plane[0])*ut
}

var native = sync.OnceValues(argand.NativeAPI)

// Sin is the SDK's deterministic sine, argand_sin, called through the binding's
// native interface so a feed gets the same bits on every platform (math.Sin
// is free to differ). It panics if the native interface is unavailable,
// which means the SDK is not linked: nothing a feed could recover from.
func Sin(x float64) float64 {
	api, err := native()
	if err != nil {
		panic("kit.Sin: native interface: " + err.Error())
	}
	var out float64
	err = api.WithArena(func(arena *argand.RawArena) error {
		argument, err := arena.New("double")
		if err != nil {
			return err
		}
		if err = arena.SetFloat64(argument, x); err != nil {
			return err
		}
		result, err := arena.Call("argand_sin", argument)
		if err != nil {
			return err
		}
		out, err = arena.Float64(result)
		return err
	})
	if err != nil {
		panic("kit.Sin: argand_sin: " + err.Error())
	}
	return out
}
