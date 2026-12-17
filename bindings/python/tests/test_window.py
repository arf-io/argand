"""Window chrome and the modal stack, after tests/consumer/window_chrome.c and modal.c."""

import unittest
from dataclasses import replace

from argand import Component, Input, NativeError, Tree
from argand.controls import PanelOptions
from argand.raw import lib
from argand.skin import BorderGlyphs, BorderStyle
from argand.window import (ChromePlacement, ChromeSide, INTENT_MODAL_DISMISS, INTENT_WINDOW_CHROME, ModalLayer,
                             WindowAction, WindowChrome, WindowControl, chrome_hit, chrome_index, chrome_layout)
from support import glyphs, publish


def chrome(side):
    labels = ("Min", "Max", "Close")
    glyph = ("−", "+", "×")
    actions = (WindowAction.MINIMIZE, WindowAction.MAXIMIZE, WindowAction.CLOSE)
    controls = tuple(WindowControl(actions[i], glyph[i], labels[i], ((0xF1, 0x8C, 0x8C, 255), (0x1E, 0x29, 0x38, 255)),
                                   True, BorderGlyphs.stock(BorderStyle.ROUNDED)) for i in range(3))
    return WindowChrome(controls, side, (10, 3), inset=3, gap=1, top=1)


def click(tree, x, y, down):
    primary = lib.ARGAND_BUTTON_PRIMARY
    kind = lib.ARGAND_EVENT_POINTER_DOWN if down else lib.ARGAND_EVENT_POINTER_UP
    return tree.dispatch(0, Input.pointer(kind, 1, (x, y), button=primary, pressed=primary if down else 0))


class ChromeTests(unittest.TestCase):
    def test_layout_hit_and_validation(self):
        right, left = chrome(ChromeSide.RIGHT), chrome(ChromeSide.LEFT)
        rects = chrome_layout(right, 60)
        self.assertEqual((rects[0][0], rects[2][0], rects[2][1]), (25, 47, 1))      # 60 - 3 - 32
        rects = chrome_layout(left, 60)
        self.assertEqual((rects[0][0], rects[1][0]), (3, 14))
        self.assertEqual(chrome_layout(right, 20)[0][0], 0)
        self.assertEqual(chrome_hit(left, 60, (15, 2)), 1)
        self.assertEqual(chrome_hit(left, 60, (13, 2)), 3)
        with self.assertRaises(NativeError):
            chrome_hit(replace(left, control=(10, 0)), 60, (0, 0))
        twelve = replace(left, controls=left.controls * 4, control=(2, 1), inset=0, gap=0)   # more than the old eight
        rects = chrome_layout(twelve, 40)
        self.assertEqual((len(rects), rects[11][0]), (12, 22))
        self.assertEqual(rects[11][1], 1)
        self.assertEqual(chrome_hit(twelve, 40, (23, 1)), 11)
        self.assertEqual(chrome_hit(twelve, 40, (24, 1)), 12)
        self.assertEqual(chrome_layout(replace(left, controls=()), 60), [])
        with self.assertRaises(ValueError):
            chrome_index(b"\x01")

    def test_mounted_chrome_draws_emits_and_replaces(self):
        right, left = chrome(ChromeSide.RIGHT), chrome(ChromeSide.LEFT)
        with Tree() as tree:
            root = tree.mount_panel(PanelOptions(fill=(0x10, 0x13, 0x19, 255)))
            bar = tree.mount_window_chrome(right, parent=root)
            publish(tree, 60, 5, now=0)
            frame = tree.frame
            self.assertEqual((frame.cell((25, 1)).glyph, frame.cell((34, 3)).glyph), ("╭", "╯"))
            self.assertEqual((frame.cell((27, 2)).glyph, frame.cell((29, 2)).glyph), ("−", "M"))
            self.assertEqual((frame.cell((26, 2)).background[2], frame.cell((24, 2)).background[2]), (0x38, 0x19))
            self.assertEqual((frame.cell((48, 2)).glyph, frame.cell((50, 2)).glyph), ("×", "C"))

            click(tree, 37, 2, True)
            self.assertTrue(click(tree, 38, 2, False).consumed)
            intent = tree.peek_intent()
            self.assertEqual((intent.kind, intent.payload), (INTENT_WINDOW_CHROME, b"\x01" + bytes(7)))
            self.assertEqual(chrome_index(intent.payload), 1)
            tree.pop_intent()
            click(tree, 37, 2, True)
            click(tree, 50, 2, False)
            self.assertIsNone(tree.peek_intent())

            controls = (replace(left.controls[0], label="Back"), *left.controls[1:])
            tree.set_window_chrome(bar, replace(left, controls=controls))
            publish(tree, 60, 5, now=1)
            self.assertEqual(glyphs(tree, 2, 1, x=7), ["B"])

            tool = WindowControl(WindowAction.CLOSE, "x", "", ((0xEB, 0x98, 0x9A, 255), (0x30, 0x20, 0x20, 255)))
            tools = WindowChrome((tool,), ChromeSide.LEFT, (3, 1), placement=ChromePlacement.CENTERED)
            tree.set_window_chrome(bar, tools)
            publish(tree, 60, 5, now=2)
            self.assertEqual(glyphs(tree, 0, 1, x=1), ["x"])
            self.assertEqual(tree.frame.cell((0, 0)).background[0], 0x30)
            tree.set_window_chrome(bar, replace(tools, placement=ChromePlacement.FRAMED))
            publish(tree, 60, 5, now=3)
            self.assertEqual(glyphs(tree, 0, 1, x=2), ["x"])
            tree.set_window_chrome(bar, replace(tools, placement=ChromePlacement.MIDDLE, control=(6, 2)))
            publish(tree, 60, 5, now=4)
            self.assertEqual(glyphs(tree, 1, 1, x=3), ["x"])
            with self.assertRaises(NativeError):
                tree.set_window_chrome(bar, replace(tools, placement=7))


class Probe(Component):
    def __init__(self, fill):
        self.fill, self.pointer, self.gains, self.losses = fill, 0, 0, 0

    def measure(self, context, limits):
        return 1, 1

    def paint(self, paint, assigned):
        paint.fill((0, 0, *assigned), self.fill)

    def event(self, event):
        if event.kind == lib.ARGAND_EVENT_FOCUS_GAIN:
            self.gains += 1
        if event.kind == lib.ARGAND_EVENT_FOCUS_LOSS:
            self.losses += 1
        if event.phase == lib.ARGAND_EVENT_TARGET and event.kind == lib.ARGAND_EVENT_POINTER_DOWN:
            self.pointer += 1


class ModalTests(unittest.TestCase):
    def test_stack_focus_backdrop_and_dismissal(self):
        under, over = Probe((0x80, 0x60, 0x40, 255)), Probe((0x20, 0x30, 0x40, 255))

        def dim(sample):
            below = sample.below.background
            sample.out.background = (below[0] // 2, below[1] // 2, below[2] // 2, 255)

        with Tree() as tree:
            stack = tree.mount_modal_stack()
            base = tree.mount(under, parent=stack, focusable=True)
            publish(tree, 10, 6, now=0)
            tree.set_focus(base)
            self.assertEqual(click(tree, 0, 0, True).target, base)
            click(tree, 0, 0, False)
            self.assertEqual(under.pointer, 1)

            layer = tree.push_modal(stack, ModalLayer((2, 1, 6, 3), True, dim))
            content = tree.mount(over, parent=layer, focusable=True)
            losses = under.losses
            publish(tree, 10, 6, now=0)
            self.assertEqual((under.losses, over.gains), (losses + 1, 1))
            self.assertEqual(tree.focus, content)
            tree.settle_modal(stack)
            self.assertEqual((tree.modal_depth(stack), tree.modal_top(stack)), (1, layer))
            frame = tree.frame
            self.assertEqual(frame.cell((0, 0)).background[:3], (0x40, 0x30, 0x20))        # dimmed base
            self.assertEqual(frame.cell((2, 1)).background[:3], (0x20, 0x30, 0x40))        # content

            # A press outside the layer's content is captured by the layer and never reaches the base.
            click(tree, 0, 0, True)
            click(tree, 0, 0, False)
            self.assertEqual(under.pointer, 1)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_ESCAPE), traverse_focus=True)
            intent = tree.peek_intent()
            self.assertEqual(intent.kind, INTENT_MODAL_DISMISS)
            tree.pop_intent()
            self.assertTrue(tree.dismiss_modal(stack))
            self.assertEqual((tree.modal_depth(stack), tree.modal_top(stack)), (0, None))
            self.assertEqual(tree.focus, base)
            self.assertNotIn((layer.slot, layer.generation), tree._retained)

            tree.push_modal(stack, ModalLayer(dismissible=False))
            self.assertFalse(tree.dismiss_modal(stack))
            self.assertTrue(tree.dismiss_modal(stack, force=True))
            for _ in range(8):
                tree.push_modal(stack)
            with self.assertRaises(NativeError):
                tree.push_modal(stack)
            tree.clear_modal(stack)
            self.assertEqual(tree.modal_depth(stack), 0)
