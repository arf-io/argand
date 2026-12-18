"""Status areas, after tests/consumer/stage.c and status_area.c."""

import unittest

from argand import CallError, NativeError, Tree
from argand.controls import PanelOptions
from argand.raw import lib
from argand.status import (StatusAction, StatusAreaOptions, StatusCoalesce, StatusMessage,
                             StatusMode, StatusState)
from support import glyphs, publish

WHITE = ((200, 200, 200, 255), 1.0)


def stage(tree, columns, rows):
    panel = tree.mount_panel(PanelOptions(fill=(10, 20, 30, 255)))
    return tree.mount_box(parent=panel, kind=lib.ARGAND_BOX_LAYOUT_STACK,
                          fallback=((columns, columns), (rows, rows), False, False))


class StatusAreaTests(unittest.TestCase):
    def test_a_posted_message_wakes_the_host_until_it_expires(self):
        with Tree() as tree:
            area = tree.mount_status_area(StatusAreaOptions(text=WHITE, fade_us=400_000), parent=stage(tree, 20, 3))
            publish(tree, 20, 3, now=0)
            self.assertIsNone(tree.next_update)
            message_id = tree.post_status(area, StatusMessage("leaving", mode=StatusMode.FADE, duration_us=1_000_000))
            publish(tree, 20, 3, now=0)
            now, wakes = 0, 0
            while tree.next_update is not None and wakes < 200:
                now = tree.next_update
                tree.tick(now)
                if tree.pending != lib.ARGAND_INVALIDATE_NONE:
                    tree.publish(20, 3)
                wakes += 1
                if 500_000 <= now < 520_000:
                    self.assertEqual(glyphs(tree, 0, 1), ["l"])
            record = tree.status_record(area, message_id)
            self.assertEqual(record.state, StatusState.EXPIRED)
            self.assertTrue(wakes > 10 and now >= 1_000_000)
            self.assertEqual(glyphs(tree, 0, 1), [""])

    def test_ink_callback_coalescing_actions_and_dismissal(self):
        asked = []

        def ink(message, cluster, cell, now, tint):
            asked.append((message, cluster, cell))
            return ((255 if cluster % 2 else 0, 0, 0, 255), 1.0)

        with Tree() as tree:
            area = tree.mount_status_area(StatusAreaOptions(text=WHITE, ink=ink), parent=stage(tree, 20, 3))
            first = tree.post_status(area, StatusMessage("abcd", key="k", coalesce=StatusCoalesce.COUNT))
            again = tree.post_status(area, StatusMessage("abcd", key="k", coalesce=StatusCoalesce.COUNT))
            publish(tree, 20, 3, now=0)
            self.assertEqual(first, again)
            self.assertEqual(tree.status_record(area, first).occurrences, 2)
            self.assertEqual(glyphs(tree, 0, 4), ["a", "b", "c", "d"])
            self.assertEqual([asked_cluster[1] for asked_cluster in asked][:4], [0, 1, 2, 3])
            self.assertEqual(tree.frame.cell((1, 0)).foreground[0], 255)

            important = tree.post_status(area, StatusMessage("hold", important=True,
                                                              actions=(StatusAction(7, "Ok", 2.5, dismiss=True),)))
            with self.assertRaises(NativeError):
                tree.post_status(area, StatusMessage("hold", id=important, important=True))
            tree.acknowledge_status(area, important)
            self.assertTrue(tree.status_record(area, important).acknowledged)
            tree.dismiss_status(area, first)
            self.assertEqual(tree.status_record(area, first).state, StatusState.DISMISSED)
            self.assertIsNone(tree.peek_status_event())
            # Past the area's limit of actions (4 unless raised) the library refuses.
            with self.assertRaises(NativeError) as refused:
                tree.post_status(area, StatusMessage("x", actions=(StatusAction(1, "a"),) * 5))
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
            tree.set_status_area(area, StatusAreaOptions(text=WHITE, ink=ink, max_actions=5))
            tree.post_status(area, StatusMessage("x", actions=tuple(StatusAction(i + 1, "a") for i in range(5))))

            def explode(message, cluster, cell, now, tint):
                raise ValueError("ink failed")

            tree.set_status_area(area, StatusAreaOptions(text=WHITE, ink=explode))
            tree.post_status(area, StatusMessage("zzz"))
            with self.assertRaises(CallError):
                publish(tree, 20, 3, now=1)
