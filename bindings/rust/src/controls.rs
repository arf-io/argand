//! Typed mounts of the stock widgets and controls: label, panel, rule,
//! cursor, wait, progress, scrollbar, buttons, items, checkboxes and choices.
//!
//! Mounts and setters copy the options they are given, so borrowed text and
//! arrays only need to live for the call. Options that carry a Rust closure
//! hand it to the tree, which keeps it for the life of the node.

use crate::shade::{shade_trampoline, ShadeFn, ShadeState, SubcellPaint, SubcellState};
use crate::tree::Kept;
use crate::{
    bytes, raw, status, BorderGlyphs, CallError, CellStyle, ControlStyle, GlyphPattern, GlyphRamp, Intent,
    MountOptions, NativeError, Node, ShadeCell, ShadeSample, Tree,
};
use std::ffi::c_void;

pub use raw::{
    ArgandControlEvent as ControlEvent, ArgandCursorOptions as CursorOptions,
    ArgandLabelStyle as LabelStyle, ArgandScrollBarOptions as ScrollBarOptions,
};

/// A panel background drawn over the fill and beneath the frame. The shade
/// sees every cell already drawn under the panel.
pub enum PanelBackground {
    /// A closure that rewrites each cell. Animate it with a paint hook's
    /// `repaint_every`.
    Shade(Box<ShadeFn>),
    /// A field sampled at fixed points inside each cell.
    Subcells(SubcellPaint),
}

impl PanelBackground {
    pub fn shade(
        shade: impl FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError> + 'static,
    ) -> Self {
        Self::Shade(Box::new(shade))
    }
}

/// Options of a stock panel.
#[derive(Default)]
pub struct PanelOptions<'a> {
    pub fill: raw::ArgandRgba,
    pub padding: raw::ArgandBoxInsets,
    pub framed: bool,
    /// ASCII frame strokes instead of light square ones.
    pub ascii: bool,
    pub border: CellStyle,
    pub title: &'a str,
    pub title_style: raw::ArgandLabelStyle,
    /// An optional child-local shape, as row spans.
    pub body_mask: Option<&'a [raw::ArgandRowSpan]>,
    /// Frame strokes; an empty one selects the stock stroke.
    pub glyphs: BorderGlyphs,
    pub background: Option<PanelBackground>,
    /// Columns from the frame's left edge to the title; zero is one.
    pub title_inset: u32,
}

/// What a panel keeps for its background shade.
pub(crate) enum BackgroundState {
    Shade(Box<ShadeState<Box<ShadeFn>>>),
    Subcells(Box<SubcellState>),
}

impl PanelOptions<'_> {
    /// Build the native record. The returned state keeps the background alive.
    pub(crate) fn native(
        self,
        failures: crate::component::CallbackFailures,
    ) -> (
        raw::ArgandPanelOptions,
        Option<BackgroundState>,
        Option<raw::ArgandClipMask>,
    ) {
        let mask = self.body_mask.map(|spans| raw::ArgandClipMask {
            spans: spans.as_ptr(),
            count: spans.len(),
        });
        let mut state = self.background.map(|background| match background {
            PanelBackground::Shade(shade) => {
                BackgroundState::Shade(Box::new(ShadeState::new(shade, failures.clone())))
            }
            PanelBackground::Subcells(paint) => {
                BackgroundState::Subcells(SubcellState::new(paint, failures.clone()))
            }
        });
        let background = match state.as_mut() {
            None => raw::ArgandShadeHook::default(),
            Some(BackgroundState::Shade(shade)) => raw::ArgandShadeHook {
                shade: Some(shade_trampoline::<Box<ShadeFn>>),
                context: std::ptr::from_mut(&mut **shade).cast::<c_void>(),
            },
            Some(BackgroundState::Subcells(paint)) => {
                let (shade, context) = paint.shade();
                raw::ArgandShadeHook { shade, context }
            }
        };
        let native = raw::ArgandPanelOptions {
            fill: self.fill,
            padding: self.padding,
            framed: self.framed,
            ascii: self.ascii,
            border: self.border,
            title: raw::ArgandLabelOptions {
                text: bytes(self.title),
                style: self.title_style,
                link: bytes(""),
                letters: 0,
                keys: false,
            },
            body_mask: std::ptr::null(),
            glyphs: self.glyphs,
            background,
            title_inset: self.title_inset,
        };
        (native, state, mask)
    }
}

/// Options of a wait indicator.
#[derive(Default)]
pub struct WaitOptions<'a> {
    pub style: CellStyle,
    /// Caller ticks per frame; zero leaves the indicator steady.
    pub phase_us: u64,
    /// The ASCII bar instead of the braille spinner.
    pub ascii: bool,
    /// Frames of a pattern; its own offset and step are unused.
    pub frames: GlyphPattern,
    /// Any number of frames, one grapheme cluster each; nonempty, it takes
    /// precedence over `frames`.
    pub sequence: &'a str,
    /// A positive `ink_alpha` mixes the frame's ink over the cell beneath.
    pub ink: raw::ArgandRgba,
    pub ink_alpha: f64,
}

impl WaitOptions<'_> {
    fn native(&self) -> raw::ArgandWaitOptions {
        raw::ArgandWaitOptions {
            style: self.style,
            phase_us: self.phase_us,
            ascii: self.ascii,
            frames: self.frames.native(),
            sequence: bytes(self.sequence),
            ink: self.ink,
            ink_alpha: self.ink_alpha,
        }
    }
}

/// Options of a rule. The stock glyph is a light line, or ASCII with
/// `ascii`; a pattern repeats along the rule and travels when it has a step.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct RuleOptions {
    pub vertical: bool,
    pub ascii: bool,
    pub color: CellStyle,
    pub pattern: GlyphPattern,
}

impl RuleOptions {
    /// The native record, borrowing the pattern's glyphs for the call.
    fn native(&self) -> raw::ArgandRuleOptions {
        raw::ArgandRuleOptions {
            vertical: self.vertical,
            ascii: self.ascii,
            color: self.color,
            pattern: self.pattern.native(),
        }
    }
}

/// Options of a progress bar. It fills from the left or the top, or from
/// the far end when reversed; the ramp resolves the boundary cell, and the
/// empty ramp selects the stock one.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct ProgressOptions {
    pub value: u32,
    pub maximum: u32,
    pub filled: CellStyle,
    pub remaining: CellStyle,
    pub vertical: bool,
    pub reversed: bool,
    pub ascii: bool,
    pub ramp: GlyphRamp,
}

impl ProgressOptions {
    /// The native record, borrowing the ramp's steps for the call.
    fn native(&self) -> raw::ArgandProgressOptions {
        raw::ArgandProgressOptions {
            value: self.value,
            maximum: self.maximum,
            filled: self.filled,
            remaining: self.remaining,
            vertical: self.vertical,
            reversed: self.reversed,
            ascii: self.ascii,
            ramp: self.ramp.native(),
        }
    }
}

/// One entry of a choice control.
#[derive(Clone, Copy, Debug, Default)]
pub struct ChoiceEntry<'a> {
    pub label: &'a str,
    pub disabled: bool,
}

/// Options of a list, radio group or select.
pub struct ChoiceOptions<'a> {
    /// `raw::ARGAND_CHOICE_LIST`, `ARGAND_CHOICE_RADIO` or `ARGAND_CHOICE_SELECT`.
    pub kind: raw::ArgandChoiceKind,
    pub entries: &'a [ChoiceEntry<'a>],
    pub selected: Option<usize>,
    /// Zero selects all available rows.
    pub visible_rows: u32,
    pub style: Option<&'a ControlStyle>,
}

/// Run a closure with the native choice record, whose arrays live for the call.
fn with_choice<R>(
    options: &ChoiceOptions<'_>,
    call: impl FnOnce(&raw::ArgandChoiceOptions) -> R,
) -> R {
    let entries: Vec<raw::ArgandChoiceEntry> = options
        .entries
        .iter()
        .map(|entry| raw::ArgandChoiceEntry {
            label: bytes(entry.label),
            disabled: entry.disabled,
        })
        .collect();
    let native = raw::ArgandChoiceOptions {
        kind: options.kind,
        entries: entries.as_ptr(),
        count: entries.len(),
        selected: options.selected.unwrap_or(usize::MAX),
        visible_rows: options.visible_rows,
        style: options.style.map_or(std::ptr::null(), std::ptr::from_ref),
    };
    call(&native)
}

/// The state of a choice control.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ChoiceState {
    pub selected: Option<usize>,
    pub expanded: bool,
}

fn style_ptr(style: Option<&ControlStyle>) -> *const raw::ArgandControlStyle {
    style.map_or(std::ptr::null(), std::ptr::from_ref)
}

impl Intent<'_> {
    pub(crate) fn native(&self) -> raw::ArgandIntentView {
        raw::ArgandIntentView {
            source: raw::ArgandNodeId::default(),
            kind: self.kind,
            payload: raw::ArgandByteView {
                data: self.payload.as_ptr().cast(),
                count: self.payload.len(),
            },
        }
    }

    /// Decode the control event a stock control emitted.
    pub fn control_event(&self) -> Result<ControlEvent, NativeError> {
        let mut out = ControlEvent::default();
        status(unsafe { raw::argand_control_event_decode(self.native(), &mut out) })?;
        Ok(out)
    }
}

impl Tree {
    /// Mount a stock panel. A panel has at most one direct child.
    pub fn mount_panel(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: PanelOptions<'_>,
    ) -> Result<Node, CallError> {
        let (mut native, state, mask) = options.native(self.failures());
        if let Some(mask) = mask.as_ref() {
            native.body_mask = mask;
        }
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_panel_mount(tree, parent, mount, &native, out)
        })?;
        match state {
            Some(state) => self.keep(&node, Kept::Background, Box::new(state)),
            None => self.unkeep(&node, Kept::Background),
        }
        Ok(node)
    }

    /// Replace every panel option, or leave the prior options intact.
    pub fn set_panel(&mut self, node: &Node, options: PanelOptions<'_>) -> Result<(), CallError> {
        let (mut native, state, mask) = options.native(self.failures());
        if let Some(mask) = mask.as_ref() {
            native.body_mask = mask;
        }
        self.call_with(node, |tree, id| unsafe {
            raw::argand_panel_set(tree, id, &native)
        })?;
        match state {
            Some(state) => self.keep(node, Kept::Background, Box::new(state)),
            None => self.unkeep(node, Kept::Background),
        }
        Ok(())
    }

    pub fn mount_rule(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        rule: &RuleOptions,
    ) -> Result<Node, CallError> {
        let native = rule.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_rule_mount(tree, parent, mount, native, out)
        })
    }

    pub fn set_rule(&mut self, node: &Node, rule: &RuleOptions) -> Result<(), CallError> {
        let native = rule.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_rule_set(tree, id, native)
        })
    }

    pub fn mount_cursor(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: CursorOptions,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_cursor_mount(tree, parent, mount, options, out)
        })
    }

    pub fn set_cursor(&mut self, node: &Node, options: CursorOptions) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_cursor_set(tree, id, options)
        })
    }

    pub fn mount_wait(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &WaitOptions<'_>,
    ) -> Result<Node, CallError> {
        let native = options.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_wait_mount(tree, parent, mount, native, out)
        })
    }

    pub fn set_wait(&mut self, node: &Node, options: &WaitOptions<'_>) -> Result<(), CallError> {
        let native = options.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_wait_set(tree, id, native)
        })
    }

    pub fn mount_progress(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &ProgressOptions,
    ) -> Result<Node, CallError> {
        let native = options.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_progress_mount(tree, parent, mount, native, out)
        })
    }

    /// An invalid glyph or ramp fails with `ARGAND_RESULT_INVALID_ARGUMENT` and
    /// leaves the prior options.
    pub fn set_progress(&mut self, node: &Node, options: &ProgressOptions) -> Result<(), CallError> {
        let native = options.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_progress_set(tree, id, native)
        })
    }

    /// The bar's options, its ramp copied out of the bar.
    pub fn progress(&self, node: &Node) -> Result<ProgressOptions, NativeError> {
        let mut out = raw::ArgandProgressOptions::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_progress_get(tree, id, &mut out)
        })?;
        Ok(ProgressOptions {
            value: out.value,
            maximum: out.maximum,
            filled: out.filled,
            remaining: out.remaining,
            vertical: out.vertical,
            reversed: out.reversed,
            ascii: out.ascii,
            // The bar's steps live until its next set; copied before then.
            ramp: unsafe { GlyphRamp::from_native(out.ramp) },
        })
    }

    pub fn mount_scrollbar(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: ScrollBarOptions,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_scrollbar_mount(tree, parent, mount, options, out)
        })
    }

    pub fn set_scrollbar(
        &mut self,
        node: &Node,
        options: ScrollBarOptions,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_scrollbar_set(tree, id, options)
        })
    }

    pub fn scrollbar(&self, node: &Node) -> Result<ScrollBarOptions, NativeError> {
        let mut out = ScrollBarOptions::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_scrollbar_get(tree, id, &mut out)
        })?;
        Ok(out)
    }

    /// A press control. A `None` style uses the stock palette.
    pub fn mount_button(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        label: &str,
        style: Option<&ControlStyle>,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_button_mount(tree, parent, mount, bytes(label), style_ptr(style), out)
        })
    }

    pub fn configure_button(
        &mut self,
        node: &Node,
        label: &str,
        style: Option<&ControlStyle>,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_button_configure(tree, id, bytes(label), style_ptr(style))
        })
    }

    pub fn button_pressed(&self, node: &Node) -> Result<bool, NativeError> {
        let mut out = false;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_button_pressed(tree, id, &mut out)
        })?;
        Ok(out)
    }

    pub fn mount_item(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        label: &str,
        style: Option<&ControlStyle>,
        selected: bool,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_item_mount(
                tree,
                parent,
                mount,
                bytes(label),
                style_ptr(style),
                selected,
                out,
            )
        })
    }

    pub fn configure_item(
        &mut self,
        node: &Node,
        label: &str,
        style: Option<&ControlStyle>,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_item_configure(tree, id, bytes(label), style_ptr(style))
        })
    }

    pub fn item(&self, node: &Node) -> Result<bool, NativeError> {
        let mut out = false;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_item_get(tree, id, &mut out)
        })?;
        Ok(out)
    }

    pub fn set_item(&mut self, node: &Node, selected: bool) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_item_set(tree, id, selected)
        })
    }

    pub fn mount_checkbox(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        label: &str,
        style: Option<&ControlStyle>,
        checked: bool,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_checkbox_mount(
                tree,
                parent,
                mount,
                bytes(label),
                style_ptr(style),
                checked,
                out,
            )
        })
    }

    pub fn configure_checkbox(
        &mut self,
        node: &Node,
        label: &str,
        style: Option<&ControlStyle>,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_checkbox_configure(tree, id, bytes(label), style_ptr(style))
        })
    }

    pub fn checkbox(&self, node: &Node) -> Result<bool, NativeError> {
        let mut out = false;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_checkbox_get(tree, id, &mut out)
        })?;
        Ok(out)
    }

    pub fn set_checkbox(&mut self, node: &Node, checked: bool) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_checkbox_set(tree, id, checked)
        })
    }

    /// Mount a list, radio group or select. The tree copies the entries.
    pub fn mount_choice(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &ChoiceOptions<'_>,
    ) -> Result<Node, CallError> {
        with_choice(options, |native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_choice_mount(tree, parent, mount, native, out)
            })
        })
    }

    pub fn configure_choice(
        &mut self,
        node: &Node,
        options: &ChoiceOptions<'_>,
    ) -> Result<(), CallError> {
        with_choice(options, |native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_choice_configure(tree, id, native)
            })
        })
    }

    pub fn choice(&self, node: &Node) -> Result<ChoiceState, NativeError> {
        let mut out = raw::ArgandChoiceState::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_choice_get(tree, id, &mut out)
        })?;
        Ok(ChoiceState {
            selected: (out.selected != usize::MAX).then_some(out.selected),
            expanded: out.expanded,
        })
    }

    pub fn set_choice(&mut self, node: &Node, selected: usize) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_choice_set(tree, id, selected)
        })
    }
}

/// One item of a menu. The items are an outline: `depth` 0 is on the bar, and
/// an item's list is the items after it one deeper. `id` is the program's own
/// number, given back when the item is chosen.
#[derive(Clone, Copy, Debug, Default)]
pub struct MenuItem<'a> {
    pub label: &'a str,
    pub shortcut: &'a str,
    pub depth: u32,
    pub id: u64,
    pub separator: bool,
    pub disabled: bool,
    pub checked: bool,
}

/// Options of a menu. No style draws the stock palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct MenuOptions<'a> {
    pub items: &'a [MenuItem<'a>],
    pub hide_bar: bool,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// What a menu shows: lists open, the highlighted item, and whether it takes keys.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MenuState {
    pub open: usize,
    pub highlighted: Option<usize>,
    pub active: bool,
}

/// A menu's items as the C calls take them, for a menu or a command palette.
fn menu_items(items: &[MenuItem<'_>]) -> Vec<raw::ArgandMenuItem> {
    let flag = |on: bool, bit: u32| if on { bit } else { 0 };
    items
        .iter()
        .map(|item| raw::ArgandMenuItem {
            label: bytes(item.label),
            shortcut: bytes(item.shortcut),
            depth: item.depth,
            id: item.id,
            flags: flag(item.separator, raw::ARGAND_MENU_SEPARATOR)
                | flag(item.disabled, raw::ARGAND_MENU_DISABLED)
                | flag(item.checked, raw::ARGAND_MENU_CHECKED),
        })
        .collect()
}

fn with_menu<R>(options: &MenuOptions<'_>, call: impl FnOnce(&raw::ArgandMenuOptions) -> R) -> R {
    let items = menu_items(options.items);
    let native = raw::ArgandMenuOptions {
        items: items.as_ptr(),
        count: items.len(),
        hide_bar: options.hide_bar,
        ascii: options.ascii,
        style: style_ptr(options.style),
    };
    call(&native)
}

/// The one placement rule of tooltips, popovers and menus: a box of `size`
/// beside `anchor` inside `area`, on the wanted side, another side, moved, and
/// only then smaller.
pub fn place(
    anchor: raw::ArgandCellRect,
    size: raw::ArgandCellSize,
    area: raw::ArgandCellRect,
    wanted: raw::ArgandPlaceSide,
    align: raw::ArgandAlign,
) -> Result<raw::ArgandPlaced, NativeError> {
    let mut out = raw::ArgandPlaced::default();
    status(unsafe { raw::argand_place(anchor, size, area, wanted, align, &mut out) })?;
    Ok(out)
}

impl Intent<'_> {
    /// The number and index of the item a menu's user chose.
    pub fn menu_chosen(&self) -> Result<raw::ArgandMenuChosen, NativeError> {
        let mut out = raw::ArgandMenuChosen::default();
        status(unsafe { raw::argand_menu_chosen_decode(self.native(), &mut out) })?;
        Ok(out)
    }
}

impl Tree {
    /// Mount a menu: a bar over the children mounted on it, with dropdowns,
    /// menus in menus and a menu at the pointer. The tree copies the items.
    pub fn mount_menu(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &MenuOptions<'_>,
    ) -> Result<Node, CallError> {
        with_menu(options, |native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_menu_mount(tree, parent, mount, native, out)
            })
        })
    }

    /// Replace the items and look; every list closes.
    pub fn configure_menu(
        &mut self,
        node: &Node,
        options: &MenuOptions<'_>,
    ) -> Result<(), CallError> {
        with_menu(options, |native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_menu_configure(tree, id, native)
            })
        })
    }

    /// Open the bar's items as a list at a point in the menu.
    pub fn open_menu_at(&mut self, node: &Node, x: i32, y: i32) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_menu_open_at(tree, id, raw::ArgandCellPoint { x, y })
        })
    }

    pub fn close_menu(&mut self, node: &Node) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe { raw::argand_menu_close(tree, id) })
    }

    pub fn menu(&self, node: &Node) -> Result<MenuState, NativeError> {
        let mut out = raw::ArgandMenuState::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_menu_get(tree, id, &mut out)
        })?;
        Ok(MenuState {
            open: out.open,
            highlighted: (out.highlighted != usize::MAX).then_some(out.highlighted),
            active: out.active,
        })
    }
}

/// Options of a command palette: its commands, given as a menu's items (each
/// item without a list is a command, named by its path), the placeholder drawn
/// while the query is empty, and the look. No style draws the stock palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct PaletteCommandOptions<'a> {
    pub items: &'a [MenuItem<'a>],
    pub placeholder: &'a str,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// The commands, those that match the query, and the highlighted item.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PaletteCommandState {
    pub commands: usize,
    pub matches: usize,
    pub highlighted: Option<usize>,
}

fn with_palette_command<R>(
    options: &PaletteCommandOptions<'_>,
    call: impl FnOnce(&raw::ArgandPaletteCommandOptions) -> R,
) -> R {
    let items = menu_items(options.items);
    let native = raw::ArgandPaletteCommandOptions {
        items: items.as_ptr(),
        count: items.len(),
        placeholder: bytes(options.placeholder),
        ascii: options.ascii,
        style: style_ptr(options.style),
    };
    call(&native)
}

impl Tree {
    /// Mount a command palette: a query over the commands, the best matches
    /// first. Choosing one raises the menu's intent (`Intent::menu_chosen`).
    pub fn mount_palette_command(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &PaletteCommandOptions<'_>,
    ) -> Result<Node, CallError> {
        with_palette_command(options, |native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_palette_command_mount(tree, parent, mount, native, out)
            })
        })
    }

    /// Replace the commands and look, keeping the query.
    pub fn configure_palette_command(
        &mut self,
        node: &Node,
        options: &PaletteCommandOptions<'_>,
    ) -> Result<(), CallError> {
        with_palette_command(options, |native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_palette_command_configure(tree, id, native)
            })
        })
    }

    /// Replace the query, one line, and match it again.
    pub fn set_palette_query(&mut self, node: &Node, query: &str) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_palette_command_set_query(tree, id, bytes(query))
        })
    }

    pub fn palette_query(&self, node: &Node) -> Result<String, NativeError> {
        let mut out = raw::ArgandByteView::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_palette_command_query(tree, id, &mut out)
        })?;
        if out.count == 0 {
            return Ok(String::new());
        }
        let view = unsafe { std::slice::from_raw_parts(out.data.cast::<u8>(), out.count) };
        Ok(String::from_utf8_lossy(view).into_owned())
    }

    pub fn palette_command(&self, node: &Node) -> Result<PaletteCommandState, NativeError> {
        let mut out = raw::ArgandPaletteCommandState::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_palette_command_get(tree, id, &mut out)
        })?;
        Ok(PaletteCommandState {
            commands: out.commands,
            matches: out.matches,
            highlighted: (out.highlighted != usize::MAX).then_some(out.highlighted),
        })
    }

    /// The item indexes of the matches, best first.
    pub fn palette_matches(&self, node: &Node) -> Result<Vec<usize>, NativeError> {
        let matches = self.palette_command(node)?.matches;
        (0..matches)
            .map(|rank| {
                let mut item = 0;
                self.read_with(node, |tree, id| unsafe {
                    raw::argand_palette_command_match(tree, id, rank, &mut item)
                })?;
                Ok(item)
            })
            .collect()
    }
}

/// Options of tabs: one name per page, the pages being the children mounted on
/// the tabs in the same order. No style draws the stock palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct TabsOptions<'a> {
    pub names: &'a [&'a str],
    pub selected: usize,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// What tabs show: the selected page, the first name that does not fit, and
/// the lit name of the open list of those that do not.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TabsState {
    pub selected: usize,
    pub hidden: usize,
    pub highlighted: Option<usize>,
    pub open: bool,
}

fn with_tabs<R>(options: &TabsOptions<'_>, call: impl FnOnce(&raw::ArgandTabsOptions) -> R) -> R {
    let names: Vec<raw::ArgandByteView> = options.names.iter().map(|name| bytes(name)).collect();
    let native = raw::ArgandTabsOptions {
        names: names.as_ptr(),
        count: names.len(),
        selected: options.selected,
        ascii: options.ascii,
        style: style_ptr(options.style),
    };
    call(&native)
}

/// Options of an accordion: one title per section, the bodies being the
/// children mounted on it in the same order, and the sections open, counted
/// from zero. With `single` at most one is open; with `fill` the open bodies
/// share the rows the titles leave. No style draws the stock palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct AccordionOptions<'a> {
    pub titles: &'a [&'a str],
    pub open: &'a [usize],
    pub single: bool,
    pub fill: bool,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// The title the keys act on, and how many sections are open.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct AccordionState {
    pub current: usize,
    pub opened: usize,
}

fn with_accordion<R>(
    options: &AccordionOptions<'_>,
    call: impl FnOnce(&raw::ArgandAccordionOptions) -> Result<R, CallError>,
) -> Result<R, CallError> {
    let titles: Vec<raw::ArgandByteView> = options.titles.iter().map(|title| bytes(title)).collect();
    let mut open = vec![false; titles.len()];
    for &index in options.open {
        // An open section is one of the titles.
        *open.get_mut(index).ok_or(CallError::from(status(raw::ARGAND_RESULT_INVALID_ARGUMENT).unwrap_err()))? = true;
    }
    let native = raw::ArgandAccordionOptions {
        titles: titles.as_ptr(),
        count: titles.len(),
        open: open.as_ptr(),
        single: options.single,
        fill: options.fill,
        ascii: options.ascii,
        style: style_ptr(options.style),
    };
    call(&native)
}

/// Options of a breadcrumb: the path, first to last, over the content that is
/// the children mounted on it. No style draws the stock palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct BreadcrumbOptions<'a> {
    pub parts: &'a [&'a str],
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// What a breadcrumb shows: the part the keys are on, the parts folded into
/// the ellipsis at the published width, and the lit part of the open list.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct BreadcrumbState {
    pub current: usize,
    pub hidden: std::ops::Range<usize>,
    pub highlighted: Option<usize>,
    pub open: bool,
}

fn with_breadcrumb<R>(options: &BreadcrumbOptions<'_>, call: impl FnOnce(&raw::ArgandBreadcrumbOptions) -> R) -> R {
    let parts: Vec<raw::ArgandByteView> = options.parts.iter().map(|part| bytes(part)).collect();
    let native = raw::ArgandBreadcrumbOptions {
        parts: parts.as_ptr(),
        count: parts.len(),
        ascii: options.ascii,
        style: style_ptr(options.style),
    };
    call(&native)
}

/// Options of page numbers: how many pages, the page shown (counted from
/// zero; past the last is the last) and the look. No style draws the stock
/// palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct PagesOptions<'a> {
    pub count: usize,
    pub current: usize,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// The page shown and the number of pages.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PagesState {
    pub current: usize,
    pub count: usize,
}

fn pages_native(options: &PagesOptions<'_>) -> raw::ArgandPagesOptions {
    raw::ArgandPagesOptions {
        count: options.count,
        current: options.current,
        ascii: options.ascii,
        style: style_ptr(options.style),
    }
}

/// Options of toasts: the corner the cards stack in (the bottom end by
/// default), the most shown at once (zero is three), the rows between two
/// cards and the cells between the cards and the edges.
#[derive(Clone, Copy, Debug, Default)]
pub struct ToastsOptions {
    pub corner: raw::ArgandToastsCorner,
    pub shown: u32,
    pub gap: u32,
    pub margin: u32,
}

/// The cards in the stack and those waiting for room.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ToastsState {
    pub shown: usize,
    pub waiting: usize,
}

/// A card to post: a nonzero id, its texts, its actions as (id, label), its
/// width, and whether a person may dismiss it.
#[derive(Clone, Copy, Debug)]
pub struct Toast<'a> {
    pub id: u64,
    pub title: &'a str,
    pub message: &'a str,
    pub actions: &'a [(u64, &'a str)],
    pub columns: u32,
    pub dismissible: bool,
}

impl Default for Toast<'_> {
    fn default() -> Self {
        Toast { id: 0, title: "", message: "", actions: &[], columns: 32, dismissible: true }
    }
}

fn toasts_native(options: &ToastsOptions) -> raw::ArgandToastsOptions {
    raw::ArgandToastsOptions { corner: options.corner, shown: options.shown, gap: options.gap, margin: options.margin }
}

impl Intent<'_> {
    /// The page a person turned to on page numbers.
    pub fn page_chosen(&self) -> Result<usize, NativeError> {
        let mut out = 0usize;
        status(unsafe { raw::argand_pages_chosen_decode(self.native(), &mut out) })?;
        Ok(out)
    }

    /// The index of the part a person chose in a breadcrumb.
    pub fn crumb_chosen(&self) -> Result<usize, NativeError> {
        let mut out = 0usize;
        status(unsafe { raw::argand_breadcrumb_chosen_decode(self.native(), &mut out) })?;
        Ok(out)
    }

    /// The section a person opened or closed in an accordion, and whether it
    /// is now open.
    pub fn accordion_toggled(&self) -> Result<(usize, bool), NativeError> {
        let mut out = raw::ArgandAccordionToggled::default();
        status(unsafe { raw::argand_accordion_toggled_decode(self.native(), &mut out) })?;
        Ok((out.index, out.open))
    }

    /// The index of the page a person selected in tabs.
    pub fn tab_selected(&self) -> Result<usize, NativeError> {
        let mut out = 0usize;
        status(unsafe { raw::argand_tabs_selected_decode(self.native(), &mut out) })?;
        Ok(out)
    }
}

impl Tree {
    /// Mount tabs: a row of names over the page of the selected one. The tree
    /// copies the names.
    pub fn mount_tabs(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &TabsOptions<'_>,
    ) -> Result<Node, CallError> {
        with_tabs(options, |native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_tabs_mount(tree, parent, mount, native, out)
            })
        })
    }

    /// Replace the names, the selection and the look; the list closes.
    pub fn configure_tabs(&mut self, node: &Node, options: &TabsOptions<'_>) -> Result<(), CallError> {
        with_tabs(options, |native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_tabs_configure(tree, id, native)
            })
        })
    }

    /// Mount an accordion: titles on rows of their own, each open section's
    /// body below its title. The tree copies the titles.
    pub fn mount_accordion(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &AccordionOptions<'_>,
    ) -> Result<Node, CallError> {
        with_accordion(options, |native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_accordion_mount(tree, parent, mount, native, out)
            })
        })
    }

    /// Replace the titles, the open sections and the look.
    pub fn configure_accordion(&mut self, node: &Node, options: &AccordionOptions<'_>) -> Result<(), CallError> {
        with_accordion(options, |native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_accordion_configure(tree, id, native)
            })
        })
    }

    /// Open or close a section from the program: no intent is emitted.
    pub fn set_section(&mut self, node: &Node, index: usize, open: bool) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe { raw::argand_accordion_set(tree, id, index, open) })
    }

    /// Whether a section is open.
    pub fn section_open(&self, node: &Node, index: usize) -> Result<bool, NativeError> {
        let mut out = false;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_accordion_is_open(tree, id, index, &mut out)
        })?;
        Ok(out)
    }

    pub fn accordion(&self, node: &Node) -> Result<AccordionState, NativeError> {
        let mut out = raw::ArgandAccordionState::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_accordion_get(tree, id, &mut out)
        })?;
        Ok(AccordionState { current: out.current, opened: out.opened })
    }

    /// Mount a breadcrumb: a path along the top row over the content. The tree
    /// copies the parts.
    pub fn mount_breadcrumb(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &BreadcrumbOptions<'_>,
    ) -> Result<Node, CallError> {
        with_breadcrumb(options, |native| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_breadcrumb_mount(tree, parent, mount, native, out)
            })
        })
    }

    /// Replace the parts and the look; the keys go to the last part and the
    /// list closes.
    pub fn configure_breadcrumb(&mut self, node: &Node, options: &BreadcrumbOptions<'_>) -> Result<(), CallError> {
        with_breadcrumb(options, |native| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_breadcrumb_configure(tree, id, native)
            })
        })
    }

    pub fn breadcrumb(&self, node: &Node) -> Result<BreadcrumbState, NativeError> {
        let mut out = raw::ArgandBreadcrumbState::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_breadcrumb_get(tree, id, &mut out)
        })?;
        Ok(BreadcrumbState {
            current: out.current,
            hidden: out.hidden_from..out.hidden_to,
            highlighted: (out.highlighted != usize::MAX).then_some(out.highlighted),
            open: out.open,
        })
    }

    /// Mount toasts: notification cards stacked in a corner over the content
    /// that is the node's other children, the newest nearest the corner.
    pub fn mount_toasts(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &ToastsOptions,
    ) -> Result<Node, CallError> {
        let native = toasts_native(options);
        self.mount_with(parent, |tree, parent, out| unsafe { raw::argand_toasts_mount(tree, parent, mount, &native, out) })
    }

    /// Replace the corner, the number shown, the gap and the margin.
    pub fn configure_toasts(&mut self, node: &Node, options: &ToastsOptions) -> Result<(), CallError> {
        let native = toasts_native(options);
        self.call_with(node, |tree, id| unsafe { raw::argand_toasts_configure(tree, id, &native) })
    }

    /// Post a card as the newest; a nonzero `lasts` (microseconds) sets it to
    /// expire that long after the tree's latest time. The cards that have
    /// expired or been dismissed are removed.
    pub fn post_toast(&mut self, node: &Node, card: &Toast<'_>, lasts: u64) -> Result<Node, CallError> {
        let actions: Vec<raw::ArgandNotificationAction> = card
            .actions
            .iter()
            .map(|(id, label)| raw::ArgandNotificationAction { id: *id, label: bytes(label), disabled: false })
            .collect();
        let mut native = unsafe { raw::argand_notification_options_default() };
        native.id = card.id;
        native.title = bytes(card.title);
        native.message = bytes(card.message);
        native.actions = if actions.is_empty() { std::ptr::null() } else { actions.as_ptr() };
        native.action_count = actions.len();
        native.columns = card.columns;
        native.dismissible = card.dismissible;
        self.mount_with(Some(node), |tree, parent, out| unsafe { raw::argand_toasts_post(tree, parent, &native, lasts, out) })
    }

    pub fn toasts(&self, node: &Node) -> Result<ToastsState, NativeError> {
        let mut out = raw::ArgandToastsState::default();
        self.read_with(node, |tree, id| unsafe { raw::argand_toasts_get(tree, id, &mut out) })?;
        Ok(ToastsState { shown: out.shown, waiting: out.waiting })
    }

    /// Mount page numbers along one row; numbers that do not fit fold into an
    /// ellipsis, the first and the last kept.
    pub fn mount_pages(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &PagesOptions<'_>,
    ) -> Result<Node, CallError> {
        let native = pages_native(options);
        self.mount_with(parent, |tree, parent, out| unsafe { raw::argand_pages_mount(tree, parent, mount, &native, out) })
    }

    /// Replace the count, the page shown and the look.
    pub fn configure_pages(&mut self, node: &Node, options: &PagesOptions<'_>) -> Result<(), CallError> {
        let native = pages_native(options);
        self.call_with(node, |tree, id| unsafe { raw::argand_pages_configure(tree, id, &native) })
    }

    /// Show a page from the program: no intent is emitted.
    pub fn set_page(&mut self, node: &Node, page: usize) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe { raw::argand_pages_set(tree, id, page) })
    }

    pub fn pages(&self, node: &Node) -> Result<PagesState, NativeError> {
        let mut out = raw::ArgandPagesState::default();
        self.read_with(node, |tree, id| unsafe { raw::argand_pages_get(tree, id, &mut out) })?;
        Ok(PagesState { current: out.current, count: out.count })
    }

    /// Select a page from the program: no intent is emitted.
    pub fn select_tab(&mut self, node: &Node, index: usize) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe { raw::argand_tabs_select(tree, id, index) })
    }

    pub fn tabs(&self, node: &Node) -> Result<TabsState, NativeError> {
        let mut out = raw::ArgandTabsState::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_tabs_get(tree, id, &mut out)
        })?;
        Ok(TabsState {
            selected: out.selected,
            hidden: out.hidden,
            highlighted: (out.highlighted != usize::MAX).then_some(out.highlighted),
            open: out.open,
        })
    }
}

/// Options of a slider: one value, or with `range` a low and a high end that
/// never cross, between `minimum` and `maximum` (both zero: 0 to 1), on whole
/// steps from the minimum when `step` is not zero. No style draws the stock
/// palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct SliderOptions<'a> {
    pub minimum: f64,
    pub maximum: f64,
    pub step: f64,
    pub page: f64,
    pub value: f64,
    pub high: f64,
    pub range: bool,
    pub vertical: bool,
    pub show_value: bool,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// What a slider holds: both ends, the thumb the keys move, the thumbs held
/// by a pointer (bit 0 the low, bit 1 the high) and whether a number is being
/// typed.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct SliderState {
    pub value: f64,
    pub high: f64,
    pub thumb: u32,
    pub dragged: u32,
    pub typing: bool,
}

/// What a person changed: both ends after the change, the thumb that moved,
/// and whether the change is finished (a release, a cancel, a key or a typed
/// number), so one drag can be one undo step.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct SliderChange {
    pub value: f64,
    pub high: f64,
    pub thumb: u32,
    pub done: bool,
}

fn slider_native(options: &SliderOptions<'_>) -> raw::ArgandSliderOptions {
    raw::ArgandSliderOptions {
        minimum: options.minimum,
        maximum: options.maximum,
        step: options.step,
        page: options.page,
        value: options.value,
        high: options.high,
        range: options.range,
        vertical: options.vertical,
        show_value: options.show_value,
        ascii: options.ascii,
        style: style_ptr(options.style),
    }
}

impl Intent<'_> {
    /// What a person changed on a slider.
    pub fn slider_changed(&self) -> Result<SliderChange, NativeError> {
        let mut out = raw::ArgandSliderChange::default();
        status(unsafe { raw::argand_slider_change_decode(self.native(), &mut out) })?;
        Ok(SliderChange {
            value: out.value,
            high: out.high,
            thumb: out.thumb,
            done: out.done,
        })
    }
}

impl Tree {
    /// Mount a slider.
    pub fn mount_slider(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &SliderOptions<'_>,
    ) -> Result<Node, CallError> {
        let native = slider_native(options);
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_slider_mount(tree, parent, mount, &native, out)
        })
    }

    /// Replace everything, the value included; any drag and typing end
    /// without an intent.
    pub fn configure_slider(&mut self, node: &Node, options: &SliderOptions<'_>) -> Result<(), CallError> {
        let native = slider_native(options);
        self.call_with(node, |tree, id| unsafe { raw::argand_slider_configure(tree, id, &native) })
    }

    /// Set the value, and a range's high end, from the program: no intent is
    /// emitted.
    pub fn set_slider(&mut self, node: &Node, value: f64, high: f64) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe { raw::argand_slider_set(tree, id, value, high) })
    }

    pub fn slider(&self, node: &Node) -> Result<SliderState, NativeError> {
        let mut out = raw::ArgandSliderState::default();
        self.read_with(node, |tree, id| unsafe { raw::argand_slider_get(tree, id, &mut out) })?;
        Ok(SliderState {
            value: out.value,
            high: out.high,
            thumb: out.thumb,
            dragged: out.dragged,
            typing: out.typing,
        })
    }
}

/// Options of a split: its children are its parts, side by side, or one above
/// another when `stacked`, each given its share of the room and never less
/// than its least size in cells. A part past `shares` has share 1, and one
/// past `least` least size 1; a second press on an edge within
/// `double_press_us` (0: 400 ms) puts it back. No style draws the stock
/// palette.
#[derive(Clone, Copy, Debug, Default)]
pub struct SplitOptions<'a> {
    pub shares: &'a [f64],
    pub least: &'a [u32],
    pub double_press_us: u64,
    pub stacked: bool,
    pub ascii: bool,
    pub style: Option<&'a ControlStyle>,
}

/// What a split holds: its parts, the edge the keys move and the edge a
/// pointer holds.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SplitState {
    pub parts: usize,
    pub edge: usize,
    pub dragged: Option<usize>,
}

/// An edge a person moved: which, the cell it stands on counted from the
/// split's start, and whether the move is finished (a release, a cancel, a
/// key or a double press), so one drag can be one undo step.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SplitMove {
    pub edge: usize,
    pub at: u32,
    pub done: bool,
}

/// The shares and least sizes padded to one length, which the native options
/// borrow.
fn split_lists(options: &SplitOptions<'_>) -> (Vec<f64>, Vec<u32>) {
    let count = options.shares.len().max(options.least.len());
    let mut shares = options.shares.to_vec();
    let mut least = options.least.to_vec();
    shares.resize(count, 1.0);
    least.resize(count, 1);
    (shares, least)
}

fn split_native(options: &SplitOptions<'_>, shares: &[f64], least: &[u32]) -> raw::ArgandSplitOptions {
    let count = shares.len();
    raw::ArgandSplitOptions {
        shares: if count == 0 { std::ptr::null() } else { shares.as_ptr() },
        least: if count == 0 { std::ptr::null() } else { least.as_ptr() },
        count,
        double_press_us: options.double_press_us,
        stacked: options.stacked,
        ascii: options.ascii,
        style: style_ptr(options.style),
    }
}

impl Intent<'_> {
    /// An edge a person moved on a split.
    pub fn split_moved(&self) -> Result<SplitMove, NativeError> {
        let mut out = raw::ArgandSplitMove::default();
        status(unsafe { raw::argand_split_move_decode(self.native(), &mut out) })?;
        Ok(SplitMove {
            edge: out.edge,
            at: out.at,
            done: out.done,
        })
    }
}

impl Tree {
    /// Mount a split.
    pub fn mount_split(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &SplitOptions<'_>,
    ) -> Result<Node, CallError> {
        let (shares, least) = split_lists(options);
        let native = split_native(options, &shares, &least);
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_split_mount(tree, parent, mount, &native, out)
        })
    }

    /// Replace everything, the shares included; a drag ends without an intent.
    pub fn configure_split(&mut self, node: &Node, options: &SplitOptions<'_>) -> Result<(), CallError> {
        let (shares, least) = split_lists(options);
        let native = split_native(options, &shares, &least);
        self.call_with(node, |tree, id| unsafe { raw::argand_split_configure(tree, id, &native) })
    }

    /// Set the shares from the program, as a saved arrangement: no intent is
    /// emitted, and a double press still puts an edge back where the
    /// configured shares place it.
    pub fn set_split(&mut self, node: &Node, shares: &[f64]) -> Result<(), CallError> {
        let pointer = if shares.is_empty() { std::ptr::null() } else { shares.as_ptr() };
        self.call_with(node, |tree, id| unsafe { raw::argand_split_set(tree, id, pointer, shares.len()) })
    }

    pub fn split(&self, node: &Node) -> Result<SplitState, NativeError> {
        let mut out = raw::ArgandSplitState::default();
        self.read_with(node, |tree, id| unsafe { raw::argand_split_get(tree, id, &mut out) })?;
        Ok(SplitState {
            parts: out.parts,
            edge: out.edge,
            dragged: (out.dragged != usize::MAX).then_some(out.dragged),
        })
    }

    /// Each part's size in cells along the split at the last publication.
    pub fn split_sizes(&self, node: &Node) -> Result<Vec<u32>, NativeError> {
        let mut count = 0usize;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_split_sizes(tree, id, std::ptr::null_mut(), 0, &mut count)
        })?;
        let mut sizes = vec![0u32; count];
        self.read_with(node, |tree, id| unsafe {
            raw::argand_split_sizes(tree, id, sizes.as_mut_ptr(), sizes.len(), &mut count)
        })?;
        Ok(sizes)
    }
}

/// How a tooltip host shows its tips. Zero is stock: a 500 ms rest, 40 columns, above its node.
#[derive(Clone, Copy, Debug, Default)]
pub struct TooltipOptions<'a> {
    /// How long the pointer rests on a node before its tip shows, in microseconds; 0 is 500 ms.
    pub delay_us: u64,
    /// The most columns of a tip's text before it wraps; 0 is 40.
    pub width: u32,
    /// Below its node when it fits there; otherwise above.
    pub below: bool,
    /// The look; the tips take its focused colours.
    pub style: Option<&'a ControlStyle>,
}

/// What a tooltip host shows.
#[derive(Clone, Debug, PartialEq)]
pub struct TooltipState {
    /// The node whose tip shows.
    pub showing: Option<Node>,
    /// The node whose tip waits for the delay.
    pub waiting: Option<Node>,
    /// How many nodes have a tip.
    pub tips: usize,
}

fn tooltip_native(options: &TooltipOptions<'_>) -> raw::ArgandTooltipOptions {
    raw::ArgandTooltipOptions {
        delay_us: options.delay_us,
        width: options.width,
        below: options.below,
        style: style_ptr(options.style),
    }
}

impl Tree {
    /// Mount a tooltip host: its children fill it, and any node inside it can be given a tip with
    /// `set_tooltip`. A tip shows beside its node when the pointer rests on it, or on anything inside it,
    /// or when a key leaves the focus there. The host never takes the focus and emits nothing.
    pub fn mount_tooltips(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &TooltipOptions<'_>,
    ) -> Result<Node, CallError> {
        let native = tooltip_native(options);
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_tooltips_mount(tree, parent, mount, &native, out)
        })
    }

    /// Replace the delay, the width, the side and the look; the tips are kept.
    pub fn configure_tooltips(&mut self, node: &Node, options: &TooltipOptions<'_>) -> Result<(), CallError> {
        let native = tooltip_native(options);
        self.call_with(node, |tree, id| unsafe { raw::argand_tooltips_configure(tree, id, &native) })
    }

    /// Give a node inside the host a tip, change it, or take it away with empty text. The text is copied;
    /// a node that is removed loses its tip.
    pub fn set_tooltip(&mut self, host: &Node, node: &Node, text: &str) -> Result<(), CallError> {
        let anchor = self.id(node)?;
        self.call_with(host, |tree, id| unsafe { raw::argand_tooltip_set(tree, id, anchor, bytes(text)) })
    }

    /// The node whose tip shows, the one waiting for the delay and how many tips there are.
    pub fn tooltips(&self, node: &Node) -> Result<TooltipState, NativeError> {
        let mut out = raw::ArgandTooltipState::default();
        self.read_with(node, |tree, id| unsafe { raw::argand_tooltips_get(tree, id, &mut out) })?;
        Ok(TooltipState {
            showing: self.node_from(out.showing),
            waiting: self.node_from(out.waiting),
            tips: out.tips,
        })
    }
}
