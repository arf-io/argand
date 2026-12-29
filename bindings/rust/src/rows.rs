//! Rows that may change while tables show them.

use crate::{bytes, ensure_abi, raw, status, NativeError, Rgba};
use std::ptr::{self, NonNull};

/// What one column of one row says. The default is an empty cell that looks as
/// its row does.
#[derive(Clone, Copy, Debug, Default)]
pub struct RowCell<'a> {
    /// One line.
    pub text: &'a str,
    /// Where it leads, or "".
    pub link: &'a str,
    /// Its ink, and what lies under it. Transparent: as its row.
    pub foreground: Rgba,
    pub background: Rgba,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct RowSourceOptions {
    /// At least one.
    pub columns: u32,
    /// Empty ones to start with.
    pub rows: u64,
    /// Zero selects 1024.
    pub max_cell_bytes: usize,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct RowSourceView {
    pub rows: u64,
    /// Grows with every change.
    pub revision: u64,
    pub columns: u32,
}

/// A source that holds its rows, for [`TableOptions::source`](crate::TableOptions).
///
/// Only the cells that a write changes are drawn again. Several tables can show
/// one source, also of different trees. Dropped, it leaves them without rows.
pub struct RowSource(NonNull<raw::ArgandRowSource>);

impl RowSource {
    pub fn new(options: RowSourceOptions) -> Result<Self, NativeError> {
        ensure_abi()?;
        let native = raw::ArgandRowSourceOptions {
            columns: options.columns,
            rows: options.rows,
            read: None,
            user: ptr::null_mut(),
            sorts: false,
            max_cell_bytes: options.max_cell_bytes,
        };
        let mut out = ptr::null_mut();
        status(unsafe { raw::argand_row_source_create(ptr::null(), &native, &mut out) })?;
        Ok(Self(NonNull::new(out).expect(
            "successful row source creation returned no handle",
        )))
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandRowSource {
        self.0.as_ptr()
    }

    /// Put rows in from the row `first` on, which is at most the count there is.
    /// Rows after the last are added. Every row has one cell per column. A
    /// refused call leaves the source as it was.
    pub fn write(&self, first: u64, rows: &[&[RowCell<'_>]]) -> Result<(), NativeError> {
        let width = self.view().columns as usize;
        if rows.iter().any(|row| row.len() != width) {
            return status(raw::ARGAND_RESULT_INVALID_ARGUMENT);
        }
        let cells: Vec<_> = rows
            .iter()
            .flat_map(|row| row.iter())
            .map(|cell| raw::ArgandRowCell {
                text: bytes(cell.text),
                link: bytes(cell.link),
                foreground: cell.foreground,
                background: cell.background,
            })
            .collect();
        let first_cell = if cells.is_empty() {
            ptr::null()
        } else {
            cells.as_ptr()
        };
        status(unsafe { raw::argand_row_source_write(self.raw(), first, first_cell, cells.len()) })
    }

    /// Make the rows more, with empty ones, or fewer: the last ones go.
    pub fn resize(&self, rows: u64) -> Result<(), NativeError> {
        status(unsafe { raw::argand_row_source_resize(self.raw(), rows) })
    }

    /// How many rows there are now.
    pub fn view(&self) -> RowSourceView {
        let mut out = raw::ArgandRowSourceView::default();
        // Only a missing source or a missing place for the answer is refused.
        let read = unsafe { raw::argand_row_source_view(self.raw(), &mut out) };
        debug_assert_eq!(read, raw::ARGAND_RESULT_OK);
        RowSourceView {
            rows: out.rows,
            revision: out.revision,
            columns: out.columns,
        }
    }
}

impl Drop for RowSource {
    fn drop(&mut self) {
        unsafe { raw::argand_row_source_destroy(self.raw()) };
    }
}
