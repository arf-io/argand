// The files of a zip, by name, each checked against its sum and its two records: what the downloads' tests open with.
import {crc32, inflateRawSync} from 'node:zlib';

export function unzip(bytes) {
    const b = Buffer.from(bytes), files = new Map();
    const end = b.length - 22;
    if (b.readUInt32LE(end) !== 0x06054B50) throw new Error('no end record');
    let at = b.readUInt32LE(end + 16);
    for (let n = b.readUInt16LE(end + 10); n > 0; --n) {
        if (b.readUInt32LE(at) !== 0x02014B50) throw new Error(`no directory record at ${at}`);
        const method = b.readUInt16LE(at + 10), sum = b.readUInt32LE(at + 16), packed = b.readUInt32LE(at + 20), size = b.readUInt32LE(at + 24);
        const length = b.readUInt16LE(at + 28), local = b.readUInt32LE(at + 42), name = b.toString('utf8', at + 46, at + 46 + length);
        if (b.readUInt32LE(local) !== 0x04034B50) throw new Error(`${name}: no record of its own`);
        if (b.compare(b, at + 6, at + 32, local + 4, local + 30)) throw new Error(`${name}: its two records differ`);
        const body = b.subarray(local + 30 + length, local + 30 + length + packed);
        const data = method === 8 ? inflateRawSync(body) : body;
        if (data.length !== size || crc32(data) !== sum) throw new Error(`${name}: its size or sum is wrong`);
        files.set(name, data);
        at += 46 + length + b.readUInt16LE(at + 30) + b.readUInt16LE(at + 32);
    }
    if (at !== end) throw new Error('the directory does not end where the end record starts');
    return files;
}
