//! Camera poses, rigs and flight plans, and backdrops: layers painted from
//! fields, stock starfields and twinkling cells as data, and a view that
//! flies a plan. Available with the `spatial` feature.

use crate::component::{callback, resolve, CallbackFailures, CallbackPhase};
use crate::spatial::SpatialCamera;
use crate::tree::Kept;
use crate::twinkle::{CellStars, NativeCellStars, Twinkle};
use crate::Vec3;
use crate::{
    raw, status, CallError, FrameMut, Math, MountOptions, NativeError, Node, Rgba, Size, Tree,
};
use std::cell::RefCell;
use std::ffi::c_void;
use std::ptr;
use std::rc::Rc;

pub use raw::{
    ArgandBackdropSample as BackdropSample, ArgandBackdropView as BackdropRawView,
    ArgandCameraAxis as CameraAxis, ArgandCameraLimits as CameraLimits,
    ArgandCameraPose as CameraPose, ArgandCameraRigInput as CameraRigInput,
    ArgandFlightOrbit as FlightOrbit, ArgandFlightStep as FlightStep, ArgandStarDrift as StarDrift,
};

fn math_ptr(math: Option<&Math>) -> *const raw::ArgandMath {
    math.map_or(ptr::null(), ptr::from_ref)
}

/// `degrees` wrapped into `[-180, 180)`.
pub fn wrap_degrees(degrees: f64) -> f64 {
    unsafe { raw::argand_camera_wrap_degrees(degrees) }
}

impl CameraPose {
    /// The right, up and forward unit vectors of the pose. `math` selects the
    /// elementary functions; `None` is the stock.
    pub fn basis(&self, math: Option<&Math>) -> Result<(Vec3, Vec3, Vec3), NativeError> {
        let (mut right, mut up, mut forward) = Default::default();
        status(unsafe {
            raw::argand_camera_pose_basis(self, math_ptr(math), &mut right, &mut up, &mut forward)
        })?;
        Ok((right, up, forward))
    }

    /// The pose as a spatial camera.
    pub fn to_spatial(&self, math: Option<&Math>) -> Result<SpatialCamera, NativeError> {
        let mut out = SpatialCamera::default();
        status(unsafe { raw::argand_camera_pose_to_spatial(self, math_ptr(math), &mut out) })?;
        Ok(out)
    }

    /// Set the angles that give this pose the `right` and `forward` axes.
    pub fn orient(
        &mut self,
        right: Vec3,
        forward: Vec3,
        math: Option<&Math>,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_camera_pose_orient(self, right, forward, math_ptr(math)) })
    }

    /// Ease toward a target pose over `seconds` at `rate`.
    pub fn damp(
        &self,
        target: &CameraPose,
        rate: f64,
        seconds: f64,
    ) -> Result<CameraPose, NativeError> {
        let mut out = CameraPose::default();
        status(unsafe { raw::argand_camera_pose_damp(self, target, rate, seconds, &mut out) })?;
        Ok(out)
    }

    /// Turn by yaw and pitch degrees, orbiting `turn.target` when `turn.orbit`.
    pub fn turn(
        &mut self,
        turn: &raw::ArgandCameraTurn,
        yaw: f64,
        pitch: f64,
        math: Option<&Math>,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_camera_turn(self, turn, yaw, pitch, math_ptr(math)) })
    }

    /// Move in the pose's local axes, carrying `target` along when given.
    pub fn move_local(
        &mut self,
        local: Vec3,
        target: Option<&mut Vec3>,
        math: Option<&Math>,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_camera_move(
                self,
                local,
                target.map_or(ptr::null_mut(), ptr::from_mut),
                math_ptr(math),
            )
        })
    }

    /// Move toward or away from a target, clamped to a distance range.
    pub fn dolly(
        &mut self,
        target: Vec3,
        units: f64,
        min_distance: f64,
        max_distance: f64,
        math: Option<&Math>,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_camera_dolly(
                self,
                target,
                units,
                min_distance,
                max_distance,
                math_ptr(math),
            )
        })
    }

    /// Frame a set of points in a view of `width` by `height` at a field of
    /// view, returning the target the pose looks at.
    pub fn fit(
        &mut self,
        points: &[Vec3],
        fov_degrees: f64,
        (width, height): (f64, f64),
        padding: f64,
        min_distance: f64,
        math: Option<&Math>,
    ) -> Result<Vec3, NativeError> {
        let fit = raw::ArgandCameraFit {
            points: points.as_ptr(),
            count: points.len(),
            fov_degrees,
            width,
            height,
            padding,
            min_distance,
        };
        let mut target = Vec3::default();
        status(unsafe { raw::argand_camera_fit(self, &fit, &mut target, math_ptr(math)) })?;
        Ok(target)
    }
}

/// A camera rig: orbit, head, dolly, crane, chase or spacecraft input mapping
/// over a body pose.
#[derive(Clone, Copy)]
pub struct CameraRig(raw::ArgandCameraRig);

impl CameraRig {
    /// A rig of `raw::ARGAND_CAMERA_RIG_ORBIT` and the other kinds, initialized for a body.
    pub fn new(kind: raw::ArgandCameraRigKind, body: &CameraPose) -> Result<Self, NativeError> {
        let mut rig = raw::ArgandCameraRig::default();
        status(unsafe { raw::argand_camera_rig_init(kind, body, &mut rig) })?;
        Ok(Self(rig))
    }

    /// The native record, to change its mode, axes, limits and anchor.
    pub fn record(&mut self) -> &mut raw::ArgandCameraRig {
        &mut self.0
    }

    /// Apply input to the body pose by the rig's axes.
    pub fn input(
        &mut self,
        input: &CameraRigInput,
        body: &mut CameraPose,
        math: Option<&Math>,
    ) -> Result<(), NativeError> {
        // A post-process hook of the record is a raw C hook, as set by the caller.
        status(unsafe { raw::argand_camera_rig_input(&mut self.0, input, body, math_ptr(math)) })
    }

    /// The camera the rig composes from a body pose and a target.
    pub fn compose(
        &self,
        body: &CameraPose,
        target: Vec3,
        math: Option<&Math>,
    ) -> Result<CameraPose, NativeError> {
        let mut out = CameraPose::default();
        status(unsafe {
            raw::argand_camera_rig_compose(&self.0, body, target, math_ptr(math), &mut out)
        })?;
        Ok(out)
    }

    /// Place a crane's pivot and boom, updating the body.
    pub fn set_crane(
        &mut self,
        pivot: Vec3,
        boom: Vec3,
        body: &mut CameraPose,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_camera_rig_set_crane(&mut self.0, pivot, boom, body) })
    }

    /// Attach the rig to a target, optionally keeping the current offset.
    pub fn attach(
        &mut self,
        target: Vec3,
        keep_offset: bool,
        body: &mut CameraPose,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_camera_rig_attach(&mut self.0, target, keep_offset, body) })
    }
}

/// A flight plan over steps, a constant cruise or an orbit.
pub struct FlightPlan<'a> {
    /// The native plan; its `steps` pointer is set from `steps`.
    pub plan: raw::ArgandFlightPlan,
    pub steps: &'a [FlightStep],
}

impl FlightPlan<'_> {
    pub fn new(kind: raw::ArgandFlightPlanKind, origin: CameraPose) -> Self {
        Self {
            plan: raw::ArgandFlightPlan {
                kind,
                origin,
                ..Default::default()
            },
            steps: &[],
        }
    }

    fn native(&self) -> raw::ArgandFlightPlan {
        let mut plan = self.plan;
        plan.steps = self.steps.as_ptr();
        plan.step_count = self.steps.len();
        plan
    }

    /// The pose `elapsed_us` into the plan.
    pub fn pose(&self, elapsed_us: u64, math: Option<&Math>) -> Result<CameraPose, NativeError> {
        let plan = self.native();
        let mut out = CameraPose::default();
        status(unsafe { raw::argand_flight_pose(&plan, elapsed_us, math_ptr(math), &mut out) })?;
        Ok(out)
    }

    /// The plan's duration in microseconds.
    pub fn duration(&self) -> Result<u64, NativeError> {
        let plan = self.native();
        let mut out = 0;
        status(unsafe { raw::argand_flight_duration(&plan, &mut out) })?;
        Ok(out)
    }
}

/// Where a backdrop is seen from and how large it is.
#[derive(Clone, Copy, Debug)]
pub struct BackdropView {
    pub size: Size,
    pub time: u64,
    pub background: Rgba,
    pub camera: CameraPose,
    pub fov_degrees: f64,
    pub near_depth: f64,
    pub far_depth: f64,
}

impl BackdropView {
    fn native(&self) -> raw::ArgandBackdropView {
        raw::ArgandBackdropView {
            size: self.size,
            time: self.time,
            background: self.background,
            camera: self.camera,
            fov_degrees: self.fov_degrees,
            near_depth: self.near_depth,
            far_depth: self.far_depth,
            ..Default::default()
        }
    }
}

/// A scalar field over the view: the value at a sample, in cells.
pub type FieldScalarFn = dyn FnMut(&BackdropRawView, BackdropSample) -> Result<f64, NativeError>;
/// The color of a scalar.
pub type FieldColorFn = dyn FnMut(&BackdropRawView, f64) -> Result<Rgba, NativeError>;
/// The raise threshold of dot 0..8 of the cell at (x, y).
pub type FieldThresholdFn = dyn FnMut(i32, i32, u32) -> Result<f64, NativeError>;

/// A field layer: a scalar and its color over the view, reduced to cells by
/// a grid and a sampling rule.
pub struct FieldLayer {
    /// `raw::ARGAND_BACKDROP_SAMPLES`, `ARGAND_BACKDROP_HALF`, `ARGAND_BACKDROP_VERTICAL`,
    /// `ARGAND_BACKDROP_CELL` or `ARGAND_BACKDROP_DITHER`.
    pub grid: raw::ArgandBackdropGrid,
    pub sampling: raw::ArgandSamplingMode,
    pub average: raw::ArgandSampleAverage,
    pub background: Rgba,
    scalar: Box<FieldScalarFn>,
    color: Box<FieldColorFn>,
    threshold: Option<Box<FieldThresholdFn>>,
}

impl FieldLayer {
    pub fn new(
        scalar: impl FnMut(&BackdropRawView, BackdropSample) -> Result<f64, NativeError> + 'static,
        color: impl FnMut(&BackdropRawView, f64) -> Result<Rgba, NativeError> + 'static,
    ) -> Self {
        Self {
            grid: raw::ARGAND_BACKDROP_SAMPLES,
            sampling: raw::ARGAND_SAMPLE_CELL,
            average: raw::ARGAND_AVERAGE_LINEAR,
            background: Rgba::default(),
            scalar: Box::new(scalar),
            color: Box::new(color),
            threshold: None,
        }
    }

    /// The per-dot threshold of the dither and braille grids.
    pub fn threshold(
        mut self,
        threshold: impl FnMut(i32, i32, u32) -> Result<f64, NativeError> + 'static,
    ) -> Self {
        self.threshold = Some(Box::new(threshold));
        self
    }
}

struct FieldState {
    layer: FieldLayer,
    failures: CallbackFailures,
}

unsafe extern "C" fn field_scalar(
    user: *mut c_void,
    view: *const raw::ArgandBackdropView,
    sample: raw::ArgandBackdropSample,
    out: *mut f64,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<FieldState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        unsafe { *out = (state.layer.scalar)(&*view, sample)? };
        Ok(())
    })
}

unsafe extern "C" fn field_color(
    user: *mut c_void,
    view: *const raw::ArgandBackdropView,
    scalar: f64,
    out: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<FieldState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        unsafe { *out = (state.layer.color)(&*view, scalar)? };
        Ok(())
    })
}

unsafe extern "C" fn field_threshold(
    user: *mut c_void,
    x: i32,
    y: i32,
    dot: u32,
    out: *mut f64,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<FieldState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        if let Some(threshold) = state.layer.threshold.as_mut() {
            unsafe { *out = threshold(x, y, dot)? };
        }
        Ok(())
    })
}

/// Render one field layer over a view into a frame of the view's size.
pub fn render_field(
    layer: FieldLayer,
    view: &BackdropView,
    frame: &mut FrameMut<'_>,
) -> Result<(), NativeError> {
    let failures: CallbackFailures = Rc::new(RefCell::new(Vec::new()));
    let mut state = Box::new(FieldState {
        layer,
        failures: failures.clone(),
    });
    let user: *mut c_void = ptr::from_mut(&mut *state).cast();
    let mut native = raw::ArgandBackdropLayer {
        kind: raw::ARGAND_BACKDROP_LAYER_FIELD,
        ..Default::default()
    };
    native.field = raw::ArgandBackdropField {
        scalar: Some(field_scalar),
        color: Some(field_color),
        threshold: state
            .layer
            .threshold
            .is_some()
            .then_some(field_threshold as _),
        contrast: None,
        user,
        grid: state.layer.grid,
        sampling: state.layer.sampling,
        average: state.layer.average,
        background: state.layer.background,
    };
    let view = view.native();
    let result = unsafe { raw::argand_backdrop_render(&native, 1, &view, frame.raw()) };
    resolve(&failures, result)
}

/// The stock star look as data. A star takes `palette[floor(hue * len)]`
/// when a palette is given, else `color` (transparent: a pale white); its
/// alpha fades toward the layer's radius, scaled by its luminance, by `alpha`
/// (zero: 1) and by the twinkle, and as the twinkle rises the color moves
/// toward `peak` (transparent: no change). `glyph` (`None`: U+00B7) is for
/// glyph layers. A nonzero `trail_alpha` draws a trail when the view or the
/// star has a previous position.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct StarStyle {
    pub color: Rgba,
    pub palette: Vec<Rgba>,
    pub peak: Rgba,
    pub glyph: Option<char>,
    pub alpha: f64,
    pub trail_alpha: f64,
    pub twinkle: Twinkle,
    /// Glyph layers: the glyphs of stars whose light reaches 0.45, 0.62 and
    /// 0.8, in place of `glyph` (`None` keeps the glyph below it), so near
    /// bright stars read as larger ones.
    pub glyphs: [Option<char>; 3],
    /// The trail's alpha is `trail_alpha` times the star's light, so near
    /// stars streak and far ones barely do.
    pub trail_by_light: bool,
}

/// A stock starfield with no closures: a lattice or a list of stars drawn as
/// glyphs or dots in a [`StarStyle`], optionally drifting under a still
/// camera. Zero values are stock: a cell size of 10, a radius of 100, one
/// star per cell. The layer's mix rules and dot tag are stock.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct StarLayer {
    /// `raw::ARGAND_STARS_LATTICE` or `ARGAND_STARS_LIST`.
    pub source: raw::ArgandStarSource,
    pub cell_size: f64,
    pub radius: f64,
    pub per_cell: u32,
    pub max_extent: u32,
    /// `raw::ARGAND_STARS_SPHERE` or `ARGAND_STARS_CUBE`.
    pub cull: raw::ArgandStarCull,
    pub mirror_z: bool,
    /// The stars of a list layer.
    pub count: usize,
    /// `raw::ARGAND_STARS_GLYPHS` or `ARGAND_STARS_DOTS`.
    pub output: raw::ArgandStarOutput,
    /// The longest trail in cells (y counted twice); zero: no limit.
    pub trail_limit: f64,
    pub style: StarStyle,
    /// Stars carried along a velocity by the view's time and wrapped around
    /// the camera; `trail_us` reports where each was that much earlier.
    pub drift: StarDrift,
}

impl StarLayer {
    /// A lattice of `per_cell` stars in cells of `cell_size` within `radius`.
    pub fn lattice(cell_size: f64, radius: f64, per_cell: u32) -> Self {
        Self {
            source: raw::ARGAND_STARS_LATTICE,
            cell_size,
            radius,
            per_cell,
            ..Default::default()
        }
    }
}

/// A data-only backdrop layer. Field layers with closures render through
/// [`render_field`]; callback starfields, cell callbacks and paint layers are
/// in `raw`.
#[derive(Clone, Debug, PartialEq)]
pub enum BackdropLayer {
    Stars(StarLayer),
    /// A cell layer drawing stock twinkling cells fixed to the screen.
    Cells(CellStars),
}

/// A view's flight: every render samples the plan at `time - start_us` into
/// the camera, and `exposure_us` earlier into the previous pose (for
/// trails), so a mounted backdrop flies by itself. The plan and its steps are
/// copied, so the record owns everything native code reads.
#[derive(Clone, Debug)]
pub struct BackdropFlight {
    plan: raw::ArgandFlightPlan,
    steps: Vec<FlightStep>,
    pub start_us: u64,
    pub exposure_us: u64,
}

impl BackdropFlight {
    pub fn new(plan: &FlightPlan<'_>, start_us: u64, exposure_us: u64) -> Self {
        Self {
            plan: plan.plan,
            steps: plan.steps.to_vec(),
            start_us,
            exposure_us,
        }
    }
}

/// Layers seen through a view, optionally flying. A zero `repaint_us`
/// repaints a mounted backdrop 30 times a second when the view flies or a
/// layer twinkles or drifts ([`backdrop_animates`]), and otherwise only when
/// the tree repaints it.
#[derive(Clone, Debug)]
pub struct BackdropOptions {
    pub layers: Vec<BackdropLayer>,
    pub view: BackdropView,
    pub flight: Option<BackdropFlight>,
    pub repaint_us: u64,
}

impl BackdropOptions {
    pub fn new(layers: Vec<BackdropLayer>, view: BackdropView) -> Self {
        Self {
            layers,
            view,
            flight: None,
            repaint_us: 0,
        }
    }

    /// Fly `plan` from `start_us` with an exposure of `exposure_us`.
    pub fn flying(mut self, plan: &FlightPlan<'_>, start_us: u64, exposure_us: u64) -> Self {
        self.flight = Some(BackdropFlight::new(plan, start_us, exposure_us));
        self
    }
}

/// The native records of a [`BackdropOptions`] and every array they point
/// at. Vectors keep their heap storage when the record moves, and the plan is
/// boxed, so the pointers stay valid for as long as this lives.
struct NativeBackdrop {
    layers: Vec<raw::ArgandBackdropLayer>,
    options: raw::ArgandBackdropOptions,
    _stars: Vec<NativeCellStars>,
    _palettes: Vec<Vec<Rgba>>,
    _flight: Option<Box<(raw::ArgandFlightPlan, Vec<FlightStep>)>>,
}

impl BackdropOptions {
    fn native(&self) -> NativeBackdrop {
        let mut stars = Vec::new();
        let mut palettes = Vec::new();
        let layers: Vec<raw::ArgandBackdropLayer> = self
            .layers
            .iter()
            .map(|layer| match layer {
                BackdropLayer::Stars(star) => {
                    let palette = star.style.palette.clone();
                    let mut native = raw::ArgandBackdropLayer {
                        kind: raw::ARGAND_BACKDROP_LAYER_STARS,
                        ..Default::default()
                    };
                    native.stars = raw::ArgandStarfield {
                        source: star.source,
                        cell_size: star.cell_size,
                        radius: star.radius,
                        per_cell: star.per_cell,
                        max_extent: star.max_extent,
                        cull: star.cull,
                        mirror_z: star.mirror_z,
                        count: star.count,
                        output: star.output,
                        trail_limit: star.trail_limit,
                        style: raw::ArgandStarStyle {
                            color: star.style.color,
                            palette: if palette.is_empty() {
                                ptr::null()
                            } else {
                                palette.as_ptr()
                            },
                            palette_count: palette.len(),
                            peak: star.style.peak,
                            glyph: star.style.glyph.map_or(0, u32::from),
                            alpha: star.style.alpha,
                            trail_alpha: star.style.trail_alpha,
                            twinkle: star.style.twinkle,
                            glyphs: star.style.glyphs.map(|glyph| glyph.map_or(0, u32::from)),
                            trail_by_light: star.style.trail_by_light,
                        },
                        drift: star.drift,
                        ..Default::default()
                    };
                    palettes.push(palette);
                    native
                }
                BackdropLayer::Cells(cells) => {
                    let sky = cells.native();
                    let mut native = raw::ArgandBackdropLayer {
                        kind: raw::ARGAND_BACKDROP_LAYER_CELLS,
                        ..Default::default()
                    };
                    native.cells.stars = sky.record;
                    stars.push(sky);
                    native
                }
            })
            .collect();
        let flight = self.flight.as_ref().map(|flight| {
            let mut plan = Box::new((flight.plan, flight.steps.clone()));
            plan.0.steps = if plan.1.is_empty() {
                ptr::null()
            } else {
                plan.1.as_ptr()
            };
            plan.0.step_count = plan.1.len();
            plan
        });
        let mut view = self.view.native();
        if let (Some(flight), Some(plan)) = (self.flight.as_ref(), flight.as_ref()) {
            view.flight = &plan.0;
            view.flight_start_us = flight.start_us;
            view.exposure_us = flight.exposure_us;
        }
        let options = raw::ArgandBackdropOptions {
            layers: if layers.is_empty() {
                ptr::null()
            } else {
                layers.as_ptr()
            },
            count: layers.len(),
            view,
            repaint_us: self.repaint_us,
        };
        NativeBackdrop {
            layers,
            options,
            _stars: stars,
            _palettes: palettes,
            _flight: flight,
        }
    }
}

/// Render the layers in order into a frame of the view's size.
pub fn render_backdrop(
    options: &BackdropOptions,
    frame: &mut FrameMut<'_>,
) -> Result<(), NativeError> {
    let native = options.native();
    status(unsafe {
        raw::argand_backdrop_render(
            native.options.layers,
            native.layers.len(),
            &native.options.view,
            frame.raw(),
        )
    })
}

/// Whether a render of these layers under this view changes with time by
/// itself: the view flies, a stock layer twinkles or a starfield drifts.
pub fn backdrop_animates(options: &BackdropOptions) -> bool {
    let native = options.native();
    unsafe {
        raw::argand_backdrop_animates(
            native.options.layers,
            native.layers.len(),
            &native.options.view,
        )
    }
}

impl Tree {
    /// Mount a leaf that renders the layers into its own cells at every
    /// paint, at the tree's time. The tree keeps the palettes, glyph lists
    /// and the flight plan until the node is removed or set again.
    pub fn mount_backdrop(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &BackdropOptions,
    ) -> Result<Node, CallError> {
        let native = Box::new(options.native());
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_backdrop_mount(tree, parent, mount, &native.options, out)
        })?;
        self.keep(&node, Kept::Content, native);
        Ok(node)
    }

    /// Replace every option of a mounted backdrop.
    pub fn set_backdrop(
        &mut self,
        node: &Node,
        options: &BackdropOptions,
    ) -> Result<(), CallError> {
        let native = Box::new(options.native());
        self.call_with(node, |tree, id| unsafe {
            raw::argand_backdrop_set(tree, id, &native.options)
        })?;
        self.keep(node, Kept::Content, native);
        Ok(())
    }
}
