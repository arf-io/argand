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

/// One leg of a letter's way. The pointer members of `options` are set from
/// the typed members, whatever they hold; so in the types below.
#[derive(Clone, Copy, Default)]
pub struct TextLeg<'a> {
    pub options: raw::ArgandTextLeg,
    pub points: &'a [raw::ArgandTextWaypoint],
    pub glyphs: &'a [&'a str],
    pub colors: &'a [raw::ArgandRgba],
}

/// Letters that leave their place: each sets out from the start in
/// `options`, follows its legs and ends on its own cell.
#[derive(Clone, Copy, Default)]
pub struct TextPath<'a> {
    pub options: raw::ArgandTextPath,
    pub legs: &'a [TextLeg<'a>],
}

/// Sparks thrown where a letter arrives.
#[derive(Clone, Copy, Default)]
pub struct TextSparks<'a> {
    pub options: raw::ArgandTextSparks,
    pub glyphs: &'a [&'a str],
    pub colors: &'a [raw::ArgandRgba],
}

/// Characters that are not in the text: copies on a path of their own or,
/// with `writes`, on the letter that set out last.
#[derive(Clone, Copy, Default)]
pub struct TextExtra<'a> {
    pub options: raw::ArgandTextExtra,
    pub path: TextPath<'a>,
    pub glyphs: &'a [&'a str],
    pub colors: &'a [raw::ArgandRgba],
}

/// The arrays a native record points to while a call runs. What a pushed
/// vector points to stays where it is when the outer vectors grow.
#[derive(Default)]
struct Store {
    views: Vec<Vec<raw::ArgandByteView>>,
    legs: Vec<Vec<raw::ArgandTextLeg>>,
    extras: Vec<raw::ArgandTextExtra>,
}

fn pointer<T>(items: &[T]) -> *const T {
    if items.is_empty() {
        std::ptr::null()
    } else {
        items.as_ptr()
    }
}

impl Store {
    fn views(&mut self, texts: &[&str]) -> *const raw::ArgandByteView {
        self.views
            .push(texts.iter().map(|text| bytes(text)).collect());
        pointer(&self.views[self.views.len() - 1])
    }

    fn path(&mut self, path: &TextPath<'_>) -> raw::ArgandTextPath {
        let legs: Vec<_> = path
            .legs
            .iter()
            .map(|leg| raw::ArgandTextLeg {
                points: pointer(leg.points),
                count: leg.points.len(),
                glyphs: self.views(leg.glyphs),
                glyph_count: leg.glyphs.len(),
                colors: pointer(leg.colors),
                color_count: leg.colors.len(),
                ..leg.options
            })
            .collect();
        self.legs.push(legs);
        raw::ArgandTextPath {
            legs: pointer(&self.legs[self.legs.len() - 1]),
            count: path.legs.len(),
            ..path.options
        }
    }

    fn sparks(&mut self, sparks: &TextSparks<'_>) -> raw::ArgandTextSparks {
        raw::ArgandTextSparks {
            glyphs: self.views(sparks.glyphs),
            glyph_count: sparks.glyphs.len(),
            colors: pointer(sparks.colors),
            color_count: sparks.colors.len(),
            ..sparks.options
        }
    }

    fn extras(&mut self, extras: &[TextExtra<'_>]) -> *const raw::ArgandTextExtra {
        self.extras = extras
            .iter()
            .map(|extra| raw::ArgandTextExtra {
                glyphs: self.views(extra.glyphs),
                glyph_count: extra.glyphs.len(),
                path: self.path(&extra.path),
                colors: pointer(extra.colors),
                color_count: extra.colors.len(),
                ..extra.options
            })
            .collect();
        pointer(&self.extras)
    }
}

/// The text of a transition view and how it moves. Native pointer members
/// of `options` (the alphabet, the formulas, the path, sparks and extras of the
/// effect, the paint spans and paints) are
/// set from the typed members, whatever they hold.
#[derive(Default)]
pub struct TextEffectView<'a> {
    pub options: raw::ArgandTextEffectViewOptions,
    pub text: &'a str,
    /// The alphabet of the scramble and flipboard glyph effects.
    pub alphabet: &'a [&'a str],
    /// The effect's path, sparks and extras. Its light is in `options`.
    pub path: TextPath<'a>,
    pub sparks: TextSparks<'a>,
    pub extras: &'a [TextExtra<'a>],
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
    ) -> (raw::ArgandTextEffectViewOptions, Store, Box<State>) {
        let mut store = Store::default();
        let mut state = Box::new(State {
            transform: self.transform,
            schedule: self.schedule,
            failures,
            scratch: String::new(),
        });
        let user: *mut c_void = std::ptr::from_mut(&mut *state).cast();
        let mut native = self.options;
        native.text = bytes(self.text);
        native.effect.glyphs.alphabet = store.views(self.alphabet);
        native.effect.glyphs.count = self.alphabet.len();
        native.effect.path = store.path(&self.path);
        native.effect.sparks = store.sparks(&self.sparks);
        native.effect.extras = store.extras(self.extras);
        native.effect.extra_count = self.extras.len();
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
        (native, store, state)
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
        let (native, _store, state) = view.build(self.failures());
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
        let (native, _store, state) = view.build(self.failures());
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
