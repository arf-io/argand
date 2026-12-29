import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Code in color and Markdown that arrives, after tests/consumer/code.c and markdown.c.
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const ink = letter => [letter.charCodeAt(0), 0, 0, 255];

/** The rows of a frame without the spaces behind them, and for each cell its foreground's red as a letter. */
function rows(tree, columns, height) {
  tree.publish({ columns, rows: height });
  const seen = [], inks = [];
  for (let y = 0; y < height; ++y) {
    let row = "", colors = "";
    for (let x = 0; x < columns; ++x) {
      const cell = tree.frame.cell({ x, y }), blank = !cell.glyph || cell.glyph === " ";
      row += blank ? " " : cell.glyph;
      colors += blank ? " " : String.fromCharCode(cell.style.foreground[0]);
    }
    seen.push(row.trimEnd());
    inks.push(colors.trimEnd());
  }
  return [seen.join("/").replace(/\/+$/, ""), inks.join("/").replace(/\/+$/, "")];
}

test("code has its colors, numbers and a language of one's own", async () => {
  const tree = (await loadArgand(source)).createTree();
  try {
    const style = { plain: ink("."), comment: ink("c"), keyword: ink("k"), type: ink("t"), number: ink("0"), function: ink("f"), numbers: ink("N") };
    const text = "int a; // b\n\tf(7)";
    const node = tree.mountCode({ text, language: "C", style, numbers: true, firstNumber: 9, tabStop: 2 });
    assert.deepEqual(rows(tree, 20, 3), [" 9  int a; // b/10    f(7)", " N  ttt .. cc c/NN    f.0."]);
    tree.configureCode(node, { text, language: "pond", languages: [{ names: "pond", keywords: "a" }], style });
    assert.equal(rows(tree, 20, 1)[1], "... k. .. .");
    assert.throws(() => tree.configureCode(node, { text, language: "klingon" }));
  } finally {
    tree.close();
  }
});

test("Markdown arrives in pieces and is replaced", async () => {
  const tree = (await loadArgand(source)).createTree();
  try {
    const style = { text: ink("."), marks: ink("m"), headings: [ink("1")], strong: ink("S"), emphasis: ink("E"), link: ink("L"), code: ink("C") };
    const node = tree.mountMarkdown({ text: "# A\n- *b* **c", open: true, style, ascii: true });
    assert.deepEqual(rows(tree, 12, 6), ["A/============//- b c", "1/mmmmmmmmmmmm//m E S"]);
    // The two bytes of one letter come one after the other.
    tree.appendMarkdown(node, Uint8Array.of(0xc3), true);
    tree.appendMarkdown(node, Uint8Array.of(0xa9, ...new TextEncoder().encode("** [d](e)")));
    assert.deepEqual(rows(tree, 12, 6), ["A/============//- b c\u00e9 d", "1/mmmmmmmmmmmm//m E SS L"]);
    assert.deepEqual(tree.markdown(node), { bytes: 24, blocks: 2, open: false });
    assert.throws(() => tree.appendMarkdown(node, Uint8Array.of(0xff), true));
    tree.setMarkdown(node, "`x`");
    assert.deepEqual(rows(tree, 12, 2), ["x", "C"]);
    tree.configureMarkdown(node, { text: "a|b\n-|-\n", style, ascii: true });
    assert.equal(rows(tree, 12, 3)[0], "a | b/--+--");
    assert.throws(() => tree.configureMarkdown(node, { text: "x", style: { headings: Array(7).fill(ink("1")) } }), RangeError);
  } finally {
    tree.close();
  }
});
