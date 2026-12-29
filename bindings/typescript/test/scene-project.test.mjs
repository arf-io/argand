import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { KeyModifier, loadArgand, SceneError } from "../dist/index.js";

const source = await readFile(new URL("../dist/argand.wasm", import.meta.url));
const document = {"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 3},
 "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
            {"id": "boat", "kind": "text", "longest": 20, "first": "none", "by": "program"}],
 "connections": [{"id": "weather", "reads": "json", "take": [{"from": "/wind", "to": "wind"}]}],
 "screens": [
   {"id": "menu", "commands": [
     {"op": "box", "id": "col", "kind": "column"},
     {"op": "label", "id": "wind", "parent": "col", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}},
     {"op": "label", "id": "state", "parent": "col", "text": {"expression": {"path": "/source/weather/state"}}},
     {"op": "trigger", "id": 1, "event": "/key/m", "whenExpression": true,
      "commands": [{"op": "emit-intent", "event": "/project/go", "payload": "to-map"}]}]},
   {"id": "map", "commands": [
     {"op": "label", "id": "here", "text": {"expression": {"concat": ["Boat ", {"path": "/shared/boat"}]}}}]}],
 "rules": [{"op": "trigger", "id": 1, "event": "/host/call", "whenExpression": true,
            "commands": [{"op": "emit-intent", "event": "/out/called", "value": 3, "payload": "Tern"}]}],
 "moves": [{"id": "to-map", "from": "menu", "to": "map"}]};

function rows(project) {
  const { frame } = project.render();
  try {
    return Array.from({ length: project.size.rows }, (_, y) =>
      Array.from({ length: project.size.columns }, (_, x) => frame.cell({ x, y }).glyph || " ").join("").trimEnd());
  } finally {
    frame.close();
  }
}

test("a project plays two screens with shared data and a source", async () => {
  const sdk = await loadArgand(source);
  const project = sdk.createSceneProject(document);
  try {
    assert.deepEqual(project.screens, ["menu", "map"]);
    assert.equal(project.screen, "menu");
    assert.deepEqual(project.size, { columns: 30, rows: 3 });
    project.advance(16667n);
    assert.deepEqual(rows(project).slice(0, 2), ["Wind 12", "waiting"]);
    const first = project.generation();
    project.advance(33333n);
    assert.equal(project.generation(), first);
    project.deliver("weather", new TextEncoder().encode('{"wind": 7}'));
    project.set("boat", "Tern");
    project.advance(50000n);
    assert.deepEqual(rows(project).slice(0, 2), ["Wind 7", "live"]);
    assert.notEqual(project.generation(), first);
    project.fault("weather", "no answer");
    project.advance(66667n);
    assert.equal(rows(project)[1], "failed");
    project.dispatch(66667n, { kind: "key", code: "m".codePointAt(0), text: "m" });
    project.advance(83333n);
    assert.deepEqual([project.screen, project.moving, project.time], ["map", false, 83333n]);
    assert.equal(rows(project)[0], "Boat Tern");
    project.raise("/host/call");
    project.go("back");
    project.advance(100000n);
    assert.equal(project.screen, "menu");
    const events = [];
    for (let event = project.nextEvent(); event; event = project.nextEvent()) events.push(event);
    assert.deepEqual(events.map(event => event.name), ["/key/m", "/project/moved", "/out/called", "/project/moved"]);
    assert.deepEqual(events[1].payload, { from: "menu", to: "map" });
    assert.deepEqual([events[2].value, events[2].payload, events[2].screen, events[2].dropped], [3, "Tern", "", 0n]);
  } finally {
    project.close();
  }
});

test("every screen of a project has the vocabularies of the module", async () => {
  const sdk = await loadArgand(source);
  for (const [register, op] of [["argand_scene_register_graph", "graph"], ["argand_scene_register_spatial", "model-view"],
    ["argand_scene_register_simulation", "simulation-view"]]) {
    if (!sdk.raw.signature(register)) continue;
    assert.throws(() => sdk.createSceneProject({ schema: "argand.screens.v1", size: { columns: 9, rows: 3 },
      screens: [{ id: "one", commands: [{ op, id: "part", nowhere: 1 }] }] }),
    error => error instanceof SceneError && /nowhere/.test(error.message), op);
  }
});

test("a project has a clock, says what is copied and takes the size of a cell", async () => {
  const sdk = await loadArgand(source);
  const project = sdk.createSceneProject({ schema: "argand.screens.v1", size: { columns: 30, rows: 3 }, screens: [{ id: "one", commands: [
    { op: "box", id: "col", kind: "column" }, { op: "label", id: "time", parent: "col" }, { op: "prompt", id: "name", parent: "col" },
    { op: "focus", id: "name" }], live: [{ op: "label", id: "time", field: "text", source: "clock" }] }] });
  try {
    project.advance(0n);
    assert.equal(rows(project)[0], "00:00:00");
    project.setClock(36000, -3600);
    project.setCellPixels({ columns: 9, rows: 20 });
    project.advance(1000000n);
    assert.deepEqual([rows(project)[0], project.copied], ["09:00:01", ""]);
    const press = (letter, control) => project.dispatch(1000000n, { kind: "key", code: letter.codePointAt(0),
      ...control ? { modifiers: KeyModifier.control } : { text: letter } }, { clipboard: true });
    press("x", false);
    press("a", true);
    assert.equal(press("c", true).copied, true);
    assert.equal(project.copied, "x");
    assert.throws(() => project.setClock(0, 100000), SceneError);
    assert.throws(() => project.setCellPixels({ columns: 9, rows: 0 }), SceneError);
  } finally {
    project.close();
  }
});

test("a hint on a screen of a project presses its key", async () => {
  const sdk = await loadArgand(source);
  const project = sdk.createSceneProject('{"schema":"argand.screens.v1","size":{"columns":20,"rows":3},"rules":[{"op":"trigger","id":1,"event":"/key/n","whenExpression":true,"commands":[{"op":"emit-intent","event":"/project/go","payload":"b"}]}],"screens":[{"id":"a","commands":[{"op":"label","id":"keys","text":"n next","keys":true}]},{"id":"b","commands":[]}]}');
  const press = y => {
    for (const [kind, pressed] of [["pointerDown", 1], ["pointerUp", 0]])
      project.dispatch(0n, { kind, pointer: 1n, at: { x: 1, y }, button: 1, pressed });
    return project.takePressedKey();
  };
  try {
    project.advance(0n);
    project.render().frame.close();
    assert.equal(press(1), undefined);
    project.setFingerSize({ columns: 4, rows: 3 });
    assert.equal(press(1)?.text, "n");
    project.setFingerSize({ columns: 0, rows: 0 });
    const key = press(0);
    assert.deepEqual([key.code, key.text, project.takePressedKey()], ["n".codePointAt(0), "n", undefined]);
    project.dispatch(0n, key);
    project.advance(20000n);
    assert.equal(project.screen, "b");
  } finally {
    project.close();
  }
});

test("a script plays in a project and says when to dump", async () => {
  const sdk = await loadArgand(source);
  const project = sdk.createSceneProject({ schema: "argand.screens.v1", size: { columns: 30, rows: 1 }, screens: [{ id: "one",
    commands: [{ op: "prompt", id: "name" }, { op: "focus", id: "name" }] }] });
  try {
    project.script("# Hello.\nat 0 text ahoy\nat 100 dump then.cells\nat 100 key x\n");
    project.advance(0n);
    project.advance(100000n);
    assert.match(rows(project)[0], /ahoy(?!x)/);
    assert.deepEqual([project.scriptDump(), project.scriptDump(), project.scriptLeft], ["then.cells", undefined, 1]);
    project.advance(200000n);
    assert.match(rows(project)[0], /ahoyx/);
    assert.throws(() => project.script("at 0 key b\nat 0 go nowhere"), /line 2: /);
  } finally {
    project.close();
  }
});

test("a project's refusals say where and why", async () => {
  const sdk = await loadArgand(source);
  const wrong = structuredClone(document);
  wrong.moves[0].to = "moon";
  assert.throws(() => sdk.createSceneProject(wrong), error => error instanceof SceneError && /\$\.moves\[0\]\.to: /.test(error.message));
  for (const bad of ["", "{}", "[]"]) assert.throws(() => sdk.createSceneProject(bad), error => error.code === 1, bad);
  const project = sdk.createSceneProject(document);
  assert.throws(() => project.set("wind", 7), SceneError);
  assert.notEqual(project.error, "");
  for (const call of [() => project.set("moon", 1), () => project.deliver("moon", ""), () => project.fault("moon", "no"),
    () => project.go("moon"), () => project.raise("moon")]) assert.throws(call, SceneError);
  project.close();
  project.close();
  assert.throws(() => project.advance(1n), error => error.code === 5);
});

test("mock data has the same values in every language", async () => {
  const sdk = await loadArgand(source);
  const project = sdk.createSceneProject({"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 2},
 "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
            {"id": "note", "kind": "text", "by": "connection"},
            {"id": "state", "kind": "one-of", "choices": ["in", "out", "under way"], "by": "connection"},
            {"id": "tides", "kind": "numbers", "low": 0, "high": 5, "longest": 6, "by": "connection"},
            {"id": "swell", "kind": "number", "low": 0, "high": 100, "decimals": 2, "by": "connection"}],
 "connections": [{"id": "weather"}],
 "screens": [{"id": "sea", "commands": [
   {"op": "label", "id": "wind", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}}]}],
 "mock": {"fields": {"swell": {"how": "waves", "wild": 1}}}});
  try {
    assert.equal(project.mocking, undefined);
    project.mock();
    assert.equal(project.mocking, "everyday");
    for (const [at, wind, note, state, tides, swell] of [
      [10000000n, 6, "Two came in and one went out", "under way", [0.4, 0.2, 0, 0.2, 0.4, 0.6], 41.79],
      [3600000000n, 8, "One more is on its way", "out", [0.2, 0.2, 0.2, 0.2, 0.2, 0.2], 2.88]
    ]) {
      project.advance(at);
      const values = ["wind", "note", "state", "tides", "swell"].map(id => project.value(`/shared/${id}`));
      assert.deepEqual(values, [wind, note, state, tides, swell]);
      assert.equal(rows(project)[0], `Wind ${wind}`);
    }
    assert.equal(project.value("/known/wind"), true);
    assert.equal(project.value("/source/weather/state"), "mock");
    assert.equal(project.value("/shared/none"), undefined);
    assert.throws(() => project.deliver("weather", new TextEncoder().encode("{}")), SceneError);
    assert.throws(() => project.mock("sunny"), SceneError);
    project.mock("error", 7);
    project.advance(3601000000n);
    assert.deepEqual([project.mocking, project.value("/source/weather/why")], ["error", "the server answered 503"]);
    project.mock(null);
    project.advance(3602000000n);
    assert.deepEqual([project.mocking, project.value("/shared/wind"), project.value("/known/wind")], [undefined, 12, false]);
  } finally {
    project.close();
  }
});
