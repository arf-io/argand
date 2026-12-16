"""Color on ordinary components without a callback, after tests/consumer/component_color.c: color effects, a
material that steps along a label's characters, blend modes on what a stock component writes, and the same as
scene material fields."""

import gc
import math
import unittest

from argand import NativeError, Tree
from argand.blend import Composite, composite_rgba
from argand.color import (ColorEffect, ColorEffectKind as E, apply_effects, color_effects_valid,
                            parse_color_effect)
from argand.controls import PanelOptions
from argand.material import Material, Paint
from argand.raw import lib
from argand.scene import Scene, SceneError

NIGHT, PAPER = (20, 30, 60, 255), (240, 240, 240, 255)
ORANGE, INK = (250, 150, 40, 255), (200, 255, 220, 255)
MULTIPLY, SCREEN = Composite(blend=lib.ARGAND_BLEND_MULTIPLY), Composite(blend=lib.ARGAND_BLEND_SCREEN)
TEAL = (40, 180, 160, 200)


def near(a, b):
    return all(abs(x - y) <= 1 for x, y in zip(a[:3], b[:3]))


def one(kind, amount):
    return apply_effects(TEAL, [ColorEffect(kind, amount)])


def hue_of(index):
    """A stand-in for a per-index paint: each index has its own color."""
    n = int(round(index))
    return (40 + 23 * n % 200, 200 - 17 * n % 150, 60 + 31 * n % 190, 255)


class Stage:
    """A backing panel with the label ARCHWAYS over it, at (2, 1) of a 16 x 3 frame."""

    def __init__(self, back, ink, label_fill, plate=None):
        self.tree = Tree()
        root = self.tree.mount_panel(PanelOptions(fill=back))
        self.stack = self.tree.mount_box(parent=root, kind=lib.ARGAND_BOX_LAYOUT_STACK,
                                         fallback=((16, 16), (3, 3), False, False))
        slot = self.tree.mount_box(parent=self.stack, kind=lib.ARGAND_BOX_LAYOUT_STACK, padding=(2, 1, 0, 0),
                                   fallback=((8, 8), (1, 1), False, False))
        self.label = self.tree.mount_label("ARCHWAYS", parent=slot, foreground=ink, background=label_fill)

    def show(self, node=None, material=None):
        if material is not None:
            self.tree.set_material(node if node is not None else self.label, material)
            gc.collect()                    # the tree alone keeps the paints, composites and effect lists
        self.tree.tick(0)
        self.tree.publish(16, 3)
        return self.tree.frame

    def close(self):
        self.tree.close()


class EffectTests(unittest.TestCase):
    def test_values(self):
        self.assertEqual(apply_effects(TEAL, []), TEAL)
        self.assertEqual(one(E.INVERT, 1), (215, 75, 95, 200))
        self.assertEqual(one(E.INVERT, 0), TEAL)
        self.assertEqual(one(E.OPACITY, .5), (40, 180, 160, 100))
        gray = one(E.GRAYSCALE, 1)
        self.assertTrue(gray[0] == gray[1] == gray[2] and 40 < gray[0] < 180 and gray[3] == 200)
        half = one(E.GRAYSCALE, .5)
        self.assertTrue(half[0] > 40 and half[1] < 180 and half[1] > half[0])
        brighter = one(E.EXPOSURE, 1)
        self.assertTrue(brighter[0] > 40 and brighter[1] > 180 and brighter[2] > 160)
        self.assertEqual(one(E.EXPOSURE, 0), TEAL)
        self.assertLess(one(E.EXPOSURE, -1)[1], 180)
        self.assertEqual(one(E.CONTRAST, 1), TEAL)
        self.assertEqual(one(E.CONTRAST, 0), (128, 128, 128, 200))
        self.assertEqual(one(E.CONTRAST, 2)[:3], (0, 233, 193))
        self.assertEqual(one(E.GAMMA, 1), TEAL)
        self.assertTrue(one(E.GAMMA, 2)[0] > 40 and one(E.GAMMA, .5)[0] < 40)
        self.assertEqual(one(E.POSTERIZE, 2), (0, 255, 255, 200))
        self.assertEqual(one(E.POSTERIZE, 3), (0, 128, 128, 200))
        self.assertEqual(one(E.THRESHOLD, .2), (255, 255, 255, 200))
        self.assertEqual(one(E.THRESHOLD, .6), (0, 0, 0, 200))
        turned = one(E.HUE, 180)
        self.assertTrue(turned[0] > turned[1] and turned[3] == 200)
        self.assertTrue(near(one(E.HUE, 360), TEAL) and near(one(E.SATURATE, 1), TEAL))
        flat = one(E.SATURATE, 0)
        self.assertTrue(abs(flat[0] - flat[1]) <= 2 and abs(flat[1] - flat[2]) <= 2)
        self.assertEqual(one(E.BRIGHTNESS, .5), (20, 90, 80, 200))
        self.assertEqual(one(E.BRIGHTNESS, 4), (160, 255, 255, 200))

        chain = [ColorEffect(E.GRAYSCALE, 1), ColorEffect(E.INVERT, 1), ColorEffect(E.OPACITY, .25)]
        gray, both = apply_effects(TEAL, chain[:1]), apply_effects(TEAL, chain)
        self.assertEqual((both[0], both[3]), (255 - gray[0], 50))
        for bad in ((E.INVERT, 2), (E.GAMMA, 0), (E.POSTERIZE, 1), (E.CONTRAST, -1), (E.OPACITY, math.nan),
                    (40, 1)):
            self.assertFalse(color_effects_valid([ColorEffect(*bad)]))
            self.assertEqual(apply_effects(TEAL, [ColorEffect(*bad)]), TEAL)
        self.assertTrue(color_effects_valid([]))
        self.assertEqual(parse_color_effect("posterize"), E.POSTERIZE)
        with self.assertRaises(NativeError) as refused:
            parse_color_effect("sepia")
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_UNSUPPORTED_CAPABILITY)


class MaterialColorTests(unittest.TestCase):
    def test_index_steps_along_the_characters_and_the_cells(self):
        hue = Paint.sample(lambda sample, index: hue_of(index))
        s = Stage(NIGHT, PAPER, (0, 0, 0, 0))
        try:
            frame = s.show(material=Material(ink=hue))
            self.assertTrue(all(frame.cell((x, 1)).foreground == hue_of(0) for x in range(2, 10)))
            frame = s.show(material=Material(ink=hue, index_step=1))
            for x in range(2, 10):
                self.assertEqual(frame.cell((x, 1)).glyph, "ARCHWAYS"[x - 2])
                self.assertEqual(frame.cell((x, 1)).foreground, hue_of(x - 2))
            frame = s.show(material=Material(ink=hue, index=3, index_step=.5))
            self.assertEqual([frame.cell((x, 1)).foreground for x in (2, 4)], [hue_of(3), hue_of(4)])
            frame = s.show(material=Material(fill=hue, fill_index_step=2))
            self.assertEqual(frame.cell((5, 1)).background, hue_of(6))
            self.assertNotEqual(frame.cell((5, 1)).background, frame.cell((6, 1)).background)
        finally:
            s.close()

    def test_blend_modes_on_fills_ink_and_a_fill_paint(self):
        s = Stage(NIGHT, INK, ORANGE)
        try:
            frame = s.show()
            self.assertEqual((frame.cell((4, 1)).background, frame.cell((4, 1)).foreground), (ORANGE, INK))
            frame = s.show(material=Material(fill_composite=MULTIPLY, ink_composite=SCREEN))
            plate = composite_rgba(NIGHT, ORANGE, MULTIPLY)
            self.assertEqual(frame.cell((4, 1)).background, plate)
            self.assertTrue(plate != ORANGE and plate[0] < NIGHT[0] + 1)
            self.assertEqual(frame.cell((4, 1)).foreground, composite_rgba(plate, INK, SCREEN))
            self.assertEqual(frame.cell((4, 1)).glyph, "C")
            self.assertEqual(frame.cell((0, 0)).background, NIGHT)        # outside the label nothing changes
            frame = s.show(material=Material(ink_composite=MULTIPLY))
            self.assertTrue(near(frame.cell((4, 1)).background, ORANGE))
            self.assertEqual(frame.cell((4, 1)).foreground, composite_rgba(ORANGE, INK, MULTIPLY))
        finally:
            s.close()

        clear = Stage(NIGHT, INK, (0, 0, 0, 0))
        try:
            frame = clear.show(material=Material(fill=Paint.solid((255, 128, 128, 255)), fill_composite=SCREEN))
            expected = composite_rgba(NIGHT, (255, 128, 128, 255), SCREEN)
            self.assertEqual(frame.cell((4, 1)).background, expected)
            self.assertTrue(NIGHT[2] < expected[2] < 255)
        finally:
            clear.close()

        # A plate screened over text: the text beneath shows through the same composite.
        glass = (90, 60, 200, 255)
        under = Stage(NIGHT, INK, (0, 0, 0, 0))
        try:
            plate = under.tree.mount_panel(PanelOptions(fill=glass), parent=under.stack)
            frame = under.show(plate, Material(fill_composite=SCREEN))
            ground = composite_rgba(NIGHT, glass, SCREEN)
            self.assertEqual((frame.cell((4, 1)).background, frame.cell((4, 1)).glyph), (ground, "C"))
            self.assertEqual(frame.cell((4, 1)).foreground, composite_rgba(INK, glass, SCREEN))
            self.assertEqual(frame.cell((0, 0)).background, ground)
        finally:
            under.close()

        half = Stage(NIGHT, INK, (250, 150, 40, 128))
        try:
            frame = half.show(material=Material(fill_composite=Composite(blend=lib.ARGAND_BLEND_DISSOLVE, seed=5)))
            grounds = [frame.cell((x, 1)).background for x in range(2, 10)]
            self.assertTrue(NIGHT in grounds and any(g != NIGHT for g in grounds))
        finally:
            half.close()

    def test_effects_on_ink_and_fills(self):
        gray = (ColorEffect(E.GRAYSCALE, 1),)
        negative = (ColorEffect(E.INVERT, 1), ColorEffect(E.BRIGHTNESS, .5))
        s = Stage(NIGHT, INK, ORANGE)
        try:
            frame = s.show(material=Material(ink_effects=gray, fill_effects=negative))
            self.assertEqual(frame.cell((4, 1)).foreground, apply_effects(INK, gray))
            self.assertEqual(frame.cell((4, 1)).background, apply_effects(ORANGE, negative))
            self.assertEqual(frame.cell((0, 0)).background, NIGHT)
            frame = s.show(material=Material(ink=Paint.solid((255, 0, 0, 255)), ink_effects=negative[:1]))
            self.assertEqual(frame.cell((4, 1)).foreground, (0, 255, 255, 255))
            s.tree.set_material(s.label, Material(ink_effects=(ColorEffect(E.POSTERIZE, 1),)))
            with self.assertRaises(NativeError) as refused:
                s.tree.publish(16, 3)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
        finally:
            s.close()

    def test_material_fields_in_a_document(self):
        channels = [{"initial": v, "minimum": v, "maximum": v} for v in (0.75, 0.14, 20)] + [{}]
        doc = [{"op": "paint", "id": "hue", "kind": "channels",
                "channels": {"space": "oklch", "perIndex": True, "hueStep": 30, "channels": channels}},
               {"op": "material", "id": "rainbow", "ink": "hue", "indexStep": 1,
                "fillComposite": {"blend": "multiply"}, "inkEffects": [{"kind": "brightness", "amount": 0.5}]},
               {"op": "panel", "id": "back", "fill": "#fa9628"},
               {"op": "label", "id": "word", "parent": "back", "text": "ARCHWAYS", "foreground": "#ffffff",
                "material": "rainbow"}]
        with Scene() as scene:
            scene.command(doc)
            scene.advance(0)
            frame = scene.render(12, 2)
            previous = None
            for x in range(8):
                cell = frame.cell((x, 0))
                self.assertEqual(cell.glyph, "ARCHWAYS"[x])
                self.assertNotEqual(cell.foreground, previous)
                previous = cell.foreground
                self.assertTrue(all(channel <= 128 for channel in cell.foreground[:3]))
        for command, where in (
                ({"op": "material", "id": "m", "mix": {"fillAlpha": 0.5}, "inkComposite": {"blend": "screen"}}, "mix"),
                ({"op": "material", "id": "m", "inkEffects": [{"kind": "gamma", "amount": 0}]}, "inkEffects"),
                ({"op": "material", "id": "m", "fillEffects": [{"kind": "sepia", "amount": 1}]}, "kind")):
            with Scene() as scene, self.assertRaises(SceneError) as refused:
                scene.command(command)
            self.assertIn(where, refused.exception.explanation)


if __name__ == "__main__":
    unittest.main()
