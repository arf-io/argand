"""Pins on a model view, after tests/consumer/pins.c."""

import unittest

from argand import NativeError, Tree, available_components
from argand.raw import lib
from support import publish

if "spatial" not in available_components():
    raise unittest.SkipTest("spatial omitted from this wheel")

from argand.pins import Pin, PinState
from argand.spatial import Mesh, ModelViewOptions

CUBE = ("v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
        "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n")


class PinTests(unittest.TestCase):
    def test_words_follow_points_and_hide_behind_the_body(self):
        mesh = Mesh.from_obj(CUBE)
        with Tree() as tree:
            pins = tree.mount_pins(gap=1)
            tree.mount_model_view(ModelViewOptions.recommended(mesh), parent=pins)
            front = tree.mount_pin(pins, Pin(point=(0, 0, 1), side=lib.ARGAND_PLACE_RIGHT))
            tree.mount_label("door", parent=front)
            back = tree.mount_pin(pins, Pin(point=(0, 0, -1), rank=3))
            tree.mount_label("yard", parent=back)
            self.assertEqual(tree.pin_report(front).state, PinState.NOWHERE)
            tree.tick(0)
            publish(tree, 40, 16)
            shown, hidden = tree.pin_report(front), tree.pin_report(back)
            self.assertEqual((shown.state, shown.side, shown.at[2:]), (PinState.SHOWN, lib.ARGAND_PLACE_RIGHT, (4, 1)))
            self.assertEqual(tree.frame.cell(shown.at[:2]).glyph, "d")
            self.assertEqual(hidden.state, PinState.BEHIND)
            self.assertTrue(0 < shown.depth < hidden.depth)

            tree.set_pin(back, Pin(point=(0, 0, -1), through=True, over=True))
            tree.set_pins(pins, crowd=True)
            publish(tree, 40, 16)
            self.assertEqual(tree.pin_report(back).state, PinState.SHOWN)
            with self.assertRaises(NativeError):
                tree.mount_pin(front)
            with self.assertRaises(NativeError):
                tree.set_pin(front, Pin(side=9))


if __name__ == "__main__":
    unittest.main()
