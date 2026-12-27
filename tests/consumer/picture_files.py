#!/usr/bin/env python3
"""Writes picture_files.inc: the small files tests/consumer/picture.c reads.

Needs Pillow. Each file is made here, read back with Pillow, and stored with
a few of the pixels Pillow sees, so the test compares our readers with
another one. Run it only to change the files:
    python3 tests/consumer/picture_files.py > tests/consumer/picture_files.inc
"""
import io
import struct
import sys
import zlib

from PIL import Image, ImageDraw, ImageOps


def scene(width, height, alpha=False):
    image = Image.new("RGBA", (width, height))
    image.putdata([(x * 255 // (width - 1), y * 255 // (height - 1), (x * 7 + y * 13) % 256,
                    x * 255 // (width - 1) if alpha else 255) for y in range(height) for x in range(width)])
    ImageDraw.Draw(image).ellipse((width // 4, height // 4, 3 * width // 4, 3 * height // 4), fill=(250, 200, 30, 255))
    return image


def saved(image, kind, **options):
    out = io.BytesIO()
    image.save(out, kind, **options)
    return out.getvalue()


def interlaced(image):
    """Pillow writes no interlaced PNG: pack the seven passes here."""
    width, height = image.size
    pixels, rows = image.load(), bytearray()
    for x0, y0, dx, dy in ((0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4), (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2)):
        for y in range(y0, height, dy):
            line = b"".join(struct.pack(">4H", *(c * 257 for c in pixels[x, y])) for x in range(x0, width, dx))
            if line:
                rows += b"\0" + line
    chunk = lambda tag, data: struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 16, 6, 0, 0, 1)) +
            chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def moving(disposal):
    frames = []
    for i in range(4):
        image = Image.new("RGBA", (20, 12), (0, 0, 0, 0))
        ImageDraw.Draw(image).rectangle((i * 4, i * 2, i * 4 + 5, i * 2 + 4), fill=(255, 60 * i, 30, 255))
        frames.append(image)
    return saved(frames[0], "GIF", save_all=True, append_images=frames[1:], duration=[0, 20, 40, 250], loop=2, disposal=disposal)


color, small = scene(21, 13).convert("RGB"), scene(9, 7).convert("RGB")
turned = Image.Exif()
turned[0x112] = 6
FILES = [
    ("png_rgba", saved(scene(21, 13, True), "PNG"), 0),
    ("png_grey", saved(color.convert("L"), "PNG"), 0),
    ("png_palette", saved(color.quantize(4), "PNG", bits=2, transparency=1), 0),
    ("png_interlaced_16", interlaced(scene(21, 13, True)), 1),
    ("jpeg_420", saved(color, "JPEG", quality=85), 3),
    ("jpeg_progressive", saved(color, "JPEG", quality=85, progressive=True, subsampling=0), 3),
    ("jpeg_grey_restart", saved(color.convert("L"), "JPEG", quality=70, restart_marker_blocks=2), 3),
    ("jpeg_turned", saved(color, "JPEG", quality=85, exif=turned), 3),
    ("jpeg_inks", saved(small.convert("CMYK"), "JPEG", quality=90), 4),
    ("gif_kept", moving(1), 0),
    ("gif_cleared", moving(2), 0),
    ("gif_restored", moving(3), 0),
]


RECORDS = """typedef struct Probe { uint32_t frame, x, y; ArgandRgba color; } Probe;
typedef struct File {
    const char *name;
    const unsigned char *bytes;
    size_t count;
    const Probe *probes;
    size_t probe_count;
    uint32_t width, height, frames;
    int tolerance;
} File;"""


def main():
    print("/* Made by picture_files.py. */")
    print(RECORDS)
    table = []
    for name, data, tolerance in FILES:
        print(f"static const unsigned char {name}[] = {{")
        for at in range(0, len(data), 24):
            print("    " + ", ".join(str(b) for b in data[at:at + 24]) + ",")
        print("};")
        image = Image.open(io.BytesIO(data))
        frames = getattr(image, "n_frames", 1)
        probes = []
        for frame in range(frames):
            if frames > 1:
                image.seek(frame)
            shown = ImageOps.exif_transpose(image) if image.format == "JPEG" else image
            shown = shown.convert("RGBA")
            width, height = shown.size
            for i in range(24):
                x, y = (i * 7 + frame * 3) % width, (i * 5 + frame) % height
                r, g, b, a = shown.getpixel((x, y))
                probes.append(f"{{{frame}, {x}, {y}, {{{r}, {g}, {b}, {a}}}}}" if a else f"{{{frame}, {x}, {y}, {{0, 0, 0, 0}}}}")
        print(f"static const Probe {name}_probes[] = {{")
        for at in range(0, len(probes), 4):
            print("    " + ", ".join(probes[at:at + 4]) + ",")
        print("};")
        table.append(f"    {{\"{name}\", {name}, sizeof {name}, {name}_probes, sizeof {name}_probes / sizeof *{name}_probes, "
                     f"{width}, {height}, {frames}, {tolerance}}},")
    print("static const File files[] = {")
    print("\n".join(table))
    print("};")


if __name__ == "__main__":
    sys.exit(main())
