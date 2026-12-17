//! Glyph skins: the glyphs, ramps, patterns, borders and control marks the
//! stock components draw with.
//!
//! Skins are plain values that copy with the options carrying them. A zero
//! field selects the component's stock look, so `Default::default()` of any
//! skin record always paints.

use crate::{bytes, raw};
use std::ffi::CString;

pub use raw::{
    ArgandBorderGlyphs as BorderGlyphs, ArgandControlMarks as ControlMarks,
    ArgandControlStyle as ControlStyle, ArgandGlyph as Glyph, ArgandMark as Mark,
};

/// Glyphs repeated along a run of cells, any number of them. Cell i shows
/// glyph `(i + offset + elapsed / step_us) mod count`; `backward` travels
/// toward the start. The empty pattern selects the component's stock
/// glyph. A rule, a wait mark and a caret copy the glyphs when mounted or
/// set.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct GlyphPattern {
    glyphs: Vec<Glyph>,
    pub offset: i32,
    pub step_us: u64,
    pub backward: bool,
}

/// Coverage steps for one cell, from untouched (first) to full (last); any
/// number of two or more. The empty ramp selects the component's stock
/// ramp. A progress bar copies the steps when it is mounted or set.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct GlyphRamp {
    steps: Vec<Glyph>,
}

impl Glyph {
    /// The empty glyph, which a skin field reads as "use the stock glyph".
    pub const EMPTY: Glyph = Glyph {
        utf8: [0; raw::ARGAND_GLYPH_BYTES as usize],
        length: 0,
    };

    /// One single-column grapheme cluster. Empty text is the empty glyph;
    /// malformed, multi-cluster, wide, zero-width or oversized text is `None`.
    pub fn new(text: &str) -> Option<Glyph> {
        let glyph = unsafe { raw::argand_glyph_utf8(bytes(text)) };
        (glyph.length != 0 || text.is_empty()).then_some(glyph)
    }

    /// A glyph of one scalar value, or `None` for an unusable scalar.
    pub fn from_char(scalar: char) -> Option<Glyph> {
        let glyph = unsafe { raw::argand_glyph_scalar(u32::from(scalar)) };
        (glyph.length != 0).then_some(glyph)
    }

    pub fn is_empty(&self) -> bool {
        self.length == 0
    }

    /// True for the empty glyph and any glyph the constructors can return.
    pub fn is_valid(&self) -> bool {
        unsafe { raw::argand_glyph_valid(*self) }
    }

    pub fn as_str(&self) -> &str {
        let length = usize::from(self.length).min(self.utf8.len());
        // `argand_glyph_valid` guarantees UTF-8 for glyphs built by this module.
        let bytes = unsafe { std::slice::from_raw_parts(self.utf8.as_ptr().cast::<u8>(), length) };
        std::str::from_utf8(bytes).unwrap_or("")
    }
}

impl GlyphRamp {
    /// One of the SDK's ramps, such as `raw::ARGAND_RAMP_BRAILLE_RIGHT`. An
    /// unknown kind returns the empty ramp, which selects the stock one.
    pub fn kind(kind: raw::ArgandGlyphRampKind) -> GlyphRamp {
        // The library's steps live as long as the program.
        unsafe { GlyphRamp::from_native(raw::argand_glyph_ramp(kind)) }
    }

    /// A ramp from its steps, first (untouched) to last (full): two or
    /// more, each a single-column glyph.
    pub fn new(steps: &[&str]) -> Option<GlyphRamp> {
        if steps.len() < 2 {
            return None;
        }
        let steps = steps
            .iter()
            .map(|step| Glyph::new(step).filter(|glyph| !glyph.is_empty()))
            .collect::<Option<Vec<_>>>()?;
        Some(GlyphRamp { steps })
    }

    /// Steps as given, unchecked: a bar mounted or set with one step or an
    /// empty or invalid glyph fails with `ARGAND_RESULT_INVALID_ARGUMENT`.
    pub fn from_glyphs(steps: Vec<Glyph>) -> GlyphRamp {
        GlyphRamp { steps }
    }

    pub fn count(&self) -> usize {
        self.steps.len()
    }

    pub fn glyphs(&self) -> &[Glyph] {
        &self.steps
    }

    pub fn steps(&self) -> impl Iterator<Item = &str> {
        self.steps.iter().map(Glyph::as_str)
    }

    /// The native record, borrowing these steps. More than `u32::MAX` steps
    /// cannot be told to the library: they become a count of one, which it
    /// refuses.
    pub(crate) fn native(&self) -> raw::ArgandGlyphRamp {
        raw::ArgandGlyphRamp {
            steps: if self.steps.is_empty() { std::ptr::null() } else { self.steps.as_ptr() },
            count: u32::try_from(self.steps.len()).unwrap_or(1),
        }
    }

    /// A copy of the steps a native record points at.
    ///
    /// # Safety
    /// `ramp.steps` points at `ramp.count` glyphs, or the count is zero.
    pub(crate) unsafe fn from_native(ramp: raw::ArgandGlyphRamp) -> GlyphRamp {
        if ramp.count == 0 || ramp.steps.is_null() {
            return GlyphRamp::default();
        }
        GlyphRamp {
            steps: unsafe { std::slice::from_raw_parts(ramp.steps, ramp.count as usize) }.to_vec(),
        }
    }
}

impl GlyphPattern {
    /// A pattern of one glyph per scalar of `text`. With a nonzero `step_us`
    /// it travels under full motion. Invalid or empty text is `None`.
    pub fn new(text: &str, step_us: u64) -> Option<GlyphPattern> {
        let c_text = CString::new(text).ok()?;
        // One glyph per scalar: the text's length in bytes is always enough.
        let mut glyphs = vec![Glyph::EMPTY; text.len()];
        let mut out = raw::ArgandGlyphPattern::default();
        let result = unsafe {
            raw::argand_glyph_pattern(c_text.as_ptr(), step_us, glyphs.as_mut_ptr(), glyphs.len(), &mut out)
        };
        if result != raw::ARGAND_RESULT_OK || out.count == 0 {
            return None;
        }
        glyphs.truncate(out.count as usize);
        Some(GlyphPattern { glyphs, offset: 0, step_us, backward: false })
    }

    /// Glyphs as given, unchecked: a component mounted or set with an empty
    /// or invalid glyph fails with `ARGAND_RESULT_INVALID_ARGUMENT`.
    pub fn from_glyphs(glyphs: Vec<Glyph>) -> GlyphPattern {
        GlyphPattern { glyphs, ..Default::default() }
    }

    pub fn count(&self) -> usize {
        self.glyphs.len()
    }

    pub fn glyphs(&self) -> impl Iterator<Item = &str> {
        self.glyphs.iter().map(Glyph::as_str)
    }

    /// The native record, borrowing these glyphs. More than `u32::MAX`
    /// glyphs cannot be told to the library: they become a count of one
    /// with no glyphs, which it refuses.
    pub(crate) fn native(&self) -> raw::ArgandGlyphPattern {
        let count = u32::try_from(self.glyphs.len());
        raw::ArgandGlyphPattern {
            glyphs: if self.glyphs.is_empty() || count.is_err() { std::ptr::null() } else { self.glyphs.as_ptr() },
            count: count.unwrap_or(1),
            offset: self.offset,
            step_us: self.step_us,
            backward: self.backward,
        }
    }
}

impl BorderGlyphs {
    /// A preset such as `raw::ARGAND_BORDER_ROUNDED`. An unknown style returns
    /// empty strokes, which select the stock ones.
    pub fn style(style: raw::ArgandBorderStyle) -> BorderGlyphs {
        unsafe { raw::argand_border_glyphs(style) }
    }
}

impl Mark {
    /// A short decoration of single-column scalars, possibly empty. Malformed,
    /// wide or oversized text is `None`.
    pub fn new(text: &str) -> Option<Mark> {
        let c_text = CString::new(text).ok()?;
        let mark = unsafe { raw::argand_mark_text(c_text.as_ptr()) };
        (mark.length != 0 || text.is_empty()).then_some(mark)
    }

    pub fn as_str(&self) -> &str {
        let length = usize::from(self.length).min(self.utf8.len());
        let bytes = unsafe { std::slice::from_raw_parts(self.utf8.as_ptr().cast::<u8>(), length) };
        std::str::from_utf8(bytes).unwrap_or("")
    }
}

impl ControlMarks {
    /// The stock ASCII marks, as a starting point to change.
    pub fn stock() -> ControlMarks {
        unsafe { raw::argand_control_marks_default() }
    }
}

impl ControlStyle {
    /// The stock control style: the stock palette and marks.
    pub fn stock() -> ControlStyle {
        unsafe { raw::argand_control_style_default() }
    }
}
