// The driver of the headless browser itself: which browser it takes, and that none is left behind.
import assert from 'node:assert/strict';
import {spawn, spawnSync} from 'node:child_process';
import {chmodSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, symlinkSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {dirname, join} from 'node:path';
import {test} from 'node:test';
import {fileURLToPath} from 'node:url';
import {chromePath, launch} from '../../tools/gallery/chrome.mjs';

const DRIVER = join(dirname(fileURLToPath(import.meta.url)), '../../tools/gallery/chrome.mjs');
let skip = false;
try { chromePath(); } catch { skip = 'no headless browser on this machine'; }

function folder(t) {
    const path = mkdtempSync(join(tmpdir(), 'argand-driver-'));
    t.after(() => rmSync(path, {recursive: true, force: true}));
    return path;
}

function program(path) {
    mkdirSync(dirname(path), {recursive: true});
    writeFileSync(path, '#!/bin/sh\n');
    chmodSync(path, 0o755);
    return path;
}

function withEnv(t, values) {
    for (const [name, value] of Object.entries(values)) {
        const before = process.env[name];
        process.env[name] = value;
        t.after(() => { if (before === undefined) delete process.env[name]; else process.env[name] = before; });
    }
}

// One that has ended and that nobody has asked after still has its number: in a container that can stay so for good, as
// the first program there asks after nobody's children. It runs no more ('Z').
const state = pid => {
    try { return /\) (\S)/.exec(readFileSync(`/proc/${pid}/stat`, 'utf8'))[1]; } catch {}
    return process.platform === 'linux' ? '' : spawnSync('ps', ['-o', 'stat=', '-p', String(pid)], {encoding: 'utf8'}).stdout.trim();
};
const runs = pid => { try { process.kill(pid, 0); } catch { return false; } return !/^(Z|$)/.test(state(pid)); };

async function until(what, seconds = 20) {
    for (const end = Date.now() + seconds * 1000; Date.now() < end; await new Promise(r => setTimeout(r, 50))) if (what()) return true;
    return false;
}

test('what has ended does not count as running, though nobody has asked after it', {skip: process.platform === 'win32'}, async () => {
    const parent = spawn('/bin/sh', ['-c', 'sleep 0.2 & echo $!; exec sleep 30'], {stdio: ['ignore', 'pipe', 'inherit']});   // this sleep asks after no child
    try {
        const pid = Number(await new Promise(resolve => parent.stdout.once('data', data => resolve(String(data)))));
        assert.ok(runs(parent.pid));
        assert.ok(await until(() => !runs(pid)), `${pid} is ${state(pid)}`);
        assert.doesNotThrow(() => process.kill(pid, 0), 'its number is still taken');
    } finally { parent.kill('SIGKILL'); }
});

test('an application of macOS is never started, not even through a link', t => {
    const at = folder(t), app = program(join(at, 'Google Chrome.app/Contents/MacOS/Google Chrome'));
    symlinkSync(app, join(at, 'chrome'));
    for (const path of [app, join(at, 'chrome')]) {
        withEnv(t, {CHROME: path});
        assert.throws(() => chromePath(), /takes the keyboard/);
    }
});

test('the newest headless shell is found, whatever HOME is', {skip: existsSync('/usr/bin/chromium') || existsSync('/usr/bin/google-chrome') ? 'an installed browser comes first' : false}, t => {
    const at = folder(t);
    withEnv(t, {CHROME: '', PLAYWRIGHT_BROWSERS_PATH: at, HOME: at});
    program(join(at, 'chromium_headless_shell-99998/chrome-headless-shell-any/chrome-headless-shell'));
    const newest = program(join(at, 'chromium_headless_shell-100001/chrome-headless-shell-any/chrome-headless-shell'));
    program(join(at, 'chromium-100002/chrome-any/chrome-headless-shell'));
    assert.equal(chromePath(), newest);
});

// A program that starts a browser and says its number and where its files are.
const START = `const {launch} = await import(${JSON.stringify(DRIVER)});
const browser = await launch();
const {processInfo} = await browser.send('SystemInfo.getProcessInfo');
console.log(processInfo.find(one => one.type === 'browser').id);
setInterval(() => {}, 1000);`;

for (const signal of ['SIGKILL', 'SIGTERM'])
    test(`no browser is left when a test is ended by ${signal}`, {skip}, async () => {
        const child = spawn(process.execPath, ['--input-type=module', '-e', START], {stdio: ['ignore', 'pipe', 'inherit'], env: {...process.env, ARGAND_BROWSER_AT: ''}});
        const pid = Number(await new Promise(resolve => child.stdout.once('data', data => resolve(String(data)))));
        assert.ok(pid > 1 && runs(pid));
        child.kill(signal);
        assert.ok(await until(() => !runs(pid)), `browser ${pid} still runs (${state(pid)})`);
    });

test('one browser for a whole run: contexts that share nothing, and it ends with the command', {skip}, async () => {
    const page = `const {launch} = await import(${JSON.stringify(DRIVER)});
const browser = await launch({width: 700, height: 500, scale: 1});
const page = await browser.page('');
const {processInfo} = await browser.send('SystemInfo.getProcessInfo');
const {cookies} = await browser.send('Storage.getCookies', {browserContextId: (await browser.send('Target.getTargetInfo', {targetId: page.id})).targetInfo.browserContextId});
await page.call('Network.setCookie', {name: 'mine', value: '1', url: 'http://localhost/'});
console.log(JSON.stringify([processInfo.find(one => one.type === 'browser').id, cookies.length, await page.evaluate('innerWidth')]));
await browser.close();`;
    const twice = `const {spawnSync} = await import('node:child_process');
for (let i = 0; i < 2; ++i) if (spawnSync(process.execPath, ['--input-type=module', '-e', ${JSON.stringify(page)}], {stdio: 'inherit'}).status) process.exit(1);
process.exit(7);`;
    const done = spawnSync(process.execPath, [DRIVER, '--', process.execPath, '--input-type=module', '-e', twice], {encoding: 'utf8', env: {...process.env, ARGAND_BROWSER_AT: ''}});
    assert.equal(done.status, 7, done.stderr);                      // what the command came to is what it comes to
    const [one, two] = done.stdout.trim().split('\n').map(line => JSON.parse(line));
    assert.deepEqual(one, two);
    assert.deepEqual(one.slice(1), [0, 700]);
    assert.ok(await until(() => !runs(one[0])), 'the browser still runs');
});

test('a page can draw with WebGL, as the pages do that are looked at', {skip}, async () => {
    const browser = await launch({width: 600, height: 400, scale: 1});
    try {
        const page = await browser.page('about:blank', {width: 400, height: 300});
        assert.deepEqual(await page.evaluate(`(() => {
            const gl = document.createElement('canvas').getContext('webgl2'), told = new Uint8Array(4);
            if (!gl) return null;
            gl.clearColor(1, 0, 0, 1); gl.clear(gl.COLOR_BUFFER_BIT); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, told);
            return [...told]; })()`), [255, 0, 0, 255]);
    } finally { await browser.close(); }
});

test('a browser that is not there is said', async t => {
    withEnv(t, {ARGAND_BROWSER_AT: 'ws://127.0.0.1:9/none'});
    await assert.rejects(launch(), /no browser answers/);
});
