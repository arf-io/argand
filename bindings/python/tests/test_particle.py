"""Particle emitters and programs, after tests/consumer/particles.c, particle_program.c and particle_tiles.c."""

import unittest

from argand import CallError, NativeError
from argand.deposit import DepositOverflow, DepositRules, Deposits
from argand.particle import EmitterOptions, ParticleEmitter, ParticleProgram


class AnalyticTests(unittest.TestCase):
    def test_seeded_births_samples_and_deadlines(self):
        options = EmitterOptions(seed=7, period_us=100, births_per_tick=2, capacity=8, lifetime_min_us=250,
                                 lifetime_max_us=250, origin=((1, 2), (1, 2)), velocity=((10, 0), (10, 0)),
                                 acceleration=(0, 4))
        with ParticleEmitter(options) as emitter:
            samples = emitter.sample(150)
            self.assertEqual([s.id for s in samples], [0, 1, 2, 3][:len(samples)])
            self.assertTrue(samples)
            first = emitter.particle(samples[0].id, 150)
            self.assertEqual(first.id, samples[0].id)
            self.assertEqual(first.position, samples[0].position)
            self.assertIsNone(emitter.particle(0, 10_000))
            self.assertIsNotNone(emitter.deadline(150))
            self.assertEqual(ParticleEmitter(options).sample(150), samples)       # same seed, same particles
        with self.assertRaises(ReferenceError):
            emitter.sample(0)
        with self.assertRaises(NativeError):
            ParticleEmitter(EmitterOptions(capacity=0))


class SteppedTests(unittest.TestCase):
    def test_program_births_integration_and_failures(self):
        calls = {"spawn": 0, "integrate": 0}

        def birth(ordinal):
            return ordinal * 10_000 if ordinal < 3 else None

        def spawn(state, step, now):
            calls["spawn"] += 1
            state.position[0] = float(state.ordinal)
            state.velocity[1] = 2.0
            state.life_steps = 5

        def integrate(state, step, now):
            calls["integrate"] += 1
            state.position[1] += state.velocity[1]
            return state.ordinal != 1

        options = EmitterOptions(capacity=4, rate=100, quantum=4, limit=1000)
        with ParticleEmitter(options, ParticleProgram(birth, spawn, integrate)) as emitter:
            emitter.advance(10_000)
            states = emitter.states()
            self.assertEqual([s.ordinal for s in states], [0])
            self.assertEqual(emitter.clock[0], 1)
            emitter.advance(20_000)
            live = {s.ordinal: s for s in emitter.states()}
            self.assertNotIn(1, live)                                  # ordinal 1 died when integrated
            self.assertEqual(live[0].position[0], 0.0)
            self.assertGreater(live[0].position[1], 0)
            emitter.advance(1_000_000)
            self.assertEqual(emitter.states(), [])
            self.assertTrue(emitter.clock[3])                          # the schedule is exhausted
            self.assertGreaterEqual(calls["spawn"], 3)
            emitter.advance(5)                                         # time only moves forward
            with self.assertRaises(NativeError):
                emitter.sample(0)                                      # a stepped emitter has no analytic schedule

        def explode(state, step, now):
            raise ValueError("spawn failed")

        with ParticleEmitter(options, ParticleProgram(birth, explode)) as emitter:
            with self.assertRaises(CallError) as failed:
                emitter.advance(10_000)
            self.assertEqual(failed.exception.callbacks[0].phase, "particle spawn")

    def test_settling_particles_become_tiles_and_are_reemitted(self):
        def birth(ordinal):
            return 0 if ordinal < 4 else None

        def spawn(state, step, now):
            state.position[0] = 1.0
            state.life_steps = 100

        def integrate(state, step, now):
            if step - state.born_step >= 1:
                state.settled = True
                return False
            return True

        rules = DepositRules(max_individual=1, max_tiles=2, overflow=DepositOverflow.MERGE_TO_TILE)
        with Deposits(8, 4) as store:
            store.set_rules(0, rules)
            options = EmitterOptions(capacity=8, rate=100, quantum=4, limit=1000)
            with ParticleEmitter(options, ParticleProgram(birth, spawn, integrate), store) as emitter:
                emitter.advance(30_000)
                held, tiles = store.count(0)
                self.assertEqual((held, tiles), (1, 1))
                self.assertEqual(store.tile(0).count, 3)
                emitter.reemit(0, 2)
                self.assertEqual(store.tile(0).count, 1)
                self.assertEqual(len(emitter.states()), 2)
                with self.assertRaises(NativeError):
                    emitter.reemit(0, 5)
