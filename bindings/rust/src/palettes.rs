//! Palettes as whole pages: the page palettes, the palettes that ship with
//! the SDK, and what changes the colors or the characters of a tree that is
//! already drawn.

use crate::assets::named;
use crate::{
    bytes, ensure_abi, raw, status, CallError, NamedPalette, NativeError, Node, Rgba, Tree,
};
use std::ffi::{c_char, CStr};
use std::ptr::{self, NonNull};
use std::rc::Rc;

const ROLES: usize = raw::ARGAND_PAGE_ROLES as usize;

/// Sixteen colors by `raw::ARGAND_PAGE_*` role, the darkest ground first. The
/// names are empty for one of your own.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct PagePalette {
    pub name: String,
    pub title: String,
    pub subtitle: String,
    pub roles: [Rgba; ROLES],
}

fn words(text: *const c_char) -> String {
    if text.is_null() {
        String::new()
    } else {
        unsafe { CStr::from_ptr(text) }
            .to_string_lossy()
            .into_owned()
    }
}

impl PagePalette {
    fn read(page: &raw::ArgandPagePalette) -> Self {
        Self {
            name: words(page.name),
            title: words(page.title),
            subtitle: words(page.subtitle),
            roles: page.roles,
        }
    }

    /// The roles alone, which is what a picture is drawn with.
    pub(crate) fn native(&self) -> raw::ArgandPagePalette {
        raw::ArgandPagePalette {
            roles: self.roles,
            ..Default::default()
        }
    }

    /// The color of one `raw::ARGAND_PAGE_*` role.
    pub fn role(&self, role: raw::ArgandPageRole) -> Rgba {
        self.roles[role as usize]
    }

    /// A page made of any list of colors. A ground or an ink with alpha zero
    /// is chosen from the list; with both given the list may be empty.
    pub fn make(colors: &[Rgba], ground: Rgba, ink: Rgba) -> Result<Self, NativeError> {
        ensure_abi()?;
        let view = raw::ArgandPaletteView {
            colors: colors.as_ptr(),
            count: colors.len(),
        };
        let mut page = raw::ArgandPagePalette::default();
        status(unsafe { raw::argand_page_palette_make(view, ground, ink, &mut page) })?;
        Ok(Self::read(&page))
    }
}

/// The SDK's own pages, velvet first.
pub fn page_palettes() -> Vec<PagePalette> {
    (0..unsafe { raw::argand_page_palette_count() })
        .filter_map(|index| {
            let mut page = raw::ArgandPagePalette::default();
            let found = unsafe { raw::argand_page_palette_get(index, &mut page) };
            (found == raw::ARGAND_RESULT_OK).then(|| PagePalette::read(&page))
        })
        .collect()
}

/// One of them by name: `"tidal"`.
pub fn page_palette(name: &str) -> Result<PagePalette, NativeError> {
    page_palettes()
        .into_iter()
        .find(|palette| palette.name == name)
        .ok_or_else(|| crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))
}

fn shipped(index: usize) -> Result<NamedPalette, NativeError> {
    let mut entry = raw::ArgandNamedPalette::default();
    status(unsafe { raw::argand_shipped_palette_get(index, &mut entry) })?;
    Ok(named(&entry))
}

/// The named palettes that come with the SDK. `PagePalette::make(&p.colors,
/// p.background, p.ink)` makes a page of one.
pub fn shipped_palettes() -> Result<Vec<NamedPalette>, NativeError> {
    ensure_abi()?;
    (0..unsafe { raw::argand_shipped_palette_count() })
        .map(shipped)
        .collect()
}

/// One of them by its id.
pub fn shipped_palette(id: &str) -> Result<NamedPalette, NativeError> {
    ensure_abi()?;
    let mut index = 0;
    status(unsafe { raw::argand_shipped_palette_find(bytes(id), &mut index) })?;
    shipped(index)
}

struct OwnedMap(NonNull<raw::ArgandColorMap>);

impl Drop for OwnedMap {
    fn drop(&mut self) {
        unsafe { raw::argand_color_map_destroy(self.0.as_ptr()) };
    }
}

/// A map from colors to colors. A pair's own color goes exactly to its
/// partner and every other follows the pairs around it, so gradients and
/// shaded pictures keep their shape. Clones share one map, and a tree that
/// shows through it keeps it.
#[derive(Clone)]
pub struct ColorMap(Rc<OwnedMap>);

impl ColorMap {
    fn adopt(map: *mut raw::ArgandColorMap) -> Self {
        Self(Rc::new(OwnedMap(
            NonNull::new(map).expect("successful creation returned no map"),
        )))
    }

    /// A map of 1 to 256 (from, to) pairs.
    pub fn new(pairs: &[(Rgba, Rgba)]) -> Result<Self, NativeError> {
        ensure_abi()?;
        let pairs: Vec<_> = pairs
            .iter()
            .map(|&(from, to)| raw::ArgandColorPair { from, to })
            .collect();
        let mut map = ptr::null_mut();
        status(unsafe {
            raw::argand_color_map_create(ptr::null(), pairs.as_ptr(), pairs.len(), &mut map)
        })?;
        Ok(Self::adopt(map))
    }

    /// Every role of one page palette to the same role of another.
    pub fn story(from: &PagePalette, to: &PagePalette) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut map = ptr::null_mut();
        status(unsafe {
            raw::argand_color_map_story(ptr::null(), &from.native(), &to.native(), &mut map)
        })?;
        Ok(Self::adopt(map))
    }

    /// The color a color becomes.
    pub fn apply(&self, color: Rgba) -> Rgba {
        unsafe { raw::argand_color_map_apply(self.0 .0.as_ptr(), color) }
    }
}

impl Tree {
    /// Show the whole tree through a map, or as it is drawn with `None`.
    /// `Tree::frame` has the colors the map gives, from the next publish.
    pub fn set_color_map(&mut self, map: Option<&ColorMap>) -> Result<(), CallError> {
        let native = map.map_or(ptr::null_mut(), |map| map.0 .0.as_ptr());
        self.finish(unsafe { raw::argand_tree_set_color_map(self.raw(), native) })?;
        self.color_map = map.cloned();
        Ok(())
    }

    /// Have a node keep its colors under a map, with all that is mounted in
    /// it: a swatch, whose color is what it is there to show.
    pub fn set_own_colors(&mut self, node: &Node, own: bool) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_own_colors(tree, id, own)
        })
    }

    /// Draw every picture of the tree in one `raw::ARGAND_GLYPHS_*` style: 3D
    /// views, simulations, plots, big digits, layers, skies and backgrounds.
    /// `ARGAND_GLYPHS_AS_DRAWN` leaves each its own sampling. The next publish
    /// paints every node once.
    pub fn set_glyph_style(&mut self, style: raw::ArgandGlyphStyle) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_glyph_style(self.raw(), style) })
    }

    pub fn glyph_style(&self) -> raw::ArgandGlyphStyle {
        unsafe { raw::argand_tree_glyph_style(self.raw()) }
    }
}
