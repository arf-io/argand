"""Tooltips, after tests/consumer/tooltip.c."""

import unittest

from argand import NativeError, Tree
from argand.input import Input
from argand.raw import lib
from support import publish


def column(tree, host):
    box = tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_COLUMN, fallback=((21, 21), (1, 1), False, False), parent=host)
    return tree.mount_button("Save", parent=box), tree.mount_button("Open", parent=box)


def move(tree, at, x, y):
    tree.dispatch(at, Input.pointer(lib.ARGAND_EVENT_POINTER_MOVE, 1, (x, y)))


class Tooltip(unittest.TestCase):
    def test_rest_switch_and_leave(self):
        with Tree() as tree:
            host = tree.mount_tooltips()
            save, open_ = column(tree, host)
            tree.set_tooltip(host, save, "Save the file")
            tree.set_tooltip(host, open_, "Open")
            publish(tree, 30, 6, 0)
            self.assertEqual(tree.tooltips(host), (None, None, 2))
            move(tree, 1_000_000, 3, 0)
            publish(tree, 30, 6, 1_000_000)
            self.assertEqual(tree.tooltips(host), (None, save, 2))
            frame = publish(tree, 30, 6, 1_500_000)
            self.assertEqual(tree.tooltips(host)[0], save)
            self.assertEqual(frame.cell((1, 1)).glyph, "S")
            move(tree, 1_600_000, 3, 1)
            frame = publish(tree, 30, 6, 1_600_000)
            self.assertEqual(tree.tooltips(host)[0], open_)
            self.assertEqual(frame.cell((1, 0)).glyph, "O")
            move(tree, 1_700_000, 25, 4)
            publish(tree, 30, 6, 1_700_000)
            self.assertEqual(tree.tooltips(host), (None, None, 2))
            tree.set_tooltip(host, open_, "")
            self.assertEqual(tree.tooltips(host)[2], 1)

    def test_below_and_wrapped(self):
        with Tree() as tree:
            host = tree.mount_tooltips(width=8, below=True, delay_us=10)
            save, open_ = column(tree, host)
            tree.set_tooltip(host, open_, "Open a file")
            publish(tree, 30, 6, 0)
            move(tree, 100, 3, 1)
            publish(tree, 30, 6, 100)
            frame = publish(tree, 30, 6, 110)
            self.assertEqual((frame.cell((1, 2)).glyph, frame.cell((1, 3)).glyph), ("O", "f"))
            tree.configure_tooltips(host, width=40, below=True)
            frame = publish(tree, 30, 6, 200)
            self.assertEqual(frame.cell((8, 2)).glyph, "f")
            self.assertEqual(tree.tooltips(host)[2], 1)

    def test_refusals(self):
        with Tree() as tree:
            host = tree.mount_tooltips()
            save, _ = column(tree, host)
            with self.assertRaises(NativeError):
                tree.set_tooltip(host, host, "itself")
            with self.assertRaises(NativeError):
                tree.tooltips(save)


if __name__ == "__main__":
    unittest.main()
