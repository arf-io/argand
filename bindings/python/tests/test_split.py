"""Splits, after tests/consumer/split.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import split_moved
from argand.input import Input
from argand.raw import lib
from support import publish


def moves(tree):
    seen = []
    while (intent := tree.peek_intent()) is not None:
        move = split_moved(intent)
        if move is not None:
            seen.append(move)
        tree.pop_intent()
    return seen


class Split(unittest.TestCase):
    def test_shares_drag_keys_and_back(self):
        with Tree() as tree:
            split = tree.mount_split(shares=[1, 2], least=[3])
            for text in ("left", "right"):
                tree.mount_label(text, parent=split)
            publish(tree, 21, 2)
            self.assertEqual(tree.split_sizes(split), [7, 13])
            self.assertEqual(tree.frame.cell((7, 0)).glyph, "\u2502")
            self.assertEqual(tree.split(split), (2, 0, None))
            primary = lib.ARGAND_BUTTON_PRIMARY
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (7, 0), button=primary, pressed=primary))
            self.assertEqual(tree.split(split), (2, 0, 0))
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_MOVE, 1, (12, 0), pressed=primary))
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (1, 0), button=primary))
            self.assertEqual(moves(tree), [(0, 12, False), (0, 3, True)])
            publish(tree, 21, 2)
            self.assertEqual(tree.split_sizes(split), [3, 17])

            tree.set_focus(split)
            publish(tree, 21, 2)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_ENTER))
            self.assertEqual(moves(tree), [(0, 7, True)])
            tree.set_split(split, [1, 1])
            publish(tree, 21, 2)
            self.assertEqual((tree.split_sizes(split), moves(tree)), ([10, 10], []))

            tree.configure_split(split, stacked=True, ascii=True)
            publish(tree, 4, 5)
            self.assertEqual(tree.split_sizes(split), [2, 2])
            self.assertEqual(tree.frame.cell((0, 2)).glyph, "-")

    def test_refusals(self):
        with Tree() as tree:
            with self.assertRaises(NativeError):
                tree.mount_split(shares=[1, 0])
            split = tree.mount_split()
            with self.assertRaises(NativeError):
                tree.set_split(split, [float("nan")])
            with self.assertRaises(NativeError):
                tree.configure_split(split, shares=[-1])
            self.assertEqual(tree.split_sizes(split), [])


if __name__ == "__main__":
    unittest.main()
