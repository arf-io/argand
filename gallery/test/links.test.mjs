// node --test gallery/test/links.test.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {Links, openable} from '../web/links.mjs';

const runs = (...list) => Uint8Array.from(list.flatMap(([x, y, columns, address]) =>
    [x, y, columns, address.length].flatMap(n => [n & 255, n >> 8]).concat([...address].map(c => c.charCodeAt(0)))));
const press = {button: 0};

test('a page opens web and mail addresses, and never one that runs here', () => {
    for (const address of ['https://example.org/', 'http://example.org/', 'mailto:?subject=Hello']) assert.equal(openable(address), address);
    for (const address of ['javascript:alert(1)', 'JAVASCRIPT:alert(1)', 'data:text/html,x', 'file:///etc/hosts', 'blob:https://example.org/b',
                           'vbscript:x', 'about:blank', '/here', 'here', '']) assert.equal(openable(address), null, address);
});

test('a press and its release on one link open it', () => {
    const opened = [], canvas = {title: '', style: {}}, links = new Links(canvas, href => opened.push(href));
    const long = `https://example.org/${'a'.repeat(300)}`;
    links.read(runs([2, 1, 3, 'https://example.org/a'], [5, 1, 1, 'javascript:alert(1)'], [0, 300, 2, long]), 3);
    assert.deepEqual([1, 2, 4, 5, 6].map(x => links.at({x, y: 1})), [null, 'https://example.org/a', 'https://example.org/a', 'javascript:alert(1)', null]);
    assert.equal(links.at({x: 1, y: 300}), long);
    links.press({x: 2, y: 1}, press); assert.equal(links.release({x: 4, y: 1}), true);
    links.press({x: 2, y: 1}, press); assert.equal(links.release({x: 1, y: 1}), false);
    links.press({x: 1, y: 1}, press); assert.equal(links.release({x: 2, y: 1}), false);
    links.press({x: 2, y: 1}, {button: 2}); assert.equal(links.release({x: 2, y: 1}), false);
    links.press({x: 5, y: 1}, press); assert.equal(links.release({x: 5, y: 1}), false);
    assert.deepEqual(opened, ['https://example.org/a']);
    links.hover({x: 5, y: 1});
    assert.deepEqual([canvas.title, canvas.style.cursor], ['javascript:alert(1)', ''], 'shown, but no hand');
    links.hover({x: 3, y: 1});
    assert.deepEqual([canvas.title, canvas.style.cursor], ['https://example.org/a', 'pointer']);
    links.read(new Uint8Array(0), 0);
    assert.deepEqual([canvas.title, canvas.style.cursor], ['', ''], 'a link that goes away under the pointer');
    links.read(runs([0, 0, 1, 'https://example.org/a']).slice(0, 6), 1);
    assert.equal(links.at({x: 0, y: 0}), null, 'a list that breaks off');
});
