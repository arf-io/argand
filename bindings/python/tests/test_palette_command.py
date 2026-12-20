"""The command palette, after tests/consumer/palette_command.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import MenuItem, menu_chosen
from argand.input import Input
from argand.raw import lib
from support import publish

ITEMS = [MenuItem("File"), MenuItem("New", "Ctrl+N", depth=1, id=1), MenuItem("Save", depth=1, id=2),
         MenuItem("Save As", depth=1, id=3), MenuItem("View"), MenuItem("Wrap", depth=1, id=4, checked=True),
         MenuItem("Zoom", depth=1, disabled=True), MenuItem("In", depth=2, id=5), MenuItem("Help", id=6)]


def chosen(tree):
    found = None
    while (intent := tree.peek_intent()) is not None:
        found = menu_chosen(intent) or found
        tree.pop_intent()
    return found


class PaletteCommand(unittest.TestCase):
    def test_match_choose_and_configure(self):
        with Tree() as tree:
            node = tree.mount_palette_command(ITEMS, placeholder="Find", ascii=True)
            frame = publish(tree, 40, 10)
            tree.set_focus(node)
            self.assertEqual(tree.palette_command(node), (6, 6, 1))
            self.assertEqual(tree.palette_matches(node), [1, 2, 3, 5, 7, 8])
            row = "".join(frame.cell((x, 2)).glyph or " " for x in range(40))
            self.assertIn("File > New", row)
            tree.set_palette_query(node, "sav")
            self.assertEqual(tree.palette_query(node), "sav")
            self.assertEqual(tree.palette_matches(node), [2, 3])
            tree.dispatch(0, Input.text("a"))
            self.assertEqual(tree.palette_query(node), "sava")
            self.assertEqual(tree.palette_command(node), (6, 1, 3))
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_BACKSPACE))
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_DOWN))
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_ENTER))
            self.assertEqual(chosen(tree), (3, 3))
            # Commands under an item that is off match, and none can be chosen.
            tree.set_palette_query(node, "zi")
            self.assertEqual(tree.palette_command(node), (6, 1, None))
            tree.configure_palette_command(node, [MenuItem("Zip", id=9)])
            self.assertEqual(tree.palette_command(node), (1, 1, 0))
            with self.assertRaises(NativeError):
                tree.set_palette_query(node, "two\nlines")
            with self.assertRaises(NativeError):
                tree.configure_palette_command(node, [MenuItem("Deep", depth=1)])
            self.assertEqual(tree.palette_query(node), "zi")


if __name__ == "__main__":
    unittest.main()
