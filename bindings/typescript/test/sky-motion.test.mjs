import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand, NativeError, SceneError } from "../dist/index.js";

// Expectations ported from tests/consumer/sky_motion.c: twinkle levels, the stock star look as data, stock
// twinkling cells, a view that flies its plan, drift, a mounted backdrop that repaints itself and a document.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const sdk = await loadArgand(wasm);
const spatial = { skip: !sdk.availableComponents.includes("spatial") && "requires the spatial component" };
const W = 48, H = 16, size = { columns: W, rows: H };
const sky = [4, 6, 14, 255];
const warm = [[255, 190, 120, 255], [250, 120, 90, 255], [255, 235, 170, 255]];
const near = (a, b) => Math.abs(a - b) < 1e-9;

test("twinkle levels at known points", () => {
  assert.deepEqual(sdk.twinkleLevel(undefined, 5n, 0.3, 0.3), { level: 1, rise: 0 });
  const none = { shape: "none", periodUs: 1000000n, floor: 0.2 };
  assert.ok(sdk.twinkleValid(none) && sdk.twinkleLevel(none, 250000n).level === 1);
  assert.equal(sdk.twinkleLevel({ shape: "sine", floor: 0.2 }, 250000n).level, 1);
  const sine = { shape: "sine", periodUs: 1000000n, floor: 0.66, peak: 1 };
  let { level, rise } = sdk.twinkleLevel(sine, 250000n);
  assert.ok(near(level, 1) && near(rise, 1));
  ({ level, rise } = sdk.twinkleLevel(sine, 750000n));
  assert.ok(near(level, 0.66) && near(rise, 0));
  assert.ok(near(sdk.twinkleLevel(sine, 0n).level, 0.83));
  assert.ok(near(sdk.twinkleLevel(sine, 0n, 0.25).level, 1));
  assert.ok(near(sdk.twinkleLevel(sine, 1250000n).level, 1));
  const pulse = { shape: "pulse", periodUs: 2000000n, peak: 0.7 };
  assert.ok(near(sdk.twinkleLevel(pulse, 1000000n).level, 0.7) && sdk.twinkleLevel(pulse, 0n).level === 0);
  assert.ok(near(sdk.twinkleLevel(pulse, 500000n).level, 0.7 * Math.sin(Math.PI / 4) ** 8));
  assert.ok(sdk.twinkleLevel({ ...pulse, exponent: 1 }, 500000n).level > sdk.twinkleLevel(pulse, 500000n).level);
  const envelope = { shape: "envelope", periodUs: 1000000n, floor: 0.025, peak: 1, duty: 0.5, attack: 0.35 };
  assert.ok(near(sdk.twinkleLevel(envelope, 600000n).level, 0.025));
  ({ level, rise } = sdk.twinkleLevel(envelope, 87500n));
  assert.ok(near(level, 0.025 + 0.975 * 0.5) && near(rise, 0.5));
  assert.ok(sdk.twinkleLevel(envelope, 400000n).level < sdk.twinkleLevel(envelope, 300000n).level);
  const ranged = { shape: "sine", periodUs: 1000000n, periodRangeUs: 1000000n, peak: 1 };
  assert.ok(near(sdk.twinkleLevel(ranged, 375000n, 0, 0.5).level, 1));
  for (const bad of [{ shape: "sine", floor: 1.5 }, { shape: "sine", peak: -1 }, { shape: "pulse", exponent: -2 },
    { shape: "envelope", duty: 2 }]) {
    assert.ok(!sdk.twinkleValid(bad) && sdk.twinkleLevel(bad, 1n).level === 1);
  }
});

test("cell stars sample as a pure function", () => {
  const stars = { seed: 4, density: 0.5, glyphs: "*", color: [255, 255, 255, 255],
    twinkle: { shape: "sine", periodUs: 2000000n, floor: 0.2 } };
  assert.ok(sdk.cellStarsValid(stars) && !sdk.cellStarsValid({ density: 3 }));
  const samples = Array.from({ length: 40 }, (_, x) => sdk.sampleCellStars(stars, 0n, x, 0));
  const lit = samples.filter(star => star.visible);
  assert.ok(lit.length > 5 && lit.length < 35);
  assert.ok(lit.every(star => star.glyph === "*" && star.alpha > 0 && star.alpha <= 1));
  assert.deepEqual(samples, Array.from({ length: 40 }, (_, x) => sdk.sampleCellStars(stars, 0n, x, 0)));
  assert.throws(() => sdk.sampleCellStars({ density: 3 }, 0n, 0, 0), NativeError);
});

/* ---- Backdrops (spatial) ------------------------------------------------ */

const shot = frame => {
  const cells = [];
  for (let y = 0; y < H; ++y) for (let x = 0; x < W; ++x) cells.push(frame.cell({ x, y }));
  return cells;
};
const same = (a, b) => a.length === b.length && a.every((value, index) => value === b[index]);
// An empty sky cell is a space, or a block in the background's own color.
const drawn = cell => cell.glyph !== "" && cell.glyph !== " " && !same(cell.style.foreground, cell.style.background);
function compare(a, b) {
  let glyphs = 0, inks = 0, stars = 0;
  a.forEach((p, i) => {
    const q = b[i];
    if (drawn(p)) ++stars;
    if (p.glyph !== q.glyph) ++glyphs;
    else if (drawn(p) && !same(p.style.foreground, q.style.foreground)) ++inks;
  });
  return { glyphs, inks, stars };
}
const sameFrames = (a, b) => { const { glyphs, inks } = compare(a, b); return !glyphs && !inks; };
const countDrawn = a => a.filter(drawn).length;
const view = (time = 0n, more = {}) => ({ size, time, background: sky, fovDegrees: 70, ...more });
const lattice = (more = {}) => ({ kind: "stars", source: "lattice", cellSize: 12, radius: 80, perCell: 2, ...more });
const options = (layer, time, more) => ({ layers: [layer], view: view(time, more) });
function render(backdrop) {
  const frame = sdk.spatial.renderBackdrop(backdrop);
  try {
    return shot(frame);
  } finally {
    frame.close();
  }
}
const refused = backdrop => assert.throws(() => sdk.spatial.renderBackdrop(backdrop), error => error instanceof NativeError &&
  error.nativeName === "ARGAND_RESULT_INVALID_ARGUMENT");

function inPalette(color, palette) {
  return palette.some(p => {
    const alpha = (color[0] - sky[0]) / (p[0] - sky[0]);
    const at = channel => Math.abs(sky[channel] + alpha * (p[channel] - sky[channel]) - color[channel]) <= 2.5;
    return alpha > 0 && alpha <= 1.01 && at(1) && at(2);
  });
}

test("a stock starfield is still without a style and changes with a twinkle", spatial, () => {
  assert.equal(sdk.spatial.backdropAnimates(options(lattice(), 0n)), false);
  const still0 = render(options(lattice(), 0n)), still1 = render(options(lattice(), 3300000n));
  let { glyphs, inks, stars } = compare(still0, still1);
  assert.ok(stars > 20 && !glyphs && !inks);
  const style = { twinkle: { shape: "sine", periodUs: 4000000n, periodRangeUs: 5000000n, floor: 0.3, peak: 1 } };
  assert.ok(sdk.spatial.backdropAnimates(options(lattice({ style }), 0n)));
  const lit0 = render(options(lattice({ style }), 0n)), lit1 = render(options(lattice({ style }), 1700000n));
  ({ glyphs, inks, stars } = compare(lit0, lit1));
  assert.ok(!glyphs && inks > stars / 2);
  still0.forEach((cell, i) => { if (drawn(cell)) assert.ok(lit1[i].style.foreground[0] <= cell.style.foreground[0]); });

  const warmSky = render(options(lattice({ style: { palette: warm, glyph: "*" } }), 0n));
  warmSky.forEach((cell, i) => {
    assert.equal(drawn(cell), drawn(still0[i]));
    if (drawn(cell)) assert.ok(cell.glyph === "*" && inPalette(cell.style.foreground, warm), `${cell.glyph} ${cell.style.foreground}`);
  });
  assert.ok(countDrawn(warmSky) === countDrawn(still0) && countDrawn(still0) > 20);
  for (const cell of render(options(lattice({ style: { color: [90, 200, 255, 255], alpha: 0.5 } }), 0n)).filter(drawn)) {
    assert.ok(cell.style.foreground[2] > cell.style.foreground[0] && cell.style.foreground[2] <= 14 + (255 - 14) / 2 + 1);
  }
  const peaks = render(options(lattice({ style: { color: [40, 40, 255, 255], peak: [255, 40, 40, 255],
    twinkle: { shape: "sine", periodUs: 1000000n, floor: 1, peak: 1 } } }), 250000n)).filter(drawn);
  const reddish = peaks.filter(cell => cell.style.foreground[0] > cell.style.foreground[2]).length;
  assert.ok(reddish > 3 && peaks.length - reddish > 3);
  for (const bad of [{ alpha: 2 }, { glyph: "\x07" }, { twinkle: { shape: "sine", floor: 3 } }]) {
    refused(options({ kind: "stars", style: bad }, 0n));
  }
});

test("a cell layer draws the stock cell stars it samples", spatial, () => {
  const stars = { seed: 7, density: 0.1, glyphs: "✦+", palette: warm,
    twinkle: { shape: "pulse", periodUs: 2600000n, periodRangeUs: 5800000n, peak: 0.7 } };
  const cells = time => ({ layers: [{ kind: "cells", stars }], view: view(time) });
  assert.ok(sdk.spatial.backdropAnimates(cells(1300000n)));
  const a = render(cells(1300000n));
  let visibleNow = 0, placed = 0;
  for (let y = 0; y < H; ++y) for (let x = 0; x < W; ++x) {
    const star = sdk.sampleCellStars(stars, 1300000n, x, y);
    for (let t = 0n; t < 9000000n; t += 200000n) if (sdk.sampleCellStars(stars, t, x, y).visible) { ++placed; break; }
    const cell = a[y * W + x];
    if (!drawn(cell)) continue;
    ++visibleNow;
    assert.ok(star.visible && cell.glyph === star.glyph, `${x},${y}`);
  }
  assert.ok(placed > 45 && placed < 115 && visibleNow > 0 && visibleNow < placed, `${placed} ${visibleNow}`);
  const changed = compare(a, render(cells(2500000n)));
  assert.ok(changed.glyphs + changed.inks > 0);
  const stock = time => ({ layers: [{ kind: "cells" }], view: view(time) });
  const steady = compare(render(stock(0n)), render(stock(5000000n)));
  assert.ok(steady.stars > 5 && steady.stars < 60 && !steady.glyphs && !steady.inks);
  assert.equal(sdk.spatial.backdropAnimates(stock(0n)), false);
  refused({ layers: [{ kind: "cells", stars: { density: 1.5 } }], view: view() });
});

const steps = [{ kind: "cruise", durationUs: 2000000n, speed: 12 },
  { kind: "turn", durationUs: 2000000n, speed: 12, degrees: 60, bank: 20, coordinated: true }];

test("a view flies its plan and equals a render at the pose the flight function computes", spatial, () => {
  const plan = { kind: "steps", steps };
  assert.equal(sdk.spatial.flightDuration(plan), 4000000n);
  const flying = (time, exposureUs = 0n, layer = lattice()) =>
    options(layer, time, { flight: plan, flightStartUs: 500000n, exposureUs, camera: { position: { x: 500, y: 500, z: 500 },
      yaw: 0, pitch: 0, roll: 0 } });
  assert.ok(sdk.spatial.backdropAnimates(flying(0n)));
  const frames = [];
  for (const time of [0n, 500000n, 1500000n, 3400000n, 9000000n]) {
    const flown = render(flying(time));
    const pose = sdk.spatial.flightPose(plan, time > 500000n ? time - 500000n : 0n);
    assert.ok(sameFrames(flown, render(options(lattice(), time, { camera: pose }))), `at ${time}`);
    frames.push(flown);
  }
  assert.ok(sameFrames(frames[0], frames[1]));
  for (let i = 1; i < 4; ++i) assert.ok(!sameFrames(frames[i], frames[i + 1]));
  const noTrail = render(flying(1500000n, 400000n));
  assert.ok(sameFrames(noTrail, frames[2]));
  assert.ok(countDrawn(render(flying(1500000n, 400000n, lattice({ style: { trailAlpha: 0.6 } })))) > countDrawn(noTrail) + 10);
  assert.ok(Math.abs(sdk.spatial.flightPose({ kind: "cruise", cruiseSpeed: 9 }, 2000000n).position.z + 18) < 1e-9);
  const orbit = sdk.spatial.flightPose({ kind: "orbit", origin: { position: { x: 0, y: 0, z: 10 }, yaw: 0, pitch: 0, roll: 0 },
    orbit: { periodSeconds: 4 } }, 2000000n);
  assert.ok(Math.abs(orbit.position.x) < 1e-6 && Math.abs(orbit.position.z + 10) < 1e-6);
});

test("flight steps combine yaw, pitch and roll, and a plan repeats", spatial, () => {
  // Yaw at a fixed pitch is a helix: two turns come back above the start.
  const spiral = { kind: "steps", origin: { position: { x: 3, y: -1, z: 2 }, yaw: 25, pitch: 20, roll: 0 },
    steps: [{ kind: "cruise", durationUs: 8000000n, speed: 10, yaw: 720, roll: 720 }] };
  const end = sdk.spatial.flightPose(spiral, 8000000n), rise = 80 * Math.sin(20 * Math.PI / 180);
  assert.ok(Math.abs(end.position.x - 3) < 1e-12 && Math.abs(end.position.y + 1 - rise) < 1e-12 && Math.abs(end.position.z - 2) < 1e-12);
  const quarter = sdk.spatial.flightPose(spiral, 1000000n);
  assert.ok(Math.abs(quarter.yaw - 115) < 1e-9 && Math.abs(quarter.pitch - 20) < 1e-9 && Math.abs(quarter.roll - 90) < 1e-9);
  // A repeating there-and-back: a thousand passes go a thousand times as far.
  const origin = { position: { x: 2, y: 3, z: -4 }, yaw: 15, pitch: 5, roll: -10 };
  const weave = { kind: "steps", origin, repeat: true, steps: [{ kind: "cruise", durationUs: 1000000n, speed: 3, yaw: 40 },
    { kind: "cruise", durationUs: 1000000n, speed: 3, yaw: -40 }] };
  assert.equal(sdk.spatial.flightDuration(weave), 2000000n);
  const one = sdk.spatial.flightPose(weave, 2000000n).position, many = sdk.spatial.flightPose(weave, 2000000000n).position;
  for (const axis of ["x", "y", "z"]) {
    assert.ok(Math.abs((many[axis] - origin.position[axis]) - 1000 * (one[axis] - origin.position[axis])) < 1e-9, axis);
  }
  // A pass that keeps climbing repeats too: 10 degrees a second at speed 3 is a vertical circle.
  const there = sdk.spatial.flightPose({ kind: "steps", origin, repeat: true,
    steps: [{ kind: "cruise", durationUs: 1000000n, speed: 3, pitch: 10 }] }, 100000000n).position;
  const radius = 3 / (10 * Math.PI / 180), turned = (5 + 10 * 100) * Math.PI / 180, yaw = 15 * Math.PI / 180;
  const along = radius * (Math.sin(turned) - Math.sin(5 * Math.PI / 180)), up = radius * (Math.cos(5 * Math.PI / 180) - Math.cos(turned));
  assert.ok(Math.abs(there.x - (2 + along * Math.sin(yaw))) < 1e-7 && Math.abs(there.y - (3 + up)) < 1e-7 &&
    Math.abs(there.z - (-4 - along * Math.cos(yaw))) < 1e-7);
});

test("brighter stars take their own glyphs and streak by their light", spatial, () => {
  const plain = render(options(lattice(), 0n));
  const graded = render(options(lattice({ style: { glyphs: ["+", "x", "#"] } }), 0n));
  const changed = compare(plain, graded);
  assert.ok(changed.glyphs > 0 && changed.stars > 20);
  const streaks = trailByLight => render(options(lattice({ cull: "cube",
    drift: { velocity: { x: 0, y: 0, z: -30 }, trailUs: 200000n }, style: { trailAlpha: 0.6, trailByLight } }), 2000000n));
  assert.ok(!sameFrames(streaks(false), streaks(true)));
  refused(options(lattice({ style: { glyphs: ["a", "b", "c", "d"] } }), 0n));
});

test("stars drift under a still camera, wrap and leave streaks", spatial, () => {
  const layer = (drift, trailAlpha = 0) => lattice({ cull: "cube", drift, style: { trailAlpha } });
  const still = render(options(layer({}), 2000000n));
  const zero = { trailUs: 200000n };
  assert.ok(!sdk.spatial.backdropAnimates(options(layer(zero), 2000000n)));
  assert.ok(sameFrames(still, render(options(layer(zero), 2000000n))));
  const drift = { velocity: { x: 0, y: 0, z: -30 }, trailUs: 200000n };
  assert.ok(sdk.spatial.backdropAnimates(options(layer(drift), 2000000n)));
  const moved = render(options(layer(drift), 2000000n)), later = render(options(layer(drift), 2400000n));
  assert.ok(!sameFrames(still, moved) && !sameFrames(moved, later) && countDrawn(moved) > 20);
  assert.ok(countDrawn(render(options(layer(drift), 3600000000n))) > countDrawn(moved) / 2);
  assert.ok(countDrawn(render(options(layer(drift, 0.6), 2000000n))) > countDrawn(moved) + 10);
  refused(options(layer({ ...drift, wrap: -1 }), 2000000n));
});

test("a mounted backdrop flies, twinkles and schedules its own repaint", spatial, () => {
  const layers = [lattice({ style: { trailAlpha: 0.5, palette: warm, twinkle: { shape: "sine", periodUs: 9000000n, floor: 0.66 } } }),
    { kind: "cells", stars: { density: 0.04, glyphs: "+*", twinkle: { shape: "pulse", periodUs: 2600000n,
      periodRangeUs: 5800000n, peak: 0.7 } } }];
  const at = time => ({ layers, view: view(time, { flight: { kind: "steps", steps }, exposureUs: 120000n }) });
  const tree = sdk.createTree();
  try {
    const node = tree.mountBackdrop(at(0n), { focusable: false, hitTestable: false });
    const publish = (now, motion) => { tree.tick(now, motion); tree.publish(size); return shot(tree.frame); };
    const first = publish(0n);
    assert.ok(sameFrames(first, render(at(0n))));
    assert.equal(tree.nextUpdate, 16666n);
    const later = publish(2000000n);
    assert.ok(sameFrames(later, render(at(2000000n))) && !sameFrames(later, first));
    publish(2500000n, "reduced");
    assert.ok(sameFrames(publish(4000000n, "reduced"), render(at(2500000n))));
    tree.setBackdrop(node, options(lattice(), 0n));
    publish(5000000n);
    assert.equal(tree.nextUpdate, undefined);
  } finally {
    tree.close();
  }
});

test("a scene document flies and twinkles from fields", spatial, () => {
  const sceneShot = (scene, time) => { scene.advance(time); return shot(scene.render(size)); };
  const flight = sdk.createScene();
  try {
    flight.command({ op: "backdrop", id: "sky", layers: [{ kind: "stars", stars: { source: "lattice", cellSize: 12, radius: 80,
      perCell: 2, style: { trailAlpha: 0.5 } } }], view: { background: "#04060e", fovDegrees: 70,
      camera: { flight: { kind: "cruise", cruiseSpeed: 9 }, exposureUs: 120000 } } });
    const a = sceneShot(flight, 0n), b = sceneShot(flight, 1500000n), c = sceneShot(flight, 3000000n);
    assert.ok(!sameFrames(a, b) && !sameFrames(b, c) && countDrawn(b) > 10);
    const direct = options(lattice({ style: { trailAlpha: 0.5 } }), 1500000n,
      { flight: { kind: "cruise", cruiseSpeed: 9 }, exposureUs: 120000n });
    assert.ok(sameFrames(b, render(direct)));
  } finally {
    flight.close();
  }
  const twinkling = sdk.createScene();
  try {
    twinkling.command({ op: "backdrop", id: "sky", layers: [
      { kind: "stars", stars: { source: "lattice", cellSize: 12, radius: 80, perCell: 2, style: { glyph: "*",
        palette: ["#ffbe78", "#fa785a", "#ffebaa"], twinkle: { shape: "sine", periodUs: 4000000, periodRangeUs: 5000000, floor: 0.3 } } } },
      { kind: "cells", cells: { stars: { seed: 7, density: 0.1, glyphs: "+.", color: "#9fd8ff",
        twinkle: { shape: "pulse", periodUs: 2600000, periodRangeUs: 5800000, peak: 0.7 } } } }],
    view: { background: "#04060e", fovDegrees: 70 } });
    const a = sceneShot(twinkling, 0n), b = sceneShot(twinkling, 1700000n);
    const { glyphs, inks, stars } = compare(a, b);
    assert.ok(stars > 20 && glyphs + inks > stars / 3);
    const marks = b.filter(drawn).map(cell => cell.glyph);
    assert.ok(marks.every(mark => "*+.".includes(mark) && mark.length === 1) && marks.filter(mark => mark === "*").length > 10);
  } finally {
    twinkling.close();
  }
  const refusedScene = sdk.createScene();
  try {
    assert.throws(() => refusedScene.command({ op: "backdrop", id: "sky", layers: [{ kind: "stars",
      stars: { style: { twinkle: { shape: "sine", floor: 4 } } } }] }), error => error instanceof SceneError && /floor/.test(error.message));
  } finally {
    refusedScene.close();
  }
});
