"""The simulation view, after tests/consumer/simulation_view.c."""

import unittest
from dataclasses import replace
from gc import collect
from weakref import ref

from argand import NativeError, Tree, available_components
from argand.raw import ffi, lib
from support import publish

if not {"spatial", "simulation"} <= set(available_components()):
    raise unittest.SkipTest("spatial and simulation omitted from this wheel")

from argand.canvas import GlyphStyle
from argand.deposit import DepositOverflow, DepositRules
from argand.simulation_view import (SimBody, SimCamera, SimEmitter, SimFlow, SimFloor, SimSink, SimSurface,
                                      SimTriangle, SimulationOptions, SimulationViewOptions)

WATER, STONE, GOLD, INK = (23, 103, 134, 255), (154, 140, 115, 255), (245, 182, 66, 255), (113, 194, 188, 255)


def pond(second_body=False):
    """A wave pond (surface 1) with a floating sphere and rain, leaves settling on a tilted collector (surface 2)
    and the floor."""
    triangles = []
    for z in range(4):
        for x in range(4):
            a = (-4 + x * 2, 0, -4 + z * 2)
            b, c, d = (a[0] + 2, 0, a[2]), (a[0], 0, a[2] + 2), (a[0] + 2, 0, a[2] + 2)
            triangles += [SimTriangle((a, c, b), WATER, 1, 1), SimTriangle((b, c, d), WATER, 1, 1)]
    triangles += [SimTriangle(((5, 0, -3), (9, 2, -3), (9, 2, 3)), STONE, .8, 2),
                  SimTriangle(((5, 0, -3), (9, 2, 3), (5, 0, 3)), STONE, .8, 2)]
    surfaces = (SimSurface(1, wetness_gain=.01, evaporation=.04, darkening=.35, restitution=.15, friction=.15,
                           foam=True, foam_color=(226, 242, 239, 255), flow=1, reference_flux=2),
                SimSurface(2, restitution=.25, friction=.4, settle_speed=.6,
                           deposits=DepositRules(max_individual=4, max_tiles=4,
                                                 overflow=DepositOverflow.MERGE_TO_TILE)))
    bodies = (SimBody(1, 1, radius=.5, mass=260, drag=3, position=(-1, 0, 0), color=GOLD),
              SimBody(2, 1, radius=.4, mass=130, drag=3, position=(1.5, 0, 1), color=INK))[:2 if second_body else 1]
    emitters = (
        SimEmitter(1, seed=11, count=60, running_us=2_000_000, life_min_us=1_000_000, life_max_us=1_000_000,
                   position=(0, 3, 0), extent=(6, 0, 6), velocity=(0, -8, 0), gravity=(0, -9.81, 0), size_min=.05,
                   size_max=.08, collision=True, wets=True, colliders=(1,), contact=lib.ARGAND_SIM_CONTACT_SPLASH,
                   alpha=1, trail_us=60000, color=INK, sampling=GlyphStyle.BRAILLE),
        SimEmitter(2, seed=12, count=20, running_us=2_000_000, life_min_us=4_000_000, life_max_us=4_000_000,
                   position=(7, 6, 0), extent=(3, 0, 4), velocity=(0, -6, 0), gravity=(0, -2, 0), size_min=.3,
                   size_max=.5, collision=True, deposit=True, colliders=(2,), contact=lib.ARGAND_SIM_CONTACT_REST,
                   motion=1, flutter_hz=1.4, flutter=.5, alpha=.95, color=GOLD, sampling=GlyphStyle.BRAILLE),
        SimEmitter(3, seed=13, rate=20, running_us=3_000_000, life_min_us=2_000_000, life_max_us=2_000_000,
                   shape=lib.ARGAND_SIM_SHAPE_ELLIPSOID, position=(-6, 4, -4), extent=(2, 1, 2), velocity=(0, -3, 0),
                   gravity=(0, -6, 0), size_min=.2, size_max=.3, collision=True, floor=True, deposit=True,
                   contact=lib.ARGAND_SIM_CONTACT_REST, alpha=1, color=STONE, sampling=GlyphStyle.HALF_BLOCK))
    floor = SimFloor(enabled=True, visible=True, restitution=.18, friction=.65, settle_speed=.6, cell_size=3,
                     alpha=.15, deposits=DepositRules(max_individual=8, max_tiles=8,
                                                      overflow=DepositOverflow.MERGE_TO_TILE),
                     sampling=GlyphStyle.HALF_BLOCK, line_color=(84, 123, 119, 255), matte_color=(55, 66, 56, 255))
    flow = SimFlow(1, stages=((200_000, 400_000),), rates=((0, 1), (1_000_000, 3)),
                   method=lib.ARGAND_FLOW_STEP_EXPONENTIAL)
    return SimulationOptions(background=(8, 19, 34, 255), sampling=GlyphStyle.BRAILLE,
                             mesh_sampling=GlyphStyle.HALF_BLOCK, camera=SimCamera((0, 10, 16), pitch=-30, fov=60),
                             floor=floor, triangles=tuple(triangles), surfaces=surfaces, flows=(flow,), bodies=bodies,
                             emitters=emitters)


def basin():
    """A basin filling through a late sink."""
    triangles = (SimTriangle(((-4, 0, -3), (-4, 0, 3), (4, 0, -3)), STONE, 1, 1),
                 SimTriangle(((4, 0, -3), (-4, 0, 3), (4, 0, 3)), STONE, 1, 1))
    flow = SimFlow(1, stages=((200_000, 400_000),), rates=((0, 1), (1_000_000, 3)),
                   method=lib.ARGAND_FLOW_STEP_EXPONENTIAL)
    return SimulationOptions(background=(16, 24, 32, 255), sampling=GlyphStyle.BRAILLE,
                             camera=SimCamera((0, 8, 8), pitch=-45, span=12, orthographic=True),
                             triangles=triangles, surfaces=(SimSurface(1, darkening=.6),), flows=(flow,),
                             sinks=(SimSink(1, 1, .8, 3, 1_500_000, 500_000),))


def cells(tree, area):
    frame = tree.frame
    x0, y0, columns, rows = area
    return [(frame.cell((x0 + x, y0 + y)).glyph, frame.cell((x0 + x, y0 + y)).foreground[:3],
             frame.cell((x0 + x, y0 + y)).background[:3]) for y in range(rows) for x in range(columns)]


def alone(options, now, size=(40, 16)):
    with Tree() as tree:
        tree.mount_simulation_view(SimulationViewOptions(options))
        publish(tree, *size, now=now)
        return cells(tree, (0, 0, *size))


class SimulationViewTests(unittest.TestCase):
    def test_two_views_in_one_tree_each_equal_to_itself_alone(self):
        a, b = pond(True), basin()
        alone_a, alone_b = alone(a, 2_500_000), alone(b, 2_500_000)
        self.assertNotEqual(alone_a, alone_b)
        for pieces in (1, 2):
            with Tree() as tree:
                row = tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_ROW)
                slots = [tree.mount_box(parent=row, kind=lib.ARGAND_BOX_LAYOUT_STACK, fallback=((40, 40), (16, 16), False, False))
                         for _ in range(2)]
                va = tree.mount_simulation_view(SimulationViewOptions(a), parent=slots[0])
                vb = tree.mount_simulation_view(SimulationViewOptions(b), parent=slots[1])
                if pieces == 2:
                    for t in range(0, 2_500_000, 370_000):
                        publish(tree, 80, 16, now=t)
                publish(tree, 80, 16, now=2_500_000)
                self.assertEqual(cells(tree, (0, 0, 40, 16)), alone_a)
                self.assertEqual(cells(tree, (40, 0, 40, 16)), alone_b)
                self.assertEqual(tree.simulation_clock(va), (300, 2_500_000))
                self.assertEqual(tree.simulation_particle_count(vb), 0)
                self.assertGreater(tree.simulation_particle_count(va), 0)
                self.assertGreater(tree.simulation_triangle_count(va), 32)

    def test_deposits_capture_restore_and_redefinition(self):
        options = pond()
        with Tree() as tree:
            node = tree.mount_simulation_view(SimulationViewOptions(options))
            publish(tree, 40, 16, now=3_000_000)
            deposits = tree.simulation_deposits(node)
            held, tiles = deposits.count(2)
            self.assertGreater(held + tiles, 0)
            state = tree.capture_simulation(node)
            particles = tree.simulation_particle_count(node)
            publish(tree, 40, 16, now=4_000_000)
            self.assertNotEqual(tree.capture_simulation(node), state)
            tree.restore_simulation(node, state)
            self.assertEqual(tree.capture_simulation(node), state)
            self.assertEqual(tree.simulation_particle_count(node), particles)
            with self.assertRaises(NativeError):
                tree.restore_simulation(node, state[:-3])

            # Redefining by id keeps the running state of what remains; a sink made in the past is refused.
            tree.set_simulation_view(node, SimulationViewOptions(replace(options, background=(1, 2, 3, 255))))
            self.assertEqual(tree.capture_simulation(node), state)
            with self.assertRaises(NativeError) as past:
                tree.set_simulation_view(node, SimulationViewOptions(replace(options, sinks=(SimSink(1, 1, .5, 1, 0, 1),))))
            self.assertEqual(past.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
            tree.set_simulation_view_at(node, SimulationViewOptions(replace(options, background=(9, 9, 9, 255))), 3_500_000)
            publish(tree, 40, 16, now=5_000_000)
            tree.remove(node)
            self.assertEqual(tree._retained, {})

    def test_limits_are_settings(self):
        with Tree() as tree:
            with self.assertRaises(NativeError) as past:
                tree.mount_simulation_view(SimulationViewOptions(SimulationOptions(particle_capacity=9000)))
            self.assertEqual(past.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
            node = tree.mount_simulation_view(SimulationViewOptions(SimulationOptions(
                particle_capacity=9000, deposit_capacity=5000, limits={"max_particles": 9000, "max_deposits": 5000})))
            self.assertEqual(tree.simulation_deposits(node).capacity, (5000, 256))
            tree.remove(node)
            bodies = tuple(SimBody(i + 1, 0) for i in range(65))
            with self.assertRaises(NativeError) as past:
                tree.mount_simulation_view(SimulationViewOptions(SimulationOptions(bodies=bodies)))
            self.assertEqual(past.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
            node = tree.mount_simulation_view(SimulationViewOptions(SimulationOptions(bodies=bodies, limits={"max_bodies": 65})))
            publish(tree, 8, 4, now=100_000)
            tree.remove(node)

    def test_escape_hatch_and_zero_record(self):
        seen = []

        def fill(native, keep):
            seen.append(native.steps_per_second)
            native.steps_per_second = 60

        with Tree() as tree:
            node = tree.mount_simulation_view(SimulationViewOptions(SimulationOptions(fill=fill)))
            publish(tree, 8, 4, now=1_000_000)
            self.assertEqual((seen, tree.simulation_clock(node)), ([0], (60, 1_000_000)))
            self.assertEqual(tree.simulation_particle_count(node), 0)

    def test_scheduled_definition_keeps_active_and_pending_painters_alive(self):
        painters, rendered = {}, []

        def options(name):
            def fill(native, keep):
                @ffi.callback("ArgandResult(void *, const ArgandSimulation *, ArgandLayerRaster *, const ArgandLayerCamera *, ArgandTimeUs)")
                def particles(user, simulation, raster, camera, now):
                    rendered.append((name, now))
                    return lib.ARGAND_RESULT_OK

                painters[name] = ref(particles)
                native.painters.particles = particles
                keep.append(particles)

            return SimulationViewOptions(SimulationOptions(fill=fill))

        with Tree() as tree:
            node = tree.mount_simulation_view(options("original"))
            tree.set_simulation_view_at(node, options("first pending"), 1_000_000)
            self.assertIsNotNone(painters["original"]())
            self.assertIsNotNone(painters["first pending"]())
            publish(tree, 8, 4, now=500_000)
            self.assertEqual(rendered[-1], ("original", 500_000))

            tree.set_simulation_view(node, options("immediate"))
            collect()
            self.assertIsNone(painters["original"]())
            self.assertIsNotNone(painters["first pending"]())
            tree.set_simulation_view_at(node, options("replacement"), 1_000_000)
            collect()
            self.assertIsNone(painters["first pending"]())
            publish(tree, 8, 4, now=750_000)
            self.assertEqual(rendered[-1], ("immediate", 750_000))
            publish(tree, 8, 4, now=1_000_000)
            self.assertEqual(rendered[-1], ("replacement", 1_000_000))

            tree.set_simulation_view_at(node, options("second pending"), 2_000_000)
            collect()
            self.assertIsNone(painters["immediate"]())
            self.assertIsNotNone(painters["replacement"]())
            tree.set_simulation_view_at(node, options("final"), 1_000_000)
            collect()
            self.assertIsNone(painters["replacement"]())
            self.assertIsNone(painters["second pending"]())
            publish(tree, 8, 4, now=2_000_000)
            self.assertEqual(rendered[-1], ("final", 2_000_000))
            tree.remove(node)
            collect()
            self.assertIsNone(painters["final"]())


class SimulationSceneTests(unittest.TestCase):
    def test_the_scene_vocabulary_includes_the_simulation_view(self):
        from argand.scene import Scene
        with Scene() as scene:
            self.assertTrue(scene.has_op("simulation-view"))
