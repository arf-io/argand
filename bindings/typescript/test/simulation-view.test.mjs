import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// The pond and basin scenes and checks of two_views() in tests/consumer/simulation_view.c.
// The reference hashes are of that file's render_alone() at 2.5 s, 40 x 16, from a native
// build against this SDK, in its cells_of() text format.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const reference = {
  pond: "ceecc234b3745f23c56a59fda2b504e47c205b4fcd217d4fc6dd64179a2bf9e4",
  basin: "b5def20ba512b1cb88e9151e1799f01f109762e7db6680ad68c2d6dc7d101a07",
};
const v = (x, y, z) => ({ x, y, z });
const water = [23, 103, 134, 255], stone = [154, 140, 115, 255], gold = [245, 182, 66, 255], ink = [113, 194, 188, 255];

function pond(secondBody) {
  const triangles = [];
  for (let z = 0; z < 4; z++) for (let x = 0; x < 4; x++) {
    const a = v(-4 + x * 2, 0, -4 + z * 2), b = v(a.x + 2, 0, a.z), c = v(a.x, 0, a.z + 2), d = v(b.x, 0, c.z);
    triangles.push({ vertices: [a, c, b], color: water, alpha: 1, surface: 1 }, { vertices: [b, c, d], color: water, alpha: 1, surface: 1 });
  }
  triangles.push({ vertices: [v(5, 0, -3), v(9, 2, -3), v(9, 2, 3)], color: stone, alpha: 0.8, surface: 2 },
    { vertices: [v(5, 0, -3), v(9, 2, 3), v(5, 0, 3)], color: stone, alpha: 0.8, surface: 2 });
  const waves = [{ amplitude: 0.2, kx: 0.5, kz: 0.2, omega: 1.3 }, { amplitude: 0.1, kx: -0.3, kz: 0.6, omega: 0.8, phase: 1 }];
  const surfaces = [
    { id: 1, response: { wetnessGain: 0.01, evaporation: 0.04 }, darkening: 0.35, restitution: 0.15, friction: 0.15, waves,
      foam: true, foamOptions: { sourceRate: 0.6, curvatureThreshold: 0.01, decay: 0.5, impactGain: 0.08 },
      foamColor: [226, 242, 239, 255], flow: 1, referenceFlux: 2 },
    { id: 2, restitution: 0.25, friction: 0.4, settleSpeed: 0.6,
      deposits: { maxIndividual: 4, maxTiles: 4, overflow: "ARGAND_DEPOSIT_MERGE_TO_TILE" } },
  ];
  const bodies = [{ id: 1, surface: 1, sphere: { radius: 0.5, mass: 260, drag: 3 }, position: v(-1, 0, 0), color: gold },
    { id: 2, surface: 1, sphere: { radius: 0.4, mass: 130, drag: 3 }, position: v(1.5, 0, 1), color: ink }];
  const emitters = [
    { id: 1, seed: 11, count: 60, runningUs: 2000000, lifeMinUs: 1000000, lifeMaxUs: 1000000, position: v(0, 3, 0),
      extent: v(6, 0, 6), velocity: v(0, -8, 0), gravity: v(0, -9.81, 0), sizeMin: 0.05, sizeMax: 0.08, collision: true,
      wets: true, colliders: [1], contact: "ARGAND_SIM_CONTACT_SPLASH", alpha: 1, trailUs: 60000, color: ink, sampling: "braille" },
    { id: 2, seed: 12, count: 20, runningUs: 2000000, lifeMinUs: 4000000, lifeMaxUs: 4000000, position: v(7, 6, 0),
      extent: v(3, 0, 4), velocity: v(0, -6, 0), gravity: v(0, -2, 0), sizeMin: 0.3, sizeMax: 0.5, collision: true, deposit: true,
      colliders: [2], contact: "ARGAND_SIM_CONTACT_REST", motion: 1, flutterHz: 1.4, flutter: 0.5, alpha: 0.95, color: gold,
      sampling: "braille" },
    { id: 3, seed: 13, rate: 20, runningUs: 3000000, lifeMinUs: 2000000, lifeMaxUs: 2000000, shape: "ARGAND_SIM_SHAPE_ELLIPSOID",
      position: v(-6, 4, -4), extent: v(2, 1, 2), velocity: v(0, -3, 0), gravity: v(0, -6, 0), sizeMin: 0.2, sizeMax: 0.3,
      collision: true, floor: true, deposit: true, contact: "ARGAND_SIM_CONTACT_REST", alpha: 1, color: stone, sampling: "halfBlock" },
  ];
  const flows = [{ id: 1, stages: [{ transitUs: 200000, residenceUs: 400000 }], rates: [{ atUs: 0, rate: 1 }, { atUs: 1000000, rate: 3 }],
    method: "ARGAND_FLOW_STEP_EXPONENTIAL" }];
  return { background: [8, 19, 34, 255], sampling: "braille", meshSampling: "halfBlock",
    camera: { position: v(0, 10, 16), pitch: -30, fov: 60 },
    floor: { enabled: true, visible: true, restitution: 0.18, friction: 0.65, settleSpeed: 0.6, cellSize: 3, alpha: 0.15,
      deposits: { maxIndividual: 8, maxTiles: 8, overflow: "ARGAND_DEPOSIT_MERGE_TO_TILE" }, sampling: "halfBlock",
      lineColor: [84, 123, 119, 255], matteColor: [55, 66, 56, 255] },
    triangles, surfaces, flows, bodies: secondBody ? bodies : bodies.slice(0, 1), emitters };
}

function basin() {
  const scene = pond(false);
  return { ...scene, background: [16, 24, 32, 255],
    triangles: [{ vertices: [v(-4, 0, -3), v(-4, 0, 3), v(4, 0, -3)], color: stone, alpha: 1, surface: 1 },
      { vertices: [v(4, 0, -3), v(-4, 0, 3), v(4, 0, 3)], color: stone, alpha: 1, surface: 1 }],
    surfaces: [{ id: 1, darkening: 0.6 }], bodies: [], emitters: [],
    sinks: [{ surface: 1, flow: 1, fraction: 0.8, capacity: 3, evaporationUs: 1500000, createdUs: 500000 }],
    camera: { position: v(0, 8, 8), pitch: -45, span: 12, orthographic: true } };
}

const hex = value => value.toString(16).padStart(2, "0");
function cells(frame, origin, size) {
  let out = "";
  for (let y = 0; y < size.rows; y++) for (let x = 0; x < size.columns; x++) {
    const { glyph, style } = frame.cell({ x: origin.x + x, y: origin.y + y });
    out += glyph + [...style.foreground.slice(0, 3), ...style.background.slice(0, 3)].map(hex).join("") + "|";
  }
  return out;
}

test("the stock simulation view renders the C scenes cell for cell, side by side and in pieces", async () => {
  const sdk = await loadArgand(wasm);
  if (!sdk.availableComponents.includes("simulation")) return;
  const size = { columns: 40, rows: 16 };
  const alone = {};
  for (const [name, scene] of [["pond", pond(true)], ["basin", basin()]]) {
    const tree = sdk.createTree();
    try {
      tree.mountSimulationView({ simulation: scene });
      // The mount's arrays live in a call arena that is freed on return: scribble over
      // freed memory so a borrowed pointer would change the render.
      for (let i = 0; i < 8; i++) {
        const arena = sdk.raw.openArena();
        const block = arena.allocate(1 << 16);
        arena.write(block, new Uint8Array(1 << 16).fill(0xff));
        arena.close();
      }
      tree.tick(2500000n);
      tree.publish(size);
      alone[name] = cells(tree.frame, { x: 0, y: 0 }, size);
      assert.equal(createHash("sha256").update(alone[name]).digest("hex"), reference[name], name);
    } finally {
      tree.close();
    }
  }
  assert.notEqual(alone.pond, alone.basin);
  const fixed = { columns: { min: 40, max: 40 }, rows: { min: 16, max: 16 } };
  for (const pieces of [1, 2]) {
    const tree = sdk.createTree();
    try {
      const row = tree.mountBoxLayout({ kind: "row", fallback: fixed });
      const a = tree.mountSimulationView({ simulation: pond(true) }, { parent: tree.mountBoxLayout({ kind: "stack", fallback: fixed }, { parent: row }) });
      const b = tree.mountSimulationView({ simulation: basin() }, { parent: tree.mountBoxLayout({ kind: "stack", fallback: fixed }, { parent: row }) });
      if (pieces === 2) for (let t = 0n; t < 2500000n; t += 370000n) {
        tree.tick(t);
        tree.publish({ columns: 80, rows: 16 });
      }
      tree.tick(2500000n);
      tree.publish({ columns: 80, rows: 16 });
      assert.equal(cells(tree.frame, { x: 0, y: 0 }, size), alone.pond);
      assert.equal(cells(tree.frame, { x: 40, y: 0 }, size), alone.basin);
      assert.deepEqual(tree.simulationClock(a), { step: 300n, atUs: 2500000n });
      assert.equal(tree.simulationParticleCount(b), 0);
      assert.ok(tree.simulationParticleCount(a) > 0);
    } finally {
      tree.close();
    }
  }
  const tree = sdk.createTree();
  try {
    assert.throws(() => tree.mountSimulationView({ simulation: { painters: { shade: () => undefined } } }), TypeError);
    assert.throws(() => tree.mountSimulationView({ simulation: { nonsense: 1 } }), TypeError);
  } finally {
    tree.close();
  }
});
