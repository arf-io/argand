"""Sampler averaging rules and canvas depth, after tests/consumer/skin.c and depth.c."""

import unittest

from argand import CallError, NativeError
from argand.blend import Composite
from argand.canvas import (Canvas, CanvasCoverage, CanvasFragment, CanvasInk, CanvasPixel, CanvasRender, CellRule,
                             DepthCompare, DepthRule, LineRule, SampleAverage, SampleOptions, GlyphStyle,
                             CellGlyphs, cell_fit, cell_sample, cell_shape,
                             parse_glyph_style)
from argand.mix import MixRounding
from argand.raw import lib

NIGHT = (10, 20, 30, 255)
RED = (200, 0, 0, 255)
BLUE = (0, 0, 200, 255)


def braille(average):
    return SampleOptions(GlyphStyle.BRAILLE, average)


class CellFitTests(unittest.TestCase):
    def test_the_closest_character(self):
        cell = cell_fit([RED, BLUE, BLUE, BLUE, BLUE, BLUE], (2, 3), CellGlyphs.SEXTANTS)
        self.assertEqual((cell.glyph, cell.foreground, cell.background, cell.owner), ("\U0001fb00", RED, BLUE, 0))
        self.assertEqual(cell_fit([RED] * 32, (4, 8)).glyph, " ")
        self.assertEqual(parse_glyph_style("finest"), GlyphStyle.FINEST)

    def test_refusals(self):
        with self.assertRaises(ValueError):
            cell_fit([RED], (2, 3))
        for grid, glyphs in (((2, 5), 0), ((2, 4), 512), ((2, 4), 65), ((0, 0), 0)):
            with self.assertRaises(NativeError) as refused:
                cell_fit([RED] * (grid[0] * grid[1]), grid, glyphs)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)


class CellShapeTests(unittest.TestCase):
    def test_a_shape_is_pixels(self):
        self.assertEqual(cell_shape("\u2584", 6, 12), bytes(36) + b"\xff" * 36)
        self.assertIsNone(cell_shape("A", 6, 12))

    def test_refusals(self):
        for width, height in ((0, 12), (6, 0), (1025, 12)):
            with self.assertRaises(NativeError) as refused:
                cell_shape("\u2584", width, height)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)


class SampleAverageTests(unittest.TestCase):
    def test_rules_over_two_samples(self):
        tile = [CanvasPixel((200, 0, 0, 255), covered=True), CanvasPixel((101, 0, 0, 255), covered=True)]
        tile += [CanvasPixel((0, 0, 0, 0))] * 6
        cell = cell_sample(tile, braille(SampleAverage.SRGB))
        self.assertEqual((cell.glyph, cell.foreground[:3]), ("⠉", (151, 0, 0)))
        self.assertEqual(cell_sample(tile, braille(SampleAverage.SRGB_FLOOR)).foreground[:3], (150, 0, 0))
        self.assertEqual(cell_sample(tile, braille(SampleAverage.LAST)).foreground[:3], (101, 0, 0))
        stock = cell_sample(tile, SampleOptions(GlyphStyle.BRAILLE))
        self.assertEqual(cell_sample(tile, braille(SampleAverage.LINEAR)), stock)
        self.assertGreater(stock.foreground[0], 151)

        tile[0], tile[1] = CanvasPixel((255, 0, 0, 255), covered=True), CanvasPixel((0, 0, 255, 255), covered=True)
        lab = cell_sample(tile, braille(SampleAverage.OKLAB)).foreground
        lch = cell_sample(tile, braille(SampleAverage.OKLCH)).foreground
        hsl = cell_sample(tile, braille(SampleAverage.HSL)).foreground
        self.assertTrue(lab[0] and lab[2] and lch[0] and lch[2])
        self.assertLess(lch[1], lab[1])
        self.assertEqual(hsl[:3], (255, 0, 255))

        tile[1] = CanvasPixel((0, 255, 0, 0), covered=True)
        for average in range(SampleAverage.LINEAR, SampleAverage.LAST + 1):
            self.assertEqual(cell_sample(tile, braille(average)).foreground[:3], (255, 0, 0), average)
        with self.assertRaises(NativeError) as refused:
            cell_sample(tile, braille(99))
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

    def test_newest_takes_the_latest_stroke_and_block_rule(self):
        tile = [CanvasPixel((255, 0, 0, 255), covered=True, stamp=2), CanvasPixel((0, 0, 255, 255), covered=True, stamp=5)]
        tile += [CanvasPixel((0, 0, 0, 255), stamp=0)] * 6
        newest = cell_sample(tile, braille(SampleAverage.NEWEST))
        self.assertEqual(newest.foreground[:3], (0, 0, 255))
        block = cell_sample(tile, SampleOptions(GlyphStyle.CELL, SampleAverage.SRGB), rule=CellRule.BLOCK,
                            background=[(1, 2, 3, 255)] * 8)
        self.assertEqual(block.glyph, "█")
        self.assertEqual(parse_glyph_style("braille"), GlyphStyle.BRAILLE)
        with self.assertRaises(NativeError):
            parse_glyph_style("nonsense")


class DepthTests(unittest.TestCase):
    def test_depth_plane_rules_and_blend_callback(self):
        with Canvas(4, 4) as canvas:
            canvas.clear(NIGHT)
            near = CanvasFragment((1, 1), 2, CanvasInk(RED, owner=7))
            with self.assertRaises(NativeError) as phase:
                canvas.depth((0, 0))
            self.assertEqual(phase.exception.code, lib.ARGAND_RESULT_WRONG_PHASE)
            with self.assertRaises(NativeError):
                canvas.fragment(near)
            canvas.depth_clear(100)
            self.assertEqual(canvas.depth((1, 1)), 100)
            with self.assertRaises(NativeError) as outside:
                canvas.depth((4, 0))
            self.assertEqual(outside.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)

            self.assertTrue(canvas.fragment(near))
            pixel = canvas.pixel((1, 1))
            self.assertEqual((pixel.color, pixel.covered, pixel.owner), (RED, True, 7))
            self.assertEqual(canvas.depth((1, 1)), 2)
            self.assertFalse(canvas.fragment(CanvasFragment((1, 1), 5, CanvasInk(BLUE))))
            tie = CanvasFragment((1, 1), 2, CanvasInk(BLUE))
            self.assertFalse(canvas.fragment(tie))
            self.assertTrue(canvas.fragment(tie, DepthRule(DepthCompare.LESS_EQUAL)))
            self.assertEqual(canvas.pixel((1, 1)).color, BLUE)
            self.assertFalse(canvas.fragment(CanvasFragment((9, 9), 1, CanvasInk(RED))))

            canvas.clear(NIGHT)
            canvas.depth_clear(0)
            glass = DepthRule(DepthCompare.GREATER_EQUAL, MixRounding.RATIO_FLOOR, 1000, 900)
            self.assertTrue(canvas.fragment(CanvasFragment((2, 2), 10, CanvasInk(RED), 1000), glass))
            self.assertTrue(canvas.fragment(CanvasFragment((2, 2), 20, CanvasInk(BLUE), 333), glass))
            self.assertEqual(canvas.pixel((2, 2)).color, (133, 0, 66, 255))
            self.assertEqual(canvas.depth((2, 2)), 10)
            self.assertTrue(canvas.fragment(CanvasFragment((2, 2), 15, CanvasInk(RED), 1000), glass))
            self.assertEqual(canvas.depth((2, 2)), 15)
            self.assertFalse(canvas.fragment(CanvasFragment((2, 2), 30, CanvasInk(BLUE), 0), glass))
            nearest = DepthRule(DepthCompare.GREATER_EQUAL, MixRounding.RATIO_NEAREST, 1000, 900)
            canvas.clear(NIGHT)
            canvas.depth_clear(0)
            canvas.fragment(CanvasFragment((2, 2), 10, CanvasInk(RED), 1000), nearest)
            canvas.fragment(CanvasFragment((2, 2), 20, CanvasInk(BLUE), 333), nearest)
            self.assertEqual(canvas.pixel((2, 2)).color, (133, 0, 67, 255))

            canvas.clear((0, 0, 0, 255))
            canvas.depth_clear(9)
            veil = CanvasFragment((0, 0), 1, CanvasInk((255, 255, 255, 255), composite=Composite(space=lib.ARGAND_COLOR_SRGB)), 1)
            self.assertTrue(canvas.fragment(veil, DepthRule(opacity_scale=2)))
            mixed = canvas.pixel((0, 0)).color
            self.assertTrue(127 <= mixed[0] <= 129 and mixed[3] == 255)

            calls = []

            def halfway(fragment):
                calls.append(fragment)
                return ((fragment.backdrop[0] + fragment.source[0]) // 2, 7, 7, 255)

            any_fragment = CanvasFragment((3, 3), -4, CanvasInk((100, 0, 0, 255)))
            self.assertTrue(canvas.fragment(any_fragment, DepthRule(DepthCompare.ALWAYS, blend=halfway)))
            self.assertEqual(len(calls), 1)
            self.assertEqual(canvas.pixel((3, 3)).color, (50, 7, 7, 255))

            with self.assertRaises(NativeError) as bad:
                canvas.fragment(any_fragment, DepthRule(9))
            self.assertEqual(bad.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            with self.assertRaises(NativeError):
                canvas.fragment(CanvasFragment((0, 0), 1, CanvasInk(RED), 3), DepthRule(opacity_scale=2))

            def explode(fragment):
                raise RuntimeError("blend failed")

            with self.assertRaises(CallError) as failed:
                canvas.fragment(any_fragment, DepthRule(DepthCompare.ALWAYS, blend=explode))
            self.assertEqual(str(failed.exception.callbacks[0].cause), "blend failed")
        with self.assertRaises(ReferenceError):
            canvas.size

    def test_coverage_average_and_render(self):
        with Canvas(4, 4) as canvas:
            canvas.clear(NIGHT)
            canvas.depth_clear(0)
            rule = DepthRule(DepthCompare.ALWAYS)
            for x, color in enumerate((RED, NIGHT, (10, 0, 0, 255), (13, 0, 0, 255))):
                canvas.fragment(CanvasFragment((x, 0), 1, CanvasInk(color)), rule)
            floor = SampleOptions(GlyphStyle.BRAILLE, SampleAverage.SRGB_FLOOR)
            geometric = CanvasRender(floor, CanvasCoverage.GEOMETRIC)
            contrast = CanvasRender(floor, CanvasCoverage.CONTRAST)
            self.assertEqual(canvas.cell((0, 0), geometric).glyph, "⠉")
            cell = canvas.cell((0, 0), contrast)
            self.assertEqual((cell.glyph, cell.foreground, cell.background), ("⠁", RED, NIGHT))
            self.assertEqual(canvas.cell((1, 0), contrast).foreground[0], 11)
            rounded = CanvasRender(SampleOptions(GlyphStyle.BRAILLE, SampleAverage.SRGB), CanvasCoverage.CONTRAST)
            self.assertEqual(canvas.cell((1, 0), rounded).foreground[0], 12)
            with self.assertRaises(NativeError) as range_error:
                canvas.cell((2, 0), contrast)
            self.assertEqual(range_error.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
            with self.assertRaises(NativeError) as invalid:
                canvas.cell((0, 0), CanvasRender(floor, 5))
            self.assertEqual(invalid.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            with canvas.render(contrast) as frame:
                self.assertEqual(frame.cell((0, 0)).glyph, "⠁")
                self.assertEqual(frame.size, (2, 1))

    def test_empty_canvas_and_line_rules(self):
        with Canvas(0, 4) as canvas:
            fragment = CanvasFragment((0, 0), 1, CanvasInk(RED))
            with self.assertRaises(NativeError):
                canvas.fragment(fragment)
            canvas.depth_clear(5)
            self.assertFalse(canvas.fragment(fragment))
            with self.assertRaises(NativeError):
                canvas.depth((0, 0))
        with Canvas(8, 8) as canvas:
            canvas.clear(NIGHT)
            for rule in LineRule:
                canvas.line((0, 0), (7, 3), CanvasInk(RED), rule)
            canvas.line((0, 7), (7, 7), CanvasInk(BLUE))
            self.assertTrue(canvas.pixel((7, 3)).covered and canvas.pixel((3, 7)).covered)
            canvas.triangle((0, 0), (3, 0), (0, 3), CanvasInk(RED))
            canvas.fill((4, 4, 2, 2), CanvasInk(BLUE))
            canvas.border((0, 0, 8, 8), CanvasInk(RED))
            canvas.point((5, 5), CanvasInk(RED))
            self.assertEqual(canvas.pixel((5, 5)).color, RED)
