"""Pictures, after tests/consumer/picture.c, picture_view.c and present_pictures.c. The files are made here."""

import struct
import unittest
import zlib

from argand import Component, NativeError, Tree
from argand.canvas import GlyphStyle
from argand.picture import (Picture, PictureError, PictureFit, PictureFormat, PictureLimits, PictureLook, PicturePaint,
                            PicturePlay, PictureView, picture_cells, sniff)
from argand.raw import ffi, lib
from argand.scene import Scene
from argand.surface import OffscreenFrame, Surface
from support import publish

RED, BLUE, GREEN = (255, 0, 0, 255), (0, 0, 255, 255), (0, 255, 0, 255)


def png(width, height, at):
    """A PNG file with the color `at(x, y)` for each pixel."""
    def part(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    rows = b"".join(b"\0" + b"".join(bytes(at(x, y)) for x in range(width)) for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))


def plain(width, height, color):
    return png(width, height, lambda x, y: color)


def gif():
    """Two frames of one pixel, red for 200 ms and blue for 300 ms, played once."""
    def frame(delay, index):
        # One pixel in codes of three bits: clear, the color, end.
        bits = 4 | index << 3 | 5 << 6
        return (b"\x21\xf9\x04\x00" + struct.pack("<H", delay) + b"\0\0" + b"\x2c" + struct.pack("<HHHHB", 0, 0, 1, 1, 0)
                + b"\x02\x02" + struct.pack("<H", bits) + b"\0")
    return (b"GIF89a" + struct.pack("<HHBBB", 1, 1, 0x80, 0, 0) + b"\xff\0\0\0\0\xff" + frame(20, 0) + frame(30, 1) + b"\x3b")


class Poster(Component):
    def __init__(self, picture, paint=None):
        self.picture, self.options = picture, paint

    def paint(self, context, assigned):
        context.picture((0, 0, *assigned), self.picture, self.options)


class PictureTests(unittest.TestCase):
    def test_a_file(self):
        file = png(3, 2, lambda x, y: (x * 100, y * 200, 7, 255 - x))
        self.assertEqual(sniff(file), PictureFormat.PNG)
        self.assertEqual(sniff(b"hello"), PictureFormat.UNKNOWN)
        with Picture.decode(file) as picture:
            info = picture.info
            self.assertEqual((info.format, info.width, info.height, info.frames, info.duration_us, info.transparent),
                             (PictureFormat.PNG, 3, 2, 1, 0, True))
            self.assertEqual(picture.report.reason, "")
            pixels = picture.pixels()
            self.assertEqual(len(pixels), 24)
            self.assertEqual(tuple(pixels[20:]), (200, 200, 7, 253))
            with self.assertRaises(NativeError):
                picture.pixels(1)
        with self.assertRaises(ReferenceError):
            picture.info
        picture.close()

    def test_what_is_refused(self):
        file = plain(30, 20, RED)
        for bad, limits, code in ((b"", None, lib.ARGAND_RESULT_INVALID_ARGUMENT), (b"no picture", None, lib.ARGAND_RESULT_INVALID_ARGUMENT),
                                  (file[:20], None, lib.ARGAND_RESULT_INVALID_ARGUMENT),
                                  (file, PictureLimits(side=29), lib.ARGAND_RESULT_OUT_OF_RANGE),
                                  (file, PictureLimits(pixels=599), lib.ARGAND_RESULT_OUT_OF_RANGE)):
            with self.subTest(file=bad[:12], limits=limits), self.assertRaises(PictureError) as refused:
                Picture.decode(bad, limits)
            self.assertEqual(refused.exception.code, code)
            self.assertTrue(refused.exception.reason)
            self.assertIn(refused.exception.reason, str(refused.exception))
        with self.assertRaises(PictureError):
            Picture.decode_frames([])
        with self.assertRaises(PictureError) as refused:
            Picture.decode_frames([(file, 0), (plain(30, 21, RED), 0)])
        self.assertIn("size", refused.exception.reason)
        with self.assertRaises(NativeError):
            Picture.from_pixels((2, 2), [RED] * 3)
        with self.assertRaises(TypeError):
            Picture()
        with Picture.decode(file) as picture:
            for look in (PictureLook(align=(1.5, 0)), PictureLook(transparency=2), PictureLook(crop=(1, 0, 0, 0)), PictureLook(fit=9)):
                with self.subTest(look=look), self.assertRaises(NativeError):
                    picture.draw((2, 1), (8, 16), look=look)
            self.assertEqual(picture.draw((2, 1), (8, 16), area=(0, 0, 0, 4)), b"")
            for area in ((0, 0, -1, 4), (0, 0, 1 << 20, 1 << 20)):
                with self.assertRaises(ValueError):
                    picture.draw((2, 1), (8, 16), area=area)

    def test_drawn_and_measured(self):
        with Picture.from_pixels((2, 1), [RED, BLUE]) as picture:
            look = PictureLook(fit=PictureFit.STRETCH, nearest=True)
            drawn = picture.draw((2, 1), (4, 8), look=look, area=(3, 0, 2, 8))
            self.assertEqual(len(drawn), 64)
            self.assertEqual((tuple(drawn[-8:-4]), tuple(drawn[-4:])), (RED, BLUE))
            self.assertEqual(len(picture.draw((2, 1), (4, 8))), 8 * 8 * 4)
        self.assertEqual(picture_cells((160, 160)), (20, 10))
        self.assertEqual(picture_cells((160, 160), cell=(10, 10), columns=6), (6, 6))

    def test_moving_pictures(self):
        with Picture.decode(gif()) as film:
            info = film.info
            self.assertEqual((info.format, info.frames, info.loops, info.duration_us), (PictureFormat.GIF, 2, 1, 500000))
            self.assertEqual((tuple(film.pixels(0)), tuple(film.pixels(1))), (RED, BLUE))
            self.assertEqual(film.play_at(50000), (0, 150000))
            self.assertEqual(film.play_at(900000), (1, 0))
            self.assertEqual(film.play_at(600000, PicturePlay.FOREVER), (0, 100000))
            self.assertEqual(film.play_at(100000, PicturePlay.FOREVER, 2), (1, 150000))
            with self.assertRaises(NativeError):
                film.play_at(0, 99)
        with Picture.decode_frames([(plain(4, 4, RED), 0), (plain(4, 4, GREEN), 40000)], loops=3) as film:
            info = film.info
            self.assertEqual((info.format, info.loops, info.duration_us), (PictureFormat.FRAMES, 3, 140000))
            self.assertEqual(tuple(film.pixels(1)[:4]), GREEN)

    def test_on_the_screen(self):
        file = png(32, 32, lambda x, y: RED if x < 16 else BLUE)
        with Tree() as tree:
            tree.set_cell_pixels((10, 20))
            self.assertEqual(tree.cell_pixels, (10, 20))
            with self.assertRaises(NativeError):
                tree.set_cell_pixels((10, 0))
            with Picture.decode(file) as picture:
                node = tree.mount_picture(PictureView(picture, preferred=(8, 0)))
            # The picture is closed: the tree holds it.
            place = publish(tree, 8, 4, 1).picture((6, 2))
            self.assertEqual((place.tile, place.box, place.cell, place.ground), ((6, 2), (8, 4), (10, 20), (0, 0, 0, 0)))
            with place.picture as shown:
                drawn = shown.draw(place.box, place.cell, look=place.look, frame=place.frame, area=(60, 40, 10, 20))
            self.assertEqual(tuple(drawn[:4]), BLUE)
            kept = tree.frame.copy()
            with self.assertRaises(ReferenceError):
                tree.set_picture(node, PictureView(picture))
            with self.assertRaises(NativeError):
                tree.set_picture(node, PictureView(speed=-1))
            tree.set_picture(node, PictureView(background=GREEN))
            frame = publish(tree, 8, 4, 2)
            self.assertIsNone(frame.picture((6, 2)))
            self.assertEqual(frame.cell((6, 2)).background, GREEN)
            with kept:
                self.assertEqual(kept.picture((1, 0)).tile, (1, 0))

    def test_painted(self):
        with Picture.decode(plain(16, 16, BLUE)) as picture, Tree() as tree, OffscreenFrame(4, 2) as canvas:
            tree.mount(Poster(picture))
            self.assertEqual(publish(tree, 4, 2).picture((3, 1)).tile, (3, 1))
            surface = Surface.root(canvas)
            surface.picture((0, 0, 4, 2), picture, PicturePaint(characters=True, sampling=GlyphStyle.HALF_BLOCK), 7)
            cell = canvas.cell((1, 1))
            self.assertEqual(cell.owner, 7)
            self.assertIn(BLUE, (cell.foreground, cell.background))
            self.assertIsNone(canvas.picture((1, 1)))
            surface.picture((0, 0, 4, 2), picture)
            self.assertIsNotNone(canvas.picture((1, 1)))
            with self.assertRaises(NativeError):
                surface.picture((0, 0, 4, 2), picture, PicturePaint(frame=4))

    def test_a_scene(self):
        import base64
        with Scene() as scene:
            scene.tree.set_cell_pixels((8, 16))
            scene.command({"op": "image", "id": "blue", "base64": base64.b64encode(plain(16, 16, BLUE)).decode()})
            scene.command({"op": "image-view", "id": "view", "image": "blue"})
            scene.advance(1000)
            self.assertEqual(scene.render(4, 2).picture((1, 0)).tile, (1, 0))

    def test_a_terminal_gets_the_pixels(self):
        """Through the raw layer, which is how a program shows a frame from Python."""
        written = []

        @ffi.callback("ArgandOutputWrite")
        def write(_, view):
            written.append(bytes(ffi.buffer(view.data, view.count)))
            return lib.ARGAND_RESULT_OK

        with Picture.decode(plain(16, 16, BLUE)) as picture, OffscreenFrame(4, 2) as canvas:
            Surface.root(canvas).picture((0, 0, 4, 2), picture)
            for way, start in ((lib.ARGAND_PICTURES_KITTY, b"\x1b_G"), (lib.ARGAND_PICTURES_ITERM, b"\x1b]1337;"),
                               (lib.ARGAND_PICTURES_SIXEL, b"\x1bP"), (lib.ARGAND_PICTURES_CHARACTERS, None)):
                with self.subTest(way=way):
                    written.clear()
                    presenter = ffi.new("ArgandAnsiPresenter *", {
                        "capabilities": {"color": lib.ARGAND_COLOR_TRUECOLOR, "interactive": True, "utf8": True,
                                         "width": {"ambiguous": lib.ARGAND_WIDTH_ONE, "emoji": lib.ARGAND_WIDTH_TWO},
                                         "pictures": {"way": way, "cell": (8, 16)}},
                        "matte": (0, 0, 0, 255), "write": write})
                    out = ffi.new("ArgandAnsiDiff **")
                    self.assertEqual(lib.argand_ansi_diff_create(ffi.NULL, out), lib.ARGAND_RESULT_OK)
                    diff = ffi.gc(out[0], lib.argand_ansi_diff_destroy)
                    for _ in range(100):
                        self.assertEqual(lib.argand_ansi_diff_present(diff, presenter, canvas._frame(), ffi.NULL, True), lib.ARGAND_RESULT_OK)
                        if not lib.argand_ansi_diff_pending(diff):
                            break
                    sent = b"".join(written)
                    if start is None:
                        self.assertFalse(b"\x1b_G" in sent or b"\x1bP" in sent or b"1337" in sent)
                    else:
                        self.assertIn(start, sent)
                    self.assertEqual(lib.argand_ansi_diff_stats(diff).picture_way, way)


if __name__ == "__main__":
    unittest.main()
