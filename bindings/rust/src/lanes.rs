//! Lanes over time: a line for each thing that goes on, and marks for when it did.

use crate::{
    bytes, raw, status, CallError, MountOptions, NativeError, Node, Rect, Rgba, RowSource, Tree,
};
use std::ptr;

pub use raw::{ArgandLanesEvent as LanesEvent, ArgandLanesStyle as LanesStyle};

#[derive(Clone, Copy, Debug, Default)]
pub struct Lane<'a> {
    pub name: &'a str,
    /// What its marks are filled with, unless they say otherwise. Transparent:
    /// as the style.
    pub ink: Rgba,
}

/// One time that a lane was busy.
#[derive(Clone, Copy, Debug, Default)]
pub struct LaneMark<'a> {
    pub lane: u32,
    pub start: f64,
    /// `None` is a moment, shown as a diamond.
    pub end: Option<f64>,
    /// It has not ended yet: it goes on to the end of the view.
    pub open: bool,
    pub label: &'a str,
    /// Its filling and its letters. Transparent: as the lane, and dark or light
    /// by the filling.
    pub ground: Rgba,
    pub ink: Rgba,
}

/// What is in view. The default is everything there is, also what is still to come.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct LanesState {
    pub start: f64,
    pub end: f64,
    /// Where a line goes through all lanes.
    pub cursor: Option<f64>,
    /// A mark.
    pub selected: Option<u32>,
    /// Lines scrolled off.
    pub first_line: u32,
}

impl LanesState {
    fn native(self) -> raw::ArgandLanesState {
        raw::ArgandLanesState {
            start: self.start,
            end: self.end,
            cursor: self.cursor.unwrap_or_default(),
            has_cursor: self.cursor.is_some(),
            selected: self.selected.unwrap_or(u32::MAX),
            first_line: self.first_line,
        }
    }
}

#[derive(Default)]
pub struct LanesOptions<'a> {
    pub lanes: &'a [Lane<'a>],
    pub marks: &'a [LaneMark<'a>],
    /// Gives the marks as rows, in place of `marks`: the name of the lane,
    /// start, end, and if there is a fourth column, the label. An empty end is a
    /// moment, and `+` goes on.
    pub source: Option<&'a RowSource>,
    /// What everything reaches over at least. Both zero: from the first mark to
    /// the last.
    pub first: f64,
    pub last: f64,
    /// The numbers are seconds, and the axis says 0:42 and 2h 14m.
    pub time: bool,
    /// When the end of everything is in view and later marks come, so are they.
    pub follow: bool,
    /// No axis.
    pub bare: bool,
    /// A line at the bottom about the mark under the pointer, or else the
    /// selected one.
    pub detail: bool,
    /// Marks of a lane that overlap stand under one another, in up to so many lines.
    pub stack: u32,
    pub name_columns: u32,
    pub preferred_lines: u32,
    pub ascii: bool,
    /// Change some of [`lanes_style`].
    pub style: Option<&'a LanesStyle>,
    /// `None`: everything in view and nothing selected, or as the mounted view
    /// stands.
    pub state: Option<LanesState>,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct LanesView {
    pub state: LanesState,
    /// What is in view, in numbers also when that is everything.
    pub start: f64,
    pub end: f64,
    /// What everything is.
    pub first: f64,
    pub last: f64,
    pub lanes: u32,
    pub marks: u32,
    pub lines: u32,
    pub visible_lines: u32,
    /// The mark under the pointer.
    pub pointed: Option<u32>,
}

/// The stock colors, to change some of them.
pub fn lanes_style() -> LanesStyle {
    unsafe { raw::argand_lanes_style_default() }
}

fn with_lanes<R>(
    options: &LanesOptions<'_>,
    call: impl FnOnce(&raw::ArgandLanesOptions) -> Result<R, CallError>,
) -> Result<R, CallError> {
    if options.lanes.len() > u32::MAX as usize || options.marks.len() > u32::MAX as usize {
        status(raw::ARGAND_RESULT_OUT_OF_RANGE)?;
    }
    let lanes: Vec<_> = options
        .lanes
        .iter()
        .map(|lane| raw::ArgandLane {
            name: bytes(lane.name),
            ink: lane.ink,
        })
        .collect();
    let marks: Vec<_> = options
        .marks
        .iter()
        .map(|mark| raw::ArgandLaneMark {
            lane: mark.lane,
            start: mark.start,
            end: mark.end.unwrap_or(mark.start),
            open: mark.open,
            label: bytes(mark.label),
            ground: mark.ground,
            ink: mark.ink,
        })
        .collect();
    let state = options.state.map(LanesState::native);
    call(&raw::ArgandLanesOptions {
        lanes: if lanes.is_empty() {
            ptr::null()
        } else {
            lanes.as_ptr()
        },
        lane_count: lanes.len() as u32,
        marks: if marks.is_empty() {
            ptr::null()
        } else {
            marks.as_ptr()
        },
        mark_count: marks.len() as u32,
        source: options.source.map_or(ptr::null_mut(), RowSource::raw),
        first: options.first,
        last: options.last,
        time: options.time,
        follow: options.follow,
        bare: options.bare,
        detail: options.detail,
        stack: options.stack,
        name_columns: options.name_columns,
        preferred_lines: options.preferred_lines,
        ascii: options.ascii,
        style: options.style.map_or(ptr::null(), ptr::from_ref),
        state: state.as_ref().map_or(ptr::null(), ptr::from_ref),
    })
}

impl Tree {
    /// Mount lanes with one axis for all of them.
    pub fn mount_lanes(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &LanesOptions<'_>,
    ) -> Result<Node, CallError> {
        with_lanes(options, |options| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_lanes_mount(tree, parent, mount, options, out)
            })
        })
    }

    /// Replace everything. With no state what is in view, the cursor and the
    /// selection stay.
    pub fn configure_lanes(
        &mut self,
        node: &Node,
        options: &LanesOptions<'_>,
    ) -> Result<(), CallError> {
        with_lanes(options, |options| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_lanes_configure(tree, id, options)
            })
        })
    }

    /// Write state without an intent. A mark that is newly selected is brought
    /// into view.
    pub fn set_lanes(&mut self, node: &Node, state: LanesState) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_lanes_set(tree, id, state.native())
        })
    }

    /// Read what is in view and what there is.
    pub fn lanes(&self, node: &Node) -> Result<LanesView, NativeError> {
        let mut out = raw::ArgandLanesView::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_lanes_view(tree, id, &mut out)
        })?;
        Ok(LanesView {
            state: LanesState {
                start: out.state.start,
                end: out.state.end,
                cursor: out.state.has_cursor.then_some(out.state.cursor),
                selected: (out.state.selected != u32::MAX).then_some(out.state.selected),
                first_line: out.state.first_line,
            },
            start: out.start,
            end: out.end,
            first: out.first,
            last: out.last,
            lanes: out.lanes,
            marks: out.marks,
            lines: out.lines,
            visible_lines: out.visible_lines,
            pointed: (out.pointed != u32::MAX).then_some(out.pointed),
        })
    }

    /// Where a mark stands on the last published frame, in cells of the view, or
    /// `None` when it is not in it.
    pub fn lane_mark_place(&self, node: &Node, mark: u32) -> Result<Option<Rect>, NativeError> {
        let (mut visible, mut out) = (false, Rect::default());
        self.read_with(node, |tree, id| unsafe {
            raw::argand_lanes_place(tree, id, mark, &mut visible, &mut out)
        })?;
        Ok(visible.then_some(out))
    }
}
