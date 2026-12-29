"""Fingers that scroll and zoom, after tests/consumer/finger_wheel.c."""

import unittest

from argand import Component, Tree
from argand._base import NativeError
from argand.fingers import FingerWheel
from argand.input import Input
from argand.raw import lib

DOWN, MOVE, UP = lib.ARGAND_EVENT_POINTER_DOWN, lib.ARGAND_EVENT_POINTER_MOVE, lib.ARGAND_EVENT_POINTER_UP
PRIMARY = lib.ARGAND_BUTTON_PRIMARY


class Scrolled(Component):
    yields = lib.ARGAND_PRESS_YIELDS

    def __init__(self):
        self.wheels, self.heard = [], []

    def measure(self, context, constraints):
        return (40, 10)

    def event(self, event):
        if event.phase != lib.ARGAND_EVENT_TARGET:
            return
        if event.kind == lib.ARGAND_EVENT_WHEEL:
            wheel = event.wheel
            self.wheels.append((wheel.dx, wheel.dy, bool(wheel.modifiers & lib.ARGAND_MOD_CONTROL), wheel.cells))
            return
        self.heard.append(event.kind)
        if event.kind == DOWN:
            event.take_capture(self.yields)

    def taken(self):
        out, self.wheels, self.heard = (self.wheels, self.heard), [], []
        return out


def touch(tree, kind, finger, x, y):
    tree.dispatch(1, Input.pointer(kind, finger, (x, y), button=0 if kind == MOVE else PRIMARY,
                                   pressed=0 if kind == UP else PRIMARY, device=lib.ARGAND_POINTER_FINGER))


def drag(tree):
    touch(tree, DOWN, 1, 5, 8)
    touch(tree, MOVE, 1, 5, 5)
    touch(tree, UP, 1, 5, 5)


class FingerWheelTest(unittest.TestCase):
    def test_every_choice_and_a_change_between_them(self):
        part = Scrolled()
        pressed, scrolled = [DOWN, MOVE, UP], [DOWN, lib.ARGAND_EVENT_POINTER_CANCEL]
        with Tree() as tree:
            tree.mount(part)
            tree.publish(40, 10)
            self.assertEqual(tree.finger_wheel, FingerWheel())
            drag(tree)
            self.assertEqual(part.taken(), ([], pressed))

            tree.finger_wheel = FingerWheel(lib.ARGAND_FINGER_SCROLL_ONE)
            self.assertEqual(tree.finger_wheel, FingerWheel(lib.ARGAND_FINGER_SCROLL_ONE))
            drag(tree)
            self.assertEqual(part.taken(), ([(0, 3, False, True)], scrolled))

            tree.finger_wheel = FingerWheel(lib.ARGAND_FINGER_SCROLL_TWO, pinch=True)
            drag(tree)
            self.assertEqual(part.taken(), ([], pressed))
            touch(tree, DOWN, 1, 10, 5)
            touch(tree, DOWN, 2, 20, 5)
            touch(tree, MOVE, 1, 5, 5)
            touch(tree, MOVE, 2, 25, 5)
            touch(tree, UP, 1, 5, 5)
            touch(tree, UP, 2, 25, 5)
            zooms = [wheel for wheel in part.taken()[0] if wheel[2]]
            self.assertEqual(zooms, [(0, -1, True, False)] * 3)

            tree.finger_wheel = FingerWheel()
            drag(tree)
            self.assertEqual(part.taken(), ([], pressed))

    def test_a_press_that_keeps_its_finger(self):
        part = Scrolled()
        part.yields = lib.ARGAND_PRESS_KEEPS
        with Tree() as tree:
            tree.mount(part)
            tree.publish(40, 10)
            tree.finger_wheel = FingerWheel(lib.ARGAND_FINGER_SCROLL_ONE)
            drag(tree)
        self.assertEqual(part.taken(), ([], [DOWN, MOVE, UP]))

    def test_what_is_refused(self):
        with Tree() as tree:
            with self.assertRaises(NativeError):
                tree.finger_wheel = FingerWheel(3)
            self.assertEqual(tree.finger_wheel, FingerWheel())


if __name__ == "__main__":
    unittest.main()
