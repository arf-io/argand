"""Popovers, after tests/consumer/popover.c."""

import unittest

from argand import NativeError, Tree
from argand.input import Input
from argand.raw import lib
from argand.window import Popover
from support import publish


def screen(tree):
    stack = tree.mount_modal_stack()
    column = tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_COLUMN, fallback=((10, 10), (1, 1), False, False), parent=stack)
    return stack, tree.mount_button("Save", parent=column, focusable=True), tree.mount_button("Open", parent=column, focusable=True)


def dismissals(tree):
    seen = 0
    while (intent := tree.peek_intent()) is not None:
        seen += intent.kind == lib.ARGAND_INTENT_MODAL_DISMISS
        tree.pop_intent()
    return seen


class PopoverTest(unittest.TestCase):
    def test_beside_the_anchor_and_closing(self):
        with Tree() as tree:
            stack, save, open_ = screen(tree)
            pop = tree.push_popover(stack, Popover(anchor=save))
            yes = tree.mount_button("Yes", parent=pop, focusable=True)
            frame = publish(tree, 30, 8, 0)
            rect, side, moved, smaller = tree.popover_placed(pop)
            self.assertEqual((rect[:2], rect[3], side, moved, smaller), ((0, 1), 1, lib.ARGAND_PLACE_BELOW, False, False))
            self.assertEqual(frame.cell((1, 1)).glyph, "Y")
            self.assertEqual(tree.focus, yes)
            tree.set_popover(pop, Popover(anchor=open_, side=lib.ARGAND_PLACE_RIGHT, size=(12, 0)))
            publish(tree, 30, 8)
            self.assertEqual(tree.popover_placed(pop)[0], (10, 1, 12, 1))
            primary = lib.ARGAND_BUTTON_PRIMARY
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (25, 6), button=primary, pressed=primary))
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (25, 6), button=primary))
            self.assertEqual(dismissals(tree), 1)
            tree.set_popover(pop, Popover(at=(20, 3, 0, 0), stay=True))
            publish(tree, 30, 8)
            self.assertEqual(tree.popover_placed(pop)[0][:2], (20, 3))
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (25, 6), button=primary, pressed=primary))
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (25, 6), button=primary))
            self.assertEqual(dismissals(tree), 0)
            self.assertTrue(tree.dismiss_modal(stack))
            publish(tree, 30, 8)
            self.assertEqual(tree.focus, None)

    def test_nowhere_and_refused(self):
        with Tree() as tree:
            stack, save, _ = screen(tree)
            pop = tree.push_popover(stack, Popover(anchor=save))
            tree.mount_button("Yes", parent=pop)
            self.assertIsNone(tree.popover_placed(pop))
            with self.assertRaises(NativeError):
                tree.set_popover(pop, Popover(anchor=pop))
            with self.assertRaises(NativeError):
                tree.push_popover(stack, Popover(side=9))
            plain = tree.push_modal(stack)
            with self.assertRaises(NativeError):
                tree.popover_placed(plain)


if __name__ == "__main__":
    unittest.main()
