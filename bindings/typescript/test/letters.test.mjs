import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { Letters, loadArgand } from "../dist/index.js";

// After tests/consumer/letters.c.
const sdk = await loadArgand(await readFile(new URL("../dist/argand.wasm", import.meta.url)));
const ink = { foreground: [235, 240, 250, 255], background: [0, 0, 0, 0] };
const refused = { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" };
const { bold, italic, underline, strike, plain, all } = Letters;
const unknown = [16, bold | 256, 0xffffffff];
const at = (x, y = 0) => ({ x, y });

/** How the first letter of a word on the screen looks. */
function looks(frame, word) {
  for (let y = 0; y < frame.size.rows; y++) {
    const line = Array.from({ length: frame.size.columns }, (_, x) => frame.cell(at(x, y)).glyph || " ").join("");
    if (line.includes(word)) return frame.cell(at(line.indexOf(word), y)).letters;
  }
  throw new Error(`${word} is not on the screen`);
}

test("the marks together are all of them", () => assert.equal(bold | italic | underline | strike, all));

test("a component writes them and a cell reads them", () => {
  const tree = sdk.createTree(), marks = [bold, plain, italic | strike, all];
  try {
    tree.mountComponent({
      measure: () => ({ columns: 4, rows: 1 }),
      paint(paint) {
        marks.forEach((mark, x) => {
          paint.letters(mark);
          paint.glyph(at(x), "abcd"[x], 1, ink);
        });
      },
    });
    tree.publish({ columns: 5, rows: 1 });
    assert.deepEqual([0, 1, 2, 3, 4].map(x => tree.frame.cell(at(x)).letters), [...marks, plain]);
  } finally {
    tree.close();
  }
});

test("labels, headings and Markdown have them", () => {
  const tree = sdk.createTree(), size = { columns: 24, rows: 6 };
  try {
    const root = tree.mountBox("column");
    const label = tree.mountLabel("up", { parent: root }, ink, "https://example.org/one", bold | underline);
    tree.mountTable({ columns: [{ title: "Name" }], rows: [["ant"]], headerLetters: bold }, { parent: root });
    tree.mountMarkdown({ text: "**strong** *slant* ~~struck~~" }, { parent: root });
    tree.mountMarkdown({ text: "**alone**", plain: true }, { parent: root });
    tree.publish(size);
    assert.deepEqual(["up", "Name", "ant", "strong", "slant", "struck", "alone"].map(word => looks(tree.frame, word)),
      [bold | underline, bold, plain, bold, italic, strike, plain]);
    assert.equal(tree.frame.links()[0].address, "https://example.org/one");
    tree.setLabel(label, "up", ink, "", italic);
    tree.publish(size);
    assert.equal(looks(tree.frame, "up"), italic);
    // What is left out is gone.
    tree.setLabel(label, "up", ink);
    tree.publish(size);
    assert.equal(looks(tree.frame, "up"), plain);
  } finally {
    tree.close();
  }
});

test("a frame, a surface and a text have them", () => {
  const frame = sdk.createOffscreenFrame({ columns: 6, rows: 1 }), text = sdk.createText("t"), layout = sdk.createTextLayout(text);
  try {
    const surface = frame.surface();
    frame.letters(underline);
    frame.setGlyph(at(0), "a", 1, ink);
    surface.letters(italic);
    surface.glyph(at(1), "b", 1, ink);
    surface.paintText(at(2), layout, { base: { color: ink, letters: bold } });
    surface.letters(plain);
    surface.glyph(at(3), "c", 1, ink);
    assert.deepEqual([0, 1, 2, 3].map(x => frame.cell(at(x)).letters), [underline, italic, italic | bold, plain]);
  } finally {
    frame.close();
    layout.close();
    text.close();
  }
});

test("a mark that is none is refused and changes nothing", () => {
  const frame = sdk.createOffscreenFrame({ columns: 2, rows: 1 }), tree = sdk.createTree();
  try {
    frame.letters(strike);
    for (const mark of unknown) {
      assert.throws(() => frame.letters(mark), refused);
      assert.throws(() => frame.surface().letters(mark), refused);
      assert.throws(() => tree.mountLabel("x", {}, ink, "", mark), refused);
      assert.throws(() => tree.mountTable({ columns: [{ title: "Name" }], headerLetters: mark }), refused);
    }
    assert.throws(() => frame.letters(-1), RangeError);
    frame.setGlyph(at(0), "a", 1, ink);
    assert.equal(frame.cell(at(0)).letters, strike);
  } finally {
    frame.close();
    tree.close();
  }
});

test("a scene's frame says them, and a terminal gets those it knows", () => {
  const scene = sdk.createScene();
  try {
    scene.command({ op: "label", id: "l", text: "up", foreground: "#ffffff", bold: true, strike: true });
    const frame = scene.render({ columns: 4, rows: 1 });
    assert.equal(frame.cell(at(0)).letters, bold | strike);
    const sent = letters => {
      const chunks = [];
      sdk.writeAnsi(frame, 0n, { capabilities: { color: "mono", interactive: true, utf8: true, letters } }, bytes => { chunks.push(bytes); });
      const codes = [...Buffer.concat(chunks).toString().matchAll(/\x1b\[([0-9;]*)m/g)].flatMap(found => found[1].split(";"));
      return ["1", "3", "4", "9"].filter(code => codes.includes(code));
    };
    assert.deepEqual([undefined, bold, italic, all].map(sent), [[], ["1"], [], ["1", "9"]]);
    assert.throws(() => sent(16), refused);
  } finally {
    scene.close();
  }
});
