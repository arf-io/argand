use crate::component::{callback, scoped, CallbackFailures, CallbackPhase};
use crate::shade::{shade_trampoline, ShadeState};
use crate::{
    bytes, ensure_abi, raw, status, view_str, CellStyle, CompositeOptions, Glass, GradientFill,
    NativeError, Picture, PicturePaint, Point, Rect, Rgba, ShadeCell, ShadeSample, Size,
};
use std::ffi::c_void;
use std::marker::PhantomData;
use std::mem::MaybeUninit;
use std::ops::{BitOr, BitOrAssign};
use std::ptr::{self, NonNull};

pub use raw::ArgandFrameColor as FrameColor;

/// How the letters of a glyph look, beside its two colors: any of these
/// together, `Letters::BOLD | Letters::UNDERLINE`. A terminal shows those it
/// knows, a window and a page draw them. A mark that is none of these is refused.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Hash)]
pub struct Letters(pub u32);

impl Letters {
    pub const PLAIN: Self = Self(0);
    pub const BOLD: Self = Self(raw::ARGAND_LETTERS_BOLD as u32);
    pub const ITALIC: Self = Self(raw::ARGAND_LETTERS_ITALIC as u32);
    pub const UNDERLINE: Self = Self(raw::ARGAND_LETTERS_UNDERLINE as u32);
    pub const STRIKE: Self = Self(raw::ARGAND_LETTERS_STRIKE as u32);
    pub const ALL: Self = Self(raw::ARGAND_LETTERS_ALL as u32);

    /// Whether all of `other` is among these.
    pub const fn contains(self, other: Self) -> bool {
        self.0 & other.0 == other.0
    }
}

impl BitOr for Letters {
    type Output = Self;

    fn bitor(self, other: Self) -> Self {
        Self(self.0 | other.0)
    }
}

impl BitOrAssign for Letters {
    fn bitor_assign(&mut self, other: Self) {
        self.0 |= other.0;
    }
}

/// A view of the tree's current committed cell frame.
pub struct Frame<'tree> {
    raw: *const raw::ArgandFrame,
    lifetime: PhantomData<&'tree raw::ArgandFrame>,
}

/// A single cell. A wide-glyph continuation refers to the same glyph and lead.
pub struct Cell<'frame> {
    pub glyph: &'frame str,
    pub lead: Point,
    pub columns: u8,
    pub style: raw::ArgandCellStyle,
    pub owner: u64,
    /// The address the glyph leads to, empty for none.
    pub link: &'frame str,
    /// How the glyph's letters look.
    pub letters: Letters,
}

/// Cells side by side that lead to one address.
#[derive(Clone, Debug, PartialEq)]
pub struct LinkRun<'frame> {
    pub at: Point,
    pub columns: u32,
    pub address: &'frame str,
}

impl<'tree> Frame<'tree> {
    pub(crate) unsafe fn from_raw(raw: *const raw::ArgandFrame) -> Self {
        Self {
            raw,
            lifetime: PhantomData,
        }
    }

    pub(crate) fn raw(&self) -> *const raw::ArgandFrame {
        self.raw
    }

    /// For calls of the raw layer, such as `raw::argand_ansi_diff_present`. It is
    /// valid as long as this view.
    pub fn as_ptr(&self) -> *const raw::ArgandFrame {
        self.raw
    }

    pub fn size(&self) -> Size {
        unsafe { raw::argand_frame_size(self.raw) }
    }

    /// The glyphs of every row, left to right. A wide glyph contributes once
    /// at its lead and an empty cell contributes a space.
    pub fn rows(&self) -> Vec<String> {
        let size = self.size();
        (0..size.rows as i32)
            .map(|y| {
                (0..size.columns as i32)
                    .filter_map(|x| {
                        let cell = self.cell(Point { x, y }).ok()?;
                        match (cell.glyph, cell.lead == Point { x, y }) {
                            ("", _) => Some(" ".to_owned()),
                            (glyph, true) => Some(glyph.to_owned()),
                            _ => None,
                        }
                    })
                    .collect()
            })
            .collect()
    }

    /// The background color and owner of one physical cell.
    pub fn background(&self, point: Point) -> Result<(raw::ArgandRgba, u64), NativeError> {
        let mut out = MaybeUninit::uninit();
        status(unsafe { raw::argand_frame_background(self.raw, point, out.as_mut_ptr()) })?;
        let out = unsafe { out.assume_init() };
        Ok((out.color, out.owner))
    }

    pub fn cell(&self, point: Point) -> Result<Cell<'_>, NativeError> {
        let mut cell = MaybeUninit::uninit();
        status(unsafe { raw::argand_frame_cell(self.raw, point, cell.as_mut_ptr()) })?;
        let cell = unsafe { cell.assume_init() };
        let glyph = if cell.glyph.count == 0 {
            ""
        } else {
            let bytes =
                unsafe { std::slice::from_raw_parts(cell.glyph.data.cast(), cell.glyph.count) };
            std::str::from_utf8(bytes).expect("Argand frames contain validated graphemes")
        };
        Ok(Cell {
            glyph,
            lead: cell.lead,
            columns: cell.glyph_columns,
            style: cell.style,
            owner: cell.owner,
            link: unsafe { view_str(cell.link) },
            letters: Letters(cell.letters),
        })
    }

    /// The links of the frame, in reading order. A host that opens an address
    /// should take only the kinds it knows, such as https: a program may link
    /// what somebody else wrote.
    pub fn links(&self) -> Vec<LinkRun<'_>> {
        let mut run = raw::ArgandLinkRun::default();
        let mut out = Vec::new();
        while unsafe { raw::argand_frame_next_link(self.raw, &mut run) } {
            out.push(LinkRun {
                at: run.at,
                columns: run.columns,
                address: unsafe { view_str(run.address) },
            });
        }
        out
    }
}

/// A mutable view of a frame owned elsewhere: an offscreen frame, or the
/// frame a post-process is handed.
pub struct FrameMut<'a> {
    raw: *mut raw::ArgandFrame,
    lifetime: PhantomData<&'a mut raw::ArgandFrame>,
}

impl<'a> FrameMut<'a> {
    /// # Safety
    /// `raw` must be a live frame that stays valid and unaliased for `'a`.
    pub(crate) unsafe fn from_raw(raw: *mut raw::ArgandFrame) -> Self {
        Self {
            raw,
            lifetime: PhantomData,
        }
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandFrame {
        self.raw
    }

    pub fn frame(&self) -> Frame<'_> {
        unsafe { Frame::from_raw(self.raw) }
    }

    pub fn size(&self) -> Size {
        unsafe { raw::argand_frame_size(self.raw) }
    }

    /// Preserve complete glyphs at their existing coordinates.
    pub fn resize(&mut self, size: Size) -> Result<(), NativeError> {
        status(unsafe { raw::argand_frame_resize(self.raw, size) })
    }

    /// What is written from here on leads to an address, until the next call;
    /// an empty one ends it. Printable ASCII without spaces.
    pub fn link(&mut self, address: &str) -> Result<(), NativeError> {
        status(unsafe { raw::argand_frame_link(self.raw, bytes(address)) })
    }

    /// What is written from here on has these letters, until the next call;
    /// [`Letters::PLAIN`] is plain again.
    pub fn letters(&mut self, letters: Letters) -> Result<(), NativeError> {
        status(unsafe { raw::argand_frame_letters(self.raw, letters.0) })
    }

    /// Copy one renderable extended grapheme with the chosen one- or
    /// two-cell footprint. Owner zero means no owner.
    pub fn set_glyph(
        &mut self,
        lead: Point,
        glyph: &str,
        columns: u8,
        style: CellStyle,
        owner: u64,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_frame_set_glyph(self.raw, lead, bytes(glyph), columns, style, owner)
        })
    }

    /// Clear the whole footprint at a lead or continuation.
    pub fn clear_glyph(&mut self, cell: Point) -> Result<(), NativeError> {
        status(unsafe { raw::argand_frame_clear_glyph(self.raw, cell) })
    }

    /// Rewrite the foreground of every glyph and the background of every
    /// cell: palette reduction, tinting, dimming. A failing closure leaves
    /// the frame as it was.
    pub fn map_colors<F>(&mut self, map: F) -> Result<(), NativeError>
    where
        F: FnMut(&FrameColor) -> Result<raw::ArgandRgba, NativeError>,
    {
        let raw_frame = self.raw;
        scoped(CallbackPhase::Frame, |failures| {
            let mut state = ColorMap {
                map,
                failures: failures.clone(),
            };
            unsafe {
                raw::argand_frame_map_colors(
                    raw_frame,
                    Some(color_map::<F>),
                    ptr::from_mut(&mut state).cast(),
                )
            }
        })
    }
}

struct ColorMap<F> {
    map: F,
    failures: CallbackFailures,
}

unsafe extern "C" fn color_map<F>(
    user: *mut c_void,
    color: *const raw::ArgandFrameColor,
    out: *mut raw::ArgandRgba,
) -> raw::ArgandResult
where
    F: FnMut(&FrameColor) -> Result<raw::ArgandRgba, NativeError>,
{
    let state = unsafe { &mut *user.cast::<ColorMap<F>>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Frame, || {
        unsafe { *out = (state.map)(&*color)? };
        Ok(())
    })
}

/// An owned frame outside any tree, for composing and capturing cells.
pub struct OffscreenFrame(NonNull<raw::ArgandFrame>);

impl OffscreenFrame {
    /// Adopt a frame a native call created for the caller.
    pub(crate) fn from_native(frame: *mut raw::ArgandFrame) -> Self {
        Self(NonNull::new(frame).expect("successful frame creation returned no handle"))
    }

    pub fn new(size: Size) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_frame_create(ptr::null(), size, &mut handle) })?;
        Ok(Self(
            NonNull::new(handle).expect("successful frame creation returned no handle"),
        ))
    }

    pub fn frame(&self) -> Frame<'_> {
        unsafe { Frame::from_raw(self.0.as_ptr()) }
    }

    pub fn view(&mut self) -> FrameMut<'_> {
        unsafe { FrameMut::from_raw(self.0.as_ptr()) }
    }
}

impl Drop for OffscreenFrame {
    fn drop(&mut self) {
        unsafe { raw::argand_frame_destroy(self.0.as_ptr()) };
    }
}

/// A glyph a surface write is about to make. Change it, or clear `keep`.
#[derive(Clone, Debug)]
pub struct SurfaceGlyph {
    pub position: Point,
    pub glyph: String,
    pub columns: u8,
    pub style: CellStyle,
    pub owner: u64,
    pub keep: bool,
}

/// A fill a surface write is about to make.
#[derive(Clone, Debug)]
pub struct SurfaceFill {
    pub bounds: Rect,
    pub color: raw::ArgandRgba,
    pub owner: u64,
    pub keep: bool,
}

/// One cell a write is about to change, for a compositor that decides what
/// the cell keeps. Set `glyph` and `style` to what the cell holds afterwards.
#[derive(Clone, Debug)]
pub struct SurfaceBlend {
    pub position: Point,
    pub fill: bool,
    pub beneath_glyph: String,
    pub beneath: CellStyle,
    pub glyph: String,
    pub style: CellStyle,
    pub owner: u64,
}

type TapGlyphFn = dyn FnMut(&mut SurfaceGlyph) -> Result<(), NativeError>;
type TapFillFn = dyn FnMut(&mut SurfaceFill) -> Result<(), NativeError>;
type TapBlendFn = dyn FnMut(&mut SurfaceBlend) -> Result<(), NativeError>;

/// A tap is offered every glyph and fill written through a surface, or
/// through any surface derived from it, before clipping and blending.
/// Positions are relative to `origin`, a frame position.
#[derive(Default)]
pub struct SurfaceTap {
    pub origin: Point,
    glyph: Option<Box<TapGlyphFn>>,
    fill: Option<Box<TapFillFn>>,
    blend: Option<Box<TapBlendFn>>,
}

impl SurfaceTap {
    pub fn new(origin: Point) -> Self {
        Self {
            origin,
            ..Default::default()
        }
    }

    pub fn glyph(
        mut self,
        tap: impl FnMut(&mut SurfaceGlyph) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.glyph = Some(Box::new(tap));
        self
    }

    pub fn fill(
        mut self,
        tap: impl FnMut(&mut SurfaceFill) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.fill = Some(Box::new(tap));
        self
    }

    /// Replaces the stock compositing of every cell a write changes.
    pub fn blend(
        mut self,
        tap: impl FnMut(&mut SurfaceBlend) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.blend = Some(Box::new(tap));
        self
    }
}

struct TapState {
    tap: SurfaceTap,
    native: raw::ArgandSurfaceTap,
    failures: CallbackFailures,
    scratch: String,
}

unsafe fn tap_state<'a>(user: *mut c_void) -> &'a mut TapState {
    unsafe { &mut *user.cast::<TapState>() }
}

unsafe extern "C" fn tap_glyph(
    user: *mut c_void,
    glyph: *mut raw::ArgandPlacedGlyph,
    keep: *mut bool,
) -> raw::ArgandResult {
    let state = unsafe { tap_state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let native = unsafe { &mut *glyph };
        let original = unsafe { view_str(native.glyph) };
        let mut value = SurfaceGlyph {
            position: native.position,
            glyph: original.to_owned(),
            columns: native.columns,
            style: native.style,
            owner: native.owner,
            keep: unsafe { *keep },
        };
        if let Some(tap) = state.tap.glyph.as_mut() {
            tap(&mut value)?;
        }
        native.position = value.position;
        native.columns = value.columns;
        native.style = value.style;
        native.owner = value.owner;
        if value.glyph != original {
            state.scratch = value.glyph;
            native.glyph = bytes(&state.scratch);
        }
        unsafe { *keep = value.keep };
        Ok(())
    })
}

unsafe extern "C" fn tap_fill(
    user: *mut c_void,
    fill: *mut raw::ArgandSurfaceFill,
    keep: *mut bool,
) -> raw::ArgandResult {
    let state = unsafe { tap_state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let native = unsafe { &mut *fill };
        let mut value = SurfaceFill {
            bounds: native.bounds,
            color: native.color,
            owner: native.owner,
            keep: unsafe { *keep },
        };
        if let Some(tap) = state.tap.fill.as_mut() {
            tap(&mut value)?;
        }
        native.bounds = value.bounds;
        native.color = value.color;
        native.owner = value.owner;
        unsafe { *keep = value.keep };
        Ok(())
    })
}

unsafe extern "C" fn tap_blend(
    user: *mut c_void,
    cell: *mut raw::ArgandSurfaceBlend,
) -> raw::ArgandResult {
    let state = unsafe { tap_state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let native = unsafe { &mut *cell };
        let original = unsafe { view_str(native.glyph) };
        let mut value = SurfaceBlend {
            position: native.position,
            fill: native.fill,
            beneath_glyph: unsafe { view_str(native.beneath_glyph) }.to_owned(),
            beneath: native.beneath,
            glyph: original.to_owned(),
            style: native.style,
            owner: native.owner,
        };
        if let Some(tap) = state.tap.blend.as_mut() {
            tap(&mut value)?;
        }
        native.style = value.style;
        native.owner = value.owner;
        if value.glyph != original {
            state.scratch = value.glyph;
            native.glyph = bytes(&state.scratch);
        }
        Ok(())
    })
}

/// A mask of a child surface: a shape over the placed region, or alpha bytes.
#[derive(Clone, Copy, Debug)]
pub enum SurfaceMask<'a> {
    Rectangle(Rect),
    Ellipse(Rect),
    Diamond(Rect),
    RoundedRectangle(Rect, f64),
    /// Row-major alpha over `bounds`, `stride` bytes per row.
    Alpha {
        bounds: Rect,
        stride: usize,
        alpha: &'a [u8],
    },
}

impl SurfaceMask<'_> {
    fn native(&self) -> raw::ArgandSurfaceMask {
        let mut mask = raw::ArgandSurfaceMask::default();
        match *self {
            Self::Rectangle(bounds) => {
                mask.kind = raw::ARGAND_SHAPE_RECTANGLE;
                mask.bounds = bounds;
            }
            Self::Ellipse(bounds) => {
                mask.kind = raw::ARGAND_SHAPE_ELLIPSE;
                mask.bounds = bounds;
            }
            Self::Diamond(bounds) => {
                mask.kind = raw::ARGAND_SHAPE_DIAMOND;
                mask.bounds = bounds;
            }
            Self::RoundedRectangle(bounds, radius) => {
                mask.kind = raw::ARGAND_SHAPE_ROUNDED;
                mask.bounds = bounds;
                mask.radius = radius;
            }
            Self::Alpha {
                bounds,
                stride,
                alpha,
            } => {
                mask.kind = raw::ARGAND_SHAPE_ALPHA;
                mask.bounds = bounds;
                mask.alpha = alpha.as_ptr();
                mask.stride = stride;
                mask.count = alpha.len();
            }
        }
        mask
    }
}

/// A clipped, optionally masked view of a frame. A child borrows its
/// parent, so a parent outlives every view derived from it.
pub struct Surface<'a> {
    // Boxed so that child views keep a stable parent address.
    view: Box<raw::ArgandSurfaceView>,
    tap: Option<Box<TapState>>,
    // The failure list of the tap this view inherited from its parent.
    inherited: Option<CallbackFailures>,
    lifetime: PhantomData<&'a mut raw::ArgandFrame>,
}

impl<'a> Surface<'a> {
    /// The root view of an offscreen frame.
    pub fn root(frame: &'a mut OffscreenFrame) -> Result<Surface<'a>, NativeError> {
        Self::of(frame.view())
    }

    /// The root view of a frame view.
    pub fn of(frame: FrameMut<'a>) -> Result<Surface<'a>, NativeError> {
        let mut view = Box::<raw::ArgandSurfaceView>::default();
        status(unsafe { raw::argand_surface_root(frame.raw, &mut *view) })?;
        Ok(Surface {
            view,
            tap: None,
            inherited: None,
            lifetime: PhantomData,
        })
    }

    /// A child view placed in this view's coordinates, optionally masked.
    pub fn child<'m>(
        &'m self,
        placement: Rect,
        mask: Option<SurfaceMask<'m>>,
    ) -> Result<Surface<'m>, NativeError>
    where
        'a: 'm,
    {
        let mut view = Box::<raw::ArgandSurfaceView>::default();
        let mask = mask.map(|mask| mask.native());
        status(unsafe {
            raw::argand_surface_child(
                &*self.view,
                placement,
                mask.as_ref().map_or(ptr::null(), ptr::from_ref),
                &mut *view,
            )
        })?;
        Ok(Surface {
            view,
            tap: None,
            inherited: self.failures(),
            lifetime: PhantomData,
        })
    }

    fn failures(&self) -> Option<CallbackFailures> {
        self.tap
            .as_ref()
            .map(|state| state.failures.clone())
            .or_else(|| self.inherited.clone())
    }

    /// Install a tap on this view and the views derived from it later.
    pub fn set_tap(&mut self, tap: SurfaceTap) {
        let mut state = Box::new(TapState {
            native: raw::ArgandSurfaceTap::default(),
            failures: CallbackFailures::default(),
            scratch: String::new(),
            tap,
        });
        let user: *mut c_void = ptr::from_mut(&mut *state).cast();
        state.native = raw::ArgandSurfaceTap {
            glyph: state.tap.glyph.is_some().then_some(tap_glyph as _),
            fill: state.tap.fill.is_some().then_some(tap_fill as _),
            blend: state.tap.blend.is_some().then_some(tap_blend as _),
            user,
            origin: state.tap.origin,
        };
        self.view.tap = &state.native;
        self.tap = Some(state);
    }

    fn with_failures(&self, call: impl FnOnce() -> raw::ArgandResult) -> Result<(), NativeError> {
        let failures = self.failures();
        let result = call();
        // A tap that panicked resumes unwinding where the write was made.
        if let Some(failures) = failures {
            let mut failed = std::mem::take(&mut *failures.borrow_mut());
            if let Some(index) = failed.iter().position(|failure| {
                matches!(failure.cause, crate::component::CallbackCause::Panic(_))
            }) {
                if let crate::component::CallbackCause::Panic(panic) =
                    failed.swap_remove(index).cause
                {
                    std::panic::resume_unwind(panic.into_payload());
                }
            }
        }
        status(result)
    }

    pub fn fill(&self, local: Rect, color: raw::ArgandRgba, owner: u64) -> Result<(), NativeError> {
        self.with_failures(|| unsafe { raw::argand_surface_fill(&*self.view, local, color, owner) })
    }

    pub fn glyph(
        &self,
        local: Point,
        glyph: &str,
        columns: u8,
        style: CellStyle,
        owner: u64,
    ) -> Result<(), NativeError> {
        self.with_failures(|| unsafe {
            raw::argand_surface_glyph(&*self.view, local, bytes(glyph), columns, style, owner)
        })
    }

    /// Draw a picture over `bounds`. Where it is clear, what is beneath stays.
    pub fn picture(
        &self,
        bounds: Rect,
        picture: &Picture,
        options: &PicturePaint,
        owner: u64,
    ) -> Result<(), NativeError> {
        self.with_failures(|| unsafe {
            raw::argand_surface_picture(&*self.view, bounds, picture.as_ptr(), options, owner)
        })
    }

    /// Color `bounds` with a gradient. What is refused changes nothing.
    pub fn fill_gradient(&self, bounds: Rect, fill: &GradientFill<'_>) -> Result<(), NativeError> {
        let native = fill.native();
        self.with_failures(|| unsafe {
            raw::argand_surface_fill_gradient(&*self.view, bounds, &native.record)
        })
    }

    /// Lay a pane of glass over `bounds`. With the owner zero each cell keeps
    /// the one it has.
    pub fn glass(&self, bounds: Rect, glass: &Glass, owner: u64) -> Result<(), NativeError> {
        self.with_failures(|| unsafe {
            raw::argand_surface_glass(&*self.view, bounds, &glass.native(), owner)
        })
    }

    /// Lay one color over `bounds` as the options say; `None` is normal, in
    /// linear light.
    pub fn blend_fill(
        &self,
        bounds: Rect,
        color: Rgba,
        options: Option<&CompositeOptions>,
        owner: u64,
    ) -> Result<(), NativeError> {
        let options = options.map_or(std::ptr::null(), std::ptr::from_ref);
        self.with_failures(|| unsafe {
            raw::argand_surface_blend_fill(&*self.view, bounds, color, options, owner)
        })
    }

    /// Lay cells, row by row, over `bounds`. The cell after a wide character
    /// gives only its background.
    pub fn blend_cells(
        &self,
        bounds: Rect,
        cells: &[ShadeCell],
        options: Option<&CompositeOptions>,
        owner: u64,
    ) -> Result<(), NativeError> {
        if cells.len() as u64 != u64::from(bounds.size.columns) * u64::from(bounds.size.rows) {
            return Err(crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT));
        }
        let native: Vec<raw::ArgandShadeCell> = cells
            .iter()
            .map(|cell| raw::ArgandShadeCell {
                glyph: bytes(&cell.glyph),
                columns: cell.columns,
                style: cell.style,
            })
            .collect();
        let options = options.map_or(std::ptr::null(), std::ptr::from_ref);
        self.with_failures(|| unsafe {
            raw::argand_surface_blend_cells(&*self.view, bounds, native.as_ptr(), options, owner)
        })
    }

    /// What is written into the frame from here on leads to an address, until
    /// the next call; an empty one ends it.
    pub fn link(&self, address: &str) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_link(&*self.view, bytes(address)) })
    }

    /// What is written into the frame from here on has these letters, until
    /// the next call; [`Letters::PLAIN`] is plain again.
    pub fn letters(&self, letters: Letters) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_letters(&*self.view, letters.0) })
    }

    pub fn erase_glyph(&self, local: Point) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_erase_glyph(&*self.view, local) })
    }

    /// The effective clip in frame coordinates.
    pub fn clip(&self) -> Result<Rect, NativeError> {
        let mut out = Rect::default();
        status(unsafe { raw::argand_surface_clip(&*self.view, &mut out) })?;
        Ok(out)
    }

    pub fn coverage(&self, local: Point) -> Result<f64, NativeError> {
        let mut out = 0.;
        status(unsafe { raw::argand_surface_coverage(&*self.view, local, &mut out) })?;
        Ok(out)
    }

    /// Rewrite every visible cell of a view-local region from what is
    /// already drawn there, row by row. The region publishes on success.
    pub fn shade<S>(
        &self,
        local: Rect,
        now: u64,
        motion: raw::ArgandMotionPolicy,
        owner: u64,
        shade: S,
    ) -> Result<(), NativeError>
    where
        S: FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError>,
    {
        scoped(CallbackPhase::Hook, |failures| {
            let mut state = ShadeState::new(shade, failures.clone());
            unsafe {
                raw::argand_surface_shade(
                    &*self.view,
                    local,
                    now,
                    motion,
                    Some(shade_trampoline::<S>),
                    ptr::from_mut(&mut state).cast(),
                    owner,
                )
            }
        })
    }
}
