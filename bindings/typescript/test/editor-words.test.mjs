import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { EditorAction, loadArgand } from "../dist/index.js";
const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("an editor moves by words and deletes them", async () => {
  const sdk = await loadArgand(source);
  const editor = sdk.createEditor("one two three");
  const bindings = [
    { chord: { code: 98 }, action: EditorAction.move, move: "wordPrevious" },
    { chord: { code: 119 }, action: EditorAction.deleteWordPrevious },
    { chord: { code: 100 }, action: EditorAction.deleteWordNext },
  ];
  try {
    editor.move("documentEnd");
    for (const [code, value] of [[98, "one two three"], [119, "one three"], [100, "one "]]) {
      assert.equal(editor.handleKey({ code }, { bindings }), true);
      assert.equal(editor.value, value);
    }
    editor.move("documentStart");
    editor.move("wordNext");
    assert.equal(editor.selection.active.offset, 4);
    assert.throws(() => editor.move("sentenceNext"));
    assert.throws(() => editor.move("rowDown"), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });

    const stock = sdk.editorStockKeys();
    assert.equal(stock.bindings.every(entry => entry.move !== undefined), true);
    editor.move("documentEnd");
    const left = stock.bindings.find(entry => entry.move === "wordPrevious" && entry.extend !== true);
    assert.equal(editor.handleKey(left.chord, stock), true);
    assert.equal(editor.selection.active.offset, 0);
  } finally {
    editor.close();
  }
});
