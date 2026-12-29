//! The prompt: a mounted, styled view of an editor with a caret, labels,
//! per-cluster ink and "typing weather" input effects, and the owned editor
//! it draws. Its field, selection and ink can be paints, with stock twinkling
//! stars beneath the text, and no closure.

use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::tree::Kept;
use crate::twinkle::{CellStars, NativeCellStars};
use crate::{
    bytes, ensure_abi, raw, status, view_str, CallError, GlyphPattern, MountOptions, NativeError,
    Node, PaintHandle, Point, Rgba, Tree,
};
use std::ffi::c_void;
use std::ptr::{self, NonNull};
use std::rc::Rc;

pub use raw::{
    ArgandCaretState as CaretState, ArgandInputEffect as InputEffect,
    ArgandPromptLabel as PromptLabelStyle,
};

struct EditorInner(NonNull<raw::ArgandEditor>);

impl Drop for EditorInner {
    fn drop(&mut self) {
        unsafe { raw::argand_editor_destroy(self.0.as_ptr()) };
    }
}

/// An owned Unicode editor. Clones share it, which is how a mounted prompt
/// keeps the editor it draws alive.
#[derive(Clone)]
pub struct Editor(Rc<EditorInner>);

impl Editor {
    /// An editor holding `initial`; `lines` is `raw::ARGAND_EDITOR_MULTILINE` or
    /// `ARGAND_EDITOR_SINGLE_LINE`.
    pub fn new(initial: &str, lines: raw::ArgandEditorLineMode) -> Result<Self, NativeError> {
        ensure_abi()?;
        let options = raw::ArgandEditorOptions {
            lines,
            read_only: false,
        };
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_editor_create(ptr::null(), bytes(initial), &options, &mut handle)
        })?;
        Ok(Self(Rc::new(EditorInner(
            NonNull::new(handle).expect("successful editor creation returned no handle"),
        ))))
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandEditor {
        self.0 .0.as_ptr()
    }

    /// The document.
    pub fn text(&self) -> String {
        let text = unsafe { raw::argand_editor_text(self.raw()) };
        unsafe { view_str(raw::argand_text_bytes(text)) }.to_owned()
    }

    /// Replace the selection with `text`.
    pub fn insert(&self, text: &str) -> Result<(), NativeError> {
        status(unsafe { raw::argand_editor_replace_selection(self.raw(), bytes(text)) })
    }

    /// Delete the selection or the cluster before (`backward`) or after the caret.
    pub fn delete(&self, backward: bool) -> Result<(), NativeError> {
        status(unsafe { raw::argand_editor_delete(self.raw(), backward) })
    }

    /// A private document's text is never copied or cut, as a password's.
    pub fn set_private(&self, private: bool) -> Result<(), NativeError> {
        status(unsafe { raw::argand_editor_set_private(self.raw(), private) })
    }

    pub fn private(&self) -> bool {
        unsafe { raw::argand_editor_private(self.raw()) }
    }

    pub fn move_caret(
        &self,
        movement: raw::ArgandTextMove,
        extend: bool,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_editor_move(self.raw(), movement, extend) })
    }
}

/// The conventional editor key map: arrows, Home and End, Control+Home and
/// Control+End, Shift to extend, Backspace and Delete, Enter, undo and redo
/// and the history keys. It is static and immutable.
pub fn stock_editor_keys() -> &'static raw::ArgandEditorKeyMap {
    unsafe { &*raw::argand_editor_stock_keys() }
}

/// The caret style hook: it can change any member of the state the caret is
/// about to draw with.
pub type CaretStyleFn = dyn FnMut(&mut CaretState) -> Result<(), NativeError>;
/// Per-cluster ink of the document text: the cluster index and the time, with
/// the color to replace.
pub type PromptInkFn = dyn FnMut(usize, u64, Rgba) -> Result<Rgba, NativeError>;

/// A prompt. The native pointer members of `options` (editor, key map, modal
/// editor, callbacks and label text) are set from the typed members.
pub struct PromptOptions<'a> {
    pub options: raw::ArgandPromptOptions,
    pub editor: Editor,
    /// One run of text at a fixed place: a title, a status line, a mark.
    pub labels: Vec<(raw::ArgandPromptLabel, &'a str)>,
    pub caret_style: Option<Box<CaretStyleFn>>,
    pub ink: Option<Box<PromptInkFn>>,
    /// Bind the conventional key map ([`stock_editor_keys`]); without it the
    /// prompt enables no key commands.
    pub stock_keys: bool,
    /// The field behind the prompt, cell by cell, in place of `fill`'s color
    /// (`fill.alpha` scales it; zero is 1). Sampled at `paint_origin` plus
    /// the cell, by row distance from the caret with [`Self::fill_index_rows`].
    pub fill_paint: Option<PaintHandle>,
    /// The selection, in place of `selection`'s color.
    pub selection_paint: Option<PaintHandle>,
    /// The text ink, cluster by cluster, when there is no `ink` closure:
    /// cluster n samples at `ink_index + ink_index_step * n`.
    pub ink_paint: Option<PaintHandle>,
    /// Stock twinkling cells drawn over the fill and beneath the text.
    pub stars: Option<CellStars>,
    /// The caret's frames (`options.caret.frames` is set from these); the
    /// empty pattern keeps the caret's one glyph.
    pub caret_frames: GlyphPattern,
}

impl PromptOptions<'_> {
    /// Under `raw::ARGAND_PROMPT_SCALAR`, store a lone combining mark alone in its
    /// cell instead of on the stock dotted circle (`options.bare_marks`).
    pub fn bare_marks(mut self, bare: bool) -> Self {
        self.options.bare_marks = bare;
        self
    }

    /// Stock text and caret colors, one marquee row, no chrome.
    pub fn new(editor: Editor) -> Self {
        Self {
            options: unsafe { raw::argand_prompt_options_default() },
            editor,
            labels: Vec::new(),
            caret_style: None,
            ink: None,
            stock_keys: false,
            fill_paint: None,
            selection_paint: None,
            ink_paint: None,
            stars: None,
            caret_frames: GlyphPattern::default(),
        }
    }

    /// Sample the fill paint at each row's distance from the caret's row, so
    /// a per-index paint dims or shifts away from the row being typed on
    /// (`options.fill_index_rows`).
    pub fn fill_index_rows(mut self, rows: bool) -> Self {
        self.options.fill_index_rows = rows;
        self
    }

    /// The ink paint's first index and its step per cluster
    /// (`options.ink_index`, `options.ink_index_step`).
    pub fn ink_index(mut self, index: f64, step: f64) -> Self {
        self.options.ink_index = index;
        self.options.ink_index_step = step;
        self
    }

    /// Where the prompt's local (0, 0) lies in its paints' space
    /// (`options.paint_origin`).
    pub fn paint_origin(mut self, origin: Point) -> Self {
        self.options.paint_origin = origin;
        self
    }
}

struct State {
    _editor: Editor,
    caret: Option<Box<CaretStyleFn>>,
    ink: Option<Box<PromptInkFn>>,
    failures: CallbackFailures,
    _paints: [Option<PaintHandle>; 3],
    stars: Option<NativeCellStars>,
    /// The labels the native options point at, with their text borrowed.
    labels: Vec<raw::ArgandPromptLabel>,
    /// The caret frames the native options point at.
    caret_frames: GlyphPattern,
}

unsafe extern "C" fn caret_trampoline(
    user: *mut c_void,
    state_out: *mut raw::ArgandCaretState,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<State>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        if let Some(style) = state.caret.as_mut() {
            style(unsafe { &mut *state_out })?;
        }
        Ok(())
    })
}

unsafe extern "C" fn ink_trampoline(
    user: *mut c_void,
    cluster: usize,
    now: raw::ArgandTimeUs,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<State>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let Some(ink) = state.ink.as_mut() {
            unsafe { *color = ink(cluster, now, *color)? };
        }
        Ok(())
    })
}

impl PromptOptions<'_> {
    fn build(
        self,
        failures: CallbackFailures,
    ) -> Result<(raw::ArgandPromptOptions, Box<State>), NativeError> {
        let paints = [self.fill_paint, self.selection_paint, self.ink_paint];
        for paint in paints.iter().flatten() {
            paint.bind_failures(failures.clone());
        }
        let mut state = Box::new(State {
            _editor: self.editor.clone(),
            caret: self.caret_style,
            ink: self.ink,
            failures,
            _paints: paints,
            stars: self.stars.as_ref().map(CellStars::native),
            labels: self
                .labels
                .iter()
                .map(|(label, text)| raw::ArgandPromptLabel {
                    text: bytes(text),
                    ..*label
                })
                .collect(),
            caret_frames: self.caret_frames,
        });
        let user: *mut c_void = ptr::from_mut(&mut *state).cast();
        let mut native = self.options;
        native.editor = self.editor.raw();
        native.keys = if self.stock_keys {
            stock_editor_keys()
        } else {
            ptr::null()
        };
        native.modal = ptr::null_mut();
        native.label_count = state.labels.len();
        native.labels = if state.labels.is_empty() {
            ptr::null()
        } else {
            state.labels.as_ptr()
        };
        native.caret.frames = state.caret_frames.native();
        native.caret.style = state.caret.is_some().then_some(caret_trampoline as _);
        native.caret.user = user;
        native.ink = state.ink.is_some().then_some(ink_trampoline as _);
        native.ink_user = user;
        let paint =
            |slot: &Option<PaintHandle>| slot.as_ref().map_or(ptr::null(), PaintHandle::raw);
        native.fill_paint = paint(&state._paints[0]);
        native.selection_paint = paint(&state._paints[1]);
        native.ink_paint = paint(&state._paints[2]);
        native.stars = state
            .stars
            .as_ref()
            .map_or(ptr::null(), |stars| &stars.record);
        Ok((native, state))
    }
}

impl Tree {
    /// Mount a prompt over an editor. The mount keeps the editor alive and
    /// copies the label strings.
    pub fn mount_prompt(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: PromptOptions<'_>,
    ) -> Result<Node, CallError> {
        let (native, state) = options.build(self.failures())?;
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_prompt_mount(tree, parent, mount, &native, out)
        })?;
        self.keep(&node, Kept::Ink, state);
        Ok(node)
    }

    pub fn set_prompt(&mut self, node: &Node, options: PromptOptions<'_>) -> Result<(), CallError> {
        let (native, state) = options.build(self.failures())?;
        self.call_with(node, |tree, id| unsafe {
            raw::argand_prompt_set(tree, id, &native)
        })?;
        self.keep(node, Kept::Ink, state);
        Ok(())
    }

    /// Replace the whole document and put the caret at a byte offset, as an
    /// accepted draft: the clusters between the common prefix and suffix of
    /// the old and new text are reported as drafted.
    pub fn draft_prompt(&mut self, node: &Node, text: &str, caret: usize) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_prompt_draft(tree, id, bytes(text), caret)
        })
    }

    /// Move the queued input effect records out, oldest first.
    pub fn take_input_effects(&mut self, node: &Node) -> Result<Vec<InputEffect>, CallError> {
        let mut count = 0;
        self.call_with(node, |tree, id| unsafe {
            raw::argand_prompt_input_effects(tree, id, ptr::null_mut(), 0, &mut count)
        })?;
        let mut out = vec![InputEffect::default(); count];
        self.call_with(node, |tree, id| unsafe {
            raw::argand_prompt_input_effects(tree, id, out.as_mut_ptr(), count, &mut count)
        })?;
        out.truncate(count);
        Ok(out)
    }
}
