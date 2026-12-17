"""Glyph skins and stock control looks, after tests/consumer/skin.c."""

import unittest
from dataclasses import replace

from argand import NativeError, Tree
from argand.controls import (CursorOptions, PanelOptions, ProgressOptions, RuleOptions, ScrollBarOptions,
                               WaitOptions)
from argand.raw import lib
from argand.skin import (BorderGlyphs, BorderStyle, ControlMarks, ControlStyle, GlyphPattern, GlyphRamp, RampKind,
                           glyph_native, glyph_scalar)
from support import column_box, glyphs, publish

INK = ((113, 194, 188, 255), (17, 23, 30, 255))
DIM = ((41, 66, 70, 255), (17, 23, 30, 255))


class GlyphValueTests(unittest.TestCase):
    def test_validation_and_presets(self):
        self.assertEqual(glyph_native("█").length, 3)
        self.assertEqual(glyph_scalar(0x2588), "█")
        self.assertEqual(glyph_native("").length, 0)
        for bad in ("ab", "漢", "\udcff"):
            with self.subTest(bad=bad), self.assertRaises((ValueError, UnicodeEncodeError)):
                glyph_native(bad)
        with self.assertRaises(ValueError):
            glyph_scalar(0x110000)
        self.assertEqual(len(GlyphRamp.stock(RampKind.EIGHTHS_RIGHT).steps), 9)
        self.assertEqual(len(GlyphRamp.stock(RampKind.BRAILLE_RIGHT).steps), 3)
        self.assertEqual(GlyphRamp.stock(RampKind.ASCII).steps, ("-", "#"))
        pattern = GlyphPattern.of("─·_‾-━", 150000)
        self.assertEqual((len(pattern.glyphs), pattern.step_us, pattern.glyphs[5]), (6, 150000, "━"))
        # Any number of glyphs, more than the eight a pattern once held.
        self.assertEqual(GlyphPattern.of("123456789").glyphs, tuple("123456789"))
        with self.assertRaises(ValueError):
            GlyphPattern.of("a漢")
        with self.assertRaises(ValueError):
            GlyphPattern.of("")
        self.assertEqual(BorderGlyphs.stock(BorderStyle.ROUNDED).top_left, "╭")
        self.assertEqual(ControlMarks.stock().checkbox_on, "[x] ")


class ProgressTests(unittest.TestCase):
    def test_stock_ramps_and_flags(self):
        with Tree() as tree:
            options = ProgressOptions(value=21, maximum=64, filled=INK, remaining=DIM)
            node = tree.mount_progress(options)
            frame = publish(tree, 8, 1)
            self.assertEqual(glyphs(tree, 0, 8), ["█", "█", "▋", " ", " ", " ", " ", " "])
            cell = frame.cell((2, 0))
            self.assertEqual(cell.foreground[0], INK[0][0])
            self.assertEqual(cell.background[0], DIM[1][0])

            options = replace(options, value=20, ramp=GlyphRamp.stock(RampKind.BRAILLE_RIGHT))
            tree.set_progress(node, options)
            publish(tree, 8, 1)
            self.assertEqual(glyphs(tree, 0, 8), ["⣿", "⣿", "⡇", " ", " ", " ", " ", " "])

            options = replace(options, ramp=GlyphRamp(), ascii=True)
            tree.set_progress(node, options)
            publish(tree, 8, 1)
            self.assertEqual(glyphs(tree, 0, 8), ["#", "#", "-", "-", "-", "-", "-", "-"])

            options = replace(options, ascii=False, reversed=True, value=32)
            tree.set_progress(node, options)
            publish(tree, 8, 1)
            self.assertEqual(glyphs(tree, 0, 8), [" ", " ", " ", " ", "█", "█", "█", "█"])

            options = replace(options, vertical=True, value=20)
            tree.set_progress(node, options)
            publish(tree, 1, 4)
            self.assertEqual([glyphs(tree, y, 1)[0] for y in (3, 2, 1)], ["█", "▂", " "])

            options = replace(options, vertical=False, reversed=False, value=32,
                              ramp=GlyphRamp(("·", "◆")))
            tree.set_progress(node, options)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4), ["◆", "◆", "·", "·"])
            self.assertEqual(tree.progress(node).ramp.steps, ("·", "◆"))

            # Seventeen steps, more than the nine a ramp once held, resolve a
            # sixteenth of a cell: 41 of 64 over two cells is 20 sixteenths.
            fine = replace(options, value=41, ramp=GlyphRamp(tuple("abcdefghijklmnopq")))
            tree.set_progress(node, fine)
            publish(tree, 2, 1)
            self.assertEqual(glyphs(tree, 0, 2), ["q", "e"])
            self.assertEqual(tree.progress(node).ramp, fine.ramp)
            tree.set_progress(node, options)
            publish(tree, 4, 1)

            with self.assertRaises(NativeError) as refused:
                tree.set_progress(node, replace(options, ramp=GlyphRamp(("·",))))
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            with self.assertRaises(ValueError):
                tree.set_progress(node, replace(options, ramp=GlyphRamp(("·", "ab"))))
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4), ["◆", "◆", "·", "·"])


class ScrollCursorWaitTests(unittest.TestCase):
    def test_strokes_focus_and_caller_glyphs(self):
        with Tree() as tree:
            box = column_box(tree)
            options = ScrollBarOptions(content=40, viewport=10, offset=30, thumb=INK, track=DIM)
            bar = tree.mount_scrollbar(options, parent=box, focusable=True, hit_testable=True)
            tree.mount_cursor(CursorOptions(style=INK, visible=True, glyph="▁"), parent=box)
            tree.mount_wait(WaitOptions(style=INK, phase_us=10, frames=GlyphPattern.of("◐◓◑◒◇")), parent=box)
            publish(tree, 8, 3, now=0)
            self.assertEqual(glyphs(tree, 0, 8), ["─"] * 6 + ["█", "█"])
            self.assertEqual(glyphs(tree, 1, 1), ["▁"])
            self.assertEqual(glyphs(tree, 2, 1), ["◐"])
            publish(tree, 8, 3, now=40)
            self.assertEqual(glyphs(tree, 2, 1), ["◇"])
            tree.set_focus(bar)
            publish(tree, 8, 3)
            self.assertEqual(glyphs(tree, 0, 8), ["━"] * 6 + ["█", "█"])

            options = replace(options, thumb_glyph="▓", track_glyph="░", focused_thumb_glyph="◆")
            tree.set_scrollbar(bar, options)
            publish(tree, 8, 3)
            self.assertEqual(glyphs(tree, 0, 8), ["░"] * 6 + ["◆", "◆"])
            tree.set_focus()
            publish(tree, 8, 3)
            self.assertEqual(glyphs(tree, 0, 8)[7], "▓")
            self.assertEqual(tree.scrollbar(bar).thumb_glyph, "▓")

            ascii_bar = ScrollBarOptions(content=40, viewport=10, thumb=INK, track=DIM, ascii=True)
            tree.set_scrollbar(bar, ascii_bar)
            tree.set_focus(bar)
            publish(tree, 8, 3)
            self.assertEqual(glyphs(tree, 0, 8), ["@", "@"] + ["."] * 6)

            with self.assertRaises(ValueError):
                tree.set_cursor(tree.mount_cursor(CursorOptions(style=INK), parent=box),
                                CursorOptions(style=INK, glyph="ab"))


class RuleAndPanelTests(unittest.TestCase):
    def test_patterns_reduced_motion_and_borders(self):
        with Tree() as tree:
            box = column_box(tree)
            rule = tree.mount_rule(RuleOptions(color=INK, pattern=GlyphPattern.of("─·_‾-━", 150)), parent=box)
            panel = tree.mount_panel(PanelOptions(framed=True, border=INK,
                                                  glyphs=BorderGlyphs.stock(BorderStyle.ROUNDED)), parent=box)
            tree.mount_rule(RuleOptions(color=INK), parent=panel)
            tree.tick(0)
            self.assertEqual(tree.next_update, 150)
            publish(tree, 8, 4)
            self.assertEqual(glyphs(tree, 0, 8), ["─", "·", "_", "‾", "-", "━", "─", "·"])
            self.assertEqual(glyphs(tree, 1, 8), ["╭"] + ["─"] * 6 + ["╮"])
            self.assertEqual(glyphs(tree, 3, 8), ["╰"] + ["─"] * 6 + ["╯"])
            tree.tick(310)
            publish(tree, 8, 4)
            self.assertEqual(glyphs(tree, 0, 8), ["_", "‾", "-", "━", "─", "·", "_", "‾"])
            self.assertEqual(tree.next_update, 450)
            tree.tick(450, lib.ARGAND_MOTION_REDUCED)
            publish(tree, 8, 4)
            self.assertEqual(glyphs(tree, 0, 8), ["─", "·", "_", "‾", "-", "━", "─", "·"])
            self.assertIsNone(tree.next_update)

            tree.set_rule(rule, RuleOptions(color=INK))
            tree.set_panel(panel, PanelOptions(framed=True, border=INK,
                                               glyphs=BorderGlyphs(top_left="◆", horizontal="═")))
            tree.tick(460)
            self.assertIsNone(tree.next_update)
            publish(tree, 8, 4)
            self.assertEqual(glyphs(tree, 0, 4)[3], "─")
            self.assertEqual(glyphs(tree, 1, 8), ["◆"] + ["═"] * 6 + ["┐"])
            with self.assertRaises(ValueError):
                tree.set_rule(rule, RuleOptions(pattern=GlyphPattern(("─", "漢"))))
            # Ten glyphs, more than the eight a pattern once held, repeat along the rule.
            tree.set_rule(rule, RuleOptions(color=INK, pattern=GlyphPattern.of("0123456789")))
            publish(tree, 12, 4)
            self.assertEqual(glyphs(tree, 0, 12), list("012345678901"))


class ControlMarkTests(unittest.TestCase):
    def test_marks_reserved_width_and_refusal(self):
        marks = ControlMarks(button_open="▐", button_close="▌", item_off="○ ", item_on="● ",
                             checkbox_off="□ ", checkbox_on="■■ ", radio_off="◇ ", radio_on="◆ ",
                             choice_disabled="× ", select_closed="▾ ", select_open="▴ ")
        style = ControlStyle(marks=marks)
        entries = ["One", ("Two", True), "Six"]
        with Tree() as tree:
            box = column_box(tree)
            tree.mount_button("Go", style=style, parent=box)
            item = tree.mount_item("It", selected=True, style=style, parent=box)
            check = tree.mount_checkbox("Ck", checked=False, style=style, parent=box)
            tree.mount_choice(lib.ARGAND_CHOICE_RADIO, entries, selected=0, style=style, parent=box)
            tree.mount_choice(lib.ARGAND_CHOICE_SELECT, entries, selected=2, style=style, parent=box)
            publish(tree, 8, 7)
            self.assertEqual(glyphs(tree, 0, 8), ["▐", "G", "o", "", "", "", "", "▌"])
            self.assertEqual(glyphs(tree, 1, 4), ["●", " ", "I", "t"])
            self.assertEqual(glyphs(tree, 2, 5), ["□", " ", "", "C", "k"])
            self.assertEqual(glyphs(tree, 3, 5), ["◆", " ", "O", "n", "e"])
            self.assertEqual(glyphs(tree, 6, 5), ["▾", " ", "S", "i", "x"])
            tree.set_item(item, False)
            tree.set_checkbox(check, True)
            publish(tree, 8, 7)
            self.assertEqual(glyphs(tree, 1, 4), ["○", " ", "I", "t"])
            self.assertEqual(glyphs(tree, 2, 5), ["■", "■", " ", "C", "k"])
            self.assertTrue(tree.checkbox_checked(check))
            self.assertFalse(tree.item_selected(item))

            bare = ControlStyle(marks=ControlMarks())
            tree.configure_button(tree.mount_button("Go", parent=box), "Go", bare)
            with self.assertRaises(ValueError):
                ControlStyle(marks=ControlMarks(item_on="漢"))._native()
            tree.mount_item("It", style=ControlStyle(), parent=box)
