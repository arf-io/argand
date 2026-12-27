// The files that the front page's programs are in: each is fetched once, early or when it is wanted, says how much of it
// is here, and is tried again when it did not come.
//
// Without a browser underneath, so it is tested as it is (site/test/programs.test.mjs): what fetches, and the clock, are given.
export const LOADING = 1, STARTING = 2, READY = 3, RETRYING = 4, FAILED = 5, WAITING = 6;      // apps/kit/kit.h, ArgandKitPartState
export const AGAIN_MS = 2000;                       // how long after a failure it is tried once more by itself

// When a program is fetched: what the visitor chose, kept by the browser. Early is the default, so that each is there when
// somebody comes to it; whose browser asks to save data has each fetched at its place, until they choose something else.
export const EARLY = 1, REACHED = 2, ASKED = 3;                                  // apps/kit/kit.h, ArgandKitPartsWhen
const WHENS = {early: EARLY, reached: REACHED, asked: ASKED}, KEPT = 'argand-programs';
export function whenKept(storage, saves) {
    let kept = null;
    try { kept = storage().getItem(KEPT); } catch { /* storage can be off: the choice holds for this visit */ }
    return (Object.hasOwn(WHENS, kept ?? '') && WHENS[kept]) || (saves ? REACHED : EARLY);
}
export function keepWhen(storage, when) {
    const word = Object.keys(WHENS).find(word => WHENS[word] === when);
    try { storage().setItem(KEPT, word); } catch { /* as above */ }
}

export class Programs {
    // load(url, {priority, fresh, told}): a promise of what a file holds; told(bytes) says how much of it is here.
    // sizes: the bytes of each file, unpacked, by its address, where they are known.
    constructor(load, {sizes = {}, later = (then, ms) => setTimeout(then, ms), warn = () => {}} = {}) {
        this.load = load; this.sizes = sizes; this.later = later; this.warn = warn; this.files = new Map();
    }
    // What the file holds, or null until it is here. The first who wants it has it fetched.
    want(url, priority = 'auto') {
        const file = this.files.get(url);
        if (file) return file.value;
        const begun = {state: LOADING, got: 0, value: null, tries: 0};
        this.files.set(url, begun);
        this.fetch(url, begun, priority);
        return null;
    }
    // Whether it was asked for, whatever came of it.
    asked(url) { return this.files.has(url); }
    // How it stands: its state, and the percent of it that is here, -1 where nobody knows.
    how(url) {
        const file = this.files.get(url), size = this.sizes[url];
        if (!file) return {state: LOADING, percent: -1};
        return {state: file.state, percent: file.state === READY ? 100 : size ? Math.min(99, Math.floor(file.got / size * 100)) : -1};
    }
    // Somebody asks for one that failed: it has as many tries again as at first.
    again(url) {
        const file = this.files.get(url);
        if (file?.state !== FAILED) return;
        Object.assign(file, {state: LOADING, got: 0, tries: 0});
        this.fetch(url, file, 'auto', true);
    }
    // One that came, and is of no use: the next who wants it has it fetched anew, past what the browser keeps.
    drop(url) {
        const file = this.files.get(url);
        if (file?.state !== READY) return;
        Object.assign(file, {state: LOADING, got: 0, tries: 0, value: null});
        this.fetch(url, file, 'auto', true);
    }
    // The line is back: everything that failed is asked for again.
    online() { for (const url of this.files.keys()) this.again(url); }

    async fetch(url, file, priority, fresh = false) {
        file.tries++;
        try {
            file.value = await this.load(url, {priority, fresh, told: got => { file.got = got; file.state = LOADING; }});
            file.state = READY;
        } catch (error) {
            this.warn(`${url}: ${error?.message ?? error}`);
            file.got = 0;
            if (file.tries > 1) { file.state = FAILED; return; }
            file.state = RETRYING;
            this.later(() => this.fetch(url, file, 'auto', fresh), AGAIN_MS);
        }
    }
}

// What a response says, compiled while it comes. told(bytes), where it is given, says how much of it is here, unpacked;
// when nothing has come for quiet milliseconds the fetch is given up.
export async function fetchProgram(url, {priority = 'auto', cache = 'default', told = null, quiet = 0} = {}) {
    const stop = new AbortController();
    let timer = 0;
    const heard = () => { if (quiet) { clearTimeout(timer); timer = setTimeout(() => stop.abort(new Error('nothing came any more')), quiet); } };
    heard();
    try {
        const response = await fetch(url, {priority, cache, signal: stop.signal});
        if (response.ok === false) throw new Error(`the server says ${response.status}`);
        if (told || quiet) {
            // A copy is counted, so that the browser compiles the response that it fetched, and may keep what it made.
            const copy = response.clone().body?.getReader();
            let got = 0;
            const count = async () => { for (;;) { const {done, value} = await copy.read(); if (done) return; got += value.length; heard(); told?.(got); } };
            if (copy) count().catch(() => {});      // what is wrong with the one is wrong with the other
        }
        // A server that has another type for it, or an old browser: all of it first.
        if (!WebAssembly.compileStreaming || !/^application\/wasm\b/i.test(response.headers.get('content-type') ?? '')) return await WebAssembly.compile(await response.arrayBuffer());
        return await WebAssembly.compileStreaming(response);
    } finally { clearTimeout(timer); }
}
const compiled = new Map();
export function compile(url) {
    const key = String(url);
    let module = compiled.get(key);
    if (!module) {
        compiled.set(key, module = fetchProgram(url));
        // One that did not come is asked for again by the next who wants it.
        module.catch(() => compiled.delete(key));
    }
    return module;
}
