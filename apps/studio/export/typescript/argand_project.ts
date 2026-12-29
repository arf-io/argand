// argand_app.ts: run a project of several screens as a terminal application, in
// TypeScript under Node, on the Argand WebAssembly binding.
//
// With no other code behind it. Argand Stage's export of such a project puts it
// beside main.ts (in the SDK's sources it is
// apps/studio/export/typescript/argand_project.ts; a project of one screen gets
// the smaller argand_app.ts beside it there):
//
//   import { run } from "./argand_app.ts";
//   import type { App, Event } from "./argand_app.ts";
//   function onEvent(app: App, event: Event): void {
//     if (event.name === "/out/silence") app.set("alarm-is-off", true);
//   }
//   process.exitCode = await run({ title: "Harbour desk", document, onEvent });
//
// document is an argand.screens.v1 document (docs/PROJECTS.md): the screens,
// what they share and how one goes to another. onEvent, if given, gets every
// event once, in order: /out/... is what the document says to its program,
// /project/moved and /project/refused are the player's own. onFrame, if given,
// is called before every frame with the project's time in microseconds: the
// place for data of your own that changes. Both may call set, raise, go and quit
// of the app; it takes effect in the next frame. app.project is the player itself.
//
// The screens are drawn at their designed size, centred in the terminal. Keys,
// text, paste, the pointer and the wheel go to the screen in view. Ctrl+C copies
// what is selected in it; with nothing selected it leaves, and so does Ctrl+Q. In
// a terminal of a kind that knows more than the least, a copy goes to its
// clipboard and the document's links can be opened; one that answers that it has
// pixels gets the document's pictures with them. Headless:
//
//   node main.ts [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]
//
// runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while that
// is within S. FILE says what happens at which time, a line each, such as
// "at 1200 key b" and "at 1400 dump in-the-move.cells" (docs/PROJECTS.md, "The
// same cells, twice"); without --seconds the run then ends with its last line.
// The clocks show midnight, 1 January 1970, plus the project's time, and the last
// frame is written to PATH, one line per cell: x y scalar fg bg lead, colours
// flattened over black, and how its letters look where they are not plain. Argand
// Stage and its exports in every language write the same cells for the same
// project and the same FILE.
//
// --mock makes up what the program's connections would bring: the same values
// for the same --seed, in every language. --case NAME shows them empty, missing,
// late, much too large and so on (docs/PROJECTS.md, "Mock data"). Either of
// the two turns it on. The window's title and a line after the end then say
// that it was mock data.
import { EventKind, KeyModifier, KeyState, loadArgand } from "@arf-io/argand";
import type { AnsiDiff, AnsiOptions, Argand, Color, Frame, Input, InputDecoder, OffscreenFrame, SceneInput, SceneProject,
  SceneProjectEvent, Size, TerminalPictures } from "@arf-io/argand";
import { readFileSync, writeFileSync, writeSync } from "node:fs";
import { createRequire } from "node:module";

/** Something that happened in the project. */
export type Event = SceneProjectEvent;

export interface AppOptions {
  readonly title: string;
  readonly document: string;
  readonly onEvent?: (app: App, event: Event) => void;
  readonly onFrame?: (app: App, nowUs: bigint) => void;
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
      const letters = cell.letters ? ` ${cell.letters}` : ""; // How its letters look, only where they are not plain.
      lines.push(`${x} ${y} ${scalar} ${packed(over(bg, cell.style.foreground))} ${packed(bg)} ${lead ? 1 : 0}${letters}\n`);
    }
  }
  writeFileSync(path, lines.join(""));
}

/** A document of several screens with its program, at its designed size. */
export class App {
  readonly options: AppOptions;
  /** The player itself. */
  readonly project: SceneProject;
  frame: OffscreenFrame | undefined;
  /** Which frame it is: only another one is taken and shown. */
  generation = -1n;
  leaving = false;

  constructor(options: AppOptions, sdk: Argand) {
    this.options = options;
    this.project = sdk.createSceneProject(options.document);
  }

  // What onEvent and onFrame may call; each takes effect in the next frame.

  /** Give a shared field that the program sets a value of its kind; null: it has none now. */
  set(field: string, value: unknown): void {
    this.project.set(field, value);
  }

  /** An event for the rules of the screen in view and of any screen. */
  raise(event: string, value = 0, payload?: unknown): void {
    this.project.raise(event, value, payload);
  }

  /** A move by its id, a screen by its id, or "back". */
  go(moveOrScreen: string): void {
    this.project.go(moveOrScreen);
  }

  /** End the program after this frame. */
  quit(): void {
    this.leaving = true;
  }

  /** The clock of a run without a terminal or of this machine, the file of events, and the first screen at time zero,
   * drawn once: as Argand Stage opens it. */
  open(headless: boolean, events: string | undefined): void {
    if (!headless) {
      const now = new Date();
      this.project.setClock(Math.floor(now.getTime() / 1000), -now.getTimezoneOffset() * 60);
    }
    if (events !== undefined) {
      const text = readFileSync(events, "utf8");
      try {
        this.project.script(text);
      } catch (error) {
        throw new Error(`${events}: ${reason(error)}`);
      }
    }
    this.step(0n, headless);
  }

  /** One frame at now. A rule that is refused ends a headless run, and in a terminal stops nothing else. */
  step(now: bigint, strict: boolean): void {
    this.options.onFrame?.(this, now);
    try {
      this.project.advance(now);
    } catch (error) {
      if (strict) throw new Error(`at ${(Number(now) / 1e6).toFixed(3)} s: ${reason(error)}`);
    }
    if (!this.frame || this.project.generation() !== this.generation) {
      const drawn = this.project.render();
      this.frame?.close();
      this.frame = drawn.frame;
      this.generation = drawn.generation;
    }
    // The frames that the file of events asks for.
    for (let path = this.project.scriptDump(); path !== undefined; path = this.project.scriptDump()) dumpFrame(this.frame, path);
    for (let event = this.project.nextEvent(); event; event = this.project.nextEvent()) this.options.onEvent?.(this, event);
  }

  /** Without a terminal on an exact clock, up to seconds or, without them, to the last line of the file of events. */
  headless(seconds: number | undefined, fps: number, dump: string | undefined): void {
    const end = seconds === undefined ? Infinity : Math.floor(seconds * 1e6 + 0.5);
    for (let k = 0; !this.leaving; k++) {
      const now = Math.floor(k * 1e6 / fps + 0.5);
      if (now > end) break;
      this.step(BigInt(now), true);
      if (seconds === undefined && !this.project.scriptLeft) break;
    }
    if (dump && this.frame) dumpFrame(this.frame, dump);
  }

  close(): void {
    this.frame?.close();
    this.project.close();
  }
}

/** What went wrong, where the player says it in words, those. */
function reason(error: unknown): string {
  const said = (error as { explanation?: unknown }).explanation;
  return typeof said === "string" && said ? said : error instanceof Error ? error.message : String(error);
}

// ---- the terminal ----------------------------------------------------------------

const ESC = "\x1b";
// Alternate screen, hidden cursor, no autowrap, bracketed paste, mouse with motion in SGR coordinates, focus reports.
const enter = `${ESC}[?1049h${ESC}[?25l${ESC}[?7l${ESC}[?2004h${ESC}[?1003h${ESC}[?1006h${ESC}[?1004h${ESC}[0m${ESC}[2J`;
const leave = `${ESC}[?2026l${ESC}[0m${ESC}[?1004l${ESC}[?1006l${ESC}[?1003l${ESC}[?2004l${ESC}[?7h${ESC}[?25h${ESC}[?1049l`;

/** A synchronous write of everything, so nothing is lost at exit. */
function writeAll(text: string | Uint8Array): void {
  const data = typeof text === "string" ? new TextEncoder().encode(text) : text;
  for (let at = 0; at < data.length;) {
    try {
      at += writeSync(1, data.subarray(at));
    } catch (error) {
      if ((error as { code?: string }).code !== "EAGAIN") throw error;
    }
  }
}

type ColorMode = "truecolor" | "indexed" | "sixteen" | "mono";

/** Every colour, unless the person (ARGAND_COLORS), NO_COLOR or the kind of terminal says otherwise: the rule of the SDK's
 * own probe (src/posix_host.c). A name that ends in -256color says nothing, for nearly every terminal has one. */
function colorMode(env: Readonly<Record<string, string | undefined>> = process.env): ColorMode {
  const chosen: Readonly<Record<string, ColorMode>> = { truecolor: "truecolor", "24bit": "truecolor", "256": "indexed", indexed: "indexed",
    "16": "sixteen", none: "mono", mono: "mono" };
  const choice = env["ARGAND_COLORS"] ?? "", term = env["TERM"] ?? "", version = /^\d+/.exec(env["TERM_PROGRAM_VERSION"] ?? "");
  if (Object.hasOwn(chosen, choice)) return chosen[choice] as ColorMode;
  if (env["NO_COLOR"] || term === "" || term === "dumb") return "mono";
  if (/^(truecolor|24bit)$/i.test(env["COLORTERM"] ?? "")) return "truecolor";
  if (/^vt\d|-mono$|-m$/.test(term)) return "mono";
  if (/-16color$|^(linux|ansi|cygwin|pcansi|cons25|wsvt25|pccon)(-|$)/.test(term)) return "sixteen";
  // Apple's Terminal shows every colour since macOS 26. What stands between it and this program has a name of its own.
  if (env["TERM_PROGRAM"] === "Apple_Terminal" && version && Number(version[0]) <= 466 && !/^(tmux|screen)/.test(term)) return "indexed";
  return "truecolor";
}

/** The terminals whose clipboard and links are tried: the families that the SDK's own probe asks (src/posix_host.c). */
function extended(): boolean {
  return /^(xterm|screen|tmux|rxvt|alacritty|foot|kitty|wezterm|konsole|st|putty)(-|$)/.test(process.env["TERM"] ?? "");
}

/** Shows the screen in the middle of the terminal with the SDK's differential presenter: the cells that changed and,
 * where the terminal answers that it has them, the pixels of pictures. */
class Presenter {
  /** The terminal is of a kind that knows more than the least. */
  readonly extended = extended();
  readonly diff: AnsiDiff;
  readonly decoder: InputDecoder;
  readonly window: OffscreenFrame;
  /** At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone. */
  readonly synchronized = !process.env["TMUX"];
  readonly fixed: AnsiOptions;
  pictures: TerminalPictures;
  /** The terminal was asked how it shows pictures and has not answered; and is to be asked once more, for its font may
   * be another. */
  asking = false;
  again = false;
  /** The generation of the frame that the terminal has; -1: it is to be written again all the same. */
  shown = -1n;

  constructor(sdk: Argand, decoder: InputDecoder) {
    this.decoder = decoder;
    this.diff = sdk.createAnsiDiff();
    this.window = sdk.createOffscreenFrame({ columns: 0, rows: 0 });
    this.fixed = { matte: black, palette: sdk.xterm256Palette(),
      capabilities: { color: colorMode(), interactive: true, utf8: true, halfBlocks: true, braille: true, links: this.extended } };
    // Pictures have numbers that all programs in a terminal share: begin somewhere of our own.
    this.pictures = { way: this.extended ? "ask" : "characters", firstId: (Math.imul(process.pid ^ Date.now(), 0x9e3779b1) >>> 8) | 1 };
  }

  get options(): AnsiOptions {
    return { ...this.fixed, capabilities: { ...this.fixed.capabilities, pictures: this.pictures } };
  }

  /** The pixels of a cell, zero while they are unknown. Pictures keep their shape by it. */
  get cell(): Size {
    return this.pictures.cell ?? { columns: 0, rows: 0 };
  }

  /** Ask the terminal how it shows pictures. Its answer comes with the input. */
  ask(now: bigint): void {
    if (!this.extended) return;
    this.again = this.asking;
    if (this.asking) return;
    this.asking = true;
    this.decoder.askPictures(now, writeAll);
  }

  /** Take the answer once it is there. Until then pictures are characters. */
  settle(now: bigint): void {
    if (!this.asking) return;
    const { answer, pictures } = this.decoder.picturesAnswered(now, writeAll, this.pictures);
    if (answer === "waiting") return;
    this.asking = false;
    if (this.again) this.ask(now);
    // A terminal that once said how, and is too busy to say it again, still shows them that way.
    else if (answer === "answered" || this.pictures.way === "ask") {
      this.pictures = pictures;
      this.shown = -1n;
    }
  }

  /** The terminal has another size: the next frame writes every cell. */
  resized(now: bigint): void {
    this.diff.invalidate();
    this.shown = -1n;
    this.ask(now);
  }

  /** Only another generation is shown, or the same one again while a large picture, which takes several frames, is on its
   * way. */
  present(frame: Frame, generation: bigint, window: Size, origin: { x: number; y: number }): void {
    if (generation === this.shown && !this.diff.pending) return;
    this.shown = generation;
    const { columns, rows } = frame.size;
    let shown = frame;
    if (columns !== window.columns || rows !== window.rows) {
      this.window.resize({ columns: 0, rows: 0 }); // emptied first: what was there would show through
      this.window.resize(window);
      this.window.surface().compose([{ source: frame, position: origin, region: { origin: { x: 0, y: 0 },
        size: { columns: Math.min(columns, window.columns), rows: Math.min(rows, window.rows) } } }]);
      shown = this.window;
    }
    this.diff.present(shown, this.options, writeAll, this.synchronized);
  }

  /** Take the pictures back, before the terminal is left. */
  drop(): void {
    this.diff.dropPictures(this.options, writeAll);
  }

  close(): void {
    this.diff.close();
    this.window.close();
  }
}

/** The decoder's record as the project's input, the pointer moved into the frame's coordinates. */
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

/** Ctrl+Q leaves; Ctrl+C copies what is selected, and leaves when nothing is. */
function ends(input: Input): "leave" | "copy" | undefined {
  if (input.kind !== EventKind.key || !((input.key.modifiers ?? 0) & KeyModifier.control) || input.key.state === KeyState.release) return undefined;
  return input.key.code === 0x71 ? "leave" : input.key.code === 0x63 ? "copy" : undefined;
}

async function terminal(app: App, sdk: Argand): Promise<number> {
  const size = app.project.size;
  if (!process.stdin.isTTY || !process.stdout.isTTY || !process.stdin.setRawMode) {
    process.stderr.write(`${app.options.title} needs a terminal on stdin and stdout (or --dump PATH)\n`);
    return 1;
  }
  const decoder = sdk.createInputDecoder();
  const presenter = new Presenter(sdk, decoder);
  const queue: Input[] = [];
  let quit = false, inside = true, status = 0;
  const titled = presenter.extended && app.project.mocking !== undefined;
  const restore = (): void => {
    if (!inside) return;
    inside = false;
    try { presenter.drop(); } catch { /* the terminal may be gone */ }
    try { process.stdin.setRawMode?.(false); } catch { /* likewise */ }
    try { writeAll(leave + (titled ? `${ESC}[23;2t` : "")); } catch { /* likewise */ }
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
  process.stdout.on("resize", () => presenter.resized(micro() - epoch));
  // The window's title says that the values are made up; its own comes back at the end.
  if (titled) writeAll(`${ESC}[22;2t${ESC}]2;${app.options.title.replace(/\p{C}/gu, "")}, mock data${ESC}\\`);
  writeAll(enter);
  process.stdin.setRawMode(true);
  process.stdin.resume();
  presenter.ask(micro() - epoch);
  let next = performance.now();
  try {
    while (!quit && !app.leaving) {
      const now = micro() - epoch;
      const deadline = decoder.deadline();
      if (deadline !== undefined && now >= deadline) read(new Uint8Array());
      const window = { columns: process.stdout.columns ?? size.columns, rows: process.stdout.rows ?? size.rows };
      const origin = { x: Math.max(0, Math.floor((window.columns - size.columns) / 2)),
        y: Math.max(0, Math.floor((window.rows - size.rows) / 2)) };
      for (let input = queue.shift(); input; input = queue.shift()) {
        const end = ends(input);
        if (end === "leave") { quit = true; break; }
        const event: SceneInput | undefined = end ? { kind: "copy" } : sceneInput(input, origin);
        if (!event) continue;
        try {
          const report = app.project.dispatch(now, event, { traverseFocus: true, clipboard: true });
          if (end && !report.consumed) { quit = true; break; }
          // A press on a hint, as "n next", gives its key after it.
          const hint = app.project.takePressedKey();
          if (hint) queue.unshift({ kind: EventKind.key, key: { code: hint.code, modifiers: hint.modifiers }, text: hint.text });
          if (report.copied && presenter.extended) sdk.copyToTerminal(app.project.copied, bytes => writeAll(bytes));
          // A paste key the screen did not use pastes the program's own copy; the terminal pastes what others copied.
          if (input.kind === EventKind.key && !report.consumed && sdk.clipboardKey(input.key) === "paste" && app.project.copied)
            app.project.dispatch(now, { kind: "paste", text: app.project.copied }, { traverseFocus: true, clipboard: true });
        } catch { /* a refused event changes nothing */ }
      }
      if (quit) break;
      presenter.settle(now);
      app.project.setCellPixels(presenter.cell);
      app.step(now, false);
      if (app.frame) presenter.present(app.frame, app.generation, window, origin);
      next += 1000 / 60;
      const wait = next - performance.now();
      if (wait < -100) next = performance.now();
      await new Promise<void>(resolve => setTimeout(resolve, Math.max(0, wait)));
    }
  } catch (error) {
    restore();
    process.stderr.write(`${app.options.title}: ${reason(error)}\n`);
    status = 1;
  } finally {
    process.stdin.pause();
    restore();
    presenter.close();
    decoder.close();
  }
  return status;
}

/** Run with the process's arguments; resolves to the exit status. */
export async function run(options: AppOptions, argv: readonly string[] = process.argv.slice(2)): Promise<number> {
  let seconds: number | undefined, fps = 60, dump: string | undefined, events: string | undefined;
  let mock: string | undefined, seed = 0; // the case, "" for the document's
  for (let i = 0; i < argv.length; i++) {
    const value = argv[i + 1];
    if (argv[i] === "--events" && value !== undefined) { events = value; i++; }
    else if (argv[i] === "--seconds" && value !== undefined) { seconds = Number(value); i++; }
    else if (argv[i] === "--fps" && value !== undefined) { fps = Number(value); i++; }
    else if (argv[i] === "--dump" && value !== undefined) { dump = value; i++; }
    else if (argv[i] === "--mock") mock ??= "";
    else if (argv[i] === "--case" && value !== undefined) { mock = value; i++; }
    else if (argv[i] === "--seed" && value !== undefined) {
      seed = /^[0-9]{1,10}$/.test(value) ? Number(value) : 0;
      if (seed < 1 || seed > 0xffffffff) {
        process.stderr.write(`${options.title}: --seed is 1 to 4294967295\n`);
        return 2;
      }
      mock ??= "";
      i++;
    } else {
      process.stderr.write("usage: node main.ts [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]\n");
      return 2;
    }
  }
  const headless = dump !== undefined || seconds !== undefined || events !== undefined;
  // As long as was asked for, or as the file of events takes, or four seconds.
  const span = seconds ?? (events === undefined ? 4 : undefined);
  if (headless && (span !== undefined && !(span >= 0 && span <= 3600) || !(fps >= 1 && fps <= 1000))) {
    process.stderr.write(`${options.title}: --seconds is 0 to 3600 and --fps 1 to 1000\n`);
    return 2;
  }
  let app: App | undefined;
  try {
    const sdk = await load();
    app = new App(options, sdk);
    if (mock !== undefined) {
      try {
        app.project.mock(mock, seed);
      } catch (error) {
        process.stderr.write(`${options.title}: ${reason(error)}\n`);
        return 2;
      }
    }
    app.open(headless, events);
    if (headless) {
      app.headless(span, fps, dump);
      return 0;
    }
    return await terminal(app, sdk);
  } catch (error) {
    process.stderr.write(`${options.title}: ${reason(error)}\n`);
    return 1;
  } finally {
    if (app?.frame && app.project.mocking !== undefined) process.stderr.write(`${options.title}: that was mock data, made up by the program\n`);
    app?.close();
  }
}
