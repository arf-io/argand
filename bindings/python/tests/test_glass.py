"""Glass, and cells that are laid over cells, after tests/consumer/glass_panel.c and cell_blend_surface.c."""

import unittest

from argand import NativeError, Tree
from argand.blend import Composite
from argand.canvas import CellGlyphs
from argand.color import ColorSpace, GamutPolicy
from argand.controls import PanelOptions
from argand.glass import Glass
from argand.raw import lib
from argand.scene import Scene
from argand.shade import ShadeCell
from argand.surface import OffscreenFrame, Surface
from support import publish

RED, BLUE, BLACK, WHITE, CLEAR = (255, 0, 0, 255), (0, 0, 255, 255), (0, 0, 0, 255), (255, 255, 255, 255), (0, 0, 0, 0)
SUBCELL = Composite(method=lib.ARGAND_COMPOSITE_METHOD_SUBCELL)
LETTERS_STAY = Composite(space=ColorSpace.OKLAB, gamut=GamutPolicy.REDUCE_CHROMA)


class GlassTests(unittest.TestCase):
    def refused(self, code, call, *arguments):
        with self.assertRaises(NativeError) as refused:
            call(*arguments)
        self.assertEqual(refused.exception.code, code)

    def stage(self):
        """A blue left half of a cell, a letter, and night."""
        frame = OffscreenFrame(6, 1)
        surface = Surface.root(frame)
        surface.fill((0, 0, 6, 1), BLACK, 3)
        surface.glyph((0, 0), "\u258c", 1, BLUE, owner=3)
        surface.glyph((3, 0), "a", 1, WHITE, owner=3)
        return frame, surface

    def test_on_a_surface(self):
        whole = (0, 0, 6, 1)
        frame, surface = self.stage()
        before = [frame.cell((x, 0)) for x in range(6)]
        surface.glass(whole, Glass())
        self.assertEqual([frame.cell((x, 0)) for x in range(6)], before)
        surface.glass(whole, Glass(tint=(255, 0, 0, 128)), 9)
        letter = frame.cell((3, 0))
        self.assertEqual((letter.glyph, letter.owner), ("a", 9))
        self.assertTrue(letter.background[0] > 60 and letter.foreground[1] < 250, letter)
        # What a frost leaves of a letter is its color, and a refraction by whole cells moves it.
        frame, surface = self.stage()
        surface.glass(whole, Glass(frost=1.5))
        self.assertNotIn("a", "".join(frame.rows()))
        self.assertGreater(sum(frame.background((x, 0))[0][1] for x in range(2, 5)), 0)
        frame, surface = self.stage()
        surface.glass(whole, Glass(refraction=(1, 0)))
        self.assertEqual(frame.cell((4, 0)).glyph, "a")
        for wrong in (Glass(frost=-1), Glass(frost=lib.ARGAND_GLASS_FROST_MAX + 1), Glass(refraction=(float("nan"), 0)),
                      Glass(composite=Composite(glyphs=CellGlyphs.SEXTANTS))):
            self.refused(lib.ARGAND_RESULT_INVALID_ARGUMENT, surface.glass, whole, wrong)
        self.assertEqual(frame.cell((4, 0)).glyph, "a")

    def test_cells_over_cells(self):
        above = [ShadeCell("\u2590", 1, RED, CLEAR)]
        frame, surface = self.stage()
        surface.blend_cells((0, 0, 1, 1), above, SUBCELL, 5)
        both = frame.cell((0, 0))
        self.assertEqual({both.foreground, both.background}, {RED, BLUE})
        surface.blend_cells((1, 0, 1, 1), above)
        self.assertEqual((frame.cell((1, 0)).glyph, frame.cell((1, 0)).foreground), ("\u2590", RED))
        surface.blend_fill((0, 0, 2, 1), (0, 255, 0, 255))
        self.assertEqual({frame.background((x, 0))[0] for x in (0, 1)}, {(0, 255, 0, 255)})
        frame, surface = self.stage()
        surface.blend_fill((0, 0, 6, 1), (255, 0, 0, 128), SUBCELL)
        self.assertEqual(frame.cell((3, 0)).glyph, "a")
        self.assertGreater(frame.background((5, 0))[0][0], 60)
        with self.assertRaises(ValueError):
            surface.blend_cells((0, 0, 2, 1), above)
        self.refused(lib.ARGAND_RESULT_INVALID_ARGUMENT, surface.blend_cells, (0, 0, 1, 1), above, Composite(method=7))

    def test_a_panel(self):
        with Tree() as tree:
            layer = tree.mount_box(fallback=((0, None), (0, None), True, True))
            tree.mount_label("letters beneath", parent=layer)
            panel = PanelOptions(framed=True, border=(WHITE, CLEAR))
            node = tree.mount_glass_panel(panel, Glass(tint=(255, 0, 0, 128)), parent=layer)
            frame = publish(tree, 15, 3)
            self.assertGreater(frame.background((3, 1))[0][0], 60)
            self.assertNotEqual(frame.cell((0, 0)).glyph, "l")
            tree.set_glass_panel(node, PanelOptions(), Glass(tint=(0, 0, 255, 128), composite=LETTERS_STAY))
            frame = publish(tree, 15, 3)
            self.assertEqual(frame.cell((0, 0)).glyph, "l")
            self.assertGreater(frame.background((3, 1))[0][2], 60)
            self.refused(lib.ARGAND_RESULT_INVALID_ARGUMENT, tree.set_glass_panel, node, panel, Glass(frost=-1))
            self.assertEqual(publish(tree, 15, 3).cell((0, 0)).glyph, "l")

    def test_in_a_document(self):
        with Scene() as scene:
            scene.command({"op": "glass-panel", "id": "pane", "tint": "#ff000080", "framed": True})
            scene.advance(1000)
            self.assertGreater(scene.render(8, 3).background((4, 1))[0][0], 60)


if __name__ == "__main__":
    unittest.main()
