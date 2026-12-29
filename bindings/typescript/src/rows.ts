import type { Color, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
import { copyNativeValue, nativeField, packedColor, pointerSlot, setNativeField, toU32 } from "./native.js";

/* Rows that may change while tables show them (<argand/rows.h>). */

/** What one column of one row says. A plain text stands for a cell that looks as its row does. */
export interface RowCell {
  readonly text: Utf8;
  /** Where it leads. */
  readonly link?: Utf8;
  /** Its ink, and what lies under it. Left out: as its row. */
  readonly foreground?: Color;
  readonly background?: Color;
}

export interface RowSourceOptions {
  readonly columns: number;
  /** Empty ones to start with. */
  readonly rows?: number;
  /** Of a text or an address; 1024 when omitted. */
  readonly maxCellBytes?: number;
}

/** A source that holds its rows, for TableOptions.source. Only the cells that a write changes are drawn again. Several
 * tables can show one source, also of different trees. */
export interface RowSource {
  readonly columns: number;
  /** How many there are now. */
  readonly rows: number;
  /** Grows with every change. */
  readonly revision: number;
  /** Put rows in from the row first on, which is at most the count there is. Rows after the last are added. Every row has
   * one cell per column. A refused call leaves the source as it was. */
  write(first: number, rows: readonly (readonly (Utf8 | RowCell)[])[]): void;
  /** Make the rows more, with empty ones, or fewer: the last ones go. */
  resize(rows: number): void;
  /** Let go of the rows. Tables that showed them show none. */
  close(): void;
}

export interface RowSources {
  createRowSource(options: RowSourceOptions): RowSource;
}

const sources = new WeakMap<RowSource, (raw: RawAPI) => number>();

/** The native source for a call of the same library. */
export function rowSourceHandle(arena: RawArena, source: RowSource): number {
  const handle = sources.get(source);
  if (!handle) throw new TypeError("source comes from createRowSource");
  return handle(arena.api);
}

function count(arena: RawArena, value: number): number {
  if (!Number.isSafeInteger(value) || value < 0) throw new RangeError("Expected a count of rows");
  const out = arena.value("uint64_t");
  arena.setUnsigned(out, 8, BigInt(value));
  return out;
}

export function rowSourceBindings(raw: RawAPI, failure: (code: number) => Error): RowSources {
  const cellType = "ArgandRowCell", optionsType = "ArgandRowSourceOptions", viewType = "ArgandRowSourceView";
  return {
    createRowSource(options) {
      let handle = raw.withArena(arena => {
        const native = arena.value(optionsType), out = arena.value("pointer");
        setNativeField(arena, native, optionsType, "columns", toU32(options.columns));
        setNativeField(arena, native, optionsType, "rows", arena.unsigned(count(arena, options.rows ?? 0), 8));
        setNativeField(arena, native, optionsType, "max_cell_bytes", toU32(options.maxCellBytes ?? 0));
        arena.result("argand_row_source_create", pointerSlot(arena, 0), pointerSlot(arena, native), pointerSlot(arena, out));
        return arena.pointer(out);
      });
      const live = (): number => {
        if (!handle) throw failure(5);
        return handle;
      };
      const view = (name: string): number => raw.withArena(arena => {
        const out = arena.value(viewType);
        arena.result("argand_row_source_view", pointerSlot(arena, live()), pointerSlot(arena, out));
        return nativeField(arena, out, viewType, name);
      });
      const source: RowSource = Object.freeze<RowSource>({
        get columns() { return view("columns"); },
        get rows() { return view("rows"); },
        get revision() { return view("revision"); },
        write(first, rows) {
          const width = view("columns");
          if (rows.some(row => row.length !== width)) throw new RangeError("Every row needs one cell per column");
          raw.withArena(arena => {
            const size = arena.api.size(cellType), total = toU32(rows.length * width);
            const cells = total ? arena.allocate(total * size) : 0;
            let entry = cells;
            const text = (name: string, value: Utf8) =>
              copyNativeValue(arena, "ArgandByteView", entry + arena.api.field(cellType, name).offset, arena.byteView(value));
            for (const row of rows) for (const given of row) {
              const cell: RowCell = typeof given === "string" || given instanceof Uint8Array ? { text: given } : given;
              text("text", cell.text);
              text("link", cell.link ?? "");
              if (cell.foreground) setNativeField(arena, entry, cellType, "foreground", packedColor(cell.foreground));
              if (cell.background) setNativeField(arena, entry, cellType, "background", packedColor(cell.background));
              entry += size;
            }
            const given = arena.value("size_t");
            arena.setUnsigned(given, arena.api.size("size_t"), BigInt(total));
            arena.result("argand_row_source_write", pointerSlot(arena, live()), count(arena, first), pointerSlot(arena, cells), given);
          });
        },
        resize: rows => raw.withArena(arena => {
          arena.result("argand_row_source_resize", pointerSlot(arena, live()), count(arena, rows));
        }),
        close() {
          if (!handle) return;
          const native = handle;
          handle = 0;
          raw.withArena(arena => arena.call("argand_row_source_destroy", pointerSlot(arena, native)));
        },
      });
      sources.set(source, other => {
        if (other !== raw) throw failure(1);
        return live();
      });
      return source;
    },
  };
}
