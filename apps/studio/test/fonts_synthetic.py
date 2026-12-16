"""Small TheDraw font files for the font tests, built here: the format as tests/consumer/tdf.c writes it."""


def tdf_font(name, kind, spacing, glyphs):
    """One font: glyphs are (character, stream) pairs, each stream a width, a height and the cell bytes ending in zero."""
    block, offsets = b"", [0xFFFF] * 94
    for character, stream in glyphs:
        offsets[ord(character) - 33] = len(block)
        block += bytes(stream)
    header = b"\x55\xaa\x00\xff" + bytes([len(name)]) + name.encode().ljust(12, b"\0") + b"\0\0\0\0"
    header += bytes([kind, spacing]) + len(block).to_bytes(2, "little")
    return header + b"".join(offset.to_bytes(2, "little") for offset in offsets) + block


def tdf_file(name="Synthetic"):
    """A colour font drawing A and B as two-by-two blocks."""
    return b"\x13TheDraw FONTS file\x1a" + tdf_font(name[:12], 2, 1, [
        ("A", [2, 2, 0xDB, 0x1E, 0xDF, 0x1E, 13, 0xDB, 0x1B, 0xDB, 0x1B, 0]),
        ("B", [2, 2, 0xDB, 0x1C, 0xDC, 0x1C, 13, 0xDB, 0x1D, 0xDF, 0x1D, 0])])
