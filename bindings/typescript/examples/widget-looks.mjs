// Stock widgets dressed by skins and options, from the TypeScript binding,
// and a model view of an OBJ string.
//
//   node examples/widget-looks.mjs <progress|rule|digits|donut> <default|active> [--dump PATH]
//   node examples/widget-looks.mjs model [--dump PATH]
//
// The widget kinds port a subset of examples/widget-sheet/main.c: an
// 80 x 24 screen with background 0x101319 and the widget at column 8,
// row 5, braille sampling, and only stock components. The progress meter
// is a horizontal bar on the braille grid, the rule takes a
// travelling glyph pattern and an OKLCH hue from a paint hook, the
// digits are seven segments inked per segment by a callback, and the
// donut is a pie with a hole. "model" mounts the stock model view
// of a colored cube as examples/model-view does (80 x 32, faces).
// --dump writes x, y, scalar, foreground and background per cell in the
// format of the C examples' --dump, so the two compare with diff.
import { readFile, writeFile } from "node:fs/promises";
import { ColorSpace, Easing, GamutPolicy, loadArgand } from "@arf-io/argand";

const rgb = value => [value >> 16 & 255, value >> 8 & 255, value & 255, 255];
const args = process.argv.slice(2);
const option = name => {
  const at = args.indexOf(name);
  return at < 0 ? undefined : args[at + 1];
};
const kind = args[0];
const active = args[1] === "active";
const dump = option("--dump");

const wasmFile = new URL(import.meta.resolve("@arf-io/argand/argand.wasm"));
const sdk = await loadArgand(await readFile(wasmFile));

// The example's OKLCH to bytes: the table cosine, 16 chroma bisection steps
// and the byte nearest in linear light.
const oklch = (lightness, chroma, hue) => sdk.colorToRGBAWith(
  { space: ColorSpace.oklch, channels: [lightness, chroma, hue], alpha: 1 },
  { gamut: GamutPolicy.reduceChroma, quantize: "linear", chromaSteps: 16, math: { source: "table" } });
const mix = (a, b, amount) => [0, 1, 2].map(i => Math.floor(a[i] + (b[i] - a[i]) * amount + 0.5)).concat(255);

const geometry = { progress: [60, 10], rule: [60, 3], digits: [30, 10], donut: [28, 12] };

function widget(tree) {
  const [columns, rows] = geometry[kind] ?? usage();
  const fill = sdk.mixRgba(rgb(0x101319), rgb(active ? 0x304844 : 0x142029), active ? 0.7 : 0.3);
  const ink = rgb(0x71c2bc);
  const fixed = (c, r) => ({ columns: { min: c, max: c }, rows: { min: r, max: r } });
  const root = tree.mountPanel({ fill: rgb(0x101319) });
  const place = tree.mountBoxLayout({ kind: "stack", padding: { left: 8, top: 5 }, fallback: fixed(columns, rows) }, { parent: root });
  const slot = tree.mountPanel({ fill }, { parent: place });
  const reveal = { startUs: 0n, durationUs: 0n, easing: Easing.smooth };
  // The charts draw on the sample grid over a unit range with both ends
  // on a sample, average mixed dots as integers, start every lit cell from
  // the cell beneath and draw a lit cell sampled as a cell as a full block.
  const chart = { sampling: "braille", average: "srgb", foreground: ink, background: fill,
    domain: { x: { min: 0, max: 1 }, y: { min: 0, max: 1 } }, sampleCenters: true, ground: { kind: "beneath" },
    cellRule: "block", reveal, lineRule: "bresenham" };
  if (kind === "progress") {
    const value = active ? 0.8 : 0.35;
    const row = tree.mountBoxLayout({ kind: "stack", fallback: fixed(columns, 1) }, { parent: slot });
    tree.mountPlot({ ...chart, kind: "bars", data: [{ x: 0, y: value, color: mix(ink, rgb(0xe4e8bf), value * 0.3) }],
      sampleColors: true, barFill: 1, barSnap: true, barHorizontal: true, reveal: { ...reveal, style: "grow" } }, { parent: row });
  } else if (kind === "rule") {
    const rule = tree.mountRule({ style: { foreground: ink, background: fill }, pattern: sdk.glyphPattern("─·_‾-━", 150000n) },
      { parent: slot });
    // The rule inks each cell with a hue that advances along it and with time.
    tree.setPaintHook(rule, { repaintUs: 16666n, glyph: cell =>
      ({ style: { ...cell.style, foreground: oklch(0.70, 0.065, Number((BigInt(cell.lead.x * 7) + cell.now / 20000n) % 360n)) } }) });
  } else if (kind === "digits") {
    tree.mountDigits({ value: active ? 92n : 67n, foreground: ink, background: fill, face: "segments", minimumDigits: 2,
      sampling: "braille", average: "srgb", reveal, ground: { kind: "beneath" }, cellRule: "block",
      ink: { repaintUs: 16666n, color: at => oklch(0.78, 0.11, Number((BigInt(at.segment * 47 + at.slot * 90) + at.now / 20000n) % 360n)) } },
    { parent: slot });
  } else if (kind === "donut") {
    const weights = [3, 5, 2, 4];
    const data = weights.map((_, i) => ({ x: i, y: weights[active ? 3 - i : i], color: oklch(0.72, 0.09, (i * 79 + 180) % 360) }));
    tree.mountPlot({ ...chart, kind: "donut", data, sampleColors: true, startDegrees: 90, rimInset: 0.5,
      holeRatio: 0.6164414002968976 }, { parent: slot });
  }
  return { size: { columns: 80, rows: 24 }, now: active ? 650000n : 0n };
}

const cube =
  "v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n" +
  "v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n" +
  "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

function model(tree) {
  const mesh = sdk.spatial.decodeOBJ(cube);
  // The view keeps the mesh alive until it is removed; the handle can close now.
  tree.mountModelView({ mesh, draw: "faces", sample: { mode: "braille", average: "linear" }, background: rgb(0x0b0f16),
    turnPerSecond: 0 }, { hitTestable: true });
  mesh.close();
  return { size: { columns: 80, rows: 32 }, now: 0n };
}

function usage() {
  process.stderr.write("usage: widget-looks.mjs <progress|rule|digits|donut> <default|active> [--dump PATH]\n" +
    "       widget-looks.mjs model [--dump PATH]\n");
  process.exit(2);
}

// The scalar each C example's dump writes for a cell.
function scalar(glyph) {
  const bytes = new TextEncoder().encode(glyph);
  if (!bytes.length) return 32;
  if (kind === "model") return bytes.length === 1 || bytes.length === 3 ? glyph.codePointAt(0) : 0xfffd;
  return bytes.length <= 3 ? glyph.codePointAt(0) : 0xfffd;
}

const tree = sdk.createTree();
try {
  const { size, now } = kind === "model" ? model(tree) : geometry[kind] ? widget(tree) : usage();
  tree.tick(now);
  tree.publish(size);
  if (dump) {
    const lines = [];
    const packed = color => color[0] << 16 | color[1] << 8 | color[2];
    for (let y = 0; y < size.rows; y++) for (let x = 0; x < size.columns; x++) {
      const cell = tree.frame.cell({ x, y });
      lines.push(`${x}\t${y}\t${scalar(cell.glyph)}\t${packed(cell.style.foreground) >>> 0}\t${packed(cell.style.background) >>> 0}\n`);
    }
    await writeFile(dump, lines.join(""));
  } else {
    const matte = kind === "model" ? rgb(0x0b0f16) : rgb(0x101319);
    sdk.writeAnsi(tree.frame, now, { capabilities: { color: "truecolor", utf8: true, halfBlocks: true, braille: true }, matte },
      bytes => process.stdout.write(bytes));
    process.stdout.write("\x1b[0m\n");
  }
} finally {
  tree.close();
}
