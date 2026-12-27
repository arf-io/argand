import unittest
from dataclasses import replace

from argand import Input, NativeError, Tree
from argand.lanes import Lane, LaneMark, LanesOptions, LanesState, LanesStyle
from argand.raw import lib
from argand.rows import RowSource

RED = (200, 0, 0, 255)
OPTIONS = LanesOptions((Lane("a", RED), Lane("b")), (LaneMark(0, 0, 10), LaneMark(1, 5), LaneMark(1, 8, open=True)),
                       last=20, name_columns=2)


def ground(tree, x, y):
    return tree.frame.cell((x, y)).background


class LanesTests(unittest.TestCase):
    def test_marks_are_drawn_and_answer(self):
        with Tree() as tree:
            lanes = tree.mount_lanes(OPTIONS)
            tree.publish(40, 4)
            view = tree.lanes(lanes)
            self.assertEqual((view.lanes, view.marks, view.first, view.last, view.state), (2, 3, 0, 20, LanesState()))
            x, y, columns, rows = tree.lane_mark_place(lanes, 0)
            self.assertEqual((ground(tree, x, y), rows), (RED, 1))
            tree.set_focus(lanes)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_HOME))
            event = tree.peek_lanes_event()
            self.assertEqual((event.kind, event.mark), (lib.ARGAND_LANES_SELECTED, 0))
            self.assertIsNone(tree.peek_diff_event())
            tree.pop_intent()
            self.assertIsNone(tree.peek_lanes_event())
            tree.set_lanes(lanes, LanesState(12, 20, cursor=15))
            tree.publish(40, 4)
            view = tree.lanes(lanes)
            self.assertEqual((view.start, view.end, view.state.cursor, view.state.selected), (12, 20, 15, None))
            self.assertIsNone(tree.lane_mark_place(lanes, 0))
            tree.configure_lanes(lanes, replace(OPTIONS, style=LanesStyle(mark=(1, 2, 3))))
            self.assertEqual(tree.lanes(lanes).state, view.state)

    def test_marks_out_of_rows(self):
        with RowSource(4) as source, Tree() as tree:
            source.write(0, (("a", "0", "10", "one"), ("new", "5", "+", "two")))
            lanes = tree.mount_lanes(LanesOptions((Lane("a"),), source=source))
            tree.publish(40, 4)
            self.assertEqual((tree.lanes(lanes).lanes, tree.lanes(lanes).marks), (2, 2))

    def test_what_is_refused_changes_nothing(self):
        with Tree() as tree:
            lanes = tree.mount_lanes(OPTIONS)
            tree.publish(40, 4)
            before = tree.lanes(lanes)
            for refused in (lambda: tree.configure_lanes(lanes, replace(OPTIONS, marks=(LaneMark(7, 0, 1),))),
                            lambda: tree.configure_lanes(lanes, replace(OPTIONS, marks=(LaneMark(0, 2, 1),))),
                            lambda: tree.set_lanes(lanes, LanesState(selected=9)),
                            lambda: tree.lane_mark_place(lanes, 9)):
                with self.assertRaises(NativeError):
                    refused()
            self.assertEqual(tree.lanes(lanes), before)


if __name__ == "__main__":
    unittest.main()
