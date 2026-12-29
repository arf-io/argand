"""Gradients, after tests/consumer/gradient_fill.c, gradient_view.c and cell_fit.c."""

import unittest

from argand import Letters, NativeError, Tree
from argand.blend import Composite, composite_rgba
from argand.canvas import CellGlyphs, cell_fit
from argand.color import ColorDepth, ColorSpace, GamutPolicy, SpaceColor, TerminalColors
from argand.gradient import (Gradient, GradientAddress, GradientFill, GradientShape, GradientStop, GradientTarget,
                             Interpolation)
from argand.raw import lib
from argand.scene import Scene
from argand.surface import OffscreenFrame, Surface
from support import publish

RED, BLUE = (255, 0, 0, 255), (0, 0, 255, 255)
BLACK, WHITE = (0, 0, 0, 255), (255, 255, 255, 255)
SWEEP = Gradient.of(RED, BLUE)
SUBCELL = Composite(method=lib.ARGAND_COMPOSITE_METHOD_SUBCELL)


class GradientTests(unittest.TestCase):
    def refused(self, code, call, *arguments):
        with self.assertRaises(NativeError) as refused:
            call(*arguments)
        self.assertEqual(refused.exception.code, code)

    def test_on_a_surface(self):
        frame = OffscreenFrame(12, 2)
        surface = Surface.root(frame)
        whole = (0, 0, 12, 2)
        surface.fill_gradient(whole, GradientFill(SWEEP, owner=7))
        (left, owner), (middle, _), (right, _) = (frame.background(at) for at in ((0, 0), (6, 0), (11, 1)))
        self.assertTrue(left[0] > 230 and left[2] < 60 and right[2] > 230 and right[0] < 60, (left, right))
        self.assertEqual(owner, 7)
        # Nothing said is OKLab, and a record given is taken as it stands.
        for way, same in ((Interpolation(ColorSpace.SRGB, GamutPolicy.CLIP), False), (Interpolation(), True)):
            surface.fill_gradient(whole, GradientFill(SWEEP, interpolation=way))
            self.assertEqual(frame.background((6, 0))[0] == middle, same, way)
        # A way around the hues without a space goes around them.
        middles = []
        for space in ({}, {"space": ColorSpace.OKLCH}, {"space": ColorSpace.OKLAB}):
            surface.fill_gradient(whole, GradientFill(SWEEP, interpolation=Interpolation(hue=lib.ARGAND_HUE_LONGER, **space)))
            middles.append(frame.background((6, 0))[0])
        self.assertTrue(middles[0] == middles[1] != middles[2], middles)
        surface.fill_gradient(whole, GradientFill(SWEEP))
        invalid = lib.ARGAND_RESULT_INVALID_ARGUMENT
        for wrong in (GradientFill(Gradient(())), GradientFill(SWEEP, start=(3, 0), end=(3, 0)), GradientFill(SWEEP, shape=9),
                      GradientFill(SWEEP, glyphs=CellGlyphs.SEXTANTS), GradientFill(SWEEP, background=SWEEP),
                      GradientFill(SWEEP, composite=SUBCELL), GradientFill(SWEEP, composite=Composite(glyphs=1))):
            self.refused(invalid, surface.fill_gradient, whole, wrong)
        self.refused(lib.ARGAND_RESULT_OUT_OF_RANGE, surface.fill_gradient, (12, 0, 3, 2), GradientFill(SWEEP))
        self.assertEqual(frame.background((6, 0))[0], middle)

    def test_colors_and_stops(self):
        frame = OffscreenFrame(8, 1)
        surface = Surface.root(frame)
        # A hard edge, with a color as text and one in its own space, that runs twice.
        stops = Gradient((GradientStop(0, "#ff0000"), GradientStop(0.5, 0xFF0000), GradientStop(0.5, SpaceColor(ColorSpace.SRGB, (0, 0, 1))),
                          GradientStop(1, BLUE)), GradientAddress.REPEAT)
        surface.fill_gradient((0, 0, 8, 1), GradientFill(stops, start=(0, 0), end=(4, 0)))
        self.assertEqual([frame.background((x, 0))[0] for x in range(8)], [RED, RED, BLUE, BLUE] * 2)

    def test_inside_the_cells(self):
        frame = OffscreenFrame(16, 4)
        Surface.root(frame).fill_gradient((0, 0, 16, 4), GradientFill(
            Gradient.of(BLACK, WHITE), target=GradientTarget.CELL, terminal=TerminalColors(ColorDepth.PALETTE, (BLACK, WHITE))))
        drawn = 0
        for x in range(16):
            cell = frame.cell((x, 1))
            self.assertIn(frame.background((x, 1))[0], (BLACK, WHITE))
            if cell.glyph.strip():
                drawn += 1
                self.assertIn(cell.foreground, (BLACK, WHITE))
        self.assertGreater(drawn, 5)

    def test_components(self):
        with Tree() as tree:
            node = tree.mount_gradient_fill(GradientFill(SWEEP))
            self.assertGreater(publish(tree, 12, 2).cell((0, 0)).background[0], 230)
            back = GradientFill(Gradient.of(BLUE, RED), shape=GradientShape.DIAMOND)
            tree.set_gradient_fill(node, back)
            self.assertGreater(publish(tree, 12, 2).cell((11, 0)).background[0], 200)
            self.refused(lib.ARGAND_RESULT_INVALID_ARGUMENT, tree.set_gradient_fill, node, GradientFill(Gradient(())))
            self.assertGreater(publish(tree, 12, 2).cell((11, 0)).background[0], 200)
            tree.remove(node)

            ink = GradientFill(SWEEP)
            node = tree.mount_gradient_text("gradients", ink, under=back, link="https://example.org/", letters=Letters.BOLD)
            frame = publish(tree, 12, 2)
            first, last = frame.cell((0, 0)), frame.cell((8, 0))
            self.assertEqual((first.glyph, last.glyph, first.link, first.letters), ("g", "s", "https://example.org/", Letters.BOLD))
            self.assertTrue(first.foreground[0] > 230 and last.foreground[2] > 220, (first, last))
            self.refused(lib.ARGAND_RESULT_INVALID_ARGUMENT, tree.set_gradient_text, node, "new",
                         GradientFill(SWEEP, target=GradientTarget.BOTH))
            tree.set_gradient_text(node, "new", ink)
            first = publish(tree, 12, 2).cell((0, 0))
            self.assertEqual((first.glyph, first.link, first.letters), ("n", "", Letters(0)))

    def test_what_the_terminal_shows(self):
        shows = TerminalColors(ColorDepth.PALETTE, (RED, BLUE, RED), (0, 9, 0, 255), True, lacks=CellGlyphs.BRAILLE)
        with Tree() as tree:
            self.assertEqual((tree.terminal_colors.depth, tree.terminal_colors.palette), (ColorDepth.TRUECOLOR, ()))
            tree.set_terminal_colors(shows)
            self.refused(lib.ARGAND_RESULT_INVALID_ARGUMENT, tree.set_terminal_colors, TerminalColors(7))
            has = tree.terminal_colors
            self.assertEqual((has.depth, has.palette, has.matte[1], has.ascii, has.lacks),
                             (ColorDepth.PALETTE, (RED, BLUE), 9, True, CellGlyphs.BRAILLE))
        with Scene() as scene:
            scene.tree.set_terminal_colors(shows)
            scene.command({"op": "gradient-fill", "id": "sky", "target": "cell",
                           "stops": [{"position": 0, "color": "#ff0000"}, {"position": 1, "color": "#0000ff"}]})
            scene.advance(1000)
            cell = scene.render(8, 2).cell((4, 1))
            self.assertLess(len(cell.glyph.encode()), 2)
            self.assertIn(cell.background, (RED, BLUE))

    def test_a_cell_for_a_terminal(self):
        gray = [(128, 128, 128)] * 32
        plain = cell_fit(gray, (4, 8))
        self.assertEqual(cell_fit(gray, (4, 8), terminal=TerminalColors()), plain)
        mono = cell_fit(gray, (4, 8), terminal=TerminalColors(ColorDepth.MONO), cell=(3, 0))
        self.assertTrue(mono.glyph.strip())
        # A gray of 128 fills half a cell in sRGB, a quarter in linear light and three fifths in OKLab.
        dots = {cell_fit(gray, (4, 8), CellGlyphs.BRAILLE, terminal=TerminalColors(ColorDepth.MONO), space=space).glyph
                for space in (ColorSpace.OKLAB, ColorSpace.SRGB, ColorSpace.LINEAR_SRGB)}
        self.assertEqual(len(dots), 3)
        for space in (ColorSpace.OKLCH, ColorSpace.DEFAULT):
            self.assertEqual(cell_fit(gray, (4, 8), space=space), plain)
        with self.assertRaises(NativeError) as refused:
            cell_fit(gray, (4, 8), space=ColorSpace.HSL)
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
        green = (0, 255, 0, 255)
        mixed = [green, BLUE, BLUE, green] * 2
        self.assertNotEqual(cell_fit(mixed, (2, 4), CellGlyphs.QUADRANTS).background,
                            cell_fit(mixed, (2, 4), CellGlyphs.QUADRANTS, gamut=GamutPolicy.REDUCE_CHROMA).background)
        with self.assertRaises(NativeError) as refused:
            cell_fit(gray, (4, 8), terminal=TerminalColors(ColorDepth.PALETTE, (RED,) * 257))
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
        with self.assertRaises(NativeError):
            composite_rgba(RED, BLUE, SUBCELL)


if __name__ == "__main__":
    unittest.main()
