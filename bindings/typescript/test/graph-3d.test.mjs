import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { loadArgand } from "../dist/index.js";

// Expectations ported from packed_chain(), packed_groups() and packed_deterministic() in tests/consumer/graph_spatial.c.
const wasm = await readFile(new URL("../dist/argand.wasm", import.meta.url));

test("3D graph layouts rank, stagger, turn, flatten, group cycles and repeat bit for bit", async () => {
  const { spatial, availableComponents } = await loadArgand(wasm);
  if (!availableComponents.includes("spatial")) return;
  const chain = [{ id: 2n }, { id: 1n }], link = [{ source: 1n, target: 2n }];
  const layout = spatial.layoutGraph3D(chain, link);
  assert.deepEqual(layout.placements.map(p => p.id), [2n, 1n]);
  assert.deepEqual(layout.placements[1].position, { x: 0, y: 10, z: 2 });
  assert.deepEqual(layout.placements[0].position, { x: 0, y: -10, z: -2 });
  assert.deepEqual([layout.placements[1].rank, layout.placements[0].rank, layout.ranks, layout.components, layout.groups,
    layout.cycleNodes], [0, 1, 2, 1, 2, 0]);
  assert.deepEqual(spatial.layoutGraph3D(chain, link, { axis: "across" }).placements[1].position, { x: -10, y: 0, z: 2 });
  assert.ok(spatial.layoutGraph3D(chain, link, { flat: true }).placements.every(p => p.position.z === 0));

  const groups = spatial.layoutGraph3D([{ id: 1n }, { id: 2n }, { id: 3n }, { id: 10n }],
    [{ source: 1n, target: 2n }, { source: 2n, target: 1n }, { source: 2n, target: 3n }, { source: 10n, target: 10n }]);
  const [a, b, c, d] = groups.placements;
  assert.deepEqual([a.rank, b.rank, c.rank], [0, 0, 1]);
  assert.ok(a.group === b.group && c.group !== a.group);
  assert.deepEqual([groups.cycleNodes, groups.components], [3, 2]);
  assert.ok(d.component !== a.component && d.position.x > c.position.x);

  const nodes = [{ id: 1n }, { id: 2n }, { id: 3n }, { id: 12n }];
  const edges = [{ source: 1n, target: 2n }, { source: 1n, target: 3n, weight: 2 }, { source: 3n, target: 12n }];
  const force = { mode: "force", seed: 77 };
  const first = spatial.layoutGraph3D(nodes, edges, force).placements;
  assert.deepEqual(spatial.layoutGraph3D(nodes, edges, force).placements, first);
  const reversed = spatial.layoutGraph3D([...nodes].reverse(), edges, force).placements;
  for (let i = 0; i < 4; i++) assert.deepEqual([reversed[3 - i].id, reversed[3 - i].position], [first[i].id, first[i].position]);
  assert.notDeepEqual(spatial.layoutGraph3D(nodes, edges, { ...force, seed: 78 }).placements, first);
  assert.throws(() => spatial.layoutGraph3D(nodes, edges, { mode: "spiral" }), { nativeName: "ARGAND_RESULT_INVALID_ARGUMENT" });
});
