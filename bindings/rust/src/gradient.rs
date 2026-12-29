//! Gradients in characters: on the ground, on the letters, on both, or finer
//! than a cell.

use crate::{
    raw, status, CallError, CompositeOptions, GradientStop, Label, MountOptions, NativeError, Node,
    Point, Rgba, SampledCell, Size, Tree,
};
use std::ptr;

pub use raw::{ArgandGradientShape as GradientShape, ArgandGradientTarget as GradientTarget};

/// What a terminal shows. The default is a terminal of true color. An empty
/// palette with `raw::ARGAND_DEPTH_PALETTE` is xterm's, with 256 colors.
#[derive(Clone, Debug, Default)]
pub struct TerminalColors {
    pub depth: raw::ArgandColorDepth,
    pub palette: Vec<Rgba>,
    /// What lies beneath a translucent color.
    pub matte: Rgba,
    /// The terminal shows no UTF-8.
    pub ascii: bool,
    pub width: raw::ArgandWidthPolicy,
    /// `raw::ARGAND_GLYPH_SET_HALF_BLOCKS` and `raw::ARGAND_GLYPH_SET_BRAILLE`,
    /// where it has none of those.
    pub lacks: u32,
}

impl TerminalColors {
    /// Borrows the palette.
    pub(crate) fn native(&self) -> raw::ArgandTerminalColors {
        raw::ArgandTerminalColors {
            depth: self.depth,
            palette: raw::ArgandPaletteView {
                colors: self.palette.as_ptr(),
                count: self.palette.len(),
            },
            matte: self.matte,
            ascii: self.ascii,
            width: self.width,
            lacks: self.lacks,
        }
    }
}

/// [`crate::fit_cell`] for the terminal that shows the cell. `cell` is where
/// the cell is, so that the dots which mix two colors of a palette do not line
/// up with those of its neighbors.
pub fn fit_cell_for(
    samples: &[Rgba],
    grid: Size,
    glyphs: u32,
    terminal: &TerminalColors,
    cell: Point,
) -> Result<SampledCell, NativeError> {
    fit_cell_with(
        samples,
        grid,
        &CellFit {
            glyphs,
            terminal: Some(terminal),
            cell,
            ..Default::default()
        },
    )
}

/// What [`fit_cell_with`] may choose from, and how it measures. The default is
/// [`crate::fit_cell`] with the finest sets.
#[derive(Clone, Copy, Debug, Default)]
pub struct CellFit<'a> {
    pub glyphs: u32,
    pub terminal: Option<&'a TerminalColors>,
    /// Where the cell is, as [`fit_cell_for`] takes it.
    pub cell: Point,
    /// What the samples are averaged and compared in: OKLab without one, or
    /// OKLCH, linear sRGB or sRGB.
    pub space: Option<raw::ArgandColorSpace>,
    /// What becomes of a mean in OKLab that lies outside sRGB. Zero clips it.
    pub gamut: raw::ArgandGamutPolicy,
}

/// [`fit_cell_for`] with all there is to say.
pub fn fit_cell_with(
    samples: &[Rgba],
    grid: Size,
    fit: &CellFit<'_>,
) -> Result<SampledCell, NativeError> {
    if samples.len() as u64 != u64::from(grid.columns) * u64::from(grid.rows) {
        return Err(crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT));
    }
    let options = raw::ArgandCellFitOptions {
        glyphs: fit.glyphs,
        terminal: fit.terminal.map(TerminalColors::native).unwrap_or_default(),
        cell: fit.cell,
        set: fit.space.map_or(0, |_| raw::ARGAND_CELL_FIT_SET_SPACE),
        space: fit.space.unwrap_or_default(),
        gamut: fit.gamut,
    };
    let mut out = SampledCell::default();
    status(unsafe { raw::argand_cell_fit_for(samples.as_ptr(), grid, &options, &mut out) })?;
    Ok(out)
}

/// Colors along a line, in order.
#[derive(Clone, Debug, Default)]
pub struct Gradient {
    pub stops: Vec<GradientStop>,
    /// Beyond the ends: hold the last color, start again, or run back.
    pub address: raw::ArgandPaintAddress,
    /// It counts where a [`GradientFill`] has none.
    pub interpolation: raw::ArgandColorInterpolation,
}

impl Gradient {
    /// The colors at equal distances.
    pub fn of(colors: &[Rgba]) -> Self {
        let last = colors.len().saturating_sub(1).max(1) as f64;
        Self {
            stops: colors
                .iter()
                .enumerate()
                .map(|(index, color)| GradientStop::new(index as f64 / last, *color))
                .collect(),
            ..Self::default()
        }
    }

    fn stops(&self) -> Vec<raw::ArgandGradientStop> {
        self.stops
            .iter()
            .map(|stop| raw::ArgandGradientStop {
                position: stop.position,
                color: stop.color,
                from_here: stop.easing,
            })
            .collect()
    }

    fn native(&self, stops: &[raw::ArgandGradientStop]) -> raw::ArgandGradient {
        raw::ArgandGradient {
            stops: stops.as_ptr(),
            count: stops.len(),
            address: self.address,
            interpolation: self.interpolation,
        }
    }
}

/// A gradient over a rectangle of cells. `from` and `to` are in cells from its
/// upper left, `[x, y]`; both zero run from the left edge to the right, or from
/// the center to the middle of the right edge.
#[derive(Clone, Default)]
pub struct GradientFill<'a> {
    pub gradient: Gradient,
    /// `raw::ARGAND_GRADIENT_LINEAR`, `_RADIAL`, `_CONIC` or `_DIAMOND`.
    pub shape: GradientShape,
    pub from: [f64; 2],
    pub to: [f64; 2],
    /// `None` mixes in OKLab and brings colors into the gamut by their chroma.
    pub interpolation: Option<raw::ArgandColorInterpolation>,
    /// `raw::ARGAND_GRADIENT_BACKGROUND`, `_FOREGROUND`, `_BOTH` or `_CELL`.
    pub target: GradientTarget,
    /// CELL: `raw::ARGAND_GLYPH_SET_*`; zero is the glyph style of the tree, or
    /// the finest.
    pub glyphs: u32,
    /// How it lies over what is there; `None` is normal, mixed as the default
    /// of `interpolation`.
    pub composite: Option<CompositeOptions>,
    /// BOTH: another gradient for the ground.
    pub background: Option<Gradient>,
    /// BOTH: how far the ground is ahead of the letters.
    pub offset: f64,
    /// The height of a cell over its width; zero is what the host told, or 2.
    pub aspect: f64,
    /// [`crate::Surface::fill_gradient`]: of what is written; zero leaves each
    /// cell the owner it has.
    pub owner: u64,
    /// CELL: `None` is what the tree was told.
    pub terminal: Option<&'a TerminalColors>,
}

/// A native fill and what it points at. The heap blocks stay where they are
/// when this moves.
pub(crate) struct NativeFill {
    pub(crate) record: raw::ArgandGradientFill,
    _stops: Vec<raw::ArgandGradientStop>,
    _ground: Option<(Vec<raw::ArgandGradientStop>, Box<raw::ArgandGradient>)>,
    _terminal: Option<Box<raw::ArgandTerminalColors>>,
}

impl GradientFill<'_> {
    pub(crate) fn native(&self) -> NativeFill {
        let point = |[x, y]: [f64; 2]| raw::ArgandPoint { x, y };
        let stops = self.gradient.stops();
        let ground = self.background.as_ref().map(|gradient| {
            let stops = gradient.stops();
            let native = Box::new(gradient.native(&stops));
            (stops, native)
        });
        let terminal = self.terminal.map(|colors| Box::new(colors.native()));
        let mut set = 0;
        if self.interpolation.is_some() {
            set |= raw::ARGAND_GRADIENT_SET_INTERPOLATION;
        }
        if self.composite.is_some() {
            set |= raw::ARGAND_GRADIENT_SET_COMPOSITE;
        }
        NativeFill {
            record: raw::ArgandGradientFill {
                gradient: self.gradient.native(&stops),
                shape: self.shape,
                from: point(self.from),
                to: point(self.to),
                interpolation: self.interpolation.unwrap_or_default(),
                target: self.target,
                glyphs: self.glyphs,
                composite: self.composite.unwrap_or_default(),
                background: ground
                    .as_ref()
                    .map_or(ptr::null(), |(_, native)| &**native as *const _),
                offset: self.offset,
                aspect: self.aspect,
                set,
                owner: self.owner,
                terminal: terminal
                    .as_ref()
                    .map_or(ptr::null(), |native| &**native as *const _),
            },
            _stops: stops,
            _ground: ground,
            _terminal: terminal,
        }
    }
}

/// A label whose letters take a gradient, along the text as it is laid out.
/// The target of `ink` is FOREGROUND or zero. `under` is the ground of the
/// whole component, with the target BACKGROUND or CELL.
#[derive(Clone, Default)]
pub struct GradientText<'a> {
    pub label: Label<'a>,
    pub ink: GradientFill<'a>,
    pub under: Option<GradientFill<'a>>,
}

impl GradientText<'_> {
    fn with<T>(&self, call: impl FnOnce(&raw::ArgandGradientTextOptions) -> T) -> T {
        let ink = self.ink.native();
        let under = self.under.as_ref().map(GradientFill::native);
        call(&raw::ArgandGradientTextOptions {
            label: self.label.native(),
            ink: ink.record,
            under: under
                .as_ref()
                .map_or(ptr::null(), |fill| &fill.record as *const _),
        })
    }
}

impl Tree {
    /// Mount a gradient that colors all of its rectangle over what lies
    /// beneath. The stops are copied.
    pub fn mount_gradient_fill(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        fill: &GradientFill<'_>,
    ) -> Result<Node, CallError> {
        let native = fill.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_gradient_fill_mount(tree, parent, mount, &native.record, out)
        })
    }

    pub fn set_gradient_fill(
        &mut self,
        node: &Node,
        fill: &GradientFill<'_>,
    ) -> Result<(), CallError> {
        let native = fill.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_gradient_fill_set(tree, id, &native.record)
        })
    }

    /// Mount a label whose letters take a gradient.
    pub fn mount_gradient_text(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        text: &GradientText<'_>,
    ) -> Result<Node, CallError> {
        text.with(|native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_gradient_text_mount(tree, parent, mount, native, out)
            })
        })
    }

    /// Change all of a gradient text: what is left out of it is gone.
    pub fn set_gradient_text(
        &mut self,
        node: &Node,
        text: &GradientText<'_>,
    ) -> Result<(), CallError> {
        text.with(|native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_gradient_text_set(tree, id, native)
            })
        })
    }

    /// Say what the terminal shows. A gradient with the target CELL chooses its
    /// characters and colors by it; everything else is drawn as in true color,
    /// and the presenter reduces it. A terminal host sets it as it opens.
    pub fn set_terminal_colors(&mut self, colors: &TerminalColors) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_terminal_colors(self.raw(), &colors.native()) })
    }

    /// What was set, the palette without the entries that repeat.
    pub fn terminal_colors(&self) -> Result<TerminalColors, NativeError> {
        let mut out = raw::ArgandTerminalColors::default();
        status(unsafe { raw::argand_tree_terminal_colors(self.raw(), &mut out) })?;
        let palette = if out.palette.count == 0 {
            Vec::new()
        } else {
            // SAFETY: the tree's own palette, which stands until the next set.
            unsafe { std::slice::from_raw_parts(out.palette.colors, out.palette.count) }.to_vec()
        };
        Ok(TerminalColors {
            depth: out.depth,
            palette,
            matte: out.matte,
            ascii: out.ascii,
            width: out.width,
            lacks: out.lacks,
        })
    }
}
