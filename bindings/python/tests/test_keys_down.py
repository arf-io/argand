"""The keys that are down, after tests/consumer/keys_down.c."""

import unittest

from argand import Component, Tree
from argand.input import Input
from argand.keys_down import HeldKey, KeyHold
from argand.raw import lib

PRESS, RELEASE = lib.ARGAND_KEY_PRESS, lib.ARGAND_KEY_RELEASE


class Listener(Component):
    def __init__(self):
        self.heard = []
        self.updated = ()

    def measure(self, context, constraints):
        return (1, 1)

    def update(self, info):
        self.updated = info.keys
        return lib.ARGAND_INVALIDATE_NONE, None

    def event(self, event):
        if event.kind == lib.ARGAND_EVENT_KEY and event.phase == lib.ARGAND_EVENT_TARGET:
            self.heard.append((chr(event.key[0]), chr(event.key_place), event.key[2], len(event.keys_down)))


class KeysDownTest(unittest.TestCase):
    def test_keys_down(self):
        hears = Listener()
        with Tree() as tree:
            node = tree.mount(hears, focusable=True)
            tree.publish(4, 1)
            tree.set_focus(node)
            tree.dispatch(1, Input.key("x"))
            self.assertEqual((len(tree.keys_down), tree.key_releases), (0, False))
            tree.key_releases = True
            self.assertTrue(tree.key_releases)
            hears.heard.clear()
            tree.dispatch(2, Input.key("z", place="w"))     # A French keyboard: Z is where W is.
            tree.dispatch(3, Input.key("d", place="d"))
            down = tree.keys_down
            self.assertEqual(down, (HeldKey(ord("z"), ord("w"), 2), HeldKey(ord("d"), ord("d"), 3)))
            self.assertTrue(down.has("z") and down.has_place("w"))
            self.assertFalse(down.has("w") or down.has_place("z"))
            tree.tick(4)
            self.assertEqual(len(hears.updated), 2)
            tree.dispatch(5, Input.key("Z", place="w", state=RELEASE))      # It types something else by now.
            tree.let_go_keys(6)
            self.assertEqual(tree.keys_down, ())
            self.assertEqual(hears.heard, [("z", "w", PRESS, 1), ("d", "d", PRESS, 2), ("z", "w", RELEASE, 1), ("d", "d", RELEASE, 0)])

    def test_keys_let_go_when_their_repeats_stop(self):
        with Tree() as tree:
            tree.set_focus(None)
            hold = KeyHold(repeats=True, first_us=500_000)
            tree.key_hold = hold
            self.assertEqual(tree.key_hold, hold)
            tree.dispatch(1_000_000, Input.key("a"))
            tree.tick(1_499_999)
            self.assertTrue(tree.keys_down.has_place("a"))
            tree.tick(1_500_000)
            self.assertEqual(len(tree.keys_down), 0)


if __name__ == "__main__":
    unittest.main()
