//! Tab: from one thing to click to the next, for a component that draws its own.
//!
//! A component says while it paints what there is to click, with [`Paint::stop`]. With
//! [`DispatchPolicy::traverse_focus`](crate::DispatchPolicy) Tab goes from one to the next, and Enter and Space do
//! what a click there does. The tree marks the one that has the focus.
use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::tree::Kept;
use crate::{
    bytes, native_error, raw, status, view_str, CallError, NativeError, Node, Paint, Point, Rect,
    Scene, SceneError, Size, Tree,
};
use std::ffi::{c_void, CString};

/// A thing to click. Tab goes by section, then by row, then by column.
#[derive(Clone, Copy, Debug)]
pub struct FocusStop {
    /// In the node's own cells.
    pub bounds: Rect,
    /// What it is, for the program. Two of the same `id` and `data` in one section are one stop, in two parts.
    pub id: i32,
    pub data: i32,
    /// Lower ones come first, whatever their rows.
    pub section: i32,
    /// `ARGAND_STOP_CLICK`, or what is no stop itself: `ARGAND_STOP_COVER` lies over what was said before it,
    /// `ARGAND_STOP_ALONE` begins a dialog that nothing said before can be reached from, `ARGAND_STOP_CHOSEN` is
    /// what the program's own keys have chosen, from which Tab goes on. A click on `ARGAND_STOP_KEY` presses a key:
    /// [`KeyHint::stop`] makes one.
    pub kind: raw::ArgandStopKind,
}

/// Tab is about to go out of a section of a node, or into the node.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FocusReveal {
    /// The section it leaves; [`FocusReveal::BEFORE`] or [`FocusReveal::AFTER`] when it comes from outside.
    pub from: i32,
    /// Shift+Tab.
    pub reverse: bool,
    /// Only a question whether Tab would leave: change nothing.
    pub asking: bool,
}

impl FocusReveal {
    pub const BEFORE: i32 = i32::MIN;
    pub const AFTER: i32 = i32::MAX;
}

/// How a tree shows the focus, and where Tab ends. The default is stock.
#[derive(Clone, Copy, Debug)]
pub struct FocusOptions {
    /// `ARGAND_FOCUS_MARK_AUTOMATIC` is calm: it fills one or two rows and puts a thin line round more;
    /// `EDGE` is strong, a filled edge one cell wide; `FILL`, or `NONE` for a
    /// program that draws its own from [`Tree::focus_stop`].
    pub mark: raw::ArgandFocusMark,
    /// Alpha zero: amber, or blue on light, or another that stands out.
    pub color: raw::ArgandRgba,
    /// After the last stop, and before the first, Tab is not used, for what is around the tree to take.
    pub leaves: bool,
    /// A color the program would like, such as its palette's: taken where it stands out. Unused with a `color`.
    pub accent: raw::ArgandRgba,
    /// The thin line is drawn with `+`, `-` and `|`.
    pub ascii: bool,
}

impl Default for FocusOptions {
    fn default() -> Self {
        Self {
            mark: raw::ARGAND_FOCUS_MARK_AUTOMATIC,
            color: raw::ArgandRgba {
                red: 0,
                green: 0,
                blue: 0,
                alpha: 0,
            },
            leaves: false,
            accent: raw::ArgandRgba {
                red: 0,
                green: 0,
                blue: 0,
                alpha: 0,
            },
            ascii: false,
        }
    }
}

/// The mark called "calm" or "automatic", "fill", "strong" or "edge", or "none".
pub fn focus_mark(name: &str) -> Result<raw::ArgandFocusMark, NativeError> {
    let name = CString::new(name).map_err(|_| native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))?;
    let mut mark = raw::ARGAND_FOCUS_MARK_AUTOMATIC;
    status(unsafe { raw::argand_focus_mark_parse(name.as_ptr(), &mut mark) })?;
    Ok(mark)
}

/// A key that a line of hints names: `text[begin..end]` says so with what the key does, as in "n next".
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct KeyHint {
    pub begin: usize,
    pub end: usize,
    pub key: u32,
    pub modifiers: u32,
    /// So many keys after it belong to it too: 8 for "1-9", and each press of the hint is the next one.
    pub more: u32,
}

impl KeyHint {
    /// The hint drawn at these cells, for [`Paint::stop`]. Give it the section it belongs to.
    pub fn stop(&self, bounds: Rect) -> FocusStop {
        let native = raw::ArgandKeyHint {
            begin: self.begin,
            end: self.end,
            key: self.key,
            modifiers: self.modifiers,
            more: self.more,
        };
        stop_of(&unsafe { raw::argand_key_hint_stop(&native, bounds) })
    }
}

/// The keys of a line such as "n next   ctrl+s save   1-9 palette", in order. Between two hints are two spaces, " · "
/// or " | "; what does not begin with a key names none.
pub fn key_hints(text: &str) -> Result<Vec<KeyHint>, NativeError> {
    let mut count = 0;
    status(unsafe { raw::argand_key_hints(bytes(text), std::ptr::null_mut(), 0, &mut count) })?;
    let empty = raw::ArgandKeyHint {
        begin: 0,
        end: 0,
        key: 0,
        modifiers: 0,
        more: 0,
    };
    let mut found = vec![empty; count];
    status(unsafe {
        raw::argand_key_hints(bytes(text), found.as_mut_ptr(), found.len(), &mut count)
    })?;
    Ok(found
        .iter()
        .map(|hint| KeyHint {
            begin: hint.begin,
            end: hint.end,
            key: hint.key,
            modifiers: hint.modifiers,
            more: hint.more,
        })
        .collect())
}

/// The cells a finger of so many pixels takes where a cell has these, for [`Tree::set_finger_size`];
/// `ARGAND_FINGER_PIXELS` is what a finger needs.
pub fn finger_cells(pixels: f64, cell_width: f64, cell_height: f64) -> Size {
    unsafe { raw::argand_finger_cells(pixels, cell_width, cell_height) }
}

fn stop_of(stop: &raw::ArgandFocusStop) -> FocusStop {
    FocusStop {
        bounds: stop.bounds,
        id: stop.id,
        data: stop.data,
        section: stop.section,
        kind: stop.kind,
    }
}

/// # Safety
/// The tree is live.
unsafe fn pressed_key(tree: *mut raw::ArgandTree) -> Option<(raw::ArgandKeyInput, String)> {
    let mut key = std::mem::MaybeUninit::uninit();
    let mut text = std::mem::MaybeUninit::uninit();
    // SAFETY: the tree fills both when it answers true, and lends the text until its next call.
    unsafe {
        raw::argand_tree_take_pressed_key(tree, key.as_mut_ptr(), text.as_mut_ptr())
            .then(|| (key.assume_init(), view_str(text.assume_init()).to_owned()))
    }
}

impl Scene {
    /// [`Tree::take_pressed_key`] for a scene.
    pub fn take_pressed_key(&mut self) -> Option<(raw::ArgandKeyInput, String)> {
        unsafe { pressed_key(raw::argand_scene_tree(self.raw())) }
    }

    /// [`Tree::set_finger_size`] for a scene.
    pub fn set_finger_size(&mut self, cells: Size) -> Result<(), SceneError> {
        self.finish(unsafe {
            raw::argand_tree_set_finger_size(raw::argand_scene_tree(self.raw()), cells)
        })
    }

    /// Whether every key that is pressed is let go in a later event (`Tree::set_key_releases`).
    pub fn set_key_releases(&mut self, come: bool) -> Result<(), SceneError> {
        self.finish(unsafe { raw::argand_tree_set_key_releases(raw::argand_scene_tree(self.raw()), come) })
    }
}

struct Revealer<F> {
    reveal: F,
    failures: CallbackFailures,
}

unsafe extern "C" fn reveal<F>(
    user: *mut c_void,
    asked: *const raw::ArgandFocusReveal,
    section: *mut i32,
) -> bool
where
    F: FnMut(FocusReveal) -> Option<i32>,
{
    // SAFETY: the tree keeps the state as long as the node has the revealer, and lends both others for the call.
    let state = unsafe { &mut *user.cast::<Revealer<F>>() };
    let asked = unsafe { &*asked };
    let mut found = None;
    let done = callback(&state.failures, CallbackPhase::Event, || {
        found = (state.reveal)(FocusReveal {
            from: asked.from,
            reverse: asked.reverse,
            asking: asked.asking,
        });
        Ok(())
    });
    match found {
        Some(next) if done == raw::ARGAND_RESULT_OK => {
            unsafe { *section = next };
            true
        }
        _ => false,
    }
}

impl Paint<'_> {
    /// Say that there is something to click. It holds until the node is painted again.
    pub fn stop(&mut self, stop: &FocusStop) -> Result<(), NativeError> {
        let native = raw::ArgandFocusStop {
            bounds: stop.bounds,
            id: stop.id,
            data: stop.data,
            section: stop.section,
            kind: stop.kind,
        };
        status(unsafe { raw::argand_paint_stop(self.native, &native) })
    }
}

impl FocusOptions {
    pub(crate) fn native(&self) -> raw::ArgandFocusOptions {
        raw::ArgandFocusOptions {
            mark: self.mark,
            color: self.color,
            leaves: self.leaves,
            accent: self.accent,
            ascii: self.ascii,
        }
    }
}

impl From<raw::ArgandFocusOptions> for FocusOptions {
    fn from(native: raw::ArgandFocusOptions) -> Self {
        Self {
            mark: native.mark,
            color: native.color,
            leaves: native.leaves,
            accent: native.accent,
            ascii: native.ascii,
        }
    }
}

impl Tree {
    /// What a node does with Tab: `ARGAND_TAB_AUTOMATIC`; `KEPT` by an editor in which Tab writes; `TAKEN` from an
    /// editor that Tab leaves; `INNER` for a component that shows a tree of its own; `PASSED` by.
    pub fn set_tab(&mut self, node: &Node, tab: raw::ArgandTabUse) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_tab(tree, id, tab)
        })
    }

    pub fn tab(&self, node: &Node) -> Result<raw::ArgandTabUse, NativeError> {
        let id = self.id(node)?;
        Ok(unsafe { raw::argand_tree_tab(self.raw(), id) })
    }

    /// Let Tab reach what a node does not show yet. The closure begins to bring the section next to `from` into view
    /// and returns it, when there is one that is not shown; the focus waits until it has a stop. `None`: the tree
    /// goes on with what is shown.
    pub fn set_focus_reveal<F>(&mut self, node: &Node, revealer: Option<F>) -> Result<(), CallError>
    where
        F: FnMut(FocusReveal) -> Option<i32> + 'static,
    {
        let mut state = revealer.map(|reveal| {
            Box::new(Revealer {
                reveal,
                failures: self.failures(),
            })
        });
        let (function, user): (raw::ArgandFocusRevealer, *mut c_void) = match state.as_deref_mut() {
            Some(state) => (Some(reveal::<F>), std::ptr::from_mut(state).cast()),
            None => (None, std::ptr::null_mut()),
        };
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_focus_reveal(tree, id, function, user)
        })?;
        match state {
            Some(state) => self.keep(node, Kept::Reveal, state),
            None => self.unkeep(node, Kept::Reveal),
        }
        Ok(())
    }

    pub fn set_focus_options(&mut self, options: &FocusOptions) -> Result<(), CallError> {
        let native = options.native();
        self.finish(unsafe { raw::argand_tree_set_focus_options(self.raw(), &native) })
    }

    pub fn focus_options(&self) -> FocusOptions {
        unsafe { raw::argand_tree_focus_options(self.raw()) }.into()
    }

    /// The stop that has the focus and its node. `None` when none has, or the pointer was used since.
    pub fn focus_stop(&self) -> Option<(Node, FocusStop)> {
        let mut id = std::mem::MaybeUninit::uninit();
        let mut stop = std::mem::MaybeUninit::uninit();
        if !unsafe { raw::argand_tree_focus_stop(self.raw(), id.as_mut_ptr(), stop.as_mut_ptr()) } {
            return None;
        }
        // SAFETY: the tree fills both when it answers true.
        let stop: raw::ArgandFocusStop = unsafe { stop.assume_init() };
        let id = unsafe { id.assume_init() };
        Some((self.node(id), stop_of(&stop)))
    }

    /// What a press at this cell of the tree is on: the node and its stop there, `None` for a node that says no stops
    /// and so takes every press on it. `None` for both where nothing can be pressed. For a pointer that changes its
    /// shape.
    pub fn stop_at(&self, at: Point) -> Option<(Node, Option<FocusStop>)> {
        let mut id = std::mem::MaybeUninit::uninit();
        let mut stop = std::mem::MaybeUninit::uninit();
        if !unsafe { raw::argand_tree_stop_at(self.raw(), at, id.as_mut_ptr(), stop.as_mut_ptr()) }
        {
            return None;
        }
        // SAFETY: the tree fills both when it answers true.
        let stop: raw::ArgandFocusStop = unsafe { stop.assume_init() };
        let id = unsafe { id.assume_init() };
        Some((
            self.node(id),
            (stop.bounds.size.columns > 0).then(|| stop_of(&stop)),
        ))
    }

    /// The key that a press of a hint has made since the last call, with the text it types, for
    /// [`Input::Key`](crate::Input). A loop of your own asks after each dispatch, until there is none; the library's
    /// hosts do it by themselves.
    pub fn take_pressed_key(&mut self) -> Option<(raw::ArgandKeyInput, String)> {
        unsafe { pressed_key(self.raw()) }
    }

    /// Make each hint of a key at least this large to press, however small it is drawn ([`finger_cells`]). A host sets
    /// it before the events of a finger, and to zero before those of a mouse.
    pub fn set_finger_size(&mut self, cells: Size) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_finger_size(self.raw(), cells) })
    }

    pub fn finger_size(&self) -> Size {
        unsafe { raw::argand_tree_finger_size(self.raw()) }
    }

    /// Whether the focus was moved by a key, and not by the pointer since.
    pub fn focus_by_key(&self) -> bool {
        unsafe { raw::argand_tree_focus_by_key(self.raw()) }
    }

    /// Whether Tab, or Shift+Tab, would now go out of the tree ([`FocusOptions::leaves`]).
    pub fn tab_leaves(&mut self, reverse: bool) -> Result<bool, CallError> {
        let leaves = unsafe { raw::argand_tree_tab_leaves(self.raw(), reverse) };
        self.finish(raw::ARGAND_RESULT_OK).map(|()| leaves)
    }

    /// The focus is elsewhere: the next Tab comes to the first stop, Shift+Tab to the last.
    pub fn focus_outside(&mut self) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_focus_outside(self.raw()) })
    }
}
