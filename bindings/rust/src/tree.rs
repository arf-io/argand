use crate::component::{self, CallbackFailure, CallbackFailures, Component, MountOptions};
use crate::{
    bytes, ensure_abi, native_error, raw, status, view_str, DispatchError, DispatchPolicy, Frame, FrameMut,
    Input, Letters, NativeError, Rect, Size,
};
use std::any::Any;
use std::cell::RefCell;
use std::fmt;
use std::mem::{self, MaybeUninit};
use std::ptr::{self, NonNull};
use std::rc::{Rc, Weak};

/// A native operation can report an error and deliver callback failures.
#[derive(Debug)]
pub struct CallError {
    pub native: Option<NativeError>,
    pub callbacks: Vec<CallbackFailure>,
}

impl From<NativeError> for CallError {
    fn from(error: NativeError) -> Self {
        Self {
            native: Some(error),
            callbacks: Vec::new(),
        }
    }
}

impl fmt::Display for CallError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        if let Some(error) = self.native {
            write!(f, "{error}")
        } else {
            write!(f, "{} Argand callback failure(s)", self.callbacks.len())
        }
    }
}

impl std::error::Error for CallError {}

/// A line of text with all it can have.
#[derive(Clone, Copy, Default)]
pub struct Label<'a> {
    pub text: &'a str,
    pub style: raw::ArgandLabelStyle,
    /// The address it leads to, empty for nowhere.
    pub link: &'a str,
    /// How its letters look.
    pub letters: Letters,
    /// It is a line of hints, "n next   esc back": each can be pressed, by
    /// pointer, finger or Tab and Enter, and does what its key does. Mount it
    /// hit-testable for the pointer and focusable for Tab.
    pub keys: bool,
}

impl<'a> Label<'a> {
    /// Text that leads nowhere, in plain letters.
    pub fn new(text: &'a str, style: raw::ArgandLabelStyle) -> Self {
        Self {
            text,
            style,
            ..Self::default()
        }
    }

    pub(crate) fn native(&self) -> raw::ArgandLabelOptions {
        raw::ArgandLabelOptions {
            text: bytes(self.text),
            style: self.style,
            link: bytes(self.link),
            letters: self.letters.0,
            keys: self.keys,
        }
    }
}

#[derive(Clone, Debug)]
pub struct Node {
    id: raw::ArgandNodeId,
    tree: Weak<()>,
}

impl PartialEq for Node {
    fn eq(&self, other: &Self) -> bool {
        self.tree.ptr_eq(&other.tree)
            && self.id.slot == other.id.slot
            && self.id.generation == other.id.generation
    }
}

impl Eq for Node {}

pub struct Geometry {
    pub parent: Option<Node>,
    pub bounds: Rect,
    pub clip: Rect,
    pub placed: bool,
    pub enabled: bool,
}

#[derive(Debug)]
pub struct Dispatch {
    pub target: Option<Node>,
    pub reserved: bool,
    pub consumed: bool,
    pub text_delivered: bool,
    /// Text was copied or cut: [`Tree::copied`] has it.
    pub copied: bool,
}

pub struct Intent<'tree> {
    pub source: Node,
    pub kind: u32,
    pub payload: &'tree [u8],
}

/// The kinds of Rust state a node keeps for the native tree. A node holds at
/// most one value of each kind; replacing a kind drops the earlier value.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Kept {
    Hook,
    Retained,
    Background,
    /// Used by the optional modules.
    #[allow(dead_code)]
    Content,
    Ink,
    Reveal,
}

struct KeptEntry {
    id: raw::ArgandNodeId,
    kind: Kept,
    value: Box<dyn Any>,
}

/// An owned, caller-driven component tree. Cell and intent borrows are scoped
/// to immutable borrows of this tree.
pub struct Tree {
    native: Option<NonNull<raw::ArgandTree>>,
    identity: Rc<()>,
    failures: CallbackFailures,
    // Declared last: native borrows of this state end when the tree is
    // destroyed in `Drop`, before the fields drop.
    kept: Vec<KeptEntry>,
    post_process: Option<Box<dyn Any>>,
    pub(crate) color_map: Option<crate::ColorMap>,
}

fn root() -> raw::ArgandNodeId {
    raw::ArgandNodeId {
        tree: ptr::null(),
        slot: 0,
        generation: 0,
    }
}

struct PostProcess<F> {
    process: F,
    failures: CallbackFailures,
}

unsafe extern "C" fn post_process<F>(
    user: *mut std::ffi::c_void,
    frame: *mut raw::ArgandFrame,
    now: raw::ArgandTimeUs,
    motion: raw::ArgandMotionPolicy,
) -> raw::ArgandResult
where
    F: FnMut(&mut FrameMut<'_>, u64, raw::ArgandMotionPolicy) -> Result<(), NativeError>,
{
    let state = unsafe { &mut *user.cast::<PostProcess<F>>() };
    let failures = Rc::clone(&state.failures);
    component::callback(&failures, component::CallbackPhase::Frame, || {
        let mut view = unsafe { FrameMut::from_raw(frame) };
        (state.process)(&mut view, now, motion)
    })
}

impl Tree {
    pub fn new() -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut pointer = ptr::null_mut();
        status(unsafe { raw::argand_tree_create(ptr::null(), &mut pointer) })?;
        Ok(Self {
            native: Some(
                NonNull::new(pointer).expect("successful tree creation returned no handle"),
            ),
            identity: Rc::new(()),
            failures: Rc::new(RefCell::new(Vec::new())),
            kept: Vec::new(),
            post_process: None,
            color_map: None,
        })
    }

    /// The failure list shared by this tree's native callbacks.
    pub(crate) fn failures(&self) -> CallbackFailures {
        Rc::clone(&self.failures)
    }

    /// Keep Rust state the native node borrows, for as long as the node and
    /// its replacement allow. Dropped state is released after the native
    /// side no longer refers to it.
    pub(crate) fn keep(&mut self, node: &Node, kind: Kept, value: Box<dyn Any>) {
        self.prune();
        let id = node.id;
        let same = |entry: &KeptEntry| {
            entry.kind == kind && entry.id.slot == id.slot && entry.id.generation == id.generation
        };
        if let Some(entry) = self.kept.iter_mut().find(|entry| same(entry)) {
            entry.value = value;
        } else {
            self.kept.push(KeptEntry { id, kind, value });
        }
    }

    /// Keep a value alive for as long as a node exists, such as a closure
    /// handle a native record points at. Retaining never replaces.
    pub fn retain(&mut self, node: &Node, value: impl Any) {
        self.prune();
        self.kept.push(KeptEntry {
            id: node.id,
            kind: Kept::Retained,
            value: Box::new(value),
        });
    }

    /// Release the state of one kind kept for a node.
    pub(crate) fn unkeep(&mut self, node: &Node, kind: Kept) {
        let id = node.id;
        self.kept.retain(|entry| {
            !(entry.kind == kind
                && entry.id.slot == id.slot
                && entry.id.generation == id.generation)
        });
    }

    /// Release state kept for nodes that no longer exist.
    fn prune(&mut self) {
        let native = self.raw();
        self.kept.retain(|entry| {
            let mut out = MaybeUninit::uninit();
            let result = unsafe { raw::argand_tree_geometry(native, entry.id, out.as_mut_ptr()) };
            result == raw::ARGAND_RESULT_OK
        });
    }

    /// Mount through a native function with the stock result handling.
    pub(crate) fn mount_with(
        &mut self,
        parent: Option<&Node>,
        mount: impl FnOnce(
            *mut raw::ArgandTree,
            raw::ArgandNodeId,
            *mut raw::ArgandNodeId,
        ) -> raw::ArgandResult,
    ) -> Result<Node, CallError> {
        // The caller passes borrowed options that outlive this call, and the
        // native mount function copies what the node keeps.
        unsafe { self.mount_native(parent, mount) }
    }

    /// Mount through a native function that takes a node of this tree as its
    /// container, such as pushing a modal layer onto a stack.
    pub(crate) fn mount_with_node(
        &mut self,
        container: &Node,
        mount: impl FnOnce(
            *mut raw::ArgandTree,
            raw::ArgandNodeId,
            *mut raw::ArgandNodeId,
        ) -> raw::ArgandResult,
    ) -> Result<Node, CallError> {
        let id = self.id(container)?;
        let mut out = root();
        let result = mount(self.raw(), id, &mut out);
        self.finish(result)?;
        let node = self.node(out);
        self.geometry(&node)?;
        Ok(node)
    }

    /// A node of this tree from a native id, or `None` for the zero id.
    pub(crate) fn node_from(&self, id: raw::ArgandNodeId) -> Option<Node> {
        self.optional_node(id)
    }

    /// Call a native node operation with the stock result handling.
    pub(crate) fn call_with(
        &mut self,
        node: &Node,
        operation: impl FnOnce(*mut raw::ArgandTree, raw::ArgandNodeId) -> raw::ArgandResult,
    ) -> Result<(), CallError> {
        unsafe { self.call_native(node, operation) }
    }

    /// Read native node state through an immutable borrow of the tree.
    pub(crate) fn read_with(
        &self,
        node: &Node,
        operation: impl FnOnce(*const raw::ArgandTree, raw::ArgandNodeId) -> raw::ArgandResult,
    ) -> Result<(), NativeError> {
        let id = self.id(node)?;
        status(operation(self.raw(), id))
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandTree {
        self.native.expect("live tree").as_ptr()
    }

    pub(crate) fn node(&self, id: raw::ArgandNodeId) -> Node {
        Node {
            id,
            tree: Rc::downgrade(&self.identity),
        }
    }

    fn optional_node(&self, id: raw::ArgandNodeId) -> Option<Node> {
        (!id.tree.is_null()).then(|| self.node(id))
    }

    pub(crate) fn id(&self, node: &Node) -> Result<raw::ArgandNodeId, NativeError> {
        let identity = node
            .tree
            .upgrade()
            .ok_or_else(|| native_error(raw::ARGAND_RESULT_STALE_REFERENCE))?;
        if !Rc::ptr_eq(&identity, &self.identity) {
            return Err(native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT));
        }
        Ok(node.id)
    }

    fn parent(&self, parent: Option<&Node>) -> Result<raw::ArgandNodeId, NativeError> {
        parent.map_or_else(|| Ok(root()), |node| self.id(node))
    }

    pub(crate) fn finish(&self, result: raw::ArgandResult) -> Result<(), CallError> {
        let callbacks = mem::take(&mut *self.failures.borrow_mut());
        let native = status(result).err();
        if native.is_some() || !callbacks.is_empty() {
            Err(CallError { native, callbacks })
        } else {
            Ok(())
        }
    }

    /// Mount a component and transfer its Rust-owned state to the tree.
    /// A failed mount drops the component before returning.
    pub fn mount<C: Component>(
        &mut self,
        parent: Option<&Node>,
        options: MountOptions,
        component: C,
    ) -> Result<Node, CallError> {
        let parent = self.parent(parent)?;
        let boxed = Box::new(component::State {
            value: component,
            failures: Rc::clone(&self.failures),
        });
        let pointer = Box::into_raw(boxed);
        let mut id = root();
        let result = unsafe {
            raw::argand_tree_mount(
                self.raw(),
                parent,
                &component::ops::<C>(),
                pointer.cast(),
                options,
                &mut id,
            )
        };
        if result != raw::ARGAND_RESULT_OK {
            // A failed mount never transfers ownership to the native tree.
            drop(unsafe { Box::from_raw(pointer) });
        }
        self.finish(result)?;
        Ok(self.node(id))
    }

    /// Run an installed native mount function and attach the result to this tree.
    ///
    /// # Safety
    /// The closure must call a compatible native mount function using the
    /// supplied pointers and return its result. It must honor the function's
    /// input lifetimes, complete without unwinding, and leave the tree alive.
    pub unsafe fn mount_native(
        &mut self,
        parent: Option<&Node>,
        mount: impl FnOnce(
            *mut raw::ArgandTree,
            raw::ArgandNodeId,
            *mut raw::ArgandNodeId,
        ) -> raw::ArgandResult,
    ) -> Result<Node, CallError> {
        let parent = self.parent(parent)?;
        let mut id = root();
        let result = mount(self.raw(), parent, &mut id);
        self.finish(result)?;
        let node = self.node(id);
        self.geometry(&node)?;
        Ok(node)
    }

    /// Run a native operation with a node belonging to this tree.
    ///
    /// # Safety
    /// The closure must respect the native operation's argument and ownership
    /// contracts, complete without unwinding, and leave the tree alive.
    /// Native tree access through the supplied pointer ends with the closure.
    pub unsafe fn call_native(
        &mut self,
        node: &Node,
        operation: impl FnOnce(*mut raw::ArgandTree, raw::ArgandNodeId) -> raw::ArgandResult,
    ) -> Result<(), CallError> {
        let id = self.id(node)?;
        self.finish(operation(self.raw(), id))
    }

    pub fn mount_label(
        &mut self,
        parent: Option<&Node>,
        options: MountOptions,
        text: &str,
        style: raw::ArgandLabelStyle,
    ) -> Result<Node, CallError> {
        self.mount_label_with(parent, options, &Label::new(text, style))
    }

    pub fn set_label(
        &mut self,
        node: &Node,
        text: &str,
        style: raw::ArgandLabelStyle,
    ) -> Result<(), CallError> {
        self.set_label_with(node, &Label::new(text, style))
    }

    /// A label with a link, letters, or both.
    pub fn mount_label_with(
        &mut self,
        parent: Option<&Node>,
        options: MountOptions,
        label: &Label<'_>,
    ) -> Result<Node, CallError> {
        let label = label.native();
        unsafe {
            self.mount_native(parent, |tree, parent, out| {
                raw::argand_label_mount(tree, parent, options, &label, out)
            })
        }
    }

    /// Change all of a label: what is left out of it is gone.
    pub fn set_label_with(&mut self, node: &Node, label: &Label<'_>) -> Result<(), CallError> {
        let label = label.native();
        unsafe { self.call_native(node, |tree, id| raw::argand_label_set(tree, id, &label)) }
    }

    /// A label that leads to an address: printable ASCII without spaces, or empty for nowhere.
    pub fn mount_link(
        &mut self,
        parent: Option<&Node>,
        options: MountOptions,
        text: &str,
        style: raw::ArgandLabelStyle,
        address: &str,
    ) -> Result<Node, CallError> {
        let label = Label {
            link: address,
            ..Label::new(text, style)
        };
        self.mount_label_with(parent, options, &label)
    }

    /// Change a label's text and where it leads. [`Tree::set_label`] leaves it leading nowhere.
    pub fn set_link(
        &mut self,
        node: &Node,
        text: &str,
        style: raw::ArgandLabelStyle,
        address: &str,
    ) -> Result<(), CallError> {
        let label = Label {
            link: address,
            ..Label::new(text, style)
        };
        self.set_label_with(node, &label)
    }

    pub fn mount_box(
        &mut self,
        parent: Option<&Node>,
        options: MountOptions,
        kind: raw::ArgandBoxLayoutKind,
        padding: raw::ArgandBoxInsets,
    ) -> Result<Node, CallError> {
        let parent = self.parent(parent)?;
        let layout = raw::ArgandBoxLayout {
            kind,
            padding,
            gap: 0,
            horizontal: raw::ARGAND_ALIGN_START,
            vertical: raw::ARGAND_ALIGN_START,
            fallback: raw::ArgandBoxItem {
                columns: raw::ArgandExtentRange {
                    min: 0,
                    max: 0,
                    bounded: false,
                },
                rows: raw::ArgandExtentRange {
                    min: 0,
                    max: 0,
                    bounded: false,
                },
                grow_columns: false,
                grow_rows: false,
            },
            items: ptr::null(),
            item_count: 0,
            ..Default::default()
        };
        let mut id = root();
        let result =
            unsafe { raw::argand_box_layout_mount(self.raw(), parent, options, &layout, &mut id) };
        self.finish(result)?;
        Ok(self.node(id))
    }

    pub fn remove(&mut self, node: &Node) -> Result<(), CallError> {
        let id = self.id(node)?;
        let result = self.finish(unsafe { raw::argand_tree_remove(self.raw(), id) });
        self.prune();
        result
    }

    /// The node the latest positioned pointer event hit, for styling.
    pub fn hover(&self) -> Option<Node> {
        self.optional_node(unsafe { raw::argand_tree_hover(self.raw()) })
    }

    /// The node a still-held press went down on.
    pub fn pressed(&self) -> Option<Node> {
        self.optional_node(unsafe { raw::argand_tree_pressed(self.raw()) })
    }

    pub fn set_mount_options(
        &mut self,
        node: &Node,
        options: MountOptions,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_mount_options(tree, id, options)
        })
    }

    pub fn mount_options(&self, node: &Node) -> Result<MountOptions, NativeError> {
        let mut out = MountOptions::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_tree_mount_options(tree, id, &mut out)
        })?;
        Ok(out)
    }

    pub fn invalidate(
        &mut self,
        node: &Node,
        flags: raw::ArgandInvalidation,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_invalidate(tree, id, flags)
        })
    }

    /// Run a closure on each frame a publish has painted, before it becomes
    /// the published frame: palette reduction, a tint, a dim, a custom pass.
    /// A failure fails the publish and keeps the last frame. `None` clears it.
    pub fn set_post_process<F>(&mut self, process: Option<F>) -> Result<(), CallError>
    where
        F: FnMut(&mut FrameMut<'_>, u64, raw::ArgandMotionPolicy) -> Result<(), NativeError>
            + 'static,
    {
        let mut state = process.map(|process| {
            Box::new(PostProcess {
                process,
                failures: self.failures(),
            })
        });
        let result = unsafe {
            match state.as_mut() {
                Some(state) => raw::argand_tree_set_post_process(
                    self.raw(),
                    Some(post_process::<F>),
                    ptr::from_mut(&mut **state).cast(),
                ),
                None => raw::argand_tree_set_post_process(self.raw(), None, ptr::null_mut()),
            }
        };
        self.finish(result)?;
        self.post_process = state.map(|state| state as Box<dyn Any>);
        Ok(())
    }

    pub fn tick(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_tick(self.raw(), now, motion) })
    }

    /// The time of the last tick. A tick to an earlier one is refused.
    pub fn time(&self) -> u64 {
        unsafe { raw::argand_tree_time(self.raw()) }
    }

    pub fn next_update(&self) -> Option<u64> {
        let deadline = unsafe { raw::argand_tree_next_update(self.raw()) };
        deadline.scheduled.then_some(deadline.at)
    }

    /// What waits for the next publish: nothing, paint or layout.
    pub fn pending(&self) -> raw::ArgandInvalidation {
        unsafe { raw::argand_tree_pending(self.raw()) }
    }

    pub fn publish(&mut self, size: Size) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_publish(self.raw(), size) })
    }

    pub fn frame(&self) -> Option<Frame<'_>> {
        let frame = unsafe { raw::argand_tree_frame(self.raw()) };
        (!frame.is_null()).then(|| unsafe { Frame::from_raw(frame) })
    }

    pub fn geometry(&self, node: &Node) -> Result<Geometry, NativeError> {
        let mut out = MaybeUninit::uninit();
        status(unsafe { raw::argand_tree_geometry(self.raw(), self.id(node)?, out.as_mut_ptr()) })?;
        let geometry = unsafe { out.assume_init() };
        Ok(Geometry {
            parent: self.optional_node(geometry.parent),
            bounds: geometry.bounds,
            clip: geometry.clip,
            placed: geometry.placed,
            enabled: geometry.enabled,
        })
    }

    pub fn set_focus(&mut self, node: Option<&Node>) -> Result<(), CallError> {
        let id = self.parent(node)?;
        self.finish(unsafe { raw::argand_tree_set_focus(self.raw(), id) })
    }

    pub fn focus(&self) -> Option<Node> {
        self.optional_node(unsafe { raw::argand_tree_focus(self.raw()) })
    }

    pub fn capture(&self, pointer: u64) -> Option<Node> {
        self.optional_node(unsafe { raw::argand_tree_capture(self.raw(), pointer) })
    }

    pub fn dispatch(
        &mut self,
        at: u64,
        input: Input<'_>,
        policy: DispatchPolicy<'_>,
    ) -> Result<Dispatch, DispatchError> {
        let (event, text) = input.native(at);
        let policy = policy.native();
        // A null native target has slot zero. This sentinel identifies the
        // unchanged report on pre-admission failure without reading padding.
        let mut out = raw::ArgandDispatchResult {
            target: raw::ArgandNodeId {
                tree: ptr::null(),
                slot: u32::MAX,
                generation: 0,
            },
            reserved: false,
            consumed: false,
            text_delivered: false,
            copied: false,
        };
        let result =
            unsafe { raw::argand_tree_dispatch(self.raw(), &event, text, &policy, &mut out) };
        let delivery = (out.target.slot != u32::MAX).then(|| Dispatch {
            target: self.optional_node(out.target),
            reserved: out.reserved,
            consumed: out.consumed,
            text_delivered: out.text_delivered,
            copied: out.copied,
        });
        match self.finish(result) {
            Ok(()) => Ok(delivery.expect("admitted dispatch returned no report")),
            Err(cause) => Err(DispatchError { cause, delivery }),
        }
    }

    pub fn paste(&mut self, at: u64, text: &str) -> Result<Dispatch, DispatchError> {
        self.dispatch(at, Input::Paste(text), DispatchPolicy::default())
    }

    /// The text last copied or cut in this tree, empty before the first.
    pub fn copied(&self) -> &str {
        unsafe { view_str(raw::argand_tree_copied(self.raw())) }
    }

    /// Copy text for the program itself, as a Copy button does. The next
    /// dispatch reports it as copied, and so does a host that is stepped.
    pub fn copy(&mut self, text: &str) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_copy(self.raw(), bytes(text)) })
    }

    /// Whether a paste would go into something now.
    pub fn takes_text(&mut self) -> Result<bool, CallError> {
        let takes = unsafe { raw::argand_tree_takes_text(self.raw()) };
        self.finish(raw::ARGAND_RESULT_OK).map(|()| takes)
    }

    pub fn peek_intent(&self) -> Option<Intent<'_>> {
        let mut out = MaybeUninit::uninit();
        if !unsafe { raw::argand_tree_peek_intent(self.raw(), out.as_mut_ptr()) } {
            return None;
        }
        let out = unsafe { out.assume_init() };
        let payload = if out.payload.count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(out.payload.data.cast(), out.payload.count) }
        };
        Some(Intent {
            source: self.node(out.source),
            kind: out.kind,
            payload,
        })
    }

    pub fn pop_intent(&mut self) {
        unsafe { raw::argand_tree_pop_intent(self.raw()) };
    }

    /// Close the tree and return any failures delivered during disposal.
    pub fn close(mut self) -> Result<(), CallError> {
        self.destroy();
        self.finish(raw::ARGAND_RESULT_OK)
    }

    fn destroy(&mut self) {
        if let Some(tree) = self.native.take() {
            unsafe { raw::argand_tree_destroy(tree.as_ptr()) };
        }
        self.kept.clear();
        self.post_process = None;
        self.color_map = None;
    }
}

impl Drop for Tree {
    fn drop(&mut self) {
        self.destroy();
    }
}
