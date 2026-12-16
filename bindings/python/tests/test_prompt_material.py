"""The prompt as a material with no callback, after tests/consumer/prompt_material.c: a paint for the field
behind it, for the selection and for the ink of each character, and stock twinkling stars beneath the text."""

import gc
import unittest
from dataclasses import replace

from argand import NativeError, Tree
from argand.editor import Editor
from argand.material import Paint
from argand.prompt import PromptFlow, PromptOptions
from argand.raw import lib
from argand.scene import Scene
from argand.twinkle import CellStars, Twinkle, TwinkleShape

W, H = 24, 3


def hue_of(index):
    n = int(round(index))
    return (40 + 23 * n % 200, 200 - 17 * n % 150, 60 + 31 * n % 190, 255)


def band(index):
    """Darker by distance from the caret's row."""
    return (10, 20, max(0, 200 - 60 * int(round(index))), 255)


class PromptMaterialTests(unittest.TestCase):
    def options(self, editor):
        stars = CellStars(seed=4, density=.5, glyphs="*", color=(255, 255, 255, 255),
                          twinkle=Twinkle(TwinkleShape.SINE, period_us=2000000, period_range_us=2000000, floor=.2))
        return PromptOptions(editor=editor, flow=PromptFlow.GROW, min_rows=3, max_rows=3,
                             text=((200, 200, 200, 255), 1.0),
                             fill_paint=Paint.sample(lambda sample, index: band(index)), fill_index_rows=True,
                             ink_paint=Paint.sample(lambda sample, index: hue_of(index)), ink_index_step=1,
                             selection_paint=Paint.solid((255, 204, 51, 255)), stars=stars)

    def test_paints_and_stars_without_a_callback(self):
        with Editor("night\nsky") as editor, Tree() as tree:
            editor.set_selection((1, 0), (3, 0))
            tree.mount_prompt(self.options(editor), focusable=False, hit_testable=False)
            gc.collect()                         # the tree alone keeps the paints, the stars and their glyphs
            tree.tick(0)
            tree.publish(W, H)
            self.assertEqual(tree.next_update, 33333)       # a prompt with a material repaints by itself
            frame = tree.frame

            previous = None
            for x in range(5):
                cell = frame.cell((x, 0))
                self.assertEqual(cell.glyph, "night"[x])
                if x not in (1, 2):                        # 1 and 2 are selected
                    self.assertEqual(cell.foreground, hue_of(x))
                self.assertNotEqual(cell.foreground, previous)
                previous = cell.foreground
            self.assertEqual(frame.cell((0, 1)).glyph, "s")
            # Clusters count through the document, the hard break included: "sky" is clusters 6 to 8.
            self.assertEqual([frame.cell((x, 1)).foreground for x in range(3)], [hue_of(i) for i in (6, 7, 8)])

    def test_rows_selection_and_twinkling_stars(self):
        with Editor("night\nsky") as editor, Tree() as tree:
            editor.set_selection((1, 0), (3, 0))
            node = tree.mount_prompt(self.options(editor), focusable=False, hit_testable=False)
            gc.collect()
            tree.tick(0)
            tree.publish(W, H)
            frame = tree.frame
            rows = [frame.cell((20, y)).background for y in range(3)]
            self.assertTrue(rows[0][2] > rows[1][2] > rows[2][2], rows)
            self.assertEqual(rows, [band(i) for i in range(3)])
            picked = frame.cell((1, 0)).background
            self.assertTrue(picked[0] > 200 and picked[2] < 120)
            self.assertEqual(frame.cell((2, 0)).background, picked)
            self.assertNotEqual(frame.cell((3, 0)).background, picked)

            before = {(x, y): frame.cell((x, y)) for y in range(H) for x in range(W)}
            stars = [at for at, c in before.items() if c.glyph == "*"]
            self.assertTrue(10 < len(stars) < 60)
            sky = self.options(editor).stars
            for x, y in stars:
                self.assertTrue(sky.sample(0, x, y)[0])                       # each one is a sampled star
            tree.tick(700000)
            tree.publish(W, H)
            frame = tree.frame
            changed = sum(1 for at in stars if frame.cell(at).glyph == "*" and
                          frame.cell(at).foreground != before[at].foreground)
            self.assertGreater(changed, len(stars) / 3)
            self.assertEqual(frame.cell((0, 0)).glyph, "n")                   # text stays above the stars
            with self.assertRaises(NativeError) as refused:
                tree.set_prompt(node, replace(self.options(editor), stars=CellStars(density=3)))
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

    def test_paint_origin_and_ink_index(self):
        seen = []

        def ink(sample, index):
            seen.append((sample.x, sample.y, index))
            return hue_of(index)

        with Editor("abc") as editor, Tree() as tree:
            tree.mount_prompt(PromptOptions(editor=editor, ink_paint=Paint.sample(ink), ink_index=5,
                                            ink_index_step=2, paint_origin=(10, 4), bare_marks=True),
                              focusable=False, hit_testable=False)
            tree.tick(0)
            tree.publish(W, 1)
            self.assertEqual([tree.frame.cell((x, 0)).foreground for x in range(3)], [hue_of(5), hue_of(7), hue_of(9)])
            self.assertIn((10, 4, 5.0), [(int(x), int(y), i) for x, y, i in seen])

    def test_document(self):
        channels = [{"initial": v, "minimum": v, "maximum": v} for v in (0.78, 0.13, 30)] + [{}]
        doc = [{"op": "paint", "id": "hue", "kind": "channels",
                "channels": {"space": "oklch", "perIndex": True, "hueStep": 40, "channels": channels}},
               {"op": "paint", "id": "dusk", "kind": "solid", "solid": {"space": "srgb", "channels": [0.1, 0.1, 0.3, 0]}},
               {"op": "prompt", "id": "p", "text": "abc", "fillPaint": "dusk", "inkPaint": "hue", "inkIndexStep": 1,
                "stars": {"seed": 4, "density": 0.5, "glyphs": "*",
                          "twinkle": {"shape": "sine", "periodUs": 2000000, "floor": 0.2}}}]
        with Scene() as scene:
            scene.command(doc)
            scene.advance(0)
            frame = scene.render(24, 2)
            a, b, c, far = (frame.cell((x, 0)) for x in (0, 1, 2, 23))
            self.assertEqual((a.glyph, b.glyph, c.glyph), ("a", "b", "c"))
            self.assertTrue(a.foreground != b.foreground != c.foreground)
            self.assertTrue(far.background[2] > far.background[0] and far.background[2] >= 70)
            self.assertGreater(sum(frame.cell((x, 0)).glyph == "*" for x in range(3, 24)), 3)


if __name__ == "__main__":
    unittest.main()
