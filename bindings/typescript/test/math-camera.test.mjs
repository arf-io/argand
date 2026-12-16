import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from numerics() in tests/consumer/cell_layer.c,
// hue_and_hash() in text_effect_options.c and basis_and_orientation() in camera_rig.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const near = (a, b, tolerance) => Math.abs(a - b) <= tolerance;

test("bundled deterministic math matches the C checks", async () => {
  const { math } = await loadArgand(wasm);
  assert.deepEqual([math.hash32(0), math.hash32(1), math.hash32(2030)], [0, 1753845952, 4243534956]);
  assert.deepEqual([math.tableSin(0), math.tableSin(90), math.tableCos(0)], [0, 1, 1]);
  assert.ok(near(math.tableSin(30), 0.5, 1e-6) && near(math.tableSin(-30), -0.5, 1e-6));
  assert.ok(near(math.seriesSin(Math.PI / 6), 0.5, 1e-15));
  assert.ok(near(math.seriesCos(2.5), Math.cos(2.5), 1e-14) && near(math.seriesSin(-7.25), Math.sin(-7.25), 1e-14));
  assert.ok(near(math.seriesExpNegative(1), Math.exp(-1), 1e-15) && math.seriesExpNegative(746) === 0);
  assert.ok(Number.isNaN(math.seriesExpNegative(-1)));
  assert.ok(near(math.seriesPow(0.5, 0.65), 0.5 ** 0.65, 1e-13) && math.seriesPow(0, 0) === 1 && math.seriesPow(0, 2) === 0);
  assert.ok(near(math.seriesPowUnit(0.3, 1.8), 0.3 ** 1.8, 1e-13) && math.seriesPowUnit(2, 3) === 1);
  assert.ok(near(math.newtonSqrt(2), Math.SQRT2, 1e-15) && math.newtonSqrt(-4) === 0);
  for (const x of [0.1, 1, 2.5, -7.25]) {
    assert.ok(near(math.sin(x), Math.sin(x), 1e-15) && near(math.cos(x), Math.cos(x), 1e-15), String(x));
  }
  assert.ok(near(math.atan2(1, -1), Math.atan2(1, -1), 1e-15) && near(math.hypot(3, 4), 5, 0));
  assert.ok(near(math.sinDegrees(30, { source: "bundled" }), 0.5, 1e-15));
  assert.ok(near(math.cosDegrees(60, { source: "table" }), 0.5, 1e-6));
  assert.throws(() => math.sinDegrees(1, { source: "abacus" }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
});

test("camera poses give an orthonormal basis, recover their angles and convert to a spatial camera", async () => {
  const { spatial, availableComponents } = await loadArgand(wasm);
  if (!availableComponents.includes("spatial")) return;
  const zero = spatial.cameraPoseBasis({ position: { x: 0, y: 0, z: 0 }, yaw: 0, pitch: 0, roll: 0 });
  assert.deepEqual([zero.right.x, zero.up.y, zero.forward.z], [1, 1, -1]);
  const dot = (a, b) => a.x * b.x + a.y * b.y + a.z * b.z;
  const poses = [{ position: { x: 1, y: 2, z: 3 }, yaw: 30, pitch: 20, roll: 10 },
    { position: { x: 0, y: 0, z: 0 }, yaw: -170, pitch: -60, roll: 175 },
    { position: { x: 5, y: 0, z: 0 }, yaw: 90, pitch: 0, roll: -45 }];
  for (const pose of poses) {
    const { right, up, forward } = spatial.cameraPoseBasis(pose);
    assert.ok(near(dot(right, up), 0, 1e-14) && near(dot(right, forward), 0, 1e-14) && near(dot(up, forward), 0, 1e-14));
    const back = spatial.cameraPoseOrient({ ...pose, yaw: 0, pitch: 0, roll: 0 }, right, forward);
    for (const key of ["yaw", "pitch", "roll"]) assert.ok(near(back[key], pose[key], 1e-11), key);
  }
  const camera = spatial.cameraPoseToSpatial(poses[0]);
  const { forward } = spatial.cameraPoseBasis(poses[0]);
  assert.deepEqual(camera.backward, { x: -forward.x, y: -forward.y, z: -forward.z });
  assert.ok(near(spatial.wrapDegrees(190), -170, 1e-12) && spatial.wrapDegrees(-180) === -180);
});
