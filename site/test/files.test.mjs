// The files an application in the page sees: renamed and removed, with the
// kept copy told of each, once and after the file itself has changed.
import assert from 'node:assert/strict';
import test from 'node:test';
import {Files} from '../src/js/files.mjs';

function files() {
    const held = new Files(), told = [];
    held.dirs.add('/library');
    held.unkeep = (path, to = null, data = null) => told.push([path, to, data && new TextDecoder().decode(data)]);
    return {held, told};
}

test('a file renamed is under its new name alone', () => {
    const {held, told} = files();
    held.set('/library/a.json', 'one');
    assert.equal(held.move('/library/a.json', '/library//b.json'), true);
    assert.deepEqual(held.list(), ['/library/b.json']);
    assert.equal(held.text('/library/b.json'), 'one');
    assert.deepEqual(told, [['/library/a.json', '/library/b.json', 'one']]);
});

test('a rename replaces what has the new name, as rename() does', () => {
    const {held} = files();
    held.set('/library/a.json', 'one');
    held.set('/library/b.json', 'two');
    held.move('/library/a.json', '/library/b.json');
    assert.deepEqual([held.list(), held.text('/library/b.json')], [['/library/b.json'], 'one']);
});

test('a file that is not there is neither renamed nor removed, and one renamed to itself stays', () => {
    const {held, told} = files();
    held.set('/library/a.json', 'one');
    assert.equal(held.move('/library/none.json', '/library/b.json'), false);
    assert.equal(held.remove('/library/none.json'), false);
    assert.equal(held.move('/library/a.json', '/library/./a.json'), true);
    assert.deepEqual([held.list(), told], [['/library/a.json'], []]);
});

test('a file removed is gone', () => {
    const {held, told} = files();
    held.set('/library/a.json', 'one');
    assert.equal(held.remove('/library/a.json'), true);
    assert.deepEqual([held.list(), told], [[], [['/library/a.json', null, null]]]);
});
