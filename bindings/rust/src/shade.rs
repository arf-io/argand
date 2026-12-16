//! Cell shades: rewrite every visible cell of a region from what is already
//! drawn there, with a Rust closure.

use crate::component::{callback, scoped, CallbackFailures, CallbackPhase};
use crate::{bytes, raw, status, view_str, CellStyle, NativeError, Paint, Point, Rect, Rgba, Size};
use std::cell::RefCell;
use std::ffi::c_void;
use std::rc::Rc;

pub use raw::{ArgandMixRules as MixRules, ArgandSubcellLayout as SubcellLayout};

/// One drawn cell as a shade reads and writes it.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct ShadeCell {
    /// Empty for a cell with background only.
    pub glyph: String,
    /// One or two when a glyph is present.
    pub columns: u8,
    pub style: CellStyle,
}

/// The cell a shade is asked about.
#[derive(Clone, Debug)]
pub struct ShadeSample {
    /// Region-local position.
    pub position: Point,
    /// The shaded region.
    pub size: Size,
    pub now: u64,
    pub motion: raw::ArgandMotionPolicy,
    /// The cell as drawn so far. A continuation reports no glyph.
    pub below: ShadeCell,
    /// The same cell in its target: view-local, or the layer's cell.
    pub cell: Point,
    /// The target's mix rules, its stock resolved, for mixing over `below`.
    pub rules: MixRules,
}

/// Rewrites one cell. `out` starts as the cell below; return `false` to
/// leave the cell unchanged.
pub type ShadeFn = dyn FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError>;

/// The Rust state behind a native `ArgandCellShade`.
pub(crate) struct ShadeState<F> {
    pub(crate) shade: F,
    pub(crate) failures: CallbackFailures,
    scratch: String,
}

impl<F> ShadeState<F> {
    pub(crate) fn new(shade: F, failures: CallbackFailures) -> Self {
        Self {
            shade,
            failures,
            scratch: String::new(),
        }
    }
}

fn cell_of(native: &raw::ArgandShadeCell) -> ShadeCell {
    ShadeCell {
        glyph: unsafe { view_str(native.glyph) }.to_owned(),
        columns: native.columns,
        style: native.style,
    }
}

pub(crate) unsafe extern "C" fn shade_trampoline<F>(
    context: *mut c_void,
    sample: *const raw::ArgandShadeSample,
    out: *mut raw::ArgandShadeCell,
    keep: *mut bool,
) -> raw::ArgandResult
where
    F: FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError>,
{
    let state = unsafe { &mut *context.cast::<ShadeState<F>>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let (sample, out, keep) = unsafe { (&*sample, &mut *out, &mut *keep) };
        apply_shade(&mut state.shade, &mut state.scratch, sample, out, keep)
    })
}

pub(crate) fn apply_shade<F>(
    shade: &mut F,
    scratch: &mut String,
    sample: &raw::ArgandShadeSample,
    out: &mut raw::ArgandShadeCell,
    keep: &mut bool,
) -> Result<(), NativeError>
where
    F: FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError> + ?Sized,
{
    let rules = if sample.rules.is_null() {
        MixRules::default()
    } else {
        unsafe { *sample.rules }
    };
    let view = ShadeSample {
        position: sample.position,
        size: sample.size,
        now: sample.now,
        motion: sample.motion,
        below: cell_of(&sample.below),
        cell: sample.cell,
        rules,
    };
    let original = cell_of(out);
    let mut cell = original.clone();
    if !shade(&view, &mut cell)? {
        *keep = false;
        return Ok(());
    }
    out.columns = cell.columns;
    out.style = cell.style;
    if cell.glyph != original.glyph {
        *scratch = cell.glyph;
        out.glyph = bytes(scratch);
    }
    Ok(())
}

impl ShadeCell {
    fn native(&self) -> raw::ArgandShadeCell {
        raw::ArgandShadeCell {
            glyph: bytes(&self.glyph),
            columns: self.columns,
            style: self.style,
        }
    }

    /// Mix this cell toward `color` by `alpha`: a tint of the background,
    /// starting from the color the cell flattens to when `flatten` is set.
    pub fn tint(
        &self,
        color: raw::ArgandRgba,
        alpha: f64,
        flatten: bool,
        rules: Option<&MixRules>,
    ) -> ShadeCell {
        let native = unsafe {
            raw::argand_shade_tint(
                self.native(),
                color,
                alpha,
                flatten,
                rules.map_or(std::ptr::null(), std::ptr::from_ref),
            )
        };
        cell_of(&native)
    }

    /// Write `glyph` in one column over the color this cell flattens to, with
    /// its ink mixed toward `color` by `alpha`.
    pub fn with_glyph(
        &self,
        glyph: &str,
        color: raw::ArgandRgba,
        alpha: f64,
        rules: Option<&MixRules>,
    ) -> ShadeCell {
        let native = unsafe {
            raw::argand_shade_glyph(
                self.native(),
                bytes(glyph),
                color,
                alpha,
                rules.map_or(std::ptr::null(), std::ptr::from_ref),
            )
        };
        cell_of(&native)
    }
}

impl Paint<'_> {
    /// Rewrite every visible cell of a component-local region, row by row,
    /// with the paint context's time and motion. The node owns every write.
    pub fn shade<S>(&mut self, local: Rect, shade: S) -> Result<(), NativeError>
    where
        S: FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError>,
    {
        let native = self.native;
        scoped(CallbackPhase::Hook, |failures| {
            let mut state = ShadeState::new(shade, failures.clone());
            unsafe {
                raw::argand_paint_shade(
                    native,
                    local,
                    Some(shade_trampoline::<S>),
                    std::ptr::from_mut(&mut state).cast(),
                )
            }
        })
    }
}

/// A subcell sampling shade: it paints a field by sampling it at fixed points
/// inside each cell and encoding the samples as glyph and colors.
pub struct SubcellPaint {
    pub layout: SubcellLayout,
    /// Ink of the cell layout.
    pub ink: raw::ArgandRgba,
    /// Paper beneath the braille layout.
    pub paper: raw::ArgandRgba,
    sample: Box<SampleFn>,
    threshold: Option<Box<ThresholdFn>>,
}

/// The field's color and a level in any range; only braille reads the level.
pub type SampleFn =
    dyn FnMut(&raw::ArgandSubcellQuery) -> Result<(raw::ArgandRgba, f64), NativeError> + 'static;
/// The raise threshold of dot 0..8 (row-major) of a cell.
pub type ThresholdFn = dyn FnMut(Point, u32) -> Result<f64, NativeError> + 'static;

impl SubcellPaint {
    pub fn new(
        layout: SubcellLayout,
        sample: impl FnMut(&raw::ArgandSubcellQuery) -> Result<(raw::ArgandRgba, f64), NativeError>
            + 'static,
    ) -> Self {
        Self {
            layout,
            ink: raw::ArgandRgba::default(),
            paper: raw::ArgandRgba::default(),
            sample: Box::new(sample),
            threshold: None,
        }
    }

    /// A per-dot threshold; without one a dot is raised when its level exceeds one half.
    pub fn threshold(
        mut self,
        threshold: impl FnMut(Point, u32) -> Result<f64, NativeError> + 'static,
    ) -> Self {
        self.threshold = Some(Box::new(threshold));
        self
    }
}

/// Native subcell state: the record native code reads, with its closures.
pub(crate) struct SubcellState {
    native: raw::ArgandSubcellPaint,
    sample: Box<SampleFn>,
    threshold: Option<Box<ThresholdFn>>,
    failures: CallbackFailures,
}

unsafe extern "C" fn subcell_sample(
    context: *mut c_void,
    query: *const raw::ArgandSubcellQuery,
    color: *mut raw::ArgandRgba,
    level: *mut f64,
) -> raw::ArgandResult {
    let state = unsafe { &mut *context.cast::<SubcellState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        let (rgba, value) = (state.sample)(unsafe { &*query })?;
        unsafe {
            *color = rgba;
            *level = value;
        }
        Ok(())
    })
}

unsafe extern "C" fn subcell_threshold(
    context: *mut c_void,
    cell: raw::ArgandCellPoint,
    dot: u32,
    out: *mut f64,
) -> raw::ArgandResult {
    let state = unsafe { &mut *context.cast::<SubcellState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        match state.threshold.as_mut() {
            Some(threshold) => unsafe { *out = threshold(cell, dot)? },
            None => unsafe { *out = 0.5 },
        }
        Ok(())
    })
}

impl SubcellState {
    pub(crate) fn new(paint: SubcellPaint, failures: CallbackFailures) -> Box<Self> {
        let mut state = Box::new(Self {
            native: raw::ArgandSubcellPaint {
                layout: paint.layout,
                ink: paint.ink,
                paper: paint.paper,
                ..Default::default()
            },
            sample: paint.sample,
            threshold: paint.threshold,
            failures,
        });
        let user: *mut c_void = std::ptr::from_mut(&mut *state).cast();
        state.native.sample = Some(subcell_sample);
        state.native.sample_context = user;
        if state.threshold.is_some() {
            state.native.threshold = Some(subcell_threshold);
            state.native.threshold_context = user;
        }
        state
    }

    /// The native shade callback and its context, for a panel background.
    pub(crate) fn shade(&mut self) -> (raw::ArgandCellShade, *mut c_void) {
        (
            Some(raw::argand_shade_subcells),
            std::ptr::from_mut(&mut self.native).cast(),
        )
    }
}

/// Mix `color` over `from` by `coverage` under `rules` (`None` is stock).
pub fn mix_rgba(
    from: raw::ArgandRgba,
    to: raw::ArgandRgba,
    coverage: f64,
    rules: Option<&MixRules>,
) -> raw::ArgandRgba {
    unsafe {
        raw::argand_rgba_mix(
            from,
            to,
            coverage,
            rules.map_or(std::ptr::null(), std::ptr::from_ref),
        )
    }
}

/// The one opaque color a cell reads as under `rules` (`None` is stock).
pub fn flatten_glyph(glyph: &str, style: CellStyle, rules: Option<&MixRules>) -> raw::ArgandRgba {
    unsafe {
        raw::argand_glyph_flatten(
            bytes(glyph),
            style,
            rules.map_or(std::ptr::null(), std::ptr::from_ref),
        )
    }
}

/// Known rounding and flatten rules.
pub fn mix_rules_valid(rules: &MixRules) -> Result<(), NativeError> {
    if unsafe { raw::argand_mix_rules_valid(rules) } {
        Ok(())
    } else {
        status(raw::ARGAND_RESULT_INVALID_ARGUMENT)
    }
}

/// The Rust state behind a [`MixRules`] record: the closures that stand in for
/// the flatten classification and the mix, owned in one place.
struct MixState {
    classify: RefCell<Option<Box<dyn FnMut(&str) -> raw::ArgandGlyphInk>>>,
    mix: RefCell<Option<Box<dyn FnMut(Rgba, Rgba, f64) -> Rgba>>>,
    panic: RefCell<Option<Box<dyn std::any::Any + Send>>>,
}

unsafe extern "C" fn classify_trampoline(
    user: *mut c_void,
    glyph: raw::ArgandByteView,
) -> raw::ArgandGlyphInk {
    let state = unsafe { &*user.cast::<MixState>() };
    let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        match state.classify.borrow_mut().as_mut() {
            Some(classify) => classify(unsafe { view_str(glyph) }),
            None => raw::ArgandGlyphInk::default(),
        }
    }));
    outcome.unwrap_or_else(|payload| {
        state.panic.borrow_mut().get_or_insert(payload);
        raw::ArgandGlyphInk::default()
    })
}

unsafe extern "C" fn mix_trampoline(
    user: *mut c_void,
    from: raw::ArgandRgba,
    to: raw::ArgandRgba,
    coverage: f64,
) -> raw::ArgandRgba {
    let state = unsafe { &*user.cast::<MixState>() };
    let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        match state.mix.borrow_mut().as_mut() {
            Some(mix) => mix(from, to, coverage),
            None => to,
        }
    }));
    outcome.unwrap_or_else(|payload| {
        state.panic.borrow_mut().get_or_insert(payload);
        to
    })
}

/// Mix rules whose classification and mix are Rust closures. The handle owns
/// the closures; [`MixRulesHandle::rules`] gives the record to pass to a
/// call, and it stays valid while a handle clone lives. A component that
/// keeps the record (a mount) is given the handle to keep with its node, such
/// as through [`crate::Tree::retain`].
#[derive(Clone)]
pub struct MixRulesHandle {
    state: Rc<Box<MixState>>,
    base: MixRules,
}

/// How a glyph already in a cell takes part in a mix: the share of the cell
/// its ink fills (0 to 1), whether it tints, and whether it is decorative.
pub type GlyphInk = raw::ArgandGlyphInk;

impl MixRulesHandle {
    /// `base` supplies the rounding, flatten and scale; its callbacks are
    /// replaced by the closures. A `None` closure leaves that rule at its stock.
    pub fn new(
        base: MixRules,
        classify: Option<Box<dyn FnMut(&str) -> GlyphInk>>,
        mix: Option<Box<dyn FnMut(Rgba, Rgba, f64) -> Rgba>>,
    ) -> Self {
        let state = Rc::new(Box::new(MixState {
            classify: RefCell::new(classify),
            mix: RefCell::new(mix),
            panic: RefCell::new(None),
        }));
        let mut base = base;
        base.classify = None;
        base.mix = None;
        base.user = std::ptr::null_mut();
        Self { state, base }
    }

    /// The record: the base rules with the closures' trampolines.
    pub fn rules(&self) -> MixRules {
        let mut rules = self.base;
        let state: &MixState = &self.state;
        rules.user = std::ptr::from_ref(state).cast_mut().cast();
        if state.classify.borrow().is_some() {
            rules.classify = Some(classify_trampoline);
        }
        if state.mix.borrow().is_some() {
            rules.mix = Some(mix_trampoline);
        }
        rules
    }

    /// The panic a closure raised since the last call, if any. A closure cannot
    /// report a failure through its return value, so a panic is recorded and
    /// the stock result used; call this after the operation to re-raise it.
    pub fn take_panic(&self) -> Option<Box<dyn std::any::Any + Send>> {
        self.state.panic.borrow_mut().take()
    }
}
