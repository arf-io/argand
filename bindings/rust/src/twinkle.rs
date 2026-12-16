//! Twinkle: a light's brightness over time, and stock twinkling cells fixed
//! to the screen (`<argand/twinkle.h>`). Plain data; no optional component.

use crate::{raw, status, NativeError, Rgba};
use std::ptr;

pub use raw::ArgandTwinkle as Twinkle;

impl Twinkle {
    /// A twinkle of `shape` (`raw::ARGAND_TWINKLE_SINE`, `ARGAND_TWINKLE_PULSE`,
    /// `ARGAND_TWINKLE_ENVELOPE` or `ARGAND_TWINKLE_NONE`) with a period and a range
    /// of brightness; the shape's other members are zero (stock).
    pub fn new(shape: raw::ArgandTwinkleShape, period_us: u64, floor: f64, peak: f64) -> Self {
        Self {
            shape,
            period_us,
            floor,
            peak,
            ..Default::default()
        }
    }

    pub fn valid(&self) -> bool {
        unsafe { raw::argand_twinkle_valid(self) }
    }

    /// The brightness and the rise toward peak; see [`twinkle_level`].
    pub fn level(&self, time: u64, phase: f64, variation: f64) -> (f64, f64) {
        twinkle_level(Some(self), time, phase, variation)
    }
}

/// The brightness in `[0, 1]` at `time` of a light with `phase` and
/// `variation` in `[0, 1)`, and how far it is from floor (0) toward peak (1).
/// `None`, or an invalid twinkle, is a steady `(1, 0)`.
pub fn twinkle_level(
    twinkle: Option<&Twinkle>,
    time: u64,
    phase: f64,
    variation: f64,
) -> (f64, f64) {
    let mut rise = 0.;
    let level = unsafe {
        raw::argand_twinkle_level(
            twinkle.map_or(ptr::null(), ptr::from_ref),
            time,
            phase,
            variation,
            &mut rise,
        )
    };
    (level, rise)
}

/// Stock twinkling cells: a cell holds a star with probability `density`
/// (zero: 0.03), chosen by a hash of `seed` and the cell. The star draws one
/// of `glyphs` (each a single scalar; empty: a middle dot, a period, a plus
/// and an asterisk) in one of `palette` (empty: `color`, or a pale white when
/// that is transparent), at `alpha` (zero: 1) times the twinkle.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct CellStars {
    pub seed: u32,
    pub density: f64,
    pub glyphs: String,
    pub palette: Vec<Rgba>,
    pub color: Rgba,
    pub alpha: f64,
    pub twinkle: Twinkle,
}

/// One sampled cell of a sky of [`CellStars`].
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct CellStar {
    /// False for an empty cell or a star whose light is out.
    pub visible: bool,
    pub glyph: Option<char>,
    pub color: Rgba,
    pub alpha: f64,
}

/// A native `ArgandCellStars` and the arrays it points at. Moving it keeps the
/// pointers valid: they address the vectors' heap storage.
pub(crate) struct NativeCellStars {
    pub(crate) record: raw::ArgandCellStars,
    _glyphs: Vec<u32>,
    _palette: Vec<Rgba>,
}

impl CellStars {
    pub(crate) fn native(&self) -> NativeCellStars {
        let glyphs: Vec<u32> = self.glyphs.chars().map(u32::from).collect();
        let palette = self.palette.clone();
        let record = raw::ArgandCellStars {
            seed: self.seed,
            density: self.density,
            glyphs: if glyphs.is_empty() {
                ptr::null()
            } else {
                glyphs.as_ptr()
            },
            glyph_count: glyphs.len(),
            palette: if palette.is_empty() {
                ptr::null()
            } else {
                palette.as_ptr()
            },
            palette_count: palette.len(),
            color: self.color,
            alpha: self.alpha,
            twinkle: self.twinkle,
        };
        NativeCellStars {
            record,
            _glyphs: glyphs,
            _palette: palette,
        }
    }

    pub fn valid(&self) -> bool {
        let native = self.native();
        unsafe { raw::argand_cell_stars_valid(&native.record) }
    }

    /// The star of cell `(x, y)` at `time`: the pure function a backdrop cell
    /// layer and a prompt draw from.
    pub fn sample(&self, time: u64, x: i32, y: i32) -> Result<CellStar, NativeError> {
        let native = self.native();
        let (mut visible, mut scalar, mut color, mut alpha) = (false, 0u32, Rgba::default(), 0.);
        status(unsafe {
            raw::argand_cell_stars_sample(
                &native.record,
                time,
                x,
                y,
                &mut visible,
                &mut scalar,
                &mut color,
                &mut alpha,
            )
        })?;
        Ok(CellStar {
            visible,
            glyph: char::from_u32(scalar).filter(|_| scalar != 0),
            color,
            alpha,
        })
    }
}
