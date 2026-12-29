// How many cells a window gets for a size of the letters: node --test site/test/letters.test.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
import {SIZES, cellsFor, drawn} from '../src/js/letters.mjs';

const least = {cell: 9, minColumns: 72, minRows: 34, maxColumns: 400, maxRows: 160};
const wholePixels = (size, pixel) => Math.abs(size * pixel - Math.round(size * pixel)) < 1e-6;

test('Fitted is the default: the whole program is in the window, whatever window that is', () => {
    assert.deepEqual(SIZES[0], {id: 'fitted', cell: 0});
    for (const pixel of [1, 1.5, 2, 2.625, 3])
        for (const [width, height] of [[360, 780], [390, 800], [430, 880], [768, 1000], [1024, 740], [1440, 870], [2560, 1400]]) {
            const {cell, columns, rows} = cellsFor({width, height}, 0, least, pixel);
            assert.ok(columns >= least.minColumns && rows >= least.minRows, `${width} by ${height}: ${columns} by ${rows}`);
            assert.ok(columns * cell <= width + 0.01 && rows * cell * 2 <= height + 0.01, `${width} by ${height} at ${pixel}: ${columns * cell} by ${rows * cell * 2}`);
            assert.ok(wholePixels(cell, pixel), `${cell} at ${pixel}`);
        }
    assert.equal(cellsFor({width: 1440, height: 870}, 0, least, 2).cell, 9);        // as it always was on a desk
});

test('A size that was chosen is that size, in a whole number of the screen\'s pixels', () => {
    for (const {id, cell: wanted} of SIZES.slice(1))
        for (const pixel of [1, 1.5, 2, 2.625, 3]) {
            const {cell} = cellsFor({width: 390, height: 800}, wanted, least, pixel);
            assert.ok(Math.abs(cell - wanted) <= 0.5 / pixel + 1e-9 && wholePixels(cell, pixel), `${id} at ${pixel}: ${cell}`);
        }
    const sizes = SIZES.slice(1).map(size => size.cell);
    assert.deepEqual(sizes, [...sizes].sort((a, b) => a - b));
});

test('Letters too large for the window make the program larger than it, never less than the program can be', () => {
    const {cell, columns, rows} = cellsFor({width: 390, height: 800}, 16, least, 3);
    assert.deepEqual([cell, columns, rows], [16, 72, 34]);
    const wide = cellsFor({width: 1440, height: 870}, 16, least, 2);
    assert.deepEqual([wide.cell, wide.columns, wide.rows], [16, 90, 34]);
});

test('There are never more cells than a program can have, so a very large window has larger ones', () => {
    for (const {cell: wanted} of SIZES) {
        const {cell, columns, rows} = cellsFor({width: 5120, height: 2700}, wanted, least, 1);
        assert.ok(columns <= least.maxColumns && rows <= least.maxRows);
        assert.ok(columns * cell > 5120 - cell, `${wanted}: ${columns} of ${cell} leave the window empty`);
    }
});

test('Each that waits for pictures of a stage gets them, whoever began first and whoever is done first', async () => {
    for (const waits of [[2, 3], [3, 2], [1, 1], [2, 5, 3]]) {
        const seen = [], own = [], stage = {options: {onframe: frame => own.push(frame)}};
        waits.forEach((frames, i) => drawn(stage, frames).then(() => seen.push(i)));
        for (let frame = 1; frame <= 6; frame++) {
            stage.options.onframe(frame);
            await new Promise(setImmediate);
            assert.deepEqual([...seen].sort(), waits.flatMap((frames, i) => frames <= frame ? [i] : []), `${waits} after ${frame}`);
        }
        assert.deepEqual(own, [1, 2, 3, 4, 5, 6], 'who hears of the pictures anyway hears of each once');
        let again = false;
        drawn(stage, 1).then(() => { again = true; });
        stage.options.onframe(7);
        await new Promise(setImmediate);
        assert.ok(again && own.length === 7, 'and one that comes later is heard too');
    }
});
