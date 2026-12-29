//! Window presentation: the modal layer stack, window chrome controls and
//! shades, and the stage widgets (status areas) that post timed messages.

use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::controls::PanelBackground;
use crate::shade::{shade_trampoline, ShadeFn, ShadeState, SubcellState};
use crate::tree::Kept;
use crate::{
    bytes, raw, status, BorderGlyphs, CallError, CellStyle, Glyph, MountOptions,
    NativeError, Node, Point, Rect, Size, Tree,
};
use std::ffi::c_void;

pub use raw::{
    ArgandStatusAreaOptions as StatusAreaOptions, ArgandStatusRecord as StatusRecord,
    ArgandTint as Tint,
};

/// One pushed modal layer: it covers the whole stack above what is beneath,
/// paints its backdrop there, captures pointer input outside its content and
/// turns Escape into `ARGAND_INTENT_MODAL_DISMISS` when dismissible.
#[derive(Default)]
pub struct ModalLayer {
    /// Where the layer's content is placed, in stack coordinates.
    pub bounds: Rect,
    pub dismissible: bool,
    /// A shade over everything beneath; it can be translucent glass, a tint or
    /// a procedural paint.
    pub backdrop: Option<PanelBackground>,
}

enum BackdropState {
    Shade(Box<ShadeState<Box<ShadeFn>>>),
    Subcells(Box<SubcellState>),
}

impl ModalLayer {
    fn native(
        self,
        failures: &CallbackFailures,
    ) -> (raw::ArgandModalLayerOptions, Option<BackdropState>) {
        let mut state = self.backdrop.map(|backdrop| match backdrop {
            PanelBackground::Shade(shade) => {
                BackdropState::Shade(Box::new(ShadeState::new(shade, failures.clone())))
            }
            PanelBackground::Subcells(paint) => {
                BackdropState::Subcells(SubcellState::new(paint, failures.clone()))
            }
        });
        let (backdrop, backdrop_context) = match state.as_mut() {
            None => (None, std::ptr::null_mut()),
            Some(BackdropState::Shade(shade)) => (
                Some(shade_trampoline::<Box<ShadeFn>> as _),
                std::ptr::from_mut(&mut **shade).cast::<c_void>(),
            ),
            Some(BackdropState::Subcells(paint)) => {
                let (shade, context) = paint.shade();
                (shade, context)
            }
        };
        (
            raw::ArgandModalLayerOptions {
                bounds: self.bounds,
                dismissible: self.dismissible,
                backdrop,
                backdrop_context,
            },
            state,
        )
    }
}

/// One control of a window's title bar chrome.
#[derive(Clone, Copy, Debug, Default)]
pub struct WindowControl<'a> {
    /// `raw::ARGAND_WINDOW_ACTION_CLOSE` and the rest of `ArgandWindowAction`.
    pub action: raw::ArgandWindowAction,
    pub glyph: Glyph,
    pub label: &'a str,
    pub ink: CellStyle,
    pub framed: bool,
    pub border: BorderGlyphs,
}

/// Window chrome: a row of controls. A press and release on one raises
/// `ARGAND_INTENT_WINDOW_CHROME` with the control's index, eight bytes, least
/// significant first.
#[derive(Clone, Debug, Default)]
pub struct WindowChrome<'a> {
    pub controls: Vec<WindowControl<'a>>,
    /// `raw::ARGAND_WINDOW_CHROME_RIGHT` or `ARGAND_WINDOW_CHROME_LEFT`.
    pub side: raw::ArgandWindowChromeSide,
    /// The size of one control.
    pub control: Size,
    pub inset: u32,
    pub gap: u32,
    pub top: u32,
    pub placement: raw::ArgandWindowChromePlacement,
}

/// The native record and the controls it borrows; both live while the record is used.
struct NativeChrome {
    record: raw::ArgandWindowChrome,
    _controls: Vec<raw::ArgandWindowControl>,
}

impl WindowChrome<'_> {
    fn native(&self) -> NativeChrome {
        let controls: Vec<raw::ArgandWindowControl> = self
            .controls
            .iter()
            .map(|control| raw::ArgandWindowControl {
                action: control.action,
                glyph: control.glyph,
                label: bytes(control.label),
                ink: control.ink,
                framed: control.framed,
                border: control.border,
            })
            .collect();
        let record = raw::ArgandWindowChrome {
            controls: if controls.is_empty() {
                std::ptr::null()
            } else {
                controls.as_ptr()
            },
            count: controls.len(),
            side: self.side,
            control: self.control,
            inset: self.inset,
            gap: self.gap,
            top: self.top,
            placement: self.placement,
        };
        NativeChrome {
            record,
            _controls: controls,
        }
    }

    /// The rectangle of each control within a title bar of `width` columns.
    pub fn layout(&self, width: u32) -> Result<Vec<Rect>, NativeError> {
        let native = self.native();
        let mut out = vec![Rect::default(); self.controls.len()];
        status(unsafe {
            raw::argand_window_chrome_layout(&native.record, width, out.as_mut_ptr(), out.len())
        })?;
        Ok(out)
    }

    /// The control under a point of a title bar of `width` columns.
    pub fn hit(&self, width: u32, point: Point) -> Result<Option<usize>, NativeError> {
        let native = self.native();
        let mut index = usize::MAX;
        status(unsafe { raw::argand_window_chrome_hit(&native.record, width, point, &mut index) })?;
        Ok((index != usize::MAX && index < self.controls.len()).then_some(index))
    }
}

/// An intent a stock component raised, with the typed fields an event rule may
/// have attached, borrowed from the tree until it is popped.
pub struct EventIntent<'tree> {
    pub intent: crate::Intent<'tree>,
    /// The fields of a typed payload; `None` for a byte payload.
    pub fields: Option<&'tree [raw::ArgandIntentField]>,
    native: raw::ArgandEventIntentView,
}

impl EventIntent<'_> {
    /// Decode a status area's action activation.
    pub fn status_event(&self) -> Result<raw::ArgandStatusEvent, NativeError> {
        let mut out = raw::ArgandStatusEvent::default();
        status(unsafe { raw::argand_status_event_decode(self.native, &mut out) })?;
        Ok(out)
    }

    /// Decode a person's act on a notification card: an action performed, or
    /// the card dismissed (action zero).
    pub fn notification_event(&self) -> Result<raw::ArgandNotificationEvent, NativeError> {
        let mut out = raw::ArgandNotificationEvent::default();
        status(unsafe { raw::argand_notification_event_decode(self.native, &mut out) })?;
        Ok(out)
    }

    /// Decode what a person did with a table.
    pub fn table_event(&self) -> Result<raw::ArgandTableEvent, NativeError> {
        let mut out = raw::ArgandTableEvent::default();
        status(unsafe { raw::argand_table_event_decode(self.native, &mut out) })?;
        Ok(out)
    }

    /// Decode what a person did with lanes.
    pub fn lanes_event(&self) -> Result<raw::ArgandLanesEvent, NativeError> {
        let mut out = raw::ArgandLanesEvent::default();
        status(unsafe { raw::argand_lanes_event_decode(self.native, &mut out) })?;
        Ok(out)
    }

    /// Decode what a person did with a view of a difference.
    pub fn diff_event(&self) -> Result<raw::ArgandDiffEvent, NativeError> {
        let mut out = raw::ArgandDiffEvent::default();
        status(unsafe { raw::argand_diff_event_decode(self.native, &mut out) })?;
        Ok(out)
    }

    /// Decode what a person did with a terminal.
    pub fn terminal_event(&self) -> Result<raw::ArgandTerminalViewEvent, NativeError> {
        let mut out = raw::ArgandTerminalViewEvent::default();
        status(unsafe { raw::argand_terminal_view_event_decode(self.native, &mut out) })?;
        Ok(out)
    }

    /// Decode a 3D graph scene's selection: the selected node's ID.
    #[cfg(feature = "spatial")]
    pub fn graph_scene_selection(&self) -> Result<u64, NativeError> {
        let mut out = 0;
        status(unsafe { raw::argand_graph_scene_event_decode(self.native, &mut out) })?;
        Ok(out)
    }
}

impl Tree {
    /// The oldest raised intent with its typed fields, borrowed from the tree.
    pub fn peek_event_intent(&self) -> Option<EventIntent<'_>> {
        let mut out = raw::ArgandEventIntentView::default();
        if !unsafe { raw::argand_tree_peek_event_intent(self.raw(), &mut out) } {
            return None;
        }
        let payload = if out.intent.payload.count == 0 {
            &[]
        } else {
            unsafe {
                std::slice::from_raw_parts(out.intent.payload.data.cast(), out.intent.payload.count)
            }
        };
        let fields = (out.payload_kind == raw::ARGAND_INTENT_FIELDS).then(|| {
            if out.field_count == 0 {
                &[][..]
            } else {
                unsafe { std::slice::from_raw_parts(out.fields, out.field_count) }
            }
        });
        Some(EventIntent {
            intent: crate::Intent {
                source: self
                    .node_from(out.intent.source)
                    .expect("an intent has a source"),
                kind: out.intent.kind,
                payload,
            },
            fields,
            native: out,
        })
    }
}

/// What a status area keeps for its ink callback.
struct StatusInkState {
    ink: Box<StatusInkFn>,
    failures: CallbackFailures,
}

/// Per-glyph override of a message's ink, for patterned or indexed color:
/// the message, the cluster index, the node-local cell and the time, with the
/// message's ink to replace.
pub type StatusInkFn = dyn FnMut(u64, usize, Point, u64, Tint) -> Result<Tint, NativeError>;

unsafe extern "C" fn status_ink(
    user: *mut c_void,
    message: u64,
    cluster: usize,
    cell: raw::ArgandCellPoint,
    now: raw::ArgandTimeUs,
    ink: *mut raw::ArgandTint,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<StatusInkState>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Ink, || {
        unsafe { *ink = (state.ink)(message, cluster, cell, now, *ink)? };
        Ok(())
    })
}

/// A message to post to a status area.
#[derive(Clone, Debug, Default)]
pub struct StatusMessage<'a> {
    /// Zero takes the next free identity.
    pub id: u64,
    pub text: &'a str,
    pub key: &'a str,
    /// `raw::ARGAND_STATUS_STATIC`, `ARGAND_STATUS_HORIZONTAL`, `ARGAND_STATUS_FADE` and the rest.
    pub mode: raw::ArgandStatusMode,
    /// 0..100; picks the next queued message.
    pub priority: u32,
    pub ready_us: u64,
    /// Zero never expires.
    pub duration_us: u64,
    pub dwell_per_cluster_us: u64,
    pub min_duration_us: u64,
    pub max_duration_us: u64,
    /// Direct layout.
    pub position: Point,
    pub coalesce: raw::ArgandStatusCoalesce,
    pub important: bool,
    pub actions: Vec<StatusAction<'a>>,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct StatusAction<'a> {
    pub id: u64,
    pub label: &'a str,
    /// Reported with the activation.
    pub value: f64,
    pub dismiss: bool,
}

impl Tree {
    /// Mount a modal stack. Children mounted directly on it are the base
    /// content and fill it.
    pub fn mount_modal_stack(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
    ) -> Result<Node, CallError> {
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_modal_stack_mount(tree, parent, mount, out)
        })
    }

    /// The most layers the stack takes; zero restores the stock limit,
    /// `ARGAND_MODAL_MAX_LAYERS`.
    pub fn set_modal_max_layers(&mut self, stack: &Node, most: u32) -> Result<(), CallError> {
        self.call_with(stack, |tree, id| unsafe {
            raw::argand_modal_stack_set_max_layers(tree, id, most)
        })
    }

    /// Push a layer, remembering the focus held now. Mount its content as
    /// children of the returned node. Past the stack's limit it fails.
    pub fn push_modal(&mut self, stack: &Node, layer: ModalLayer) -> Result<Node, CallError> {
        let (native, state) = layer.native(&self.failures());
        let node = self.mount_with_node(stack, |tree, parent, out| unsafe {
            raw::argand_modal_push(tree, parent, &native, out)
        })?;
        match state {
            Some(state) => self.keep(&node, Kept::Background, Box::new(state)),
            None => self.unkeep(&node, Kept::Background),
        }
        Ok(node)
    }

    /// Replace a pushed layer's bounds, dismissibility and backdrop in place.
    pub fn set_modal_layer(&mut self, layer: &Node, options: ModalLayer) -> Result<(), CallError> {
        let (native, state) = options.native(&self.failures());
        self.call_with(layer, |tree, id| unsafe {
            raw::argand_modal_layer_set(tree, id, &native)
        })?;
        match state {
            Some(state) => self.keep(layer, Kept::Background, Box::new(state)),
            None => self.unkeep(layer, Kept::Background),
        }
        Ok(())
    }

    /// Remove the top layer if it is dismissible, or regardless when `force`d,
    /// and restore the focus held at its push. Reports whether a layer went.
    pub fn dismiss_modal(&mut self, stack: &Node, force: bool) -> Result<bool, CallError> {
        let mut removed = false;
        self.call_with(stack, |tree, id| unsafe {
            raw::argand_modal_dismiss(tree, id, force, &mut removed)
        })?;
        Ok(removed)
    }

    pub fn clear_modals(&mut self, stack: &Node) -> Result<(), CallError> {
        self.call_with(stack, |tree, id| unsafe {
            raw::argand_modal_clear(tree, id)
        })
    }

    pub fn modal_depth(&self, stack: &Node) -> Result<usize, NativeError> {
        let mut out = 0;
        self.read_with(stack, |tree, id| unsafe {
            raw::argand_modal_depth(tree, id, &mut out)
        })?;
        Ok(out)
    }

    /// The top layer, or `None` when the stack is empty.
    pub fn modal_top(&self, stack: &Node) -> Result<Option<Node>, NativeError> {
        let mut out = raw::ArgandNodeId::default();
        self.read_with(stack, |tree, id| unsafe {
            raw::argand_modal_top(tree, id, &mut out)
        })?;
        Ok(self.node_from(out))
    }

    /// Move focus into the top layer now, when it is outside it.
    pub fn settle_modals(&mut self, stack: &Node) -> Result<(), CallError> {
        self.call_with(stack, |tree, id| unsafe {
            raw::argand_modal_settle(tree, id)
        })
    }

    /// Mount window chrome (title bar controls). The tree copies the options.
    pub fn mount_window_chrome(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        chrome: &WindowChrome<'_>,
    ) -> Result<Node, CallError> {
        let native = chrome.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_window_chrome_mount(tree, parent, mount, &native.record, out)
        })
    }

    pub fn set_window_chrome(
        &mut self,
        node: &Node,
        chrome: &WindowChrome<'_>,
    ) -> Result<(), CallError> {
        let native = chrome.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_window_chrome_set(tree, id, &native.record)
        })
    }

    /// Set a window's behavior: whether it can be dragged and resized.
    pub fn set_window_behavior(
        &mut self,
        window: &Node,
        draggable: bool,
        resizable: bool,
    ) -> Result<(), CallError> {
        self.call_with(window, |tree, id| unsafe {
            raw::argand_window_set_behavior(tree, id, draggable, resizable)
        })
    }

    /// Set a workspace's preferred size.
    pub fn set_window_workspace(&mut self, node: &Node, preferred: Size) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_window_workspace_set(tree, id, preferred)
        })
    }

    /// The most windows a workspace holds; zero restores the stock limit,
    /// `ARGAND_WINDOW_MAX_WINDOWS`. Fewer than it holds is out of range.
    pub fn set_window_workspace_max_windows(&mut self, node: &Node, most: u32) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_window_workspace_set_max_windows(tree, id, most)
        })
    }

    /// Mount a status area: a translucent region that shows posted messages,
    /// each with its own motion and lifetime. A `None` ink keeps the stock.
    pub fn mount_status_area(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: StatusAreaOptions,
        ink: Option<Box<StatusInkFn>>,
    ) -> Result<Node, CallError> {
        let (native, state) = status_native(options, ink, self.failures());
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_status_area_mount(tree, parent, mount, &native, out)
        })?;
        match state {
            Some(state) => self.keep(&node, Kept::Ink, state),
            None => self.unkeep(&node, Kept::Ink),
        }
        Ok(node)
    }

    pub fn set_status_area(
        &mut self,
        node: &Node,
        options: StatusAreaOptions,
        ink: Option<Box<StatusInkFn>>,
    ) -> Result<(), CallError> {
        let (native, state) = status_native(options, ink, self.failures());
        self.call_with(node, |tree, id| unsafe {
            raw::argand_status_area_set(tree, id, &native)
        })?;
        match state {
            Some(state) => self.keep(node, Kept::Ink, state),
            None => self.unkeep(node, Kept::Ink),
        }
        Ok(())
    }

    /// Post a message at the latest tree time and return its identity. An
    /// unacknowledged important message cannot be replaced.
    pub fn post_status(
        &mut self,
        area: &Node,
        message: &StatusMessage<'_>,
    ) -> Result<u64, CallError> {
        let actions: Vec<raw::ArgandStatusAction> = message
            .actions
            .iter()
            .map(|action| raw::ArgandStatusAction {
                id: action.id,
                label: bytes(action.label),
                value: action.value,
                dismiss: action.dismiss,
            })
            .collect();
        let native = raw::ArgandStatusMessage {
            id: message.id,
            text: bytes(message.text),
            key: bytes(message.key),
            mode: message.mode,
            priority: message.priority,
            ready_us: message.ready_us,
            duration_us: message.duration_us,
            dwell_per_cluster_us: message.dwell_per_cluster_us,
            min_duration_us: message.min_duration_us,
            max_duration_us: message.max_duration_us,
            position: message.position,
            coalesce: message.coalesce,
            important: message.important,
            actions: actions.as_ptr(),
            action_count: actions.len(),
        };
        let mut id = 0;
        self.call_with(area, |tree, node| unsafe {
            raw::argand_status_post(tree, node, &native, &mut id)
        })?;
        Ok(id)
    }

    pub fn status_record(&self, area: &Node, id: u64) -> Result<StatusRecord, NativeError> {
        let mut out = StatusRecord::default();
        self.read_with(area, |tree, node| unsafe {
            raw::argand_status_record(tree, node, id, &mut out)
        })?;
        Ok(out)
    }

    /// Acknowledge an important message.
    pub fn acknowledge_status(&mut self, area: &Node, id: u64) -> Result<(), CallError> {
        self.call_with(area, |tree, node| unsafe {
            raw::argand_status_acknowledge(tree, node, id)
        })
    }

    /// Dismiss any message; in a queue this frees the area after the gap.
    pub fn dismiss_status(&mut self, area: &Node, id: u64) -> Result<(), CallError> {
        self.call_with(area, |tree, node| unsafe {
            raw::argand_status_dismiss(tree, node, id)
        })
    }
}

fn status_native(
    mut options: StatusAreaOptions,
    ink: Option<Box<StatusInkFn>>,
    failures: CallbackFailures,
) -> (StatusAreaOptions, Option<Box<StatusInkState>>) {
    options.ink = None;
    options.ink_user = std::ptr::null_mut();
    let mut state = ink.map(|ink| Box::new(StatusInkState { ink, failures }));
    if let Some(state) = state.as_mut() {
        options.ink = Some(status_ink);
        options.ink_user = std::ptr::from_mut(&mut **state).cast();
    }
    (options, state)
}

/// Where a popover stands: beside `anchor`, a node inside its stack, or with
/// none beside `at`, a stack-local rectangle or point. `size` is its content's,
/// a zero dimension taking the content's own; `side` is the side wanted (below
/// when zero) and `align` lines it up with the anchor's start, middle or end. A
/// press outside asks for it to close unless it `stay`s.
#[derive(Clone, Copy, Debug, Default)]
pub struct Popover<'a> {
    pub anchor: Option<&'a Node>,
    pub at: Rect,
    pub size: Size,
    pub side: raw::ArgandPlaceSide,
    pub align: raw::ArgandAlign,
    pub stay: bool,
}

impl Tree {
    fn popover_native(&self, popover: &Popover<'_>) -> Result<raw::ArgandPopoverOptions, NativeError> {
        Ok(raw::ArgandPopoverOptions {
            anchor: match popover.anchor {
                Some(node) => self.id(node)?,
                None => raw::ArgandNodeId::default(),
            },
            at: popover.at,
            size: popover.size,
            side: popover.side,
            align: popover.align,
            stay: popover.stay,
        })
    }

    /// Push a popover: a modal layer whose content, mounted as its children,
    /// stands beside the anchor on the side that has room. Escape and a press
    /// outside it (unless it stays) emit `ARGAND_INTENT_MODAL_DISMISS`; answer
    /// with `dismiss_modal`.
    pub fn push_popover(&mut self, stack: &Node, popover: &Popover<'_>) -> Result<Node, CallError> {
        let native = self.popover_native(popover)?;
        self.mount_with_node(stack, |tree, parent, out| unsafe {
            raw::argand_popover_push(tree, parent, &native, out)
        })
    }

    /// Replace a popover's anchor, size, side, alignment and stay.
    pub fn set_popover(&mut self, node: &Node, popover: &Popover<'_>) -> Result<(), CallError> {
        let native = self.popover_native(popover)?;
        self.call_with(node, |tree, id| unsafe { raw::argand_popover_set(tree, id, &native) })
    }

    /// Where the last publication put a popover's content, or `None` when it
    /// put it nowhere.
    pub fn popover_placed(&self, node: &Node) -> Result<Option<raw::ArgandPlaced>, NativeError> {
        let id = self.id(node)?;
        let mut out = raw::ArgandPlaced::default();
        let result = unsafe { raw::argand_popover_placed(self.raw(), id, &mut out) };
        if result == raw::ARGAND_RESULT_OUT_OF_RANGE {
            return Ok(None);
        }
        status(result)?;
        Ok(Some(out))
    }
}
