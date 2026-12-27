//! What became of a text: compared or read out of a patch, applied, and looked at.

use crate::{
    ensure_abi, raw, status, CallError, MountOptions, NativeError, Node, RowSource, Tree,
};
use std::ops::Range;
use std::ptr::{self, NonNull};

pub use raw::{
    ArgandDiffEvent as DiffEvent, ArgandDiffInfo as DiffInfo, ArgandDiffOptions as DiffOptions,
    ArgandDiffStyle as DiffStyle,
};

/// A line of either text. Texts are bytes: nothing in them is lost.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DiffLine<'a> {
    /// `raw::ARGAND_DIFF_SAME`, `raw::ARGAND_DIFF_REMOVED` or `raw::ARGAND_DIFF_ADDED`.
    pub kind: raw::ArgandDiffKind,
    /// Its number in each text, from 1.
    pub before: Option<u32>,
    pub after: Option<u32>,
    /// Without its end.
    pub text: &'a [u8],
    /// It is the last of its text and no line end follows it.
    pub unended: bool,
    /// The line it was, or that it became.
    pub other: Option<u32>,
    /// The parts of its text that are not in the other one.
    pub marks: Vec<Range<usize>>,
}

/// Lines that belong together, or the name of a file.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct DiffSection<'a> {
    /// `raw::ARGAND_DIFF_CHANGED`, `raw::ARGAND_DIFF_UNCHANGED` or `raw::ARGAND_DIFF_FILE`.
    pub kind: raw::ArgandDiffSectionKind,
    /// Its lines.
    pub first: u32,
    pub count: u32,
    /// The numbers of its first line in each text.
    pub before: u32,
    pub after: u32,
    pub removed: u32,
    pub added: u32,
    pub title: &'a [u8],
    /// The name a file had, if that was another one.
    pub old_title: &'a [u8],
}

fn view(text: &[u8]) -> raw::ArgandByteView {
    raw::ArgandByteView {
        data: text.as_ptr().cast(),
        count: text.len(),
    }
}

/// # Safety
/// The bytes have to be there for `'a`.
unsafe fn borrowed<'a>(text: raw::ArgandByteView) -> &'a [u8] {
    if text.count == 0 {
        &[]
    } else {
        std::slice::from_raw_parts(text.data.cast(), text.count)
    }
}

/// # Safety
/// The difference has to be there, unchanged, for `'a`.
unsafe fn read_line<'a>(
    diff: *const raw::ArgandDiff,
    index: u32,
) -> Result<DiffLine<'a>, NativeError> {
    let mut out = raw::ArgandDiffLine::default();
    status(raw::argand_diff_line(diff, index, &mut out))?;
    let marks = (0..out.marks)
        .map(|mark| {
            let mut span = raw::ArgandByteSpan::default();
            status(raw::argand_diff_mark(diff, index, mark, &mut span))?;
            Ok(span.begin..span.end)
        })
        .collect::<Result<_, NativeError>>()?;
    Ok(DiffLine {
        kind: out.kind,
        before: (out.before != 0).then_some(out.before),
        after: (out.after != 0).then_some(out.after),
        text: borrowed(out.text),
        unended: out.unended,
        other: (out.other != u32::MAX).then_some(out.other),
        marks,
    })
}

/// # Safety
/// The difference has to be there, unchanged, for `'a`.
unsafe fn read_section<'a>(
    diff: *const raw::ArgandDiff,
    index: u32,
) -> Result<DiffSection<'a>, NativeError> {
    let mut out = raw::ArgandDiffSection::default();
    status(raw::argand_diff_section(diff, index, &mut out))?;
    Ok(DiffSection {
        kind: out.kind,
        first: out.first,
        count: out.count,
        before: out.before,
        after: out.after,
        removed: out.removed,
        added: out.added,
        title: borrowed(out.title),
        old_title: borrowed(out.old_title),
    })
}

/// Two texts line by line: which lines are new, which are gone, and what in a
/// line is another word now.
pub struct Diff(NonNull<raw::ArgandDiff>);

impl Diff {
    fn create(
        call: impl FnOnce(*mut *mut raw::ArgandDiff) -> raw::ArgandResult,
    ) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut out = ptr::null_mut();
        status(call(&mut out))?;
        Ok(Self(
            NonNull::new(out).expect("successful comparison returned no handle"),
        ))
    }

    /// Compare two texts.
    pub fn new(
        before: impl AsRef<[u8]>,
        after: impl AsRef<[u8]>,
        options: DiffOptions,
    ) -> Result<Self, NativeError> {
        let (before, after) = (view(before.as_ref()), view(after.as_ref()));
        Self::create(|out| unsafe {
            raw::argand_diff_create(ptr::null(), before, after, &options, out)
        })
    }

    /// Read a patch as `diff -u` and git write them, with one file or many. Of
    /// the options only `max_bytes` counts.
    pub fn from_patch(patch: impl AsRef<[u8]>, options: DiffOptions) -> Result<Self, NativeError> {
        let patch = view(patch.as_ref());
        Self::create(|out| unsafe {
            raw::argand_diff_create_patch(ptr::null(), patch, &options, out)
        })
    }

    pub fn info(&self) -> DiffInfo {
        let mut out = DiffInfo::default();
        // Only a missing difference or a missing place for the answer is refused.
        let read = unsafe { raw::argand_diff_info(self.0.as_ptr(), &mut out) };
        debug_assert_eq!(read, raw::ARGAND_RESULT_OK);
        out
    }

    pub fn line(&self, index: u32) -> Result<DiffLine<'_>, NativeError> {
        unsafe { read_line(self.0.as_ptr(), index) }
    }

    pub fn section(&self, index: u32) -> Result<DiffSection<'_>, NativeError> {
        unsafe { read_section(self.0.as_ptr(), index) }
    }

    /// Make the text after out of the text before. `file` is one of a patch,
    /// zero for the first or only one. Refused if the lines it takes out or
    /// leaves are not where it says.
    pub fn apply(&self, file: u32, before: impl AsRef<[u8]>) -> Result<Vec<u8>, NativeError> {
        let before = view(before.as_ref());
        let (mut out, mut count) = (Vec::<u8>::new(), 0);
        loop {
            let code = unsafe {
                raw::argand_diff_apply(
                    self.0.as_ptr(),
                    file,
                    before,
                    if out.is_empty() {
                        ptr::null_mut()
                    } else {
                        out.as_mut_ptr().cast()
                    },
                    out.len(),
                    &mut count,
                )
            };
            if code != raw::ARGAND_RESULT_INSUFFICIENT_BUFFER || count <= out.len() {
                status(code)?;
                out.truncate(count);
                return Ok(out);
            }
            out.resize(count, 0);
        }
    }
}

impl Drop for Diff {
    fn drop(&mut self) {
        unsafe { raw::argand_diff_destroy(self.0.as_ptr()) };
    }
}

/// One of the two texts of a view.
#[derive(Clone, Copy)]
pub enum DiffText<'a> {
    Bytes(&'a [u8]),
    /// A line to each row, of its first column. When rows change the view
    /// compares again.
    Rows(&'a RowSource),
}

impl Default for DiffText<'_> {
    fn default() -> Self {
        Self::Bytes(&[])
    }
}

impl<'a> From<&'a str> for DiffText<'a> {
    fn from(text: &'a str) -> Self {
        Self::Bytes(text.as_bytes())
    }
}

impl<'a> From<&'a RowSource> for DiffText<'a> {
    fn from(rows: &'a RowSource) -> Self {
        Self::Rows(rows)
    }
}

impl DiffText<'_> {
    fn native(self) -> (raw::ArgandByteView, *mut raw::ArgandRowSource) {
        match self {
            Self::Bytes(text) => (view(text), ptr::null_mut()),
            Self::Rows(rows) => (raw::ArgandByteView::default(), rows.raw()),
        }
    }
}

/// What is selected and what is in view. A line given without its section finds it.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct DiffState {
    pub section: Option<u32>,
    pub line: Option<u32>,
    pub first_row: u32,
    pub first_column: u32,
}

impl DiffState {
    fn native(self) -> raw::ArgandDiffState {
        raw::ArgandDiffState {
            section: self.section.unwrap_or(u32::MAX),
            line: self.line.unwrap_or(u32::MAX),
            first_row: self.first_row,
            first_column: self.first_column,
        }
    }
}

/// Two texts, or a patch in place of both.
#[derive(Default)]
pub struct DiffViewOptions<'a> {
    pub before: DiffText<'a>,
    pub after: DiffText<'a>,
    pub patch: &'a [u8],
    pub compare: DiffOptions,
    /// As `raw::ARGAND_DIFF_SIDE_BY_SIDE`, or `raw::ARGAND_DIFF_BY_WIDTH`: that
    /// is side by side from 100 columns on.
    pub layout: raw::ArgandDiffLayout,
    /// A row above every changed part of two texts too. A patch always has them.
    pub headings: bool,
    /// No line numbers. The signs stay.
    pub bare: bool,
    pub ascii: bool,
    pub tab_stop: u32,
    pub preferred_rows: u32,
    /// What stands after the count of lines that are folded away.
    pub unchanged: &'a str,
    /// After a changed last line without a line end.
    pub unended: &'a str,
    /// Change some of [`diff_style`].
    pub style: Option<&'a DiffStyle>,
    /// `None`: the beginning and nothing selected, or as the mounted view stands.
    pub state: Option<DiffState>,
}

#[derive(Clone, Copy, Debug)]
pub struct DiffShown {
    pub state: DiffState,
    pub info: DiffInfo,
    /// As they are folded now, and on the last published frame.
    pub rows: u32,
    pub visible_rows: u32,
    /// Of the longest line, or a few more.
    pub columns: u32,
    pub side_by_side: bool,
}

/// The stock colors, to change some of them.
pub fn diff_style() -> DiffStyle {
    unsafe { raw::argand_diff_style_default() }
}

fn with_diff<R>(
    options: &DiffViewOptions<'_>,
    call: impl FnOnce(&raw::ArgandDiffViewOptions) -> R,
) -> R {
    let (before, before_source) = options.before.native();
    let (after, after_source) = options.after.native();
    let state = options.state.map(DiffState::native);
    call(&raw::ArgandDiffViewOptions {
        before,
        after,
        before_source,
        after_source,
        patch: view(options.patch),
        compare: options.compare,
        layout: options.layout,
        headings: options.headings,
        bare: options.bare,
        ascii: options.ascii,
        tab_stop: options.tab_stop,
        preferred_rows: options.preferred_rows,
        unchanged: view(options.unchanged.as_bytes()),
        unended: view(options.unended.as_bytes()),
        style: options.style.map_or(ptr::null(), ptr::from_ref),
        state: state.as_ref().map_or(ptr::null(), ptr::from_ref),
    })
}

impl Tree {
    /// Mount a view of two texts or of a patch: in one column or side by side,
    /// with what changed within a line, and with the parts that did not change
    /// folded away.
    pub fn mount_diff(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &DiffViewOptions<'_>,
    ) -> Result<Node, CallError> {
        with_diff(options, |options| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_diff_view_mount(tree, parent, mount, options, out)
            })
        })
    }

    /// Replace everything. With no state the place and the selection stay as far
    /// as they are still there.
    pub fn configure_diff(
        &mut self,
        node: &Node,
        options: &DiffViewOptions<'_>,
    ) -> Result<(), CallError> {
        with_diff(options, |options| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_diff_view_configure(tree, id, options)
            })
        })
    }

    /// Write state without an intent. What is newly selected is brought into
    /// view, and unfolded if it has to be.
    pub fn set_diff(&mut self, node: &Node, state: DiffState) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_diff_view_set(tree, id, state.native())
        })
    }

    /// Fold or unfold a section without an intent, or with `None` all that have
    /// a heading.
    pub fn fold_diff(
        &mut self,
        node: &Node,
        section: Option<u32>,
        folded: bool,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_diff_view_fold(tree, id, section.unwrap_or(u32::MAX), folded)
        })
    }

    pub fn diff_folded(&self, node: &Node, section: u32) -> Result<bool, NativeError> {
        let mut out = false;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_diff_view_folded(tree, id, section, &mut out)
        })?;
        Ok(out)
    }

    /// Read what is shown of the difference.
    pub fn diff(&self, node: &Node) -> Result<DiffShown, NativeError> {
        let mut out = raw::ArgandDiffShown::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_diff_view_shown(tree, id, &mut out)
        })?;
        Ok(DiffShown {
            state: DiffState {
                section: (out.state.section != u32::MAX).then_some(out.state.section),
                line: (out.state.line != u32::MAX).then_some(out.state.line),
                first_row: out.state.first_row,
                first_column: out.state.first_column,
            },
            info: out.info,
            rows: out.rows,
            visible_rows: out.visible_rows,
            columns: out.columns,
            side_by_side: out.side_by_side,
        })
    }

    /// The difference of a view. It changes only in calls that borrow the tree
    /// mutably: a source of rows that changed is compared in the next tick.
    fn shown_diff(&self, node: &Node) -> Result<*const raw::ArgandDiff, NativeError> {
        let mut out = ptr::null();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_diff_view_diff(tree, id, &mut out)
        })?;
        Ok(out)
    }

    /// A line of the difference that is shown.
    pub fn diff_line(&self, node: &Node, index: u32) -> Result<DiffLine<'_>, NativeError> {
        let diff = self.shown_diff(node)?;
        unsafe { read_line(diff, index) }
    }

    /// A section of the difference that is shown.
    pub fn diff_section(&self, node: &Node, index: u32) -> Result<DiffSection<'_>, NativeError> {
        let diff = self.shown_diff(node)?;
        unsafe { read_section(diff, index) }
    }
}
