//! Typed charts and digits: bars, pies, donuts, scatter, lines, edges and
//! fixed-point or textual digits, with ink and angle callbacks in Rust.
//!
//! A mount copies the dataset and text, and keeps the closures with the node.

use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::tree::Kept;
use crate::{bytes, raw, CallError, MountOptions, NativeError, Node, PaintHandle, Tree};
use std::ffi::c_void;

pub use raw::{
    ArgandDigitsCell as DigitsCell, ArgandDigitsSegment as DigitsSegment,
    ArgandPlotDatum as PlotDatum, ArgandPlotInkAt as PlotInkAt,
};

/// The ink of one datum: receives the datum's ink (or the foreground) and
/// returns the color to draw it with.
pub type PlotInkFn = dyn FnMut(&PlotInkAt, raw::ArgandRgba) -> Result<raw::ArgandRgba, NativeError>;
/// The angle rule of a pie sample: its offset from the center in sample
/// columns and rows to the turn clockwise from twelve o'clock in `[0, 1)`.
pub type PlotTurnFn = dyn FnMut(raw::ArgandPoint) -> Result<f64, NativeError>;
/// The ink of one lit segment of the segments or blocks face.
pub type DigitsInkFn =
    dyn FnMut(DigitsSegment, raw::ArgandRgba) -> Result<raw::ArgandRgba, NativeError>;
/// One cell of one character of a cell face.
pub type DigitsCellFn = dyn FnMut(char, u32, u32) -> Result<DigitsCell, NativeError>;

/// A paint for every lit sample, as a pattern material colors a chart dot by
/// dot: each covered sample's ink becomes the paint sampled at the sample's
/// center, in cells, with the node's upper left at `origin`.
#[derive(Clone)]
pub struct SamplePaint {
    pub paint: PaintHandle,
    pub origin: raw::ArgandPoint,
    pub index: f64,
    /// A nonzero cadence repaints under full motion.
    pub repaint_us: u64,
}

impl SamplePaint {
    pub fn new(paint: PaintHandle) -> Self {
        Self {
            paint,
            origin: raw::ArgandPoint::default(),
            index: 0.,
            repaint_us: 16_666,
        }
    }

    fn native(&self, failures: &CallbackFailures) -> raw::ArgandPlotPaint {
        self.paint.bind_failures(failures.clone());
        raw::ArgandPlotPaint {
            paint: self.paint.raw(),
            origin: self.origin,
            index: self.index,
            conversion: raw::ArgandRgbaConversion::default(),
            repaint_us: self.repaint_us,
        }
    }
}

/// Chart options. Native pointer members of `options` are filled in from the
/// typed members when mounted, whatever they hold.
#[derive(Default)]
pub struct PlotOptions {
    pub options: raw::ArgandPlotOptions,
    pub data: Vec<PlotDatum>,
    pub ink: Option<Box<PlotInkFn>>,
    pub turn: Option<Box<PlotTurnFn>>,
    /// The paint every lit sample takes its ink from; `options.sample_paint`
    /// is set from it.
    pub sample_paint: Option<SamplePaint>,
}

impl PlotOptions {
    pub fn new(kind: raw::ArgandPlotKind, data: Vec<PlotDatum>) -> Self {
        Self {
            options: raw::ArgandPlotOptions {
                kind,
                ..Default::default()
            },
            data,
            ink: None,
            turn: None,
            sample_paint: None,
        }
    }

    /// Ink each datum with a closure, repainting on `repaint_us` when nonzero.
    pub fn ink(
        mut self,
        repaint_us: u64,
        ink: impl FnMut(&PlotInkAt, raw::ArgandRgba) -> Result<raw::ArgandRgba, NativeError> + 'static,
    ) -> Self {
        self.options.ink.repaint_us = repaint_us;
        self.ink = Some(Box::new(ink));
        self
    }

    /// Choose each sample's angle in a pie or donut.
    pub fn turn(
        mut self,
        turn: impl FnMut(raw::ArgandPoint) -> Result<f64, NativeError> + 'static,
    ) -> Self {
        self.turn = Some(Box::new(turn));
        self
    }
}

struct PlotState {
    ink: Option<Box<PlotInkFn>>,
    turn: Option<Box<PlotTurnFn>>,
    _paint: Option<PaintHandle>,
    failures: CallbackFailures,
}

unsafe extern "C" fn plot_ink(
    user: *mut c_void,
    at: *const raw::ArgandPlotInkAt,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<PlotState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let Some(ink) = state.ink.as_mut() {
            unsafe { *color = ink(&*at, *color)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn plot_turn(
    user: *mut c_void,
    offset: raw::ArgandPoint,
    turn: *mut f64,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<PlotState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let Some(rule) = state.turn.as_mut() {
            unsafe { *turn = rule(offset)? };
        }
        Ok(())
    })
}

impl PlotOptions {
    fn native(
        mut self,
        failures: CallbackFailures,
    ) -> (raw::ArgandPlotOptions, Box<PlotState>, Vec<PlotDatum>) {
        let mut state = Box::new(PlotState {
            ink: self.ink.take(),
            turn: self.turn.take(),
            _paint: self.sample_paint.as_ref().map(|p| p.paint.clone()),
            failures: failures.clone(),
        });
        let user: *mut c_void = std::ptr::from_mut(&mut *state).cast();
        let mut native = self.options;
        native.data = std::ptr::null();
        native.count = self.data.len();
        native.ink.color = state.ink.is_some().then_some(plot_ink as _);
        native.ink.user = user;
        native.turn = state.turn.is_some().then_some(plot_turn as _);
        native.turn_user = user;
        native.sample_paint = self.sample_paint.as_ref().map_or_else(
            || raw::ArgandPlotPaint {
                paint: std::ptr::null(),
                conversion: raw::ArgandRgbaConversion::default(),
                ..native.sample_paint
            },
            |paint| paint.native(&failures),
        );
        // A limit past the dataset would read past it.
        native.data_limit = native.data_limit.min(self.data.len());
        (native, state, self.data)
    }
}

/// One cell face of the digits: a character slot of `columns` by `rows`
/// face cells, `gap` face columns apart.
pub struct DigitsCellFace {
    pub columns: u32,
    pub rows: u32,
    pub gap: u32,
    cell: Box<DigitsCellFn>,
}

impl DigitsCellFace {
    pub fn new(
        columns: u32,
        rows: u32,
        gap: u32,
        cell: impl FnMut(char, u32, u32) -> Result<DigitsCell, NativeError> + 'static,
    ) -> Self {
        Self {
            columns,
            rows,
            gap,
            cell: Box::new(cell),
        }
    }
}

/// Digits options. Native pointer members of `options` are filled in from
/// the typed members when mounted, whatever they hold.
#[derive(Default)]
pub struct DigitsOptions<'a> {
    pub options: raw::ArgandDigitsOptions,
    /// Nonempty text replaces the value: one slot per byte, at most 40.
    pub text: &'a str,
    pub ink: Option<Box<DigitsInkFn>>,
    /// The cell face's glyphs, with `options.face` set to `ARGAND_DIGITS_CELLS`.
    pub cell_face: Option<DigitsCellFace>,
    /// The paint every lit sample takes its ink from.
    pub sample_paint: Option<SamplePaint>,
}

impl<'a> DigitsOptions<'a> {
    pub fn new(value: i64) -> Self {
        Self {
            options: raw::ArgandDigitsOptions {
                value,
                ..Default::default()
            },
            ..Default::default()
        }
    }

    /// Ink each lit segment of the segments or blocks face with a closure,
    /// repainting on `repaint_us` when nonzero.
    pub fn ink(
        mut self,
        repaint_us: u64,
        ink: impl FnMut(DigitsSegment, raw::ArgandRgba) -> Result<raw::ArgandRgba, NativeError>
            + 'static,
    ) -> Self {
        self.options.ink.repaint_us = repaint_us;
        self.ink = Some(Box::new(ink));
        self
    }

    pub fn text(mut self, text: &'a str) -> Self {
        self.text = text;
        self
    }
}

pub(crate) struct DigitsState {
    ink: Option<Box<DigitsInkFn>>,
    cell: Option<Box<DigitsCellFn>>,
    _paint: Option<PaintHandle>,
    failures: CallbackFailures,
}

unsafe extern "C" fn digits_ink(
    user: *mut c_void,
    segment: raw::ArgandDigitsSegment,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<DigitsState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let Some(ink) = state.ink.as_mut() {
            unsafe { *color = ink(segment, *color)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn digits_cell(
    user: *mut c_void,
    character: std::os::raw::c_char,
    x: u32,
    y: u32,
    out: *mut raw::ArgandDigitsCell,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<DigitsState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let Some(cell) = state.cell.as_mut() {
            unsafe { *out = cell(char::from(character as u8), x, y)? };
        }
        Ok(())
    })
}

impl DigitsOptions<'_> {
    fn native(self, failures: CallbackFailures) -> (raw::ArgandDigitsOptions, Box<DigitsState>) {
        let mut state = Box::new(DigitsState {
            ink: self.ink,
            cell: None,
            _paint: self.sample_paint.as_ref().map(|p| p.paint.clone()),
            failures: failures.clone(),
        });
        let user: *mut c_void = std::ptr::from_mut(&mut *state).cast();
        let mut native = self.options;
        native.text = bytes(self.text);
        native.ink.color = state.ink.is_some().then_some(digits_ink as _);
        native.ink.user = user;
        native.cells = raw::ArgandDigitsCellFace::default();
        if let Some(face) = self.cell_face {
            state.cell = Some(face.cell);
            native.cells = raw::ArgandDigitsCellFace {
                columns: face.columns,
                rows: face.rows,
                gap: face.gap,
                cell: Some(digits_cell),
                user,
            };
        }
        native.sample_paint = self.sample_paint.as_ref().map_or_else(
            || raw::ArgandPlotPaint {
                paint: std::ptr::null(),
                conversion: raw::ArgandRgbaConversion::default(),
                ..native.sample_paint
            },
            |paint| paint.native(&failures),
        );
        (native, state)
    }
}

impl Tree {
    /// Mount a chart. The mount copies the dataset and keeps the closures.
    pub fn mount_plot(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: PlotOptions,
    ) -> Result<Node, CallError> {
        let (mut native, state, data) = options.native(self.failures());
        native.data = data.as_ptr();
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_plot_mount(tree, parent, mount, &native, out)
        })?;
        self.keep(&node, Kept::Ink, state);
        Ok(node)
    }

    /// Replace the complete configuration and dataset, or leave the prior.
    pub fn set_plot(&mut self, node: &Node, options: PlotOptions) -> Result<(), CallError> {
        let (mut native, state, data) = options.native(self.failures());
        native.data = data.as_ptr();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_plot_set(tree, id, &native)
        })?;
        self.keep(node, Kept::Ink, state);
        Ok(())
    }

    /// Mount fixed-point digits or text. The mount copies the text and keeps
    /// the closures.
    pub fn mount_digits(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: DigitsOptions<'_>,
    ) -> Result<Node, CallError> {
        let (native, state) = options.native(self.failures());
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_digits_mount(tree, parent, mount, &native, out)
        })?;
        self.keep(&node, Kept::Ink, state);
        Ok(node)
    }

    pub fn set_digits(&mut self, node: &Node, options: DigitsOptions<'_>) -> Result<(), CallError> {
        let (native, state) = options.native(self.failures());
        self.call_with(node, |tree, id| unsafe {
            raw::argand_digits_set(tree, id, &native)
        })?;
        self.keep(node, Kept::Ink, state);
        Ok(())
    }
}

/// The native digits ink with its trampoline and no instance.
pub(crate) fn digits_ink_template(repaint_us: u64) -> raw::ArgandDigitsInk {
    raw::ArgandDigitsInk {
        color: Some(digits_ink),
        user: std::ptr::null_mut(),
        repaint_us,
    }
}

/// A digits ink instance: its state, to hand native code as the user pointer.
pub(crate) fn digits_ink_instance(
    ink: Box<DigitsInkFn>,
    failures: CallbackFailures,
) -> Box<DigitsState> {
    Box::new(DigitsState {
        ink: Some(ink),
        cell: None,
        _paint: None,
        failures,
    })
}

pub(crate) fn native_digits_ink(
    ink: Box<DigitsInkFn>,
    repaint_us: u64,
    failures: CallbackFailures,
) -> (raw::ArgandDigitsInk, Box<dyn std::any::Any>) {
    let mut state = digits_ink_instance(ink, failures);
    let mut native = digits_ink_template(repaint_us);
    native.user = std::ptr::from_mut(&mut *state).cast();
    (native, state)
}
