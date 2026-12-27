import { copyNativeValue, nativeField, packedColor, pointerSlot, setNativeField, toU32 } from "./native.js";
const sources = new WeakMap();
/** The native source for a call of the same library. */
export function rowSourceHandle(arena, source) {
    const handle = sources.get(source);
    if (!handle)
        throw new TypeError("source comes from createRowSource");
    return handle(arena.api);
}
function count(arena, value) {
    if (!Number.isSafeInteger(value) || value < 0)
        throw new RangeError("Expected a count of rows");
    const out = arena.value("uint64_t");
    arena.setUnsigned(out, 8, BigInt(value));
    return out;
}
export function rowSourceBindings(raw, failure) {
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
            const live = () => {
                if (!handle)
                    throw failure(5);
                return handle;
            };
            const view = (name) => raw.withArena(arena => {
                const out = arena.value(viewType);
                arena.result("argand_row_source_view", pointerSlot(arena, live()), pointerSlot(arena, out));
                return nativeField(arena, out, viewType, name);
            });
            const source = Object.freeze({
                get columns() { return view("columns"); },
                get rows() { return view("rows"); },
                get revision() { return view("revision"); },
                write(first, rows) {
                    const width = view("columns");
                    if (rows.some(row => row.length !== width))
                        throw new RangeError("Every row needs one cell per column");
                    raw.withArena(arena => {
                        const size = arena.api.size(cellType), total = toU32(rows.length * width);
                        const cells = total ? arena.allocate(total * size) : 0;
                        let entry = cells;
                        const text = (name, value) => copyNativeValue(arena, "ArgandByteView", entry + arena.api.field(cellType, name).offset, arena.byteView(value));
                        for (const row of rows)
                            for (const given of row) {
                                const cell = typeof given === "string" || given instanceof Uint8Array ? { text: given } : given;
                                text("text", cell.text);
                                text("link", cell.link ?? "");
                                if (cell.foreground)
                                    setNativeField(arena, entry, cellType, "foreground", packedColor(cell.foreground));
                                if (cell.background)
                                    setNativeField(arena, entry, cellType, "background", packedColor(cell.background));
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
                    if (!handle)
                        return;
                    const native = handle;
                    handle = 0;
                    raw.withArena(arena => arena.call("argand_row_source_destroy", pointerSlot(arena, native)));
                },
            });
            sources.set(source, other => {
                if (other !== raw)
                    throw failure(1);
                return live();
            });
            return source;
        },
    };
}
