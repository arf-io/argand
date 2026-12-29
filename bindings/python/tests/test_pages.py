"""Page numbers, after tests/consumer/pages.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import page_chosen
from argand.input import Input
from argand.raw import lib
from support import publish


def press(tree, x, columns):
    primary = lib.ARGAND_BUTTON_PRIMARY
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (x, 0), button=primary, pressed=primary))
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (x, 0), button=primary))
    return publish(tree, columns, 3)


def turned(tree):
    page = None
    while (intent := tree.peek_intent()) is not None:
        if page_chosen(intent) is not None:
            page = page_chosen(intent)
        tree.pop_intent()
    return page


class Pages(unittest.TestCase):
    def test_turn_fold_and_configure(self):
        with Tree() as tree:
            node = tree.mount_pages(5)
            frame = publish(tree, 40, 3)
            self.assertEqual((frame.cell((1, 0)).glyph, frame.cell((4, 0)).glyph), ("\u2039", "1"))
            self.assertEqual(tree.pages(node), (0, 5))
            press(tree, 10, 40)
            self.assertEqual(turned(tree), 2)
            press(tree, 10, 40)
            self.assertIsNone(turned(tree))

            # Twenty pages in thirty columns: the first, the last and the run around page ten.
            tree.configure_pages(node, 20, current=9)
            frame = publish(tree, 30, 3)
            self.assertEqual(frame.cell((7, 0)).glyph, "\u2026")
            press(tree, 7, 30)
            self.assertEqual(turned(tree), 4)

            tree.set_page(node, 19)
            self.assertIsNone(turned(tree))
            self.assertEqual(tree.pages(node), (19, 20))
            with self.assertRaises(NativeError):
                tree.set_page(node, 20)
            tree.configure_pages(node, 3, current=99, ascii=True)
            frame = publish(tree, 30, 3)
            self.assertEqual((frame.cell((1, 0)).glyph, tree.pages(node)), ("<", (2, 3)))


if __name__ == "__main__":
    unittest.main()
