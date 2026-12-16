"""Palettes, TheDraw fonts, cell art, outline fonts and materials, after tests/consumer/tdf.c, cell_art.c,
palette.c and outline_font.c."""

import json
import unittest
from pathlib import Path

from argand import CallError, NativeError, Tree
from argand.assets import (CellArt, OutlineFont, PaletteSet, TdfFontSet, TdfKind, cp437_scalar, parse_hex_color,
                             xterm_color)
from argand.canvas import Canvas, CanvasInk, SampleOptions, SamplingMode
from argand.controls import RuleOptions
from argand.material import Material, Paint, sample_paint
from argand.raw import lib
from support import publish


def rgb(color):
    return color[0] << 16 | color[1] << 8 | color[2]


def tdf_font(name, kind, spacing, glyphs):
    """One font of a TheDraw file: glyphs are (character, stream) pairs, each stream a width, a height and the
    cell bytes ending in zero."""
    block, offsets = b"", [0xFFFF] * 94
    for character, stream in glyphs:
        offsets[ord(character) - 33] = len(block)
        block += bytes(stream)
    header = b"\x55\xaa\x00\xff" + bytes([len(name)]) + name.encode().ljust(12, b"\0") + b"\0\0\0\0"
    header += bytes([kind, spacing]) + len(block).to_bytes(2, "little")
    return header + b"".join(offset.to_bytes(2, "little") for offset in offsets) + block


def tdf_file():
    data = b"\x13TheDraw FONTS file\x1a"
    data += tdf_font("Colour", 2, 1, [("A", [2, 2, 0xDB, 0x14, 0xDF, 0x0E, 13, 0x20, 0x8E, 0]),
                                      ("B", [1, 1, 0xB0, 0x02, 0x26, 0])])
    data += tdf_font("Block", 1, 0, [("A", [2, 2, 0xB2, 0xB2, 13, 0xFF, 0xB1, 0])])
    data += tdf_font("Outline", 0, 1, [("A", [3, 2, ord("E"), ord("A"), ord("F"), 13, ord("K"), ord("@"),
                                              ord("L"), 0])])
    return data


class PaletteTests(unittest.TestCase):
    def test_named_palettes_hex_and_xterm(self):
        document = json.dumps([
            {"id": "dusk", "name": "Dusk", "group": "warm", "note": "n", "colors": ["#112233", 0xFFEEDD],
             "background": "#000000", "ink": "#ffffff"},
            {"id": "bare", "colors": ["#000"]}])
        with PaletteSet(document) as palettes:
            self.assertEqual(len(palettes), 2)
            dusk = palettes.find("dusk")
            self.assertEqual((dusk.name, dusk.group, dusk.note), ("Dusk", "warm", "n"))
            self.assertEqual([rgb(c) for c in dusk.colors], [0x112233, 0xFFEEDD])
            self.assertEqual((dusk.background, dusk.ink), ((0, 0, 0, 255), (255, 255, 255, 255)))
            self.assertEqual(palettes.entry(1).background[3], 0)
            with self.assertRaises(NativeError):
                palettes.find("missing")
            with self.assertRaises(NativeError):
                palettes.entry(2)
        with self.assertRaises(ReferenceError):
            len(palettes)
        for bad in ('[{"id":"a","colors":[],"id":"b"}]', '[{"id":"a","colors":["#12345"]}]', "{}",
                    '[{"id":"a","colors":["#000"]},{"id":"a","colors":["#000"]}]', '[{"id":"a","colors":[]}]'):
            with self.subTest(bad=bad), self.assertRaises(NativeError):
                PaletteSet(bad)
        self.assertEqual(rgb(xterm_color(196)), 0xFF0000)
        self.assertEqual(rgb(xterm_color(232)), 0x080808)
        self.assertEqual(rgb(xterm_color(11)), 0xFFFF55)
        with self.assertRaises(NativeError):
            xterm_color(256)
        self.assertEqual(parse_hex_color("#AbC"), (170, 187, 204, 255))
        for bad in ("#12345", "#12345g"):
            with self.assertRaises(NativeError):
                parse_hex_color(bad)


class CellArtTests(unittest.TestCase):
    def test_ansi_words_and_limits(self):
        with CellArt.decode_ansi("\x1b[31mA\x1b[1mB\x1b[0;44mC\n\x1b[38;5;196;48;2;1;2;3mD") as art:
            self.assertEqual(art.size, (3, 2))
            self.assertEqual((art.cell((0, 0))[0], rgb(art.cell((0, 0))[1])), (ord("A"), 0xAA0000))
            self.assertEqual(rgb(art.cell((1, 0))[1]), 0xFF5555)                       # bold brightens 31
            self.assertEqual((rgb(art.cell((2, 0))[1]), rgb(art.cell((2, 0))[2])), (0xDDDDDD, 0x0000AA))
            self.assertEqual((rgb(art.cell((0, 1))[1]), rgb(art.cell((0, 1))[2])), (0xFF0000, 0x010203))
            self.assertEqual(art.cell((1, 1))[0], 0)                                    # padding
            self.assertEqual(art.text(), ["ABC", "D  "])
            with self.assertRaises(IndexError):
                art.cell((3, 0))
        self.assertEqual(CellArt.decode_ansi("").size, (1, 1))
        self.assertEqual(CellArt.decode_ansi("x\n\n\n").size[1], 1)
        for bad in ("\x1b[38;5;256mz", "\x1b[48;2;1;256;3mz", b"\xff", b"\xc0\x80", b"\xed\xa0\x80"):
            with self.assertRaises(NativeError) as refused:
                CellArt.decode_ansi(bad)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
        with self.assertRaises(NativeError) as range_error:
            CellArt.decode_ansi("abcd", max_columns=3, max_rows=2)
        self.assertEqual(range_error.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
        with self.assertRaises(NativeError):
            CellArt.decode_ansi("abc\nabc", max_cells=5)

        words = CellArt.from_words([ord("N"), 0x112233, 0x445566, 0, 0, 0], 2, 1)
        self.assertEqual((words.cell((0, 0))[0], rgb(words.cell((0, 0))[2]), words.cell((1, 0))[0]),
                         (ord("N"), 0x445566, 0))
        for bad in ([0xD800, 0, 0], [ord("A"), 0x1000000, 0], [7, 0, 0]):
            with self.assertRaises(NativeError):
                CellArt.from_words(bad, 1, 1)
        with self.assertRaises(NativeError):
            CellArt.from_words([1, 2, 3, 4, 5], 2, 1)
        with CellArt(2, 1) as art:
            art.set((1, 0), ord("z"), (1, 2, 3, 255), (4, 5, 6, 255))
            self.assertEqual(art.cell((1, 0)), (ord("z"), (1, 2, 3, 255), (4, 5, 6, 255)))

    def test_mounted_art_measures_to_itself_and_mixes_at_low_opacity(self):
        with CellArt.decode_ansi("\x1b[31mAB") as art, Tree() as tree:
            node = tree.mount_cell_art(art)
            publish(tree, 6, 2)
            self.assertTrue(tree.geometry(node).placed)
            frame = tree.frame
            self.assertEqual((frame.cell((0, 0)).glyph, frame.cell((1, 0)).glyph), ("A", "B"))
            self.assertEqual(frame.cell((0, 0)).foreground[:3], (0xAA, 0, 0))
            with CellArt.decode_ansi("\x1b[32mQ") as other:
                tree.update_cell_art(node, other, opacity=0.5)
                publish(tree, 6, 2)
                self.assertEqual(tree.frame.cell((0, 0)).glyph, "Q")


class TdfTests(unittest.TestCase):
    def test_color_block_and_outline_lettering(self):
        with TdfFontSet(tdf_file()) as fonts:
            self.assertEqual(len(fonts), 3)
            info = fonts.info(0)
            self.assertEqual((info.name, info.kind, info.spacing, info.height, info.glyphs),
                             ("Colour", TdfKind.COLOR, 1, 2, 2))
            with self.assertRaises(NativeError) as range_error:
                fonts.info(3)
            self.assertEqual(range_error.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)

            art = fonts.render("AB A")
            self.assertEqual(art.size, (8, 2))
            self.assertEqual(art.cell((0, 0)), (0x2588, (0xAA, 0, 0, 255), (0, 0, 0xAA, 255)))
            self.assertEqual((art.cell((1, 0))[0], rgb(art.cell((1, 0))[1])), (0x2580, 0xFFFF55))
            self.assertEqual((art.cell((3, 0))[0], rgb(art.cell((3, 0))[1])), (0x2591, 0x00AA00))
            self.assertEqual(art.cell((5, 0))[0], 0x2588)
            art = fonts.render("A A\nB", ice_colors=True, transparent_blanks=True, space_columns=3,
                               extra_spacing=-1)
            self.assertEqual(art.size, (7, 3))
            self.assertEqual((rgb(art.cell((0, 1))[2]), art.cell((0, 1))[0]), (0x555555, 0))
            self.assertEqual((art.cell((2, 0))[0], art.cell((5, 0))[0], art.cell((0, 2))[0]), (0, 0x2588, 0x2591))

            art = fonts.render("A", font=1, foreground=(1, 2, 3, 255), background=(4, 5, 6, 255))
            self.assertEqual(art.cell((0, 0)), (0x2593, (1, 2, 3, 255), (4, 5, 6, 255)))
            self.assertEqual((art.cell((0, 1))[0], art.cell((1, 1))[0]), (32, 0x2592))      # a hard blank
            with self.assertRaises(NativeError) as needs_outline:
                fonts.render("A", font=2)
            self.assertEqual(needs_outline.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            line = [ord("a") + i for i in range(18)]
            line[4], line[0], line[5], line[10], line[11] = 0x250C, 0x2500, 0x2510, 0x2514, 0x2518
            art = fonts.render("A", font=2, outline=line)
            self.assertEqual([art.cell((x, 0))[0] for x in range(3)], [0x250C, 0x2500, 0x2510])
            self.assertEqual([art.cell((x, 1))[0] for x in range(3)], [0x2514, 32, 0x2518])
        self.assertEqual(cp437_scalar(0xDB), 0x2588)
        data = tdf_file()
        for cut in (0, 5, len(data) // 2, len(data) - 1):
            with self.subTest(cut=cut), self.assertRaises(NativeError):
                TdfFontSet(data[:cut])


FONT_CANDIDATES = ("/System/Library/Fonts/Supplemental/Andale Mono.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf",
                   "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")


class OutlineFontTests(unittest.TestCase):
    def test_garbage_is_refused_without_a_font_on_disk(self):
        for bad in (b"", b"\0" * 64, b"OTTO" + b"\0" * 12, b"ttcf" + b"\0" * 32):
            with self.subTest(bad=bad[:4]), self.assertRaises(NativeError):
                OutlineFont(bad)

    def test_system_font_metrics_measure_and_draw(self):
        path = next((Path(p) for p in FONT_CANDIDATES if Path(p).is_file()), None)
        if path is None:
            self.skipTest("no TrueType font found to read")
        with OutlineFont(path.read_bytes()) as font:
            metrics = font.metrics
            self.assertTrue(metrics.units_per_em > 0 and metrics.glyphs > 10 and metrics.ascender > 0)
            glyph = font.glyph(ord("A"))
            self.assertGreater(glyph, 0)
            self.assertGreater(font.advance(glyph), 0)
            self.assertEqual(font.glyph(0x10FFFF), 0)
            width = font.measure("AB", 8)
            self.assertGreater(width, 8)
            with Canvas(40, 24) as canvas:
                canvas.clear((0, 0, 0, 255))
                advance = font.draw(canvas, "AB", 16, x=1, y=18, aspect=1.0, ink=CanvasInk((255, 255, 255, 255)))
                self.assertAlmostEqual(advance, font.measure("AB", 16, aspect=1.0), places=6)
                lit = sum(canvas.pixel((x, y)).covered for y in range(24) for x in range(40))
                self.assertGreater(lit, 20)
                with canvas.render(__import__("argand.canvas", fromlist=["CanvasRender"]).CanvasRender(
                        SampleOptions(SamplingMode.BRAILLE))) as frame:
                    self.assertTrue(any(frame.cell((x, y)).glyph not in ("", " ") for y in range(6) for x in range(20)))
            with self.assertRaises(NativeError):
                font.draw(Canvas(4, 4), "A", -1)
            with self.assertRaises(NativeError):
                font.measure(b"\xff", 8)


class MaterialTests(unittest.TestCase):
    def test_solid_and_sampler_paints_recolor_a_stock_component(self):
        seen = []

        def stripes(sample, index):
            seen.append(sample)
            return (200, 10, 10, 255) if int(sample.x) % 2 == 0 else (10, 10, 200, 255)

        with Tree() as tree:
            rule = tree.mount_rule(RuleOptions(color=((255, 255, 255, 255), (0, 0, 0, 0))))
            tree.set_material(rule, Material(ink=Paint.solid((1, 2, 3, 255)), repaint_us=0))
            frame = publish(tree, 4, 1)
            self.assertEqual(frame.cell((2, 0)).foreground[:3], (1, 2, 3))
            tree.set_material(rule, Material(ink=Paint.sample(stripes), origin=(10, 0), centers=False))
            frame = publish(tree, 4, 1, now=0)
            self.assertEqual([frame.cell((x, 0)).foreground[:3] for x in range(4)],
                             [(200, 10, 10), (10, 10, 200)] * 2)
            self.assertEqual(seen[0].x, 10)
            tree.set_material(rule, Material(fill=Paint.solid((9, 8, 7, 255))))
            self.assertEqual(publish(tree, 4, 1).cell((0, 0)).background[:3], (9, 8, 7))

            def broken(sample, index):
                raise ValueError("sampler failed")

            tree.set_material(rule, Material(ink=Paint.sample(broken)))
            with self.assertRaises(CallError) as failed:
                tree.publish(4, 1)
            self.assertEqual(failed.exception.callbacks[0].phase, "paint sampler")
            tree.set_material(rule, None)
            self.assertEqual(publish(tree, 4, 1).cell((0, 0)).foreground[:3], (255, 255, 255))
        self.assertEqual(sample_paint(Paint.solid((10, 20, 30, 255)), 0, 0), (10, 20, 30, 255))
        self.assertEqual(sample_paint(Paint.sample(lambda sample, index: (sample.x, 0, 0, 255)), 7, 0)[0], 7)


class CellArtCallbackTests(unittest.TestCase):
    def test_mix_callbacks_of_a_mounted_art_outlive_the_call_and_report_failures(self):
        from argand.mix import GlyphInk, MixRules
        asked = []

        def classify(text):
            asked.append(text)
            return GlyphInk(1.0, True, False)

        with CellArt.decode_ansi("\x1b[32mQ") as art, Tree() as tree:
            stack = tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_STACK)
            tree.mount_label("x", parent=stack, foreground=(200, 200, 200, 255), background=(30, 30, 30, 255))
            node = tree.mount_cell_art(art, opacity=.5, mix=MixRules(classify=classify), parent=stack)   # over a glyph
            import gc
            gc.collect()
            publish(tree, 4, 1)
            self.assertTrue(asked)

            def broken(text):
                raise ValueError("classify failed")

            tree.update_cell_art(node, art, opacity=.5, mix=MixRules(classify=broken))
            with self.assertRaises(CallError) as failed:
                tree.publish(4, 1)
            self.assertEqual(str(failed.exception.callbacks[0].cause), "classify failed")
