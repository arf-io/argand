// What an application writes, as downloads: an export of several files is one
// zip, which the browser starts to download at once; a screen saved to the
// library is offered as its own file. A row at the bottom right says so, can
// be closed, and leaves by itself.
const encoder = new TextEncoder();

const TABLE = Uint32Array.from({length: 256}, (_, n) => {
    for (let k = 0; k < 8; ++k) n = n & 1 ? 0xEDB88320 ^ (n >>> 1) : n >>> 1;
    return n;
});
function crc32(data) {
    let c = 0xFFFFFFFF;
    for (let i = 0; i < data.length; ++i) c = TABLE[(c ^ data[i]) & 255] ^ (c >>> 8);
    return (c ^ 0xFFFFFFFF) >>> 0;
}

// The data compressed, or null where the browser cannot or it would not be smaller.
async function deflate(data) {
    try {
        const stream = new Blob([data]).stream().pipeThrough(new CompressionStream('deflate-raw'));
        const packed = new Uint8Array(await new Response(stream).arrayBuffer());
        return packed.length < data.length ? packed : null;
    } catch { return null; }
}

// A zip of [name, bytes] pairs, in their order. Names are UTF-8 with / between directories.
export async function zip(files, when = new Date()) {
    const time = when.getHours() << 11 | when.getMinutes() << 5 | when.getSeconds() >> 1;
    const date = Math.max(0, when.getFullYear() - 1980) << 9 | (when.getMonth() + 1) << 5 | when.getDate();
    const parts = [], directory = [];
    let at = 0;
    const put = (list, bytes) => { list.push(bytes); return bytes.length; };
    for (const [path, data] of files) {
        const name = encoder.encode(path), packed = await deflate(data), body = packed ?? data;
        // What the two records of a file share: version 2.0, UTF-8 names, the method, the time, the sum and the sizes.
        const shared = new DataView(new ArrayBuffer(26));
        [20, 0x0800, packed ? 8 : 0, time, date].forEach((value, i) => shared.setUint16(i * 2, value, true));
        [crc32(data), body.length, data.length].forEach((value, i) => shared.setUint32(10 + i * 4, value, true));
        shared.setUint16(22, name.length, true);
        const fields = new Uint8Array(shared.buffer);
        directory.push([name, fields, at]);
        at += put(parts, Uint8Array.of(0x50, 0x4B, 3, 4)) + put(parts, fields) + put(parts, name) + put(parts, body);
    }
    const start = at;
    for (const [name, fields, offset] of directory) {
        const rest = new DataView(new ArrayBuffer(14));     // no comment, disk 0, no attributes
        rest.setUint32(10, offset, true);
        at += put(parts, Uint8Array.of(0x50, 0x4B, 1, 2, 20, 0)) + put(parts, fields) + put(parts, new Uint8Array(rest.buffer)) + put(parts, name);
    }
    const end = new DataView(new ArrayBuffer(22));
    end.setUint32(0, 0x06054B50, true);
    end.setUint16(8, directory.length, true);
    end.setUint16(10, directory.length, true);
    end.setUint32(12, at - start, true);
    end.setUint32(16, start, true);
    parts.push(new Uint8Array(end.buffer));
    return new Blob(parts, {type: 'application/zip'});
}

const base = path => path.slice(path.lastIndexOf('/') + 1);

// What to offer of the files written together, as [path, bytes] pairs:
//   saved     a file of the library (a screen, the person's own pack), under its own name; its index is Argand Stage's
//             own and is not offered
//   exported  everything else: one file as it is, several as a zip named after the directory that holds them all,
//             which is also the one directory the zip opens into
export function arrange(written) {
    const offers = [], rest = [];
    for (const [path, data] of written) {
        if (!path.startsWith('/library/')) rest.push([path, data]);
        else if (path !== '/library/index.json') offers.push({kind: 'saved', name: base(path), files: [[base(path), data]]});
    }
    if (rest.length === 1) offers.push({kind: 'exported', name: base(rest[0][0]), files: [[base(rest[0][0]), rest[0][1]]]});
    else if (rest.length) {
        let common = rest[0][0].split('/').slice(1, -1);
        for (const [path] of rest) {
            const parts = path.split('/').slice(1, -1);
            let same = 0;
            while (same < common.length && common[same] === parts[same]) ++same;
            common = common.slice(0, same);
        }
        const above = common.slice(0, -1).reduce((n, part) => n + part.length + 1, 1);
        offers.push({kind: 'exported', name: `${common.at(-1) ?? 'files'}.zip`, zipped: true, files: rest.map(([path, data]) => [path.slice(above), data])});
    }
    return offers;
}

// Take a row away after so many seconds in view. The count starts again when the pointer or the keyboard leaves the
// row and when the person comes back from another tab, where they may be attaching the file to something.
function leaveLater(row, seconds, leave, signal) {
    let timer = 0;
    const count = () => {
        clearTimeout(timer);
        if (!document.hidden && !row.matches(':hover') && !row.querySelector(':focus-visible')) timer = setTimeout(leave, seconds * 1000);
    };
    for (const type of ['pointerenter', 'pointerleave', 'focusin']) row.addEventListener(type, count, {signal});
    row.addEventListener('focusout', () => setTimeout(() => { if (!signal.aborted) count(); }), {signal});
    document.addEventListener('visibilitychange', count, {signal});
    signal.addEventListener('abort', () => clearTimeout(timer));
    count();
}

// The files an application writes, offered in `el`: at most one row for the last export and one for the last save.
export function tray(el, files, {seconds = 15, back = () => {}} = {}) {
    const rows = new Map(), turn = {saved: 0, exported: 0};
    let written = null;
    async function offer({kind, name, files: held, zipped}) {
        const mine = ++turn[kind];
        const blob = zipped ? await zip(held) : new Blob([held[0][1]], {type: 'application/octet-stream'});
        if (mine !== turn[kind]) return;                    // a later one was faster
        rows.get(kind)?.();
        const gone = new AbortController();
        const row = document.createElement('div'), link = document.createElement('a'), close = document.createElement('button');
        link.href = URL.createObjectURL(blob);
        link.download = link.textContent = name;
        link.addEventListener('click', event => { if (event.isTrusted) back(); });
        close.type = 'button';
        close.textContent = '×';
        close.setAttribute('aria-label', `Close: ${name}`);
        const leave = () => {
            if (gone.signal.aborted) return;
            gone.abort();
            rows.delete(kind);
            row.remove();
            setTimeout(() => URL.revokeObjectURL(link.href), 60000);    // a download may still be reading it
        };
        close.addEventListener('click', () => { leave(); back(); });
        row.append(link, ...(zipped ? [Object.assign(document.createElement('span'), {textContent: `${held.length} files`})] : []), close);
        rows.set(kind, leave);
        el.append(row);
        leaveLater(row, seconds, leave, gone.signal);
        if (kind === 'exported') link.click();
    }
    // An application writes an export's files in one go: what arrives before the browser's next turn belongs together.
    files.onwrite = (path, data) => {
        if (!written) {
            written = new Map();
            setTimeout(() => { const all = written; written = null; arrange(all).forEach(offer); });
        }
        written.set(path, data);
    };
}
