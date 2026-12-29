import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { CallError, ColorSpace, loadArgand } from "../dist/index.js";

// Expectations ported from tests/consumer/model_view.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const { availableComponents } = await loadArgand(wasm);
const spatialOnly = { skip: !availableComponents.includes("spatial") && "requires the spatial component" };
const white = [255, 255, 255, 255];
const v = (x, y, z) => ({ x, y, z });
const view = { projection: { kind: "perspective", halfWidth: 1, halfHeight: 1, nearDepth: 1, farDepth: 100 },
  samples: { columns: 4, rows: 4 }, background: [0, 0, 0, 255] };
const close = (a, b, tolerance = 2) => Math.abs(a - b) <= tolerance;

function wall(spatial, depth, colors = {}) {
  const uv = (x, y) => ({ x, y });
  return spatial.createMesh({
    vertices: [{ position: v(-9, -9, -depth), uv: uv(0, 0) }, { position: v(9, -9, -depth), uv: uv(1, 0) },
      { position: v(9, 9, -depth), uv: uv(1, 1) }, { position: v(-9, 9, -depth), uv: uv(0, 1) }],
    faces: [{ indices: [0, 1, 2], primitiveId: 10n }, { indices: [0, 2, 3], primitiveId: 11n }], ...colors });
}

function withRaster(spatial, options, instances, check) {
  const raster = spatial.rasterize(options, instances);
  try {
    return check(raster);
  } finally {
    raster.close();
  }
}
const sample = (raster, x, y) => raster.sample({ x, y });

test("mesh face and vertex colors multiply the tint; OBJ vertex colors decode", spatialOnly, async () => {
  const { spatial } = await loadArgand(wasm);
  const mesh = wall(spatial, 2, { faceColors: [[200, 0, 0, 255], [0, 0, 200, 255]] });
  try {
    const data = mesh.data();
    assert.equal(data.faceColors[1][2], 200);
    assert.equal(data.vertexColors, undefined);
    withRaster(spatial, view, [{ mesh, objectId: 1n, owner: 0n, tint: white }], raster => {
      assert.deepEqual([sample(raster, 3, 3).color[0], sample(raster, 3, 3).primitiveId], [200, 10n]);
      assert.deepEqual([sample(raster, 0, 0).color[2], sample(raster, 0, 0).primitiveId], [200, 11n]);
    });
    withRaster(spatial, view, [{ mesh, objectId: 1n, owner: 0n, tint: [255, 255, 255, 128] }], raster => {
      const red = sample(raster, 3, 3).color[0];
      assert.ok(sample(raster, 3, 3).covered && red > 100 && red < 200);
    });
  } finally {
    mesh.close();
  }
  const corners = wall(spatial, 9, { vertexColors: [[255, 0, 0, 255], [0, 0, 255, 255], [0, 0, 255, 255], [255, 0, 0, 255]] });
  try {
    withRaster(spatial, view, [{ mesh: corners, objectId: 0n, owner: 0n, tint: white }], raster => {
      const left = sample(raster, 0, 2).color, right = sample(raster, 3, 2).color;
      assert.ok(left[0] > right[0] && right[2] > left[2] && left[0] + left[2] >= 254);
    });
  } finally {
    corners.close();
  }
  const decoded = spatial.decodeOBJ("v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0 0 0.5 1\nf 1 2 3\n");
  try {
    const colors = decoded.data().vertexColors;
    assert.deepEqual([colors[0][0], colors[0][1], colors[1][0], colors[1][2], colors[2][1], colors[2][2]],
      [255, 0, 255, 255, 128, 255]);
  } finally {
    decoded.close();
  }
  assert.throws(() => spatial.decodeOBJ("v 0 0 0 1 0\n"), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  // A nonplanar quad is cut by default and refused under strict polygons.
  const bent = "v 0 0 0\nv 1 0 0\nv 1 1 0.5\nv 0 1 0\nf 1 2 3 4\n";
  spatial.decodeOBJ(bent).close();
  assert.throws(() => spatial.decodeOBJ(bent, { strictPolygons: true }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  // The longest number is a setting: 1.25 is four bytes.
  const triangle = "v 1.25 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
  assert.throws(() => spatial.decodeOBJ(triangle, { maxNumberBytes: 3 }), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  spatial.decodeOBJ(triangle, { maxNumberBytes: 4 }).close();
  // So is the most corners of a face: a square traced by 300 points along its edges.
  const around = Array.from({ length: 300 }, (_, i) => {
    const t = (i % 75) / 75;
    return [[t, 0], [1, t], [1 - t, 1], [0, 1 - t]][Math.floor(i / 75)];
  });
  const square = around.map(([x, y]) => `v ${x} ${y} 0\n`).join("") + "f " + around.map((_, i) => i + 1).join(" ") + "\n";
  assert.throws(() => spatial.decodeOBJ(square), { nativeName: "ARGAND_RESULT_OUT_OF_RANGE" });
  const many = spatial.decodeOBJ(square, { maxFaceVertices: 300 });
  assert.equal(many.data().faces.length, 298);
  many.close();
});

test("translucent layers mix back to front over the nearest opaque fragment", spatialOnly, async () => {
  const { spatial } = await loadArgand(wasm);
  const back = wall(spatial, 6), glass = wall(spatial, 3), veil = wall(spatial, 2);
  try {
    const draws = [{ mesh: glass, objectId: 2n, owner: 22n, tint: [0, 0, 255, 128] },
      { mesh: back, objectId: 1n, owner: 11n, tint: [255, 0, 0, 255] },
      { mesh: veil, objectId: 3n, owner: 33n, tint: [0, 255, 0, 64] }];
    const options = { ...view, composite: { space: ColorSpace.srgb } };
    withRaster(spatial, options, draws, raster => {
      const s = sample(raster, 1, 1);
      assert.deepEqual([s.covered, s.objectId, s.owner, s.depth], [true, 3n, 33n, 2]);
      assert.ok(close(s.color[0], 96) && close(s.color[2], 96) && close(s.color[1], 64));
    });
    withRaster(spatial, { ...options, layers: 1 }, draws, raster => {
      const s = sample(raster, 1, 1);
      assert.ok(s.objectId === 3n && close(s.color[0], 191) && s.color[2] <= 2);
    });
    assert.throws(() => spatial.rasterize({ ...options, layers: 17 }, draws), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    back.close();
    glass.close();
    veil.close();
  }
});

test("depth-tested lines and points draw with colors, discs and a depth bias", spatialOnly, async () => {
  const { spatial } = await loadArgand(wasm);
  const back = wall(spatial, 6);
  try {
    const draw = [{ mesh: back, objectId: 1n, owner: 0n, tint: [40, 40, 40, 255] }];
    const lines = { points: [v(-3, 2.25, -3), v(3, 2.25, -3), v(-8, -5.25, -7), v(8, -5.25, -7)],
      colors: [[255, 0, 0, 255], [0, 0, 255, 255], white, white], objectId: 7n, owner: 70n };
    const points = { points: [v(0, 0, -2), v(0, 0, -9)], color: [0, 255, 0, 255], objectId: 8n, owner: 80n };
    const options = { ...view, samples: { columns: 8, rows: 8 }, lines: [lines], points: [points] };
    const count = (raster, id) => {
      let lit = 0;
      for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) lit += sample(raster, x, y).objectId === id ? 1 : 0;
      return lit;
    };
    withRaster(spatial, options, draw, raster => {
      const s = sample(raster, 0, 1);
      assert.ok(s.objectId === 7n && s.owner === 70n && s.depth === 3 && s.color[0] > 200);
      assert.ok(sample(raster, 7, 1).objectId === 7n && sample(raster, 7, 1).color[2] > 200);
      assert.ok(sample(raster, 3, 1).color[0] > 60 && sample(raster, 3, 1).color[2] > 60);
      for (let x = 0; x < 8; x++) assert.equal(sample(raster, x, 7).objectId, 1n);
      assert.equal(count(raster, 8n), 1);
      assert.deepEqual([sample(raster, 4, 4).objectId, sample(raster, 4, 4).depth], [8n, 2]);
    });
    withRaster(spatial, { ...options, points: [{ ...points, radius: 2 }] }, draw, raster => assert.equal(count(raster, 8n), 12));
    const onWall = { points: [v(-5, 0.75, -6), v(5, 0.75, -6)], color: white, objectId: 9n };
    withRaster(spatial, { ...options, lines: [onWall], points: [] }, draw, raster =>
      assert.equal(sample(raster, 4, 3).objectId, 1n));
    withRaster(spatial, { ...options, lines: [{ ...onWall, depthBias: 0.01 }], points: [] }, draw, raster =>
      assert.equal(sample(raster, 4, 3).objectId, 9n));
    assert.throws(() => spatial.rasterize({ ...options, points: [{ ...points, radius: -1 }] }, draw),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
  } finally {
    back.close();
  }
});

test("flat light and a host fragment shade", spatialOnly, async () => {
  const { spatial } = await loadArgand(wasm);
  const mesh = wall(spatial, 4);
  try {
    const draw = [{ mesh, objectId: 1n, owner: 0n, tint: [200, 200, 200, 255] }];
    withRaster(spatial, { ...view, light: { direction: v(0, 0, -1), ambient: 0 } }, draw, raster =>
      assert.equal(sample(raster, 1, 1).color[0], 200));
    withRaster(spatial, { ...view, light: { direction: v(1, 0, 0), ambient: 0.25 } }, draw, raster => {
      const dim = sample(raster, 1, 1).color[0];
      assert.ok(dim > 90 && dim < 120);
    });
    assert.throws(() => spatial.rasterize({ ...view, light: { direction: v(1, 0, 0), ambient: 2 } }, draw),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
    let calls = 0;
    const checker = fragment => {
      calls++;
      assert.ok(fragment.kind === "triangle" && fragment.normal.z > 0.99);
      return (fragment.sample.x + fragment.sample.y) % 2 ? [...fragment.color.slice(0, 3), 0] : [9, 8, 7, 255];
    };
    withRaster(spatial, { ...view, shade: checker }, draw, raster => {
      assert.ok(calls >= 16 && sample(raster, 0, 0).covered && sample(raster, 0, 0).color[0] === 9);
      assert.ok(!sample(raster, 1, 0).covered && sample(raster, 1, 0).color[0] === 0);
    });
    assert.throws(() => spatial.rasterize({ ...view, shade() { throw new RangeError("no shade"); } }, draw),
      error => error instanceof CallError && error.callbacks[0].phase === "modelShade");
  } finally {
    mesh.close();
  }
});

const cube =
  "v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n" +
  "v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n" +
  "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

test("a mounted model view draws faces, wire and points, hits, turns and keeps its mesh alive", spatialOnly, async () => {
  const sdk = await loadArgand(wasm);
  const mesh = sdk.spatial.decodeOBJ(cube);
  const tree = sdk.createTree();
  try {
    const size = { columns: 24, rows: 12 };
    const ink = () => {
      let count = 0;
      for (let y = 0; y < size.rows; y++) for (let x = 0; x < size.columns; x++) {
        count += new TextEncoder().encode(tree.frame.cell({ x, y }).glyph).length > 1 ? 1 : 0;
      }
      return count;
    };
    const node = tree.mountModelView({ mesh }, { hitTestable: true });
    tree.tick(0n);
    tree.publish(size);
    const faces = ink();
    assert.ok(faces > 40 && faces < 24 * 12);
    assert.equal(tree.nextUpdate, undefined);
    const hit = tree.modelViewHit(node, { x: 12, y: 6 });
    assert.ok(hit && hit.sample.objectId === 1n && hit.sample.depth > 0);
    assert.equal(tree.modelViewHit(node, { x: 0, y: 0 }), undefined);
    assert.equal(tree.modelViewHit(node, { x: 99, y: 0 }), undefined);

    tree.setModelView(node, { mesh, draw: "wire" });
    tree.publish(size);
    const wire = ink();
    assert.ok(wire > 10 && wire < faces);
    tree.setModelView(node, { mesh, draw: "points" });
    tree.publish(size);
    const dots = ink();
    assert.ok(dots >= 4 && dots < wire);
    tree.setModelView(node, { mesh, draw: "facesAndWire", wire: white });
    tree.publish(size);
    assert.ok(ink() >= faces);

    tree.setModelView(node, { mesh, turnPerSecond: 1 });
    tree.tick(0n);
    tree.publish(size);
    assert.equal(tree.nextUpdate, 16666n);
    const before = tree.modelViewHit(node, { x: 12, y: 6 }).sample.depth;
    tree.tick(700000n);
    tree.publish(size);
    const after = tree.modelViewHit(node, { x: 12, y: 6 });
    assert.ok(after && Math.abs(after.sample.depth - before) > 1e-6);
    tree.tick(800000n, "reduced");
    assert.equal(tree.nextUpdate, undefined);
    assert.throws(() => tree.setModelView(node, { mesh, light: { direction: v(1, 0, 0), ambient: 2 } }),
      { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });

    // Closing the mesh handle leaves the mounted view drawing until the node lets it go.
    mesh.close();
    assert.throws(() => mesh.data(), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
    tree.tick(900000n);
    tree.publish(size);
    assert.ok(ink() > 40);
    assert.throws(() => tree.setModelView(node, { mesh }), { nativeName: "ARGAND_RESULT_STALE_REFERENCE" });
    let shaded = 0;
    const live = sdk.raw.liveCallbacks;
    const other = sdk.spatial.decodeOBJ(cube);
    tree.setModelView(node, { mesh: other, shade: () => { shaded++; } });
    assert.equal(sdk.raw.liveCallbacks, live + 1);
    tree.publish(size);
    assert.ok(shaded > 0);
    other.close();
    tree.remove(node);
    assert.equal(sdk.raw.liveCallbacks, live);
  } finally {
    tree.close();
    mesh.close();
  }
});

test("a model view mirrors the nearest backdrop, a named one or none", spatialOnly, async () => {
  const sdk = await loadArgand(wasm);
  const mesh = sdk.spatial.decodeOBJ(cube);
  const tree = sdk.createTree(), other = sdk.createTree();
  const size = { columns: 24, rows: 12 };
  const backdrop = layers => ({ layers, view: { size, time: 0n, background: [4, 6, 14, 255], fovDegrees: 70 } });
  const lattice = { kind: "stars", source: "lattice", cellSize: 12, radius: 80, perCell: 2 };
  try {
    const stack = tree.mountBoxLayout({ kind: "stack", fallback: { columns: { min: 24, max: 24 }, rows: { min: 12, max: 12 } } });
    const stars = tree.mountBackdrop(backdrop([lattice]), { parent: stack });
    tree.mountBackdrop(backdrop([]), { parent: stack });
    const node = tree.mountModelView({ mesh }, { parent: stack });
    tree.tick(0n);
    const look = mirror => {
      tree.setModelView(node, mirror ? { mesh, mirror } : { mesh });
      tree.publish(size);
      const cells = [];
      for (let y = 0; y < size.rows; y++) for (let x = 0; x < size.columns; x++) {
        const { glyph, style } = tree.frame.cell({ x, y });
        cells.push(JSON.stringify([glyph, style.foreground, style.background]));
      }
      return cells.join("\n");
    };
    const plain = look(), dark = look({ strength: 1 }), starry = look({ strength: 1, backdrop: stars });
    assert.ok(plain !== dark && dark !== starry && plain !== starry);
    assert.equal(look({ strength: 0, backdrop: stars }), plain);
    const foreign = other.mountBackdrop(backdrop([lattice]));
    for (const wrong of [{ strength: 1.5 }, { strength: -1 }, { strength: 1, backdrop: node }, { strength: 1, backdrop: foreign }]) {
      assert.throws(() => tree.setModelView(node, { mesh, mirror: wrong }), JSON.stringify(wrong.strength));
    }
  } finally {
    tree.close();
    other.close();
    mesh.close();
  }
});
