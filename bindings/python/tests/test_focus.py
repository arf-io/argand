"""Tab through what a component draws, after tests/consumer/focus_stops.c."""

import unittest

from argand import CallError, Component, Input, NativeError, Tree
from argand.focus import (FocusMark, FocusOptions, FocusReveal, FocusStop, KeyHint, StopKind, TabUse, finger_cells, focus_mark,
                          key_hints)
from argand.raw import lib

TAB, ENTER, SHIFT = lib.ARGAND_KEY_TAB, lib.ARGAND_KEY_ENTER, lib.ARGAND_MOD_SHIFT


class Buttons(Component):
    """Buttons in a row, one in each section; what Tab asks for is shown later."""

    def __init__(self):
        self.shown, self.pressed, self.kind = 2, [], StopKind.CLICK

    def measure(self, context, limits):
        return 20, 2

    def paint(self, context, assigned):
        for section in range(self.shown):
            context.stop(FocusStop((section * 6, 0, 4, 1), 7, section, section, self.kind))

    def event(self, event):
        if event.kind == lib.ARGAND_EVENT_POINTER_DOWN:
            self.pressed.append(event.local_position[0])
            event.consume()


class FocusTests(unittest.TestCase):
    def setUp(self):
        self.tree, self.now, self.buttons = Tree(), 0, Buttons()
        self.addCleanup(self.tree.close)
        self.node = self.tree.mount(self.buttons, focusable=True, hit_testable=True)
        self.tree.publish(20, 2)

    def press(self, key, modifiers=0):
        self.now += 1000
        used = self.tree.dispatch(self.now, Input.key(key, modifiers=modifiers), traverse_focus=True).consumed
        self.tree.publish(20, 2)
        return used

    def at(self):
        found = self.tree.focus_stop
        if found is None:
            return None
        self.assertEqual(found[0], self.node)
        self.assertEqual((found[1].id, found[1].kind), (7, StopKind.CLICK))
        return found[1].data

    def test_tab_goes_from_button_to_button_and_enter_presses(self):
        asked = []

        def reveal(what):
            more = not what.reverse and what.at == 1 and self.buttons.shown == 2
            if more and not what.asking:
                asked.append(what)
            return 2 if more else None

        self.tree.set_focus_reveal(self.node, reveal)
        self.tree.focus_options = FocusOptions(leaves=True)
        self.assertEqual(self.tree.focus_options, FocusOptions(leaves=True))
        self.tree.focus_outside()
        self.assertIsNone(self.at())
        self.assertTrue(self.press(TAB))
        self.assertEqual(self.at(), 0)
        self.assertTrue(self.tree.focus_by_key)
        self.assertTrue(self.press(TAB))
        self.assertTrue(self.press(ENTER))
        self.assertEqual(len(self.buttons.pressed), 1)
        self.assertIn(self.buttons.pressed[0], range(6, 10))
        self.assertFalse(self.tree.tab_leaves())
        self.assertEqual(asked, [])
        self.assertTrue(self.press(TAB))
        self.assertEqual(asked, [FocusReveal(1, False, False)])
        self.buttons.shown = 3
        self.tree.invalidate(self.node, lib.ARGAND_INVALIDATE_PAINT)
        self.tree.publish(20, 2)
        self.assertEqual(self.at(), 2)
        self.assertTrue(self.tree.tab_leaves())
        self.assertFalse(self.press(TAB))
        self.assertIsNone(self.at())
        self.assertTrue(self.press(TAB, SHIFT))
        self.assertEqual(self.at(), 2)
        self.tree.set_focus_reveal(self.node, None)

    def test_a_revealer_that_raises_is_told(self):
        self.tree.set_focus_reveal(self.node, lambda _: 1 // 0)
        self.press_until_error()

    def press_until_error(self):
        with self.assertRaises(Exception) as caught:
            for _ in range(4):
                self.press(TAB)
        cause = caught.exception
        calls = cause.callbacks if isinstance(cause, CallError) else cause.cause.callbacks
        self.assertIsInstance(calls[0].cause, ZeroDivisionError)

    def test_a_node_says_what_it_does_with_tab(self):
        self.assertEqual(self.tree.tab(self.node), TabUse.AUTOMATIC)
        self.tree.set_tab(self.node, TabUse.PASSED)
        self.assertEqual(self.tree.tab(self.node), TabUse.PASSED)
        with self.assertRaises(NativeError):
            self.tree.set_tab(self.node, 99)
        with self.assertRaises(NativeError):
            self.tree.focus_options = FocusOptions(mark=99)

    def test_the_calm_mark_is_in_the_programs_accent(self):
        self.tree.focus_options = FocusOptions(mark=focus_mark("calm"), accent=(200, 220, 120, 255), ascii=True)
        self.assertEqual(self.tree.focus_options,
                         FocusOptions(mark=FocusMark.AUTOMATIC, accent=(200, 220, 120, 255), ascii=True))
        self.assertEqual(focus_mark("strong"), FocusMark.EDGE)

    def test_an_unknown_kind_is_refused(self):
        self.buttons.kind = 99
        self.tree.invalidate(self.node, lib.ARGAND_INVALIDATE_PAINT)
        with self.assertRaises(CallError) as caught:
            self.tree.publish(20, 2)
        self.assertIsInstance(caught.exception.callbacks[0].cause, NativeError)

    def test_a_mark_has_a_name(self):
        self.assertEqual(focus_mark("edge"), FocusMark.EDGE)
        with self.assertRaises(NativeError):
            focus_mark("bold")


class Presses(Component):
    """Presses a key when it is clicked, as a screen within a component does."""

    def measure(self, context, limits):
        return 20, 3

    def event(self, event):
        if event.kind == lib.ARGAND_EVENT_POINTER_DOWN:
            event.press_key("x", modifiers=lib.ARGAND_MOD_CONTROL)
            event.consume()


class KeyHintTests(unittest.TestCase):
    def setUp(self):
        self.tree, self.now = Tree(), 0
        self.addCleanup(self.tree.close)

    def send(self, value):
        self.now += 1000
        self.tree.dispatch(self.now, value, traverse_focus=True)
        self.tree.publish(20, 3)

    def click(self, x, y):
        for kind, pressed in ((lib.ARGAND_EVENT_POINTER_DOWN, 1), (lib.ARGAND_EVENT_POINTER_UP, 0)):
            self.send(Input.pointer(kind, 1, (x, y), button=lib.ARGAND_BUTTON_PRIMARY, pressed=pressed))

    def pressed(self):
        key = self.tree.take_pressed_key()
        return key and (chr(key._data["key"]), key._data["modifiers"], key._key_text)

    def test_a_line_of_hints_is_read(self):
        line = "\u2190 back   ctrl+s save   1-9 colour"
        self.assertEqual(key_hints(line), [KeyHint(0, 6, lib.ARGAND_KEY_LEFT), KeyHint(9, 20, ord("s"), lib.ARGAND_MOD_CONTROL),
                                           KeyHint(23, 33, ord("1"), 0, 8)])
        self.assertEqual(key_hints("only words"), [])
        self.assertEqual(KeyHint(0, 6, ord("n")).stop((2, 1, 6, 1), 4), FocusStop((2, 1, 6, 1), 0, ord("n"), 4, StopKind.KEY))
        with self.assertRaises(NativeError):
            key_hints(b"\xff")

    def test_each_hint_of_a_label_can_be_pressed(self):
        node = self.tree.mount_label("n next   1-9 it", keys=True)
        self.tree.publish(20, 3)
        self.assertIsNone(self.pressed())
        self.click(1, 0)
        self.assertEqual(self.pressed(), ("n", 0, b"n"))
        self.assertIsNone(self.pressed())
        for digit in "12":
            self.click(10, 0)
            self.assertEqual(self.pressed(), (digit, 0, digit.encode()))
        self.send(Input.key(TAB))
        self.send(Input.key(ENTER))
        self.assertEqual(self.pressed()[0], "n")
        self.assertEqual(self.tree.stop_at((1, 0)), (node, FocusStop((0, 0, 6, 1), 0, ord("n"), 0, StopKind.KEY)))
        self.assertIsNone(self.tree.stop_at((7, 0)))
        self.tree.set_label(node, "n next")
        self.tree.publish(20, 3)
        self.assertEqual(self.tree.stop_at((1, 0)), (node, None))       # Only text again, that says no stops.

    def test_a_finger_has_more_of_a_hint(self):
        self.tree.mount_label("q", keys=True)
        self.tree.publish(20, 3)
        self.assertEqual(finger_cells((9, 18)), (5, 3))
        self.click(4, 2)
        self.assertIsNone(self.pressed())
        self.tree.finger_size = finger_cells((9, 18))
        self.assertEqual(self.tree.finger_size, (5, 3))
        self.click(4, 2)
        self.assertEqual(self.pressed()[0], "q")
        self.tree.finger_size = (0, 0)
        self.click(4, 2)
        self.assertIsNone(self.pressed())
        with self.assertRaises(NativeError):
            self.tree.finger_size = (1000, 3)

    def test_a_component_presses_a_key(self):
        self.tree.mount(Presses(), focusable=True, hit_testable=True)
        self.tree.publish(20, 3)
        self.click(1, 1)
        self.assertEqual(self.pressed()[:2], ("x", lib.ARGAND_MOD_CONTROL))


if __name__ == "__main__":
    unittest.main()
