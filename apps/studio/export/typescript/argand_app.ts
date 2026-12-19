// argand_app.ts: run a scene document as a terminal application, in
// TypeScript under Node, on the Argand WebAssembly binding.
//
// The TypeScript twin of the C export's argand_app.h. An Argand Stage
// export puts it beside main.ts:
//
//   import { run } from "./argand_app.ts";
//   process.exitCode = await run({ title: "Title", steps, live, columns: 96, rows: 28, feed });
//
// steps is the document's array of commands (JSON text); live is its live
// data (a JSON array, see <argand/scene_feed.h>) or ""; feed, if given, is
// called before every frame with the scene and its time in microseconds.
//
// The document is drawn at its designed size, centred in the terminal. Keys,
// text, paste, the pointer and the wheel go to the scene; Ctrl+Q and Ctrl+C
// leave. Headless:
//
//   node main.ts --seconds S [--fps N] [--dump PATH]
//
// runs frame k at round(k * 1e6 / N) microseconds (N defaults to 30) while
// that is within S, the live data's clock showing midnight, 1 January 1970,
// plus the scene's time, and writes the last frame to PATH, one line per cell:
// x y scalar fg bg lead, colours flattened over black. Every Argand Stage export, in
// every language, writes the same cells for the same screen.
import { EventKind, KeyModifier, KeyState, loadArgand } from "@arf-io/argand";
import type { Color, Frame, Input, Argand, Scene, SceneFeeds, SceneInput } from "@arf-io/argand";
import { readFileSync, writeFileSync, writeSync } from "node:fs";
import { createRequire } from "node:module";

export interface AppOptions {
  readonly title: string;
  readonly steps: string;
  readonly live: string;
  readonly columns: number;
  readonly rows: number;
  readonly feed?: (scene: Scene, nowUs: bigint) => void;
}

/** The binding's WebAssembly module, from the installed package. */
async function load(): Promise<Argand> {
  const path = createRequire(import.meta.url).resolve("@arf-io/argand/argand.wasm");
  loaded = await loadArgand(readFileSync(path));
  return loaded;
}

/** The loaded module, which composites the dump's colours. */
let loaded: Argand | undefined;

/** `above` composited over `below` in linear light, as the terminal presenter flattens a cell. */
function over(below: Color, above: Color): Color {
  if (!loaded) throw new Error("the SDK is not loaded");
  return loaded.compositeRGBA(below, above);
}

const packed = (c: Color): number => (c[0] << 16 | c[1] << 8 | c[2]) >>> 0;
const black: Color = [0, 0, 0, 255];

/** One line per cell, `x y scalar fg bg lead`: colours flattened over black, scalar 32 for a cell with no visible
 * glyph, lead 0 for the continuation of a wide glyph. */
export function dumpFrame(frame: Frame, path: string): void {
  const { columns, rows } = frame.size;
  const lines: string[] = [];
  for (let y = 0; y < rows; y++) {
    for (let x = 0; x < columns; x++) {
      const cell = frame.cell({ x, y });
      const bg = over(black, cell.style.background);
      const lead = cell.lead.x === x && cell.lead.y === y;
      let scalar = 0x20;
      if (cell.glyph.length && cell.style.foreground[3] && lead) scalar = cell.glyph.codePointAt(0) ?? 0x20;
      lines.push(`${x} ${y} ${scalar} ${packed(over(bg, cell.style.foreground))} ${packed(bg)} ${lead ? 1 : 0}\n`);
    }
  }
  writeFileSync(path, lines.join(""));
}

class App {
  readonly options: AppOptions;
  scene!: Scene;
  live: SceneFeeds | undefined;
  frame!: Frame;

  constructor(options: AppOptions) {
    this.options = options;
  }

  /** The scene with every vocabulary and the live data, then the document and the scene at time zero, drawn once:
   * as Argand Stage opens it. */
  open(sdk: Argand, headless: boolean): void {
    this.scene = sdk.createScene();
    if (this.options.live) {
      const now = new Date();
      this.live = this.scene.createFeeds(this.options.live, headless ? {}
        : { wallSeconds: BigInt(Math.floor(now.getTime() / 1000)), utcOffsetSeconds: -now.getTimezoneOffset() * 60 });
    }
    this.scene.command(this.options.steps);
    this.scene.advance(0n);
    this.frame = this.scene.render({ columns: this.options.columns, rows: this.options.rows });
  }

  /** One frame at now: the live data, the feed, the clock and the frame. */
  step(now: bigint, strict: boolean): void {
    if (this.live) {
      try {
        this.live.run(now);
      } catch (error) {
        if (strict) throw error;
      }
    }
    this.options.feed?.(this.scene, now);
    this.scene.advance(now);
    this.frame = this.scene.render({ columns: this.options.columns, rows: this.options.rows });
  }

  headless(seconds: number, fps: number, dump: string | undefined): void {
    const end = Math.floor(seconds * 1e6 + 0.5);
    for (let k = 0; ; k++) {
      const now = Math.floor(k * 1e6 / fps + 0.5);
      if (now > end) break;
      this.step(BigInt(now), true);
    }
    if (dump) dumpFrame(this.frame, dump);
  }

  close(): void {
    this.live?.close();
    this.scene?.close();
  }
}

// ---- the terminal ----------------------------------------------------------------

const ESC = "\x1b";
// Alternate screen, hidden cursor, no autowrap, bracketed paste, mouse with motion in SGR coordinates, focus reports.
const enter = `${ESC}[?1049h${ESC}[?25l${ESC}[?7l${ESC}[?2004h${ESC}[?1003h${ESC}[?1006h${ESC}[?1004h${ESC}[0m${ESC}[2J`;
const leave = `${ESC}[?2026l${ESC}[0m${ESC}[?1004l${ESC}[?1006l${ESC}[?1003l${ESC}[?2004l${ESC}[?7h${ESC}[?25h${ESC}[?1049l`;

/** A synchronous write of everything, so nothing is lost at exit. */
function writeAll(text: string): void {
  const data = new TextEncoder().encode(text);
  for (let at = 0; at < data.length;) {
    try {
      at += writeSync(1, data.subarray(at));
    } catch (error) {
      if ((error as { code?: string }).code !== "EAGAIN") throw error;
    }
  }
}

type ColorMode = "truecolor" | "indexed" | "mono";

function colorMode(): ColorMode {
  const colorterm = process.env["COLORTERM"] ?? "", term = process.env["TERM"] ?? "";
  if (/truecolor|24bit/i.test(colorterm)) return "truecolor";
  return term === "dumb" || term === "" ? "mono" : "indexed";
}

interface Shown { glyph: string; fg: number; bg: number; wide: boolean }

/** Writes frames at an origin, only the cells that changed, one synchronized write per frame. At the end of a
 * synchronized frame tmux paints its whole pane again: in tmux it writes the changes alone. */
class Presenter {
  readonly mode: ColorMode;
  readonly palette: readonly Color[];
  readonly nearestCache = new Map<number, number>();
  previous: (Shown | undefined)[] = [];
  known = false;
  origin = { x: 0, y: 0 };
  readonly begin = process.env["TMUX"] ? "" : `${ESC}[?2026h`;
  readonly end = process.env["TMUX"] ? "" : `${ESC}[?2026l`;

  constructor(sdk: Argand, mode: ColorMode) {
    this.mode = mode;
    this.palette = mode === "indexed" ? sdk.xterm256Palette() : [];
  }

  invalidate(): void {
    this.known = false;
  }

  present(frame: Frame, origin: { x: number; y: number }): string {
    const { columns, rows } = frame.size;
    if (origin.x !== this.origin.x || origin.y !== this.origin.y) {
      this.origin = origin;
      this.known = false;
    }
    let out = this.begin;
    const header = out.length;
    if (!this.known) out += `${ESC}[0m${ESC}[2J`;
    let fg = -1, bg = -1, cx = -1, cy = -1;
    const cells: (Shown | undefined)[] = new Array(columns * rows);
    for (let y = 0; y < rows; y++) {
      for (let x = 0; x < columns; x++) {
        const cell = frame.cell({ x, y });
        if (cell.lead.x !== x || cell.lead.y !== y) continue;
        const back = over(black, cell.style.background);
        const visible = cell.glyph.length > 0 && cell.style.foreground[3] !== 0 && !/[\x00-\x1f\x7f]/.test(cell.glyph);
        const shown: Shown = { glyph: visible ? cell.glyph : " ", fg: visible ? packed(over(back, cell.style.foreground)) : 0,
          bg: packed(back), wide: visible && cell.columns === 2 };
        cells[y * columns + x] = shown;
        const before = this.previous[y * columns + x];
        if (this.known && before && before.glyph === shown.glyph && before.fg === shown.fg && before.bg === shown.bg) continue;
        if (cy !== y || cx !== x) out += `${ESC}[${y + 1 + origin.y};${x + 1 + origin.x}H`;
        if (this.mode !== "mono") {
          if (shown.fg !== fg && shown.glyph !== " ") { out += this.sgr(38, shown.fg); fg = shown.fg; }
          if (shown.bg !== bg) { out += this.sgr(48, shown.bg); bg = shown.bg; }
        }
        out += shown.glyph;
        cx = x + (shown.wide ? 2 : 1);
        cy = y;
        if (cx >= columns) cx = -1;
      }
    }
    this.previous = cells;
    this.known = true;
    return out.length === header ? "" : out + this.end;
  }

  sgr(plane: number, rgb: number): string {
    if (this.mode === "truecolor") return `${ESC}[${plane};2;${rgb >>> 16 & 255};${rgb >>> 8 & 255};${rgb & 255}m`;
    return `${ESC}[${plane};5;${this.nearest(rgb)}m`;
  }

  /** The xterm-256 index closest to rgb; the first sixteen follow the terminal's theme, so they are not candidates. */
  nearest(rgb: number): number {
    const cached = this.nearestCache.get(rgb);
    if (cached !== undefined) return cached;
    const r = rgb >>> 16 & 255, g = rgb >>> 8 & 255, b = rgb & 255;
    let best = 16, distance = Infinity;
    for (let index = 16; index < this.palette.length; index++) {
      const c = this.palette[index]!;
      const d = (r - c[0]) ** 2 + (g - c[1]) ** 2 + (b - c[2]) ** 2;
      if (d < distance) { best = index; distance = d; }
    }
    this.nearestCache.set(rgb, best);
    return best;
  }
}

/** The decoder's record as the scene's input, the pointer moved into the frame's coordinates. */
function sceneInput(input: Input, origin: { x: number; y: number }): SceneInput | undefined {
  const moved = (at: { x: number; y: number }) => ({ x: at.x - origin.x, y: at.y - origin.y });
  switch (input.kind) {
    case EventKind.key:
      return { kind: "key", code: input.key.code, modifiers: input.key.modifiers ?? 0, state: input.key.state ?? 0,
        ...(input.text ? { text: input.text } : {}) };
    case EventKind.text:
      return { kind: "text", text: input.text };
    case EventKind.paste:
      return { kind: "paste", text: input.text };
    case EventKind.pointerDown:
    case EventKind.pointerMove:
    case EventKind.pointerUp:
      return { kind: input.kind === EventKind.pointerDown ? "pointerDown" : input.kind === EventKind.pointerMove ? "pointerMove" : "pointerUp",
        pointer: input.pointer, ...(input.at ? { at: moved(input.at) } : {}), button: input.button ?? 0,
        pressed: input.pressed ?? 0, modifiers: input.modifiers ?? 0 };
    case EventKind.wheel:
      return { kind: "wheel", at: moved(input.at), dx: input.dx, dy: input.dy, modifiers: input.modifiers ?? 0 };
    default:
      return undefined;
  }
}

const quits = (input: Input): boolean =>
  input.kind === EventKind.key && ((input.key.modifiers ?? 0) & KeyModifier.control) !== 0 &&
  (input.key.code === 0x71 || input.key.code === 0x63) && (input.key.state ?? 0) !== KeyState.release;

async function terminal(app: App, sdk: Argand): Promise<number> {
  if (!process.stdin.isTTY || !process.stdout.isTTY || !process.stdin.setRawMode) {
    process.stderr.write(`${app.options.title} needs a terminal on stdin and stdout (or --dump PATH)\n`);
    return 1;
  }
  const presenter = new Presenter(sdk, colorMode());
  const decoder = sdk.createInputDecoder();
  const queue: Input[] = [];
  let quit = false, inside = true, status = 0;
  const restore = (): void => {
    if (!inside) return;
    inside = false;
    try { process.stdin.setRawMode?.(false); } catch { /* the terminal may be gone */ }
    try { writeAll(leave); } catch { /* likewise */ }
  };
  const abort = (code: number) => (): void => { restore(); process.exit(code); };
  process.on("exit", restore);
  process.on("SIGINT", abort(130));
  process.on("SIGTERM", abort(143));
  process.on("SIGHUP", abort(129));
  const micro = (): bigint => process.hrtime.bigint() / 1000n;
  const epoch = micro();
  const read = (bytes: Uint8Array): void => {
    const at = micro() - epoch;
    for (let offset = 0; offset < bytes.length;) {
      const result = decoder.read(bytes.subarray(offset), at);
      offset += result.consumed;
      if (result.status === "ready") queue.push(result.input);
      else if (result.consumed === 0) break;
    }
  };
  process.stdin.on("data", (chunk: Uint8Array) => read(chunk));
  process.stdin.on("end", () => { quit = true; });
  process.stdout.on("resize", () => presenter.invalidate());
  writeAll(enter);
  process.stdin.setRawMode(true);
  process.stdin.resume();
  let next = performance.now();
  try {
    while (!quit) {
      const now = micro() - epoch;
      const deadline = decoder.deadline();
      if (deadline !== undefined && now >= deadline) read(new Uint8Array());
      const window = { columns: process.stdout.columns ?? app.options.columns, rows: process.stdout.rows ?? app.options.rows };
      const origin = { x: Math.max(0, Math.floor((window.columns - app.options.columns) / 2)),
        y: Math.max(0, Math.floor((window.rows - app.options.rows) / 2)) };
      for (const input of queue.splice(0)) {
        if (quits(input)) { quit = true; break; }
        const event = sceneInput(input, origin);
        if (event) {
          try { app.scene.dispatch(now, event, { traverseFocus: true }); } catch { /* a refused event changes nothing */ }
        }
      }
      if (quit) break;
      app.step(now, false);
      const bytes = presenter.present(app.frame, origin);
      if (bytes) writeAll(bytes);
      next += 1000 / 60;
      const wait = next - performance.now();
      if (wait < -100) next = performance.now();
      await new Promise<void>(resolve => setTimeout(resolve, Math.max(0, wait)));
    }
  } catch (error) {
    restore();
    process.stderr.write(`${app.options.title}: ${error instanceof Error ? error.message : String(error)}\n`);
    status = 1;
  } finally {
    process.stdin.pause();
    restore();
    decoder.close();
  }
  return status;
}

/** Run with the process's arguments; resolves to the exit status. */
export async function run(options: AppOptions, argv: readonly string[] = process.argv.slice(2)): Promise<number> {
  let seconds: number | undefined, fps = 60, dump: string | undefined;
  for (let i = 0; i < argv.length; i++) {
    const value = argv[i + 1];
    if (argv[i] === "--seconds" && value !== undefined) { seconds = Number(value); i++; }
    else if (argv[i] === "--fps" && value !== undefined) { fps = Number(value); i++; }
    else if (argv[i] === "--dump" && value !== undefined) { dump = value; i++; }
    else {
      process.stderr.write("usage: node main.ts [--seconds S] [--fps N] [--dump PATH]\n");
      return 2;
    }
  }
  const headless = dump !== undefined || seconds !== undefined;
  const span = seconds ?? 4;
  if (headless && (!(span >= 0 && span <= 3600) || !(fps >= 1 && fps <= 1000))) {
    process.stderr.write(`${options.title}: --seconds is 0 to 3600 and --fps 1 to 1000\n`);
    return 2;
  }
  const sdk = await load();
  const app = new App(options);
  try {
    app.open(sdk, headless);
    if (headless) {
      app.headless(span, fps, dump);
      return 0;
    }
    return await terminal(app, sdk);
  } catch (error) {
    process.stderr.write(`${options.title}: ${error instanceof Error ? error.message : String(error)}\n`);
    return 1;
  } finally {
    app.close();
  }
}
