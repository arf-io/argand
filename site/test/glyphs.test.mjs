// What the page draws for a sextant, an octant and a wedge: every one of them on a canvas of the test's own, against the
// parts and the sides that its Unicode name says.
import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync, readdirSync} from 'node:fs';
import {fontOf, isGeometric, lettersOf, paintGeometric, paintLines} from '../../gallery/web/glyphs.mjs';
import {CellCanvas} from '../../gallery/web/canvas.mjs';

const unicode = new URL('../../unicode/', import.meta.url);
const data = readFileSync(new URL(`${readdirSync(unicode).filter(name => /^\d/.test(name)).sort().at(-1)}/UnicodeData.txt`, unicode), 'utf8');
const named = [...data.matchAll(/^([0-9A-F]+);(BLOCK (?:SEXTANT|OCTANT)-\d+|[A-Z ]*BLOCK DIAGONAL [A-Z ]+);/gm)].map(([, scalar, name]) => [parseInt(scalar, 16), name]);

// A canvas of one cell that keeps what is filled: rectangles, and a path by the middle of each pixel.
function cell(w, h) {
    const on = new Uint8Array(w * h);
    let path = [];
    return {on, w, h,
        fillRect(x, y, a, b) { for (let j = y; j < y + b; j++) for (let i = x; i < x + a; i++) if (i >= 0 && j >= 0 && i < w && j < h) on[j * w + i] = 1; },
        beginPath() { path = []; }, lineTo(x, y) { path.push([x, y]); },
        fill() {
            for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
                let inside = false;
                path.forEach(([ax, ay], k) => {
                    const [bx, by] = path[(k + 1) % path.length], x = i + 0.5, y = j + 0.5;
                    if (ay > y !== by > y && x < ax + (bx - ax) * (y - ay) / (by - ay)) inside = !inside;
                });
                if (inside) on[j * w + i] = 1;
            }
        }};
}

test('sextants and octants fill the parts of their names, at any size of a cell', () => {
    const parts = named.filter(([, name]) => name.startsWith('BLOCK'));
    assert.equal(parts.length, 60 + 230);
    for (const [scalar, name] of parts) for (const [w, h] of [[8, 16], [9, 19], [12, 24]]) {
        const canvas = cell(w, h), rows = name.includes('SEXTANT') ? 3 : 4, digits = name.split('-')[1];
        assert.ok(isGeometric(scalar) && paintGeometric(canvas, scalar, 0, 0, w, h), name);
        for (let k = 0; k < rows * 2; k++) {
            const x = Math.floor((k % 2 + 0.5) * w / 2), y = Math.floor((Math.floor(k / 2) + 0.5) * h / rows);
            assert.equal(canvas.on[y * w + x], Number(digits.includes(String(k + 1))), `${name} at part ${k + 1} of ${w} x ${h}`);
        }
    }
});

test('wedges lie on the side of their line that their names say', () => {
    const places = {'UPPER LEFT': [0, 0], 'UPPER MIDDLE LEFT': [0, 2], 'LOWER MIDDLE LEFT': [0, 4], 'LOWER LEFT': [0, 6], 'UPPER CENTRE': [3, 0], 'LOWER CENTRE': [3, 6],
                    'UPPER RIGHT': [6, 0], 'UPPER MIDDLE RIGHT': [6, 2], 'LOWER MIDDLE RIGHT': [6, 4], 'LOWER RIGHT': [6, 6]};
    const wedges = named.filter(([scalar]) => scalar >= 0x1fb3c && scalar <= 0x1fb67);
    assert.equal(wedges.length, 44);
    for (const [scalar, name] of wedges) {
        const [, corner, from, to] = name.match(/^([A-Z]+ [A-Z]+) BLOCK DIAGONAL ([A-Z ]+) TO ([A-Z ]+)$/);
        const [ax, ay] = places[from], [bx, by] = places[to], [cx, cy] = places[corner], w = 12, h = 24, canvas = cell(w, h);
        assert.ok(isGeometric(scalar) && paintGeometric(canvas, scalar, 0, 0, w, h), name);
        const side = (x, y) => (bx - ax) * (y - ay) - (by - ay) * (x - ax);
        for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
            const here = side((i + 0.5) * 6 / w, (j + 0.5) * 6 / h);
            if (Math.abs(here) > 0.01) assert.equal(canvas.on[j * w + i], Number(here > 0 === side(cx, cy) > 0), `${name} at ${i}, ${j}`);
        }
    }
    // The triangles that meet in the middle of the cell: a quarter each, and the cell without one.
    for (let scalar = 0x1fb68; scalar <= 0x1fb6f; scalar++) {
        const canvas = cell(12, 24);
        assert.ok(isGeometric(scalar) && paintGeometric(canvas, scalar, 0, 0, 12, 24));
        const share = canvas.on.reduce((a, b) => a + b) / 288;
        assert.ok(Math.abs(share - (scalar < 0x1fb6c ? 0.75 : 0.25)) < 0.06, `${scalar.toString(16)} fills ${share}`);
    }
});

test('a character beside them is left to the font', () => {
    for (const scalar of [0x1cde6, 0x1fb70, 0x1f642, 0x41]) {
        const canvas = cell(8, 16);
        assert.ok(!isGeometric(scalar) && !paintGeometric(canvas, scalar, 0, 0, 8, 16) && !canvas.on.some(Boolean));
    }
});

test('the corner triangles fill the half of the cell that their names say', () => {
    for (const [scalar, right, lower] of [[0x25e2, true, true], [0x25e3, false, true], [0x25e4, false, false], [0x25e5, true, false]]) {
        const w = 12, h = 24, canvas = cell(w, h);
        assert.ok(isGeometric(scalar) && paintGeometric(canvas, scalar, 0, 0, w, h));
        for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
            const x = (i + 0.5) / w, y = (j + 0.5) / h, here = (right ? x : 1 - x) + (lower ? y : 1 - y) - 1;
            if (Math.abs(here) > 0.01) assert.equal(canvas.on[j * w + i], Number(here > 0), `${scalar.toString(16)} at ${i}, ${j}`);
        }
    }
    for (const scalar of [0x25e1, 0x25e6]) assert.equal(isGeometric(scalar), false);
});

test('letters are bold, slanted, underlined and struck by their flags', () => {
    assert.deepEqual([0, 1 << 24, 0x0f0000ff | 5 << 24, 0xffffffff].map(lettersOf), [0, 1, 15, 15]);
    assert.deepEqual([0, 1, 2, 3, 12].map(letters => fontOf(letters, 11, 'mono')), ['11px mono', 'bold 11px mono', 'italic 11px mono', 'italic bold 11px mono', '11px mono']);
    for (const [w, h] of [[8, 16], [9, 19], [12, 24], [3, 6]]) {
        const rows = letters => {
            const canvas = cell(w, h), on = [];
            paintLines(canvas, letters, 0, 0, w, h);
            for (let y = 0; y < h; y++) {
                const row = canvas.on.subarray(y * w, (y + 1) * w), sum = row.reduce((a, b) => a + b, 0);
                assert.ok(!sum || sum === w, 'a line goes through all of the cell');
                if (sum) on.push(y);
            }
            return on;
        };
        const under = rows(4), struck = rows(8);
        assert.deepEqual(rows(3), []);
        assert.ok(under.length && struck.length && struck.at(-1) < under[0] && under.at(-1) < h, `${w} x ${h}: ${struck} and ${under}`);
        assert.deepEqual(rows(12), [...struck, ...under]);
    }
});

test('the 2D canvas draws a cell of its letters, and one whose letters alone changed again', () => {
    const told = [];
    const ctx = {fillText(text) { told.push([text, this.font.split(/\d/)[0].trim()]); }, fillRect(x, y, w, h) { if (h < 16) told.push(['line', x, w]); },
                 save() {}, restore() {}, beginPath() {}, rect() {}, clip() {}};
    globalThis.window = {devicePixelRatio: 1};
    try {
        const canvas = new CellCanvas({getContext: () => ctx, style: {}}, {renderer: '2d', cellWidth: 8});
        const frame = letters => {
            const word = (scalar, columns, marks) => [scalar, 0xffffff, 0, 1 | columns << 8 | marks << 24];
            return {columns: 5, rows: 1, clusters: new Map(), cells: Uint32Array.from([...word(0x62, 1, letters), ...word(0x6f22, 2, 4), 32, 0xffffff, 0, 2 | 1 << 8, ...word(32, 1, 8), ...word(32, 1, 0)])};
        };
        canvas.draw(frame(3));
        assert.deepEqual(told, [['b', 'italic bold'], ['\u6f22', ''], ['line', 8, 16], [' ', ''], ['line', 24, 8]]);
        told.length = 0;
        canvas.draw(frame(1));
        assert.deepEqual(told, [['b', 'bold']]);
        told.length = 0;
        canvas.draw(frame(1));
        assert.deepEqual(told, []);
    } finally {
        delete globalThis.window;
    }
});
