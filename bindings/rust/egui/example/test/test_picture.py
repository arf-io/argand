"""python3 -m unittest discover -s bindings/rust/egui/example/test"""
import contextlib
import io
import os
import struct
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picture  # noqa: E402

W, H = picture.WIDTH, picture.HEIGHT


def plain(x, y):
    return (20, 20, 20, 255)


def window(x, y):
    return (x % 16, 27, 27, 255) if x < picture.SIDE else (x % 256, y % 256, 90, 255)


def png(dot, width=W, height=H, ways=(0,), form=(8, 6, 0, 0, 0)):
    """The picture that dot(x, y) says, each row packed with the next of the filters."""
    def guess(way, a, b, c):
        if way == 4:
            pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
            return a if pa <= pb and pa <= pc else b if pb <= pc else c
        return (0, a, b, (a + b) // 2)[way]

    raw, above = bytearray(), bytes(width * 4)
    for y in range(height):
        row = b"".join(bytes(dot(x, y)) for x in range(width))
        way = ways[y % len(ways)]
        raw.append(way)
        raw += bytes((row[i] - guess(way, row[i - 4] if i >= 4 else 0, above[i], above[i - 4] if i >= 4 else 0)) & 255 for i in range(len(row)))
        above = row

    def part(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    return b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">II", width, height) + bytes(form)) + part(b"IDAT", zlib.compress(bytes(raw))) + part(b"IEND", b"")


class Picture(unittest.TestCase):
    def test_every_filter_gives_the_same_rows(self):
        def dot(x, y):
            return ((x * 37 + y * 11) % 256, (x * y) % 256, (y * 91) % 256, 255)
        want = [b"".join(bytes(dot(x, y)) for x in range(13)) for y in range(11)]
        for ways in ((0,), (1,), (2,), (3,), (4,), (4, 1, 3, 0, 2)):
            self.assertEqual(picture.read(png(dot, 13, 11, ways)), (13, 11, want), ways)

    def test_a_window_with_both_passes(self):
        wrong, seen = picture.judge(png(window))
        self.assertIsNone(wrong)
        self.assertIn("16 colours in egui's panel", seen)

    def test_an_empty_side_is_refused(self):
        self.assertIn("egui's panel is empty", picture.judge(png(plain))[0])
        self.assertIn("egui's panel is empty", picture.judge(png(lambda x, y: plain(x, y) if x < picture.SIDE else window(x, y)))[0])
        self.assertIn("the scene is empty", picture.judge(png(lambda x, y: window(x, y) if x < picture.SIDE else plain(x, y)))[0])

    def test_another_size_is_refused(self):
        self.assertIn("8x4", picture.judge(png(window, 8, 4))[0])

    def test_what_is_no_whole_picture_is_refused(self):
        whole = png(window, 8, 4)
        self.assertEqual(picture.judge(b"")[0], "not a PNG")
        self.assertEqual(picture.judge(whole[:-12])[0], "a PNG that breaks off")
        self.assertIn("not eight bits", picture.judge(png(window, 8, 4, form=(8, 2, 0, 0, 0)))[0])
        self.assertEqual(picture.judge(png(window, 8, 4).replace(struct.pack(">II", 8, 4), struct.pack(">II", 8, 5)))[0], "rows are missing")

    def test_the_numbers_are_those_of_the_program(self):
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "main.rs"), encoding="utf-8") as text:
            program = text.read()
        self.assertIn(f"with_inner_size([{W}.0, {H}.0])", program)
        self.assertIn(f"default_size({picture.SIDE}.0)", program)

    def test_the_exit_says_it(self):
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            file = os.path.join(folder, "a.png")
            self.assertEqual(picture.main([]), 2)
            self.assertEqual(picture.main([file]), 1)
            for dot, code in ((plain, 1), (window, 0)):
                with open(file, "wb") as out:
                    out.write(png(dot))
                self.assertEqual(picture.main([file]), code)


if __name__ == "__main__":
    unittest.main()
