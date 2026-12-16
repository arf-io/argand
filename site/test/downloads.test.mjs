import assert from 'node:assert/strict';
import test from 'node:test';
import {arrange, zip} from '../src/js/downloads.mjs';
import {unzip} from './unzip.mjs';

const bytes = text => new TextEncoder().encode(text);
const open = async blob => unzip(new Uint8Array(await blob.arrayBuffer()));

test('a zip holds every file, whole, under its name', async () => {
    const noise = Uint8Array.from({length: 5000}, (_, i) => (i * i * 31 + (i >> 3) * 17) & 255);
    const files = [['x-export/README.md', bytes('# x\n'.repeat(4000))], ['x-export/c/main.c', bytes('int main(void) { return 0; }\n')],
                   ['x-export/empty', new Uint8Array(0)], ['x-export/noise', noise], ['x-export/marée.txt', bytes('é')]];
    const blob = await zip(files, new Date(2026, 11, 12, 7, 5, 30));
    const read = await open(blob);
    assert.deepEqual([...read.keys()], files.map(([name]) => name));
    for (const [name, data] of files) assert.ok(read.get(name).equals(Buffer.from(data)), name);
    assert.ok(blob.size < 10000, `16000 bytes of one line repeated are compressed (${blob.size})`);
});

test('a zip is whole where the browser cannot compress', async () => {
    const kept = globalThis.CompressionStream;
    globalThis.CompressionStream = undefined;
    try {
        const read = await open(await zip([['a', bytes('a'.repeat(900))]]));
        assert.equal(read.get('a').toString(), 'a'.repeat(900));
    } finally { globalThis.CompressionStream = kept; }
});

test('an export of several files is one zip that opens into one directory', () => {
    const written = new Map([['/tide-export/project.json', 1], ['/tide-export/c/main.c', 2], ['/tide-export/rust/src/main.rs', 3]]);
    assert.deepEqual(arrange(written), [{kind: 'exported', name: 'tide-export.zip', zipped: true,
        files: [['tide-export/project.json', 1], ['tide-export/c/main.c', 2], ['tide-export/rust/src/main.rs', 3]]}]);
    assert.deepEqual(arrange(new Map([['/a/b/x-export/one', 1], ['/a/b/x-export/c/two', 2]]))[0].files.map(f => f[0]), ['x-export/one', 'x-export/c/two']);
    assert.deepEqual(arrange(new Map([['/one', 1], ['/two/three', 2]])), [{kind: 'exported', name: 'files.zip', zipped: true, files: [['one', 1], ['two/three', 2]]}]);
});

test('one file is offered as it is', () => {
    assert.deepEqual(arrange(new Map([['/packs/mine.json', 1]])), [{kind: 'exported', name: 'mine.json', files: [['mine.json', 1]]}]);
});

test('a save offers the screen under its own name and not the library\'s index', () => {
    assert.deepEqual(arrange(new Map([['/library/tide.argand.json', 1], ['/library/index.json', 2]])),
                     [{kind: 'saved', name: 'tide.argand.json', files: [['tide.argand.json', 1]]}]);
    assert.deepEqual(arrange(new Map([['/library/index.json', 2]])), []);
    assert.equal(arrange(new Map([['/library/packs/mine.json', 1]]))[0].name, 'mine.json');
});
