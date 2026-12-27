"""Text transitions, after tests/consumer/text_effect.c."""

import unittest

from argand import CallError, Component, NativeError, Tree
from argand.raw import lib
from argand.surface import OffscreenFrame, Surface
from argand.text_effect import (EffectOrder, Extra, GlyphEffect, GlyphEffectKind, Leg, Light, Place, Schedule, Sparks,
                                  TextEffect, TextPath, Visibility, Waypoint, paint)

RED = (255, 0, 0, 255)


def run(frame, view, text, effect, elapsed=0, **options):
    paint(view, (0, 0), text, effect, foreground=RED, owner=99, elapsed_us=elapsed, **options)
    return [frame.cell((x, 0)).glyph for x in range(frame.size[0])]


class TextEffectTests(unittest.TestCase):
    def test_bidi_order_boundary_timing_and_reduced_hide(self):
        effect = TextEffect(timing=Schedule(stagger_us=10))
        with OffscreenFrame(4, 1) as frame:
            view = Surface.root(frame)
            self.assertEqual(run(frame, view, "אב", effect, direction=lib.ARGAND_DIRECTION_RTL)[:2], ["", "א"])
        visual = TextEffect(timing=Schedule(stagger_us=10), order=EffectOrder.VISUAL)
        with OffscreenFrame(4, 1) as frame:
            self.assertEqual(run(frame, Surface.root(frame), "אב", visual, direction=lib.ARGAND_DIRECTION_RTL)[:2], ["ב", ""])
        reverse = TextEffect(timing=Schedule(stagger_us=10), order=EffectOrder.REVERSE_VISUAL)
        with OffscreenFrame(4, 1) as frame:
            self.assertEqual(run(frame, Surface.root(frame), "אב", reverse, 10,
                                 direction=lib.ARGAND_DIRECTION_RTL)[:2], ["ב", "א"])
        hide = TextEffect(timing=Schedule(stagger_us=10), order=EffectOrder.REVERSE_VISUAL, visibility=Visibility.HIDE)
        with OffscreenFrame(4, 1) as frame:
            frame.set_glyph((0, 0), ".", 1, RED, owner=88)
            row = run(frame, Surface.root(frame), "אב", hide, 0, direction=lib.ARGAND_DIRECTION_RTL,
                      motion=lib.ARGAND_MOTION_REDUCED)
            self.assertEqual(row[:2], [".", ""])
            self.assertEqual(frame.cell((0, 0)).owner, 88)

    def test_letters_leave_their_place_and_come_home(self):
        # The effect and the rows of languages() in tests/consumer/text_path.c.
        effect = TextEffect(path=TextPath(start=Waypoint(offset=(4, 0)), shown=True,
                                          legs=(Leg(duration_us=100, glyphs=("x",), colors=(RED,)), Leg(duration_us=100))),
                            sparks=Sparks(count=1, every=2, life_us=100, speed=.001, glyphs=("^",)),
                            extras=(Extra(glyphs=("|",), writes=True, offset=(6, 0)),))
        with OffscreenFrame(8, 1) as frame:
            for at, row in ((50, "    xx |"), (150, "  ab   |"), (250, "^b      "), (300, "ab      ")):
                for x in range(8):
                    frame.set_glyph((x, 0), " ", 1, RED, owner=88)
                self.assertEqual("".join(run(frame, Surface.root(frame), "ab", effect, at)), row)
        turned = TextEffect(order=EffectOrder.RANDOM, order_reverse=True, order_span_us=100, order_from=(-1, 0),
                            path=TextPath(start=Waypoint(across=Place.BOX, share=(5, 0)), legs=(Leg(duration_us=10),)),
                            light=Light(count=1, rest=1, color=(9, 9, 9, 0), open_us=5))
        with OffscreenFrame(8, 1) as frame:
            self.assertEqual("".join(run(frame, Surface.root(frame), "ab", turned, 400)), "ab")
        for wrong in (TextEffect(path=TextPath(legs=(Leg(dim=2),))), TextEffect(light=Light(count=17)),
                      TextEffect(sparks=Sparks(count=1, glyphs=("界",))), TextEffect(extras=(Extra(),))):
            with OffscreenFrame(8, 1) as frame, self.assertRaises(NativeError):
                run(frame, Surface.root(frame), "ab", wrong)

    def test_scramble_flipboard_and_clipping(self):
        combined, astronaut = "é", "👩‍🚀"
        effect = TextEffect(delay_us=4, duration_us=20, visibility=Visibility.VISIBLE, seed=61,
                            glyphs=GlyphEffect(GlyphEffectKind.SCRAMBLE, ("*", "界"), interval_us=3))
        with OffscreenFrame(6, 1) as frame:
            view = Surface.root(frame)
            row = run(frame, view, combined + astronaut, effect, 3)
            self.assertEqual(row[:2], [combined, astronaut])
            row = run(frame, view, combined + astronaut, effect, 4)
            self.assertEqual(row[:2], ["*", "界"])
            tail = frame.cell((2, 0))
            self.assertEqual((tail.lead, tail.columns, tail.owner), ((1, 0), 2, 99))
            self.assertEqual(run(frame, view, combined + astronaut, effect, 24)[:2], [combined, astronaut])
        with OffscreenFrame(2, 1) as frame:
            clipped = Surface.root(frame).child((0, 0, 2, 1))
            self.assertEqual(run(frame, clipped, combined + astronaut, effect, 4), ["*", ""])

        cycle = TextEffect(duration_us=20, visibility=Visibility.VISIBLE, seed=318,
                           glyphs=GlyphEffect(GlyphEffectKind.FLIPBOARD, ("x", "y", "z"), interval_us=2))
        with OffscreenFrame(1, 1) as frame:
            view = Surface.root(frame)
            seen = [run(frame, view, "Q", cycle, 2 * i)[0] for i in range(3)]
            self.assertTrue(all(glyph in "xyz" for glyph in seen))
            self.assertEqual(seen[1], "xyz"[("xyz".index(seen[0]) + 1) % 3])
            self.assertEqual(run(frame, view, "Q", cycle, 0)[0], seen[0])

    def test_transform_and_schedule_callbacks_and_failure(self):
        samples = []

        def transform(sample, pose):
            samples.append(sample)
            pose.glyph = "#"
            pose.recolor = True
            pose.foreground = (1, 2, 3, 255)

        def schedule(sample, slot):
            return (slot[0] + 1, slot[1])

        effect = TextEffect(duration_us=10, visibility=Visibility.VISIBLE, transform=transform, transform_all=True,
                            schedule=schedule)
        with OffscreenFrame(3, 1) as frame:
            view = Surface.root(frame)
            self.assertEqual(run(frame, view, "ab", effect, 5)[:2], ["#", "#"])
            self.assertEqual(frame.cell((0, 0)).foreground[:3], (1, 2, 3))
            self.assertEqual((samples[0].count, samples[0].glyph), (2, "a"))

            def explode(sample, pose):
                raise ValueError("transform failed")

            with self.assertRaises(CallError) as caught:
                run(frame, view, "ab", TextEffect(duration_us=10, visibility=Visibility.VISIBLE,
                                                  transform=explode, transform_all=True), 5)
            self.assertEqual(str(caught.exception.callbacks[0].cause), "transform failed")

    def test_effect_inside_a_component_paint(self):
        class Banner(Component):
            def measure(self, context, limits):
                return 4, 1

            def paint(self, context, assigned):
                paint(context, (0, 0), "go", TextEffect(duration_us=10, visibility=Visibility.VISIBLE), foreground=RED,
                      elapsed_us=context.time)

        with Tree() as tree:
            tree.mount(Banner())
            tree.tick(100)
            tree.publish(4, 1)
            self.assertEqual([tree.frame.cell((x, 0)).glyph for x in range(2)], ["g", "o"])


class TappedSurfaceTests(unittest.TestCase):
    def test_a_tap_failure_during_an_effect_is_raised_once_by_that_surface(self):
        from argand.surface import SurfaceTap

        def explode(glyph):
            raise RuntimeError("tap failed")

        with OffscreenFrame(4, 1) as frame:
            view = Surface.root(frame, tap=SurfaceTap(glyph=explode))
            with self.assertRaises(CallError) as caught:
                paint(view, (0, 0), "ab", TextEffect(duration_us=10, visibility=Visibility.VISIBLE), foreground=RED,
                      elapsed_us=5)
            self.assertEqual(str(caught.exception.callbacks[0].cause), "tap failed")
            plain = Surface.root(frame)
            plain.glyph((0, 0), "z", 1, RED)                       # no stale failure surfaces later
            self.assertEqual(frame.cell((0, 0)).glyph, "z")
