"""Toasts, after tests/consumer/toasts.c."""

import unittest

from argand import NativeError, Tree
from argand.input import Input
from argand.raw import lib
from support import publish


def press(tree, x, y):
    primary = lib.ARGAND_BUTTON_PRIMARY
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (x, y), button=primary, pressed=primary))
    tree.dispatch(0, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (x, y), button=primary))


def events(tree):
    found = []
    while tree.peek_intent() is not None:
        event = tree.peek_notification_event()
        if event is not None:
            found.append((event.dismissed, event.notification, event.action))
        tree.pop_intent()
    return found


class Toasts(unittest.TestCase):
    def test_stack_wait_and_configure(self):
        with Tree() as tree:
            node = tree.mount_toasts(gap=1, margin=1)
            tree.mount_label("under", parent=node)
            frame = publish(tree, 60, 24)
            self.assertEqual(frame.cell((0, 0)).glyph, "u")
            cards = [tree.post_toast(node, index + 1, title=title, columns=20,
                                     actions=((7, "Show"),) if index == 3 else ())
                     for index, title in enumerate(("One", "Two", "Three", "Four"))]
            publish(tree, 60, 24)
            self.assertEqual(tree.toasts(node), (3, 1))
            # The newest card is lowest; its action row is second from its bottom, Dismiss is last.
            x, y, _, rows = tree.geometry(cards[3]).bounds
            press(tree, x + 1, y + rows - 2)
            self.assertEqual(events(tree), [(False, 4, 7)])
            press(tree, x + 1, y + rows - 1)
            self.assertEqual(events(tree), [(True, 4, 0)])
            publish(tree, 60, 24)
            self.assertEqual(tree.toasts(node), (3, 0))
            last = tree.post_toast(node, 9, title="Brief", columns=20, lasts=1000)
            self.assertEqual(tree.toasts(node), (3, 1))
            tree.configure_toasts(node, corner=lib.ARGAND_TOASTS_TOP_START, shown=1)
            frame = publish(tree, 60, 24)
            self.assertEqual(tree.toasts(node), (1, 3))
            # The newest card at the top start: its title is drawn on the first rows.
            rows = ["".join(frame.cell((x, y)).glyph or " " for x in range(20)) for y in range(4)]
            self.assertTrue(any("Brief" in row for row in rows), rows)
            self.assertIsNotNone(last)
            with self.assertRaises(NativeError):
                tree.post_toast(node, 0, title="No id")
            with self.assertRaises(NativeError):
                tree.configure_toasts(node, corner=6)


if __name__ == "__main__":
    unittest.main()
