"""The helpers feeds use: a port of apps/kit/kit_color.c's small math.

`argand_kit_hash` wraps at 32 bits, `argand_kit_noise` converts with C's `(int)floor(x)` and mixes
lattice values in the same order of double operations, so a feed reads the same
numbers in every language.
"""

import math

MASK32 = 0xFFFFFFFF


def argand_kit_clamp(v: float, lo: float, hi: float) -> float:
    return lo if v < lo else hi if v > hi else v


def argand_kit_smooth(t: float) -> float:
    t = argand_kit_clamp(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def argand_kit_hash(x: int) -> int:
    x &= MASK32
    x ^= x >> 16
    x = x * 0x7FEB352D & MASK32
    x ^= x >> 15
    x = x * 0x846CA68B & MASK32
    x ^= x >> 16
    return x


def _lattice(x: int, y: int, z: int) -> float:
    # (uint32_t)int wraps: a negative lattice coordinate keeps its two's complement bits.
    h = ((x & MASK32) * 73856093 & MASK32) ^ ((y & MASK32) * 19349663 & MASK32) ^ ((z & MASK32) * 83492791 & MASK32)
    return (argand_kit_hash(h) & 0xFFFF) / 65535.0


def argand_kit_noise(x: float, y: float, t: float) -> float:
    fx, fy, ft = math.floor(x), math.floor(y), math.floor(t)
    ix, iy, it = int(fx), int(fy), int(ft)
    ux, uy, ut = argand_kit_smooth(x - fx), argand_kit_smooth(y - fy), argand_kit_smooth(t - ft)
    plane = []
    for k in range(2):
        a, b = _lattice(ix, iy, it + k), _lattice(ix + 1, iy, it + k)
        c, d = _lattice(ix, iy + 1, it + k), _lattice(ix + 1, iy + 1, it + k)
        plane.append(a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy)
    return plane[0] + (plane[1] - plane[0]) * ut
