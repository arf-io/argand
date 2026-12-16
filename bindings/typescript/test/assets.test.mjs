import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from decoding() in tests/consumer/cell_art.c and valid() in palette.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const rgb = color => color[0] << 16 | color[1] << 8 | color[2];

test("ANSI art decodes SGR color into cell art that mounts and draws", async () => {
  const sdk = await loadArgand(wasm);
  const art = sdk.decodeAnsiArt("\x1b[31mA\x1b[1mB\x1b[0;44mC\n\x1b[38;5;196;48;2;1;2;3mD");
  const tree = sdk.createTree();
  try {
    assert.deepEqual(art.size, { columns: 3, rows: 2 });
    assert.deepEqual([art.cell({ x: 0, y: 0 }).glyph, rgb(art.cell({ x: 0, y: 0 }).foreground)], ["A", 0xaa0000]);
    assert.equal(rgb(art.cell({ x: 1, y: 0 }).foreground), 0xff5555);
    assert.deepEqual([rgb(art.cell({ x: 2, y: 0 }).foreground), rgb(art.cell({ x: 2, y: 0 }).background)], [0xdddddd, 0x0000aa]);
    assert.deepEqual([rgb(art.cell({ x: 0, y: 1 }).foreground), rgb(art.cell({ x: 0, y: 1 }).background)], [0xff0000, 0x010203]);
    assert.equal(art.cell({ x: 1, y: 1 }).glyph, "");
    assert.throws(() => sdk.decodeAnsiArt("\x1b[38;5;256mz"), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    assert.throws(() => sdk.decodeAnsiArt("abcd", { maxColumns: 3, maxRows: 2 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });

    const node = tree.mountCellArt(art);
    art.close();
    tree.publish({ columns: 4, rows: 2 });
    const cell = tree.frame.cell({ x: 0, y: 1 });
    assert.deepEqual([cell.glyph, rgb(cell.style.foreground), rgb(cell.style.background)], ["D", 0xff0000, 0x010203]);
    assert.equal(tree.frame.cell({ x: 2, y: 0 }).glyph, "C");
    const other = sdk.decodeAnsiArt("xy");
    tree.updateCellArt(node, other, { opacity: 1 });
    other.close();
    tree.publish({ columns: 4, rows: 2 });
    assert.equal(tree.frame.cell({ x: 1, y: 0 }).glyph, "y");
    assert.throws(() => tree.mountCellArt(other), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
  } finally {
    tree.close();
  }
});

test("palette JSON, hex colors and the xterm palette decode like the C checks", async () => {
  const sdk = await loadArgand(wasm);
  const palettes = sdk.decodePalettes('[{"id": "dusk", "name": "Dusk \\u2014 \\ud83c\\udf19", "group": "g", ' +
    '"background": "#11100e", "ink": "#E2D9C9", "colors": ["#31354f", 6649465, "#abc"], "note": "", "extra": {"x": [1, 2.5e3, null]}},' +
    ' {"id": "plain", "colors": [0]}]');
  assert.equal(palettes.length, 2);
  const [dusk, plain] = palettes;
  assert.deepEqual([dusk.id, dusk.name, dusk.note], ["dusk", "Dusk — 🌙", ""]);
  assert.deepEqual([rgb(dusk.background), rgb(dusk.ink), dusk.ink[3]], [0x11100e, 0xe2d9c9, 255]);
  assert.deepEqual(dusk.colors.map(rgb), [0x31354f, 6649465, 0xaabbcc]);
  assert.deepEqual([plain.background, plain.colors.length], [undefined, 1]);
  assert.throws(() => sdk.decodePalettes('[{"id": "a", "colors": []}]'), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  assert.deepEqual([sdk.xtermColor(196), sdk.xtermColor(232), sdk.xtermColor(11)].map(rgb), [0xff0000, 0x080808, 0xffff55]);
  assert.throws(() => sdk.xtermColor(256), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  assert.deepEqual(sdk.parseHexColor("#abc"), [0xaa, 0xbb, 0xcc, 255]);
  assert.throws(() => sdk.parseHexColor("#12345g"), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
});
