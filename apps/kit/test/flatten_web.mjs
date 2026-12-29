// The page's cells flatten a translucent color as the presenter does: the
// same program as kit_flatten, built for wasm32-wasi, run here as the page
// runs it (kit_web.c, parked, then one argand_kit_web_frame). Usage:
//   node flatten_web.mjs argand_kit_flatten_test.wasm
import {readFileSync} from 'node:fs';
import {WASI} from 'node:wasi';
import assert from 'node:assert/strict';
import {painterImports} from '../../../gallery/web/painter.mjs';

const matte = [20, 40, 200], fill = [200, 100, 50, 128];
const lin = v => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; };
const enc = v => Math.round(255 * (v <= 0.0031308 ? 12.92 * v : 1.055 * v ** (1 / 2.4) - 0.055));
const over = (below, above, a) => below.map((b, i) => enc(lin(b) * (1 - a) + lin(above[i]) * a));
const linear = over(matte, fill, fill[3] / 255);
const encoded = matte.map((m, i) => Math.floor((m * (255 - fill[3]) + fill[i] * fill[3] + 127) / 255));
assert.notDeepEqual(linear, encoded, 'the case must tell the two blends apart');
const ghost = over(linear, [255, 255, 255], 128 / 255);
const rgb = v => [(v >> 16) & 255, (v >> 8) & 255, v & 255];
const near = (got, want) => got.every((v, i) => Math.abs(v - want[i]) <= 1);

const PARK = Symbol('park');
const wasi = new WASI({version: 'preview1', args: ['argand']});
const module = await WebAssembly.compile(readFileSync(process.argv[2]));
const instance = await WebAssembly.instantiate(module, {
    ...wasi.getImportObject(),
    argand: {...painterImports({}, () => null), park() { throw PARK; }, open() {}, copy() { return 0; }},
});
// wasi.start binds the instance's memory and calls _start; it is in every Node release that has
// node:wasi, which finalizeBindings is not. The park still unwinds out of it.
try { wasi.start(instance); } catch (error) { if (error !== PARK) throw error; }
assert.ok(instance.exports.argand_kit_web_running(), 'the application did not start');

assert.equal(instance.exports.argand_kit_web_frame(0, 12, 4), 0);
const cells = new Uint32Array(instance.exports.memory.buffer, instance.exports.argand_kit_web_cells(), 12 * 4 * 4);
for (let y = 0; y < 4; y++) for (let x = 0; x < 12; x++) {
    const [scalar, fg, bg] = cells.subarray((y * 12 + x) * 4, (y * 12 + x) * 4 + 3);
    const where = `cell ${x},${y}`;
    assert.ok(near(rgb(bg), linear), `${where}: background ${rgb(bg)}; linear light gives ${linear}, encoded sRGB ${encoded}`);
    if (x === 0 && y === 0) {
        assert.equal(scalar, 65);
        assert.ok(near(rgb(fg), ghost), `${where}: foreground ${rgb(fg)}; linear light gives ${ghost}`);
    } else if (y >= 2) {
        assert.ok(near(rgb(fg), linear), `${where}: thumbnail half ${rgb(fg)}; linear light gives ${linear}, encoded sRGB ${encoded}`);
    }
}
console.log(`web flatten ok: fill, foreground ${ghost} and thumbnail at ${linear} (encoded sRGB would be ${encoded})`);
