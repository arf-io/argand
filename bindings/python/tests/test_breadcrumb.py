"""Breadcrumbs, after tests/consumer/breadcrumb.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import crumb_chosen
from argand.input import Input
from argand.raw import lib
from support import publish

PATH = ["Home", "Projects", "Argand", "docs", "guide"]


def press(tree, x, y, columns):
    primary = lib.ARGAND_BUTTON_PRIMARY
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (x, y), button=primary, pressed=primary))
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (x, y), button=primary))
    return publish(tree, columns, 8)


def chosen(tree):
    part = None
    while (intent := tree.peek_intent()) is not None:
        part = crumb_chosen(intent) if crumb_chosen(intent) is not None else part
        tree.pop_intent()
    return part


class Breadcrumb(unittest.TestCase):
    def test_choose_fold_and_configure(self):
        with Tree() as tree:
            node = tree.mount_breadcrumb(PATH)
            tree.mount_label("inside", parent=node)
            frame = publish(tree, 50, 8)
            self.assertEqual(frame.cell((8, 0)).glyph, "P")
            self.assertEqual(frame.cell((0, 1)).glyph, "i")
            self.assertEqual(tree.breadcrumb(node), (4, (5, 5), None, False))
            press(tree, 20, 0, 50)
            self.assertEqual(chosen(tree), 2)

            # Narrow: Projects and Argand fold into the ellipsis, whose list chooses.
            frame = publish(tree, 30, 8)
            self.assertEqual(frame.cell((8, 0)).glyph, "\u2026")
            # The keys are on Argand, a folded part, so the list lights it.
            press(tree, 8, 0, 30)
            self.assertEqual(tree.breadcrumb(node)[1:], ((1, 3), 2, True))
            frame = press(tree, 9, 3, 30)
            self.assertEqual(chosen(tree), 2)
            self.assertFalse(tree.breadcrumb(node)[3])

            tree.configure_breadcrumb(node, PATH[:2], ascii=True)
            frame = publish(tree, 30, 8)
            self.assertEqual(frame.cell((6, 0)).glyph, ">")
            self.assertEqual(tree.breadcrumb(node)[0], 1)
            with self.assertRaises(NativeError):
                tree.breadcrumb(tree.mount_label("x"))


if __name__ == "__main__":
    unittest.main()
