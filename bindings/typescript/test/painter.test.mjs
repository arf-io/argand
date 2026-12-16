import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";
import * as webgl from "../dist/webgl.js";

const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const page = JSON.parse(`[{"op":"panel","id":"base","fill":"#010203"},{"op":"box","id":"page","parent":"base","kind":"stack","item":{"growColumns":true,"growRows":true}},{"op":"shade","id":"s","parent":"page","shader":{"source":"void mainImage(out vec4 c, in vec2 at) { c = vec4(1.0, 0.0, 0.2, 1.0); }"},"recolor":{"pairs":[{"from":"#010203","to":"#405060"}]}}]`);
const red = [255, 0, 51, 255], beside = [0x40, 0x50, 0x60, 255];
const size = { columns: 12, rows: 4 };
const ground = scene => scene.render(size).cell({ x: 5, y: 2 }).style.background;

/** A painter of one's own: it fills with the uniform "ink", and refuses a source without mainImage. */
class Filler {
  programs = 0; compiled = 0; drawn = []; failing = false;
  compile(source) {
    if (!source.includes("mainImage")) throw Object.assign(new Error("0:1: no mainImage — Ω"), { name: "SourceError" });
    this.compiled++; this.programs++;
    return { source };
  }
  draw(program, frame, pixels) {
    assert.match(program.source, /mainImage/);
    assert.equal(pixels.length, frame.columns * frame.rows * 4);
    if (this.failing) throw new Error("gone");
    this.drawn.push(frame);
    const ink = frame.values.find(([name]) => name === "ink")?.[1] ?? [1, 0, 0.2];
    for (let i = 0; i < pixels.length; i += 4) pixels.set([...ink].map(v => Math.round(v * 255)).concat(255), i);
  }
  release(program) { assert.ok(program); this.programs--; }
}

test("a scene draws its shaders with a painter", async () => {
  const sdk = await loadArgand(wasm), scene = sdk.createScene(), painter = new Filler(), other = new Filler();
  scene.command(page);
  assert.deepEqual(ground(scene), beside);
  scene.setShaderPainter(painter);
  assert.deepEqual(ground(scene), red);
  const [first] = painter.drawn;
  assert.equal(first.columns / first.rows, 12 / 8);
  assert.deepEqual([first.time, first.frame], [0, 0]);
  scene.command({ ...page[2], shader: { ...page[2].shader, values: { ink: [0, 1, 0.4] } } });
  assert.deepEqual(ground(scene), [0, 255, 102, 255]);

  assert.throws(() => scene.command({ op: "shade", id: "t", parent: "page", shader: { source: "void main() {}" } }),
    error => error.code === 1 && /no mainImage — Ω/.test(scene.error));
  assert.deepEqual(ground(scene), [0, 255, 102, 255]);

  scene.setShaderPainter(other);
  assert.equal(painter.programs, 0);
  assert.deepEqual(ground(scene), [0, 255, 102, 255]);
  scene.setShaderPainter(undefined);
  assert.equal(other.programs, 0);
  assert.deepEqual(ground(scene), beside);
  scene.setShaderPainter(painter);
  ground(scene);
  assert.equal(painter.programs, 1);
  scene.close();
  assert.equal(painter.programs, 0);
  assert.throws(() => scene.setShaderPainter(painter), error => error.code === 5);
});

test("a picture that fails is the last, and a painter that cannot draw shows what is beside the shader", async () => {
  const sdk = await loadArgand(wasm), scene = sdk.createScene(), painter = new Filler();
  scene.command(page);
  painter.failing = true;
  scene.setShaderPainter(painter);
  assert.deepEqual(ground(scene), beside);
  scene.setShaderPainter({ compile() { throw new Error("no graphics processor"); }, draw() { assert.fail(); }, release() { assert.fail(); } });
  assert.deepEqual(ground(scene), beside);
  for (const wrong of [{}, { compile() {}, draw() {} }, { compile() {}, draw() {}, release() {}, load() {} }]) {
    assert.throws(() => scene.setShaderPainter(wrong), TypeError);
  }
  scene.close();
});

test("a model is given to a painter that draws models", async () => {
  const sdk = await loadArgand(wasm);
  for (const software of [false, true]) {
    const scene = sdk.createScene(), seen = [];
    let models = 0;
    class Models extends Filler {
      software = software;
      load(kind, vertices) { models++; seen.push([kind, vertices.length]); return { kind }; }
      drawModel(model, picture, pixels) {
        assert.equal(model.kind, 0);
        assert.equal(picture.view.length, 16);
        assert.equal(picture.project.length, 16);
        assert.equal(pixels.length, picture.columns * picture.rows * 4);
        for (let i = 0; i < pixels.length; i += 4) pixels.set(red, i);
      }
      unload(model) { assert.ok(model); models--; }
    }
    scene.command([{ op: "mesh", id: "solid", obj: "v -1 -1 0\nv 1 -1 0\nv 0 1 0\nf 1 2 3\n" }, { op: "model-view", id: "m", mesh: "solid" }]);
    scene.glyphStyle = "shapes";
    assert.equal(scene.glyphStyle, "shapes");
    assert.throws(() => { scene.glyphStyle = "letters"; }, error => error.code === 1);
    scene.setShaderPainter(new Models());
    const found = ground(scene);
    if (software) assert.equal(seen.length, 0);
    else {
      assert.deepEqual(seen, [[0, 3 * 28]]);
      assert.deepEqual(found, red);
      assert.equal(models, 1);
    }
    scene.close();
    assert.equal(models, 0);
  }
});

test("the browser's painter says so where there is no WebGL 2", () => {
  assert.throws(() => new webgl.Painter({ getContext: () => null }), /WebGL 2/);
  assert.equal(new webgl.SourceError("x").name, "SourceError");
});
