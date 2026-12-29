//! The helpers exhibit feeds share, ported from apps/kit/kit_color.c with the
//! same arithmetic in the same order, so a feed written here produces the
//! numbers the C feed does.

/// `argand_kit_clamp`. Not `f64::clamp`: that panics on inverted bounds and treats
/// NaN differently.
pub fn clamp(v: f64, lo: f64, hi: f64) -> f64 {
    if v < lo {
        lo
    } else if v > hi {
        hi
    } else {
        v
    }
}

/// `argand_kit_smooth`: the smoothstep of `t` clamped to 0..1.
pub fn smooth(t: f64) -> f64 {
    let t = clamp(t, 0.0, 1.0);
    t * t * (3.0 - 2.0 * t)
}

/// `argand_kit_hash`: the lowbias32 finalizer.
pub fn hash(mut x: u32) -> u32 {
    x ^= x >> 16;
    x = x.wrapping_mul(0x7feb_352d);
    x ^= x >> 15;
    x = x.wrapping_mul(0x846c_a68b);
    x ^= x >> 16;
    x
}

fn lattice(x: i32, y: i32, z: i32) -> f64 {
    let mixed = (x as u32).wrapping_mul(73856093)
        ^ (y as u32).wrapping_mul(19349663)
        ^ (z as u32).wrapping_mul(83492791);
    f64::from(hash(mixed) & 0xffff) / 65535.0
}

/// `argand_kit_noise`: smooth value noise in 0..1, trilinear over a hashed lattice.
pub fn noise(x: f64, y: f64, t: f64) -> f64 {
    let (fx, fy, ft) = (x.floor(), y.floor(), t.floor());
    let (ix, iy, it) = (fx as i32, fy as i32, ft as i32);
    let (ux, uy, ut) = (smooth(x - fx), smooth(y - fy), smooth(t - ft));
    let mut plane = [0.0; 2];
    for (k, slot) in plane.iter_mut().enumerate() {
        let z = it.wrapping_add(k as i32);
        let a = lattice(ix, iy, z);
        let b = lattice(ix.wrapping_add(1), iy, z);
        let c = lattice(ix, iy.wrapping_add(1), z);
        let d = lattice(ix.wrapping_add(1), iy.wrapping_add(1), z);
        *slot = a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
    }
    plane[0] + (plane[1] - plane[0]) * ut
}
