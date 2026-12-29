"""The placement rule and the menu, after tests/consumer/placement.c and tests/consumer/menu.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import MenuItem, menu_chosen, place
from argand.input import Input
from argand.raw import lib
from support import publish

ITEMS = [MenuItem("File", id=1), MenuItem("New", "^N", depth=1, id=10), MenuItem(depth=1, separator=True),
         MenuItem("Recent", depth=1, id=12), MenuItem("a.txt", depth=2, id=30), MenuItem("Help", id=3)]


def press(tree, x, y):
    primary = lib.ARGAND_BUTTON_PRIMARY
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (x, y), button=primary, pressed=primary))
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (x, y), button=primary))
    publish(tree, 30, 10)


class Placement(unittest.TestCase):
    def test_sides_moves_and_refusals(self):
        self.assertEqual(place((2, 1, 6, 1), (10, 4), (0, 0, 40, 12)), ((2, 2, 10, 4), lib.ARGAND_PLACE_BELOW, False, False))
        self.assertEqual(place((2, 10, 6, 1), (10, 4), (0, 0, 40, 12))[:2], ((2, 6, 10, 4), lib.ARGAND_PLACE_ABOVE))
        self.assertEqual(place((39, 11, 0, 0), (8, 3), (0, 0, 40, 12)), ((32, 8, 8, 3), lib.ARGAND_PLACE_ABOVE, True, False))
        with self.assertRaises(NativeError):
            place((0, 0, 1, 1), (0, 2), (0, 0, 40, 12))


class Menu(unittest.TestCase):
    def test_open_choose_and_close(self):
        with Tree() as tree:
            menu = tree.mount_menu(ITEMS)
            publish(tree, 30, 10)
            self.assertEqual(tree.frame.cell((1, 0)).glyph, "F")
            press(tree, 2, 0)
            self.assertEqual(tree.menu(menu), (1, None, True))
            self.assertEqual(tree.frame.cell((2, 2)).glyph, "N")
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_DOWN))
            self.assertEqual(tree.menu(menu)[1], 1)
            press(tree, 3, 2)
            chosen = None
            while (intent := tree.peek_intent()) is not None:
                chosen = menu_chosen(intent) or chosen
                tree.pop_intent()
            self.assertEqual(chosen, (10, 1))
            self.assertEqual(tree.menu(menu), (0, None, False))
            tree.open_menu_at(menu, (28, 9))
            self.assertEqual(tree.menu(menu)[0], 1)
            tree.close_menu(menu)
            self.assertEqual(tree.menu(menu)[0], 0)
            tree.configure_menu(menu, [MenuItem("Go", id=7)], ascii=True)
            publish(tree, 30, 10)
            self.assertEqual(tree.frame.cell((1, 0)).glyph, "G")
            with self.assertRaises(NativeError):
                tree.configure_menu(menu, [MenuItem(separator=True)])


if __name__ == "__main__":
    unittest.main()
