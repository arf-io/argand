"""The deposit store, after tests/consumer/deposits.c."""

import math
import unittest
from dataclasses import replace

from argand import NativeError
from argand.deposit import (Deposit, DepositOutcome, DepositOverflow, DepositRules, Deposits, DepositShape, MAX,
                              SURFACES, fade)
from argand.raw import lib

TRIANGLE = DepositShape(((0, 0, 0), (1, 0, 0), (0, 0, 1)), (1, 2, 3, 255))


class DepositTests(unittest.TestCase):
    def test_caps_merging_retention_and_refusals(self):
        rules = DepositRules(max_individual=1, max_tiles=1, overflow=DepositOverflow.MERGE_TO_TILE,
                             retention_us=1000, fade_us=400)
        with Deposits(4, 2) as store:
            self.assertEqual(store.capacity, (4, 2))
            store.set_rules(1, rules)
            self.assertEqual(store.rules(1), rules)
            leaf = Deposit(surface=1, id=1, group=7, kind=9, normal=(0, 1, 0))
            self.assertEqual(store.add(leaf, 10, TRIANGLE), (DepositOutcome.STORED, 0))
            leaf = replace(leaf, id=2)
            self.assertEqual(store.add(leaf, 20, TRIANGLE), (DepositOutcome.TILED, 0))
            self.assertEqual(store.add(leaf, 30, TRIANGLE), (DepositOutcome.MERGED, 0))
            for other in (replace(leaf, kind=3), replace(leaf, normal=(0, 0, 1)), replace(leaf, key=(5, 0, 0, 0))):
                self.assertEqual(store.add(other, 40, TRIANGLE)[0], DepositOutcome.REJECTED)
            tile = store.tile(0)
            self.assertEqual((tile.count, tile.mass, tile.at_us, tile.opened_us, tile.group), (2, 2, 30, 20, 7))
            self.assertEqual((len(tile.shape.vertices), tile.shape.color[2], tile.first.id, tile.first.at_us),
                             (3, 3, 2, 20))
            self.assertEqual(store.count(1), (1, 1))
            self.assertTrue(math.isclose(fade(rules, 10, 710), .75, abs_tol=1e-15))
            self.assertEqual(fade(rules, 10, 1010), 0)
            self.assertEqual(fade(DepositRules(retention_us=1000), 10, 1009), 1)

            store.advance(1010)                                # retention runs from each entry's own clock
            self.assertIsNone(store.get(0))
            self.assertIsNotNone(store.tile(0))
            store.advance(1030)
            self.assertIsNone(store.tile(0))
            self.assertEqual(store.add(replace(leaf, surface=2), 40, TRIANGLE)[0], DepositOutcome.REJECTED)

            with self.assertRaises(NativeError):
                store.set_rules(SURFACES, rules)
            with self.assertRaises(NativeError):
                store.set_rules(1, replace(rules, overflow=7))
            with self.assertRaises(NativeError):
                store.add(replace(leaf, position=(math.nan, 0, 0)), 40, TRIANGLE)
            with self.assertRaises(NativeError):
                store.add(leaf, 40, DepositShape(((0, 0, 0), (1, 0, 0))))
            with self.assertRaises(NativeError) as range_error:
                store.get(4)
            self.assertEqual(range_error.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
        with self.assertRaises(NativeError) as too_big:
            Deposits(MAX + 1)
        self.assertEqual(too_big.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)

    def test_slots_reuse_take_and_copy(self):
        rules = DepositRules(max_individual=3, max_tiles=1)
        with Deposits(4, 2) as store, Deposits(4, 2) as other:
            store.set_rules(1, rules)
            slots = [store.add(Deposit(surface=1, id=i), 5)[1] for i in range(3)]
            self.assertEqual(slots, [0, 1, 2])
            store.remove(1)
            self.assertEqual(store.add(Deposit(surface=1, id=9), 6)[1], 1)       # the lowest free slot
            store.copy_to(other)
            self.assertEqual((other.get(1).id, other.rules(1).max_individual), (9, 3))
            with self.assertRaises(NativeError):
                store.copy_to(Deposits(8, 2))
            with self.assertRaises(NativeError):
                store.take(0, 1)                                                 # slot 0 is a deposit, not a tile


class PinTests(unittest.TestCase):
    def test_a_store_an_emitter_steps_into_refuses_to_close(self):
        from argand.particle import EmitterOptions, ParticleEmitter, ParticleProgram
        store = Deposits(4, 2)
        emitter = ParticleEmitter(EmitterOptions(rate=100), ParticleProgram(lambda ordinal: None, lambda *a: None), store)
        with self.assertRaises(RuntimeError):
            store.close()
        emitter.close()
        store.close()
