//! The subcell canvas: 2 by 4 samples per cell, depth-tested fragments, and
//! the sampler that reduces a tile to one cell.

use crate::component::{callback, scoped, CallbackFailures, CallbackPhase};
use crate::{ensure_abi, raw, status, NativeError, OffscreenFrame, Point, Rgba, Size};
use std::ffi::c_void;
use std::ptr::{self, NonNull};

pub use raw::{
    ArgandCanvasPixel as CanvasPixel, ArgandCanvasRender as CanvasRender,
    ArgandCellSamples as CellSamples, ArgandCompositeOptions as CompositeOptions,
    ArgandFragmentBlend as FragmentBlend, ArgandSampleOptions as SampleOptions,
    ArgandSampledCell as SampledCell,
};

impl SampledCell {
    pub fn glyph(&self) -> &str {
        let bytes = unsafe { std::slice::from_raw_parts(self.glyph.as_ptr().cast::<u8>(), 4) };
        std::str::from_utf8(&bytes[..self.glyph_size.min(4)]).unwrap_or("")
    }
}

/// Reduce one 2 by 4 tile of samples to a cell, with the stock rule or any
/// sampler option (mode and average).
pub fn sample_cell(
    samples: &CellSamples,
    options: SampleOptions,
) -> Result<SampledCell, NativeError> {
    let mut out = SampledCell::default();
    status(unsafe { raw::argand_cell_sample_with(samples, options, &mut out) })?;
    Ok(out)
}

/// The same with a cell rule for tiles with geometric coverage.
pub fn sample_cell_rule(
    samples: &CellSamples,
    options: SampleOptions,
    rule: raw::ArgandCellRule,
) -> Result<SampledCell, NativeError> {
    let mut out = SampledCell::default();
    status(unsafe { raw::argand_cell_sample_rule(samples, options, rule, &mut out) })?;
    Ok(out)
}

/// The character and the two colors closest to the samples of a cell, row by
/// row from the upper left on a grid of 2 x 2, 2 x 3, 2 x 4 or 4 x 8.
/// `glyphs` combines `raw::ARGAND_CELL_GLYPHS_*`; zero is every set but the
/// octants, which many fonts lack.
pub fn fit_cell(samples: &[Rgba], grid: Size, glyphs: u32) -> Result<SampledCell, NativeError> {
    if samples.len() as u64 != u64::from(grid.columns) * u64::from(grid.rows) {
        return Err(crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT));
    }
    let mut out = SampledCell::default();
    status(unsafe { raw::argand_cell_fit(samples.as_ptr(), grid, glyphs, &mut out) })?;
    Ok(out)
}

/// How much of each pixel of a cell a character covers, row by row from the
/// upper left, 0 for none and 255 for all: lines, blocks, shades, dots,
/// sextants, octants and wedges, which are geometry and no letters. For a host
/// that draws its own cells. `None` for a character that a font draws. Give one
/// that is two columns wide the width of both.
pub fn cell_shape(
    character: char,
    width: u32,
    height: u32,
) -> Result<Option<Vec<u8>>, NativeError> {
    let mut drawn = false;
    let scalar = u32::from(character);
    status(unsafe {
        raw::argand_cell_shape(scalar, width, height, ptr::null_mut(), 0, &mut drawn)
    })?;
    if !drawn {
        return Ok(None);
    }
    let mut coverage = vec![0; width as usize * height as usize];
    status(unsafe {
        raw::argand_cell_shape(
            scalar,
            width,
            height,
            coverage.as_mut_ptr(),
            coverage.len(),
            &mut drawn,
        )
    })?;
    Ok(Some(coverage))
}

/// The glyph style of a name such as `"braille"`: as-drawn, cell, half-block, quadrant, sextant, octant, wedge,
/// braille, finest, shapes, glow, shades, shapes-sextants, hybrid, half-columns, samples or dither.
pub fn parse_glyph_style(name: &str) -> Result<raw::ArgandGlyphStyle, NativeError> {
    let name = std::ffi::CString::new(name)
        .map_err(|_| crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))?;
    let mut out = 0;
    status(unsafe { raw::argand_glyph_style_parse(name.as_ptr(), &mut out) })?;
    Ok(out)
}

/// The ink of a drawing primitive.
#[derive(Clone, Copy, Debug, Default)]
pub struct Ink {
    pub color: Rgba,
    pub owner: u64,
    /// Compositing of the ink over the sample; `None` is normal source-over.
    pub composite: Option<CompositeOptions>,
}

impl Ink {
    pub fn new(color: Rgba) -> Self {
        Self {
            color,
            ..Default::default()
        }
    }

    fn native(&self) -> raw::ArgandCanvasInk {
        raw::ArgandCanvasInk {
            color: self.color,
            owner: self.owner,
            composite: self.composite.as_ref().map_or(ptr::null(), ptr::from_ref),
        }
    }
}

/// One fragment drawn through the depth test.
#[derive(Clone, Copy, Debug, Default)]
pub struct CanvasFragment {
    pub sample: Point,
    /// Any finite number; the rule decides which direction is nearer.
    pub depth: f64,
    pub ink: Ink,
    /// A numerator over the rule's `opacity_scale`; ignored without a scale.
    pub opacity: u32,
}

/// How a passing fragment joins the color beneath it, and which fragments
/// pass. The zero rule passes nearer-is-smaller fragments, composites by ink
/// alpha and always writes depth.
#[derive(Default)]
pub struct DepthRule {
    /// `raw::ARGAND_DEPTH_LESS` and the rest.
    pub compare: raw::ArgandDepthCompare,
    /// `raw::ARGAND_MIX_ROUND_STOCK` sends the ink through its compositor.
    pub mix: raw::ArgandMixRounding,
    /// Zero ignores the fragment opacity (fully opaque).
    pub opacity_scale: u32,
    /// A passing fragment stores its depth only at this opacity or above.
    pub write_threshold: u32,
    /// Replaces the mix: returns the new sample color.
    pub blend: Option<Box<BlendFn>>,
}

/// Returns the new sample color of a passing fragment.
pub type BlendFn = dyn FnMut(&FragmentBlend) -> Result<Rgba, NativeError>;

struct BlendState<'a> {
    blend: &'a mut BlendFn,
    failures: CallbackFailures,
}

unsafe extern "C" fn blend_trampoline(
    user: *mut c_void,
    fragment: *const raw::ArgandFragmentBlend,
    out: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<BlendState<'_>>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        unsafe { *out = (state.blend)(&*fragment)? };
        Ok(())
    })
}

/// An owned canvas of signed sample-grid positions.
pub struct Canvas(NonNull<raw::ArgandCanvas>);

impl Canvas {
    /// A canvas of `samples` samples; each cell encodes a 2 by 4 tile.
    pub fn new(samples: Size) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_canvas_create(ptr::null(), samples, &mut handle) })?;
        Ok(Self(
            NonNull::new(handle).expect("successful canvas creation returned no handle"),
        ))
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandCanvas {
        self.0.as_ptr()
    }

    pub fn size(&self) -> Size {
        unsafe { raw::argand_canvas_size(self.raw()) }
    }

    pub fn clear(&mut self, background: Rgba) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_clear(self.raw(), background) })
    }

    pub fn pixel(&self, sample: Point) -> Result<CanvasPixel, NativeError> {
        let mut out = CanvasPixel::default();
        status(unsafe { raw::argand_canvas_pixel(self.raw(), sample, &mut out) })?;
        Ok(out)
    }

    pub fn point(&mut self, point: Point, ink: Ink) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_point(self.raw(), point, ink.native()) })
    }

    /// A line including its endpoints, by the stock rounded rule.
    pub fn line(&mut self, a: Point, b: Point, ink: Ink) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_line(self.raw(), a, b, ink.native()) })
    }

    /// A line by `raw::ARGAND_LINE_ROUNDED`, `ARGAND_LINE_BRESENHAM` or
    /// `ARGAND_LINE_CUT_BRESENHAM`.
    pub fn line_with(
        &mut self,
        a: Point,
        b: Point,
        ink: Ink,
        rule: raw::ArgandLineRule,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_line_with(self.raw(), a, b, ink.native(), rule) })
    }

    pub fn triangle(&mut self, a: Point, b: Point, c: Point, ink: Ink) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_triangle(self.raw(), a, b, c, ink.native()) })
    }

    pub fn fill(&mut self, rect: raw::ArgandCellRect, ink: Ink) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_fill(self.raw(), rect, ink.native()) })
    }

    pub fn border(&mut self, rect: raw::ArgandCellRect, ink: Ink) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_border(self.raw(), rect, ink.native()) })
    }

    /// Allocate the depth plane if needed and set every sample to `depth`.
    pub fn depth_clear(&mut self, depth: f64) -> Result<(), NativeError> {
        status(unsafe { raw::argand_canvas_depth_clear(self.raw(), depth) })
    }

    /// The depth of one sample; `ARGAND_RESULT_WRONG_PHASE` before the plane exists.
    pub fn depth(&self, sample: Point) -> Result<f64, NativeError> {
        let mut out = 0.;
        status(unsafe { raw::argand_canvas_depth(self.raw(), sample, &mut out) })?;
        Ok(out)
    }

    /// Draw one fragment through a depth test, a mix and a conditional depth
    /// write. Returns whether it passed and drew. Samples outside the canvas
    /// are skipped. A panic in the blend closure resumes unwinding here.
    pub fn fragment(
        &mut self,
        rule: Option<&mut DepthRule>,
        fragment: CanvasFragment,
    ) -> Result<bool, NativeError> {
        let mut drawn = false;
        let canvas = self.raw();
        let native_fragment = raw::ArgandCanvasFragment {
            sample: fragment.sample,
            depth: fragment.depth,
            ink: fragment.ink.native(),
            opacity: fragment.opacity,
        };
        let Some(rule) = rule else {
            status(unsafe {
                raw::argand_canvas_fragment(canvas, ptr::null(), native_fragment, &mut drawn)
            })?;
            return Ok(drawn);
        };
        scoped(CallbackPhase::Hook, |failures| {
            let mut native = raw::ArgandDepthRule {
                compare: rule.compare,
                mix: rule.mix,
                opacity_scale: rule.opacity_scale,
                write_threshold: rule.write_threshold,
                ..Default::default()
            };
            let mut state = rule.blend.as_mut().map(|blend| BlendState {
                blend: &mut **blend,
                failures: failures.clone(),
            });
            if let Some(state) = state.as_mut() {
                native.blend = Some(blend_trampoline);
                native.user = ptr::from_mut(state).cast();
            }
            unsafe { raw::argand_canvas_fragment(canvas, &native, native_fragment, &mut drawn) }
        })?;
        Ok(drawn)
    }

    /// Render into a frame by sampling mode, with the stock average.
    pub fn render(&self, mode: raw::ArgandGlyphStyle) -> Result<OffscreenFrame, NativeError> {
        let mut out = ptr::null_mut();
        status(unsafe { raw::argand_canvas_render(self.raw(), mode, ptr::null(), &mut out) })?;
        Ok(OffscreenFrame::from_native(out))
    }

    /// Render with sampler options and a coverage rule.
    pub fn render_with(&self, options: CanvasRender) -> Result<OffscreenFrame, NativeError> {
        let mut out = ptr::null_mut();
        status(unsafe {
            raw::argand_canvas_render_with(self.raw(), options, ptr::null(), &mut out)
        })?;
        Ok(OffscreenFrame::from_native(out))
    }

    /// Reduce the tile of one cell without building a frame.
    pub fn cell(&self, cell: Point, options: CanvasRender) -> Result<SampledCell, NativeError> {
        let mut out = SampledCell::default();
        status(unsafe { raw::argand_canvas_cell(self.raw(), cell, options, &mut out) })?;
        Ok(out)
    }
}

impl Drop for Canvas {
    fn drop(&mut self) {
        unsafe { raw::argand_canvas_destroy(self.raw()) };
    }
}
