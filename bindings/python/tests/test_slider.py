"""Sliders, after tests/consumer/slider.c."""

import unittest

from argand import NativeError, Tree
from argand.controls import slider_changed
from argand.input import Input
from argand.raw import lib
from support import publish


def changes(tree):
    seen = []
    while (intent := tree.peek_intent()) is not None:
        change = slider_changed(intent)
        if change is not None:
            seen.append(change)
        tree.pop_intent()
    return seen


class Slider(unittest.TestCase):
    def test_keys_drag_and_range(self):
        with Tree() as tree:
            slider = tree.mount_slider(maximum=10, step=1, value=3, show_value=True)
            publish(tree, 24, 1)
            self.assertEqual(tree.frame.cell((6, 0)).glyph, "\u25cf")
            self.assertEqual(tree.frame.cell((22, 0)).glyph, "3")
            tree.set_focus(slider)
            publish(tree, 24, 1)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_RIGHT))
            self.assertEqual(changes(tree), [(4.0, 4.0, 0, True)])
            primary = lib.ARGAND_BUTTON_PRIMARY
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (10, 0), button=primary, pressed=primary))
            self.assertEqual(tree.slider(slider), (5.0, 5.0, 0, 1, False))
            tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (20, 0), button=primary))
            self.assertEqual(changes(tree), [(5.0, 5.0, 0, False), (10.0, 10.0, 0, True)])

            tree.configure_slider(slider, maximum=100, value=20, high=80, range=True)
            publish(tree, 21, 1)
            tree.dispatch(0, Input.key(ord(" ")))
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_PAGE_UP))
            self.assertEqual(changes(tree), [(20.0, 90.0, 1, True)])
            tree.set_slider(slider, 30, 40)
            self.assertEqual(tree.slider(slider)[:2], (30.0, 40.0))
            self.assertEqual(changes(tree), [])

    def test_refusals(self):
        with Tree() as tree:
            with self.assertRaises(NativeError):
                tree.mount_slider(minimum=2, maximum=1)
            slider = tree.mount_slider(step=0.25, value=0.3)
            self.assertEqual(tree.slider(slider)[0], 0.25)
            with self.assertRaises(NativeError):
                tree.set_slider(slider, 2)
            with self.assertRaises(NativeError):
                tree.configure_slider(slider, value=float("nan"))
            self.assertEqual(tree.slider(slider)[0], 0.25)


if __name__ == "__main__":
    unittest.main()
