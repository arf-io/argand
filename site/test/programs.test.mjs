// The files of the front page's programs (site/src/js/programs.mjs, and what fetches them in host.mjs): once each, how
// far, and again when one did not come.
import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {AGAIN_MS, FAILED, LOADING, Programs, READY, RETRYING, STARTING, WAITING, ASKED, EARLY, REACHED, compile, fetchProgram, keepWhen, whenKept} from '../src/js/programs.mjs';

const settle = () => new Promise(resolve => setImmediate(resolve));
// A loader whose fetches the test ends, and a clock that it moves.
function made(sizes = {}) {
    const fetches = [], timers = [];
    const programs = new Programs((url, how) => new Promise((resolve, reject) => fetches.push({url, ...how, resolve, reject})), {sizes, later: (then, ms) => timers.push({then, ms})});
    return {programs, fetches, timers};
}

test('the states are the numbers that the kit has for them', () => {
    const names = readFileSync(new URL('../../apps/kit/kit.h', import.meta.url), 'utf8').match(/typedef enum ArgandKitPartState \{ ([^}]+) \}/)[1].split(', ').map(n => n.replace('ARGAND_KIT_PART_', ''));
    assert.deepEqual([names[LOADING], names[STARTING], names[READY], names[RETRYING], names[FAILED], names[WAITING]], ['LOADING', 'STARTING', 'READY', 'RETRYING', 'FAILED', 'WAITING']);
    const whens = [...readFileSync(new URL('../../apps/kit/kit.h', import.meta.url), 'utf8').match(/typedef enum ArgandKitPartsWhen \{([^}]+)\}/)[1].matchAll(/ARGAND_KIT_PARTS_(\w+)/g)].map(found => found[1]);
    assert.deepEqual([whens[EARLY], whens[REACHED], whens[ASKED]], ['EARLY', 'REACHED', 'ASKED']);
});

test('when they are fetched is kept, and is early until somebody chooses', () => {
    const kept = new Map(), storage = () => ({getItem: key => kept.get(key) ?? null, setItem: (key, value) => kept.set(key, value)}), off = () => { throw new Error('storage is off'); };
    assert.equal(whenKept(storage, false), EARLY);
    assert.equal(whenKept(storage, true), REACHED);         // whose browser asks to save data
    for (const when of [ASKED, REACHED, EARLY]) {
        keepWhen(storage, when);
        assert.equal(whenKept(storage, false), when);
        assert.equal(whenKept(storage, true), when);        // what somebody chose stands above what their browser asks
    }
    for (const word of ['', 'often', 'constructor']) { kept.set('argand-programs', word); assert.equal(whenKept(storage, false), EARLY, word); }
    keepWhen(off, ASKED);
    assert.equal(whenKept(off, false), EARLY);
});

test('a file is fetched once, whoever wants it, and says how far it is', async () => {
    const {programs, fetches} = made({a: 200});
    assert.equal(programs.want('a', 'low'), null);
    assert.equal(programs.want('a'), null);
    assert.equal(fetches.length, 1);
    assert.equal(fetches[0].priority, 'low');
    assert.equal(fetches[0].fresh, false);
    assert.deepEqual(programs.how('a'), {state: LOADING, percent: 0});
    fetches[0].told(101);
    assert.deepEqual(programs.how('a'), {state: LOADING, percent: 50});
    fetches[0].told(300);                           // more than was built: the server has another file, and it is not here yet
    assert.deepEqual(programs.how('a'), {state: LOADING, percent: 99});
    fetches[0].resolve('it');
    await settle();
    assert.equal(programs.want('a'), 'it');
    assert.deepEqual(programs.how('a'), {state: READY, percent: 100});
    assert.equal(fetches.length, 1);
});

test('of a file whose size nobody knows it says no percent', () => {
    const {programs, fetches} = made();
    programs.want('a');
    fetches[0].told(5);
    assert.deepEqual(programs.how('a'), {state: LOADING, percent: -1});
    assert.deepEqual(programs.how('never wanted'), {state: LOADING, percent: -1});
});

test('one that fails is tried once more by itself, and then when somebody asks', async () => {
    const {programs, fetches, timers} = made({a: 10});
    programs.want('a');
    fetches[0].told(5); fetches[0].reject(new Error('gone'));
    await settle();
    assert.deepEqual(programs.how('a'), {state: RETRYING, percent: 0});
    assert.deepEqual(timers.map(t => t.ms), [AGAIN_MS]);
    programs.again('a');                            // it is being tried: nobody needs to ask
    assert.equal(fetches.length, 1);
    timers[0].then();
    assert.equal(programs.how('a').state, RETRYING);
    fetches[1].told(3);
    assert.deepEqual(programs.how('a'), {state: LOADING, percent: 30});
    fetches[1].reject(new Error('gone'));
    await settle();
    assert.equal(programs.how('a').state, FAILED);
    assert.equal(timers.length, 1);
    assert.equal(programs.want('a'), null);
    assert.equal(fetches.length, 2, 'wanting it does not ask for it over and over');
    programs.again('a'); programs.again('a');
    assert.equal(fetches.length, 3);
    assert.equal(fetches[2].fresh, true, 'and not from what the browser kept');
    fetches[2].resolve('it');
    await settle();
    assert.equal(programs.want('a'), 'it');
});

test('when the line is back, what failed is asked for again and nothing else', async () => {
    const {programs, fetches, timers} = made();
    for (const url of ['a', 'b', 'c']) programs.want(url);
    fetches[0].reject(new Error('gone')); fetches[1].resolve('b');
    await settle();
    timers[0].then(); fetches[3].reject(new Error('gone'));
    await settle();
    programs.online();
    assert.deepEqual(fetches.map(f => f.url), ['a', 'b', 'c', 'a', 'a']);
});

test('one that came and is of no use is fetched anew', async () => {
    const {programs, fetches} = made();
    programs.want('a'); programs.drop('a');
    assert.equal(fetches.length, 1, 'not while it still comes');
    fetches[0].resolve('bad');
    await settle();
    programs.drop('a');
    assert.equal(programs.want('a'), null);
    assert.equal(fetches[1].fresh, true);
});

// What fetches a program, with a server of the test's own.
const empty = Uint8Array.from([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0]);
const serving = async (answer, body) => { const was = globalThis.fetch; globalThis.fetch = answer; try { return await body(); } finally { globalThis.fetch = was; } };
const wasm = (body, type = 'application/wasm', status = 200) => new Response(body, {status, headers: {'content-type': type}});

test('a program that did not come is fetched again by the next who wants it', async () => {
    let asked = 0;
    await serving(async () => (++asked === 1 ? wasm('', 'text/html', 503) : wasm(empty)), async () => {
        await assert.rejects(compile('x.wasm'), /503/);
        assert.equal(asked, 1, 'once: a server that refuses is not asked twice');
        assert.ok(await compile('x.wasm') instanceof WebAssembly.Module);
        assert.equal(await compile('x.wasm'), await compile('x.wasm'));
        assert.equal(asked, 2);
    });
});

test('it compiles what has another type, and says how much is here', async () => {
    const told = [];
    await serving(async () => wasm(empty, 'application/octet-stream'), async () => assert.ok(await fetchProgram('x', {told: got => told.push(got)}) instanceof WebAssembly.Module));
    assert.deepEqual(told, [8]);
});

test('a fetch in which nothing comes any more is given up', async () => {
    // A server that sends the beginning and then nothing, and whose line can be closed.
    const silent = async (url, {signal}) => wasm(new ReadableStream({start(c) { c.enqueue(empty.subarray(0, 4)); signal.addEventListener('abort', () => c.error(signal.reason)); }}));
    await serving(silent, () => assert.rejects(fetchProgram('x', {quiet: 40}), /nothing came/));
});
