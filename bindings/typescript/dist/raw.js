const decoder = new TextDecoder();
const encoder = new TextEncoder();
const pointerSize = 4;
/** The public C API and compiler layouts linked into this WASM instance. */
export class RawAPI {
    native;
    failure;
    modules;
    functions;
    #types = new Map();
    #functions = new Map();
    #constants = new Map();
    #callbacks = new Map();
    #contexts = new Map();
    #lastContext = 0;
    constructor(native, failure) {
        this.native = native;
        this.failure = failure;
        const modules = [];
        for (let index = 0; index < native.argand_binding_module_count(); index++) {
            const address = native.argand_binding_schema(index) >>> 0;
            if (address === 0)
                continue;
            const tail = new Uint8Array(native.memory.buffer, address);
            const end = tail.indexOf(0);
            if (end < 0)
                throw failure(7);
            const module = JSON.parse(decoder.decode(tail.subarray(0, end)));
            modules.push(module.module);
            for (const [key, value] of Object.entries(module.types))
                this.#types.set(key, value);
            for (const [key, value] of Object.entries(module.functions))
                this.#functions.set(key, value);
            for (const [key, value] of Object.entries(module.constants))
                this.#constants.set(key, value);
            for (const [key, value] of Object.entries(module.callbacks))
                this.#callbacks.set(key, value);
        }
        this.modules = Object.freeze(modules);
        this.functions = Object.freeze([...this.#functions.keys()].sort());
    }
    /** Callback registrations not yet closed, for checking that resources are released. */
    get liveCallbacks() {
        return this.#contexts.size;
    }
    signature(name) {
        const value = this.#functions.get(name);
        return value && { result: value.result, args: value.args.map(arg => ({ ...arg })) };
    }
    callbackSignature(name) {
        const value = this.#callbacks.get(name);
        return value && { result: value.result, args: value.args.map(arg => ({ ...arg })) };
    }
    callbacks(handlers) {
        const entries = new Map();
        const pointers = new Map();
        for (const [name, handler] of Object.entries(handlers)) {
            const signature = this.#callbacks.get(name);
            if (!signature)
                throw this.failure(7);
            if (typeof handler !== "function")
                throw this.failure(1);
            entries.set(signature.id, { signature, handler });
            pointers.set(name, this.native.argand_binding_callback_address(signature.id) >>> 0);
        }
        if (!entries.size)
            throw this.failure(1);
        if (this.#lastContext === 0xffffffff)
            throw this.failure(2);
        const token = ++this.#lastContext;
        const callbacks = new RawCallbacks(token, entries, pointers, this.failure, () => this.#contexts.delete(token));
        this.#contexts.set(token, callbacks);
        return callbacks;
    }
    /** @internal */
    invokeCallback(token, id, result, args, count) {
        const callbacks = this.#contexts.get(token >>> 0);
        const entry = callbacks?.entry(id);
        if (!entry || !callbacks || count !== entry.signature.args.length)
            return;
        const view = new DataView(this.native.memory.buffer);
        const slots = Array.from({ length: count }, (_, i) => view.getUint32((args >>> 0) + i * pointerSize, true));
        this.withArena(arena => {
            const frame = new RawCallbackFrame(arena, this.native, this.failure, entry.signature, slots, result >>> 0);
            try {
                const outcome = entry.handler(frame);
                if (outcome !== undefined) {
                    void Promise.resolve(outcome).catch(() => { });
                    throw new TypeError("Native callbacks must return synchronously without a value");
                }
                if (entry.signature.result === "ArgandResult" && !frame.returned)
                    frame.status(0);
            }
            catch (cause) {
                callbacks.save(cause);
                if (entry.signature.result === "ArgandResult")
                    frame.status(9);
            }
            finally {
                frame.expire();
            }
        });
    }
    constant(name) {
        const id = this.#constants.get(name);
        return id === undefined ? undefined : BigInt.asUintN(64, this.native.argand_binding_constant(id));
    }
    size(type) {
        if (type === "pointer" || type.endsWith("*") || type.includes("(*)"))
            return pointerSize;
        const layout = this.#types.get(type);
        if (!layout)
            throw this.failure(7);
        return this.native.argand_binding_layout(layout.size) >>> 0;
    }
    /** Field names of a record in declaration order, nested members as "outer.inner". */
    fields(type) {
        const layout = this.#types.get(type);
        if (!layout)
            throw this.failure(7);
        return Object.keys(layout.fields);
    }
    field(type, name) {
        const layout = this.#types.get(type)?.fields;
        if (!layout || !Object.hasOwn(layout, name))
            throw this.failure(7);
        const field = layout[name];
        return { type: field.type, offset: this.native.argand_binding_layout(field.offset) >>> 0,
            size: this.native.argand_binding_layout(field.size) >>> 0 };
    }
    /** Temporary C storage that lives until the caller closes it. */
    openArena() {
        return new RawArena(this, this.native, this.failure, name => this.#functions.get(name));
    }
    withArena(call) {
        const arena = new RawArena(this, this.native, this.failure, name => this.#functions.get(name));
        try {
            return call(arena);
        }
        finally {
            arena.close();
        }
    }
}
/** Temporary C storage. Native objects still follow the ownership rules in their headers. */
export class RawArena {
    api;
    native;
    failure;
    lookup;
    #allocations = new Map();
    #closed = false;
    constructor(api, native, failure, lookup) {
        this.api = api;
        this.native = native;
        this.failure = failure;
        this.lookup = lookup;
    }
    close() {
        for (const address of this.#allocations.keys())
            this.native.argand_wasm_release(address);
        this.#allocations.clear();
        this.#closed = true;
    }
    #live() {
        if (this.#closed)
            throw this.failure(5);
    }
    /** The binding's native error for a result code. */
    error(code) {
        return this.failure(code);
    }
    allocate(count) {
        this.#live();
        if (!Number.isInteger(count) || count <= 0 || count > 0xffffffff)
            throw this.failure(1);
        const address = this.native.argand_wasm_allocate(count) >>> 0;
        if (address === 0)
            throw this.failure(3);
        this.#allocations.set(address, count);
        new Uint8Array(this.native.memory.buffer, address, count).fill(0);
        return address;
    }
    value(type) {
        this.#live();
        return this.allocate(this.api.size(type));
    }
    owns(address, count) {
        if (!Number.isInteger(address) || !Number.isInteger(count) || count < 0)
            return false;
        for (const [begin, size] of this.#allocations) {
            if (address >= begin && address - begin <= size - count)
                return true;
        }
        return false;
    }
    write(address, data) {
        this.#live();
        if (!this.owns(address, data.length))
            throw this.failure(2);
        new Uint8Array(this.native.memory.buffer, address, data.length).set(data);
    }
    /** Copy data from a live native address, including C-owned borrowed values. */
    read(address, count) {
        this.#live();
        if (!Number.isInteger(address) || !Number.isInteger(count) || count < 0
            || address < 0 || (!address && count))
            throw this.failure(1);
        if (address + count > this.native.memory.buffer.byteLength)
            throw this.failure(2);
        return new Uint8Array(this.native.memory.buffer, address, count).slice();
    }
    setUnsigned(address, size, value) {
        this.#live();
        if (!this.owns(address, size))
            throw this.failure(2);
        const view = new DataView(this.native.memory.buffer);
        switch (size) {
            case 1:
                view.setUint8(address, Number(BigInt.asUintN(8, value)));
                break;
            case 2:
                view.setUint16(address, Number(BigInt.asUintN(16, value)), true);
                break;
            case 4:
                view.setUint32(address, Number(BigInt.asUintN(32, value)), true);
                break;
            case 8:
                view.setBigUint64(address, value, true);
                break;
            default: throw this.failure(1);
        }
    }
    unsigned(address, size) {
        const data = this.read(address, size);
        const view = new DataView(data.buffer);
        switch (size) {
            case 1: return BigInt(view.getUint8(0));
            case 2: return BigInt(view.getUint16(0, true));
            case 4: return BigInt(view.getUint32(0, true));
            case 8: return view.getBigUint64(0, true);
            default: throw this.failure(1);
        }
    }
    setFloat64(address, value) {
        this.#live();
        if (!this.owns(address, 8))
            throw this.failure(2);
        new DataView(this.native.memory.buffer).setFloat64(address, value, true);
    }
    float64(address) {
        return new DataView(this.read(address, 8).buffer).getFloat64(0, true);
    }
    setFloat32(address, value) {
        this.#live();
        if (!this.owns(address, 4))
            throw this.failure(2);
        new DataView(this.native.memory.buffer).setFloat32(address, value, true);
    }
    float32(address) {
        return new DataView(this.read(address, 4).buffer).getFloat32(0, true);
    }
    setPointer(address, target) {
        if (!Number.isInteger(target) || target < 0 || target > 0xffffffff)
            throw this.failure(1);
        this.setUnsigned(address, pointerSize, BigInt(target));
    }
    pointer(address) {
        return Number(this.unsigned(address, pointerSize));
    }
    byteView(value) {
        if (typeof value === "string" && /[\uD800-\uDFFF]/u.test(value))
            throw this.failure(1);
        const bytes = typeof value === "string" ? encoder.encode(value) : value;
        const view = this.value("ArgandByteView");
        if (bytes.length === 0)
            return view;
        const text = this.allocate(bytes.length);
        this.write(text, bytes);
        const data = this.api.field("ArgandByteView", "data"), count = this.api.field("ArgandByteView", "count");
        this.setPointer(view + data.offset, text);
        this.setUnsigned(view + count.offset, count.size, BigInt(bytes.length));
        return view;
    }
    /** Invoke a C function. Every argument is a slot containing a C value. */
    call(name, ...args) {
        this.#live();
        const signature = this.lookup(name);
        if (!signature)
            throw this.failure(7);
        if (args.length !== signature.args.length)
            throw this.failure(1);
        for (const [index, arg] of signature.args.entries()) {
            if (!this.owns(args[index], this.api.size(arg.type)))
                throw this.failure(2);
        }
        const result = signature.result === "void" ? 0 : this.value(signature.result);
        const address = args.length === 0 ? 0 : this.native.argand_wasm_allocate(args.length * pointerSize) >>> 0;
        if (args.length !== 0 && address === 0)
            throw this.failure(3);
        try {
            const slots = new DataView(this.native.memory.buffer);
            for (const [index, arg] of args.entries())
                slots.setUint32(address + index * pointerSize, arg, true);
            if (!this.native.argand_binding_call(signature.id, result, address, args.length))
                throw this.failure(7);
            return result;
        }
        finally {
            if (address !== 0)
                this.native.argand_wasm_release(address);
        }
    }
    /** Invoke a C function returning ArgandResult and throw on a nonzero status. */
    result(name, ...args) {
        this.#live();
        const signature = this.lookup(name);
        if (!signature)
            throw this.failure(7);
        if (signature.result !== "ArgandResult")
            throw this.failure(1);
        const result = Number(this.unsigned(this.call(name, ...args), this.api.size("ArgandResult")));
        if (result !== 0)
            throw this.failure(result | 0);
    }
}
/** Owns callbacks that share one native context token. */
export class RawCallbacks {
    token;
    entries;
    pointers;
    failure;
    release;
    #closed = false;
    #errors = [];
    constructor(token, entries, pointers, failure, release) {
        this.token = token;
        this.entries = entries;
        this.pointers = pointers;
        this.failure = failure;
        this.release = release;
    }
    get context() { return this.#closed ? 0 : this.token; }
    function(name) {
        if (this.#closed)
            throw this.failure(5);
        const address = this.pointers.get(name);
        if (!address)
            throw this.failure(7);
        return address;
    }
    takeErrors() {
        const errors = this.#errors;
        this.#errors = [];
        return errors;
    }
    close() {
        if (!this.#closed)
            this.release();
        this.#closed = true;
    }
    /** @internal */
    entry(id) { return this.#closed ? undefined : this.entries.get(id); }
    /** @internal */
    save(cause) { this.#errors.push(cause); }
}
/** Borrowed C argument and result storage for an active callback. */
export class RawCallbackFrame {
    arena;
    native;
    failure;
    signature;
    slots;
    result;
    #live = true;
    #returned = false;
    constructor(arena, native, failure, signature, slots, result) {
        this.arena = arena;
        this.native = native;
        this.failure = failure;
        this.signature = signature;
        this.slots = slots;
        this.result = result;
    }
    #check() { if (!this.#live)
        throw this.failure(5); }
    /** Copy one by-value argument into the callback arena. */
    argument(index) {
        this.#check();
        const argument = this.signature.args[index];
        if (!argument)
            throw this.failure(2);
        const out = this.arena.value(argument.type);
        this.arena.write(out, this.arena.read(this.slots[index], this.arena.api.size(argument.type)));
        return out;
    }
    /** Copy storage into a live mutable pointer argument using its C contract. */
    writeOutput(index, value, size) {
        this.#check();
        const argument = this.signature.args[index];
        if (!argument || !this.arena.owns(value, size))
            throw this.failure(2);
        if (!argument.type.endsWith("*") || argument.type.startsWith("const "))
            throw this.failure(1);
        const out = this.arena.pointer(this.slots[index]);
        if (!out || out + size > this.native.memory.buffer.byteLength)
            throw this.failure(2);
        new Uint8Array(this.native.memory.buffer, out, size).set(this.arena.read(value, size));
    }
    /** The storage behind a mutable pointer argument, to write into. Until the callback returns or calls C again. */
    output(index, size) {
        this.#check();
        const argument = this.signature.args[index];
        if (!argument)
            throw this.failure(2);
        if (!argument.type.endsWith("*") || argument.type.startsWith("const "))
            throw this.failure(1);
        const out = this.arena.pointer(this.slots[index]);
        if (!out || out + size > this.native.memory.buffer.byteLength)
            throw this.failure(2);
        return new Uint8Array(this.native.memory.buffer, out, size);
    }
    returnValue(value) {
        this.#check();
        if (!this.result)
            throw this.failure(1);
        const size = this.arena.api.size(this.signature.result);
        if (!this.arena.owns(value, size))
            throw this.failure(2);
        new Uint8Array(this.native.memory.buffer, this.result, size).set(this.arena.read(value, size));
        this.#returned = true;
        return undefined;
    }
    /** @internal */
    get returned() { return this.#returned; }
    /** @internal */
    status(code) {
        this.#check();
        const size = this.arena.api.size("ArgandResult");
        const out = new DataView(this.native.memory.buffer);
        if (size === 4)
            out.setUint32(this.result, code, true);
        else if (size === 2)
            out.setUint16(this.result, code, true);
        else
            out.setUint8(this.result, code);
    }
    /** @internal */
    expire() { this.#live = false; }
}
