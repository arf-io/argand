import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from ordering(), ownership(), geometry() and nearest() in tests/consumer/layer_raster.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const rgb = color => color[0] << 16 | color[1] << 8 | color[2];
const fragment = (x, y, depth, color, alpha, owner, sampling) => ({ sample: { x, y }, depth, color, alpha, tag: { owner, sampling } });

test("layer rasters order fragments by depth, resolve owners and draw projected geometry", async () => {
  const { spatial, availableComponents } = await loadArgand(wasm);
  if (!availableComponents.includes("spatial")) return;
  let raster = spatial.createLayerRaster({ cells: { columns: 1, rows: 1 }, sampling: "halfBlock" });
  try {
    raster.clear([0, 0, 0, 255]);
    for (let y = 0; y < 2; y++) for (let x = 0; x < 2; x++) {
      raster.fragment(fragment(x, y, 1, [200, 0, 0, 255], 0.5, 7, "halfBlock"));
      raster.fragment(fragment(x, y, 9, [255, 255, 255, 255], 1, 8, "halfBlock"));
      raster.fragment(fragment(x, y, 1.001, [200, 0, 0, 255], 0.25, 7, "halfBlock"));
    }
    const cell = raster.cell({ x: 0, y: 0 });
    assert.deepEqual([cell.glyph, rgb(cell.style.foreground), rgb(cell.style.background), cell.owner], ["▀", 0xe37f7f, 0, 7n]);
    const frame = raster.frame();
    assert.equal(frame.cell({ x: 0, y: 0 }).glyph, "▀");
    frame.close();
  } finally {
    raster.close();
  }

  raster = spatial.createLayerRaster({ cells: { columns: 1, rows: 1 }, sampling: "braille" });
  try {
    raster.clear([10, 10, 10, 255]);
    for (let y = 0; y < 4; y++) {
      for (let x = 0; x < 2; x++) raster.fragment(fragment(x, y, 5, [0, 0, 250, 255], 1, 2, "braille"));
      raster.fragment(fragment(0, y, 2, [250, 0, 0, 255], 1, 3, "braille"));
    }
    const cell = raster.cell({ x: 0, y: 0 });
    assert.deepEqual([cell.owner, cell.glyph, rgb(cell.style.foreground), rgb(cell.style.background)], [3n, "⡇", 0xfa0000, 0x0000fa]);
    raster.fragment({ ...fragment(1, 0, 3, [0, 250, 0, 255], 1, 4, "braille"), tag: { owner: 4, priority: 1, sampling: "braille" } });
    assert.equal(raster.cell({ x: 0, y: 0 }).owner, 4n);
  } finally {
    raster.close();
  }

  raster = spatial.createLayerRaster({ cells: { columns: 4, rows: 2 }, sampling: "braille" });
  try {
    raster.clear([0, 0, 0, 255]);
    const view = { position: { x: 0, y: 0, z: 10 }, right: { x: 1, y: 0, z: 0 }, up: { x: 0, y: 1, z: 0 },
      forward: { x: 0, y: 0, z: -1 }, center: { x: 4, y: 4 }, scale: 1, nearPlane: 0.15, farPlane: 500, orthographic: true };
    const ink = { color: [255, 255, 255, 255], alpha: 1, tag: { owner: 1, sampling: "braille" } };
    raster.triangle(view, [{ x: -4, y: 4, z: 0 }, { x: 4, y: 4, z: 0 }, { x: -4, y: -4, z: 0 }], ink);
    assert.equal(raster.cell({ x: 0, y: 0 }).glyph, "⣿");
    assert.equal(raster.cell({ x: 3, y: 1 }).owner, 0n);
    raster.line(view, { x: -4, y: -3, z: 1 }, { x: 4, y: -3, z: 1 }, ink);
    assert.equal(raster.cell({ x: 3, y: 1 }).owner, 1n);
  } finally {
    raster.close();
  }
  assert.throws(() => spatial.createLayerRaster({ cells: { columns: 1, rows: 1 }, layers: 65 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });

  raster = spatial.createLayerRaster({ cells: { columns: 2, rows: 1 } });
  try {
    assert.equal(raster.nearest({ x: 1, y: 1 }), undefined);
    raster.fragment(fragment(1, 1, 7.25, [9, 9, 9, 255], 0.5, 4, "braille"));
    raster.fragment(fragment(1, 1, 3.0004, [9, 9, 9, 255], 0.5, 5, "halfBlock"));
    const hit = raster.nearest({ x: 1, y: 1 });
    assert.deepEqual([hit.depth, hit.tag.owner, hit.tag.sampling], [3072 / 1024, 5, "halfBlock"]);
    assert.throws(() => raster.nearest({ x: 4, y: 0 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  } finally {
    raster.close();
  }
});
