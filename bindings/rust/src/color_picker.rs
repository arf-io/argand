//! The color picker: a color in seven color spaces, chosen by key, press or
//! drag, typed, or taken from a palette or from the colors that go with
//! another. It mounts whole, in one of its forms, or as one piece alone.

use crate::color::stock;
use crate::{
    bytes, raw, status, CallError, Color, Intent, MountOptions, NamedPalette, NativeError, Node,
    PagePalette, Tree,
};
use std::ffi::{c_char, CStr, CString};
use std::ptr;

/// The stock word of a `raw::ARGAND_COLOR_WORD_*`, with its shorter forms after
/// line breaks.
pub fn color_picker_word(word: raw::ArgandColorPickerWord) -> Option<&'static str> {
    stock(unsafe { raw::argand_color_picker_word(word) })
}

/// The default is the whole picker in velvet.
#[derive(Clone, Default)]
pub struct ColorPickerOptions<'a> {
    /// The form, the parts, the spaces and the rest. Its `page`, `palettes`,
    /// `palette_count`, `title` and `words` are set from the members below.
    pub options: raw::ArgandColorPickerOptions,
    /// The colors of the picker itself.
    pub page: Option<&'a PagePalette>,
    /// Palettes of your own, which stand before the others.
    pub palettes: &'a [NamedPalette],
    /// What the color is for, beside the first word of a dialog.
    pub title: &'a str,
    /// Your own in place of the stock words, by `raw::ARGAND_COLOR_WORD_*`.
    pub words: &'a [(raw::ArgandColorPickerWord, &'a str)],
}

/// What the native record points at while a call runs.
#[derive(Default)]
struct Lent {
    page: raw::ArgandPagePalette,
    palettes: Vec<raw::ArgandNamedPalette>,
    texts: Vec<CString>,
    words: Vec<*const c_char>,
}

impl Lent {
    fn text(&mut self, text: &str) -> Result<*const c_char, NativeError> {
        let text = CString::new(text)
            .map_err(|_| crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))?;
        self.texts.push(text);
        Ok(self.texts[self.texts.len() - 1].as_ptr())
    }
}

impl ColorPickerOptions<'_> {
    fn native(&self, lent: &mut Lent) -> Result<raw::ArgandColorPickerOptions, NativeError> {
        let mut options = self.options;
        options.page = match self.page {
            Some(page) => {
                lent.page = page.native();
                &lent.page
            }
            None => ptr::null(),
        };
        lent.palettes = self
            .palettes
            .iter()
            .map(|palette| raw::ArgandNamedPalette {
                id: bytes(&palette.id),
                name: bytes(&palette.name),
                background: palette.background,
                ink: palette.ink,
                colors: raw::ArgandPaletteView {
                    colors: palette.colors.as_ptr(),
                    count: palette.colors.len(),
                },
                ..Default::default()
            })
            .collect();
        options.palettes = lent.palettes.as_ptr();
        options.palette_count = lent.palettes.len();
        options.title = if self.title.is_empty() {
            ptr::null()
        } else {
            lent.text(self.title)?
        };
        options.words = ptr::null();
        if !self.words.is_empty() {
            let mut words = vec![ptr::null(); raw::ARGAND_COLOR_WORDS as usize];
            for &(word, text) in self.words {
                *words
                    .get_mut(word as usize)
                    .ok_or_else(|| crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))? =
                    lent.text(text)?;
            }
            lent.words = words;
            options.words = lent.words.as_ptr();
        }
        Ok(options)
    }
}

/// What a person's change came to.
#[derive(Clone, Debug, PartialEq)]
pub struct ColorPickerEvent {
    /// `raw::ARGAND_COLOR_PICKER_CHANGED`, `KEPT`, `LEFT`, `COPIED` and `GIVEN`,
    /// combined with `|`.
    pub changes: u32,
    pub color: Color,
    /// With `GIVEN`: the palette for the program, by index of those offered.
    pub palette: u32,
    /// With `COPIED`: for the host's clipboard.
    pub text: String,
}

impl ColorPickerEvent {
    pub fn has(&self, change: raw::ArgandColorPickerChange) -> bool {
        self.changes & change as u32 != 0
    }
}

impl Intent<'_> {
    /// Decode the event of a color picker, of the kind `raw::ARGAND_INTENT_COLOR`.
    pub fn color_event(&self) -> Result<ColorPickerEvent, NativeError> {
        let mut out = raw::ArgandColorPickerEvent::default();
        status(unsafe { raw::argand_color_picker_event_decode(self.native(), &mut out) })?;
        Ok(ColorPickerEvent {
            changes: out.changes,
            color: out.color,
            palette: out.palette,
            text: unsafe { CStr::from_ptr(out.text.as_ptr()) }
                .to_string_lossy()
                .into_owned(),
        })
    }
}

impl Tree {
    /// Mount a color picker. The mount copies the options.
    pub fn mount_color_picker(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &ColorPickerOptions<'_>,
        color: Color,
    ) -> Result<Node, CallError> {
        let mut lent = Lent::default();
        let native = options.native(&mut lent)?;
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_color_picker_view_mount(tree, parent, mount, &native, color, out)
        })
    }

    /// Set other options and keep the color and what the person is doing.
    pub fn configure_color_picker(
        &mut self,
        node: &Node,
        options: &ColorPickerOptions<'_>,
    ) -> Result<(), CallError> {
        let mut lent = Lent::default();
        let native = options.native(&mut lent)?;
        self.call_with(node, |tree, id| unsafe {
            raw::argand_color_picker_view_configure(tree, id, &native)
        })
    }

    /// The color in the space it is chosen in.
    pub fn picked_color(&self, node: &Node) -> Result<Color, NativeError> {
        let mut out = Color::default();
        status(unsafe { raw::argand_color_picker_view_get(self.raw(), self.id(node)?, &mut out) })?;
        Ok(out)
    }

    /// Set another color. No intent follows.
    pub fn set_picked_color(&mut self, node: &Node, color: Color) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_color_picker_view_set(tree, id, color)
        })
    }
}
