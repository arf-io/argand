//! Rust access to the installed Argand component SDK.

#[allow(
    non_camel_case_types,
    non_snake_case,
    non_upper_case_globals,
    unpredictable_function_pointer_comparisons
)]
pub mod raw {
    //! C declarations generated from the selected installed SDK headers.
    include!(concat!(env!("OUT_DIR"), "/raw.rs"));

    /// The installed header's `ARGAND_ABI_VERSION`, which `UINT32_C` hides from bindgen.
    #[allow(clippy::unnecessary_cast)]
    pub const ARGAND_ABI_VERSION: u32 = ARGAND_RUST_HEADER_ABI_VERSION as u32;
}

mod assets;
#[cfg(feature = "spatial")]
mod camera;
mod canvas;
mod cell_layer;
mod clipboard;
mod color;
mod color_picker;
mod component;
mod damage;
mod controls;
mod deposit;
mod diff;
mod fingers;
mod focus;
mod frame;
#[cfg(feature = "gpu")]
mod gpu;
mod glass;
mod gradient;
#[cfg(feature = "spatial")]
mod graph_spatial;
#[cfg(feature = "spatial")]
mod pins;
mod hook;
mod input;
mod keys_down;
mod lanes;
mod layout;
mod markdown;
pub mod math;
mod paint;
mod palettes;
mod particle;
mod picture;
mod plot;
mod presentation;
mod prompt;
mod reading;
mod rows;
mod scene;
mod scene_function;
mod scene_project;
mod shade;
#[cfg(feature = "simulation")]
mod simulation;
#[cfg(feature = "simulation")]
mod simulation_draw;
mod skin;
#[cfg(feature = "spatial")]
mod spatial;
mod text;
mod text_effect;
mod table;
mod terminal;
mod tree;
mod twinkle;

pub use assets::{
    art_cell_valid, cp437_scalar, nearest_palette_index, parse_hex_color, xterm_color,
    AnsiArtOptions, ArtCell, CellArt, FontMetrics, Material, NamedPalette, OutlineFont,
    OutlineTextOptions, PaletteSet, TdfFontInfo, TdfFontSet, TdfKind, TdfTextOptions,
};
#[cfg(feature = "spatial")]
pub use camera::{
    backdrop_animates, render_backdrop, render_field, wrap_degrees, BackdropFlight, BackdropLayer,
    BackdropOptions, BackdropRawView, BackdropSample, BackdropView, CameraAxis, CameraLimits,
    CameraPose, CameraRig, CameraRigInput, FieldColorFn, FieldLayer, FieldScalarFn,
    FieldThresholdFn, FlightOrbit, FlightPlan, FlightStep, StarDrift, StarLayer, StarStyle,
};
pub use damage::{damage_reason_name, Damage, DamageReason};
pub use canvas::{
    cell_shape, fit_cell, parse_glyph_style, sample_cell, sample_cell_rule, BlendFn, Canvas,
    CanvasFragment, CanvasPixel, CanvasRender, CellSamples, CompositeOptions, DepthRule,
    FragmentBlend, Ink, SampleOptions, SampledCell,
};
pub use cell_layer::{CellCompositeOptions, CellLayer, LayerCell, PlacementFn};
pub use color::{
    apply_effects, color_channels, color_contrast, color_effects_valid, color_space_name,
    colors_apart, parse_color, parse_color_effect, parse_color_space, Color, ColorChannel,
    ColorEffect, ColorsApart,
};
pub use color_picker::{color_picker_word, ColorPickerEvent, ColorPickerOptions};
pub use component::{
    CallbackCause, CallbackFailure, CallbackPanic, CallbackPhase, CellStyle, Component,
    Constraints, Event, Layout, Measure, MountOptions, Paint,
};
pub use controls::{
    place, ChoiceEntry, ChoiceOptions, ChoiceState, ControlEvent, CursorOptions, LabelStyle, MenuItem,
    MenuOptions, MenuState, PanelBackground, PanelOptions, ProgressOptions, RuleOptions, ScrollBarOptions,
    SliderChange, SliderOptions, SliderState, SplitMove, SplitOptions, SplitState, TabsOptions, TabsState, AccordionOptions, AccordionState, BreadcrumbOptions, BreadcrumbState, PagesOptions, PagesState, PaletteCommandOptions, PaletteCommandState, Toast, ToastsOptions, ToastsState,
    TooltipOptions, TooltipState, WaitOptions,
};
pub use deposit::{
    deposit_fade, Deposit, DepositOutcome, DepositRules, DepositShape, DepositTile, Deposits,
    Expired, ExpiredFn,
};
pub use diff::{
    diff_style, Diff, DiffEvent, DiffInfo, DiffLine, DiffOptions, DiffSection, DiffShown, DiffState, DiffStyle,
    DiffText, DiffViewOptions,
};
pub use focus::{
    finger_cells, focus_mark, key_hints, FocusOptions, FocusReveal, FocusStop, KeyHint,
};
pub use frame::{
    Cell, Frame, FrameColor, FrameMut, Letters, LinkRun, OffscreenFrame, Surface, SurfaceBlend, SurfaceFill,
    SurfaceGlyph, SurfaceMask, SurfaceTap,
};
#[cfg(feature = "gpu")]
pub use gpu::Gpu;
#[cfg(feature = "spatial")]
pub use graph_spatial::{
    graph_scene_card_size, graph_spatial_layout, GraphSpatialEdge, GraphSpatialLayout,
    GraphSpatialNode, GraphSpatialPlacement, GraphSpatialSummary, PlaceFn,
};
pub use glass::Glass;
pub use gradient::{
    fit_cell_for, fit_cell_with, CellFit, Gradient, GradientFill, GradientShape, GradientTarget,
    GradientText, TerminalColors,
};
pub use fingers::Fingers;
pub use hook::{BlendCell, FillCell, GlyphCell, PaintHook, PaintHookMembers};
pub use clipboard::{clipboard_key, copy_to_terminal};
pub use input::{DispatchError, DispatchPolicy, Input};
pub use keys_down::KeysDown;
pub use lanes::{
    lanes_style, Lane, LaneMark, LanesEvent, LanesOptions, LanesState, LanesStyle, LanesView,
};
pub use layout::{BoxInsets, BoxItem, BoxLayout};
pub use math::{AngleUnit, Math, MathSource};
pub use paint::{
    track_constant, track_sample, Channels, GradientStop, PaintBoundary, PaintContent, PaintField,
    PaintHandle, PaintSample, PaintTrack, SamplerFn,
};
pub use palettes::{
    page_palette, page_palettes, shipped_palette, shipped_palettes, ColorMap, PagePalette,
};
pub use particle::{
    LayerPaint, ParticleClock, ParticleContext, ParticleEmitter, ParticlePrimitive,
    ParticleProgram, ParticleSample, ParticleSink, ParticleState, ParticleTrail, Stepping,
};
pub use markdown::{
    CodeLanguage, CodeOptions, CodeStyle, MarkdownOptions, MarkdownStyle, MarkdownView,
};
pub use picture::{
    picture_cells, sniff_picture, Picture, PictureCrop, PictureError, PictureFit, PictureFormat,
    PictureInfo, PictureLimits, PictureLook, PicturePaint, PicturePlace, PicturePlay,
    PictureReport, PictureView,
};
pub use plot::{
    DigitsCell, DigitsCellFace, DigitsCellFn, DigitsInkFn, DigitsOptions, DigitsSegment, PlotDatum,
    PlotInkAt, PlotInkFn, PlotOptions, PlotTurnFn, SamplePaint,
};
pub use presentation::{
    EventIntent, ModalLayer, Popover, StatusAction, StatusAreaOptions, StatusInkFn, StatusMessage,
    StatusRecord, Tint, WindowChrome, WindowControl,
};
pub use prompt::{
    stock_editor_keys, CaretState, CaretStyleFn, Editor, InputEffect, PromptInkFn,
    PromptLabelStyle, PromptOptions,
};
pub use raw::ArgandRgba as Rgba;
pub use raw::ArgandVec3 as Vec3;
pub use raw::{ArgandAnimationSample as AnimationSample, ArgandTween as Tween};
pub use raw::{ArgandCellPoint as Point, ArgandCellRect as Rect, ArgandCellSize as Size};
pub use rows::{RowCell, RowSource, RowSourceOptions, RowSourceView};
pub use scene::{
    Factory, FactoryShape, Instance, MakeFn, RawNodeId, Scene, SceneApplyFn, SceneArg, SceneArgs,
    SceneCallback, SceneCallbackKind, SceneContext, SceneDispatch, SceneError, SceneFeedOptions,
    SceneFeeds, SceneField, SceneOp, SceneOptions, PackLimits,
};
pub use scene_project::{SceneProject, SceneProjectEvent};
pub use scene_function::{FunctionKind, SceneFunction};
pub use shade::{
    flatten_glyph, mix_rgba, mix_rules_valid, GlyphInk, MixRules, MixRulesHandle, SampleFn,
    ShadeCell, ShadeFn, ShadeSample, GlyphStyle, SubcellPaint, ThresholdFn,
};
#[cfg(feature = "simulation")]
pub use simulation::{
    SimBody, SimCamera, SimEmitter, SimFloor, SimFlow, SimParticle, SimRate, SimSink, SimSurface,
    SimThickness, SimTriangle, SimulationRef, SimulationScene, SimulationView,
};
#[cfg(feature = "simulation")]
pub use simulation_draw::{
    angular_wave_sample, AngularWave, FloatSphere, FloatSphereOptions, FoamCell, FoamOptions,
    Point2, SurfaceResponse, SurfaceResponseOptions, SurfaceResponseShade, WaterSurfacePoint,
    WaveSample,
};
pub use reading::{role_name, Reading, ReadingItem};
pub use skin::{
    BorderGlyphs, ControlMarks, ControlStyle, Glyph, GlyphPattern, GlyphRamp, Mark,
};
#[cfg(feature = "spatial")]
pub use pins::{Pin, PinReport, PinsOptions};
#[cfg(feature = "spatial")]
pub use spatial::{
    rasterize, FragmentShadeFn, Lines, MeshData, MeshInstance, ModelView, Points, RasterOptions,
    ScopedFragmentShade, SpatialCamera, SpatialCellHit, SpatialFace, SpatialFragment, SpatialLight,
    SpatialMesh, SpatialObjOptions, SpatialProjection, SpatialRaster, SpatialRasterSample, SpatialTransform,
    SpatialVertex, Texture,
};
pub use text::{Cluster, Text};
pub use text_effect::{
    pose_motion, pose_noise, PoseFn, ScheduleFn, TextEffectSample, TextEffectView, TextExtra,
    TextLeg, TextMotion, TextPath, TextPose, TextSlot, TextSparks,
};
pub use table::{
    TableColumn, TableEvent, TableOptions, TablePage, TableSort, TableState, TableStateMark,
    TableView,
};
pub use terminal::{
    Terminal, TerminalCell, TerminalColorScheme, TerminalInfo, TerminalLine, TerminalOptions,
    TerminalRange, TerminalShown, TerminalViewOptions,
};
pub use tree::{CallError, Dispatch, Geometry, Intent, Label, Node, Tree};
pub use twinkle::{twinkle_level, CellStar, CellStars, Twinkle};

use std::ffi::CStr;
use std::fmt;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct NativeError {
    code: u32,
}

impl NativeError {
    pub fn from_code(code: u32) -> Option<Self> {
        (code != 0).then_some(Self { code })
    }
    pub fn code(self) -> u32 {
        self.code
    }

    pub fn name(self) -> Option<&'static str> {
        let code = i32::try_from(self.code).ok()?;
        let name = unsafe { raw::argand_result_name(code) };
        if name.is_null() {
            None
        } else {
            unsafe { CStr::from_ptr(name) }.to_str().ok()
        }
    }
}

impl fmt::Display for NativeError {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self.name() {
            Some(name) => write!(out, "{name} ({})", self.code),
            None => write!(out, "unknown Argand result {}", self.code),
        }
    }
}

impl std::error::Error for NativeError {}

pub(crate) fn status(code: raw::ArgandResult) -> Result<(), NativeError> {
    if code == raw::ARGAND_RESULT_OK {
        Ok(())
    } else {
        Err(native_error(code))
    }
}

// Native C enum signedness follows the selected toolchain.
#[allow(clippy::unnecessary_cast)]
pub(crate) fn native_error(code: raw::ArgandResult) -> NativeError {
    debug_assert_ne!(code, raw::ARGAND_RESULT_OK);
    NativeError { code: code as u32 }
}

pub(crate) fn ensure_abi() -> Result<(), NativeError> {
    if abi_version() == ABI_VERSION {
        Ok(())
    } else {
        status(raw::ARGAND_RESULT_UNSUPPORTED_CAPABILITY)
    }
}

pub const ABI_VERSION: u32 = raw::ARGAND_ABI_VERSION;

pub fn abi_version() -> u32 {
    unsafe { raw::argand_abi_version() }
}

pub fn unicode_version() -> &'static str {
    unsafe { CStr::from_ptr(raw::argand_unicode_version()) }
        .to_str()
        .expect("Argand's Unicode version is ASCII")
}

/// Sample a scalar tween at caller-owned local time in microseconds.
///
/// Configure easing and repeat with the corresponding `raw::ARGAND_*` constants.
/// The sample owns its value, progress, iteration, phase and direction.
pub fn sample_tween(tween: &Tween, elapsed_us: u64) -> Result<AnimationSample, NativeError> {
    ensure_abi()?;
    let mut sample = std::mem::MaybeUninit::uninit();
    status(unsafe { raw::argand_tween_sample(tween, elapsed_us, sample.as_mut_ptr()) })?;
    Ok(unsafe { sample.assume_init() })
}

/// Read a counted native view as UTF-8; an unusable view reads as empty.
///
/// # Safety
/// A nonzero view must point at `count` readable bytes for `'a`.
pub(crate) unsafe fn view_str<'a>(view: raw::ArgandByteView) -> &'a str {
    if view.count == 0 || view.data.is_null() {
        return "";
    }
    std::str::from_utf8(unsafe { std::slice::from_raw_parts(view.data.cast(), view.count) })
        .unwrap_or("")
}

pub(crate) fn bytes(text: &str) -> raw::ArgandByteView {
    raw::ArgandByteView {
        data: text.as_ptr().cast(),
        count: text.len(),
    }
}

impl Rgba {
    /// Straight RGBA in byte order.
    pub const fn new(red: u8, green: u8, blue: u8, alpha: u8) -> Self {
        Self {
            red,
            green,
            blue,
            alpha,
        }
    }

    /// An opaque color.
    pub const fn opaque(red: u8, green: u8, blue: u8) -> Self {
        Self::new(red, green, blue, 255)
    }
}
