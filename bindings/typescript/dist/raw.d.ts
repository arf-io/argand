export interface RawExports {
    readonly memory: WebAssembly.Memory;
    argand_wasm_allocate(count: number): number;
    argand_wasm_release(address: number): void;
    argand_binding_module_count(): number;
    argand_binding_schema(module: number): number;
    argand_binding_layout(id: number): number;
    argand_binding_constant(id: number): bigint;
    argand_binding_callback_address(id: number): number;
    argand_binding_call(id: number, result: number, args: number, count: number): number;
}
export interface RawArgument {
    readonly name: string;
    readonly type: string;
}
export interface RawSignature {
    readonly result: string;
    readonly args: readonly RawArgument[];
}
interface RawFunction extends RawSignature {
    readonly id: number;
}
export interface RawField {
    readonly type: string;
    readonly offset: number;
    readonly size: number;
}
type NativeFailure = (code: number) => Error;
/** The public C API and compiler layouts linked into this WASM instance. */
export declare class RawAPI {
    #private;
    private readonly native;
    private readonly failure;
    readonly modules: readonly string[];
    readonly functions: readonly string[];
    constructor(native: RawExports, failure: NativeFailure);
    /** Callback registrations not yet closed, for checking that resources are released. */
    get liveCallbacks(): number;
    signature(name: string): RawSignature | undefined;
    callbackSignature(name: string): RawSignature | undefined;
    callbacks(handlers: Readonly<Record<string, RawCallback>>): RawCallbacks;
    /** @internal */
    invokeCallback(token: number, id: number, result: number, args: number, count: number): void;
    constant(name: string): bigint | undefined;
    size(type: string): number;
    /** Field names of a record in declaration order, nested members as "outer.inner". */
    fields(type: string): string[];
    field(type: string, name: string): RawField;
    /** Temporary C storage that lives until the caller closes it. */
    openArena(): RawArena;
    withArena<T>(call: (arena: RawArena) => T): T;
}
/** Temporary C storage. Native objects still follow the ownership rules in their headers. */
export declare class RawArena {
    #private;
    readonly api: RawAPI;
    private readonly native;
    private readonly failure;
    private readonly lookup;
    constructor(api: RawAPI, native: RawExports, failure: NativeFailure, lookup: (name: string) => RawFunction | undefined);
    close(): void;
    /** The binding's native error for a result code. */
    error(code: number): Error;
    allocate(count: number): number;
    value(type: string): number;
    owns(address: number, count: number): boolean;
    write(address: number, data: Uint8Array): void;
    /** Copy data from a live native address, including C-owned borrowed values. */
    read(address: number, count: number): Uint8Array;
    setUnsigned(address: number, size: number, value: bigint): void;
    unsigned(address: number, size: number): bigint;
    setFloat64(address: number, value: number): void;
    float64(address: number): number;
    setFloat32(address: number, value: number): void;
    float32(address: number): number;
    setPointer(address: number, target: number): void;
    pointer(address: number): number;
    byteView(value: string | Uint8Array): number;
    /** Invoke a C function. Every argument is a slot containing a C value. */
    call(name: string, ...args: number[]): number;
    /** Invoke a C function returning ArgandResult and throw on a nonzero status. */
    result(name: string, ...args: number[]): void;
}
export type RawCallback = (frame: RawCallbackFrame) => undefined;
interface CallbackEntry {
    readonly signature: RawFunction;
    readonly handler: RawCallback;
}
/** Owns callbacks that share one native context token. */
export declare class RawCallbacks {
    #private;
    private readonly token;
    private readonly entries;
    private readonly pointers;
    private readonly failure;
    private readonly release;
    constructor(token: number, entries: ReadonlyMap<number, CallbackEntry>, pointers: ReadonlyMap<string, number>, failure: NativeFailure, release: () => void);
    get context(): number;
    function(name: string): number;
    takeErrors(): unknown[];
    close(): void;
    /** @internal */
    entry(id: number): CallbackEntry | undefined;
    /** @internal */
    save(cause: unknown): void;
}
/** Borrowed C argument and result storage for an active callback. */
export declare class RawCallbackFrame {
    #private;
    readonly arena: RawArena;
    private readonly native;
    private readonly failure;
    private readonly signature;
    private readonly slots;
    private readonly result;
    constructor(arena: RawArena, native: RawExports, failure: NativeFailure, signature: RawSignature, slots: readonly number[], result: number);
    /** Copy one by-value argument into the callback arena. */
    argument(index: number): number;
    /** Copy storage into a live mutable pointer argument using its C contract. */
    writeOutput(index: number, value: number, size: number): void;
    /** The storage behind a mutable pointer argument, to write into. Until the callback returns or calls C again. */
    output(index: number, size: number): Uint8Array;
    returnValue(value: number): undefined;
    /** @internal */
    get returned(): boolean;
    /** @internal */
    status(code: number): void;
    /** @internal */
    expire(): void;
}
export {};
