"""Tabs, after tests/consumer/tabs.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import tab_selected
from argand.input import Input
from argand.raw import lib
from support import publish


def press(tree, x, y, columns):
    primary = lib.ARGAND_BUTTON_PRIMARY
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (x, y), button=primary, pressed=primary))
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (x, y), button=primary))
    publish(tree, columns, 6)


def selected(tree):
    page = None
    while (intent := tree.peek_intent()) is not None:
        page = tab_selected(intent) if tab_selected(intent) is not None else page
        tree.pop_intent()
    return page


class Tabs(unittest.TestCase):
    def test_select_overflow_and_configure(self):
        with Tree() as tree:
            tabs = tree.mount_tabs(["One", "Two", "Three"])
            publish(tree, 30, 6)
            self.assertEqual(tree.frame.cell((6, 0)).glyph, "T")
            self.assertEqual(tree.tabs(tabs), (0, 3, None, False))
            press(tree, 12, 0, 30)
            self.assertEqual(selected(tree), 2)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_LEFT))
            self.assertEqual(selected(tree), 1)

            # Narrow: Two and Three go behind the guillemet, whose list selects.
            publish(tree, 12, 6)
            self.assertEqual(tree.tabs(tabs)[1], 1)
            self.assertEqual(tree.frame.cell((6, 0)).glyph, "\u00bb")
            press(tree, 6, 0, 12)
            self.assertEqual(tree.tabs(tabs), (1, 1, 1, True))
            press(tree, 3, 3, 12)
            self.assertEqual(selected(tree), 2)
            self.assertFalse(tree.tabs(tabs)[3])

            tree.select_tab(tabs, 0)
            self.assertIsNone(selected(tree))
            tree.configure_tabs(tabs, ["Left", "Right"], selected=1, ascii=True)
            publish(tree, 30, 6)
            self.assertEqual(tree.frame.cell((7, 0)).glyph, "R")
            self.assertEqual(tree.tabs(tabs)[0], 1)
            with self.assertRaises(NativeError):
                tree.configure_tabs(tabs, ["A"], selected=2)
            with self.assertRaises(NativeError):
                tree.select_tab(tabs, 5)


if __name__ == "__main__":
    unittest.main()
