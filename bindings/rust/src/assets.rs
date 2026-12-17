//! Assets: named palettes, cell art, TheDraw fonts, TrueType outline fonts and
//! materials that color a stock component from paint samples.

use crate::tree::Kept;
use crate::{
    bytes, ensure_abi, raw, status, view_str, CallError, Canvas, ColorEffect, CompositeOptions,
    Ink, MountOptions, NativeError, Node, Paint, PaintHandle, Point, Rgba, Size, Tree,
};
use std::ptr::{self, NonNull};

pub use raw::{
    ArgandAnsiArtOptions as AnsiArtOptions, ArgandDrawnCell as ArtCell,
    ArgandOutlineFontMetrics as FontMetrics, ArgandTdfKind as TdfKind,
};

/// "#rrggbb" or "#rgb" in either case, opaque.
pub fn parse_hex_color(text: &str) -> Result<Rgba, NativeError> {
    let mut out = Rgba::default();
    status(unsafe { raw::argand_color_parse_hex(bytes(text), &mut out) })?;
    Ok(out)
}

/// Entry 0..255 of the xterm palette: the 16 VGA colors, the 6x6x6 cube and
/// the 24 grays.
pub fn xterm_color(index: u32) -> Result<Rgba, NativeError> {
    let mut out = Rgba::default();
    status(unsafe { raw::argand_palette_xterm(index, &mut out) })?;
    Ok(out)
}

/// The index of the palette color nearest to `source` by encoded distance,
/// the lowest index winning ties.
pub fn nearest_palette_index(palette: &[Rgba], source: Rgba) -> Result<usize, NativeError> {
    let view = raw::ArgandPaletteView {
        colors: palette.as_ptr(),
        count: palette.len(),
    };
    let mut out = 0;
    status(unsafe { raw::argand_palette_nearest_encoded(view, source, &mut out) })?;
    Ok(out)
}

/// One named palette of a set, with its strings copied out.
#[derive(Clone, Debug, PartialEq)]
pub struct NamedPalette {
    pub id: String,
    pub name: String,
    pub group: String,
    pub note: String,
    /// An absent background or ink has alpha zero.
    pub background: Rgba,
    pub ink: Rgba,
    pub colors: Vec<Rgba>,
}

/// A decoded set of named palettes in the palettes.json format: a JSON
/// array of objects with a string `id`, an array `colors` and optional
/// `background`, `ink`, `name`, `group` and `note`.
pub struct PaletteSet(NonNull<raw::ArgandPaletteSet>);

pub(crate) fn named(native: &raw::ArgandNamedPalette) -> NamedPalette {
    let colors = if native.colors.count == 0 {
        Vec::new()
    } else {
        unsafe { std::slice::from_raw_parts(native.colors.colors, native.colors.count) }.to_vec()
    };
    unsafe {
        NamedPalette {
            id: view_str(native.id).to_owned(),
            name: view_str(native.name).to_owned(),
            group: view_str(native.group).to_owned(),
            note: view_str(native.note).to_owned(),
            background: native.background,
            ink: native.ink,
            colors,
        }
    }
}

impl PaletteSet {
    /// Decode a JSON array of palettes. Malformed JSON, a duplicate member or id,
    /// a wrong type or a color out of range is `ARGAND_RESULT_INVALID_ARGUMENT`;
    /// exceeding a limit is `ARGAND_RESULT_OUT_OF_RANGE`. Zero limits are 4096
    /// palettes of at most 256 colors.
    pub fn from_json(json: &str, max_palettes: u32, max_colors: u32) -> Result<Self, NativeError> {
        ensure_abi()?;
        let limits = raw::ArgandPaletteLimits {
            max_palettes,
            max_colors,
        };
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_palette_set_decode_json(bytes(json), &limits, ptr::null(), &mut handle)
        })?;
        Ok(Self(
            NonNull::new(handle).expect("successful decoding returned no handle"),
        ))
    }

    pub fn len(&self) -> usize {
        unsafe { raw::argand_palette_set_count(self.0.as_ptr()) }
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn entry(&self, index: usize) -> Result<NamedPalette, NativeError> {
        let mut out = raw::ArgandNamedPalette::default();
        status(unsafe { raw::argand_palette_set_entry(self.0.as_ptr(), index, &mut out) })?;
        Ok(named(&out))
    }

    pub fn find(&self, id: &str) -> Result<NamedPalette, NativeError> {
        let mut out = raw::ArgandNamedPalette::default();
        status(unsafe { raw::argand_palette_set_find(self.0.as_ptr(), bytes(id), &mut out) })?;
        Ok(named(&out))
    }
}

impl Drop for PaletteSet {
    fn drop(&mut self) {
        unsafe { raw::argand_palette_set_destroy(self.0.as_ptr()) };
    }
}

/// An owned grid of art cells: a scalar with ink and background.
pub struct CellArt(NonNull<raw::ArgandCellArt>);

impl CellArt {
    /// A grid of transparent cells.
    pub fn new(size: Size) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_cell_art_create(ptr::null(), size, &mut handle) })?;
        Ok(Self::adopt(handle))
    }

    /// Decode ANSI text: SGR colors (16, bright, xterm 256 and 24-bit), CR and
    /// LF; other escapes are discarded. Zero options are unbounded.
    pub fn from_ansi(text: &str, options: AnsiArtOptions) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_cell_art_decode_ansi(bytes(text), &options, ptr::null(), &mut handle)
        })?;
        Ok(Self::adopt(handle))
    }

    /// Cell-art command data: three words per cell,
    /// row-major, each `[scalar, foreground RGB24, background RGB24]`.
    pub fn from_words(words: &[u32], size: Size) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_cell_art_from_words(
                words.as_ptr(),
                words.len(),
                size,
                ptr::null(),
                &mut handle,
            )
        })?;
        Ok(Self::adopt(handle))
    }

    pub(crate) fn adopt(handle: *mut raw::ArgandCellArt) -> Self {
        Self(NonNull::new(handle).expect("successful art creation returned no handle"))
    }

    pub fn size(&self) -> Size {
        self.view().size
    }

    fn view(&self) -> raw::ArgandCellArtView {
        unsafe { raw::argand_cell_art_view(self.0.as_ptr()) }
    }

    /// Every cell, row-major.
    pub fn cells(&self) -> &[ArtCell] {
        let view = self.view();
        let count = view.size.columns as usize * view.size.rows as usize;
        if count == 0 || view.cells.is_null() {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(view.cells, count) }
        }
    }

    pub fn cell(&self, at: Point) -> Option<ArtCell> {
        let size = self.size();
        (at.x >= 0 && at.y >= 0 && (at.x as u32) < size.columns && (at.y as u32) < size.rows)
            .then(|| self.cells()[at.y as usize * size.columns as usize + at.x as usize])
    }

    pub fn set(&mut self, at: Point, cell: ArtCell) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_art_set(self.0.as_ptr(), at, cell) })
    }

    fn options(&self, opacity: f64, mix: raw::ArgandMixRules) -> raw::ArgandCellArtOptions {
        raw::ArgandCellArtOptions {
            art: self.view(),
            opacity,
            mix,
        }
    }
}

impl Drop for CellArt {
    fn drop(&mut self) {
        unsafe { raw::argand_cell_art_destroy(self.0.as_ptr()) };
    }
}

/// Whether a cell can be drawn.
pub fn art_cell_valid(cell: ArtCell) -> bool {
    unsafe { raw::argand_art_cell_valid(cell) }
}

impl Paint<'_> {
    /// Draw art with its upper-left at a component-local cell. Opacity 1
    /// replaces what is beneath; a lower opacity mixes by `mix`.
    pub fn cell_art(
        &mut self,
        at: Point,
        art: &CellArt,
        opacity: f64,
        mix: raw::ArgandMixRules,
    ) -> Result<(), NativeError> {
        let options = art.options(opacity, mix);
        status(unsafe { raw::argand_paint_cell_art(self.native, at, &options) })
    }
}

impl Tree {
    /// Mount a leaf that measures to its art and draws it. The tree copies the cells.
    pub fn mount_cell_art(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        art: &CellArt,
        opacity: f64,
    ) -> Result<Node, CallError> {
        let options = art.options(opacity, raw::ArgandMixRules::default());
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_cell_art_mount(tree, parent, mount, &options, out)
        })
    }

    /// Mount cell art whose mix rules are closures. The tree keeps the handle
    /// for the life of the node.
    pub fn mount_cell_art_with_rules(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        art: &CellArt,
        opacity: f64,
        rules: &crate::MixRulesHandle,
    ) -> Result<Node, CallError> {
        let options = art.options(opacity, rules.rules());
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_cell_art_mount(tree, parent, mount, &options, out)
        })?;
        self.retain(&node, rules.clone());
        Ok(node)
    }

    pub fn update_cell_art(
        &mut self,
        node: &Node,
        art: &CellArt,
        opacity: f64,
    ) -> Result<(), CallError> {
        let options = art.options(opacity, raw::ArgandMixRules::default());
        self.call_with(node, |tree, id| unsafe {
            raw::argand_cell_art_update(tree, id, &options)
        })
    }
}

/// What a TheDraw font reports about itself.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct TdfFontInfo {
    pub name: String,
    /// `raw::ARGAND_TDF_OUTLINE`, `ARGAND_TDF_BLOCK` or `ARGAND_TDF_COLOR`.
    pub kind: TdfKind,
    pub spacing: u8,
    pub height: u8,
    pub glyphs: u32,
}

/// How TheDraw text is rendered.
#[derive(Clone, Debug, Default)]
pub struct TdfTextOptions {
    pub font: usize,
    pub colors: raw::ArgandCellStyle,
    /// Outline fonts: the 18 scalars of the outline set, or `None` for the stock.
    pub outline: Option<[u32; 18]>,
    pub extra_spacing: i32,
    pub space_columns: u32,
    pub transparent_blanks: bool,
    pub ice_colors: bool,
}

/// A decoded TheDraw font file with its fonts.
pub struct TdfFontSet(NonNull<raw::ArgandTdfFontSet>);

impl TdfFontSet {
    pub fn decode(file: &[u8]) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        let view = raw::ArgandByteView {
            data: file.as_ptr().cast(),
            count: file.len(),
        };
        status(unsafe { raw::argand_tdf_decode(view, ptr::null(), &mut handle) })?;
        Ok(Self(
            NonNull::new(handle).expect("successful decoding returned no handle"),
        ))
    }

    pub fn len(&self) -> usize {
        unsafe { raw::argand_tdf_font_count(self.0.as_ptr()) }
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn font(&self, index: usize) -> Result<TdfFontInfo, NativeError> {
        let mut out = raw::ArgandTdfFontInfo::default();
        status(unsafe { raw::argand_tdf_font_info(self.0.as_ptr(), index, &mut out) })?;
        Ok(TdfFontInfo {
            name: unsafe { view_str(out.name) }.to_owned(),
            kind: out.kind,
            spacing: out.spacing,
            height: out.height,
            glyphs: out.glyphs,
        })
    }

    /// Render text into cell art.
    pub fn render(&self, text: &str, options: &TdfTextOptions) -> Result<CellArt, NativeError> {
        let outline = options
            .outline
            .map(|glyphs| raw::ArgandTdfOutlineStyle { glyphs });
        let native = raw::ArgandTdfTextOptions {
            font: options.font,
            colors: options.colors,
            outline: outline.as_ref().map_or(ptr::null(), ptr::from_ref),
            extra_spacing: options.extra_spacing,
            space_columns: options.space_columns,
            transparent_blanks: options.transparent_blanks,
            ice_colors: options.ice_colors,
        };
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_tdf_render(
                self.0.as_ptr(),
                bytes(text),
                &native,
                ptr::null(),
                &mut handle,
            )
        })?;
        Ok(CellArt::adopt(handle))
    }
}

impl Drop for TdfFontSet {
    fn drop(&mut self) {
        unsafe { raw::argand_tdf_destroy(self.0.as_ptr()) };
    }
}

/// The CP437 scalar of a byte.
pub fn cp437_scalar(byte: u8) -> u32 {
    unsafe { raw::argand_cp437_scalar(byte) }
}

/// Options of outline text drawn onto a canvas.
#[derive(Clone, Copy, Debug)]
pub struct OutlineTextOptions {
    /// Em size in samples.
    pub size: f64,
    pub x: f64,
    pub y: f64,
    /// Width over height of a sample.
    pub aspect: f64,
    pub ink: Ink,
    pub threshold: f64,
    pub coverage_alpha: bool,
    pub oversample: u8,
    pub kerning: bool,
    pub tracking: f64,
}

impl OutlineTextOptions {
    fn native(&self) -> raw::ArgandOutlineTextOptions {
        raw::ArgandOutlineTextOptions {
            size: self.size,
            x: self.x,
            y: self.y,
            aspect: self.aspect,
            ink: raw::ArgandCanvasInk {
                color: self.ink.color,
                owner: self.ink.owner,
                composite: self
                    .ink
                    .composite
                    .as_ref()
                    .map_or(ptr::null(), ptr::from_ref),
            },
            threshold: self.threshold,
            coverage_alpha: self.coverage_alpha,
            oversample: self.oversample,
            kerning: self.kerning,
            tracking: self.tracking,
        }
    }
}

/// A decoded TrueType or OpenType (CFF) font.
pub struct OutlineFont(NonNull<raw::ArgandOutlineFont>);

impl OutlineFont {
    pub fn decode(file: &[u8]) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        let view = raw::ArgandByteView {
            data: file.as_ptr().cast(),
            count: file.len(),
        };
        status(unsafe { raw::argand_outline_font_decode(view, ptr::null(), &mut handle) })?;
        Ok(Self(
            NonNull::new(handle).expect("successful decoding returned no handle"),
        ))
    }

    pub fn metrics(&self) -> Result<FontMetrics, NativeError> {
        let mut out = FontMetrics::default();
        status(unsafe { raw::argand_outline_font_metrics(self.0.as_ptr(), &mut out) })?;
        Ok(out)
    }

    /// The glyph index of a scalar; zero when the font has none.
    pub fn glyph(&self, scalar: char) -> Result<u32, NativeError> {
        let mut out = 0;
        status(unsafe {
            raw::argand_outline_font_glyph(self.0.as_ptr(), u32::from(scalar), &mut out)
        })?;
        Ok(out)
    }

    /// The advance of a glyph in font units.
    pub fn advance(&self, glyph: u32) -> Result<i32, NativeError> {
        let mut out = 0;
        status(unsafe { raw::argand_outline_font_advance(self.0.as_ptr(), glyph, &mut out) })?;
        Ok(out)
    }

    pub fn kerning(&self, left: u32, right: u32) -> Result<i32, NativeError> {
        let mut out = 0;
        status(unsafe {
            raw::argand_outline_font_kerning(self.0.as_ptr(), left, right, &mut out)
        })?;
        Ok(out)
    }

    /// Draw text onto a canvas and return the advance in samples.
    pub fn draw(
        &self,
        canvas: &mut Canvas,
        text: &str,
        options: &OutlineTextOptions,
    ) -> Result<f64, NativeError> {
        let mut advance = 0.;
        let native = options.native();
        status(unsafe {
            raw::argand_outline_text_draw(
                self.0.as_ptr(),
                canvas.raw(),
                bytes(text),
                &native,
                &mut advance,
            )
        })?;
        Ok(advance)
    }

    /// The advance of text in samples, without drawing.
    pub fn measure(&self, text: &str, options: &OutlineTextOptions) -> Result<f64, NativeError> {
        let mut advance = 0.;
        let native = options.native();
        status(unsafe {
            raw::argand_outline_text_measure(self.0.as_ptr(), bytes(text), &native, &mut advance)
        })?;
        Ok(advance)
    }
}

impl Drop for OutlineFont {
    fn drop(&mut self) {
        unsafe { raw::argand_outline_font_destroy(self.0.as_ptr()) };
    }
}

/// The state behind a material hook: paints, the composites and effect lists
/// it points at, and the record native code writes.
struct MaterialState {
    _ink: Option<PaintHandle>,
    _fill: Option<PaintHandle>,
    ink_composite: Option<CompositeOptions>,
    fill_composite: Option<CompositeOptions>,
    ink_effects: Vec<ColorEffect>,
    fill_effects: Vec<ColorEffect>,
    hook: raw::ArgandMaterialHook,
}

/// Options of a material that paints a mounted node's colors.
#[derive(Clone, Default)]
pub struct Material {
    /// Recolors every glyph the node writes; `None` leaves glyph ink alone.
    pub ink: Option<PaintHandle>,
    /// Fills the node's area beneath its own output, cell by cell.
    pub fill: Option<PaintHandle>,
    /// Where the node's local (0, 0) lies in the paint's space.
    pub origin: Point,
    /// Sample at cell centers (a half cell added).
    pub centers: bool,
    /// Repaint cadence under full motion; zero is every 20 ms.
    pub repaint_us: u64,
    /// The sample index of both paints.
    pub index: f64,
    /// Glyph number n of the ink samples at `index + index_step * n`, so a
    /// hue or a palette walks along a label's characters.
    pub index_step: f64,
    /// The same for the fill paint, by cell in row order.
    pub fill_index_step: f64,
    /// How the node's glyph ink combines with the cell beneath (blend mode,
    /// operator and space); `None` is normal source-over.
    pub ink_composite: Option<CompositeOptions>,
    /// How the node's fills combine with what lies beneath; a glyph beneath
    /// such a fill shows through the same composite. Not combined with a mix.
    pub fill_composite: Option<CompositeOptions>,
    /// Color effects applied in order to every glyph's ink.
    pub ink_effects: Vec<ColorEffect>,
    /// Color effects applied in order to every fill color.
    pub fill_effects: Vec<ColorEffect>,
}

impl Tree {
    /// Install a material as the paint hook of a node, or clear it with `None`.
    pub fn set_material(
        &mut self,
        node: &Node,
        material: Option<Material>,
    ) -> Result<(), CallError> {
        let Some(material) = material else {
            return self.set_paint_hook(node, None);
        };
        for paint in material.ink.iter().chain(material.fill.iter()) {
            paint.bind_failures(self.failures());
        }
        let mut state = Box::new(MaterialState {
            _ink: material.ink.clone(),
            _fill: material.fill.clone(),
            ink_composite: material.ink_composite,
            fill_composite: material.fill_composite,
            ink_effects: material.ink_effects,
            fill_effects: material.fill_effects,
            hook: raw::ArgandMaterialHook::default(),
        });
        state.hook.ink = material.ink.as_ref().map_or(ptr::null(), PaintHandle::raw);
        state.hook.fill = material.fill.as_ref().map_or(ptr::null(), PaintHandle::raw);
        state.hook.origin = material.origin;
        state.hook.centers = material.centers;
        state.hook.repaint_us = material.repaint_us;
        state.hook.index = material.index;
        state.hook.index_step = material.index_step;
        state.hook.fill_index_step = material.fill_index_step;
        state.hook.ink_composite = state
            .ink_composite
            .as_ref()
            .map_or(ptr::null(), ptr::from_ref);
        state.hook.fill_composite = state
            .fill_composite
            .as_ref()
            .map_or(ptr::null(), ptr::from_ref);
        state.hook.ink_effects = slice_ptr(&state.ink_effects);
        state.hook.ink_effect_count = state.ink_effects.len();
        state.hook.fill_effects = slice_ptr(&state.fill_effects);
        state.hook.fill_effect_count = state.fill_effects.len();
        let hook = unsafe { raw::argand_material_hook(&mut state.hook) };
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_paint_hook(tree, id, &hook)
        })?;
        self.keep(node, Kept::Hook, state);
        Ok(())
    }
}

fn slice_ptr<T>(items: &[T]) -> *const T {
    if items.is_empty() {
        ptr::null()
    } else {
        items.as_ptr()
    }
}
