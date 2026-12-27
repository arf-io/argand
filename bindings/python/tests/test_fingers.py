"""Gestures of the fingers on a component, after tests/consumer/fingers.c."""

import unittest
from math import isclose

from argand import Component, Tree
from argand._base import NativeError
from argand.fingers import Fingers, FingersOptions
from argand.input import Input
from argand.raw import lib

DOWN, MOVE, UP = lib.ARGAND_EVENT_POINTER_DOWN, lib.ARGAND_EVENT_POINTER_MOVE, lib.ARGAND_EVENT_POINTER_UP
PRIMARY = lib.ARGAND_BUTTON_PRIMARY


class Touched(Component):
    def __init__(self, options=FingersOptions()):
        self.fingers = Fingers(options)
        self.reports, self.pointers = [], []
        self.long_presses = 0

    def measure(self, context, constraints):
        return (40, 10)

    def event(self, event):
        if event.phase != lib.ARGAND_EVENT_TARGET:
            return
        self.pointers.append(event.pointer)
        if event.kind == DOWN:
            event.take_capture()
        self.reports.append(self.fingers.event(event))
        event.wake_at(self.reports[-1].next)

    def update(self, info):
        report = self.fingers.tick(info.now)
        self.long_presses += report.long_press
        return lib.ARGAND_INVALIDATE_NONE, report.next


def touch(tree, at, kind, finger, x):
    tree.dispatch(at, Input.pointer(kind, finger, (x, 5), button=0 if kind == MOVE else PRIMARY,
                                    pressed=0 if kind == UP else PRIMARY, device=lib.ARGAND_POINTER_FINGER, pressure=0.5,
                                    way=(0.25 if kind == DOWN else 0, 0)))


class FingersTest(unittest.TestCase):
    def test_two_fingers(self):
        part = Touched()
        with Tree() as tree:
            tree.mount(part)
            tree.publish(40, 10)
            touch(tree, 1, DOWN, 1, 10)
            touch(tree, 2, DOWN, 2, 20)
            touch(tree, 3, MOVE, 2, 30)
            touch(tree, 4, UP, 1, 10)
            touch(tree, 5, UP, 2, 30)
        moved = part.reports[2]
        self.assertTrue(isclose(moved.pinch, 2), moved)
        self.assertEqual((moved.count, moved.pan, moved.turn), (2, (5, 0), 0))
        self.assertEqual([report.pan for report in part.reports if report is not moved], [(0, 0)] * 4)
        self.assertFalse(any(report.long_press or report.swipe for report in part.reports))
        pointer = part.pointers[1]
        self.assertEqual((pointer.id, pointer.position, pointer.device, pointer.pressure, pointer.way),
                         (2, (20, 5), lib.ARGAND_POINTER_FINGER, 0.5, (0.25, 0)))

    def test_one_finger(self):
        part = Touched()
        with Tree() as tree:
            tree.mount(part)
            tree.publish(40, 10)
            touch(tree, 1_000_000, DOWN, 1, 5)
            self.assertEqual(part.reports[-1].next, 1_500_000)
            self.assertFalse(part.fingers.tick(1_499_999).long_press)
            self.assertTrue(part.fingers.tick(1_500_000).long_press)
            touch(tree, 1_600_000, UP, 1, 5)
            touch(tree, 2_000_000, DOWN, 2, 5)
            touch(tree, 2_100_000, UP, 2, 30)
            self.assertEqual(part.reports[-1].swipe, lib.ARGAND_SWIPE_RIGHT)

    def test_a_long_press_wakes_the_component(self):
        part = Touched()
        with Tree() as tree:
            tree.mount(part)
            tree.publish(40, 10)
            tree.tick(1)
            self.assertIsNone(tree.next_update)
            touch(tree, 1_000_000, DOWN, 1, 5)
            self.assertEqual(tree.next_update, 1_500_000)
            tree.tick(1_499_999)
            self.assertEqual(part.long_presses, 0)
            tree.tick(1_500_000)
            self.assertEqual((part.long_presses, tree.next_update), (1, None))

    def test_options(self):
        part = Touched(FingersOptions(no_pinch=True, no_long_press=True))
        with Tree() as tree:
            tree.mount(part)
            tree.publish(40, 10)
            touch(tree, 1, DOWN, 1, 10)
            self.assertIsNone(part.reports[-1].next)
            touch(tree, 2, DOWN, 2, 20)
            touch(tree, 3, MOVE, 2, 30)
        self.assertEqual((part.reports[2].pinch, part.reports[2].pan), (1, (5, 0)))
        part.fingers.options = FingersOptions(swipe_rows=-1)
        with self.assertRaises(NativeError):
            part.fingers.tick(1)


if __name__ == "__main__":
    unittest.main()
