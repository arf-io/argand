//! The screen of a program that runs in a pseudoterminal, and a view of it.
//! Neither starts a program or opens anything.

use crate::{
    bytes, ensure_abi, raw, status, view_str, CallError, CellStyle, Input, Letters, MountOptions,
    NativeError, Node, Point, Rgba, Size, Tree,
};
use std::ptr::{self, NonNull};

/// What the program's colors are. Transparent is stock: ink of 220, 220, 220,
/// no ground, a cursor in the ink.
#[derive(Clone, Copy, Debug, Default)]
pub struct TerminalColorScheme<'a> {
    pub foreground: Rgba,
    /// Of a cell the program gave no ground. Transparent: what lies under it
    /// shows.
    pub background: Rgba,
    pub cursor: Rgba,
    /// The colors 0 to 255 by number, as many as are given.
    pub palette: &'a [Rgba],
}

impl TerminalColorScheme<'_> {
    fn native(&self) -> raw::ArgandTerminalColorScheme {
        raw::ArgandTerminalColorScheme {
            foreground: self.foreground,
            background: self.background,
            cursor: self.cursor,
            palette: if self.palette.is_empty() {
                ptr::null()
            } else {
                self.palette.as_ptr()
            },
            palette_count: self.palette.len(),
        }
    }
}

#[derive(Clone, Copy, Debug, Default)]
pub struct TerminalOptions<'a> {
    /// `None` is 80 by 24.
    pub size: Option<Size>,
    /// How many lines are kept above the screen. `None` is 10,000.
    pub scrollback: Option<u32>,
    /// Zero, each: one column for ambiguous characters, two for emoji.
    pub width: raw::ArgandWidthPolicy,
    pub colors: TerminalColorScheme<'a>,
    /// The program may not hand over text to copy. It is never told what the
    /// clipboard holds.
    pub ignore_copies: bool,
}

#[derive(Clone, Debug, PartialEq)]
pub struct TerminalInfo {
    pub size: Size,
    /// Lines are counted from the first the program ever wrote. The screen
    /// begins at `top`, and what was scrolled out of it is kept from `first`
    /// on. A resize to other columns gives the lines new, higher numbers.
    pub first: u64,
    pub top: u64,
    /// On the screen.
    pub cursor: Point,
    pub cursor_visible: bool,
    pub cursor_blinks: bool,
    pub cursor_shape: raw::ArgandTerminalCursor,
    pub cursor_color: Rgba,
    /// A program that uses the whole screen has the alternate one.
    pub alternate: bool,
    /// The program is in the middle of a picture and asks to wait with showing
    /// it.
    pub updating: bool,
    pub bracketed_paste: bool,
    pub focus_events: bool,
    /// On the alternate screen the wheel is sent as arrow keys.
    pub wheel_keys: bool,
    /// What of the mouse the program asked for.
    pub mouse: raw::ArgandTerminalMouse,
    pub title: String,
    /// The folder the program is in as it says so: an address such as
    /// `file://host/path`.
    pub directory: String,
    pub bells: u64,
    /// What the program last asked to copy, and how often it did.
    pub copied: String,
    pub copies: u64,
    /// Grows with every change.
    pub revision: u64,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TerminalLine {
    /// That of the terminal when the line last changed.
    pub revision: u64,
    /// How many cells are in use, from the first on.
    pub columns: u32,
    /// The next line goes on with this one.
    pub wraps: bool,
}

/// A cell as it is to be drawn. One without a glyph is empty.
#[derive(Clone, Debug, PartialEq)]
pub struct TerminalCell {
    pub glyph: String,
    /// The column the glyph begins in, and how many it takes.
    pub lead: u32,
    pub columns: u8,
    pub style: CellStyle,
    /// The address the glyph leads to, empty for none.
    pub link: String,
    pub letters: Letters,
}

/// From one cell up to and without another in reading order, or with `block`
/// the columns between two on every line. The last line belongs to it.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct TerminalRange {
    pub first_line: u64,
    pub first_column: u32,
    pub last_line: u64,
    pub last_column: u32,
    pub block: bool,
}

impl TerminalRange {
    fn native(self) -> raw::ArgandTerminalRange {
        raw::ArgandTerminalRange {
            first_line: self.first_line,
            last_line: self.last_line,
            first_column: self.first_column,
            last_column: self.last_column,
            block: self.block,
        }
    }
}

/// A terminal without a program: its bytes go in with [`write`](Self::write),
/// cells come out, and what a person types comes out of
/// [`output`](Self::output) as the bytes the program expects.
///
/// Read and write the pseudoterminal yourself. It needs no tree;
/// [`Tree::mount_terminal`] shows it in one. Dropped, it leaves its views
/// empty.
pub struct Terminal(NonNull<raw::ArgandTerminal>);

impl Terminal {
    pub fn new(options: &TerminalOptions<'_>) -> Result<Self, NativeError> {
        ensure_abi()?;
        let native = raw::ArgandTerminalOptions {
            size: options.size.unwrap_or_default(),
            scrollback: match options.scrollback {
                None => 0,
                Some(0) => u32::MAX,
                Some(lines) => lines,
            },
            widths: options.width,
            colors: options.colors.native(),
            ignore_copies: options.ignore_copies,
        };
        let mut out = ptr::null_mut();
        status(unsafe { raw::argand_terminal_create(ptr::null(), &native, &mut out) })?;
        Ok(Self(NonNull::new(out).expect(
            "successful terminal creation returned no handle",
        )))
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandTerminal {
        self.0.as_ptr()
    }

    /// What the program wrote, cut wherever it was cut.
    pub fn write(&self, data: &[u8]) -> Result<(), NativeError> {
        let view = raw::ArgandByteView {
            data: data.as_ptr().cast(),
            count: data.len(),
        };
        status(unsafe { raw::argand_terminal_write(self.raw(), view, ptr::null_mut()) })
    }

    /// Give the screen another size. Tell the program's pseudoterminal yourself.
    pub fn resize(&self, size: Size) -> Result<(), NativeError> {
        status(unsafe { raw::argand_terminal_resize(self.raw(), size) })
    }

    /// Other colors, also for what is on the screen. What the program set itself
    /// is forgotten.
    pub fn set_colors(&self, colors: &TerminalColorScheme<'_>) -> Result<(), NativeError> {
        status(unsafe { raw::argand_terminal_set_colors(self.raw(), &colors.native()) })
    }

    /// As new, in the size and the colors it has. The lines above the screen go
    /// too.
    pub fn reset(&self) -> Result<(), NativeError> {
        status(unsafe { raw::argand_terminal_reset(self.raw()) })
    }

    /// What there is beside the cells.
    pub fn info(&self) -> TerminalInfo {
        let mut out = raw::ArgandTerminalInfo::default();
        // Only a missing terminal or a missing place for the answer is refused.
        let read = unsafe { raw::argand_terminal_info(self.raw(), &mut out) };
        debug_assert_eq!(read, raw::ARGAND_RESULT_OK);
        TerminalInfo {
            size: out.size,
            first: out.first,
            top: out.top,
            cursor: out.cursor,
            cursor_visible: out.cursor_visible,
            cursor_blinks: out.cursor_blinks,
            cursor_shape: out.cursor_shape,
            cursor_color: out.cursor_color,
            alternate: out.alternate,
            updating: out.updating,
            bracketed_paste: out.bracketed_paste,
            focus_events: out.focus_events,
            wheel_keys: out.wheel_keys,
            mouse: out.mouse,
            title: unsafe { view_str(out.title) }.to_owned(),
            directory: unsafe { view_str(out.directory) }.to_owned(),
            bells: out.bells,
            copied: unsafe { view_str(out.copied) }.to_owned(),
            copies: out.copies,
            revision: out.revision,
        }
    }

    /// A line that is kept or on the screen.
    pub fn line(&self, line: u64) -> Result<TerminalLine, NativeError> {
        let mut out = raw::ArgandTerminalLine::default();
        status(unsafe { raw::argand_terminal_line(self.raw(), line, &mut out) })?;
        Ok(TerminalLine {
            revision: out.revision,
            columns: out.columns,
            wraps: out.wraps,
        })
    }

    /// A cell as it is to be drawn, its colors resolved. The cursor is not part
    /// of it.
    pub fn cell(&self, line: u64, column: u32) -> Result<TerminalCell, NativeError> {
        let mut out = raw::ArgandCellView::default();
        status(unsafe { raw::argand_terminal_cell(self.raw(), line, column, &mut out) })?;
        Ok(TerminalCell {
            glyph: unsafe { view_str(out.glyph) }.to_owned(),
            lead: out.lead.x as u32,
            columns: out.glyph_columns,
            style: out.style,
            link: unsafe { view_str(out.link) }.to_owned(),
            letters: Letters(out.letters),
        })
    }

    /// The text in a range, wrapped lines as one.
    pub fn text(&self, range: TerminalRange) -> Result<String, NativeError> {
        let (native, mut count) = (range.native(), 0);
        status(unsafe {
            raw::argand_terminal_text(self.raw(), &native, ptr::null_mut(), 0, &mut count)
        })?;
        let mut text = vec![0_u8; count];
        if count != 0 {
            status(unsafe {
                raw::argand_terminal_text(
                    self.raw(),
                    &native,
                    text.as_mut_ptr().cast(),
                    text.len(),
                    &mut count,
                )
            })?;
        }
        Ok(String::from_utf8(text).expect("Argand terminals contain validated graphemes"))
    }

    /// Put an input into [`output`](Self::output) as the bytes the program
    /// expects now, a pointer on the screen's cells. Whether the program has a
    /// use for it. Give a key its text: without one a key that types a character
    /// is not used, and its text comes by itself.
    pub fn event(&self, input: Input<'_>) -> Result<bool, NativeError> {
        let (event, text) = input.native(0);
        self.used(&event, text)
    }

    /// The program's terminal has the focus now, or lost it. Whether the program
    /// asked to be told.
    pub fn focus(&self, gained: bool) -> Result<bool, NativeError> {
        let event = raw::ArgandEvent {
            kind: if gained {
                raw::ARGAND_EVENT_FOCUS_GAIN
            } else {
                raw::ARGAND_EVENT_FOCUS_LOSS
            },
            at: 0,
            data: raw::ArgandEvent__bindgen_ty_1 { reason: 0 },
        };
        self.used(&event, bytes(""))
    }

    fn used(
        &self,
        event: &raw::ArgandEvent,
        text: raw::ArgandByteView,
    ) -> Result<bool, NativeError> {
        let mut used = false;
        status(unsafe { raw::argand_terminal_event(self.raw(), event, text, &mut used) })?;
        Ok(used)
    }

    /// What waits to be written to the program: what was typed, and answers to
    /// its questions.
    pub fn output(&self) -> Vec<u8> {
        let view = unsafe { raw::argand_terminal_output(self.raw()) };
        if view.count == 0 {
            return Vec::new();
        }
        unsafe { std::slice::from_raw_parts(view.data.cast::<u8>(), view.count) }.to_vec()
    }

    /// The first `count` bytes of [`output`](Self::output) were written and go.
    pub fn sent(&self, count: usize) -> Result<(), NativeError> {
        status(unsafe { raw::argand_terminal_sent(self.raw(), count) })
    }
}

impl Drop for Terminal {
    fn drop(&mut self) {
        unsafe { raw::argand_terminal_destroy(self.raw()) };
    }
}

/// How a terminal is shown.
#[derive(Clone, Copy)]
pub struct TerminalViewOptions<'a> {
    pub terminal: &'a Terminal,
    /// By layout. `None`: the size of a fixed terminal, else 80 by 24.
    pub preferred: Option<Size>,
    /// The terminal keeps its size, and what has no room is cut off. Otherwise
    /// it gets the size of the view: compare the size in [`Terminal::info`]
    /// after a publication and tell the pseudoterminal.
    pub fixed: bool,
    /// Nothing a person does reaches the program.
    pub read_only: bool,
    /// Tab goes on to the next element in place of the program.
    pub tab_leaves: bool,
    /// The cursor never blinks.
    pub steady: bool,
    /// Transparent, each: a blue ground, and the ink that is there.
    pub selected: CellStyle,
}

impl<'a> TerminalViewOptions<'a> {
    pub fn new(terminal: &'a Terminal) -> Self {
        Self {
            terminal,
            preferred: None,
            fixed: false,
            read_only: false,
            tab_leaves: false,
            steady: false,
            selected: CellStyle::default(),
        }
    }

    fn native(&self) -> raw::ArgandTerminalViewOptions {
        raw::ArgandTerminalViewOptions {
            terminal: self.terminal.raw(),
            own: ptr::null(),
            preferred: self.preferred.unwrap_or_default(),
            fixed: self.fixed,
            read_only: self.read_only,
            tab_leaves: self.tab_leaves,
            steady: self.steady,
            selected: self.selected,
        }
    }
}

/// What of a terminal is in view.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct TerminalShown {
    pub size: Size,
    /// The first line shown.
    pub line: u64,
    /// It shows the screen, and stays with it.
    pub follows: bool,
    pub selection: Option<TerminalRange>,
}

impl Tree {
    /// Mount a view of a terminal. It takes the keys, text, pastes and the
    /// pointer to the program, and lets a person scroll, select and copy.
    pub fn mount_terminal(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &TerminalViewOptions<'_>,
    ) -> Result<Node, CallError> {
        let options = options.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_terminal_view_mount(tree, parent, mount, &options, out)
        })
    }

    /// Replace the options. With the same terminal the place and the selection
    /// stay.
    pub fn configure_terminal(
        &mut self,
        node: &Node,
        options: &TerminalViewOptions<'_>,
    ) -> Result<(), CallError> {
        let options = options.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_terminal_view_configure(tree, id, &options)
        })
    }

    /// What of the terminal is in view.
    pub fn terminal_shown(&self, node: &Node) -> Result<TerminalShown, NativeError> {
        let mut out = raw::ArgandTerminalShown::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_terminal_view_shown(tree, id, &mut out)
        })?;
        Ok(TerminalShown {
            size: out.size,
            line: out.line,
            follows: out.follows,
            selection: out.selected.then_some(TerminalRange {
                first_line: out.selection.first_line,
                first_column: out.selection.first_column,
                last_line: out.selection.last_line,
                last_column: out.selection.last_column,
                block: out.selection.block,
            }),
        })
    }

    /// Show from this line on, as near as there is, without an intent. `None`
    /// follows the screen.
    pub fn scroll_terminal(&mut self, node: &Node, line: Option<u64>) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_terminal_view_scroll(tree, id, line.unwrap_or(u64::MAX))
        })
    }

    /// Select without an intent and without scrolling, or nothing.
    pub fn select_terminal(
        &mut self,
        node: &Node,
        range: Option<TerminalRange>,
    ) -> Result<(), CallError> {
        let range = range.map(TerminalRange::native);
        self.call_with(node, |tree, id| unsafe {
            raw::argand_terminal_view_select(
                tree,
                id,
                range.as_ref().map_or(ptr::null(), ptr::from_ref),
            )
        })
    }
}
