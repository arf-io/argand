import unittest
from dataclasses import replace

from argand import Input, NativeError, Tree
from argand.raw import lib
from argand.rows import RowCell, RowSource
from argand.table import (TableColumn, TableKind, TableOptions, TableOrder, TablePage, TableState,
                          TableStateMark)


class TableTests(unittest.TestCase):
    def test_page_replacement_keeps_selection(self):
        with Tree() as tree:
            options = TableOptions((TableColumn("Name"),), (("A",), ("B",)),
                                   TablePage(10000, 95), TableState(95, 95))
            table = tree.mount_table(options)
            tree.publish(14, 3)
            view = tree.table(table)
            self.assertEqual((view.first_row, view.visible_rows, view.state.selected), (95, 2, 95))
            tree.set_table(table, TableState(99, 98))
            options = replace(options, rows=(("C",), ("D",)), page=TablePage(10000, 98), state=None)
            tree.configure_table(table, options)
            tree.publish(14, 3)
            view = tree.table(table)
            self.assertEqual((view.first_row, view.state.selected), (98, 99))
            for ascii, mark in ((False, "\u25b4"), (True, "^")):
                tree.configure_table(table, replace(options, state=TableState(order=TableOrder.ASCENDING), ascii=ascii))
                tree.publish(14, 3)
                self.assertEqual(tree.frame.cell((6, 0)).glyph, mark)
            with self.assertRaises(ValueError):
                tree.configure_table(table, replace(options, rows=(("extra", "cell"),)))

    def test_numbers_stand_under_one_another_and_sort_by_value(self):
        with Tree() as tree:
            cost = TableColumn("Cost", align=lib.ARGAND_ALIGN_END, decimals=1, numeric=True)
            options = TableOptions((TableColumn("Name", 6), cost), (("a", "10"), ("b", "9.5"), ("c", ""), ("d", "11")),
                                   state=TableState(order=TableOrder.ASCENDING, sort_column=1), position=True)
            table = tree.mount_table(options)
            tree.publish(20, 3)
            self.assertEqual([tree.frame.cell(at).glyph for at in ((1, 1), (16, 1), (1, 2), (15, 2), (19, 1))],
                             ["b", ".", "a", "0", "\u2590"])
            with self.assertRaises(NativeError):
                tree.configure_table(table, replace(options, columns=(options.columns[0], replace(cost, align=lib.ARGAND_ALIGN_START))))

    def test_a_source_shows_what_was_written(self):
        source = RowSource(2)
        source.write(0, (("b", RowCell("2", foreground=(200, 0, 0, 255))), ("a", "10")))
        options = TableOptions((TableColumn("Name", 6), TableColumn("Cost", numeric=True)), source=source, follow=True)
        with Tree() as tree:
            table = tree.mount_table(options)
            tree.publish(14, 3)
            self.assertEqual([tree.frame.cell((1, y)).glyph for y in (1, 2)], ["b", "a"])
            source.write(1, (("c", "3"), ("d", "4")))
            tree.publish(14, 3)
            self.assertEqual([tree.frame.cell((1, y)).glyph for y in (1, 2)], ["c", "d"])
            view = tree.table(table)
            self.assertEqual((view.rows, view.first_row, view.sorting), (3, 1, False))
            tree.set_table(table, TableState(order=TableOrder.DESCENDING, sort_column=1))
            self.assertEqual(tree.table_row(table, 0), 2)
            have = source.view()
            self.assertEqual((have.rows, have.columns), (3, 2))
            for rows in ((("x",),), (("x", "1"), ("y",))):
                with self.assertRaises(ValueError):
                    source.write(0, rows)
            for refused in (lambda: source.write(9, (("x", "1"),)), lambda: source.write(0, (("x" * 1025, "1"),)),
                            lambda: tree.configure_table(table, replace(options, rows=(("x", "1"),))), lambda: RowSource(0)):
                with self.assertRaises(NativeError):
                    refused()
            self.assertEqual(source.view(), have)
            source.resize(1)
            tree.publish(14, 3)
            self.assertEqual((tree.table(table).rows, tree.frame.cell((1, 1)).glyph), (1, "b"))
            source.close()
            tree.publish(14, 3)
            self.assertEqual((tree.table(table).rows, tree.frame.cell((1, 1)).glyph), (0, ""))
            for closed in (source.view, lambda: tree.configure_table(table, options)):
                with self.assertRaises(ReferenceError):
                    closed()

    def test_a_table_keeps_its_source(self):
        import gc
        with Tree() as tree:
            source = RowSource(1)
            source.write(0, (("kept",),))
            table = tree.mount_table(TableOptions((TableColumn("Name"),), source=source))
            del source
            gc.collect()
            tree.publish(14, 3)
            self.assertEqual((tree.table(table).rows, tree.frame.cell((1, 1)).glyph), (1, "k"))

    def test_kinds_states_and_columns_that_move(self):
        columns = (TableColumn("Host", 4), TableColumn("Up", 6, kind=TableKind.TIME), TableColumn("Is", 6, kind=TableKind.STATE),
                   TableColumn("Load", 8, kind=TableKind.BAR, maximum=10, ink=(9, 8, 7)))
        options = TableOptions(columns, (("web", "187", "up", "5"), ("db", "42", "down", "10")), select_cells=True, sideways=True,
                               pinned_columns=1, resizable=True,
                               states=(TableStateMark("up", "+", (0, 200, 0)), TableStateMark("down", "-", (200, 0, 0))))
        with Tree() as tree:
            table = tree.mount_table(options)
            tree.publish(40, 3)
            row = "".join(tree.frame.cell((x, 1)).glyph or " " for x in range(40))
            self.assertIn("3:07", row)
            self.assertIn("+ up", row)
            tree.set_table(table, TableState(selected=1, column=2, order=TableOrder.DESCENDING, sort_column=2))
            state = tree.table(table).state
            self.assertEqual((state.selected, state.column, state.sort_column), (1, 2, 2))
            tree.set_focus(table)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_RIGHT))
            event = tree.peek_table_event()
            self.assertEqual((event.kind, event.index, event.column), (lib.ARGAND_TABLE_SELECTED, 1, 3))
            self.assertEqual(tree.table_widths(table, 4)[0], 4)
            tree.resize_table_column(table, 0, 9)
            tree.publish(40, 3)
            self.assertEqual(tree.table_widths(table, 1), (9,))
            for refused in (lambda: tree.resize_table_column(table, 9, 5), lambda: tree.table_widths(table, 9),
                            lambda: tree.configure_table(table, replace(options, states=(TableStateMark(""),)))):
                with self.assertRaises(NativeError):
                    refused()
            tree.configure_table(table, replace(options, bare=True))
            tree.publish(40, 3)
            self.assertEqual(tree.frame.cell((1, 0)).glyph, "d")
