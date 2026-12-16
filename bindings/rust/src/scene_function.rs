//! Named scene callbacks of the FUNCTION kind: a registered function the
//! document's ops interpret by its signature, implemented as Rust closures.

use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::plot::{DigitsCellFn, PlotInkFn, PlotTurnFn};
use crate::presentation::StatusInkFn;
use crate::prompt::{CaretStyleFn, PromptInkFn};
use crate::raw;
use crate::shade::{apply_shade, ShadeFn};
use std::ffi::c_void;

/// A Rust function a document can name.
pub enum SceneFunction {
    /// `plot-ink`: the ink of each datum.
    PlotInk(Box<PlotInkFn>),
    /// `plot-turn`: the angle rule of a pie sample.
    PlotTurn(Box<PlotTurnFn>),
    /// `digits-cell`: one cell of a digit's cell face.
    DigitsCell(Box<DigitsCellFn>),
    /// `caret-style`: the caret's look each frame.
    CaretStyle(Box<CaretStyleFn>),
    /// `status-ink`: a status message's ink per cluster.
    StatusInk(Box<StatusInkFn>),
    /// `prompt-ink`: the prompt text's ink per cluster.
    PromptInk(Box<PromptInkFn>),
    /// `cell-shade`: a panel or modal backdrop shade.
    CellShade(Box<ShadeFn>),
}

/// The signature of a [`SceneFunction`], without its closure.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FunctionKind {
    PlotInk,
    PlotTurn,
    DigitsCell,
    CaretStyle,
    StatusInk,
    PromptInk,
    CellShade,
}

impl FunctionKind {
    /// The signature string the scene's fields name.
    pub fn signature(self) -> &'static str {
        match self {
            Self::PlotInk => "plot-ink",
            Self::PlotTurn => "plot-turn",
            Self::DigitsCell => "digits-cell",
            Self::CaretStyle => "caret-style",
            Self::StatusInk => "status-ink",
            Self::PromptInk => "prompt-ink",
            Self::CellShade => "cell-shade",
        }
    }

    pub(crate) fn pointer(self) -> unsafe extern "C" fn() {
        unsafe {
            match self {
                Self::PlotInk => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    plot_ink as unsafe extern "C" fn(_, _, _) -> _,
                ),
                Self::PlotTurn => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    plot_turn as unsafe extern "C" fn(_, _, _) -> _,
                ),
                Self::DigitsCell => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    digits_cell as unsafe extern "C" fn(_, _, _, _, _) -> _,
                ),
                Self::CaretStyle => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    caret_style as unsafe extern "C" fn(_, _) -> _,
                ),
                Self::StatusInk => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    status_ink as unsafe extern "C" fn(_, _, _, _, _, _) -> _,
                ),
                Self::PromptInk => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    prompt_ink as unsafe extern "C" fn(_, _, _, _) -> _,
                ),
                Self::CellShade => std::mem::transmute::<_, unsafe extern "C" fn()>(
                    cell_shade as unsafe extern "C" fn(_, _, _, _) -> _,
                ),
            }
        }
    }
}

impl SceneFunction {
    pub fn kind(&self) -> FunctionKind {
        match self {
            Self::PlotInk(_) => FunctionKind::PlotInk,
            Self::PlotTurn(_) => FunctionKind::PlotTurn,
            Self::DigitsCell(_) => FunctionKind::DigitsCell,
            Self::CaretStyle(_) => FunctionKind::CaretStyle,
            Self::StatusInk(_) => FunctionKind::StatusInk,
            Self::PromptInk(_) => FunctionKind::PromptInk,
            Self::CellShade(_) => FunctionKind::CellShade,
        }
    }
}

/// A function and the failure list its callbacks report to. Native code holds
/// its address as the callback's user pointer, or an instance of it.
pub(crate) struct FnState {
    pub(crate) function: SceneFunction,
    pub(crate) failures: CallbackFailures,
    scratch: String,
}

impl FnState {
    pub(crate) fn new(function: SceneFunction, failures: CallbackFailures) -> Box<Self> {
        Box::new(Self {
            function,
            failures,
            scratch: String::new(),
        })
    }
}

unsafe fn state<'a>(user: *mut c_void) -> &'a mut FnState {
    unsafe { &mut *user.cast::<FnState>() }
}

unsafe extern "C" fn plot_ink(
    user: *mut c_void,
    at: *const raw::ArgandPlotInkAt,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let SceneFunction::PlotInk(ink) = &mut state.function {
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
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let SceneFunction::PlotTurn(rule) = &mut state.function {
            unsafe { *turn = rule(offset)? };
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
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let SceneFunction::DigitsCell(cell) = &mut state.function {
            unsafe { *out = cell(char::from(character as u8), x, y)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn caret_style(
    user: *mut c_void,
    caret: *mut raw::ArgandCaretState,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        if let SceneFunction::CaretStyle(style) = &mut state.function {
            style(unsafe { &mut *caret })?;
        }
        Ok(())
    })
}

unsafe extern "C" fn status_ink(
    user: *mut c_void,
    message: u64,
    cluster: usize,
    cell: raw::ArgandCellPoint,
    now: raw::ArgandTimeUs,
    ink: *mut raw::ArgandTint,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let SceneFunction::StatusInk(function) = &mut state.function {
            unsafe { *ink = function(message, cluster, cell, now, *ink)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn prompt_ink(
    user: *mut c_void,
    cluster: usize,
    now: raw::ArgandTimeUs,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let SceneFunction::PromptInk(function) = &mut state.function {
            unsafe { *color = function(cluster, now, *color)? };
        }
        Ok(())
    })
}

unsafe extern "C" fn cell_shade(
    user: *mut c_void,
    sample: *const raw::ArgandShadeSample,
    out: *mut raw::ArgandShadeCell,
    keep: *mut bool,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let SceneFunction::CellShade(shade) = &mut state.function else {
            return Ok(());
        };
        let (sample, out, keep) = unsafe { (&*sample, &mut *out, &mut *keep) };
        apply_shade(&mut **shade, &mut state.scratch, sample, out, keep)
    })
}
