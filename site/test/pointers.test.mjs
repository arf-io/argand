// What the page tells of its pointers: a number for each finger, what points, and the way in parts of a cell.
import test from 'node:test';
import assert from 'node:assert/strict';
import {Pointers} from '../../gallery/web/pointers.mjs';

const cell = {width: 10, height: 20};
const event = (type, pointerId, clientX, clientY, more = {}) => ({type, pointerId, clientX, clientY, pointerType: 'touch', pressure: 0, ...more});

test('each finger has a number of its own while it is down, and the number is used again', () => {
    const pointers = new Pointers();
    assert.equal(pointers.say(event('pointerdown', 70, 0, 0), cell).finger, 1);
    assert.equal(pointers.say(event('pointerdown', 71, 0, 0), cell).finger, 2);
    assert.equal(pointers.say(event('pointermove', 70, 0, 0), cell).finger, 1);
    assert.equal(pointers.gone(event('pointerup', 70, 0, 0)), 1);
    assert.equal(pointers.say(event('pointerdown', 72, 0, 0), cell).finger, 1);
    assert.equal(pointers.gone(event('pointercancel', 71, 0, 0)), 2);
    assert.equal(pointers.gone(event('pointercancel', 99, 0, 0)), null);
});

test('the mouse and a pen are no finger, and only what can feel pressure says it', () => {
    const pointers = new Pointers();
    const mouse = pointers.say(event('pointerdown', 1, 0, 0, {pointerType: 'mouse', pressure: .5}), cell);
    assert.deepEqual([mouse.finger, mouse.device, mouse.pressure], [0, 1, 0]);
    const pen = pointers.say(event('pointerdown', 2, 0, 0, {pointerType: 'pen', pressure: .25}), cell);
    assert.deepEqual([pen.finger, pen.device, pen.pressure], [0, 3, .25]);
    assert.equal(pointers.say(event('pointerdown', 3, 0, 0, {pressure: 7}), cell).pressure, 1);
    assert.equal(pointers.say(event('pointerdown', 4, 0, 0, {pointerType: 'other'}), cell).device, 0);
});

test('the way since the last event is in cells, and a press starts none', () => {
    const pointers = new Pointers();
    const first = pointers.say(event('pointerdown', 5, 100, 100), cell);
    assert.deepEqual([first.dx, first.dy], [0, 0]);
    const next = pointers.say(event('pointermove', 5, 105, 90), cell);
    assert.deepEqual([next.dx, next.dy], [.5, -.5]);
    pointers.gone(event('pointerup', 5, 105, 90));
    const again = pointers.say(event('pointerdown', 5, 900, 900), cell);
    assert.deepEqual([again.dx, again.dy], [0, 0]);
    const nowhere = pointers.say(event('pointermove', 5, 901, 900), {width: 0, height: 0});
    assert.deepEqual([nowhere.dx, nowhere.dy], [0, 0]);
});
