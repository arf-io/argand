"""Paint hooks, after tests/consumer/skin.c."""

import unittest

from argand import CallError, Tree
from argand.controls import PanelOptions, RuleOptions
from argand.paint import PaintHook
from argand.raw import lib
from support import glyphs, publish

INK = ((113, 194, 188, 255), (17, 23, 30, 255))


class PaintHookTests(unittest.TestCase):
    def test_restyle_drop_layers_cadence_replace_and_failure(self):
        seen = {"glyphs": 0, "before": 0, "after": 0, "drop": False, "fail": False}

        def glyph(cell):
            seen["glyphs"] += 1
            if seen["fail"]:
                raise ValueError("glyph hook failed")
            if seen["drop"] and cell.lead[0] == 1:
                cell.keep = False
            red = (cell.lead[0] * 10 + cell.now) & 255
            cell.foreground = (red, *cell.foreground[1:])
            if cell.lead[0] + 1 == cell.assigned[0]:
                cell.glyph = "»"

        def before(paint, assigned):
            seen["before"] += 1
            paint.fill((0, 0, *assigned), (9, 9, 9, 255))

        def after(paint, assigned):
            seen["after"] += 1
            paint.glyph((0, 0), "*", 1, INK[0])

        with Tree() as tree:
            rule = tree.mount_rule(RuleOptions(color=INK))
            tree.set_paint_hook(rule, PaintHook(glyph=glyph))
            tree.tick(3)
            self.assertIsNone(tree.next_update)
            frame = publish(tree, 4, 1)
            self.assertEqual(seen["glyphs"], 4)
            self.assertEqual(glyphs(tree, 0, 4), ["─", "─", "─", "»"])
            self.assertEqual(frame.cell((2, 0)).foreground[0], 23)

            seen.update(glyphs=0, drop=True)
            tree.set_paint_hook(rule, PaintHook(glyph=glyph, before=before, after=after, repaint_us=100))
            self.assertEqual(tree.next_update, 3)
            tree.tick(3)
            self.assertEqual(tree.next_update, 103)
            frame = publish(tree, 4, 1)
            self.assertEqual((seen["before"], seen["after"], seen["glyphs"]), (1, 1, 4))
            self.assertEqual(glyphs(tree, 0, 4), ["*", "", "─", "»"])
            self.assertEqual(frame.cell((1, 0)).background[0], 9)
            self.assertEqual(tree.pending, lib.ARGAND_INVALIDATE_NONE)
            tree.tick(103)
            self.assertEqual(tree.pending, lib.ARGAND_INVALIDATE_PAINT)
            self.assertEqual(publish(tree, 4, 1).cell((2, 0)).foreground[0], 123)
            tree.tick(203, lib.ARGAND_MOTION_REDUCED)
            self.assertIsNone(tree.next_update)
            tree.tick(204)
            self.assertEqual(tree.next_update, 204)

            seen.update(glyphs=0, before=0, after=0)
            tree.set_paint_hook(rule, PaintHook(glyph=glyph, before=before, after=after, replace=True))
            publish(tree, 4, 1)
            self.assertEqual((seen["glyphs"], seen["before"], seen["after"]), (0, 1, 1))
            self.assertEqual(glyphs(tree, 0, 4), ["*", "", "", ""])

            seen["fail"] = True
            tree.set_paint_hook(rule, PaintHook(glyph=glyph, before=before, after=after))
            with self.assertRaises(CallError) as failed:
                tree.publish(4, 1)
            self.assertEqual(failed.exception.native.code, lib.ARGAND_RESULT_CALLBACK_FAILED)
            self.assertEqual(str(failed.exception.callbacks[0].cause), "glyph hook failed")
            self.assertEqual(failed.exception.callbacks[0].phase, "paint hook glyph")
            self.assertEqual(glyphs(tree, 0, 4), ["*", "", "", ""])

            tree.set_paint_hook(rule, None)
            self.assertIsNone(tree.next_update)
            publish(tree, 4, 1)
            self.assertEqual(glyphs(tree, 0, 4), ["─"] * 4)
            self.assertEqual(tree._retained[(rule.slot, rule.generation)], {})

    def test_text_glyphs_and_panel_fills(self):
        calls = {"glyphs": [], "fills": 0}

        def glyph(cell):
            calls["glyphs"].append(cell.glyph)
            if cell.glyph.isalpha():
                cell.glyph = cell.glyph.upper()
            if cell.glyph == "!":
                cell.lead = (2, cell.lead[1])
            cell.foreground = (cell.lead[0] * 20, 0, 0, 255)

        def fill(fill):
            calls["fills"] += 1
            fill.color = (0, 0, 77, 255)
            fill.bounds = (*fill.bounds[:2], fill.assigned[0] - 1, fill.bounds[3])

        hook = PaintHook(glyph=glyph, fill=fill)
        with Tree() as tree:
            panel = tree.mount_panel(PanelOptions(fill=(5, 5, 5, 255), padding=(0, 1, 0, 0)))
            label = tree.mount_label("ab c!", parent=panel)
            tree.set_paint_hook(label, hook)
            frame = publish(tree, 6, 2)
            self.assertGreaterEqual(len(calls["glyphs"]), 4)
            self.assertEqual(calls["glyphs"][:2], ["a", "b"])
            self.assertEqual(glyphs(tree, 1, 6), ["A", "B", "!", "C", "", ""])
            self.assertEqual((frame.cell((1, 1)).foreground[0], frame.cell((3, 1)).foreground[0]), (20, 60))

            calls.update(glyphs=[], fills=0)
            tree.set_paint_hook(label, None)
            tree.set_paint_hook(panel, hook)
            frame = publish(tree, 6, 2)
            self.assertEqual((calls["fills"], calls["glyphs"]), (1, []))
            self.assertEqual(frame.cell((0, 0)).background[2], 77)
            self.assertNotEqual(frame.cell((5, 0)).background[2], 77)
            self.assertEqual(glyphs(tree, 1, 6), ["a", "b", " ", "c", "!", ""])

    def test_blend_replaces_compositing_and_removal_releases_the_hook(self):
        blended = []

        def blend(cell):
            blended.append((cell.fill, cell.beneath_glyph))
            cell.glyph = "#"
            cell.foreground = (1, 2, 3, 255)
            cell.background = (4, 5, 6, 255)

        with Tree() as tree:
            rule = tree.mount_rule(RuleOptions(color=INK))
            tree.set_paint_hook(rule, PaintHook(blend=blend))
            frame = publish(tree, 3, 1)
            self.assertTrue(blended)
            cell = frame.cell((1, 0))
            self.assertEqual((cell.glyph, cell.foreground[:3], cell.background[:3]), ("#", (1, 2, 3), (4, 5, 6)))
            self.assertEqual(len(tree._retained), 1)
            tree.remove(rule)
            self.assertEqual(tree._retained, {})
            with self.assertRaises(Exception):
                tree.set_paint_hook(rule, PaintHook(blend=blend))


class ShadeAndOwnershipTests(unittest.TestCase):
    def test_paint_shade_in_a_hook_and_its_failure(self):
        def dim(sample):
            sample.out.background = (7, 7, 7, 255)

        def after(paint, assigned):
            paint.shade((0, 0, *assigned), dim)

        with Tree() as tree:
            rule = tree.mount_rule(RuleOptions(color=INK))
            tree.set_paint_hook(rule, PaintHook(after=after))
            frame = publish(tree, 4, 1)
            self.assertEqual(frame.cell((1, 0)).background[:3], (7, 7, 7))

            def broken(sample):
                raise ValueError("shade failed")

            tree.set_paint_hook(rule, PaintHook(after=lambda paint, assigned: paint.shade((0, 0, *assigned), broken)))
            with self.assertRaises(CallError) as failed:
                tree.publish(4, 1)
            outer = failed.exception.callbacks[0].cause
            self.assertIsInstance(outer, CallError)
            self.assertEqual(str(outer.callbacks[0].cause), "shade failed")

    def test_hooks_are_released_with_the_node_and_the_tree(self):
        import gc
        import weakref

        tree = Tree()
        rule = tree.mount_rule(RuleOptions(color=INK))
        tree.set_paint_hook(rule, PaintHook(glyph=lambda cell: None))
        hooks = next(item for item in tree._retained[(rule.slot, rule.generation)]["paint_hook"]
                     if type(item).__name__ == "Hooks")
        reference = weakref.ref(hooks)
        del hooks
        gc.collect()
        self.assertIsNotNone(reference())
        tree.remove(rule)
        gc.collect()
        self.assertIsNone(reference())
        other = tree.mount_rule(RuleOptions(color=INK))
        tree.set_paint_hook(other, PaintHook(glyph=lambda cell: None))
        tree.set_post_process(lambda frame, now, motion: None)
        tree.close()
        self.assertEqual((tree._retained, tree._tree_retained, tree._mounts), ({}, {}, {}))


class ShadeHelperTests(unittest.TestCase):
    def test_tint_reports_a_failing_rule_instead_of_swallowing_it(self):
        from argand.mix import GlyphInk, MixRules
        from argand.shade import ShadeCell
        cell = ShadeCell("a", 1, (200, 200, 200, 255), (10, 10, 10, 255))
        calls = []
        rules = MixRules(classify=lambda text: calls.append(text) or GlyphInk(1.0, True, False))
        self.assertEqual(cell.tint((255, 0, 0, 255), .5, flatten=True, rules=rules).background[0] > 10, True)
        self.assertTrue(calls)

        def broken(text):
            raise ValueError("rule failed")

        with self.assertRaises(CallError) as failed:
            cell.tint((255, 0, 0, 255), .5, flatten=True, rules=MixRules(classify=broken))
        self.assertEqual(str(failed.exception.callbacks[0].cause), "rule failed")
        with self.assertRaises(CallError):
            cell.with_glyph("b", (1, 2, 3, 255), .5, rules=MixRules(classify=broken))
