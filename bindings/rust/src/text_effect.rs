//! Text transitions: reveal, hide, scramble, flipboard and per-cluster poses
//! of text laid out in a mounted view, with the pose formula in Rust.

use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::tree::Kept;
use crate::{
    bytes, raw, status, view_str, CallError, CellStyle, MountOptions, NativeError, Node, Tree,
};
use std::ffi::c_void;

pub use raw::{
    ArgandTextEffectSample as TextEffectSample, ArgandTextMotion as TextMotion,
    ArgandTextSlot as TextSlot,
};

/// What a cluster is drawn as. Change the fields from the sample's stock
/// pose; an empty glyph keeps the cluster's own.
#[derive(Clone, Debug, Default)]
pub struct TextPose {
    pub glyph: String,
    pub offset: raw::ArgandPoint,
    pub opacity: f64,
    pub hue_degrees: f64,
    /// Paint `color` instead of the sampled style.
    pub recolor: bool,
    pub color: CellStyle,
}

/// The pose formula: called once per running cluster (every cluster with
/// `transform_all`), including trail samples.
pub type PoseFn = dyn FnMut(&TextEffectSample, &mut TextPose) -> Result<(), NativeError>;
/// The schedule hook: called once per cluster before painting with the stock
/// slot, which it may replace with finite nonnegative values.
pub type ScheduleFn = dyn FnMut(&TextEffectSample, &mut TextSlot) -> Result<(), NativeError>;

fn pose_of(native: &raw::ArgandTextPose) -> TextPose {
    TextPose {
        glyph: unsafe { view_str(native.glyph) }.to_owned(),
        offset: native.offset,
        opacity: native.opacity,
        hue_degrees: native.hue_degrees,
        recolor: native.recolor,
        color: native.color,
    }
}

/// The text of a transition view and how it moves. Native pointer members
/// of `options` (the alphabet, the formulas, the paint spans and paints) are
/// set from the typed members, whatever they hold.
#[derive(Default)]
pub struct TextEffectView<'a> {
    pub options: raw::ArgandTextEffectViewOptions,
    pub text: &'a str,
    /// The alphabet of the scramble and flipboard glyph effects.
    pub alphabet: &'a [&'a str],
    pub transform: Option<Box<PoseFn>>,
    pub schedule: Option<Box<ScheduleFn>>,
}

struct State {
    transform: Option<Box<PoseFn>>,
    schedule: Option<Box<ScheduleFn>>,
    failures: CallbackFailures,
    scratch: String,
}

unsafe extern "C" fn transform_trampoline(
    context: *mut c_void,
    sample: *const raw::ArgandTextEffectSample,
    pose: *mut raw::ArgandTextPose,
) -> raw::ArgandResult {
    let state = unsafe { &mut *context.cast::<State>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let Some(transform) = state.transform.as_mut() else {
            return Ok(());
        };
        let native = unsafe { &mut *pose };
        let original = pose_of(native);
        let mut value = original.clone();
        transform(unsafe { &*sample }, &mut value)?;
        native.offset = value.offset;
        native.opacity = value.opacity;
        native.hue_degrees = value.hue_degrees;
        native.recolor = value.recolor;
        native.color = value.color;
        if value.glyph != original.glyph {
            state.scratch = value.glyph;
            native.glyph = bytes(&state.scratch);
        }
        Ok(())
    })
}

unsafe extern "C" fn schedule_trampoline(
    context: *mut c_void,
    sample: *const raw::ArgandTextEffectSample,
    slot: *mut raw::ArgandTextSlot,
) -> raw::ArgandResult {
    let state = unsafe { &mut *context.cast::<State>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        match state.schedule.as_mut() {
            Some(schedule) => schedule(unsafe { &*sample }, unsafe { &mut *slot }),
            None => Ok(()),
        }
    })
}

impl TextEffectView<'_> {
    fn build(
        self,
        failures: CallbackFailures,
    ) -> (
        raw::ArgandTextEffectViewOptions,
        Vec<raw::ArgandByteView>,
        Box<State>,
    ) {
        let alphabet: Vec<raw::ArgandByteView> = self.alphabet.iter().map(|g| bytes(g)).collect();
        let mut state = Box::new(State {
            transform: self.transform,
            schedule: self.schedule,
            failures,
            scratch: String::new(),
        });
        let user: *mut c_void = std::ptr::from_mut(&mut *state).cast();
        let mut native = self.options;
        native.text = bytes(self.text);
        native.effect.glyphs.alphabet = if alphabet.is_empty() {
            std::ptr::null()
        } else {
            alphabet.as_ptr()
        };
        native.effect.glyphs.count = alphabet.len();
        native.effect.transform = state
            .transform
            .is_some()
            .then_some(transform_trampoline as _);
        native.effect.schedule_hook = state.schedule.is_some().then_some(schedule_trampoline as _);
        native.effect.context = user;
        native.effect.mix.classify = None;
        native.effect.mix.mix = None;
        native.effect.mix.user = std::ptr::null_mut();
        native.paint.spans = std::ptr::null();
        native.paint.count = 0;
        native.paint.base.foreground = std::ptr::null();
        native.paint.base.background = std::ptr::null();
        (native, alphabet, state)
    }
}

impl Tree {
    /// Mount a text transition view. The tree copies the text and alphabet and
    /// keeps the formulas for the life of the node.
    pub fn mount_text_effect_view(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        view: TextEffectView<'_>,
    ) -> Result<Node, CallError> {
        let (native, _alphabet, state) = view.build(self.failures());
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_text_effect_view_mount(tree, parent, mount, &native, out)
        })?;
        self.keep(&node, Kept::Ink, state);
        Ok(node)
    }

    pub fn set_text_effect_view(
        &mut self,
        node: &Node,
        view: TextEffectView<'_>,
    ) -> Result<(), CallError> {
        let (native, _alphabet, state) = view.build(self.failures());
        self.call_with(node, |tree, id| unsafe {
            raw::argand_text_effect_view_set(tree, id, &native)
        })?;
        self.keep(node, Kept::Ink, state);
        Ok(())
    }
}

/// A pose from the stock motion formula: travel, orbit and phase over the
/// cluster's schedule.
pub fn pose_motion(
    sample: &TextEffectSample,
    motion: &TextMotion,
) -> Result<TextPose, NativeError> {
    let mut native = raw::ArgandTextPose::default();
    status(unsafe { raw::argand_text_pose_motion(sample, motion, &mut native) })?;
    Ok(pose_of(&native))
}

/// A pose from smooth or stepped noise over `extent`, redrawn each `interval_us`.
pub fn pose_noise(
    sample: &TextEffectSample,
    extent: raw::ArgandPoint,
    interval_us: u64,
    smooth: bool,
) -> Result<TextPose, NativeError> {
    let mut native = raw::ArgandTextPose::default();
    status(unsafe {
        raw::argand_text_pose_noise(sample, extent, interval_us, smooth, &mut native)
    })?;
    Ok(pose_of(&native))
}
