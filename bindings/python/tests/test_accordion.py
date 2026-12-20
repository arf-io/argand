"""Accordions, after tests/consumer/accordion.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import accordion_toggled
from argand.input import Input
from argand.raw import lib
from support import publish


def press(tree, x, y):
    primary = lib.ARGAND_BUTTON_PRIMARY
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (x, y), button=primary, pressed=primary))
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (x, y), button=primary))
    return publish(tree, 30, 8)


def toggles(tree):
    seen = []
    while (intent := tree.peek_intent()) is not None:
        if accordion_toggled(intent) is not None:
            seen.append(accordion_toggled(intent))
        tree.pop_intent()
    return seen


class Accordion(unittest.TestCase):
    def test_open_close_and_configure(self):
        with Tree() as tree:
            node = tree.mount_accordion(["One", "Two", "Three"], open=[0])
            for text in ("first", "second", "third"):
                tree.mount_label(text, parent=node)
            frame = publish(tree, 30, 8)
            self.assertEqual(tree.accordion(node), (0, 1))
            self.assertEqual(frame.cell((3, 0)).glyph, "O")
            self.assertEqual(frame.cell((0, 1)).glyph, "f")
            self.assertEqual(frame.cell((3, 2)).glyph, "T")

            # A press on Two's title opens it; the intent says which, and that it is open.
            frame = press(tree, 3, 2)
            self.assertEqual(toggles(tree), [(1, True)])
            self.assertTrue(tree.section_open(node, 1))
            self.assertEqual(frame.cell((0, 3)).glyph, "s")
            self.assertEqual(tree.accordion(node), (1, 2))

            # Keys: Left closes the current section.
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_LEFT))
            publish(tree, 30, 8)
            self.assertEqual(toggles(tree), [(1, False)])

            # From the program, and with single: opening one closes the other, and no intent.
            tree.configure_accordion(node, ["One", "Two", "Three"], open=[2], single=True, ascii=True)
            tree.set_section(node, 0, True)
            frame = publish(tree, 30, 8)
            self.assertEqual(toggles(tree), [])
            self.assertFalse(tree.section_open(node, 2))
            self.assertEqual(frame.cell((1, 0)).glyph, "v")

            with self.assertRaises(ValueError):
                tree.configure_accordion(node, ["One"], open=[3])
            with self.assertRaises(NativeError):
                tree.configure_accordion(node, ["One", "Two"], open=[0, 1], single=True)
            with self.assertRaises(NativeError):
                tree.set_section(node, 5, True)
            with self.assertRaises(NativeError):
                tree.section_open(node, 5)


if __name__ == "__main__":
    unittest.main()
