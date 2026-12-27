import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { crc32, deflateSync } from "node:zlib";
import { loadArgand, PictureError, pictureWays } from "../dist/index.js";

// After tests/consumer/picture.c, picture_view.c and present_pictures.c. The files are made here.
const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
const red = [255, 0, 0, 255], blue = [0, 0, 255, 255], green = [0, 255, 0, 255];
const size = (columns, rows) => ({ columns, rows });
const rect = (x, y, columns, rows) => ({ origin: { x, y }, size: size(columns, rows) });
const code = name => ({ nativeName: `ARGAND_RESULT_${name}` });

function png(width, height, at) {
  const word = value => Buffer.from(new Uint8Array(new Uint32Array([value]).buffer)).reverse();
  const part = (kind, body) => {
    const named = Buffer.concat([Buffer.from(kind), body]);
    return Buffer.concat([word(body.length), named, word(crc32(named))]);
  };
  const rows = Array.from({ length: height }, (_, y) => [0, ...Array.from({ length: width }, (_, x) => at(x, y)).flat()]).flat();
  return new Uint8Array(Buffer.concat([Buffer.from("\x89PNG\r\n\x1a\n", "latin1"),
    part("IHDR", Buffer.concat([word(width), word(height), Buffer.from([8, 6, 0, 0, 0])])),
    part("IDAT", deflateSync(Buffer.from(rows))), part("IEND", Buffer.alloc(0))]));
}
const plain = (width, height, color) => png(width, height, () => color);
const closing = (...owned) => () => owned.forEach(one => one.close());

test("a file is read with its pixels", t => {
  const file = png(3, 2, (x, y) => [x * 100, y * 200, 7, 255 - x]);
  assert.equal(sdk.sniffPicture(file), "png");
  assert.equal(sdk.sniffPicture(new TextEncoder().encode("hello")), "unknown");
  const picture = sdk.decodePicture(file);
  t.after(closing(picture));
  assert.deepEqual(picture.report, { format: "png", width: 3, height: 2, frames: 1, reason: "" });
  const { id, ...info } = picture.info;
  assert.ok(id > 0n);
  assert.deepEqual(info, { format: "png", width: 3, height: 2, frames: 1, loops: 1, durationUs: 0n, transparent: true });
  const pixels = picture.pixels();
  assert.equal(pixels.length, 24);
  assert.deepEqual([...pixels.slice(20)], [200, 200, 7, 253]);
  assert.throws(() => picture.pixels(1));
});

test("what is no picture, or too large, is refused with a reason", t => {
  const file = plain(30, 20, red);
  for (const [bytes, limits, name] of [[new Uint8Array(), {}, 1], [new TextEncoder().encode("no picture"), {}, 1], [file.slice(0, 20), {}, 1],
    [file, { side: 29 }, 2], [file, { pixels: 599n }, 2]]) {
    assert.throws(() => sdk.decodePicture(bytes, limits), error => error instanceof PictureError && error.code === name &&
      error.report.reason.length > 0 && error.message === error.report.reason);
  }
  assert.throws(() => sdk.decodePictureFrames([]), PictureError);
  assert.throws(() => sdk.decodePictureFrames([{ bytes: file }, { bytes: plain(30, 21, red) }]), /size/);
  assert.throws(() => sdk.pictureFromPixels({ pixels: [red, red, red], size: size(2, 2), stride: 2 }), code("INSUFFICIENT_BUFFER"));
  const picture = sdk.decodePicture(file), box = size(2, 1), cell = size(8, 16);
  t.after(closing(picture));
  for (const look of [{ fit: "squeeze" }, { alignX: 1.5 }, { transparency: 2 }, { crop: { x: 1 } }]) {
    assert.throws(() => picture.draw({ box, cell, look }), JSON.stringify(look));
  }
  assert.equal(picture.draw({ box, cell, area: rect(0, 0, 0, 4) }).length, 0);
  assert.throws(() => picture.draw({ box, cell, area: rect(0, 0, 2 ** 31, 2 ** 31) }), code("OUT_OF_RANGE"));
  picture.close();
  picture.close();
  assert.throws(() => picture.info, code("STALE_REFERENCE"));
});

test("it is drawn, measured and played", t => {
  const two = sdk.pictureFromPixels({ pixels: [red, blue], size: size(2, 1), stride: 2 });
  const film = sdk.decodePictureFrames([{ bytes: plain(4, 4, red) }, { bytes: plain(4, 4, green), durationUs: 40000n }], 3);
  t.after(closing(two, film));
  assert.equal(two.report, undefined);
  const look = { fit: "stretch", nearest: true }, cell = size(4, 8);
  const drawn = two.draw({ box: size(2, 1), cell, look, area: rect(3, 0, 2, 8) });
  assert.deepEqual([[...drawn.slice(-8, -4)], [...drawn.slice(-4)]], [red, blue]);
  assert.equal(two.draw({ box: size(2, 1), cell }).length, 8 * 8 * 4);
  assert.deepEqual(sdk.pictureCells(160, 160), size(20, 10));
  assert.deepEqual(sdk.pictureCells(160, 160, size(10, 10), 6), size(6, 6));
  const { format, frames, loops, durationUs } = film.info;
  assert.deepEqual([format, frames, loops, durationUs], ["frames", 2, 3, 140000n]);
  assert.deepEqual([...film.pixels(1).slice(0, 4)], green);
  assert.deepEqual(film.playAt(50000n, "once"), { frame: 0, remainingUs: 50000n });
  assert.deepEqual(film.playAt(900000n, "once"), { frame: 1, remainingUs: 0n });
  assert.deepEqual(film.playAt(60000n, "forever", 2), { frame: 1, remainingUs: 10000n });
  assert.throws(() => film.playAt(0n, "backwards"));
});

test("a tree shows it and holds it", t => {
  const tree = sdk.createTree(), picture = sdk.decodePicture(png(32, 32, x => x < 16 ? red : blue));
  t.after(closing(tree));
  assert.deepEqual(tree.cellPixels, size(0, 0));
  tree.cellPixels = size(10, 20);
  assert.deepEqual(tree.cellPixels, size(10, 20));
  assert.throws(() => { tree.cellPixels = size(10, 0); });
  const node = tree.mountPicture({ picture, preferred: size(8, 0) });
  picture.close();
  tree.tick(1n);
  tree.publish(size(8, 4));
  const place = tree.frame.picture({ x: 6, y: 2 });
  assert.deepEqual([place.tile, place.box, place.cell, place.ground], [{ x: 6, y: 2 }, size(8, 4), size(10, 20), [0, 0, 0, 0]]);
  assert.deepEqual([...place.picture.draw({ ...place, area: rect(60, 40, 10, 20) }).slice(0, 4)], blue);
  place.picture.close();
  const kept = tree.frame.copy();
  t.after(closing(kept));
  assert.throws(() => tree.configurePicture(node, { picture }), code("STALE_REFERENCE"));
  assert.throws(() => tree.configurePicture(node, { speed: -1 }));
  tree.configurePicture(node, { background: green });
  tree.tick(2n);
  tree.publish(size(8, 4));
  assert.equal(tree.frame.picture({ x: 6, y: 2 }), undefined);
  assert.deepEqual(tree.frame.cell({ x: 6, y: 2 }).style.background, green);
  const still = kept.picture({ x: 1, y: 0 });
  assert.deepEqual(still.tile, { x: 1, y: 0 });
  still.picture.close();
});

test("components, surfaces and scenes show it", t => {
  const picture = sdk.decodePicture(plain(16, 16, blue)), tree = sdk.createTree(), canvas = sdk.createOffscreenFrame(size(4, 2));
  const scene = sdk.createScene(), screen = sdk.createOffscreenFrame(size(10, 6));
  t.after(closing(tree, canvas, scene, screen, picture));
  const at = { x: 3, y: 1 }, shows = frame => {
    const place = frame.picture(at);
    place?.picture.close();
    return place?.tile;
  };
  tree.mountComponent({ measure: () => size(4, 2), paint: (paint, assigned) => paint.picture({ origin: { x: 0, y: 0 }, size: assigned }, picture) });
  tree.publish(size(4, 2));
  assert.deepEqual(shows(tree.frame), at);
  const surface = canvas.surface();
  surface.picture(rect(0, 0, 4, 2), picture, { characters: true, sampling: "halfBlock" }, 7n);
  assert.equal(shows(canvas), undefined);
  assert.equal(canvas.cell(at).owner, 7n);
  surface.picture(rect(0, 0, 4, 2), picture);
  assert.deepEqual(shows(canvas), at);
  assert.throws(() => surface.picture(rect(0, 0, 4, 2), picture, { frame: 4 }));

  scene.cellPixels = size(8, 16);
  assert.deepEqual(scene.cellPixels, size(8, 16));
  scene.command({ op: "image", id: "blue", base64: Buffer.from(plain(16, 16, blue)).toString("base64") });
  scene.command({ op: "image-view", id: "view", image: "blue" });
  scene.advance(1000n);
  const frame = scene.render(size(4, 2));
  assert.deepEqual(shows(frame), at);
  // Laid into a larger frame, it brings its pictures along, and the scene is free again.
  screen.surface().compose([{ source: frame, region: rect(0, 0, 4, 2), position: { x: 3, y: 2 } }]);
  const place = screen.picture({ x: 4, y: 2 });
  assert.deepEqual(place.tile, { x: 1, y: 0 });
  place.picture.close();
  scene.advance(2000n);
  assert.throws(() => screen.surface().compose([{ source: frame, region: rect(0, 0, 4, 2), position: { x: 0, y: 0 } }]), code("STALE_REFERENCE"));
});

test("a terminal gets the pixels in its own way", t => {
  const picture = sdk.decodePicture(plain(32, 32, red)), canvas = sdk.createOffscreenFrame(size(6, 4));
  t.after(closing(canvas, picture));
  canvas.surface().picture(rect(0, 0, 4, 2), picture);
  assert.deepEqual(pictureWays, ["characters", "ask", "kitty", "iterm", "sixel"]);
  const capabilities = { color: "truecolor", interactive: true, utf8: true, halfBlocks: true };
  for (const [way, start] of [["kitty", "\x1b_G"], ["iterm", "\x1b]1337;"], ["sixel", "\x1bP"], ["characters", "\x1b["]]) {
    const options = { capabilities: { ...capabilities, pictures: { way, cell: size(8, 16) } }, matte: [0, 0, 0, 255] };
    const diff = sdk.createAnsiDiff(), sent = [], write = bytes => { sent.push(Buffer.from(bytes)); };
    diff.present(canvas, options, write);
    for (let turn = 0; diff.pending; turn++) {
      assert.ok(turn < 100, way);
      diff.present(canvas, options, write);
    }
    const text = Buffer.concat(sent).toString("latin1"), stats = diff.stats;
    assert.ok(text.includes(start), way);
    assert.equal(/\x1b_G|\x1b\]1337;|\x1bP/.test(text), way !== "characters");
    assert.equal(stats.pictureWay, way);
    assert.equal(stats.pictures > 0n, way !== "characters");
    assert.equal(stats.bytes, BigInt(text.length));
    sent.length = 0;
    diff.present(canvas, options, write);
    assert.equal(sent.length, 0, "an unchanged frame writes nothing");
    diff.dropPictures(options, write);
    assert.equal(Buffer.concat(sent).includes("a=d"), way === "kitty");
    diff.invalidate();
    assert.throws(() => diff.present(canvas, options, () => { throw new Error("the line is down"); }), /the line is down/);
    assert.throws(() => diff.present(canvas, options, undefined), code("INVALID_ARGUMENT"));
    assert.throws(() => diff.setTolerance(200));
    diff.setTolerance(1);
    diff.close();
    assert.throws(() => diff.pending, code("STALE_REFERENCE"));
  }
  const diff = sdk.createAnsiDiff();
  t.after(closing(diff));
  assert.throws(() => diff.present(canvas, { capabilities: { ...capabilities, pictures: { way: "crayons" } } }, () => {}), code("INVALID_ARGUMENT"));
});

test("a terminal is asked how it shows pictures", t => {
  const decoder = sdk.createInputDecoder();
  t.after(closing(decoder));
  let asked = "";
  const write = bytes => { asked += Buffer.from(bytes).toString("latin1"); };
  assert.equal(decoder.picturesAnswered(0n, write).answer, "unasked");
  decoder.askPictures(0n, write);
  assert.ok(asked.includes("\x1b[c"));
  const say = text => {
    for (let rest = new Uint8Array(Buffer.from(text, "latin1")); rest.length;) {
      const read = decoder.read(rest, 1000n);
      assert.notEqual(read.status, "ready", "an answer became an event");
      rest = rest.slice(read.consumed);
    }
  };
  say("\x1b[6;20;10t\x1b[?62;4c");
  let said = decoder.picturesAnswered(1000n, write, { stepPixels: 1234 });
  for (let turn = 0; said.answer === "waiting" && turn < 4; turn++) {
    say("\x1b[?62;4c");
    said = decoder.picturesAnswered(2000n, write, { stepPixels: 1234 });
  }
  assert.equal(said.answer, "answered");
  assert.deepEqual([said.pictures.way, said.pictures.cell, said.pictures.stepPixels], ["sixel", size(10, 20), 1234]);
  assert.throws(() => decoder.askPictures(0n, undefined), code("INVALID_ARGUMENT"));
});
