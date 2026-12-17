import unittest

from argand.plot import DigitsFace, DigitsOptions
from argand.damage import Damage, DamageReason
from argand.palettes import GlyphStyle
from argand.tree import Tree


class DamageTests(unittest.TestCase):
    def test_what_each_publish_changed(self):
        with Tree() as tree:
            self.assertEqual(tree.damage(), Damage(0, DamageReason.FIRST, ()))
            tree.mount_digits(DigitsOptions(text="8", face=DigitsFace.SEGMENTS, foreground=(200, 210, 220, 255)))
            tree.publish(16, 8)
            self.assertEqual(tree.damage(), Damage(1, DamageReason.FIRST, ()))
            tree.set_glyph_style(GlyphStyle.BRAILLE)
            tree.publish(16, 8)
            self.assertEqual(tree.damage(), Damage(2, DamageReason.GLYPHS, ()))
            tree.publish(16, 8)
            self.assertEqual(tree.damage(), Damage(3, DamageReason.EXPLICIT, ()))
            tree.publish(18, 8)
            self.assertEqual(tree.damage().reason, DamageReason.RESIZE)

    def test_names(self):
        self.assertEqual(DamageReason.PARTIAL.label, "partial")
        self.assertEqual(DamageReason.POST_PROCESS.label, "post-process")
        self.assertEqual(DamageReason.GAP.label, "gap")


if __name__ == "__main__":
    unittest.main()
