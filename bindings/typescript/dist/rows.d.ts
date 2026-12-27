import type { Color, Utf8 } from "./index.js";
import type { RawAPI, RawArena } from "./raw.js";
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
/** The native source for a call of the same library. */
export declare function rowSourceHandle(arena: RawArena, source: RowSource): number;
export declare function rowSourceBindings(raw: RawAPI, failure: (code: number) => Error): RowSources;
