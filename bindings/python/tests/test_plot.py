"""Charts and digits, after the charts section of tests/consumer/skin.c."""

import unittest
from dataclasses import replace

from argand import CallError, NativeError, Tree
from argand.canvas import GlyphStyle
from argand.plot import (DigitsCellFace, DigitsFace, DigitsFit, DigitsInk, DigitsOptions, DigitsPlace, PlotDatum, PlotInk, PlotKind,
                           PlotMarker, PlotOptions, PlotReveal, PlotRevealStyle)
from argand.raw import lib
from support import glyphs, publish

RED = (255, 0, 0, 255)
BLUE = (0, 0, 255, 255)
CLEAR_INK = (17, 23, 30, 255)
UNIT = ((0, 1), (0, 1))


class BarTests(unittest.TestCase):
    def test_slots_grow_and_wipe(self):
        data = (PlotDatum(0, 1, RED), PlotDatum(1, .5, BLUE))
        options = PlotOptions(kind=PlotKind.BARS, data=data, domain=UNIT, sampling=GlyphStyle.BRAILLE,
                              sample_colors=True, foreground=RED, background=CLEAR_INK)
        with Tree() as tree:
            node = tree.mount_plot(options)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4), ["⣿", "⣿", "⣤", "⣤"])
            options = replace(options, bar_fill=1, bar_snap=True, bar_gap=2)
            tree.set_plot(node, options)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4), ["⣿", "", "⣤", ""])
            options = replace(options, bar_fill=.5, bar_gap=0)
            tree.set_plot(node, options)
            publish(tree, 8, 1)
            self.assertEqual(glyphs(tree, 0, 8), ["", "⣿", "⣿", "", "", "⣤", "⣤", ""])
            options = replace(options, reveal=PlotReveal(0, 100, style=PlotRevealStyle.GROW))
            tree.set_plot(node, options)
            publish(tree, 8, 1, now=50)
            self.assertEqual(glyphs(tree, 0, 8), ["", "⣤", "⣤", "", "", "⣀", "⣀", ""])
            options = replace(options, reveal=PlotReveal(0, 100, style=PlotRevealStyle.WIPE))
            tree.set_plot(node, options)
            publish(tree, 8, 1, now=50)
            self.assertEqual(glyphs(tree, 0, 8), ["", "⣿", "⣿", "", "", "", "", ""])
            with self.assertRaises(NativeError) as refused:
                tree.set_plot(node, replace(options, bar_fill=1.5))
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            with self.assertRaises(NativeError):
                tree.set_plot(node, replace(options, bar_fill=0, reveal=PlotReveal(style=9)))

    def test_ink_callback_and_failure(self):
        seen = []

        def ink(at, color):
            seen.append((at.index, at.point))
            return BLUE if at.index else None

        options = PlotOptions(kind=PlotKind.BARS, data=((0, 1, RED), (1, .5, RED)), domain=UNIT,
                              sampling=GlyphStyle.BRAILLE, sample_colors=True, foreground=RED,
                              background=CLEAR_INK, ink=PlotInk(color=ink))
        with Tree() as tree:
            node = tree.mount_plot(options)
            frame = publish(tree, 4, 1)
            self.assertEqual([index for index, _ in seen], [0, 1])
            self.assertEqual((frame.cell((0, 0)).foreground[:3], frame.cell((3, 0)).foreground[:3]),
                             (RED[:3], BLUE[:3]))

            def explode(at, color):
                raise ValueError("ink failed")

            tree.set_plot(node, replace(options, ink=PlotInk(color=explode)))
            with self.assertRaises(CallError) as failed:
                tree.publish(4, 1)
            self.assertEqual(failed.exception.callbacks[0].phase, "plot ink")


class PieAndScatterTests(unittest.TestCase):
    def test_pie_start_sweep_and_rim(self):
        pie = PlotOptions(kind=PlotKind.PIE, data=((0, 1, RED), (1, 1, BLUE)), sampling=GlyphStyle.BRAILLE,
                          sample_colors=True, background=CLEAR_INK)
        with Tree() as tree:
            node = tree.mount_plot(pie)
            frame = publish(tree, 8, 4)
            self.assertEqual((frame.cell((5, 1)).foreground[:3], frame.cell((2, 1)).foreground[:3]),
                             (RED[:3], BLUE[:3]))
            tree.set_plot(node, replace(pie, start_degrees=180))
            frame = publish(tree, 8, 4)
            self.assertEqual((frame.cell((5, 1)).foreground[:3], frame.cell((2, 1)).foreground[:3]),
                             (BLUE[:3], RED[:3]))
            tree.set_plot(node, replace(pie, counterclockwise=True))
            self.assertEqual(publish(tree, 8, 4).cell((2, 1)).foreground[:3], RED[:3])
            half = replace(pie, sweep_degrees=180)
            tree.set_plot(node, half)
            frame = publish(tree, 8, 4)
            self.assertEqual((frame.cell((5, 0)).foreground[:3], frame.cell((5, 3)).foreground[:3]),
                             (RED[:3], BLUE[:3]))
            self.assertEqual(glyphs(tree, 1, 1, x=2), [""])
            tree.set_plot(node, replace(pie, rim_inset=2))
            publish(tree, 8, 4)
            self.assertEqual(glyphs(tree, 1, 1, x=7), [""])
            with self.assertRaises(NativeError):
                tree.set_plot(node, replace(pie, sweep_degrees=400))

    def test_turn_callback_and_scatter_marks(self):
        offsets = []

        def turn(offset):
            offsets.append(offset)
            return 0.25

        pie = PlotOptions(kind=PlotKind.PIE, data=((0, 1, RED), (1, 1, BLUE)), sampling=GlyphStyle.BRAILLE,
                          sample_colors=True, turn=turn)
        scatter = PlotOptions(kind=PlotKind.SCATTER, data=((.9, 1, RED),), domain=UNIT,
                              sampling=GlyphStyle.BRAILLE, foreground=RED, background=CLEAR_INK)
        with Tree() as tree:
            tree.mount_plot(pie)
            publish(tree, 8, 4)
            self.assertTrue(offsets)
        with Tree() as tree:
            node = tree.mount_plot(scatter)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4)[3], "⠈")
            scatter = replace(scatter, sample_centers=True)
            tree.set_plot(node, scatter)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4)[3], "⠁")
            scatter = replace(scatter, data=((3 / 7, 2 / 3, RED),), marker=PlotMarker.PLUS)
            tree.set_plot(node, scatter)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4)[1:3], ["⠺", "⠂"])
            with self.assertRaises(NativeError):
                tree.set_plot(node, replace(scatter, marker=7))


class DigitsTests(unittest.TestCase):
    def test_a_number_keeps_its_shape_in_a_tall_field(self):
        number = DigitsOptions(value=62, foreground=RED, background=CLEAR_INK, face=DigitsFace.SEGMENTS, stroke=4,
                               sampling=GlyphStyle.BRAILLE)
        with Tree() as tree:
            node = tree.mount_digits(number)

            def rows():
                publish(tree, 18, 24)
                return [y for y in range(24) if any(glyphs(tree, y, 18))]

            kept = rows()
            self.assertLessEqual(len(kept), 10)
            self.assertLessEqual(abs(kept[0] - (23 - kept[-1])), 1)
            tree.set_digits(node, replace(number, fit=DigitsFit.FILL))
            self.assertEqual(rows(), list(range(24)))
            tree.set_digits(node, replace(number, down=DigitsPlace.END, across=DigitsPlace.START))
            self.assertEqual(rows()[-1], 23)
            for wrong in ({"fit": 3}, {"across": 4}, {"down": 4}):
                with self.assertRaises(NativeError):
                    tree.set_digits(node, replace(number, **wrong))

    def test_segments_ink_strokes_and_cell_face(self):
        calls = []

        def hue_by_slot(segment, ink):
            calls.append(segment)
            color = BLUE if segment.slot else RED
            return (color[0], 200 if segment.now >= 100 else 0, color[2], 255)

        number = DigitsOptions(value=7, foreground=RED, background=CLEAR_INK, face=DigitsFace.SEGMENTS,
                               minimum_digits=2, sampling=GlyphStyle.BRAILLE,
                               ink=DigitsInk(color=hue_by_slot, repaint_us=100))
        with Tree() as tree:
            node = tree.mount_digits(number)
            tree.tick(0)
            self.assertEqual(tree.next_update, 100)
            frame = publish(tree, 8, 3)
            self.assertEqual(len(calls), 9)
            self.assertEqual(glyphs(tree, 0, 8), ["⣤", "⠛", "⣤", "", "", "⠛", "⣤", ""])
            self.assertEqual(glyphs(tree, 1, 8), ["⠛", "", "⠛", "", "", "", "⠛", ""])
            self.assertEqual(glyphs(tree, 2, 8), ["⠛", "⣤", "⠛", "", "", "", "⠛", ""])
            self.assertEqual((frame.cell((0, 0)).foreground[:3], frame.cell((6, 2)).foreground[:3]),
                             (RED[:3], BLUE[:3]))
            tree.tick(100)
            self.assertEqual(publish(tree, 8, 3).cell((0, 0)).foreground[:3], (255, 200, 0))
            tree.set_digits(node, replace(number, stroke=4))
            tree.tick(200, lib.ARGAND_MOTION_REDUCED)
            self.assertIsNone(tree.next_update)
            publish(tree, 16, 6)
            self.assertEqual(glyphs(tree, 0, 1, x=2), ["⣿"])
            self.assertEqual(glyphs(tree, 1, 1), ["⣿"])
            self.assertEqual(glyphs(tree, 2, 1, x=2), [""])

            strokes = DigitsOptions(value=7, foreground=RED, background=CLEAR_INK, minimum_digits=2, glyph="▓")
            tree.set_digits(node, strokes)
            publish(tree, 8, 5)
            self.assertEqual(glyphs(tree, 0, 8), ["▓", "▓", "▓", "", "▓", "▓", "▓", ""])
            self.assertEqual(glyphs(tree, 1, 8), ["▓", "", "▓", "", "", "", "▓", ""])
            with self.assertRaises(NativeError):
                tree.set_digits(node, replace(strokes, face=5))
            with self.assertRaises(NativeError):
                tree.set_digits(node, replace(strokes, minimum_digits=20))

            asked = []

            def cell(character, x, y):
                asked.append((character, x, y))
                return ("#", 0) if (x + y) % 2 == 0 else ("", 0)

            checker = DigitsOptions(text="A", foreground=RED, face=DigitsFace.CELLS,
                                    cells=DigitsCellFace(columns=2, rows=2, gap=1, cell=cell))
            tree.set_digits(node, checker)
            publish(tree, 8, 4)
            self.assertIn(("A", 1, 1), asked)
            self.assertEqual(glyphs(tree, 0, 2), ["#", ""])
            self.assertEqual(glyphs(tree, 1, 2), ["", "#"])

            def broken(character, x, y):
                raise ValueError("cell failed")

            tree.set_digits(node, replace(checker, cells=DigitsCellFace(columns=2, rows=2, cell=broken)))
            with self.assertRaises(CallError):
                tree.publish(8, 4)
