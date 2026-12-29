import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { loadArgand } from "../dist/index.js";

// The SHA-256 of each C example's output for the same input, recorded from
// examples/signal-c, examples/widget-sheet --dump and examples/model-view --dump
// built natively against this SDK. A changed C rendering changes these.
// "progress" here is the plot that the C sheet calls "meter"; its own "progress" is the stock control.
const reference = {
  signal: "d337d03999d809b9e3d45448546f35cbe7cdd964abe1efe3de7ff0065e47ec01",
  "progress default": "d59262ba542f03409fa5e0b8158e9263c419ddaee3b7cb1c9df61b3762a08beb",
  "progress active": "080dde27f813e9c320e59d3aceb3deedf2f82aabccfdfb18448d3b7841f60fe7",
  "rule default": "3f0ef77649dfcf72f77c073bd75a5683635cf1d431e78a1e25e9b071033ca80d",
  "rule active": "d8dfce11108609363388812fbca1fe061db111a8d009b70eaab01e1bb6ea4821",
  "digits default": "10beebf713d9f09b18780b798a16a9eb80f06a0eeb930959f1581adff6c85549",
  "digits active": "240977d7f6173a0e69351456a2de5c1cac7bdcce60dc1cbad9e1f1892c5dbf5b",
  "donut default": "c051a9b4ec14ef48a467a80eedc537454132db7624d556a5bc79180abb735242",
  "donut active": "0b598fb08db57d58d9f3f596fa7e17758dc20c026061561e2391d6971a4831ee",
  model: "9d412a07a37e143a0865640c633e018a820537c9eba2ca991c8023d482983011",
};
const root = fileURLToPath(new URL("..", import.meta.url));
const sha = bytes => createHash("sha256").update(bytes).digest("hex");
const { availableComponents } = await loadArgand(readFileSync(new URL("../dist/argand.wasm", import.meta.url)));

function run(args, input) {
  const result = spawnSync(process.execPath, args, { cwd: root, input });
  assert.equal(result.status, 0, result.stderr.toString());
  return result.stdout;
}

test("the Signal example renders the C example's frames", () => {
  assert.equal(sha(run(["examples/signal.mjs"], "+\n+\n-\nq\n")), reference.signal);
});

function checkWidgetLooks(names) {
  const directory = mkdtempSync(join(tmpdir(), "argand-look-"));
  try {
    for (const name of names) {
      const path = join(directory, "dump.tsv");
      run(["examples/widget-looks.mjs", ...name.split(" "), "--dump", path]);
      assert.equal(sha(readFileSync(path)), reference[name], name);
    }
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
}

test("the widget-looks example renders the C widget sheet cell for cell", () => {
  checkWidgetLooks(Object.keys(reference).filter(key => key !== "signal" && key !== "model"));
});

test("the widget-looks model renders the C model view cell for cell", {
  skip: !availableComponents.includes("spatial") && "requires the spatial component",
}, () => {
  checkWidgetLooks(["model"]);
});
