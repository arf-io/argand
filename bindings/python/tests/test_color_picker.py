"""Colors in words, page palettes, color maps, glyph styles and the color picker, after tests/color_picker.c."""

import unittest

from argand import Input, NativeError, Tree
from argand.color import (ColorSpace, GamutPolicy, SpaceColor, color_channels, color_contrast, color_space_name, colors_apart,
                          parse_color, parse_color_space)
from argand.color_picker import ColorPickerOptions, PaletteSets, PickerChange, PickerForm, PickerPart, PickerWord, picker_word
from argand.controls import PanelOptions
from argand.palettes import (ColorMap, GlyphStyle, NamedPalette, PagePalette, page_palette, page_palettes, shipped_palette,
                               shipped_palettes)
from argand.plot import DigitsFace, DigitsOptions
from argand.raw import lib
from support import publish

BLUE = SpaceColor(ColorSpace.OKLCH, (0.72, 0.13, 250.0))


def row(tree, y):
    frame = tree.frame
    return "".join(frame.cell((x, y)).glyph or " " for x in range(frame.size[0]))


def picture(tree):
    return "\n".join(row(tree, y) for y in range(tree.frame.size[1]))


class ColorWordTests(unittest.TestCase):
    def test_words_both_ways(self):
        self.assertEqual(str(BLUE), "oklch 0.72 0.13 250")
        self.assertEqual(parse_color("oklch 0.72 0.13 250"), BLUE)
        self.assertEqual(parse_color("hsl(200, 0.5, 0.6 / 0.8)"), SpaceColor(ColorSpace.HSL, (200.0, 0.5, 0.6), 0.8))
        self.assertEqual(parse_color("#3366cc").rgba(), (0x33, 0x66, 0xCC, 255))
        with self.assertRaises(NativeError) as refused:
            parse_color("sea")
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

    def test_colors_apart(self):
        four = [(112, 179, 247, 255), (222, 160, 82, 255), (225, 143, 198, 255), (97, 197, 148, 255)]
        self.assertEqual(colors_apart(4), four)
        self.assertEqual(colors_apart(9)[:4], four)
        paper = (250, 248, 240)
        made = colors_apart(3, ground=paper, contrast=4.5, turn=90)
        self.assertEqual(made[0], (142, 86, 124, 255))
        self.assertTrue(all(color_contrast(color, paper) >= 4.5 for color in made))
        self.assertAlmostEqual(color_contrast(0, 0xFFFFFF), 21)
        self.assertEqual(colors_apart(0), [])
        with self.assertRaises(NativeError) as refused:
            colors_apart(2, ground=(118, 118, 118), contrast=7)
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
        with self.assertRaises(NativeError):
            colors_apart(2, lightness=2)

    def test_spaces_and_channels(self):
        for space in set(ColorSpace) - {ColorSpace.DEFAULT}:
            self.assertEqual(parse_color_space(color_space_name(space)), space)
        hue = color_channels(ColorSpace.OKLCH)[2]
        self.assertEqual((hue.name, hue.maximum, hue.turns), ("hue", 360.0, True))
        self.assertEqual(len(color_channels(ColorSpace.CMYK)), 4)
        for no_space in (ColorSpace.DEFAULT, 9):
            with self.assertRaises(ValueError):
                color_space_name(no_space)


class PaletteTests(unittest.TestCase):
    def test_pages_and_shipped_palettes(self):
        pages, shipped = page_palettes(), shipped_palettes()
        self.assertEqual((len(pages), pages[0].name, len(shipped)), (9, "velvet", 48))
        self.assertEqual(page_palette("tidal"), pages[1])
        self.assertEqual(shipped_palette(shipped[-1].id), shipped[-1])
        made = PagePalette.make(shipped[0].colors, shipped[0].background, shipped[0].ink)
        self.assertEqual(len({getattr(made, role) for role in ("ink", "text", "a", "good", "bad")}), 5)
        self.assertEqual(made.with_roles(a=(1, 2, 3, 255)).a, (1, 2, 3, 255))
        with self.assertRaises(ValueError):
            made.with_roles(name="mine", z=(0, 0, 0))
        with self.assertRaises(NativeError):
            PagePalette.make([])
        with self.assertRaises(NativeError):
            page_palette("nowhere")

    def test_a_tree_through_a_map(self):
        velvet, tidal = page_palettes()[:2]
        with Tree() as tree, ColorMap.story(velvet, tidal) as story:
            self.assertEqual(story.apply(velvet.c), tidal.c)
            panel = tree.mount_panel(PanelOptions(fill=velvet.deep))
            publish(tree, 4, 2)
            tree.set_color_map(story)
            tree.publish(4, 2)
            self.assertEqual(tree.frame.cell((1, 1)).background, tidal.deep)
            for own, shown in ((True, velvet.deep), (False, tidal.deep)):
                tree.set_own_colors(panel, own)
                tree.publish(4, 2)
                self.assertEqual(tree.frame.cell((1, 1)).background, shown)
            with self.assertRaises(ValueError):
                story.close()
            tree.set_color_map(None)
            tree.publish(4, 2)
            self.assertEqual(tree.frame.cell((1, 1)).background, velvet.deep)
        with self.assertRaises(NativeError):
            ColorMap([((1, 2, 3), (4, 5, 6)), ((1, 2, 3), (7, 8, 9))])
        # A tree that closes lets its map go.
        kept = ColorMap([((1, 2, 3), (4, 5, 6))])
        with Tree() as tree:
            tree.set_color_map(kept)
        kept.close()
        with self.assertRaises(ReferenceError):
            kept.apply((1, 2, 3))

    def test_a_glyph_style_for_every_picture(self):
        with Tree() as tree:
            tree.mount_digits(DigitsOptions(text="8", face=DigitsFace.SEGMENTS, foreground=(200, 210, 220, 255)))
            publish(tree, 16, 8)
            drawn = picture(tree)
            self.assertEqual(tree.glyph_style, GlyphStyle.AS_DRAWN)
            tree.set_glyph_style(GlyphStyle.BRAILLE)
            tree.publish(16, 8)
            self.assertEqual(tree.glyph_style, GlyphStyle.BRAILLE)
            self.assertNotEqual(picture(tree), drawn)
            self.assertTrue(all(c in " \n" or 0x2800 <= ord(c) < 0x2900 for c in picture(tree)))
            with self.assertRaises(NativeError):
                tree.set_glyph_style(max(GlyphStyle) + 1)


class ColorPickerTests(unittest.TestCase):
    def test_a_color_by_keys_and_events(self):
        with Tree() as tree:
            node = tree.mount_color_picker(BLUE)
            publish(tree, 90, 28)
            tree.set_focus(node)
            publish(tree, 90, 28)
            self.assertIn("chroma across, lightness up", picture(tree))
            self.assertEqual(tree.picked_color(node), BLUE)
            self.assertIsNone(tree.peek_color_event())
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_RIGHT))
            event = tree.peek_color_event()
            self.assertEqual((event.changes, event.color), (PickerChange.CHANGED, tree.picked_color(node)))
            self.assertGreater(event.color.channels[1], BLUE.channels[1])
            tree.pop_intent()
            tree.dispatch(0, Input.key(ord("c"), modifiers=lib.ARGAND_MOD_CONTROL))
            copied = tree.peek_color_event()
            self.assertEqual((copied.changes, copied.text), (PickerChange.COPIED, str(event.color)))
            tree.pop_intent()
            tree.set_picked_color(node, parse_color("#ff8800"))
            self.assertIsNone(tree.peek_color_event())
            publish(tree, 90, 28)
            self.assertIn("#ff8800", picture(tree))

    def test_options(self):
        mine = NamedPalette("mine", "Harbour", "", "", (0, 0, 0, 0), (0, 0, 0, 0), ((0x11, 0x22, 0x33, 255), (0x44, 0x55, 0x66, 255)))
        options = ColorPickerOptions(parts=PickerPart.PALETTES | PickerPart.HINTS, palettes=(mine,), give=True, given=1,
                                     palette_sets=PaletteSets.OWN | PaletteSets.PAGES, page=page_palette("ember"),
                                     words={PickerWord.GIVE: "u: take it"})
        with Tree() as tree:
            node = tree.mount_color_picker(BLUE, options)
            publish(tree, 90, 20)
            tree.set_focus(node)
            publish(tree, 90, 20)
            said = picture(tree)
            for words in ("Harbour", "#445566", "Velvet Circuitry", "u: take it"):
                self.assertIn(words, said)
            self.assertNotIn("OKLCH", said)
            tree.dispatch(0, Input.key(ord("u")))
            event = tree.peek_color_event()
            self.assertEqual((event.changes, event.palette), (PickerChange.GIVEN, 0))
            tree.configure_color_picker(node, ColorPickerOptions(form=PickerForm.STRIP, spaces=(ColorSpace.HSL,),
                                                                 gamut=GamutPolicy.REDUCE_CHROMA, opaque=True))
            self.assertEqual(tree.picked_color(node).space, ColorSpace.HSL)
            with self.assertRaises(NativeError):
                tree.configure_color_picker(node, ColorPickerOptions(channel=5))
        self.assertEqual(picker_word(PickerWord.HEX), "hex")
        with self.assertRaises(ValueError):
            picker_word(999)


if __name__ == "__main__":
    unittest.main()
