"""A sky that moves by itself, after tests/consumer/sky_motion.c: twinkle levels, the stock star look as data,
stock twinkling cells, a view that flies its plan, drift, a mounted backdrop that repaints itself, and a scene
document."""

import gc
import math
import unittest

from argand import NativeError, Tree, available_components
from argand.raw import lib
from argand.twinkle import CellStars, Twinkle, TwinkleShape, twinkle_level
from support import publish

W, H = 48, 16
SKY = (4, 6, 14, 255)
WARM = ((255, 190, 120, 255), (250, 120, 90, 255), (255, 235, 170, 255))


def near(a, b):
    return abs(a - b) < 1e-9


def drawn(cell):
    """An empty sky cell is a space, or a block the sampler wrote in the background's own color."""
    return cell[0] not in ("", " ") and cell[1] != cell[2]


def snapshot(frame):
    """Every cell of a frame as (glyph, foreground, background), row by row."""
    return [[(c.glyph, c.foreground, c.background) for c in (frame.cell((x, y)) for x in range(W))]
            for y in range(H)]


def compare(a, b):
    """Cells that differ by glyph, drawn cells that differ by ink, and the drawn cells of a."""
    glyphs = inks = stars = 0
    for row_a, row_b in zip(a, b):
        for p, q in zip(row_a, row_b):
            stars += drawn(p)
            if p[0] != q[0]:
                glyphs += 1
            elif drawn(p) and p[1] != q[1]:
                inks += 1
    return glyphs, inks, stars


def same_frames(a, b):
    return all(p[0] == q[0] and (not drawn(p) or p[1] == q[1]) for ra, rb in zip(a, b) for p, q in zip(ra, rb))


def count_drawn(cells):
    return sum(drawn(c) for row in cells for c in row)


def in_palette(color, palette):
    """A star's ink is one palette entry over the sky at the star's alpha."""
    for p in palette:
        alpha = (color[0] - SKY[0]) / (p[0] - SKY[0])
        if 0 < alpha <= 1.01 and abs(SKY[1] + alpha * (p[1] - SKY[1]) - color[1]) <= 2.5 and \
                abs(SKY[2] + alpha * (p[2] - SKY[2]) - color[2]) <= 2.5:
            return True
    return False


class TwinkleTests(unittest.TestCase):
    def test_levels(self):
        self.assertEqual(twinkle_level(None, 5, .3, .3), (1, 0))
        none = Twinkle(TwinkleShape.NONE, period_us=1000000, floor=.2)
        self.assertTrue(none.valid())
        self.assertEqual(none.level(250000)[0], 1)
        self.assertEqual(Twinkle(TwinkleShape.SINE, floor=.2).level(250000)[0], 1)    # no period: steady

        sine = Twinkle(TwinkleShape.SINE, period_us=1000000, floor=.66, peak=1)
        level, rise = sine.level(250000)
        self.assertTrue(near(level, 1) and near(rise, 1))
        level, rise = sine.level(750000)
        self.assertTrue(near(level, .66) and near(rise, 0))
        self.assertTrue(near(sine.level(0)[0], .83))
        self.assertTrue(near(sine.level(0, .25)[0], 1))                               # a light's own phase
        self.assertTrue(near(sine.level(1250000)[0], 1))                              # periodic

        pulse = Twinkle(TwinkleShape.PULSE, period_us=2000000, peak=.7)
        self.assertTrue(near(pulse.level(1000000)[0], .7) and pulse.level(0)[0] == 0)
        self.assertTrue(near(pulse.level(500000)[0], .7 * math.sin(math.pi / 4) ** 8))
        soft = Twinkle(TwinkleShape.PULSE, period_us=2000000, peak=.7, exponent=1)
        self.assertGreater(soft.level(500000)[0], pulse.level(500000)[0])

        envelope = Twinkle(TwinkleShape.ENVELOPE, period_us=1000000, floor=.025, peak=1, duty=.5, attack=.35)
        self.assertTrue(near(envelope.level(600000)[0], .025))
        level, rise = envelope.level(175000)
        self.assertTrue(near(level, 1) and near(rise, 1))
        level, rise = envelope.level(87500)
        self.assertTrue(near(level, .025 + .975 * .5) and near(rise, .5))
        self.assertLess(envelope.level(400000)[0], envelope.level(300000)[0])

        ranged = Twinkle(TwinkleShape.SINE, period_us=1000000, period_range_us=1000000, floor=0, peak=1)
        self.assertTrue(near(ranged.level(375000, 0, .5)[0], 1))                      # period 1.5 s
        for bad in (Twinkle(9), Twinkle(TwinkleShape.SINE, floor=1.5), Twinkle(TwinkleShape.SINE, peak=-1),
                    Twinkle(TwinkleShape.PULSE, exponent=-2), Twinkle(TwinkleShape.ENVELOPE, duty=2)):
            self.assertFalse(bad.valid())
            self.assertEqual(bad.level(1)[0], 1)

    def test_cell_stars_sample_and_validity(self):
        stars = CellStars(seed=4, density=.5, glyphs="*", color=(255, 255, 255, 255),
                          twinkle=Twinkle(TwinkleShape.SINE, period_us=2000000, floor=.2))
        self.assertTrue(stars.valid() and not CellStars(density=3).valid())
        samples = [stars.sample(0, x, 0) for x in range(40)]
        lit = [s for s in samples if s[0]]
        self.assertTrue(5 < len(lit) < 35)
        self.assertTrue(all(s[1] == "*" and s[2][:3] == (255, 255, 255) and 0 < s[3] <= 1 for s in lit))
        self.assertEqual(samples, [stars.sample(0, x, 0) for x in range(40)])            # a pure function
        with self.assertRaises(NativeError):
            CellStars(density=3).sample(0, 0, 0)


@unittest.skipUnless("spatial" in available_components(), "spatial omitted from this wheel")
class SkyTests(unittest.TestCase):
    def setUp(self):
        from argand import backdrop, camera
        self.b, self.c = backdrop, camera

    def view(self, **fields):
        fields.setdefault("background", SKY)
        fields.setdefault("fov_degrees", 70)
        fields.setdefault("far_depth", 1000)
        return self.b.BackdropView((W, H), **fields)

    def lattice(self, **fields):
        return self.b.StarLayer(source=self.b.StarSource.LATTICE, cell_size=12, radius=80, per_cell=2, **fields)

    def render(self, layers, view):
        with self.b.render(layers, view) as frame:
            return snapshot(frame)

    def test_stock_stars_are_still_until_styled(self):
        b = self.b
        layer, view = self.lattice(), self.view()
        self.assertFalse(b.backdrop_animates([layer], view))
        still0 = self.render([layer], view)
        still1 = self.render([layer], self.view(time=3300000))
        glyphs, inks, stars = compare(still0, still1)
        self.assertTrue(stars > 20 and not glyphs and not inks)

        twinkle = Twinkle(TwinkleShape.SINE, period_us=4000000, period_range_us=5000000, floor=.3, peak=1)
        lit = self.lattice(style=b.StarStyle(twinkle=twinkle))
        self.assertTrue(b.backdrop_animates([lit], view))
        lit0, lit1 = self.render([lit], view), self.render([lit], self.view(time=1700000))
        glyphs, inks, stars = compare(lit0, lit1)
        self.assertTrue(not glyphs and inks > stars / 2)
        for y in range(H):
            for x in range(W):
                if drawn(still0[y][x]):
                    self.assertLessEqual(lit1[y][x][1][0], still0[y][x][1][0])

        # The look as data: a glyph and a palette picked by each star's hue.
        warm = self.render([self.lattice(style=b.StarStyle(palette=WARM, glyph="*"))], view)
        seen = 0
        for y in range(H):
            for x in range(W):
                self.assertEqual(drawn(warm[y][x]), drawn(still0[y][x]))
                if drawn(warm[y][x]):
                    self.assertEqual(warm[y][x][0], "*")
                    self.assertTrue(in_palette(warm[y][x][1], WARM), warm[y][x])
                    seen += 1
        self.assertTrue(seen == count_drawn(still0) and seen > 20)

        blue = self.render([self.lattice(style=b.StarStyle(color=(90, 200, 255, 255), alpha=.5))], view)
        for row in blue:
            for c in row:
                if drawn(c):
                    self.assertTrue(c[1][2] > c[1][0] and c[1][2] <= 14 + (255 - 14) // 2 + 1)

        peak = b.StarStyle(color=(40, 40, 255, 255), peak=(255, 40, 40, 255),
                           twinkle=Twinkle(TwinkleShape.SINE, period_us=1000000, floor=1, peak=1))
        peaks = self.render([self.lattice(style=peak)], self.view(time=250000))
        reddish = sum(1 for row in peaks for c in row if drawn(c) and c[1][0] > c[1][2])
        bluish = sum(1 for row in peaks for c in row if drawn(c) and c[1][0] <= c[1][2])
        self.assertTrue(reddish > 3 and bluish > 3)

        for bad in (b.StarStyle(alpha=2), b.StarStyle(glyph="\x07"),
                    b.StarStyle(twinkle=Twinkle(TwinkleShape.SINE, floor=3))):
            with self.assertRaises(NativeError) as refused:
                b.render([b.StarLayer(style=bad)], view)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

    def test_cell_stars_layer_draws_what_the_function_samples(self):
        b = self.b
        stars = CellStars(seed=7, density=.1, glyphs="✦+", palette=WARM,
                          twinkle=Twinkle(TwinkleShape.PULSE, period_us=2600000, period_range_us=5800000, peak=.7))
        layer, view = b.CellStarsLayer(stars), self.b.BackdropView((W, H), time=1300000, background=SKY)
        self.assertTrue(b.backdrop_animates([layer], view))
        a = self.render([layer], view)
        visible_now = placed = 0
        for y in range(H):
            for x in range(W):
                visible, glyph, _, _ = stars.sample(view.time, x, y)
                placed += any(stars.sample(t, x, y)[0] for t in range(0, 9000000, 200000))
                if not drawn(a[y][x]):
                    continue
                self.assertTrue(visible)
                visible_now += 1
                self.assertEqual(a[y][x][0], glyph)
                self.assertIn(glyph, ("+", "✦"))
        self.assertTrue(45 < placed < 115 and 0 < visible_now < placed)
        later = self.render([layer], self.b.BackdropView((W, H), time=2500000, background=SKY))
        glyphs, inks, _ = compare(a, later)
        self.assertGreater(glyphs + inks, 0)

        stock = b.CellStarsLayer()
        s0 = self.render([stock], self.b.BackdropView((W, H), background=SKY))
        s1 = self.render([stock], self.b.BackdropView((W, H), time=5000000, background=SKY))
        glyphs, inks, drawn_cells = compare(s0, s1)
        self.assertTrue(5 < drawn_cells < 60 and not glyphs and not inks)
        self.assertFalse(b.backdrop_animates([stock], view))
        with self.assertRaises(NativeError):
            b.render([b.CellStarsLayer(CellStars(density=1.5))], view)

    def test_view_flies_its_plan(self):
        b, c = self.b, self.c
        plan = c.FlightPlan(kind=c.FlightPlanKind.STEPS, steps=(
            c.FlightStep(c.FlightStepKind.CRUISE, duration_us=2000000, speed=12),
            c.FlightStep(c.FlightStepKind.TURN, duration_us=2000000, speed=12, degrees=60, bank=20, coordinated=True)))
        self.assertEqual(plan.duration(), 4000000)
        layer = self.lattice()
        self.assertTrue(b.backdrop_animates([layer], self.view(flight=plan)))
        frames = []
        for time in (0, 500000, 1500000, 3400000, 9000000):
            # The given camera is not used: each render samples the plan.
            flown = self.render([layer], self.view(time=time, flight=plan, flight_start_us=500000,
                                                   camera=c.CameraPose((500, 500, 500))))
            pose = c.flight_pose(plan, max(time - 500000, 0))
            self.assertTrue(same_frames(flown, self.render([layer], self.view(time=time, camera=pose))))
            frames.append(flown)
        self.assertTrue(same_frames(frames[0], frames[1]))
        self.assertFalse(any(same_frames(frames[i], frames[i + 1]) for i in (1, 2, 3)))

        exposed = dict(time=1500000, flight=plan, flight_start_us=500000, exposure_us=400000)
        no_trail = self.render([layer], self.view(**exposed))
        self.assertTrue(same_frames(no_trail, frames[2]))
        trail = self.render([self.lattice(style=b.StarStyle(trail_alpha=.6))], self.view(**exposed))
        self.assertGreater(count_drawn(trail), count_drawn(no_trail) + 10)
        with self.assertRaises(NativeError) as refused:
            b.render([layer], self.view(flight=c.FlightPlan(kind=9)))
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

        cruise = c.FlightPlan(kind=c.FlightPlanKind.CRUISE, cruise_speed=9)
        self.assertEqual(cruise.pose(2000000).position[2], -18)
        orbit = c.FlightPlan(kind=c.FlightPlanKind.ORBIT, origin=c.CameraPose((0, 0, 10)),
                             orbit=c.FlightOrbit(period_seconds=4))
        half = orbit.pose(2000000).position
        self.assertTrue(abs(half[0]) < 1e-6 and abs(half[2] + 10) < 1e-6, half)

    def test_combined_steps_and_a_repeating_plan(self):
        c = self.c
        # Yaw at a fixed pitch is a helix: two turns come back above the start, rolling as they go.
        spiral = c.FlightPlan(kind=c.FlightPlanKind.STEPS, origin=c.CameraPose((3, -1, 2), 25, 20, 0),
                              steps=(c.FlightStep(c.FlightStepKind.CRUISE, duration_us=8000000, speed=10, yaw=720, roll=720),))
        end = spiral.pose(8000000)
        rise = 80 * math.sin(math.radians(20))
        self.assertTrue(near(end.position[0], 3) and near(end.position[1], -1 + rise) and near(end.position[2], 2), end)
        quarter = spiral.pose(1000000)
        self.assertTrue(near(quarter.yaw, 115) and near(quarter.pitch, 20) and near(quarter.roll, 90), quarter)
        # A repeating there-and-back: one pass lasts 2 s, and a thousand passes go a thousand times as far.
        origin = c.CameraPose((2, 3, -4), 15, 5, -10)
        weave = c.FlightPlan(kind=c.FlightPlanKind.STEPS, origin=origin, repeat=True, steps=(
            c.FlightStep(c.FlightStepKind.CRUISE, duration_us=1000000, speed=3, yaw=40),
            c.FlightStep(c.FlightStepKind.CRUISE, duration_us=1000000, speed=3, yaw=-40)))
        self.assertEqual(weave.duration(), 2000000)
        one, many = weave.pose(2000000).position, weave.pose(2000000000).position
        self.assertTrue(all(abs((m - o) - 1000 * (a - o)) < 1e-9 for m, a, o in zip(many, one, origin.position)))
        # A pass that keeps climbing repeats too: climbing 10 degrees a second at speed 3 is a vertical circle.
        climbing = c.FlightPlan(kind=c.FlightPlanKind.STEPS, origin=origin, repeat=True,
                                steps=(c.FlightStep(c.FlightStepKind.CRUISE, duration_us=1000000, speed=3, pitch=10),))
        radius, turned, yaw = 3 / math.radians(10), math.radians(5 + 10 * 100), math.radians(15)
        along, up = radius * (math.sin(turned) - math.sin(math.radians(5))), radius * (math.cos(math.radians(5)) - math.cos(turned))
        there = climbing.pose(100000000).position
        self.assertTrue(near(there[0], 2 + along * math.sin(yaw)) and near(there[1], 3 + up) and
                        near(there[2], -4 - along * math.cos(yaw)), there)
        # An orbit step takes combined angles, and an orbit plan may repeat.
        orbiting = c.FlightPlan(kind=c.FlightPlanKind.STEPS, profile=c.FlightProfile.EASED, origin=c.CameraPose((0, 0, 9)), repeat=True,
                                steps=(c.FlightStep(c.FlightStepKind.ORBIT, duration_us=1000000, radius=4, degrees=90, yaw=5, roll=30),))
        self.assertTrue(near(orbiting.pose(500000).roll, 15))

    def test_graded_glyphs_and_trails_by_light(self):
        b = self.b
        view = self.view()
        plain = self.render([self.lattice()], view)
        graded = self.render([self.lattice(style=b.StarStyle(glyphs=("+", "x", "#")))], view)
        glyphs, _, stars = compare(plain, graded)
        self.assertTrue(glyphs > 0 and stars > 20)
        drift = b.StarDrift(velocity=(0, 0, -30), trail_us=200000)
        moving = self.view(time=2000000)

        def streaks(by_light):
            style = b.StarStyle(trail_alpha=.6, trail_by_light=by_light)
            return self.render([self.lattice(cull=b.StarCull.CUBE, drift=drift, style=style)], moving)
        self.assertFalse(same_frames(streaks(False), streaks(True)))
        with self.assertRaises(ValueError):
            b.render([self.lattice(style=b.StarStyle(glyphs=("a", "b", "c", "d")))], view)

    def test_drift(self):
        b = self.b
        cube = dict(cull=b.StarCull.CUBE)
        view = self.view(time=2000000)
        still = self.render([self.lattice(**cube)], view)
        zero = self.lattice(**cube, drift=b.StarDrift(trail_us=200000))
        self.assertFalse(b.backdrop_animates([zero], view))
        self.assertTrue(same_frames(still, self.render([zero], view)))
        drift = b.StarDrift(velocity=(0, 0, -30), trail_us=200000)
        moving = self.lattice(**cube, drift=drift)
        self.assertTrue(b.backdrop_animates([moving], view))
        moved, later = self.render([moving], view), self.render([moving], self.view(time=2400000))
        self.assertTrue(not same_frames(still, moved) and not same_frames(moved, later) and count_drawn(moved) > 20)
        self.assertGreater(count_drawn(self.render([moving], self.view(time=3600000000))), count_drawn(moved) / 2)
        streaks = self.render([self.lattice(**cube, drift=drift, style=b.StarStyle(trail_alpha=.6))], view)
        self.assertGreater(count_drawn(streaks), count_drawn(moved) + 10)
        with self.assertRaises(NativeError):
            b.render([self.lattice(**cube, drift=b.StarDrift(wrap=-1))], view)

    def test_mounted_backdrop_flies_twinkles_and_keeps_its_arrays(self):
        b, c = self.b, self.c
        style = b.StarStyle(trail_alpha=.5, palette=WARM,
                            twinkle=Twinkle(TwinkleShape.SINE, period_us=9000000, floor=.66))
        sky = CellStars(density=.04, glyphs="+*", palette=WARM,
                        twinkle=Twinkle(TwinkleShape.PULSE, period_us=2600000, period_range_us=5800000, peak=.7))
        layers = [self.lattice(style=style), b.CellStarsLayer(sky)]
        plan = c.FlightPlan(kind=c.FlightPlanKind.STEPS, steps=(c.FlightStep(duration_us=60000000, speed=9),))
        view = self.view(flight=plan, exposure_us=120000)

        with Tree() as tree:
            node = tree.mount_backdrop(layers, view)
            # Only the tree holds the palettes, glyph lists and plan steps C reads at every paint.
            gc.collect()
            frame = publish(tree, W, H, now=0)
            first = snapshot(frame)
            self.assertTrue(same_frames(first, self.render(layers, view)))
            self.assertEqual(tree.next_update, 33333)            # no cadence: a moving sky asks for 30 fps
            later = snapshot(publish(tree, W, H, now=2000000))
            self.assertTrue(same_frames(later, self.render(layers, self.view(time=2000000, flight=plan,
                                                                             exposure_us=120000))))
            self.assertFalse(same_frames(first, later))
            tree.tick(2500000, lib.ARGAND_MOTION_REDUCED)
            tree.publish(W, H)
            held = snapshot(tree.frame)
            self.assertTrue(same_frames(held, self.render(layers, self.view(time=2500000, flight=plan,
                                                                            exposure_us=120000))))
            tree.tick(4000000, lib.ARGAND_MOTION_REDUCED)
            tree.publish(W, H)
            self.assertTrue(same_frames(snapshot(tree.frame), held))   # reduced motion holds the sky
            tree.set_backdrop(node, [self.lattice()], self.view())
            publish(tree, W, H, now=5000000)
            self.assertIsNone(tree.next_update)                      # nothing moves: nothing is asked
            tree.remove(node)
            self.assertEqual(tree._retained, {})

    def test_documents(self):
        from argand.scene import Scene, SceneError
        c = self.c
        flight = {"op": "backdrop", "id": "sky", "layers": [{"kind": "stars", "stars": {
            "source": "lattice", "cellSize": 12, "radius": 80, "perCell": 2, "style": {"trailAlpha": 0.5}}}],
            "view": {"background": "#04060e", "fovDegrees": 70,
                     "camera": {"flight": {"kind": "cruise", "cruiseSpeed": 9}, "exposureUs": 120000}}}
        with Scene() as scene:
            scene.command(flight)
            shots = []
            for time in (0, 1500000, 3000000):
                scene.advance(time)
                shots.append(snapshot(scene.render(W, H)))
            self.assertTrue(not same_frames(shots[0], shots[1]) and not same_frames(shots[1], shots[2]))
            direct = self.render([self.lattice(style=self.b.StarStyle(trail_alpha=.5))], self.view(
                time=1500000, flight=c.FlightPlan(kind=c.FlightPlanKind.CRUISE, cruise_speed=9), exposure_us=120000))
            self.assertTrue(same_frames(shots[1], direct))
        twinkling = {"op": "backdrop", "id": "sky", "layers": [
            {"kind": "stars", "stars": {"source": "lattice", "cellSize": 12, "radius": 80, "perCell": 2, "style": {
                "glyph": "*", "palette": ["#ffbe78", "#fa785a", "#ffebaa"],
                "twinkle": {"shape": "sine", "periodUs": 4000000, "periodRangeUs": 5000000, "floor": 0.3}}}},
            {"kind": "cells", "cells": {"stars": {"seed": 7, "density": 0.1, "glyphs": "+.", "color": "#9fd8ff",
                                                  "twinkle": {"shape": "pulse", "periodUs": 2600000,
                                                              "periodRangeUs": 5800000, "peak": 0.7}}}}],
            "view": {"background": "#04060e", "fovDegrees": 70}}
        with Scene() as scene:
            scene.command(twinkling)
            scene.advance(0)
            a = snapshot(scene.render(W, H))
            scene.advance(1700000)
            b = snapshot(scene.render(W, H))
            glyphs, inks, stars = compare(a, b)
            self.assertTrue(stars > 20 and glyphs + inks > stars / 3)
            marks = [c[0] for row in b for c in row if drawn(c)]
            self.assertTrue(set(marks) <= set("*+.") and marks.count("*") > 10)
        with Scene() as scene, self.assertRaises(SceneError) as refused:
            scene.command({"op": "backdrop", "id": "sky", "layers": [
                {"kind": "stars", "stars": {"style": {"twinkle": {"shape": "sine", "floor": 4}}}}]})
        self.assertIn("floor", refused.exception.explanation)


if __name__ == "__main__":
    unittest.main()
