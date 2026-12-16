// The page's console as the Logbook reads it (site/src/js/console.mjs).
import assert from 'node:assert/strict';
import test from 'node:test';

import {CONSOLE_FILE, Console, phrase, plain} from '../src/js/console.mjs';

globalThis.Element ??= class Element {};

const files = () => ({dirs: new Set(), kept: new Map(), set(path, data) { this.kept.set(path, data); }});
const lines = log => log.text().split('\n').slice(1, -1).map(line => line.split('\t'));

// A page with just the parts the listener uses; its console records what really reached it.
function page() {
    const said = [], heard = {};
    const real = {};
    for (const level of ['log', 'info', 'warn', 'error', 'debug']) real[level] = (...args) => said.push([level, ...args]);
    return {
        said, heard, console: real, location: {href: 'https://example.org/gallery/', origin: 'https://example.org'},
        addEventListener(type, call) { heard[type] = call; },
        document: {addEventListener(type, call) { heard[type] = call; }},
        PerformanceObserver: class { constructor(call) { heard.loaded = entries => call({getEntries: () => entries}); } observe() {} },
    };
}

test('every call reaches the real console as it was made, and is a line here', () => {
    const p = page(), log = new Console({now: () => 1234.4, clock: () => '10:20:30'}).listen(p), object = {a: 1};
    p.console.log('hello %s, %d', 'night', 4.7, object);
    p.console.warn('careful');
    assert.deepEqual(p.said, [['log', 'hello %s, %d', 'night', 4.7, object], ['warn', 'careful']]);
    assert.equal(p.said[0][4], object);
    assert.deepEqual(lines(log), [['1', '1234', '10:20:30', 'log', 'console', 'hello night, 4 {"a":1}'], ['2', '1234', '10:20:30', 'warn', 'console', 'careful']]);
});

test('errors, refused promises, blocked loads and loaded files are lines', () => {
    const p = page(), log = new Console().listen(p);
    p.heard.error({message: 'x is not defined', filename: 'https://example.org/js/site.mjs?v=1', lineno: 12});
    p.heard.unhandledrejection({reason: 'no'});
    p.heard.securitypolicyviolation({effectiveDirective: 'img-src', blockedURI: 'https://elsewhere.example'});
    p.heard.loaded([{name: 'https://example.org/wasm/gallery.wasm?v=2', duration: 41.6, transferSize: 2048, responseStatus: 200},
                    {name: 'https://example.org/none', duration: 3, transferSize: 300, responseStatus: 404}]);
    assert.deepEqual(lines(log).map(l => l.slice(3)), [
        ['error', 'site.mjs:12', 'x is not defined'], ['error', 'promise', 'Refused and not handled: no'],
        ['warn', 'policy', 'img-src blocked https://elsewhere.example'], ['info', 'loaded', '/wasm/gallery.wasm in 42 ms, 2.0 KB'],
        ['error', 'loaded', '/none in 3 ms, 0.3 KB, status 404']]);
});

test('a line is one line, and bounded', () => {
    assert.equal(plain('a\tb\n\u001b[31mc\u2028d'), 'a b [31mc d');
    assert.equal(plain('x'.repeat(5000)).length, 400);
    const cycle = {}; cycle.self = cycle;
    assert.equal(phrase([cycle]), '(a value that cannot be shown)');
    assert.equal(phrase([{get a() { throw new Error('no'); }}]), '(a value that cannot be shown)');
    assert.ok(phrase([Array.from({length: 1e5}, (_, i) => i)]).length < 1e6);
    assert.equal(phrase(['100%% %c styled', 'color: red']), '100%  styled');
});

test('a page that logs without end costs a bounded amount', () => {
    let at = 0;
    const log = new Console({now: () => at, clock: () => '00:00:00'});
    for (let i = 0; i < 5000; i++) log.add('log', 'console', `line ${i}`);
    assert.equal(lines(log).length, 100);
    at = 1000;
    log.add('log', 'console', 'later');
    assert.deepEqual(lines(log).slice(-2).map(l => l[5]), ['4900 more lines in one second, not kept', 'later']);
    for (at = 2000; at < 60000; at += 1000) for (let i = 0; i < 50; i++) log.add('log', 'console', 'more');
    assert.equal(lines(log).length, 400);
});

test('an application gets the file at once and again after new lines, once for many', async () => {
    const log = new Console(), f = files();
    log.add('log', 'console', 'before');
    log.attach(f);
    assert.match(f.kept.get(CONSOLE_FILE), /^#console 1 \d+\n1\t.*\tbefore\n$/);
    let writes = 0;
    const set = f.set; f.set = (...a) => { writes++; set.apply(f, a); };
    for (let i = 0; i < 20; i++) log.add('log', 'console', `line ${i}`);
    await new Promise(resolve => setTimeout(resolve, 160));
    assert.equal(writes, 1);
    assert.match(f.kept.get(CONSOLE_FILE), /^#console 21 /);
});
