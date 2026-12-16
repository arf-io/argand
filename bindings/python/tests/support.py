"""Shared helpers for the binding tests."""

from argand.raw import lib


def glyphs(tree, y, count, x=0):
    """The glyph of `count` cells of a published row ("" for a background-only cell)."""
    frame = tree.frame
    return [frame.cell((x + i, y)).glyph for i in range(count)]


def publish(tree, width, height, now=None):
    if now is not None:
        tree.tick(now)
    tree.publish(width, height)
    return tree.frame


def column_box(tree):
    """A column box whose children grow to the full width, as the C consumer tests use."""
    return tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_COLUMN, fallback=((0, None), (0, None), True, False))
