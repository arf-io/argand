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
enum BackgroundState {
    Shade(Box<ShadeState<Box<ShadeFn>>>),
    Subcells(Box<SubcellState>),
}

impl PanelOptions<'_> {
    /// Build the native record. The returned state keeps the background alive.
    fn native(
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
