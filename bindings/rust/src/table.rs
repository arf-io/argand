//! Tables with owned rows or a page supplied by the caller.

use crate::{
    bytes, raw, status, CallError, ControlStyle, Letters, MountOptions, NativeError, Node,
    Rgba, RowSource, Tree,
};
use std::ptr;

pub use raw::ArgandTableEvent as TableEvent;
pub use raw::ArgandTableSort as TableSort;

/// A state that a cell of a `raw::ARGAND_TABLE_KIND_STATE` column can name.
#[derive(Clone, Copy, Debug, Default)]
pub struct TableStateMark<'a> {
    pub name: &'a str,
    /// Before the name, one glyph, or "". It stands alone where there is no
    /// room for both.
    pub mark: &'a str,
    /// Transparent: as the column.
    pub ink: Rgba,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct TableColumn<'a> {
    pub title: &'a str,
    /// Zero shares the width left by fixed columns.
    pub width: u32,
    pub unsortable: bool,
    /// Where the title and the cells sit. Numbers go at `raw::ARGAND_ALIGN_END`.
    pub align: raw::ArgandAlign,
    /// Cells kept after the decimal point of a column aligned to the end, so
    /// that points stand under one another.
    pub decimals: u32,
    /// Literal rows sort by the number in the cell. Cells without one come last.
    pub numeric: bool,
    /// What the cells hold, and so how they look and sort, as
    /// `raw::ARGAND_TABLE_KIND_TIME`. A cell that holds anything else is shown
    /// as the text it is.
    pub kind: raw::ArgandTableKind,
    /// What an empty and a full bar stand for, and the lowest and highest small
    /// column. Both zero: 0 and 1 for a bar, the least and greatest number of
    /// the cell for a sparkline.
    pub minimum: f64,
    pub maximum: f64,
    /// Of its cells, unless a cell has its own. Transparent: as the row.
    pub ink: Rgba,
    /// A column that shares the width left over gets at least so many cells.
    pub least: u32,
    /// Zero: always there. When the columns do not fit, the one with the
    /// greatest number is left out first.
    pub hide: u32,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct TablePage {
    pub row_count: u32,
    pub start: u32,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct TableState {
    pub selected: Option<u32>,
    pub first_row: u32,
    pub sort: TableSort,
    /// With `select_cells`: of the selected cell.
    pub column: u32,
    /// With `sideways`: how many columns after the pinned ones are scrolled off.
    pub first_column: u32,
}

impl TableState {
    fn native(self) -> raw::ArgandTableState {
        raw::ArgandTableState {
            selected: self.selected.unwrap_or(u32::MAX),
            first_row: self.first_row,
            sort: self.sort,
            column: self.column,
            first_column: self.first_column,
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub struct TableView {
    pub state: TableState,
    pub first_row: u32,
    pub visible_rows: u32,
    /// How many there are now.
    pub rows: u32,
    /// The rows of the source are still being put in order: they stand as before.
    pub sorting: bool,
}

#[derive(Default)]
pub struct TableOptions<'a> {
    pub columns: &'a [TableColumn<'a>],
    pub rows: &'a [&'a [&'a str]],
    /// Where each cell leads, in the shape of `rows`; "" for nowhere. Empty: no cell leads anywhere.
    pub links: &'a [&'a [&'a str]],
    pub page: Option<TablePage>,
    pub state: Option<TableState>,
    /// Focused supplies the header colors; engaged supplies selected rows.
    pub style: Option<&'a ControlStyle>,
    pub preferred_rows: u32,
    pub max_columns: u32,
    pub max_loaded_rows: u32,
    pub max_cell_bytes: usize,
    /// `^` and `v` after the sorted title in place of the triangles.
    pub ascii: bool,
    /// A mark at the right edge says which rows are in view.
    pub position: bool,
    /// Text of a cell that leads somewhere, outside the selected row. Transparent: as its row.
    pub link_foreground: raw::ArgandRgba,
    /// How the letters of the headings look.
    pub header_letters: Letters,
    /// Gives the rows in place of `rows`, `links` and `page`. The table shows its
    /// first columns, and none once it is dropped.
    pub source: Option<&'a RowSource>,
    /// With `source`: when the last row is in view and rows are added, so are they.
    pub follow: bool,
    /// What the state columns name.
    pub states: &'a [TableStateMark<'a>],
    /// One cell of a row is selected, and Left and Right go to the next column.
    pub select_cells: bool,
    /// Columns that do not fit keep their width and are scrolled, but the first
    /// `pinned_columns`.
    pub sideways: bool,
    pub pinned_columns: u32,
    /// A drag on the end of a heading changes the width of its column.
    pub resizable: bool,
    /// No headings: one column, a source and `follow` make a list or a log.
    pub bare: bool,
}

fn with_table<R>(
    options: &TableOptions<'_>,
    call: impl FnOnce(&raw::ArgandTableOptions) -> Result<R, CallError>,
) -> Result<R, CallError> {
    let width = options.columns.len();
    let height = options.rows.len();
    if width > u32::MAX as usize
        || height > u32::MAX as usize
        || width.checked_mul(height).is_none()
    {
        status(raw::ARGAND_RESULT_OUT_OF_RANGE)?;
    }
    let linked = !options.links.is_empty();
    if options.rows.iter().any(|row| row.len() != width)
        || (linked
            && (options.links.len() != height
                || options.links.iter().any(|row| row.len() != width)))
    {
        status(raw::ARGAND_RESULT_INVALID_ARGUMENT)?;
    }
    let columns: Vec<_> = options
        .columns
        .iter()
        .map(|column| raw::ArgandTableColumn {
            title: bytes(column.title),
            columns: column.width,
            unsortable: column.unsortable,
            align: column.align,
            decimals: column.decimals,
            numeric: column.numeric,
            kind: column.kind,
            minimum: column.minimum,
            maximum: column.maximum,
            ink: column.ink,
            least: column.least,
            hide: column.hide,
        })
        .collect();
    let cells: Vec<_> = options
        .rows
        .iter()
        .flat_map(|row| row.iter().map(|text| bytes(text)))
        .collect();
    let links: Vec<_> = options
        .links
        .iter()
        .flat_map(|row| row.iter().map(|address| bytes(address)))
        .collect();
    let states: Vec<_> = options
        .states
        .iter()
        .map(|state| raw::ArgandTableStateMark {
            name: bytes(state.name),
            mark: bytes(state.mark),
            ink: state.ink,
        })
        .collect();
    let state = options.state.map(TableState::native);
    let style = options.style.map(|style| raw::ArgandTableStyle {
        header: style.focused,
        normal: style.normal,
        selected: style.engaged,
        width: style.width,
    });
    let native = raw::ArgandTableOptions {
        columns: columns.as_ptr(),
        column_count: width as u32,
        row_count: options.page.map_or(height as u32, |page| page.row_count),
        cells: if cells.is_empty() {
            ptr::null()
        } else {
            cells.as_ptr()
        },
        cell_count: cells.len(),
        paged: options.page.is_some(),
        page_start: options.page.map_or(0, |page| page.start),
        read_row: None,
        user: ptr::null_mut(),
        style: style.as_ref().map_or(ptr::null(), ptr::from_ref),
        state: state.as_ref().map_or(ptr::null(), ptr::from_ref),
        preferred_rows: options.preferred_rows,
        max_columns: options.max_columns,
        max_loaded_rows: options.max_loaded_rows,
        max_cell_bytes: options.max_cell_bytes,
        ascii: options.ascii,
        position: options.position,
        links: if links.is_empty() {
            ptr::null()
        } else {
            links.as_ptr()
        },
        read_links: None,
        link_foreground: options.link_foreground,
        header_letters: options.header_letters.0,
        source: options.source.map_or(ptr::null_mut(), RowSource::raw),
        follow: options.follow,
        states: if states.is_empty() {
            ptr::null()
        } else {
            states.as_ptr()
        },
        state_count: states.len() as u32,
        select_cells: options.select_cells,
        sideways: options.sideways,
        pinned_columns: options.pinned_columns,
        resizable: options.resizable,
        bare: options.bare,
    };
    call(&native)
}

impl Tree {
    /// Mount a pinned header over a literal table or an indexed page.
    pub fn mount_table(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &TableOptions<'_>,
    ) -> Result<Node, CallError> {
        with_table(options, |options| {
            self.mount_with(parent, |tree, parent, out| unsafe {
                raw::argand_table_mount(tree, parent, mount, options, out)
            })
        })
    }

    /// Replace the data while keeping the node and its focus.
    pub fn configure_table(
        &mut self,
        node: &Node,
        options: &TableOptions<'_>,
    ) -> Result<(), CallError> {
        with_table(options, |options| {
            self.call_with(node, |tree, id| unsafe {
                raw::argand_table_configure(tree, id, options)
            })
        })
    }

    /// Read the current state and the row range in the last published frame.
    pub fn table(&self, node: &Node) -> Result<TableView, NativeError> {
        let mut out = raw::ArgandTableView::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_table_view(tree, id, &mut out)
        })?;
        Ok(TableView {
            first_row: out.first_row,
            visible_rows: out.visible_rows,
            rows: out.rows,
            sorting: out.sorting,
            state: TableState {
                selected: (out.state.selected != u32::MAX).then_some(out.state.selected),
                first_row: out.state.first_row,
                sort: out.state.sort,
                column: out.state.column,
                first_column: out.state.first_column,
            },
        })
    }

    /// Which row of the literal data, or of the source, a display index is now:
    /// what an event's index stands for once the table has sorted.
    pub fn table_row(&self, node: &Node, index: u32) -> Result<u32, NativeError> {
        let mut out = 0;
        self.read_with(node, |tree, id| unsafe {
            raw::argand_table_row(tree, id, index, &mut out)
        })?;
        Ok(out)
    }

    /// Give a column a width, as a person's drag does. Zero goes back to what
    /// it was configured with.
    pub fn resize_table_column(
        &mut self,
        node: &Node,
        column: u32,
        width: u32,
    ) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_table_resize(tree, id, column, width)
        })
    }

    /// How wide the first `count` columns are on the last published frame. Zero
    /// is one that is not there.
    pub fn table_widths(&self, node: &Node, count: u32) -> Result<Vec<u32>, NativeError> {
        let mut out = vec![0; count.max(1) as usize];
        self.read_with(node, |tree, id| unsafe {
            raw::argand_table_widths(tree, id, out.as_mut_ptr(), count)
        })?;
        out.truncate(count as usize);
        Ok(out)
    }

    /// Replace the table's state without emitting an intent.
    pub fn set_table(&mut self, node: &Node, state: TableState) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_table_set(tree, id, state.native())
        })
    }
}
