mod common;

use argand::{
    raw, MountOptions, Rgba, RowCell, RowSource, RowSourceOptions, TableColumn, TableOptions, TablePage,
    TableState, TableStateMark, Tree,
};

#[test]
fn table_replaces_a_page_without_losing_selection() {
    let mut tree = Tree::new().unwrap();
    let columns = [TableColumn {
        title: "Name",
        ..Default::default()
    }];
    let mount = MountOptions {
        enabled: true,
        ..Default::default()
    };
    let mut options = TableOptions {
        columns: &columns,
        rows: &[&["A"], &["B"]],
        page: Some(TablePage {
            row_count: 10000,
            start: 95,
        }),
        state: Some(TableState {
            selected: Some(95),
            first_row: 95,
            ..Default::default()
        }),
        ..Default::default()
    };
    let table = tree.mount_table(None, mount, &options).unwrap();
    let size = raw::ArgandCellSize {
        columns: 14,
        rows: 3,
    };
    tree.publish(size).unwrap();
    let view = tree.table(&table).unwrap();
    assert_eq!(
        (view.first_row, view.visible_rows, view.state.selected),
        (95, 2, Some(95))
    );
    tree.set_table(
        &table,
        TableState {
            selected: Some(99),
            first_row: 98,
            ..Default::default()
        },
    )
    .unwrap();
    options.state = None;
    options.rows = &[&["C"], &["D"]];
    options.page.as_mut().unwrap().start = 98;
    tree.configure_table(&table, &options).unwrap();
    tree.publish(size).unwrap();
    let view = tree.table(&table).unwrap();
    assert_eq!((view.first_row, view.state.selected), (98, Some(99)));
    options.state = Some(TableState {
        sort: raw::ArgandTableSort {
            order: raw::ARGAND_TABLE_ASCENDING,
            column: 0,
        },
        ..Default::default()
    });
    for (ascii, mark) in [(false, "\u{25b4}"), (true, "^")] {
        options.ascii = ascii;
        tree.configure_table(&table, &options).unwrap();
        tree.publish(size).unwrap();
        assert_eq!(common::glyph(&tree, 6, 0), mark);
    }
    options.rows = &[&["extra", "cell"]];
    assert!(tree.configure_table(&table, &options).is_err());
}

#[test]
fn numbers_stand_under_one_another_and_sort_by_value() {
    let mut tree = Tree::new().unwrap();
    let mut columns = [
        TableColumn {
            title: "Name",
            width: 6,
            ..Default::default()
        },
        TableColumn {
            title: "Cost",
            align: raw::ARGAND_ALIGN_END,
            decimals: 1,
            numeric: true,
            ..Default::default()
        },
    ];
    let options = TableOptions {
        columns: &columns,
        rows: &[&["a", "10"], &["b", "9.5"], &["c", ""], &["d", "11"]],
        state: Some(TableState {
            sort: raw::ArgandTableSort {
                order: raw::ARGAND_TABLE_ASCENDING,
                column: 1,
            },
            ..Default::default()
        }),
        position: true,
        ..Default::default()
    };
    let mount = MountOptions {
        enabled: true,
        ..Default::default()
    };
    let table = tree.mount_table(None, mount, &options).unwrap();
    tree.publish(raw::ArgandCellSize {
        columns: 20,
        rows: 3,
    })
    .unwrap();
    for (x, y, wanted) in [
        (1, 1, "b"),
        (16, 1, "."),
        (1, 2, "a"),
        (15, 2, "0"),
        (19, 1, "\u{2590}"),
    ] {
        assert_eq!(common::glyph(&tree, x, y), wanted);
    }
    columns[1].align = raw::ARGAND_ALIGN_START;
    let refused = TableOptions {
        columns: &columns,
        ..Default::default()
    };
    assert!(tree.configure_table(&table, &refused).is_err());
}

#[test]
fn a_source_shows_what_was_written() {
    let cell = |text| RowCell {
        text,
        ..Default::default()
    };
    let source = RowSource::new(RowSourceOptions {
        columns: 2,
        ..Default::default()
    })
    .unwrap();
    source
        .write(0, &[&[cell("b"), cell("2")], &[cell("a"), cell("10")]])
        .unwrap();
    let columns = [
        TableColumn {
            title: "Name",
            width: 6,
            ..Default::default()
        },
        TableColumn {
            title: "Cost",
            numeric: true,
            ..Default::default()
        },
    ];
    let mount = MountOptions {
        enabled: true,
        ..Default::default()
    };
    let size = raw::ArgandCellSize {
        columns: 14,
        rows: 3,
    };
    let mut options = TableOptions {
        columns: &columns,
        source: Some(&source),
        follow: true,
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let table = tree.mount_table(None, mount, &options).unwrap();
    let glyph = |tree: &mut Tree, y| {
        tree.publish(size).unwrap();
        common::glyph(tree, 1, y)
    };
    assert_eq!(glyph(&mut tree, 1), "b");
    source
        .write(1, &[&[cell("c"), cell("3")], &[cell("d"), cell("4")]])
        .unwrap();
    assert_eq!(glyph(&mut tree, 2), "d");
    let view = tree.table(&table).unwrap();
    assert_eq!((view.rows, view.first_row, view.sorting), (3, 1, false));
    let sort = raw::ArgandTableSort {
        order: raw::ARGAND_TABLE_DESCENDING,
        column: 1,
    };
    tree.set_table(
        &table,
        TableState {
            sort,
            ..Default::default()
        },
    )
    .unwrap();
    assert_eq!(tree.table_row(&table, 0).unwrap(), 2);

    // Refused, and nothing is changed.
    let have = source.view();
    assert_eq!((have.rows, have.columns), (3, 2));
    let short: &[&[RowCell<'_>]] = &[&[cell("x")]];
    let ragged: &[&[RowCell<'_>]] = &[&[cell("x"), cell("1")], &[cell("y")]];
    for rows in [short, ragged] {
        let refused = source.write(0, rows).unwrap_err();
        assert_eq!(refused.code(), raw::ARGAND_RESULT_INVALID_ARGUMENT);
    }
    let long = "x".repeat(1025);
    assert!(source.write(0, &[&[cell(&long), cell("1")]]).is_err());
    assert!(source.write(9, &[&[cell("x"), cell("1")]]).is_err());
    options.rows = &[&["x", "1"]];
    assert!(tree.configure_table(&table, &options).is_err());
    assert!(RowSource::new(RowSourceOptions::default()).is_err());
    assert_eq!(source.view(), have);

    source.resize(1).unwrap();
    assert_eq!(glyph(&mut tree, 1), "b");
    drop(source);
    assert_eq!(glyph(&mut tree, 1), "");
    assert_eq!(tree.table(&table).unwrap().rows, 0);
}

#[test]
fn kinds_states_and_columns_that_move() {
    let columns = [
        TableColumn {
            title: "Host",
            width: 4,
            ..Default::default()
        },
        TableColumn {
            title: "Up",
            width: 6,
            kind: raw::ARGAND_TABLE_KIND_TIME,
            ..Default::default()
        },
        TableColumn {
            title: "Is",
            width: 6,
            kind: raw::ARGAND_TABLE_KIND_STATE,
            ..Default::default()
        },
        TableColumn {
            title: "Load",
            width: 8,
            kind: raw::ARGAND_TABLE_KIND_BAR,
            maximum: 10.,
            ink: Rgba::opaque(9, 8, 7),
            ..Default::default()
        },
    ];
    let states = [
        TableStateMark {
            name: "up",
            mark: "+",
            ink: Rgba::opaque(0, 200, 0),
        },
        TableStateMark {
            name: "down",
            mark: "-",
            ..Default::default()
        },
    ];
    let mut options = TableOptions {
        columns: &columns,
        rows: &[&["web", "187", "up", "5"], &["db", "42", "down", "10"]],
        states: &states,
        select_cells: true,
        sideways: true,
        pinned_columns: 1,
        resizable: true,
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let table = tree
        .mount_table(None, common::INTERACTIVE, &options)
        .unwrap();
    common::publish(&mut tree, 40, 3);
    let row: String = (0..40).map(|x| common::glyph(&tree, x, 1)).collect();
    assert!(row.contains("3:07") && row.contains("+up"), "{row}");
    let state = TableState {
        selected: Some(1),
        column: 2,
        sort: raw::ArgandTableSort {
            order: raw::ARGAND_TABLE_DESCENDING,
            column: 2,
        },
        ..Default::default()
    };
    tree.set_table(&table, state).unwrap();
    let have = tree.table(&table).unwrap().state;
    assert_eq!((have.selected, have.column, have.sort.column), (Some(1), 2, 2));
    tree.set_focus(Some(&table)).unwrap();
    common::press(&mut tree, raw::ARGAND_KEY_RIGHT);
    let intent = tree.peek_event_intent().unwrap();
    let event = intent.table_event().unwrap();
    assert_eq!(
        (event.kind, event.index, event.column),
        (raw::ARGAND_TABLE_SELECTED, 1, 3)
    );
    assert!(intent.lanes_event().is_err());
    tree.resize_table_column(&table, 0, 9).unwrap();
    common::publish(&mut tree, 40, 3);
    let widths = tree.table_widths(&table, 4).unwrap();
    assert_eq!((widths.len(), widths[0]), (4, 9));

    assert!(tree.table_widths(&table, 0).unwrap().is_empty());
    assert!(tree.table_widths(&table, 9).is_err());
    assert!(tree.resize_table_column(&table, 9, 5).is_err());
    options.bare = true;
    tree.configure_table(&table, &options).unwrap();
    common::publish(&mut tree, 40, 3);
    let first: String = (0..40).map(|x| common::glyph(&tree, x, 0)).collect();
    assert!(first.starts_with("db"), "{first}");
    let unnamed = [TableStateMark::default()];
    options.states = &unnamed;
    assert!(tree.configure_table(&table, &options).is_err());
}
